#version 300 es
precision highp float;

in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uPondStill;   // 320x320 static input plate (BEFORE)
uniform sampler2D uBedAlbedo;   // 320x320 sun-stripped rocks/veranda/under-canopy + bare stonebed
uniform sampler2D uMasksA;      // R=sunAperture, G=pads, B=refl
uniform sampler2D uMasksB;      // R=shoreDist(0=land,1..255=water), G=rockEdge, B=kind(50..255)
uniform sampler2D uCanopy;      // 320x320 live wind-bent maple leaves & ferns (RGB, A=coverage)
uniform sampler2D uKoiHero;     // 640x640 3D-rasterized hero koi (premultiplied-free RGBA)
uniform sampler2D uKoiSmall;    // 640x640 3D-rasterized smaller koi pair
uniform sampler2D uLeafFBO;     // 320x320 live falling 7-lobed maple leaves
uniform sampler2D uWaveTex;     // 160x160 120Hz heightfield (R=h, G=dx, B=dy, A=wakeMag)

uniform float uTime;
uniform float uPhase;           // 0..2pi over 8s
uniform float uWindScale;
uniform float uWakeScale;
uniform float uShadowDepth;     // default 1.0 (= +8, +21 px on hero koi)
uniform float uShadowOpacity;   // default 0.55 on hero koi
uniform float uWipeX;           // 0..1 (<0 disables wipe, >=0 shows BEFORE on left)
uniform float uLayerWind;       // 0 or 1
uniform float uLayerCaustics;   // 0 or 1
uniform float uLayerKoi;        // 0 or 1
uniform float uLayerShadows;    // 0 or 1
uniform float uLayerWakes;      // 0 or 1
uniform float uLayerRefl;       // 0 or 1
uniform float uLayerPads;       // 0 or 1
uniform float uLayerLeaves;     // 0 or 1
uniform float uRawStatic;       // 1 = full static pond-still

// Up to 7 active leaf-impact ripples: vec4(x, y, age, strength)
uniform vec4 uRipples[7];
uniform int uRippleCount;

// Live canopy shift sampled by wind field
uniform vec2 uCanopyDrift;
uniform float uGustCenter;

const float W = 320.0;
const float TAU = 6.28318530718;

float sat(float x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x * x; }
float gauss2(float x, float y) { return exp(-x * x - y * y); }

float randomXY(vec2 p) {
  vec2 q = floor(p);
  float h = dot(q, vec2(127.1, 311.7));
  return fract(sin(h) * 43758.5453123);
}

// Travelling 8-second wind front from veranda toward lantern (exact port of koi.cpp airAt)
vec4 airAt(float x, float y, float sec) {
  float q = (TAU / 8.0) * (sec - 0.0035 * (273.0 - x) - 0.00145 * y);
  float gust = exp(4.5 * (cos(q - 0.04) - 1.0)) + 0.79 * exp(6.6 * (cos(q - 3.41) - 1.0));
  float tremor = (0.65 * sin(q * 5.0 + 0.4) + 0.35 * sin(q * 8.0 - 0.7)) * (0.36 + 0.64 * gust);
  float push = (1.28 * gust - 0.41 + 0.16 * sin(3.0 * q + 0.56) + 0.14 * tremor) * uWindScale;
  float lift = (0.32 * gust + 0.29 * sin(q * 2.0 - 0.42) + 0.23 * tremor) * uWindScale;
  return vec4(gust * uWindScale, push, lift, tremor * uWindScale);
}

// Animated perspective Voronoi caustic web on shallow pond stones (exact port of koi.cpp webCell)
float webCell(float x, float y, float a) {
  float u = x * 0.036 + y * 0.017 + 0.181 * sin(0.119 * y + a) + 0.103 * cos(0.091 * x - 0.065 * y - 2.0 * a);
  float v = y * 0.062 - 0.100 * sin(0.106 * x + 0.054 * y + 2.0 * a) + 0.154 * sin(x * 0.041 + y * 0.035 - a);
  vec2 g = floor(vec2(u, v));
  float p = 9.0, q = 10.0;
  for (int i = -1; i <= 1; i++) {
    for (int j = -1; j <= 1; j++) {
      vec2 cell = g + vec2(float(i), float(j));
      float hx = randomXY(cell) * TAU;
      float hy = randomXY(cell.yx + vec2(11.0, 21.0)) * TAU;
      vec2 d = (cell + vec2(0.5) + 0.31 * vec2(cos(hx + a), sin(hy + a))) - vec2(u, v);
      float z = dot(d, d);
      if (z < p) { q = p; p = z; }
      else { q = min(q, z); }
    }
  }
  float ds = sqrt(q) - sqrt(p);
  return smoothstep(0.103, 0.009, ds) + 0.27 * smoothstep(0.26, 0.015, ds);
}

// Broken double elliptical ripples for falling/dropped maple leaves (exact port of koi.cpp impact)
vec3 evalRipples(float x, float y) {
  vec3 o = vec3(0.0); // a, shift, froth
  if (uLayerLeaves < 0.5) return o;
  for (int k = 0; k < 7; k++) {
    if (k >= uRippleCount) break;
    vec4 rp = uRipples[k];
    float ageBase = rp.z;
    if (ageBase <= 0.0 || ageBase > 3.9) continue;
    float dx = x - rp.x;
    float dy = (y - rp.y) * 2.27;
    if (abs(dx) > 88.0 || abs(dy) > 90.0) continue;
    float r = sqrt(dx * dx + dy * dy) + 0.01;
    float ct = dx / r, st = dy / r;
    for (int j = 0; j < 2; j++) {
      float age = ageBase - 0.22 * float(j);
      if (age <= 0.0) continue;
      float front = 3.0 + 38.0 * age / (1.0 + 0.23 * age);
      float strength = smoothstep(0.0, 0.08, age) * smoothstep(3.12, 1.08, age) * (1.0 - 0.18 * float(j)) * rp.w;
      float dd = r - front;
      if (abs(dd) > 8.0) continue;
      float grab = sin(14.0 * ct + 3.0 * age + float(j) * 2.0) + sin(18.0 * st - 2.0 * age) + sin(ct * 41.0 + st * 14.0);
      float arc = smoothstep(-1.9 + age * 0.83, -0.79 + age * 0.83, grab);
      float edge = smoothstep(1.40 + abs(st) * 0.61, 0.07, abs(dd));
      o.x += strength * arc * edge;
      o.y += strength * dd * exp(-0.093 * dd * dd) * 1.44;
      o.z += strength * arc * smoothstep(2.4, 0.3, abs(dd - 2.6));
    }
  }
  return o;
}

// Compute dynamically lit shore pixel (rocks, moss, lantern, bark, veranda planks, canopy leaves)
vec3 evalShore(vec2 px, out float rockSunOut) {
  vec2 uv = (px + 0.5) / W;
  vec3 base = texture(uBedAlbedo, uv).rgb;
  vec3 mA = texture(uMasksA, uv).rgb;
  vec3 mB = texture(uMasksB, uv).rgb;
  float rEdge = mB.g;
  float kindCode = mB.b * 255.0;

  vec4 wind = airAt(px.x, px.y, uTime);
  vec2 move = uCanopyDrift * uLayerWind * uWindScale;

  vec3 col = base;
  rockSunOut = 0.0;

  if (kindCode > 240.0) {
    // Veranda wooden planks: move sun flecks along perspective wood grain
    vec2 sUv = (px + vec2(-1.95 * move.x, -0.303 * (1.95 * move.x) - 0.96 * move.y) + 0.5) / W;
    float patchS = texture(uMasksA, clamp(sUv, 0.0, 1.0)).r;
    float gap = 1.0 - texture(uCanopy, clamp((px + vec2(-22.0, -18.0)) / W, 0.0, 1.0)).a;
    float flare = patchS * (0.85 + 0.42 * gap + 0.18 * wind.z * uLayerWind);
    col = base + vec3(0.86, 0.66, 0.30) * flare * 0.68;
    rockSunOut = sat(flare * 0.85);
  } else if (rEdge > 0.01) {
    // Curved mossy shore stones, lantern, bark: project moving canopy gaps across rock surface
    float scale = (kindCode < 120.0) ? 2.15 : 1.35;
    vec2 shiftPx = px - vec2(move.x * scale, move.y * scale * 0.78);
    float open0 = texture(uMasksA, clamp((shiftPx + 0.5) / W, 0.0, 1.0)).r;
    float open1 = 0.5 * texture(uMasksA, clamp((shiftPx + vec2(0.8, -0.35) + 0.5) / W, 0.0, 1.0)).r
                + 0.5 * texture(uMasksA, clamp((shiftPx + vec2(-0.8, 0.35) + 0.5) / W, 0.0, 1.0)).r;
    float sunlight = 0.78 * open0 + 0.22 * open1;

    // Live canopy shadow modulation from moving maple leaves overhead
    vec2 covUv = clamp((px + vec2(-16.0, -38.0)) / W, 0.0, 1.0);
    float veil = texture(uCanopy, covUv).a;
    float exposure = mix(1.0, (1.06 + 0.22 * wind.z) * (1.0 - 0.42 * veil), uLayerWind);
    float beamlet = smoothstep(0.12, 0.62, sunlight);
    float sun = sat((sunlight + 0.10 * beamlet) * exposure);

    vec3 warm = vec3(161.0, 142.0, 67.0) / 255.0; // Granite
    if (kindCode > 75.0 && kindCode < 125.0) warm = vec3(163.0, 143.0, 23.0) / 255.0; // Moss
    else if (kindCode >= 125.0 && kindCode < 175.0) warm = vec3(123.0, 106.0, 75.0) / 255.0; // Lantern
    else if (kindCode >= 175.0) warm = vec3(134.0, 115.0, 42.0) / 255.0; // Bark

    vec3 litCol = base + warm * sun + vec3(13.0, 6.0, 0.0) / 255.0 * beamlet;
    col = mix(base, litCol, rEdge);
    float luma = dot(col, vec3(0.245, 0.64, 0.115));
    rockSunOut = sat((luma - 0.41) * 1.82) * rEdge;
  }

  // Composite wind-bent maple canopy & fern fronds on top
  vec4 leaf = texture(uCanopy, uv);
  col = mix(col, leaf.rgb, leaf.a);
  rockSunOut *= (1.0 - leaf.a);
  return col;
}

// 4-tap supersampled read of 640x640 koi FBO
vec4 sampleKoi(sampler2D tex, vec2 uv) {
  vec2 h = vec2(0.5 / 640.0);
  vec4 a = texture(tex, uv + vec2(-h.x, -h.y));
  vec4 b = texture(tex, uv + vec2( h.x, -h.y));
  vec4 c = texture(tex, uv + vec2(-h.x,  h.y));
  vec4 d = texture(tex, uv + vec2( h.x,  h.y));
  return (a + b + c + d) * 0.25;
}

// 5x5 tent-filtered translucent underwater shadow for fish
float sampleShadow(sampler2D tex, vec2 px, vec2 offPx) {
  float acc = 0.0;
  for (int v = -2; v <= 2; v++) {
    float wv = 3.0 - abs(float(v));
    for (int u = -2; u <= 2; u++) {
      float wu = 3.0 - abs(float(u));
      vec2 sUv = (px - offPx + vec2(float(u), float(v)) + 0.5) / W;
      if (sUv.x >= 0.0 && sUv.x <= 1.0 && sUv.y >= 0.0 && sUv.y <= 1.0) {
        acc += texture(tex, sUv).a * (wu * wv);
      }
    }
  }
  return acc / 81.0;
}

void main() {
  // Snap cleanly to 320x320 logical pixel center
  vec2 px = floor(vUv * W);
  vec2 uv = (px + 0.5) / W;

  vec3 staticCol = texture(uPondStill, uv).rgb;
  if (uRawStatic > 0.5 || (uWipeX >= 0.0 && vUv.x < uWipeX)) {
    fragColor = vec4(staticCol, 1.0);
    return;
  }

  vec3 mA = texture(uMasksA, uv).rgb;
  vec3 mB = texture(uMasksB, uv).rgb;
  float shoreDist = mB.r * 255.0; // 0 = land, >=1 = water distance + 1

  // LAND PIXEL
  if (shoreDist < 0.5) {
    float rs;
    vec3 land = evalShore(px, rs);
    // Subtle return light from water ripples on lower stone edge
    if (uLayerWakes > 0.5 && px.x > 8.0 && px.x < 234.0) {
      vec4 wBelow = texture(uWaveTex, clamp((px + vec2(0.0, 9.0)) / W, 0.0, 1.0));
      float ang = (wBelow.g - 0.5) * 1.2 + (wBelow.b - 0.5) * 2.0;
      float pk = smoothstep(0.02, 0.14, ang) * uWakeScale;
      land += vec3(0.16, 0.18, 0.07) * pk * (1.0 - texture(uCanopy, uv).a) * 0.45;
    }
    fragColor = vec4(clamp(land, 0.0, 1.0), 1.0);
    return;
  }

  // WATER PIXEL
  float d = shoreDist - 1.0;
  vec4 wind = airAt(px.x, 175.0, uTime);
  vec2 move = uCanopyDrift * uLayerWind * uWindScale;

  // 1. Surface height & slope from 120Hz coupled wave field + long wind waves + leaf impact ripples
  vec4 wDat = texture(uWaveTex, uv);
  float hWave = (wDat.r - 0.5) * 2.2 * uLayerWakes * uWakeScale;
  float fx = (wDat.g - 0.5) * 0.42 * uLayerWakes * uWakeScale;
  float fyW = (wDat.b - 0.5) * 0.42 * uLayerWakes * uWakeScale;
  float wakeMag = wDat.a * uLayerWakes * uWakeScale;

  float windAmp = (0.53 + 0.64 * wind.x) * mix(0.25, 1.0, uLayerWind);
  float lf = uPhase * 4.0 + 0.136 * px.x + 0.196 * px.y + 0.62 * sin(0.081 * px.y + uPhase * 2.0);
  float sw = 0.064 * px.x + 0.43 * px.y + uPhase * 6.0 + 0.83 * sin(0.11 * px.x + 2.0 * uPhase);
  float fine = 0.166 * px.x - 0.37 * px.y + uPhase * 5.0;
  float windZ = windAmp * (0.081 * sin(lf) + 0.030 * sin(sw) + 0.018 * cos(fine)) * smoothstep(0.0, 7.0, d);

  float sx = fx + windAmp * (0.011 * cos(lf) + 0.002 * cos(sw) - 0.003 * sin(fine)) * smoothstep(0.0, 7.0, d);
  float sy = fyW + windAmp * (0.016 * cos(lf) + 0.013 * cos(sw) + 0.006 * sin(fine)) * smoothstep(0.0, 7.0, d);

  vec3 rip = evalRipples(px.x, px.y);
  // Subtle slope push from leaf impact ripples
  if (abs(rip.y) > 0.001) {
    sx -= rip.y * 0.012;
    sy -= rip.y * 0.018;
  }
  float zSurf = windZ + hWave;
  float grad = length(vec2(sx, sy));

  // 2. Underwater stone bed + Layer 2 dappled sunlight & Voronoi caustics
  vec3 bedCol = texture(uBedAlbedo, uv).rgb;
  vec3 col = bedCol;
  float causticFlux = 1.0;
  float sunAmt = 0.0;

  if (uLayerCaustics > 0.5) {
    float ax = px.x - 2.7 * move.x;
    float ay = px.y - 1.6 * move.y;
    float pool = 0.92 * gauss2((ax - 222.0 + 0.95 * (ay - 272.0)) / 92.0, (ay - 273.0) / 31.0)
               + 0.78 * gauss2((ax - 281.0) / 62.0, (ay - 303.0) / 35.0);
    float path = gauss2((px.x - 149.0 + 0.95 * (px.y - 173.0)) / 81.0, (px.y - 175.0) / 33.0);
    float mobile = gauss2((px.x - 170.0 + 0.59 * (px.y - 192.0)) / 46.0, (px.y - 191.0) / 35.0);
    float bLeft = gauss2((px.x - 52.0 + 0.9 * (px.y - 215.0)) / 72.0, (px.y - 208.0) / 41.0);
    float depth = smoothstep(7.0, 46.0, d);
    float high = mA.r;

    // Sample original pond-still dappled sunlight window shifted by canopy wind + wave refraction
    vec2 sunUv = clamp((px + vec2(3.0 - 2.1 * move.x - sx * 22.0, 6.0 - 1.7 * move.y - sy * 18.0)) / W, 0.0, 1.0);
    vec3 ps = texture(uPondStill, sunUv).rgb;
    vec3 bs = texture(uBedAlbedo, sunUv).rgb;
    float padS = texture(uMasksA, sunUv).g;
    float catchment = smoothstep(172.0, 144.0, abs(px.x - 114.0)) * smoothstep(111.0, 126.0, px.y)
                    * smoothstep(244.0, 219.0, px.y) * smoothstep(232.0, 212.0, px.x);
    sunAmt = smoothstep(0.05, 0.62, (ps.g - bs.g) + 0.21 * (ps.r - bs.r)) * catchment * (1.0 - padS);

    // Local caustic convergence from surface slope & curvature (crisp wave filaments, zero flat bloom!)
    float curV = (sx * 16.0 - sy * 14.0) + 0.35 * sin(px.x * 0.25 + px.y * 0.25 + zSurf * 7.0) * wakeMag;
    float divS = clamp(1.0 + curV + zSurf * 0.28, 0.45, 2.05);
    causticFlux = mix(1.0, divS, smoothstep(4.0, 20.0, d));
    float mid = smoothstep(0.47, 1.45, causticFlux);
    float gain = (0.13 + path * 0.67 + mobile * 0.35 + 0.42 * bLeft + 0.68 * pool) * depth;
    float hot = smoothstep(1.22, 2.05, causticFlux) * gain * 0.72;

    float mWave = pool * (0.72 + 0.19 * sin(0.081 * ax + 0.19 * ay + 4.0 * sx) + 0.16 * wind.w + 0.13 * cos(0.24 * ax + 13.0 * sy));
    float lattice = sat(smoothstep(0.12, 0.93, mWave) + 0.17 * mobile + 0.21 * path + 0.18 * sunAmt + 0.10 * bLeft);
    float beam = 0.0;
    if (lattice > 0.04) {
      float rayX = px.x - 36.0 * sx - move.x * 1.94;
      float rayY = px.y - 32.0 * sy - move.y * 1.54;
      beam = webCell(rayX, rayY, uPhase + 0.16 * move.y) * lattice * (0.57 + 0.49 * mid + 0.33 * hot);
    }

    float bedLight = smoothstep(0.26, 0.66, bedCol.g);
    col = bedCol * (0.988 + 0.32 * gain * (mid - 0.62));
    col += vec3(6.0, 12.0, 10.0) / 255.0 * (depth * (0.4 + high));
    col += vec3(14.0, 17.0, 7.0) / 255.0 * (pool * bedLight + mobile * 0.43);
    col += vec3(19.0, 23.0, 7.0) / 255.0 * sat(0.24 * path + 0.14 * bLeft + 0.14 * high + sunAmt * 0.61);
    float warm = sat(pow(max(0.0, sunAmt) * 1.1, 1.14) * (0.99 + 0.16 * wind.z));
    col += vec3(214.0, 124.0, 39.0) / 255.0 * warm;
    col += vec3(236.0, 151.0, 49.0) / 255.0 * (hot * 0.82);
    col += vec3(240.0, 145.0, 43.0) / 255.0 * (beam * (0.49 + 0.42 * bedLight));
  }

  // 3. Layer 3: Depth-Offset Translucent Shadows & 3D Articulated Koi
  float fishAlpha = 0.0;
  if (uLayerKoi > 0.5) {
    // Slight water refraction of fish & shadows
    float refR = 7.5 * smoothstep(2.0, 12.0, d) / sqrt(1.0 + 44.0 * grad * grad);
    vec2 refrPx = px - vec2(sx * refR, sy * refR * 0.9 + zSurf * 0.3);
    vec2 refrUv = clamp((refrPx + 0.5) / W, 0.0, 1.0);

    if (uLayerShadows > 0.5 && uShadowOpacity > 0.005) {
      float shHero = sampleShadow(uKoiHero, refrPx, vec2(8.0, 21.0) * uShadowDepth) * uShadowOpacity;
      float shSmall = sampleShadow(uKoiSmall, refrPx, vec2(4.0, 12.0) * uShadowDepth) * (uShadowOpacity * 0.84);
      float sh = max(shHero, shSmall);
      col = mix(col, vec3(0.0, 26.0 / 255.0, 38.0 / 255.0), sat(sh));
    }

    vec4 smallF = sampleKoi(uKoiSmall, refrUv);
    vec4 heroF = sampleKoi(uKoiHero, refrUv);

    if (smallF.a > 0.005) {
      vec3 fc = smallF.rgb / max(smallF.a, 0.001);
      float glow = sat(0.45 * sunAmt + 0.35 * smoothstep(1.05, 1.85, causticFlux));
      fc = fc * (0.94 + 0.09 * glow) + vec3(26.0, 25.0, 16.0) / 255.0 * glow * 0.7;
      fc = mix(fc, vec3(9.0, 115.0, 126.0) / 255.0, 0.072);
      col = mix(col, fc, smallF.a);
      fishAlpha = max(fishAlpha, smallF.a);
    }
    if (heroF.a > 0.005) {
      vec3 fc = heroF.rgb / max(heroF.a, 0.001);
      float glow = sat(0.51 * sunAmt + 0.45 * smoothstep(1.08, 1.85, causticFlux));
      fc = fc * (0.97 + 0.07 * glow) + vec3(28.0, 27.0, 17.0) / 255.0 * glow * 0.85;
      fc = mix(fc, vec3(9.0, 115.0, 126.0) / 255.0, 0.012);
      col = mix(col, fc, heroF.a);
      fishAlpha = max(fishAlpha, heroF.a);
    }
  }

  // 4. Layer 4: Live Shore/Maple/Veranda Reflections + 120Hz Water Wake Specular Glints
  if (uLayerRefl > 0.5) {
    float zeta = smoothstep(0.0, 12.0, d);
    float w1 = sin(0.061 * px.x + 0.77 * px.y + uPhase * 3.0) + 0.53 * sin(0.024 * px.x + 1.84 * px.y - uPhase * 2.0);
    float bend = (0.46 + 0.32 * wind.x) * w1;
    float scroll = zSurf * 2.7 + sx * 29.0 + sy * 38.0;
    float strip = sin(0.028 * px.x + 1.79 * px.y + scroll + wind.y * 1.3);
    float wiggleXY = (0.70 + 0.46 * wind.x + 0.65 * wakeMag) * strip;

    float leafZone = smoothstep(282.0, 239.0, px.x) * smoothstep(15.0, 27.0, d);
    float offX = (bend + wiggleXY + 64.0 * sx + 29.0 * sy + rip.y * 0.34) * zeta - 1.54 * move.x * leafZone;
    float offY = (0.34 * bend + 0.17 * strip + 28.0 * sy - zSurf * 1.33) * zeta + 0.84 * move.y * leafZone;

    vec2 rPx = px + vec2(mix(offX, round(offX), 0.38), mix(offY, round(offY), 0.38));
    vec2 rUv = clamp((rPx + 0.5) / W, 0.0, 1.0);
    float rDist = texture(uMasksB, rUv).r * 255.0;
    float rMask = texture(uMasksA, rUv).b * (1.0 - 0.90 * fishAlpha) * (1.0 - texture(uMasksA, rUv).g);

    if (rMask > 0.002 && rDist > 0.5) {
      vec3 reflCol = texture(uPondStill, rUv).rgb;

      // Live golden stone reflection coupled directly to moving shore rock illumination!
      float face = smoothstep(4.0, 22.0, px.x) * smoothstep(235.0, 223.0, px.x) * smoothstep(32.0, 10.0, d);
      if (face > 0.01 && uLayerWind > 0.5) {
        float srcY = max(20.0, px.y - 2.0 - d * 2.05);
        float rockLit;
        vec3 litStone = evalShore(vec2(px.x, srcY), rockLit);
        float oldGold = smoothstep(0.15, 0.48, reflCol.r) * smoothstep(0.49, 0.87, reflCol.g / (0.01 + reflCol.r));
        reflCol = mix(reflCol, vec3(18.0, 63.0, 51.0) / 255.0, sat(face * oldGold * 1.45));
        float row = 0.5 + 0.5 * sin(px.y * 2.69 + px.x * 0.043 + (sy * 18.0 + sx * 12.0) * 2.1 + uPhase * 2.0 + zSurf * 3.5);
        float broken = 0.20 + 0.85 * smoothstep(0.21, 0.90, row);
        reflCol += vec3(227.0, 159.0, 61.0) / 255.0 * (face * rockLit * broken * 1.15);
      }

      float seam = smoothstep(2.0, 10.0, d) * smoothstep(42.0, 27.0, d);
      reflCol *= (1.0 - 0.18 * seam * smoothstep(0.52, 1.05, -strip + 0.16 * wakeMag));
      float rFinal = rMask * mix(0.985, 0.891, smoothstep(0.0, 34.0, d));
      col = mix(col, reflCol, rFinal);
    }

    // Specular crest sparkles driven by wakes & wind ripples
    float sp = sx * 0.48 + sy * 0.88;
    float osc = sin(0.79 * px.y + 0.067 * px.x + zSurf * 4.8 + uPhase * 3.0) + 0.36 * sin(0.59 * px.x - 0.32 * px.y + uPhase * 4.0);
    float nearSun = gauss2((px.x + 1.07 * px.y - 322.0) / 73.0, (px.y - 150.0) / 71.0);
    float aperture = sat(0.19 + 0.28 * nearSun + 0.86 * sunAmt + 0.23 * mA.r + 0.37 * rMask);
    float slopeM = smoothstep(0.012, 0.048, grad);
    float flash = smoothstep(0.012, 0.035, sp) * smoothstep(0.068, 0.036, sp);
    float crest = smoothstep(0.014, 0.038, -sp) * smoothstep(0.064, 0.040, -sp);
    float frags = 0.45 * sin(0.48 * px.x + 0.72 * px.y + 2.0 * zSurf + 2.0 * uPhase) + 0.55 * cos(0.18 * px.x - 0.87 * px.y - 2.0 * uPhase);
    float wig = 0.22 + 0.65 * smoothstep(-0.21, 0.54, frags + 0.36 * osc);
    float shine = (flash + 0.74 * crest) * slopeM * (0.42 + 0.62 * wakeMag) * wig;
    float lit = shine * (0.30 + 0.95 * aperture) + smoothstep(0.35, 1.04, osc) * smoothstep(0.015, 0.034, sp) * aperture * 0.44;
    lit += 0.70 * smoothstep(0.60, 1.26, osc) * smoothstep(0.010, 0.026, sp) * sunAmt;
    float cool = 0.23 * wakeMag * smoothstep(0.014, 0.063, -sp);
    float vis = smoothstep(1.0, 8.0, d) * (1.0 - 0.68 * fishAlpha);
    vec3 spark = mix(vec3(139.0, 233.0, 222.0) / 255.0, vec3(255.0, 248.0, 172.0) / 255.0, sat(1.16 * aperture));
    col = col * (1.0 - cool * vis);
    col = mix(col, spark, sat(lit * vis));
  }

  // 5. Layer 5: Floating Bobbing Lily Pads & Water Lilies (Occluding Koi Tails!)
  if (uLayerPads > 0.5) {
    vec4 gPad = airAt(px.x, px.y, uTime - 0.18);
    vec2 padShift = vec2(-1.45 * gPad.y - 4.5 * sx, 0.78 * gPad.z - 2.8 * sy) * mix(0.0, 1.0, uLayerWind);
    vec2 pUv = clamp((px - padShift + 0.5) / W, 0.0, 1.0);
    float padA = texture(uMasksA, pUv).g;
    // Soft underwater leaf shadow offset behind pad
    vec2 shUv1 = clamp((px - padShift - vec2(3.0, 6.0) + 0.5) / W, 0.0, 1.0);
    vec2 shUv2 = clamp((px - padShift - vec2(2.0, 4.0) + 0.5) / W, 0.0, 1.0);
    float padSh = (texture(uMasksA, shUv1).g * 0.60 + texture(uMasksA, shUv2).g * 0.40) * 0.38;
    col = mix(col, vec3(0.0, 42.0 / 255.0, 45.0 / 255.0), padSh);

    if (padA > 0.01) {
      vec3 padCol = texture(uPondStill, pUv).rgb;
      float catchL = smoothstep(0.33, 0.87, padCol.r) * (0.10 * wind.z + 0.12 * (causticFlux - 1.0));
      padCol *= (1.0 + catchL);
      col = mix(col, padCol, padA);
    }
  }

  // 6. Layer 5b: Impact Ripples & Procedural 7-Lobed Falling/Floating Maple Leaves
  if (uLayerLeaves > 0.5) {
    if (rip.x + rip.z > 0.001) {
      float b = sat(rip.x * 1.14);
      float warm = sat(0.5 + 0.47 * sin(0.084 * px.x + 0.21 * px.y + uPhase * 3.0));
      vec3 rCol = mix(vec3(144.0, 228.0, 206.0) / 255.0, vec3(255.0, 249.0, 167.0) / 255.0, warm);
      col = mix(col * (1.0 - 0.29 * rip.z), rCol, b);
    }
    // Soft shadow under floating maple leaf
    vec4 lfSh = texture(uLeafFBO, clamp((px - vec2(2.0, 3.0) + 0.5) / W, 0.0, 1.0));
    if (lfSh.a > 0.01) {
      col *= (1.0 - 0.34 * lfSh.a);
    }
    vec4 lf = texture(uLeafFBO, uv);
    if (lf.a > 0.01) {
      vec3 lCol = lf.rgb / max(lf.a, 0.001);
      col = mix(col, lCol, lf.a);
    }
  }

  fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
