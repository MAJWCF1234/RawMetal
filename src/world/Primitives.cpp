#include "Primitives.h"
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace retro {
namespace {
constexpr float MaxRiser=PrimMaxRiser,Tread=PrimTread,RampStep=PrimRampStep;
static_assert(MaxRiser<PlayerStep&&RampStep<PlayerStep);
// Sizes a player reads as right: a 1.2 m stair at 0.28 m treads, a 2.2 m door,
// a 1 m rail, a 3 m storey (PrimitiveKinds.h).
const auto& kinds=prim::kinds;

// The primitive's frame: u across it, v along its facing, both from its centre.
struct Frame {
 float x,y;int facing;
 Vec2 forward()const{constexpr Vec2 f[]={{0,1},{1,0},{0,-1},{-1,0}};return f[facing];}
 Vec2 across()const{auto f=forward();return {f.y,-f.x};}
 Vec2 at(float u,float v)const{auto a=across(),f=forward();return {x+a.x*u+f.x*v,y+a.y*u+f.y*v};}
};
// How far out an ellipse is at s along its r. (As a lambda in the loop that uses it, the optimizer made one box a course no
// width at all. It is out here where it cannot be clever about it.)
float edge(float r,float q,float s){const float e=std::fabs(s)/r;return e>=1?0.f:q*std::sqrt(1-e*e);}
}

void expandPrimitive(const Primitive& p,std::vector<Structure>& out){
 const prim::KindInfo* kind=prim::find(p.kind);
 if(!kind)throw std::runtime_error("unknown primitive kind '"+std::string(p.kind)+"'");
 if(p.facing<0||p.facing>3)throw std::runtime_error("primitive facing "+std::to_string(p.facing)+" must be 0-3");
 const auto size=prim::resolve(p.kind,p.w,p.d,p.h);const float w=size.w,h=size.h,d=size.d;
 const int risers=int(std::ceil(h/MaxRiser-1e-4f));
 const int megasteps=int(std::ceil(h/.45f-1e-4f));
 if(p.w<0||p.d<0||p.h<0||w<=0||d<=0||h<=0)throw std::runtime_error("primitive "+std::string(p.kind)+" sizes must be positive");
 const Frame frame{p.x,p.y,p.facing};const float hw=w*.5f,hd=d*.5f,z=p.z;
 auto box=[&](float u0,float u1,float v0,float v1,float bottom,float top,int material,bool solid,bool rail=false,std::uint8_t shape=ShapeBox){
  if(u1<=u0||v1<=v0||top<=bottom)return;
  auto a=frame.at(u0,v0),b=frame.at(u1,v1);
  out.push_back({std::min(a.x,b.x),std::min(a.y,b.y),std::max(a.x,b.x),std::max(a.y,b.y),bottom,top,rail,material,solid,shape,std::uint8_t(p.facing)});out.back().turn=p.turn;out.back().fixedHeight=p.more.fixed;};
 auto part=[&](float u0,float u1,float v0,float v1,float bottom,float top){box(u0,u1,v0,v1,bottom,top,p.material,p.solid);};
 auto proxy=[&](float u0,float u1,float v0,float v1,float bottom,float top){if(p.solid)box(u0,u1,v0,v1,bottom,top,CollisionProxyMaterial,true);};
 auto shape=[&](std::uint8_t s){box(-hw,hw,-hd,hd,z,z+h,p.material,false,false,s);};
 const auto& k=p.kind;
 if(k=="box"||k=="pillar")part(-hw,hw,-hd,hd,z,z+h);
 else if(k=="stairs"){
  // Rises toward its facing in equal risers no taller than 0.17 m.
  for(int i=0;i<risers;++i)part(-hw,hw,-hd+d*i/risers,-hd+d*(i+1)/risers,z,z+h*(i+1)/risers);
 }else if(k=="ramp"){
  // Collides as 0.1 m steps at the slope's mid height, inside the step-up limit.
  shape(ShapeRamp);const int steps=int(std::ceil(h/RampStep-1e-4f));
  for(int i=0;i<steps;++i)proxy(-hw,hw,-hd+d*i/steps,-hd+d*(i+1)/steps,z,z+h*(i+.5f)/steps);
 }else if(k=="column"){
  shape(ShapeColumn);const float r=std::min(hw,hd);
  proxy(-r*.92f,r*.92f,-r*.38f,r*.38f,z,z+h);proxy(-r*.38f,r*.38f,-r*.92f,r*.92f,z,z+h);proxy(-r*.7f,r*.7f,-r*.7f,r*.7f,z,z+h);
 }else if(k=="arch"){
  const auto arch=archOpening(w,h);
  if(arch.spring<0||archClearance(arch)<PlayerHeadroom)throw std::runtime_error("arch "+std::to_string(w)+" x "+std::to_string(h)+" is too low to walk through: make it taller or wider");
  shape(ShapeArch);proxy(-hw,-arch.half,-hd,hd,z,z+h);proxy(arch.half,hw,-hd,hd,z,z+h);
  constexpr int slices=8;
  for(int i=0;i<slices;++i){const float u0=-arch.half+2*arch.half*i/slices,u1=-arch.half+2*arch.half*(i+1)/slices,m=(u0+u1)*.5f;
   proxy(u0,u1,-hd,hd,z+arch.spring+std::sqrt(std::max(0.f,arch.half*arch.half-m*m)),z+h);}
 }else if(k=="vault"){
  if(hw<=VaultShell||h<=VaultShell)throw std::runtime_error("vault must be wider and taller than its 0.3 m shell");
  shape(ShapeVault);constexpr int slices=10;const float inner=hw-VaultShell;
  for(int i=0;i<slices;++i){const float u0=-hw+w*i/slices,u1=-hw+w*(i+1)/slices,m=(u0+u1)*.5f;
   const float outer=h*std::sqrt(std::max(0.f,1-m*m/(hw*hw))),under=std::fabs(m)<inner?(h-VaultShell)*std::sqrt(std::max(0.f,1-m*m/(inner*inner))):0.f;
   proxy(u0,u1,-hd,hd,z+under,z+std::max(outer,under+.05f));}
 }else if(k=="doorframe"){
  // Jambs and head around a w x h opening in a wall d thick, proud of both faces.
  constexpr float frameWidth=.12f,proud=.04f;
  part(-hw-frameWidth,-hw,-hd-proud,hd+proud,z,z+h+frameWidth);part(hw,hw+frameWidth,-hd-proud,hd+proud,z,z+h+frameWidth);
  part(-hw,hw,-hd-proud,hd+proud,z+h,z+h+frameWidth);
 }else if(k=="window"){
  // A ribbon window from sill (z) to head: projecting sill, head, mullions, glass.
  part(-hw-.1f,hw+.1f,-hd,hd+.12f,z-.08f,z);part(-hw,hw,-hd,hd,z+h,z+h+.1f);
  const int panes=std::max(1,int(std::round(w/1.2f)));
  for(int i=0;i<=panes;++i){const float u=-hw+w*i/panes;part(std::max(-hw,u-.03f),std::min(hw,u+.03f),-.05f,.05f,z,z+h);}
  box(-hw,hw,-.015f,.015f,z,z+h,17,p.solid);
 }else if(k=="fins"){
  // 0.1 m fins, the gaps between them narrower than a player: a screen you see through.
  const int count=std::max(2,int(std::ceil((w-.1f)/(.1f+2*PlayerRadius*.95f)))+1);
  for(int i=0;i<count;++i){const float u=-hw+.05f+(w-.1f)*i/(count-1);part(u-.05f,u+.05f,-hd,hd,z,z+h);}
 }else if(k=="canopy"){
  // A cantilevered slab whose underside is z, with a fascia lip at the front.
  part(-hw,hw,-hd,hd,z,z+h);part(-hw,hw,hd-.08f,hd,z-.15f,z);
 }else if(k=="railing")box(-hw,hw,-hd,hd,z,z+h,p.material,p.solid,true);
 else if(k=="corbel"){
  // Three steps, deepening upward from the wall at the back.
  for(int i=0;i<3;++i)part(-hw,hw,-hd,-hd+d*(i+1)/3,z+h*i/3,z+h*(i+1)/3);
 } else if(k=="plinth"){part(-hw+.06f,hw-.06f,-hd+.06f,hd-.06f,z,z+h-.08f);part(-hw,hw,-hd,hd,z+h-.08f,z+h);}
 // Openings: the panel around a hole you can see and shoot through.
 else if(k=="slit"){const float o=std::min(.125f,hw*.4f);part(-hw,-o,-hd,hd,z,z+h);part(o,hw,-hd,hd,z,z+h);part(-o,o,-hd,hd,z,z+.6f);part(-o,o,-hd,hd,z+h-.4f,z+h);}
 else if(k=="clerestory"){const float e=std::min(.3f,hw*.3f),s0=std::max(z,z+h-.8f),s1=z+h-.4f;
  part(-hw,hw,-hd,hd,z,s0);part(-hw,hw,-hd,hd,s1,z+h);part(-hw,-hw+e,-hd,hd,s0,s1);part(hw-e,hw,-hd,hd,s0,s1);}
 else if(k=="embrasure"){const float o=std::min(.4f,hw*.5f),s0=z+std::min(1.f,h*.35f),s1=std::min(z+h-.2f,s0+2*o);
  part(-hw,-o,-hd,hd,z,z+h);part(o,hw,-hd,hd,z,z+h);part(-o,o,-hd,hd,z,s0);part(-o,o,-hd,hd,s1,z+h);}
 else if(k=="roundel"){
  const auto ring=roundelOpening(w,h);const float r=ring.radius,c=z+ring.centre;
  shape(ShapeRoundel);proxy(-hw,-r,-hd,hd,z,z+h);proxy(r,hw,-hd,hd,z,z+h);
  constexpr int slices=8;
  for(int i=0;i<slices;++i){const float u0=-r+2*r*i/slices,u1=-r+2*r*(i+1)/slices,m=(u0+u1)*.5f,half=std::sqrt(std::max(0.f,r*r-m*m));
   proxy(u0,u1,-hd,hd,z,c-half);proxy(u0,u1,-hd,hd,c+half,z+h);}
 }else if(k=="niche"||k=="hood"){
  // An alcove standing proud of the wall behind it (its back at -d/2), dark at the back.
  constexpr float t=.15f;
  part(-hw,-hw+t,-hd,hd,z,z+h);part(hw-t,hw,-hd,hd,z,z+h);part(-hw+t,hw-t,-hd,hd,z,z+t);part(-hw+t,hw-t,-hd,hd,z+h-t,z+h);
  box(-hw+t,hw-t,-hd,-hd+.03f,z+t,z+h-t,8,p.solid);
  if(k=="hood"){part(-hw-.1f,hw+.1f,-hd,hd+.35f,z+h,z+h+.15f);part(-hw-.1f,hw+.1f,hd+.27f,hd+.35f,z+h-.2f,z+h);}
 }
 // Masses and structure.
 else if(k=="batter"){
  // A retaining mass whose face leans back from its facing; 0.5 m proxy steps, too tall to climb.
  box(-hw,hw,-hd,hd,z,z+h,p.material,false,false,ShapeRamp);out.back().facing=std::uint8_t((p.facing+2)%4);
  const int steps=int(std::ceil(h/.5f-1e-4f));
  for(int i=0;i<steps;++i)proxy(-hw,hw,-hd,hd-d*(i+.5f)/steps,z,z+h*(i+1)/steps);
 }else if(k=="waffle"){
  // A coffered slab: the deck on top, ribs every metre under it; z is the ribs' underside.
  const float deck=std::min(.2f,h*.4f);part(-hw,hw,-hd,hd,z+h-deck,z+h);
  const int nu=std::max(1,int(std::round(w))),nv=std::max(1,int(std::round(d)));
  for(int i=0;i<=nu;++i){const float u=-hw+w*i/nu;part(std::max(-hw,u-.075f),std::min(hw,u+.075f),-hd,hd,z,z+h-deck);}
  for(int j=0;j<=nv;++j){const float v=-hd+d*j/nv;part(-hw,hw,std::max(-hd,v-.075f),std::min(hd,v+.075f),z,z+h-deck);}
 }else if(k=="bars"){
  // Uprights between two rails, and a rail across the middle of a tall one. Every bar is a box, so a round goes between them or it does not.
  const float gap=p.gap>0?p.gap:.12f,t=std::min(hd,.06f),rail=std::max(.03f,t);const int n=std::clamp(int(std::ceil(w/(gap+2*t)-.001f)),1,200);
  part(-hw,hw,-rail,rail,z,z+.05f);part(-hw,hw,-rail,rail,z+h-.05f,z+h);if(h>1.5f)part(-hw,hw,-rail*.9f,rail*.9f,z+h*.5f-.02f,z+h*.5f+.02f);
  for(int i=0;i<=n;++i){const float u=-hw+t+(w-2*t)*float(i)/float(n);part(u-t,u+t,-t,t,z+.05f,z+h-.05f);}
 }else if(k=="mesh"){
  const float t=std::max(.02f,hd);part(-hw,-hw+2*t,-t,t,z,z+h);part(hw-2*t,hw,-t,t,z,z+h);part(-hw+2*t,hw-2*t,-t,t,z,z+2*t);part(-hw+2*t,hw-2*t,-t,t,z+h-2*t,z+h);
  box(-hw+2*t,hw-2*t,-.01f,.01f,z+2*t,z+h-2*t,ChainLinkMaterial,p.solid);
 }else if(k=="pilotis"){
  // A round column lifting the floor above, under a stepped square capital.
  const float r=std::min(hw,hd),cap=std::min(.4f,h*.2f);
  box(-r,r,-r,r,z,z+h-cap,p.material,false,false,ShapeColumn);
  proxy(-r*.92f,r*.92f,-r*.38f,r*.38f,z,z+h-cap);proxy(-r*.38f,r*.38f,-r*.92f,r*.92f,z,z+h-cap);proxy(-r*.7f,r*.7f,-r*.7f,r*.7f,z,z+h-cap);
  part(-r*1.3f,r*1.3f,-r*1.3f,r*1.3f,z+h-cap,z+h-cap*.5f);part(-r*1.7f,r*1.7f,-r*1.7f,r*1.7f,z+h-cap*.5f,z+h);
 }else if(k=="megastep"){
  // Oversized treads to sit on: 0.45 m risers, a jump each.
  for(int i=0;i<megasteps;++i)part(-hw,hw,-hd+d*i/megasteps,-hd+d*(i+1)/megasteps,z,z+h*(i+1)/megasteps);
 }else if(k=="lightwell"){
  // The rim round a shaft: a parapet h high, 0.25 m thick, the middle open.
  constexpr float t=.25f;
  part(-hw,hw,-hd,-hd+t,z,z+h);part(-hw,hw,hd-t,hd,z,z+h);part(-hw,-hw+t,-hd+t,hd-t,z,z+h);part(hw-t,hw,-hd+t,hd-t,z,z+h);
 }else if(k=="bridge"){
  // A walk-through span along its facing: deck, side walls slit at eye height, roof.
  constexpr float t=.3f,wall=.25f;const float eye0=z+t+1.2f,eye1=std::min(z+h-t,z+t+1.8f);
  part(-hw,hw,-hd,hd,z,z+t);part(-hw,hw,-hd,hd,z+h-t,z+h);
  for(float u:{-hw,hw-wall}){part(u,u+wall,-hd,hd,z+t,eye0);part(u,u+wall,-hd,hd,eye1,z+h-t);}
 }else if(k=="core"){
  // A tower shaft: four 0.3 m walls with a 1.2 x 2.2 m door in the front one.
  constexpr float t=.3f;const float door=std::min(.6f,hw-t-.05f);
  part(-hw,hw,-hd,-hd+t,z,z+h);part(-hw,-hw+t,-hd+t,hd,z,z+h);part(hw-t,hw,-hd+t,hd,z,z+h);
  part(-hw+t,-door,hd-t,hd,z,z+h);part(door,hw-t,hd-t,hd,z,z+h);part(-door,door,hd-t,hd,z+std::min(2.2f,h-.2f),z+h);
 }else if(k=="dome"){
  // A half ellipsoid on its footprint, collided as stacked crossing boxes.
  shape(ShapeDome);constexpr int layers=6;
  for(int j=0;j<layers;++j){const float top=float(j+1)/layers,s=std::sqrt(std::max(0.f,1-top*top*.92f));
   const float ru=hw*s,rv=hd*s,b=z+h*j/layers,t=z+h*top;
   proxy(-ru*.92f,ru*.92f,-rv*.38f,rv*.38f,b,t);proxy(-ru*.38f,ru*.38f,-rv*.92f,rv*.92f,b,t);proxy(-ru*.7f,ru*.7f,-rv*.7f,rv*.7f,b,t);}
 }else if(k=="strut"){
  // A diagonal brace rising toward its facing, collided as slices along it.
  shape(ShapeStrut);const float s=strutSection(w,h);const int slices=std::max(2,int(std::ceil(d/.25f)));
  for(int i=0;i<slices;++i){const float t0=float(i)/slices,t1=float(i+1)/slices;
   proxy(-hw,hw,-hd+d*t0,-hd+d*t1,z+(h-s)*t0,z+(h-s)*t1+s);}
 }else if(k=="girder"){
  // An I-beam along its facing: flanges w wide, a 0.06 m web; z is its underside.
  const float flange=std::min(.06f,h*.2f);
  part(-hw,hw,-hd,hd,z,z+flange);part(-hw,hw,-hd,hd,z+h-flange,z+h);part(-.03f,.03f,-hd,hd,z+flange,z+h-flange);
 }else if(k=="quadpier"){
  const float t=std::min(.15f,std::min(hw,hd)*.6f),i=.05f;
  for(float u:{-hw+i,hw-i-t})for(float v:{-hd+i,hd-i-t})part(u,u+t,v,v+t,z,z+h);
 }
 // Detailing.
 else if(k=="band")part(-hw,hw,-hd,hd,z,z+h);
 else if(k=="spout"){part(-hw,hw,-hd,hd,z,z+h);part(-hw,hw,hd-.05f,hd,z-.12f,z);}
 else if(k=="chase"){
  // A vertical service recess: pilasters either side of a dark back.
  const float t=std::min(.15f,hw*.4f);
  part(-hw,-hw+t,-hd,hd,z,z+h);part(hw-t,hw,-hd,hd,z,z+h);box(-hw+t,hw-t,-hd,-hd+.02f,z,z+h,8,p.solid);
 }else if(k=="lattice"){
  // A cobogó screen: a frame and a 0.3 m grid of 0.06 m bars.
  constexpr float bar=.06f;
  part(-hw,hw,-hd,hd,z,z+bar);part(-hw,hw,-hd,hd,z+h-bar,z+h);part(-hw,-hw+bar,-hd,hd,z,z+h);part(hw-bar,hw,-hd,hd,z,z+h);
  const int nu=std::max(1,int(std::round(w/.3f))),nz=std::max(1,int(std::round(h/.3f)));
  for(int i=1;i<nu;++i){const float u=-hw+w*i/nu;part(u-bar*.5f,u+bar*.5f,-hd*.6f,hd*.6f,z+bar,z+h-bar);}
  for(int j=1;j<nz;++j){const float zz=z+h*j/nz;part(-hw+bar,hw-bar,-hd*.6f,hd*.6f,zz-bar*.5f,zz+bar*.5f);}
 }
 // New shapes. Each is drawn true to its shape; its collision boxes step the way the player
 // reads it: a slope gentler than 1:2 in 0.1 m steps she walks up, a steeper one in 0.5 m steps.
 else if(k=="wedge"){
  // A gable: the ridge along facing at h, the eaves at z on both long sides.
  shape(ShapeWedge);const float step=h<=hw*.5f?RampStep:PrimSteepStep;const int steps=std::max(1,int(std::ceil(h/step-1e-4f)));
  for(int i=0;i<steps;++i){const float r=hw*(1-float(i)/steps);proxy(-r,r,-hd,hd,z,z+h*(i+.5f)/steps);}
 }else if(k=="cone"||k=="pyramid"){
  // A spire or a hip roof: layers shrinking to the point, round ones as crossing boxes.
  shape(k=="cone"?ShapeCone:ShapePyramid);const float step=h<=std::min(hw,hd)*.5f?RampStep:PrimSteepStep;const int layers=std::max(1,int(std::ceil(h/step-1e-4f)));
  for(int j=0;j<layers;++j){const float s=1-float(j)/layers,ru=hw*s,rv=hd*s,top=z+h*(j+.5f)/layers;
   if(k=="pyramid")proxy(-ru,ru,-rv,rv,z,top);
   else{proxy(-ru*.92f,ru*.92f,-rv*.38f,rv*.38f,z,top);proxy(-ru*.38f,ru*.38f,-rv*.92f,rv*.92f,z,top);proxy(-ru*.7f,ru*.7f,-rv*.7f,rv*.7f,z,top);}}
 }else if(k=="spiral"){
  // Treads winding round a post: 0.17 m risers, a whole turn rising over her headroom. Each tread
  // collides as four boxes out along its middle; the post as one.
  shape(ShapeSpiral);out.back().skew=p.hand<0?-1.f:1.f;
  const auto sp=prim::spiralOf(w,d,h);proxy(-sp.post,sp.post,-sp.post,sp.post,z,z+h);
  for(int i=0;i<sp.risers;++i){const auto [a0,a1]=prim::spiralTread(sp,i,p.hand);const float am=(a0+a1)*.5f,top=z+sp.riser*(i+1),half=std::fabs(a1-a0)*.5f;
   for(int j=0;j<4;++j){const float r=sp.post+(sp.radius-sp.post)*(j+.5f)/4,e=std::max(.05f,std::min(r*std::sin(half)*1.05f,(sp.radius-sp.post)/8*1.15f));
    const float cu=r*std::cos(am),cv=r*std::sin(am);proxy(cu-e,cu+e,cv-e,cv+e,top-prim::SpiralTreadThickness,top);}}
 }else if(k=="culvert"){
  // A round pipe sunk into the floor at z: its shell in slices across it, the floor inside it the
  // floor it stands on, walked through along its facing.
  shape(ShapeCulvert);out.back().skew=p.thick;const auto c=prim::culvertOf(w,h,p.thick);const float centre=z+c.centre,inner=c.radius-c.shell;
  constexpr int slices=16;
  for(int i=0;i<slices;++i){const float u0=-hw+w*i/slices,u1=-hw+w*(i+1)/slices,m=(u0+u1)*.5f;
   const float outer=std::sqrt(std::max(0.f,c.radius*c.radius-m*m)),top=centre+outer,low=std::max(z,centre-outer);if(top<=z+.01f)continue;
   if(std::fabs(m)<inner){const float in=std::sqrt(inner*inner-m*m);proxy(u0,u1,-hd,hd,centre+in,top);if(centre-in>z+.01f)proxy(u0,u1,-hd,hd,low,centre-in);}
   else proxy(u0,u1,-hd,hd,low,top);}
 }else if(k=="buttress"){
  // Full height at the wall behind it (-d/2), falling to 0.3 of it at its face; too steep to climb.
  shape(ShapeButtress);const int slices=std::max(2,int(std::ceil(d/.25f)));
  for(int i=0;i<slices;++i){const float t=(i+.5f)/slices;proxy(-hw,hw,-hd+d*i/slices,-hd+d*(i+1)/slices,z,z+h*(1-.7f*t));}
 }else if(k=="chamfer"){shape(ShapeChamfer);proxy(-hw,hw,-hd,hd,z,z+h);}
 else if(k=="octagon"){
  shape(ShapeOctagon);const float r=hw,q=hd;
  proxy(-r*.92f,r*.92f,-q*.38f,q*.38f,z,z+h);proxy(-r*.38f,r*.38f,-q*.92f,q*.92f,z,z+h);proxy(-r*.65f,r*.65f,-q*.65f,q*.65f,z,z+h);
 }else if(k=="arcwall"){
  // The wall's plan in slices across it, each as deep as the wall is there.
  shape(ShapeArcWall);out.back().skew=p.thick;const auto plan=prim::outline("arcwall",w,d,p.thick);constexpr int slices=16;
  auto span=[&](float u,float& lo,float& hi){
   for(size_t a=0,b=plan.size()-1;a<plan.size();b=a++){const auto [ua,va]=plan[b];const auto [ub,vb]=plan[a];
    if((ua-u)*(ub-u)>0||ua==ub)continue;const float v=va+(vb-va)*(u-ua)/(ub-ua);lo=std::min(lo,v);hi=std::max(hi,v);}};
  for(int i=0;i<slices;++i){const float u0=-hw+w*i/slices,u1=-hw+w*(i+1)/slices;float lo=1e9f,hi=-1e9f;
   for(float u:{u0+1e-3f,(u0+u1)*.5f,u1-1e-3f})span(u,lo,hi);if(hi>lo)proxy(u0,u1,std::max(-hd,lo),std::min(hd,hi),z,z+h);}
 }else if(k=="catwalk"){
  // A grating deck you walk on at z, steel stringers under its edges, guard rails h high
  // along the sides asked for (rails: 1 the left as you walk toward facing, 2 the right).
  constexpr float deck=.05f,stringer=.06f;
  box(-hw,hw,-hd,hd,z-deck,z,7,p.solid);
  part(-hw,-hw+stringer,-hd,hd,z-.25f,z-deck);part(hw-stringer,hw,-hd,hd,z-.25f,z-deck);
  if(p.rails&1)box(hw-.05f,hw,-hd,hd,z,z+h,p.material,p.solid,true);
  if(p.rails&2)box(-hw,-hw+.05f,-hd,hd,z,z+h,p.material,p.solid,true);
 }else if(k=="ladder"){
  // Two rails and a rung every 0.3 m. None of it is solid: she is hung on it by World::ladders, not by bumping into it.
  // The rails come first and stand the full height, because that is where World measures the climb from.
  if(!p.rails){box(-hw,hw,-hd,hd,z,z+h,CollisionProxyMaterial,false);return;}
  const float rail=std::min(.05f,w*.15f);
  box(-hw,-hw+rail,-hd,hd,z,z+h,p.material,false);box(hw-rail,hw,-hd,hd,z,z+h,p.material,false);
  const int rungs=std::max(1,int((h-.1f)/.3f));for(int i=0;i<rungs;++i){const float at=z+.22f+i*.3f;if(at+.03f>z+h)break;box(-hw+rail,hw-rail,-.018f,.018f,at,at+.03f,p.material,false);}
 }else if(k=="overhang"){
  // Flat on top at z + h; its underside starts there at the back and is down at z by its facing. Your head finds the
  // slope in steps of a hand's width, which is about what a head notices.
  shape(ShapeOverhang);const int slices=std::clamp(int(std::ceil(std::max(d/.3f,h/.2f))),2,60);
  for(int i=0;i<slices;++i)proxy(-hw,hw,-hd+d*i/slices,-hd+d*(i+1)/slices,z+h*(1-(i+.5f)/slices),z+h);
 }else if(k=="corner"){
  // Its square corner is at the back, on its left hand; the long face looks out over its facing.
  shape(ShapeCorner);const int slices=std::clamp(int(std::ceil(std::max(w,d)/.12f)),3,80);
  for(int i=0;i<slices;++i)proxy(-hw+w*(i+.5f)/slices,hw,-hd+d*i/slices,-hd+d*(i+1)/slices,z,z+h);
 }else if(k=="tilt"){
  // Sheared, not turned: it keeps its w by d on the plan and its thickness straight down, so roofs laid edge to edge meet.
  // (+u is its left hand, looking along its facing, so leaning up to the right falls away along u.)
  constexpr float degree=3.14159265f/180;const float rise=d*std::tan(p.more.tilt*degree),across=-w*std::tan(p.more.lean*degree),up=std::fabs(rise)+std::fabs(across);
  if(h<.04f)throw std::runtime_error("a tilted slab is at least 0.04 m thick");
  if(up>60)throw std::runtime_error("a tilted slab that steep and that long goes up "+std::to_string(int(up))+" metres; make it shorter");
  box(-hw,hw,-hd,hd,z,z+h+up,p.material,false,false,ShapeTilt);out.back().skew=rise;out.back().shapeB=across;
  if(!p.solid)return;
  // Gentler than 1:2 it is walked up in 0.1 m steps like any ramp. A big one leaning both ways would be thousands of
  // them, so its steps grow, up to the tallest she takes in her stride.
  const float grade=std::hypot(rise/d,across/w);const bool walked=grade<=.5f;float step=walked?PrimRampStep:PrimSteepStep;int nu=1,nv=1;
  for(;;step*=1.2f){nu=std::max(1,int(std::ceil(std::fabs(across)/step-1e-3f)));nv=std::max(1,int(std::ceil(std::fabs(rise)/step-1e-3f)));
   if(nu*nv<=1500)break;if(walked&&step*1.2f>PlayerStep-.005f)throw std::runtime_error("a slab that big, leaning both ways, is more than 1500 steps to walk on; lay it as two");}
  for(int i=0;i<nu;++i)for(int j=0;j<nv;++j){
   const float middle=z+up*.5f+across*((i+.5f)/nu-.5f)+rise*((j+.5f)/nv-.5f),half=(std::fabs(across)/nu+std::fabs(rise)/nv)*.5f;
   proxy(-hw+w*i/nu,-hw+w*(i+1)/nu,-hd+d*j/nv,-hd+d*(j+1)/nv,middle-half,middle+h+(walked?0.f:half));}
 }else if(k=="tower"){
  const auto& m=p.more;if(m.waist>0&&m.waist>=std::min(m.top,m.foot)-.001f)throw std::runtime_error("waist="+std::to_string(m.waist)+" is the narrowest part, so it is less than top= and foot=");
  const auto t=prim::towerOf(w,d,p.thick,m.top,m.waist,m.foot,m.arc);
  shape(ShapeTower);auto& s=out.back();s.skew=p.thick;s.shapeB=m.top;s.shapeC=m.waist;s.shapeD=m.foot;s.shapeE=m.arc;if(!p.solid)return;
  // Boxes round a circle: along the back and front of it they are cut across, along the sides they are cut lengthways, so
  // none of them is ever asked to follow the wall at worse than 45 degrees. Down where anybody can touch it they are
  // small; forty metres up they only have to stop a grenade.
  float at=0;const float most=std::max(hw,hd);const bool straight=t.waist<=0&&std::fabs(t.top-t.foot)<1e-3f;const float gap=(360-t.arc)*.5f*3.14159265f/180;
  for(int guard=0;at<h-1e-3f&&guard<80;++guard){
   float next=h;if(!straight){const float drift=at<3?.2f:.9f;next=at;const float stride=at<3?.25f:.5f;do next=std::min(h,next+stride);while(next<h-1e-3f&&next-at<(at<3?3.f:12.f)&&std::fabs(t.share(next/h)-t.share(at/h))*most<drift);}
   const float a=t.share(at/h),b=t.share(next/h),big=std::max(a,b),low=std::min(a,b);
   const float ou=hw*big,ov=hd*big,iu=std::max(.01f,hw*low-t.thick),iv=std::max(.01f,hd*low-t.thick);   // the wall's outside and inside over this course of it
   const float piece=std::clamp(most*big/14,.15f,at<3?.4f:.9f);
   for(int turn=0;turn<2;++turn){const float R=turn?ov:ou,Q=turn?ou:ov,Ri=turn?iv:iu,Qi=turn?iu:iv,reach=R*.70710678f;const int n=std::max(3,int(std::ceil(2*reach/piece)));
    for(int side:{-1,1})for(int i=0;i<n;++i){float s0=-reach+2*reach*i/n,s1=-reach+2*reach*(i+1)/n;
     if(gap>0){const float mid=(s0+s1)*.5f,q=side*edge(R,Q,mid),u=turn?q:mid,v=turn?mid:q;
      if(!turn&&side>0&&gap<.785398f){const float open=(iu+ou)*.5f*std::sin(gap);if(s0>=-open&&s1<=open)continue;if(s0<-open&&s1>-open)s1=-open;else if(s0<open&&s1>open)s0=open;}
      else if(std::fabs(std::atan2(u/hw,v/hd))<gap)continue;}
     const float outer=std::max(edge(R,Q,s0),edge(R,Q,s1)),inner=std::min(edge(Ri,Qi,s0),edge(Ri,Qi,s1));if(outer-inner<.01f)continue;
     const float q0=side>0?inner:-outer,q1=side>0?outer:-inner;if(turn)proxy(q0,q1,s0,s1,z+at,z+next);else proxy(s0,s1,q0,q1,z+at,z+next);}}
   at=next;}
 }
}

void addPrimitive(AuthoredMapData& map,const Primitive& p,bool solidWritten){
 const size_t first=map.structures.size();expandPrimitive(p,map.structures);
 map.primitives.push_back({std::string(p.kind),p.x,p.y,p.z,p.w,p.d,p.h,p.facing,p.material,p.solid,solidWritten,p.hand,p.rails,p.thick,first,map.structures.size()-first,p.turn,p.gap,p.more});
}

bool testPrimitives(){
 std::ostringstream report;bool ok=true;
 auto check=[&](bool pass,const std::string& label){report<<(pass?"PASS ":"FAIL ")<<label<<'\n';ok&=pass;};
 {// A tapered wall at every extreme it is allowed: no box of it may be thinner than a map will take, wherever it stands.
  std::string bad;int made=0;
  for(float at:{2.f,12.f,20.3f})for(float top:{.1f,.4f,1.f})for(float waist:{0.f,.1f,.35f})for(float foot:{.1f,.6f,1.f})for(float arc:{45.f,200.f,359.f,360.f}){
   if(waist>0&&waist>=std::min(top,foot)-.001f)continue;
   Primitive t{"tower",at,at,0,6,6,8,0,40};t.more.top=top;t.more.waist=waist;t.more.foot=foot;t.more.arc=arc;std::vector<Structure> out;expandPrimitive(t,out);
   for(const auto& s:out){++made;if(!(s.x2-s.x1>.004f&&s.y2-s.y1>.004f&&s.top-s.bottom>.004f)&&bad.size()<600){char b[200];std::snprintf(b,sizeof b,"at %g top %g waist %g foot %g arc %g: %g,%g to %g,%g, %g to %g; ",at,top,waist,foot,arc,s.x1,s.y1,s.x2,s.y2,s.bottom,s.top);bad+=b;}}}
  check(bad.empty(),"a tapered wall at its limits is "+std::to_string(made)+" boxes and none of them is a sliver"+(bad.empty()?std::string():": "+bad));}
 for(int facing=0;facing<4;++facing){
  std::vector<Structure> stairs;expandPrimitive({"stairs",10,10,0,1.2f,0,1,facing,40},stairs);
  bool risers=stairs.size()==6,rising=true;float last=0;
  for(const auto& s:stairs){risers&=s.top-last<=MaxRiser+1e-4f;last=s.top;}
  const Vec2 forward=Frame{0,0,facing}.forward();
  for(size_t i=1;i<stairs.size();++i){const float a=(stairs[i-1].x1+stairs[i-1].x2)*forward.x+(stairs[i-1].y1+stairs[i-1].y2)*forward.y,b=(stairs[i].x1+stairs[i].x2)*forward.x+(stairs[i].y1+stairs[i].y2)*forward.y;rising&=b>a;}
  const float across=facing%2?stairs[0].y2-stairs[0].y1:stairs[0].x2-stairs[0].x1;
  check(risers&&rising&&std::fabs(across-1.2f)<1e-4f,"stairs facing "+std::to_string(facing)+": six risers of 0.17 m or less, rising forward, 1.2 m across");
 }
 std::vector<Structure> ramp;expandPrimitive({"ramp",5,5,0,1.2f,0,.6f,1,41},ramp);
 bool walkable=!ramp.empty()&&ramp[0].shape==ShapeRamp&&!ramp[0].solid&&ramp[0].facing==1;float last=0;
 for(size_t i=1;i<ramp.size();++i){walkable&=ramp[i].material==CollisionProxyMaterial&&ramp[i].solid&&ramp[i].top-last<=RampStep+1e-4f;last=ramp[i].top;}
 check(walkable&&ramp.size()==7&&ramp[0].x2-ramp[0].x1>2.3f,"ramp: true wedge over proxy steps no taller than 0.1 m, 2.4 m long by default");
 std::vector<Structure> arch;expandPrimitive({"arch",0,0,0,2.4f,.6f,3.4f,0,40},arch);const auto opening=archOpening(2.4f,3.4f);
 bool clear=true;for(size_t i=1;i<arch.size();++i){const auto& s=arch[i];if(s.x2>-opening.half+.01f&&s.x1<opening.half-.01f&&s.bottom<opening.spring-.01f)clear=false;}
 check(arch[0].shape==ShapeArch&&clear&&opening.spring>2.2f,"arch: a walkable opening at least 2.2 m to the springline");
 std::vector<Structure> column;expandPrimitive({"column",0,0,0,0,0,0,0,42},column);
 check(column.size()==4&&column[0].shape==ShapeColumn&&std::fabs(column[0].top-3)<1e-4f&&std::fabs(column[0].x2-column[0].x1-.6f)<1e-4f,"column: 0 sizes take the 0.6 m by 3 m default");
 std::vector<Structure> vault;expandPrimitive({"vault",0,0,3,4,4,2,0,40},vault);bool shell=vault.size()==11;
 for(size_t i=1;i<vault.size();++i)shell&=vault[i].top<=3+2+1e-3f&&vault[i].bottom>=3-1e-4f;
 check(shell&&vault[0].shape==ShapeVault,"vault: shell proxies stay inside its rise");
 {
  // Every kind expands at its defaults, facing each way, inside its own footprint.
  bool all=true;std::string bad;
  for(const auto& kind:kinds)for(int facing=0;facing<4;++facing){
   std::vector<Structure> o;try{expandPrimitive({kind.name,0,0,0,0,0,0,facing,40},o);}catch(const std::exception&){all=false;bad=std::string(kind.name);continue;}
   for(const auto& s:o)if(!(s.x2>s.x1&&s.y2>s.y1&&s.top>s.bottom&&s.x1>-12&&s.x2<12&&s.y1>-12&&s.y2<12&&s.bottom>-1&&s.top<12)){all=false;bad=std::string(kind.name);}
   if(o.empty()){all=false;bad=std::string(kind.name);}}
  check(all,"all "+std::to_string(std::size(kinds))+" kinds expand at their defaults"+(bad.empty()?"":" (failed: "+bad+")"));
  std::vector<Structure> mega;expandPrimitive({"megastep",0,0,0,0,0,0,0,40},mega);
  check(mega.size()==3&&mega[0].top>.215f,"megastep: 0.45 m risers you jump, not walk");
  std::vector<Structure> batter;expandPrimitive({"batter",0,0,0,0,0,0,0,40},batter);bool climbable=false;float last=0;
  for(size_t i=1;i<batter.size();++i){climbable|=batter[i].top-last<=.215f;last=batter[i].top;}
  check(batter[0].shape==ShapeRamp&&batter[0].facing==2&&!climbable,"batter: a face leaning back from its facing, too steep to walk up");
  std::vector<Structure> slit;expandPrimitive({"slit",0,0,0,0,0,0,0,40},slit);bool open=true;
  for(const auto& s:slit)if(s.x1<0&&s.x2>0&&s.bottom<1.5f&&s.top>1.5f)open=false;
  check(open,"slit: the opening is left open through the wall");
  std::vector<Structure> roundel;expandPrimitive({"roundel",0,0,0,0,0,0,0,40},roundel);bool hole=true;
  for(size_t i=1;i<roundel.size();++i){const auto& s=roundel[i];if(s.x1<0&&s.x2>0&&s.bottom<1&&s.top>1)hole=false;}
  check(roundel[0].shape==ShapeRoundel&&hole,"roundel: its centre is open");
  std::vector<Structure> core;expandPrimitive({"core",0,0,0,0,0,0,0,40},core);bool door=true;
  for(const auto& s:core)if(s.x1<0&&s.x2>0&&s.y2>1.8f&&s.bottom<1.f)door=false;
  check(door,"core: a doorway through its front wall");
 }
 {
  // Scaled to the player: what you walk through clears her, screens stop her,
  // guard heights need a crouch-jump, and what you jump onto is over her step.
  auto make=[](std::string_view kind){std::vector<Structure> o;expandPrimitive({kind,0,0,0,0,0,0,0,40},o);return o;};
  auto opening=[](const std::vector<Structure>& parts,float from,float to,float height,float y=0){
   // The widest run along x on the line y, below `height`, that no solid part blocks.
   float best=0,run=0;
   for(float x=from;x<=to;x+=.01f){bool blocked=false;
    for(const auto& s:parts)if(s.solid&&x>s.x1&&x<s.x2&&s.y1<y&&s.y2>y&&s.bottom<height&&s.top>.05f)blocked=true;
    run=blocked?0:run+.01f;best=std::max(best,run);}
   return best;};
  check(archClearance(archOpening(2.4f,3.4f))>=PlayerHeadroom&&opening(make("arch"),-1.2f,1.2f,PlayerHeadroom)>=2*PlayerRadius,"arch: a standing player walks through with 0.15 m to spare");
  const auto vault=make("vault");float walk=0;
  for(float u=0;u<2;u+=.01f){const float inner=(3-VaultShell)*std::sqrt(std::max(0.f,1-u*u/((2-VaultShell)*(2-VaultShell))));if(inner>=PlayerHeadroom)walk=2*u;}
  check(walk>=2.f&&vault[0].top-vault[0].bottom==3,"vault: 3 m high, at least 2 m of it walkable under");
  check(opening(make("core"),-2,2,2.15f,1.85f)>=1.15f,"core: a 1.2 x 2.2 m door in its front wall, the size of the game's doors");
  check(opening(make("fins"),-1.5f,1.5f,2)<2*PlayerRadius&&opening(make("lattice"),-1,1,2)<2*PlayerRadius&&opening(make("slit"),-.6f,.6f,2.5f)<2*PlayerRadius,
        "fins, lattice and slit: gaps you see through but cannot pass");
  check(opening(make("quadpier"),-.5f,.5f,2,-.38f)>=2*PlayerRadius,"quadpier: room to walk between its piers");
  check(make("railing")[0].top>=GuardHeight&&make("lightwell")[0].top>=GuardHeight,"railing and lightwell: guard height 1.1 m, cleared only by a crouch-jump");
  check(make("plinth").back().top>PlayerStep&&make("megastep")[0].top>PlayerStep,"plinth and megastep: seat heights you jump onto");
  const auto roundel=roundelOpening(2,3);
  check(std::fabs(roundel.centre-1.5f)<.01f&&roundel.centre-roundel.radius<1.42f&&roundel.centre+roundel.radius>1.42f,"roundel: the opening frames the player's eye height");
 }
 {
  // The new shapes at their defaults, walked as Movement walks: the highest collision top under
  // her 0.4 m hull within a step of her feet carries her; anything else under her head stops her.
  auto make=[](std::string_view kind,int hand=1,float w=0,float h=0){std::vector<Structure> o;Primitive p{kind,0,0,0,w,0,h,0,40};p.hand=hand;expandPrimitive(p,o);return o;};
  struct Walked {bool through=true;float top=0,rise=0,room=1e9f;};
  auto walk=[](const std::vector<Structure>& parts,const std::vector<Vec2>& path){
   Walked out;float feet=0;constexpr float r=PlayerRadius;
   for(const auto& at:path){
    auto under=[&](const Structure& s){return s.solid&&at.x+r>s.x1&&at.x-r<s.x2&&at.y+r>s.y1&&at.y-r<s.y2;};
    float support=0;for(const auto& s:parts)if(under(s)&&s.top<=feet+PlayerStep+1e-4f)support=std::max(support,s.top);
    for(const auto& s:parts)if(under(s)&&s.top>support+1e-3f){if(s.bottom<support+PlayerHeight-1e-3f){out.through=false;return out;}out.room=std::min(out.room,s.bottom-support);}
    out.rise=std::max(out.rise,support-feet);feet=support;out.top=std::max(out.top,feet);}
   return out;};
  auto line=[](Vec2 a,Vec2 b){std::vector<Vec2> p;for(int i=0;i<=400;++i)p.push_back(a+(b-a)*(i/400.f));return p;};
  for(int hand:{1,-1}){
   const auto sp=prim::spiralOf(2.4f,2.4f,3);const float r=(sp.post+sp.radius)*.5f+.05f;std::vector<Vec2> path;
   const auto first=prim::spiralTread(sp,0,hand),last=prim::spiralTread(sp,sp.risers-1,hand);
   // From the floor a tread short of the first, round and up to the middle of the last.
   const float from=(first.first+first.second)*.5f-(first.second-first.first),to=(last.first+last.second)*.5f;
   for(int i=0;i<=1600;++i){const float a=from+(to-from)*i/1600.f;path.push_back({r*std::cos(a),r*std::sin(a)});}
   const auto w=walk(make("spiral",hand),path);
   check(w.through&&w.rise<=PlayerStep&&std::fabs(w.top-3)<.01f&&w.room>=PlayerHeight,std::string("spiral stair (hand ")+(hand>0?"right":"left")+"): walked to its 3 m top in 0.17 m risers under 1.6 m+ of headroom ("+(w.through?"walked":"stopped")+", top "+std::to_string(w.top)+", rise "+std::to_string(w.rise)+", room "+std::to_string(w.room)+")");
  }
  {const auto w=walk(make("culvert"),line({0,-3},{0,3}));
   const auto c=prim::culvertOf(2.6f,2.2f,0);const float shoulder=c.centre+std::sqrt((c.radius-c.shell)*(c.radius-c.shell)-PlayerRadius*PlayerRadius);
   check(w.through&&w.top<.01f&&shoulder>=PlayerHeadroom,"culvert: walked through on the floor, 1.75 m+ clear at her shoulder");}
  {const auto parts=make("catwalk");const auto w=walk(parts,line({0,-2.5f},{0,2.5f}));bool rails=true;int railCount=0;
   for(const auto& s:parts)if(s.rail){++railCount;rails&=s.top>=GuardHeight-1e-4f;}
   check(w.through&&w.top<1e-4f&&railCount==2&&rails,"catwalk: a grating deck walked at z between two 1.1 m guard rails");}
  {const auto parts=make("ladder");bool open=true;for(const auto& s:parts)open&=!s.solid;Primitive bare{"ladder",0,0,0,0,0,0,0,40};bare.rails=0;std::vector<Structure> none;expandPrimitive(bare,none);
   check(open&&parts.size()==11&&std::fabs(parts[0].top-3)<1e-4f&&none.size()==1&&none[0].material==CollisionProxyMaterial,"ladder: two 3 m rails and nine rungs, none of them solid; rails=none leaves only the climb");}
  check(walk(make("wedge"),line({-2,0},{0,0})).through==false&&walk(make("pyramid"),line({-2.5f,0},{0,0})).through==false&&
        walk(make("cone"),line({-1.5f,0},{0,0})).through==false&&walk(make("buttress"),line({0,1.5f},{0,-.5f})).through==false,
        "roof wedge, pyramid, spire and buttress: too steep to climb at their defaults");
  {const auto w=walk(make("wedge",1,4,.8f),line({-2.4f,0},{0,0}));check(w.through&&w.rise<=RampStep+1e-4f&&w.top>.7f,"a 1:2.5 roof wedge is walked up to its ridge in 0.1 m steps");}
  check(!walk(make("arcwall"),line({0,-1.5f},{0,1.5f})).through&&walk(make("arcwall"),line({-2.6f,-1},{2.6f,-1})).through,"curved wall: it stops her, and she walks past behind its chord");
  {const auto o=make("octagon");bool inside=true;for(size_t i=1;i<o.size();++i)inside&=o[i].x1>=-.3f-1e-4f&&o[i].x2<=.3f+1e-4f&&o[i].y1>=-.3f-1e-4f&&o[i].y2<=.3f+1e-4f;
   check(o[0].shape==ShapeOctagon&&inside&&o.size()==4,"eight-sided pillar: drawn true over boxes inside its 0.6 m");}
  {const auto o=make("chamfer");check(o[0].shape==ShapeChamfer&&o.size()==2&&std::fabs(o[1].top-1)<1e-4f,"bevelled block: stood on at its full 1 m");}
 }
 {
  // December 2026's four: an upside-down ramp, a slab that leans both ways, a round wall that tapers, and a triangle.
  auto build=[](Primitive p){std::vector<Structure> o;expandPrimitive(p,o);return o;};
  auto blocked=[](const std::vector<Structure>& o,float x,float y,float height){for(const auto& s:o)if(s.solid&&x>s.x1&&x<s.x2&&y>s.y1&&y<s.y2&&height>s.bottom&&height<s.top)return true;return false;};
  {const auto o=build({"overhang",0,0,1,2,3,1.5f,0,40});float worst=0;bool flat=true;
   for(const auto& s:o)if(s.solid){const float v=((s.y1+s.y2)*.5f+1.5f)/3;worst=std::max(worst,std::fabs(s.bottom-(2.5f-1.5f*v)));flat&=std::fabs(s.top-2.5f)<1e-4f;}
   check(o[0].shape==ShapeOverhang&&flat&&worst<.01f&&!blocked(o,0,-1.4f,2.2f)&&blocked(o,0,1.4f,1.3f),"upside-down ramp: flat on top, its underside down at its facing");}
  for(int facing=0;facing<4;++facing){Primitive p{"tilt",5,6,2,4,3,.2f,facing,40};p.more.tilt=20;p.more.lean=10;const auto o=build(p);float worst=0;bool under=true;TrueSlope t;
   for(const auto& s:o)if(s.solid){const float x=(s.x1+s.x2)*.5f,y=(s.y1+s.y2)*.5f;if(!trueSlope(o[0],x,y,t)){under=false;break;}worst=std::max(worst,std::fabs(s.top-t.height));under&=std::fabs(t.thick-.2f)<1e-3f&&s.top<=o[0].top+1e-3f&&s.bottom>=o[0].bottom-1e-3f;}
   // Up toward its facing, and up toward its right hand.
   const Frame f{5,6,facing};TrueSlope at[4];const Vec2 e[4]={f.at(0,1.4f),f.at(0,-1.4f),f.at(-1.9f,0),f.at(1.9f,0)};for(int i=0;i<4;++i)trueSlope(o[0],e[i].x,e[i].y,at[i]);
   check(under&&worst<.005f&&at[0].height>at[1].height+.9f&&at[2].height>at[3].height+.6f&&o.size()>60&&o.size()<200,"tilted slab facing "+std::to_string(facing)+": up toward its facing and its right hand, walked in short steps on its own surface");}
  {Primitive p{"tower",0,0,0,10,10,14,0,40};p.thick=.4f;p.more.top=.7f;p.more.waist=.6f;p.more.arc=320;const auto o=build(p);const auto t=prim::towerOf(10,10,.4f,.7f,.6f,1,320);bool shut=true,empty=true,neat=true;
   for(float z:{.5f,2.f,5.f,9.f,13.5f})for(int i=0;i<72;++i){const float a=(i+.5f)*6.2831853f/72,r=5*t.share(z/14),mid=r-.2f;const float away=std::fabs(std::remainder(a-1.5707963f,6.2831853f));
    const bool wall=blocked(o,mid*std::cos(a),mid*std::sin(a),z);if(away>.42f)shut&=wall;else if(away<.27f)neat&=!wall;
    empty&=!blocked(o,(r-1.4f)*std::cos(a),(r-1.4f)*std::sin(a),z)&&!blocked(o,(r+1.1f)*std::cos(a),(r+1.1f)*std::sin(a),z);}
   check(shut&&empty&&neat&&o.size()<1500&&std::fabs(t.share(t.narrowest)-.6f)<1e-3f&&std::fabs(t.share(1)-.7f)<1e-3f&&std::fabs(t.share(0)-1)<1e-3f,"tapered round wall: shut all round, hollow, open at its facing, waist where it should be, "+std::to_string(o.size())+" boxes");}
  for(int facing=0;facing<4;++facing){const auto o=build({"corner",0,0,0,2,2,3,facing,40});const Frame f{0,0,facing};const Vec2 in=f.at(.7f,-.7f),edge=f.at(-.7f,.7f),near1=f.at(.15f,-.15f),near2=f.at(-.15f,.15f);
   check(blocked(o,in.x,in.y,1)&&!blocked(o,edge.x,edge.y,1)&&blocked(o,near1.x,near1.y,1)&&!blocked(o,near2.x,near2.y,1),"corner piece facing "+std::to_string(facing)+": solid at its square corner, open past its long face");}
  Primitive held{"box",0,0,3,1,1,1};held.more.fixed=true;check(build(held)[0].fixedHeight,"fixed= is carried by every part");
 }
 std::vector<Structure> ghost;expandPrimitive({"ramp",0,0,0,1,2,.4f,0,40,false},ghost);
 check(ghost.size()==1,"a non-solid primitive adds no collision proxies");
 auto throws=[](Primitive p){try{std::vector<Structure> o;expandPrimitive(p,o);}catch(const std::runtime_error&){return true;}return false;};
 check(throws({"spaceship"})&&throws({"box",0,0,0,1,1,1,4})&&throws({"box",0,0,0,-1})&&throws({"arch",0,0,0,4,0,2}),"unknown kinds, facings outside 0-3, negative sizes and low arches are rejected");
 std::ofstream("primitives-test.txt")<<report.str();return ok;
}
}
