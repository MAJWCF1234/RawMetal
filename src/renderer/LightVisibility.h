#pragma once
#include "../world/World.h"
#include "../core/FrameProfile.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <bit>
#include <cstdint>
#include <limits>
#include <vector>

namespace retro {
// Visibility for renderer lamp samples only. The world retains ownership of
// the solids and its original tree for physics, AI and closest-hit queries.
class LightVisibility {
 using Solid=World::LightSolid;
 struct Box {
  Point3 lo{1e30f,1e30f,1e30f},hi{-1e30f,-1e30f,-1e30f};
  void include(Point3 p){
   lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
   hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
  }
  void include(const Box& other){include(other.lo);include(other.hi);}
  float area()const{const auto d=hi-lo;return d.x*d.y+d.x*d.z+d.y*d.z;}
  static Box of(const Solid& s){
   const float c=std::fabs(s.cosine),r=std::fabs(s.sine);
   const Point3 h{c*s.half.x+r*s.half.y,r*s.half.x+c*s.half.y,s.half.z};
   return {s.center-h,s.center+h};
  }
 };
 // Preserve the world's open interval, parallel-axis tolerance and exact
 // rotated-box leaf predicate. A grazing ray must not change sides.
 static bool intersects(Point3 o,Point3 d,Point3 lo,Point3 hi){
  float enter=.0001f,leave=.9999f;
  auto axis=[&](float p,float v,float a,float b){
   if(std::fabs(v)<.000001f)return p>=a-.00001f&&p<=b+.00001f;
   float t=(a-p)/v,u=(b-p)/v;if(t>u)std::swap(t,u);
   enter=std::max(enter,t);leave=std::min(leave,u);return leave>enter;
  };
  return axis(o.x,d.x,lo.x,hi.x)&&axis(o.y,d.y,lo.y,hi.y)&&axis(o.z,d.z,lo.z,hi.z);
 }
 struct Tree {
  struct Node {Box box;int first,count;};
  std::vector<Node> nodes;
  std::vector<int> order;
  uint64_t serial=0;
  void build(const std::vector<Solid>& solids,uint64_t id){
   serial=0;
   nodes.clear();nodes.reserve(solids.size());order.resize(solids.size());
   std::vector<Box> bounds;bounds.reserve(solids.size());
   for(int i=0;i<int(order.size());++i){order[i]=i;bounds.push_back(Box::of(solids[i]));}
   auto split=[&](auto&& self,int begin,int end,int depth)->int {
    const int root=int(nodes.size());
    Box box,centres;
    for(int i=begin;i<end;++i){box.include(bounds[order[i]]);centres.include(solids[order[i]].center);}
    nodes.push_back({box,begin,end-begin});
    if(end-begin<=4||depth>=40)return root;
    // Binned surface-area heuristic. The enclosing area is constant for
    // all candidates. Prefix/suffix scans give linear work at each split.
    auto span=centres.hi-centres.lo;
    int axis=span.x>=span.y&&span.x>=span.z?0:span.y>=span.z?1:2;
    auto coord=[axis](Point3 p){return axis==0?p.x:axis==1?p.y:p.z;};
    constexpr int N=12;
    const float width=coord(span);if(!(width>1e-6f))return root;
    const float scale=N/width,base=coord(centres.lo);
    auto bin=[&](int i){return std::clamp(int((coord(solids[i].center)-base)*scale),0,N-1);};
    struct Bucket{Box box;int n=0;};
    std::array<Bucket,N> bins{};
    for(int i=begin;i<end;++i){auto& b=bins[bin(order[i])];b.box.include(bounds[order[i]]);++b.n;}
    std::array<float,N-1> cost{};
    Box left,right;int nl=0,nr=0;
    for(int i=0;i<N-1;++i){
     if(bins[i].n){left.include(bins[i].box);nl+=bins[i].n;}
     if(nl)cost[i]=nl*left.area();
    }
    float best=std::numeric_limits<float>::max();int cut=-1;
    for(int i=N-1;i>0;--i){
     if(bins[i].n){right.include(bins[i].box);nr+=bins[i].n;}
     if(!nr||nr==end-begin)continue;
     float c=cost[i-1]+nr*right.area();if(c<best){best=c;cut=i;}
    }
    if(cut<0||best>=float(end-begin)*box.area())return root;
    int middle=int(std::partition(order.begin()+begin,order.begin()+end,[&](int i){return bin(i)<cut;})-order.begin());
    if(middle<=begin||middle>=end)return root;
    self(self,begin,middle,depth+1);
    const int second=self(self,middle,end,depth+1);
    nodes[root].first=second;nodes[root].count=0;
    return root;
   };
   if(!order.empty())split(split,0,int(order.size()),0);
   serial=id;
  }
  bool clear(const std::vector<Solid>& solids,Point3 origin,Point3 delta)const{
   if(nodes.empty())return true;
   int stack[42],size=1;stack[0]=0;
   while(size){
    const int index=stack[--size];const auto& node=nodes[index];
    if(!intersects(origin,delta,node.box.lo,node.box.hi))continue;
    if(!node.count){stack[size++]=node.first;stack[size++]=index+1;continue;}
    for(int i=node.first;i<node.first+node.count;++i){
     const auto& s=solids[order[i]];auto p=origin-s.center;
     Point3 local{p.x*s.cosine-p.y*s.sine,p.x*s.sine+p.y*s.cosine,p.z};
     Point3 dir{delta.x*s.cosine-delta.y*s.sine,delta.x*s.sine+delta.y*s.cosine,delta.z};
     if(intersects(local,dir,s.half*-1.f,s.half))return false;
    }
   }
   return true;
  }
 };
 struct Entry {uint64_t serial=0;Point3 a{},b{};bool visible=false;};
 std::array<Tree,32> trees;
 // A custom terrain map uses the sampled world query, including cavities
 // and shaped water. Its authored definition is immutable. Track live
 // edits, tile destruction and pane removal separately from that definition.
 struct VolumeState {
  uint64_t game=0,definition=0,token=0;
  unsigned revision=0;
  int level=-1;
  std::array<char,World::Width*World::Height> tiles{};
  std::vector<uint8_t> intact;
 };
 std::array<VolumeState,32> volumes;
 uint64_t nextVolume=0;
 // Four ways keep unrelated rays from evicting one another on every
 // frame. Old generations can age out without ever matching a new ray.
 static constexpr size_t Ways=4;
 std::vector<std::array<Entry,Ways>> recent;
 static uint32_t hash(Point3 p){
  return (std::bit_cast<uint32_t>(p.x)*0x9e3779b1u)^
         (std::bit_cast<uint32_t>(p.y)*0x85ebca77u)^
         (std::bit_cast<uint32_t>(p.z)*0xc2b2ae3du);
 }
 static bool equal(Point3 p,Point3 q){return p.x==q.x&&p.y==q.y&&p.z==q.z;}
public:
 uint64_t volumeKey(const World& world,uint64_t game,unsigned revision){
  const auto definition=world.definitionIdentity().serial;
  if(!definition||!game||!world.custom()||world.hasLift()||
     (!world.outdoors()&&world.waterVolumes().empty()))return 0;
  auto& state=volumes[unsigned(world.level())%volumes.size()];
  bool changed=state.game!=game||state.definition!=definition||
               state.level!=world.level()||state.revision!=revision;
  for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;++x){
   auto& prev=state.tiles[size_t(y*World::Width+x)];
   const char tile=world.tile(x,y);
   if(prev!=tile){prev=tile;changed=true;}
  }
  if(state.intact.size()!=world.breakables().size()){
   state.intact.resize(world.breakables().size());changed=true;
  }
  for(int i=0;i<int(state.intact.size());++i){
   // A partly open sheet can change its collision footprint before it
   // breaks. Bypass reuse until the surface is whole or removed.
   const bool intact=world.breakableIntact(i);
   if(intact)if(auto* pane=world.paneGlass(i);pane&&pane->missing){state.token=0;return 0;}
   if(state.intact[size_t(i)]!=uint8_t(intact)){state.intact[size_t(i)]=intact;changed=true;}
  }
  if(changed||!state.token){
   state.game=game;state.definition=definition;state.level=world.level();state.revision=revision;
   state.token=(uint64_t(1)<<63)|++nextVolume;
  }
  return state.token;
 }
 bool clear(const World& world,Point3 a,Point3 b,uint64_t volume=0){
  const auto id=volume?volume:world.lightingGeometrySerial();
  if(!id)return world.lightRayClear({a.x,a.y},a.z,{b.x,b.y},b.z);
  if(recent.empty())recent.resize(32768/Ways);
  uint32_t h=hash(a)^std::rotl(hash(b),13)^uint32_t(id*0x27d4eb2du);
  h^=h>>16;h*=0x7feb352du;h^=h>>16;
  // A hash selects a slot only. Both endpoints and generation must
  // match exactly. No snapping, no stale answers after a live edit.
  auto& set=recent[h&(recent.size()-1)];
  auto* replace=&set[h>>30];
  for(auto& candidate:set){
   if(!candidate.serial){replace=&candidate;break;}
   if(candidate.serial==id&&equal(candidate.a,a)&&equal(candidate.b,b)){
    perf::count(perf::LightRay);
    return candidate.visible;
   }
  }
  auto& entry=*replace;
  if(volume){
   const bool result=world.lightRayClear({a.x,a.y},a.z,{b.x,b.y},b.z);
   entry={id,a,b,result};
   return result;
  }
  perf::count(perf::LightRay);
  auto& tree=trees[unsigned(world.level())%trees.size()];
  const auto& solids=world.lightingSolids();
  if(tree.serial!=id)tree.build(solids,id);
  const bool result=tree.clear(solids,a,b-a);
  entry={id,a,b,result};
  return result;
 }
};
}
