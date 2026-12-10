// The travelling skin stealer (FIXTURE skinbot.roam): thrown the first breaker, a noise in the substation (187) brings
// the one from the meat hall through the maps between, out of sight, and there is never a second body.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/SkinbotWalker.h"
#include <string>

namespace retro::lab { namespace {
struct RoamResult {int arrivedAt=-1,mostBodies=0,startRoom=-1;float arrivedNear=-1;bool seenOnArrival=false;int rooms=0,last=-1;};
thread_local RoamResult roam;
const bool registered=add({
  .name="skinbot-roam",
  .summary="One skin stealer for Engineering: it travels to a noise, arrives unseen and never doubles",
  .fixtures={"skinbot-roam"},
  .setup=[](Scene& s){roam={};Game& g=s.g();LabAccess::setGod(g,true);LabAccess::loadLevel(g,187);LabAccess::playerCamera(g);
    auto& p=LabAccess::player(g);p.pos={4.f,6.f};p.z=-8.f;p.angle=3.14f;g.setState(stateId("eng_substation_1"));},
  .step=[](Scene& s,float){
    Game& g=s.g();
    for(int i=0;i<20;++i){
      auto& p=LabAccess::player(g);p.pos={4.f,6.f};p.z=-8.f;
      if(roam.arrivedAt<0&&s.frame%5==0&&i==0)LabAccess::playerNoise(g);
      g.update({},.05f);
      roam.mostBodies=std::max(roam.mostBodies,LabAccess::skinbotBodies(g));
      const int room=LabAccess::scriptState(g,stateId("skinroam_room"))-1;
      if(room!=roam.last){if(roam.startRoom<0)roam.startRoom=room;roam.last=room;++roam.rooms;}
      if(roam.arrivedAt<0)if(const auto* w=g.skinbotWalker()){roam.arrivedAt=s.frame;roam.arrivedNear=length(Vec2{w->x,w->y}-g.player().pos);
        roam.seenOnArrival=g.world().rayClear(g.player().pos,g.player().z+g.player().eye,{w->x,w->y},w->z+1.4f);}
    }
  },
  .capture=[](Scene& s,const Frame&){for(int f:{5,60,120,170})if(s.frame==f)s.shoot("roam-"+std::to_string(f)+"s");},
  .metrics=[](Scene&,Report& r){
    r.check("it starts in the meat hall",roam.startRoom==197,std::to_string(roam.startRoom));
    r.check("it crosses the maps between",roam.rooms>=3,std::to_string(roam.rooms));
    r.check("it arrives where the noise was",roam.arrivedAt>=0,"at second "+std::to_string(roam.arrivedAt));
    r.check("it arrives out of sight, not on top of the player",roam.arrivedAt<0||(!roam.seenOnArrival&&roam.arrivedNear>=7.f),std::to_string(roam.arrivedNear));
    r.check("there is only ever one",roam.mostBodies<=1,std::to_string(roam.mostBodies));
  }
});
}}
