// Chapter 2 on foot. Every room from the Research Intake to the Chapter 3 door (68 to 109, and Engineering, 182 to 203): from
// each way in to each way out, a route is planned over the floor and then walked with the player's own keys: forward, crouch and
// E. A plan alone proves nothing, and a border test alone doesn't either; the desk is always in the middle of the room.
// Locked doors are opened for it and named, since the walk is about the floor and not the plot. chapter-walk-*.txt, one line a walk.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/ai/Navigation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <queue>
#include <memory>
#include <set>
#include <tuple>
#include <vector>
namespace retro::lab {
namespace {
constexpr float Cell=.5f,Dt=1/60.f;constexpr int Grid=48;
std::string n1(double v,int d=1){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Way {int other=-1;char side='?';Vec2 in{},out{};float z=0,width=0;};   // out: just over the line, in this room's metres
struct Step {Vec2 at{};float z=0;bool low=false;};
using Key=std::tuple<int,int,int>;   // the square and which floor of it (half metres)
Key key(int x,int y,float z){return {x,y,int(std::lround(z*2))};}
bool open(const Game& g,Vec2 p,float z,float height){return LabAccess::hullFits(g,p,z+.02f,height);}
// Everywhere a person can stand on both sides of a border.
std::vector<Way> waysOut(const Game& g,int level,const std::vector<int>& rooms){
 std::vector<Way> all;const World& w=g.world();
 for(int other:rooms){if(other==level)continue;const Vec2 d=g.chunkOffset(other)-g.chunkOffset(level);const bool ew=std::fabs(std::fabs(d.x)-24)<.01f&&std::fabs(d.y)<.01f,ns=std::fabs(std::fabs(d.y)-24)<.01f&&std::fabs(d.x)<.01f;if(!ew&&!ns)continue;
  const World& next=LabAccess::chunkWorld(g,other);const char side=ew?(d.x>0?'E':'W'):(d.y>0?'S':'N');
  const auto at=[&](float along,float in){return ew?Vec2{d.x>0?24-in:in,along}:Vec2{along,d.y>0?24-in:in};};
  std::map<int,std::vector<std::pair<float,float>>> floors;
  for(float t=.5f;t<23.75f;t+=.25f){std::set<int> seen;for(float h=-26;h<6;h+=.5f){const Vec2 a=at(t,.5f),b=at(t,-.5f);const float z=w.supportBelow(a.x,a.y,h);if(z<h-.6f||!seen.insert(int(std::lround(z*4))).second)continue;
    const Vec2 there=b+g.chunkOffset(level)-g.chunkOffset(other);const float nz=next.supportBelow(there.x,there.y,z+.4f);if(std::fabs(nz-z)>.4f||w.clearanceAbove(a.x,a.y,z+.1f)-z<1.0f||next.clearanceAbove(there.x,there.y,nz+.1f)-nz<1.0f)continue;
    if(!w.fits(a.x,a.y,z+.02f,1.0f)||!next.fits(there.x,there.y,nz+.02f,1.0f))continue;floors[int(std::lround(z*2))].push_back({t,z});}}
  for(auto& [_,spots]:floors){size_t from=0;for(size_t i=1;i<=spots.size();++i)if(i==spots.size()||spots[i].first-spots[i-1].first>.3f){const float a=spots[from].first,b=spots[i-1].first;if(b-a>=.45f){const float mid=(a+b)*.5f;all.push_back({other,side,at(mid,1.1f),at(mid,-1.2f),spots[(from+i-1)/2].second,b-a+.4f});}from=i;}}}
 return all;
}
struct Flood {std::map<Key,std::pair<Key,Step>> seen;};
Key keyOf(const Step& s){return key(int(s.at.x/Cell),int(s.at.y/Cell),s.z);}
// Cheapest way everywhere, where the brink of something costs ten steps and crawling costs three: people keep off edges.
Flood flood(const Game& g,const World& w,Vec2 from,float z,const std::set<Key>& shut={}){
 Flood f;std::map<Key,float> cost;using Next=std::tuple<float,Key,Key,Step>;const auto later=[](const Next& a,const Next& b){return std::get<0>(a)>std::get<0>(b);};
 std::priority_queue<Next,std::vector<Next>,decltype(later)> next(later);const Key start=key(int(from.x/Cell),int(from.y/Cell),z);next.push({0,start,start,{from,z,false}});cost[start]=0;
 while(!next.empty()&&f.seen.size()<20000){const auto [spent,k,parent,here]=next.top();next.pop();if(!f.seen.try_emplace(k,parent,here).second)continue;const int x=std::get<0>(k),y=std::get<1>(k);
  for(int d=0;d<4;++d){const int nx=x+(d==0)-(d==1),ny=y+(d==2)-(d==3);if(nx<0||ny<0||nx>=Grid||ny>=Grid)continue;const Vec2 to{(nx+.5f)*Cell,(ny+.5f)*Cell};bool burns=false;for(const auto& h:w.hazards())burns|=to.x>h.x1&&to.x<h.x2&&to.y>h.y1&&to.y<h.y2;if(burns)continue;
   for(const float height:{Player::StandingHeight,Player::CrouchedHeight,Player::ProneHeight}){const bool low=height<Player::StandingHeight;float end=here.z;if(!aiWalkSegment(w,here.at,here.z,to,height,&end))continue;
    const Key n=key(nx,ny,end);if(f.seen.count(n)||shut.count(n))break;if(!LabAccess::propsClear(g,to,end+.02f,height))continue;
    bool brink=false;for(const Vec2 o:{Vec2{.3f,0},Vec2{-.3f,0},Vec2{0,.3f},Vec2{0,-.3f}})brink|=std::fabs(w.supportBelow(to.x+o.x,to.y+o.y,end+.5f)-end)>.45f;
    const float all=spent+(brink?10.f:low?3.f:1.f);if(auto it=cost.find(n);it!=cost.end()&&it->second<=all)break;cost[n]=all;next.push({all,n,k,{to,end,low}});break;}}}
 return f;
}
std::vector<Step> route(const Flood& f,const Way& to){
 const Key* best=nullptr;float reach=1.1f;for(const auto& [k,v]:f.seen){const float d=length(v.second.at-to.in);if(d<reach&&std::fabs(v.second.z-to.z)<.6f)reach=d,best=&k;}
 std::vector<Step> path;if(!best)return path;for(Key k=*best;;){const auto& v=f.seen.at(k);path.push_back(v.second);if(v.first==k)break;k=v.first;}std::reverse(path.begin(),path.end());return path;
}
bool walk(int first,int last,const char* name){
 std::ofstream o(std::string(name)+".txt");std::vector<int> rooms;for(int i=67;i<=109;++i)rooms.push_back(i);for(int i=182;i<=203;++i)rooms.push_back(i);
 int walks=0,good=0,none=0,shut=0;float metres=0;std::set<std::string> locks;
 for(int level:rooms){if(level<first||level>last||level==67)continue;
  Game scout;scout.setDeveloperMode(true);LabAccess::loadLevel(scout,level);auto ways=waysOut(scout,level,rooms);
  World& plan=LabAccess::world(scout);for(int i=0;i<int(plan.doors().size());++i)plan.openDoor(i);plan.updateDoors(4);
  // A roof and the dirt under a floor both look like somewhere to stand, right at the line. Nobody gets far on either.
  std::vector<Flood> grounds;for(size_t i=0;i<ways.size();){auto f=flood(scout,plan,ways[i].in,ways[i].z);if(f.seen.size()<40)ways.erase(ways.begin()+ptrdiff_t(i));else grounds.push_back(std::move(f)),++i;}
  if(ways.empty()){o<<"FAIL "<<level<<" has no way in\n";++walks;continue;}
  o<<"# "<<level<<": "<<ways.size()<<" ways";for(const auto& w:ways)o<<' '<<w.side<<w.other<<"@"<<n1(w.in.x)<<','<<n1(w.in.y)<<','<<n1(w.z);o<<'\n';
  // Two gaps to the same neighbour at most, the widest: a border with pillars in it is not six ways out.
  {std::vector<int> order;for(int i=0;i<int(ways.size());++i)order.push_back(i);std::sort(order.begin(),order.end(),[&](int a,int b){return ways[size_t(a)].width>ways[size_t(b)].width;});std::map<int,int> had;
   std::vector<Way> w2;std::vector<Flood> g2;for(int i:order)if(had[ways[size_t(i)].other]++<2)w2.push_back(ways[size_t(i)]),g2.push_back(std::move(grounds[size_t(i)]));ways=std::move(w2);grounds=std::move(g2);}
  std::vector<std::pair<int,int>> pairs;for(int i=1;i<int(ways.size());++i)pairs.push_back({0,i}),pairs.push_back({i,0});if(ways.size()==1)pairs.push_back({0,0});
  auto& floods=grounds;std::map<std::pair<int,int>,std::pair<bool,std::string>> between;
  for(const auto& [a,b]:pairs){const Way &in=ways[size_t(a)],&to=ways[size_t(b)];
   if(in.other==to.other&&a!=b)continue;
   if(a==b){o<<"      "<<level<<" is a dead end: "<<floods[size_t(a)].seen.size()<<" squares of it can be walked\n";continue;}
   ++walks;const auto path=route(floods[size_t(a)],to);const std::string what=std::to_string(level)+" "+in.side+std::to_string(in.other)+" to "+to.side+std::to_string(to.other);
   if(path.empty()){++none;auto& r=between[{in.other,to.other}];r.second+=" no way over the floor;";o<<"NONE "<<what<<": no way over the floor ("<<floods[size_t(a)].seen.size()<<" squares reached, "<<n1(in.z)<<" to "<<n1(to.z)<<" m)\n";o.flush();continue;}
   auto g=std::make_unique<Game>();g->setDeveloperMode(true);LabAccess::loadLevel(*g,level);LabAccess::enemies(*g).clear();LabAccess::bareHands(*g);
   for(const auto& d:g->world().doors())if(d.requireState||d.requireControl||d.requireEnemiesClear)locks.insert(std::to_string(level)+" "+(d.label.empty()?std::string("a door"):d.label));
   LabAccess::unlockAll(*g,true);LabAccess::setGod(*g,true);for(const auto& d:g->world().doors())if(d.requireState)LabAccess::setState(*g,d.requireState,d.requireValue);   // whoever comes this way has the key on them
   auto& p=LabAccess::player(*g);p.pos=in.in;p.z=in.z+.02f;p.grounded=true;p.pitch=0;
   const Vec2 zero=g->chunkOffset(level);std::vector<Step> steps=path;steps.push_back({to.in,to.z,path.back().low});steps.push_back({to.out,to.z,path.back().low});
   size_t at=0;float stuck=0,t=0,press=0;Vec2 before=p.pos;bool over=false;const float most=float(steps.size())*.5f+14;std::string where;
   std::set<Key> shut;int turned=0;float wedged=0;
   for(;t<most+float(turned)*12&&at<steps.size()&&!over;t+=Dt){LabAccess::enemies(*g).clear();p.health=100;const Vec2 me=p.pos+g->chunkOffset(g->level())-zero,d=steps[at].at-me;
    if(length(d)<(at+1<steps.size()?.16f:.3f)){++at;continue;}
    InputState keys{};keys.forward=true;p.angle=std::atan2(d.y,d.x);keys.crouch=steps[at].low||(at+1<steps.size()&&steps[at+1].low)||(at&&steps[at-1].low);
    if(length(me-before)<.006f)stuck+=Dt;else stuck=std::max(0.f,stuck-Dt*2);before=me;press-=Dt;
    // The plan was wrong about this square. Do what a person does: call it a bad idea and look for another way round.
    wedged=stuck>.9f?wedged+Dt:std::max(0.f,wedged-Dt*.5f);
    if(wedged>1.5f&&turned<5&&g->level()==level&&at+2<steps.size()){shut.insert(keyOf(steps[at]));if(at+3<steps.size())shut.insert(keyOf(steps[at+1]));++turned;wedged=stuck=0;
     if(auto again=route(flood(scout,plan,me,p.z,shut),to);!again.empty()){steps=std::move(again);steps.push_back({to.in,to.z,steps.back().low});steps.push_back({to.out,to.z,steps.back().low});at=0;continue;}}
    const int door=g->world().nearbyDoor(p.pos,normalized(d),p.z);if(press<=0&&(door>=0?!g->world().doors()[size_t(door)].opening:stuck>.5f))keys.use=true,press=.7f;   // pressing it twice shuts it again. Ask me how I know
    if(stuck>.8f&&door<0){keys.right=std::fmod(t,3.2f)<1.6f;keys.left=!keys.right;}
    g->update(keys,Dt);over=g->level()==to.other;if(g->dead()){where=" (dead)";break;}}
   const Vec2 me=p.pos+g->chunkOffset(g->level())-zero;over|=at>=steps.size();good+=over;{auto& r=between[{in.other,to.other}];r.first|=over;}metres+=float(path.size())*Cell;
   o<<(over?"PASS ":"FAIL ")<<what<<": "<<n1(float(path.size())*Cell,0)<<" m in "<<n1(t)<<" s"<<(turned?", after "+std::to_string(turned)+" second thoughts":std::string{});if(!over)o<<", stopped at "<<n1(me.x,2)<<','<<n1(me.y,2)<<','<<n1(p.z,2)<<" on the way to "<<n1(steps[std::min(at,steps.size()-1)].at.x,2)<<','<<n1(steps[std::min(at,steps.size()-1)].at.y,2)<<','<<n1(steps[std::min(at,steps.size()-1)].z,2)<<" (a gap "<<n1(to.width)<<" m wide)"<<where;if(!over){float close=9;int who=-1;const auto& people=g->npcActors();for(size_t i=0;i<people.size();++i)if(const float l=length(people[i].pose.position+g->chunkOffset(people[i].level)-g->chunkOffset(g->level())-p.pos);l<close)close=l,who=int(i);if(who>=0&&close<1.5f)o<<", with somebody "<<n1(close)<<" m away (actor "<<who<<")";
    const auto& ds=g->world().doors();for(size_t i=0;i<ds.size();++i)if(const auto& d=ds[i];length(d.hinge()-p.pos)<2.f)o<<", door "<<i<<" open "<<n1(d.open,2)<<(d.opening?" opening":" shutting")<<" swing "<<n1(d.swing,2);
    o<<"; facing "<<n1(p.angle,2)<<", nudged along it: "<<std::array<const char*,4>{"free","a step","the world","a prop"}[size_t(LabAccess::moveBlock(*g,p.pos+Vec2{std::cos(p.angle),std::sin(p.angle)}*.004f))]<<", "<<LabAccess::busyWith(*g);}o<<'\n';o.flush();}
  for(const auto& [k,r]:between)if(!r.first){float a=99,b=99;for(const auto& w:ways){if(w.other==k.first)a=w.z;if(w.other==k.second)b=w.z;}
   if(std::fabs(a-b)>2.5f&&!r.second.empty()){o<<"APART "<<level<<": "<<k.first<<" and "<<k.second<<" are on different storeys of it ("<<n1(a)<<" and "<<n1(b)<<" m)\n";continue;}
   if(level==195){o<<"MEANT "<<level<<": "<<k.first<<" and "<<k.second<<" do not meet here. The test bay is a dead end with a wall through it (chapter2-engineering-plan-v3.md)\n";continue;}
   ++shut;o<<"SHUT "<<level<<": nobody gets from "<<k.first<<" to "<<k.second<<'\n';}}
 o<<"# locked at the start: ";for(const auto& l:locks)o<<l<<"; ";o<<'\n';
 o<<(!shut&&good?"PASS ":"FAIL ")<<good<<" of "<<walks<<" walks finished, "<<none<<" have no way over the floor, "<<n1(metres,0)<<" m on foot\n";
 return !shut&&good;
}
#define WALK(id,a,b,text) const bool id=add({.name="chapter-walk-" text,.summary="Chapter 2 rooms " #a "-" #b " walked from every way in to every way out with the player's keys",.needsGpu=false,.standalone=[]{return walk(a,b,"chapter-walk-" text);}})
WALK(one,68,76,"1");WALK(two,77,86,"2");WALK(three,87,97,"3");WALK(four,98,109,"4");WALK(five,182,192,"5");WALK(six,193,203,"6");
#undef WALK
}
}
