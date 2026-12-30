#include "../../../core/FrameProfile.h"
#include "../../Game.h"
#include "../Perception.h"
#include "ScheduleTables.h"
#include "Resolve.h"
#include "../DecisionClock.h"
#include <fstream>
#include "../../../world/CustomCampaign.h"
namespace retro {
// Only a nearby guard who can see the same threat and has a weapon ready
// can back a move. No extra timers or shared knowledge of an unseen player.
static GuardResolve squadResolve(const GuardCtx& ctx,auto& squad,int damage){
 const auto& game=ctx.game;const auto& track=ctx.track;const size_t actor=ctx.actor;
 GuardResolve result;
 result.wounded=track.health>0&&damage>=track.health*.4f;
 const auto& self=squad[actor];
 const auto role=track.ai.role;
 for(size_t i=0;i<squad.size();++i){
  auto& peer=squad[i];if(i==actor||peer.level!=self.level||lengthSq(peer.pose.position-self.pose.position)>144.f)continue;
  const auto& t=peer.track();
  if(t.ai.mode!=ActorAiMode::Guard||!t.ai.armed||t.ai.squad!=track.ai.squad||game.npcFaction(t)!=game.npcFaction(track)||game.npcIncapacitated(i)||game.npcHeld(i))continue;
  GuardCtx other{ctx.game,i,peer.level,t,peer.pose};
  auto read=[&](const char* key){return other.get(key);};
  if(peer.pose.clip==4||(t.deadState&&game.state(t.deadState))||!read("guard_seen")||!read("guard_confirmed"))continue;
  if(read("guard_under_fire")||read("weapon_reload")||read("weapon_reloading")||(read("weapon_saved")&&!read("weapon_rounds")))continue;
  auto same=[&](const char* key){return read(key)==ctx.get(key);};
  if(!same("guard_target_kind")||!same("guard_target_level")||!same("guard_target_index"))continue;
  result.supported=true;
  if(role==GuardSquadRole::Heavy||role==GuardSquadRole::Sharpshooter||
     (role==GuardSquadRole::Default&&(t.ai.role==GuardSquadRole::Assault||(t.ai.role==role&&i<actor))))result.covering=true;
 }
 return result;
}
namespace {
// A noise heard by a man at peace is a beat before it is anything: he stops,
// and only then turns to it with his '?' up (a knock, a footfall, a bottle).
constexpr int HearBeatMs=250;
// A confirmed hunt for the player is searched HuntSearchMs past the ALERT
// latch: EVASION, which the HUD starts as the latch ends, really has its 20 s.
constexpr int HuntFloorMs=Game::HuntSearchMs+Game::AlertLatchMs;
}
int Game::npcMilliseconds(size_t actor,float dt,std::string_view field){auto key=friendlyKey(actor,field);int micros=state(key)+int(std::round(double(dt)*1000000));setState(key,micros%1000);return micros/1000;}
void Game::validateGuardState(size_t actor)const{
 auto get=[&](const char*field){return state(friendlyKey(actor,field));};const auto&config=m_friendlyActors[actor].track().ai;
 for(const char*f:{"sense_ready","plan_ready","tactic_ready","room_ready","sense_due","plan_due"})if(get(f)<0||get(f)>1)throw std::runtime_error("Invalid saved AI decision flag");
 if(get("guard_hold_ms")<0||get("guard_hold_ms")>1200)throw std::runtime_error("Invalid saved guard hold");
 for(const char*f:{"sense_wait","plan_wait","sense_age","plan_age","tactic_age"})if(get(f)<0||get(f)>1000)throw std::runtime_error("Invalid saved AI decision clock");
 if(get("evac_level")<0||get("evac_level")>chunkCount()||get("evac_x")<0||get("evac_x")>24000||get("evac_y")<0||get("evac_y")>24000||(get("evac_z")< -100000||get("evac_z")>100000)||get("evacuated")<0||get("evacuated")>1||get("killed_by_player")<0||get("killed_by_player")>1)throw std::runtime_error("Invalid saved NPC evacuation");
 if(get("guard_fraction")<0||get("guard_fraction")>=1000||get("weapon_fraction")<0||get("weapon_fraction")>=1000)throw std::runtime_error("Invalid saved guard clock fraction");
 if(get("guard_step")<0||get("guard_step")>=1000||get("guard_bearing")< -31416||get("guard_bearing")>31416)throw std::runtime_error("Invalid saved guard motion");
 if(get("guard_cover")<0||get("guard_cover")>1||get("guard_cover_wait")<0||get("guard_cover_wait")>1000||get("guard_cover_x")<0||get("guard_cover_x")>24000||get("guard_cover_y")<0||get("guard_cover_y")>24000||get("guard_cover_z")< -100000||get("guard_cover_z")>100000)throw std::runtime_error("Invalid saved guard repositioning");
 if(get("guard_cover")&&(get("guard_cover_x")<350||get("guard_cover_x")>23650||get("guard_cover_y")<350||get("guard_cover_y")>23650))throw std::runtime_error("Invalid saved guard cover goal");
 if(get("cut_ms")<0||get("cut_ms")>3000||get("cut_wait")<0||get("cut_wait")>400||
    (get("cut_ms")&&(get("cut_x")<350||get("cut_x")>23650||get("cut_y")<350||get("cut_y")>23650||get("cut_room")<1||get("cut_room")>chunkCount())))throw std::runtime_error("Invalid guard cutoff");
 if(get("guard_radio")<0||get("guard_radio")>2000||get("guard_call")<0||get("guard_call")>CallBody||get("guard_sting")<0||get("guard_sting")>1||get("guard_bang_ms")<0||get("guard_bang_ms")>1000)throw std::runtime_error("Invalid saved guard radio call");
 if(get("guard_confirmed")<0||get("guard_confirmed")>1||get("guard_seen")<0||get("guard_seen")>1||get("guard_under_fire")<0||get("guard_under_fire")>1500)throw std::runtime_error("Invalid saved guard threat memory");
 if(get("guard_heard")<0||get("guard_heard")>15||get("guard_hurt_amount")<0||get("guard_hurt_amount")>m_friendlyActors[actor].track().health||get("guard_enemy_dead")<0||get("guard_enemy_dead")>1)throw std::runtime_error("Invalid saved guard sensory conditions");
 if(get("guard_patrol_wait")<0||get("guard_patrol_wait")>5000||get("guard_patrol_progress")<0||get("guard_patrol_progress")>=100||get("guard_patrol_point_seen")<0||get("guard_patrol_point_seen")>int(config.patrol.size())||get("guard_patrol_fraction")<0||get("guard_patrol_fraction")>=1000||get("guard_patrol_movement_fraction")<0||get("guard_patrol_movement_fraction")>=1000)throw std::runtime_error("Invalid saved guard patrol recovery");
 if(get("guard_route_target")<0||get("guard_route_target")>chunkCount()||get("guard_route_next")<0||get("guard_route_next")>chunkCount()||get("guard_route_wait")<0||get("guard_route_wait")>1000||get("guard_portal_z")< -100000||get("guard_portal_z")>100000)throw std::runtime_error("Invalid saved guard pursuit route");
 if(get("guard_route_next")){float x=get("guard_portal_x")*.001f,y=get("guard_portal_y")*.001f;bool inside=false;for(int level=0;level<chunkCount();++level){auto origin=chunkOffset(level);inside|=x>=origin.x-.36f&&x<=origin.x+24.36f&&y>=origin.y-.36f&&y<=origin.y+24.36f;}if(!inside)throw std::runtime_error("Invalid saved guard pursuit portal");}
 if(get("weapon_aim")<0||get("weapon_aim")>config.aimMs||get("weapon_recovery")<0||get("weapon_recovery")>std::max(config.recoveryMs,900)||get("weapon_reload")<0||get("weapon_reload")>1800||get("weapon_rounds")<0||get("weapon_rounds")>weaponDef(guardHandgun(config)?WeaponId::Handgun:WeaponId::Shotgun).cycle.tubeCapacity||get("weapon_raise")<0||get("weapon_raise")>1000||get("weapon_flash")<0||get("weapon_flash")>80||get("weapon_recoil")<0||get("weapon_recoil")>220)throw std::runtime_error("Invalid saved guard weapon state");
 if(get("guard_mode")<0||get("guard_mode")>4||get("guard_point")<0||get("guard_point")>=int(config.patrol.size())||get("guard_pause")<0||get("guard_pause")>60000||get("guard_recognition")<0||get("guard_recognition")>config.recognitionMs||get("guard_search")<0||get("guard_search")>std::max(config.searchMs,HuntFloorMs)||get("guard_ear_ms")<0||get("guard_ear_ms")>HearBeatMs||get("guard_travel")<0||get("guard_travel")>8000||get("guard_z")< -100000||get("guard_z")>100000)throw std::runtime_error("Invalid saved guard awareness");
 // Bounded loosely, not by CautionMs: rebuildFriendlyActors cuts a longer one to this build's clock.
 if(int caution=state(guardCautionKey(actor));caution<0||caution>600000)throw std::runtime_error("Invalid saved guard caution");
 if(get("guard_locker")<0||get("guard_locker")>65536)throw std::runtime_error("Invalid saved guard locker memory");
 // A dropped sidearm (Handgun.cpp): where it lies, its rounds and whether it was taken.
 if(get("weapon_looted")<0||get("weapon_looted")>1||get("loot_drop")<0||get("loot_drop")>chunkCount()||get("loot_rounds")<0||get("loot_rounds")>kGuardHandgun.cycle.tubeCapacity||get("loot_x")<0||get("loot_x")>24000||get("loot_y")<0||get("loot_y")>24000||get("loot_z")< -100000||get("loot_z")>100000||get("loot_yaw")< -31416||get("loot_yaw")>31416)throw std::runtime_error("Invalid saved sidearm loot");
 validateGuardLocker(actor);
 validateGuardPolicyState(actor);
 validateGuardDanger(actor);
 validateGuardFlame(actor);validateGuardShield(actor);
 validateGuardSchedule(actor);
}
void Game::updateGuardFlags(){
 std::vector<StateValue> flags;
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();if(track.ai.mode!=ActorAiMode::Guard)continue;
  bool down=npcIncapacitated(i)||npc.pose.clip==4||(track.deadState&&state(track.deadState));
  // Choked, knocked down or killed, he is off the radio: an unfinished call dies with him.
  if(down&&guardCalling(i)){setState(friendlyKey(i,"guard_call"),0);setState(friendlyKey(i,"guard_radio"),0);}
  if(!track.ai.alertState)continue;
  auto it=std::lower_bound(flags.begin(),flags.end(),track.ai.alertState,[](const auto&v,StateId id){return v.id<id;});if(it==flags.end()||it->id!=track.ai.alertState)it=flags.insert(it,{track.ai.alertState,0});
  if(down||(track.ai.enableState&&!state(track.ai.enableState)))continue;
  // Up through the whole fight and the hunt after it, not just while a man has eyes on.
  auto mode=guardState(i);auto get=[&](const char*f){return state(friendlyKey(i,f));};
  if(mode==GuardState::Alert||((mode==GuardState::Investigate||mode==GuardState::Search)&&get("guard_confirmed")&&get("guard_call")!=CallBody))it->value|=1;
  if(get("guard_call")==CallSighting&&get("guard_radio")>=RadioCallMs)it->value|=2;
 }
 // The floods and the klaxon wait for a sighting to land over the radio (a man
 // choked mid-call raises nothing), then hold while anyone still fights or hunts.
 for(const auto&flag:flags)setState(flag.id,(flag.value&1)&&((flag.value&2)||state(flag.id))?1:0);
}
bool Game::guardCalling(size_t actor)const{return actor<m_friendlyActors.size()&&state(friendlyKey(actor,"guard_call"))&&state(friendlyKey(actor,"guard_radio"))<RadioCallMs;}
void Game::startGuardCall(size_t actor,int kind){
 if(actor>=m_friendlyActors.size()||npcIncapacitated(actor)||(kind!=CallSighting&&kind!=CallBody))return;
 const auto&npc=m_friendlyActors[actor];const auto&t=npc.track();if(t.ai.mode!=ActorAiMode::Guard||npc.pose.clip==4||(t.deadState&&state(t.deadState)))return;
 // Already on the air: a sighting takes over a body report without starting over; nothing else interrupts.
 // A man whose sighting has landed is past reporting bodies: his squad is already hunting.
 if(guardCalling(actor)){if(kind==CallSighting)setState(friendlyKey(actor,"guard_call"),kind);return;}
 if(kind==CallBody&&state(friendlyKey(actor,"guard_call"))==CallSighting)return;
 setState(friendlyKey(actor,"guard_call"),kind);setState(friendlyKey(actor,"guard_radio"),0);
 // The handset keys at his shoulder, loud enough for the player to hear who is calling.
 m_sounds.push_back({Sound::RadioSquelch,npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level),.85f,1,true,14,npc.pose.z+t.scale*.9f});
}
void Game::guardIntent(int level,size_t actor,const ActorTrack& track,ActorPose& pose,float dt,const std::vector<AiStimulus>& stimuli,Vec2& goal,float& goalZ,bool& wantsMove){
 perf::Scope mindProfile(perf::GuardMind);perf::count(perf::GuardIntents);
 // Caught at a locker's doors as they burst open: nothing he does is quicker than the leaves.
 if(npcIncapacitated(actor)||lockerBurstPending(actor)){wantsMove=false;return;}
 // With a prisoner in his hands he thinks of nothing else (LockerCapture.cpp).
 if(captorIntent(level,actor,pose,dt,goal,goalZ,wantsMove))return;
 {perf::Scope profile(perf::LockerWitness);lockerWitnessSense(level,actor,pose);}
 const auto&config=track.ai;auto ctx=makeGuardCtx(actor,level,track,pose);auto get=[&](const char*field){return ctx.get(field);};auto put=[&](const char*field,int value){ctx.put(field,value);};
 auto mode=GuardState(get("guard_mode"));int ms=npcMilliseconds(actor,dt,"guard_fraction"),recognition=get("guard_recognition");bool confirmed=get("guard_confirmed")!=0;
 auto shift=chunkOffset(level)-chunkOffset(m_level),globalOrigin=chunkOffset(level);auto observer=pose.position+shift;
 float eye=pose.z+friendlyHullHeight(actor,track)*.85f;auto previous=guardTarget(actor);
 bool freshHit=(track.damageState&&state(track.damageState)>get("guard_damage"))||get("hit_source");
 Vec2 playerLocal=m_player.pos+chunkOffset(m_level)-globalOrigin;
 // Any player close by (players(): single player, the player).
 bool nearThreat=false;
 if(factionsHostile(npcFaction(track),AiFaction::Player))for(const auto& p:players()){const Vec2 at=p.body->pos+chunkOffset(m_level)-globalOrigin;if(lengthSq(at-pose.position)<3.f*3.f&&std::fabs(p.body->z-pose.z)<track.scale){nearThreat=true;break;}}
 nearThreat=nearThreat||(previous.valid()&&lengthSq(previous.position-pose.position)<3.f*3.f);
 if(!nearThreat)for(size_t i=0;i<m_friendlyActors.size();++i){const auto&other=m_friendlyActors[i];const auto&t=other.track();
  if(i==actor||!t.health||npcIncapacitated(i)||(t.deadState&&state(t.deadState))||!factionsHostile(npcFaction(track),npcFaction(t)))continue;
  if(lengthSq(other.pose.position+chunkOffset(other.level)-globalOrigin-pose.position)<9.f&&std::fabs(other.pose.z-pose.z)<track.scale){nearThreat=true;break;}
 }
 if(!nearThreat)for(int other=0;other<chunkCount()&&!nearThreat;++other)if(chunkResident(other)){
  const auto&enemies=other==m_level?m_enemies:m_chunks[other].enemies;auto offset=chunkOffset(other)-globalOrigin;
  for(const auto&enemy:enemies)if(enemy.alive&&factionsHostile(npcFaction(track),enemy.faction)&&lengthSq(enemy.pos+offset-pose.position)<9.f&&std::fabs(enemy.bodyBottom()-pose.z)<track.scale){nearThreat=true;break;}
 }
 bool noiseWake=false;
 for(const auto&noise:stimuli){
  if(noise.npc==int(actor)||!(noise.radius>0)||!(noise.gain>0))continue;
  if(noise.npc>=0&&size_t(noise.npc)<m_friendlyActors.size()&&(noise.categories&ai::SoundImpact)&&track.ai.squad&&m_friendlyActors[size_t(noise.npc)].track().ai.squad==track.ai.squad)continue;
  if(noise.npc>=0&&size_t(noise.npc)<m_friendlyActors.size()&&(noise.categories&ai::SoundWeapon)&&npcFaction(m_friendlyActors[size_t(noise.npc)].track())==npcFaction(track))continue;
  float dz=noise.z-eye;if(lengthSq(noise.source-observer)+dz*dz<noise.radius*noise.radius){noiseWake=true;break;}
 }
 auto clock=[&](const char*wait,const char*age,const char*ready,int period,bool wake,int lane){
  ai::DecisionClock::State state{get(wait),get(age),get(ready)};
  auto step=ai::DecisionClock::advance(state,ms,period,int((actor*37+size_t(level)*11)%size_t(period)),wake,lane);
  put(wait,state.remaining);put(age,state.elapsed);put(ready,state.ready);return step.due;
 };
 bool senseDue=!m_aiDecisionScheduling||clock("sense_wait","sense_age","sense_ready",mode==GuardState::Patrol?100:50,freshHit||noiseWake||nearThreat||(!previous.valid()&&get("guard_target_kind")),0);
 put("sense_due",senseDue);
 // A squad on Caution sees 15% further, bodies included (asked only when he looks).
 const float sight=config.sightRange*(senseDue&&guardWary(actor)?1.15f:1.f);
 // Selecting among all possible threats is scheduled. Tracking the current
 // reference and its live LOS remain immediate, including losing it to cover.
 auto target=senseDue?guardThreat(actor,pose):(previous.valid()&&guardCanSee(actor,pose,previous)?resolveGuardTarget(actor,{previous.kind,previous.level,previous.index}):AiTarget{});bool visible=target.valid();
 // A missing live target is not proof of death: streaming, disabling and
 // occlusion can all invalidate its reference. Confirm only a known corpse
 // which this guard can currently see in resident geometry.
 auto corpseSeen=[&](){
  if(!get("guard_memory")||!get("guard_target_kind"))return false;
  auto kind=ShotKind(get("guard_target_kind"));int targetLevel=get("guard_target_level")-1,index=get("guard_target_index")-1;
  Vec2 position{};float feet=0,corpseEye=.25f;
  if(kind==ShotKind::Player){const auto* p=playerById(index);if(!p||p->alive())return false;targetLevel=m_level;position=p->body->pos;feet=p->body->z;}
  else if(kind==ShotKind::Npc){
   if(index<0||size_t(index)>=m_friendlyActors.size()||size_t(index)==actor)return false;
   const auto&other=m_friendlyActors[size_t(index)];const auto&t=other.track();
   // Knocked-out and dead squadmates both count as bodies once they are down.
   if(!(npcIncapacitated(size_t(index))||(t.deadState&&state(t.deadState))||other.pose.clip==4)||npcStowed(size_t(index)))return false;
   targetLevel=other.level;position=other.pose.position;feet=other.pose.z;corpseEye=t.scale*.25f;
  }
  else if(kind==ShotKind::Enemy){
   if(targetLevel<0||targetLevel>=chunkCount()||!chunkResident(targetLevel))return false;
   const auto&enemies=targetLevel==m_level?m_enemies:m_chunks[targetLevel].enemies;
   if(index<0||size_t(index)>=enemies.size())return false;const auto&enemy=enemies[size_t(index)];
   if(enemy.alive||!enemy.visible())return false;position=enemy.pos;feet=enemy.z;
  }
  else if(kind==ShotKind::Actor){
   if(targetLevel<0||targetLevel>=chunkCount()||!chunkResident(targetLevel))return false;
   const auto&world=targetLevel==m_level?m_world:m_chunks[targetLevel].world;
   if(index<0||size_t(index)>=world.actorTracks().size())return false;
   const auto&t=world.actorTracks()[size_t(index)];const auto&p=world.actorPose(size_t(index));
   if(t.ai.mode!=ActorAiMode::Scripted||state(actorAiState(targetLevel,size_t(index),t.timerState,"restraint"))||!t.health||t.platform||!(p.clip==4||(t.deadState&&state(t.deadState))))return false;
   position=p.position;feet=p.z;corpseEye=t.scale*.25f;
  }else return false;
  if(targetLevel<0||targetLevel>=chunkCount()||!chunkResident(targetLevel))return false;
  position+=chunkOffset(targetLevel)-globalOrigin;auto delta=position-pose.position;float dz=feet+corpseEye-eye;
  return lengthSq(delta)+dz*dz<sight*sight&&dot(normalized(delta),Vec2{std::sin(pose.yaw),std::cos(pose.yaw)})>config.sightDot&&soundRayClear(observer,eye,position+shift,feet+corpseEye)&&smokeThrough(observer,eye,position+shift,feet+corpseEye)>SmokeBlind;
 };
 bool enemyDead=senseDue&&corpseSeen();int deadKind=get("guard_target_kind"),deadLevel=get("guard_target_level"),deadIndex=get("guard_target_index");put("guard_enemy_dead",enemyDead);
 auto schedule=GuardSchedule(get("schedule"));if(schedule==GuardSchedule::None)schedule=GuardSchedule::Patrol;
 const auto soundMask=guardScheduleDefinition(schedule).schedule.soundMask;
 const AiStimulus*heard=nullptr;float strongest=0;unsigned audible=0;
 for(const auto&noise:stimuli){
  if(!std::isfinite(noise.radius)||noise.radius<=0||!std::isfinite(noise.gain)||noise.gain<=0||!std::isfinite(noise.source.x)||!std::isfinite(noise.source.y)||!std::isfinite(noise.z))continue;
  float height=noise.z-eye;if(lengthSq(noise.source-observer)+height*height>=noise.radius*noise.radius||noise.npc==int(actor))continue;
  if(noise.npc>=0&&size_t(noise.npc)<m_friendlyActors.size()&&(noise.categories&ai::SoundImpact)&&track.ai.squad&&m_friendlyActors[size_t(noise.npc)].track().ai.squad==track.ai.squad)continue;
  if(noise.npc>=0&&size_t(noise.npc)<m_friendlyActors.size()&&(noise.categories&ai::SoundWeapon)&&npcFaction(m_friendlyActors[size_t(noise.npc)].track())==npcFaction(track))continue;
  float strength=aiSoundStrength(observer,eye,noise.source,noise.z,noise.radius,noise.gain,noise.loud,hearingRayClear(observer,eye,noise.source,noise.z));
  if(strength<=0)continue;audible|=noise.categories&15u;
  if((noise.categories&soundMask)&&strength>strongest){strongest=strength;heard=&noise;}
 }
 put("guard_heard",int(audible));
 auto sameRef=[](const AiTarget&a,const AiTarget&b){return a.valid()&&b.valid()&&a.kind==b.kind&&a.level==b.level&&a.index==b.index;};
 auto remember=[&](Vec2 global,float feet){put("guard_x",int(std::round(global.x*1000)));put("guard_y",int(std::round(global.y*1000)));put("guard_z",int(std::round(feet*1000)));put("guard_memory",1);put("guard_travel",0);put("guard_search",0);};
 // Fallen colleagues are not loot — seeing one confirms a hostile was here and
 // bars silent rear takedowns until the detail clears its memory.
 bool casualty=false;
 if(senseDue&&mode!=GuardState::Alert){
  Vec2 facing{std::sin(pose.yaw),std::cos(pose.yaw)};
  for(size_t i=0;i<m_friendlyActors.size();++i){
   if(i==actor)continue;const auto&buddy=m_friendlyActors[i];const auto&bt=buddy.track();
   if(bt.ai.mode!=ActorAiMode::Guard||npcFaction(bt)!=npcFaction(track)||!chunkResident(buddy.level))continue;
   if(config.squad&&bt.ai.squad&&bt.ai.squad!=config.squad)continue;
   // A man shut in a locker is out of sight until someone opens it.
   bool down=npcIncapacitated(i)||buddy.pose.clip==4||(bt.deadState&&state(bt.deadState));if(!down||npcStowed(i))continue;
   auto bodyLocal=buddy.pose.position+chunkOffset(buddy.level)-globalOrigin;auto delta=bodyLocal-pose.position;
   float bodyEye=buddy.pose.z+bt.scale*.25f,dz=bodyEye-eye;
   if(lengthSq(delta)+dz*dz>=sight*sight||dot(normalized(delta),facing)<=config.sightDot)continue;
   auto worldBody=buddy.pose.position+chunkOffset(buddy.level)-chunkOffset(m_level);
   if(!soundRayClear(observer,eye,worldBody,bodyEye)||smokeThrough(observer,eye,worldBody,bodyEye)<=SmokeBlind)continue;
   remember(buddy.pose.position+chunkOffset(buddy.level),buddy.pose.z);
   // He blames the player nearest him (single player: the player).
   const PlayerView& culprit=nearestPlayer(observer,pose.z);const Player& cb=*culprit.body;
   AiTarget blame{ShotKind::Player,m_level,culprit.id};blame.position=cb.pos+chunkOffset(m_level)-globalOrigin;blame.feet=cb.z;blame.height=cb.hullHeight();blame.eye=cb.eye;blame.faction=AiFaction::Player;
   rememberGuardTarget(actor,blame);previous=blame;confirmed=true;recognition=config.recognitionMs;casualty=true;
   mode=visible?GuardState::Alert:GuardState::Investigate;break;
  }
 }
 if(visible){
  // Recognition belongs to an entity reference, not merely a recent alert.
  // Brief occlusion preserves a confirmed foe; a new foe starts fresh.
  // A just-found body already blamed the player — keep that confirm.
  if(!sameRef(previous,target)&&!casualty){confirmed=false;recognition=0;}
  rememberGuardTarget(actor,target);remember(target.position+globalOrigin,target.feet);
  // How fast he makes the player out. Within 5 m nothing saves them; beyond
  // it distance, a crouch, keeping still, the edge of his vision and shadow
  // all buy time (at the end of his sight, three times as long before the rest).
  // The creatures make the player out by the same formula (Perception.h).
  float rate=1.f;
  if(target.kind==ShotKind::Player&&!confirmed&&!casualty&&playerById(target.index)){const PlayerView& seen=*playerById(target.index);
   auto toward=target.position-pose.position;float dz=target.feet+target.eye-eye,distance=std::sqrt(lengthSq(toward)+dz*dz);
   rate=aiRecognitionRate(distance,config.sightRange,dot(normalized(toward),Vec2{std::sin(pose.yaw),std::cos(pose.yaw)}),config.sightDot,seen.body->crouched,length(playerVelocity(seen)),playerLit(seen));
   // Through thin smoke, slowly.
   rate*=smokeThrough(observer,eye,target.position+shift,target.feet+target.eye);
   // A squad on Caution knows someone is about: near or far, it makes them out sooner.
   if(guardCaution(actor))rate*=1.6f;
   {static constexpr float sharp[]{.75f,1.f,1.3f};if(const int hard=hardness();hard!=1)rate*=sharp[size_t(hard)];}
  }
  int gain=ms>0?std::max(1,int(std::lround(ms*rate))):0;
  recognition=confirmed||casualty?config.recognitionMs:std::min(config.recognitionMs,recognition+gain);confirmed=recognition>=config.recognitionMs||casualty;mode=confirmed?GuardState::Alert:GuardState::Suspicious;
 }
 else{
  const int glimpsed=recognition;
  recognition=confirmed?config.recognitionMs:std::max(0,recognition-ms/2);
  // Half made out: he walks over to where he saw it, still unsure (and still
  // open to a takedown). Less than that and he shrugs, but the doubt fades
  // slowly, so a second look soon after finishes the job faster.
  if(mode==GuardState::Suspicious&&!confirmed){
   if(glimpsed*2>=config.recognitionMs){mode=GuardState::Investigate;put("guard_travel",0);}
   else{mode=GuardState::Patrol;put("guard_memory",0);rememberGuardTarget(actor,{});}
  }
  else if(mode==GuardState::Alert){mode=GuardState::Investigate;put("guard_travel",0);}
  bool supporting=schedule==GuardSchedule::Medic||schedule==GuardSchedule::Engineer||schedule==GuardSchedule::Patient;
  // A second noise from the locker he came to look at makes it suspect (Lockers.cpp).
  // At peace he hears it, stops, and only after HearBeatMs turns to it with
  // his '?' up; a shot or a blast, or a man already looking for something, turns at once.
  if(heard&&!supporting&&!enemyDead){if(!lockerSuspectNoise(level,actor,pose,*heard)){auto local=heard->source;const auto&world=worldAt(local);remember(heard->source+chunkOffset(m_level),world.supportBelow(local.x,local.y,heard->z));}
   if(mode!=GuardState::Patrol||heard->loud)mode=GuardState::Investigate;else if(!get("guard_ear_ms"))put("guard_ear_ms",HearBeatMs+ms);}
  // Something is burning that was not burning the last time he walked past: he takes it as he takes a noise.
  if(Vec2 stand;mode==GuardState::Patrol&&senseDue&&!supporting&&!get("guard_ear_ms"))if(float floor=0;guardNoticesFire(actor,pose,stand,floor)){remember(stand+globalOrigin,floor);put("guard_ear_ms",HearBeatMs+ms);}
  if(mode==GuardState::Patrol&&get("guard_ear_ms")){const int left=std::max(0,get("guard_ear_ms")-ms);put("guard_ear_ms",left);if(!left){mode=GuardState::Investigate;put("guard_travel",0);}}
  auto report=guardSquadReport(actor);auto remembered=Vec2{get("guard_x")*.001f-globalOrigin.x,get("guard_y")*.001f-globalOrigin.y};
  if(report.valid()&&(mode==GuardState::Patrol||mode==GuardState::Suspicious||!sameRef(previous,report)||lengthSq(report.position-remembered)>.25f*.25f||std::fabs(report.feet-get("guard_z")*.001f)>.3f)){
   // A teammate's sighting supplies last-known knowledge, never our own sight.
   rememberGuardTarget(actor,report);remember(report.position+globalOrigin,report.feet);confirmed=true;recognition=config.recognitionMs;mode=GuardState::Investigate;
  }
 }
 int damage=track.damageState?state(track.damageState):0;int freshDamage=std::clamp(damage-get("guard_damage"),0,std::max(0,track.health));put("guard_hurt_amount",freshDamage);put("guard_under_fire",std::max(0,get("guard_under_fire")-ms));
 if(damage>get("guard_damage")){
  const int regroup=config.squad&&config.armed?squadResolve(ctx,m_friendlyActors,damage).regroupMs():1500;
  put("guard_under_fire",regroup);auto attacker=guardAttacker(actor);
  // Fire from a squadmate or an ally of its own faction (a stray grenade, a
  // crossfire) is investigated, not answered; anyone else who hurts it is.
  if(attacker.valid()&&attacker.kind==ShotKind::Npc&&size_t(attacker.index)<m_friendlyActors.size()){const auto&other=m_friendlyActors[size_t(attacker.index)].track();auto faction=npcFaction(track);
   bool squadmate=track.ai.squad&&other.ai.squad==track.ai.squad,ally=attacker.faction==faction&&faction!=AiFaction::Neutral&&faction!=AiFaction::Unspecified;
   if(squadmate||ally)attacker={};}
  if(attacker.valid()){target=attacker;rememberGuardTarget(actor,attacker);remember(attacker.position+globalOrigin,attacker.feet);confirmed=true;recognition=config.recognitionMs;visible=guardCanSee(actor,pose,attacker);mode=visible?GuardState::Alert:GuardState::Investigate;}
  else if(get("hit_source")){Vec2 hit{get("hit_x")*.001f,get("hit_y")*.001f};remember(hit+globalOrigin,friendlyWorld(level).supportBelow(hit.x,hit.y,pose.z+track.scale));mode=GuardState::Investigate;}
 }
 if(enemyDead&&!visible&&get("guard_target_kind")==deadKind&&get("guard_target_level")==deadLevel&&get("guard_target_index")==deadIndex){
  // The corpse ends this reference's pursuit. Searching is bounded by the
  // authored awareness deadline and cannot keep chasing its tomb location.
  rememberGuardTarget(actor,{});put("guard_memory",0);put("guard_travel",0);put("guard_search",config.searchMs);
  put("guard_bearing",int(std::round(std::remainder(pose.yaw,2*kPi)*10000)));put("guard_cover",0);put("guard_cover_mode",0);put("guard_cover_wait",0);put("guard_route_next",0);put("guard_route_wait",0);
  confirmed=false;recognition=0;mode=GuardState::Search;
 }
 const int oldMode=get("guard_mode"),oldRecognition=get("guard_recognition");
 int oldSeen=get("guard_seen");put("guard_damage",damage);put("hit_source",0);put("guard_recognition",recognition);put("guard_confirmed",confirmed);put("guard_seen",visible);
 // Local contact is a movement order, separate from the interruptible alarm.
 // The receiver gets a destination, never the spotter's firing solution.
 auto clearCut=[](GuardCtx& owner){
  for(auto key:{"cut_ms","cut_room","cut_from","cut_player","cut_x","cut_y"})owner.put(key,0);
 };
 const int order=get("cut_ms");
 const bool assigned=order>0&&get("cut_room")==level+1;
 if(order>0){
  const bool cancel=!assigned||freshHit||get("guard_danger_ms")||get("weapon_reload")||
    (visible&&(target.kind!=ShotKind::Player||target.index+1!=get("cut_player")||
     lengthSq(target.position-pose.position)<9.f||
     lengthSq(target.position-Vec2{get("cut_x")*.001f,get("cut_y")*.001f})<6.25f));
  if(cancel||order<=ms)clearCut(ctx);else put("cut_ms",order-ms);
  if(get("cut_ms")&&!visible&&(mode==GuardState::Patrol||mode==GuardState::Search)){
   mode=GuardState::Investigate;
   remember(Vec2{get("cut_x")*.001f,get("cut_y")*.001f}+globalOrigin,pose.z);
  }
 }
 if(get("cut_wait"))put("cut_wait",std::max(0,get("cut_wait")-ms));
 // A local shout on taking a hit points idle squadmates at the last
 // witnessed shot. It grants neither sight nor radio confirmation.
 if(freshDamage&&visible&&confirmed&&target.kind==ShotKind::Player&&config.squad&&config.armed){
  for(size_t i=0;i<m_friendlyActors.size();++i){
   auto& peer=m_friendlyActors[i];if(i==actor||peer.level!=level)continue;
   const auto& t=peer.track();
   if(t.ai.mode!=ActorAiMode::Guard||!t.ai.armed||t.ai.squad!=config.squad||npcFaction(t)!=npcFaction(track)||
      !autonomousActor(t)||npcHeld(i)||npcIncapacitated(i)||peer.pose.clip==4||(t.deadState&&state(t.deadState))||
      (t.ai.enableState&&!state(t.ai.enableState))||lengthSq(peer.pose.position-pose.position)>144.f)continue;
   auto other=makeGuardCtx(i,level,t,peer.pose);
   if(other.get("guard_mode")!=int(GuardState::Patrol)||other.get("guard_danger_ms")||other.get("support_target")||
      other.get("guard_locker")||!hearingRayClear(observer,eye,peer.pose.position+shift,peer.pose.z+t.scale*.85f))continue;
   other.put("guard_x",get("guard_x"));other.put("guard_y",get("guard_y"));other.put("guard_z",get("guard_z"));
   other.put("guard_memory",1);other.put("guard_mode",int(GuardState::Investigate));other.put("guard_ear_ms",0);
   other.put("guard_travel",0);other.put("guard_search",0);other.put("plan_ready",0);other.put("sense_ready",0);
  }
 }
 auto signalCutoff=[&](){
  if(!visible||!confirmed||mode!=GuardState::Alert||!config.squad||!config.armed||
     target.kind!=ShotKind::Player||get("cut_ms")||get("cut_wait"))return;
  const auto* player=playerById(target.index);if(!player||player->level!=level)return;
  const auto velocity=playerVelocity(*player);
  const bool moving=lengthSq(velocity)>.25f;
  const auto forward=normalized(moving?velocity:target.position-pose.position);
  if(lengthSq(forward)<.5f)return;
  // Prefer an exit in the observed direction. Stop short of the leaf.
  Vec2 post=target.position+forward*3.5f;float bestDoor=1e9f;
  const auto& world=chunkWorld(level);
  for(const auto& door:world.doors()){
   const Vec2 delta=door.centre()-target.position;const float along=dot(delta,forward);
   if(along<1.4f||along>9.f||door.maxOpen<.5f||doorLocked(door))continue;
   const float side=length(delta-forward*along);
   if(side>2.5f||along+side*2>=bestDoor)continue;
   const Vec2 inner=door.centre()-normalized(delta)*.9f;
   if(std::fabs(world.floorHeight(inner.x,inner.y)-target.feet)>1.f)continue;
   bestDoor=along+side*2;post=inner;
  }
  // A stationary shooter has no predicted route. Cover the contact from
  // the side, but don't send a runner for an idle player in an open room.
  const bool support=!moving&&bestDoor==1e9f;
  if(support&&!get("guard_under_fire")&&!(audible&ai::SoundWeapon))return;
  put("cut_wait",400);
  // Each candidate covers the same lane. A blocked leaf or a long run
  // can be covered from the side instead of crossing the player's path.
  const Vec2 side{-forward.y,forward.x};
  const Vec2 staging=post-forward*1.5f;
  const Vec2 left=target.position+side*4.f,right=target.position-side*4.f;
  const Vec2 options[]={support?left:post,support?right:staging+side*3.f,
    support?left-forward*2.f:staging-side*3.f,support?right-forward*2.f:left,
    support?right+forward*2.f:right};
  Vec2 chosen{};
  size_t runner=m_friendlyActors.size();float best=1e9f;bool probedGraph=false;
  for(size_t i=0;i<m_friendlyActors.size();++i){
   auto& peer=m_friendlyActors[i];if(i==actor||peer.level!=level)continue;
   const auto& t=peer.track();
   if(t.ai.mode!=ActorAiMode::Guard||!t.ai.armed||t.ai.role==GuardSquadRole::Medic||!autonomousActor(t)||t.ai.squad!=config.squad||
      npcFaction(t)!=npcFaction(track)||npcHeld(i)||npcIncapacitated(i)||peer.pose.clip==4||(t.deadState&&state(t.deadState)))continue;
   auto other=makeGuardCtx(i,level,t,peer.pose);
   if(other.get("cut_ms")&&other.get("cut_room")==level+1){
    if(other.get("cut_from")!=int(actor)+1)return; // another caller already owns the move
    // A strafe is not a new route. Give the runner 1.2 seconds to commit.
    if(other.get("cut_ms")>1800)return;
    if(other.get("cut_player")==target.index+1)
     for(auto at:options)if(lengthSq(at-Vec2{other.get("cut_x")*.001f,other.get("cut_y")*.001f})<1.f)return;
    clearCut(other); // the player visibly changed course
   }
   if((t.ai.enableState&&!state(t.ai.enableState))||other.get("guard_under_fire")||other.get("guard_danger_ms")||other.get("weapon_reload")||other.get("weapon_reloading")||
      other.get("support_target")||other.get("schedule")==int(GuardSchedule::Patient)||other.get("evac_level")||other.get("guard_locker")||
      (t.health>0&&state(t.damageState)>=t.health*.65f)||lengthSq(peer.pose.position-pose.position)>144.f)continue;
   if(other.get("guard_seen")&&(other.get("guard_target_kind")!=int(ShotKind::Player)||other.get("guard_target_index")!=target.index+1))continue;
   if(other.get("weapon_saved")&&!other.get("weapon_rounds"))continue;
   if(std::fabs(peer.pose.z-target.feet)>1.f)continue;
   for(auto at:options){
    if(at.x<.35f||at.y<.35f||at.x>23.65f||at.y>23.65f)continue;
    const Vec2 travel=at-peer.pose.position;
    const float distance=length(travel);
    // Budget for turning and braking inside the three-second order.
    if(distance<.4f||distance>t.ai.speed*2.65f||lengthSq(at-target.position)<9.f)continue;
    const auto closest=peer.pose.position+travel*std::clamp(dot(target.position-peer.pose.position,travel)/lengthSq(travel),0.f,1.f);
    if(lengthSq(closest-target.position)<2.75f*2.75f)continue;
    const float score=distance/t.ai.speed+(guardRoleProfile(t.ai.role).flanks?0.f:.6f)+(support?0.f:length(at-post)*.8f);
    if(score>=best||guardPositionReserved(i,at,target.feet))continue;
    float feet=peer.pose.z;
    if(!friendlyWalkSegment(level,peer.pose.position,peer.pose.z,at,t.scale,&feet)||std::fabs(feet-target.feet)>1.f){
     if(probedGraph||m_npcNavBudget<=0)continue;
     probedGraph=true;--m_npcNavBudget;
     auto hop=guardGraphWaypoint(level,peer.pose.position,peer.pose.z,at,target.feet,t.scale);
     // Graph returns the original goal when no path exists.
     if(lengthSq(hop-at)<.0001f||lengthSq(hop-peer.pose.position)<.01f||
        length(hop-peer.pose.position)+length(at-hop)>t.ai.speed*2.65f)continue;
    }
    runner=i;best=score;chosen=at;
   }
  }
  if(runner==m_friendlyActors.size())return;
  auto& peer=m_friendlyActors[runner];auto other=makeGuardCtx(runner,level,peer.track(),peer.pose);
  other.put("cut_from",int(actor)+1);other.put("cut_room",level+1);other.put("cut_player",target.index+1);
  other.put("cut_x",int(std::round(chosen.x*1000)));other.put("cut_y",int(std::round(chosen.y*1000)));
  other.put("cut_ms",3000);other.put("plan_ready",0);
 };
 signalCutoff();
 // Senses update independently of task ownership. Only the shared executor
 // below may select movement or advance role work for this actor/frame.
 put("guard_mode",int(mode));if(mode!=GuardState::Patrol&&get("guard_ear_ms"))put("guard_ear_ms",0);
 // The radio call is committed: once he keys the handset he finishes it whatever
 // his eyes do. A fresh hit cuts it (he starts over if he still has them); a
 // choke, a knockout or death stop him outright.
 if(freshHit&&get("guard_call")&&get("guard_radio")<RadioCallMs){put("guard_call",0);put("guard_radio",0);}
 if(mode==GuardState::Alert&&confirmed&&get("guard_call")!=CallSighting)startGuardCall(actor,CallSighting);
 else if(casualty&&!get("guard_call"))startGuardCall(actor,CallBody);
 else if(!confirmed&&(mode==GuardState::Patrol||mode==GuardState::Suspicious)&&!guardCalling(actor)){put("guard_call",0);put("guard_radio",0);}
 if(guardCalling(actor)){int radio=std::min(RadioCallMs,get("guard_radio")+ms);put("guard_radio",radio);
  // It lands: a second squelch. A body puts his squad on Caution (a sighting's alarm is updateGuardFlags').
  if(radio>=RadioCallMs){m_sounds.push_back({Sound::RadioSquelch,pose.position+shift,.6f,1.15f,true,14,pose.z+track.scale*.9f});if(get("guard_call")==CallBody)startGuardCaution(actor);}}
 // What the player hears of being seen: a soft rising tick as a '?' first goes
 // up over a man making them out, the sting on his '!' (once per detection,
 // however often cover breaks his line); several men at once sound once.
 if(!confirmed)put("guard_sting",0);
 // (The stings are the local player's own: a guard making out another player plays none here.)
 if(visible&&target.kind==ShotKind::Player&&guardHostileToPlayer(actor)&&playerById(target.index)&&playerById(target.index)->local){
  if(mode==GuardState::Alert&&confirmed&&!get("guard_sting")){put("guard_sting",1);if(m_alarmSting<=0){sound(Sound::DetectSting,.9f);m_alarmSting=.4f;}}
  else if(mode==GuardState::Suspicious&&oldMode!=int(GuardState::Suspicious)&&!oldRecognition&&m_alarmTick<=0){sound(Sound::SuspicionTick,.5f);m_alarmTick=.8f;}
 }
 // How long his '!' has been up, for the card's pop.
 put("guard_bang_ms",mode==GuardState::Alert?std::min(1000,get("guard_bang_ms")+ms):0);
 int planFlags=(get("guard_under_fire")>0)|((get("weapon_reload")>0||get("weapon_reloading"))<<1)|((get("weapon_saved")&&!get("weapon_rounds"))<<2);
 bool changedThreat=target.valid()&&(previous.kind!=target.kind||previous.level!=target.level||previous.index!=target.index);
 bool planWake=freshHit||noiseWake||nearThreat||enemyDead||changedThreat||int(mode)!=get("plan_mode")||visible!=bool(oldSeen)||planFlags!=get("plan_flags")||get("stuck")>0;
 bool planDue=!m_aiDecisionScheduling||clock("plan_wait","plan_age","plan_ready",100,planWake,1);
 put("plan_due",planDue);put("plan_mode",int(mode));put("plan_flags",planFlags);
 {perf::Scope scheduleProfile(perf::GuardSchedule);runGuardSchedule(level,actor,track,pose,dt,ms,goal,goalZ,wantsMove);}
 // Holding a hauled-out player at gunpoint (Combat.cpp): he stands where he
 // stepped back to (Lockers.cpp), turning with them, for the whole hold.
 if(get("guard_hold_ms")>0&&get("guard_target_kind")==int(ShotKind::Player)){const Vec2 toward=playerLocal-pose.position;
  if(lengthSq(toward)>.001f)pose.yaw+=std::clamp(std::remainder(std::atan2(toward.x,toward.y)-pose.yaw,2*kPi),-6*dt,6*dt);
  goal=pose.position;goalZ=pose.z;wantsMove=false;}
}
// The search he gives a place: his own, or on a confirmed hunt for the player
// at least HuntFloorMs, so the hunt EVASION counts down is the one he makes.
int Game::guardSearchMs(size_t actor)const{
 const auto&config=m_friendlyActors.at(actor).track().ai;auto get=[&](const char*field){return state(friendlyKey(actor,field));};
 return get("guard_confirmed")&&get("guard_target_kind")==int(ShotKind::Player)?std::max(config.searchMs,HuntFloorMs):config.searchMs;
}
void Game::guardBaseIntent(int level,size_t actor,const ActorTrack&track,ActorPose&pose,int ms,Vec2&goal,float&goalZ,bool&wantsMove){
 const auto&config=track.ai;auto ctx=makeGuardCtx(actor,level,track,pose);auto get=[&](const char*f){return ctx.get(f);};auto put=[&](const char*f,int v){ctx.put(f,v);};
 auto mode=GuardState(get("guard_mode"));int point=get("guard_point");auto globalOrigin=chunkOffset(level);auto target=guardTarget(actor);bool visible=get("guard_seen")!=0;float dt=ms*.001f;int damage=track.damageState?state(track.damageState):0;
 Vec2 remembered{get("guard_x")*.001f-globalOrigin.x,get("guard_y")*.001f-globalOrigin.y};float rememberedZ=get("guard_z")*.001f;
 auto selected=guardTarget(actor);bool lowHealth=track.health>0&&track.health-damage<=track.health*.35f;
 bool transientDefense=get("weapon_reload")>0||get("weapon_reloading")||(get("weapon_saved")&&get("weapon_rounds")==0)||get("guard_under_fire")>0;
 bool finishingRetreat=get("guard_cover_mode")==2&&get("guard_cover");
 bool defensiveIntent=config.armed&&selected.valid()&&(transientDefense||lowHealth||finishingRetreat);
 auto face=[&](Vec2 target){auto toward=target-pose.position;if(lengthSq(toward)>.001f)pose.yaw+=std::clamp(std::remainder(std::atan2(toward.x,toward.y)-pose.yaw,2*kPi),-4.f*dt,4.f*dt);};
 if(mode==GuardState::Suspicious){face(remembered);wantsMove=false;}
 if(mode==GuardState::Alert||mode==GuardState::Investigate){goal=remembered;goalZ=rememberedZ;
  float distance=length(pose.position-goal);wantsMove=distance>(mode==GuardState::Alert?2.f:.35f)||std::fabs(pose.z-goalZ)>.3f;
  if(guardRiot(track))riotIntent(actor,pose,ms,remembered,rememberedZ,goal,goalZ,wantsMove);
  else if(defensiveIntent){
   // Losing sight from a protected position must not make a reloading or
   // recently injured guard walk straight back into exposure. Use only its
   // remembered location; fresh visibility still belongs to guardThreat.
   face(remembered);guardReposition(level,actor,track,pose,{remembered.x,remembered.y,rememberedZ+selected.height*.6f},ms,goal,goalZ,wantsMove);
  }
  else if(get("cut_ms")>0&&get("cut_room")==level+1&&config.armed&&!get("guard_locker")){
   goal={get("cut_x")*.001f,get("cut_y")*.001f};goalZ=pose.z;
   wantsMove=lengthSq(goal-pose.position)>.35f*.35f;
   if(visible)face(remembered);
  }
  else if(mode==GuardState::Alert&&config.armed){const auto profile=guardRoleProfile(config.role);float stop=config.role==GuardSquadRole::Rusher?1.1f:config.attackRange*profile.advanceFraction;
   // Corridors pull the hold-up closer; open floors keep the authored standoff.
   Vec2 towardMem=distance>.001f?normalized(remembered-pose.position):Vec2{std::sin(pose.yaw),std::cos(pose.yaw)};
   Vec2 side{-towardMem.y,towardMem.x};float room=get("plan_room")*.0001f;
   if(!m_aiDecisionScheduling||get("plan_due")||!get("room_ready")){room=std::max(guardLateralClearance(level,actor,pose,side),guardLateralClearance(level,actor,pose,side*(-1.f)));put("plan_room",int(std::round(room*10000)));put("room_ready",1);}
   if(room<.85f)stop=std::min(stop,1.35f);else if(room>2.2f)stop=std::max(stop,config.attackRange*std::min(1.f,profile.advanceFraction+.12f));
   if(config.squad&&visible&&selected.valid()){
    const auto resolve=squadResolve(ctx,m_friendlyActors,damage);
    stop=resolve.holdDistance(config.role,config.attackRange,stop);
    if(config.role==GuardSquadRole::Medic&&get("support_used")<guardRoleProfile(config.role).treatments)
     stop=std::max(stop,config.attackRange*.95f);
   }
   wantsMove=std::hypot(distance,pose.z-goalZ)>stop;face(remembered);
   float minimum=profile.minimumDistance;
   if(config.squad&&config.role!=GuardSquadRole::Rusher&&selected.kind==ShotKind::Player)
    minimum=std::max(minimum,std::min(config.role==GuardSquadRole::Medic?5.f:3.5f,config.attackRange*.6f));
   if(visible&&minimum>0&&distance<minimum){auto away=normalized(pose.position-remembered);goal=pose.position+away*(minimum-distance+.35f);goalZ=pose.z;wantsMove=true;put("guard_cover",0);put("guard_cover_wait",0);}
   else if(visible&&!wantsMove){Point3 aim{target.position.x,target.position.y,target.feet+target.height*.6f};guardReposition(level,actor,track,pose,aim,ms,goal,goalZ,wantsMove);}
   else{put("guard_cover",0);put("guard_cover_wait",0);}
  }
  else if(mode==GuardState::Investigate&&config.armed&&wantsMove&&distance>3.5f&&m_npcNavBudget>0&&!get("guard_locker")){
   // Soft approach: take a Cover node that still closes on the memory instead
   // of sprinting the open span of a room. Live shot matching is Alert work.
   --m_npcNavBudget;const auto&graph=navGraph(level,track.scale);std::vector<std::pair<float,size_t>> posts;posts.reserve(graph.nodes.size());
   for(size_t index=0;index<graph.nodes.size();++index){const auto&node=graph.nodes[index];
    if(node.hint!=ai::NodeHint::Cover||std::fabs(node.feet-pose.z)>.5f)continue;
    float toMem=length(node.position-remembered);if(toMem+.4f>=distance||length(node.position-pose.position)<.35f)continue;
    posts.push_back({toMem+length(node.position-pose.position)*.3f,index});
   }
   // The scoring policy is unchanged. Rank it before collision sweeps so
   // every worse Cover post does not repeat a long hull path each frame.
   std::sort(posts.begin(),posts.end());
   for(auto [score,index]:posts){const auto&node=graph.nodes[index];float end=pose.z;
    if(!friendlyWalkSegment(level,pose.position,pose.z,node.position,track.scale,&end)||std::fabs(end-node.feet)>.35f||guardPositionReserved(actor,node.position,end))continue;
    goal=node.position;goalZ=end;break;
   }
  }
  if(!wantsMove&&!defensiveIntent&&!(mode==GuardState::Alert&&config.armed))face(remembered);
  if(wantsMove&&!defensiveIntent&&friendlyChunkAt(remembered+globalOrigin,level)!=level)guardRoute(level,actor,remembered+globalOrigin,rememberedZ,ms,goal,goalZ);
  else{put("guard_route_next",0);put("guard_route_wait",0);}
  Point3 suppressPoint;bool suppressing=!get("cut_ms")&&!defensiveIntent&&guardSuppressionPoint(actor,suppressPoint);
  if(suppressing){face({suppressPoint.x,suppressPoint.y});wantsMove=false;put("guard_route_next",0);put("guard_route_wait",0);}
  // Reloading and fresh incoming damage justify a short protected pause.
  // Permanent injury does not provide fresh knowledge of a hidden foe: let
  // an unfinished retreat complete, but bound it by the normal investigation
  // deadline so low health cannot preserve an unseen target indefinitely.
  bool pauseInvestigation=defensiveIntent&&transientDefense;
  // A locker to open (he watched the player climb in, or suspects it): he
  // walks straight to its doors, reaches and hauls (Lockers.cpp).
  const int locker=mode==GuardState::Investigate&&!pauseInvestigation?guardAtLocker(level,actor,track,pose,ms,goal,goalZ,wantsMove,!finishingRetreat&&!suppressing):0;
  if(locker==2){mode=GuardState::Alert;goal=pose.position;goalZ=pose.z;wantsMove=false;}
  if(mode==GuardState::Investigate&&!pauseInvestigation&&locker==0){int travel=std::min(8000,get("guard_travel")+ms);put("guard_travel",travel);
   // Arrived where he means to search: lockers at hand may be looked into first (Lockers.cpp).
   const bool arrived=!wantsMove&&!finishingRetreat&&!suppressing;
   if(arrived&&travel<8000&&lockerAtSearch(level,actor)){goal=pose.position;goalZ=pose.z;}
   else if(arrived||travel>=8000){mode=GuardState::Search;put("guard_search",guardSearchMs(actor));put("guard_bearing",int(std::round(std::remainder(pose.yaw,2*kPi)*10000)));put("guard_cover",0);put("guard_cover_mode",0);put("guard_cover_wait",0);wantsMove=false;}}
 }
 if(mode==GuardState::Search){int remaining=std::max(0,get("guard_search")-ms);put("guard_search",remaining);
  // Confirmed foes get a wide sweep. Sound-only searches stay focused on the
  // noise bearing so a rear approach after a distraction remains possible,
  // unless his squad is on Caution and already knows someone is about.
  float sweep=get("guard_confirmed")||guardCaution(actor)?1.2f:.45f;
  // He turns to the sweep rather than being set on it (3 rad/s clears its
  // fastest swing), so Caution starting or ending mid-search widens or narrows
  // the arc without snapping his head, and his eyes, round in one frame.
  float want=get("guard_bearing")*.0001f+std::sin((guardSearchMs(actor)-remaining)*.001f*2.4f)*sweep;
  pose.yaw+=std::clamp(std::remainder(want-pose.yaw,2*kPi),-3.f*dt,3.f*dt);wantsMove=false;
  // Giving up on the player he had puts his squad on Caution.
  if(remaining==0&&get("guard_confirmed")&&get("guard_target_kind")==int(ShotKind::Player))startGuardCaution(actor);
  if(remaining==0){mode=GuardState::Patrol;put("guard_arrived",0);put("guard_pause",0);put("repath",0);put("guard_memory",0);put("guard_confirmed",0);put("guard_recognition",0);put("guard_return",level!=m_friendlyActors[actor].homeLevel);rememberGuardTarget(actor,{});}}
 if(mode!=GuardState::Patrol&&get("choice"))put("choice",0);
 if(mode==GuardState::Patrol&&!get("talking")&&guardPonders(actor,level,pose,ms,goal,goalZ,wantsMove)){if(wantsMove)guardRoute(level,actor,goal+globalOrigin,goalZ,ms,goal,goalZ);}
 else if(mode==GuardState::Patrol&&!get("talking")&&!get("guard_ear_ms")&&guardBurnsGrowth(actor,level,pose,ms,goal,goalZ,wantsMove)){if(wantsMove)guardRoute(level,actor,goal+globalOrigin,goalZ,ms,goal,goalZ);}
 else if(mode==GuardState::Patrol){auto home=chunkOffset(m_friendlyActors[actor].homeLevel)-globalOrigin;const auto&patrol=config.patrol.at(size_t(point));goal=patrol.position+home;goalZ=patrol.z;
  bool arrived=lengthSq(goal-pose.position)<.25f*.25f&&std::fabs(goalZ-pose.z)<.3f;
  if(arrived){put("guard_return",0);int pause=get("guard_pause");if(!get("guard_arrived")){
   put("guard_arrived",1);put("guard_post_yaw",int(std::lround(std::remainder(pose.yaw,2*kPi)*10000)));
   // Multi-point routes skip the spawn freeze when authored keys sit on patrol[0].
   // Single-point holds keep their authored pause for standing posts.
   if(config.patrol.size()>1&&!get("patrol_booted")){pause=0;put("patrol_booted",1);}else pause=patrol.pauseMs;
  }
   // On Caution a post gets 60% of its pause, and a brisker look round.
   pause=std::max(0,pause-(guardCaution(actor)?int(std::lround(ms/.6f)):ms));put("guard_pause",pause);
   // A guard waiting at a post on a route looks over it: it turns to the
   // post's authored bearing and scans slowly either side, rather than
   // freezing along the line it walked in on.
   if(pause>0&&config.patrol.size()>1){float base=std::isfinite(patrol.look)?patrol.look:get("guard_post_yaw")*.0001f,t=(patrol.pauseMs-pause)*.001f;
    float want=base+std::sin(t*1.1f)*.6f*std::min(1.f,t*.8f);pose.yaw+=std::clamp(std::remainder(want-pose.yaw,2*kPi),-2.2f*dt,2.2f*dt);}
   if(pause==0){point=(point+1)%int(config.patrol.size());put("guard_point",point);put("guard_arrived",0);goal=config.patrol[size_t(point)].position+home;goalZ=config.patrol[size_t(point)].z;}
  }wantsMove=(!arrived||!get("guard_arrived"))&&!get("guard_ear_ms"); // stopped dead by a noise, for its beat
  // Spoken to: he stops where he is and turns to the player until it is over.
  if(get("talking")){const Vec2 frame=chunkOffset(m_level)-globalOrigin;auto at=nearestPlayer(pose.position-frame,pose.z).body->pos+frame-pose.position;pose.yaw+=std::clamp(std::remainder(std::atan2(at.x,at.y)-pose.yaw,2*kPi),-4.f*dt,4.f*dt);wantsMove=false;}
  if(wantsMove)guardRoute(level,actor,goal+globalOrigin,goalZ,ms,goal,goalZ);
 }
 if(mode==GuardState::Search||mode==GuardState::Suspicious){put("guard_route_next",0);put("guard_route_wait",0);}
 if(mode!=GuardState::Alert&&!defensiveIntent){put("guard_cover",0);put("guard_cover_wait",0);}
 put("guard_mode",int(mode));
 // Searching or back on his beat he has given the locker up; only the walk
 // straight to its doors ends with him opening it.
 // (A man stopped by a noise for its beat keeps the locker it was.)
 if((mode==GuardState::Search||(mode==GuardState::Patrol&&!get("guard_ear_ms")))&&(get("guard_locker")||get("guard_check")))clearGuardLocker(actor);
 // Anything else he turns to (a fight, a hit) lets go of the handle; back
 // on his beat he may check a locker again.
 if(mode!=GuardState::Investigate&&get("guard_haul"))put("guard_haul",0);
 if(mode==GuardState::Patrol&&get("guard_checked"))put("guard_checked",0);
}
}
