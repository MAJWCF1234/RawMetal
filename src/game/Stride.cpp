// Everybody's feet, every frame (Stride.h). Minds move bodies and know nothing about legs; this looks at where the bodies
// went and works out what the legs must have been doing. Nothing here decides anything, so none of it is saved or sent:
// a guest's guards stand on feet the guest worked out for itself.
#include "Game.h"
#include "Stride.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace stride {
int body(ActorVisual v){return !humanActorVisual(v)?-1:cleanupActorVisual(v)?biped::CleanupFirst+cleanupActorBody(v):std::max(0,civilianActorBody(v));}
// Quicker than the ground strictly asks for. Matched to the floor he wades; this is what looks like a man with somewhere to be.
// One of them has a run of his own. The others walk faster, and we do not talk about it.
int paces(ActorVisual v,Vec2 velocity,float yaw){return v==ActorVisual::CleanupRiot&&dot(velocity,biped::aheadOf(yaw))>2.2f?8:1;}
float rate(ActorVisual v,Vec2 velocity,float yaw){const auto* g=biped::gaitOf(body(v),paces(v,velocity,yaw));const float speed=length(velocity);if(!Enabled||!g)return speed*1.1f;
 return speed<1e-3f?0:speed*(dot(velocity,biped::aheadOf(yaw))<-.25f*speed?-1.1f:1.1f);}
}
namespace {
struct Man {std::uint64_t key=0;int level=0;biped::Walker w;bool seen=false;float quiet=0;stride::Legs legs;};
struct Everybody {std::vector<Man> men;};
Man* of(Everybody& e,std::uint64_t key){for(auto& m:e.men)if(m.key==key)return &m;return nullptr;}
}
float Game::footFloor(int level,Vec2 at,float from)const{const Vec2 global=chunkOffset(level)+at;const int c=friendlyChunkAt(global,level);if(c<0||!chunkResident(c))return from-99;
 const Vec2 here=global-chunkOffset(c);return chunkWorld(c).supportBelow(here.x,here.y,from);}
// Can a foot be there: nothing between it and his shins.
bool Game::footClear(int level,Vec2 from,float z,Vec2 to,float floor)const{Point3 n;return chunkWorld(level).shotFraction({from.x,from.y,z+.45f},{to.x,to.y,floor+.16f},n)>=1;}
const stride::Legs* Game::npcLegs(std::uint64_t key)const{const auto* e=m_strides.peek<Everybody>();if(e&&stride::Enabled)for(const auto& m:e->men)if(m.key==key)return m.legs.hold>0?&m.legs:nullptr;return nullptr;}
bool Game::npcFeet(size_t actor,std::array<Vec2,2>& at)const{const auto* e=m_strides.peek<Everybody>();if(e&&stride::Enabled)for(const auto& m:e->men)if(m.key==stride::minded(actor)&&m.w.ready){at={m.w.foot[0].at,m.w.foot[1].at};return true;}return false;}
// Setting off: whichever foot is behind goes first. It is the only one that can.
float Game::npcFirstStep(size_t actor,Vec2 way)const{std::array<Vec2,2> at;const auto& t=m_friendlyActors[actor].track();const auto* g=biped::gaitOf(stride::body(t.visual),1);if(!g||!stride::Enabled||!npcFeet(actor,at))return -1;
 const int k=dot(at[0]-at[1],way)<=0?0:1;const bool back=dot(way,biped::aheadOf(m_friendlyActors[actor].pose.yaw))<-.25f*length(way);return biped::share(back?g->foot[size_t(k)].on-.01f:g->foot[size_t(k)].off+.01f);}
void Game::updateStrides(float dt){
 if(!stride::Enabled||dt<=0)return;
 auto& e=m_strides.get<Everybody>();for(auto& m:e.men)m.seen=false;
 std::vector<Vec2> eyes;for(const auto& p:players())eyes.push_back(p.body->pos+chunkOffset(m_level));
 const auto walk=[&](std::uint64_t key,int level,const ActorTrack& track,const ActorPose& pose,int actor){
  const int body=stride::body(track.visual);if(body<0||(pose.clip!=0&&pose.clip!=1&&pose.clip!=2&&pose.clip!=3&&pose.clip!=5))return;
  const Vec2 global=pose.position+chunkOffset(level);float away=1e9f;for(const Vec2 p:eyes)away=std::min(away,length(p-global));if(away>stride::Near)return;
  Man* found=of(e,key);if(!found){e.men.push_back({});found=&e.men.back();found->key=key;found->level=level;}
  auto& m=*found;m.seen=true;auto& L=m.legs;
  if(m.level!=level){m.w.shift(chunkOffset(m.level)-chunkOffset(level));m.level=level;}
  const bool crouched=pose.clip==5||(actor>=0&&friendlyHullHeight(size_t(actor),track)<track.scale-.01f),going=pose.clip==1;
  biped::Input in;in.root=pose.position;in.z=pose.z;in.yaw=pose.yaw;in.height=track.scale;
  in.stand=biped::standOf(body,crouched?5:0);if(!in.stand)in.stand=biped::standOf(body,0);
  if(going){L.clip=stride::paces(track.visual,m.w.velocity,pose.yaw);in.gait=biped::gaitOf(body,L.clip);in.cadence=stride::rate(track.visual,m.w.velocity,pose.yaw);
   // A mind keeps its own count (it is saved, and sent to guests); rails do not.
   if(actor>=0)L.phase=pose.phase;else L.phase=biped::share(L.phase+in.cadence*std::min(dt,.1f));in.phase=L.phase;if(in.cadence==0)in.gait=nullptr;}
  const balance::Pose* off=actor>=0?npcBalance(size_t(actor)):nullptr;in.held=off||crouched;
  m.w.update(in,dt,[&](Vec2 at,float from){return footFloor(level,at,from);},[&](Vec2 at,float floor){return footClear(level,in.root,in.z,at,floor);});
  L.walk=std::clamp(L.walk+(going?dt:-dt)*6.5f,0.f,1.f);L.hold=std::min({1.f,L.hold+dt*5,std::max(0.f,(stride::Near-away)*.25f)});
  // Put in the renderer's terms; and if he is busy keeping his balance, those feet are the ones he is using.
  auto& P=L.pose;P=off?*off:balance::Pose{};L.lean=off?off->lean:m.w.lean*(.8f*L.hold*m.w.care);
  float mine=0;for(int k=0;k<2;++k){const size_t K=size_t(k);auto& f=m.w.foot[K];const float his=off?std::clamp(off->footHold[K],0.f,1.f):0.f;const Point3 at{f.at.x,f.at.y,f.z+f.lift};
   P.foot[K]=off?at+(off->foot[K]-at)*his:at;P.footHold[K]=his+(1-his)*L.hold*m.w.keep[K];P.base[K]=1-his;P.down[K]=f.planted();P.level[K]=f.level*(1-his);P.turned[K]=biped::turnOf(f.yaw-pose.yaw)*(1-his);mine+=.5f*(1-his);
   if(his>.5f){f.at=f.to={off->foot[K].x,off->foot[K].y};f.z=f.toZ=pose.z;f.lift=0;f.t=-1;f.gait=false;f.yaw=pose.yaw;f.down=1;}}
  L.down={m.w.foot[0].planted(),m.w.foot[1].planted()};P.twist=m.w.twist*mine*L.hold;P.drop+=(pose.z-m.w.body+m.w.dip)*mine*L.hold;P.hips=m.w.sway*(mine*L.hold);P.stretch=true;
  m.quiet-=dt;
  // Heard when it lands, and not a metre later (FriendlyAI.cpp does it by the metre for anyone too far off to have feet).
  if(going&&!m_netCreaturesRemote&&(m.w.landed[0]||m.w.landed[1])&&length(m.w.velocity)>.35f&&m.quiet<=0){m.quiet=.3f;const World& w=chunkWorld(level);const Vec2 at=m.w.foot[m.w.landed[0]?0:1].at;const bool guard=actor>=0&&track.ai.mode==ActorAiMode::Guard;const int take=m.w.steps&3;const auto floor=stepSoundAt(w,pose.position);
   SoundEvent step{guard?floor:Sound(int(floor)+take),at+chunkOffset(level)-chunkOffset(m_level),guard?.3f:.34f,.96f+.03f*float(take%2),true,17,pose.z+.04f};if(!guard)step.aiRadius=-1;m_sounds.push_back(step);}
 };
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto& n=m_friendlyActors[i];if(chunkResident(n.level)&&autonomousActor(n.track())&&!npcIncapacitated(i)&&!npcHeld(i)&&!npcRising(i)&&!npcStowed(i)&&!(n.track().deadState&&state(n.track().deadState)))walk(stride::minded(i),n.level,n.track(),n.pose,int(i));}
 for(int level=0;level<chunkCount();++level)if(chunkResident(level)){const World& w=chunkWorld(level);for(size_t i=0;i<w.actorTracks().size();++i){const auto& t=w.actorTracks()[i];if(!t.platform&&!autonomousActor(t))walk(stride::railed(level,i),level,t,w.actorPose(i),-1);}}
 std::erase_if(e.men,[](const Man& m){return !m.seen;});
}
}
