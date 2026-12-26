#include "Game.h"
#include "SaveSections.h"
#include "SoftBodies.h"
#include "physics/PropBodies.h"
#include <algorithm>
#include <cmath>
// What a blow leaves on metal. Every blow comes through dentProp or dentDoor with its energy, whoever threw it: a fall, a
// crate, a round, a grenade, a Brute's shoulder.
namespace retro {
namespace {
// Joules into metres. A 200 litre drum off a one metre ledge (some 250 J) takes about three centimetres.
float depthOf(float joules){return .0021f*std::sqrt(std::max(0.f,joules));}
}
bool Clutter::bends()const{
 if(model<0||broken)return false;if(traits&&traits->bends>=0)return traits->bends>0;
 if(material()!=PropMaterial::Metal||soft::isSoft(*this)||liquid.holds())return false;
 auto s=size();std::sort(s.begin(),s.end());return s[0]>=.12f&&s[1]>=.24f&&s[2]>=.3f;   // not the tin mug, and not the pipe
}
// How heavily built it is: a safe is not a drum.
float Clutter::sheet()const{const auto s=size();const float skin=2*(s[0]*s[1]+s[0]*s[2]+s[1]*s[2]);return std::clamp(mass()/std::max(.05f,skin)/8,.5f,6.f);}
void Game::dentProp(int level,size_t index,Point3 at,Point3 way,float joules,float radius){
 auto& c=(level==m_level?m_clutter:m_chunks[size_t(level)].clutter).at(index);if(!c.bends()||(m_netPropsRemote&&c.netId&&c.netId!=Clutter::NetDebris))return;
 const float stout=c.sheet(),depth=depthOf(joules)/std::pow(stout,.7f);if(depth<.006f*std::sqrt(stout))return;
 const auto q=vectra::propOrientation(c);const auto s=c.size();const auto l=q.unrotate({at.x-c.pos.x,at.y-c.pos.y,at.z-c.z-c.height()*.5f});auto in=q.unrotate({way.x,way.y,way.z});
 Point3 p{std::clamp(l.x,-s[0]*.5f,s[0]*.5f),std::clamp(l.y,-s[1]*.5f,s[1]*.5f),std::clamp(l.z,-s[2]*.5f,s[2]*.5f)},n{in.x,in.y,in.z};const float size=dents::size(n);if(size<1e-4f)return;n=n*(1/size);
 if(dents::dot(n,p)>0)n=n*-1.f;   // metal goes in
 const float slim=std::min({s[0],s[1],s[2]}),broad=std::sqrt(s[0]*s[1]*s[2]/slim);
 dents::strike(c.dents,{p,n,depth,radius>0?radius:std::clamp(.1f+depth*2.6f,.11f,broad*.5f)},slim*.2f);
}
const std::vector<Dent>& Game::doorDents(int level,int index)const{
 static const std::vector<Dent> none;const auto it=m_doorDents.find({level,index});if(it!=m_doorDents.end())return it->second;
 const auto& w=level==m_level?m_world:m_chunks[size_t(level)].world;return index>=0&&size_t(index)<w.doors().size()?w.doors()[size_t(index)].dents:none;
}
// `at` in that map's own metres. The leaf is found from the point, so nobody has to know which door it was.
void Game::dentDoor(int level,Point3 at,Point3 way,float joules,float radius){
 if(level<0||level>=chunkCount()||!chunkResident(level))return;auto& w=friendlyWorld(level);
 for(int i=0;i<int(w.doors().size());++i){const auto& d=w.doors()[size_t(i)];if(!d.dentable()||d.broken||d.burntOut)continue;
  const Vec2 mid=d.centre();const float base=w.floorHeight(mid.x,mid.y)+d.z;if(!d.onLeaf(at,base,d.open,.07f))continue;
  const float depth=std::min(dents::DoorDeepest,depthOf(joules)*.8f);if(depth<.006f)return;
  if(m_netPropsRemote){m_netPropIntents.push_back({2,level,(std::uint32_t(level+1)<<16)|std::uint32_t(i),at,way,joules});return;}
  Point3 p;float side;
  if(d.swinging){const Vec2 h=d.hinge(),axis=d.leafAxis(d.open),v{at.x-h.x,at.y-h.y};p={v.x*axis.x+v.y*axis.y,0,at.z-base};side=-way.x*axis.y+way.y*axis.x;}
  else{p={d.along({at.x,at.y})-d.left,0,at.z-base-d.open*Door::LiftHeight};side=d.across({way.x,way.y});}
  auto [it,fresh]=m_doorDents.try_emplace({level,i});if(fresh)it->second=d.dents;
  dents::strike(it->second,{p,{0,side<0?-1.f:1.f,0},depth,radius>0?radius:std::clamp(.14f+depth*4,.15f,.45f)},dents::DoorDeepest);return;}
}
// A grenade or a barrel by a door: the leaf goes in where it stood nearest.
void Game::blastDoors(Point3 origin){
 blastDoorPlay(origin);
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);auto& w=friendlyWorld(level);const Point3 from{origin.x-shift.x,origin.y-shift.y,origin.z};
  for(const auto& d:w.doors()){if(!d.dentable()||d.broken||d.burntOut)continue;const Vec2 mid=d.centre();const float base=w.floorHeight(mid.x,mid.y)+d.z;Vec2 near1;float z=from.z;
   if(d.swinging){const Vec2 h=d.hinge(),axis=d.leafAxis(d.open),v{from.x-h.x,from.y-h.y};near1=h+axis*std::clamp(v.x*axis.x+v.y*axis.y,.12f,d.width()-.12f);z=std::clamp(z,base+.2f,base+Door::SwingHeight-.2f);}
   else{near1=d.nearestOnLine({from.x,from.y},.12f);const float foot=base+d.open*Door::LiftHeight;z=std::clamp(z,foot+.2f,foot+Door::SlabHeight-.2f);}
   const Point3 at{near1.x,near1.y,z},way=at-from;const float away=dents::size(way);if(away>3.5f||away<.01f)continue;const Vec2 back=normalized(Vec2{from.x-at.x,from.y-at.y});
   if(!w.rayClear({from.x,from.y},from.z,near1+back*.2f,z,true,false))continue;dentDoor(level,at,way,3200*(1-away/3.5f),.5f);}}
}
std::vector<DentsTold> Game::dentsTold(int level)const{std::vector<DentsTold> out;if(!chunkResident(level))return out;const auto& list=level==m_level?m_clutter:m_chunks[size_t(level)].clutter;
 for(const auto& c:list)if(!c.dents.empty()&&!c.broken&&c.netId&&c.netId!=Clutter::NetDebris)out.push_back({false,c.netId,c.dents});
 for(const auto& [where,d]:m_doorDents)if(where.first==level&&!d.empty())out.push_back({true,std::uint32_t(where.second),d});return out;}
void Game::hearDents(int level,const DentsTold& told){if(told.door){m_doorDents[{level,int(told.id)}]=told.dents;return;}
 for(int l=0;l<chunkCount();++l){auto& list=l==m_level?m_clutter:m_chunks[size_t(l)].clutter;for(auto& c:list)if(c.netId==told.id){c.dents=told.dents;return;}}}
void Game::registerDentSave(){
 // "dents", after "props" (it goes by their places): per map its bent props, then the doors.
 registerSaveSection({.name="dents",.version=1,
  .write=[](Game& g,SaveOut& out){
   auto put=[&](std::vector<Dent> list){int n=int(list.size());out(n);for(auto& d:list)out(d.at.x,d.at.y,d.at.z,d.in.x,d.in.y,d.in.z,d.depth,d.radius);};
   struct Bent{int level,index;const std::vector<Dent>* dents;};std::vector<Bent> props;for(int l=0;l<g.chunkCount();++l){const auto& list=g.m_chunks[size_t(l)].clutter;for(int i=0;i<int(list.size());++i)if(!list[size_t(i)].dents.empty()&&!list[size_t(i)].broken)props.push_back({l,i,&list[size_t(i)].dents});}
   if(props.empty()&&g.m_doorDents.empty())return;int n=int(props.size());out(n);for(auto& p:props){out(p.level,p.index);put(*p.dents);}
   int m=int(g.m_doorDents.size());out(m);for(const auto& [where,list]:g.m_doorDents){int l=where.first,i=where.second;out(l,i);put(list);}},
  .read=[](Game& g,SaveIn& in,int){
   auto take=[&]{int n=0;in(n);if(n<0||n>int(dents::Most)*2)throw std::runtime_error("invalid dent count");std::vector<Dent> list;for(int i=0;i<n;++i){Dent d;in(d.at.x,d.at.y,d.at.z,d.in.x,d.in.y,d.in.z,d.depth,d.radius);
     if(!(dents::size(d.at)<20)||!(dents::size(d.in)<1.1f)||!(d.depth>=0&&d.depth<1)||!(d.radius>=0&&d.radius<5))throw std::runtime_error("invalid dent");list.push_back(d);}return list;};
   for(int l=0;l<g.chunkCount();++l)for(auto& c:g.m_chunks[size_t(l)].clutter)c.dents.clear();g.m_doorDents.clear();
   int n=0;in(n);if(n<0||n>200000)throw std::runtime_error("invalid dented prop count");for(int k=0;k<n;++k){int l=0,i=0;in(l,i);if(l<0||l>=g.chunkCount()||i<0||size_t(i)>=g.m_chunks[size_t(l)].clutter.size())throw std::runtime_error("invalid dented prop");g.m_chunks[size_t(l)].clutter[size_t(i)].dents=take();}
   int m=0;in(m);if(m<0||m>20000)throw std::runtime_error("invalid dented door count");for(int k=0;k<m;++k){int l=0,i=0;in(l,i);if(l<0||l>=g.chunkCount()||i<0||i>4096)throw std::runtime_error("invalid dented door");g.m_doorDents[{l,i}]=take();}},
  .absent=[](Game& g){g.m_doorDents.clear();}});
}
namespace {const bool dentSave=[]{Game::registerDentSave();return true;}();}
}
