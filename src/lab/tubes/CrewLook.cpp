// Pictures of what Operations does to you, for a person to judge: the collection units, the GAME OVER card. The checks only
// say that the thing in the picture is really going on. Fixture crew-look: the Claim in the Starter Map, as shipped.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <cmath>
#include <map>
#include <string>
namespace retro::lab {
namespace {
struct Seen {bool down=false,unit=false,up=false,over=false,fresh=false;float nearest=99;};
std::map<const Scene*,Seen>& seen(){static thread_local std::map<const Scene*,Seen> all;return all;}
const bool registered=add({.name="crew-look",.summary="Operations in pictures: collected by the units, and GAME OVER",.fixtures={"crew-look"},
 .setup=[](Scene& s){auto& g=s.g();LabAccess::playerCamera(g);LabAccess::bareHands(g);auto& p=LabAccess::player(g);p.pos={9.5f,14.5f};p.z=.02f;p.angle=-kPi*.5f;},
 .step=[](Scene& s,float){auto& g=s.g();auto& r=seen()[&s];const auto set=[&](const char* n,int v){LabAccess::setState(g,stateId(n),v);};
  if(s.frame==20)set("claim_start",1);
  if(s.frame==60){LabAccess::hurtPlayer(g,500);}
  if(s.frame==64){set("crew_t_0",1);LabAccess::crewClock(g,0)=.1f;}   // they bled for a minute; the camera has not got one
  r.down|=g.crewFetching();r.unit|=g.fetcherCount()>0;if(g.fetcherCount())r.nearest=std::min(r.nearest,length(Vec2{g.fetcher(0).x,g.fetcher(0).y}-g.player().pos));
  if(s.frame==680){r.up=!g.dead()&&!g.crewFetching();set("claim_lost",1);}
  if(s.frame==692)LabAccess::hurtPlayer(g,500);
  r.over|=g.opsView().over;},
 .capture=[](Scene& s,const Frame&){
  if(s.frame==12){auto& g=s.g();const Player was=g.player();for(auto& mate:LabAccess::crewDrawn(g))mate.character=3;   // Kit, in Pat's place, for one look at the hands
   LabAccess::setCamera(g,{7.35f,19.6f},-.35f,0,-6);s.renderer->render(g);s.shoot("Kit from outside");LabAccess::setCamera(g,{8.4f,20.6f},-.45f,-kPi*.5f,-4);s.renderer->render(g);s.shoot("Kit from the side");
   LabAccess::playerCamera(g);LabAccess::player(g)=was;}
for(const auto& [f,name]:std::map<int,const char*>{{130,"down"},{250,"a unit has hold"},{330,"dragged"},{420,"dragged further"},{520,"nearly there"},{660,"back on your feet"},{800,"game over"}})if(s.frame==f)s.shoot(name);},
 .metrics=[](Scene& s,Report& r){auto& w=seen()[&s];r.check("down on a shift, the units come",w.down&&w.unit);r.check("one of them gets to you",w.nearest<1.6f,std::to_string(w.nearest)+" m");r.check("you are up again",w.up);r.check("game over",w.over);seen().erase(&s);}});
}
}
