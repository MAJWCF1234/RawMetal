// D4's repair (CREATURE parts=, CLUTTER part=) in the real robotics hall: his drive does not seat first, each part
// snaps on when let go beside him, and only the drive, last, wakes him. Filmed before and after.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <string>

namespace retro::lab { namespace {
struct RepairResult {bool earlyDrive=true,head=false,arm=false,leg=false,drive=false,asleepBefore=false,awakeAfter=false;float furthest=0;};
thread_local RepairResult repair;
bool menuUp=false,staying=false,wrecked=false,rebuilt=false;int choices=0,loose=0;
const Enemy* d4(Game& g){for(const auto& e:LabAccess::enemies(g))if(e.companion())return &e;return nullptr;}
const bool registered=add({
  .name="d4-repair",
  .summary="D4 is rebuilt by carrying his parts to him; the drive goes in last and wakes him",
  .fixtures={"d4-repair"},
  .setup=[](Scene& s){repair={};Game& g=s.g();LabAccess::setGod(g,true);LabAccess::loadLevel(g,192);LabAccess::playerCamera(g);
    auto& p=LabAccess::player(g);p.pos={16.7f,10.3f};p.z=-15.f;p.angle=-1.5708f;p.pitch=0;},
  .step=[](Scene& s,float){
    Game& g=s.g();auto& p=LabAccess::player(g);p.z=-15.f;
    if(s.frame<121||s.frame>135)p.angle=-1.5708f;   // while talking, keep looking at him: a cage door takes E if it is in the way
    p.pos=s.frame>=121?p.pos:s.frame<50?Vec2{16.7f,10.3f}:Vec2{10.5f,10.5f};   // walk off down the aisle: he has to come
    const Vec2 beside{16.7f,7.9f};
    if(s.frame==3){repair.asleepBefore=d4(g)&&d4(g)->sleeping();repair.earlyDrive=LabAccess::offerPart(g,"drive",beside,-14.f);}
    if(s.frame==8){repair.head=LabAccess::offerPart(g,"head",beside,-14.f);}
    if(s.frame==9){repair.arm=LabAccess::offerPart(g,"arm",beside,-14.f);}
    if(s.frame==10){repair.leg=LabAccess::offerPart(g,"leg",beside,-14.f);}
    if(s.frame==16){repair.drive=LabAccess::offerPart(g,"drive",beside,-14.f);}
    if(s.frame>=140)p.pos={10.5f,10.5f};   // where he stood is good to a centimetre between runs, and the last picture is compared to the pixel
    for(int i=0;i<4;++i)g.update({},.05f);
    // Once he is up and beside you: E opens his menu, "STAY HERE" is obeyed.
    if(s.frame==121){if(const auto* e=d4(g)){bool stood=false;for(const float dist:{1.3f,1.6f,2.0f})for(const Vec2 off:{Vec2{1,0},Vec2{-1,0},Vec2{0,1},Vec2{0,-1},Vec2{1,1},Vec2{1,-1},Vec2{-1,1},Vec2{-1,-1}}){
      const Vec2 at=e->pos+normalized(off)*dist;if(!g.world().rayClear(at,e->z+1.6f,e->pos,e->z+1.3f)||!g.world().fits(at.x,at.y,e->z+.05f,1.6f,false))continue;
      p.pos=at;p.angle=std::atan2(e->pos.y-at.y,e->pos.x-at.x);if(g.world().nearbyDoor(p.pos,{std::cos(p.angle),std::sin(p.angle)},p.z)>=0)continue;stood=true;break;}
      if(!stood){p.pos=e->pos+Vec2{0,1.4f};p.angle=-1.5708f;}}InputState use{};use.use=true;g.update({},.05f);g.update(use,.05f);}
    if(s.frame==130){const auto view=g.dialogueView();menuUp=view&&view->floating;choices=view?int(view->replies.size()):0;}
    if(s.frame==131){InputState pick{};pick.choice=3;g.update(pick,.05f);}
    if(s.frame==136){g.setState(stateId("eng_d4_wreck"),1);}
    if(s.frame==138){const auto* e=d4(g);wrecked=e&&e->sleeping()&&LabAccess::scriptState(g,stateId("eng_d4_head"))==0&&LabAccess::scriptState(g,stateId("eng_d4_wreck"))==0;loose=LabAccess::looseParts(g);}
    if(s.frame==134){staying=LabAccess::scriptState(g,stateId("d4_order"))==2;if(g.dialogueView()){InputState out{};out.escape=true;g.update(out,.05f);}}   // escape with no menu up pauses the game, and a paused wreck never falls apart
    if(s.frame>=20&&s.frame<=120&&d4(g)){repair.awakeAfter=!d4(g)->sleeping();repair.furthest=length(d4(g)->pos-p.pos);}
  },
  .capture=[](Scene& s,const Frame&){if(s.frame==6)s.shoot("d4-broken");if(s.frame==14)s.shoot("d4-rebuilt");if(s.frame==45)s.shoot("d4-walking");if(s.frame==110)s.shoot("d4-following");if(s.frame==129)s.shoot("d4-menu");},
  .metrics=[](Scene&,Report& r){
    r.check("he hangs asleep and unrepaired",repair.asleepBefore);
    r.check("the drive does not seat first",!repair.earlyDrive);
    r.check("head, arm and leg snap on",repair.head&&repair.arm&&repair.leg,std::to_string(repair.head)+std::to_string(repair.arm)+std::to_string(repair.leg));
    r.check("then the drive seats",repair.drive);
    r.check("and he wakes",repair.awakeAfter);
    r.check("his menu floats beside him",menuUp&&choices>=4,std::to_string(choices)+" choices");
    r.check("he takes an order from it",staying);
    r.check("wrecked, he hangs dead again and his parts lie loose to carry back",wrecked&&loose>=3,std::to_string(loose)+" loose");   // the drive stays in the pocket
    r.check("he leaves his cage and follows you",repair.furthest<3.5f,std::to_string(repair.furthest)+" m behind");
  }
});
}}
