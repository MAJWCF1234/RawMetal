// Flamethrowers, and the people who are given them.
//
// There is no such thing as a flame projectile in here. A burst is a clock on the man (flame_ms) and a flag (flame_lit); where
// the fire goes is worked out from where he is holding the thing, every time anybody asks (flameJets). The host's Heat.cpp
// puts that through the same `lick` as every other flame in the building, so whatever burns, burns: crates, curtains, doors,
// oil, you. A match's guest is told three numbers a man and draws the same picture. Nobody sends anybody a fire.
//
// The Incinerator is Cleanup. Killing people is the overtime; what he is paid for is what grows on the walls. With nobody to
// chase he goes round burning it. Crystals drink fire and hand it back (Heat.cpp giveBack), and nobody has told him.
//
// He is fireproof. What is on his back is not.
#include "Game.h"
#include "Growth.h"
#include "ai/guard/Config.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
namespace retro {
namespace {
constexpr float Speed=9;            // metres a second the front of it goes
constexpr float Stand=2.5f,Near=3.2f,Looks=9,Audience=14;   // how far off he stands to burn a thing, how near will do, how far he looks for one, and how near somebody has to be
constexpr float TankTakes=26;       // what the tank will put up with. A shotgun at arm's length, or a magazine by somebody who means it
constexpr int LoseInterest=25000,Admire=2600,GiveUpFor=30000;
Point3 middleOf(const Clutter& c){return {c.pos.x,c.pos.y,c.z+c.height()*.5f};}
bool rooted(const Clutter& c){return !c.broken&&growth::is(c)&&!growth::dead(c);}
bool wants(const Clutter& c){return rooted(c)&&!c.heat.alight&&c.heat.burnt<=0&&c.heat.wet<.3f;}
}
std::vector<Game::FlameJet> Game::flameJets()const{
 std::vector<FlameJet> out;if(m_aiOff)return out;
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto& npc=m_friendlyActors[i];const auto& track=npc.track();if(!guardFlamer(track.ai)||npc.frozen||!chunkResident(npc.level))continue;
  auto get=[&](const char* f){return state(friendlyKey(i,f));};
  if(const int fuse=get("tank_fuse");fuse>0){const float s=std::sin(npc.pose.yaw),c=std::cos(npc.pose.yaw),k=track.scale/1.6f;const bool down=npc.pose.clip==4||npcIncapacitated(i);
   FlameJet j;j.kind=FlameJet::Leak;j.level=npc.level;j.actor=int(i);j.from={npc.pose.position.x-s*.22f*k,npc.pose.position.y-c*.22f*k,npc.pose.z+(down?.3f:1.15f)*k};j.way={-s*.8f,-c*.8f,.6f};j.reach=.9f;j.age=float(TankFuseMs-fuse)*.001f;out.push_back(j);}
  const auto weapon=npcWeaponPose(i);if(!weapon.armed||!weapon.flamer)continue;
  FlameJet j;j.level=npc.level;j.actor=int(i);j.from=weapon.muzzle;j.way=weapon.direction;
  if(get("flame_lit")){j.kind=FlameJet::Burning;j.age=float(std::max(0,get("flame_ms")-FlameOnMs))*.001f;
   // As far as it has got, and no further than whatever is in the way.
   const float most=std::min(FlamerReach,.5f+Speed*j.age);const World& w=chunkWorld(npc.level);j.reach=.15f;
   for(float t=.3f;t<=most+.01f;t+=.3f){const Point3 p=j.from+j.way*t;if(!w.rayClear({j.from.x,j.from.y},j.from.z,{p.x,p.y},p.z,true,true,false,true))break;j.reach=t;}}
  out.push_back(j);}
 return out;}
// The clock. `keep`: he still has a reason to. Without one it goes out, and the rest of the swing is over with quickly.
void Game::guardFlameClock(size_t i,int ms,bool keep){auto get=[&](const char* f){return state(friendlyKey(i,f));};auto put=[&](const char* f,int v){setState(friendlyKey(i,f),v);};
 const int was=get("flame_ms");if(!was)return;const auto& npc=m_friendlyActors[i];
 const bool lit=keep&&was<FlameOffMs&&(was<FlameOnMs||get("flame_lit"));int now=was+(lit?ms:ms*3);
 if(now>=FlameBurstMs){put("flame_ms",0);put("flame_lit",0);put("weapon_recovery",std::clamp(npc.track().ai.recoveryMs,300,5000));return;}
 // It does not work under water. The leaflet says it does.
 const Vec2 at=npc.pose.position;const bool wet=waterLevel(friendlyWorld(npc.level),at.x,at.y,npc.pose.z)>npc.pose.z+.95f*npc.track().scale/1.6f;
 put("flame_ms",now);put("flame_lit",lit&&now>=FlameOnMs&&now<FlameOffMs&&!wet?1:0);}
bool Game::startGuardFlame(size_t i,bool chore){auto get=[&](const char* f){return state(friendlyKey(i,f));};auto put=[&](const char* f,int v){setState(friendlyKey(i,f),v);};
 if(get("flame_ms")||get("weapon_recovery"))return false;const auto& npc=m_friendlyActors[i];
 put("flame_ms",1);put("flame_lit",0);put("weapon_aim",0);
 // Work comes out of a different budget.
 if(!chore)put("weapon_rounds",std::max(0,get("weapon_rounds")-FlameFuel));
 // Nobody who works here looks up at it when he is only doing his rounds.
 if(chore)return true;
 const auto weapon=npcWeaponPose(i);const auto o=chunkOffset(npc.level);m_guardShots.push_back({{weapon.muzzle.x+o.x,weapon.muzzle.y+o.y},weapon.muzzle.z,9.f,.5f,true,int(i)});return true;}
// The noise of it, for everybody in a match alike.
void Game::updateFlames(float dt){if(dt<=0)return;
 for(const auto& j:flameJets()){if(j.kind==FlameJet::Pilot)continue;const float beat=j.kind==FlameJet::Leak?.3f:.42f,phase=float(j.actor%7)*.06f;
  if(std::floor((m_elapsed+phase)/beat)==std::floor((m_elapsed-dt+phase)/beat))continue;
  const auto o=chunkOffset(j.level)-chunkOffset(m_level);const Point3 at=j.from+j.way*(j.reach*.5f);
  auto say=[&](Sound s,float gain,float pitch,float heard){SoundEvent e{s,Vec2{at.x,at.y}+o,gain,pitch,true,16,at.z};e.aiRadius=heard;m_sounds.push_back(e);};
  if(j.kind==FlameJet::Leak)say(Sound::AmbGasLeak,.9f,1.5f+j.age*.3f,9);
  else{const bool work=guardState(size_t(j.actor))==GuardState::Patrol;say(Sound::AmbGasLeak,.8f,.62f,work?-1.f:9.f);say(Sound::FireCrackle,.9f,.7f,work?-1.f:0.f);}}}
// ---- The day job ----
bool Game::guardBurnsGrowth(size_t actor,int level,ActorPose& pose,int ms,Vec2& goal,float& goalZ,bool& wantsMove){
 const auto& config=m_friendlyActors[actor].track().ai;if(!guardFlamer(config)||!config.armed)return false;
 auto get=[&](const char* f){return state(friendlyKey(actor,f));};auto put=[&](const char* f,int v){setState(friendlyKey(actor,f),v);};
 const auto& props=level==m_level?m_clutter:m_chunks[size_t(level)].clutter;
 auto drop=[&](int rest){put("burn_prop",0);put("burn_aim",0);put("burn_ms",0);put("burn_tries",0);put("burn_rest",rest);put("guard_arrived",0);put("guard_pause",0);put("repath",0);};
 auto here=[&]{goal=pose.position;goalZ=pose.z;wantsMove=false;};
 auto turn=[&](Vec2 at){const Vec2 d=at-pose.position;const float off=std::remainder(std::atan2(d.x,d.y)-pose.yaw,2*kPi),most=3.f*float(ms)*.001f;pose.yaw+=std::clamp(off,-most,most);return std::fabs(off)<.2f;};
 if(const int skip=get("burn_skip_ms"))put("burn_skip_ms",std::max(0,skip-ms));
 if(const int rest=get("burn_rest")){put("burn_rest",std::max(0,rest-ms));
  // Stands and watches it go. Tell me you would not.
  if(get("burn_watch")||get("flame_ms")){here();return true;}
  return false;}
 put("burn_watch",0);
 int held=get("burn_prop");
 if(held&&(get("burn_level")!=level+1||size_t(held)>props.size())){drop(0);held=0;}
 if(held&&!wants(props[size_t(held-1)])){const bool his=props[size_t(held-1)].heat.alight||props[size_t(held-1)].heat.burnt>0;drop(his?Admire:200);put("burn_watch",his);here();return true;}
 const World& w=friendlyWorld(level);const Vec2 post=config.patrol.empty()?pose.position:config.patrol.front().position;
 auto clear=[&](Vec2 from,float feet,const Clutter& c){const Point3 m=middleOf(c);return w.rayClear(from,feet+1.f,{m.x,m.y},std::max(m.z,c.z+.12f),true,true,false,true);};
 if(!held){
  if(get("guard_return")||get("flame_ms"))return false;
  // He starts when there is somebody to see it. He used to have the place spotless before you got there, and nobody thanked him.
  {const auto& near1=nearestPlayer(pose.position+chunkOffset(level)-chunkOffset(m_level),pose.z);if(length(near1.body->pos-pose.position-chunkOffset(level)+chunkOffset(m_level))>Audience)return false;}
  float best=Looks;for(size_t k=0;k<props.size();++k){const auto& c=props[k];if(!wants(c)||std::fabs(c.z-pose.z)>2.2f||(get("burn_skip_ms")&&get("burn_skip")==int(k)+1))continue;
   const float d=length(c.pos-pose.position);if(level==m_friendlyActors[actor].homeLevel&&length(c.pos-post)>Looks*1.6f)continue;if(d<best){best=d;held=int(k)+1;}}
  if(!held)return false;put("burn_prop",held);put("burn_level",level+1);put("burn_ms",0);put("burn_tries",0);put("burn_aim",0);}
 const auto& c=props[size_t(held-1)];const Vec2 to=c.pos-pose.position;const float far=length(to),half=c.footprint()*.5f;
 const int spent=std::min(LoseInterest,get("burn_ms")+ms);put("burn_ms",spent);
 // Cannot be got to, or will not take: a crystal is drinking it, most likely. There is always another one.
 if(spent>=LoseInterest||get("burn_tries")>=3){put("burn_skip",held);put("burn_skip_ms",GiveUpFor);drop(500);return false;}
 if(far>Near+half||!clear(pose.position,pose.z,c)){put("burn_aim",0);const Vec2 back=far>.05f?to*(-1.f/far):Vec2{0,1};
  // Somewhere he fits that can see it: the way he is coming from if that will do, round it if not.
  goal=c.pos+back*(Stand+half);for(int k=0;k<12;++k){const float a=float((k+1)/2)*(k%2?.52f:-.52f);const Vec2 at=c.pos+Vec2{back.x*std::cos(a)-back.y*std::sin(a),back.x*std::sin(a)+back.y*std::cos(a)}*(Stand+half);
   if(at.x<.4f||at.y<.4f||at.x>23.6f||at.y>23.6f)continue;const float floor=w.supportBelow(at.x,at.y,pose.z+.6f);if(std::fabs(floor-pose.z)>1.2f||!clear(at,floor,c))continue;goal=at;break;}
  goalZ=w.supportBelow(goal.x,goal.y,pose.z+.6f);wantsMove=true;return true;}
 here();const Point3 m=middleOf(c);const Vec2 o=chunkOffset(level);
 if(turn(c.pos)){put("weapon_target",1);put("weapon_x",int(std::lround((m.x+o.x)*1000)));put("weapon_y",int(std::lround((m.y+o.y)*1000)));put("weapon_z",int(std::lround(m.z*1000)));put("burn_aim",1);}
 return true;}
// ---- The tank ----
// It is on his back, so a round has to be going his way. `at` is in this frame.
void Game::strikeFuelTank(size_t actor,Point3 at,Point3 direction,float amount,AiTargetRef by){
 const auto& npc=m_friendlyActors.at(actor);const auto& track=npc.track();if(m_netPropsRemote||track.visual!=ActorVisual::CleanupIncinerator||npc.pose.clip==4||!(amount>0)||state(friendlyKey(actor,"tank_fuse")))return;
 const Vec2 way=normalized(Vec2{direction.x,direction.y});if(dot(way,{std::sin(npc.pose.yaw),std::cos(npc.pose.yaw)})<.35f)return;
 const float up=(at.z-npc.pose.z)/std::max(.5f,friendlyHullHeight(actor,track));if(up<.45f||up>.9f)return;
 const int hurt=std::min(1000,state(friendlyKey(actor,"tank_hurt"))+int(std::ceil(amount)));setState(friendlyKey(actor,"tank_hurt"),hurt);sparkBurst(npc.level,at-Point3{chunkOffset(npc.level).x-chunkOffset(m_level).x,chunkOffset(npc.level).y-chunkOffset(m_level).y,0},direction*(-1.f),.9f,10);
 if(float(hurt)<TankTakes)return;
 setState(friendlyKey(actor,"tank_fuse"),TankFuseMs);setState(friendlyKey(actor,"tank_by_kind"),int(by.kind));setState(friendlyKey(actor,"tank_by_level"),by.level+1);setState(friendlyKey(actor,"tank_by_index"),by.index+1);
 npcVoice(actor,NpcVoiceCue::Hurt);}
void Game::updateFuelTank(size_t i,int ms){auto get=[&](const char* f){return state(friendlyKey(i,f));};const int fuse=get("tank_fuse");if(fuse<=0)return;
 setState(friendlyKey(i,"tank_fuse"),std::max(0,fuse-ms));if(fuse>ms)return;
 // Dead or alive, on his feet or not. It does not ask.
 const auto& npc=m_friendlyActors[i];const auto o=chunkOffset(npc.level);const bool down=npc.pose.clip==4||npcIncapacitated(i);const Vec2 at=npc.pose.position;const Point3 from{at.x+o.x,at.y+o.y,npc.pose.z+(down?.35f:1.1f)};
 const AiTargetRef by{ShotKind(std::clamp(get("tank_by_kind"),0,int(ShotKind::Prop))),std::max(0,get("tank_by_level")-1),get("tank_by_index")-1};
 setState(friendlyKey(i,"tank_hurt"),0);blastAt(from,by);
 const auto& track=npc.track();if(track.health&&!state(track.deadState))damageFriendly(i,float(track.health),at-Vec2{std::sin(npc.pose.yaw),std::cos(npc.pose.yaw)},by);
 igniteFlesh(heat::Flesh::Person,npc.level,int(i));}
void Game::validateGuardFlame(size_t actor)const{
 struct Bound {const char* name;int low,high;};
 static constexpr Bound bounds[]={{"flame_ms",0,FlameBurstMs},{"flame_lit",0,1},{"tank_fuse",0,TankFuseMs},{"tank_hurt",0,1000},{"tank_by_kind",0,int(ShotKind::Prop)},{"tank_by_level",0,65536},{"tank_by_index",0,1<<24},
  {"burn_prop",0,1<<24},{"burn_level",0,65536},{"burn_ms",0,LoseInterest},{"burn_tries",0,3},{"burn_rest",0,GiveUpFor},{"burn_watch",0,1},{"burn_aim",0,1},{"burn_skip",0,1<<24},{"burn_skip_ms",0,GiveUpFor}};
 for(const auto& b:bounds)if(const int v=state(friendlyKey(actor,b.name));v<b.low||v>b.high)throw std::runtime_error(std::string("Invalid saved flamethrower state: ")+b.name);}
}
