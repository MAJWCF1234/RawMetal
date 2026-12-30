#pragma once
#include "../../../world/ScriptDefinition.h"
#include <algorithm>
#include <cstdint>
namespace retro {
// Shared guard combat action clocks and squad role profiles. New roles belong
// here as data; new behaviors plug into Mind/Support rather than forking the FSM.
enum class GuardAction {None,Fire,Bash,Reload};
enum GuardActionEvent : unsigned {GuardActionStart=1,GuardActionWork=2,GuardActionChamber=4,GuardActionComplete=8};
constexpr int guardActionDuration(GuardAction action){return action==GuardAction::Fire?220:action==GuardAction::Bash?520:action==GuardAction::Reload?1800:0;}
constexpr unsigned guardActionMask(GuardAction action,int elapsed){
 if(action==GuardAction::None)return 0;
 unsigned mask=GuardActionStart;
 if(elapsed>=(action==GuardAction::Fire?120:action==GuardAction::Bash?300:600))mask|=GuardActionWork;
 if(action==GuardAction::Reload&&elapsed>=1200)mask|=GuardActionChamber;
 if(elapsed>=guardActionDuration(action))mask|=GuardActionComplete;
 return mask;
}
// Persist consumed alongside elapsed. A jump crosses each event exactly once,
// and restoring the same phase never replays an earlier sound or damage event.
inline unsigned consumeGuardAction(GuardAction action,int elapsed,unsigned& consumed){auto passed=guardActionMask(action,elapsed);auto events=passed&~consumed;consumed|=passed;return events;}
inline bool validGuardAction(GuardAction action,int elapsed,unsigned consumed){return int(action)>=0&&int(action)<=3&&elapsed>=0&&elapsed<=guardActionDuration(action)&&consumed==guardActionMask(action,elapsed);}

struct GuardRoleProfile {const char* name;float advanceFraction,minimumDistance;bool flanks,suppresses;int treatments;};
constexpr GuardRoleProfile guardRoleProfile(GuardSquadRole role){
 switch(role){
 case GuardSquadRole::Assault:return {"Assault",.65f,0,true,false,0};
 case GuardSquadRole::Engineer:return {"Engineer",.75f,0,false,false,0};
 case GuardSquadRole::Sharpshooter:return {"Sharpshooter",.95f,4,false,false,0};
 case GuardSquadRole::Heavy:return {"Heavy",.70f,0,false,true,0};
 case GuardSquadRole::Medic:return {"Medic",.85f,0,false,false,2};
 case GuardSquadRole::Rusher:return {"Rusher",.12f,0,true,false,0};
 case GuardSquadRole::Incinerator:return {"Incinerator",.55f,0,false,false,0};
 default:return {"Independent",.85f,0,true,false,0};
 }
}
constexpr bool guardSuppressionEnabled(const ActorAiConfig& ai){return ai.suppress||guardRoleProfile(ai.role).suppresses;}
// One squeeze of it: he braces, it burns while the arms make their pass, he lets go. Clip 2 of the Incinerator is all of that.
constexpr int FlameBurstMs=3600,FlameOnMs=320,FlameOffMs=3200,FlameFuel=2,TankFuseMs=1500;
// He came with a plate on his arm and no holster. It goes with the body: whatever gun the map wrote him, he left it in the van.
constexpr bool guardRiot(const ActorTrack& t){return t.visual==ActorVisual::CleanupRiot&&t.ai.mode==ActorAiMode::Guard&&t.ai.armed;}
// Clip 2 of his: nine frames into the brace, then all of the shove, which ends in the brace. Clip 8 is him running.
constexpr int ShoveMs=1900,ShoveLandsMs=900;constexpr float ShieldBraced=9.f/66;
constexpr bool guardHandgun(const ActorAiConfig& ai){return !guardFlamer(ai)&&(ai.weapon==2||ai.role==GuardSquadRole::Medic||ai.role==GuardSquadRole::Engineer);}
}
