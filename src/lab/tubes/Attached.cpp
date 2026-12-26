// Things that are attached (game/Attached.cpp): they hold for as long as nobody touches them, and then they do not.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/EngineRegressionScene.h"
#include "world/CampaignKit.h"
#include "world/ModelIds.h"
#include <cmath>
#include <fstream>
#include <memory>
namespace retro::lab { namespace {
bool numbers(){
 std::ofstream o("attached.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<std::endl;ok&=pass;};
 // A wall down the middle, and a clock on it at eye level.
 auto room=[](int how,int which=model::lab_wall_clock,float z=1.6f,bool fixture=true){auto m=regression::room();m->definition.playerStart={3,3};kit::wall(*m,4,11.8f,20,12,0,3);auto t=std::make_shared<EntityTraits>();t->attached=static_cast<signed char>(how);t->mass=2;
  const auto d=Game::propTraits(which).size;const Vec2 at{12,12+d[1]*.5f+.01f};
  if(fixture){retro::Fixture f{which,at,z,d[0],d[1],d[2],0,false};f.traits=t;m->fixtures.push_back(f);}
  else{ClutterSpawn c{ClutterModelKind,at,z,0,which,d[0],d[1],d[2]};c.traits=t;m->clutterSpawns.push_back(c);}
  auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);return g;};
 auto run=[](Game& g,float s){for(int i=0;i<int(s*60);++i)g.update({},1/60.f);};
 auto up=[](Game& g){const auto& c=LabAccess::clutter(g);return c.size()==1&&c[0].hung&&std::fabs(c[0].z-1.6f)<.01f;};
 for(bool fixture:{true,false}){auto g=room(2,model::lab_wall_clock,1.6f,fixture);const bool was=up(*g);run(*g,3);check(was&&up(*g),std::string(fixture?"a FIXTURE":"a CLUTTER")+" with attached=yes stays on its wall, held by nothing");}
 {auto g=room(0);run(*g,2);const auto& c=LabAccess::clutter(*g);check(c.empty()||!c[0].hung,"attached=no is not attached");}
 {auto g=room(2);const float roll=LabAccess::clutter(*g)[0].roll;LabAccess::knock(*g,0,{0,1.4f,0});float most=0;for(int i=0;i<20;++i){g->update({},1/60.f);most=std::max(most,std::fabs(LabAccess::clutter(*g)[0].roll-roll));}run(*g,3);
  check(up(*g)&&most>.01f&&most<.12f&&std::fabs(LabAccess::clutter(*g)[0].roll-roll)<.003f,"a tap rocks it (by "+std::to_string(most)+") and it hangs straight again");}
 for(int how=1;how<=3;++how){auto g=room(how);LabAccess::knock(*g,0,{0,2*2.f,0});run(*g,2);const auto& c=LabAccess::clutter(*g)[0];const bool off=!c.hung;check(off==(how<3),"a 2 m/s blow "+std::string(how<3?"takes down":"does not take down")+(how==1?" a loose one":how==2?" an ordinary one":" a firm one"));if(off)check(c.z<.3f&&!c.pinned,"and it falls to the floor like anything else");}
 {auto g=room(3);LabAccess::blast(*g,{12,13.2f,1.4f});run(*g,2);const auto& c=LabAccess::clutter(*g);check(c.empty()||c[0].broken||!c[0].hung,"a grenade takes down a firm one");}
 {auto g=room(2);auto& all=LabAccess::clutter(*g);Clutter c;c.kind=7;c.model=model::wooden_crate;c.dims={.4f,.4f,.4f};c.pos={12,14};c.z=1.55f;auto t=std::make_shared<EntityTraits>();t->mass=9;c.traits=t;c.velocity={0,-8};c.vz=1.f;all.push_back(c);run(*g,2);check(!all[0].hung,"a crate thrown at it takes it down");}
 {auto g=room(2);auto& p=LabAccess::player(*g);p.pos={12,13};p.angle=-kPi*.5f;run(*g,.1f);LabAccess::hold(*g,0);run(*g,.4f);check(LabAccess::held(*g)==0&&!LabAccess::clutter(*g)[0].hung,"a hand takes it");}
 {auto g=room(2);auto& p=LabAccess::player(*g);p.pos={12,16};p.angle=-kPi*.5f;run(*g,.1f);const bool pulled=LabAccess::glovePull(*g,0);run(*g,.3f);check(pulled&&!LabAccess::clutter(*g)[0].hung,"the Physgloves take it from across the room");}
 {auto g=room(2);run(*g,.5f);const auto still=LabAccess::encodeSave(*g);LabAccess::knock(*g,0,{0,8,0});run(*g,2);const auto down=LabAccess::encodeSave(*g);auto h=room(2);const bool a=LabAccess::decodeSave(*h,still);run(*h,1);const bool there=up(*h);const bool b=LabAccess::decodeSave(*h,down);run(*h,1);
  int on=0,floor=0;for(const auto& c:LabAccess::clutter(*h)){on+=c.hung;floor+=!c.hung&&c.z<.3f;}check(a&&there&&b&&on==0&&floor==1,"saved on the wall it loads on the wall, saved on the floor it loads on the floor (on "+std::to_string(on)+", floor "+std::to_string(floor)+")");}
 // Sunk 8 cm into the floor on purpose.
 {auto g=room(0,model::wooden_crate,-.08f,false);auto& c=LabAccess::clutter(*g)[0];const float z=c.z;c=LabAccess::clutter(*g)[0];run(*g,4);check(c.sleeping&&std::fabs(c.z-z)<.001f,"a crate sunk into the floor sleeps where it was put");
  LabAccess::knock(*g,0,{0,3,0});float most=0;for(int i=0;i<180;++i){g->update({},1/60.f);most=std::max(most,LabAccess::clutter(*g)[0].z);}check(LabAccess::clutter(*g)[0].z>-.02f&&most<.35f,"touched, it is a crate: up out of the floor and no higher than "+std::to_string(most));}
 // A cable between two clips.
 for(int how:{2,3}){auto m=regression::room();m->definition.playerStart={3,3};ClothSpec c;c.kind=ClothKind::Cable;c.at={10,12,2.5f};c.to={13,12,2.5f};c.attached=static_cast<signed char>(how);m->cloths.push_back(c);Game g(regression::campaign(m));LabAccess::setGod(g,true);run(g,1);std::vector<Point3> at;
  LabAccess::clothBeads(g,0,at);const bool hung=at.size()>3&&std::fabs(at.back().z-2.5f)<.01f;LabAccess::shootCloth(g,{13,10,2.5f},{13,14,2.5f});run(g,3);LabAccess::clothBeads(g,0,at);const bool fell=at.back().z<1.f,held=std::fabs(at.front().z-2.5f)<.01f;
  check(hung&&held&&fell==(how==2),how==2?"a cable shot off one clip hangs from the other":"a firm one stays on its clip");
  if(how==2){const auto save=LabAccess::encodeSave(g);Game h(regression::campaign(m));const bool a=LabAccess::decodeSave(h,save);run(h,1);LabAccess::clothBeads(h,0,at);check(a&&at.back().z<1.f&&std::fabs(at.front().z-2.5f)<.01f,"and still does after a load");
   LabAccess::blast(g,{10,12.3f,2.3f});run(g,3);LabAccess::clothBeads(g,0,at);check(at.front().z<1.f,"a grenade by the other clip brings down the rest");}}
 o<<(ok?"PASS":"FAIL")<<std::endl;return ok;}
const bool registered=add({.name="attached",.summary="clocks, extinguishers, sunken crates and cables: still until touched, then loose; saved either way",.needsGpu=false,.standalone=numbers});
}}
