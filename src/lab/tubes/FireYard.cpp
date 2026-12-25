// The fire corner of the museum, played: the store burns and fills, the fan clears it, the crystal drinks its crate, and the
// man on the mat comes over to see what is burning. Fixture fire-yard: the Starter Map as shipped.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/ModelIds.h"
#include <cmath>
#include <map>
#include <string>
namespace retro::lab {
namespace {
struct Seen {int hung=-1,crate=-1,box=-1,store=-1;float thick=0,after=9,drained=0;bool arc=false,looked=false,gone=false;};
std::map<const Scene*,Seen>& seen(){static thread_local std::map<const Scene*,Seen> all;return all;}
int nearest(Game& g,int model,Vec2 at){const auto& all=LabAccess::clutter(g);int best=-1;float d=1.2f;for(int i=0;i<int(all.size());++i)if(all[size_t(i)].model==model&&length(all[size_t(i)].pos-at)<d){d=length(all[size_t(i)].pos-at);best=i;}return best;}
float inside(Game& g){float all=0;for(const auto& c:g.smokeCells(g.level()))if(c.at.x>15.5f&&c.at.y>9.7f&&c.at.y<13)all+=c.soot;return all;}
const bool registered=add({.name="fire-yard",.summary="the museum's fire corner played: smoke, the fan, the crystal, the man who comes to look",.fixtures={"fire-yard"},
 .setup=[](Scene& s){auto& g=s.g();LabAccess::playerCamera(g);LabAccess::setGod(g,true);LabAccess::bareHands(g);auto& p=LabAccess::player(g);p.pos={12.6f,4.6f};p.angle=kPi*.5f;auto& r=seen()[&s];
  r.hung=nearest(g,model::med_extinguisher,{15.8f,9.3f});r.crate=nearest(g,model::wooden_crate,{12.1f,6.7f});r.box=nearest(g,model::prop_cardboard_box,{22.3f,14.5f});r.store=nearest(g,model::wooden_crate,{16.6f,11.4f});},
 .step=[](Scene& s,float){auto& g=s.g();auto& r=seen()[&s];const int here=g.level();
  if(s.frame==30&&r.crate>=0)g.igniteClutter(here,size_t(r.crate));
  if(s.frame==40){if(r.store>=0)g.igniteClutter(here,size_t(r.store));if(r.box>=0)g.igniteClutter(here,size_t(r.box));}
  for(const auto& f:g.fires())r.drained=std::max(r.drained,f.drained);for(const auto& a:g.electricNow(here).arcs)r.arc|=a.resonance;
  for(size_t i=0;i<g.npcActors().size();++i)if(g.npcActors()[i].level==here)r.looked|=g.guardState(i)==GuardState::Investigate;
  if(s.frame==700){r.thick=inside(g);LabAccess::setState(g,stateId("ww_fan"),1);}
  if(s.frame==1070)r.after=inside(g);},
 .capture=[](Scene& s,const Frame&){auto& g=s.g();const auto look=[&](const char* name,Vec2 at,float up,float yaw,float pitch){const Player was=g.player();LabAccess::setCamera(g,at,up-was.eye,yaw,pitch);s.renderer->render(g);s.shoot(name);LabAccess::playerCamera(g);LabAccess::player(g)=was;};
  if(s.frame==10){look("the extinguisher on its wall",{16.4f,6.2f},1.6f,kPi*.5f,-4);look("the fan",{17.2f,11.3f},1.6f,0,4);look("the crystal",{12.8f,3.9f},1.6f,kPi*.5f,-14);}
  if(s.frame==150)look("the crystal drinks",{12.8f,4.2f},1.5f,kPi*.5f,-16);
  if(s.frame==600)look("the man on the mat",{17.6f,20.6f},1.7f,-.9f,-6);
  if(s.frame==690)look("the store, full",{21.8f,11.9f},1.6f,kPi,0);
  if(s.frame==1060)look("the store, with the fan on",{21.8f,11.9f},1.6f,kPi,0);},
 .metrics=[](Scene& s,Report& r){auto& w=seen()[&s];r.check("an extinguisher hangs by the store",w.hung>=0);r.check("the crystal drinks the crate's fire",w.drained>.8f,std::to_string(w.drained));r.check("and gives it back",w.arc);
  r.check("the store fills with smoke",w.thick>8,std::to_string(w.thick));r.check("the fan gets ahead of it, with everything still burning",w.after<w.thick*.75f,std::to_string(w.after));r.check("the man on the mat goes to see what is burning",w.looked);seen().erase(&s);}});
}
}
