// Maple light. Original 8 s, 320-square pixel scene. All time-dependent terms periodic.
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <atomic>
#include <thread>
#include <cstring>
using namespace std;
constexpr int W=320,N=W*W,S=3,D=W*S,FR=480;
constexpr float tau=6.28318530718f,fy=.858f, fz=.514f;
float sq(float x){return x*x;}
float sat(float x){return min(1.f,max(0.f,x));}
float smooth(float a,float b,float x){float q=sat((x-a)/(b-a));return q*q*(3-2*q);}
float frac(float x){return x-floor(x);}
float randomXY(int x,int y){uint32_t a=uint32_t(x)*1619u+uint32_t(y)*313371u+16387u;
 a^=(a>>16);a*=0x7feb352du;a^=a>>15;a*=0x846ca68bu;a^=a>>16;return (a%65536)/65536.f;}
struct C{
 float r=0,g=0,b=0;
 C operator+(C a)const{return {r+a.r,g+a.g,b+a.b};}
 C operator-(C a)const{return {r-a.r,g-a.g,b-a.b};}
 C operator*(float f)const{return {r*f,g*f,b*f};}
};
template<typename T>T mix(T a,T b,float f){return a+(b-a)*f;}
struct V{
 float x=0,y=0,z=0;
 V operator+(V a)const{return {x+a.x,y+a.y,z+a.z};}
 V operator-(V a)const{return {x-a.x,y-a.y,z-a.z};}
 V operator*(float f)const{return {x*f,y*f,z*f};}
 V side()const{return {-y,x,0};}
 float len()const{return sqrtf(x*x+y*y+z*z);}
 V unit()const{return *this*(1.f/max(.0001f,len()));}
 V rot(float a)const{return {x*cosf(a)-y*sinf(a),x*sinf(a)+y*cosf(a),z};}
 V screen()const{return {x,y*fy-z*fz,y*fz+z*fy};}
};
float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
float cross(V a,V b){return a.x*b.y-a.y*b.x;}
V up={0,0,1};
struct Pixel{uint8_t r,g,b;};
using Frame=array<Pixel,N>;
using Plate=array<C,N>;
using Mask=array<float,N>;
using Takes=array<Frame,7>;
uint8_t rgbByte(float x){return static_cast<uint8_t>(max(0.f,min(255.f,x+.5f)));}
Pixel toRGB(C c){return {rgbByte(c.r),rgbByte(c.g),rgbByte(c.b)};}
void saveFrame(Frame& a,const Plate& p){for(int i=0;i<N;i++)a[i]=toRGB(p[i]);}
int at(int x,int y){return min(W-1,max(0,y))*W+min(W-1,max(0,x));}
template<typename A>auto sample(const A& p,float x,float y){
 int a=floor(x),b=floor(y); float u=x-a,v=y-b;
 return mix(mix(p[at(a,b)],p[at(a+1,b)],u),mix(p[at(a,b+1)],p[at(a+1,b+1)],u),v);
}
void readRGB(Plate& p,const char *name){FILE*f=fopen(name,"rb");if(!f){perror(name);exit(1);}
 for(auto &c:p){Pixel q;if(fread(&q,3,1,f)!=1)exit(2); c={float(q.r),float(q.g),float(q.b)};} fclose(f);}
Plate bed,pond;Mask pads, refl, lightMask, shoreDist;
int edge[W];
constexpr int K=16;
V course[3][K]={
 {{219,174},{200,184},{181,197},{163,210},{144,225},{120,241},{91,248},{66,235},{58,206},{74,180},{103,162},{141,142},{182,123},{225,119},{263,142},{247,161}},
 {{95,278},{63,261},{45,229},{49,194},{68,165},{101,149},{131,141},{163,131},{194,120},{229,112},{263,111},{285,131},{271,167},{232,209},{174,248},{136,267}},
 {{134,138},{163,121},{193,108},{229,102},{255,109},{261,129},{239,149},{208,166},{180,183},{153,201},{124,219},{96,225},{74,211},{72,189},{87,168},{109,151}}
};
float lens[3]={141,73,71}, offsets[3]={0,.22f,-.04f};
V path(int fish,float t){
 float h=frac((t+offsets[fish])*.125f)*K;
 int j=int(h);float f=h-j;
 auto p=[&](int i){return course[fish][(j+K+i)%K];};
 V a=p(-1),b=p(0),c=p(1),d=p(2);
 V q=b+((c-a)+((a*2-b*5+c*4-d)+(b*3-a-c*3+d)*f)*f)*(.5f*f);
 q.y/=fy; return q;
}
V tangent(int fish,float t){return (path(fish,t+.075f)-path(fish,t-.075f)).unit();}
struct Mark{int fish;float z,alpha;C c;};
struct Point{V pos;C col;float a=1;};
struct Layer{
 vector<Mark> v; int left,top,right,bottom,id;
 Layer():v(D*D){}
 void reset(int i){left=top=D;right=bottom=0;id=i;fill(v.begin(),v.end(),Mark{-1,-10000,0,{}});}
 void tri(Point a,Point b,Point c){
  V p=a.pos.screen()*S,q=b.pos.screen()*S,r=c.pos.screen()*S;
  float det=cross(q-p,r-p); if(fabs(det)<.001f)return;
  int x1=max(0,(int)floor(min({p.x,q.x,r.x}))),x2=min(D-1,int(max({p.x,q.x,r.x})));
  int y1=max(0,(int)floor(min({p.y,q.y,r.y}))),y2=min(D-1,int(max({p.y,q.y,r.y})));
  left=min(left,x1);right=max(right,x2);top=min(top,y1);bottom=max(bottom,y2);
  for(int y=y1;y<=y2;y++)for(int x=x1;x<=x2;x++){
   V s={x+.5f-p.x,y+.5f-p.y};
   float k=cross(s,r-p)/det,l=cross(q-p,s)/det,m=1-k-l;
   if(min({k,l,m})<-.0001f)continue;
   float z=p.z*m+q.z*k+r.z*l; auto &u=v[y*D+x];if(z<u.z)continue;
   u={id,z,a.a*m+b.a*k+c.a*l,a.col*m+b.col*k+c.col*l};
  }
 }
 template<class F> void surface(int n,int m,F point){
  vector<Point>last(m+1),cur(m+1);
  for(int i=0;i<=n;i++){
   for(int j=0;j<=m;j++)cur[j]=point(float(i)/n,float(j)/m);
   if(i)for(int j=1;j<=m;j++){
    tri(last[j-1],last[j],cur[j]);tri(cur[j],cur[j-1],last[j-1]);
   }
   swap(last,cur);
  }
 }
 void line(V a,V b,float w,float w2,C col,float alpha=1){
  V lateral=(b-a).side().unit();
  Point p{a-lateral*w,col,alpha},q{a+lateral*w,col,alpha},r{b+lateral*w2,col,alpha},s{b-lateral*w2,col,alpha};
  tri(p,q,r);tri(p,r,s);
 }
 void eye(V p,float r,C col){
  surface(8,12,[&](float a,float b){
   a=(a-.5f)*tau*.5f;b*=tau;
   return Point{p+V{cosf(a)*cosf(b),cosf(a)*sinf(b),sinf(a)}*r,col,1};
  });
 }
};
float profile(float u){
 constexpr float knots[][2]={{0,.04},{.009,.276},{.021,.46},{.045,.64},{.078,.77},{.125,.88},{.193,1},{.29,1.044},{.37,1},{.51,.85},{.59,.66},{.68,.46},{.761,.24},{.8,.185},{.83,.21},{.841,.02}};
 for(int j=1;j<16;j++)if(u<=knots[j][0])return mix(knots[j-1][1],knots[j][1],(u-knots[j-1][0])/(knots[j][0]-knots[j-1][0]));
 return .02;
}
float oval(float a,float b){return a*a+b*b;}
float hiSpot(int id,float s,float v){
 // Painted Kohaku markings in fish coordinates. The three backs have distinct patterns.
 auto dot=[&](float x,float y,float a,float b){return oval((s-x)/a,(v-y)/b);};
 if(id==1)return min({dot(.115f,0,.079f,.70f),dot(.22f,.33f,.083f,.51f),dot(.407f,-.19f,.119f,.88f),dot(.506f,.42f,.055f,.43f),dot(.69f,.07f,.093f,.59f)});
 if(id==2)return min({dot(.129f,-.12f,.1f,.73f),dot(.367f,.03f,.079f,.78f),dot(.49f,.31f,.095f,.63f),dot(.668f,-.19f,.06f,.6f)});
 return min({dot(.123f,-.06f,.087f,.70f),dot(.178f,.12f,.052f,.42f),dot(.29f,.42f,.06f,.48f),dot(.344f,-.14f,.087f,.82f),dot(.383f,-.56f,.048f,.38f),dot(.535f,-.16f,.072f,.72f),dot(.588f,.26f,.065f,.73f),dot(.694f,-.33f,.034f,.32f),dot(.766f,-.10f,.048f,.83f)});
}

struct Rig{
 V p[161],dir[161];float L,R,phase,sec; int id;
 V origin(float u)const{float f=u*160;int i=min((int)f,159);return mix(p[i],p[i+1],f-i);}
 V normal(float u)const{return dir[min(160,(int)roundf(u*160))].side();}
 void pose(int fish,float t){
  id=fish;sec=t;L=lens[id];R=L*(id==0?.083f:.080f);
  phase=tau*((10+id)*t/8+.047f*sinf(tau*t*.5f)+id*.31f+.03f);
  const int base=34;
  p[base]=path(id,t);float gt=t;
  V front=tangent(id,t);
  for(int j=0;j<=160;j++){
   float u=j/160.f,w=smooth(.2f,.9f,u);
   if(j>base)gt-=L/160.f*(.34f+.55f*smooth(.28f,.61f,u))/max(24.f,(path(id,gt+.04)-path(id,gt-.04)).len()/.08f);
   float swing=.061f+.081f*smooth(.25f,.57f,u)+.39f*w*w;
   float yaw=swing*sinf(phase-tau*(u*.97f+.11f*u*u))+.047f*sinf(phase+.3f);
   dir[j]=(j<=base?front:tangent(id,gt)).rot(yaw)*(-1);
  }
  for(int j=base+1;j<=160;j++){
   V prev=p[j-1];
   // Let the tail follow the inside of a turn as its clearance narrows.
   float room=prev.y*fy-(114.f-.149f*prev.x);
   float ease=smooth(47,11,room)*smooth(.28f,.72f,j/160.f)*smooth(.1f,-.5f,dir[j].y);
   dir[j]=dir[j].rot((dir[j].x<0?-1.f:1.f)*.93f*ease);
   p[j]=prev+(dir[j]+dir[j-1])*(L/320);
  }
  for(int j=base-1;j>=0;j--)p[j]=p[j+1]-(dir[j]+dir[j+1])*(L/320);
 }
 void draw(Layer& out){
  out.reset(id);
  // Forked caudal, flexible fin rays connect peduncle to both lobes.
  for(float sign:{-1.f,1.f})out.surface(25,27,[&](float t,float v){
   float len=.099f+.121f*powf(v,.76f)-.02f*powf(v,8);
   float u=.804f+t*len;
   float width=(.12f+.82f*powf(t,1.18f))*(v-.02f)+.09f*t*v;
   float ray=powf(.5f+.5f*cosf(v*tau*5),4);
   V pos=origin(u)+normal(u)*(width*R*sign)+up*(R*(.1f+.23f*sinf(phase-4*u)*t*v*sign));
   C col=mix(C{246,221,193},C{186,207,219},t)+C{41,40,29}*(ray*.98f+(v>.95f?.85f:0));
   return Point{pos,col,.88f-.28f*t+.18f*ray};
  });
  // Paired pectoral and pelvic fins open and close independently.
  for(float sign:{-1.f,1.f})for(int kind=0;kind<2;kind++){
   float root=kind?.552f:.218f;float flap=sinf(phase*1.f+sign*.94f+kind*1.3f);
   V o=origin(root),side=normal(root)*sign;
   float ext=kind?.71:1;
   out.surface(22,28,[&](float t,float f){
    float len=1-.26f*powf(f,3)-.19f*powf(1-f,5);
    float v=.56f+ext*(1.78f-.95f*f+.13f*flap)*t*len;
    float u=.22f*f+ext*(.66f+1.54f*f-.13f*flap)*t*len;
    float ray=powf(.5f+.5f*cosf(tau*(f*6.2f+.11f*t)),4);
    V pos=o+side*(v*R)+dir[int(root*160)]*(u*R)+up*(R*(-.25f+t*ext*(.32f*flap-.08f-.29f*f)));
    C c=mix(C{232,194,163},C{200,219,224},t)+C{48,37,35}*(ray+(f<.07f||t>.94f?.69f:0.f));
    return Point{pos,c,.87f-.22f*t+.14f*ray};
   });
  }
  // 3-D tapered body, with scale rows and markings attached to its skin.
  out.surface(186,78,[&](float a,float b){
   float u=a*.841f,theta=tau*(b-.5f),v=sinf(theta),z=cosf(theta),rad=profile(u)*R;
   V side=normal(u);V n=side*v+up*z;V pos=origin(u)+side*(rad*v)+up*(z*rad*.82f);
   float lam=dot(n,V{.37f,-.41f,.84f});
   float sideView=dot(n,V{0,fz,fy});
   float l=sat(.51f*lam+.24f*sideView+.28f);
   float row=theta*4.25f,e=frac(row)-.5f;
   float cell=u*31+.50f*(int(floorf(row+20))%2)-.82f*e*e;
   float tooth=frac(cell),noise=randomXY(int(floorf(cell)),int(floorf(row))+36);
   float sf=smooth(.159f,.218f,u)*smooth(.81f,.686f,u);
   float spot=hiSpot(id,u,v)+sf*(noise-.5f)*.49f+.09f*sinf(73*u+v*6);
   bool red=(spot<1 && z>-.06f);
   C shade=red?C{122,35,42}:C{81,124,141},mid=red?C{223,34,22}:C{228,202,183},hi=red?C{255,63,29}:C{255,252,239};
   float tone=floor(l*6.8f+.14f)/6.f;
   C c=mix(mix(shade,mid,smooth(.03f,.59f,tone)),hi,smooth(.5f,.95f,tone));
   if(u>.16f&&u<.21f&&abs(theta)>.88f&&fabsf(u-.171f-.022f*fabsf(v))<.006f)c=c*.74f;
   float sc=sf*((tooth<.18f?23.f:(tooth>.819f?-37.f:0))+(noise-.5f)*24);
   c=c+C{sc,sc,sc*.88f};
   if(l>.915f&&noise>.685f&&tooth<.46f&&sf>.8f)c=mix(c,C{255,252,204},red?.57f:.46f);
   if(sideView<.23f)c=mix(c,C{33,87,98},.38f);
   if(z>.17f&&z<.6f&&u<.1f)c=c*1.04f;
   if(u<.04f)c=mix(c,C{251,175,141},sat((.04f-u)*12));
   return Point{pos,c};
  });
  // Slim ivory dorsal, flexing with the spine.
  out.surface(56,9,[&](float t,float f){
   float u=.314f+t*.334f+f*.045f;float peak=powf(sinf(3.141592f*t),.75f)*(.93f-.36f*t);
   V pos=origin(u)+up*(R*(.74f*profile(u)+peak*f))+normal(u)*(R*f*.10f*sinf(phase-u*5));
   float ray=powf(.5f+.5f*cosf(t*tau*11),3);
   return Point{pos,mix(C{227,174,128},C{255,251,226},f)+C{38,46,49}*ray,.84f+.14f*ray};
  });
  for(float sign:{-1.f,1.f}){
   float u=.086f;
   V side=normal(u)*sign;
   V eye=origin(u)+side*(R*.715f)+up*(R*.295f);
   out.eye(eye,R*.185f,C{221,163,91});
   out.eye(eye+up*(R*.044f)+side*(R*.04f),R*.157f,C{28,38,47});
   out.eye(eye+V{-.026f,.036f,.175f}*R+side*(R*.033f),R*.059f,C{253,246,217});
   V lip=origin(.02f)+side*(R*.385f)-up*(R*.07f);
   V bend=lip+side*(R*.15f)-dir[3]*(R*.31f)-up*(R*.055f);
   V tip=bend+side*(R*.12f)+dir[3]*(R*(.19f+.08f*sinf(phase+sign)))-up*(R*.19f);
   out.line(lip,bend,R*.052f,R*.044f,{255,204,154},.94f);
   out.line(bend,tip,R*.051f,R*.018f,{255,234,201},.92f);
  }
 }
};

// Static shore line and two floating plane mattes are in the art's logical coordinates.
void setup(){
 readRGB(pond,"repo/build/pond-still.rgb");readRGB(bed,"repo/build/stonebed.rgb");
 int pts[][2]={{0,141},{10,139},{26,139},{49,134},{56,130},{58,114},{73,112},{76,108},{105,107},{111,104},{113,99},{141,97},{151,93},{155,87},{173,87},{185,84},{225,82},{232,79},{247,74},{270,75},{277,71},{293,74},{307,81},{309,86},{319,90}};
 int k=1;
 for(int x=0;x<W;x++){
  while(x>pts[k][0])k++;
  edge[x]=roundf(mix((float)pts[k-1][1],(float)pts[k][1],float(x-pts[k-1][0])/(pts[k][0]-pts[k-1][0])));
  for(int y=0;y<W;y++){
   int i=y*W+x;
   float d=shoreDist[i]=y-edge[x];C q=pond[i],b=bed[i];
   float far=1-smooth(25,57,d);
   float ab=smooth(39,81,d);
   if(x>274)far=max(far,(1-smooth(109,131,y))*smooth(271,295,x));
   if(q.r>q.g*.81f&&d<68 && x<240&&(q.g<161||q.r>q.g*1.13f))far=max(far,smooth(24,78,q.r));
   if(x<57)far=max(far,(1-smooth(171,201,y))*(1-smooth(24,57,x)));
   bool right=x>=235 && y<258 && (y<212||x>=261) && (y>=151||(y>=132&&x>249)||(x>=277&&y>=122));
   bool left=y>=231 && x<96 && (x<46||y>=277||(x<62&&y>=261));
   bool floating=right||left;
   bool green=(q.r>.73f*q.b&&q.g-q.b>20)||(q.r>q.b+4)||(q.r>130&&q.b>80);
   if(floating&&green)pads[i]=1;
   refl[i]=d>=0?far:0;
   if(d<0)bed[i]=pond[i];
   float sunWindow=smooth(-67,-10,x+1.66f*y-439)*smooth(98,18,x+1.66f*y-439);
   float sunLow=smooth(395,569,x*.58f+y*1.45f)*smooth(349,276,x);
   float pathLit=smooth(0,42,d)*(.23f+.63f*sunWindow+.29f*sunLow);
   
   lightMask[i]=d>=0?sat(pathLit+ab*.24f+smooth(0,93,q.g-b.g)*.55f*(1-far)*(floating?0:1)):0;
  }
 }
}
const float fallStart=.31f,contactTime=1.77f,X0=103,Y0=186;
float gauss2(float x,float y){return expf(-x*x-y*y);}
struct Wave{float a=0,shift=0,froth=0;};
Wave impact(int x,int y,float t){
 Wave o;
 float dx=x-X0,dy=(y-Y0)*2.27f;
 if(t<contactTime||t>5.6f||fabsf(dx)>87||fabsf(dy)>89)return o;
 float r=sqrtf(dx*dx+dy*dy)+.01f;
 float ct=dx/r,st=dy/r;
 for(int j=0;j<2;j++){
  float age=t-contactTime-.22f*j;if(age<0)continue;
  float front=3.0f+38.f*age/(1+.23f*age);
  float strength=smooth(0,.08f,age)*smooth(3.12f,1.08f,age)*(1-.18f*j);
  float dd=r-front;
  if(fabsf(dd)>8)continue;
  float grab=sin(14*ct+3*age+j*2)+sin(18*st-2*age)+sin(ct*41+st*14);
  float arc=smooth(-1.9f+age*.83f,-.79f+age*.83f,grab);
  float edge=smooth(1.40f+fabsf(st)*.61f,.07f,fabsf(dd));
  o.a+=strength*arc*edge;
  o.shift+=strength*dd*expf(-.093f*dd*dd)*1.44f;
  o.froth+=strength*arc*smooth(2.4f,.3f,fabsf(dd-2.6f));
 }
 return o;
}
float webCell(float x,float y,float a){
 // Animated wave interference on the receiving stones, stretched in perspective.
 float u=x*.036f+y*.017f+.181f*sinf(.119f*y+a)+.103f*cosf(.091f*x-.065f*y-2*a);
 float v=y*.062f-.1f*sinf(.106f*x+.054f*y+2*a)+.154f*sinf(x*.041f+y*.035f-a);
 int gx=floorf(u),gy=floorf(v);float p=9,q=10;
 for(int i=gx-1;i<=gx+1;i++)for(int j=gy-1;j<=gy+1;j++){
  float hx=randomXY(i,j)*tau,hy=randomXY(j+11,i+21)*tau;
  float dx=(i+.5f+.31f*cosf(hx+a))-u,dy=(j+.5f+.31f*sinf(hy+a))-v;
  float z=dx*dx+dy*dy;
  if(z<p){q=p;p=z;}else q=min(q,z);
 }
 float ds=(sqrtf(q)-sqrtf(p));
 return smooth(.103f,.009f,ds)+.27f*smooth(.26f,.015f,ds);
}

// An 8 second wind front travels from the veranda toward the lantern.
// Leaves, their projected shadow, the water and petals all sample this field.
struct Air { float gust, push, lift, tremor; };
Air airAt(float x,float y,float sec){
 float q=tau/8*(sec-.0035f*(273-x)-.00145f*y);
 float gust=expf(4.5f*(cosf(q-.04f)-1))+.79f*expf(6.6f*(cosf(q-3.41f)-1));
 float tremor=(.65f*sinf(q*5+.4f)+.35f*sinf(q*8-.7f))*(.36f+.64f*gust);
 float push=1.28f*gust-.41f+.16f*sinf(3*q+.56f)+.14f*tremor;
 return {gust,push,.32f*gust+.29f*sinf(q*2-.42f)+.23f*tremor,tremor};
}
vector<Mask> heightMap;
Mask wick, transmission;
struct Water {
 // Integrate forced, damped surface waves. Coordinates are in the same world
 // plane as the fish. No randomly placed ripple sprites or independent clocks.
 Mask h{},v{},next{},p{},loss{},wet{};
 void press(V center,V dir,float ax,float ay,float strength){
  V o=center.screen();float d=2.9f*max(ax,ay);
  int y0=max(1,int(o.y-d)),y1=min(W-2,int(o.y+d));
  int x0=max(1,int(o.x-d)),x1=min(W-2,int(o.x+d));
  for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
   float dx=x-o.x,dy=(y-o.y)/fy;
   float a=(dx*dir.x+dy*dir.y)/ax,b=(dy*dir.x-dx*dir.y)/ay, r=a*a+b*b;
   if(r<8)p[y*W+x]+=strength*expf(-r);
  }
 }
 void body(int id, float t){
  Rig now,prev;now.pose(id,t);prev.pose(id,t-1.f/60);
  float r=now.R;
  auto vel=[&](float a){return (now.origin(a)-prev.origin(a))*60;};
  float speed=vel(.18f).len(), vol=(id==0?1.f:(id==1?.69f:.65f))*(.79f+.21f*sat(speed/65));
  // Leading pressure hump and a lower displacement under the shoulders.
  press(now.origin(.024f),now.dir[4],r*.72f,r*.87f,.88f*vol);
  press(now.origin(.164f),now.dir[26],r*1.35f,r*1.10f,.43f*vol);
  press(now.origin(.34f),now.dir[55],r*1.16f,r*.96f,-.21f*vol);
  for(float sign:{-1.f,1.f}){
   V fin=now.origin(.28f)+now.normal(.28f)*(sign*r*1.39f);
   float thrust=cosf(now.phase+sign*.94f);
   press(fin,now.dir[45],r*.65f,r*.38f,vol*(.13f+.092f*thrust));
  }
  // Opposite pressure either side of the fin. Sign and impulse follow the
  // measured transverse velocity at each station along the articulated tail.
  for(float s:{.72f,.87f,.959f}){
   V n=now.normal(s),o=now.origin(s);
   float speedAcross=dot(vel(s),n);
   float u=tanhf(speedAcross/(id==0?93.f:68.f));
   float strength=vol*(s>.9f?.72f:s>.8f?.46f:.23f);
   float size=r*(s>.9f?.56f:.45f);
   for(float sign:{-1.f,1.f})
    press(o+n*(sign*size*.71f),now.dir[int(s*160)],size*1.2f,size*.85f,strength*(.22f+sign*u));
  }
 }
 static float lap(const Mask&m,int i){
  return m[i-1]+m[i+1]-2*m[i]+fy*fy*(m[i-W]+m[i+W]-2*m[i]);
 }
 void step(float sec){
  p.fill(0);
  for(int k=0;k<3;k++)body(k,sec);
  for(int i=72*W;i<N-W;i++){
   next[i]=wet[i]*(v[i]*loss[i]+.095f*(lap(h,i)-lap(p,i))+.036f*lap(v,i));
  }
  for(int i=72*W;i<N-W;i++){
   v[i]=next[i]; h[i]=wet[i]*(h[i]+next[i])*.99925f;
  }
 }
 void solve(){
  heightMap.resize(FR);
  for(int i=72*W;i<N-W;i++){
   int x=i%W,y=i/W;
   float rim=min(float(min(min(x,W-1-x),W-1-y)),shoreDist[i]);
   wet[i]=smooth(0,4,rim);
   loss[i]=.9798f-.18f*smooth(22,0,rim)-pads[i]*.008f;
  }
  // Warm up for an entire circuit before sampling. The last wake continues in frame zero.
  for(int n=-FR;n<FR;n++){
   step((n+FR)*1.f/60);step((n+FR+.5f)*1.f/60);
   if(n>=0)heightMap[n]=h;
  }
  float maxH=0,maxS=0,maxC=0;double sum=0;int ct=0,active=0;
  for(auto &m:heightMap)for(int i=82*W;i<N-W;i++)if(shoreDist[i]>3){
   float s=std::hypot(m[i+1]-m[i-1],m[i+W]-m[i-W])*.5f;
   maxH=max(maxH,abs(m[i]));maxS=max(maxS,s);maxC=max(maxC,abs(lap(m,i)));
   sum+=s*s;ct++;if(s>.03f)active++;
  }
  printf("surface  H=%g  slope=%g  RMS=%g  lap=%g  above .03=%g\n",maxH,maxS,sqrt(sum/ct),maxC,active*1./ct);
 }
};

// Textured individual crown leaves and fern fronds. Each one has a hinge,
// a projecting midrib and two folding halves. The far side stays shaded.
struct Sprig{float x,y,r; int kind;};
const Sprig shoots[]={
 {8,3,17,0},{30,3,12,0},{50,-2,12,0},{65,1,13,0},{78,1,12,0},
 {39,12,15,0},{23,22,19,0},{14,42,18,0},{69,15,9,0},
 {102,0,15,0},{100,14,11,0},{97,26,12,0},{115,29,17,0},{128,29,13,0},
 {134,4,16,0},{150,22,16,0},{155,3,16,0},{174,12,18,0},{190,11,16,0},
 {176,32,19,0},{195,38,18,0},{209,10,12,0},{213,20,15,0},{226,1,11,0},
 {234,3,15,0},{226,27,11,0},{267,2,17,0},
 {104,80,25,1},{114,75,22,1},{124,76,15,1},{107,61,17,1},
 {221,63,18,1},{228,65,15,1},{34,99,10,1},{12,137,19,1},
 {38,83,10,1},{94,84,12,1},{13,73,14,1}
};
constexpr int NS=sizeof(shoots)/sizeof(Sprig);
struct LeafPixel {int x,y,j;};
vector<LeafPixel> foliage;
Plate under; Mask neutral;
void botany(){
 under=bed;
 array<int,N> label{};label.fill(-1);
 for(int y=0;y<148;y++)for(int x=0;x<W;x++){
  int i=y*W+x;if(shoreDist[i]>=-2)continue;
  C c=bed[i];float nearest=1.09f;
  bool maple=(c.r>86&&c.r>c.g*1.97f&&c.r>c.b*2.15f)||(c.r>155&&c.g>77&&c.b<.57f*c.g&&c.g<1.38f*c.r);
  bool sprout=(c.g>59 && c.g>=c.r*.99f&&c.g>1.56f*c.b);
  for(int j=0;j<NS;j++){
   Sprig s=shoots[j];
   if(!s.kind){
    if(!maple)continue;
    if((x>23&&x<94&&y>65-.68f*x&&c.r<190&&c.g>c.r*.32f)|| (x>76&&x<94&&y>8))continue;
    if(x>230&&y>16)continue;
   }else{
    if(!sprout||y>s.y+1)continue;
    if((x>=109&&x<135&&y>74)||(x>198&&y>62))continue;
   }
   float score=(sq(x-s.x)+sq(y-s.y))/(s.r*s.r);
   if(score<nearest){nearest=score;label[i]=j;}
  }
  if(label[i]>=0){foliage.push_back({x,y,label[i]});neutral[i]=1;}
 }
 // Backfill the depth behind the upper canopy from the shaded hedge / eaves
 // and a second, dim leaf stratum. Only visible when the front leaves part.
 for(auto a:foliage){
  int i=at(a.x,a.y);bool found=false;
  for(int r=1;r<=5&&!found;r++){
   C col;int n=0;for(int u=-r;u<=r;u++)for(int v=-r;v<=r;v++){
    if(abs(u)!=r&&abs(v)!=r)continue;
    int k=at(a.x+u,a.y+v);
    if(label[k]<0&&shoreDist[k]<0){col=col+bed[k];n++;}
   }
   if(n){under[i]=col*(.87f/n);found=true;}
  }
  if(!found)under[i]=bed[i]*.54f+C{3,5,4};
 }
}

// V3. The light on each rock is a projected opening in the canopy,
// not a permanent part of the rock's surface colour.
enum Receiver {NONE, GRANITE, MOSS, LANTERN, BARK};
struct Patch {
 int x0,y0,x1,y1; float x,y,rx,ry,scale, tilt;
};
constexpr Patch bankP[]={
 {187,55,232,82,209,71,22,12,2.32f,-.16f},
 {139,50,189,86,164,68,25,17,2.04f,-.04f},
 {109,73,154,98,133,85,22,12,1.77f,.08f},
 {71,87,113,106,92,97,20,10,1.83f,-.12f},
 {33,82,76,114,56,99,19,15,1.75f,.07f},
 {1,99,58,139,32,118,28,18,2.08f,-.20f},
 {48,35,94,56,70,47,24,10,1.56f,.03f},
 {51,64,87,77,69,70,19,7,1.29f,-.08f},
 {58,75,86,95,71,84,12,11,1.13f,.06f},
 {15,41,59,105,34,72,16,34,.88f,-.45f}
};
constexpr int NP=sizeof(bankP)/sizeof(Patch);
struct SurfacePoint {int x,y,j; Receiver kind;float edge,grain; C base;};
vector<SurfacePoint> receivers;
Mask rockAperture[NP],leafSun;
Plate padAlbedo;
float luma(C c){return .245f*c.r+.64f*c.g+.115f*c.b;}
float shape(int x,int y,int j){
 auto s=bankP[j];float a=(x-s.x)/s.rx,b=(y-s.y)/s.ry;
 return a*a+b*b;
}
void materials(){
 for(int y=26;y<W;y++)for(int x=0;x<W;x++){
  int i=y*W+x;C c=bed[i];float l=luma(c);
  if(pads[i]){
    C p=pond[i];padAlbedo[i]=p;
    // Petal centres share the yellow spectrum of lit pads, but the
    // stamens belong to the bloom. Do not remove them as dappled sun.
    bool centre=oval((x-296)/13.f,(y-200)/10.f)<1||oval((x-299)/15.f,(y-155)/12.f)<1
              ||oval((x-38)/18.f,(y-275)/13.f)<1;
    if(!centre&&p.g>p.b*1.48f&&p.g>p.r*.85f&&p.r>115&&p.b<169){
      float a=smooth(136,234,p.r)*smooth(152,217,p.g);
      leafSun[i]=a;padAlbedo[i]=p-C{119,90,64}*a;
    }
  }
  if(shoreDist[i]>-2||neutral[i]||l<19)continue;
  int pick=-1;float near=1.18f;
  for(int j=0;j<NP;j++){
    auto p=bankP[j];
    if(x<p.x0||x>p.x1||y<p.y0||y>p.y1)continue;
    if(j==9&&(c.r<c.g*1.34f||c.g<c.b*1.28f||c.b>102||x<35-.56f*(y-42)))continue;
    if(j==0&&((y<61&&x>219)||(x>223&&y<64)))continue;
    if(j==1&&y<55&&x>183)continue;
    if(j==8&&(x>=82||x<59))continue;
    float q=shape(x,y,j);
    if(q<near){near=q;pick=j;}
  }
  if(pick<0)continue;
  int j=pick;
  // A shaded patch inside a stone may still catch sunlight. Keep the
  // narrow crack at the rim dark, fade into the material across its lip.
  bool ridge=(j==1&&near<.76f);
  if(l<39&&!ridge)continue;
  Receiver type=j==9?BARK:(c.b<.50f*c.g&&c.g>.71f*c.r?MOSS:(j>=6?LANTERN:GRANITE));
  // Separate warm direct sun from shaded stone, without displacing grain.
  float a=0,rough=0;
  if(type==GRANITE){
    a=max(smooth(117,229,l),smooth(18,73,c.r-c.b)*smooth(102,177,l));
    rough=101;
  }else if(type==MOSS){
    a=smooth(117,225,l);rough=92;
  }else if(type==LANTERN){
    a=smooth(145,239,l);rough=139;
  }else{
    a=smooth(122,201,l);rough=107;
  }
  // Diffuse component keeps a small amount of local grain through the hotspot.
  float grain=(randomXY(x,y)-.5f)*14+(randomXY(x/2,y/2)-.5f)*16;
  float fall=1-.32f*sat((y-bankP[j].y)/bankP[j].ry);
  float exposed=smooth(.008f,.56f,a);
  C stone=type==MOSS?C{96,98,15}:type==BARK?C{141,81,43}:type==LANTERN?C{151,130,109}:C{110,95,91};
  C base=stone*(fall*(.955f+(grain+.12f*(l-rough-111*a))/rough));
  C albedo=mix(c,base,exposed);
  // Glossy mineral edges and facets stay on the same stone during a gust.
  float edge=smooth(1.20f,.75f,near)*smooth(1,5,-shoreDist[i]);
  if(ridge)edge*=.22f+.78f*smooth(19,46,l);
  if(type==BARK)edge*=.78f;
  rockAperture[j][i]=a;
  receivers.push_back({x,y,j,type,edge,grain,albedo});
 }
}

struct FoliageMotion{
 struct Bend{V offset;float swing,roll,fold,light;};
 Bend joint[NS];Mask cover{}, shade{};
 vector<C> land;
 V centerAt(float x,float y,float dur=0)const{
  V m;float sum=0;
  for(int j=0;j<27;j++){
   float dx=shoots[j].x-x,dy=shoots[j].y-y;
   float f=1/(81+dx*dx+dy*dy);
   f=f*f;m=m+joint[j].offset*f;sum+=f;
  }
  return m*(1/sum);
 }
 V loc(float x,float y,int j)const{
  auto s=shoots[j];auto b=joint[j];
  float tx=x-s.x,ty=y-s.y;
  if(s.kind){
   float q=sat(-ty/s.r);
   float swing=q*q*(2-q);
   return {x+b.offset.x*swing,y+b.offset.y*swing,.2f*q+b.roll*q};
  }
  float along=sat((ty+s.r)/(s.r*1.7f));
  float foldZ=fabs(tx)*b.fold;
  float px=tx*cosf(b.swing)-ty*sinf(b.swing);
  float py=ty*cosf(b.swing)+tx*sinf(b.swing);
  return {s.x+b.offset.x+px*cosf(b.fold),s.y+b.offset.y+py*cosf(b.roll)-foldZ*.54f -ty*sinf(b.roll)*.44f,foldZ+ty*sinf(b.roll)};
 }

 Mask beam{},rockSun{};
 struct Projection {V motion;float fold,roll;};
 Projection rays[NP];V skyDrift[W]{};
 void illuminateShore(){
  beam.fill(0);rockSun.fill(0);
  for(int x=0;x<W;x++)skyDrift[x]=centerAt(x-16,26);
  for(int j=0;j<NP;j++){
    auto p=bankP[j];
    V c=centerAt(p.x-17,28);int s=0;float best=1e6f;
    for(int k=0;k<27;k++){
     float r=sq(shoots[k].x-p.x+17)+sq(shoots[k].y-28);
     if(r<best){best=r;s=k;}
    }
    V tip=loc(shoots[s].x+3,shoots[s].y+9,s)-V{shoots[s].x+3,shoots[s].y+9,0};
    V m=mix(c,tip,.29f);
    rays[j]={m,joint[s].swing,joint[s].roll};
  }
  for(const auto &p:receivers){
   int i=p.y*W+p.x;auto s=bankP[p.j];auto shaft=rays[p.j];
   V d=mix(shaft.motion,skyDrift[p.x],.21f);
   float u=(p.x-s.x)/s.rx,v=(p.y-s.y)/s.ry;
   // Same gust and bend as the deck, but the angle of incidence changes
   // across each rounded stone. Neighbouring leaf tips shear the pattern.
   float du=s.scale*(d.x*(1-.18f*u*u)+v*shaft.fold*5.7f);
   float dv=.83f*s.scale*d.y+s.tilt*du+shaft.roll*(u*5-1.6f);
   float ax=p.x-du,ay=p.y-dv;
   float local=(u-v*.74f);
   float twist=shaft.roll*(5.8f*local+2.7f)+shaft.fold*(v*6-u*3);
   ax+=.61f*twist;ay-=twist*.42f;
   const Mask &field=rockAperture[p.j];
   float open=sample(field,ax,ay);
   float outer=sample(field,ax+.76f,ay-.33f)*.5f+sample(field,ax-.76f,ay+.33f)*.5f;
   float sunlight=.79f*open+.21f*outer;
   float shadow=shade[i],petal=0;
   float cx=p.x-16,cy=30+v*12+u*5;
   for(int k=-1;k<=1;k++){
    petal+=(sample(neutral,cx+k,cy)-sample(cover,cx+k,cy))*.3333f;
   }
   // A nearer spray of leaves eclipses part of a moving slit of light.
   // Their actual atlas coverage, not a periodic brightness, gates each ray.
   float tx=p.x-18.2f+1.7f*v,ty=42.3f+v*9.5f+3.8f*u;
   float veil=(sample(cover,tx,ty)*2+sample(cover,tx+1,ty-.38f)+sample(cover,tx-1,ty+.38f))*.25f;
   float penumbra=(.11f+.52f*veil)*(.64f+.31f*petal-.15f*shadow-.22f*d.y);
   float exposure=(1.03f+.38f*petal+.21f*d.y+.09f*shadow)*(1.f-.78f*sat(penumbra));
   float beamlet=smooth(.12f,.62f,sunlight);
   float sun=sat((sunlight+.10f*beamlet)*exposure+.075f*max(0.f,petal));
   float ao=1+.135f*shadow+.112f*petal;
   float plane=.965f+.08f*u+.04f*v+.004f*p.grain;
   C c=p.base*ao;
   C warm=p.kind==MOSS?C{163,143,23}:p.kind==BARK?C{134,115,42}:p.kind==LANTERN?C{123,106,75}:C{161,142,67};
   c=c+warm*(sun*plane)+C{13,6,0}*beamlet;
   // Preserve the footing, lichen, crevices, and all foreground plant geometry.
   float weight=p.edge*(1-cover[i]);
   land[i]=mix(land[i],c,weight);
   beam[i]=sun*weight;
   rockSun[i]=sat((luma(land[i])-105)*.0071f)*weight;
  }
 }

 void step(float sec, Layer &canopy){
  cover.fill(0);shade.fill(0);land.resize(148*W);
  for(int j=0;j<NS;j++){
   auto s=shoots[j];float k=randomXY(81,j);
   Air air=airAt(s.x,s.y,sec-.158f*k);
   float flick=(.56f*air.tremor+.44f*sinf(tau*sec*(6+j%4)/8+k*7))*(.31f+.7f*air.gust);
   float drag=(s.kind?2.45f:1.55f+1.54f*smooth(0,40,s.y))*(.81f+.45f*k);
   float tilt=air.push+.27f*flick;
   joint[j]={{-drag*tilt,drag*(.62f*air.lift+.28f*flick),0},
     (.103f+.062f*k)*tilt+.031f*flick,.17f*tilt+.087f*flick,.103f*tilt+.08f*flick,
     1+.08f*tilt*(k-.5f)+.067f*flick};
  }
  canopy.reset(4);
  for(auto a:foliage){
   float x=a.x,y=a.y;int i=at(x,y),j=a.j;
   auto s=shoots[j];auto b=joint[j];
   C tone=bed[i]*(b.light+(x>s.x?1.f:-1.f)*b.fold*.34f);
   auto vertex=[&](float x,float y){
    V q=loc(x,y,j);float z=q.z+(s.kind?0:8)+.04f*j;
    return Point{{q.x,(q.y+z*fz)/fy,z},tone,1};
   };
   Point p=vertex(x,y),q=vertex(x+1,y),r=vertex(x+1,y+1),h=vertex(x,y+1);
   canopy.tri(p,q,r);canopy.tri(p,r,h);
  }
  for(int y=0;y<148;y++)for(int x=0;x<W;x++){
   int i=y*W+x;if(shoreDist[i]>=0)continue;
   C c;int total=0;
   for(int v=0;v<S;v++)for(int u=0;u<S;u++){
    auto &m=canopy.v[(y*S+v)*D+x*S+u];if(m.alpha>.05f){c=c+m.c;total++;}
   }
   float a=cover[i]=total/float(S*S);land[i]=under[i]*(1-a)+c*(1.f/(S*S));
  }
  // Diffuse shadows cast through the moving canopy onto rock and timber.
  for(int y=27;y<148;y++)for(int x=0;x<W;x++){
   int i=y*W+x;
   float light=0;
   for(int dx=-2;dx<=2;dx++)for(int dy=-2;dy<=2;dy++){
    int j=at(x-17+dx,y-54+dy);
    light+=(neutral[j]-cover[j])*.04f;
   }
   shade[i]=light;
   if(shoreDist[i]<0){
    C c=land[i];
    float q=.34f*light*(1-cover[i])*(.44f+.56f*smooth(52,142,c.r));
    land[i]=c*(1+q)+C{48,26,3}*max(0.f,q);
   }
  }
  illuminateShore();
  grass(sec,canopy);
 }
 void grass(float sec,Layer&g){
  // Blades and their cast shadows share the exact same bent vertices.
  int tufts[][3]={{39,102,7},{50,111,6},{31,90,7},{94,93,6},{104,94,5},{123,78,8},{132,77,6},{146,81,8},{160,57,6},{182,65,7},{219,59,5},{233,65,8},{200,62,5},{47,84,6}};
  for(auto &root:tufts){
   float x=root[0],y=root[1],size=root[2];
   Air a=airAt(x,y,sec-.10f);
   for(int j=0;j<9;j++){
    float q=randomXY(x,j),f=j/8.f;
    float height=size*(.5f+.62f*q);
    float bend=(f-.5f)*height*1.74f;
    float gust=-height*(.45f*a.push+.082f*a.tremor)*(.7f+.46f*q);
    C top=mix(C{144,179,35},C{246,234,79},q);
    top=top*(1+.23f*shade[at(x,y)]-.09f*a.push);
    for(float k=0;k<=height;k+=.51f){
     float h=k/height;
     float bx=x+(f-.5f)*6+bend*h+(gust+.25f*sinf(j*3.1f))*h*h;
     float by=y-k+.88f*h*h*abs(gust)*.56f;
     int shadow=at(roundf(bx+1.3f*h),roundf(y+2*h));
     land[shadow]=land[shadow]*.931f;
     float xx=bx-floorf(bx);for(int d=0;d<=1;d++){
      int i=at(floorf(bx)+d,roundf(by));
      if(shoreDist[i]<0)land[i]=mix(land[i],mix(C{45,76,20},top,h),(.88f-.15f*h)*(d?xx:1-xx));
     }
    }
   }
  }
 }
};

Mask porch;Plate sunPatch,board;
void terrace(){
 for(int y=16;y<74;y++)for(int x=224;x<W;x++){
  int i=y*W+x;float q=y-.303f*x;
  if(q<-46.f||q>-26.f||((x>=252&&x<262)&&y<(x<256?46:50)))continue;
  C c=bed[i];if(c.g>c.r*.99f||neutral[i]||c.r<52)continue;
  porch[i]=1;
  C wood;float weight=0;
  // Obtain the local albedo along the grain, rejecting warm sun flecks.
  for(int dx=-20;dx<=20;dx++){
   int u=x+dx;
   if(u<224||u>319||(u>=252&&u<=261))continue;
   int k=at(u,roundf(y+.303f*dx));
   C a=bed[k];
   if(a.g>92||a.r>176||a.r<61||a.g>.68f*a.r||neutral[k])continue;
   float s=1.f/(2+abs(dx));
   wood=wood+a*s;weight+=s;
  }
  C base=weight>.0001f?wood*(1/weight):C{126,65,41};
  float mask=max(smooth(148,185,c.r),smooth(80,100,c.g));
  board[i]=mix(c,base,mask);
  sunPatch[i]=c-board[i];
 }
}
void porchLight(FoliageMotion& f,Mask &energy){
 energy.fill(0);
 V d[W];for(int x=222;x<W;x++)d[x]=f.centerAt(x-54,24+(x-258)*.12f);
 for(int y=18;y<76;y++)for(int x=224;x<W;x++){
  int i=at(x,y); if(!porch[i])continue;
  V delta=d[x];float px=x-1.95f*delta.x;
  float py=y-.303f*(x-px)-delta.y*.96f;
  float fall=0;
  for(int k=-2;k<=2;k++){
   int j=at(x-56+k,int(22+(y-.303f*x+34)*1.51f));
   fall+=.2f*(neutral[j]-f.cover[j]);
  }
  C patch=sample(sunPatch,px,py);
  float mask=smooth(.03f,1.f,(y-.303f*x)+46)*smooth(-26,-27.5f,y-.303f*x);
  float trans=sat(.74f+.54f*fall+.19f*delta.y)*1.29f;
  C flare=patch*(trans*mask)+C{41,35,5}*max(0.f,fall)*mask;
  f.land[i]=mix(board[i]+flare,f.land[i],f.cover[i]);
  energy[i]=sat(flare.g/155);
 }
}
struct WaterSurface{
 Mask dx,dy,z,fx,fyw,density,power,net,sun,accel,flux,eaveEnergy,lit,padShade;
 V shift[W],mirror[W]; Air breeze[W];
 FoliageMotion crown;
 float time,phase;
 void prepare(float t,Layer &layer){
  time=t;phase=tau*t/8;
  crown.step(t,layer);porchLight(crown,eaveEnergy);
  for(int x=0;x<W;x++){
   shift[x]=crown.centerAt(x-14,24);
   float px=.92f*x+5;
   mirror[x]=crown.centerAt(px,28);
   V tip{};float sw=0;
   for(int j=0;j<27;j++){
     auto p=shoots[j];float weight=1.f/sq(93.f+sq(px-p.x)+sq(32-p.y));
     V rest={p.x+2,p.y+.63f*p.r};
     tip=tip+(crown.loc(rest.x,rest.y,j)-rest)*weight;sw+=weight;
   }
   mirror[x]=mix(mirror[x],tip*(1.f/sw),.45f);
   breeze[x]=airAt(x,175,t);
  }
 }
 
 // Build the reflected objects from their current shaded state. These
 // coordinates are the calm surface; the displaced normal is applied last.
 Plate bankImage;
 float energyByColumn[W]{};
 void bankReflection(){
  for(int x=0;x<W;x++){
   float total=0,ws=0;
   for(int i=-3;i<=3;i++){
    int u=clamp(x+i,0,W-1);float horiz=4-abs(i);
    for(int k=2;k<27;k++){
     float gain=horiz*(1.f-.019f*k);
     total+=gain*crown.rockSun[at(u,edge[u]-k)];
     ws+=gain;
    }
   }
   energyByColumn[x]=sat(total*2.9f/ws);
  }
  bankImage=pond;
  for(int x=0;x<W;x++)for(int y=edge[x];y<min(W,edge[x]+46);y++){
   int i=y*W+x;
   float d=shoreDist[i];
   float path=x<=57?1.17f:1.04f;
   float ry=edge[x]-2-d*path;
   float depth=smooth(28,13,d);
   float left=smooth(4,22,x),right=smooth(235,223,x);
   float face=left*right;
   C sky=pond[i];
   if(face>0){
    // Suppress baked gold from an old reflection. Keep the line of contact
    // and the more distant red canopy separate.
    float gold=smooth(38,121,sky.r)*smooth(.49f,.87f,sky.g/(1+sky.r));
    float remove=sat(depth*gold*1.72f)*face;
    C darkWater={18,63,51};
    C stone;
    float lit=0,shade=0,n=0;
    for(int b=-1;b<=1;b++)for(int a=-1;a<=1;a++){
     int p=at(x+a,roundf(ry+b*1.4f));
     float w=(a?1:2)*(b?1:2);
     stone=stone+crown.land[p]*w;
     lit+=crown.rockSun[p]*w;shade+=crown.shade[p]*w;n+=w;
    }
    lit/=n;shade/=n;stone=stone*(1/n);
    float nearEdge=1-smooth(1,5,d);
    sky=mix(sky,darkWater,remove);
    C ambient=C{9,36,31}+C{stone.r*.24f,stone.g*.27f,stone.b*.15f};
    float ink=sat(.69f+.17f*shade);
    sky=mix(sky,ambient,face*depth*ink*(1-nearEdge*.61f));
    float column=energyByColumn[x];
    float slope=dy[i]*18+dx[i]*12;
    float row=.5f+.5f*sinf(y*2.69f+x*.043f+slope*2.12f+.84f*sinf(.19f*x+.46f*y+phase*2)+z[i]*3.5f);
    float broken=.19f+.87f*smooth(.21f,.90f,row);
    float core=sat((.84f*lit+.32f*column)*broken+.15f*lit);
    float silver=nearEdge*column*powf(row,3.f);
    sky=sky+C{227,159,61}*(face*depth*core)+C{237,221,160}*(silver*face);
   }
   if(x>229&&d<=39){
    float px=x-1.6f,py=2*edge[x]-y-12.f;
    float e=sample(eaveEnergy,px,py);
    float glint=smooth(-.44f,.60f,sinf(2.49f*y+.071f*x+dy[i]*43));
    sky=sky+C{161,93,28}*(e*smooth(38,14,d)*(.36f+.71f*glint));
   }
   // Red and amber patches reflect the turning leaves as well as their
   // position. Sample the live canopy before surface refraction, retaining
   // the painted, foreshortened silhouette between the stone and open water.
   if(x<277&&d>10){
    float maple=smooth(2,38,sky.r-sky.g)*smooth(22,68,sky.r-sky.b)
       *smooth(10,24,d)*smooth(279,260,x);
    if(maple>0){
     int u=int(.92f*x+5),v=roundf(43-.84f*(d-12));
     C change;
     for(int b=-2;b<=2;b+=2)for(int a=-2;a<=2;a+=2){
      int k=at(u+a,v+b);
      change=change+(crown.land[k]-bed[k])*(1.f/9);
     }
     sky=sky+C{change.r*.37f,change.g*.25f,change.b*.11f}*maple;
    }
   }
   bankImage[i]=sky;
  }
 }
 // Water also throws soft light up against the foot of the rocks.
 void returnLight(Plate &render){
  for(int x=8;x<234;x++)for(int k=2;k<10;k++){
   int y=edge[x]-k,i=at(x,y);
   float angle=dx[at(x,edge[x]+k+2)]*.6f+dy[at(x,edge[x]+k+2)];
   float peak=smooth(.004f,.027f,angle);
   float weight=smooth(10.f,2.f,k)*peak*(.18f+.82f*energyByColumn[x]);
   render[i]=render[i]+C{41,47,19}*weight*(1-crown.cover[i]);
  }
 }

 void normals(int frame,bool live){
  const Mask &h=heightMap[frame];
  z.fill(0);fx.fill(0);fyw.fill(0);
  for(int y=71;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x;if(shoreDist[i]<=0)continue;
   // Long-wavelength wind and gravity waves share a phase front with the crown.
   float lf=phase*4+.136f*x+.196f*y+.62f*sinf(.081f*y+phase*2);
   float shortWave=.064f*x+.43f*y+phase*6+.83f*sinf(.11f*x+2*phase);
   float fine=.166f*x-.37f*y+phase*5;
   float wind=(.53f+.64f*breeze[x].gust);
   float a=wind*(.081f*sinf(lf)+.030f*sinf(shortWave)+.018f*cosf(fine));
   z[i]=(a+(live?h[i]:0))*smooth(0,7,shoreDist[i]);
   if(live){fx[i]=.5f*(h[at(x+1,y)]-h[at(x-1,y)]);fyw[i]=.5f*fy*(h[at(x,y+1)]-h[at(x,y-1)]);}
  }
  for(int y=72;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x;
   float slopeX=.5f*(z[at(x+1,y)]-z[at(x-1,y)]),slopeY=.5f*fy*(z[at(x,y+1)]-z[at(x,y-1)]);
   if(live){
    auto drop=impact(x,y,time);float u=x-X0,v=(y-Y0)*2.27f;
    float q=.0072f*drop.shift/sqrtf(u*u+v*v+.1f);
    slopeX-=q*u;slopeY-=q*v;
   }
   dx[i]=slopeX;dy[i]=slopeY;
   accel[i]=smooth(.0028f,.05f,sqrtf(fx[i]*fx[i]+fyw[i]*fyw[i])+abs(z[i])*.019f);
  }
 }
 void splat(int x,int y,float a){
  int i=y*W+x;float bend=40.f;
  // First-order refraction: the same perturbed normal deflects the sun ray
  // from its undisturbed intersection on the stones. Tilt is limited at grazing angles.
  float q=bend/sqrtf(1+52.f*(sq(dx[i])+sq(dy[i])));
  float u=x+7.f+dx[i]*q,v=y+14.f+dy[i]*q*fy;
  if(u<0||u>=W-1||v<0||v>=W-1)return;
  int p=int(u)+W*int(v);float tx=u-int(u),ty=v-int(v);
  for(int b=0;b<=1;b++)for(int j=0;j<=1;j++){
   float w=(j?tx:1-tx)*(b?ty:1-ty);int n=p+W*b+j;
   density[n]+=w;power[n]+=w*a;
  }
 }
 void rays(){
  density.fill(0);power.fill(0);sun.fill(0);
  for(int y=72;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x; if(shoreDist[i]<0)continue;
   V move=shift[x];
   float xx=x+7-2.14f*move.x,yy=y+14-1.76f*move.y;
   float catchment=smooth(172,144,abs(xx-114))*smooth(111,126,yy)*smooth(244,219,yy)*smooth(232,212,xx);
   C f=sample(pond,xx,yy),stone=sample(bed,xx,yy);
   float a=smooth(12,160,f.g-stone.g+.21f*(f.r-stone.r))*catchment;
   a*=1-sample(pads,xx,yy);
   // Project gaps between the actual moving leaf tips. The cast footprint
   // is stretched diagonally on the lower light receiver.
   int tx=roundf(xx-12),ty=roundf(30+(yy+.445f*xx-238)*.62f);
   float hole=0;
   for(int f=-1;f<=1;f++){int j=at(tx+f,ty);hole+=(neutral[j]-crown.cover[j])*.3333f;}
   a=sat(a*(.93f+.47f*hole)+max(0.f,hole)*.14f*catchment);
   sun[i]=a; splat(x,y,a);
  }
  // Integrate over a small solar footprint, keeping 1-pixel caustic crests.
  for(int y=72;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x;if(shoreDist[i]<0)continue;
   float intensity=0,focus=0;for(int u=-1;u<=1;u++)for(int v=-1;v<=1;v++){
    int j=at(x+u,y+v);float a=(u?1:2.6f)*(v?1:2.6f)/21.16f;
    intensity+=power[j]*a;focus+=density[j]*a;
   }
   float rim=smooth(0.f,12.f,x)*smooth(320.f,315.f,x)*smooth(4.f,20.f,shoreDist[i]);
   flux[i]=mix(1.f,min(focus,3.f),rim);lit[i]=min(1.76f,intensity)*rim;
  }
 }
};

struct State{
 WaterSurface water;
 Plate current, noShade, pigment; Mask alpha,shadow,factor;Layer layer;Rig koi[3];
 int hit[3]{},land[3]{},hidden[3]{},total[3]{},share[3]{},edgecut[3]{};
 float t,w;
 void school(){
  alpha.fill(0);shadow.fill(0);pigment.fill({});Mask labels{}; // bitset for overlap
  for(int id:{2,1,0}){
   Rig &fish=koi[id];fish.pose(id,t);fish.draw(layer);
   int top=layer.top/S,bt=layer.bottom/S,lt=layer.left/S,rt=layer.right/S;
   for(int y=top;y<=bt;y++)for(int x=lt;x<=rt;x++){
    int i=x+y*W;C c;float a=0;
    for(int k=0;k<S;k++)for(int l=0;l<S;l++){
     auto &v=layer.v[(y*S+k)*D+x*S+l];if(v.alpha<=0)continue;
     c=c+v.c*v.alpha; a+=v.alpha;
    }
    if(!a)continue;c=c*(1.f/a);a/=(S*S);
    if(a>.23f){
     total[id]++; if(shoreDist[i]<1)land[id]++;if(pads[i]>.4)hidden[id]++;
     if(y==0||x==0||y==W-1||x==W-1)edgecut[id]++;
     for(int k=id+1;k<3;k++)if(int(labels[i])&(1<<k))hit[id+k-1]++;
     labels[i]+=1<<id;
    }
    if(shoreDist[i]<0)continue;
    int sl=at(x+(id?4:8),y+(id==1?13:(id==2?11:21)));
    shadow[sl]=max(shadow[sl],a*(id?.46f:.55f));
    float l=factor[i];
    C shade=c*(.876f+.137f*l)+C{-7,4,8}*(1-l)+C{8,6,2}*l;
    // The nearer receiver on the back of the fish sees the same light
    // field with a shorter projected offset than the stones.
    float lit=sample(water.sun,x-2.7f,y-4.f);
    float g=sample(water.flux,x+4.3f,y+10.f);
    float glow=sat(.51f*lit+.56f*smooth(1.09f,1.87f,g)*(.4f+lit+.24f*l));
    shade=shade*(.988f+.061f*glow)+C{28,27,17}*glow;
    
    c=mix(shade,C{9,115,126},id==0?.008f:(id==1?.056f:.086f));
    pigment[i]=pigment[i]*(1-a)+c*a;
    alpha[i]=alpha[i]+(1-alpha[i])*a;
   }
  }
  noShade=current;
  for(int y=0;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x;
   if(shoreDist[i]<0)continue;
   if(shadow[i]>.012f||shadow[at(x-2,y)]||shadow[at(x+2,y)]||shadow[at(x,y+2)]||shadow[at(x,y-2)]){
    float a=0;for(int u=-2;u<=2;u++)for(int v=-2;v<=2;v++)a+=shadow[at(x+u,y+v)]*((3-abs(u))*(3-abs(v)));
    current[i]=mix(current[i],C{0,26,38},a/81);
   }
   current[i]=current[i]*(1-alpha[i])+pigment[i];noShade[i]=noShade[i]*(1-alpha[i])+pigment[i];
  }
 }

 void illumination(){
  for(int y=0;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x;float d=shoreDist[i];
   if(d<0){current[i]=water.crown.land[i];continue;}
   C c=bed[i];float h=water.lit[i],a=water.flux[i],sx=water.dx[i],sy=water.dy[i];
   V move=water.shift[x];
   float ax=x-2.7f*move.x,ay=y-1.6f*move.y;
   float pool=.92f*gauss2((ax-222+.95f*(ay-272))/92.f,(ay-273)/31.f)+.78f*gauss2((ax-281)/62.f,(ay-303)/35.f);
   float path=gauss2((x-149+.95f*(y-173))/81.f,(y-175)/33.f);
   float mobile=gauss2((x-170+.59f*(y-192))/46.f,(y-191)/35.f);
   float high=lightMask[i];
   float driftX=sample(water.dx,x-7,y-14),driftY=sample(water.dy,x-7,y-14);
   float modulation=.45f*water.breeze[x].lift+water.z[i]*.32f;
   factor[i]=sat(.12f+.78f*mobile+.20f*pool+.21f*high+.36f*h+.15f*modulation);
   float depth=smooth(7,46,d);
   float mid=smooth(.47f,1.45f,a);
   float b=gauss2((x-52+.9f*(y-215))/72.f,(y-208)/41.f);
   float gain=(.13f+path*.67f+mobile*.35f+.42f*b+.68f*pool)*depth;
   float hot=smooth(1.16f,2.21f,a)*gain;
   // The broad light window follows the same movement as the rocks.
   // Fine lines move at the local wave rate across the stationary stone floor.
   float m=pool*(.72f+.19f*sinf(.081f*ax+.19f*ay+4*driftX)+.16f*water.breeze[x].tremor+.13f*cosf(.24f*ax+13*driftY));
   float lattice=sat(smooth(.12f,.93f,m)+.17f*mobile+.21f*path+.18f*h+.10f*b);
   float beam=0;
   if(lattice>.04f){
    float rayX=x-36*driftX-move.x*1.94f,rayY=y-32*driftY-move.y*1.54f;
    beam=webCell(rayX,rayY,w+.16f*move.y)*lattice*(.57f+.49f*mid+.33f*hot);
   }
   float bedLight=smooth(66,167,c.g);
   // Bed shading and projected caustics are evaluated after pressure, slope and occlusion.
   C result=c*(.988f+.32f*gain*(mid-.62f));
   result=result+C{6,12,10}*(depth*(.4f+high))+C{14,17,7}*(pool*bedLight+mobile*.43f);
   result=result+C{19,23,7}*sat(.24f*path+.14f*b+.14f*high+h*.61f);
   float warm=sat(powf(max(0.f,h)*1.1f,1.14f)*(.99f+.16f*modulation));
   result=result+C{214,124,39}*warm;
   result=result+C{236,151,49}*(hot*.82f)+C{240,145,43}*(beam*(.49f+.42f*bedLight));
   current[i]=result;
  }
 }
 void surfaceLayer(){
  // Surface normals refract both silhouettes and their shadows, and
  // displace reflected light more than the view into the pond.
  auto image=make_unique<Plate>(current),bare=make_unique<Plate>(noShade);
  auto &o=water;
  o.bankReflection();o.returnLight(current);o.returnLight(noShade);
  for(int y=0;y<W;y++)for(int x=0;x<W;x++){
   int i=y*W+x;float d=shoreDist[i];if(d<0)continue;
   float sx=o.dx[i],sy=o.dy[i],wake=o.accel[i];
   auto phase=impact(x,y,t);float wave=o.z[i];
   float grad=sqrtf(sq(sx)+sq(sy));
   float w1=(sinf(.061f*x+.77f*y+w*3)+.53f*sinf(.024f*x+1.84f*y-w*2));
   float bend=(.46f+.32f*o.breeze[x].gust)*w1;
   float r=8.3f*smooth(2,12,d)*(1-.69f*alpha[i])/sqrtf(1+44*grad*grad);
   float ux=x-sx*r,uy=y-sy*r*.9f-wave*.33f;
   C p=sample(*image,ux,uy),q=sample(*bare,ux,uy);
   float zeta=smooth(0,12,d);
   float leafZone=smooth(282,239,x)*smooth(15,27,d);
   V wind=o.mirror[x];
   float scroll=wave*2.7f+sx*29+sy*38;
   float strip=sinf(.028f*x+1.79f*y+scroll+o.breeze[x].push*1.3f);
   float wiggleXY=(.7f+.46f*o.breeze[x].gust+.61f*wake)*strip;
   // Water immediately under a contact is stable. Row displacement grows
   // across its reflection while its illumination follows the source.
   float off=(bend+wiggleXY+61*sx+sy*29.f+phase.shift*.34f)*zeta-1.54f*wind.x*leafZone;
   float up=(.34f*bend+.17f*strip+28*sy-wave*1.33f)*zeta+.84f*wind.y*leafZone;
   float rx=x+mix(off,roundf(off),.38f),ry=y+mix(up,roundf(up),.38f);
   float reflectivity=sample(refl,rx,ry)*(1-.9f*sample(alpha,ux,uy));
   if(reflectivity>.0002f&&sample(shoreDist,rx,ry)>-1.f){
    C reflection=sample(o.bankImage,rx,ry);
    float seam=smooth(2,10,d)*smooth(42,27,d);
    float trans=1-.19f*seam*smooth(.52f,1.05f,-strip+.16f*wake);
    reflection=reflection*trans;
    reflectivity*=1-sample(pads,rx,ry);
    reflectivity*=mix(.985f,.891f,smooth(0,34,d));
    p=mix(p,reflection,reflectivity);q=mix(q,reflection,reflectivity);
   }
   // Light catches the windward faces of crests, not the entire wake.
   float sp=sx*.48f+sy*.88f;
   float osc=sinf(.79f*y+.067f*x+wave*4.8f+w*3)+.36f*sinf(.59f*x-.32f*y+w*4);
   float nearSun=gauss2((x+1.07f*y-322)/73.f,(y-150)/71.f);
   float aperture=sat(.19f+.28f*nearSun+.86f*o.sun[i]+.23f*lightMask[i]+.37f*reflectivity);
   float slope=smooth(.013f,.05f,grad);
   float flash=smooth(.014f,.035f,sp)*smooth(.064f,.036f,sp);
   float crest=smooth(.016f,.038f,-sp)*smooth(.060f,.04f,-sp);
   float speck=smooth(.35f,1.04f,osc);
   float fragments=.45f*sinf(.48f*x+.72f*y+2*wave+2*w)+.55f*cosf(.18f*x-.87f*y-2*w);
   float wiggle=.19f+.62f*smooth(-.21f,.54f,fragments+.36f*osc);
   float shine=(flash+.74f*crest)*slope*(.41f+.59f*wake)*wiggle;
   float edge=smooth(.024f,.041f,grad)*smooth(.067f,.044f,grad);
   float lit=shine*(.29f+.95f*aperture)+speck*smooth(.016f,.034f,sp)*aperture*.44f;
   lit+=edge*smooth(.46f,.92f,fragments)*(.23f+.31f*aperture);
   // Sun glitter over a shaft opening breaks up under tail-driven slopes.
   float glint=smooth(.6f,1.26f,osc)*smooth(.011f,.027f,sp)*o.sun[i];
   lit+=.71f*glint;
   float cool=.23f*wake*smooth(.014f,.063f,-sp);
   float visibility=smooth(1,8,d)*(1-.68f*alpha[i]);
   C spark=mix(C{139,233,222},C{255,248,172},sat(1.16f*aperture));
   p=p*(1-cool*visibility);q=q*(1-cool*visibility);
   float v=sat(lit*visibility);
   current[i]=mix(p,spark,v);noShade[i]=mix(q,spark,v);
  }
 }

 static constexpr int PN=15;
 V plant[PN]={{302,133},{270,144},{261,164},{308,169},{290,184},{262,200},{310,218},{290,237},{23,245},{9,273},{13,301},{72,292},{299,156},{296,200},{38,275}};
 V sway[PN];
 void padPose(){
  for(int j=0;j<PN;j++){
   V p=plant[j];float gx=0,gy=0,h=0;
   for(int u=-6;u<=6;u+=3)for(int v=-6;v<=6;v+=3){
    int i=at(p.x+u,p.y+v);gx+=water.dx[i];gy+=water.dy[i];h+=water.z[i];
   }
   auto gust=airAt(p.x,p.y,t-.18f);float pull=j<12?1.45f:2.08f;
   sway[j]={-pull*gust.push-.96f*gx,.82f*gust.lift-.54f*gy-.12f*h,0};
  }
 }
 float bob(int x,int y,float &dx,float &dy){
  V d;float sum=0;
  for(int j=0;j<PN;j++){
   V p=plant[j];float v=sq(x-p.x)+sq(y-p.y);
   float weight=sq(1.f/(v+74))*(j>=12?1.76f:1.f);
   d=d+sway[j]*weight;sum+=weight;
  }
  dx=d.x/sum;dy=d.y/sum;
  return sample(pads,x-dx,y-dy);
 }
 void flowers(){
  for(int y=119;y<W;y++)for(int x=0;x<W;x++){
   if(x>98&&x<229)continue;
   int i=y*W+x;
   float u,v;float a=bob(x,y,u,v);
   float leafShadow=(sample(pads,x-u-3,y-v-6)*.52f+sample(pads,x-u-2,y-v-4)*.31f+sample(pads,x-u-4,y-v-8)*.17f)*.39f;
   C occluded={0,42,45};
   current[i]=mix(current[i],occluded,leafShadow);noShade[i]=mix(noShade[i],occluded,leafShadow);
   if(a<=.001f)continue;
   C col=sample(padAlbedo,x-u,y-v);
   C orig=sample(pond,x-u,y-v);
   V motion=water.shift[x];
   float spot=sample(leafSun,x-1.6f*motion.x,y-.89f*motion.y);
   float green=smooth(.99f,1.38f,orig.g/(orig.b+1.f))*smooth(1.33f,.98f,orig.r/(orig.g+1.f));
   col=col+C{126,92,59}*(spot*green);
   float catchLight=smooth(84,222,col.r)*(.11f*water.breeze[x].lift+.145f*(water.flux[i]-1)+.09f*water.sun[i]);
   float rim=smooth(.1f,.77f,water.crown.cover[at(x-30,y*.21f-12)]);
   float occlusion=(.082f+.061f*water.breeze[x].gust)*(rim-.45f);
   col=col*(1+catchLight-occlusion);
   current[i]=mix(current[i],col,a);noShade[i]=mix(noShade[i],col,a);
  }
 }
 void rings(){
  if(t<contactTime||t>5.6f)return;
  for(int y=138;y<235;y++)for(int x=15;x<193;x++){
   int i=y*W+x;Wave ripple=impact(roundf(x-6*water.fx[i]),roundf(y-6*water.fyw[i]),t);
   if(ripple.a+ripple.froth<.001f)continue;
   float b=sat(ripple.a*1.14f);
   float warm=sat(.5f+.47f*sinf(.084f*x+.21f*y+w*3));
   C c=mix(C{144,228,206},C{255,249,167},warm);
   current[i]=mix(current[i]*(1-.29f*ripple.froth),c,b);
   noShade[i]=mix(noShade[i]*(1-.29f*ripple.froth),c,b);
  }
 }

 void maple(){
  if(t<fallStart||t>7.72f)return;
  float f=sat((t-fallStart)/(contactTime-fallStart)),a=max(0.f,t-contactTime);
  float q=smooth(.04f,5.47f,a),g=smooth(.01f,.16f,t-fallStart);
  Air draft=airAt(X0-81*q,Y0-158*(1-f)+59*q,t);
  V branch=water.crown.joint[12].offset;
  float cx=X0-81*q+(12.f+branch.x)*(1-f)+(15*sinf(f*tau)-14*draft.push)*sinf(f*tau*.5f)-3.4f*draft.push*sinf(q*3.141592f);
  float cy=Y0-158*(1-powf(f,1.22f))+59*q-2.1f*sinf(a*2.15f)*sinf(q*3.14f);
  float u=smooth(0,.18f,a);
  float sx=sample(water.dx,cx,cy),sy=sample(water.dy,cx,cy);
  cx-=u*14*sx;cy-=u*(13*sy+1.6f*sample(water.z,cx,cy));
  float roll=.29f*draft.tremor+u*(1.9f*sx-.75f*sy)-.40f+5.52f*(f-1)+.46f*sinf(f*tau*2)+.32f*sinf(a*1.65f)-q*.48f;
  float tilt=.65f+u*1.6f*sy+.27f*sinf(f*tau*2.4f)*sinf(f*3.141592f)+.073f*sinf(a*3.2f);
  float sz=1.36f*g*(.84f+.18f*f);
  if(g<.02f)return;
  layer.reset(3);
  auto leafPos=[&](float x,float y,float z=0.f){
   V p=V{x,y,0}.rot(roll)*sz;
   return V{cx+p.x,(cy+p.y*tilt+z*fz)/fy,z};
  };
  C scarlet={228,36,13}, orange={255,78,12},light={255,171,45},deep={145,27,17};
  V root=leafPos(0,0,.4f);
  layer.line(root,leafPos(-6.2f,2),.48f,.25f,C{255,150,29});
  const float lengths[]={6.4f,8.7f,9.3f,11.3f,9.9f,8.3f,5.6f};
  for(int j=0;j<7;j++){
   float h=(j-3)*.65f;
   auto pt=[&](float t,float v,float z=0.f){V b=V{lengths[j]*t,v,0}.rot(h);return leafPos(b.x,b.y,z);};
   float wide=(j==0||j==6?1.26f:1.88f);
   for(float sign:{-1.f,1.f}){
    Point ctr{root,orange};C mid=sign<0?scarlet:orange;
    Point w1{pt(.38f,sign*wide),mid},w2{pt(.57f,sign*wide*.94f),mid},tip{pt(1,0),sign>0?orange:scarlet};
    Point inner{pt(.47f,0,.34f),sign<0?scarlet:C{238,56,11}};
    layer.tri(ctr,w1,inner);layer.tri(inner,w1,w2);layer.tri(inner,w2,tip);
    layer.tri(w1,Point{pt(.535f,sign*wide*1.23f),sign<0?deep:scarlet},w2);
   }
   layer.line(leafPos(0,0,.7f),pt(.78f,0,.6f),.22f,.046f,light);
  }
  for(int y=layer.top/S;y<=layer.bottom/S;y++)for(int x=layer.left/S;x<=layer.right/S;x++){
   C c;float alphaLeaf=0;
   for(int k=0;k<S;k++)for(int l=0;l<S;l++){
    auto &v=layer.v[(y*S+k)*D+x*S+l];c=c+v.c*v.alpha;alphaLeaf+=v.alpha;
   }
   if(alphaLeaf<.1f)continue;
   c=c*(1.f/alphaLeaf);
   if(a>0){
    float glitter=water.sun[y*W+x],sunlit=water.flux[y*W+x];
    c=c*(.988f+.075f*draft.lift+.085f*glitter+.056f*(sunlit-1.f));
   }
   float vis=alphaLeaf/(S*S),u,v; if(t>5.f)vis*=1-bob(x,y,u,v);
   int i=y*W+x;
   if(!vis)continue;
   int sh=at(x+2,y+3);
   if(a>0){
    current[sh]=current[sh]*(1-.36f*vis);noShade[sh]=noShade[sh]*(1-.36f*vis);
   }
   current[i]=mix(current[i],c,vis);noShade[i]=mix(noShade[i],c,vis);
  }
 }
 void render(int frame,Takes& out){
  t=(frame%FR)/60.f;w=t*tau/8.f;
  water.prepare(t,layer);
  current=bed; for(int i=0;i<148*W;i++)if(shoreDist[i]<0)current[i]=water.crown.land[i];
  saveFrame(out[0],current);
  water.normals(frame,false);water.rays();illumination();saveFrame(out[1],current);
  water.normals(frame,true);water.rays();illumination();padPose();
  school();saveFrame(out[2],current);
  surfaceLayer();saveFrame(out[3],current);
  flowers();saveFrame(out[4],current);
  rings();maple();saveFrame(out[5],current);saveFrame(out[6],noShade);
 }
};
int main(int argc,char**argv){
 setup();botany();terrace();materials();bool preview=argc>1&&string(argv[1])=="preview";
 bool isolate=argc>1&&string(argv[1])=="isolate";
 auto sim=make_unique<Water>();
 if(isolate){heightMap.resize(FR);for(auto &h:heightMap)h.fill(0);}
 else sim->solve();
 FILE *f[7];for(int i=0;i<7;i++){
  if(isolate && i!=5)continue;
  string name="repo/build/"+string(isolate?"no-wake":preview?"sample":"stage")+to_string(i+1)+".rgb";
  f[i]=fopen(name.c_str(),"wb");if(!f[i]){perror(name.c_str());return 2;}
 }
 auto log=fopen(isolate?"frames/qa/isolate.csv":preview?"frames/qa/test.csv":"frames/qa/swim.csv","w");
 fprintf(log,"frame,bank0,bank1,bank2,meet01,meet02,meet12,hide0,hide1,hide2,area0,area1,area2,edge0,edge1,edge2\n");
 constexpr int threads=4;
 vector<unique_ptr<State>> state;vector<unique_ptr<Takes>> images;
 for(int k=0;k<threads;k++){state.push_back(make_unique<State>());images.push_back(make_unique<Takes>());}
 for(int j=0;j<(preview?16:FR);j+=threads){
  thread jobs[threads];
  for(int k=0;k<threads;k++)jobs[k]=thread([&,k,j]{
   State &s=*state[k];
   for(int i=0;i<3;i++){s.hit[i]=s.land[i]=s.hidden[i]=s.total[i]=s.edgecut[i]=0;}
   int fr[]={0,35,65,84,95,100,123,142,172,212,246,278,306,354,404,446};s.render(preview?fr[j+k]:j+k,*images[k]);
  });
  for(int k=0;k<threads;k++){
   jobs[k].join();auto &s=*state[k];
   for(int i=0;i<7;i++)if((!isolate||i==5)&&fwrite((*images[k])[i].data(),1,N*3,f[i])!=N*3)return 3;
   fprintf(log,"%d",(j+k)*(preview?30:1));for(auto p:{s.land,s.hit,s.hidden,s.total,s.edgecut})for(int i=0;i<3;i++)fprintf(log,",%d",p[i]);
   fprintf(log,"\n");
  }
 }
 fclose(log);for(int i=0;i<7;i++)if(!isolate||i==5)fclose(f[i]);
}

