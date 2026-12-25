#pragma once
// Finding a way over a floor as the legs would take it: shared by the room-by-room walk and the whole playthrough.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/ai/Navigation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <queue>
#include <set>
#include <string>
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
// ajar: with every door on both sides standing open. Two shut doors back to back on a border hide the way from each other.
void swingOpen(World& w){auto ds=w.doors();for(auto& d:ds)d.maxOpen=1,d.follow=false;w.restoreDoors(ds);for(int i=0;i<int(ds.size());++i)w.openDoor(i);w.updateDoors(4,true);}
std::vector<Way> waysOut(const Game& g,int level,const std::vector<int>& rooms,bool ajar=false){
 std::vector<Way> all;const World& w=g.world();
 for(int other:rooms){if(other==level)continue;const Vec2 d=g.chunkOffset(other)-g.chunkOffset(level);const bool ew=std::fabs(std::fabs(d.x)-24)<.01f&&std::fabs(d.y)<23,ns=std::fabs(std::fabs(d.y)-24)<.01f&&std::fabs(d.x)<23;   // (the first maps do not line up)if(!ew&&!ns)continue;
  if(ajar)LabAccess::ensureChunk(const_cast<Game&>(g),other);const World& next=LabAccess::chunkWorld(g,other);if(ajar)swingOpen(const_cast<World&>(next));const char side=ew?(d.x>0?'E':'W'):(d.y>0?'S':'N');
  const auto at=[&](float along,float in){return ew?Vec2{d.x>0?24-in:in,along}:Vec2{along,d.y>0?24-in:in};};
  std::map<int,std::vector<std::pair<float,float>>> floors;
  for(float t=.5f;t<23.75f;t+=.25f){std::set<int> seen;for(float h=-34;h<13;h+=.5f){const Vec2 a=at(t,.5f),b=at(t,-.5f);const float z=w.supportBelow(a.x,a.y,h);if(z<h-.6f||!seen.insert(int(std::lround(z*4))).second)continue;
    const Vec2 there=b+g.chunkOffset(level)-g.chunkOffset(other);if(there.x<.3f||there.y<.3f||there.x>23.7f||there.y>23.7f)continue;const float nz=next.supportBelow(there.x,there.y,z+.4f);if(std::fabs(nz-z)>.4f||w.clearanceAbove(a.x,a.y,z+.1f)-z<1.0f||next.clearanceAbove(there.x,there.y,nz+.1f)-nz<1.0f)continue;
    const auto stands=[&](const World& at,Vec2 p,float feet){if(at.fits(p.x,p.y,feet+.02f,1.0f))return true;float end=feet;return ajar&&aiWalkSegment(at,p,feet,p+(ew?Vec2{0,.1f}:Vec2{.1f,0}),Player::CrouchedHeight,&end);};   // (fits() only knows the ground floor)
    if(!stands(w,a,z)||!stands(next,there,nz))continue;
    // And nothing standing on the line itself. A wall flush with the border is half a metre from both of those.
    {const Vec2 e=at(t,.15f),f=at(t,-.15f)+g.chunkOffset(level)-g.chunkOffset(other);if(w.structureBlocksHull(e.x,e.y,.2f,z+.1f,.8f)||next.structureBlocksHull(f.x,f.y,.2f,nz+.1f,.8f))continue;}
    floors[int(std::lround(z*2))].push_back({t,z});}}
  for(auto& [_,spots]:floors){size_t from=0;for(size_t i=1;i<=spots.size();++i)if(i==spots.size()||spots[i].first-spots[i-1].first>.3f){const float a=spots[from].first,b=spots[i-1].first;if(b-a>=.45f){float mid=(a+b)*.5f,z=spots[(from+i-1)/2].second;
      // The middle of a doorway is where people leave crates. Then it is whichever spot nearest the middle is clear on both sides.
      const auto clear=[&](float t,float feet){const Vec2 in=at(t,1.1f),out=at(t,-1.2f)+g.chunkOffset(level)-g.chunkOffset(other);return !w.structureBlocksHull(in.x,in.y,.25f,feet+.1f,1.5f)&&!next.structureBlocksHull(out.x,out.y,.25f,feet+.1f,1.5f);};
      if(!clear(mid,z)){float best=99;const float want=mid;for(size_t k=from;k<i;++k)if(std::fabs(spots[k].first-want)<best&&clear(spots[k].first,spots[k].second)){best=std::fabs(spots[k].first-want);mid=spots[k].first;z=spots[k].second;}}
      all.push_back({other,side,at(mid,1.1f),at(mid,-1.2f),z,b-a+.4f});}from=i;}}}
 return all;
}
struct Flood {std::map<Key,std::pair<Key,Step>> seen;};
Key keyOf(const Step& s){return key(int(s.at.x/Cell),int(s.at.y/Cell),s.z);}
// Cheapest way everywhere, where the brink of something costs ten steps and crawling costs three: people keep off edges.
Flood flood(const Game& g,const World& w,Vec2 from,float z,const std::set<Key>& shut={},bool stairs=false){
 Flood f;std::map<Key,float> cost;using Next=std::tuple<float,Key,Key,Step>;const auto later=[](const Next& a,const Next& b){return std::get<0>(a)>std::get<0>(b);};
 std::priority_queue<Next,std::vector<Next>,decltype(later)> next(later);const Key start=key(int(from.x/Cell),int(from.y/Cell),z);next.push({0,start,start,{from,z,false}});cost[start]=0;
 while(!next.empty()&&f.seen.size()<20000){const auto [spent,k,parent,here]=next.top();next.pop();if(!f.seen.try_emplace(k,parent,here).second)continue;const int x=std::get<0>(k),y=std::get<1>(k);
  for(int d=0;d<4;++d){const int nx=x+(d==0)-(d==1),ny=y+(d==2)-(d==3);if(nx<0||ny<0||nx>=Grid||ny>=Grid)continue;const Vec2 to{(nx+.5f)*Cell,(ny+.5f)*Cell};bool burns=false;for(const auto& h:w.hazards())burns|=to.x>h.x1&&to.x<h.x2&&to.y>h.y1&&to.y<h.y2&&here.z>h.bottom-.5f&&here.z<h.top;if(burns)continue;
   for(const float height:{Player::StandingHeight,Player::CrouchedHeight,Player::ProneHeight}){const bool low=height<Player::StandingHeight;float end=here.z,lift=.02f;if(!aiWalkSegment(w,here.at,here.z,to,height,&end)){
     // Half a metre up a steep stair is more than one step, and the legs take it in two. If it can be walked down, it goes up.
     if(!stairs)continue;const float up=w.supportBelow(to.x,to.y,here.z+.62f);float back=0;if(up<here.z+.05f||up>here.z+.55f||!aiWalkSegment(w,to,up,here.at,height,&back)||std::fabs(back-here.z)>.26f)continue;end=up;lift=.4f;}
    const Key n=key(nx,ny,end);if(f.seen.count(n)||shut.count(n))break;if(!LabAccess::propsClear(g,to,end+lift,height-lift+.02f))continue;
    bool brink=false;for(const Vec2 o:{Vec2{.3f,0},Vec2{-.3f,0},Vec2{0,.3f},Vec2{0,-.3f}})brink|=std::fabs(w.supportBelow(to.x+o.x,to.y+o.y,end+.5f)-end)>.45f;
    const float all=spent+(brink?10.f:low?3.f:1.f);if(auto it=cost.find(n);it!=cost.end()&&it->second<=all)break;cost[n]=all;next.push({all,n,k,{to,end,low}});break;}}}
 return f;
}
std::vector<Step> route(const Flood& f,const Way& to){
 const Key* best=nullptr;float reach=1.1f;for(const auto& [k,v]:f.seen){const float d=length(v.second.at-to.in);if(d<reach&&std::fabs(v.second.z-to.z)<.6f)reach=d,best=&k;}
 std::vector<Step> path;if(!best)return path;for(Key k=*best;;){const auto& v=f.seen.at(k);path.push_back(v.second);if(v.first==k)break;k=v.first;}std::reverse(path.begin(),path.end());return path;
}
}
}
