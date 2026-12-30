#include "../core/FrameProfile.h"
#include "Game.h"
#include "ai/StateLookupHints.h"
#include "../world/CustomCampaign.h"
#include "../world/CampaignExport.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <utility>
#include <chrono>

namespace retro {
namespace {
template<class T> int findValue(const std::vector<T>& values,StateId id){
 for(int i=0;i<int(values.size());++i)if(values[size_t(i)].id==id)return i;return -1;
}
bool containsEvent(const std::vector<StateId>& values,StateId id){
 return std::find(values.begin(),values.end(),id)!=values.end();
}
}

int Game::state(StateId id)const{auto index=ai::StateLookupHints::lowerBound(m_states,id,m_aiQueryCaching);return index<m_states.size()&&m_states[index].id==id?m_states[index].value:0;}
void Game::setState(StateId id,int value){
 if(!id)return;auto it=m_states.begin()+ai::StateLookupHints::lowerBound(m_states,id,m_aiQueryCaching);perf::count(perf::StateWrites);
 if(it==m_states.end()||it->id!=id){if(value){m_states.insert(it,{id,value});perf::count(perf::StateInserts);}}else if(value)it->value=value;else{m_states.erase(it);perf::count(perf::StateErases);}
}
ObjectiveStatus Game::objective(StateId id)const{int index=findValue(m_objectives,id);return index<0?ObjectiveStatus::Hidden:static_cast<ObjectiveStatus>(m_objectives[size_t(index)].value);}
std::string_view Game::activeObjectiveText()const{
 if(m_customCampaign)for(const auto&map:m_customCampaign->maps)for(const auto&label:map->objectiveTexts)if(objective(label.id)==ObjectiveStatus::Active)return label.text;
 // A campaign chunk written in the custom map format (the Security Office)
 // names its own objectives.
 if(!m_customCampaign&&m_world.m_mapData)for(const auto&label:m_world.m_mapData->objectiveTexts)if(objective(label.id)==ObjectiveStatus::Active)return label.text;
 // Nothing here? Then it is still whatever you were last told, wherever that was. It used to be forgotten in the doorway, and
 // Engineering kept a copy of all its goals in every one of its rooms to get round that.
 if(!m_customCampaign)for(auto o=m_objectives.rbegin();o!=m_objectives.rend();++o)if(o->value==int(ObjectiveStatus::Active))
  for(const auto&chunk:m_chunks)if(const auto&map=chunk.world.m_mapData)for(const auto&label:map->objectiveTexts)if(label.id==o->id)return label.text;
 return {};
}
void Game::setObjective(StateId id,ObjectiveStatus status){if(!id)return;int value=int(status),index=findValue(m_objectives,id);if(index<0){if(status!=ObjectiveStatus::Hidden)m_objectives.push_back({id,value});}else if(status==ObjectiveStatus::Hidden)m_objectives.erase(m_objectives.begin()+index);else{m_objectives[size_t(index)].value=value;if(status==ObjectiveStatus::Active)std::rotate(m_objectives.begin()+index,m_objectives.begin()+index+1,m_objectives.end());}}   // the last one told is the last one in the list
int Game::questItemCount(StateId id)const{int index=findValue(m_questItems,id);return index<0?0:m_questItems[size_t(index)].count;}
bool Game::hasQuestItem(StateId id,int count)const{return count>0&&questItemCount(id)>=count;}
void Game::giveQuestItem(StateId id,int count){if(!id||count<=0)return;int index=findValue(m_questItems,id);if(index<0)m_questItems.push_back({id,std::min(99,count)});else m_questItems[size_t(index)].count=std::min(99,m_questItems[size_t(index)].count+count);}
bool Game::takeQuestItem(StateId id,int count){if(!id||count<=0)return false;int index=findValue(m_questItems,id);if(index<0||m_questItems[size_t(index)].count<count)return false;auto&item=m_questItems[size_t(index)];item.count-=count;if(item.count==0){m_questItems.erase(m_questItems.begin()+index);if(id==Flashlight)setState(stateId("flashlight_on"),0);}return true;}
const char* Game::questItemName(StateId id){
 if(id==ReactorAuthDisk)return "REACTOR AUTH DISK";
 if(id==Flashlight)return "FLASHLIGHT";
 if(id==HandgunItem)return "HANDGUN";
 if(id==MachinePistolItem)return "MAC-11";
 if(id==SniperItem)return "SNIPER RIFLE";
 if(id==stateId("keycard"))return "KEYCARD";
 if(id==stateId("fuse"))return "FUSE";
 if(id==stateId("tool"))return "SERVICE TOOL";
 if(id==stateId("strange_sample"))return "STRANGE SAMPLE";
 if(id==stateId("valve_handle"))return "VALVE HANDLE";
 if(id==stateId("document"))return "DOCUMENT";
 return "QUEST ITEM";
}

void Game::seedScripts(){
 m_scriptEvents.clear();m_signalRuns.clear();m_moverBusy.clear();m_sorting.clear();m_chuteRides.clear();m_machineRuns.clear();m_stockSeen.clear();
 for(int chunk=0;chunk<chunkCount();++chunk)for(auto event:m_chunks[chunk].world.scriptEvents()){
  // The Great Door checkpoint must include the release-dependent seal.
  if constexpr(Chapter2Released){
   if(m_worldId==WorldId::Campaign&&event.id==stateId("ere_great_door_opens")){
    ScriptAction open{};open.type=ScriptAction::Type::SetState;open.id=stateId("chapter2_open");open.value=1;
    event.actions.push_back(open);
   }
  }
  event.level=chunk;m_scriptEvents.push_back(std::move(event));
 }
 seedEntityProperties();
 seedAiAgents();
}
void Game::spawnScriptEnemy(const ScriptAction& action){
 // id names the recurring hunter it is (CreatureSpawn::hunter) and value-1 the actor it comes for.
 auto before=m_enemies.size();CreatureSpawn spawn{action.enemyKind,action.position,action.z};spawn.hunter=action.id;spawn.prey=action.value>0?action.value-1:-1;spawnCreature(spawn,action.amount,true);
 if(m_enemies.size()>before){m_enemies.back().scriptSpawned=true;if(spawn.hunter||spawn.prey>=0)wakeHunter(m_enemies.back());} // Peaceful and developer runs spawn nothing.
}
void Game::spawnCreature(const CreatureSpawn& spawn,float awareness,bool announce){
 if(m_peaceful)return;
 Enemy e{};e.kind=spawn.kind;e.pos=spawn.position;e.home=e.pos;e.lastKnown=e.pos;
 e.hp=e.maxHp=spawn.health>0?spawn.health:creatureTraits(e.kind).health;e.wakeState=spawn.wakeState;e.hunter=spawn.hunter;e.prey=spawn.prey;
 if(creatureTraits(e.kind).dormant&&!e.wakeState)e.wakeState=machineAsleepState(); // it sleeps among the plant until something wakes it
 e.z=spawn.z==-999?m_world.floorHeight(e.pos.x,e.pos.y):spawn.z;e.lastKnownZ=e.homeZ=e.z;e.heading=kPi;
 // One that goes by light is found looking at the nearest one.
 if(creatureTraits(e.kind).lightSight>0){float best=16.f;for(const auto& lamp:m_world.lights()){const Point3 l=lamp.emitter();const Vec2 to=Vec2{l.x,l.y}-e.pos;if(lengthSq(to)<best&&lengthSq(to)>.04f&&lampPower(lamp)>.3f){best=lengthSq(to);e.heading=std::atan2(to.y,to.x);}}}
 e.scale=spawn.scale>0?spawn.scale:1;
 e.awareness=std::max(0.f,awareness);e.state=e.awareness>0?Enemy::State::Investigate:Enemy::State::Idle;
 // Map format 2 (CREATURE faction= ai= display= tint=): the summon traits on an authored creature.
 if(spawn.traits){const auto& t=*spawn.traits;e.traits=spawn.traits;if(t.faction>=0)e.faction=AiFaction(t.faction);
  if(t.order>=0){e.ordered=true;e.order=std::uint8_t(t.order);e.anchor=e.pos;e.anchorZ=e.z;
   const Vec2 ahead{std::clamp(e.pos.x+4*std::cos(e.heading),1.f,float(World::Width)-1),std::clamp(e.pos.y+4*std::sin(e.heading),1.f,float(World::Height)-1)};
   e.patrolTo=ahead;e.patrolToZ=e.z;if((t.order==int(SummonOrder::Hunt)||t.order==int(SummonOrder::Follow))&&!spawn.wakeState)e.wakeState=0;}} // an authored wake state holds
 // An empty suit is laid on the floor. One sent in by a script has already heard you.
 if(e.model()==TransformedHollowed){e.rise=HollowedRise;e.heading=hollowLies(e);if(!announce&&!e.ordered&&!e.wakeState)e.wakeState=machineAsleepState();}
 e.voiceTimer=announce?.25f:.8f+float(m_enemies.size())*.9f;e.idleTimer=e.voiceTimer;m_enemies.push_back(e);
 if(announce){if(e.kind==Enemy::Kind::Brute)sound(Sound::Land,.8f,.7f);else enemySound(m_enemies.back(),0,.55f,.9f);}
}
void Game::executeScriptAction(const ScriptAction& action){
 using T=ScriptAction::Type;
 // An item is the hands of the player who fired the event: another player's goes to them (the Match sends it).
 if(action.type==T::GiveItem||action.type==T::TakeItem)if(const auto* p=playerById(m_scriptPlayer);p&&!p->local){m_scriptFx.push_back({p->id,action});return;}
 // What everyone sees or hears of it goes out too (a co-op host's Match sends m_scriptFx after the frame).
 if(action.type==T::PlaySound||action.type==T::Shake||action.type==T::ReleaseControl||action.type==T::CompleteCampaign)m_scriptFx.push_back({-1,action});
 switch(action.type){
  case ScriptAction::Type::SetState:if(isEntityProperty(action.id))setEntityPropertyInt(action.id,action.value);else setState(action.id,action.value);break;
  case ScriptAction::Type::SetObjective:setObjective(action.id,static_cast<ObjectiveStatus>(std::clamp(action.value,0,3)));break;
  case ScriptAction::Type::GiveItem:
   // The pistol comes loaded and in hand: a full magazine per count.
   if(action.id==HandgunItem){grantHandgun(std::max(1,action.value)*playerWeaponDef(WeaponId::Handgun).cycle.tubeCapacity);equipWeapon(WeaponId::Handgun);m_pickupNotice="HANDGUN / 9MM x "+std::to_string(m_player.pool(WeaponId::Handgun).total);m_pickupNoticeTime=3.f;sound(Sound::Pickup,.6f,.92f);break;}
   // The MAC-11 the same: loaded, a full magazine per count, and drawn.
   if(action.id==SniperItem){grantSniper(std::max(1,action.value)*playerWeaponDef(WeaponId::Sniper).cycle.tubeCapacity);equipWeapon(WeaponId::Sniper);m_pickupNotice="SNIPER RIFLE / .308 x "+std::to_string(m_player.pool(WeaponId::Sniper).total);m_pickupNoticeTime=3.f;sound(Sound::Pickup,.6f,.8f);break;}
   if(action.id==MachinePistolItem){grantMachinePistol(std::max(1,action.value)*playerWeaponDef(WeaponId::MachinePistol).cycle.tubeCapacity);equipWeapon(WeaponId::MachinePistol);m_pickupNotice="MAC-11 / .380 x "+std::to_string(m_player.pool(WeaponId::MachinePistol).total);m_pickupNoticeTime=3.f;sound(Sound::Pickup,.6f,.9f);break;}
   giveQuestItem(action.id,std::max(1,action.value));if(action.id==Flashlight){m_pickupNotice="FLASHLIGHT ACQUIRED / F TO TOGGLE";m_pickupNoticeTime=3.f;sound(Sound::Pickup,.6f);}break;
  case ScriptAction::Type::TakeItem:takeQuestItem(action.id,std::max(1,action.value));break;
  case ScriptAction::Type::OpenDoor:if(action.index>=0&&action.index<int(m_world.doors().size())){auto d=m_world.doors()[size_t(action.index)];m_world.setDoor(action.index,d.open,true);}break;
  case ScriptAction::Type::CloseDoor:if(action.index>=0&&action.index<int(m_world.doors().size())){auto d=m_world.doors()[size_t(action.index)];m_world.setDoor(action.index,d.open,false);}break;
  case ScriptAction::Type::ReleaseControl:m_world.releaseControl();break;
  case ScriptAction::Type::PlaySound:sound(action.sound,action.amount>0?action.amount:1.f);break;
  case ScriptAction::Type::SpawnEnemy:spawnScriptEnemy(action);break;
  case ScriptAction::Type::Shake:m_verticalSpringVelocity-=action.amount;m_damageFlash=std::max(m_damageFlash,std::min(1.f,action.amount*.2f));break;
  case ScriptAction::Type::Checkpoint:saveCheckpoint();break;
  case ScriptAction::Type::CompleteCampaign:m_won=true;break;
  // Deferred: the script pass is still iterating this world's events.
  // (Only a custom world hands off: the prologue is a campaign chunk now.)
  case ScriptAction::Type::EnterMainCampaign:if(m_worldId==WorldId::Custom)m_pendingMainCampaign=true;break;
  case ScriptAction::Type::AddState:if(isEntityProperty(action.id))setEntityPropertyInt(action.id,entityPropertyInt(action.id)+action.value);else setState(action.id,std::clamp(state(action.id)+action.value,-100000,100000));break;
  case ScriptAction::Type::Lights:   // the lamps of that AI's zone (AiAgents.cpp aiLampScale)
   for(const auto& ai:m_aiAgents)if(ai.id==action.id){setState(stateId(ai.name+"_lights"),action.value);
    setState(stateId(ai.name+"_lights_left"),action.amount>0?int(std::lround(action.amount*10.f))+1:0);}
   break;
  case ScriptAction::Type::Noise:{   // a sound near the player it fired for: behind them or ahead, heard by monsters within value metres
   const PlayerView* who=playerById(m_scriptPlayer);const Player& p=who&&who->body?*who->body:m_player;
   const float d=action.index==0?-3.5f:4.5f;Vec2 at=p.pos+Vec2{std::cos(p.angle),std::sin(p.angle)}*d;float z=p.z;
   // 2 where the AI last heard someone, 3 where it hears them most: a monster that hears it goes to look there and
   // finds them, or not, with its own eyes and ears. 4 the corner they hide in most, 5 whoever is furthest from the rest.
   // With nothing remembered yet, no sound.
   if(action.index>=2&&!aiRemembered(action.index,at,z))break;
   SoundEvent e{action.sound,at,action.amount,1,true,22,z+1.2f};e.aiRadius=action.value>0?float(action.value):-1.f;m_sounds.push_back(e);break;}
  case ScriptAction::Type::Later:setState(action.id,action.value);break;   // outside an event (no count to keep), at once
  case ScriptAction::Type::Seal:{   // a lockdown: the state, then every leaf that waits on it and is locked swings shut with a slam
   setState(action.id,action.value);
   for(int i=0;i<int(m_world.doors().size());++i){const auto& d=m_world.doors()[size_t(i)];
    if(d.requireState!=action.id||!doorLocked(d)||d.broken||d.open<.02f)continue;
    m_world.setDoor(i,d.open,false);const Vec2 c=d.centre();SoundEvent e{Sound::LockerBang,c,.9f,.8f,true,16,m_world.floorHeight(c.x,c.y)+d.z+1.1f};e.aiRadius=16;m_sounds.push_back(e);}
   break;}
  case ScriptAction::Type::Retreat:retreatSquad(action);break;
  case ScriptAction::Type::Send:sendFollower(action);break;
  case ScriptAction::Type::ShowMessage:{
   std::string text;
   for(size_t i=0;i<action.text.size();){
    if(auto close=action.text.find('}',i);action.text[i]=='{'&&close!=std::string::npos){text+=std::to_string(state(stateId(std::string_view(action.text).substr(i+1,close-i-1))));i=close+1;}
    else text+=action.text[i++];
   }
   {ScriptAction shown=action;shown.text=text;m_scriptFx.push_back({-1,std::move(shown)});}
   if(action.value==ScriptAction::Info)showInfo(std::move(text),action.amount);else showMessage(std::move(text),action.amount,action.voice);break;
  }
 }
}
void Game::showMessage(std::string text,float seconds,std::string_view voice){
 // A line recorded for the body the caption names ("D4: ...") is spoken from where it stands.
 float spoken=0;
 if(!voice.empty()){Point3 at{m_player.pos.x,m_player.pos.y,m_player.z+1.6f};const auto colon=text.find(':');
  if(colon!=std::string::npos)speakerHead(std::string_view(text).substr(0,colon),at);spoken=speakLine(voice,at);}
 // The words stay up while they are still being said.
 m_pickupNotice=std::move(text);m_pickupNoticeTime=std::max(seconds,spoken>0?spoken+.4f:0.f);
}
// A squad of the event map's own actors, counted for the @squad_ conditions.
int Game::squadCount(int home,StateId squad,ScriptCondition::Source what)const{
 using S=ScriptCondition::Source;int count=0;
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto& npc=m_friendlyActors[i];const auto& t=npc.track();
  if(npc.homeLevel!=home||t.ai.squad!=squad)continue;const bool dead=t.deadState&&state(t.deadState);
  if(what==S::SquadKilled)count+=dead&&state(friendlyKey(i,"killed_by_player"));
  else if(what==S::SquadAlive)count+=!dead&&!npcIncapacitated(i);
  // Away is well through the doorway, so a door shut on it does not shut on them.
  else{const auto p=npc.pose.position;count+=!dead&&npc.level!=home&&std::min({p.x,p.y,24-p.x,24-p.y})>=.8f;}}
 return count;
}
void Game::retreatSquad(const ScriptAction& action){
 // The map the spot is on: the one around it, and of maps stacked over each other the one nearest its height.
 const Vec2 at=chunkOffset(m_level)+action.position;int target=-1;float off=1e9f;
 for(int level=0;level<chunkCount();++level){const auto o=chunkOffset(level);if(at.x<o.x||at.y<o.y||at.x>=o.x+24||at.y>=o.y+24)continue;
  const auto& w=level==m_level?m_world:m_chunks[size_t(level)].world;const float d=std::fabs(w.definition().spawnHeight-action.z);if(d<off){off=d;target=level;}}
 if(target<0)return;
 // The engineer before anyone, then whoever is nearest. Nobody is made invulnerable: they can die on the way, and do.
 int chosen=-1;float best=1e9f;
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto& npc=m_friendlyActors[i];const auto& t=npc.track();
  if(npc.homeLevel!=m_level||t.ai.squad!=action.id||(t.deadState&&state(t.deadState))||npcIncapacitated(i))continue;
  float score=length(chunkOffset(npc.level)+npc.pose.position-at);if(t.ai.role==GuardSquadRole::Engineer)score-=1000;
  if(score<best){best=score;chosen=int(i);}}
 if(chosen<0)return;const size_t who=size_t(chosen);const Vec2 local=at-chunkOffset(target);
 setState(friendlyKey(who,"evac_level"),target+1);setState(friendlyKey(who,"evac_x"),int(std::lround(local.x*1000)));
 setState(friendlyKey(who,"evac_y"),int(std::lround(local.y*1000)));setState(friendlyKey(who,"evac_z"),int(std::lround(action.z*1000)));
 clearGuardSchedule(who);setState(friendlyKey(who,"repath"),0);
}
int Game::scriptValue(const ScriptEvent& event,const ScriptCondition& c,const PlayerView& player)const{
 using S=ScriptCondition::Source;
 switch(c.source){
  case S::State:return isEntityProperty(c.id)?entityPropertyInt(c.id):state(c.id);
  case S::Kills:return event.level==m_level?m_kills:m_chunks[event.level].kills;
  case S::Remaining:return hostilesRemaining(event.level);
  case S::Health:return int(std::ceil(player.body->health));
  case S::Map:return player.level;
  case S::Props:case S::Worth:return propTally(event,c.id,c.source==S::Worth);
  case S::Players:case S::PlayersHere:case S::CrewUp:case S::CrewHurt:case S::CrewDown:return peopleTally(event,c.source);
  case S::Follower:for(const auto& e:m_enemies)if(event.level==m_level&&e.companion()&&e.alive&&!e.sleeping()&&e.traits&&stateId(e.traits->display)==c.id)return 1;return 0;
  case S::SquadKilled:case S::SquadAlive:case S::SquadAway:return squadCount(event.level,c.id,c.source);
 }
 return 0;
}
bool Game::scriptEventReadyFor(const ScriptEvent& event,const PlayerView& player)const{
 using S=ScriptEvent::Scope;
 if(event.scope!=S::Campaign&&event.level!=player.level)return false;
 bool tested=false,any=false,all=true;
 auto test=[&](bool ok){tested=true;any|=ok;all&=ok;};
 if(event.requireState)test(state(event.requireState)==event.requireValue);
 for(const auto&c:event.conditions){
  int v=scriptValue(event,c,player);using O=ScriptCondition::Op;
  test(c.op==O::Equal?v==c.value:c.op==O::NotEqual?v!=c.value:c.op==O::Less?v<c.value:c.op==O::LessEqual?v<=c.value:c.op==O::Greater?v>c.value:v>=c.value);
 }
 if(tested&&!(event.matchAny?any:all))return false;
 if(event.requireEnemiesClear&&hostilesRemaining(event.level)>0)return false;
 if(event.scope!=S::Box)return true;
 // A box that counts what is in it is a scale, not a doorway: nobody has to stand on it.
 for(const auto&c:event.conditions)if(c.counts())return true;
 // The box is in its own map's frame; a body is in the active chunk's.
 Vec2 at=player.body->pos;if(player.level!=m_level)at=at+chunkOffset(m_level)-chunkOffset(player.level);
 const float z=player.body->z;
 return at.x>=event.x1&&at.x<=event.x2&&at.y>=event.y1&&at.y<=event.y2&&z>=event.bottom&&z<=event.top;
}
// Over the players: the first it is ready for (players=any), or every one of them (players=all).
bool Game::scriptEventReady(const ScriptEvent& event,int* who)const{
 bool any=false,all=true;int first=-1;
 const auto& all_=players();
 for(const auto& p:all_){if(!p.alive()&&all_.size()>1)continue;   // the dead open no doors
  const bool ok=scriptEventReadyFor(event,p);if(ok&&first<0)first=p.id;any|=ok;all&=ok;
  if(event.allPlayers?!all:any)break;}
 if(who)*who=first<0?0:first;
 return event.allPlayers?all&&first>=0:any;
}
void Game::updateScripts(float dt){
 if(!m_foreignFrame)m_scriptFx.clear();   // (another map's frame adds to what the host's own frame queued)
 if(m_netScriptsOff)return;   // a multiplayer guest: scripted sequences run on the host alone
 updateSignals(dt);if(!m_foreignFrame){updateAiAgents(dt);updateSkinbotRoam(dt);}updateSkinbot(dt);
 for(const auto&event:m_scriptEvents){
  if(!event.id)continue;
  // A co-op host with players on several maps: a map's events run in that map's frame (ForeignChunks.cpp).
  if(!m_netForeign.empty()){const bool mapped=event.scope!=ScriptEvent::Scope::Campaign;
   if(m_foreignFrame?!(mapped&&event.level==m_level):(mapped&&size_t(event.level)<m_netForeign.size()&&m_netForeign[size_t(event.level)]))continue;}
  bool latched=(event.once||event.rearm)&&containsEvent(m_firedEvents,event.id);
  if(event.once&&latched)continue;
  int who=0;bool ready=scriptEventReady(event,&who);
  // A rearming event stays latched while its gates hold and re-arms once they fail,
  // so it fires once per entry (or each time its states line up), not every frame.
  if(event.rearm&&latched&&!ready){m_firedEvents.erase(std::find(m_firedEvents.begin(),m_firedEvents.end(),event.id));continue;}
  if(!ready||latched)continue;
  if(event.once||event.rearm)m_firedEvents.push_back(event.id);
  if(m_scriptTrace)m_scriptTrace(event.id,-1);
  // A checkpoint is written after the event's other actions, wherever it is
  // listed: a save taken first would latch a once-event with its states unset,
  // and loading it would lose what the event does (76's blackout did that).
  bool checkpoint=false;m_scriptPlayer=who;
  for(size_t i=0;i<event.actions.size();++i){const auto& action=event.actions[i];if(action.type==ScriptAction::Type::Checkpoint){checkpoint=true;continue;}
   // A Later block starts its count (tenths of a second, plus one: 1 is due) in its own saved state; AiAgents.cpp counts it down.
   if(action.type==ScriptAction::Type::Later){setState(laterKey(event.id,i),int(std::lround(action.amount*10.f))+1);continue;}
   executeScriptAction(action);if(m_scriptTrace)m_scriptTrace(event.id,int(i));}
  m_scriptPlayer=0;
  if(checkpoint)saveCheckpoint();
 }
}
bool Game::hazardActive(const Hazard& h)const{
 bool enabled=!h.enabledFlag||state(h.enabledFlag)==h.enabledValue;if(h.invertFlag)enabled=!enabled;
 return enabled&&(h.period<=0||std::fmod(m_elapsed+h.phase,h.period)<h.onTime);
}
float Game::compactorHeight(const Compactor& c)const{
 if(state(c.stopState))return c.raised;
 float t=std::fmod(m_elapsed,c.period)/c.period;
 float stroke=t<.35f?0:t<.5f?(t-.35f)/.15f:t<.63f?1:t<.8f?1-(t-.63f)/.17f:0;
 return c.raised+(c.bed+.12f-c.raised)*stroke;
}
void Game::updateHazards(float dt){
 m_hazardSoundTimer=std::max(0.f,m_hazardSoundTimer-dt);float damage=0;Hazard::Kind loudest=Hazard::Kind::Toxic;
 for(const auto&hazard:m_world.hazards()){
  if(!hazardActive(hazard))continue;
  if(hazard.period>0&&std::fmod(m_elapsed+hazard.phase,hazard.period)<dt)
   m_sounds.push_back({Sound::Machine,{(hazard.x1+hazard.x2)*.5f,(hazard.y1+hazard.y2)*.5f},.25f,1.3f,true,17,(hazard.bottom+hazard.top)*.5f});
  if(m_player.pos.x<hazard.x1||m_player.pos.x>hazard.x2||m_player.pos.y<hazard.y1||m_player.pos.y>hazard.y2)continue;
  if(m_player.z+m_player.hullHeight()<hazard.bottom||m_player.z>hazard.top)continue;
  damage+=std::max(0.f,hazard.damagePerSecond)*dt;loudest=hazard.kind;
 }
 for(const auto& c:m_world.compactors()){
  float height=compactorHeight(c);
  auto inside=[&](Vec2 p){return p.x>c.x1+.1f&&p.x<c.x2-.1f&&p.y>c.y1&&p.y<c.y2;};
  bool running=!state(c.stopState);
  if(running&&inside(m_player.pos)&&m_player.z<c.bed+.25f)tryMove({0,dt*.55f});
  if(inside(m_player.pos)&&m_player.z<height&&m_player.z+m_player.hullHeight()>height){damage+=100*dt;loudest=Hazard::Kind::Crusher;}
  for(auto& e:m_enemies)if(e.alive&&inside(e.pos)){
   if(running&&e.z<c.bed+.25f)e.pos.y+=dt*.55f;
   if(e.bodyTop()>height&&e.bodyBottom()<height){e.hp-=300*dt;e.painFlash=1;if(e.hunter&&e.hp<=1){e.hp=1;continue;}if(e.hp<=0){e.deathSurface=e.surfaceMode;++e.deathSerial;e.deathPush={};e.deathBlast=false;e.alive=false;e.deathTime=0;e.windup=0;e.surfaceMode=0;e.stalkMode=Enemy::StalkMode::Watch;e.stalkTimer=0;++m_kills;enemySound(e,2);}}
  }
  for(int i=int(m_clutter.size())-1;i>=0;--i){auto& item=m_clutter[i];if(item.broken||!inside(item.pos)||i==m_heldClutter)continue;
   if(running&&item.z<c.bed+.3f){item.sleeping=false;item.velocity.y+=dt*2.f;}
   if(height<c.bed+.3f&&item.z<c.bed+.35f){m_sounds.push_back({Sound::JunkMetal,item.pos,.4f,.7f,true,17,item.z+item.height()*.5f});if(item.model>=0&&item.authored)breakClutter(m_level,size_t(i),{0,0,-1});else{m_clutter.erase(m_clutter.begin()+i);if(m_heldClutter>i)--m_heldClutter;}}
  }
 }
 if(damage<=0||m_god)return;if(!numbs(m_netSlot,damage))m_player.health=std::max(0.f,m_player.health-damage);m_damageFlash=std::max(m_damageFlash,.35f);
 if(m_hazardSoundTimer<=0){sound(loudest==Hazard::Kind::Crusher||loudest==Hazard::Kind::FallingDebris?Sound::JunkMetal:Sound::Hurt,.55f,loudest==Hazard::Kind::Anomaly?.72f:1.f);m_hazardSoundTimer=.35f;}
}

bool Game::testFlashlight(){
 Game game;InputState key{};key.flashlight=true;game.update(key,.01f);if(game.hasFlashlight()||game.flashlightOn())return false;
 game.update({},.01f);game.giveQuestItem(Flashlight);game.update(key,.01f);if(!game.flashlightOn())return false;
 game.update(key,.01f);if(!game.flashlightOn())return false;game.update({},.01f);game.update(key,.01f);if(game.flashlightOn())return false;
 game.setState(stateId("flashlight_on"),1);if(!game.takeQuestItem(Flashlight)||game.flashlightOn())return false;
 game.giveQuestItem(Flashlight);game.setState(stateId("flashlight_on"),1);Game restored;
 if(!restored.decodeSave(game.encodeSave())||!restored.hasFlashlight()||!restored.flashlightOn())return false;
 restored.update({},.01f);InputState menu{};menu.escape=true;restored.update(menu,.01f);restored.update(key,.01f);
 if(!restored.flashlightOn())return false;
 restored.update(menu,.01f);restored.update(key,.01f);
 if(restored.flashlightOn())return false;
 restored.update({},.01f);menu={};menu.inventory=true;restored.update(menu,.01f);restored.update(key,.01f);
 return !restored.flashlightOn();
}

// Switchable lamps, true darkness and the torch jam, end to end from the
// custom-campaign records through validation to the per-frame values the
// renderers read. The rendered evidence is --darkness-test (main.cpp).
bool Game::testDarkness(){
 std::ofstream report("darkness-test.txt");int failed=0;
 auto check=[&](bool ok,const char*name){failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<name<<'\n';report.flush();return ok;};
 auto record=[](std::initializer_list<std::string> fields){std::string line;for(const auto&field:fields){if(!line.empty())line+='|';line+=field;}return line+"\n";};
 const std::string start="--- CUSTOM_CAMPAIGN_DATA_START ---\n",end="--- CUSTOM_CAMPAIGN_DATA_END ---\n";
 std::string base="CAMPAIGN|Darkness fixture|0\nMAP|0|Room|0|0|6.5|12|0|0|3.4|0.3|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int row=0;row<24;++row)base+="ROW|0|0|"+std::to_string(row)+"|"+(row==0||row==23?std::string(24,'#'):"#"+std::string(22,'.')+"#")+"\n";
 // A gated lamp, a timed one, a failing tube and an inverted wall lamp; the
 // west half is dark while test_dark is set (jamming), the east half always (no jam).
 const std::string lamps=record({"LIGHT","0","6","8","3.2","0","0","1.4","10","3400","0","test_lamp","1","0","","","",""})+
  record({"LIGHT","0","18","8","3.2","0","0","1","8","5600","0.3","","","","2","0.5","0.25",""})+
  record({"LIGHT","0","18","16","3.2","0","0","1","8","5600","0.3","","","","","","","0.6"})+
  record({"LIGHT","0","1","16","2","1","0","1.2","6","","","test_lamp","1","1"});
 const std::string zones=record({"DARK","0","1","1","12","23","-10","10","test_dark","1","0","1"})+record({"DARK","0","12","1","23","23","","","","","","0"});
 auto parse=[&](const std::string&records){return loadCustomCampaignText(start+base+records+end,"darkness-fixture.txt");};
 auto rejects=[&](const std::string&records){try{parse(records);return false;}catch(const std::exception&){return true;}};
 std::shared_ptr<const CustomCampaign> campaign;
 try{campaign=parse(lamps+zones);}catch(const std::exception&e){report<<e.what()<<'\n';}
 if(!check(campaign!=nullptr,"LIGHT switching fields and DARK records parse"))return false;
 const auto&map=*campaign->maps[0];
 check(map.lights.size()==4&&map.lights[0].enabledState==stateId("test_lamp")&&map.lights[0].enabledValue==1&&map.lights[1].period==2&&map.lights[1].onTime==.5f&&map.lights[1].phase==.25f&&map.lights[2].flicker==.6f&&map.lights[3].invert&&map.lights[3].mount==WorldLightMount::Wall&&!map.lights[2].enabledState,"Parsed lamps keep state, value, invert, timed window and flicker");
 check(map.darkZones.size()==2&&map.darkZones[0].state==stateId("test_dark")&&map.darkZones[0].jamFlashlight&&map.darkZones[0].x2==12&&!map.darkZones[1].state&&!map.darkZones[1].jamFlashlight&&map.darkZones[1].bottom==-1000,"Parsed dark zones keep their box, gate and jam flag");
 check(rejects(record({"LIGHT","0","6","8","3.2","0","0","1","8","","","","","","","","","1.5"}))&&rejects(record({"LIGHT","0","6","8","3.2","0","0","1","8","","","","","","2","3"}))&&rejects(record({"LIGHT","0","6","8","3.2","0","0","1","8","","","","","","-1","0"}))&&rejects(record({"DARK","0","5","1","4","23"}))&&rejects(record({"DARK","0","1","1","4"}))&&rejects(record({"DARK","0","1","1","4","4","2","1"})),"Parser rejects flicker over 1, on-time past its period, negative periods and empty or inverted dark boxes");
 auto invalid=[&](auto edit){auto copy=std::make_shared<AuthoredMapData>(map);edit(*copy);try{World world(0,copy);return false;}catch(const std::exception&){return true;}};
 check(invalid([](AuthoredMapData&m){m.lights[0].flicker=std::numeric_limits<float>::quiet_NaN();})&&invalid([](AuthoredMapData&m){m.lights[0].period=-1;})&&invalid([](AuthoredMapData&m){m.lights[0].phase=std::numeric_limits<float>::infinity();})&&invalid([](AuthoredMapData&m){m.lights[0].onTime=std::numeric_limits<float>::quiet_NaN();})&&invalid([](AuthoredMapData&m){m.lights[0].kelvin=std::numeric_limits<float>::quiet_NaN();})&&invalid([](AuthoredMapData&m){m.lights[0].tint=std::numeric_limits<float>::infinity();})&&invalid([](AuthoredMapData&m){m.lights[1].onTime=3;})&&invalid([](AuthoredMapData&m){m.lights[2].flicker=1.2f;})&&invalid([](AuthoredMapData&m){m.darkZones[0].x2=m.darkZones[0].x1;})&&invalid([](AuthoredMapData&m){m.darkZones[0].top=std::numeric_limits<float>::infinity();})&&invalid([](AuthoredMapData&m){m.darkZones[1].x1=30;m.darkZones[1].x2=40;}),"Map loading rejects nonfinite or out-of-range switching and degenerate or off-map dark zones");

 Game game(campaign);const auto lights=game.m_world.lights();
 check(lights.size()==4&&lights[0].switchable()&&lights[1].switchable()&&lights[2].switchable()&&lights[3].switchable(),"Every gated, timed, flickering or inverted lamp reports itself switchable");
 check(game.lampPower(lights[0])==0&&game.lampPower(lights[3])==1,"A gated lamp starts off; its inverted twin starts lit");
 game.setState(stateId("test_lamp"),1);
 check(game.lampPower(lights[0])==1&&game.lampPower(lights[3])==0&&game.lampSwitchedOn(lights[0]),"Setting the state swaps them");
 auto at=[&](float t,const WorldLight&lamp){game.m_elapsed=t;return game.lampPower(lamp);};
 check(at(0,lights[1])==1&&at(.2f,lights[1])==1&&at(.3f,lights[1])==0&&at(1.7f,lights[1])==0&&at(1.8f,lights[1])==1&&at(5.8f,lights[1])==1,"A timed lamp lights only inside its on-window (phase shifts it)");
 int off=0,dim=0,on=0,blinks=0,apart=0;float sum=0;bool repeatable=true;std::vector<float> trace;WorldLight twin=lights[2];twin.position.x+=3;
 for(int i=0;i<6000;++i){float p=at(float(i)/60.f,lights[2]);sum+=p;off+=p==0;on+=p==1;dim+=p>0&&p<1;if(!trace.empty())blinks+=(p==0)!=(trace.back()==0);trace.push_back(p);apart+=game.lampPower(twin)!=p;}
 for(int i=0;i<6000;i+=7)repeatable&=at(float(i)/60.f,lights[2])==trace[size_t(i)];
 report<<"flicker .6 over 100 s at 60 Hz: on "<<on<<" dim "<<dim<<" off "<<off<<" mean "<<sum/6000<<" off-transitions "<<blinks<<" frames apart from a moved twin "<<apart<<'\n';
 check(on>3000&&off>150&&dim>150&&blinks>60&&repeatable,"A failing tube is mostly on, with off-blinks and dim holds, identical on every replay");
 check(apart>600,"Two failing tubes never blink in step");

 game.m_elapsed=0;game.giveQuestItem(Flashlight);game.setState(stateId("flashlight_on"),1);game.m_player.pos={6.5f,12};game.update({},.01f);
 check(game.darkness()==0&&game.flashlightOn()&&!game.flashlightJammed(),"An inactive dark zone leaves the room lit and the torch on");
 game.setState(stateId("test_dark"),1);game.update({},.05f);
 check(game.flashlightJam()>0&&game.flashlightJam()<FlashlightJamTime&&game.pickupNotice()=="FLASHLIGHT / FAILING","Entering a jamming zone starts the torch sputter with a caption");
 game.update({},.05f);float early=game.darkness();for(int i=0;i<3;++i)game.update({},.05f);float later=game.darkness();
 int lit=0,out=0;for(int i=0;i<21;++i){game.update({},.05f);(game.flashlightOn()?lit:out)++;}
 report<<"darkness after .1 s "<<early<<", .25 s "<<later<<", then "<<game.darkness()<<"; torch lit "<<lit<<" / out "<<out<<" frames while failing\n";
 check(early>.2f&&early<.5f&&later>.7f&&later<1&&game.darkness()==1,"Entering an active zone ramps to true darkness over about .3 s");
 check(lit>0&&out>0,"The torch flickers while it fails");
 for(int i=0;i<6;++i)game.update({},.05f);
 check(!game.flashlightOn()&&game.flashlightJammed()&&game.pickupNotice()=="FLASHLIGHT / NO POWER","After 1.5 s inside the torch is dead");
 InputState key{};key.flashlight=true;game.update(key,.05f);game.update({},.05f);game.update(key,.05f);game.update({},.05f);
 check(game.state("flashlight_on")==1&&!game.flashlightOn()&&game.pickupNotice()=="FLASHLIGHT / NO POWER","Switching a dead torch back on reports no power");
 {Game restored(campaign);bool decoded=restored.decodeSave(game.encodeSave());
  check(decoded&&restored.darkness()==1&&restored.flashlightJammed()&&restored.lampPower(restored.m_world.lights()[0])==1,"A restored save is dark at once, its torch dead and its lamps as saved");}
 InputState fire{};fire.fire=true;game.update(fire,.01f);float flash=game.muzzleFlash();
 game.update({},.05f);game.update({},.05f);float held=game.muzzleFlash();game.update({},.05f);game.update({},.05f);float tail=game.muzzleFlash();
 for(int i=0;i<3;++i)game.update({},.05f);float gone=game.muzzleFlash();
 report<<"dark muzzle flash at .01 s "<<flash<<", .11 s "<<held<<", .21 s "<<tail<<", .36 s "<<gone<<'\n';
 check(flash>2&&held>0&&tail>0&&tail<.1f&&gone==0,"In darkness a shot flashes brighter and longer, then fades");
 game.setState(stateId("test_dark"),0);game.update({},.05f);
 check(game.flashlightOn()&&game.pickupNotice()=="FLASHLIGHT / ON","Switching the zone off restores the torch at once");
 for(int i=0;i<30;++i)game.update({},.05f);
 check(game.darkness()==0,"Darkness lifts again");
 game.update(fire,.01f);float litFlash=game.muzzleFlash();game.update({},.05f);float litAfter=game.muzzleFlash();
 game.m_shotAge=0;game.m_weaponKick=.1f;float reload=game.muzzleFlash();
 report<<"lit muzzle flash at .01 s "<<litFlash<<", .06 s "<<litAfter<<'\n';
 check(litFlash>.7f&&litFlash<=1&&litAfter==0&&reload==0,"In light the flash keeps its three frames; a finished reload never flashes");
 game.m_player.pos={18,12};game.update({},.05f);for(int i=0;i<8;++i)game.update({},.05f);
 check(game.darkness()==1&&game.flashlightOn(),"An always-dark zone without jam keeps the torch working");
 report<<(failed?"FAILED ":"ALL PASSED ")<<failed<<'\n';return failed==0;
}

bool Game::testSystems(){
 std::ofstream out("systems-test.txt");auto check=[&](bool ok,const char*name){out<<name<<": "<<(ok?"PASS":"FAIL")<<'\n';out.flush();return ok;};
 {Game dense;for(int i=0;i<4096;++i){int index=(i*1543)%4096;dense.setState(StateId(index+1),index+1);}
  dense.setState(4096,0);dense.setState(4000,-7);dense.setState(0,123);
  if(!check(dense.state(4096)==0&&dense.state(4000)==-7&&dense.state(3999)==3999&&dense.state(0)==0,"Large state store supports unordered inserts, updates and removals"))return false;
  using Clock=std::chrono::steady_clock;std::int64_t indexed=0,linear=0;std::uint32_t seed=17;auto start=Clock::now();
  for(int i=0;i<250000;++i){seed=seed*1664525u+1013904223u;indexed+=dense.state((seed>>16)%4096+1);}auto middle=Clock::now();seed=17;
  for(int i=0;i<250000;++i){seed=seed*1664525u+1013904223u;int index=findValue(dense.m_states,(seed>>16)%4096+1);if(index>=0)linear+=dense.m_states[size_t(index)].value;}auto finish=Clock::now();
  out<<"250000 lookups / "<<dense.m_states.size()<<" flags: indexed "<<std::chrono::duration<double,std::milli>(middle-start).count()<<" ms; linear reference "<<std::chrono::duration<double,std::milli>(finish-middle).count()<<" ms\n";
  if(!check(indexed==linear,"Indexed state lookups exactly match the linear reference"))return false;
  const auto expected=dense.m_states;std::reverse(dense.m_states.begin(),dense.m_states.end());Game restored;
  bool exact=restored.decodeSave(dense.encodeSave())&&restored.m_states.size()==expected.size();
  if(exact)for(size_t i=0;i<expected.size();++i)exact&=restored.m_states[i].id==expected[i].id&&restored.m_states[i].value==expected[i].value;
  if(!check(exact&&restored.state(4000)==-7&&restored.state(3999)==3999&&restored.state(4096)==0,"Large unsorted legacy state payload loads and restores indexed lookup"))return false;
 }
 Game game;auto power=stateId("power_restored"),objectiveId=stateId("reach_service_gallery"),fuse=stateId("fuse");
 game.setState(power,2);game.setObjective(objectiveId,ObjectiveStatus::Active);game.giveQuestItem(fuse,2);
 if(!check(game.state(power)==2&&game.objective(objectiveId)==ObjectiveStatus::Active&&game.questItemCount(fuse)==2,"Named state, objective and quest-item stores"))return false;
 if(!check(game.takeQuestItem(fuse)&&game.questItemCount(fuse)==1,"Quest items are counted and consumable"))return false;

 game.m_enemies.clear();game.m_scriptEvents.clear();game.m_firedEvents.clear();game.m_player.pos={3.5f,4.5f};game.m_player.z=0;
 ScriptEvent event;event.id=stateId("test_entry");event.level=0;event.x1=3;event.y1=4;event.x2=4;event.y2=5;
 ScriptAction flag;flag.type=ScriptAction::Type::SetState;flag.id=stateId("freight_gate_open");flag.value=1;event.actions.push_back(flag);
 ScriptAction spawn;spawn.type=ScriptAction::Type::SpawnEnemy;spawn.enemyKind=Enemy::Kind::Wasp;spawn.position={6.5f,4.5f};spawn.amount=4;event.actions.push_back(spawn);
 ScriptAction shake;shake.type=ScriptAction::Type::Shake;shake.amount=.8f;event.actions.push_back(shake);game.m_scriptEvents.push_back(event);
 game.updateScripts(.01f);size_t count=game.m_enemies.size();game.updateScripts(.01f);
 if(!check(game.state("freight_gate_open")==1&&count==1&&game.m_enemies.size()==1&&game.m_enemies[0].awareness>0,"One-shot volume event sets state, spawns an alerted monster and shakes view"))return false;

 Hazard hazard;hazard.kind=Hazard::Kind::Electricity;hazard.x1=3;hazard.y1=4;hazard.x2=4;hazard.y2=5;hazard.bottom=-.1f;hazard.top=1.2f;hazard.damagePerSecond=20;
 hazard.enabledFlag=stateId("hazard_live");game.m_world.m_hazards.push_back(hazard);float health=game.m_player.health;
 game.updateHazards(.5f);if(!check(game.m_player.health==health,"Flag-gated hazard stays off"))return false;
 game.setState(hazard.enabledFlag,1);game.updateHazards(.5f);
 if(!check(std::fabs(game.m_player.health-(health-10))<.01f,"Environmental hazard applies frame-rate-scaled damage"))return false;

 ScriptAction finish;finish.type=ScriptAction::Type::CompleteCampaign;game.executeScriptAction(finish);
 return check(game.won(),"Campaign completion is explicit, not tied to the highest compiled chunk");
}

// Custom-campaign scripting (1.2.2): SCRIPT_REQUIRE gates with comparisons and live
// values, SCRIPT_TRIGGER scopes (box / map / campaign), all-or-any matching,
// rearming events, and the ADD / TAKE / MESSAGE actions, from file text to play.
bool Game::testScripting(){
 std::ofstream report("scripting-test.txt");int failed=0;
 auto check=[&](bool ok,const char*name){failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<name<<'\n';report.flush();return ok;};
 const std::string start="--- CUSTOM_CAMPAIGN_DATA_START ---\n",end="--- CUSTOM_CAMPAIGN_DATA_END ---\n";
 std::string base="CAMPAIGN|Scripting fixture|0\n";
 for(int map=0;map<2;++map){
  base+="MAP|"+std::to_string(map)+"|Room "+std::to_string(map)+"|"+std::to_string(map*24)+"|0|6|6|0|0|3.4|0.3|industrial_night|0|0|0|0|0\nLAYER|"+std::to_string(map)+"|0|Floor|0|0\n";
  for(int row=0;row<24;++row)base+="ROW|"+std::to_string(map)+"|0|"+std::to_string(row)+"|"+(row==0||row==23?std::string(24,'#'):"#"+std::string(22,'.')+"#")+"\n";
 }
 const std::string script=
  "OBJECTIVE_TEXT|0|obj_crystals|Collect three crystals\n"
  "SCRIPT_EVENT|0|pad_a|2|2|3|3|-10|10||1|0\nSCRIPT_ACTION|0|pad_a|ADD|crystals|1\nSCRIPT_ACTION|0|pad_a|MESSAGE|CRYSTALS {crystals} / 3|2\n"
  "SCRIPT_EVENT|0|pad_b|5|2|6|3|-10|10||1|0\nSCRIPT_ACTION|0|pad_b|ADD|crystals|1\n"
  "SCRIPT_EVENT|0|pad_c|8|2|9|3|-10|10||1|0\nSCRIPT_ACTION|0|pad_c|ADD|crystals|1\nSCRIPT_ACTION|0|pad_c|TAKE|keycard|1\n"
  "SCRIPT_EVENT|0|vault|1|1|23|23|-10|10|lever|1|0\nSCRIPT_REQUIRE|0|vault|crystals|>=|3\nSCRIPT_TRIGGER|0|vault|map|all|0\nSCRIPT_ACTION|0|vault|STATE|vault_open|1\n"
  "SCRIPT_EVENT|0|either|1|1|23|23|-10|10||1|0\nSCRIPT_REQUIRE|0|either|alpha|=|1\nSCRIPT_REQUIRE|0|either|beta|!=|0\nSCRIPT_TRIGGER|0|either|map|any|0\nSCRIPT_ACTION|0|either|ADD|either_count|1\n"
  "SCRIPT_EVENT|0|door_mat|12|12|13|13|-10|10||1|0\nSCRIPT_TRIGGER|0|door_mat|box|all|1\nSCRIPT_ACTION|0|door_mat|ADD|mat_steps|1\n"
  "SCRIPT_EVENT|0|healthy|1|1|23|23|-10|10||1|0\nSCRIPT_REQUIRE|0|healthy|@health|>|50\nSCRIPT_REQUIRE|0|healthy|@remaining|=|0\nSCRIPT_REQUIRE|0|healthy|@map|=|0\nSCRIPT_TRIGGER|0|healthy|map|all|1\nSCRIPT_ACTION|0|healthy|ADD|calm|1\n"
  "SCRIPT_EVENT|1|remote|1|1|23|23|-10|10|vault_open|1|0\nSCRIPT_REQUIRE|1|remote|@kills|=|0\nSCRIPT_TRIGGER|1|remote|campaign|all|0\nSCRIPT_ACTION|1|remote|OBJECTIVE|obj_crystals|2\n"
  "SCRIPT_EVENT|1|local|1|1|23|23|-10|10|vault_open|1|0\nSCRIPT_TRIGGER|1|local|map|all|0\nSCRIPT_ACTION|1|local|STATE|local_fired|1\n";
 auto parse=[&](const std::string&records){return loadCustomCampaignText(start+base+records+end,"scripting-fixture.txt");};
 auto rejects=[&](const std::string&records){try{parse(records);return false;}catch(const std::exception&e){report<<"  rejected: "<<e.what()<<'\n';return true;}};
 std::shared_ptr<const CustomCampaign> campaign;
 try{campaign=parse(script);}catch(const std::exception&e){report<<e.what()<<'\n';}
 if(!check(campaign!=nullptr,"SCRIPT_REQUIRE, SCRIPT_TRIGGER, ADD, TAKE and MESSAGE parse"))return false;
 const auto&events=campaign->maps[0]->scriptEvents;auto find=[&](const char*id){for(const auto&e:events)if(e.id==stateId(id))return &e;return (const ScriptEvent*)nullptr;};
 check(find("vault")&&find("vault")->conditions.size()==1&&find("vault")->conditions[0].op==ScriptCondition::Op::GreaterEqual&&find("vault")->scope==ScriptEvent::Scope::Map&&find("either")->matchAny&&find("door_mat")->rearm&&!find("door_mat")->once&&find("pad_a")->once&&find("pad_a")->scope==ScriptEvent::Scope::Box,"Parsed events keep their gates, scope, match mode and repeat flag");
 const std::string one="SCRIPT_EVENT|0|e|1|1|2|2|-10|10||1|0\n";
 std::string nine=one;for(int i=0;i<9;++i)nine+="SCRIPT_REQUIRE|0|e|s"+std::to_string(i)+"|=|1\n";
 check(rejects(one+"SCRIPT_REQUIRE|0|e|a|=>|1\n")&&rejects(one+"SCRIPT_REQUIRE|0|e|@bogus|=|1\n")&&rejects(one+"SCRIPT_REQUIRE|0|missing|a|=|1\n")&&rejects(one+"SCRIPT_REQUIRE|0|e|a|=\n")&&rejects(nine)
  &&rejects(one+"SCRIPT_TRIGGER|0|e|room|all|0\n")&&rejects(one+"SCRIPT_TRIGGER|0|e|map|some|0\n")&&rejects(one+"SCRIPT_TRIGGER|0|e|map|all|2\n")
  &&rejects(one+"SCRIPT_ACTION|0|e|ADD|a|0\n")&&rejects(one+"SCRIPT_ACTION|0|e|TAKE|a|0\n")&&rejects(one+"SCRIPT_ACTION|0|e|MESSAGE||2\n")&&rejects(one+"SCRIPT_ACTION|0|e|MESSAGE|hi|30\n"),
  "Parser rejects bad comparisons, unknown live values, undeclared events, more than 8 gates, bad scopes or modes, zero amounts and bad captions");

 Game game(campaign);game.m_player.pos={6.5f,6.5f};game.m_player.z=0;game.m_player.health=100;
 game.updateScripts(.01f);
 check(game.state("calm")==1&&game.state("crystals")==0&&game.state("either_count")==0,"Map-wide gates on live values fire at once; nothing else does");
 game.giveQuestItem(stateId("keycard"),2);
 game.m_player.pos={2.5f,2.5f};game.updateScripts(.01f);game.updateScripts(.01f);
 check(game.state("crystals")==1&&game.pickupNotice()=="CRYSTALS 1 / 3","ADD counts once per one-shot event and MESSAGE shows the live count");
 game.m_player.pos={5.5f,2.5f};game.updateScripts(.01f);game.m_player.pos={8.5f,2.5f};game.updateScripts(.01f);
 check(game.state("crystals")==3&&game.questItemCount(stateId("keycard"))==1&&game.state("vault_open")==0,"Three pads make three; TAKE removes one item; the vault still waits for its lever");
 game.setState(stateId("lever"),1);game.updateScripts(.01f);
 check(game.state("vault_open")==1,"An event fires once its classic gate and every SCRIPT_REQUIRE hold (AND)");
 check(game.objective(stateId("obj_crystals"))==ObjectiveStatus::Complete&&game.state("local_fired")==0,"A campaign-scope event on another map fires here; a map-scope one waits for its map");
 game.setState(stateId("beta"),4);game.updateScripts(.01f);game.updateScripts(.01f);
 check(game.state("either_count")==1,"An any-match event fires when one gate of several holds, and only once");
 game.m_player.pos={12.5f,12.5f};game.updateScripts(.01f);game.updateScripts(.01f);
 game.m_player.pos={15.5f,15.5f};game.updateScripts(.01f);game.m_player.pos={12.5f,12.5f};game.updateScripts(.01f);
 check(game.state("mat_steps")==2,"A repeating box event fires on each entry, not each frame");
 game.m_player.health=40;game.updateScripts(.01f);game.m_player.health=90;game.updateScripts(.01f);game.updateScripts(.01f);
 check(game.state("calm")==2,"A repeating gate re-arms when a live value fails and fires again when it holds");
 for(int i=0;i<4;++i){ScriptAction add;add.type=ScriptAction::Type::AddState;add.id=stateId("big");add.value=60000;game.executeScriptAction(add);}
 check(game.state("big")==100000,"ADD clamps to the state range");
 {Game restored(campaign);bool decoded=restored.decodeSave(game.encodeSave());restored.m_player.pos={12.5f,12.5f};restored.m_player.health=90;restored.updateScripts(.01f);
  check(decoded&&restored.state("mat_steps")==2&&restored.state("crystals")==3&&restored.state("calm")==2,"A restored save keeps counters and the repeating latches, so nothing refires");}
 report<<(failed?"FAILED ":"ALL PASSED ")<<failed<<'\n';return failed==0;
}
// --custom-map-smoke=<file>: a campaign as the Custom Maps menu loads it, played
// headless. Each map starts, runs five seconds with no hands on it, then the
// player is carried into every trigger area so the scripted triggers run.
// Gated triggers that never become ready are listed, not failed.
bool Game::customMapSmoke(const std::filesystem::path& file,std::ostream& report){
 auto loaded=loadCustomCampaignFile(file);bool ok=true;constexpr float dt=1.f/60;
 report<<"CAMPAIGN "<<loaded->name<<" / "<<loaded->maps.size()<<" map(s) from "<<file.filename().string()<<'\n';
 for(size_t m=0;m<loaded->maps.size();++m)try{
  auto campaign=std::make_shared<CustomCampaign>(*loaded);campaign->startMap=int(m);
  Game game(campaign);game.m_god=true;game.m_player.health=std::max(game.m_player.health,100.f);
  if(game.m_level!=int(m))throw std::runtime_error("started on map "+std::to_string(game.m_level));
  int frames=0;for(;frames<300;++frames)game.update({},dt);
  auto finite=[&]{return std::isfinite(game.m_player.pos.x)&&std::isfinite(game.m_player.pos.y)&&std::isfinite(game.m_player.z);};
  if(!finite())throw std::runtime_error("player position is not finite after the first frames");
  int fired=0,events=0;std::string waiting;
  // Two passes: a trigger gated on another trigger's switch gets its chance.
  std::vector<StateId> done;
  for(int pass=0;pass<2;++pass)for(size_t e=0;e<game.m_scriptEvents.size();++e){
   const auto ev=game.m_scriptEvents[e];
   if(!ev.id||(ev.scope!=ScriptEvent::Scope::Campaign&&ev.level!=game.m_level)||containsEvent(done,ev.id))continue;
   if(ev.scope==ScriptEvent::Scope::Box){
    Vec2 at{(ev.x1+ev.x2)*.5f,(ev.y1+ev.y2)*.5f};float z=std::clamp(game.m_world.floorHeight(at.x,at.y),ev.bottom,ev.top);
    game.m_player.pos=at;game.m_player.z=z;game.m_player.verticalVelocity=0;
   }
   bool ran=containsEvent(game.m_firedEvents,ev.id);
   for(int f=0;f<30&&!ran;++f){ran=game.scriptEventReady(ev);if(ev.scope==ScriptEvent::Scope::Box){game.m_player.pos={(ev.x1+ev.x2)*.5f,(ev.y1+ev.y2)*.5f};game.m_player.z=std::clamp(game.m_world.floorHeight(game.m_player.pos.x,game.m_player.pos.y),ev.bottom,ev.top);game.m_player.verticalVelocity=0;}game.update({},dt);++frames;}
   ran|=containsEvent(game.m_firedEvents,ev.id);
   if(ran)done.push_back(ev.id);
  }
  for(const auto&ev:game.m_scriptEvents){if(!ev.id||(ev.scope!=ScriptEvent::Scope::Campaign&&ev.level!=game.m_level))continue;++events;if(containsEvent(done,ev.id))++fired;else waiting+=" "+std::to_string(ev.id);}
  for(int f=0;f<60;++f,++frames)game.update({},dt);
  if(!finite())throw std::runtime_error("player position is not finite after the triggers");
  report<<"OK map "<<m<<": "<<frames<<" frames, "<<game.m_friendlyActors.size()<<" people, "<<game.m_enemies.size()<<" creatures, triggers fired "<<fired<<'/'<<events;
  if(!waiting.empty())report<<" (gated, never ready:"<<waiting<<')';
  report<<", switch_1="<<game.state("switch_1")<<" counter="<<game.state("counter")<<'\n';
 }catch(const std::exception&error){ok=false;report<<"ERROR map "<<m<<": "<<error.what()<<'\n';}
 report<<(ok?"PASS":"FAIL")<<'\n';return ok;
}
}
