// Placements: solids at any angle, some of them on the move. Machinery.h says why; this is where everybody's questions get
// turned round. Where a thing is depends on states the Game owns (game/Machinery.cpp), and nothing in here ever asks the time.
#include "World.h"
#include "ModelIds.h"
#include "../core/Ray.h"
#include <algorithm>
#include <cmath>

namespace retro {
namespace {
constexpr float Near=.5f;   // how far outside its own cells a still placement is filed, so one cell answers for a whole body
float gap2(const PlacedBox& b,Vec2 p){const float dx=std::max({b.x1-p.x,0.f,p.x-b.x2}),dy=std::max({b.y1-p.y,0.f,p.y-b.y2});return dx*dx+dy*dy;}
bool under(const PlacedBox& b,Vec2 p,float r){return r<=0?p.x>=b.x1&&p.x<b.x2&&p.y>=b.y1&&p.y<b.y2:gap2(b,p)<(r-.0001f)*(r-.0001f);}
void bound(Placement& p){
 p.x1=p.y1=p.bottom=1e6f;p.x2=p.y2=p.top=-1e6f;
 for(const auto& b:p.boxes){for(const Vec2 c:{Vec2{b.x1,b.y1},Vec2{b.x2,b.y1},Vec2{b.x1,b.y2},Vec2{b.x2,b.y2}}){const Vec2 w=p.now.out(c);p.x1=std::min(p.x1,w.x);p.y1=std::min(p.y1,w.y);p.x2=std::max(p.x2,w.x);p.y2=std::max(p.y2,w.y);}
  p.bottom=std::min(p.bottom,b.bottom+p.now.z);p.top=std::max(p.top,b.top+p.now.z);}}
}
// Every placement that could matter within r of (x,y).
template<class F> void World::nearPlaced(float x,float y,float r,F&& f)const{
 if(m_placements.empty())return;
 auto look=[&](size_t i){const auto& p=m_placements[i];if(x+r>p.x1&&x-r<p.x2&&y+r>p.y1&&y-r<p.y2)f(p);};
 if(r<=Near&&x>=0&&y>=0&&x<Width&&y<Height&&!m_placedCells.empty()){for(auto i:m_placedCells[size_t(int(y)*Width+int(x))])look(i);for(auto i:m_placedMoving)look(i);return;}
 for(size_t i=0;i<m_placements.size();++i)look(i);
}
bool World::placedShut(const PlacedBox& b)const{return b.lid<0||size_t(b.lid)>=m_storages.size()||m_storages[size_t(b.lid)].swing<.4f;}
float World::placedSupport(float x,float y,float r,float feet)const{
 float best=-100.f;
 nearPlaced(x,y,r,[&](const Placement& p){
  auto at=[&](const Pose& pose){const Vec2 q=pose.in(Vec2{x,y});for(const auto& b:p.boxes){const float top=b.top+pose.z;if(top<=feet+.025f&&top>best&&under(b,q,r)&&placedShut(b))best=top;}};
  // For the audits, everything on a mover is at both ends of its road at once, and in nobody's way.
  if(m_elevatorsEverywhere&&p.mover>=0){const auto& m=m_movers[size_t(p.mover)];for(float t:{0.f,1.f})at(m.poseAt(t).after(p.rest));}else at(p.now);});
 return best;
}
float World::placedCeiling(float x,float y,float feet)const{
 float best=1e6f;
 nearPlaced(x,y,0,[&](const Placement& p){if(m_elevatorsEverywhere&&p.moves())return;const Vec2 q=p.now.in(Vec2{x,y});for(const auto& b:p.boxes)if(b.bottom+p.now.z>=feet+.025f&&under(b,q,0)&&placedShut(b))best=std::min(best,b.bottom+p.now.z);});
 return best;
}
bool World::placedBlocks(float x,float y,float r,float feet,float height,bool moving)const{
 bool hit=false;
 nearPlaced(x,y,r,[&](const Placement& p){if(hit||(p.moves()&&(!moving||m_elevatorsEverywhere)))return;const float low=p.now.z;if(feet>=p.top-.025f||feet+height<=p.bottom+.005f)return;
  const Vec2 q=p.now.in(Vec2{x,y});for(const auto& b:p.boxes)if(feet<b.top+low-.025f&&feet+height>b.bottom+low+.005f&&under(b,q,r)&&placedShut(b)){hit=true;return;}});
 return hit;
}
bool World::placedOver(float x1,float y1,float z1,float x2,float y2,float z2)const{
 for(const auto& p:m_placements)if(p.x2>=x1&&p.x1<=x2&&p.y2>=y1&&p.y1<=y2&&p.top>=z1&&p.bottom<=z2)return true;return false;}
float World::placedRay(Point3 from,Point3 delta,float nearest,Point3& normal,int* which)const{
 for(size_t i=0;i<m_placements.size();++i){const auto& p=m_placements[i];
  if(rayBoxFraction(from,delta,{p.x1,p.y1,p.bottom},{p.x2,p.y2,p.top})>=nearest&&!(from.x>=p.x1&&from.x<=p.x2&&from.y>=p.y1&&from.y<=p.y2&&from.z>=p.bottom&&from.z<=p.top))continue;
  const Point3 o=p.now.in(from),d{delta.x*p.now.c+delta.y*p.now.s,-delta.x*p.now.s+delta.y*p.now.c,delta.z};
  for(const auto& b:p.boxes){if(b.mesh||!placedShut(b))continue;Point3 n;const float t=rayBoxFraction(o,d,{b.x1,b.y1,b.bottom},{b.x2,b.y2,b.top},&n);
   if(t<nearest){nearest=t;const Vec2 w=p.now.way(Vec2{n.x,n.y});normal={w.x,w.y,n.z};if(which)*which=int(i);}}}
 return nearest;
}
bool World::placedSegmentClear(Vec2 a,float feet,Vec2 b,float height,float r)const{
 if(m_placements.empty())return true;
 const float lx=std::min(a.x,b.x)-r,hx=std::max(a.x,b.x)+r,ly=std::min(a.y,b.y)-r,hy=std::max(a.y,b.y)+r;
 for(const auto& p:m_placements){if(p.x2<=lx||p.x1>=hx||p.y2<=ly||p.y1>=hy||(m_elevatorsEverywhere&&p.moves()))continue;
  const Vec2 s=p.now.in(a),e=p.now.in(b);
  for(const auto& k:p.boxes){const float top=k.top+p.now.z,low=k.bottom+p.now.z;if(!placedShut(k)||top<=feet+.265f||low>=feet+height-.005f)continue;
   if(rayBoxFraction({s.x,s.y,feet},{e.x-s.x,e.y-s.y,0},{k.x1-r+.0001f,k.y1-r+.0001f,low-height+.005f},{k.x2+r-.0001f,k.y2+r-.0001f,top-.025f})<1)return false;}}
 return true;
}
// Whatever is lying on a belt goes with it.
Vec2 World::beltAt(float x,float y,float z,int* which)const{
 for(size_t i=0;i<m_belts.size();++i){const auto& b=m_belts[i];const float top=b.z;if(b.now==0||std::fabs(z-top)>.12f)continue;
  const Vec2 q=Pose::standing({b.x,b.y,0},b.yaw).in(Vec2{x,y});if(std::fabs(q.x)>b.width*.5f||std::fabs(q.y)>b.length*.5f)continue;
  if(which)*which=int(i);return Vec2{std::sin(b.yaw),std::cos(b.yaw)}*b.now;}
 return {};
}
void World::setMover(size_t index,float at){auto& m=m_movers.at(index);m.at=at;m.fresh=false;m.pose=m.poseAt(at);
 for(size_t i:m_placedMoving)if(auto& p=m_placements[i];p.mover==int(index)){p.now=m.pose.after(p.rest);bound(p);}
 for(const auto& l:m_movedLights)if(l.mover==int(index)&&l.light<m_lights.size()){const Point3 to=m.pose.out(l.rest);m_lights[l.light].position={to.x,to.y};m_lights[l.light].z=to.z;}
}
void World::setCart(size_t index){auto& c=m_carts.at(index);c.fresh=false;for(size_t i:m_placedMoving)if(auto& p=m_placements[i];p.cart==int(index)){p.now=Pose::standing(c.at,c.yaw);bound(p);}}

// Last of all when a map is read, once the land has had its say about how high everything stands.
void World::raiseMachinery(){
 m_placements.clear();m_placedCells.clear();m_placedMoving.clear();m_movedLights.clear();
 m_movers=m_mapData->movers;m_belts=m_mapData->conveyors;m_tracks=m_mapData->tracks;m_carts=m_mapData->carts;m_chutes=m_mapData->chutes;
 const auto ground=[&](float x,float y){return floorHeight(x,y);};
 const auto named=[&](const std::string& name){for(size_t i=0;i<m_movers.size();++i)if(m_movers[i].name==name)return int(i);return -1;};
 const auto add=[&](Placement p){if(p.boxes.empty()&&p.count==0)return;p.now=p.mover>=0?m_movers[size_t(p.mover)].poseAt(m_movers[size_t(p.mover)].at).after(p.rest):p.rest;bound(p);m_placements.push_back(std::move(p));};
 for(auto& m:m_movers)m.pose=m.poseAt(0);
 for(const auto& part:m_mapData->angledParts){Placement p;p.mover=part.mover.empty()?-1:named(part.mover);
  if(part.what==AngledPart::Light){if(part.first<m_lights.size()&&p.mover>=0){auto& l=m_lights[part.first];l.shadows=false;m_movedLights.push_back({int(p.mover),part.first,{l.position.x,l.position.y,l.z}});}continue;}
  if(part.what==AngledPart::Fixture){if(part.first>=m_fixtures.size()||p.mover<0)continue;auto& f=m_fixtures[part.first];p.fixture=int(part.first);
   p.rest=Pose::standing({f.position.x,f.position.y,ground(f.position.x,f.position.y)+f.base},f.yaw);
   const bool solid=m_mapData->fixtures[part.first].solid;const float hx=f.width*f.core*.5f,hy=f.depth*f.core*.5f;p.boxes.push_back({solid?-hx:0.f,solid?-hy:0.f,solid?hx:0.f,solid?hy:0.f,0,solid?f.height:0.f});
   f.solid=false;f.visible=false;add(std::move(p));continue;}
  p.first=int(part.first);p.count=int(part.count);if(part.first+part.count>m_structures.size())continue;
  float x1=1e6f,y1=1e6f,x2=-1e6f,y2=-1e6f;
  for(size_t i=part.first;i<part.first+part.count;++i){const auto& s=m_structures[i];x1=std::min(x1,s.x1);y1=std::min(y1,s.y1);x2=std::max(x2,s.x2);y2=std::max(y2,s.y2);
   if(m_mapData->structures[i].solid&&s.x2>s.x1&&s.y2>s.y1&&s.top>s.bottom)p.boxes.push_back({s.x1,s.y1,s.x2,s.y2,s.bottom,s.top,-1,s.material==ChainLinkMaterial||s.rail,int(i)});}
  // A thing with nothing solid in it still has to be somewhere.
  if(p.boxes.empty())p.boxes.push_back({x1,y1,x1,y1,m_structures[part.first].bottom,m_structures[part.first].bottom});
  p.rest=Pose::turned(part.angle,{(x1+x2)*.5f,(y1+y2)*.5f});add(std::move(p));}
 for(size_t i=0;i<m_belts.size();++i){auto& b=m_belts[i];b.z+=ground(b.x,b.y);Placement p;p.belt=int(i);p.rest=Pose::standing({b.x,b.y,0},b.yaw);const float w=b.width*.5f,l=b.length*.5f;
  p.boxes.push_back({-w-.06f,-l,w+.06f,l,b.z-.2f,b.z});
  if(b.legs&&b.z-ground(b.x,b.y)>.3f)for(float y:{-l+.12f,l-.12f})for(float x:{-w-.02f,w+.02f})p.boxes.push_back({x-.035f,y-.035f,x+.035f,y+.035f,ground(b.x,b.y),b.z-.2f});
  add(std::move(p));}
 for(auto& t:m_tracks){t.a.z+=ground(t.a.x,t.a.y);t.b.z+=ground(t.b.x,t.b.y);const Point3 d=t.b-t.a;t.length=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}
 for(size_t i=0;i<m_tracks.size();++i)for(int e=0;e<2;++e){const Point3 here=e?m_tracks[i].b:m_tracks[i].a;float best=.3f;
  for(size_t j=0;j<m_tracks.size();++j)if(j!=i)for(int k=0;k<2;++k){const Point3 there=k?m_tracks[j].b:m_tracks[j].a,d=there-here;const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(l<best){best=l;m_tracks[i].next[e]=int(j);m_tracks[i].nextEnd[e]=k;}}}
 for(size_t i=0;i<m_carts.size();++i){auto& c=m_carts[i];float best=1e6f;
  for(size_t k=0;k<m_tracks.size();++k){const auto& t=m_tracks[k];const Vec2 d{t.b.x-t.a.x,t.b.y-t.a.y},to{c.x-t.a.x,c.y-t.a.y};const float ll=std::max(1e-4f,dot(d,d)),u=std::clamp(dot(d,to)/ll,0.f,1.f),off=length(to-d*u);
   if(off<best){best=off;c.section=int(k);c.along=t.length*u;}}
  if(c.section<0)continue;placeCart(c,true);
  Placement p;p.cart=int(i);p.rest=Pose::standing(c.at,c.yaw);constexpr float L=MineCart::Long*.5f,W=MineCart::Wide*.5f,T=.09f;
  p.boxes={{-W,-L,W,L,.16f,MineCart::Floor},{-W,-L,-W+T,L,.3f,MineCart::Rim},{W-T,-L,W,L,.3f,MineCart::Rim},{-W,-L,W,-L+T,.3f,MineCart::Rim},{-W,L-T,W,L,.3f,MineCart::Rim}};add(std::move(p));}
 for(auto& c:m_chutes)for(auto& q:c.path)q.z+=ground(q.x,q.y);
 for(size_t i=0;i<m_machines.size();++i){const auto& m=m_machines[i];Placement p;p.machine=int(i);p.rest=Pose::standing(m.at,m.yaw);
  if(m.kind==ItemMachine::Kind::Dispenser)p.boxes={{-.5f,-.4f,.5f,.38f,0,.7f},{-.5f,-.4f,-.36f,.38f,.7f,1.24f},{.36f,-.4f,.5f,.38f,.7f,1.24f},{-.36f,-.4f,.36f,-.1f,.7f,1.24f},{-.5f,-.4f,.5f,.38f,1.24f,2.0f}};
  // A press in the middle, a hopper on the left with an open top, a tray on the right.
  else p.boxes={{-.45f,-.55f,.45f,.55f,0,2.1f},{-1.25f,-.45f,-.45f,.45f,0,.72f},{-1.25f,-.45f,-1.19f,.45f,.72f,1.02f},{-1.25f,-.45f,-.45f,-.39f,.72f,1.02f},{-1.25f,.39f,-.45f,.45f,.72f,1.02f},{.45f,-.45f,1.2f,.75f,.5f,.62f},{.5f,-.4f,.6f,.7f,0,.5f},{1.05f,-.4f,1.15f,.7f,0,.5f}};
  add(std::move(p));}
 for(size_t i=0;i<m_storages.size();++i){const auto& s=m_storages[i];Placement p;p.store=int(i);p.rest=Pose::standing(s.at,s.yaw);const Point3 o=s.outer();const float hx=o.x*.5f,hy=o.y*.5f,H=o.z,k=s.size;const int lid=int(i);using K=Storage::Kind;
  if(s.kind==K::Crate||s.kind==K::Chest){const float t=(s.kind==K::Crate?.09f:.05f)*k,f=s.boards()[0],l=(s.kind==K::Crate?.12f:.1f)*k;
   p.boxes={{-hx,-hy,hx,hy,0,f},{-hx,-hy,-hx+t,hy,f,H-l},{hx-t,-hy,hx,hy,f,H-l},{-hx,-hy,hx,-hy+t,f,H-l},{-hx,hy-t,hx,hy,f,H-l},{-hx,-hy,hx,hy,H-l,H,lid}};}
  else if(s.kind==K::Locker){const float t=.03f*k;p.boxes={{-hx,-hy,-hx+t,hy,0,H},{hx-t,-hy,hx,hy,0,H},{-hx,-hy,hx,-hy+t,0,H},{-hx,-hy,hx,hy,H-.06f*k,H},{-hx,hy-.04f*k,hx,hy,0,H,lid}};
   float low=0;for(float b:s.boards()){p.boxes.push_back({-hx,-hy,hx,hy-.05f*k,low>0?b-.02f*k:0.f,b});low=b;}}
  else{for(float b:s.boards())p.boxes.push_back({-hx,-hy,hx,hy,b-.045f*k,b});for(float x:{-hx,hx-.04f*k})for(float y:{-hy,hy-.04f*k})p.boxes.push_back({x,y,x+.04f*k,y+.04f*k,0,H});}
  add(std::move(p));}
 if(m_placements.empty())return;
 if(m_placements.size()>65535)throw std::runtime_error("Map exceeds the placement capacity");
 m_placedCells.assign(size_t(Width*Height),{});
 for(size_t i=0;i<m_placements.size();++i){const auto& p=m_placements[i];if(p.moves()){m_placedMoving.push_back(i);continue;}
  for(int y=std::max(0,int(std::floor(p.y1-Near)));y<=std::min(Height-1,int(std::floor(p.y2+Near)));++y)for(int x=std::max(0,int(std::floor(p.x1-Near)));x<=std::min(Width-1,int(std::floor(p.x2+Near)));++x)m_placedCells[size_t(y*Width+x)].push_back(std::uint16_t(i));}
 m_lightSolids.clear();m_lightNodes.clear();
}
// Where a cart is, from which piece of track it is on and how far along. It faces whichever way round is less of a turn.
void World::placeCart(MineCart& c,bool snap,float turnBy)const{
 if(c.section<0||size_t(c.section)>=m_tracks.size())return;const auto& t=m_tracks[size_t(c.section)];const Point3 p=t.at(c.along);c.at={p.x,p.y,p.z+.11f};
 const Point3 d=t.b-t.a;const float flat=std::hypot(d.x,d.y);float want=std::atan2(d.x,d.y),pitch=std::atan2(d.z,std::max(flat,1e-3f));
 auto wrap=[](float a){while(a>kPi)a-=kTwoPi;while(a<-kPi)a+=kTwoPi;return a;};
 if(snap){c.yaw=want;c.pitch=pitch;return;}
 if(std::fabs(wrap(want-c.yaw))>kPi*.5f){want+=kPi;pitch=-pitch;}
 c.yaw=wrap(c.yaw+std::clamp(wrap(want-c.yaw),-turnBy,turnBy));c.pitch+=std::clamp(pitch-c.pitch,-turnBy,turnBy);
}
// The stock of a machine and what a box starts with are props like any other, on the end of the map's list so that nobody
// else's number moves. The machine's are kept broken till they are wanted, which is as good as not being there.
void World::stockMachinery(){
 m_machines=m_mapData->machines;m_storages=m_mapData->storages;
 const auto size=[&](int m){return Point3{std::max(.03f,model::propSize[m][0]),std::max(.03f,model::propSize[m][1]),std::max(.03f,model::propSize[m][2])};};
 for(auto& m:m_machines){m.at.z+=floorHeight(m.at.x,m.at.y);if(m.gives<0)continue;m.firstSpawn=int(m_clutterSpawns.size());const Point3 s=size(m.gives);
  EntityTraitsRef traits;if(m.group||m.worth){auto t=std::make_shared<EntityTraits>();t->group=m.group;t->worth=m.worth;traits=t;}
  for(int i=0;i<m.stock;++i){m_clutterSpawns.push_back({ClutterModelKind,{m.at.x,m.at.y},m.at.z+.2f,-m.yaw,m.gives,s.x,s.y,s.z});m_clutterSpawns.back().traits=traits;m_clutterSpawns.back().stock=true;}}
 for(auto& s:m_storages){s.at.z+=floorHeight(s.at.x,s.at.y);s.swing=s.startOpen||!s.lidded()?1.f:0.f;const Pose pose=Pose::standing(s.at,s.yaw);const Point3 o=s.outer();const auto boards=s.boards();
  const float wall=s.lidded()?.12f*s.size:.05f;float x=-o.x*.5f+wall,y=-o.y*.5f+wall,deep=0,z=0;size_t board=boards.size()>1&&s.kind==Storage::Kind::Shelf?1:0;const size_t firstBoard=board;size_t used=0;z=boards[board];float tall=0;
  for(const auto& [what,count]:s.holds)for(int n=0;n<count;++n){const Point3 b=size(what);const float w=b.x+.025f,d=b.y+.025f;
   if(x+w>o.x*.5f-wall+.03f){x=-o.x*.5f+wall;y+=deep;deep=0;}
   if(y+d>o.y*.5f-wall+.03f){x=-o.x*.5f+wall;y=-o.y*.5f+wall;deep=0;if(boards.size()>1){if(++used<boards.size()){board=(firstBoard+used)%boards.size();z=boards[board];}else break;}else{z+=tall+.01f;tall=0;}}
   const Vec2 at=pose.out(Vec2{x+w*.5f,y+d*.5f});m_clutterSpawns.push_back({ClutterModelKind,at,s.at.z+z,-s.yaw,what,b.x,b.y,b.z});x+=w;deep=std::max(deep,d);tall=std::max(tall,b.z);}}
}
// Which box a loose thing is in, by its middle.
int World::storageAt(Point3 p)const{
 for(size_t i=0;i<m_storages.size();++i){const auto& s=m_storages[i];const Point3 o=s.outer(),q=Pose::standing(s.at,s.yaw).in(p);if(std::fabs(q.x)<o.x*.5f&&std::fabs(q.y)<o.y*.5f&&q.z>0&&q.z<o.z+(s.lidded()?-.02f:.45f))return int(i);}
 return -1;
}
}
