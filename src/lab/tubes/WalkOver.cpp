// A panel off a robot's cage lies on the floor in 192. Thirty kilos, five centimetres thick, and it stopped the player like a
// wall and rocked him against the cage until he gave up. The chapter robot found it. What lies flat is walked over.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <fstream>
namespace retro::lab { namespace {
bool walkOver(){
 std::ofstream o("walk-over.txt");bool good=true;const auto say=[&](bool ok,const std::string& t){good&=ok;o<<(ok?"ok   ":"BAD  ")<<t<<std::endl;};
 for(const bool standing:{false,true})for(const float x:{16.18f,16.75f,17.2f})for(const bool north:{true,false}){
  Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,192);LabAccess::playerCamera(g);auto& list=LabAccess::clutter(g);int panel=-1;for(int i=0;i<int(list.size());++i)if(list[size_t(i)].model==253&&std::fabs(list[size_t(i)].pos.y-9.42f)<.1f)panel=i;
  if(panel<0){say(false,"no panel in front of the cage");break;}
  // The control: the same panel stood on its edge is a wall and has to stay one.
  if(standing){auto& c=list[size_t(panel)];c.roll=0;c.yaw=0;c.pitch=0;c.sleeping=true;c.pos.y=9.42f;}
  for(int i=0;i<30;++i)g.update({},1.f/60);const Vec2 was=list[size_t(panel)].pos;
  auto& p=LabAccess::player(g);p.pos={x,north?8.36f:10.72f};p.z=-15;p.angle=north?kPi*.5f:-kPi*.5f;const float from=p.pos.y;InputState on{};on.forward=true;float side=0;for(int i=0;i<40;++i){g.update(on,1.f/60);side=std::max(side,std::fabs(g.player().pos.x-x));}
  const float went=std::fabs(g.player().pos.y-from),slid=length(list[size_t(panel)].pos-was);
  say(standing?went<1.7f:went>1.8f&&side<.1f&&slid<.05f,std::string(standing?"control, on its edge, stops him: ":"walks over it: ")+(north?"north":"south")+" from x "+std::to_string(x)+" went "+std::to_string(went)+" m, "+std::to_string(side)+" aside, the panel moved "+std::to_string(slid));}
 // Shut in a wall under the floor, leaning on it. Nobody gets here on foot, but the climbing code asked the floor over his head
 // for a lower ledge and never stopped asking. Coming back from this at all is the test.
 {Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,192);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);p.pos={16.18f,11.f};p.z=-15;p.angle=-kPi*.5f;InputState on{};on.forward=true;for(int i=0;i<240;++i){on.jump=i%40==0;g.update(on,1.f/60);}say(true,"in a wall under the floor: still answering, at "+std::to_string(g.player().pos.y)+","+std::to_string(g.player().z));}
 o<<(good?"PASS":"FAIL")<<std::endl;return good;}
const bool registered=add({.name="walk-over",.summary="A heavy panel lying flat is walked over; the same panel on its edge is a wall",.needsGpu=false,.standalone=walkOver});
}}
