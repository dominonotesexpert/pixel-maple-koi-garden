# Koi Beneath the Maple — 1 Static Pixel PNG → 60FPS Living Pond (WebGL2 + C++17)

Bring a single static `320×320` pixel-art courtyard pond illustration to life at a locked **60 FPS** with **zero game engine**, **zero hand-drawn sprite sheets**, and **zero AI-video pixel melt** — featuring procedural 3D articulated Kohaku koi rasterized onto the pixel grid, a **120Hz coupled 2D wave heightfield**, wind-driven rock sunlight & live golden reflections, depth-offset underwater shadows, and falling crimson maple leaves with broken elliptical ripples.

![Before Static PNG vs After Live 60FPS Wipe](media/wipe-preview.gif)

## Live Interactive Browser Playground (Zero Install)

- **Play Online (GitHub Pages):** https://dominonotesexpert.github.io/pixel-maple-koi-garden/
- **Offline Single-File Build:** Download and open [`index.html`](index.html) directly in any WebGL2 browser — all 6 lossless `320×320` GPU plates are embedded inline (`~699 KB` total).
- **Interactive features:**
  - **Wipe Slider mode:** Drag horizontally across the pond (or enable **Auto Wipe**) to compare **Before (Static PNG)** vs **After (Live 60FPS)** pixel-for-pixel.
  - **Stir Water mode:** Click or drag directly across the pond to inject real impulses into the live **120Hz 2D wave grid**, bending bottom caustics and fracturing maple reflections.
  - **Drop Leaf mode:** Tap anywhere on the water (or press `L`) to drop extra procedural 7-lobed maple leaves that spiral down and launch double elliptical ripples.
  - **Step Build-Up (`0`–`5`) & Individual Layer Toggles:** Strip the pond back to bare stones and toggle every pass independently — including live **Fish Shadows On/Off** and **Fish Wakes On/Off** A/B proofs.
  - **Live Parameter Sliders:** Scrub **Shadow Depth Offset (`+0 → +32 px`)**, **Shadow Opacity (`0% → 90%`)**, **Wind Gust Strength**, **Water Wake Strength**, and **Animation Speed** in real time.
  - **1-Click Copy GLSL Shader:** Grab the full `320×320` fragment pass straight from the browser.

## 5 Coupled Passes (Portable to Godot, Unity & WebGL)

![6-Step Visual Breakdown](media/six-steps.png)

| Pass | Layer | Key Technique |
|---|---|---|
| **01** | **Wind & Dynamic Shore Light** | Separates baked direct sunlight from mossy rocks, stone lantern, tree bark, and veranda planks. A travelling wind front bends 38 maple/fern sprigs and re-projects moving sunbeams onto curved stones; water reflections sample those live lit stones (`rock ↔ reflection` horizontal correlation `0.102 → 0.899`, rock highlight sweep `0.77 → 8.50` logical px). |
| **02** | **Sun Shafts & Voronoi Caustics** | Projects wind-drifted dappled sunlight onto the submerged stone bed, bent by local water surface slope and overlaid with an animated perspective Voronoi caustic lattice. |
| **03** | **3D Koi & Depth-Offset Shadows** | Three procedural 3D Kohaku koi along 161-segment spines (16-knot closed Catmull-Rom curves) with forked tails, independent pectoral/pelvic/dorsal fins, scales, and barbels — supersampled and resolved directly onto the `320×320` grid. Live fish silhouettes project onto the bottom stones (`+8, +21 px` at `55%` deep-teal peak opacity on the hero koi; `46%` on smaller koi) through a `5×5` kernel so stone crevices remain visible underneath. |
| **04** | **120Hz Wave Grid & Reflections** | A damped 2D wave heightfield steps at `120 Hz` (2 substeps per 60fps frame). Koi snouts, pectoral fins, and lateral tail velocities inject pressure impulses; surface gradients refract underwater fish, fracture shore/maple/shoji reflections, and spark directional crest glints. Running one full invisible warm-up lap (`480` frames) before recording frame `0` guarantees a seamless 8-second loop. |
| **05** | **Lily Pads & Falling Maple Leaf** | Floating lily pads and lotuses bob from the shared wind field and local water slope and render after the water pass so koi tails slip naturally underneath. A procedural 7-lobed crimson maple leaf detaches from the canopy, touches down at `1.77s`, launches two broken elliptical ripples, and drifts out before loop close. |

## Build the Standalone C++17 Reference Renderer (`cpp/koi.cpp`)

The original 1,249-line standalone C++17 renderer (standard library + `<thread>`, zero external rendering libraries) renders the exact 480-frame (`8.0s @ 60fps`) 7-stage raw RGB sequences:

```bash
mkdir -p repo/build frames/qa
ffmpeg -y -i assets/pond-still.png -vf 'scale=320:320:flags=lanczos' -pix_fmt rgb24 -f rawvideo repo/build/pond-still.rgb
ffmpeg -y -i assets/stonebed.png   -vf 'scale=320:320:flags=lanczos' -pix_fmt rgb24 -f rawvideo repo/build/stonebed.rgb
clang++ -O3 -std=c++17 -ffast-math -pthread cpp/koi.cpp -o repo/build/koi
./repo/build/koi
```

Encode `stage6.rgb` to a crisp `1280×1280 @ 60fps` MP4:

```bash
ffmpeg -y -f rawvideo -pix_fmt rgb24 -s 320x320 -framerate 60 -i repo/build/stage6.rgb \
  -vf 'scale=1280:1280:flags=neighbor' -an -c:v libx264 -crf 15 -pix_fmt yuv420p -movflags +faststart \
  maple-koi-loop-8s.mp4
```

## Repository Structure

```text
.
├── index.html                  # Self-contained offline WebGL2 interactive playground (GitHub Pages)
├── shaders/
│   └── koi_pond.frag           # Complete 5-layer WebGL2 GLSL fragment shader
├── cpp/
│   └── koi.cpp                 # Original 1,249-line standalone C++17 reference renderer
├── assets/
│   ├── pond-still.png          # 320×320 clean static pond input plate
│   └── stonebed.png            # 320×320 submerged stone bed plate
├── media/
│   ├── wipe-preview.gif        # Animated Before/After wipe preview
│   ├── wipe-cover.jpg          # Split-screen cover image
│   └── six-steps.png           # 6-stage breakdown cheatsheet
└── LICENSE                     # MIT
```

## License

MIT — free to study, remix, and ship in personal or commercial games.
