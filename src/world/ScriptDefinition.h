#pragma once
#include "WorldDefinition.h"
#include "../audio/Sound.h"
#include <cstdint>
#include <string_view>
#include <string>
#include <vector>
#include <array>
#include <charconv>
#include <cstring>
#include <limits>
#include <memory>
namespace retro {
struct EntityTraits;
using StateId=std::uint32_t;
constexpr StateId stateId(std::string_view value){StateId hash=2166136261u;for(char c:value){hash^=static_cast<unsigned char>(c);hash*=16777619u;}hash&=0x7fffffu;return hash?hash:1u;}
enum class ObjectiveStatus { Hidden, Active, Complete, Failed };
struct StateValue {StateId id=0;int value=0;};
struct ObjectiveText {StateId id=0;std::string text;};
// What a quest item is called and said to be in the backpack (ITEM_TEXT), and what it weighs in kilograms.
// Named fields make it something a person can use up (Store.cpp): what it does, for how long, and what the company asks for it.
struct ItemText {StateId id=0;std::string name,text;float weight=.1f;
 std::string verb;float health=0,speed=1,stamina=1,seconds=0;bool numb=false,mends=false;int price=0,look=-1;
 int quiet=0;   // a suppressor for the handgun, good for so many rounds (Game::suppressorLeft)
 bool use()const{return health>0||speed>1||stamina>1||numb||mends||quiet>0;}};
// A spatter laid by hand (DECAL): job is the sheet (BloodJob: pool, splat, burst, streak, drip, drops), fluid is
// Fluid (blood, goo, ichor, oil). plane 0 lies on the floor and yaw spins it; plane 1 stands on a wall that faces
// yaw. door >= 0 rides that door's leaf. tinted: rgb multiplies the fluid's own colour; alpha thins it.
struct AuthoredDecal {int job=0,fluid=0,plane=0,door=-1;float x=0,y=0,z=0,size=.3f,yaw=0,alpha=1,r=1,g=1,b=1;bool tinted=false;};
// A saved, trigger-started timeline shared by main and custom campaigns.
struct TimedSequence {
 StateId timerState=0,finishState=0;
 float x1=0,y1=0,x2=24,y2=24,bottom=-100,top=100;
 int durationMs=30000,finishAtMs=16000,soundIntervalMs=1800,soundUntilMs=16000;
 Sound tickSound=Sound::Metal1;float gain=.5f,pitch=.65f;
 bool loop=false;
 int sightActor=-1;float sightDistance=30;
 // Where the tick plays. Unset (x<0) plays it at the trigger box's centre or on
 // the actor riding this timer; a sequence started only by script needs it.
 Vec2 soundAt{-1,-1};float soundZ=std::numeric_limits<float>::quiet_NaN();
};
struct QuestItemStack {StateId id=0;int count=0;};
// Shared, saved actor and machinery timelines. Keys use absolute map elevation.
// Values are saved in custom campaign ACTOR records: append, never reorder.
// Staff (Scientist..LabTech) are civilians like the Worker: each model plays
// the Worker's six baked clips with its own hand anchors.
enum class ActorVisual { Worker, Wasp, Huntsman, Cargo, Cleanup, CleanupEngineer, CleanupSharpshooter, CleanupHeavy, CleanupMedic, CleanupRusher,
 Scientist, SeniorScientist, FemaleScientist, FemaleDoctor, LabTech, Investigator, CleanupIncinerator, CleanupRiot };
constexpr ActorVisual LastActorVisual=ActorVisual::CleanupRiot;
// The Cleanup bodies baked from direct Mixamo motion: 0-5 the squad roles in
// enum order, 6 the company Investigator (long coat, standing clips only), 7 the Incinerator (hired late), 8 the riot guard;
// -1 for anything else.
constexpr int cleanupActorBody(ActorVisual visual){return visual==ActorVisual::Investigator?6:visual==ActorVisual::CleanupIncinerator?7:visual==ActorVisual::CleanupRiot?8:int(visual)>=int(ActorVisual::Cleanup)&&int(visual)<=int(ActorVisual::CleanupRusher)?int(visual)-int(ActorVisual::Cleanup):-1;}
constexpr bool cleanupActorVisual(ActorVisual visual){return cleanupActorBody(visual)>=0;}
// 0 for the Worker, 1-5 for the staff models, -1 for anything else.
constexpr int civilianActorBody(ActorVisual visual){return visual==ActorVisual::Worker?0:int(visual)>=int(ActorVisual::Scientist)&&int(visual)<=int(ActorVisual::LabTech)?int(visual)-int(ActorVisual::Scientist)+1:-1;}
constexpr bool civilianActorVisual(ActorVisual visual){return civilianActorBody(visual)>=0;}
constexpr bool humanActorVisual(ActorVisual visual){return civilianActorVisual(visual)||cleanupActorVisual(visual);}
// The highest clip an authored pose key may name. The Investigator adds four
// scripted takes to the shared six: 6 radio, 7 reading, 8 pointing, 9 directing.
constexpr int lastActorClip(ActorVisual visual){return visual==ActorVisual::Investigator?9:humanActorVisual(visual)?5:4;}
struct ActorKey {int timeMs=0;Vec2 position{};float z=0,yaw=0;int clip=0;float phase=0;int lookAtActor=-1;};
enum class ActorAiMode { Scripted, Civilian, Escort, Guard=3 };
// Wary: a squad holding a truce. It fights only what fights everyone (the
// creatures); nobody else is its enemy until the truce breaks.
enum class AiFaction { Unspecified, Player, Facility, Creature, Raider, Neutral, Wary };
// A squad's stance toward the player, read from its stance state (ActorAiConfig::stance).
// Declared keeps the authored faction; the others override it while they hold.
enum class SquadStance { Declared, Hostile, Truce, Ally };
enum class GuardSquadRole { Default, Assault, Engineer, Sharpshooter, Heavy, Medic, Rusher, Incinerator };
constexpr GuardSquadRole LastGuardRole=GuardSquadRole::Incinerator;
inline AiFaction actorFaction(const struct ActorTrack& track);
inline bool factionsHostile(AiFaction a,AiFaction b){
 if(a==b||a==AiFaction::Neutral||b==AiFaction::Neutral)return false;
 if(a==AiFaction::Wary||b==AiFaction::Wary)return a==AiFaction::Creature||b==AiFaction::Creature;
 if(a==AiFaction::Player||a==AiFaction::Facility)return b==AiFaction::Creature||b==AiFaction::Raider;
 return a==AiFaction::Creature||a==AiFaction::Raider;
}
// What a body flees from: whoever is hostile to it, and for a neutral (a summoned
// bystander, a neutral animal) anything that fights all comers.
inline bool factionThreatens(AiFaction self,AiFaction other){
 return factionsHostile(self,other)||(self==AiFaction::Neutral&&(other==AiFaction::Creature||other==AiFaction::Raider));
}
// look: the bearing a guard faces while paused at this post (yaw radians).
// Unset (NaN), it keeps the bearing it arrived on. Either way a guard on a
// multi-point route scans slowly either side of it while it waits.
struct ActorPatrolPoint {Vec2 position{};float z=0;int pauseMs=1000;float look=std::numeric_limits<float>::quiet_NaN();};
struct ActorAiConfig {
 ActorAiMode mode=ActorAiMode::Scripted;StateId enableState=0;float speed=1.4f,followDistance=2.f,dangerRange=6.f;
 float sightRange=11,sightDot=.65f;int recognitionMs=600,searchMs=4000;StateId alertState=0;
 std::vector<ActorPatrolPoint> patrol;
 bool armed=false;int aimMs=650,recoveryMs=1000;float attackRange=9,attackDamage=18;
 AiFaction faction=AiFaction::Unspecified;StateId squad=0;
 // A state holding this actor's SquadStance (shared by the squad); 0: the faction is fixed.
 StateId stance=0;float riseSeconds=-1;   // knocked over, how long he lies there (-1: as long as it takes; 0: he stays down)

 bool suppress=false;int grenades=0;
 GuardSquadRole role=GuardSquadRole::Default;
 int weapon=1;   // 1 the shotgun, 2 a handgun, 3 a flamethrower (game/Flame.cpp)
 // A handgun carrier whose pistol falls to the floor when he goes down (dead
 // or knocked out), for the player to take. Off unless authored.
 bool dropsSidearm=false;
};
// A flamethrower goes with the job, unless somebody wrote him a pistol. It reaches as far as it reaches, whatever the map says.
constexpr bool guardFlamer(const ActorAiConfig& ai){return ai.weapon==3||(ai.role==GuardSquadRole::Incinerator&&ai.weapon!=2);}
constexpr float FlamerReach=5.2f;
struct ActorTrack {
 StateId timerState=0;ActorVisual visual=ActorVisual::Worker;
 float scale=1.7f;bool loop=false,tool=false;std::vector<ActorKey> keys;
 bool platform=false;Vec2 footprint{1,1};float thickness=.2f;
 float suspensionTop=-999;
 StateId damageState=0,deadState=0;int health=0;
 std::vector<ActorKey> idleKeys;int idleUntilMs=0,approachUntilMs=0;
 ActorAiConfig ai{};
 // Voice bank role (NpcVoiceCatalog); 0 picks it from the visual.
 int voice=0;
 // The dialogue node E opens on this actor (Map::dialogue); 0: nothing to say.
 StateId talk=0;
 // Map format 2 overrides (EntityTraits.h): the played map has them applied.
 std::shared_ptr<const EntityTraits> traits;
};
// Dialogue: a line from the speaker and the player's replies. A reply shows
// while `require` holds at least requireValue and `hide` is unset; picking it
// sets its states, may change the speaker's squad stance and goes to `next`
// (0 ends the conversation). `voice` names a voiced take (NpcVoiceClip::line).
struct DialogueReply {
 std::string text;StateId next=0,require=0,hide=0;int requireValue=1;
 std::vector<std::pair<StateId,int>> sets;int stance=-1;
};
struct DialogueNode {StateId id=0;std::string speaker,line,voice;std::vector<DialogueReply> replies;};
inline AiFaction actorFaction(const ActorTrack& track){
 if(track.ai.faction!=AiFaction::Unspecified)return track.ai.faction;
 if(track.ai.mode==ActorAiMode::Guard)return AiFaction::Raider;
 if(track.visual==ActorVisual::Wasp||track.visual==ActorVisual::Huntsman)return AiFaction::Creature;
 return humanActorVisual(track.visual)?AiFaction::Facility:AiFaction::Neutral;
}
// Plates and a vest. All the squad bodies wear them, and the Incinerator has a fire suit on top; the Investigator has a nice coat, which stops rain.
constexpr bool armoredActorVisual(ActorVisual visual){const int body=cleanupActorBody(visual);return body>=0&&body!=6;}
// Somebody in armour who is out to get you takes twice the killing. `worn` is ACTOR armor=: 1 yes, 0 no, -1 whatever he is dressed in,
// and then only on the other side: nobody asked for bulletproof friends.
constexpr int ArmorHealth=2;
inline bool actorArmored(const ActorTrack& track,int worn=-1){
 if(worn>=0)return worn>0;
 const AiFaction side=actorFaction(track);return armoredActorVisual(track.visual)&&(side==AiFaction::Raider||side==AiFaction::Wary);
}
struct SequenceCue {
 StateId timerState=0;int timeMs=0;Sound sound=Sound::Metal1;
 Vec2 position{};float gain=1,pitch=1;std::string caption;float z=std::numeric_limits<float>::quiet_NaN();
 // How far the AI hears it (0: as its sound class allows); a bell or a horn
 // meant to pull a guard over carries further than a door would.
 float aiRadius=0;
 // A voiced take (NpcVoiceClip::line) said from the cue's position as it fires:
 // radio orders, announcements. The caption stays the words on screen.
 std::string voice;
};
struct ActorPose {Vec2 position{};float z=0,yaw=0;int clip=0;float phase=0;int lookAtActor=-1;};
inline StateId actorTrackState(StateId timer,size_t index,std::string_view field){return stateId("actor_track/"+std::to_string(timer)+"/"+std::to_string(index)+"/"+std::string(field));}
inline StateId actorPositionState(StateId dead,int axis){return stateId("actor_position/"+std::to_string(dead)+"/"+std::to_string(axis));}
inline StateId actorAiState(int level,size_t actor,StateId timer,std::string_view field){
 // Pure IDs only: neither cache retains Game pointers, state values or views
 // into caller-owned text. Validate complete suffix bytes even at one address.
 struct Prefix {size_t actor=0;int level=0;StateId timer=0,hash=0;bool ready=false;};
 static thread_local std::array<Prefix,128> prefixes{};
 uint32_t slot=uint32_t(actor)*0x9e3779b9u^uint32_t(level)*0x85ebca6bu^timer;slot^=slot>>16;
 auto&prefix=prefixes[slot&(prefixes.size()-1)];
 if(!prefix.ready||prefix.actor!=actor||prefix.level!=level||prefix.timer!=timer){
  StateId hash=2166136261u;auto append=[&](std::string_view text){for(unsigned char c:text)hash=(hash^c)*16777619u;};
  auto number=[&](auto value){char buffer[32];auto result=std::to_chars(buffer,buffer+sizeof(buffer),value);append(std::string_view(buffer,size_t(result.ptr-buffer)));};
  append("npc/");number(level);append("/");number(actor);append("/");number(timer);append("/");
  prefix={actor,level,timer,hash,true};
 }
 struct Field {StateId prefix=0,value=0;size_t size=0;std::array<char,48> text{};};
 static thread_local std::array<Field,2048> fields{};
 auto fieldSlot=(reinterpret_cast<std::uintptr_t>(field.data())>>3)^prefix.hash;fieldSlot^=fieldSlot>>16;
 auto&cached=fields[fieldSlot&(fields.size()-1)];
 if(field.size()<=cached.text.size()&&cached.value&&cached.prefix==prefix.hash&&cached.size==field.size()&&
    (field.empty()||std::memcmp(cached.text.data(),field.data(),field.size())==0))return cached.value;
 StateId hash=prefix.hash;for(unsigned char c:field)hash=(hash^c)*16777619u;
 StateId value=hash|0x80000000u; // Preserve every existing serialized state ID.
 if(field.size()<=cached.text.size()){cached.prefix=prefix.hash;cached.value=value;cached.size=field.size();if(!field.empty())std::memcpy(cached.text.data(),field.data(),field.size());}
 return value;
}
ActorPose sampleActor(const ActorTrack& track,int ageMs);
ActorPose sampleActorKeys(const std::vector<ActorKey>& keys,int ageMs,bool loop=false);
struct ScriptAction {
 // Lights, Noise and Later are the AI blocks (AiAgent below): Lights drives the lamps in an AI's zone (id the AI,
 // value 0 as authored, 1 flicker, 2 dark, 3 emergency red; amount seconds, 0 until changed again); Noise plays a
 // sound near the player (index 0 behind, 1 ahead, 2 at position; amount gain; value metres the AI hears it, 0 not
 // at all), the way a director hints a monster toward someone or scares them; Later sets state id to value after
 // amount seconds (a delay block); Seal sets state id to value and swings shut, at once, every door on the map that
 // waits on that state and is now locked by it (a lockdown behind the player); Retreat sends one living member of
 // the squad id to position and z, on foot: its engineer if it has one, else whoever is nearest. The spot may lie past
 // the map's edge, on the map next door. Send walks the companion called text to position and z, facing amount, and
 // holds it there; id is 1 while it stands there and 0 once it has been called away (its orders= state).
 enum class Type {SetState,SetObjective,GiveItem,TakeItem,OpenDoor,CloseDoor,ReleaseControl,PlaySound,SpawnEnemy,Shake,Checkpoint,CompleteCampaign,EnterMainCampaign,AddState,ShowMessage,
 Lights,Noise,Later,Seal,Retreat,Send};
 static constexpr int LastType=int(Type::Send);
 Type type=Type::SetState;StateId id=0;int value=0,index=0;CreatureKind enemyKind=CreatureKind::Huntsman;Vec2 position{};float z=-999,amount=0;Sound sound=Sound::Exit;
 std::string text; // ShowMessage: {name} is replaced by that state's value when it fires.
 static constexpr int Info=1; // ShowMessage with this value is an info line (TIP), not a caption.
 std::string voice; // ShowMessage voice=line: the recorded take of that line, from the body the caption names.
 // SpawnEnemy: amount is its awareness; id, when set, makes it a recurring hunter under that name
 // (CreatureSpawn::hunter) and value-1, when above 0, the actor on the map it comes out for.
};
// SCRIPT_REQUIRE: one test of a named state or of a live game value.
struct ScriptCondition {
 // Kills and Remaining count the event's own map. The Squad ones count the squad id of that map's actors: killed by
 // the player, still on their feet, and alive but gone to another map.
 // Props and Worth look at what is lying in the event's own box (the whole map when it is a map event) and belongs to
 // group id: how many, and what it all adds up to. Players counts everyone, PlayersHere whoever is in the box, and the
 // Crew ones who is on their feet, bleeding, or on the floor.
 // Follower is 1 while the companion that answers to name id is up and on the event's map.
 enum class Source {State,Kills,Remaining,Health,Map,SquadKilled,SquadAlive,SquadAway,Props,Worth,Players,PlayersHere,CrewUp,CrewHurt,CrewDown,Follower};
 // These count something in the box, so nobody has to be standing in it.
 // (Asking whether somebody came with you is not counting anything. D4 used to say goodbye from the far side of the room.)
 bool counts()const{return source>=Source::Props&&source!=Source::Follower;}
 enum class Op {Equal,NotEqual,Less,LessEqual,Greater,GreaterEqual};
 Source source=Source::State;StateId id=0;Op op=Op::Equal;int value=1;
};
// An AI placed over a zone of its map (the AI record): it reads the players and writes what it decides as states, so the
// blocks (script events) wire it to everything else; nothing it does is special to a map. Kind 0, the Director, keeps
// a menace gauge (0-100) that climbs while someone is in its zone (by pressure, faster when they are noisy) and falls
// when they leave, and calls a beat (adds 1 to its beat state) after calm seconds once the gauge is high, or after
// peak seconds whatever it reads; a beat lets the menace down by a third. Its states, by its name N: N_tension,
// N_inside (players in the zone), N_beat (beats so far), N_quiet (seconds since the last beat), N_pulse (1 for the one
// frame a beat is called, so a repeating block fires once a beat) and N_mood, its rhythm: 0 until someone first comes
// in, then 2 (a quiet stretch), and each beat turns it, 1 (a fight) then 2 (quiet again). lights: the lamps in its
// zone answer the Lights block.
struct AiAgent {
 enum class Kind {Director};
 StateId id=0;std::string name;Kind kind=Kind::Director;int level=0;
 float x1=0,y1=0,x2=0,y2=0,bottom=-100,top=100;
 float pressure=.5f,calm=25,peak=90;bool lights=true;
 float learns=.5f;   // how fast it learns how the crew gets about (Habits.cpp); 0 never
 StateId tension=0,inside=0,beat=0,quiet=0,pulse=0,mood=0;
 bool contains(float x,float y,float z)const{return x>=x1&&x<=x2&&y>=y1&&y<=y2&&z>=bottom&&z<=top;}
};
struct ScriptEvent {
 // Box fires inside its volume on its own map; Map anywhere on its own map; Campaign on whatever map the player is on.
 enum class Scope {Box,Map,Campaign};
 StateId id=0;int level=0;float x1=0,y1=0,x2=0,y2=0,bottom=-100,top=100;StateId requireState=0;int requireValue=1;bool requireEnemiesClear=false,once=true;
 // rearm: fire once each time the gates become true (latched in the fired list), instead of once ever.
 Scope scope=Scope::Box;bool matchAny=false,rearm=false;std::vector<ScriptCondition> conditions;
 // SCRIPT_TRIGGER players=all (map format 2): ready only when it is ready for every player (in co-op, all of
 // them in the box); players=any, the default, fires for whichever player it is ready for (single player: you).
 bool allPlayers=false;
 std::vector<ScriptAction> actions;
};
}
