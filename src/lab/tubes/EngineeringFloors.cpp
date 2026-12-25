// Chapter 2 Engineering's greybox (chunks 182-203, world/CampaignEngineeringFloors.inc) played through by its states: the
// lock-in at the top of the control-room stair, the foreman's keycard, the substation's breakers (breaker 3 refused until its
// part comes out of the crusher), the generator, and power opening the Chapter 3 door and the shutter back to Feed
// Isolation. Then the two crawl ducts: a prone body fits all along them, a standing one nowhere, seams included.
// It films each step and a camera walk along the escape duct (the walk-through for the artist and the testers).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <cmath>
#include <string>

namespace retro::lab {
namespace {
struct FloorsResult {
  bool doorOpenBefore=false,sealed=false,doorShut=false,keycard=false,keyDoorBefore=false,keyDoorAfter=false;
  int breakersEarly=0;bool refusedWithoutPart=false,part=false,breaker3=false,substationOn=false,shutterBefore=false,shutterAfter=false;
  bool crusherCalls=false,refusedWithoutD4=false,d4Doomed=false,blastBefore=false,generatorRefusedEarly=false,power=false,blastAfter=false,hallShutter=false;
  int ductProne=0,ductProneOf=0,ductStanding=0;
  bool crossing=false,crossingOver=false,tunnelShut=false,tunnelOpen=false,tunnelTold=false,dressing=false,trunkDark=false,trunkOver=false;
};
thread_local FloorsResult result;
const Door* door(const Game& g,std::string_view label){for(const auto& d:g.world().doors())if(d.label==label)return &d;return nullptr;}
bool locked(const Game& g,std::string_view label){const auto* d=door(g,label);return d&&LabAccess::scriptDoorLocked(g,*d);}
float openness(const Game& g,std::string_view label){const auto* d=door(g,label);return d?d->open:-1.f;}
int state(const Game& g,const char* name){return LabAccess::scriptState(g,stateId(name));}
// Uses the map's terminal that sets `name`: what operateTerminal reports (bit 2: it switched the state).
int use(Game& g,const char* name){
  const auto& terminals=g.world().terminals();const auto id=stateId(name);
  for(size_t i=0;i<terminals.size();++i)if(terminals[i].activateState==id)return LabAccess::useAuthoredTerminal(g,int(i));
  return -1;
}
bool skinbotOnStage(const Game& g){for(const auto& p:g.animPuppets(g.level()))if(p.rig==AnimRig::Skinbot)return true;return false;}
void run(Game& g,int ticks){for(int i=0;i<ticks;++i)g.update({},.05f);}
void go(Game& g,int level,Vec2 at,float z,float yaw){
  if(g.level()!=level)LabAccess::loadLevel(g,level);
  auto& p=LabAccess::player(g);p.pos=at;p.z=z;p.angle=yaw;p.pitch=0;LabAccess::playerCamera(g);
}
// A crawl duct, sampled every 25 cm: the prone hull (0.58 m) must fit, a standing one (1.6 m) must not.
void crawl(Game& g,int level,Vec2 a,Vec2 b,float floor){
  if(g.level()!=level)LabAccess::loadLevel(g,level);
  const float span=std::hypot(b.x-a.x,b.y-a.y);const int n=std::max(1,int(span/.25f));
  for(int i=0;i<=n;++i){const float t=float(i)/n;const Vec2 p{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};
    ++result.ductProneOf;result.ductProne+=LabAccess::hullFits(g,p,floor+.05f,.58f);result.ductStanding+=LabAccess::hullFits(g,p,floor+.05f,1.6f);}
}
// The walk-through: where the camera stands at each filmed frame (level, x, y, feet z, yaw, pitch).
struct Shot {int frame,level;float x,y,z,yaw,pitch;const char* name;};
constexpr float Up=-8.f,Ground=-15.f,Low=-21.f,East=0,West=3.14159265f,North=-1.5707963f,South=1.5707963f;
constexpr Shot Walk[]={
  {40,182,18,23.2f,Ground,North,.45f,"01-control-stair"},{41,182,18,13.f,Up,North,0,"02-control-room"},
  {42,183,12,20,Up,North,0,"03-foreman-office"},{43,188,2,12,Up,East,0,"04-cable-gallery"},
  {44,184,12,22,Up,North,0,"05-catwalk-ring"},{45,187,9,6,Up,West,-.1f,"06-substation-breakers"},
  {46,192,19,2,Up,South,-.35f,"07-robotics-hall-from-catwalk"},{47,192,12,22,Ground,North,0,"08-robotics-hall-cages"},
  {48,190,22,12,Ground,West,0,"09-lamp-room"},{49,191,22,10,Ground,West,-.15f,"10-locker-room"},
  {50,196,12,2,Low,South,0,"11-pump-room"},{51,197,22,12,Low,West,0,"12-meat-hall"},{52,199,22,12,Low,West,0,"13-scrap-crusher"},
  {53,194,9,16.5f,Ground,West,0,"14-parts-store-duct-mouth"},{54,195,11,20,Ground,-.6f,.25f,"15-test-bay-duct-run"},
  {55,195,22,4,Ground,2.2f,.3f,"16-test-bay-duct-corner"},  {57,189,17.5f,15,Ground,South,.35f,"17-escape-duct-exit-by-ch3-door"},{58,189,14,14,Ground,North,.1f,"18-chapter-3-door"},
};
const bool registered=add({
  .name="engineering-floors",
  .summary="Chapter 2 Engineering (182-203): lock-in, keycard, breakers, part, generator, power, and the crawl ducts",
  .fixtures={"engineering-floors"},
  .setup=[](Scene& s){result={};LabAccess::setGod(s.g(),true);go(s.g(),182,{18,21.5f},Ground,North);},
  .step=[](Scene& s,float){
    Game& g=s.g();const int f=s.frame;
    if(f==1){go(g,180,{22.2f,14.5f},Ground,West);run(g,20);result.crossing=skinbotOnStage(g);run(g,100);result.crossingOver=!skinbotOnStage(g)&&state(g,"eng_lockdown")==0;
      go(g,182,{18,21.5f},Ground,North);run(g,30);result.doorOpenBefore=openness(g,"DOOR")>.55f&&!locked(g,"DOOR");}
    if(f==2){go(g,182,{6,6},Up,North);run(g,30);result.sealed=state(g,"eng_upper_sealed")==1;result.doorShut=locked(g,"DOOR")&&openness(g,"DOOR")<.1f;}
    if(f==3){go(g,187,{22,12},Up,West);run(g,4);result.keyDoorBefore=locked(g,"DOOR");}
    if(f==4){go(g,183,{16.5f,9},Up,North);result.keycard=(use(g,"eng_keycard")&2)&&state(g,"eng_keycard")==1;}
    if(f==5){go(g,187,{4,6},Up,West);run(g,4);result.keyDoorAfter=!locked(g,"DOOR");
      result.breakersEarly+=bool(use(g,"eng_substation_1")&2);result.breakersEarly+=bool(use(g,"eng_substation_2")&2);
      use(g,"eng_substation_3");result.refusedWithoutPart=state(g,"eng_substation_3")==0;run(g,4);result.shutterBefore=locked(g,"SHUTTER");}
    if(f==6){go(g,189,{12,18},Ground,North);run(g,4);result.blastBefore=locked(g,"BLAST DOOR");use(g,"eng_generator");result.generatorRefusedEarly=state(g,"eng_generator")==0;}
    if(f==7){go(g,201,{12,5},Low,North);run(g,20);result.tunnelShut=locked(g,"SHUTTER")&&openness(g,"SHUTTER")<.05f;
      go(g,199,{14,9},Low,West);result.part=(use(g,"eng_breaker_part")&2)&&state(g,"eng_breaker_part")==1;run(g,4);result.crusherCalls=state(g,"skinroam_heard")==200;
      run(g,150);result.tunnelTold=state(g,"eng_shutter_told")==1;go(g,201,{12,12},Low,North);run(g,60);result.tunnelOpen=!locked(g,"SHUTTER")&&openness(g,"SHUTTER")>.9f;}
    if(f==8){go(g,187,{4,9},Up,West);result.breaker3=bool(use(g,"eng_substation_3")&2);run(g,10);
      result.substationOn=state(g,"eng_substation_on")==1;result.shutterAfter=!locked(g,"SHUTTER");}
    if(f==9){go(g,189,{12,18},Ground,North);run(g,4);use(g,"eng_generator");run(g,4);result.refusedWithoutD4=state(g,"eng_power_restored")==0;
      g.setState(stateId("eng_d4_drive"),1);run(g,4);for(const char* on:{"eng_d4_crank","eng_start_1","eng_start_2","eng_start_3"})g.setState(stateId(on),1);   // (him at the crank and you at the starters: d4-crank does it properly)
      run(g,1);result.power=state(g,"eng_power_restored")==1;go(g,189,{12,3},Ground,North);run(g,500);result.blastAfter=!locked(g,"BLAST DOOR")&&state(g,"eng_blast_jam")==1&&openness(g,"BLAST DOOR")>.15f;}
    if(f==10){go(g,189,{12,18},Ground,North);run(g,1000);result.d4Doomed=state(g,"eng_d4_wreck")==1;go(g,192,{20,14.5f},Ground,East);run(g,40);result.hallShutter=openness(g,"SHUTTER")>.55f;}
    if(f==11){
      crawl(g,194,{6,16.5f},{.3f,16.5f},Ground);crawl(g,195,{23.7f,16.5f},{17.5f,16.5f},Ground);crawl(g,195,{17.5f,16.5f},{17.5f,.3f},Ground);
      crawl(g,189,{17.5f,23.7f},{17.5f,18.2f},Ground);crawl(g,186,{16.5f,12.2f},{16.5f,23.7f},Up);crawl(g,188,{16.5f,.3f},{16.5f,9},Up);}
    // The creature taking a suit down, from the doorway: two panes of cage and their colliders between.
    if(f==36){go(g,203,{22.6f,12},Ground,2.62f);g.setState(stateId("skinroam_room"),0);   // (the one that roams may be next door by now, and then this one waits)
      run(g,40);result.dressing=skinbotOnStage(g);}
    if(f==38){go(g,203,{22.6f,12},Ground,2.62f);run(g,100);result.trunkDark=state(g,"eng_trunk_dark")==1;run(g,140);result.trunkOver=!skinbotOnStage(g)&&state(g,"eng_trunk_dark")==0;}
    for(const auto& shot:Walk)if(f==shot.frame){
      if(g.level()!=shot.level)LabAccess::loadLevel(g,shot.level);
      LabAccess::setCamera(g,{shot.x,shot.y},shot.z,shot.yaw,shot.pitch);run(g,2);}
  },
  .capture=[](Scene& s,const Frame&){for(const auto& shot:Walk)if(s.frame==shot.frame)s.shoot(shot.name);
    if(s.frame==36)s.shoot("19-caught-dressing");if(s.frame==38)s.shoot("20-gone-up");},
  .metrics=[](Scene& s,Report& r){
    r.check("the skin stealer crosses the far end of the spine, once, before the doors go",result.crossing&&result.crossingOver);
    r.check("the tunnel shutter is down until the crusher gives up its part, and then it is up",result.tunnelShut&&result.tunnelTold&&result.tunnelOpen);
    r.check("it is caught dressing, the lamps go, and they come back without it",result.dressing&&result.trunkDark&&result.trunkOver);
    // It has to be in the picture too. For a while every monster behind a cage was politely not drawn.
    const std::vector<std::uint32_t>*with=nullptr,*without=nullptr;for(const auto& shot:s.shots){if(shot.label=="19-caught-dressing")with=&shot.pixels;if(shot.label=="20-gone-up")without=&shot.pixels;}
    if(with&&without){int changed=0;for(size_t i=0;i<std::min(with->size(),without->size());++i){const auto a=(*with)[i],b=(*without)[i];int d=0;for(int c=0;c<24;c+=8)d+=std::abs(int(a>>c&255)-int(b>>c&255));changed+=d>60;}
      r.check("and it can be seen through the cage from the doorway",changed*400>int(with->size()),std::to_string(changed)+" pixels are it");}
    r.check("the control-room stair door stands open on the way in",result.doorOpenBefore);
    r.check("the top of the stair seals it behind you (Seal block, eng_upper_sealed)",result.sealed&&result.doorShut);
    r.check("the breaker room is locked until the foreman's keycard is taken",result.keyDoorBefore&&result.keycard&&result.keyDoorAfter);
    r.check("breakers 1 and 2 throw; breaker 3 refuses without its part",result.breakersEarly==2&&result.refusedWithoutPart);
    r.check("the generator refuses to start before the breakers, and the Chapter 3 door is sealed",result.generatorRefusedEarly&&result.blastBefore);
    r.check("the part comes out of the crusher and breaker 3 then throws",result.part&&result.breaker3&&result.crusherCalls);
    r.check("all three breakers set eng_substation_on and open the way down to the lamp room",result.shutterBefore&&result.substationOn&&result.shutterAfter);
    r.check("the generator restores power, and the blast door tries, once somebody is there to see it",result.power&&result.blastAfter,std::string(result.power?"power":"no power")+(result.blastAfter?"":", door did not try"));
    r.check("the generator will not turn over without D4, and nobody writes him off behind your back",result.refusedWithoutD4&&!result.d4Doomed);
    r.check("power opens the robotics hall's shutter back to Feed Isolation",result.hallShutter);
    r.check("both crawl ducts fit a prone body all the way, seams included",result.ductProne==result.ductProneOf,
            std::to_string(result.ductProne)+" of "+std::to_string(result.ductProneOf));
    r.check("no one stands up in a duct",result.ductStanding==0,std::to_string(result.ductStanding)+" standing fits");
  }
});
}
}
