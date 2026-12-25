// Rooms with one way out. The chapter robot repaired D4, followed him into the cold store (198), and spent sixteen minutes
// steering at the spot he stood on. A person slides round him there. In a door a metre wide nobody would. And the reactor shaft (87-90), which had no way out at all.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <fstream>
namespace retro::lab { namespace {
bool oneDoor(){
 std::ofstream o("one-door.txt");bool good=true;const auto say=[&](bool ok,const std::string& what){good&=ok;o<<(ok?"ok   ":"BAD  ")<<what<<std::endl;};
 // A one-metre door in 195, where nobody slides round anybody.
 for(const bool busy:{true,false})for(const int from:{-1,1}){if(busy&&from<0)continue;   // (from the north he strolls off by himself)
  Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,195);LabAccess::playerCamera(g);   // (no developer mode: it is "peaceful", which removes him on the first frame, and this passed)
  Game home;LabAccess::loadLevel(home,192);Enemy* him=nullptr;for(auto& e:LabAccess::enemies(home))if(e.companion())him=&e;if(!him){say(false,"no companion in 192");break;}
  for(const char* on:{"eng_d4_head","eng_d4_arm","eng_d4_leg","eng_d4_drive"})g.setState(stateId(on),1);g.setState(stateId("d4_order"),1);
  World& w=LabAccess::world(g);for(int i=0;i<int(w.doors().size());++i)w.openDoor(i);for(int i=0;i<60;++i)g.update({},.05f);
  const float floor=w.floorHeight(9,6.5f);auto& p=LabAccess::player(g);p.pos={9.f,6.5f+1.9f*float(from)};p.z=w.floorHeight(p.pos.x,p.pos.y);const float face=from<0?kPi*.5f:-kPi*.5f;p.angle=face;   // from here on he looks at the far side of the opening, as people do
  Enemy walk=*him;walk.pos=walk.home=walk.waypoint={9.f,6.5f+.25f*float(from)};walk.z=walk.homeZ=floor;walk.originLevel=192;walk.originHome=him->home;LabAccess::enemies(g).push_back(walk);
  for(int i=0;i<4;++i)g.update({},.05f);if(busy)g.setState(stateId("d4_order"),4);
  const auto where=[&]{std::string t="nobody";for(const auto& e:LabAccess::enemies(g))if(e.companion())t=std::to_string(e.pos.x)+","+std::to_string(e.pos.y);return t;};const std::string began=where();
  InputState on{};on.forward=true;float took=0;bool out=false;for(;took<15&&!out;took+=1.f/60){auto& me=LabAccess::player(g);const Vec2 to=Vec2{9.f,6.5f-1.6f*float(from)}-me.pos;me.angle=std::atan2(to.y,to.x);g.update(on,1.f/60);out=(g.player().pos.y-6.5f)*float(from)<-1.2f;}
  const std::string tale=std::string(from<0?"going south":"going north")+", he starts at "+began+" and ends at "+where()+", me at "+std::to_string(g.player().pos.x)+","+std::to_string(g.player().pos.y)+", "+(out?std::to_string(took)+" s":"never through");
  say(began!="nobody"&&(busy?!out:out&&took<8),std::string(busy?"control, he is on a job and stays put: ":"he gets out of the doorway: ")+tale);}
 for(const int room:{87,88,89,90}){Game g;LabAccess::setGod(g,false);LabAccess::loadLevel(g,room);LabAccess::playerCamera(g);const Vec2 over=room==87?Vec2{12,12}:room==88?Vec2{12,12}:Vec2{12,12};
  const float hp=g.player().health;for(int i=0;i<40;++i)g.update({},.05f);say(g.player().health>=hp,std::to_string(room)+": nothing hurts on the walkway");
  auto& p=LabAccess::player(g);p.pos=over;p.z=-24;p.grounded=false;float t=0;for(;t<6&&g.player().health>0;t+=.05f)g.update({},.05f);say(g.player().health<=0,std::to_string(room)+": the shaft kills, after "+std::to_string(t)+" s");}
 o<<(good?"PASS":"FAIL")<<std::endl;return good;}
const bool registered=add({.name="one-door",.summary="A companion in the only doorway gets out of it, and a fall down the reactor shaft is the end of it",.needsGpu=false,.standalone=oneDoor});
}}
