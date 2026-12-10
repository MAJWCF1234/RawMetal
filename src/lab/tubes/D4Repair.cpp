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
    Game& g=s.g();auto& p=LabAccess::player(g);p.z=-15.f;p.angle=-1.5708f;
    p.pos=s.frame>=121?p.pos:s.frame<50?Vec2{16.7f,10.3f}:Vec2{10.5f,10.5f};   // walk off down the aisle: he has to come
    const Vec2 beside{16.7f,7.9f};
    if(s.frame==3){repair.asleepBefore=d4(g)&&d4(g)->sleeping();repair.earlyDrive=LabAccess::offerPart(g,"drive",beside,-14.f);}
    if(s.frame==8){repair.head=LabAccess::offerPart(g,"head",beside,-14.f);}
    if(s.frame==9){repair.arm=LabAccess::offerPart(g,"arm",beside,-14.f);}
    if(s.frame==10){repair.leg=LabAccess::offerPart(g,"leg",beside,-14.f);}
    if(s.frame==16){repair.drive=LabAccess::offerPart(g,"drive",beside,-14.f);}
    for(int i=0;i<4;++i)g.update({},.05f);
    // Once he is up and beside you: E opens his menu, "STAY HERE" is obeyed.
    if(s.frame==121){if(const auto* e=d4(g))for(const Vec2 off:{Vec2{2.0f,0},Vec2{-2.0f,0},Vec2{0,2.0f},Vec2{0,-2.0f}}){
      if(!g.world().rayClear(e->pos+off,e->z+1.6f,e->pos,e->z+1.3f)||!g.world().fits(e->pos.x+off.x,e->pos.y+off.y,e->z+.05f,1.6f,false))continue;
      p.pos=e->pos+off;p.angle=std::atan2(-off.y,-off.x);break;}InputState use{};use.use=true;g.update({},.05f);g.update(use,.05f);}
    if(s.frame==130){const auto view=g.dialogueView();menuUp=view&&view->floating;choices=view?int(view->replies.size()):0;}
    if(s.frame==131){InputState pick{};pick.choice=3;g.update(pick,.05f);}
    if(s.frame==136){g.setState(stateId("eng_d4_wreck"),1);}
    if(s.frame==138){const auto* e=d4(g);wrecked=e&&e->sleeping()&&LabAccess::scriptState(g,stateId("eng_d4_head"))==0&&LabAccess::scriptState(g,stateId("eng_d4_wreck"))==0;loose=LabAccess::looseParts(g);}
    if(s.frame==134){staying=LabAccess::scriptState(g,stateId("d4_order"))==2;InputState out{};out.escape=true;g.update(out,.05f);}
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
    r.check("wrecked, he hangs dead again and his parts lie loose to carry back",wrecked&&loose>=4,std::to_string(loose)+" loose");
    r.check("he leaves his cage and follows you",repair.furthest<3.5f,std::to_string(repair.furthest)+" m behind");
  }
});
}}
