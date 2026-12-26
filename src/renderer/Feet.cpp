#include "Feet.h"
#include "ClaireOutside.h"
#include "Limber.h"
#include "../game/Game.h"
#include "../game/Stride.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
using Clip=ClaireOutside::Clip;
float yawFrom(float mapAngle){return kPi*.5f-mapAngle;}   // the map's angle runs from +x, a person's from +y, and they disagree about which way is round
}
void PlayerFeet::pace(int character,bool tracked,bool crouched,float mapAngle,float height,float stride,float dt,int& clip,float& phase){
 if(!stride::Enabled)return;
 const auto* walk=biped::gaitOf(biped::PlayerFirst+character,clip);
 if(walk){const float longest=biped::longestCycle(*walk)*height*w.shorter(),quicker=std::max(1.f,stride/longest),moved=given<0?0:std::remainder(phase-given,1.f);given=phase;
  own=lastClip==clip?biped::share(own+moved*(1+(quicker-1)*w.care)+std::remainder(phase-own,1.f)*(1-w.care)*std::min(1.f,dt*5)):phase;phase=own;walking=false;return;}
 given=-1;if(!tracked){own=phase;return;}
 const float speed=length(w.velocity);walking=(clip==Clip::Idle||clip==Clip::CrouchIdle)&&w.ready&&speed>(walking?.28f:.42f);if(!walking){own=phase;return;}
 const float yaw=yawFrom(mapAngle),ahead=dot(w.velocity,biped::aheadOf(yaw)),left=dot(w.velocity,biped::rightOf(yaw));   // (these meshes have their left on +x)
 const int way=std::fabs(ahead)>=std::fabs(left)?(ahead>=0?0:1):(left>=0?2:3);clip=crouched?Clip::CrouchWalk+way:way?15+way:Clip::Walk;
 if(const auto* g=biped::gaitOf(biped::PlayerFirst+character,clip)){if(lastClip<Clip::CrouchWalk&&lastClip!=Clip::RunForward)own=biped::share(g->foot[dot(w.foot[0].at-w.foot[1].at,w.velocity)<=0?0:1].off+.01f);
  own=biped::share(own+dt*speed/biped::strideAt(*g,height,speed,1.35f,0));}
 phase=own;}
void PlayerFeet::step(const Game& game,int character,Vec2 root,float z,float mapAngle,float height,int clip,float phase,float step){
 dt=step; const int body=biped::PlayerFirst+character;biped::Input in;in.root=root;in.z=z;in.yaw=yawFrom(mapAngle);in.height=height;
 in.gait=biped::gaitOf(body,clip);const bool still=clip==Clip::Idle||clip==Clip::CrouchIdle||clip==Clip::AimIdle||clip==Clip::CrouchAim||clip==Clip::RifleShot;
 in.stand=biped::standOf(body,clip==Clip::RifleShot?int(Clip::AimIdle):still?clip:clip>=Clip::CrouchWalk&&clip<Clip::CrouchWalk+4?int(Clip::CrouchIdle):int(Clip::Idle));
 if(level!=game.level()){if(level>=0)w.shift(game.chunkOffset(level)-game.chunkOffset(game.level()));level=game.level();}
 if(dt>0){const float rate=last>=0&&lastClip==clip?std::remainder(phase-last,1.f)/dt:0;cadence=lastClip==clip?cadence+(rate-cadence)*std::min(1.f,dt*20):0;
  if(in.gait&&cadence==0)cadence=length(w.velocity)/biped::strideAt(*in.gait,height,std::max(.3f,length(w.velocity)),1.4f,0);last=phase;lastClip=clip;}
 in.phase=phase;in.cadence=in.gait?cadence:0;in.held=walking;
 const bool ours=stride::Enabled&&(in.gait||still);if(!ours)w.ready=false;   // falling, dying, crawling: the clip's
 hold=ours?std::min(1.f,hold+dt*6):0;
 if(ours)w.update(in,dt,[&](Vec2 at,float from){return game.footFloor(level,at,from);},[&](Vec2 at,float floor){return game.footClear(level,root,z,at,floor);});}
float PlayerFeet::apply(Mesh& mesh,int character,Vec2 at,float z,float mapAngle,float scale,Point3 centre,float half,float sink){
 if(hold<=0||!w.ready)return 0;const auto& skin=limber::skinOfPlayer(character,mesh.bindTriangles());if(!skin.ok||skin.corner.size()!=mesh.triangles.size()*3)return 0;
 const float yaw=yawFrom(mapAngle);std::array<Point3,2> foot{};balance::Pose p;p.stretch=true;p.base={1,1};p.footHold={hold*w.keep[0],hold*w.keep[1]};p.hips=Vec2{dot(w.sway,biped::rightOf(yaw)),dot(w.sway,biped::aheadOf(yaw))}*(hold/scale);p.twist=w.twist*hold;p.sank=sag/scale;p.give=1.8f*dt/scale;
 for(int k=0;k<2;++k){const auto& f=w.foot[size_t(k)];const Vec2 d=f.at-at;foot[size_t(k)]={dot(d,biped::rightOf(yaw))/scale+centre.x,(f.z+f.lift-z)/scale-half+centre.y,dot(d,biped::aheadOf(yaw))/scale+centre.z};p.turned[size_t(k)]=biped::turnOf(f.yaw-yaw);p.down[size_t(k)]=f.planted();p.level[size_t(k)]=f.level;}
 const auto b=limber::plant(skin,mesh.triangles,p,foot,(sink*hold+(z-w.body+w.dip)*hold)/scale);sag=b.sag*scale;for(int k=0;k<2;++k)w.tired[size_t(k)]=hold*w.keep[size_t(k)]>.9f&&b.lacking[size_t(k)]*scale>.012f;return b.sunk*scale;}
}
