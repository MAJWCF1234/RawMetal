// LIFT records: a car that goes between the floors beside it. The author gives a footprint; the floors it stops at,
// the sides it opens on, the gates, the shaft and the call buttons are worked out from what is built round it.
// The old CARGO_LIFT is a one-way set piece with six state names. This one is the thing you take to the second floor.
#include "World.h"
#include "ModelIds.h"
#include <algorithm>
#include <cmath>

namespace retro {
namespace {
constexpr float Slab=.18f,Wall=.06f,GateTall=2.15f,RailTall=1.05f;
// Sides are 0 north (-y), 1 east (+x), 2 south (+y), 3 west (-x): the Builder's compass, up the plan is north.
struct Edge {Vec2 middle,out;float length;};
Edge edgeOf(const Elevator& e,int side){
 const float mx=(e.x1+e.x2)*.5f,my=(e.y1+e.y2)*.5f;
 switch(side){case 0:return {{mx,e.y1},{0,-1},e.x2-e.x1};case 1:return {{e.x2,my},{1,0},e.y2-e.y1};case 2:return {{mx,e.y2},{0,1},e.x2-e.x1};default:return {{e.x1,my},{-1,0},e.y2-e.y1};}}
}
// How much of a side is door: a jamb each end for a lift with walls, the whole side for a bare frame.
float Elevator::jamb(int side)const{
 const float length=edgeOf(*this,side).length;if(round())return length*.293f;if(shaft==0)return 0;
 return std::clamp((length-(look==Passenger?1.3f:2.2f))*.5f,std::min(.16f,length*.1f),length*.35f);}
// A slab standing on one side of the footprint, `from` to `to` metres out from its line (below 0 is inside the car).
ElevatorBox Elevator::sideBox(int side,float from,float to,float inset,float bottom,float top)const{
 const float a=std::min(from,to),b=std::max(from,to);
 switch(side){
  case 0:return {x1+inset,y1-b,x2-inset,y1-a,bottom,top};case 1:return {x2+a,y1+inset,x2+b,y2-inset,bottom,top};
  case 2:return {x1+inset,y2+a,x2-inset,y2+b,bottom,top};default:return {x1-b,y1+inset,x1-a,y2-inset,bottom,top};}}
Vec2 Elevator::landing(int side,float out)const{const auto e=edgeOf(*this,side);return e.middle+e.out*out;}
Vec2 Elevator::outward(int side)const{return edgeOf(*this,side).out;}
float Elevator::gateHeight()const{return roofless()?RailTall:std::min(tall-.1f,GateTall);}
int Elevator::stopAt(float height,float slack)const{
 for(size_t i=0;i<stops.size();++i)if(std::fabs(stops[i]-height)<=slack)return int(i);return -1;}
bool Elevator::gateOpen(size_t stop)const{return !gates||(stop<stops.size()&&std::fabs(stops[stop]-z)<.03f&&doors>.5f);}
std::uint8_t Elevator::usedSides()const{std::uint8_t all=0;for(auto s:open)all|=s;return all;}
// Everything about a lift that moves and stops a body: the car, its walls and doors, and the gate at every landing.
// (The shaft stands still, so it is made of ordinary structures: World::raiseElevators.)
void Elevator::boxes(std::vector<ElevatorBox>& out)const{
 const int here=stopAt(z,.03f);const auto used=usedSides();
 out.push_back({x1,y1,x2,y2,z-Slab,z});
 if(!roofless())out.push_back({x1,y1,x2,y2,z+tall,z+tall+.12f});
 const float high=roofless()?RailTall:tall;
 for(int side=0;side<4;++side){
  const bool doorway=used>>side&1,standing=doorway&&here>=0&&(open[size_t(here)]>>side&1)&&doors>.5f;
  if(!standing&&(gates||!doorway)){auto wall=sideBox(side,-Wall,0,0,z,z+high);wall.mesh=openwork();out.push_back(wall);}
 }
 // An eight-sided car in a square hole: the corners outside its walls are filled in three steps apiece.
 if(round()){const float cx=(x2-x1)*.293f,cy=(y2-y1)*.293f;
  for(int k=0;k<3;++k){const float in=cx*(2.6f-k)/3,from=cy*k/3,to=cy*(k+1)/3;
   for(int corner=0;corner<4;++corner){const bool east=corner&1,south=corner&2;
    out.push_back({east?x2-in:x1,south?y2-to:y1+from,east?x2:x1+in,south?y2-from:y1+to,z,z+high,openwork()});}}}
 if(gates)for(size_t stop=0;stop<stops.size();++stop)for(int side=0;side<4;++side)if((open[stop]>>side&1)&&!gateOpen(stop)){
  auto gate=sideBox(side,0,Wall,0,stops[stop],stops[stop]+gateHeight());gate.mesh=openwork();out.push_back(gate);}
}
void World::raiseElevators(){
 m_elevators=m_mapData->elevators;if(m_elevators.empty())return;
 const float ceiling=definition().ceiling;const float base=m_layers.empty()?0.f:m_layers.front().elevation;
 const size_t authored=m_structures.size();
 for(size_t index=0;index<m_elevators.size();++index){auto& e=m_elevators[index];
  if(e.speed<=0){constexpr float own[Elevator::LookCount]{1.6f,1.6f,1.6f,1.6f,1.6f,.9f,.8f,1.4f,2.4f,1.2f,1.3f};e.speed=own[e.look];}
  if(e.shaft<0)e.shaft=e.look==Elevator::Passenger?2:e.look==Elevator::Cage||e.look==Elevator::Mine?1:0;
  // Is there floor to step onto, at this height, on this side? And nothing built across it?
  auto floorAt=[&](Vec2 p,float height){
   if(p.x<0||p.y<0||p.x>=Width||p.y>=Height)return false;
   for(const auto& other:m_elevators)if(&other!=&e&&other.over(p.x,p.y))return false;
   const int cx=int(p.x),cy=int(p.y);
   if(tile(cx,cy)=='#'&&wallHeight(cx,cy)>height+.1f)return false;
   bool floor=tile(cx,cy)!='#'&&std::fabs(floorHeight(p.x,p.y)-height)<.06f;
   for(const auto& layer:m_layers)if(layer.thickness>0&&std::fabs(layer.elevation-height)<.06f)floor|=layer.rows[size_t(cy)][size_t(cx)]=='=';
   for(size_t i=0;i<authored;++i){const auto& s=m_structures[i];
    if(!s.solid||s.rail||p.x<s.x1||p.x>=s.x2||p.y<s.y1||p.y>=s.y2)continue;
    if(s.bottom<height+1.5f&&s.top>height+.6f)return false;
    floor|=std::fabs(s.top-height)<.06f;}
   return floor;};
  auto sidesAt=[&](float height){std::uint8_t mask=0;
   for(int side=0;side<4;++side)if(!e.sides||(e.sides>>side&1))if(floorAt(e.landing(side,.45f),height))mask|=std::uint8_t(1<<side);
   return mask;};
  if(e.stops.empty()){
   std::vector<float> heights{base};
   for(const auto& layer:m_layers)if(layer.thickness>0)heights.push_back(layer.elevation);
   for(size_t i=0;i<authored;++i){const auto& s=m_structures[i];if(s.solid&&!s.rail&&s.shape==ShapeBox&&(s.x2-s.x1)*(s.y2-s.y1)>=2.f&&s.top>base+2.f&&s.top<ceiling-1.9f)heights.push_back(s.top);}
   std::sort(heights.begin(),heights.end());
   for(float h:heights)if((e.stops.empty()||h>e.stops.back()+2.f)&&sidesAt(h))e.stops.push_back(h);
   if(e.stops.empty())e.stops.push_back(base);
   // Nothing upstairs yet: it still goes up a storey, so whoever is building can see it work.
   if(e.stops.size()==1)e.stops.push_back(e.stops.front()+std::max(1.f,std::min(3.f,ceiling-e.stops.front()-e.tall-.2f)));
  }
  // The fewest sides that reach every floor: one door if one will do, and a second only where a floor needs it.
  std::vector<std::uint8_t> beside;for(float h:e.stops)beside.push_back(sidesAt(h));
  e.open.assign(e.stops.size(),0);
  // Where more than one would do, the door faces the open floor and not the wall a metre off.
  auto room=[&](int side){float far=0;for(float h:e.stops)for(float d=.45f;d<8.f&&floorAt(e.landing(side,d),h);d+=.5f)far+=.5f;return far;};
  if(e.sides){for(size_t i=0;i<e.stops.size();++i)e.open[i]=beside[i]?beside[i]:std::uint8_t(e.sides);}
  else for(;;){int best=-1,most=0;
   for(int side=0;side<4;++side){int reached=0;for(size_t i=0;i<e.stops.size();++i)reached+=!e.open[i]&&(beside[i]>>side&1);if(reached>most||(reached&&reached==most&&room(side)>room(best))){most=reached;best=side;}}
   if(best<0)break;for(size_t i=0;i<e.stops.size();++i)if(!e.open[i]&&(beside[i]>>best&1))e.open[i]=std::uint8_t(1<<best);}
  {std::uint8_t used=e.usedSides();if(!used)used=1;for(auto& o:e.open)if(!o)o=std::uint8_t(used&-used);} // a stop with no floor opens where the others do
  const std::string key=e.name.empty()?"lift_"+std::to_string(m_level)+"_"+std::to_string(index):e.name;
  e.position=stateId(key+"_mm");e.going=stateId(key+"_go");e.arrived=stateId(key+"_at");
  e.start=std::clamp(e.start,1,int(e.stops.size()));e.z=e.stops[size_t(e.start-1)];e.doors=1;
  // ---- The shaft: plain structures, so it is baked, lit, collided with and shot at like any wall. ----
  const float bottom=e.stops.front(),top=std::min(ceiling,e.stops.back()+(e.roofless()?RailTall:e.tall+.3f));
  auto add=[&](const ElevatorBox& b,int material,bool rail=false){
   if(b.x2-b.x1<.01f||b.y2-b.y1<.01f||b.top-b.bottom<.02f)return;
   Structure s{b.x1,b.y1,b.x2,b.y2,b.bottom,b.top,rail,material};s.fixedHeight=true;m_structures.push_back(s);};
  const int steel=e.look==Elevator::Mine?8:e.look==Elevator::Freight?18:20;
  const int skin=e.wall>=0?e.wall:e.shaft==2?28:ChainLinkMaterial;
  const auto used=e.usedSides();const float gate=e.gateHeight();
  for(int side=0;side<4;++side){
   const float inset=(used>>side&1)?e.jamb(side):0;float from=bottom;
   for(size_t i=0;i<e.stops.size();++i)if(e.open[i]>>side&1){const float z=e.stops[i];
    add(e.sideBox(side,0,Wall+.01f,0,z-.1f,z+.008f),2);             // the sill between the floor and the car
    if(e.shaft){add(e.sideBox(side,0,Wall,0,from,z-.1f),skin);add(e.sideBox(side,0,Wall,0,z+gate,std::min(z+gate+.1f,top)),steel);from=z+gate+.1f;
     if(inset>0)for(int end=0;end<2;++end){auto b=e.sideBox(side,0,Wall,0,z,z+gate);
      if(side&1){if(end)b.y1=b.y2-inset;else b.y2=b.y1+inset;}else{if(end)b.x1=b.x2-inset;else b.x2=b.x1+inset;}add(b,e.shaft==2?skin:steel);}}}
   if(e.shaft)add(e.sideBox(side,0,Wall,0,from,top),skin);
   // A bare frame leaves the hole open, so every floor it passes and does not open on gets a rail.
   else{std::vector<float> floors=e.stops;for(const auto& layer:m_layers)if(layer.thickness>0&&layer.elevation>bottom+.1f&&layer.elevation<top)floors.push_back(layer.elevation);
    std::sort(floors.begin(),floors.end());float last=-1e9f;
    for(float z:floors){if(z-last<.1f)continue;last=z;const int stop=e.stopAt(z,.1f);
     if(stop==0||(stop>=0&&(e.open[size_t(stop)]>>side&1))||!floorAt(e.landing(side,.45f),z))continue;
     add(e.sideBox(side,0,.055f,0,z,z+RailTall),0,true);}}
  }
  // Corner posts and a headframe hold the shaft up and carry the buttons.
  constexpr float P=.09f;const float head=e.look==Elevator::Platform?bottom+RailTall:top;
  if(!e.fine())for(float x:{e.x1-P,e.x2})for(float y:{e.y1-P,e.y2})add({x,y,x+P,y+P,bottom,head},steel);
  if(!e.fine()&&e.look!=Elevator::Platform&&top<ceiling-.02f){const float t=std::min(ceiling,top+.14f);
   for(float y:{e.y1-P,e.y2})add({e.x1-P,y,e.x2+P,y+P,top,t},steel);for(float x:{e.x1-P,e.x2})add({x,e.y1,x+P,e.y2,top,t},steel);}
  // A call button at every landing, on the jamb (or the post) at the right hand.
  for(size_t i=0;i<e.stops.size();++i)for(int side=0;side<4;++side)if(e.open[i]>>side&1){
   const auto out=e.outward(side);const Vec2 along{-out.y,out.x};const float half=((side&1)?e.y2-e.y1:e.x2-e.x1)*.5f,inset=e.jamb(side);
   const bool jamb=inset>.14f&&!e.fine();Vec2 at=e.landing(side,(jamb?Wall:P)+.02f)-along*(jamb?half-inset*.5f:half+P*.5f);
   // The good-looking ones have no plain post to screw a button to, so it gets a stand of its own beside the way in.
   if(e.fine()){const Vec2 foot=e.landing(side,.05f)-along*(half+.12f);at=foot+out*.075f;add({foot.x-.055f,foot.y-.055f,foot.x+.055f,foot.y+.055f,e.stops[i],e.stops[i]+1.34f},20);}
   Fixture button{model::bld_lift_button,at,e.stops[i]+1.f-floorHeight(at.x,at.y),.12f,.03f,.26f,std::atan2(out.x,-out.y)};m_fixtures.push_back(button);}
  // Lamps set inside the car's path ride with it. A roofed car with none brings its own.
  bool lit=false;for(auto& l:m_lights)if(!l.cargoLift&&e.over(l.position.x,l.position.y)&&l.z>e.stops.front()&&l.z<e.stops.front()+e.tall+.05f){
   l.cargoLift=true;l.cab=int(index);l.mount=WorldLightMount::Bare;l.shadows=false;l.z+=e.z-e.stops.front();lit=true;}
  if(e.look==Elevator::Slab){// The weight hangs on a side nobody uses and nothing is built against.
   for(int side=0;side<4&&e.weight<0;++side)if(!(used>>side&1)){const Vec2 p=e.landing(side,.2f);if(p.x>.1f&&p.y>.1f&&p.x<Width-.1f&&p.y<Height-.1f&&tile(int(p.x),int(p.y))!='#')e.weight=side;}}
  if(!lit&&!e.roofless()&&e.lamp){WorldLight l{};l.position={(e.x1+e.x2)*.5f,(e.y1+e.y2)*.5f};l.z=e.z+e.tall-.12f;l.intensity=1.1f;l.range=4.5f;
   l.kelvin=e.look==Elevator::Passenger?4300.f:e.look==Elevator::Birdcage?2300.f:e.look==Elevator::Lantern?5200.f:3100.f;
   if(e.look==Elevator::Lantern){l.intensity=1.5f;l.range=6.5f;l.gel={.72f,.95f,1.f};}
   if(e.look==Elevator::Grown){l.z=e.z+1.7f;l.range=4.f;l.gel={1.f,.42f,.26f};}
   l.mount=WorldLightMount::Bare;l.shadows=false;l.cargoLift=true;l.cab=int(index);m_lights.push_back(l);}
 }
}
// A floor laid over a lift's shaft is cut back to it, and no rail is put across its landing.
bool World::elevatorEdge(float x,float y,float height)const{
 for(const auto& e:m_elevators)if(x>=e.x1-.1f&&x<e.x2+.1f&&y>=e.y1-.1f&&y<e.y2+.1f&&height>e.stops.front()-.1f&&height<e.stops.back()+e.tall)return true;
 return false;}
void World::setElevator(size_t index,float z,float doors){
 auto& e=m_elevators.at(index);const float delta=z-e.z;e.z=z;e.doors=doors;
 if(delta!=0)for(auto& l:m_lights)if(l.cargoLift&&l.cab==int(index))l.z+=delta;}
int World::elevatorAt(float x,float y)const{for(size_t i=0;i<m_elevators.size();++i)if(m_elevators[i].over(x,y))return int(i);return -1;}
float World::elevatorSupport(float x,float y,float feet)const{
 float best=-100.f;
 for(const auto& e:m_elevators)if(e.over(x,y)){
  if(m_elevatorsEverywhere){for(float z:e.stops)if(z<=feet+.025f)best=std::max(best,z);continue;}
  if(e.z<=feet+.025f)best=std::max(best,e.z);
  if(!e.roofless()&&e.z+e.tall+.12f<=feet+.025f)best=std::max(best,e.z+e.tall+.12f);}
 return best;}
float World::elevatorCeiling(float x,float y,float feet)const{
 float best=1e6f;if(m_elevatorsEverywhere)return best;
 for(const auto& e:m_elevators)if(e.over(x,y)){
  if(e.z-Slab>=feet+.025f)best=std::min(best,e.z-Slab);
  else if(!e.roofless()&&feet<e.z+e.tall)best=std::min(best,e.z+e.tall);}
 return best;}
// radius 0 is one point of a body (World::fits); otherwise its whole square, so a 6 cm gate is never stepped through.
bool World::elevatorBlocks(float x,float y,float radius,float feet,float height)const{
 if(m_elevatorsEverywhere)return false;
 thread_local std::vector<ElevatorBox> boxes;
 for(const auto& e:m_elevators)if(x+radius>e.x1-.1f&&x-radius<e.x2+.1f&&y+radius>e.y1-.1f&&y-radius<e.y2+.1f){
  boxes.clear();e.boxes(boxes);
  for(const auto& b:boxes)if(x+radius>b.x1+.0001f&&x-radius<b.x2-.0001f&&y+radius>b.y1+.0001f&&y-radius<b.y2-.0001f&&feet<b.top-.025f&&feet+height>b.bottom+.005f)return true;}
 return false;}
}
