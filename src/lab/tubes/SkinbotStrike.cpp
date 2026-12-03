// The skinbot's strike filmed from the side: it stares, rears its blade back, stabs, lifts and tears free. The rules
// are in the skinbot-hunt tube; this one is for looking at (and for the artist and the testers).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/SkinbotWalker.h"
#include "game/EngineRegressionScene.h"
#include <cmath>
#include <cstdio>
namespace retro::lab { namespace {
constexpr int Frames=420;
const bool strikeView=add({
 .name="skinbot-strike-view",.summary="the skinbot's stare, rear, stab, impale and release, filmed from the side",
 .fixtures={"skinbot-strike-view"},
 .author=[](Scene&,AuthoredMapData& m){
  m.fixtures.push_back({skinbot::Model,{5.8f,10.f},0,2.36f,3.10f,2.4f,1.5707963f,false});   // facing +x, toward the player
  m.recordFields[recordFieldKey("FIXTURE","",0)].push_back({"skinbot.hunt","strike_view_hunt"});},
 .setup=[](Scene& s){Game& g=s.g();LabAccess::setGod(g,true);LabAccess::playerCamera(g);g.setState(stateId("strike_view_hunt"));
  auto& p=LabAccess::player(g);p.pos={7.4f,10.f};p.z=0;p.angle=3.14159265f;p.pitch=0;},
 .step=[](Scene& s,float){Game& g=s.g();
  // Stand still where it can reach, looking at it; a quarter turn round, so the blade is seen edge on.
  auto& p=LabAccess::player(g);const auto* held=g.skinbotWalker();if(held&&held->hooking)s.board["held"]=1;
  if(s.frame<300&&!s.board["held"]){p.pos={7.4f,10.f};p.angle=3.14159265f;p.pitch=0;}   // (let go once it has hold: the lift is the point)
  s.renderer->setBodyOrbit(4.4f,1.5708f);
  if(const auto* w=g.skinbotWalker()){
   const auto tip=w->bladeAt(skinbot::ArmR);s.board["rear"]=std::max(s.board["rear"],double(tip.z-w->z));
   s.board["hooked"]=std::max(s.board["hooked"],w->hooking?1.0:0.0);s.board["lift"]=std::max(s.board["lift"],double(g.player().z));
   s.board["quiver"]=std::max(s.board["quiver"],double(w->curse.quiver));
   if(w->hooking){const auto& b=g.player();const auto drawn=w->toWorld(w->lean(w->legPose(skinbot::ArmR).at[3]));   // the blade as it is drawn, not as it is asked for
    const double gap=std::hypot(std::hypot(drawn.x-b.pos.x,drawn.y-b.pos.y),drawn.z-(b.z+b.eye*.68f));
    if(w->legPose(skinbot::ArmR).reached==false)s.board["unreached"]+=1;
    s.board["tipGapSum"]+=gap;s.board["tipGapN"]+=1;s.board["tipGapMax"]=std::max(s.board["tipGapMax"],gap);
    if(s.board["tipGapN"]==20)s.board["tipGapAt20"]=gap;}}},
 .capture=[](Scene& s,const Frame&){const auto* w=s.g().skinbotWalker();const bool held=w&&w->hooking;
  // Every tenth frame, and every third while it has hold of the player (the part worth looking at).
  if((held&&s.frame%3==0)||s.frame%10==0){char l[16];std::snprintf(l,sizeof l,"%c%03d",held?'h':'s',s.frame);s.shoot(l);}},
 .metrics=[](Scene& s,Report& r){
  r.check("the blade rears up over its body before the stab",s.board["rear"]>1.6,std::to_string(s.board["rear"]));
  r.check("it takes hold of the player and lifts them",s.board["hooked"]>0&&s.board["lift"]>.3,std::to_string(s.board["lift"]));
  const double mean=s.board["tipGapN"]>0?s.board["tipGapSum"]/s.board["tipGapN"]:99;
  r.check("the blade is in the player while it holds them (mean distance from the chest, metres)",mean<.25,std::to_string(mean)+" worst "+std::to_string(s.board["tipGapMax"])+" frames out of reach "+std::to_string(int(s.board["unreached"])));
  r.check("it shudders on the blade",s.board["quiver"]>.9,std::to_string(s.board["quiver"]));},
 .teardown=[](Scene& s){s.renderer->setBodyOrbit(0,0);}
});
}}
namespace retro::lab { namespace {
// `summon skinbot` on an empty map: it must stand in front of the player and be drawn, with no placed model to draw it by.
const bool summonView=add({
 .name="skinbot-summon-view",.summary="a skinbot made by the console is drawn where it stands and walks its beat",
 .fixtures={"skinbot-summon-view"},
 .setup=[](Scene& s){Game& g=s.g();LabAccess::setGod(g,true);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);p.pos={6.f,12.f};p.z=0;p.angle=0;p.pitch=0;
  LabAccess::console(g,"summon skinbot ai=idle");s.board["made"]=g.skinbotSummoned()?1:0;},
 .step=[](Scene& s,float){Game& g=s.g();auto& p=LabAccess::player(g);p.pos={6.f,12.f};p.angle=0;p.pitch=0;
  if(const auto* w=g.skinbotWalker())s.board["dist"]=std::hypot(w->x-p.pos.x,w->y-p.pos.y);},
 .capture=[](Scene& s,const Frame&){if(s.frame==30||s.frame==140)s.shoot(s.frame==30?"summoned-1":"summoned-2");},
 .metrics=[](Scene& s,Report& r){
  r.check("the console made one",s.board["made"]>0);
  r.check("it stands in front of the player",s.board["dist"]>2.f&&s.board["dist"]<9.f,std::to_string(s.board["dist"]));}
});
}}
