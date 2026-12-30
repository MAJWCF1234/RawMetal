#include "Match.h"
#include "MatchProtocol.h"
#include "Wire.h"
#include "../game/Game.h"
#include "../game/Combat.h"
#include "../world/CustomCampaign.h"
#include <algorithm>
#include <cmath>
// What keeps a co-op game going when somebody does not (docs/Systems/multiplayer.md "Going on"):
//  - Keep: the few things a guest never needed to know until the day it is the host. Which script events have been and
//    gone, who is dead on the maps it never saw, and what was in the host's pockets. Losing the host used to end the
//    evening. Now it costs you the host.
//  - A guest who turns up on map ninety gets the guns the host has. He walked here in a menu, but still.
//  - Things handed from one pocket to another.
//  - Teammates with nobody in them (the deathmatch ones are in MatchBots.cpp, and they are not on your side).
namespace retro::net {
using namespace protocol;
namespace {
enum:std::uint8_t{Fired=1,Dead=2,Pocket=3,Gun=4,Thing=5,Gone=128};
constexpr float KeepInterval=1.f;
constexpr std::size_t KeepMost=6000;   // to a packet; nine bytes each
float wrapped(float a){return std::remainder(a,kTwoPi);}
}
// ----- What the heir would need -----
std::vector<Match::Kept> Match::worthKeeping()const{
 const Game& g=m_game;std::vector<Kept> out;
 for(const auto id:g.m_firedEvents)out.push_back({Fired,id,0});
 for(int l=0;l<g.chunkCount();++l){const auto& list=g.chunkEnemies(l);for(std::size_t i=0;i<list.size()&&i<4096;++i)if(!list[i].alive&&!list[i].summon)out.push_back({Dead,std::uint32_t(l)<<16|std::uint32_t(i),std::uint32_t(list[i].kind)});}
 for(const auto& q:g.m_questItems)out.push_back({Pocket,q.id,std::uint32_t(q.count)});
 std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end()),out.end());return out;
}
void Match::sendKept(const PeerId* to){
 auto now=worthKeeping();std::vector<Kept> say;
 if(to)say=now;
 else{
  std::set_difference(now.begin(),now.end(),m_keptSent.begin(),m_keptSent.end(),std::back_inserter(say));
  std::vector<Kept> gone;std::set_difference(m_keptSent.begin(),m_keptSent.end(),now.begin(),now.end(),std::back_inserter(gone));
  for(auto k:gone){k[0]|=Gone;say.push_back(k);}
  m_keptSent=std::move(now);if(say.empty())return;}
 for(std::size_t at=0;at<say.size()||(to&&at==0);){
  wire::Writer w;w.u8(Keep).u8(to&&at==0?1:0);const std::size_t n=std::min(KeepMost,say.size()-at);w.u16(unsigned(n));
  for(std::size_t i=0;i<n;++i){const auto& k=say[at+i];w.u8(k[0]).u32(k[1]).u32(k[2]);}
  at+=std::max<std::size_t>(n,1);if(to)send(*to,Events,w,true);else broadcast(Events,w,true);}
}
// The guns the host carries, one load and one spare of each, and a torch. To somebody who has just walked in.
void Match::sendKit(const PeerId& to){
 const Game& g=m_game;if(m_mode!=Mode::Coop||g.crewRule())return;wire::Writer w;w.u8(Keep).u8(0);const std::size_t at=w.b.size();w.u16(0);unsigned n=0;
 for(const auto id:{WeaponId::Shotgun,WeaponId::Handgun,WeaponId::MachinePistol,WeaponId::Sniper})if(g.ownsWeapon(id)){w.u8(Gun).u32(std::uint32_t(id)).u32(std::uint32_t(playerWeaponDef(id).cycle.tubeCapacity*2));++n;}
 if(g.hasFlashlight()){w.u8(Thing).u32(Game::Flashlight).u32(1);++n;}
 if(!n)return;w.b[at]=std::uint8_t(n&255);w.b[at+1]=std::uint8_t(n>>8);send(to,Events,w,true);
}
void Match::hearKept(wire::Reader& r){
 Game& g=m_game;if(r.u8()&1)m_told.clear();
 for(int n=int(r.u16());n>0&&!r.bad;--n){Kept k{r.u8(),0,0};k[1]=r.u32();k[2]=r.u32();if(r.bad)break;
  if(k[0]==Gun){const auto id=WeaponId(k[1]);const int rounds=int(std::min(k[2],200u));if(k[1]<1||k[1]>4||g.ownsWeapon(id))continue;
   if(id==WeaponId::Handgun)g.grantHandgun(rounds);else if(id==WeaponId::MachinePistol)g.grantMachinePistol(rounds);else if(id==WeaponId::Sniper)g.grantSniper(rounds);
   else{g.m_shotgunOwned=true;auto& pool=g.m_player.pool(id);pool.total+=rounds;pool.loaded=std::min(rounds,playerWeaponDef(id).cycle.tubeCapacity);}
   continue;}
  if(k[0]==Thing){if(!g.hasQuestItem(k[1]))g.giveQuestItem(k[1],int(std::clamp(k[2],1u,99u)));continue;}
  if(k[0]&Gone){k[0]&=127;m_told.erase(k);}else m_told.insert(k);}
}
// The old host is gone and this machine has his world, more or less. These are the less.
void Match::inherit(){
 Game& g=m_game;
 g.m_firedEvents.clear();
 for(const auto& k:m_told){
  if(k[0]==Fired)g.m_firedEvents.push_back(k[1]);
  else if(k[0]==Dead){const int l=int(k[1]>>16);const std::size_t i=k[1]&0xFFFFu;if(l>=g.chunkCount())continue;auto& list=l==g.m_level?g.m_enemies:g.m_chunks[std::size_t(l)].enemies;
   if(i<list.size()&&list[i].alive&&std::uint32_t(list[i].kind)==k[2]){list[i].alive=false;list[i].hp=0;list[i].deathTime=1000;}}
  else if(k[0]==Pocket)if(const int have=g.questItemCount(k[1]);have<int(k[2]))g.giveQuestItem(k[1],int(k[2])-have);}   // the keycard he had on him: it was going to be a very short evening otherwise
 m_told.clear();m_keptSent.clear();
 for(auto& e:g.m_enemies)e.target=0;
 m_creatureTargets.clear();m_creatureLevel=-1;m_actorTargets.clear();m_skinbotTargets.clear();
 m_sentStates.clear();m_sentObjectives.clear();m_sentProps.clear();m_clockSent.clear();m_syncTimer=0;m_fullSyncTimer=0;
 clearWorld();m_lastLevel=g.m_level;
}
void Match::hostKeep(float dt){
 if(m_mode!=Mode::Coop||(m_keepTimer-=dt)>0)return;m_keepTimer=KeepInterval;
 for(int i=0;i<MaxSlots;++i){const auto& s=m_slots[std::size_t(i)];if(i!=m_selfSlot&&s.used&&s.ready&&!s.bot){sendKept(nullptr);return;}}
 m_keptSent.clear();
}
// ----- From one pocket to another -----
void Match::handOver(int from,int to,int what,std::uint32_t id,int count){
 Game& g=m_game;count=std::clamp(count,1,99);if(from<0||from>=MaxSlots)return;
 auto& giver=m_slots[std::size_t(from)];bool ok=to>=0&&to<MaxSlots&&to!=from&&m_slots[std::size_t(to)].used&&!m_slots[std::size_t(to)].bot&&m_slots[std::size_t(to)].alive&&giver.alive;
 if(ok){const auto &a=giver.latest.world,&b=m_slots[std::size_t(to)].latest.world;ok=std::hypot(a.x-b.x,a.y-b.y)<4.f&&std::fabs(a.z-b.z)<2.f;}
 if(what==1){if(ok)g.passGood(from,to,id);if(!ok)return;}   // a bought one: it never left the host's books
 const int gets=ok?to:from;   // they walked off with their hand out. It goes back
 if(gets==m_selfSlot)g.receiveGift(what,id,count,ok?giver.name:std::string());
 else{wire::Writer w;w.u8(Given).u8(unsigned(what)).u32(id).u16(unsigned(count)).str(ok?giver.name:std::string());send(m_slots[std::size_t(gets)].peer,Events,w,true);}
}

// ----- Teammates with nobody in them -----
// They stay with whoever is nearest, keep their heads down when you do, and do not start anything. They shoot at what is
// already coming for you, they are no better at it than you are, and when one is left behind he is suddenly not.
void Match::driveMate(int slot,float dt){
 Game& g=m_game;auto& s=m_slots[std::size_t(slot)];Bot& b=m_bots[slot];constexpr int Pistol=int(WeaponId::Handgun);const auto& gun=playerWeaponDef(WeaponId::Handgun).cycle;
 if(!s.alive||!s.haveState||!s.spawned){const unsigned seed=b.seed;b=Bot{};b.seed=seed;return;}
 if(b.nerve<0){b.nerve=botDice(b);b.gun=Pistol;b.loaded=gun.tubeCapacity;b.health=s.health;}
 NetPlayerState st=s.latest;const World* w=worldOf(st.level);
 const auto flat=[&](Point3 p){return std::hypot(p.x-st.world.x,p.y-st.world.y);};
 int lead=-1;float near=1e9f;for(int i=0;i<MaxSlots;++i){const auto& q=m_slots[std::size_t(i)];if(q.bot||!q.used||!q.alive||!q.spawned||!q.haveState)continue;
  const float d=flat(q.latest.world)+3*std::fabs(q.latest.world.z-st.world.z)+(i==b.hitBy?-2.f:0.f);if(d<near){near=d;lead=i;}}
 b.hitBy=lead;   // (here: whom it was with. It does not change its mind over half a metre)
 if(lead>=0){const auto& q=m_slots[std::size_t(lead)].latest;const bool lost=!w||flat(q.world)>16||std::fabs(q.world.z-st.world.z)>3||(q.level!=st.level&&!g.stitchedTo(q.level,st.level))||b.stuck>1.2f;
  b.away=lost&&q.grounded&&!q.move?b.away+dt:std::max(0.f,b.away-dt);
  if(!w||b.away>2.2f){const Spawn sp=besideSlot(lead,slot);placePlayer(slot,sp.level,sp.world);b.away=b.stuck=0;b.goal=false;b.pace={};return;}}
 if(!w)return;
 const Vec2 o=origin(st.level);const Point3 eye{st.world.x,st.world.y,st.world.z+(st.crouched?1.02f:1.62f)};
 if(s.health<b.health-.5f)b.hitAt=m_clock;else if(m_clock-b.hitAt>8&&s.health<100)s.health=std::min(100.f,s.health+2.5f*dt);b.health=s.health;
 // What is coming for us. Not what might: a guard on his rounds is nobody's business.
 if((b.look-=dt)<=0){b.look=.15f+.03f*botDice(b);int found=-1;float best=20;Point3 at{};
  const auto& list=g.chunkEnemies(st.level);
  for(std::size_t i=0;i<list.size();++i){const auto& e=list[i];if(!e.alive||e.sleeping()||e.frozen||e.companion()||e.rise>0||!factionsHostile(e.faction,AiFaction::Player)||(e.awareness<=0&&e.state!=Enemy::State::Chase))continue;
   const Point3 mid{e.pos.x+o.x,e.pos.y+o.y,e.z+e.hull()*.6f};const float d=flat(mid);if(d<best&&botSees(st.level,eye,mid)){best=d;found=int(i);at=mid;}}
  for(std::size_t i=0;i<g.m_friendlyActors.size();++i){const auto& n=g.m_friendlyActors[i];if(n.level!=st.level||n.pose.clip==4||n.track().ai.mode!=ActorAiMode::Guard||g.guardState(i)!=GuardState::Alert||g.npcIncapacitated(i)||g.npcHeld(i)||(n.track().deadState&&g.state(n.track().deadState)))continue;
   const Point3 mid{n.pose.position.x+o.x,n.pose.position.y+o.y,n.pose.z+1.15f};const float d=flat(mid);if(d<best&&botSees(st.level,eye,mid)){best=d;found=10000+int(i);at=mid;}}
  if(found!=b.target){b.target=found;b.seenAt=m_clock;b.offYaw=(botDice(b)*2-1)*.16f;b.offPitch=(botDice(b)*2-1)*.05f;}
  if(found>=0)b.lastSeen=at;}
 const bool sees=b.target>=0;
 // Legs: a step behind and to one side, each on a side of its own.
 Vec2 step{};float speed=3.6f;b.crouch=false;
 if(lead>=0){const auto& q=m_slots[std::size_t(lead)].latest;const float side=(slot&1?1.f:-1.f)*(.8f+.25f*float(slot%3)),back=1.5f+.4f*float(slot%4);
  b.crouch=(q.crouched||q.prone)&&flat(q.world)<7&&!sees;const float gap=flat(q.world);
  if(gap>2.9f||(b.goal&&gap>1.9f)){
   const Point3 to=gap>5?q.world:Point3{q.world.x-std::cos(q.angle)*back-std::sin(q.angle)*side,q.world.y-std::sin(q.angle)*back+std::cos(q.angle)*side,q.world.z};b.goal=true;
   if((b.route-=dt)<=0){b.route=.1f;b.way={};const Vec2 lo=origin(q.level);const World* there=worldOf(q.level);const bool stand=gap<=5&&there&&there->fits(to.x-lo.x,to.y-lo.y,q.world.z+.05f,Player::StandingHeight,true);
    if(!botWay(slot,b,q.level,stand?to:q.world,b.way))b.stuck+=.2f;}
   step=b.way;speed=gap>5.5f?5.4f:std::max(1.6f,std::min(4.2f,length(q.velocity)+1.2f));if(b.crouch)speed=1.9f;}
  else b.goal=false;}
 if(sees&&lead>=0&&flat(m_slots[std::size_t(lead)].latest.world)<9){const Vec2 at=normalized(Vec2{b.lastSeen.x-st.world.x,b.lastSeen.y-st.world.y}),side{-at.y,at.x};
  if((b.strafe-=dt)<=0){b.strafe=.5f+.9f*botDice(b);b.side=botDice(b)<.3f?0.f:botDice(b)<.5f?-1.f:1.f;}
  const float far=flat(b.lastSeen);step=normalized(side*b.side+at*(far<4?-1.f:0.f));speed=3.f;if(b.side==0&&far>=4)step={};}
 botStride(b,st,*w,step,speed,dt);
 if(length(step)>.1f&&length(st.velocity)<speed*.25f)b.stuck+=dt;else b.stuck=std::max(0.f,b.stuck-dt*2);
 botFeet(slot,b,st,w);if(!s.alive)return;
 // Eyes, and what is in its hands.
 float yaw=length(b.pace)>.5f?std::atan2(b.pace.y,b.pace.x):lead>=0?m_slots[std::size_t(lead)].latest.angle+std::sin(m_clock*.35f+b.nerve*6)*.9f:st.angle,pitch=0;
 if(sees){yaw=std::atan2(b.lastSeen.y-eye.y,b.lastSeen.x-eye.x);pitch=std::atan2(b.lastSeen.z-eye.z,std::max(.3f,flat(b.lastSeen)));
  const float settle=std::exp(-dt/.3f);b.offYaw*=settle;b.offPitch*=settle;const float keep=std::exp(-dt*5.f),kick=.02f*std::sqrt(1-keep*keep);
  const auto bell=[&]{return (botDice(b)+botDice(b)+botDice(b)-1.5f)*2;};b.shakeYaw=b.shakeYaw*keep+bell()*kick;b.shakePitch=b.shakePitch*keep+bell()*kick*.7f;}
 else b.shakeYaw=b.shakePitch=0;
 {const float stiff=sees?16.f:7.f,most=sees?9.f:4.f;const auto wrist=[&](float want,float& rate){rate+=(want*stiff*stiff-rate*2*stiff)*std::min(dt,.02f);rate=std::clamp(rate,-most,most);return rate*dt;};
  st.angle=wrapped(st.angle+wrist(wrapped(yaw+(sees?b.offYaw:0.f)+b.shakeYaw-st.angle),b.turnYaw));st.pitch=std::clamp(st.pitch+wrist(pitch+(sees?b.offPitch:0.f)+b.shakePitch-st.pitch,b.turnPitch),-1.4f,1.4f);}
 st.weapon=Pistol;st.crouched=b.crouch;st.prone=false;st.aiming=sees;st.move=0;st.reloadAge+=dt;
 {const auto* q=lead>=0?&m_slots[std::size_t(lead)].latest:nullptr;st.torch=q&&q->torch;st.hidden=q&&q->hidden&&!sees&&flat(q->world)<5;}   // you are in the locker; it is not in the corridor waving
 b.cool-=dt;
 if(b.reload>=0){if((b.reload-=dt)<0)b.loaded=gun.tubeCapacity;}
 else if(b.loaded<=0||(!sees&&b.loaded<gun.tubeCapacity/2)){b.reload=std::max(1.4f,gun.reloadTime);st.reloadAge=0;}
 const float reach=flat(b.lastSeen),wide=std::atan2(.32f,std::max(.5f,reach));
 if(sees&&b.reload<0&&b.loaded>0&&b.cool<=0&&m_clock-b.seenAt>.4f&&std::hypot(wrapped(yaw-st.angle),pitch-st.pitch)<wide*1.2f){
  const Point3 dir{std::cos(st.angle)*std::cos(st.pitch),std::sin(st.angle)*std::cos(st.pitch),std::sin(st.pitch)};
  // Not through one of you.
  bool friendly=false;for(int i=0;i<MaxSlots&&!friendly;++i){const auto& q=m_slots[std::size_t(i)];if(i==slot||!q.used||!q.alive||!q.haveState)continue;const Vec2 to{q.latest.world.x-eye.x,q.latest.world.y-eye.y},d{std::cos(st.angle),std::sin(st.angle)};
   const float along=dot(to,d);friendly=along>0&&along<reach&&std::fabs(to.x*d.y-to.y*d.x)<.5f;}
  if(friendly)b.cool=.2f;
  else{--b.loaded;++st.shots;b.cool=std::max(.34f,gun.fireCooldown*1.6f)+.35f*botDice(b);b.offPitch+=.012f;b.offYaw+=(botDice(b)-.5f)*.02f;
   st.life=s.life;s.latest.world=st.world;s.latest.level=st.level;s.lastShotAt=m_clock;const Vec2 q=origin(st.level);
   resolveShot(slot,Pistol,st.level,{eye.x-q.x,eye.y-q.y,eye.z},dir,m_clock,b.seed);if(!s.alive)return;}}
 s.lastShots=st.shots;st.life=s.life;st.alive=true;st.health=s.health;s.latest=st;s.acceptedAt=m_clock;
 if(s.history.empty()||s.history.back().t<m_clock)s.history.push_back({m_clock,st});
}
}
