#pragma once
// People's feet. The skinbot's rules (SkinbotWalker.h) on two legs, with a walk somebody animated on top.
//
// A foot that is down is down: it has a place in the world, and stays there while the body goes over it. A foot in the air
// is on its way from where it was to where the body will want it, and that is worked out before it gets there (how long
// until this clip puts it down, how far he will have gone, which way he will be facing, what the floor is like there).
// Between the two it flies the way the animator flew it. After van den Heuvel, Cunliffe and Parker, "The Right Foot in
// the Wrong Place" (SIGGRAPH 2021), which is Johansen's thesis with the corners knocked off.
//
// What is kept is the "footbase": a flat shadow of the foot that the lowest part of it always touches. The heel comes
// down, the foot rolls, the toe leaves, and the footbase has not moved. Pin the ankle instead and the toe skates.
//
// Yaw as people have it: 0 looks along +y, a quarter turn along +x; the mesh's +x is the side `right` gives.
#include "../core/Math.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iosfwd>
namespace retro::biped {
constexpr int Knots=9;
// Measured off the baked clips (lab gait-table writes GaitData.inc). Lengths are shares of his height.
struct GaitFoot {
 float off=0,on=0;                       // when in the clip it leaves the floor, and when it is back
 float homeX=0,homeZ=0;                  // where it comes down, from his middle
 std::array<float,Knots> along{},side{},lift{};   // its flight: how far along (0..1), off the line, off the floor
};
struct Gait {int body=0,clip=0;float travelX=0,travelZ=0;std::array<GaitFoot,2> foot{};};   // travel: a whole cycle
struct Stand {int body=0,clip=0;std::array<float,2> x{},z{};};
const Gait* gaitOf(int body,int clip);
const Stand* standOf(int body,int clip);
// Bodies in the table: 0-5 the staff, 6-12 the cleanup bodies, 13-16 the players' (Claire, Limitator, Leon, Kit).
constexpr int CleanupFirst=6,PlayerFirst=13,Bodies=17;

using Ground=std::function<float(Vec2 at,float from)>;    // the floor under a place, at or below `from`
using Clear=std::function<bool(Vec2 at,float z)>;         // room for a foot there

inline float turnOf(float a){return std::remainder(a,2*kPi);}
inline float share(float a){a=std::fmod(a,1.f);return a<0?a+1:a;}
inline Vec2 rightOf(float yaw){return {std::cos(yaw),-std::sin(yaw)};}
inline Vec2 aheadOf(float yaw){return {std::sin(yaw),std::cos(yaw)};}
inline float yawOf(Vec2 d){return std::atan2(d.x,d.y);}
inline float knot(const std::array<float,Knots>& c,float t){const float f=std::clamp(t,0.f,1.f)*float(Knots-1);const int i=std::min(int(f),Knots-2);return c[size_t(i)]+(c[size_t(i+1)]-c[size_t(i)])*(f-float(i));}
inline float smooth(float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}

struct Foot {float level=0;   // 1: flat, whatever the clip has it doing
 Vec2 at{};float z=0,yaw=0,lift=0;       // the footbase, and how far over the floor it is
 Vec2 from{},to{};float fromZ=0,toZ=0,fromYaw=0,toYaw=0;
 float t=-1,time=.2f,began=0,over=0,held=0;   // t: 0..1 through a step, below 0 it is down; began: how far into the clip's step it joined
 bool gait=false;float down=1;           // gait: this step is the clip's; down: seconds since it landed
 bool planted()const{return t<0;}
};
struct Input {
 Vec2 root{};float z=0,yaw=0,height=1.75f;
 const Gait* gait=nullptr;               // the clip his legs are in, or none: he is standing
 float phase=0,cadence=0;                // where in it, and cycles a second (below 0 it runs backwards)
 const Stand* stand=nullptr;
 bool held=false;                        // his feet are wanted on the floor whatever he is doing (shoved, crouched, a headset)
 float slack=.10f;                       // standing: how far out of place a foot is let be (of his height)
};
class Walker {
public:
 std::array<Foot,2> foot{};
 Vec2 root{},velocity{},lean{};float z=0,yaw=0,spin=0,veer=0,twist=0,body=0;   // body: the height he rides at (his feet's)
 std::array<bool,2> landed{};            // this update put it down
 std::array<bool,2> tired{};             // whoever bends the legs says this one will not reach: let it go
 bool ready=false;int steps=0;float climb=0;
 // Walking along, a man's legs are the animator's, and a purist with a ruler can go and measure the floor. It is when
 // something happens (a turn, a start, a stop, a stair, sideways) that the clip has no idea, and then the feet are ours:
 // care: how much of that there is now; keep: of each foot. A foot is taken where it is, and given back in the air.
 float care=1,busy=0,going=0,rush=0,dip=0,dipping=0;std::array<float,2> keep{1,1};std::array<bool,2> rode{};
 Vec2 sway{};                            // his hips, over whichever foot has him
 // Nobody takes stairs four at a time: how much shorter his steps are for the slope he is on.
 float shorter()const{return 1/(1+1.6f*std::min(1.f,climb/std::max(.4f,length(velocity))));}

 void clear(){*this=Walker{};}
 // The same man, another map's coordinates.
 void shift(Vec2 by){root+=by;for(auto& f:foot){f.at+=by;f.from+=by;f.to+=by;}}
 Vec2 home(const Input& in,int k,Vec2 middle,float facing)const{
  float x=in.stand?in.stand->x[size_t(k)]:k?.06f:-.06f,ahead=in.stand?in.stand->z[size_t(k)]:0;
  // Turning round on the spot nobody keeps one foot out in front, unless he wants to sweep the floor with it.
  if(in.stand){const float gather=.8f*std::min(1.f,std::fabs(spin)/1.1f);x+=((in.stand->x[0]+in.stand->x[1])*.25f+(k?.07f:-.07f)-x)*gather;ahead+=((in.stand->z[0]+in.stand->z[1])*.25f-ahead)*gather;}
  return middle+rightOf(facing)*(x*in.height)+aheadOf(facing)*(ahead*in.height);}
 void place(const Input& in,const Ground& ground){
  *this=Walker{};ready=true;root=in.root;z=body=in.z;yaw=in.yaw;
  for(int k=0;k<2;++k){auto& f=foot[size_t(k)];f.at=f.from=f.to=home(in,k,root,yaw);f.z=f.fromZ=f.toZ=floorAt(f.at,yaw,in,ground);f.yaw=yaw;}}

 void update(const Input& in,float dt,const Ground& ground,const Clear& clear={}){
  landed={};
  if(!ready||length(in.root-root)>.8f||std::fabs(in.z-z)>.9f){place(in,ground);return;}
  if(dt<=0)return;
  dt=std::min(dt,.1f);const float h=in.height;
  const Vec2 raw=(in.root-root)*(1/dt),was=velocity;const float ease=1-std::exp(-dt/.06f);
  velocity+=(raw-velocity)*ease;spin+=(turnOf(in.yaw-yaw)/dt-spin)*ease;
  const float speed=length(velocity),before=length(was);
  if(speed>.3f&&before>.3f)veer+=(std::clamp(turnOf(yawOf(velocity)-yawOf(was))/dt,-4.f,4.f)-veer)*ease;else veer*=1-ease;
  climb+=(std::fabs(in.z-z)/dt-climb)*(1-std::exp(-dt/.35f));const bool moved=std::fabs(in.z-z)>1e-4f;root=in.root;z=in.z;yaw=in.yaw;
  // His weight has its own opinion about starting and stopping: over his toes either way, and into a bend.
  {const Vec2 change=(velocity-was)*(1/dt),way=speed>.05f?velocity*(1/speed):Vec2{};
   const Vec2 want=way*(.012f*std::min(speed,4.f)+.016f*std::fabs(std::clamp(dot(change,way),-6.f,6.f)))+Vec2{-way.y,way.x}*0.f+(change-way*dot(change,way))*.006f;
   const float l=length(want);lean+=((l>.09f?want*(.09f/l):want)-lean)*(1-std::exp(-dt/.13f));}
  const Gait* g=in.gait&&std::fabs(in.cadence)>1e-3f?in.gait:nullptr;const float sign=in.cadence<0?-1.f:1.f;
  going=g?going+dt:0;rush+=((speed-before)/dt-rush)*ease;
  const bool odd=!g||in.held||going<.4f||std::fabs(veer)>.7f||std::fabs(spin)>.9f||std::fabs(rush)>1.5f||climb>.12f||speed<.35f||sign<0||std::fabs(turnOf(yawOf(velocity)-yaw-std::atan2(g->travelX,g->travelZ)))>.45f;
  busy=odd?.3f:std::max(0.f,busy-dt);care+=((busy>0?1.f:0.f)-care)*(1-std::exp(-dt/.1f));
  // Hips: toward where the legs are going, or where the feet were left.
  float want=0;
  if(g&&speed>.15f)want=std::clamp(turnOf(yawOf(velocity*sign)-yaw-std::atan2(g->travelX,g->travelZ)),-.8f,.8f);
  else want=std::clamp(.5f*(turnOf(foot[0].yaw-yaw)+turnOf(foot[1].yaw-yaw))*.6f,-.45f,.45f);
  want*=care;twist+=(want-twist)*(1-std::exp(-dt/.12f));
  for(int k=0;k<2;++k){auto& f=foot[size_t(k)];if(f.planted())f.down+=dt;
   auto& K=keep[size_t(k)];if(busy>0)K=std::min(1.f,K+dt*10);else if(!f.planted())K=std::max(0.f,K-dt*8);
   if(busy<=0&&K<=0){ride(f,in,*g,k);continue;}
   // Ours again, wherever the clip had got to with it.
   if(rode[size_t(k)]){rode[size_t(k)]=false;if(!f.planted()){f.from=f.to=f.at;f.fromZ=f.toZ=f.z;f.fromYaw=f.toYaw=f.yaw;f.held=f.lift;f.over=0;f.gait=false;f.t=0;f.time=.16f;
    if(g){const auto& G=g->foot[size_t(k)];f.time=std::clamp(share(sign>0?G.on-in.phase:in.phase-G.off)/std::fabs(in.cadence),.1f,.3f);}}}
   if(g){const auto& G=g->foot[size_t(k)];const float window=std::max(.05f,share(G.on-G.off));float into=share(in.phase-G.off)/window;const bool air=into<1;if(sign<0)into=1-into;
    if(air){
     if(f.planted()&&into<(f.down>.22f?.7f:.15f)&&f.down>.04f&&!overdue(*g,1-k,h))lift(f,true,into);
     if(!f.planted()&&f.gait){const float t=std::clamp((into-f.began)/std::max(.05f,1-f.began),0.f,1.f);
      if(t<.86f)aim(f,in,g,k,std::min(.7f,(1-into)*window/std::fabs(in.cadence)),ground,clear);
      // As long a step as he is taking, as high a one.
      const float size=std::clamp(length(f.to-f.from)/std::max(.05f,std::hypot(g->travelX,g->travelZ)*h),.35f,1.15f);
      fly(f,t,knot(G.along,sign>0?t:1-t),knot(G.side,sign>0?t:1-t)*h*sign,knot(G.lift,sign>0?t:1-t)*h*size,sign);}}
    else if(!f.planted()&&f.gait)land(k);
    // A leg is only so long. Left behind (a corner the clip knew nothing about, a shove, a run), it goes early, and is down
    // again when the clip would have had it down; and if the other one is up in the air, that one had better hurry.
    if(f.planted()&&((tired[size_t(k)]&&(f.z>z-.06f||f.down>.12f))||(dot(f.at-root,velocity)<0&&length(f.at-root)+(foot[size_t(1-k)].planted()?0.f:.07f*speed)>reach(*g,k,f)*h))){auto& o=foot[size_t(1-k)];
     if(o.planted()||rode[size_t(1-k)]||speed>1.9f||(1-o.t)*o.time<.05f||(tired[size_t(k)]&&o.t>.6f)){const float due=share(sign>0?G.on-in.phase:in.phase-G.off)/std::fabs(in.cadence);lift(f,false,0);f.time=std::clamp(due,.16f,.38f);}
     else if(o.gait||(1-o.t)*o.time>.09f){o.gait=false;o.from=o.at;o.fromZ=o.z;o.fromYaw=o.yaw;o.held=o.lift;o.t=0;o.time=.08f;}}}
   else if(!f.planted()&&f.gait){f.gait=false;f.from=f.at;f.fromZ=f.z;f.fromYaw=f.yaw;f.held=f.lift;f.time=std::max(.13f,.24f*(1-f.t));f.t=0;}
   if(!f.planted()&&!f.gait){f.t+=dt/f.time;if(f.t<.8f)aim(f,in,g,k,std::max(0.f,1-f.t)*f.time,ground,clear);
    if(f.t>=1)land(k);else{const float e=smooth(f.t);fly(f,f.t,e,0,h*std::min(.055f,.012f+.16f*length(f.to-f.from)/h)*std::sin(kPi*f.t)+f.held*(1-e),1);}}}
  // A foot that is not doing what the clip says it is doing cannot have the clip's ankle: he would land on his toes.
  for(int k=0;k<2;++k){auto& f=foot[size_t(k)];bool own=false;if(g){const auto& G=g->foot[size_t(k)];const float ahead=speed>.1f?dot(f.at-root,velocity)/speed:0;   // (behind him, the heel comes up: that is what heels are for)
    own=ahead>-.04f*h&&(f.planted()?share(in.phase-G.off)<share(G.on-G.off)||(f.down>.08f&&ahead>.03f*h):!f.gait);}f.level+=((own?1.f:0.f)-f.level)*(1-std::exp(-dt/.035f));}
  tired={};
  // What the legs do to the rest of him: he comes down on a foot and rides up over it, with his hips across to that side.
  // Without it the top half is on rails and tows the bottom half about.
  for(int k=0;k<2;++k)if(landed[size_t(k)])dipping+=.75f*(climb>.12f?.25f:1.f)*keep[size_t(k)]*std::min(1.3f,.35f+.5f*speed)*h/1.75f;
  for(int i=0;i<4;++i){const float s=dt*.25f;dipping-=(250*dip+20*dipping)*s;dip+=dipping*s;}
  {Vec2 over{};if(foot[0].planted()!=foot[1].planted()){const Vec2 r=rightOf(yaw);over=r*std::clamp(.4f*dot(foot[foot[0].planted()?0:1].at-root,r),-.02f*h,.02f*h);}
   sway+=(over*care-sway)*(1-std::exp(-dt/.08f));}
  // Standing: one foot at a time, the one that is furthest from where it would be comfortable.
  if(!g&&foot[0].planted()&&foot[1].planted()){float worst=1;int pick=-1;
   for(int k=0;k<2;++k){const auto& f=foot[size_t(k)];const float need=length(home(in,k,root+velocity*.1f,yaw)-f.at)/(in.slack*h)+std::fabs(turnOf(yaw-f.yaw))/.75f;if(need>worst&&foot[size_t(1-k)].down>.06f){worst=need;pick=k;}}
   if(pick>=0){auto& f=foot[size_t(pick)];lift(f,false,0);f.time=std::clamp(.30f-.10f*speed,.17f,.30f);}}
  // The floor under a foot that is down is whatever it is now (a lift, a door that was a floor).
  if(moved)for(auto& f:foot)if(f.planted()){const float at=floorAt(f.at,f.yaw,in,ground);if(std::fabs(at-f.z)<.5f*h)f.z=at;}
  // He rides on his feet: up a stair with the one that is up it, not in one hop with the hull; and more on
  // the lower one, because a leg bends but it does not stretch.
  const auto under=[](const Foot& f){return f.planted()?f.z:f.fromZ+(f.toZ-f.fromZ)*smooth(f.t);};
  const float a=under(foot[0]),b=under(foot[1]),carried=std::clamp(.7f*std::min(a,b)+.3f*std::max(a,b),z-.11f*h,z+.05f*h);body+=std::clamp((carried-body)*(1-std::exp(-dt/.1f)),-1.6f*dt,1.6f*dt);body=std::clamp(body,z-.2f*h,z+.12f*h);}
 // Where the clip has it, floor or no floor.
 void ride(Foot& f,const Input& in,const Gait& g,int k){const auto& G=g.foot[size_t(k)];const float h=in.height,air=std::max(.05f,share(G.on-G.off)),into=share(in.phase-G.off)/air;const bool was=f.planted(),up=into<1;
  const Vec2 on{G.homeX,G.homeZ},travel{g.travelX,g.travelZ},off=on-travel*(1-air);Vec2 at=on-travel*share(in.phase-G.on);
  f.z=f.fromZ=f.toZ=in.z;f.yaw=yaw;f.lift=0;f.gait=false;f.level=0;f.t=-1;
  if(up){const Vec2 d=on-off;const float l=length(d);at=off+d*knot(G.along,into)+(l>.01f?Vec2{d.y,-d.x}*(knot(G.side,into)/l):Vec2{});f.lift=knot(G.lift,into)*h;f.t=.5f;if(was)++steps;f.down=0;}
  else if(!was){f.down=0;landed[size_t(k)]=true;}
  f.at=root+(rightOf(yaw)*at.x+aheadOf(yaw)*at.y)*h;rode[size_t(k)]=true;}
private:
 // How far from under him a foot can be before the leg says no: as far as the animator let it get, that way; less, any other.
 float reach(const Gait& g,int k,const Foot& f)const{const auto& G=g.foot[size_t(k)];const float stance=1-share(G.on-G.off);const Vec2 leaves{G.homeX-g.travelX*stance,G.homeZ-g.travelZ*stance},d=f.at-root;const float l=length(d),r=length(leaves);if(l<1e-3f||r<1e-3f)return .32f;
  const Vec2 way=rightOf(f.yaw)*(leaves.x/r)+aheadOf(f.yaw)*(leaves.y/r);const float c=std::max(0.f,dot(d,way)/l);return .32f+(std::max(.32f,1.12f*r)-.32f)*c*c;}
 // The other one is the one that has to go, whatever the clip thinks.
 bool overdue(const Gait& g,int k,float h)const{const auto& o=foot[size_t(k)];return o.planted()&&!rode[size_t(k)]&&dot(o.at-root,velocity)<0&&length(o.at-root)+.07f*length(velocity)>reach(g,k,o)*h;}
 // The floor for the whole of a foot: a sole hangs over the edge of a stair, it is not poured down it.
 float floorAt(Vec2 at,float facing,const Input& in,const Ground& ground)const{const float from=in.z+.26f*in.height;const Vec2 toe=aheadOf(facing)*(.045f*in.height);
  const float a=ground(at+toe,from),b=ground(at-toe,from);float f=std::max(a,b);if(f<in.z-.45f*in.height||f>from)f=in.z;return f;}
 void lift(Foot& f,bool clip,float into){f.from=f.at;f.fromZ=f.z;f.fromYaw=f.yaw;f.to=f.at;f.toZ=f.z;f.toYaw=f.yaw;f.t=0;f.began=into;f.gait=clip;f.over=f.held=0;f.down=0;++steps;}
 void land(int k){auto& f=foot[size_t(k)];f.at=f.to;f.z=f.toZ;f.yaw=f.toYaw;f.lift=f.held=0;f.t=-1;f.gait=false;f.down=0;landed[size_t(k)]=true;}
 // Where it will be wanted `rest` seconds from now.
 void aim(Foot& f,const Input& in,const Gait* g,int k,float rest,const Ground& ground,const Clear& clear){
  const float h=in.height,speed=length(velocity),turn=std::clamp(veer*rest*.5f,-.5f,.5f),c=std::cos(turn),s=std::sin(turn);
  const Vec2 way{velocity.x*c+velocity.y*s,velocity.y*c-velocity.x*s},middle=root+way*rest;const float facing=yaw+std::clamp(spin*rest,-.9f,.9f);
  Vec2 at;float frame=facing;const float sign=in.cadence<0?-1.f:1.f;
  if(g&&speed>.12f){const auto& G=g->foot[size_t(k)];const float cycle=std::hypot(g->travelX,g->travelZ);const Vec2 line{g->travelX/std::max(1e-4f,cycle),g->travelZ/std::max(1e-4f,cycle)};
   Vec2 there{G.homeX,G.homeZ};if(sign<0)there=there-Vec2{g->travelX,g->travelZ}*(1-share(G.on-G.off));
   const float along=dot(there,line),ratio=std::clamp(speed/std::max(.05f,std::fabs(in.cadence))/std::max(.05f,cycle*h),.15f,1.7f);const Vec2 off=there-line*along;
   frame=facing+twist;at=middle+(rightOf(frame)*off.x+aheadOf(frame)*off.y)*h+way*(sign*along*ratio*h/std::max(.05f,length(way)));}
  else at=home(in,k,middle,facing);
  // Nor further out than a leg goes: ahead of him a good way, out to the side not so much.
  if(g){const Vec2 d=at-middle;const float l=length(d),side=l>.01f?std::fabs(dot(d,rightOf(facing)))/l:0,most=(.40f-.13f*side)*h;if(l>most)at=middle+d*(most/l);}
  // Never past his other foot: sideways is a shuffle, not a plait.
  if(const auto& o=foot[size_t(1-k)];o.planted()){const Vec2 r=rightOf(frame)*(k?1.f:-1.f);const float apart=dot(at-o.at,r),least=g?(.035f+.05f*(speed>.1f?std::fabs(dot(way,r))/std::max(.05f,length(way)):0.f))*h:((in.stand?in.stand->x[1]-in.stand->x[0]:.1f)-.05f)*h;if(apart<least)at+=r*std::min(least-apart,.35f*h);}
 // A foot goes on a stair, not half on it.
  {const Vec2 toe=aheadOf(frame)*(.045f*h);const float from=in.z+.26f*h,a=ground(at+toe,from),b=ground(at-toe,from),rise=std::fabs(a-b);if(rise>.05f&&rise<.35f)at+=toe*(a>b?.8f:-.8f);}
  // Not through a wall, nor off the end of the floor: short of it, as far as there is room.
  float floor=floorAt(at,frame,in,ground);
  if(clear)for(int i=0;i<3&&!clear(at,floor);++i){at=root+(at-root)*.62f;floor=floorAt(at,frame,in,ground);}
  f.to=at;f.toZ=floor;f.toYaw=frame;
  // Whatever is between the two, he steps over.
  float top=std::max(f.fromZ,f.toZ);for(int i=1;i<4;++i)top=std::max(top,ground(f.from+(f.to-f.from)*(float(i)*.25f),in.z+.26f*h));f.over=std::max(0.f,top-std::max(f.fromZ,f.toZ));}
 void fly(Foot& f,float t,float along,float side,float up,float sign){f.t=std::max(0.f,t);
  if(sign<0)along=1-along;
  const Vec2 d=f.to-f.from;const float l=length(d);f.at=f.from+d*along+(l>.02f?Vec2{d.y,-d.x}*(side*std::min(1.f,l/.3f)/l):Vec2{});
  // Up a step early and down one late, or the toe goes through the nosing.
  const float climb=f.toZ-f.fromZ,when=climb>0?smooth(t*1.9f):smooth(t*1.9f-.9f);f.z=f.fromZ+climb*when;f.yaw=f.fromYaw+turnOf(f.toYaw-f.fromYaw)*smooth(t);f.lift=up+f.over*std::sin(kPi*std::min(1.f,std::max(0.f,t)));}
};
// The longest cycle (heights) these legs can walk with a foot staying where it is put: a foot that is down goes this far under him.
inline float longestCycle(const Gait& g){float down=0;for(const auto& f:g.foot)down+=.5f*(1-share(f.on-f.off));return std::min(1.04f*std::hypot(g.travelX,g.travelZ),.52f/std::max(.2f,down));}
// A cycle at this speed (m), and so how fast his legs go: people walk faster with both longer steps and more of them.
inline float strideAt(const Gait& g,float height,float speed,float natural,float sideways){const float cycle=std::hypot(g.travelX,g.travelZ)*height;
 return std::max(.25f,cycle*std::clamp(std::sqrt(speed/std::max(.1f,natural)),.45f,1.05f)*(1-.38f*sideways));}
}
