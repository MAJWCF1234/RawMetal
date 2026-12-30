// What the things in the company store are worth, in ore. One to four people work the Claim (the Starter Map as shipped) with
// the keys, running until they are winded, once with nothing in them and once each on a Volt Mine, a field meal and both.
// store-worth.txt has the table the prices in world/Goods.h are set from (docs/Systems/operations.md).
//
// They are quick and they never argue, get lost, or stop to look at anything. People are slower, so what a thing is worth here is the most it is
// worth. The checks are the ones a price has to live by: a crew that just makes the quota can buy everybody something, and
// a thing costs less than it can bring in, or nobody would, but not so much less that not buying it is a mistake.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "world/CustomCampaign.h"
#include "world/Goods.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
namespace retro::lab {
namespace {
std::string n1(double v,int d=1){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Hand {std::unique_ptr<net::Session> line;std::unique_ptr<Game> g;int wants=-1,tries=0;float busy=0,stuck=0,side=1,held=0;bool pressed=false;Vec2 last{};std::vector<int> bad;};
struct Shift {double quota=-1;};
constexpr float dt=1/60.f;constexpr int Seconds=240;
Shift work(std::ostream& o,const std::shared_ptr<const CustomCampaign>& map,const std::filesystem::path& maps,const std::filesystem::path& saves,int claim,int crew,bool volt,bool meal){
 net::LoopbackHub hub;std::vector<Hand> all;InputState still;const auto S=[](const char* s){return stateId(s);};
 for(int i=0;i<crew;++i){Hand h;h.line=hub.connect("P"+std::to_string(i));h.g=std::make_unique<Game>(map);LabAccess::customMaps(*h.g,maps.wstring(),map);h.g->setSaveDirectory(saves.wstring());h.g->setNetSession(h.line.get());all.push_back(std::move(h));}
 const auto tick=[&](int n){for(int i=0;i<n;++i)for(auto& h:all)h.g->update(still,dt);};
 tick(1);{net::HostOptions h;h.mode=net::Mode::Coop;h.map="Starter Map.rmc";std::ifstream in(maps/"Starter Map.rmc",std::ios::binary);const std::string b((std::istreambuf_iterator<char>(in)),{});h.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(b.data()),b.size());all[0].line->host(h);}
 tick(2);for(size_t i=1;i<all.size();++i){all[i].line->joinCode(all[0].line->lobby().joinCode);for(int k=0;k<1200&&!(all[i].g->match()&&all[i].g->match()->started());++k)tick(1);}tick(60);
 Game& host=*all[0].g;const Vec2 here=host.chunkOffset(claim);for(size_t i=0;i<all.size();++i)LabAccess::placeSeat(host,LabAccess::seat(*all[i].g),claim,{here.x+7+1.2f*float(i),here.y+8.6f,.05f});
 for(int k=0;k<900;++k){bool in=true;for(auto& h:all)in&=h.g->level()==claim;if(in)break;tick(1);}
 for(auto& h:all)if(h.g->level()!=claim)return {};
 // The door to the gallery needs a cell in the wall, and somebody has seen to it: that errand is the same with a drink or without.
 LabAccess::setState(host,S("claim_power"),1);LabAccess::setState(host,S("claim_start"),1);tick(30);
 for(auto& h:all){if(volt)LabAccess::takeGood(*h.g,S("volt_mine"));if(meal)LabAccess::takeGood(*h.g,S("field_meal"));}
 const Vec2 cart{11,10.4f},outside{18,13.7f},inside{18,17.9f};
 const auto steer=[&](Hand& h,Vec2 to,float close,InputState& in){const Vec2 me=h.g->player().pos;const Vec2 d=to-me;auto& p=LabAccess::player(*h.g);p.angle=std::atan2(d.y,d.x);p.pitch=length(d)<2.5f?-std::atan2(1.3f,std::max(.3f,length(d)))*140:0.f;if(length(d)<=close)return true;in.forward=in.sprint=true;
  if(length(me-h.last)<.004f)h.stuck+=dt;else h.stuck=std::max(0.f,h.stuck-dt);h.last=me;if(h.stuck>.3f){(h.side>0?in.right:in.left)=true;if(h.stuck>1.1f){h.stuck=0;h.side=-h.side;}}return false;};
 const auto go=[&](Hand& h,Vec2 to,float close,InputState& in){const Vec2 me=h.g->player().pos;const bool there=to.y>15.4f,in_=me.y>15.4f;
  // The open door stands in the gallery like a very short wall. Walk past it before turning.
  if(there&&in_&&me.y<17.6f&&std::fabs(me.x-18)<1.6f){steer(h,{18,18.3f},.2f,in);return false;}
  if(there==in_)return steer(h,to,close,in);
  const Vec2 a=there?outside:inside,b=there?inside:outside;if(std::fabs(me.x-18)>.45f||(there?me.y<13.2f:me.y>18.4f))steer(h,a,.3f,in);else steer(h,b,.2f,in);return false;};
 const auto think=[&](Hand& h){InputState in{};Game& g=*h.g;auto& props=LabAccess::clutter(g);h.busy-=dt;const auto press=[&]{if(h.busy<=0&&!h.pressed){in.use=true;h.pressed=true;h.busy=.5f;}else h.pressed=false;};if(h.busy>0)h.pressed=false;
  // Let go when the lump is over the cart, not when the feet are near it: picked up beside the cart it is still behind you.
  if(g.holdingClutter()){h.held+=dt;const bool over=h.wants>=0&&h.wants<int(props.size())&&length(props[size_t(h.wants)].pos-cart)<1.2f;
   if(go(h,cart,1.4f,in)&&(over||h.held>6)){press();if(in.use){h.wants=-1;h.tries=0;h.held=0;}}return in;}
  h.held=0;
  if(h.wants>=0&&(h.wants>=int(props.size())||props[size_t(h.wants)].broken||(props[size_t(h.wants)].pinned&&!props[size_t(h.wants)].inRock())))h.wants=-1;
  // The big ones first, while the drink lasts. Whoever has played one shift knows that.
  if(h.wants<0){float best=-1e9f;for(int i=0;i<int(props.size());++i){const auto& c=props[size_t(i)];if(c.broken||!c.traits||c.traits->worth<=0||length(c.pos-cart)<1.5f||std::count(h.bad.begin(),h.bad.end(),i)>0)continue;
    bool taken=false;for(const auto& o:all)taken|=&o!=&h&&o.wants==i;if(taken)continue;const float v=float(c.traits->worth)/(length(c.pos-cart)*2+(c.pos.y>15.4f?8.f:0.f)+length(c.pos-g.player().pos)*.2f);if(v>best)best=v,h.wants=i;}h.stuck=0;}
  if(h.wants<0&&!h.bad.empty()){h.bad.clear();return in;}   // nothing else left: have another go at the ones that would not come
  if(h.wants<0){go(h,{8.5f,9.f},.6f,in);return in;}
  // In the rock: three swings of a pick, at a pick's pace. Fetching the pick is left out, and so is putting it down.
  if(const auto& c=props[size_t(h.wants)];c.inRock()){if(go(h,c.pos,1.5f,in)&&h.busy<=0){const Vec2 v=c.pos-g.player().pos;const float l=std::max(.1f,length(v));LabAccess::knock(g,h.wants,Point3{v.x/l*12,v.y/l*12,0});h.busy=.62f/LabAccess::swingCost(g);}else if(h.stuck>1){h.bad.push_back(h.wants);h.wants=-1;}return in;}
  if(go(h,props[size_t(h.wants)].pos,.95f,in)){press();if(in.use&&++h.tries>4){h.bad.push_back(h.wants);h.wants=-1;h.tries=0;}}return in;};
 Shift out;for(int t=0;t<Seconds*60&&LabAccess::scriptState(host,S("shift_on"))==1;++t){
  // Whoever went first pushed the door open and it was never shut again.
  for(auto& h:all)if(!h.g->world().doors().empty()&&h.g->world().doors()[0].open<.95f)LabAccess::world(*h.g).setDoor(0,1,true);
  std::vector<InputState> keys;for(auto& h:all)keys.push_back(think(h));for(size_t i=0;i<all.size();++i)all[i].g->update(keys[i],dt);
  if(crew==1&&t%600==0&&t<=3600){auto& h=all[0];const Vec2 me=h.g->player().pos;o<<"    "<<t/60<<" s at "<<n1(me.x)<<','<<n1(me.y)<<" wants "<<h.wants<<(h.g->holdingClutter()?" carrying":"")<<(h.g->winded()?" winded":"")<<" stuck "<<n1(h.stuck)<<" door "<<n1(host.world().doors().empty()?-1:host.world().doors()[0].open)<<'\n';}
  const int ore=LabAccess::scriptState(host,S("claim_ore"));if(ore>=100){out.quota=t*dt;break;}}
 for(auto& h:all)h.g->setNetSession(nullptr);return out;}
bool worth(int crew){
 namespace fs=std::filesystem;std::ofstream o("store-worth.txt");bool ok=true;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 const fs::path maps=fs::path(labRoot())/"custom maps",saves=fs::current_path()/"store-saves";std::error_code ec;fs::create_directories(saves,ec);
 const auto map=loadCustomCampaignFile(maps/"Starter Map.rmc");int claim=-1;for(size_t i=0;i<map->maps.size();++i)if(map->maps[i]->name=="Starter Map / The Claim")claim=int(i);if(claim<0){check(false,"the Claim is on the map");return false;}
 const char* names[]={"nothing","volt mine","field meal","both"};double quota[4]{};
 for(int k=0;k<4;++k){const auto r=work(o,map,maps,saves,claim,crew,k&1,k&2);quota[k]=r.quota;
  o<<"  "<<crew<<(crew>1?" people, ":" person, ")<<names[k]<<": a hundred in "<<n1(r.quota)<<" s\n";o.flush();}
 int price[2]{};for(const auto& g:stockGoods()){if(g.id==stateId("volt_mine"))price[0]=g.price;if(g.id==stateId("field_meal"))price[1]=g.price;}
 check(quota[0]>0&&quota[0]<Seconds,"the quota can be made on nothing");
 // What the seconds it saved would have dug, shared out: everybody drank one.
 double worthOf[4]{};for(int k=1;k<4;++k){worthOf[k]=(quota[0]-quota[k])/std::max(1.,quota[0])*100/crew;o<<"  "<<names[k]<<" is worth "<<n1(worthOf[k])<<" ore to each of them by the time the quota is in\n";}
 check(quota[1]>0&&quota[1]<=quota[0]+1&&quota[3]<=quota[0]+1,"a drink does not make anybody slower");
 check(price[0]*4<=100&&price[1]*4<=100,"a crew of four that just makes it can buy everybody one thing");
 if(crew==1)check(price[0]<worthOf[1]*.8,"on your own a Volt Mine brings in more than it costs, by enough for a person to notice: "+std::to_string(price[0])+" for "+n1(worthOf[1]));
 if(crew==4)check(price[0]>worthOf[1]*.7,"with four of you it is not free ore: "+std::to_string(price[0])+" for "+n1(worthOf[1]));
 fs::remove_all(saves,ec);return ok;}
// Crews are tubes of their own: they have nothing to say to each other, and four people take four times as long.
const bool registered=[]{for(int crew:{1,2,4})add({.name="store-worth-"+std::to_string(crew),.summary="what the company store's goods are worth in ore: a crew of "+std::to_string(crew)+" works the Claim with and without them (store-worth.txt)",.needsGpu=false,.standalone=[crew]{return worth(crew);}});return true;}();
}
}
