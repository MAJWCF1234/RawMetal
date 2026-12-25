#include "SoftwareRenderer.h"
#include "SignArt.h"
#include "../world/CampaignExport.h"
#include "../world/WorldDefinition.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <initializer_list>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
// The interface study, to the pixel. MJ's study is 1600 x 900 and these screens are drawn in its own numbers
// (beginStudy), with the static parts as the study itself drew them (UiBakes.inc, baked by tools/ui/bake_study.js)
// and the live parts set on top in the study's fonts at the study's measured boxes. If something here disagrees
// with the study by more than a pixel or two, the study wins: measure it again, don't eyeball it.
namespace retro {
namespace {
constexpr std::uint32_t rgb(int r,int g,int b){return 0xff000000u|(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|std::uint32_t(b);}
constexpr int Bold=6,Tahoma=7,TahomaBold=8,Mono=9,Impact=2;
struct Spot{int id,x,y,w,h;};
constexpr Spot Spots[]={
#define UI_BAKE(n,id,x,y,w,h) {id,x,y,w,h},
#include "UiBakes.inc"
#undef UI_BAKE
};
unsigned hash(unsigned h){h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return h;}
float noise01(unsigned h){return float(hash(h)&0xffffu)/65535.f;}
std::string upper(std::string s){for(auto& c:s)c=char(std::toupper((unsigned char)c));return s;}
std::string title(std::string s){bool start=true;for(auto& c:s){c=char(start?std::toupper((unsigned char)c):std::tolower((unsigned char)c));start=c==' '||c=='-'||c=='/';}return s;}
}

// Bakes load on first use: the title never pays for the pack's pictures.
const SoftwareRenderer::Texture& SoftwareRenderer::bake(int which){
 auto& t=m_bakes[size_t(which)];
 if(!m_bakeTried[size_t(which)]){m_bakeTried[size_t(which)]=true;try{t=loadTexture(Spots[which].id);}catch(...){t={};}}
 return t;
}
// A picture onto the canvas, nearest texel, its own alpha times alpha. Opaque texels are written, the rest blended.
// light: the study drew it with 'lighter' over the scene. The composite only mixes, so light L goes over as colour L/a at
// a=max(L): the scene keeps (1-a) of itself and gains L, near enough to adding.
void SoftwareRenderer::uiBakeAt(int which,int x,int y,float alpha,int w,int h,bool light){
 const auto& t=bake(which);if(t.pixels.empty()||alpha<=0)return;if(w<0)w=t.width;if(h<0)h=t.height;
 const int W=canvasW(),H=canvasH(),x0=cx(x),y0=cy(y),x1=cx(x+w),y1=cy(y+h);if(x1<=x0||y1<=y0)return;
 const int left=std::max({0,x0,m_bakeClipL}),right=std::min({W,x1,m_bakeClip});if(left>=right)return;
 thread_local std::vector<int> column;column.resize(size_t(right-left));
 for(int px=left;px<right;++px)column[size_t(px-left)]=std::min(t.width-1,(px-x0)*t.width/(x1-x0));
 for(int py=std::max(0,y0);py<std::min(H,y1);++py){const auto* src=t.pixels.data()+size_t(std::min(t.height-1,(py-y0)*t.height/(y1-y0)))*t.width;auto* row=m_pixels.data()+size_t(py)*W;
  for(int px=left;px<right;++px){const auto s=src[column[size_t(px-left)]];const unsigned a=s>>24;if(!a)continue;
   if(light){const float k=alpha*float(a)/255.f;const float r=float((s>>16)&255)*k,g=float((s>>8)&255)*k,bl=float(s&255)*k,m=std::max({r,g,bl});if(m<1)continue;
    const float sc=255.f/m;blendCanvas(px,py,0xff000000u|(std::uint32_t(r*sc)<<16)|(std::uint32_t(g*sc)<<8)|std::uint32_t(bl*sc),m/255.f);continue;}
   if(a==255&&alpha>=1){row[px]=s;continue;}blendCanvas(px,py,s|0xff000000u,alpha*float(a)/255.f);}}
}
void SoftwareRenderer::uiBake(int which,int dx,int dy,float alpha,bool light){uiBakeAt(which,Spots[which].x+dx,Spots[which].y+dy,alpha,-1,-1,light);}
// Nine pieces: the corners as they are, the edges and the middle stretched.
void SoftwareRenderer::uiNine(int which,int x,int y,int w,int h,int border,float alpha){
 const auto& t=bake(which);if(t.pixels.empty())return;const int b=border,tw=t.width,th=t.height;
 auto piece=[&](int sx,int sy,int sw,int sh,int dx,int dy,int dw,int dh){if(sw<=0||sh<=0||dw<=0||dh<=0)return;
  const int X0=cx(dx),Y0=cy(dy),X1=cx(dx+dw),Y1=cy(dy+dh),W=canvasW(),H=canvasH();
  for(int py=std::max(0,Y0);py<std::min(H,Y1);++py){const int ty=sy+std::min(sh-1,(py-Y0)*sh/std::max(1,Y1-Y0));
   for(int px=std::max(0,X0);px<std::min(W,X1);++px){const int tx=sx+std::min(sw-1,(px-X0)*sw/std::max(1,X1-X0));const auto s=t.pixels[size_t(ty)*tw+tx];const unsigned a=s>>24;
    if(a)blendCanvas(px,py,s|0xff000000u,alpha*float(a)/255.f);}}};
 const int mw=tw-2*b,mh=th-2*b,dw=w-2*b,dh=h-2*b;
 piece(0,0,b,b,x,y,b,b);piece(b,0,mw,b,x+b,y,dw,b);piece(tw-b,0,b,b,x+w-b,y,b,b);
 piece(0,b,b,mh,x,y+b,b,dh);piece(b,b,mw,mh,x+b,y+b,dw,dh);piece(tw-b,b,b,mh,x+w-b,y+b,b,dh);
 piece(0,th-b,b,b,x,y+h-b,b,b);piece(b,th-b,mw,b,x+b,y+h-b,dw,b);piece(tw-b,th-b,b,b,x+w-b,y+h-b,b,b);
}
// Type in a box: CSS centres the line in its box, so do we.
int SoftwareRenderer::uiTextIn(int x,int y,int h,const char* s,std::uint32_t c,int face,int size,float alpha,int tracking){
 const int fh=signart::face(face,size).height;return uiText(x,y+(h-fh)/2,s,c,face,size,alpha,tracking);
}
int SoftwareRenderer::uiTextRight(int right,int y,int h,const char* s,std::uint32_t c,int face,int size,float alpha,int tracking){
 const int w=uiTextWidth(s,face,size,tracking);uiTextIn(right-w,y,h,s,c,face,size,alpha,tracking);return w;
}
// kbd: Consolas 15 on worn steel, 28 tall, 7 each side, at least 29 wide. The bake carries 3 of shadow round it.
int SoftwareRenderer::uiKbd(int x,int y,const char* key,bool projected,float alpha){
 const int w=std::max(29,uiTextWidth(key,Mono,15)+16);
 if(projected)uiNine(Bake_k_proj,x-3,y-3,w+6,34,8,alpha);else uiNine(Bake_k_key,x-3,y-3,w+6,34,8,alpha);
 uiTextIn(x+(w-uiTextWidth(key,Mono,15))/2,y,26,key,projected?rgb(232,189,112):rgb(231,222,192),Mono,15,alpha);
 return w;
}
int SoftwareRenderer::uiKeylink(int x,int y,const char* key,const char* what,int size,float alpha){
 const int k=uiKbd(x,y,key,false,alpha);const std::string label=upper(what);
 const int l=uiTextIn(x+k+10,y,28,label.c_str(),rgb(199,206,202),Mono,size,alpha,1);return k+10+l;
}

// ---- The main menu: a hologram thrown from the HX-4 over the CCTV feed of wherever the game is.
namespace {
// The HX-4: the study's emitter (hologram.js draws it flat, in SVG), built here as a solid so it sits in the room.
// Its numbers are the SVG's own: a wedge of a body on the console lip, five vents and two bolts on its face, the
// status lamp, and the lens housing tipped 38 degrees up toward the menu.
// Model space is the SVG's, y flipped (up is +y), z out of the face toward us.
struct V3 {float x=0,y=0,z=0;};
V3 operator+(V3 a,V3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V3 operator*(V3 a,float s){return {a.x*s,a.y*s,a.z*s};}
V3 operator-(V3 a,V3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
struct HxTri {V3 p[3];std::uint32_t colour=0;float glow=0;bool smooth=false;V3 n[3]{};};   // smooth: shade from n, not the face
constexpr float HxFace=26;                       // half the body's depth
constexpr int LipTop=823,LipBottom=844;          // the console lip it is bolted to (the SVG's lip, scaled 1.3)
constexpr float HxTilt=-38*3.14159265f/180;      // the lens housing's turn in the SVG (rotate(-38 124 44))
V3 hx(float x,float y,float z=0){return {x,-y,z};}
void hxQuad(std::vector<HxTri>& out,V3 a,V3 b,V3 c,V3 d,std::uint32_t colour,float glow=0){out.push_back({{a,b,c},colour,glow});out.push_back({{a,c,d},colour,glow});}
// A box from its centre and three half-axes.
void hxBox(std::vector<HxTri>& out,V3 c,V3 u,V3 v,V3 w,std::uint32_t colour,float glow=0){
 auto at=[&](float a,float b,float d){return c+u*a+v*b+w*d;};
 hxQuad(out,at(-1,-1,1),at(1,-1,1),at(1,1,1),at(-1,1,1),colour,glow);hxQuad(out,at(-1,-1,-1),at(-1,1,-1),at(1,1,-1),at(1,-1,-1),colour,glow);
 hxQuad(out,at(-1,1,-1),at(-1,1,1),at(1,1,1),at(1,1,-1),colour,glow);hxQuad(out,at(-1,-1,-1),at(1,-1,-1),at(1,-1,1),at(-1,-1,1),colour,glow);
 hxQuad(out,at(1,-1,-1),at(1,1,-1),at(1,1,1),at(1,-1,1),colour,glow);hxQuad(out,at(-1,-1,-1),at(-1,-1,1),at(-1,1,1),at(-1,1,-1),colour,glow);}
// A cylinder along axis a from `from` for `length`, radius r, n sides, capped.
void hxCylinder(std::vector<HxTri>& out,V3 from,V3 a,V3 u,V3 v,float length,float r,int n,std::uint32_t colour,std::uint32_t cap,float capGlow=0){
 const V3 to=from+a*length;
 for(int i=0;i<n;++i){const float t0=6.2831853f*float(i)/float(n),t1=6.2831853f*float(i+1)/float(n);
  const V3 o0=u*(std::cos(t0)*r)+v*(std::sin(t0)*r),o1=u*(std::cos(t1)*r)+v*(std::sin(t1)*r);
  const V3 n0=o0*(1/r),n1=o1*(1/r);   // round sides shade round
  out.push_back({{from+o0,from+o1,to+o1},colour,0,true,{n0,n1,n1}});out.push_back({{from+o0,to+o1,to+o0},colour,0,true,{n0,n1,n0}});
  out.push_back({{to,to+o0,to+o1},cap,capGlow});out.push_back({{from,from+o1,from+o0},colour,0});}}
// The emitter as it stands at `time`: the ring's turn, the lamp's blink.
std::vector<HxTri> hxModel(float time,V3& lens,V3& lamp){
 std::vector<HxTri> m;m.reserve(700);
 auto shade=[](float y){   // the body's own gradient, top to foot: #3a3a33, #1d1e1a at .45, #0b0c0b
  const float u=std::clamp((y-34)/46.f,0.f,1.f);const float a=u<.45f?u/.45f:1,b=u<.45f?0:(u-.45f)/.55f;
  const int r=int(u<.45f?58+(29-58)*a:29+(11-29)*b),g=int(u<.45f?58+(30-58)*a:30+(12-30)*b),bl=int(u<.45f?51+(26-51)*a:26+(11-26)*b);
  return 0xff000000u|(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|std::uint32_t(bl);};
 // The body: the SVG's profile M34 80 L40 46 L118 34 L140 52 L138 80, given depth.
 const float profile[5][2]={{34,80},{40,46},{118,34},{140,52},{138,80}};
 for(int i=0;i<5;++i){const auto* a=profile[i];const auto* b=profile[(i+1)%5];const float mid=(a[1]+b[1])*.5f;
  hxQuad(m,hx(a[0],a[1],-HxFace),hx(b[0],b[1],-HxFace),hx(b[0],b[1],HxFace),hx(a[0],a[1],HxFace),i==1?0xff4d4b40u:shade(mid));}
 for(int i=1;i<4;++i){const float y=(profile[0][1]+profile[i][1]+profile[i+1][1])/3;
  m.push_back({{hx(profile[0][0],profile[0][1],HxFace),hx(profile[i][0],profile[i][1],HxFace),hx(profile[i+1][0],profile[i+1][1],HxFace)},shade(y),0});
  m.push_back({{hx(profile[0][0],profile[0][1],-HxFace),hx(profile[i+1][0],profile[i+1][1],-HxFace),hx(profile[i][0],profile[i][1],-HxFace)},shade(y),0});}
 const V3 X{1,0,0},Y{0,1,0},Z{0,0,1};
 // Five vents, two bolts and the lamp on the face.
 // The vents are slots, and something warm is running behind them.
 for(int i=0;i<5;++i){hxBox(m,hx(52.f+float(i)*9,65,HxFace+.4f),X*1.4f,Y*7.4f,Z*.5f,0xff070706u);hxBox(m,hx(52.f+float(i)*9,65.5f,HxFace+.55f),X*.55f,Y*5.6f,Z*.4f,0xff4a240au,.3f);}
 // The cable, a real tube now: the SVG's curve M-10 92 C 18 84, 30 80, 44 74, out of the back of the body.
 {V3 prev{};for(int i=0;i<=14;++i){const float u=float(i)/14,a=(1-u)*(1-u)*(1-u),b=3*(1-u)*(1-u)*u,c=3*(1-u)*u*u,d=u*u*u;
   const V3 at=hx(-10*a+18*b+30*c+44*d,92*a+84*b+80*c+74*d,-8);
   if(i){V3 dir=at-prev;const float len=std::sqrt(dir.x*dir.x+dir.y*dir.y);dir=dir*(1/len);hxCylinder(m,prev,dir,{-dir.y,dir.x,0},Z,len,3.5f,10,0xff121210u,0xff121210u);}
   prev=at;}}
 hxCylinder(m,hx(45,76,HxFace),Z,X,Y,.8f,2.2f,8,0xff6a6555u,0xff6a6555u);hxCylinder(m,hx(132,76,HxFace),Z,X,Y,.8f,2.2f,8,0xff6a6555u,0xff6a6555u);
 const float blink=std::fmod(time,1.9f)<.95f?1.f:.25f;   // hxLed: steps(2), on, then a quarter
 hxCylinder(m,hx(98,68,HxFace),Z,X,Y,.9f,2.4f,10,0xff4a2008u,0xff5a2a0cu);   // the lamp, unlit: its blink is laid on live
 lamp=hx(98,68,HxFace+.9f);(void)blink;
 // The housing, turned up toward the menu: the SVG's rect 112-138 by 30-52, its rim (radius 10, at 139) and the
 // glass (radius 8, at 140), along the housing's own axis. The SVG draws it over the body; as a solid it stands
 // proud of the face like a turret, so none of it is lost inside.
 // The turret is turned 30 degrees out toward the picture it throws (the menu floats in front of the console),
 // which the flat drawing could not do: the body stays side on, the glass faces out.
 constexpr float Out=30*3.14159265f/180;
 const V3 axis{std::cos(-HxTilt)*std::cos(Out),std::sin(-HxTilt),std::cos(-HxTilt)*std::sin(Out)};
 V3 across{-axis.y,axis.x,0};{const float l=std::sqrt(across.x*across.x+across.y*across.y);across=across*(1/l);}
 const V3 depthAxis{axis.y*across.z-axis.z*across.y,axis.z*across.x-axis.x*across.z,axis.x*across.y-axis.y*across.x};
 const V3 centre=hx(122.94f,41.02f,HxFace-9);
 hxBox(m,centre,axis*13,across*11,depthAxis*13,0xff24241du);
 hxCylinder(m,centre+axis*12.6f,axis,across,depthAxis,1.6f,10,20,0xff3a3528u,0xff0c0b09u);
 // The glass, as the SVG's radial gradient: dark at the edge, orange, then near white at the heart.
 hxCylinder(m,centre+axis*14.2f,axis,across,depthAxis,.5f,8,20,0xff2a1608u,0xff7a3a12u,1);
 hxCylinder(m,centre+axis*14.7f,axis,across,depthAxis,.25f,5.6f,20,0xff2a1608u,0xffffa04au,1);
 hxCylinder(m,centre+axis*14.95f,axis,across,depthAxis,.2f,2.4f,16,0xff2a1608u,0xfffff0d0u,1);
 lens=centre+axis*15;
 // A focusing collar turning round the barrel, notched so the turn shows, its ticks lit in the hologram's amber.
 const float turn=time*1.3f;
 for(int i=0;i<12;++i){if(i%6==5)continue;
  const float t0=turn+6.2831853f*float(i)/12.f,t1=t0+6.2831853f/12.f*.82f;
  const V3 r0=across*std::cos(t0)+depthAxis*std::sin(t0),r1=across*std::cos(t1)+depthAxis*std::sin(t1);
  const V3 base=centre+axis*11.f,f=axis*1.1f;
  const V3 a0=base+r0*10.4f,a1=base+r1*10.4f,b0=base+r0*12.2f,b1=base+r1*12.2f;
  hxQuad(m,a0+f,a1+f,b1+f,b0+f,0xff4a4234u);hxQuad(m,b0+f,b1+f,b1+f*-1,b0+f*-1,0xff5b5038u);hxQuad(m,a0+f*-1,a1+f*-1,a1+f,a0+f,0xff2a2519u);
  hxQuad(m,b0+f*1.04f,b0+(b1-b0)*.22f+f*1.04f,a0+(a1-a0)*.22f+f*1.04f,a0+f*1.04f,0xffffb04au,.8f);}
 return m;
}
// Where the emitter stands: nearly side on, as the SVG draws it, turned and tipped just enough to be solid; at the study's 1.3 scale, the
// SVG box's origin at -34, 719.2 in the study. The lens is put on the study's (141.2, 760.5) exactly.
struct HxView {float yaw=-5*3.14159265f/180,tilt=7*3.14159265f/180,depth=1100,ox=0,oy=0;};
V3 hxTurn(V3 p,const HxView& v){
 p={p.x-90,p.y+60,p.z};
 const float cy=std::cos(v.yaw),sy=std::sin(v.yaw);p={p.x*cy+p.z*sy,p.y,-p.x*sy+p.z*cy};
 const float ct=std::cos(v.tilt),st=std::sin(v.tilt);return {p.x,p.y*ct-p.z*st,p.y*st+p.z*ct};}
void hxScreen(V3 p,const HxView& v,float& sx,float& sy){const float f=v.depth/(v.depth-p.z);sx=v.ox-34+(90+p.x*f)*1.3f;sy=v.oy+719.2f+(60-p.y*f)*1.3f;}
}
namespace {
// Keyframes as CSS steps() plays them: the value at the start of each step, the fill held before and after.
struct Key {float at,v;};
float keyed(std::initializer_list<Key> keys,float p){
 const Key* prev=keys.begin();if(p<=prev->at)return prev->v;
 for(const Key* k=keys.begin()+1;k!=keys.end();++k){if(p<=k->at){const float u=(p-prev->at)/std::max(1e-4f,k->at-prev->at);return prev->v+(k->v-prev->v)*u;}prev=k;}
 return prev->v;
}
float stepped(float age,float length,int steps){return std::clamp(std::floor(age/length*float(steps))/float(steps),0.f,1.f);}
// holoRoll: a touched line slips down, tears sideways and settles (hologram.css).
void holoRoll(float age,float length,int& dx,int& dy){
 dx=dy=0;if(age<0||age>=length)return;const float p=stepped(age,length,4);
 dx=int(std::lround(keyed({{0,0},{.3f,4},{.55f,-2},{.8f,1},{1,0}},p)));dy=int(std::lround(keyed({{0,-5},{.3f,3},{.55f,-2},{.8f,1},{1,0}},p)));
}
// holoStrike: warming up, each line strikes in, overshoots and steadies. Before its delay it is not there at all.
void holoStrike(float age,float length,int steps,float& alpha,float& tall){
 alpha=1;tall=1;if(age>=length)return;if(age<0){alpha=0;tall=.04f;return;}
 const float p=stepped(age,length,steps);
 alpha=keyed({{0,0},{.25f,1},{.45f,.3f},{.6f,1},{.8f,.75f},{1,1}},p);tall=keyed({{0,.04f},{.25f,1.25f},{.6f,.92f},{1,1}},p);
}
}

// The emitter, baked: a solid rendered once per frame of the collar's turn (it repeats every half turn, 2.4 s, in
// 48 frames), three by three samples a pixel so its edges are clean, into sprites with alpha. The title then only
// lays a sprite down. With the cost paid once, the lighting can be generous: smooth round parts, the hologram's
// amber as the key with a highlight off it and light wrapping round the edges, a cold fill from the room. The lamp
// blinks and the glass breathes live, over the sprite.
namespace {
constexpr int HxFrames=48;constexpr float HxLoop=3.14159265f/1.3f;
}
void SoftwareRenderer::bakeHxFrame(int frame){
 const float k=m_ui;constexpr int S=3;
 V3 lens{},lamp{};const auto model=hxModel(HxLoop*float(frame)/float(HxFrames),lens,lamp);
 HxView view;{float lx=0,ly=0;hxScreen(hxTurn(lens,view),view,lx,ly);view.ox=141.2f-lx;view.oy=760.5f-ly;}
 {float x=0,y=0;hxScreen(hxTurn(lamp,view),view,x,y);m_hxLampX=x;m_hxLampY=y;hxScreen(hxTurn(hx(62,52,HxFace),view),view,x,y);m_hxLabelX=x;m_hxLabelY=y;}
 struct Done {float x,y,z;};
 std::vector<std::array<Done,3>> tris(model.size());std::vector<std::array<V3,3>> normals(model.size());
 float x0=1e9f,y0=1e9f,x1=-1e9f,y1=-1e9f;
 for(size_t i=0;i<model.size();++i){V3 v[3];
  for(int c=0;c<3;++c){v[c]=hxTurn(model[i].p[c],view);float sx=0,sy=0;hxScreen(v[c],view,sx,sy);tris[i][size_t(c)]={sx*k*S,sy*k*S,v[c].z};
   x0=std::min(x0,sx);x1=std::max(x1,sx);y0=std::min(y0,sy);y1=std::max(y1,sy);}
  const V3 a=v[1]-v[0],b=v[2]-v[0];V3 n{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};const float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
  n=len<1e-9f?V3{0,0,1}:n*(1/len);const bool flip=n.z<0;if(flip)n=n*-1.f;   // two-sided
  for(int c=0;c<3;++c){V3 s=model[i].smooth?hxTurn(model[i].p[c]+model[i].n[c],view)-v[c]:n;if(model[i].smooth){const float l=std::sqrt(s.x*s.x+s.y*s.y+s.z*s.z);s=s*(1/std::max(1e-6f,l));if(flip)s=s*-1.f;}normals[i][size_t(c)]=s;}}
 auto& sprite=m_hxFrames[size_t(frame)];
 sprite.x=int(std::floor(x0*k))-1;sprite.y=int(std::floor(y0*k))-1;sprite.w=int(std::ceil(x1*k))+2-sprite.x;sprite.h=std::min(int(std::ceil(y1*k))+2,int(float(LipTop)*k))-sprite.y;
 if(sprite.w<1||sprite.h<1){sprite.ready=true;return;}
 const int bw=sprite.w*S,bh=sprite.h*S;std::vector<float> depth(size_t(bw)*size_t(bh),-1e9f);std::vector<float> rgb3(size_t(bw)*size_t(bh)*3,0.f);
 const V3 key{.55f,.62f,.56f},fill{-.62f,.12f,.78f},half=[&]{V3 h{key.x,key.y,key.z+1};const float l=std::sqrt(h.x*h.x+h.y*h.y+h.z*h.z);return h*(1/l);}();
 for(size_t i=0;i<model.size();++i){
  auto p=tris[i];for(auto& q:p){q.x-=float(sprite.x*S);q.y-=float(sprite.y*S);}
  const auto c=model[i].colour;const float cr=float((c>>16)&255),cg=float((c>>8)&255),cb=float(c&255),glow=model[i].glow;
  const float det=(p[1].y-p[2].y)*(p[0].x-p[2].x)+(p[2].x-p[1].x)*(p[0].y-p[2].y);if(std::fabs(det)<1e-6f)continue;
  const int left=std::max(0,int(std::floor(std::min({p[0].x,p[1].x,p[2].x})))),right=std::min(bw-1,int(std::ceil(std::max({p[0].x,p[1].x,p[2].x}))));
  const int top=std::max(0,int(std::floor(std::min({p[0].y,p[1].y,p[2].y})))),bottom=std::min(bh-1,int(std::ceil(std::max({p[0].y,p[1].y,p[2].y}))));
  const auto& nn=normals[i];
  for(int y=top;y<=bottom;++y)for(int x=left;x<=right;++x){
   const float fx=float(x)+.5f,fy=float(y)+.5f;
   const float a=((p[1].y-p[2].y)*(fx-p[2].x)+(p[2].x-p[1].x)*(fy-p[2].y))/det,b=((p[2].y-p[0].y)*(fx-p[2].x)+(p[0].x-p[2].x)*(fy-p[2].y))/det,cc=1-a-b;
   if(a<0||b<0||cc<0)continue;
   const float z=a*p[0].z+b*p[1].z+cc*p[2].z;const size_t at=size_t(y)*size_t(bw)+size_t(x);if(z<=depth[at])continue;depth[at]=z;
   float r,g,bl;
   if(glow>0){const float s=.35f+.9f*glow;r=cr*s;g=cg*s;bl=cb*s;}
   else{V3 n=nn[0]*a+nn[1]*b+nn[2]*cc;const float l=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);n=n*(1/std::max(1e-6f,l));
    const float kd=std::max(0.f,n.x*key.x+n.y*key.y+n.z*key.z),fd=std::max(0.f,n.x*fill.x+n.y*fill.y+n.z*fill.z);
    const float spec=std::pow(std::max(0.f,n.x*half.x+n.y*half.y+n.z*half.z),28.f)*120.f,rim=std::pow(1-std::max(0.f,n.z),3.f)*.5f*(n.x*.6f+n.y*.8f>0?1.f:.3f);
    r=cr*1.5f*(.42f+.95f*kd+.3f*fd+.6f*rim)+spec;g=cg*1.5f*(.42f+.72f*kd+.34f*fd+.42f*rim)+spec*.8f;bl=cb*1.5f*(.45f+.45f*kd+.42f*fd+.22f*rim)+spec*.55f;}
   rgb3[at*3]=r;rgb3[at*3+1]=g;rgb3[at*3+2]=bl;}
 }
 // Ink, as the SVG strokes its parts (#060605): wherever one part stands well in front of the next, the sample
 // behind goes dark, so the housing stands off the body and the collar off the barrel.
 {std::vector<float> ink(depth);for(int y=1;y<bh-1;++y)for(int x=1;x<bw-1;++x){const size_t at=size_t(y)*size_t(bw)+size_t(x);if(depth[at]<=-1e8f)continue;
   for(const int o:{-1,1})for(const bool vertical:{false,true}){const size_t n=vertical?at+size_t(std::ptrdiff_t(o)*bw):at+size_t(std::ptrdiff_t(o));
    if(depth[n]>-1e8f&&depth[n]-depth[at]>6.f){ink[at]=1e9f;}}}
  for(size_t at=0;at<ink.size();++at)if(ink[at]>=1e9f){rgb3[at*3]=6;rgb3[at*3+1]=6;rgb3[at*3+2]=5;}}
 sprite.px.assign(size_t(sprite.w)*size_t(sprite.h),0u);
 for(int y=0;y<sprite.h;++y)for(int x=0;x<sprite.w;++x){float r=0,g=0,b=0;int n=0;
  for(int sy=0;sy<S;++sy)for(int sx=0;sx<S;++sx){const size_t at=size_t(y*S+sy)*size_t(bw)+size_t(x*S+sx);if(depth[at]<=-1e8f)continue;++n;r+=rgb3[at*3];g+=rgb3[at*3+1];b+=rgb3[at*3+2];}
  if(!n)continue;const float inv=1.f/float(n);
  sprite.px[size_t(y)*size_t(sprite.w)+size_t(x)]=(std::uint32_t(n*255/(S*S))<<24)|(std::uint32_t(std::min(255.f,r*inv))<<16)|(std::uint32_t(std::min(255.f,g*inv))<<8)|std::uint32_t(std::min(255.f,b*inv));}
 // And round the whole of it, a pixel of the same ink.
 {const auto solid=sprite.px;for(int y=0;y<sprite.h;++y)for(int x=0;x<sprite.w;++x){const size_t at=size_t(y)*size_t(sprite.w)+size_t(x);if((solid[at]>>24)>=200)continue;
   int edge=0;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){const int nx=x+dx,ny=y+dy;if(nx>=0&&ny>=0&&nx<sprite.w&&ny<sprite.h)edge=std::max(edge,int(solid[size_t(ny)*size_t(sprite.w)+size_t(nx)]>>24));}
   if(edge>=200){const unsigned a=std::max(unsigned(solid[at]>>24),230u);sprite.px[at]=(a<<24)|0x060605u;}}}
 sprite.ready=true;
}
void SoftwareRenderer::drawStudyEmitter(float time,float glow){
 const float k=m_ui;const int W=canvasW(),Hc=canvasH();
 if(m_hxScale!=k||m_hxFrames.size()!=size_t(HxFrames)){m_hxFrames.assign(size_t(HxFrames),{});m_hxScale=k;}
 const int frame=int(std::fmod(time,HxLoop)/HxLoop*float(HxFrames))%HxFrames;
 if(!m_hxFrames[size_t(frame)].ready)bakeHxFrame(frame);   // each frame the first time it is shown: no hitch up front
 const auto& s=m_hxFrames[size_t(frame)];
 for(int y=0;y<s.h;++y){const int cy=s.y+y;if(cy<0||cy>=Hc)continue;
  for(int x=0;x<s.w;++x){const int cx=s.x+x;if(cx<0||cx>=W)continue;const auto c=s.px[size_t(y)*size_t(s.w)+size_t(x)];const unsigned a=c>>24;if(!a)continue;
   auto& p=m_pixels[size_t(cy)*size_t(W)+size_t(cx)];if(a==255){p=c|0xff000000u;continue;}
   auto mix=[&](int sh){return std::uint32_t((int((p>>sh)&255)*int(255-a)+int((c>>sh)&255)*int(a))/255)<<sh;};p=0xff000000u|mix(16)|mix(8)|mix(0);}}
 // The lamp (hxLed: on, then a quarter, in two steps over 1.9 s) and its halo; the glass is drawHoloLens's.
 {const float on=std::fmod(time,1.9f)<.95f?1.f:.25f;const float lx=m_hxLampX,ly=m_hxLampY;
  for(int y=int((ly-9)*k);y<int((ly+9)*k);++y)for(int x=int((lx-9)*k);x<int((lx+9)*k);++x){if(x<0||y<0||x>=W||y>=Hc)continue;
   const float d=std::hypot((float(x)+.5f)/k-lx,(float(y)+.5f)/k-ly);const float a=(d<3.1f?1.f:.35f*std::exp(-(d-3.1f)*(d-3.1f)/9.f))*on;if(a<.01f)continue;
   auto& p=m_pixels[size_t(y)*size_t(W)+size_t(x)];
   p=0xff000000u|(std::uint32_t(std::min(255,int((p>>16)&255)+int(255*a)))<<16)|(std::uint32_t(std::min(255,int((p>>8)&255)+int(138*a)))<<8)|std::uint32_t(std::min(255,int(p&255)+int(42*a)));}}
 (void)glow;
 uiTextIn(int(m_hxLabelX),int(m_hxLabelY)-11,12,"HX-4 EMITTER",rgb(140,133,113),Mono,9,1,1);
}

// The projector's light, as hologram.js throws it: the cone from the lens to the plane the menu sits on, four
// streaks drifting through it like light through smoke, dust turning over in the beam, rails to the plane's
// corners, one bright line walking its edge, and a sync band climbing through the picture. All of it adds
// (the study's canvas is plus-lighter). Worked out at the study's numbers, filled in 2 x 2 canvas blocks.
void SoftwareRenderer::drawHoloAir(float ms,float flick,float lx,float ly){
 const float k=m_ui;const int W=canvasW(),Hc=canvasH();
 constexpr float PX=79.03f,PY=158.f,PW=531.9f,PH=583.1f;   // the title block and the rows, padded (hologram.js plane)
 struct P {float x,y;};const P L{lx,ly};const P corner[4]={{PX,PY},{PX+PW,PY},{PX+PW,PY+PH},{PX,PY+PH}};
 auto add=[&](int x,int y,float r,float g,float b){
  if(x<0||y<0||x>=W||y>=Hc)return;auto& p=m_pixels[size_t(y)*size_t(W)+size_t(x)];
  const int R=std::min(255,int((p>>16)&255)+int(r)),G=std::min(255,int((p>>8)&255)+int(g)),B=std::min(255,int(p&255)+int(b));
  p=0xff000000u|(std::uint32_t(R)<<16)|(std::uint32_t(G)<<8)|std::uint32_t(B);};
 // The cone is the lens and the plane's corners, wrapped (monotone chain).
 std::vector<P> pts{L,corner[0],corner[1],corner[2],corner[3]};
 std::sort(pts.begin(),pts.end(),[](const P& a,const P& b){return a.x<b.x||(a.x==b.x&&a.y<b.y);});
 auto cross=[](const P& o,const P& a,const P& b){return (a.x-o.x)*(b.y-o.y)-(a.y-o.y)*(b.x-o.x);};
 std::vector<P> hull;
 for(const auto& q:pts){while(hull.size()>1&&cross(hull[hull.size()-2],hull.back(),q)<=0)hull.pop_back();hull.push_back(q);}
 const size_t lower=hull.size()+1;
 for(auto it=pts.rbegin()+1;it!=pts.rend();++it){while(hull.size()>=lower&&cross(hull[hull.size()-2],hull.back(),*it)<=0)hull.pop_back();hull.push_back(*it);}
 hull.pop_back();
 auto inside=[&](float x,float y){for(size_t i=0;i<hull.size();++i){const P& a=hull[i];const P& b=hull[(i+1)%hull.size()];if((b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x)<0)return false;}return true;};
 float reach=1;for(const auto& c:corner)reach=std::max(reach,std::hypot(c.x-L.x,c.y-L.y));
 struct Streak {float dx,dy,len,spread;};Streak streak[4];
 for(int i=0;i<4;++i){const float u=std::sin(ms*.00017f*float(i+1)+float(i)*1.7f)*.5f+.5f;
  const float fx=PX+PW*u,fy=PY+PH*(.15f+.7f*std::fmod(u*1.9f+float(i)*.37f,1.f)),ang=std::atan2(fy-L.y,fx-L.x);
  streak[i]={std::cos(ang),std::sin(ang),std::hypot(fx-L.x,fy-L.y)*1.05f,std::tan(.018f+.012f*float(i))};}
 const float band=PY+PH+40-std::fmod(ms*.075f,PH+120);
 const int x0=std::max(0,int(std::floor(std::min(L.x,PX)*k))),x1=std::min(W,int(std::ceil(std::max(L.x,PX+PW)*k)));
 const int y0=std::max(0,int(std::floor(PY*k))),y1=std::min(Hc,int(std::ceil(std::max(L.y,PY+PH)*k)));
 for(int y=y0;y<y1;y+=2)for(int x=x0;x<x1;x+=2){
  const float sx=(float(x)+1)/k,sy=(float(y)+1)/k;float r=0,g=0,b=0;
  if(inside(sx,sy)){
   const float d=std::hypot(sx-L.x,sy-L.y)/reach;
   // The fill: 255,184,96 at .38 by the lens, .16 a little out, .055 at the middle, .02 at the plane.
   const float a=keyed({{0,.38f},{.06f,.16f},{.45f,.055f},{1,.02f}},d)*flick,cg=keyed({{0,184},{.06f,160},{.45f,150},{1,140}},d),cb=keyed({{0,96},{.06f,70},{.45f,60},{1,60}},d);
   r+=255*a;g+=cg*a;b+=cb*a;
   for(const auto& s:streak){const float vx=sx-L.x,vy=sy-L.y,along=vx*s.dx+vy*s.dy;
    if(along<=0||along>=s.len||std::fabs(vx*s.dy-vy*s.dx)>along*s.spread)continue;
    const float t=along/s.len,sa=.10f*flick*(1-t);r+=255*sa;g+=(190-20*t)*sa;b+=(110-30*t)*sa;}}
  if(sx>=PX&&sx<PX+PW){const float db=std::fabs(sy-band);if(db<26){const float ba=.07f*flick*(1-db/26);r+=255*ba;g+=180*ba;b+=100*ba;}}
  if(r+g+b<.5f)continue;
  add(x,y,r,g,b);add(x+1,y,r,g,b);add(x,y+1,r,g,b);add(x+1,y+1,r,g,b);}
 // Dust turning over in the beam: seventy motes, each crossing from the lens to the plane and round again.
 for(unsigned i=0;i<70;++i){
  const float a0=noise01(i*8+1),side=noise01(i*8+2),down=noise01(i*8+3),size=.4f+noise01(i*8+4)*1.2f,phase=noise01(i*8+5)*6.2831853f,speed=.00002f+noise01(i*8+6)*.00005f;
  const float along=std::fmod(a0+speed*ms,1.f),tx=corner[0].x+(corner[1].x-corner[0].x)*side,ty=corner[0].y+(corner[3].y-corner[0].y)*down;
  const float x=L.x+(tx-L.x)*along+std::sin(ms*.0007f+phase)*6,y=L.y+(ty-L.y)*along+std::cos(ms*.0009f+phase)*4;
  if(!inside(x,y))continue;
  const float twinkle=.5f+.5f*std::sin(ms*.004f*size+phase),a=(.22f*(1-along)+.05f)*twinkle*flick;
  const float side2=size*k,cover=std::min(1.f,side2*side2);const int cx0=int(x*k),cy0=int(y*k),n=std::max(1,int(side2+.5f));
  for(int yy=0;yy<n;++yy)for(int xx=0;xx<n;++xx)add(cx0+xx,cy0+yy,255*a*cover,214*a*cover,150*a*cover);}
 // A thin line of light from the lens, fading from one colour to the other, splatted into the four pixels round it.
 auto ray=[&](P to,float width,float r0,float g0,float b0,float a0,float r1,float g1,float b1,float a1){
  const float len=std::hypot(to.x-L.x,to.y-L.y)*k;const int steps=std::max(2,int(len));const float w=std::min(1.f,width*k*.75f);
  for(int i=0;i<=steps;++i){const float t=float(i)/float(steps),px=(L.x+(to.x-L.x)*t)*k-.5f,py=(L.y+(to.y-L.y)*t)*k-.5f;
   const float a=(a0+(a1-a0)*t)*w,r=(r0+(r1-r0)*t)*a,g=(g0+(g1-g0)*t)*a,b=(b0+(b1-b0)*t)*a;
   const int ix=int(std::floor(px)),iy=int(std::floor(py));const float fx=px-float(ix),fy=py-float(iy);
   add(ix,iy,r*(1-fx)*(1-fy),g*(1-fx)*(1-fy),b*(1-fx)*(1-fy));add(ix+1,iy,r*fx*(1-fy),g*fx*(1-fy),b*fx*(1-fy));
   add(ix,iy+1,r*(1-fx)*fy,g*(1-fx)*fy,b*(1-fx)*fy);add(ix+1,iy+1,r*fx*fy,g*fx*fy,b*fx*fy);}};
 for(const auto& c:corner)ray(c,1,255,190,110,.32f*flick,255,170,80,.05f*flick);
 // The scan beam: a bright line from the lens that walks the plane's edge, a lap every eleven seconds or so.
 const float lap=2*(PW+PH),walk=std::fmod(ms*.11f,lap);
 const P edge=walk<PW?P{PX+walk,PY}:walk<PW+PH?P{PX+PW,PY+walk-PW}:walk<2*PW+PH?P{PX+PW-(walk-PW-PH),PY+PH}:P{PX,PY+PH-(walk-2*PW-PH)};
 ray(edge,1.4f,255,220,160,.5f*flick,255,180,90,.08f*flick);
 {const float a=.55f*flick;for(int yy=int((edge.y-1.5f)*k);yy<int((edge.y+1.5f)*k);++yy)for(int xx=int((edge.x-1.5f)*k);xx<int((edge.x+1.5f)*k);++xx)add(xx,yy,255*a,220*a,160*a);}
}

// The glass itself: a hot spot on the lens, over the model.
void SoftwareRenderer::drawHoloLens(float lx,float ly,float flick){
 const float k=m_ui;const int W=canvasW(),Hc=canvasH();constexpr float R=34;
 for(int y=std::max(0,int((ly-R)*k));y<std::min(Hc,int((ly+R)*k)+1);++y)for(int x=std::max(0,int((lx-R)*k));x<std::min(W,int((lx+R)*k)+1);++x){
  const float d=std::hypot((float(x)+.5f)/k-lx,(float(y)+.5f)/k-ly)/R;if(d>=1)continue;
  const float a=keyed({{0,.9f},{.25f,.35f},{1,0}},d)*flick,g=keyed({{0,236},{.25f,170},{1,140}},d),b=keyed({{0,200},{.25f,80},{1,60}},d);
  auto& p=m_pixels[size_t(y)*size_t(W)+size_t(x)];
  const int R8=std::min(255,int((p>>16)&255)+int(255*a)),G8=std::min(255,int((p>>8)&255)+int(g*a)),B8=std::min(255,int(p&255)+int(b*a));
  p=0xff000000u|(std::uint32_t(R8)<<16)|(std::uint32_t(G8)<<8)|std::uint32_t(B8);}
}

void SoftwareRenderer::drawHologramTitle(const Game& game,unsigned tick){
 (void)tick;
 const auto saved=beginStudy();
 struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 const auto& h=game.holo();const float time=h.time,ms=time*1000.f;
 const float k=m_ui;const int W=canvasW(),Hc=canvasH();
 // Mains hum in the light: a slow breath, a faster shiver, and now and then a sag.
 const float sag=std::sin(ms*.0031f)>.985f?.55f:1.f,flick=(.86f+.08f*std::sin(ms*.0021f)+.05f*std::sin(ms*.031f+1.3f))*sag;
 // The CCTV feed. Changing it leaves the last picture burning on the phosphor (kept a quarter size every frame)
 // while the new one rolls in: down, up past it and settling, over-bright for the first steps.
 if(h.camera!=m_holoSeenCamera){if(m_holoSeenCamera>=0&&!m_holoLast.empty()){m_holoGhost=m_holoLast;m_holoGhostW=m_holoLastW;m_holoGhostH=m_holoLastH;m_holoGhostAt=h.cameraAt;}m_holoSeenCamera=h.camera;}
 {m_holoLastW=std::max(1,W/4);m_holoLastH=std::max(1,Hc/4);m_holoLast.resize(size_t(m_holoLastW)*size_t(m_holoLastH));
  for(int y=0;y<m_holoLastH;++y)for(int x=0;x<m_holoLastW;++x)m_holoLast[size_t(y)*size_t(m_holoLastW)+size_t(x)]=m_pixels[size_t(y*4)*size_t(W)+size_t(x*4)];}
 if(const float age=time-h.cameraAt;age>=0&&age<.5f){
  const float p=stepped(age,.5f,5),shift=keyed({{0,-38},{.4f,14},{.7f,-4},{1,0}},p),bright=keyed({{0,1.9f},{.4f,1.25f},{1,1}},p),contrast=keyed({{0,.7f},{.4f,1},{1,1}},p);
  const int dy=int(std::lround(shift*k));const std::vector<std::uint32_t> world(m_pixels.begin(),m_pixels.begin()+std::ptrdiff_t(size_t(W)*size_t(Hc)));
  auto tone=[&](std::uint32_t c){auto ch=[&](int v){return std::clamp(int(((float(v)*bright/255.f-.5f)*contrast+.5f)*255.f),0,255);};
   return 0xff000000u|(std::uint32_t(ch(int((c>>16)&255)))<<16)|(std::uint32_t(ch(int((c>>8)&255)))<<8)|std::uint32_t(ch(int(c&255)));};
  for(int y=0;y<Hc;++y){const int from=y-dy;for(int x=0;x<W;++x)m_pixels[size_t(y)*size_t(W)+size_t(x)]=from<0||from>=Hc?0xff000000u:tone(world[size_t(from)*size_t(W)+size_t(x)]);}}
 if(const float age=time-m_holoGhostAt;age>=0&&age<1.15f&&!m_holoGhost.empty()){
  const float u=age/1.15f,e=1-(1-u)*(1-u);   // ease-out
  const float op=keyed({{0,.62f},{.2f,.48f},{1,0}},e),tx=keyed({{0,0},{.2f,3},{1,7}},e),ty=keyed({{0,0},{.2f,-2},{1,0}},e);
  const float gx=float(m_holoGhostW)/1600.f,gy=float(m_holoGhostH)/900.f;
  for(int y=0;y<Hc;++y){const float sy=450+((float(y)+.5f)/k-ty-450)/1.025f;const float fy=std::clamp(sy*gy-.5f,0.f,float(m_holoGhostH-1));const int iy=std::min(int(fy),m_holoGhostH-2>0?m_holoGhostH-2:0);const float wy=fy-float(iy);
   for(int x=0;x<W;++x){const float sx=800+((float(x)+.5f)/k-tx-800)/1.025f;const float fx=std::clamp(sx*gx-.5f,0.f,float(m_holoGhostW-1));const int ix=std::min(int(fx),m_holoGhostW-2>0?m_holoGhostW-2:0);const float wx=fx-float(ix);
    auto luma=[&](int gxi,int gyi){const auto c=m_holoGhost[size_t(std::min(gyi,m_holoGhostH-1))*size_t(m_holoGhostW)+size_t(std::min(gxi,m_holoGhostW-1))];return (.3f*float((c>>16)&255)+.59f*float((c>>8)&255)+.11f*float(c&255))/255.f;};
    const float l=(luma(ix,iy)*(1-wx)+luma(ix+1,iy)*wx)*(1-wy)+(luma(ix,iy+1)*(1-wx)+luma(ix+1,iy+1)*wx)*wy;
    // sepia, pushed hard toward amber, a little brighter; then screened over the new feed
    const float cr=std::min(1.f,l*1.45f),cg=std::min(1.f,l*.86f),cb=std::min(1.f,l*.30f);
    auto& p=m_pixels[size_t(y)*size_t(W)+size_t(x)];const float br=float((p>>16)&255)/255.f,bg=float((p>>8)&255)/255.f,bb=float(p&255)/255.f;
    p=0xff000000u|(std::uint32_t((br+cr*(1-br)*op)*255.f)<<16)|(std::uint32_t((bg+cg*(1-bg)*op)*255.f)<<8)|std::uint32_t((bb+cb*(1-bb)*op)*255.f);}}}
 // The veil, then the dust in the room's air (the study's #air: 110 motes drifting right and down).
 uiBake(Bake_t_shade);
 for(unsigned i=0;i<110;++i){
  const float x0=noise01(i*5+11)*1600,y0=noise01(i*5+12)*900,r=noise01(i*5+13),b=noise01(i*5+14);
  const float x=std::fmod(x0+ms*.008f*r,1600.f),y=std::fmod(std::fmod(y0+std::sin(ms*.0006f+x0)*18+ms*.005f,900.f)+900.f,900.f),rad=(.35f+r*1.4f)*k,a=.09f+.3f*b;
  for(int yy=int(y*k-rad-1);yy<=int(y*k+rad+1);++yy)for(int xx=int(x*k-rad-1);xx<=int(x*k+rad+1);++xx){
   if(xx<0||yy<0||xx>=W||yy>=Hc)continue;const float d=std::hypot(float(xx)+.5f-x*k,float(yy)+.5f-y*k);const float cover=std::clamp(rad+.5f-d,0.f,1.f)*a;if(cover<=0)continue;
   auto& p=m_pixels[size_t(yy)*size_t(W)+size_t(xx)];auto mix=[&](int c,int to){return std::uint32_t(float(c)+(float(to)-float(c))*cover);};
   p=0xff000000u|(mix(int((p>>16)&255),255)<<16)|(mix(int((p>>8)&255),226)<<8)|mix(int(p&255),173);}}
 // The light, the projector it comes out of, and the glass.
 constexpr float LensX=141.2f,LensY=760.5f;
 drawHoloAir(ms,flick,LensX,LensY);
 drawHoloLens(LensX,LensY,flick);   // hologram.js draws the hot spot on its canvas, under the emitter
 drawStudyEmitter(time,.82f+.18f*(.5f+.5f*std::sin(time*2.244f)));   // hxLens: .82 to 1 and back over 2.8 s each way
 // The lip: the study's dark rail with its brass top edge, -34 to 187.
 for(int y=int(float(LipTop)*k);y<std::min(Hc,int(float(LipBottom)*k));++y)for(int x=0;x<std::min(W,int(187*k));++x){
  const float u=((float(x)+.5f)/k+34)/221.f,mid=1-std::fabs(u-.5f)*2;
  m_pixels[size_t(y)*size_t(W)+size_t(x)]=y==int(float(LipTop)*k)?rgb(91,80,56):rgb(int(20+23*mid),int(17+20*mid),int(13+12*mid));}
 // The emitter's shadow on the rail (the study's drop-shadow 0 6px 8px): darkest under its middle, soft at the ends.
 for(int y=int(float(LipTop)*k)+1;y<std::min(Hc,int(float(LipTop+12)*k));++y)for(int x=std::max(0,int(4*k));x<std::min(W,int(160*k));++x){
  const float sx=(float(x)+.5f)/k,sy=(float(y)+.5f)/k-float(LipTop),along=1-std::pow(std::fabs(sx-82)/78.f,2.f),a=.62f*std::max(0.f,along)*(1-sy/12.f);
  auto& p=m_pixels[size_t(y)*size_t(W)+size_t(x)];p=0xff000000u|(std::uint32_t(float((p>>16)&255)*(1-a))<<16)|(std::uint32_t(float((p>>8)&255)*(1-a))<<8)|std::uint32_t(float(p&255)*(1-a));}
 // The surveillance overlay over all of it: a fine scanline every fourth line and a sweep down the picture every
 // eight seconds (projection.css's .surveillance at .7, its bar at .56).
 for(int y=0;y<Hc;++y){
  const float sy=(float(y)+.5f)/k;auto* row=&m_pixels[size_t(y)*size_t(W)];
  float darken=0,sweep=0;
  if(int(sy)%4==0)darken=.15f*.7f;
  {const float top=(-.7f+1.4f*std::fmod(ms/8000.f,1.f))*900.f,f=(sy-top)/900.f;
   sweep=(f<.36f||f>.507f?0.f:f<.497f?(f-.36f)/(.497f-.36f)*.075f:f<.5f?.075f+(f-.497f)/.003f*(.369f-.075f):.369f*(1-(f-.5f)/.007f))*.56f*.7f;}
  if(darken<=0&&sweep<=0)continue;
  for(int x=0;x<W;++x){auto& p=row[x];float r=float((p>>16)&255),g=float((p>>8)&255),b=float(p&255);
   if(darken>0){r+=(2-r)*darken;g+=(10-g)*darken;b+=(14-b)*darken;}
   if(sweep>0){r+=(155-r)*sweep;g+=(243-g)*sweep;b+=(255-b)*sweep;}
   p=0xff000000u|(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|std::uint32_t(b);}}
 // The desk: brand and footer, then the pieces that move.
 uiBake(Bake_t_base);
 const bool tearing=time>=h.tearFrom&&time<h.tearTo;
 const float boot=time-h.boot;
 auto piece=[&](int which,int dx,int dy,float alpha,float tall,bool light=false){
  if(alpha<=0)return;const auto& s=Spots[which];
  if(std::fabs(tall-1)<.001f){uiBake(which,dx,dy,alpha,light);return;}
  const int hh=std::max(1,int(std::lround(float(s.h)*tall)));uiBakeAt(which,s.x+dx,s.y+dy+(s.h-hh)/2,alpha,s.w,hh,light);};
 // The title block strikes in first; on a tear it slips left as the rows slip right.
 {float alpha=1,tall=1;holoStrike(boot,.7f,7,alpha,tall);const int dx=tearing?-5:0,dy=tearing?1:0;
  piece(Bake_t_title,dx,dy,alpha,tall);
  if(alpha>0&&tall>.9f&&std::fmod(time,1.07f)<.535f)fill(463+dx,287+dy,8,17,rgb(232,174,92),alpha);}   // the caret after "you still on shift?"
 const int navX=tearing?7:0;
 piece(Bake_t_wire,navX,0,1,1);
 // The rows: each strikes in a little after the last; the lit one rolls when it is lit and hums after.
 const int selected=game.titleSelection();
 for(int row=0;row<6;++row){const bool on=row==selected;const int which=Bake_t_row0_n+row*2+(on?1:0);
  float alpha=1,tall=1;holoStrike(boot-.18f-.07f*float(row),.55f,6,alpha,tall);
  int dx=navX,dy=0;if(on){int rx=0,ry=0;holoRoll(time-h.rowAt,.34f,rx,ry);dx+=rx;dy+=ry;}
  const float lit=on?1.f:.8f+.2f*flick;
  piece(which,dx,dy,alpha*lit,tall);
  if(on&&time-h.rowAt>.34f){const float hum=.5f-.5f*std::cos((time-h.rowAt-.34f)*6.2831853f/2.4f);piece(which,dx,dy,alpha*.18f*hum,tall,true);}
  if(row==TitleMultiplayer&&alpha>0){const std::string word=game.sessionWord();const bool ok=game.sessionUsable();
   const auto& s=Spots[which];uiTextRight(s.x+s.w-38+dx,s.y+s.h/2-10+dy,20,word.c_str(),ok?rgb(255,176,74):word=="OFFLINE"?rgb(255,86,69):rgb(255,176,74),Mono,13,(on?1.f:.7f)*alpha,2);}}
 // The feed's card: which camera of four, where; it rolls when the feed changes.
 {int dx=0,dy=0;holoRoll(time-h.cameraAt,.4f,dx,dy);
  // Keep the brass lettering legible even over the pool of molten metal.
  // Feather the shadow out across the scene, leaving the live feed visible.
  for(int y=std::max(0,int(510*k));y<std::min(Hc,int(890*k));++y){
   const float v=(y/k-700.f)/190.f;
   for(int x=std::max(0,int(970*k));x<W;++x){
    const float u=(x/k-1490.f)/520.f,a=std::clamp(1-u*u-v*v,0.f,1.f);
    if(a>0)blendCanvas(x,y,rgb(6,6,5),.75f*a*a*(3-2*a));
   }
  }
  piece(Bake_t_cam,dx,dy,1,1);
  std::string place=game.titleCameraLocation();
  std::string district=game.world().custom()?game.world().customMapName():!game.world().campaign()?"Ashfall":CampaignMapNames[game.level()];
  place=title(place);while(place.size()>4&&uiTextWidth(place.c_str(),Tahoma,28,1)>303)place=place.substr(0,place.size()-4)+"...";
  char numbers[24];std::snprintf(numbers,sizeof numbers,"%02d / %02d",h.camera+1,Game::TitleCameras);
  const int width=uiTextRight(1496+dx,644+dy,23,numbers,rgb(255,176,74),Mono,16,1,2);
  district=upper(district);
  while(district.size()>4&&uiTextWidth(district.c_str(),Mono,16,2)>145)district=district.substr(0,district.size()-4)+"...";
  uiTextRight(1496+dx-width-14,644+dy,23,(district+"  CCTV").c_str(),rgb(232,174,92),Mono,16,1,2);
  uiTextRight(1496+dx,672+dy,35,place.c_str(),rgb(255,224,166),Tahoma,28,1,1);
  piece(Bake_t_feed,dx,dy,1,1);
  // The lit bar: the feed being shown, with its glow (#ffb04a, 0 0 8px).
  constexpr int barX[Game::TitleCameras]={1247,1296,1346,1397},barY[Game::TitleCameras]={739,739,740,740},barW[Game::TitleCameras]={35,36,37,38};
  const int i=std::clamp(h.camera,0,Game::TitleCameras-1),bx=barX[i]+dx,by=barY[i]+dy,bw=barW[i];
  for(int y=int((by-9)*k);y<int((by+14)*k);++y)for(int x=int((bx-9)*k);x<int((bx+bw+9)*k);++x){
   if(x<0||y<0||x>=W||y>=Hc)continue;const float sx=(float(x)+.5f)/k,sy=(float(y)+.5f)/k;
   const float ox=std::max({0.f,float(bx)-sx,sx-float(bx+bw)}),oy=std::max({0.f,float(by)-sy,sy-float(by+5)}),d=std::hypot(ox,oy);
   const float a=d<=0?.76f:.5f*std::exp(-d*d/18.f);if(a<.004f)continue;
   auto& p=m_pixels[size_t(y)*size_t(W)+size_t(x)];
   p=0xff000000u|(std::uint32_t(std::min(255,int((p>>16)&255)+int(255*a)))<<16)|(std::uint32_t(std::min(255,int((p>>8)&255)+int(176*a)))<<8)|std::uint32_t(std::min(255,int(p&255)+int(74*a)));}}
 // The build line where the study kept its own.
 {std::string version=titleBuild();if(auto gap=version.find("  ");gap!=std::string::npos)version.replace(gap,2," / ");uiTextRight(1518,848,18,version.c_str(),rgb(184,181,164),Mono,15,1,2);}
}

// ---- The HUD, the study's four corners.
void SoftwareRenderer::drawStudyHudCard(const Game& game,float hud){
 const auto saved=beginStudy();
 uiBake(Bake_h_pin,0,0,hud);
 const auto& p=game.player();const char* zone=game.world().zoneName(p.pos,p.z);
 std::string place=zone?zone:game.world().custom()?game.world().customMapName():!game.world().campaign()?"ASHFALL / SURFACE":CampaignMapNames[game.level()];
 place=upper(place);int tall=32;while(tall>22&&uiTextWidth(place.c_str(),Impact,tall,1)>338)--tall;   // a long name is set smaller, and only then cut
 while(place.size()>4&&uiTextWidth(place.c_str(),Impact,tall,1)>338)place=place.substr(0,place.size()-4)+"...";
 char chapter[32];if(game.world().custom())std::snprintf(chapter,sizeof chapter,"CUSTOM MAP");else if(!game.world().campaign())std::snprintf(chapter,sizeof chapter,"ASHFALL");else std::snprintf(chapter,sizeof chapter,"CHAPTER %d",campaignChunkLabel(game.level()).chapter);
 uiTextIn(97,39,19,chapter,rgb(248,190,115),Mono,16,hud,2);
 uiTextIn(99,67,32,place.c_str(),rgb(7,8,7),Impact,tall,.68f*hud,1);uiTextIn(97,64,32,place.c_str(),rgb(223,215,188),Impact,tall,hud,1);
 int y=103;
 char b[64];std::snprintf(b,sizeof b,"%d CONTACTS REMAIN",game.enemiesRemaining());if(!game.enemies().empty()&&game.countsContacts()){uiTextIn(97,y,17,b,rgb(184,181,159),Mono,14,hud,1);y+=22;}
 if(game.world().hasLift()&&game.world().liftPhase()!=World::LiftPhase::Crashed){uiTextIn(97,y,17,upper(game.world().liftStatus()).c_str(),rgb(248,190,115),Mono,14,hud,1);y+=22;}
 if(game.audioMuted())uiTextIn(97,y,17,"AUDIO MUTED  [M]",rgb(184,181,159),Mono,14,1,1);else if(!game.musicEnabled())uiTextIn(97,y,17,"MUSIC OFF  [N]",rgb(184,181,159),Mono,14,1,1);
 endStudy(saved);
}
// Under the radar, the keys worth knowing, right-aligned to the study's belt.
void SoftwareRenderer::drawStudyBelt(const Game& game,float hud){
 const auto saved=beginStudy();
 std::vector<std::pair<std::string,const char*>> keys{{game.padPrompt("I"),"Pack"}};if(game.hasFlashlight())keys.push_back({game.padPrompt("F"),"Light"});keys.push_back({game.padPrompt("ESC"),"Menu"});
 int w=0;for(auto& [k,what]:keys)w+=std::max(29,uiTextWidth(k.c_str(),Mono,15)+16)+10+uiTextWidth(upper(what).c_str(),Mono,11,1)+12;w-=12;
 const int y=minimapSize(game)?179:24;int x=1572-w;for(auto& [k,what]:keys)x+=uiKeylink(x,y,k.c_str(),what,11,.95f*hud)+12;
 endStudy(saved);
}
void SoftwareRenderer::drawStudyVitals(const Game& game,float hud){
 const auto saved=beginStudy();
 const auto& p=game.player();const bool critical=p.health<30;const auto tone=critical?rgb(255,86,69):rgb(179,205,164);
 const float pulse=critical&&(int(game.elapsed()*4)&1)?.55f:1.f;
 uiBake(Bake_h_cross,0,0,hud);
 char b[16];std::snprintf(b,sizeof b,"%d",std::max(0,int(p.health)));const int hw=uiTextIn(74,786,41,b,tone,Impact,34,hud,2);
 uiEkg(74+hw+6,797,60,19,tone,.9f*hud,game.elapsed(),p.health);
 for(int i=0;i<12;++i){const bool lit=p.health>i*100.f/12.f;const int x=46+i*13;frame(x,828,11,7,rgb(175,219,212),.32f*hud);if(lit)fill(x+1,829,9,5,tone,.95f*pulse*hud);}
 // Her breath, only while there is a question about it.
 if(game.air()<.995f){const float air=game.air();const auto blue=air<.25f?rgb(255,86,69):rgb(150,214,232);const float beat=air<.25f&&(int(game.elapsed()*5)&1)?.5f:1.f;
  uiTextIn(46,752,13,"AIR",blue,Bold,13,hud,1);for(int i=0;i<12;++i){const int x=46+i*13;frame(x,769,11,7,rgb(175,219,212),.32f*hud);if(air>i/12.f)fill(x+1,770,9,5,blue,.95f*beat*hud);}}
 // And her legs, where a map gets tired of being sprinted through (MULTIPLAYER stamina=).
 if(game.stamina()<.995f){const float left=game.stamina();const int up=game.air()<.995f?36:0;const auto tone=game.winded()?rgb(255,86,69):rgb(233,177,92);
  uiTextIn(46,752-up,13,game.winded()?"OUT OF BREATH":"STAMINA",tone,Bold,13,hud,1);for(int i=0;i<12;++i){const int x=46+i*13;frame(x,769-up,11,7,rgb(175,219,212),.32f*hud);if(left>i/12.f)fill(x+1,770-up,9,5,tone,.95f*hud);}}
 uiBake(Bake_h_eye,0,0,hud);
 const int lit=int(std::lround(game.playerExposure()*5.f)),loud=int(std::ceil(game.playerNoise()*5.f-.01f));
 for(int i=0;i<5;++i)fill(71+i*10,852,7,5,i<lit?rgb(255,194,123):rgb(193,210,205),(i<lit?1.f:.28f)*hud);
 for(int i=0;i<5;++i)fill(71+i*10,860,7,3,i<loud?rgb(236,233,222):rgb(193,210,205),(i<loud?.85f:.2f)*hud);
 std::snprintf(b,sizeof b,"%02d MED",game.medkits());uiTextIn(155,846,17,b,rgb(184,181,159),Mono,14,hud,1);
 endStudy(saved);
}
void SoftwareRenderer::drawStudyAmmo(const Game& game,float hud){
 const auto saved=beginStudy();
 const auto paint=rgb(247,191,105);char b[64];
 if(game.unarmed()){uiTextIn(1443,795,13,"UNARMED",paint,Bold,13,hud);uiTextIn(1443,808,49,game.guarding()?"GUARD":"FISTS",rgb(223,215,188),Impact,45,hud,2);endStudy(saved);return;}
 const auto ammo=game.hudAmmo();const auto w=ammo.weapon;
 const char* gun=w==WeaponId::Shotgun?"SHOTGUN":w==WeaponId::Handgun?"HANDGUN":w==WeaponId::MachinePistol?"MAC-11":w==WeaponId::Sniper?"SNIPER":"";
 std::snprintf(b,sizeof b,"%s%s%s",upper(ammo.caliber).c_str(),*gun?" / ":"",gun);uiTextIn(1443,795,13,b,paint,Bold,13,hud);
 std::snprintf(b,sizeof b,"%02d",ammo.loaded);uiTextIn(1443,808,49,b,ammo.loaded==0?rgb(255,86,69):paint,Impact,45,hud,2);
 uiTextRight(1558,814,14,"RESERVE",rgb(210,201,175),Bold,12,hud,1);
 std::snprintf(b,sizeof b,"%02d",ammo.reserve);uiTextRight(1558,830,25,b,rgb(225,218,192),Mono,22,hud);
 // A pip a round across the study's 115: six shells at its own size, longer magazines finer, the MAC-11 in two rows.
 const int cap=std::max(1,ammo.capacity),rows=cap>16?2:1,per=(cap+rows-1)/rows;const float pitch=std::min(19.6f,116.f/per);const int pw=std::max(2,int(pitch*.86f)),ph=rows>1?3:6;
 for(int i=0;i<cap;++i){const int c=i%per,r=i/per;fill(1443+int(c*pitch),860+r*4,pw,ph,i<ammo.loaded?paint:rgb(193,210,205),(i<ammo.loaded?1.f:.28f)*hud);}
 endStudy(saved);
}
// A said thing near the middle: the study's projected prompt. "E / TAKE IT" puts the key in a keycap.
void SoftwareRenderer::drawStudyPrompt(int bottom,const char* message,std::uint32_t accent){
 const auto saved=beginStudy();(void)accent;
 std::string text=message,key;
 if(auto slash=text.find(" / ");slash!=std::string::npos&&slash<=6){key=text.substr(0,slash);text=text.substr(slash+3);}
 text=title(text);
 const int textW=std::min(900,uiTextWidth(text.c_str(),Tahoma,20)),kw=key.empty()?0:std::max(29,uiTextWidth(key.c_str(),Mono,15)+16)+12;
 const int w=textW+kw+52,h=39,x=800-w/2,y=bottom*5/2-h;
 m_promptBoxes.push_back({x,y,w,h});
 for(int i=0;i<w;++i){const float u=float(i)/float(w-1),a=u<.12f?u/.12f:u>.88f?(1-u)/.12f:1.f;fill(x+i,y,1,h,rgb(2,8,9),.74f*a);}
 int tx=x+26;if(!key.empty()){uiKbd(tx,y+5,key.c_str(),true);tx+=kw;}
 uiTextIn(tx,y,h,text.c_str(),rgb(221,216,190),Tahoma,20);
 endStudy(saved);
}

// Info lines (InfoLines.cpp): the blue "i" and a line of small print, lower right, newest at the bottom. They keep off
// whatever the prompts in the middle are saying this frame.
void SoftwareRenderer::drawInfoLines(const Game& game){
 if(game.infoLines().empty()||game.dead()||game.won())return;
 const auto saved=beginStudy();const float s=m_ui;
 // Rounded by distance, on the canvas's own pixels: at 1600 across, a stepped corner is all you would see.
 auto round=[&](float x,float y,float w,float h,float r,std::uint32_t c,float a){
  const float X=x*s,Y=y*s,W=w*s,H=h*s,R=std::min({r*s,W*.5f,H*.5f});
  for(int py=int(Y)-1;py<=int(Y+H)+1;++py)for(int px=int(X)-1;px<=int(X+W)+1;++px){
   const float qx=std::fabs(float(px)+.5f-X-W*.5f)-W*.5f+R,qy=std::fabs(float(py)+.5f-Y-H*.5f)-H*.5f+R;
   const float d=std::hypot(std::max(qx,0.f),std::max(qy,0.f))+std::min(std::max(qx,qy),0.f)-R,cover=std::clamp(.5f-d,0.f,1.f);
   if(cover>0&&px>=0&&py>=0&&px<canvasW()&&py<canvasH())blendCanvas(px,py,c,a*cover);}};
 int foot=776;
 for(auto line=game.infoLines().rbegin();line!=game.infoLines().rend();++line){
  const float a=Game::infoAlpha(*line);const auto rows=studyWrap(game.padPrompt(line->text.c_str()),Mono,17,620,3);
  int w=0;for(const auto& row:rows)w=std::max(w,uiTextWidth(row.c_str(),Mono,17));w+=66;
  const int h=14+21*int(rows.size()),x=1572-w;int y=foot-h;
  for(bool moved=true;moved;){moved=false;for(const auto& b:m_promptBoxes)if(x<b[0]+b[2]&&x+w>b[0]&&y<b[1]+b[3]+4&&y+h+4>b[1]){y=b[1]-h-6;moved=true;}}
  round(float(x),float(y),float(w),float(h),9,rgb(16,18,20),.72f*a);
  const float ix=float(x)+21,iy=float(y)+float(h)*.5f;
  round(ix-13,iy-13,26,26,13,rgb(226,233,240),a);round(ix-11.5f,iy-11.5f,23,23,11.5f,rgb(34,98,204),a);
  round(ix-9.5f,iy-10.5f,19,10,5,rgb(120,168,240),.38f*a);   // the shine every one of these has had since 1995
  round(ix-1.9f,iy-7.6f,3.8f,3.8f,1.9f,rgb(255,255,255),a);round(ix-1.7f,iy-2.2f,3.4f,9.6f,.6f,rgb(255,255,255),a);
  int row=y+7;for(const auto& text:rows){uiTextIn(x+45,row,21,text.c_str(),rgb(236,236,230),Mono,17,a);row+=21;}
  foot=y-6;}
 endStudy(saved);
}
// Photo mode's keys along the foot of the picture, and the bars of a shot the map is showing. Nothing at all on the frame
// that is being saved.
void SoftwareRenderer::drawCameraCard(const Game& game){
 const auto saved=beginStudy();const auto& p=game.photo();
 if(game.shot().on){const auto& s=game.shot();const float in=std::clamp(std::min(s.time,s.length-s.time)/.45f,0.f,1.f);
  if(s.bars){const int bar=int(std::lround(96*in*in*(3-2*in)));fill(0,0,1600,bar,rgb(0,0,0),1);fill(0,900-bar,1600,bar,rgb(0,0,0),1);}
  if(s.time>1.2f&&s.length>3)uiKeylink(1430,852,game.padPrompts()?"A":"SPACE","Skip",15,.55f*in);
  endStudy(saved);return;}
 if(p.shoot){endStudy(saved);return;}
 const bool pad=game.padPrompts();
 if(p.saidFor>0&&!p.said.empty()){const int w=uiTextWidth(p.said.c_str(),Mono,17)+40;const float a=std::min(1.f,p.saidFor*3);fill(800-w/2,60,w,34,rgb(2,8,9),.7f*a);uiTextIn(800-w/2+20,60,34,p.said.c_str(),rgb(232,189,112),Mono,17,a);}
 if(p.help&&!p.playing){
  const char* soft[]={"Background","Background: soft","Background: softer"};char marks[32];std::snprintf(marks,sizeof marks,p.marks.empty()?"Mark":"Mark (%d)",int(p.marks.size()));
  const std::vector<std::pair<const char*,const char*>> keys=pad?std::vector<std::pair<const char*,const char*>>{{"RT","Take it"},{"DPAD","Zoom"},{"LT","Hide this"},{"B","Leave"}}:
   std::vector<std::pair<const char*,const char*>>{{"CLICK","Take it"},{"WHEEL","Zoom"},{"E",p.her?"Hide body":"Show body"},{"F",soft[p.soft]},{"R",marks},{"Z","Undo mark"},{"G","Run the marks"},{"RIGHT CLICK","Hide this"},{"ESC","Leave"}};
  int wide=-26;for(const auto& k:keys)wide+=std::max(29,uiTextWidth(k.first,Mono,15)+16)+10+uiTextWidth(upper(k.second).c_str(),Mono,14)+int(upper(k.second).size())+26;
  const int x0=800-wide/2;fill(x0-24,836,wide+48,44,rgb(2,8,9),.72f);int x=x0;for(const auto& k:keys)x+=uiKeylink(x,844,k.first,k.second,14,1)+26;}
 endStudy(saved);
}

// ---- The plate pages' kit.
float SoftwareRenderer::wearAt(int x,int y){
 const auto& t=bake(Bake_u_wear);if(t.pixels.empty())return 1;
 int u=int(float(x)/m_ui)-m_wearX,v=int(float(y)/m_ui)-m_wearY;u%=t.width;v%=t.height;if(u<0)u+=t.width;if(v<0)v+=t.height;
 return float(t.pixels[size_t(v)*t.width+u]>>24)/255.f;
}
// Worn type: the study's h1/h2 (and its rows) are masked by the paper wear and carry a hard 2,3 shadow under the mask.
int SoftwareRenderer::uiWorn(int x,int y,int h,const char* s,std::uint32_t c,int face,int size,int tracking,float shadow){
 m_wearOn=true;m_wearX=x;m_wearY=y;
 if(shadow>0)uiTextIn(x+2,y+3,h,s,rgb(7,8,7),face,size,shadow,tracking);
 const int w=uiTextIn(x,y,h,s,c,face,size,1,tracking);m_wearOn=false;return w;
}
// Every plate page's frame: the veil, the mark and where you are, the steel plate and its worn heading, the keys
// along the foot and the build in the corner. The study's numbers, all of them.
void SoftwareRenderer::studyPlate(const char* sub,const char* crumbA,const char* crumbB,const char* heading,const std::vector<std::pair<std::string,std::string>>& keys){
 fill(0,0,1600,900,rgb(6,7,6),.62f);
 uiBake(Bake_s_logo);
 uiTextIn(140,55,22,"DEPTHWORKS",rgb(226,223,202),TahomaBold,18,1,3);
 uiTextIn(140,80,17,upper(sub).c_str(),rgb(174,192,186),Mono,14,1,2);
 const int bw=uiTextRight(1518,66,20,upper(crumbB).c_str(),rgb(232,174,92),Mono,17,1,2);
 uiTextRight(1518-bw-30,66,20,"/",rgb(170,182,180),Mono,17,1,2);uiTextRight(1518-bw-79,66,20,upper(crumbA).c_str(),rgb(170,182,180),Mono,17,1,2);
 uiBake(Bake_s_plate);
 uiWorn(85,140,78,upper(heading).c_str(),rgb(226,223,202),Impact,78,1);
 fill(82,813,1436,1,rgb(200,188,153),.32f);
 int x=82;for(const auto& [k,l]:keys)x+=uiKeylink(x,843,k.c_str(),l.c_str())+33;
 std::string v=titleBuild();if(auto gap=v.find("  ");gap!=std::string::npos)v.replace(gap,2," / ");
 uiTextRight(1518,848,18,v.c_str(),rgb(184,181,164),Mono,15,1,2);
}
// A row: the painted plate when chosen (with its arrow), its number, its name in worn Tahoma; or a value at the right.
void SoftwareRenderer::studyChoice(int x,int y,int w,const char* index,const char* label,bool selected,const char* value){
 if(selected)uiBakeAt(Bake_s_choice_s,x-8,y-8,1,w+16,72);
 m_wearOn=true;m_wearX=x;m_wearY=y;
 if(index)uiTextIn(x+14,y+20,19,index,selected?rgb(117,71,21):rgb(135,148,148),Mono,16);
 const int lx=index?x+54:x+20;
 if(!selected)uiTextIn(lx+1,y+4,54,label,rgb(0,0,0),TahomaBold,29,.35f,2);
 uiTextIn(lx,y+2,54,label,selected?rgb(25,21,14):rgb(209,213,207),TahomaBold,29,1,2);
 if(value)uiTextRight(x+w-20,y+2,54,value,selected?rgb(25,21,14):rgb(232,174,92),Mono,17,1,1);
 else if(selected)studyArrow(x+w-46,y+22,rgb(25,21,14));
 m_wearOn=false;
}
// The study's arrow svg: 26 x 20, a two-pixel shaft and head.
void SoftwareRenderer::studyArrow(int x,int y,std::uint32_t c,float alpha){
 fill(x+1,y+9,22,2,c,alpha);for(int i=0;i<9;++i){fill(x+16+i,y+1+i,2,2,c,alpha);fill(x+16+i,y+17-i,2,2,c,alpha);}
}
// The right column's top: a thin rule with the paint's tick at its left end.
void SoftwareRenderer::studyBracket(int x,int y,int w){fill(x,y,w,2,rgb(186,198,188),.467f);fill(x,y-1,44,3,rgb(232,174,92),1);}
// One readout line: the key small and dim at the left, the value at the right, a rule under.
void SoftwareRenderer::studySpread(int x,int y,int w,const char* key,const char* value,std::uint32_t tone){
 uiTextIn(x,y+19,18,key,rgb(184,181,164),Mono,15,1,2);uiTextRight(x+w,y+16,24,value,tone,Tahoma,20);fill(x,y+56,w,1,rgb(200,188,153),.32f);
}
std::vector<std::string> SoftwareRenderer::studyWrap(const std::string& text,int face,int size,int width,size_t lines){
 std::vector<std::string> out;std::string line,word;
 for(char ch:text+' '){if(ch!=' '){word+=ch;continue;}if(word.empty())continue;const std::string next=line.empty()?word:line+' '+word;
  if(!line.empty()&&uiTextWidth(next.c_str(),face,size)>width){out.push_back(line);line=word;}else line=next;word.clear();}
 if(!line.empty())out.push_back(line);
 if(out.size()>lines){out.resize(lines);out.back()+="...";}
 return out;
}

// ---- SAVE and LOAD: the study's strips, and its dialog for the confirmations.
void SoftwareRenderer::drawStudySaves(const Game& game){
 if(!hardwarePresentsWindow())for(auto&p:m_pixels)p=shade(p,.25f);
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 using Page=Game::MenuPage;const auto page=game.menuPage();
 const bool saving=page==Page::Save||page==Page::Overwrite,confirm=page==Page::Overwrite||page==Page::ConfirmLoad;
 const auto cream=rgb(226,223,202),amber=rgb(232,174,92);
 const std::vector<std::pair<std::string,std::string>> keys{{"ESC","Back"},{"ARROWS","Navigate"},{"ENTER","Select"}};
 studyPlate(game.menuFromTitle()?"From the title":"Gameplay is paused",game.menuFromTitle()?"Main menu":"Paused",saving?"Save game":"Load game",saving?"Save game":"Load game",keys);
 // A slot's label is "SLOT 1 / MAP 12 / 34 MIN / HP 82" or "SLOT 1 / EMPTY"; the strip wants it in pieces.
 struct Slot{std::string head,name,sub,tag;bool empty=true;int level=-1;};
 auto parse=[&](const std::string& label){Slot s;std::vector<std::string> part;size_t at=0;
  for(size_t gap;(gap=label.find(" / ",at))!=std::string::npos;at=gap+3)part.push_back(label.substr(at,gap-at));part.push_back(label.substr(at));
  s.head=part[0];if(s.head.rfind("SLOT ",0)==0&&s.head.size()==6)s.head="SLOT 0"+s.head.substr(5);
  if(part.size()>=4&&part[1].rfind("MAP ",0)==0){s.empty=false;s.level=std::atoi(part[1].c_str()+4);
   s.name=s.level>=0&&s.level<int(std::size(CampaignMapNames))?title(CampaignMapNames[s.level]):part[1];
   s.sub=part[2]+" UNDERGROUND";s.tag=part[3].rfind("HP ",0)==0?part[3].substr(3)+" HP":part[3];}
  else{s.name=part.size()>1&&part[1]!="EMPTY"?title(part[1]):"Empty slot";s.sub=part.size()>1&&part[1]=="EMPTY"?"NOTHING LEFT HERE":"";}
  return s;};
 const int strips=MenuLayout::strips(page==Page::Save,page==Page::Load);
 const int rows=game.menuRows(),pick=std::clamp(game.menuSelection(),0,std::max(0,rows-1));
 Slot chosen;bool chosenSlot=false;
 for(int r=0;r<(confirm?0:rows);++r){const auto box=MenuLayout::row(r,strips,false);const bool on=r==pick;
  if(r>=strips){const char* label=game.menuFromTitle()?"BACK TO TITLE":"BACK";studyChoice(box.x,box.y,box.w,"--",label,on);continue;}
  const Slot s=parse(r==3?game.checkpointLabel():game.slotLabel(r));if(on){chosen=s;chosenSlot=true;}
  if(on)uiBakeAt(Bake_s_slot_s,box.x-8,box.y-8);
  const int tx=box.x+15,ty=box.y+14;
  if(s.empty){frame(tx,ty,156,88,rgb(200,188,153),.32f);uiTextIn(tx+(156-uiTextWidth("+",Tahoma,24))/2,ty,88,"+",on?rgb(25,21,14):rgb(213,218,214),Tahoma,24);}
  else{fill(tx,ty,156,88,rgb(12,14,12),.88f);frame(tx,ty,156,88,rgb(200,188,153),.32f);
   char n[8];std::snprintf(n,sizeof n,"%02d",s.level);uiTextIn(tx+(156-uiTextWidth(n,Impact,44,1))/2,ty,88,n,amber,Impact,44,.85f,1);}
  const auto faint=on?rgb(45,37,24):rgb(184,181,164);
  uiTextIn(box.x+195,box.y+19,18,s.head.c_str(),faint,Mono,15,1,2);
  uiTextIn(box.x+195,box.y+40,33,s.name.c_str(),on?rgb(25,21,14):rgb(213,218,214),Tahoma,24);
  if(!s.sub.empty())uiTextIn(box.x+195,box.y+78,18,s.sub.c_str(),faint,Mono,15,1,2);
  if(!s.tag.empty())uiTextRight(box.x+755,box.y+48,19,s.tag.c_str(),on?rgb(117,71,21):amber,Bold,16,1,2);}
 // The right: what the chosen slot holds, or what the page is for.
 if(!confirm){constexpr int rx=927,rw=588;studyBracket(rx,251,rw);
  uiTextIn(rx,274,20,chosenSlot?chosen.head.c_str():"",amber,Bold,17,1,3);
  std::string name=upper(chosenSlot?chosen.name:std::string(game.menuFromTitle()?"Back to the title":"Back to the pause"));
  while(name.size()>4&&uiTextWidth(name.c_str(),Impact,54,1)>rw)name=name.substr(0,name.size()-4)+"...";
  uiWorn(rx,325,54,name.c_str(),cream,Impact,54,1);
  if(chosenSlot&&!chosen.empty)uiTextIn(rx,395,31,(chosen.sub+(chosen.tag.empty()?"":"  /  "+chosen.tag)).c_str(),rgb(195,201,198),Tahoma,22);
  fill(rx,442,rw,1,rgb(200,188,153),.32f);
  const char* line=saving?(chosenSlot&&!chosen.empty?"Saving here writes over what is in this slot. It asks first.":"Leave a mark to come back to."):
   (chosenSlot&&chosen.empty?"Nothing was ever left here.":"Go back to a mark you left. What you have not saved is lost.");
  int y=459;for(const auto& l:studyWrap(line,Tahoma,22,rw,2)){uiTextIn(rx,y,31,l.c_str(),rgb(184,181,164),Tahoma,22);y+=31;}
  if(!game.menuMessage().empty())uiTextIn(rx,y+16,20,upper(game.menuMessage()).c_str(),amber,Mono,15,1,2);
  return;}
 // The confirmation: the study's veil and dialog, CANCEL and the deed.
 fill(0,0,1600,900,rgb(4,10,13),.79f);
 uiBakeAt(Bake_s_dialog,MenuLayout::DialogX-24,MenuLayout::DialogY-24);
 uiTextIn(474,320,20,"CONFIRM ACTION",amber,Bold,17,1,3);
 uiWorn(474,358,54,page==Page::Overwrite?"OVERWRITE THIS SLOT?":"LOAD THIS SAVE?",cream,Impact,54,1);
 uiTextIn(474,430,31,page==Page::Overwrite?"The game already in this slot is replaced.":"What you have not saved is lost.",rgb(195,201,198),Tahoma,22);
 for(int r=0;r<2;++r){const auto box=MenuLayout::row(r,0,true);const bool on=r==pick;
  uiBakeAt(on?Bake_s_solid_s:Bake_s_solid_n,box.x-8,box.y-8);
  const char* deed=r==0?"CANCEL":page==Page::Overwrite?"OVERWRITE":"LOAD";
  const int w=uiTextIn(box.x+24,box.y,box.h,deed,on?rgb(25,21,14):rgb(19,17,14),TahomaBold,20,1,2);
  if(box.x+24+w<box.x+153)studyArrow(box.x+161,box.y+17,on?rgb(25,21,14):rgb(19,17,14));}   // a long word keeps the room
 if(!game.menuMessage().empty())uiTextIn(474,600,20,upper(game.menuMessage()).c_str(),amber,Mono,15,1,2);
}

// ---- In play: the cards that open over the game, drawn as the study draws them.

// A key in its little box and what it does after it; returns the width taken.
int SoftwareRenderer::studyKey(int x,int y,const char* key,const char* label,bool lit){
 const int kw=uiTextWidth(key,Mono,15)+16;
 fill(x,y,kw,28,rgb(0,0,0),.35f);frame(x,y,kw,28,lit?rgb(232,174,92):rgb(151,137,107),1);
 uiTextIn(x+8,y,28,key,lit?rgb(232,174,92):rgb(231,222,192),Mono,15);
 return kw+10+uiTextIn(x+kw+10,y,28,label,rgb(199,206,202),Mono,16,1,1);
}

// Terminals and personnel computers: the study's CRT in its housing. A conversation runs line by line under who is
// talking; a plain log shows its title and its two paragraphs. The housing and its strips are the study's own pixels.
void SoftwareRenderer::drawStudyTerminal(const Game& game,int index,const char* header,const char* status){
 const auto& log=game.world().terminals()[size_t(index)];
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 fill(0,0,1600,900,rgb(0,0,0),.45f);
 uiBake(Bake_c_term);
 const auto bright=rgb(161,243,173),head=rgb(153,239,172),quiet=rgb(121,175,144),mine=rgb(124,163,139),pale=rgb(180,255,203);
 const auto messages=game.terminalMessages(index);
 auto who=[](const std::string& caption){const auto colon=caption.find(':');return colon==std::string::npos?std::string():caption.substr(0,colon);};
 auto said=[](const std::string& caption){auto colon=caption.find(':');std::string s=colon==std::string::npos?caption:caption.substr(colon+1);while(!s.empty()&&s.front()==' ')s.erase(0,1);return s;};
 std::string other;for(const auto* cue:messages){const std::string w=who(cue->caption);if(!w.empty()&&w!="YOU"){other=w;break;}}
 std::string title=header?header:"";
 uiTextIn(342,126,34,title.c_str(),head,Bold,23);
 uiTextRight(1258,126,34,messages.empty()?"LOCAL":"DIRECT LINE",head,Mono,23);
 struct Line{std::string who,text;std::uint32_t c;};std::vector<Line> body;
 constexpr int TextX=459,Width=1261-TextX;
 if(messages.empty()){
  uiTextIn(339,191,51,log.title,bright,Mono,23);
  for(const char* value:{log.line1,log.line2}){for(const auto& l:studyWrap(value,Mono,23,1261-339,8))body.push_back({"",l,bright});body.push_back({"","",bright});}
 }else{
  const std::string status=(other.empty()?std::string("SOMEONE"):other)+" IS MESSAGING YOU.";uiTextIn(339,191,51,status.c_str(),quiet,Mono,23);
  for(const auto* cue:messages){const std::string w=who(cue->caption);const bool own=w=="YOU";bool first=true;
   for(const auto& l:studyWrap(said(cue->caption),Mono,23,Width,4)){body.push_back({first?w:"",l,own?mine:bright});first=false;}}
 }
 const bool typing=game.terminalConversationActive(index);
 constexpr int Rows=10;const int start=std::max(0,int(body.size())-(Rows-(typing?1:0)));int y=262;
 for(int i=start;i<int(body.size());++i,y+=39){const auto& l=body[size_t(i)];
  if(messages.empty())uiTextIn(339,y,34,l.text.c_str(),l.c,Mono,23);
  else{if(!l.who.empty())uiTextIn(339,y,34,l.who.c_str(),l.c,Mono,23);uiTextIn(TextX,y,34,l.text.c_str(),l.c,Mono,23);}}
 if(typing&&int(game.elapsed()*2)%2==0)fill(messages.empty()?339:TextX,y+4,13,27,head,1);
 // The strip along the bottom: putting it down, where the log stands, the other way out.
 const char* close=m_vrRendering?"[ GRIP ] Close":"[ E ] Close";
 uiTextIn(342+(248-uiTextWidth(close,Mono,20,1))/2,684,43,close,rgb(0,25,14),Mono,20,1,1);
 const std::string state=status?status:"";uiTextIn(743,684,43,state.c_str(),pale,Mono,20,1,1);
 uiTextRight(1258,684,43,typing?"Incoming":"End of log",pale,Mono,20,1,1);
}

// Notes, letters and sticky notes: the study's card, held square. A hand writes the notes; a printer the letters.
// Whoever wrote it had to fit it on the card, so a long one is written smaller.
void SoftwareRenderer::drawStudyPaper(const Game& game,int index){
 const auto& paper=game.world().terminals()[size_t(index)];
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Hand=10;
 fill(0,0,1600,900,rgb(0,0,0),.55f);
 uiBake(Bake_c_paper);
 const auto& spot=Spots[Bake_c_paper];const int x0=spot.x+30,y0=spot.y+30,w=spot.w-60,h=spot.h-60;
 const bool letter=paper.readable==Readable::Letter,sticky=paper.readable==Readable::Sticky;
 const char* kind=letter?"A LETTER  /  PRINTED":sticky?"A STICKY NOTE  /  HANDWRITING":"A NOTE  /  HANDWRITING";
 uiTextIn(x0+60,y0+50,22,kind,rgb(35,40,45),Mono,17,1,1);
 const int face=letter?Mono:Hand;const auto ink=letter?rgb(38,38,42):rgb(40,54,81);
 const int left=x0+64,width=w-128,top=y0+118,bottom=y0+h-36;
 int size=letter?24:36,lineH=0;std::vector<std::vector<std::string>> parts;
 for(;size>=14;size-=2){lineH=size*16/10;parts.clear();int rows=0;
  for(const char* text:{paper.title,paper.line1,paper.line2}){if(!text||!*text)continue;parts.push_back(studyWrap(text,face,size,width,40));rows+=int(parts.back().size());}
  if(top+rows*lineH+int(parts.size()-1)*lineH/2<=bottom)break;}
 int y=top;
 for(const auto& part:parts){for(const auto& l:part){if(y+lineH>bottom+lineH/3)break;
   // Pen does not keep a straight margin; type does.
   const int drift=letter?0:((y*7)/13)%5-2;uiTextIn(left+drift,y,lineH,l.c_str(),ink,face,size);y+=lineH;}
  y+=lineH/2;}
 const char* hint=m_vrRendering?"GRIP  /  Put it down":"E  /  Put it down";
 uiTextIn(800-uiTextWidth(hint,Mono,16,1)/2,y0+h+34,28,hint,rgb(214,208,190),Mono,16,1,1);
}

// The end of a run: where it ended, the word for it, a line under it and the way on. Death is red; the rest bone.
void SoftwareRenderer::studyEnd(const char* where,const char* headline,bool red,const char* line,const char* button,float dim){
 fill(0,0,1600,900,rgb(0,0,0),dim);
 gradient(0,250,1600,150,rgb(0,0,0),0.f,.55f,false);gradient(0,400,1600,250,rgb(0,0,0),.55f,0.f,false);
 std::string eyebrow=where;for(auto& c:eyebrow)c=char(std::toupper((unsigned char)c));
 uiTextIn(800-uiTextWidth(eyebrow.c_str(),Bold,17,3)/2,301,20,eyebrow.c_str(),rgb(232,174,92),Bold,17,1,3);
 std::string big=headline;for(auto& c:big)c=char(std::toupper((unsigned char)c));
 const int hw=uiTextWidth(big.c_str(),Impact,105,3);uiWorn(800-hw/2,352,105,big.c_str(),red?rgb(255,86,69):rgb(226,223,202),Impact,105,3);
 uiTextIn(800-uiTextWidth(line,Tahoma,22)/2,473,31,line,rgb(195,201,198),Tahoma,22);
 if(button&&*button){const int bw=uiTextWidth(button,TahomaBold,20,2)+100,bx=800-bw/2;
  uiBakeAt(Bake_s_solid_s,bx-8,537,1,bw+16,70);uiTextIn(bx+24,545,54,button,rgb(25,21,14),TahomaBold,20,1,2);studyArrow(bx+bw-44,562,rgb(25,21,14));}
}

}
