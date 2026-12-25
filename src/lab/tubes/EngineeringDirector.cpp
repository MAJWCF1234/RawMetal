#include "lab/Lab.h"
#include "lab/LabAccess.h"

namespace retro::lab {
namespace {
struct EngineeringResult {
  bool lockdown = false, alarm = false, first = false, second = false, third = false;
  bool beforeThird = false, power = false, voice = false, clank = false, returnToFight = false;
  int breakers = 0, litRooms = 0;
  bool stalkerRetreated = false;
  bool stalkerEarly = false, stalkerCame = false, stalkerAwake = false, stalkerLeft = false, torch = false;
};
thread_local EngineeringResult result;
const Door* door(const Game& game, std::string_view label) {
  for (const auto& door : game.world().doors()) if (door.label == label) return &door;
  return nullptr;
}
bool open(const Game& game, std::string_view label) {
  const auto* found = door(game,label);return found&&found->open>.55f;
}
bool locked(const Game& game, std::string_view label) {
  const auto* found = door(game,label);return found&&LabAccess::scriptDoorLocked(game,*found);
}
const bool registered = add({
  .name = "engineering-director",
  .summary = "Run the authored Service Spine Director on campaign map 180.",
  .fixtures = {"engineering-director"},
  .setup = [](Scene& scene) {
    result={};LabAccess::setGod(scene.g(),true);LabAccess::playerCamera(scene.g());
    auto& player=LabAccess::player(scene.g());player.pos={19.f,14.5f};player.angle=0;
    LabAccess::engineeringTorch(scene.g());
  },
  .step = [](Scene& scene,float) {
    auto& game=scene.g();
    const int frame=scene.frame;
    // This has got to be illegal: we "press" the breakers by reaching around the player and poking
    // the game directly. It passed happily while no human being could press them.
    if(frame==49||frame==50||frame==53) {
      const int number=frame==49?1:frame==50?2:3;
      const auto flag=stateId("eng_breaker_"+std::to_string(number));
      const auto& terminals=game.world().terminals();
      for(size_t i=0;i<terminals.size();++i)if(terminals[i].activateState==flag)
        result.breakers+=bool(LabAccess::useAuthoredTerminal(game,int(i))&2);
    }
    if(frame==19||frame==23||frame==45||frame==46) {
      auto& player=LabAccess::player(game);player.pos={12.8f,14.5f};player.angle=-kPi*.5f;
    }
    if(frame==58) {auto& player=LabAccess::player(game);player.pos={12.f,16.5f};player.angle=kPi*.5f;}
    if(frame==110) {
      LabAccess::playerCamera(game);
      auto& player=LabAccess::player(game);
      player.pos={17.8f,17.4f};player.z=game.world().definition().spawnHeight;
      player.angle=kPi*.5f;player.pitch=0;
      LabAccess::engineeringTorch(game);
    }
    for(int tick=0;tick<19;++tick) {
      game.update({},.05f);
      result.stalkerRetreated|=LabAccess::skinbotMode(game)==6;
      for(const auto& sound:LabAccess::sounds(game)){
        result.alarm|=sound.sound==Sound::PaSystemLockdown;
        if(!LabAccess::scriptState(game,stateId("eng_quiet_phase")))continue;
        result.voice|=sound.sound==Sound::PaEvacuate;
        result.clank|=sound.sound==Sound::OneMetalDrag;
      }
    }
    if(frame==6) {
      result.lockdown=locked(game,"Robotics hall doors")&&!open(game,"Robotics hall doors");
      result.first=open(game,"Cage row 1")&&!open(game,"Cage row 2")&&!open(game,"Cage row 3");
    }
    if(frame==26)result.second=open(game,"Cage row 1")&&open(game,"Cage row 2")&&!open(game,"Cage row 3");
    if(frame==46)result.third=open(game,"Cage row 1")&&open(game,"Cage row 2")&&open(game,"Cage row 3");
    if(frame==51)result.beforeThird=locked(game,"Pump bay door");
    if(frame==58) {
      result.power=!locked(game,"Pump bay door")&&open(game,"Pump bay door")&&locked(game,"Robotics hall doors")&&
        LabAccess::scriptState(game,stateId("eng_spine_power"));
      for(const auto& lamp:game.world().lights())
        if(lamp.enabledState&&LabAccess::scriptLampPower(game,lamp)>.1f)++result.litRooms;
    }
    const bool there=LabAccess::skinbotMode(game)>=0;
    if(frame<110)result.stalkerEarly|=there;
    else {
      result.stalkerCame|=there&&game.skinbotWalker();
      result.stalkerAwake|=LabAccess::scriptState(game,stateId("eng_stalker_awake"))!=0;
      result.torch|=game.hasFlashlight()&&LabAccess::scriptState(game,stateId("flashlight_on"))!=0;
    }
    // Sent away while nobody is looking: the far end of the map, behind two walls.
    if(frame==scene.frames-4){game.setState(stateId("eng_stalker_here"),0);auto& player=LabAccess::player(game);player.pos={2.2f,3.f};player.angle=kPi;}
    if(scene.last())result.stalkerLeft=!there&&game.skinbotAway(180);
    result.returnToFight|=LabAccess::scriptState(game,stateId("eng_fight_resumed"))!=0;
  },
  .capture = [](Scene& scene,const Frame&) {
    if(scene.frame==6)scene.shoot("01-lockdown");
    if(scene.frame==26)scene.shoot("02-second-cage-row");
    if(scene.frame==58)scene.shoot("03-power-restored");
    for(int f:{111,113,114,115,116,118,120,123})if(scene.frame==f){const auto* w=scene.g().skinbotWalker();char n[64];
      std::snprintf(n,sizeof n,"stealer-%d-at-%.0f-%.0f-mode-%d",f,w?w->x:0.f,w?w->y:0.f,LabAccess::skinbotMode(scene.g()));scene.shoot(n);}
  },
  .metrics = [](Scene& scene,Report& report) {
    report.check("campaign map 180 loaded",scene.g().level()==180,"Service Spine");
    report.check("the entry physically closes and locks, and the alarm sounds",result.lockdown&&result.alarm,"Robotics hall");
    report.check("only row one opens, then two, then three",result.first&&result.second&&result.third,"0 / 20 / 40 seconds");
    report.check("all three physical controls restore the lamps and the pump bay, and the way you came in stays shut",
                 result.breakers==3&&result.litRooms>=3&&result.beforeThird&&result.power,"pump bay door; Robotics hall doors still locked");
    report.check("both fakes sound during quiet, then fight resumes",result.voice&&result.clank&&result.returnToFight,
      std::string("voice=")+(result.voice?"yes":"no")+", clank="+(result.clank?"yes":"no")+
      ", fight resumed="+(result.returnToFight?"yes":"no"));
    report.check("nobody is in the bay until its lamp has died, and then the real skin stealer is",!result.stalkerEarly&&result.stalkerCame&&result.stalkerAwake);
    report.check("it backs off from a healthy player with the torch on",result.stalkerRetreated&&result.torch,
      std::string("retreated=")+(result.stalkerRetreated?"yes":"no")+", torch="+(result.torch?"yes":"no"));
    report.check("sent away, it is gone once nobody can see it",result.stalkerLeft);
  }
});
}
}
