// Chapter 2 Engineering's hunts, run in the real rooms: the robotics hall's caged robots (192) wake row by row, leave their
// cages and reach the player; the skin stealer leaves its place in the hall (192) and in the meat hall (197).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/SkinbotWalker.h"
#include <cmath>
#include <string>

namespace retro::lab { namespace {
struct Seen {Vec2 start{};float moved=0,closest=99;Vec2 end{};};
struct HuntResult {std::vector<Seen> bots;int dormantEarly=0;bool d4Asleep=true,d4Seen=false;float d4Moved=0;bool walker[2]{};float walkerMoved[2]{},walkerNear[2]{99,99};Vec2 walkerStart[2]{};bool walkerSeen[2]{};};
thread_local HuntResult hunt;
constexpr int Hall=90,Meat=150;   // a frame is one second of play; the hall first, then the meat hall
void place(Game& g,Vec2 at,float z,float yaw){auto& p=LabAccess::player(g);p.pos=at;p.z=z;p.angle=yaw;p.pitch=0;}
void watchWalker(Game& g,int i){
  if(const auto* w=g.skinbotWalker()){hunt.walker[i]=true;const Vec2 at{w->x,w->y};
    if(!hunt.walkerSeen[i]){hunt.walkerSeen[i]=true;hunt.walkerStart[i]=at;}
    hunt.walkerMoved[i]=std::max(hunt.walkerMoved[i],length(at-hunt.walkerStart[i]));hunt.walkerNear[i]=std::min(hunt.walkerNear[i],length(at-g.player().pos));}}
const bool registered=add({
  .name="engineering-hunt",
  .summary="Engineering's caged robots wake, get out and reach the player; the skin stealer hunts in 192 and 197",
  .fixtures={"engineering-hunt"},
  .setup=[](Scene& s){hunt={};Game& g=s.g();LabAccess::setGod(g,true);LabAccess::loadLevel(g,192);LabAccess::playerCamera(g);place(g,{12.f,19.6f},-15.f,-1.57f);
    for(const auto& e:LabAccess::enemies(g))if(!e.companion())hunt.bots.push_back({e.pos});}, // D4, the ally, is not one of the caged
  .step=[](Scene& s,float){
    Game& g=s.g();
    if(s.frame==Hall){LabAccess::loadLevel(g,197);g.setState(stateId("eng_upper_sealed"));LabAccess::playerCamera(g);}
    const bool hall=s.frame<Hall;
    for(int i=0;i<20;++i){
      if(hall)place(g,{12.f,19.6f},-15.f,-1.57f);else place(g,{21.f,12.f},-21.f,2.6f);
      g.update({},.05f);
      if(hall){const auto& list=LabAccess::enemies(g);
        for(size_t e=0;e<list.size()&&e<hunt.bots.size();++e){auto& b=hunt.bots[e];b.moved=std::max(b.moved,length(list[e].pos-b.start));b.end=list[e].pos;b.closest=std::min(b.closest,length(list[e].pos-g.player().pos));}}
      if(hall)for(const auto& e:LabAccess::enemies(g))if(e.companion()){hunt.d4Seen=true;hunt.d4Asleep&=e.sleeping();hunt.d4Moved=std::max(hunt.d4Moved,length(e.pos-Vec2{16.7f,7.f}));}
      watchWalker(g,hall?0:1);
    }
    if(s.frame==1)for(const auto& b:hunt.bots)hunt.dormantEarly+=b.moved<.1f;
  },
  .capture=[](Scene& s,const Frame&){for(int f:{2,8,12,24,40,60,92,100,120,140})if(s.frame==f)s.shoot((f<Hall?"hall-":"meat-")+std::to_string(f)+"s");},
  .metrics=[](Scene&,Report& r){
    r.check("six robots stand in the cages",hunt.bots.size()==6,std::to_string(hunt.bots.size()));
    r.check("D4 hangs untouched until repaired",hunt.d4Asleep&&hunt.d4Moved<.1f,"asleep "+std::to_string(hunt.d4Asleep)+" moved "+std::to_string(hunt.d4Moved)+" companion "+std::to_string(hunt.d4Seen));
    r.check("they stand still until their row wakes",hunt.dormantEarly==6,std::to_string(hunt.dormantEarly));
    int out=0,reached=0;std::string each;
    for(const auto& b:hunt.bots){out+=b.moved>2.5f||b.closest<2.5f;reached+=b.closest<2.5f;each+=" from "+std::to_string(b.start.x)+","+std::to_string(b.start.y)+" to "+std::to_string(b.end.x)+","+std::to_string(b.end.y)+" moved "+std::to_string(b.moved)+" near "+std::to_string(b.closest)+";";}
    r.check("every robot leaves its cage",out==6,std::to_string(out)+each);
    r.check("robots reach the player",reached>=3,std::to_string(reached));
    for(int i=0;i<2;++i){const std::string room=i?"meat hall (197)":"robotics hall (192)";
      r.check("the skin stealer is in the "+room,hunt.walker[i]);
      r.check("it leaves its place and comes close in the "+room,hunt.walkerMoved[i]>3&&hunt.walkerNear[i]<4,"moved "+std::to_string(hunt.walkerMoved[i])+" near "+std::to_string(hunt.walkerNear[i]));}
  }
});
}}
