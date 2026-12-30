#include "../game/GetUp.h"
#include "Match.h"
#include "EosSession.h"
#include "MatchProtocol.h"
#include "Wire.h"
#include "../game/Game.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
// Co-op's one world (docs/Systems/multiplayer.md "One path"). The game's minds read Game::players(); on a co-op
// host that list holds every guest's body as well as its own player, kept here each frame from what the guests
// report (their feet, stance, torch, locker, health as the host knows it), with their footsteps made into sounds
// the minds hear and their light measured as the local player's is. What the minds then do reaches the guests:
//  - a blow a creature or a guard lands on a guest (Game::m_netHurts) is taken off that guest here (damage);
//  - script effects (Game::m_scriptFx): a sound, a shake, a caption, a release, the ending, an item for one guest;
//  - the state store (StateSync): named states, objectives, entity properties; doors already come as Doors;
//  - the people (Actors): guards and civilians think on the host only and are posed on guests from this.
// A guest's hand on a terminal (a switch, a lever, a lift call) comes to the host as Use and is worked here.
namespace retro::net {
using namespace protocol;
namespace {
constexpr float SyncInterval=.2f,FullSyncInterval=10.f,ActorInterval=.1f,ClockResend=1.f;
constexpr int ClockSlack=500;   // ms a guest's own running clock may differ from the host's before it is set
// States that are each player's own, never the world's: their torch switch and the locker they hide in.
constexpr StateId Personal[]={stateId("flashlight_on"),stateId("player_locker")};
// The minds' own working states (actorAiState, the top bit) stay on the host: the people come as Actors.
bool shared(std::uint32_t id){if(id&0x80000000u)return false;for(auto p:Personal)if(p==id)return false;return true;}
// What a guest draws a person by besides the pose (Combat.cpp npcWeaponPose, the cards): sent when not zero.
constexpr const char* ActorFields[]={"crouched","restraint","walking","weapon_raise","weapon_target","weapon_x","weapon_y","weapon_z",
 "weapon_flash","weapon_recoil","weapon_reload","weapon_reloading","weapon_action","weapon_action_ms","weapon_bash","weapon_bash_pose",
 "grenade_windup","guard_mode","guard_recognition","guard_confirmed","guard_seen","guard_hold_ms","guard_haul","guard_target_kind",
 "headless","restraint_by","guard_stowed","guard_stowed_level","guard_stow_ms","hold","follow","support_ms","engineer_pad_ms","engineer_pad_stage","drone_busy","drone_windup","drone_repair_target","guard_danger_ms","flame_ms","flame_lit","tank_fuse","shield_up","shove_ms","shield_open"};
constexpr int ActorFieldCount=int(sizeof(ActorFields)/sizeof(ActorFields[0])),RestraintField=1;
void varint(wire::Writer& w,int v){std::uint32_t z=(std::uint32_t(v)<<1)^std::uint32_t(v>>31);while(z>=0x80){w.u8((z&0x7Fu)|0x80u);z>>=7;}w.u8(z);}
int readVarint(wire::Reader& r){std::uint32_t z=0;for(int shift=0;shift<35;shift+=7){const unsigned b=r.u8();z|=std::uint32_t(b&0x7Fu)<<shift;if(!(b&0x80u))break;}return int(z>>1)^-int(z&1u);}
void writeAction(wire::Writer& w,const ScriptAction& a){w.u8(unsigned(a.type)).u32(a.id).u32(std::uint32_t(a.value)).u16(unsigned(a.sound)).f32(a.amount).str(a.text).str(a.voice);}
ScriptAction readAction(wire::Reader& r){ScriptAction a;a.type=ScriptAction::Type(r.u8());a.id=r.u32();a.value=int(r.u32());a.sound=Sound(r.u16());a.amount=r.f32();a.text=r.str();a.voice=r.str();return a;}
// The states that tick every frame: sequence clocks, people's idle and step counters, the lift, the storm.
void findClocks(const Game& g,std::vector<std::uint32_t>& out){
 for(int level=0;level<g.chunkCount();++level){const World& w=g.chunkWorld(level);
  for(const auto& s:w.timedSequences())out.push_back(s.timerState);
  for(const auto& e:w.elevators())out.push_back(e.position);
  for(const auto& m:w.movers())out.push_back(m.place);
  for(const auto& c:w.carts()){out.push_back(c.place);out.push_back(c.pace);}
  for(size_t i=0;i<w.actorTracks().size();++i)for(const char* f:{"idle_ms","step_mm","step_take","flinch_ms"})out.push_back(actorTrackState(w.actorTracks()[i].timerState,i,f));}
 out.push_back(g.chunkWorld(g.level()).cargoLift().positionState);out.push_back(stateId("storm_clock"));out.push_back(0);
 std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end()),out.end());
}
std::uint32_t millis(float seconds){return std::uint32_t(std::max(0.f,seconds)*1000.f);}
using Values=std::vector<std::pair<std::uint32_t,int>>;
// What changed from sent to now (both sorted by id): new and changed values, and 0 for what is gone.
template<class Keep> void diff(const Values& now,const Values& sent,Values& out,Keep keep){
 size_t a=0,b=0;
 while(a<now.size()||b<sent.size()){
  if(b>=sent.size()||(a<now.size()&&now[a].first<sent[b].first)){if(keep(now[a].first,0,now[a].second))out.push_back(now[a]);++a;}
  else if(a>=now.size()||sent[b].first<now[a].first){if(keep(sent[b].first,sent[b].second,0))out.push_back({sent[b].first,0});++b;}
  else{if(now[a].second!=sent[b].second&&keep(now[a].first,sent[b].second,now[a].second))out.push_back(now[a]);++a;++b;}
 }
}
}

bool Match::clockState(std::uint32_t id)const{return std::binary_search(m_clocks.begin(),m_clocks.end(),id);}

void Match::clearCoop(){
 m_skinbotTargets.clear();
 Game& g=m_game;g.m_remoteBodies.clear();g.m_guestAir.clear();g.m_netHurts.clear();g.m_netPushes.clear();g.m_netUses.clear();
 m_sentStates.clear();m_sentObjectives.clear();m_sentProps.clear();m_clockSent.clear();m_clocks.clear();m_actorTargets.clear();
 m_syncTimer=0;m_fullSyncTimer=FullSyncInterval;m_actorTimer=0;m_lastActorsMs=0;
}

// ----- The host -----
void Match::coopHostFrame(float dt){
 Game& g=m_game;
 if(m_clocks.empty())findClocks(g,m_clocks);
 // Carry poses are solved in the host's active chunk, including a foreign chunk.
 // Publish those poses through the same history as regular player movement.
 const Vec2 activeOrigin=origin(g.m_level);
 for(auto& remote:g.m_remoteBodies){
  if(!remote.skinbotMoved)continue;
  remote.skinbotMoved=false;
  if(remote.id<0||remote.id>=MaxSlots)continue;
  auto& slot=m_slots[size_t(remote.id)];
  auto& state=slot.latest;
  if(!slot.alive||remote.life!=slot.life||remote.level!=state.level)continue;
  const auto& body=remote.body;
  state.world={body.pos.x+activeOrigin.x,body.pos.y+activeOrigin.y,body.z};
  state.grounded=body.grounded;
  state.velocity={};
  slot.skinbotCarryUntil=m_clock+.18f;
  if(!slot.history.empty()&&slot.history.back().t==m_clock)slot.history.back().s=state;
  else slot.history.push_back({m_clock,state});
 }
 syncBodies(dt);
 // Blows the minds landed on guests this frame: the host takes them off and tells everyone (Hit, Death).
 for(const auto& h:g.m_netHurts)damage(h.id,-1,h.amount,0);
 g.m_netHurts.clear();
 for(const auto& p:g.m_netPushes)if(p.id>=0&&p.id<MaxSlots&&m_slots[size_t(p.id)].used&&!m_slots[size_t(p.id)].bot){wire::Writer w;w.u8(Pushed).q16(p.velocity.x,512).q16(p.velocity.y,512);send(m_slots[size_t(p.id)].peer,Events,w,true);}
 g.m_netPushes.clear();
 sendScriptFx();
 if((m_syncTimer-=dt)<=0){m_syncTimer=SyncInterval;const bool full=(m_fullSyncTimer-=SyncInterval)<=0;if(full)m_fullSyncTimer=FullSyncInterval;sendStateSync(full,nullptr);}
 if((m_actorTimer-=dt)<=0){m_actorTimer=ActorInterval;sendActors();}
}

// The guests' bodies as the minds see them: where each stands (the host's frame), stance, torch, locker, health.
void Match::syncBodies(float dt){
 Game& g=m_game;auto& bodies=g.m_remoteBodies;
 std::vector<Game::RemoteBody> next;
 for(int i=0;i<MaxSlots;++i){const auto& s=m_slots[size_t(i)];if(i==m_selfSlot||!s.used||!s.ready||!s.spawned||!s.haveState)continue;
  Game::RemoteBody rb;for(const auto& old:bodies)if(old.id==i)rb=old;
  // Over a seam on their own feet (not a respawn, not a teleport): what hunts them follows.
  if(rb.id==i&&rb.level!=s.latest.level&&rb.life==s.life&&s.alive){const Vec2 now{s.latest.world.x,s.latest.world.y};
   if(length(rb.body.pos+origin(g.m_level)-now)<2.f)g.chaseThrough(i,rb.level,s.latest.level,now,s.latest.world.z);}
  const auto& st=s.latest;const Vec2 o=origin(g.m_level);auto& b=rb.body;
  rb.id=i;rb.level=st.level;rb.life=s.life;b.pos={st.world.x-o.x,st.world.y-o.y};b.z=st.world.z;b.angle=st.angle;b.pitch=st.pitch*140.f;
  b.prone=st.prone;b.crouched=st.crouched||st.prone;b.grounded=st.grounded;b.eye=b.stanceEye();b.health=s.alive?std::max(s.health,.01f):0.f;
  rb.velocity=st.velocity;rb.hidden=st.hidden;rb.torch=st.torch;rb.pushing=st.pushing;
  if((rb.litTimer-=dt)<=0){rb.litTimer=.1f;rb.lit=rb.hidden?0.f:g.lightAt(b.pos,b.z+b.hullHeight()*.6f,rb.torch);}
  next.push_back(rb);
 }
 bodies=std::move(next);
}

// Count the rendered body's travel so room-scale movement produces steps and pushing against a wall stays quiet.
void Match::remoteFootstep(Slot& slot,const NetPlayerState& state,float dt,bool heardByAi){
 auto& f=slot.feet;
 const World* world=worldOf(state.level);
 if(!state.alive||state.hidden||!world){f={};return;}
 const float rose=f.have?state.world.z-f.last.z:0;float walked=std::hypot(state.world.x-f.last.x,state.world.y-f.last.y);
 if(!f.have||f.life!=state.life||walked>2.f||std::fabs(state.world.z-f.last.z)>3.f){
  f={true,state.grounded,state.world,0.f,0.f,0,state.life};
  return;
 }
 f.last=state.world;
 const Vec2 feet{state.world.x,state.world.y},here=feet-origin(m_game.m_level);
 auto emit=[&](Sound sound,float gain,float pitch,float radius,float heard){
  SoundEvent e{sound,here,gain,pitch,true,radius,state.world.z+.04f};
  e.aiRadius=heardByAi?heard:-1.f;e.told=true;
  m_game.m_netSounds.push_back(e);
 };
 if(!state.grounded){
  f.air+=dt;
  f.grounded=false;
  return;
 }
 if(!f.grounded){
  if(f.air>.2f)emit(Sound::Land,std::clamp(.2f+f.air*.5f,.2f,.7f),.94f,17.f,0.f);
  f.grounded=true;
  f.air=0;
  f.stride=0;
  return;
 }

 const bool low=state.crouched||state.prone;
 const bool sprint=!low&&length(state.velocity)>4.2f;
 const float stride=state.prone?.6f:low?.85f:sprint?1.45f:1.22f;
 // Straight up is a ladder, and a ladder rings.
 const bool rungs=std::fabs(rose)>walked*1.5f;if(rungs)walked=std::fabs(rose)*2.f;
 f.stride+=walked;
 if(f.stride<=stride)return;
 f.stride=0;
 const unsigned take=(f.take++*3)%4;
 const Sound base=rungs?Sound::Metal1:Game::stepSoundAt(*world,feet-origin(state.level));
 const float gain=state.prone?.07f:low?.1f:sprint?.65f:.48f;
 const float radius=state.prone?6.f:low?8.f:sprint?22.f:17.f;
 emit(Sound(int(base)+int(take)),gain,.95f+float(take)*.035f,radius,Game::stepHeard(base,low,sprint));
}

void Match::sendScriptFx(){
 Game& g=m_game;
 for(const auto& fx:g.m_scriptFx){wire::Writer w;w.u8(ScriptFx);writeAction(w,fx.action);
  if(fx.target<0)broadcast(Events,w,true);
  else if(fx.target!=m_selfSlot&&fx.target<MaxSlots&&m_slots[size_t(fx.target)].used)send(m_slots[size_t(fx.target)].peer,Events,w,true);
  m_coopBytes+=w.b.size();}
 g.m_scriptFx.clear();
}

// The world's state store: what changed since the last (every 0.2 s), the whole of it every 10 s and to a guest
// who joins. A running clock is sent when it starts or stops and once a second between (guests run it too).
void Match::sendStateSync(bool full,const PeerId* to){
 Game& g=m_game;const float now=m_clock;
 Values states,objectives,props;
 for(const auto& s:g.m_states)if(shared(s.id))states.push_back({s.id,s.value});
 std::sort(states.begin(),states.end());
 for(const auto& o:g.m_objectives)objectives.push_back({o.id,o.value});
 // Most recently announced active goal wins. Even reactivating an active goal can change its order.
 const bool sendGoals=full||objectives!=m_sentObjectives;
 for(const auto& [id,ref]:g.m_entityProperties){(void)ref;props.push_back({id,g.entityPropertyInt(id)});}
 std::sort(props.begin(),props.end());
 Values outStates,outProps;
 if(full){outStates=states;outProps=props;}
 else{
  diff(states,m_sentStates,outStates,[&](std::uint32_t id,int was,int is){
   if(!clockState(id))return true;
   auto it=std::find_if(m_clockSent.begin(),m_clockSent.end(),[&](const auto& c){return c.first==id;});
   const bool due=(was==0)!=(is==0)||it==m_clockSent.end()||now-it->second>=ClockResend;
   if(due){if(it==m_clockSent.end())m_clockSent.push_back({id,now});else it->second=now;}
   return due;});
  diff(props,m_sentProps,outProps,[](std::uint32_t,int,int){return true;});
  if(outStates.empty()&&!sendGoals&&outProps.empty())return;
 }
 // Events is reliable and ordered. Only the first packet may clear stale
 // states or replace the objective list (at most 1024 saved goals). Follow
 // with ordinary deltas so existing guests can read large snapshots too.
 size_t si=0,pi=0;
 bool first=true;
 do{
  const bool goals=first&&sendGoals;
  const size_t overhead=6+(goals?4+5*objectives.size():0);
  if(overhead>EosReliableMax)return;
  const size_t capacity=(EosReliableMax-overhead)/8;
  const size_t ns=std::min(capacity,outStates.size()-si);
  const size_t np=std::min(capacity-ns,outProps.size()-pi);
  wire::Writer w;w.u8(StateSync).u8((first&&full?1:0)|(goals?2:0));
  auto writePairs=[&](const Values& values,size_t& at,size_t count){
   w.u16(unsigned(count));
   for(size_t i=0;i<count;++i){const auto& [id,v]=values[at++];w.u32(id).u32(std::uint32_t(v));}
  };
  writePairs(outStates,si,ns);
  if(goals){
   w.u32(std::uint32_t(objectives.size()));
   for(const auto& [id,status]:objectives)w.u32(id).u8(unsigned(status));
  }
  writePairs(outProps,pi,np);
  if(to)send(*to,Events,w,true);else broadcast(Events,w,true);
  m_coopBytes+=w.b.size();
  first=false;
 }while(si<outStates.size()||pi<outProps.size());
 if(to)return;
 // What the guests now have: everything sent; a clock held back keeps the value they last had.
 if(sendGoals)m_sentObjectives=std::move(objectives);
 if(full){m_sentStates=states;m_sentProps=props;return;}
 // A live zero (entity properties keep keys at 0) stays in sent; a missing key is gone.
 auto has=[](const Values& now,std::uint32_t id){
  auto it=std::lower_bound(now.begin(),now.end(),id,[](const auto& e,std::uint32_t k){return e.first<k;});
  return it!=now.end()&&it->first==id;
 };
 auto merge=[&](Values& sent,const Values& out,const Values& now){
  for(const auto& [id,v]:out){
   auto it=std::lower_bound(sent.begin(),sent.end(),std::make_pair(id,INT32_MIN));
   if(v!=0||has(now,id)){if(it!=sent.end()&&it->first==id)it->second=v;else sent.insert(it,{id,v});}
   else if(it!=sent.end()&&it->first==id)sent.erase(it);
  }
 };
 merge(m_sentStates,outStates,states);merge(m_sentProps,outProps,props);
}

// The people who think (guards, civilians, escorts), as they stand on the host, fifty or so to a packet.
void Match::sendActors(){
 Game& g=m_game;const auto& list=g.m_friendlyActors;std::vector<size_t> who;
 for(size_t i=0;i<list.size()&&i<65535;++i){const auto& npc=list[i];if(npc.summon||!g.autonomousActor(npc.track())||!g.chunkResident(npc.level))continue;who.push_back(i);}
 if(who.empty())return;
 size_t at=0;
 while(at<who.size()){
  wire::Writer w;w.u8(Actors).u32(millis(m_clock));const size_t countAt=w.b.size();w.u8(0);unsigned n=0;
  while(at<who.size()&&w.b.size()<1000&&n<255){const size_t i=who[at++];const auto& npc=list[i];const auto& p=npc.pose;
   w.u16(unsigned(i)).level(npc.homeLevel).level(npc.level).q16(p.position.x,256).q16(p.position.y,256).q16(p.z,256)
    .u8(unsigned(std::lround((p.yaw/kTwoPi-std::floor(p.yaw/kTwoPi))*256))&255u).u8(unsigned(std::clamp(p.clip,0,255))).unit8(p.phase-std::floor(p.phase));
   const size_t fieldsAt=w.b.size();w.u8(0);unsigned k=0;
   for(int f=0;f<ActorFieldCount;++f){const int v=g.state(g.friendlyKey(i,ActorFields[f]));if(!v)continue;w.u8(unsigned(f));varint(w,v);++k;}
   w.b[fieldsAt]=std::uint8_t(k);++n;}
  w.b[countAt]=std::uint8_t(n);broadcast(State,w,false);m_coopBytes+=w.b.size();
 }
}

// ----- The guest -----
void Match::coopGuestFrame(float dt){
 Game& g=m_game;
 if(m_clocks.empty())findClocks(g,m_clocks);
 // The guest's hands on terminals: the host works them.
 for(const auto& u:g.m_netUses){wire::Writer w;w.u8(Use).level(u.level).u16(unsigned(u.terminal));send(m_hostId,Events,w,true);}
 g.m_netUses.clear();
 smoothActors(dt);
}
void Match::smoothActors(float dt){
 Game& g=m_game;const float k=std::min(1.f,dt*12.f);
 for(size_t i=0;i<m_actorTargets.size()&&i<g.m_friendlyActors.size();++i){const auto& t=m_actorTargets[i];if(!t.set)continue;auto& p=g.m_friendlyActors[i].pose;
  // Ten words a second is not enough for an arm coming round. It goes on by itself until the next one.
  for(const char* f:{"shove_ms","flame_ms"}){const auto key=g.friendlyKey(i,f);if(const int v=g.state(key);v>0)g.setState(key,v+std::max(1,int(std::lround(dt*1000))));}
  p.position=p.position+(t.pos-p.position)*k;p.z+=(t.z-p.z)*k;p.yaw+=std::remainder(t.yaw-p.yaw,kTwoPi)*k;}
}

bool Match::handleCoopEvent(int slot,unsigned type,wire::Reader& r){
 Game& g=m_game;
 if(m_host){
  if(type!=Use||m_mode!=Mode::Coop)return false;
  const int level=r.level();const int terminal=int(r.u16());
  if(!r.bad&&level==g.m_level)g.operateTerminal(terminal,slot);   // worked for them, as their own hand would
  else if(!r.bad&&level>=0&&level<g.chunkCount()&&g.chunkResident(level)){Game::ChunkFrame frame(g,level);g.operateTerminal(terminal,slot);}   // on another map: in its frame
  return true;
 }
 if(type==ScriptFx){
  const ScriptAction a=readAction(r);if(r.bad||int(a.type)>int(ScriptAction::Type::ShowMessage))return true;
  if(a.type==ScriptAction::Type::ShowMessage){if(a.value==ScriptAction::Info)g.showInfo(a.text,a.amount);else g.showMessage(a.text,a.amount,a.voice);}
  else if(a.type!=ScriptAction::Type::SpawnEnemy&&a.type!=ScriptAction::Type::Checkpoint&&a.type!=ScriptAction::Type::EnterMainCampaign)g.executeScriptAction(a);
  return true;
 }
 if(type==StateSync){
  const unsigned flags=r.u8();const bool full=(flags&1)!=0;
  std::vector<StateId> named;
  const unsigned n=r.u16();
  for(unsigned i=0;i<n&&!r.bad;++i){const std::uint32_t id=r.u32();const int v=int(r.u32());if(r.bad||!shared(id))continue;named.push_back(id);
   // A clock the guest runs itself is set only when it starts, stops or has drifted.
   if(clockState(id)){const int mine=g.state(id);if(mine!=0&&v!=0&&std::abs(std::int64_t(mine)-std::int64_t(v))<=ClockSlack)continue;}
   g.setState(id,v);}
  if(full&&!r.bad){std::sort(named.begin(),named.end());std::vector<StateId> gone;
   for(const auto& s:g.m_states)if(shared(s.id)&&!std::binary_search(named.begin(),named.end(),s.id))gone.push_back(s.id);
   for(auto id:gone)g.setState(id,0);
   // The first of these is somebody walking in: rooms are as full as they say, not filling up from the moment he looked.
   if(!m_statesTold){m_statesTold=true;g.m_dryFill.clear();}}
  if(flags&2){
   const auto count=r.u32();
   if(r.bad||r.left()<2||count>(r.left()-2)/5)return true;
   decltype(g.m_objectives) goals;goals.reserve(count);
   for(std::uint32_t i=0;i<count;++i){
    const auto id=r.u32();const int status=int(r.u8());
    if(!id||status<int(ObjectiveStatus::Active)||status>int(ObjectiveStatus::Failed))return true;
    goals.push_back({id,status});
   }
   g.m_objectives=std::move(goals);
  }
  const unsigned props=r.u16();
  for(unsigned i=0;i<props&&!r.bad;++i){const std::uint32_t id=r.u32();const int v=int(r.u32());if(!r.bad)g.setEntityPropertyInt(id,v);}
  return true;
 }
 return false;
}

bool Match::handleCoopState(unsigned type,wire::Reader& r){
 Game& g=m_game;
 if(type!=Actors||m_mode!=Mode::Coop)return false;
 const std::uint32_t ms=r.u32();const int count=int(r.u8());if(r.bad)return true;
 if(m_lastActorsMs&&std::int32_t(ms-m_lastActorsMs)<0)return true;m_lastActorsMs=ms;
 const int held=g.heldNpc(),choked=g.m_takedownActor,dragged=g.m_draggedNpc;
 for(int k=0;k<count;++k){
  const size_t i=r.u16();const int home=r.level(),level=r.level();Vec2 pos;pos.x=r.q16(256);pos.y=r.q16(256);const float z=r.q16(256);
  const float yaw=float(r.u8())/256.f*kTwoPi;const int clip=int(r.u8());const float phase=r.unit8();
  const int fields=int(r.u8());int values[ActorFieldCount]={};
  for(int f=0;f<fields&&!r.bad;++f){const int field=int(r.u8());const int v=readVarint(r);if(field<ActorFieldCount)values[field]=v;}
  if(r.bad)break;
  if(i>=g.m_friendlyActors.size()||level>=g.chunkCount())continue;auto& npc=g.m_friendlyActors[i];if(npc.homeLevel!=home||npc.summon)continue;
  if(m_actorTargets.size()<=i)m_actorTargets.resize(i+1);auto& t=m_actorTargets[i];
  // In this player's own hands he is where they have him; and for a moment after, the host has yet to hear of it.
  if(handsOn(i)||choked==int(i)){t.set=false;continue;}
  const bool mine=(held==int(i)||dragged==int(i))&&values[RestraintField]!=0;
  if(mine){t.set=false;npc.level=level;for(int f=0;f<ActorFieldCount;++f)g.setState(g.friendlyKey(i,ActorFields[f]),values[f]);continue;}
  // A first sight, a change of map or a jump: put him there; otherwise he is eased toward it (smoothActors).
  // (Getting up starts from his hips, not from his feet: that is a jump too, and easing it slid him along the floor.)
  const auto body=npc.track().visual;if(!t.set||npc.level!=level||length(npc.pose.position-pos)>3.f||(getup::rising(body,clip)&&!getup::rising(body,npc.pose.clip))){npc.pose.position=pos;npc.pose.z=z;npc.pose.yaw=yaw;}
  t={true,level,pos,z,yaw};npc.level=level;npc.pose.clip=clip;npc.pose.phase=phase;
  for(int f=0;f<ActorFieldCount;++f)g.setState(g.friendlyKey(i,ActorFields[f]),values[f]);
 }
 return true;
}
}
