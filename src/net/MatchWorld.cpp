#include "Match.h"
#include "MatchProtocol.h"
#include "Wire.h"
#include "../game/Balance.h"
#include "../game/Game.h"
#include <algorithm>
#include <cmath>
// Everything else that happens in a match's world, for the people who are not the host (docs/Systems/multiplayer.md
// "What a guest sees, hears and does"). This file is what the guests spent a year without: they played a silent film
// in which guards were strangled by nobody and barrels never went off.
//
//  Host to guests, only for the maps a guest stands on or beside:
//   - Fires: the flames as they are drawn (5 Hz, whole list, newest wins); Burnt: what the heat did to props, people
//     and cloth (when it changes). Guests draw it and age it. They never work out heat for themselves.
//   - Heard: the sounds the host's world made near that guest. A sound this machine already made is not made twice.
//   - Blast, Arc, Upset, Grenades, Drones: what the guests' machines do not run.
//   - MapState: broken panes, destroyed tiles and push crates; again every few seconds, so a late joiner has them too.
//  Guest to host:
//   - Hand: a choke, a hold, a release, an order, a word in a conversation. HandPose: where the man in his hands is.
//   - CrateShove: a shoulder to a crate.
namespace retro::net {
using namespace protocol;
namespace {
constexpr float FireInterval=.2f,BurntInterval=.5f,BurntAgain=4,MapInterval=.1f,MapAgain=4,HandPoseInterval=1/15.f,ThrownInterval=1/12.f;
constexpr float HandGrace=.9f;       // how long a guest believes its own hands over the host's last word
constexpr float ChokeSeconds=.42f;   // Game::updateTakedown's
constexpr float SameSoundWay=1.6f,SameSoundTime=.7f;
constexpr int MostSounds=14;         // to one guest in one frame: past that it is a noise, not sounds
constexpr std::size_t UnreliableMost=1100;
std::uint32_t millis(float s){return std::uint32_t(std::max(0.f,s)*1000.f);}
std::uint64_t hashOf(const std::vector<std::uint8_t>& b){std::uint64_t h=0xCBF29CE484222325ull;for(auto x:b){h^=x;h*=0x100000001B3ull;}return h;}
void at16(wire::Writer& w,Point3 p){w.q16(p.x,512).q16(p.y,512).q16(p.z,256);}
Point3 at16(wire::Reader& r){Point3 p;p.x=r.q16(512);p.y=r.q16(512);p.z=r.q16(256);return p;}
unsigned small(float v,float scale){return unsigned(std::clamp(int(std::lround((std::isfinite(v)?v:0.f)*scale)),0,255));}
float far2(Vec2 a,Vec2 b){return std::hypot(a.x-b.x,a.y-b.y);}
}

void Match::clearWorld(){
 Game& g=m_game;g.m_netReaches.clear();g.m_netHands.clear();g.m_netHeard.clear();g.m_netBlasts.clear();g.m_netShoves.clear();g.m_netUpsets.clear();g.m_netArcs.clear();g.m_netStirs.clear();
 g.m_netGrenades.clear();g.m_netDrones.clear();g.m_netSlot=0;m_world={};
}
std::vector<int> Match::watchers(int level)const{std::vector<int> to;for(int i=0;i<MaxSlots;++i)if(i!=m_selfSlot&&seesLevel(i,level))to.push_back(i);return to;}

// ===== The host =====
void Match::hostWorld(float dt){
 Game& g=m_game;auto& W=m_world;const int maps=g.chunkCount();g.m_netSlot=0;
 if(int(W.levels.size())!=maps)W.levels.assign(size_t(maps),{});
 bool anyone=false;for(int i=0;i<MaxSlots;++i)anyone|=i!=m_selfSlot&&m_slots[size_t(i)].used&&m_slots[size_t(i)].ready;
 // What the fires and the current did to the guests (the minds' blows went out in coopHostFrame).
 if(m_mode==Mode::Deathmatch){for(const auto& h:g.m_netHurts)damage(h.id,-1,h.amount,0);g.m_netHurts.clear();}
 for(const auto& h:g.m_netHands)if(h.kind==NetHand::Kind::Give)workHand(m_selfSlot,h);   // its own hand out
 g.m_netHands.clear();
 hostHands();
 if(!anyone){g.m_netHeard.clear();g.m_netBlasts.clear();g.m_netUpsets.clear();g.m_netArcs.clear();g.m_netStirs.clear();return;}
 auto tell=[&](int level,const wire::Writer& w,bool sure){for(int i:watchers(level))send(m_slots[size_t(i)].peer,sure?Events:State,w,sure);};
 // Before MapState, so the barrel goes off before it goes missing.
 for(const auto& b:g.m_netBlasts){wire::Writer w;w.u8(Blast).level(b.level).u8(b.barrel?1:0).u8(unsigned(b.x&255)).u8(unsigned(b.y&255));at16(w,b.at);tell(b.level,w,true);}
 g.m_netBlasts.clear();
 for(const auto& a:g.m_netArcs){wire::Writer w;w.u8(Arc).level(a.level).u8((a.burst?1u:0u)|(a.resonance?2u:0u)).u8(small(a.seconds,50)).unit8(a.strength);at16(w,a.from);at16(w,a.to);tell(a.level,w,false);}
 g.m_netArcs.clear();
 {int n=0;for(const auto& s:g.m_netStirs){if(++n>40)break;wire::Writer w;w.u8(Stir).level(s.level).u8(unsigned(s.kind));at16(w,s.a);w.q16(s.b.x,256).q16(s.b.y,256).q16(s.b.z,256).u8(small(s.reach,16)).u8(small(s.strength,64));tell(s.level,w,false);}
  g.m_netStirs.clear();}
 {int n=0;for(const auto& u:g.m_netUpsets){if(++n>24&&!u.fall)continue;if(u.actor>=g.m_friendlyActors.size())continue;
   wire::Writer w;w.u8(Upset).u16(unsigned(u.actor)).u8(u.fall?1:0);at16(w,u.at);w.q16(u.push.x,1024).q16(u.push.y,1024).unit8(u.hurt);tell(g.m_friendlyActors[u.actor].level,w,u.fall);}
  g.m_netUpsets.clear();}
 hostSounds();
 // The flames.
 if((W.fireTimer-=dt)<=0){W.fireTimer=FireInterval;std::vector<std::vector<const heat::Fire*>> by(static_cast<size_t>(maps));
  for(const auto& f:g.fires())if(f.level>=0&&f.level<maps)by[size_t(f.level)].push_back(&f);
  for(int l=0;l<maps;++l){auto& s=W.levels[size_t(l)];const auto& list=by[size_t(l)];if(list.empty()&&s.fireLast<=0)continue;s.fireLast=list.empty()?s.fireLast-1:3;
   wire::Writer w;w.u8(Fires).u32(millis(m_clock)).level(l).u8(unsigned(std::min<size_t>(list.size(),255)));
   for(size_t k=0;k<list.size()&&k<255;++k){const auto& f=*list[k];const bool flame=f.kind==heat::Kind::Flame;at16(w,f.at);
    w.u8(unsigned(f.kind)).u16((f.seed^(f.seed>>16))&0xFFFFu).u8(small(f.skirt,64)).u8(small(f.half,64)).u8(small(f.tall,64)).unit8(f.strength).u8(small(flame?f.since:g.m_elapsed-f.since,10)).u8(flame?unsigned(std::lround(std::clamp(f.drained,0.f,1.f)*100)):small(f.until-g.m_elapsed,10));}
   tell(l,w,w.b.size()>UnreliableMost);}}
 // What they leave.
 if((W.burntTimer-=dt)<=0){W.burntTimer=BurntInterval;
  for(int l=0;l<maps;++l){auto& s=W.levels[size_t(l)];if(!g.chunkResident(l))continue;const auto to=watchers(l);if(to.empty())continue;const auto told=g.heatTold(l);
   wire::Writer w;w.u8(Burnt).level(l).u16(unsigned(std::min<size_t>(told.props.size(),4000)));
   for(size_t k=0;k<told.props.size()&&k<4000;++k){const auto& p=told.props[k];w.u8(unsigned((p.id>>16)-1)&255u).u16(p.id&0xFFFFu).u8(small(p.over,.125f)).unit8(p.burnt).u8((p.alight?1u:0u)|(p.live?2u:0u)|(p.wet?4u:0u));}
   w.u16(unsigned(std::min<size_t>(told.skins.size(),4000)));for(size_t k=0;k<told.skins.size()&&k<4000;++k){const auto& p=told.skins[k];w.u8(unsigned(p.kind)).u16(unsigned(p.index)).unit8(p.burnt).u8(p.alight?1:0);}
   w.u8(unsigned(std::min<size_t>(told.rags.size(),64)));for(size_t k=0;k<told.rags.size()&&k<64;++k){const auto& c=told.rags[k];w.u16(unsigned(c.index)).u16(unsigned(c.burnt.size()));for(float b:c.burnt)w.unit8(b);}
   w.u8(unsigned(std::min<size_t>(told.doors.size(),255)));for(size_t k=0;k<told.doors.size()&&k<255;++k){const auto& d=told.doors[k];w.u8(unsigned(d.index)).unit8(d.burnt).u8((d.alight?1u:0u)|(d.gone?2u:0u));}
   std::uint64_t h=hashOf(w.b);for(int i:to)h=(h^std::uint64_t(i+1))*0x100000001B3ull;
   const bool nothing=told.props.empty()&&told.skins.empty()&&told.rags.empty()&&told.doors.empty();if(h==s.burntHash&&(nothing||m_clock-s.burntAt<BurntAgain))continue;
   s.burntHash=h;s.burntAt=m_clock;for(int i:to)send(m_slots[size_t(i)].peer,Events,w,true);}
   // What has been bent.
   for(int l=0;l<maps;++l){auto& s=W.levels[size_t(l)];if(!g.chunkResident(l))continue;const auto to=watchers(l);if(to.empty())continue;const auto told=g.dentsTold(l);if(told.empty()&&!s.dentHash)continue;
    wire::Writer w;w.u8(Dents).level(l).u8(unsigned(std::min<size_t>(told.size(),255)));
    for(size_t k=0;k<told.size()&&k<255;++k){const auto& t=told[k];w.u8(t.door?1:0).u32(t.id).u8(unsigned(t.dents.size()));for(const auto& d:t.dents)w.q16(d.at.x,1024).q16(d.at.y,1024).q16(d.at.z,1024).q8(d.in.x,127).q8(d.in.y,127).q8(d.in.z,127).u8(unsigned(std::clamp(d.depth*1000+.5f,0.f,255.f))).u8(unsigned(std::clamp(d.radius*256+.5f,0.f,255.f)));}
    std::uint64_t h=hashOf(w.b);for(int i:to)h=(h^std::uint64_t(i+1))*0x100000001B3ull;if(h==s.dentHash&&m_clock-s.dentAt<BurntAgain*5)continue;
    s.dentHash=h;s.dentAt=m_clock;for(int i:to)send(m_slots[size_t(i)].peer,Events,w,true);}
   // And what is spilt. (A burning puddle shrinks every tick on both machines: that much is not news.)
   for(int l=0;l<maps;++l){auto& s=W.levels[size_t(l)];if(!g.chunkResident(l))continue;const auto to=watchers(l);if(to.empty())continue;
    wire::Writer w,known;w.u8(Puddles).level(l);const size_t at=w.b.size();w.u8(0);unsigned n=0;
    for(const auto& p:g.m_puddles)if(p.level==l&&n<255){++n;w.u8(unsigned(p.kind)).q16(p.at.x,512).q16(p.at.y,512).f32(p.at.z).f32(p.volume);
     known.u8(unsigned(p.kind)).u8(p.alight>0?1:0).q16(p.at.x,16).q16(p.at.y,16);if(p.alight<=0)known.f32(p.volume);}
    w.b[at]=std::uint8_t(n);std::uint64_t h=hashOf(known.b);for(int i:to)h=(h^std::uint64_t(i+1))*0x100000001B3ull;
    if(!n&&!s.spiltHash)continue;if(h==s.spiltHash&&(!n||m_clock-s.spiltAt<BurntAgain))continue;
    s.spiltHash=h;s.spiltAt=m_clock;for(int i:to)send(m_slots[size_t(i)].peer,Events,w,true);}}
 // What is broken, and where the crates are.
 if((W.mapTimer-=dt)<=0){W.mapTimer=MapInterval;
  for(int l=0;l<maps;++l){auto& s=W.levels[size_t(l)];if(!g.chunkResident(l))continue;const auto to=watchers(l);if(to.empty())continue;const World& world=g.chunkWorld(l);
   const auto& broken=world.brokenBreakables();const auto& tiles=world.destroyedTiles();const auto& crates=world.pushCrates();const auto snapped=g.brokenJoints(l);const auto loose=g.looseCloth(l);if(broken.empty()&&tiles.empty()&&crates.empty()&&snapped.empty()&&loose.empty())continue;
   wire::Writer w;w.u8(MapState).level(l).u16(unsigned(broken.size()));for(auto b:broken)w.u16(b);
   w.u16(unsigned(tiles.size()));for(const auto& t:tiles)w.u8(unsigned(t.first)).u8(unsigned(t.second));
   w.u8(unsigned(std::min<size_t>(crates.size(),255)));for(size_t k=0;k<crates.size()&&k<255;++k)w.q16(crates[k].position.x,1024).q16(crates[k].position.y,1024);
   w.u16(unsigned(snapped.size()));for(int j:snapped)w.u16(unsigned(j));w.u16(unsigned(std::min<size_t>(loose.size(),4000)));for(size_t k=0;k<loose.size()&&k<4000;++k)w.u8(unsigned(loose[k].first)).u16(unsigned(loose[k].second));
   std::uint64_t h=hashOf(w.b);for(int i:to)h=(h^std::uint64_t(i+1))*0x100000001B3ull;
   if(h==s.mapHash&&m_clock-s.mapAt<MapAgain)continue;s.mapHash=h;s.mapAt=m_clock;for(int i:to)send(m_slots[size_t(i)].peer,Events,w,true);}}
 // What is in the air, and what walks about on three legs.
 if(m_mode==Mode::Coop&&(W.thrownTimer-=dt)<=0){W.thrownTimer=ThrownInterval;
  const auto all=g.tacticalGrenades(false),near=g.tacticalGrenades(true);const auto drones=g.engineerDrones();
  if(!all.empty()||W.grenadeLast>0){W.grenadeLast=all.empty()?W.grenadeLast-1:4;
   for(int i=0;i<MaxSlots;++i){if(i==m_selfSlot||!m_slots[size_t(i)].ready)continue;wire::Writer w;w.u8(Grenades);const size_t at=w.b.size();w.u8(0);unsigned n=0;
    for(const auto& p:all){if(!seesLevel(i,p.level))continue;bool danger=false;for(const auto& q:near)danger|=q.level==p.level&&q.position.x==p.position.x&&q.position.y==p.position.y&&q.position.z==p.position.z;
     w.level(p.level).u8(small(p.fuse,50)).u8(danger?1:0);at16(w,p.position);++n;}
    w.b[at]=std::uint8_t(n);send(m_slots[size_t(i)].peer,State,w,false);}}
  if(!drones.empty()||W.droneLast>0){W.droneLast=drones.empty()?W.droneLast-1:4;
   for(int i=0;i<MaxSlots;++i){if(i==m_selfSlot||!m_slots[size_t(i)].ready)continue;wire::Writer w;w.u8(Drones);const size_t at=w.b.size();w.u8(0);unsigned n=0;
    for(const auto& d:drones){if(!seesLevel(i,d.level))continue;w.u8(unsigned(d.slot)).u16(unsigned(d.owner+1)).level(d.level).u8(d.walking?1:0);at16(w,d.position);
     w.angle(d.yaw).u8(small(d.health,1)).unit8(d.flash).unit8(d.repair).unit8(d.phase-std::floor(d.phase));++n;}
    w.b[at]=std::uint8_t(n);send(m_slots[size_t(i)].peer,State,w,false);}}}
}

// What the host's world sounded like this frame, to each guest in earshot of it.
void Match::hostSounds(){
 Game& g=m_game;struct Said{int level;const SoundEvent* e;};std::vector<Said> said;
 for(const auto& e:g.m_sounds)said.push_back({g.m_level,&e});
 for(const auto& h:g.m_netHeard)said.push_back({h.level,&h.event});
 const Vec2 me=g.m_player.pos;
 std::erase_if(said,[&](const Said& s){const auto& e=*s.e;if(e.told||!e.spatial||!std::isfinite(e.position.x)||!std::isfinite(e.position.y)||e.gain<=.01f)return true;
  return footstepSound(e.sound)&&s.level==g.m_level&&far2(e.position,me)<.3f;});   // the host's own feet: every machine walks those itself
 if(!said.empty())for(int i=0;i<MaxSlots;++i){if(i==m_selfSlot)continue;const auto& slot=m_slots[size_t(i)];if(!slot.used||!slot.ready||!slot.haveState)continue;
  wire::Writer w;w.u8(Heard).u32(millis(m_clock));const size_t at=w.b.size();w.u8(0);unsigned n=0;bool sure=false;
  for(const auto& s:said){if(int(n)>=MostSounds)break;if(!seesLevel(i,s.level))continue;const auto& e=*s.e;const Vec2 o=origin(s.level),p=e.position+o;
   if(far2(p,{slot.latest.world.x,slot.latest.world.y})>e.radius+2)continue;
   const bool z=std::isfinite(e.z),speech=e.speech>=0;w.level(s.level).u8((z?1u:0u)|(speech?2u:0u)).u16(unsigned(e.sound)).q16(e.position.x,256).q16(e.position.y,256).q16(z?e.z:0.f,256).u8(small(e.gain,100)).u8(small(e.pitch,80)).u8(small(e.radius,4));
   if(speech)w.u16(unsigned(e.speech)).u16(unsigned(std::min<size_t>(e.speaker,65535))).u8(unsigned(std::clamp(e.speechPriority,0,255)));
   sure|=speech||gunshotSound(e.sound);++n;}
  if(!n)continue;w.b[at]=std::uint8_t(n);send(slot.peer,sure?Events:State,w,sure);m_world.soundBytes+=w.b.size();}
 g.m_netHeard.clear();
}

// The guests' hands, on the host's people.
void Match::hostHands(){
 Game& g=m_game;auto& W=m_world;
 for(auto it=W.chokes.begin();it!=W.chokes.end();){if(m_clock<it->at){++it;continue;}
  if(it->actor<g.m_friendlyActors.size()){auto& npc=g.m_friendlyActors[it->actor];if(g.npcIncapacitated(it->actor)&&!g.npcHeld(it->actor)&&npc.pose.clip!=4){npc.pose.clip=4;npc.pose.phase=0;g.saveRestrainedPose(it->actor);
    const Vec2 here=npc.pose.position+origin(npc.level)-origin(g.m_level);if(g.inPlayerFrame(npc.level))g.m_sounds.push_back({Sound::Land,here,.55f,.88f,true,10,npc.pose.z+.04f});}}
  it=W.chokes.erase(it);}
 for(auto it=W.holds.begin();it!=W.holds.end();){const auto& s=m_slots[size_t(it->slot)];
  if(it->actor>=g.m_friendlyActors.size()||!g.npcHeld(it->actor)){it=W.holds.erase(it);continue;}
  // Whoever had him is dead, gone, or has stopped saying so. Down he goes: a man held by nobody stands there for ever.
  if(!s.used||!s.alive||m_clock-it->heard>2.f){g.letGoNpc(it->actor,true,it->slot,{},0);it=W.holds.erase(it);continue;}
  ++it;}
 for(auto it=W.talkers.begin();it!=W.talkers.end();){if(m_clock<it->at){++it;continue;}
  if(it->actor<g.m_friendlyActors.size()&&g.m_talk.actor!=int(it->actor))g.setState(g.friendlyKey(it->actor,"talking"),0);it=W.talkers.erase(it);}
}
void Match::workHand(int slot,const NetHand& h){
 Game& g=m_game;auto& W=m_world;const auto& s=m_slots[size_t(slot)];if(!s.used||!s.alive||!s.haveState||m_mode!=Mode::Coop)return;
 const Vec2 at{s.latest.world.x,s.latest.world.y};using K=NetHand::Kind;
 if(h.kind==K::Mend){   // a medkit: on a teammate, or (where that rule is off) on themselves
  if(g.crewRule())g.crewMendBy(slot,h.actor,h.node,h.reply!=0);else if(h.actor==slot){auto& me=m_slots[size_t(slot)];give(slot,std::min(100.f,me.health+35));}
  return;}
 if(h.kind==K::Buy){const auto* map=h.level==s.latest.level&&g.chunkResident(h.level)?g.chunkWorld(h.level).mapData():nullptr;
  if(map&&h.actor>=0&&size_t(h.actor)<map->stations.size()&&far2(map->stations[size_t(h.actor)].position+origin(h.level),at)<=9)g.buy(slot,h.level,h.actor);
  return;}
 if(h.kind==K::Work){const auto* map=h.level==s.latest.level&&g.chunkResident(h.level)?g.chunkWorld(h.level).mapData():nullptr;
  if(map&&h.actor>=0&&size_t(h.actor)<map->signals.size()&&far2(map->signals[size_t(h.actor)].position+origin(h.level),at)<=9)g.workSignal(slot,h.level,h.actor);
  // Over a thousand it is a cart, over two a box (Game::machineryInteract).
  if(h.level==s.latest.level&&g.chunkResident(h.level)){const World& w=g.chunkWorld(h.level);const int cart=(h.actor-1000)/2,box=h.actor-2000;
   if(box>=0&&size_t(box)<w.storages().size()?far2(Vec2{w.storages()[size_t(box)].at.x,w.storages()[size_t(box)].at.y}+origin(h.level),at)<=12:box<0&&h.actor>=1000&&size_t(cart)<w.carts().size()&&far2(Vec2{w.carts()[size_t(cart)].at.x,w.carts()[size_t(cart)].at.y}+origin(h.level),at)<=12)g.workMachinery(slot,h.level,h.actor);}
  return;}
 if(h.kind==K::Shoulder){   // leaning on a door with something behind it
  if(h.level==s.latest.level&&g.chunkResident(h.level)&&h.actor>=0&&size_t(h.actor)<g.chunkWorld(h.level).doors().size()&&far2(g.chunkWorld(h.level).doors()[size_t(h.actor)].centre()+origin(h.level),at)<=6)g.shoulderDoor(h.level,h.actor,-1);
  return;}
 if(h.kind==K::Give){handOver(slot,h.actor,h.level,h.node,h.reply);return;}
 if(h.kind==K::Use){g.consume(slot,h.node,h.reply!=0);return;}
 if(h.kind==K::Owe){g.numbs(slot,float(std::clamp(h.reply,0,255)));return;}
 if(h.kind==K::Drag){
  if(h.reply){g.crewGrab(slot,-1);return;}
  if(h.actor<0||h.actor>=MaxSlots||h.actor==slot)return;const auto& him=m_slots[size_t(h.actor)];
  if(him.used&&!him.alive&&him.latest.level==s.latest.level&&far2({him.latest.world.x,him.latest.world.y},at)<=9)g.crewGrab(slot,h.actor);
  return;}
 if(h.kind==K::Reply){
  const DialogueNode* node=nullptr;Enemy* spoken=nullptr;
  if(h.creature){if(h.level<0||h.level>=g.chunkCount()||!g.chunkResident(h.level))return;const auto& list=g.chunkEnemies(h.level);if(h.actor<0||size_t(h.actor)>=list.size())return;const auto& e=list[size_t(h.actor)];
   if(!e.alive||far2(e.pos+origin(h.level),at)>6)return;spoken=&(h.level==g.m_level?g.m_enemies:g.m_chunks[size_t(h.level)].enemies)[size_t(h.actor)];const int home=e.originLevel>=0&&g.chunkResident(e.originLevel)?e.originLevel:h.level;if(const auto* map=g.chunkWorld(home).mapData())for(const auto& n:map->dialogue)if(n.id==h.node)node=&n;}
  else{if(h.actor<0||size_t(h.actor)>=g.m_friendlyActors.size())return;const auto& npc=g.m_friendlyActors[size_t(h.actor)];if(far2(npc.pose.position+origin(npc.level),at)>6)return;for(const auto& n:npc.definition->dialogue)if(n.id==h.node)node=&n;}
  if(!node||h.reply<0||size_t(h.reply)>=node->replies.size())return;const auto& reply=node->replies[size_t(h.reply)];
  if((reply.require&&g.state(reply.require)<reply.requireValue)||(reply.hide&&g.state(reply.hide)))return;   // (somebody said it first)
  for(auto [id,value]:reply.sets)g.setState(id,value);
  if(spoken)spoken->lead=std::uint8_t(slot);   // it follows whoever it was talking to
  if(!h.creature&&reply.stance>=0)g.setSquadStance(size_t(h.actor),SquadStance(reply.stance));
  return;}
 if(h.actor<0||size_t(h.actor)>=g.m_friendlyActors.size())return;const size_t actor=size_t(h.actor);auto& npc=g.m_friendlyActors[actor];const auto& track=npc.track();
 if(far2(npc.pose.position+origin(npc.level),at)>3.5f||std::fabs(npc.pose.z-s.latest.world.z)>1.5f)return;
 const auto held=std::find_if(W.holds.begin(),W.holds.end(),[&](const World_::Hold& o){return o.actor==actor&&o.slot==slot;});
 const Vec2 global=at;const float feet=s.latest.world.z;
 switch(h.kind){
 case K::Choke:case K::Hold:{
  if(track.ai.mode!=ActorAiMode::Guard||!humanActorVisual(track.visual)||npc.pose.clip==4||g.npcIncapacitated(actor)||g.state(track.deadState)||g.guardState(actor)==GuardState::Alert)return;
  g.seizeNpc(actor,h.kind==K::Hold,slot);
  if(h.kind==K::Hold)W.holds.push_back({actor,slot,m_clock});
  else{W.chokes.push_back({actor,m_clock+ChokeSeconds});if(g.inPlayerFrame(npc.level))g.m_sounds.push_back({Sound::PunchHit,npc.pose.position+origin(npc.level)-origin(g.m_level),.45f,.72f,true,14,npc.pose.z+track.scale*.85f});}
  break;}
 case K::LetGo:case K::KnockOut:if(held!=W.holds.end()){W.holds.erase(held);g.letGoNpc(actor,h.kind==K::KnockOut,slot,global,feet);}break;
 case K::Kill:   // (released a moment ago, by the same hands)
  if(g.npcIncapacitated(actor)&&!g.state(track.deadState)){if(held!=W.holds.end()){W.holds.erase(held);g.letGoNpc(actor,true,slot,global,feet);}g.damageFriendly(actor,float(track.health),global-origin(npc.level),{ShotKind::Player,npc.level,slot});}break;
 case K::Stow:{
  if(!g.npcIncapacitated(actor)||g.npcHeld(actor)||npc.pose.clip!=4||h.level!=npc.level||!g.chunkResident(npc.level)||g.state(g.friendlyKey(actor,"guard_stowed")))return;
  const auto& fixtures=g.chunkWorld(npc.level).fixtures();if(h.reply<0||size_t(h.reply)>=fixtures.size()||far2(fixtures[size_t(h.reply)].position+origin(npc.level),at)>3)return;
  if(npc.level==g.m_level)g.stowAt(actor,h.reply);else{const int level=npc.level;Game::ChunkFrame frame(g,level);g.stowAt(actor,h.reply);}
  break;}
 case K::Order:if(track.ai.mode==ActorAiMode::Escort||track.ai.mode==ActorAiMode::Civilian)g.setState(g.friendlyKey(actor,track.ai.mode==ActorAiMode::Escort?"hold":"follow"),h.reply?1:0);break;
 case K::Talk:{g.setState(g.friendlyKey(actor,"talking"),1);bool known=false;for(auto& t:W.talkers)if(t.actor==actor){t.at=m_clock+1.3f;known=true;}if(!known)W.talkers.push_back({actor,m_clock+1.3f});break;}
 default:break;}
}

// ===== A guest =====
bool Match::handsOn(std::size_t actor)const{return actor<m_world.grace.size()&&m_world.grace[actor]>m_clock;}
void Match::guestWorld(float dt){
 Game& g=m_game;auto& W=m_world;g.m_netSlot=std::max(0,m_selfSlot);const float now=renderTime();
 // What these hands did.
 using K=NetHand::Kind;
 if(g.m_talk.actor>=0&&g.talking()){if((W.talkTimer-=dt)<=0){W.talkTimer=.5f;NetHand h;h.kind=K::Talk;h.actor=g.m_talk.actor;g.m_netHands.push_back(h);}}else W.talkTimer=0;
 for(const auto& h:g.m_netHands){
  wire::Writer w;w.u8(Hand).u8(unsigned(h.kind)).u8(h.creature?1:0).level(h.level).u16(unsigned(std::max(0,h.actor))).u32(h.node).u16(unsigned(std::clamp(h.reply,0,65535)));send(m_hostId,Events,w,true);
  if(!h.creature&&h.kind<=K::Stow&&h.actor>=0){if(W.grace.size()<=size_t(h.actor))W.grace.resize(size_t(h.actor)+1,-1.f);W.grace[size_t(h.actor)]=m_clock+HandGrace;}}
 g.m_netHands.clear();
 for(const auto& s:g.m_netShoves){wire::Writer w;w.u8(CrateShove).level(s.level).u8(unsigned(s.crate)).i8(int(s.way.x)).i8(int(s.way.y));send(m_hostId,Events,w,true);}
 g.m_netShoves.clear();
 const int held=g.heldNpc(),dragged=g.m_draggedNpc,mine=held>=0?held:dragged;
 if(mine>=0&&size_t(mine)<g.m_friendlyActors.size()){if((W.handTimer-=dt)<=0){W.handTimer=HandPoseInterval;const auto& npc=g.m_friendlyActors[size_t(mine)];
   wire::Writer w;w.u8(HandPose).u16(unsigned(mine)).level(npc.level).u8(held>=0?0:1);at16(w,{npc.pose.position.x,npc.pose.position.y,npc.pose.z});w.angle(npc.pose.yaw);send(m_hostId,State,w,false);}}
 else W.handTimer=0;
 // What this machine has just made heard for itself; then the host's sounds, on the host's time.
 std::erase_if(W.recent,[&](const World_::Recent& r){return m_clock-r.t>SameSoundTime;});
 for(const auto& e:g.m_sounds)if(!e.told)W.recent.push_back({e.sound,(e.spatial?e.position:g.m_player.pos)+origin(g.m_level),m_clock,e.speech});
 if(W.recent.size()>256)W.recent.erase(W.recent.begin(),W.recent.end()-256);
 for(auto it=W.queue.begin();it!=W.queue.end();){if(it->t>now&&it->t<now+2){++it;continue;}
  auto e=it->event;const Vec2 world=e.position+origin(it->level);
  const bool twice=std::any_of(W.recent.begin(),W.recent.end(),[&](const World_::Recent& r){return r.sound==e.sound&&r.speech==e.speech&&far2(r.world,world)<SameSoundWay;});
  if(!twice&&g.inPlayerFrame(it->level)){e.position=world-origin(g.m_level);g.m_netSounds.push_back(e);++W.heard;}
  it=W.queue.erase(it);}
 // Crates slide to where the host has them; grenades and drones go where they were going.
 for(auto& [level,to]:W.crates){if(!g.chunkResident(level))continue;World& w=level==g.m_level?g.m_world:g.m_chunks[size_t(level)].world;
  for(size_t i=0;i<to.size()&&i<w.m_pushCrates.size();++i){auto& c=w.m_pushCrates[i];c.slide={};const Vec2 way=to[i]-c.position;const float far=length(way),step=4.2f*dt;c.position=far<=step||far>6?to[i]:c.position+way*(step/far);}}
 const float k=std::min(1.f,dt*16);
 for(size_t i=0;i<g.m_netGrenades.size()&&i<W.grenadesAt.size();++i){auto& p=g.m_netGrenades[i].pose.position;p=p+(W.grenadesAt[i]-p)*k;g.m_netGrenades[i].pose.fuse=std::max(0.f,g.m_netGrenades[i].pose.fuse-dt);}
 for(auto& d:g.m_netDrones){const auto at=W.dronesAt.find(d.slot);if(at==W.dronesAt.end())continue;d.position=d.position+(at->second.first-d.position)*k;d.yaw+=std::remainder(at->second.second-d.yaw,kTwoPi)*k;}
 if(m_clock-W.thrownHeard>1.f){g.m_netGrenades.clear();g.m_netDrones.clear();}
}

bool Match::handleWorldState(int slot,unsigned type,wire::Reader& r){
 Game& g=m_game;auto& W=m_world;
 if(m_host){
  if(type!=HandPose)return false;
  const size_t actor=r.u16();const int level=r.level();const bool drag=r.u8()!=0;const Point3 at=at16(r);const float yaw=r.angle();
  if(r.bad||slot<0||actor>=g.m_friendlyActors.size()||m_mode!=Mode::Coop)return true;auto& npc=g.m_friendlyActors[actor];const auto& s=m_slots[size_t(slot)];
  if(npc.level!=level||!s.alive||far2(Vec2{at.x,at.y}+origin(level),{s.latest.world.x,s.latest.world.y})>4)return true;
  if(drag){if(!g.npcIncapacitated(actor)||g.npcHeld(actor)||npc.pose.clip!=4||g.m_draggedNpc==int(actor))return true;npc.pose.phase=1;g.keepDown(actor);}
  else{bool his=false;for(auto& h:W.holds)if(h.actor==actor&&h.slot==slot){h.heard=m_clock;his=true;}if(!his)return true;npc.pose.clip=0;npc.pose.phase=0;}
  npc.pose.position={at.x,at.y};npc.pose.z=at.z;npc.pose.yaw=yaw;g.saveRestrainedPose(actor);
  return true;}
 return handleWorldEvent(slot,type,r);   // (the same word either way it was sent)
}

bool Match::handleWorldEvent(int slot,unsigned type,wire::Reader& r){
 Game& g=m_game;auto& W=m_world;
 if(m_host){
  if(type==Hand){NetHand h;const unsigned kind=r.u8();h.creature=r.u8()!=0;h.level=r.level();h.actor=int(r.u16());h.node=r.u32();h.reply=int(r.u16());
   if(!r.bad&&slot>=0&&kind<=unsigned(NetHand::Kind::Work)){h.kind=NetHand::Kind(kind);workHand(slot,h);}return true;}
  if(type==CrateShove){const int level=r.level();const size_t crate=r.u8();const Vec2 way{float(r.i8()),float(r.i8())};
   if(r.bad||slot<0||level>=g.chunkCount()||!g.chunkResident(level)||std::fabs(way.x)+std::fabs(way.y)!=1)return true;
   const auto& s=m_slots[size_t(slot)];const auto& crates=g.chunkWorld(level).pushCrates();if(!s.alive||crate>=crates.size()||far2(crates[crate].position+origin(level),{s.latest.world.x,s.latest.world.y})>crates[crate].size*.5f+1.6f)return true;
   if(level==g.m_level)g.shoveCrate(crate,way);else{Game::ChunkFrame frame(g,level);g.shoveCrate(crate,way);}
   return true;}
  return false;}
 switch(type){
 case Keep:hearKept(r);return true;
 case Given:{const int what=int(r.u8());const std::uint32_t id=r.u32();const int n=int(r.u16());const std::string who=r.str();if(!r.bad)g.receiveGift(what,id,n,who);return true;}
 case Fires:{
  const std::uint32_t ms=r.u32();const int level=r.level();const int n=int(r.u8());if(r.bad||level>=g.chunkCount())return true;
  auto& last=W.firesMs[level];if(last&&std::int32_t(ms-last)<0)return true;last=ms;std::vector<heat::Fire> list;
  for(int k=0;k<n;++k){heat::Fire f;f.at=at16(r);const unsigned kind=r.u8();f.seed=r.u16()|1u<<16;f.skirt=float(r.u8())/64;f.half=float(r.u8())/64;f.tall=float(r.u8())/64;f.strength=r.unit8();const float age=float(r.u8())/10,left=float(r.u8())/10;if(r.bad||kind>2)break;
   f.kind=heat::Kind(kind);f.level=level;if(f.kind==heat::Kind::Flame){f.since=age;f.drained=std::min(1.f,left/10);}else{f.since=g.m_elapsed-age;f.until=g.m_elapsed+left;}list.push_back(f);}
  g.hearFires(level,list);return true;}
 case Burnt:{
  const int level=r.level();if(r.bad||level>=g.chunkCount()||!g.chunkResident(level))return true;heat::Told told;
  for(int n=int(r.u16());n>0&&!r.bad;--n){heat::Told::Prop p;const unsigned on=r.u8();p.id=(std::uint32_t(on+1)<<16)|r.u16();p.over=float(r.u8())*8;p.burnt=r.unit8();const unsigned f=r.u8();p.alight=f&1;p.live=f&2;p.wet=f&4;if(!r.bad)told.props.push_back(p);}
  for(int n=int(r.u16());n>0&&!r.bad;--n){heat::Told::Skin p;p.kind=int(r.u8());p.index=int(r.u16());p.burnt=r.unit8();p.alight=r.u8()!=0;if(!r.bad&&p.kind<=2)told.skins.push_back(p);}
  for(int n=int(r.u8());n>0&&!r.bad;--n){heat::Told::Rag c;c.index=int(r.u16());const int beads=int(r.u16());for(int b=0;b<beads&&!r.bad;++b)c.burnt.push_back(r.unit8());if(!r.bad)told.rags.push_back(std::move(c));}
  for(int n=int(r.u8());n>0&&!r.bad;--n){heat::Told::Door d;d.index=int(r.u8());d.burnt=r.unit8();const unsigned f=r.u8();d.alight=f&1;d.gone=f&2;if(!r.bad)told.doors.push_back(d);}
  if(!r.bad)g.hearHeat(level,told);return true;}
 case Dents:{
  const int level=r.level();const int n=int(r.u8());if(r.bad||level>=g.chunkCount()||!g.chunkResident(level))return true;
  for(int k=0;k<n&&!r.bad;++k){DentsTold t;t.door=r.u8()!=0;t.id=r.u32();const int many=int(r.u8());for(int i=0;i<many&&!r.bad;++i){Dent d;d.at.x=r.q16(1024);d.at.y=r.q16(1024);d.at.z=r.q16(1024);d.in.x=r.q8(127);d.in.y=r.q8(127);d.in.z=r.q8(127);d.depth=float(r.u8())/1000;d.radius=float(r.u8())/256;t.dents.push_back(d);}
   if(!r.bad&&t.dents.size()<=dents::Most*2&&(!t.door||t.id<4096))g.hearDents(level,t);}
  return true;}
 case Puddles:{
  const int level=r.level();const int n=int(r.u8());if(r.bad||level>=g.chunkCount()||!g.chunkResident(level))return true;std::vector<Game::Puddle> told;
  for(int k=0;k<n&&!r.bad;++k){Game::Puddle p;const unsigned kind=r.u8();p.at.x=r.q16(512);p.at.y=r.q16(512);p.at.z=r.f32();p.volume=r.f32();
   if(!r.bad&&kind<3&&std::isfinite(p.at.z)&&p.volume>0&&p.volume<1){p.kind=liquid::Kind(kind);told.push_back(p);}}
  if(!r.bad)g.hearPuddles(level,told);return true;}
 case Heard:{
  const float t=float(r.u32())/1000.f;const int n=int(r.u8());
  for(int k=0;k<n;++k){const int level=r.level();const unsigned f=r.u8();const int sound=int(r.u16());SoundEvent e{Sound(sound)};e.position.x=r.q16(256);e.position.y=r.q16(256);const float z=r.q16(256);e.gain=float(r.u8())/100;e.pitch=float(r.u8())/80;e.radius=float(r.u8())/4;
   if(f&1)e.z=z;if(f&2){e.speech=int(r.u16());e.speaker=r.u16();e.speechPriority=int(r.u8());}
   if(r.bad)break;if(sound>=int(Sound::Count)||level>=g.chunkCount())continue;e.spatial=true;e.aiRadius=-1;e.told=true;if(W.queue.size()<200)W.queue.push_back({t,level,e});}
  return true;}
 case Blast:{
  const int level=r.level();const bool barrel=r.u8()!=0;const int x=int(r.u8()),y=int(r.u8());const Point3 at=at16(r);
  if(!r.bad&&level<g.chunkCount()&&g.chunkResident(level)&&g.inPlayerFrame(level))g.showBlast(level,barrel,x,y,at);return true;}
 case Arc:{
  const int level=r.level();const unsigned how=r.u8();const bool burst=(how&1)!=0;const float seconds=float(r.u8())/50,strength=r.unit8();const Point3 a=at16(r),b=at16(r);if(r.bad||level>=g.chunkCount()||!g.inPlayerFrame(level))return true;
  g.strikeArc(level,a,b,seconds,strength,(how&2)!=0);if(burst)g.sparkBurst(level,a,b-a+Point3{0,0,.3f},.9f,10);return true;}
 case Stir:{
  const int level=r.level();const unsigned kind=r.u8();const Point3 a=at16(r);Point3 b;b.x=r.q16(256);b.y=r.q16(256);b.z=r.q16(256);const float reach=float(r.u8())/16,strength=float(r.u8())/64;
  if(r.bad||kind>2||level>=g.chunkCount()||!g.inPlayerFrame(level))return true;
  if(kind==2){const int what=int(reach);if(what<=int(WaterSplashKind::Body)){auto& list=g.m_waterSplashes;const bool mine=std::any_of(list.begin(),list.end(),[&](const WaterSplash& s){const Point3 d=s.point-a;return s.level==level&&g.m_elapsed-s.time<.6f&&d.x*d.x+d.y*d.y<.6f;});
    // (Its sound comes with the others. One we made ourselves we have seen.)
    if(!mine){list.push_back({a,b,g.m_elapsed,level,strength,WaterSplashKind(what),true});if(list.size()>64)list.erase(list.begin());}}}
  else if(level==g.m_level){if(kind==0)g.shootCloth(a,b);else g.jarCloth(a,reach,strength);}
  return true;}
 case Upset:{
  const size_t actor=r.u16();const bool fall=r.u8()!=0;const Point3 at=at16(r);Vec2 push;push.x=r.q16(1024);push.y=r.q16(1024);const float hurt=r.unit8();if(r.bad||actor>=g.m_friendlyActors.size())return true;
  if(fall){if(g.m_friendlyActors[actor].pose.clip!=4||!g.npcIncapacitated(actor))balance::floor(g,actor,push);}else g.upset(actor,at,push,hurt);return true;}
 case MapState:{
  const int level=r.level();if(r.bad||level>=g.chunkCount()||!g.chunkResident(level))return true;World& w=level==g.m_level?g.m_world:g.m_chunks[size_t(level)].world;
  for(int n=int(r.u16());n>0&&!r.bad;--n){const int i=int(r.u16());if(!r.bad&&size_t(i)<w.breakables().size()&&w.breakableIntact(i)){const auto b=w.breakables()[size_t(i)];w.removeBreakable(i);g.rouseBodies(level,{b.x1,b.y1,b.bottom},{b.x2,b.y2,b.top});}}
  for(int n=int(r.u16());n>0&&!r.bad;--n){const int x=int(r.u8()),y=int(r.u8());if(!r.bad&&w.destroyTile(x,y)){const float z=w.floorHeight(x+.5f,y+.5f);g.rouseBodies(level,{float(x),float(y),z},{x+1.f,y+1.f,z+1.2f});}}
  std::vector<Vec2> at;for(int n=int(r.u8());n>0&&!r.bad;--n){Vec2 p;p.x=r.q16(1024);p.y=r.q16(1024);if(!r.bad)at.push_back(p);}
  if(!r.bad)W.crates[level]=std::move(at);
  // Ropes: the host's props are already falling, and the bang is on its way with the other sounds.
  for(int n=int(r.u16());n>0&&!r.bad;--n){const int j=int(r.u16());if(!r.bad)g.snapPropJoint(level,j,{},true);}
  for(int n=int(r.u16());n>0&&!r.bad;--n){const int c=int(r.u8()),b=int(r.u16());if(!r.bad&&level==g.m_level)g.loosenCloth(c,b);}
  return true;}
 case Grenades:{
  const int n=int(r.u8());auto& list=g.m_netGrenades;std::vector<Point3> to;std::vector<Game::NetGrenade> next;
  for(int k=0;k<n;++k){Game::NetGrenade q;q.pose.level=r.level();q.pose.fuse=float(r.u8())/50;q.danger=r.u8()!=0;q.pose.position=at16(r);if(r.bad||q.pose.level>=g.chunkCount())return true;to.push_back(q.pose.position);
   if(size_t(k)<list.size()&&list[size_t(k)].pose.level==q.pose.level){const Point3 d=list[size_t(k)].pose.position-q.pose.position;if(d.x*d.x+d.y*d.y+d.z*d.z<6)q.pose.position=list[size_t(k)].pose.position;}next.push_back(q);}
  list=std::move(next);W.grenadesAt=std::move(to);W.thrownHeard=m_clock;return true;}
 case Drones:{
  const int n=int(r.u8());auto& list=g.m_netDrones;std::vector<EngineerDronePose> next;W.dronesAt.clear();
  for(int k=0;k<n;++k){EngineerDronePose d;d.slot=int(r.u8());d.owner=int(r.u16())-1;d.level=r.level();d.walking=r.u8()!=0;d.position=at16(r);d.yaw=r.angle();d.health=float(r.u8());d.flash=r.unit8();d.repair=r.unit8();d.phase=r.unit8();
   if(r.bad||d.level>=g.chunkCount())return true;W.dronesAt[d.slot]={d.position,d.yaw};
   for(const auto& o:list)if(o.slot==d.slot&&o.level==d.level&&far2({o.position.x,o.position.y},{d.position.x,d.position.y})<2){d.position=o.position;d.yaw=o.yaw;}next.push_back(d);}
  list=std::move(next);W.thrownHeard=m_clock;return true;}
 default:return false;}
}
}
