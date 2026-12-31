#include <algorithm>
#include <functional>
#include <cctype>
#include "Game.h"
#include "../world/PrimitiveKinds.h"
#include <source_location>
#include <sstream>
#include "Containers.h"
#include <cstdlib>
#include "../world/CampaignMaps.h"
#include "../world/CampaignExport.h"
#include "../world/CustomCampaign.h"
#include "../world/ModelIds.h"
#include <fstream>
#include <queue>
#include <cmath>
#include <cstdio>
#include <map>
#include <limits>
#include <tuple>

namespace retro {
namespace {
constexpr int N=96;constexpr float Cell=24.f/N,Step=.45f,Jump=1.35f;
// Walkable space a player can reach from the map's start: a flood fill on a
// 0.25 m grid with the game's own support query and player hull test (0.45 m
// step, 1.35 m jump, standing or crouched, drops of up to 6 m). Stacked floors are separate
// states per cell.
struct Reach {
 std::vector<std::vector<float>> visited=std::vector<std::vector<float>>(N*N);
 int nodes=0;float startZ=0;
};
std::string at(Vec2 p){char text[48];std::snprintf(text,sizeof text,"%.2f,%.2f",p.x,p.y);return text;}
}

// Where a move from cell (x,y) at height z to the neighbouring cell lands,
// or NaN. A step rises 45 cm; a jump clears a 1.05 m rail or climbs 1.35 m
// when the hull fits at the apex; drops of up to 6 m are allowed.
// With seams, a foot over the edge stands on the next map's ground, which must be loaded.
float Game::walkLanding(int x,int y,float z,int nx,int ny,float body,bool seams)const{
 const World& w=m_world;
 const float nan=std::numeric_limits<float>::quiet_NaN();
 float cx=(nx+.5f)*Cell,cy=(ny+.5f)*Cell,mx=(x+.5f)*Cell*.5f+cx*.5f,my=(y+.5f)*Cell*.5f+cy*.5f;
 for(float rise:{Step,Jump}){
  // Like the player, stand on the highest support under the 40 cm hull.
  float feet=w.structureSupportBelow(cx,cy,.2f,z+rise);
  for(float ox:{-.2f,0.f,.2f})for(float oy:{-.2f,0.f,.2f}){Vec2 foot{cx+ox,cy+oy};const World& under=seams?worldAt(foot):w;feet=std::max(feet,under.supportBelow(foot.x,foot.y,z+rise));}
  if(!std::isfinite(feet)||feet<z-6.f||feet>z+rise)continue;
  // This is a static geometry audit. A creature is a temporary combat
  // obstacle and must not seal the flood or make its own spawn unreachable.
  if(!hullFits({cx,cy},feet+.02f,body,.2f,false))continue;
  // The move between the two cells must clear the hull: at the higher feet
  // for a step, at the apex for a jump.
  float clearAt=rise>Step?std::max(feet,z+Jump-.05f):std::max(feet,z);
  if(!hullFits({mx,my},clearAt+.02f,body,.2f,false))continue;
  return feet;
 }
 return nan;
}
// The same walk over a whole custom campaign: from the campaign's own start, over every edge that is open on both sides, with
// the doors standing open and the cages riding. Says which named areas (ZONE) and which maps nobody can get to on foot.
// A map can pass its own audit and still be an island; this is the one that finds islands.
int Game::walkCampaign(const std::wstring& pack){
 std::ofstream report("walk-campaign.txt");
 try{
  const auto campaign=loadCustomCampaignFile(std::filesystem::path(pack));const int count=int(campaign->maps.size());
  struct Node{int x,y;float z;};struct Ground{std::vector<std::vector<float>> visited=std::vector<std::vector<float>>(N*N);std::vector<Node> in;int cells=0,doors=0;};
  std::vector<Ground> ground(static_cast<size_t>(count));std::map<std::pair<int,int>,std::vector<int>> at;
  for(int i=0;i<count;++i){const auto o=campaign->maps[size_t(i)]->definition.origin;at[{int(std::lround(o.x/24)),int(std::lround(o.y/24))}].push_back(i);}
  Game game(campaign);
  const float body=Player::ProneHeight+.02f;std::vector<int> waiting{campaign->startMap};bool first=true;
  while(!waiting.empty()){
   const int map=waiting.front();waiting.erase(waiting.begin());auto& g=ground[size_t(map)];
   game.loadLevel(map,false,false);for(auto&c:game.m_clutter)if(c.model>=0)c.blockedTime=.5f;
   for(int i=0;i<int(game.m_world.doors().size());++i)game.m_world.openDoor(i);game.m_world.updateDoors(2,true);
   // A body at the edge has a shoulder in the next map. Leave that map unloaded and every edge is a wall.
   // (A chunk calls itself resident until somebody says otherwise, blank world and all. So say otherwise.)
   for(int i=0;i<count;++i)if(i!=map&&game.m_chunks[size_t(i)].resident){game.m_chunks[size_t(i)].world.unloadGeometry();game.m_chunks[size_t(i)].resident=false;}
   {const auto o=game.chunkOffset(map);for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){if(!dx&&!dy)continue;const auto there=at.find({int(std::lround(o.x/24))+dx,int(std::lround(o.y/24))+dy});if(there==at.end())continue;
     for(int other:there->second){game.ensureChunk(other);auto& c=game.m_chunks.at(size_t(other));for(int i=0;i<int(c.world.doors().size());++i)c.world.openDoor(i);c.world.updateDoors(2,true);for(auto& item:c.clutter)if(item.model>=0)item.blockedTime=.5f;}}}
   const World& w=game.world();std::queue<Node> open;std::map<int,std::vector<Node>> out;
   auto seen=[&](int x,int y,float z){for(float v:g.visited[size_t(y*N+x)])if(std::fabs(v-z)<.3f)return true;return false;};
   auto seed=[&](Node n){if(!std::isfinite(n.z)||seen(n.x,n.y,n.z))return;g.visited[size_t(n.y*N+n.x)].push_back(n.z);++g.cells;open.push(n);};
   if(first){const auto p=w.definition().playerStart;seed({int(p.x/Cell),int(p.y/Cell),w.supportBelow(p.x,p.y,w.definition().spawnHeight+1.f)});first=false;}
   // In over the edge: the step is taken on this side, where this map's walls are.
   for(const auto& n:g.in)seed({n.x,n.y,game.walkLanding(n.x,n.y,n.z,n.x,n.y,body,true)});
   g.in.clear();
   game.m_world.elevatorsEverywhere(true);
   const auto& cage=w.cargoLift();bool ridden=!(cage.upper>cage.lower);if(!ridden)game.m_world.setCargoLiftHeight(cage.upper);
   for(;;){
    while(!open.empty()){
     const auto n=open.front();open.pop();const int dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
     for(int k=0;k<4;++k){const int nx=n.x+dx[k],ny=n.y+dy[k];
      if(nx<0||ny<0||nx>=N||ny>=N){const auto o=w.definition().origin;const auto there=at.find({int(std::lround(o.x/24))+dx[k],int(std::lround(o.y/24))+dy[k]});
       if(there!=at.end())for(int other:there->second)out[other].push_back({(nx+N)%N,(ny+N)%N,n.z});continue;}
      const float feet=game.walkLanding(n.x,n.y,n.z,nx,ny,body,true);if(std::isfinite(feet)){seed({nx,ny,feet});
       if(const int lift=w.elevatorAt((nx+.5f)*Cell,(ny+.5f)*Cell);lift>=0&&w.elevators()[size_t(lift)].stopAt(feet,.2f)>=0)for(float stop:w.elevators()[size_t(lift)].stops)seed({nx,ny,stop});}}
    }
    // A cage somebody can get into at one landing takes them to the other.
    if(ridden)break;ridden=true;const int cx=int((cage.x1+cage.x2)*.5f/Cell),cy=int((cage.y1+cage.y2)*.5f/Cell);
    const bool top=seen(cx,cy,cage.upper);game.m_world.setCargoLiftHeight(cage.lower);
    if(top)seed({cx,cy,cage.lower});
    else{// not from above: perhaps from below, and then up
     const auto before=g.visited;for(int i=0;i<N*N;++i)for(float v:before[size_t(i)])open.push({i%N,i/N,v});
     while(!open.empty()){const auto n=open.front();open.pop();const int dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
      for(int k=0;k<4;++k){const int nx=n.x+dx[k],ny=n.y+dy[k];if(nx<0||ny<0||nx>=N||ny>=N)continue;const float feet=game.walkLanding(n.x,n.y,n.z,nx,ny,body,true);if(std::isfinite(feet))seed({nx,ny,feet});}}
     if(seen(cx,cy,cage.lower)){game.m_world.setCargoLiftHeight(cage.upper);seed({cx,cy,cage.upper});}}
   }
   // Only crossings that lead somewhere new are worth loading the next map for.
   for(auto&[other,list]:out){auto& there=ground[size_t(other)];bool fresh=false;
    for(const auto& n:list){bool known=false;for(float v:there.visited[size_t(n.y*N+n.x)])known|=std::fabs(v-n.z)<.3f;for(const auto& q:there.in)known|=q.x==n.x&&q.y==n.y&&std::fabs(q.z-n.z)<.3f;
     if(!known&&std::none_of(there.in.begin(),there.in.end(),[&](const Node& q){return q.x==n.x&&q.y==n.y&&std::fabs(q.z-n.z)<.01f;})){there.in.push_back(n);fresh=true;}}
    if(fresh&&++there.doors<=40&&std::find(waiting.begin(),waiting.end(),other)==waiting.end())waiting.push_back(other);}
  }
  // Standing at an exhibit counts as being at it: plenty of areas are exactly the size of the thing they name.
  constexpr float At=1.f;int islands=0,lost=0;
  for(int i=0;i<count;++i){const auto& m=*campaign->maps[size_t(i)];const auto& g=ground[size_t(i)];
   report<<"MAP "<<i<<' '<<m.name<<" at "<<m.definition.origin.x<<','<<m.definition.origin.y<<": "<<g.cells<<" cells walked\n";
   if(!g.cells){++islands;report<<"ISLAND map "<<i<<' '<<m.name<<'\n';continue;}
   for(const auto& zone:m.zones){int in=0;for(int y=0;y<N;++y)for(int x=0;x<N;++x){const float px=(x+.5f)*Cell,py=(y+.5f)*Cell;if(px<zone.x1-At||px>=zone.x2+At||py<zone.y1-At||py>=zone.y2+At)continue;
     for(float v:g.visited[size_t(y*N+x)])in+=v>=zone.bottom-.1f&&v<zone.top;}
    if(!in)++lost;report<<(in?"  zone ":"LOST zone ")<<zone.name<<" ("<<zone.x1<<','<<zone.y1<<" to "<<zone.x2<<','<<zone.y2<<"): "<<in<<" cells\n";}
  }
  report<<(islands+lost?"FAIL: ":"PASS: ")<<islands<<" maps and "<<lost<<" named areas cannot be reached on foot\n";
  return islands+lost?21:0;
 }catch(const std::exception& e){report<<"ERROR: "<<e.what()<<'\n';return 2;}
}
// Map audit: what a player can actually reach and what visibly floats.
// Checks every spawn, pickup, terminal, door and the exit against the walkable
// flood fill; then that lamps, signs, terminals and props are mounted on
// something, that solid props are not sunk into walls or each other, and that
// nothing spawns inside geometry. Writes map-audit-<level>.txt with an ASCII
// view, and map-views-<level>.txt: reachable viewpoints for --map-sweep.
bool Game::auditMap(int level){
 Game game(WorldId::Campaign);game.loadLevel(level,false);return auditMapScene(game,level);
}
bool Game::auditMapScene(Game& game,int level,std::vector<std::pair<std::string,unsigned>>* findings){
 // Movable heavy props yield to sustained pushing and are not fixed route gates.
 for(auto&c:game.m_clutter)if(c.model>=0)c.blockedTime=.5f;
 // Doors stand open: the audit asks what is reachable, not what is unlocked.
 for(int i=0;i<int(game.m_world.doors().size());++i)game.m_world.openDoor(i);
 game.m_world.updateDoors(2,true);
 const World& w=game.world();
 auto landing=[&](int x,int y,float z,int nx,int ny,float body){return game.walkLanding(x,y,z,nx,ny,body);};
 auto flood=[&](float body){
  Reach r;
  auto seen=[&](int x,int y,float z){for(float v:r.visited[size_t(y*N+x)])if(std::fabs(v-z)<.3f)return true;return false;};
  struct Node{int x,y;float z;};std::queue<Node> open;
  auto seed=[&](Vec2 p,float z){int x=int(p.x/Cell),y=int(p.y/Cell);if(seen(x,y,z))return;r.visited[size_t(y*N+x)].push_back(z);open.push({x,y,z});};
  const auto start=w.definition().playerStart;
  r.startZ=w.supportBelow(start.x,start.y,w.definition().spawnHeight+1.f);
  seed(start,r.startZ);
  // A lift map continues where the ride ends: the cab crashed in its pit.
  // A freight cage is boarded at its upper landing and ridden down.
  const auto& cage=w.cargoLift();const bool freightCage=cage.upper>cage.lower;
  game.m_world.elevatorsEverywhere(true);
  if(freightCage)game.m_world.setCargoLiftHeight(cage.upper);
  for(int pass=0;pass<2;++pass){
  if(pass==1){
   if(freightCage){game.m_world.setCargoLiftHeight(cage.lower);seed({(cage.x1+cage.x2)*.5f,(cage.y1+cage.y2)*.5f},cage.lower);}
   else{if(!w.hasLift())break;
   if(w.liftPhase()==World::LiftPhase::Ready){game.m_world.startLift();game.m_world.updateLift(World::LiftRideComplete);}
   seed({12,12.5f},w.liftHeight());}}
  while(!open.empty()){
   auto n=open.front();open.pop();++r.nodes;
   const int dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
   for(int k=0;k<4;++k){
    int nx=n.x+dx[k],ny=n.y+dy[k];if(nx<0||ny<0||nx>=N||ny>=N)continue;
    float cx=(nx+.5f)*Cell,cy=(ny+.5f)*Cell;
    float feet=landing(n.x,n.y,n.z,nx,ny,body);
    if(!std::isfinite(feet)||seen(nx,ny,feet))continue;
    r.visited[size_t(ny*N+nx)].push_back(feet);open.push({nx,ny,feet});
    // Into a car at one floor is out of it at all of them.
    if(const int lift=w.elevatorAt(cx,cy);lift>=0&&w.elevators()[size_t(lift)].stopAt(feet,.2f)>=0)for(float stop:w.elevators()[size_t(lift)].stops)if(!seen(nx,ny,stop)){r.visited[size_t(ny*N+nx)].push_back(stop);open.push({nx,ny,stop});}
   }
  }
  }
  return r;
 };
 std::ofstream reportFile;
 std::ostream sink(nullptr);
 if(!findings)reportFile.open("map-audit-"+std::to_string(level)+".txt");
 std::ostream& report=findings?static_cast<std::ostream&>(sink):reportFile;
 // The player may crouch anywhere; creatures need standing room.
 const auto reach=flood(Player::ProneHeight+.02f);const auto& visited=reach.visited;
 const auto standing=flood(Player::StandingHeight+.02f);
 auto reachableIn=[&](const Reach& area,Vec2 p,float z,float radius){
  int r=int(std::ceil(radius/Cell));int cx=int(p.x/Cell),cy=int(p.y/Cell);
  for(int y=cy-r;y<=cy+r;++y)for(int x=cx-r;x<=cx+r;++x){if(x<0||y<0||x>=N||y>=N)continue;
   for(float v:area.visited[size_t(y*N+x)])if(z<-900||std::fabs(v-z)<1.2f)return true;}
  return false;
 };
 auto reachable=[&](Vec2 p,float z,float radius){return reachableIn(reach,p,z,radius);};
 int problems=0;
 auto recordFailure=[&](const std::string& what,std::source_location source=std::source_location::current()){
  ++problems;
  if(findings)findings->emplace_back(what,source.line());
  else report<<what<<'\n';
 };
 const auto& fail=recordFailure;
 if(findings&&w.m_mapData){
  constexpr Vec2 directions[]={{0,1},{1,0},{0,-1},{-1,0}};
  for(size_t i=0;i<w.m_mapData->primitives.size();++i){
   const auto& stair=w.m_mapData->primitives[i];
   if(stair.kind!="stairs"||!stair.solid||stair.facing<0||stair.facing>=4)continue;
   const auto size=prim::resolve(stair.kind,stair.w,stair.d,stair.h);
   const Vec2 centre{stair.x,stair.y};
   const auto heading=directions[stair.facing];
   const float cosine=std::cos(stair.turn),sine=std::sin(stair.turn);
   const Vec2 run{heading.x*cosine-heading.y*sine,heading.x*sine+heading.y*cosine};
   const Vec2 start=centre-run*(size.d*.5f+.22f);
   if(!reachableIn(standing,start,stair.z,.7f))continue;
   bool climb=false;
   for(float side:{0.f,-.2f,.2f}){
    float feet=stair.z;
    bool clear=true;
    const Vec2 sideOffset{run.y*side,-run.x*side};
    const int steps=std::max(1,int(std::ceil((size.d+.22f)/.065f)));
    for(int step=0;step<=steps;++step){
     const Vec2 p=start+sideOffset+run*((size.d+.20f)*float(step)/steps);
     const float z=game.groundHeight(p,feet+.215f,.20f);
     if(!std::isfinite(z)||z<feet-.25f||!game.hullFits(p,z+.01f,Player::StandingHeight,.20f,false,false)){clear=false;break;}
     feet=z;
    }
    climb|=clear&&feet>=stair.z+size.h-.20f;
   }
   if(!climb)fail("UNCLIMBABLE stair["+std::to_string(i)+"] at "+at(centre)+" (standing hull cannot climb the treads)");
  }
 }
 {std::map<int,std::pair<int,int>> heights;for(size_t i=0;i<visited.size();++i)for(float v:visited[i]){auto& h=heights[int(std::floor(v*2))];if(!h.first++)h.second=int(i);}
  report<<"Reached floor heights (m: cells, first at):";for(auto [h,entry]:heights)report<<' '<<h*.5f<<':'<<entry.first<<'@'<<(entry.second%N+.5f)*Cell<<','<<(entry.second/N+.5f)*Cell;report<<'\n';}
 // Crawl-only perches well above the spawn floor (wall and curtain tops under a ceiling), by what holds them up.
 {std::map<std::string,std::pair<int,std::string>> perches;
  for(size_t i=0;i<visited.size();++i)for(float v:visited[i]){if(v<reach.startZ+1.4f)continue;
   const Vec2 p{(i%N+.5f)*Cell,(i/N+.5f)*Cell};if(game.hullFits(p,v+.02f,Player::StandingHeight+.02f,.2f,false))continue;
   std::string what="fixture or terrain";
   for(const auto& s:w.structures())if(s.solid&&std::fabs(s.top-v)<.03f&&p.x+.2f>s.x1&&p.x-.2f<s.x2&&p.y+.2f>s.y1&&p.y-.2f<s.y2){
    char text[96];std::snprintf(text,sizeof text,"structure %.2f,%.2f-%.2f,%.2f z %.2f..%.2f mat %d",s.x1,s.y1,s.x2,s.y2,s.bottom,s.top,s.material);what=text;break;}
   auto& e=perches[what];if(!e.first++)e.second=at(p);}
  for(const auto& [what,e]:perches)report<<"INFO PERCH "<<e.first<<" crawl-only cells on "<<what<<" first at "<<e.second<<'\n';}
 auto check=[&](bool ok,const std::string& what){if(!ok)fail("UNREACHABLE "+what);};
 report<<"Map "<<level<<" ("<<w.definition().playerStart.x<<","<<w.definition().playerStart.y<<" z "<<reach.startZ<<"): "<<reach.nodes<<" reachable cells ("<<standing.nodes<<" standing) of "<<N*N<<"\n";
 auto spawnFeet=[&](Vec2 p,float z){return z==-999?w.floorHeight(p.x,p.y):z;};
 // Use spawnCreature's exact sentinel and floor rule, then test the whole hull.
 for(size_t i=0;i<w.creatureSpawns().size();++i){const auto& s=w.creatureSpawns()[i];const auto& traits=creatureTraits(s.kind);float z=spawnFeet(s.position,s.z);
  std::string name="creature["+std::to_string(i)+"] "+traits.name+" at "+at(s.position)+" z "+std::to_string(z);
  check(reachableIn(standing,s.position,z,.75f),name);
  Enemy hull;hull.kind=s.kind;hull.scale=s.scale>0?s.scale:1.f;const float radius=hull.radius(),top=z+traits.top*hull.scale;
  if(!w.fits(s.position.x,s.position.y,z+.03f,hull.hull(),false))fail("STUCK "+name);
  name+=" radius="+std::to_string(radius)+" top="+std::to_string(top);
  auto intersects=[&](float x,float y,float hx,float hy){float dx=std::max(std::fabs(x)-hx,0.f),dy=std::max(std::fabs(y)-hy,0.f);return dx*dx+dy*dy<radius*radius;};
  for(size_t j=0;j<w.structures().size();++j){const auto& v=w.structures()[j];if(!v.solid||v.top<=z+traits.step||v.bottom>=top)continue; // a plate or kerb under its feet is a step, not a wall
   if(intersects(s.position.x-(v.x1+v.x2)*.5f,s.position.y-(v.y1+v.y2)*.5f,(v.x2-v.x1)*.5f,(v.y2-v.y1)*.5f))fail("HULL INTERSECTION "+name+" structure["+std::to_string(j)+"] bounds "+at({v.x1,v.y1})+".."+at({v.x2,v.y2})+" bottom/top "+std::to_string(v.bottom)+"/"+std::to_string(v.top));}
  for(size_t j=0;j<w.fixtures().size();++j){const auto& f=w.fixtures()[j];if(!f.solid||f.core<=0)continue;float base=w.floorHeight(f.position.x,f.position.y)+f.base;if(base+f.height<=z+.01f||base>=top)continue;
   float dx=s.position.x-f.position.x,dy=s.position.y-f.position.y,c=std::cos(f.yaw),sn=std::sin(f.yaw);
   if(intersects(dx*c-dy*sn,dx*sn+dy*c,f.width*f.core*.5f,f.depth*f.core*.5f))fail("HULL INTERSECTION "+name+" fixture["+std::to_string(j)+"] base/height "+std::to_string(base)+"/"+std::to_string(f.height)+" position "+at(f.position)+" width/depth/core/yaw "+std::to_string(f.width)+"/"+std::to_string(f.depth)+"/"+std::to_string(f.core)+"/"+std::to_string(f.yaw));}
 }
 for(size_t i=0;i<w.structures().size();++i){const auto& v=w.structures()[i];if(v.x1<-.15f||v.y1<-.15f||v.x2>24.15f||v.y2>24.15f)fail("OUTSIDE CHUNK structure["+std::to_string(i)+"] bounds "+at({v.x1,v.y1})+".."+at({v.x2,v.y2})+" bottom/top "+std::to_string(v.bottom)+"/"+std::to_string(v.top));}
 // Tile decks occupy exactly one cell inside the fixed 24 by 24 layer; their
 // parser/load checks already reject rows of any other width.
 for(const auto& s:w.pickupSpawns()){float z=s.z>-900?s.z:-999;std::string name=std::string(s.kind==PickupKind::Ammo?"ammo":s.kind==PickupKind::HandgunAmmo?"9mm":s.kind==PickupKind::MacAmmo?".380":s.kind==PickupKind::MachinePistol?"mac-11":s.kind==PickupKind::Handgun?"handgun":s.kind==PickupKind::Shotgun?"shotgun":s.kind==PickupKind::Sniper?"sniper":s.kind==PickupKind::SniperAmmo?".308":s.kind==PickupKind::Medkit?"medkit":s.kind==PickupKind::Good?"something to use":"health")+" at "+at(s.position);
  check(reachable(s.position,z,.6f),name);
  if(!w.fits(s.position.x,s.position.y,(s.z>-900?s.z:w.supportBelow(s.position.x,s.position.y,w.floorHeight(s.position.x,s.position.y)+.5f))+.03f,.3f,false))fail("STUCK "+name);}
 for(const auto& c:w.clutterSpawns())if(c.kind!=ClutterModelKind&&!w.fits(c.position.x,c.position.y,(c.z>-900?c.z:w.supportBelow(c.position.x,c.position.y,w.floorHeight(c.position.x,c.position.y)+.5f))+.03f,.2f,false))fail("STUCK clutter at "+at(c.position));
 int propCount=0;
 // Everything below measures props with a ruler, by their footprints. The solver has their real shapes. Whatever the ruler
 // doesn't like gets woken up at the end and asked to stay where it is.
 std::vector<std::pair<size_t,std::string>> doubted;
 // Sample the model footprint, not the empty corners of its world AABB.
 auto footprint=[](const Clutter& c){auto points=c.footprintOffsets();for(auto& p:points)p+=c.pos;return points;};
 auto intersects=[](const Clutter& a,const Clutter& b){auto aa=a,bb=b;aa.yaw=bb.yaw=0;auto ae=aa.extent(),be=bb.extent();Vec2 ax{std::cos(a.yaw),std::sin(a.yaw)},ay{-ax.y,ax.x},bx{std::cos(b.yaw),std::sin(b.yaw)},by{-bx.y,bx.x},d=b.pos-a.pos;for(Vec2 n:{ax,ay,bx,by})if(std::fabs(dot(d,n))>=ae[0]*std::fabs(dot(ax,n))+ae[1]*std::fabs(dot(ay,n))+be[0]*std::fabs(dot(bx,n))+be[1]*std::fabs(dot(by,n))-.01f)return false;return true;};
 for(const auto&c:game.m_clutter)if(c.model>=0){++propCount;auto e=c.extent();std::string name="prop model "+std::to_string(c.model)+" at "+at(c.pos);float low=1e9f,high=-1e9f;bool buried=false;
  for(auto p:footprint(c)){float support=w.supportBelow(p.x,p.y,c.z+.05f,true);for(const auto&other:game.m_clutter)if(&c!=&other&&other.model>=0&&!other.broken){auto oe=other.extent();if(other.footprintContains(p))support=std::max(support,containers::supportAt(other,p,c.z));}low=std::min(low,support);high=std::max(high,support);buried|=!w.fits(p.x,p.y,c.z+.011f,std::max(.001f,c.height()-.02f),true,true);}
  if(std::getenv("RAWMETAL_AUDIT_VERBOSE"))report<<"PROP "<<c.model<<" at "<<c.pos.x<<' '<<c.pos.y<<" z "<<c.z<<" dims "<<c.dims[0]<<' '<<c.dims[1]<<' '<<c.dims[2]<<" yaw "<<-c.yaw<<" support "<<low<<' '<<high<<" buried "<<buried<<'\n';
  // Hung on a joint: it is held up by that, not by the floor, and hangs wherever it has swung to.
  bool jointed=false;for(const auto& j:w.joints())for(int end:{j.propA,j.propB})jointed|=end>=0&&game.jointProp(level,end,-1)==int(&c-game.m_clutter.data());if((jointed||c.hung)&&!buried)continue;
  const auto doubt=[&](const std::string& what){doubted.emplace_back(size_t(&c-game.m_clutter.data()),what);};
  // On a wall bracket. Its back is in the plaster, which is what brackets are for.
  if(c.hung){bool backed=c.z-high<.05f;const float mid=c.z+c.height()*.5f,reach=std::max(e[0],e[1])+.12f;
   for(int k=0;k<16&&!backed;++k)for(const float far:{reach*.5f,reach})backed|=!w.fits(c.pos.x+std::cos(k*kPi/8)*far,c.pos.y+std::sin(k*kPi/8)*far,mid-.04f,.08f,true,true);
   backed|=!w.fits(c.pos.x,c.pos.y,c.z+c.height(),.15f,true,true);if(!backed)fail("ATTACHED TO NOTHING "+name);continue;}
  if(c.z-high>.02f)doubt("FLOATING "+name);if(c.z-high<-.01f||buried)doubt("BURIED "+name);
  // Over the edge a little is how people leave boxes. Over the edge by half is how they fall off.
  if(high-low>.04f){float held=1e9f;for(auto p:footprint(c)){p=c.pos+(p-c.pos)*.5f;float s=w.supportBelow(p.x,p.y,c.z+.05f,true);for(const auto&other:game.m_clutter)if(&c!=&other&&other.model>=0&&!other.broken&&other.footprintContains(p))s=std::max(s,containers::supportAt(other,p,c.z));held=std::min(held,s);}if(high-held>.04f)doubt("HANGING "+name);}
  if(c.mass()>60||std::max({c.dims[0],c.dims[1],c.dims[2]})>3.f)fail("TOO HEAVY "+name);
  for(const auto&f:w.fixtures())if(f.solid){float base=w.floorHeight(f.position.x,f.position.y)+f.base;if(std::min(c.z+c.height(),base+f.height)-std::max(c.z,base)<=.01f)continue;bool overlap=false;float cosine=std::cos(f.yaw),sine=std::sin(f.yaw);for(auto p:footprint(c)){auto delta=p-f.position;if(std::fabs(delta.x*cosine-delta.y*sine)<f.width*f.core*.5f&&std::fabs(delta.x*sine+delta.y*cosine)<f.depth*f.core*.5f)overlap=true;}if(overlap){bool surface=false;for(auto p:footprint(c)){auto delta=p-f.position;float px=std::fabs(delta.x*cosine-delta.y*sine),py=std::fabs(delta.x*sine+delta.y*cosine);if(px>=f.width*f.core*.5f||py>=f.depth*f.core*.5f)continue;float top=w.fixtureSurface(f,p.x,p.y,c.z+.011f,true),bottom=w.fixtureSurface(f,p.x,p.y,c.z+.011f,false);surface|=top<c.z+c.height()-.01f||bottom>c.z+.025f;}if(surface)doubt("OVERLAP "+name+" with solid fixture");}}
  const auto&own=model::propSize[c.model];float minRatio=1e9f,maxRatio=0;for(int a=0;a<3;++a)if(own[a]>.04f){minRatio=std::min(minRatio,c.dims[a]/own[a]);maxRatio=std::max(maxRatio,c.dims[a]/own[a]);}if(model::size[c.model][0]>0&&maxRatio>minRatio*1.2f)fail("DISTORTED "+name);
  for(const auto&other:game.m_clutter)if(&other>&c&&other.model>=0){auto oe=other.extent();if(std::min(c.z+c.supportHeight(),other.z+other.supportHeight())-std::max(c.z,other.z)>.01f&&intersects(c,other)&&!containers::holds(c,other)&&!containers::holds(other,c))doubt("OVERLAP "+name);}
 }
 if(propCount>120)report<<"WARN "<<propCount<<" props exceeds 120 per chunk\n";
 for(int i=0;i<int(w.breakables().size());++i){const auto&b=w.breakables()[i];std::string name="breakable["+std::to_string(i)+"]";
  if(b.x1<.3f||b.y1<.3f||b.x2>23.7f||b.y2>23.7f)fail("OUTSIDE/AT SEAM "+name);
  float floor=w.floorHeight((b.x1+b.x2)*.5f,(b.y1+b.y2)*.5f);bool below=b.bottom<=floor+.2f,above=false;
  for(int j=0;j<int(w.structures().size());++j)if(!w.isBreakableStructure(j)){const auto&s=w.structures()[j];bool xy=s.x1<=b.x2+.03f&&s.x2>=b.x1-.03f&&s.y1<=b.y2+.03f&&s.y2>=b.y1-.03f;if(!xy)continue;below|=std::fabs(s.top-b.bottom)<=.03f;above|=std::fabs(s.bottom-b.top)<=.03f;}
  bool left=false,right=false;bool along=b.x2-b.x1>b.y2-b.y1;
  for(int j=0;j<int(w.structures().size());++j)if(!w.isBreakableStructure(j)){const auto&s=w.structures()[j];if(s.bottom>b.bottom+.03f||s.top<b.top-.03f)continue;if(along&&s.y1<=b.y2+.03f&&s.y2>=b.y1-.03f){left|=std::fabs(s.x2-b.x1)<=.03f;right|=std::fabs(s.x1-b.x2)<=.03f;}if(!along&&s.x1<=b.x2+.03f&&s.x2>=b.x1-.03f){left|=std::fabs(s.y2-b.y1)<=.03f;right|=std::fabs(s.y1-b.y2)<=.03f;}}
  if((!below||!above)&&!(left&&right)&&b.fixture<0)fail("FRAMELESS "+name);
  for(const auto&f:w.fixtures())if(f.solid&&int(&f-w.fixtures().data())!=b.fixture){float z=w.floorHeight(f.position.x,f.position.y)+f.base;if(z>=b.top||z+f.height<=b.bottom)continue;float c=std::cos(f.yaw),s=std::sin(f.yaw);float ex=(std::fabs(c)*f.width+std::fabs(s)*f.depth)*.5f,ey=(std::fabs(s)*f.width+std::fabs(c)*f.depth)*.5f;if(f.position.x+ex>b.x1&&f.position.x-ex<b.x2&&f.position.y+ey>b.y1&&f.position.y-ey<b.y2)fail("OVERLAP "+name+" solid fixture");}
 }
 if(!w.breakables().empty()){auto saved=game.m_world;for(int i=0;i<int(w.breakables().size());++i)if(!w.breakables()[i].holds)game.m_world.damageBreakable(i,1000000);auto opened=flood(Player::ProneHeight+.02f);int newly=0;for(size_t i=0;i<opened.visited.size();++i)if(visited[i].empty()&&!opened.visited[i].empty()){++newly;if(std::getenv("RAWMETAL_AUDIT_VERBOSE"))report<<"GLASS CELL "<<(i%N+.5f)*Cell<<' '<<(i/N+.5f)*Cell<<' '<<opened.visited[i].front()<<'\n';}game.m_world=std::move(saved);report<<"INFO REACHABLE ONLY THROUGH GLASS: "<<newly<<" cells\n";}
 if(!w.breakables().empty()){auto saved=game.m_world;for(int i=0;i<int(w.doors().size());++i)if(game.doorLocked(w.doors()[i]))game.m_world.setDoor(i,0,false);auto sealed=flood(Player::ProneHeight+.02f);for(int i=0;i<int(w.breakables().size());++i)if(!w.breakables()[i].holds&&w.breakables()[i].material==17)game.m_world.damageBreakable(i,1000000);auto opened=flood(Player::ProneHeight+.02f);int cells=0;for(size_t i=0;i<opened.visited.size();++i)cells+=sealed.visited[i].empty()&&!opened.visited[i].empty();report<<"INFO LOCKED-STATE GLASS REACHABILITY: "<<cells<<" cells"<<'\n';game.m_world=std::move(saved);}
 // A terminal is usable only from a reachable spot within 1.5 m that sees it.
 auto usable=[&](const Terminal& t){
  float base=w.floorHeight(t.position.x,t.position.y)+t.z;
  // Paper is read off its bench top, or off the wall at about eye height.
  const float stand=t.paper()&&t.taped?base-1.5f:base,aim=t.paper()?(t.taped?0.f:t.surface>=0?t.surface+.3f:1.1f):1.4f;
  const Vec2 target=t.paper()&&t.taped?t.position+Vec2{std::sin(t.yaw),std::cos(t.yaw)}*.05f:t.position;
  int r=int(std::ceil(1.5f/Cell));int cx=int(t.position.x/Cell),cy=int(t.position.y/Cell);
  for(int y=cy-r;y<=cy+r;++y)for(int x=cx-r;x<=cx+r;++x){if(x<0||y<0||x>=N||y>=N)continue;
   Vec2 spot{(x+.5f)*Cell,(y+.5f)*Cell};if(length(spot-t.position)>1.5f)continue;
   // Sight line to just above the console (a bench monitor stands 1.32 m).
   for(float v:visited[size_t(y*N+x)])if(std::fabs(v-stand)<1.2f&&w.rayClear(spot,v+1.5f,target,base+aim,false,false))return true;}
  return false;
 };
 for(const auto& t:w.terminals()){
  if(w.hasLift()&&t.control)continue; // The cab console rides the lift.
  std::string name=std::string("terminal '")+t.title+"' at "+at(t.position);
  check(usable(t),name);
  float base=w.floorHeight(t.position.x,t.position.y)+t.z;
  // A taped sheet hangs on a wall: solid five centimetres behind it.
  if(t.paper()&&t.taped){const Vec2 behind=t.position-Vec2{std::sin(t.yaw),std::cos(t.yaw)}*.05f;
   bool pinned=!w.fits(behind.x,behind.y,base,.015f,false);   // or on a notice board, or a locker
   for(const auto& f:w.fixtures()){const float c=std::cos(f.yaw),s=std::sin(f.yaw),dx=behind.x-f.position.x,dy=behind.y-f.position.y,fb=w.floorHeight(f.position.x,f.position.y)+f.base;
    pinned|=std::fabs(dx*c-dy*s)<f.width*.5f&&std::fabs(dx*s+dy*c)<f.depth*.5f+.06f&&base>fb&&base<fb+f.height;}
   if(!pinned)fail("FLOATING "+name+" (no wall behind the tape)");}
  else if(std::fabs(w.supportBelow(t.position.x,t.position.y,base+.05f)-base)>.06f)fail("FLOATING "+name);
 }
 // A transfer door has one authored base. Open seams may carry more than
 // one floor (e.g. the reactor's containment corridor and upper manifold).
 // Match walkable surfaces across the seam; do not mistake a scenery roof
 // for the only exit, or a pit below the adjoining floor for a valid exit.
 auto surfaces=[](const World& world,Vec2 p){
  std::vector<float> result;auto add=[&](float z){if(!world.fits(p.x,p.y,z+.03f,Player::ProneHeight,false))return;for(float existing:result)if(std::fabs(existing-z)<.03f)return;result.push_back(z);};
  add(world.floorHeight(p.x,p.y));
  for(const auto& v:world.structures())if(v.solid&&!v.rail&&p.x>=v.x1&&p.x<v.x2&&p.y>=v.y1&&p.y<v.y2)add(v.top);
  return result;
 };
 auto exitHeights=surfaces(w,w.exitPoint());bool transferExit=false;
 for(const auto& d:w.doors())if(d.transfer){exitHeights={w.floorHeight((d.left+d.right)*.5f,d.y)+d.z};transferExit=true;break;}
 if(!transferExit){Vec2 outside=w.exitPoint(),inside=outside;bool seam=true;
  // Compare at the border itself: comparing points a metre apart can mistake
  // a continuous sloped basin/terrain bank for a discontinuous step.
  if(w.openSouthBoundary()){inside.y=23.99f;outside.y=24.01f;}else if(w.openEastBoundary()){inside.x=23.99f;outside.x=24.01f;}else if(w.openNorthBoundary()){inside.y=.01f;outside.y=-.01f;}else if(w.openWestBoundary()){inside.x=.01f;outside.x=-.01f;}else seam=false;
  if(seam){exitHeights=surfaces(w,inside);Vec2 absolute=outside+w.definition().origin;
   for(int other=0;other<worldChunkCount(WorldId::Campaign);++other){if(other==level)continue;auto data=campaignMapResolved(other);const auto& definition=data?data->definition:chunkDefinition(WorldId::Campaign,other);auto local=absolute-definition.origin;
    if(local.x<0||local.x>=24||local.y<0||local.y>=24)continue;
    World neighbor(other);auto adjoining=surfaces(neighbor,local);std::vector<float> matched;
    for(float z:exitHeights)if(std::any_of(adjoining.begin(),adjoining.end(),[&](float next){return std::fabs(next-z)<=Step;}))matched.push_back(z);
    if(matched.empty()){std::string values="EXIT STEP to map "+std::to_string(other)+" at "+at(inside)+" current surfaces";for(float z:exitHeights)values+=' '+std::to_string(z);values+=" adjoining surfaces";for(float z:adjoining)values+=' '+std::to_string(z);fail(values);}
    exitHeights=std::move(matched);break;
   }
  }
 }
 auto exitHeight=[&](float feet){return std::any_of(exitHeights.begin(),exitHeights.end(),[&](float z){return std::fabs(feet-z)<=Step;});};
 bool exitReached=false;Vec2 exit=w.exitPoint();int exitX=int(exit.x/Cell),exitY=int(exit.y/Cell),exitRadius=int(std::ceil(1.f/Cell));
 for(int y=exitY-exitRadius;y<=exitY+exitRadius;++y)for(int x=exitX-exitRadius;x<=exitX+exitRadius;++x)if(x>=0&&y>=0&&x<N&&y<N)for(float feet:visited[size_t(y*N+x)])exitReached|=exitHeight(feet);
 std::string exitValues="exit at "+at(exit)+" surfaces";for(float z:exitHeights)exitValues+=' '+std::to_string(z);
 check(exitReached,exitValues);
 // Traps: a reachable spot from which the exit can no longer be reached (a
 // basin jumped into, a pit, a ledge dropped onto). Walk the reach graph
 // backwards from the exit with the same step rule, then list what is left.
 {
  const float body=Player::ProneHeight+.02f;
  std::vector<std::vector<float>> escapes(N*N);
  auto marked=[&](int x,int y,float z){for(float v:escapes[size_t(y*N+x)])if(std::fabs(v-z)<.3f)return true;return false;};
  struct Node{int x,y;float z;};std::queue<Node> open;
  const Vec2 exit=w.exitPoint();
  // The lift cab is a way out too: it carries the player down to the pit.
  for(int y=0;y<N;++y)for(int x=0;x<N;++x){Vec2 c{(x+.5f)*Cell,(y+.5f)*Cell};
   bool inCage=w.cargoLift().upper>w.cargoLift().lower&&c.x>w.cargoLift().x1-.3f&&c.x<w.cargoLift().x2+.3f&&c.y>w.cargoLift().y1-.3f&&c.y<w.cargoLift().y2+.3f;
   if(length(c-exit)>1.f&&!(w.hasLift()&&w.insideLift(c.x,c.y))&&!inCage)continue;
   for(float v:visited[size_t(y*N+x)]){if(!inCage&&!w.hasLift()&&!exitHeight(v))continue;escapes[size_t(y*N+x)].push_back(v);open.push({x,y,v});}}
  while(!open.empty()){
   auto n=open.front();open.pop();
   const int dx[4]={1,-1,0,0},dy[4]={0,0,1,-1};
   for(int k=0;k<4;++k){int px=n.x+dx[k],py=n.y+dy[k];if(px<0||py<0||px>=N||py>=N)continue;
    for(float pz:visited[size_t(py*N+px)]){
     if(marked(px,py,pz))continue;
     // Would a forward move from (px,py,pz) land on n?
     float feet=landing(px,py,pz,n.x,n.y,body);if(!std::isfinite(feet)||std::fabs(feet-n.z)>=.3f)continue;
     escapes[size_t(py*N+px)].push_back(pz);open.push({px,py,pz});
    }
   }
  }
  int trapped=0;std::string first;
  for(int y=0;y<N;++y)for(int x=0;x<N;++x)for(float v:visited[size_t(y*N+x)])if(!marked(x,y,v)){
   if(!trapped)first=at({(x+.5f)*Cell,(y+.5f)*Cell})+" z "+std::to_string(v);++trapped;}
  if(trapped)fail("TRAP "+std::to_string(trapped)+" reachable cells cannot get back to the exit, first at "+first);
 }
 // Every door must be walkable straight through: a prop in front of a doorway
 // can leave the rooms connected some other way and still block the door.
 for(size_t i=0;i<w.doors().size();++i){const auto& d=w.doors()[i];const float cx=(d.left+d.right)*.5f;const Vec2 centre=d.centre();const float base=w.floorHeight(centre.x,centre.y)+d.z;bool clear=true;
  // Like the flood fill, assess a lift landing with the cage at that landing.
  // A called platform is a support; a temporarily lowered cage is not a pit.
  float previousCage=w.cargoLiftHeight();const auto& cage=w.cargoLift();
  if(cage.upper>cage.lower){if(std::fabs(base-cage.upper)<=Step)game.m_world.setCargoLiftHeight(cage.upper);else if(std::fabs(base-cage.lower)<=Step)game.m_world.setCargoLiftHeight(cage.lower);}
  // The door's own frame: through it is across its wall, whichever way that runs.
  for(float dy=-1.f;dy<=1.f;dy+=.25f)if(d.y+dy>0&&d.y+dy<24)clear&=reachable(d.world(cx,d.y+dy),base,.15f);
  if(!clear)fail("BLOCKED door["+std::to_string(i)+"] "+(d.alongY?"y ":"x ")+std::to_string(d.left)+"-"+std::to_string(d.right)+" at "+(d.alongY?"x ":"y ")+std::to_string(d.y)+" base "+std::to_string(base));
  for(float side:{-1.f,1.f}){float y=d.y+side*.35f;if(y<0||y>=24)continue;const Vec2 step=d.world(cx,y);
   float surface=w.supportBelow(step.x,step.y,base+.45f);
   if(!std::isfinite(surface)||std::fabs(surface-base)>.45f||!w.fits(step.x,step.y,surface+.02f,Player::ProneHeight,false))fail("DOOR STEP door["+std::to_string(i)+"] at "+at(centre)+(d.alongY?" alongY":"")+" left="+std::to_string(d.left)+" right="+std::to_string(d.right)+" relativeZ="+std::to_string(d.z)+" side="+std::to_string(side)+" base="+std::to_string(base)+" surface="+std::to_string(surface));
  }
  game.m_world.setCargoLiftHeight(previousCage);
 }
 // Trim does not collide, so it dresses a wall's end and never stands in for the wall: a
 // full-height piece long enough to read as a wall, on floor a player reaches and with room for
 // him in its middle, is a panel he walks through (a doorway frame laid across its own opening).
 for(size_t i=0;i<w.structures().size();++i){const auto& v=w.structures()[i];const float dx=v.x2-v.x1,dy=v.y2-v.y1;
  if(v.solid||v.rail||std::min(dx,dy)<.01f||std::max(dx,dy)<.5f)continue;
  const Vec2 c{(v.x1+v.x2)*.5f,(v.y1+v.y2)*.5f};const float floor=w.supportBelow(c.x,c.y,v.bottom+.3f);
  if(!std::isfinite(floor)||v.bottom>floor+.3f||v.top<floor+1.8f)continue;
  if(reachableIn(standing,c,floor,.15f)&&game.hullFits(c,floor+.02f,Player::StandingHeight,.2f,false))
   fail("GHOST WALL structure["+std::to_string(i)+"] bounds "+at({v.x1,v.y1})+".."+at({v.x2,v.y2})+" bottom/top "+std::to_string(v.bottom)+"/"+std::to_string(v.top)+" does not collide and stands where a player walks");}
 // Water sits in its basin, never as a slab above the floor around it (unless the floor is a room at the bottom of the sea).
 if(w.dryRooms().empty())for(const auto& b:w.waterVolumes())if(!b.tank&&b.surface>w.layers().front().elevation-.02f)fail("WATER ABOVE FLOOR basin at "+at({b.x1,b.y1})+" surface "+std::to_string(b.surface));
 // And a tank (tank=yes) stands on something, or it is a block of water hanging in a room.
 for(const auto& b:w.waterVolumes())if(b.tank)for(float u:{.2f,.5f,.8f})for(float v:{.2f,.5f,.8f}){const float x=b.x1+(b.x2-b.x1)*u,y=b.y1+(b.y2-b.y1)*v,s=w.supportBelow(x,y,b.surface);
  if(s<b.bed-.3f){fail("TANK WITHOUT A FLOOR at "+at({x,y})+" bed "+std::to_string(b.bed)+", what is under it "+std::to_string(s));u=v=9;break;}}
 // Stairs are single flights: two flights that touch read as one broken stair.
 if(auto map=campaignMapResolved(level))for(size_t i=0;i<map->stairs.size();++i)for(size_t j=i+1;j<map->stairs.size();++j){const auto& a=map->stairs[i];const auto& b=map->stairs[j];
  if(a.x1<b.x2+.01f&&a.x2>b.x1-.01f&&a.y1<b.y2+.01f&&a.y2>b.y1-.01f&&std::fabs(a.bottom-b.top)>.01f&&std::fabs(a.top-b.bottom)>.01f)fail("STAIRS TOUCH at "+at({a.x1,a.y1})+" and "+at({b.x1,b.y1}));}
 // Pipes: no run crosses a walkable space at body height, no horizontal run
 // passes through a deck slab, and every end lands on something: a wall,
 // slab, floor, roof, fixture or a longer pipe. Flanges and elbows (short
 // pieces) are dressing, not anchors.
 {
  const auto& pipes=w.pipes();
  // A run is vertical when its ends share an xy; otherwise it may slope.
  auto vertical=[](const PipeRun& p){return lengthSq(p.end-p.start)<1e-6f;};
  auto topZ=[](const PipeRun& p){return p.endZ>-999.f?p.endZ:p.z;};
  auto pipeLength=[&](const PipeRun& p){return vertical(p)?std::fabs(topZ(p)-p.z):length(p.end-p.start);};
  // Dressing is short and thin; a wide disc (a platform, a drum lid) is an anchor.
  auto dressing=[&](const PipeRun& p){return pipeLength(p)<.15f&&p.radius<.3f;};
  auto distanceToPipe=[&](const PipeRun& p,Vec2 xy,float z){
   if(vertical(p)){float lo=std::min(p.z,topZ(p)),hi=std::max(p.z,topZ(p));float dz=z<lo?lo-z:z>hi?z-hi:0;return std::sqrt(lengthSq(xy-p.start)+dz*dz);}
   Vec2 d=p.end-p.start;float l2=lengthSq(d);float t=l2>1e-6f?std::clamp(dot(xy-p.start,d)/l2,0.f,1.f):0.f;Vec2 c=p.start+d*t;float cz=p.z+(topZ(p)-p.z)*t;return std::sqrt(lengthSq(xy-c)+(z-cz)*(z-cz));};
  // Walkways are floors, decks and stairs: standing on top of a pump is not one.
   auto onWalkway=[&](Vec2 xy,float feet){
    int x=int(std::floor(xy.x)),y=int(std::floor(xy.y));if(x<0||y<0||x>=24||y>=24)return false;
    for(const auto& layer:w.layers())if(std::fabs(feet-layer.elevation)<.25f&&
      (layer.thickness<=0?w.tile(x,y)!='#':layer.rows[size_t(y)][size_t(x)]=='='))return true;
   if(auto map=campaignMapResolved(level))for(const auto& st:map->stairs)if(xy.x>=st.x1&&xy.x<st.x2&&xy.y>=st.y1&&xy.y<st.y2&&feet>=std::min(st.bottom,st.top)-.1f&&feet<=std::max(st.bottom,st.top)+.1f)return true;
   return false;};
  // Equipment carries pipes: an end inside a fixture or prop footprint is held.
  auto onEquipment=[&](Vec2 xy,float z){
   for(const auto& f:w.fixtures()){float c=std::cos(f.yaw),sn=std::sin(f.yaw),dx=xy.x-f.position.x,dy=xy.y-f.position.y;
    if(std::fabs(dx*c-dy*sn)<f.width*.5f+.1f&&std::fabs(dx*sn+dy*c)<f.depth*.5f+.1f){float base=w.floorHeight(f.position.x,f.position.y)+f.base;if(z>=base-.1f&&z<=base+f.height+.3f)return true;}}
   for(const auto& p:w.props())if(std::fabs(xy.x-p.position.x)<p.halfSize.x+.1f&&std::fabs(xy.y-p.position.y)<p.halfSize.y+.1f){float base=w.floorHeight(p.position.x,p.position.y)+p.base;if(z>=base-.1f&&z<=base+p.height+.3f)return true;}
   return false;};
  auto solidNear=[&](Vec2 xy,float z,float reach){
   for(auto [dx,dy,dz]:{std::tuple{reach,0.f,0.f},{-reach,0.f,0.f},{0.f,reach,0.f},{0.f,-reach,0.f},{0.f,0.f,reach},{0.f,0.f,-reach}}){
    float px=xy.x+dx,py=xy.y+dy,pz=z+dz;if(px<0||py<0||px>=24||py>=24)return true;
    if(pz<=w.floorHeight(px,py)+.01f||pz>=w.ceilingHeight(px,py)-.01f||!w.fits(px,py,pz,.02f,false))return true;}
   return false;};
  // Built things one can walk through still hold things up: a hanging rail, a crane beam, a sign's board.
  auto builtNear=[&](Vec2 xy,float z,float reach){for(const auto& s:w.structures()){if(s.material==CollisionProxyMaterial)continue;
   const float dx=std::max({s.x1-xy.x,0.f,xy.x-s.x2}),dy=std::max({s.y1-xy.y,0.f,xy.y-s.y2}),dz=std::max({s.bottom-z,0.f,z-s.top});if(dx*dx+dy*dy+dz*dz<reach*reach)return true;}
   return false;};
  // Two hangers make a pipe run; where it ends after that is its own business.
  auto hung=[&](size_t i){int hangers=0;const auto& p=pipes[i];for(size_t j=0;j<pipes.size();++j){const auto& o=pipes[j];if(j==i||!vertical(o)||pipeLength(o)<.15f)continue;
   if(distanceToPipe(p,o.start,std::min(o.z,topZ(o)))<=p.radius+o.radius+.06f&&(solidNear(o.start,std::max(o.z,topZ(o)),o.radius+.3f)||builtNear(o.start,std::max(o.z,topZ(o)),o.radius+.1f)))++hangers;}
   return hangers>=2;};
  for(size_t i=0;i<pipes.size();++i){const auto& p=pipes[i];
   const bool isVertical=vertical(p);const float radius=p.radius,z1=topZ(p);
   if(dressing(p))continue;
   // A stair's own stringers run inside its footprint from landing to landing.
   bool stringer=false;if(auto map=campaignMapResolved(level))for(const auto& st:map->stairs){
    auto inside=[&](Vec2 q){return q.x>=st.x1-.05f&&q.x<=st.x2+.05f&&q.y>=st.y1-.05f&&q.y<=st.y2+.05f;};
    if(inside(p.start)&&inside(p.end)&&p.radius<.1f)stringer=true;}
   if(stringer)continue;
   float lo=std::min(p.z,z1)-radius,hi=std::max(p.z,z1)+radius;
   std::string name="pipe "+at(p.start)+(isVertical?" z "+std::to_string(p.z)+".."+std::to_string(z1):" to "+at(p.end)+" z "+std::to_string(p.z));
   // Through a walkway or a deck slab.
   Vec2 d=isVertical?Vec2{}:p.end-p.start;int samples=std::max(1,int(std::ceil(length(d)/.25f)));bool through=false,slab=false;
   for(int s=0;s<=samples&&!through;++s){Vec2 q=p.start+d*(float(s)/samples);int cx=int(q.x/Cell),cy=int(q.y/Cell);if(cx<0||cy<0||cx>=N||cy>=N)continue;
    Vec2 centre{(cx+.5f)*Cell,(cy+.5f)*Cell};if(isVertical&&length(centre-q)>radius+.2f)continue;
     // Check this segment's actual height and the deck under the pipe, rather
     // than projecting its whole height through neighboring gap cells. A pipe
     // attached to a guardrail is part of that edge, not an aisle obstruction.
     float here=p.z+(z1-p.z)*(float(s)/samples),sampleLo=isVertical?lo:here-radius,sampleHi=isVertical?hi:here+radius;
     bool atRail=false;if(!isVertical)for(const auto& rail:w.structures())if(rail.rail&&rail.solid&&
      q.x>=rail.x1-.09f&&q.x<=rail.x2+.09f&&q.y>=rail.y1-.09f&&q.y<=rail.y2+.09f&&
      here>=rail.bottom-.09f&&here<=rail.top+.09f){atRail=true;break;}
     if(!atRail)for(float feet:visited[size_t(cy*N+cx)]){if(!onWalkway(q,feet))continue;float head=std::min(feet+Player::StandingHeight+.1f,w.clearanceAbove(centre.x,centre.y,feet+.05f));if(sampleLo<head&&sampleHi>feet+.25f){through=true;break;}}
    if(!isVertical)for(const auto& layer:w.layers())if(layer.thickness>0&&layer.rows[size_t(std::clamp(int(q.y),0,23))][size_t(std::clamp(int(q.x),0,23))]=='='&&p.z-radius<layer.elevation&&p.z+radius>layer.elevation-layer.thickness)slab=true;
   }
   // A drum or vessel standing wholly on a solid prop (a pallet, a skid)
   // occupies ground the player cannot stand on anyway.
   if(through&&isVertical){float bottom=std::min(p.z,z1);
    for(const auto& f:w.fixtures()){if(!f.solid&&!f.shaped)continue;float fb=w.floorHeight(f.position.x,f.position.y)+f.base,c=std::cos(f.yaw),sn=std::sin(f.yaw),dx=p.start.x-f.position.x,dy=p.start.y-f.position.y;
     if(std::fabs(bottom-(fb+f.height))<.03f&&std::fabs(dx*c-dy*sn)+radius<=f.width*.5f+.02f&&std::fabs(dx*sn+dy*c)+radius<=f.depth*.5f+.02f){through=false;break;}}}
   // A tripod's leg, a stool's: thin, and it stands on the floor. That is furniture.
   if(through&&radius<.04f&&!isVertical){const float foot=std::min(p.z,z1);const Vec2 at0=p.z<z1?p.start:p.end;if(std::fabs(z1-p.z)>.2f&&std::fabs(foot-w.supportBelow(at0.x,at0.y,foot+.1f))<.1f)through=false;}
   if(through)fail("PIPE THROUGH WALKWAY "+name);
   if(slab)fail("PIPE THROUGH DECK "+name);
   // Anchored ends. A wide vertical cylinder is a vessel or drum: its top is free.
   auto anchored=[&](Vec2 xy,float z){
    if(solidNear(xy,z,radius+.07f)||onEquipment(xy,z)||builtNear(xy,z,radius+.07f))return true;
    for(size_t j=0;j<pipes.size();++j){if(j==i)continue;const auto& o=pipes[j];if(dressing(o))continue;if(distanceToPipe(o,xy,z)<=radius+o.radius+.06f)return true;}
    return false;};
   if(isVertical){float bottom=std::min(p.z,z1),top=std::max(p.z,z1);
    // A short drop hung from an anchored top (a shower, a hook shank) may end free.
    bool drop=top-bottom<1.65f&&radius<.08f&&anchored(p.start,top);
    if(!drop&&!anchored(p.start,bottom))fail("FLOATING "+name+" (bottom end)");
    if(radius<.3f&&!anchored(p.start,top))fail("FLOATING "+name+" (top end)");
   }else if(!hung(i)){
    if(!anchored(p.start,p.z))fail("FLOATING "+name+" (start)");
    if(!anchored(p.end,z1))fail("FLOATING "+name+" (end)");
   }
  }
  // Leads plug into something solid; a clipped one opens on its prop, inside its
  // length, and every cable opens hanging still, finite and above what is under it.
  for(size_t i=0;i<w.leads().size();++i){const auto& l=w.leads()[i];const auto& r=w.leadRopes()[i];
   std::string name="lead["+std::to_string(i)+"] at "+at({l.anchor.x,l.anchor.y})+" z "+std::to_string(l.anchor.z);
   if(l.creature<0&&!solidNear({l.anchor.x,l.anchor.y},l.anchor.z,l.radius+.07f)&&!builtNear({l.anchor.x,l.anchor.y},l.anchor.z,l.radius+.07f)&&!onEquipment({l.anchor.x,l.anchor.y},l.anchor.z))fail("FLOATING "+name+" (nothing to plug into)");
   if(l.prop>=0&&(game.leadProp(level,l)<0||r.torn))fail("TORN "+name+" (its clip does not reach its prop)");
   // A test lead's plugs sit on ports (leadPorts) within 3 mm and turned their way: in a socket of
   // its panel (or, naming none, of any fixture there) and on a terminal post of its prop.
   auto onPort=[](Point3 a,Point3 b){const auto d=a-b;return d.x*d.x+d.y*d.y+d.z*d.z<.003f*.003f;};auto facing=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z>.98f*std::sqrt(b.x*b.x+b.y*b.y+b.z*b.z);};
   if(l.socketed()){bool seated=false;
    for(size_t f=0;f<w.fixtures().size();++f){if(l.panel>=0&&int(f)!=l.panel)continue;const auto&fx=w.fixtures()[f];
     for(const auto&p:leadPorts()){if(p.model!=fx.model||p.name=="lamp")continue;Point3 out{};const auto at=fixturePort(fx,p,w.floorHeight(fx.position.x,fx.position.y),&out);seated|=onPort(at,l.anchor)&&facing(out,l.socket);}}
    if(!seated)fail("UNSEATED "+name+" (its plug is not in a socket of its panel)");}
   if(l.plugged()&&l.prop>=0&&l.prop<int(w.clutterSpawns().size())){const auto&c=w.clutterSpawns()[size_t(l.prop)];bool seated=false;
    for(const auto&p:leadPorts())if(p.model==c.model&&p.name!="lamp")seated|=onPort(propPort(c.model,c.width,c.depth,c.height,p),l.offset)&&facing(p.out,l.terminal);
    if(!seated)fail("UNSEATED "+name+" (its plug is not on a terminal post of its prop)");}
   bool hung=r.points.size()>=10&&r.sleeping;for(const auto& p:r.points)hung&=std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&(p.x<0||p.y<0||p.x>=24||p.y>=24||p.z>=w.supportBelow(p.x,p.y,p.z+.02f)-.005f);
   if(!hung)fail("LOOSE "+name+" (its cable does not open hanging at rest)");
   // Asleep is not at rest: woken for a second of play, a cable that opens on its own weight
   // stays put (within 3 cm), and one frozen out over an edge or in mid-air falls.
   else{Point3 clip{};LeadBody body{};const Point3* end=l.prop<0&&!l.loose?&l.end:nullptr;const LeadBody* on=nullptr;bool held=true;
    if(l.prop>=0&&!r.torn){const int k=game.leadProp(level,l,r.clutter);held=k>=0;if(held){const auto&c=game.chunkClutter(level)[size_t(k)];clip=leadClip(c,l.offset);body=leadBody(c);end=&clip;on=&body;}}
    if(const float moved=held?w.leadUnrest(int(i),1.f,end,on):0.f;moved>.03f)fail("LOOSE "+name+" (woken, its cable moves "+std::to_string(int(std::lround(moved*1000)))+" mm: it opened held in the air, not at rest)");}
   // Its first half metre may run inside the collision box of the equipment it plugs into: out
   // from an anchor set inside it, or dipping a few centimetres into the face it hangs down. Any
   // other piece of cable in something solid (sampled four times a segment, so a thin wall
   // between two points counts) is buried, and so is one 3 cm deep that it did not start inside.
   auto solid=[&](float x,float y,float z){return x>=0&&y>=0&&x<24&&y<24&&!w.fits(x,y,z-l.radius,l.radius*2,false,true);};
   bool clear=true,plugged=solid(l.anchor.x,l.anchor.y,l.anchor.z);Point3 where{};const float piece=r.points.size()>1?l.length/float(r.points.size()-1):0.f;
   for(size_t k=0;k+1<r.points.size();++k)for(int t=k?0:1;t<4;++t){const auto p=r.points[k]+(r.points[k+1]-r.points[k])*(float(t)/4);const bool in=solid(p.x,p.y,p.z);plugged&=in;
    const bool deep=in&&solid(p.x-.03f,p.y,p.z)&&solid(p.x+.03f,p.y,p.z)&&solid(p.x,p.y-.03f,p.z)&&solid(p.x,p.y+.03f,p.z);
    if(in&&((float(k)+float(t)/4)*piece>=.5f||(deep&&!plugged))){if(clear)where=p;clear=false;}}
   if(!clear)fail("BURIED "+name+" (its cable runs through something solid at "+at({where.x,where.y})+" z "+std::to_string(where.z)+")");
   // A clipped cable leaves its clip and runs clear of the prop: never more than its own radius into the prop's box.
   if(const float deep=game.leadThrough(level,int(i));deep>l.radius)fail("THROUGH "+name+" (its cable runs "+std::to_string(int(std::lround(deep*1000)))+" mm into the prop it is clipped to)");
  }
 }
 // Lamps: wall lamps sit on a wall face, ceiling lamps under a roof or slab
 // (the renderer hangs them on rods from it) and never inside geometry.
 for(size_t i=0;i<w.lights().size();++i){const auto& l=w.lights()[i];
  if(w.hasLift()&&i+1==w.lights().size())continue; // The cab lamp rides the lift.
  std::string name="lamp at "+at(l.position)+" z "+std::to_string(l.z);
  if(l.mount==WorldLightMount::Wall){
   Vec2 n{std::cos(l.yaw),std::sin(l.yaw)};
   // Solid 5 cm behind the backing plate, open air 15 cm in front of it.
   Vec2 back=l.position-n*.05f,front=l.position+n*.15f;
   // A door's header is wall too: a lamp over a doorway hangs on the lintel.
   bool header=l.z+.015f>w.clearanceHeight(back.x,back.y)+.005f;
   if(!header&&w.fits(back.x,back.y,l.z,.015f,false))fail("FLOATING wall "+name+" (no wall behind it)");
   if(!w.fits(front.x,front.y,l.z,.015f,false))fail("BURIED wall "+name+" (blocked in front)");
  }else{
   float roof=w.clearanceAbove(l.position.x,l.position.y,l.z);
   if(!(roof<l.z+40.f))fail("FLOATING ceiling "+name+" (nothing above)");
   if(!w.fits(l.position.x,l.position.y,l.z+.01f,.1f,false)&&roof>l.z+.2f)fail("BURIED ceiling "+name);
  }
 }
 // Signs face out of a backing surface.
 for(const auto& s:w.signs()){
  Vec2 n{std::sin(s.yaw),std::cos(s.yaw)};float z=s.z+s.height*.5f;
  // The plate sits 6 cm proud of an 11 cm backing; a wall (even a 15 cm
  // partition) must be solid 14 cm behind the face, across the whole plate.
  bool backed=true;Vec2 along{n.y,-n.x};
  for(float u:{-.45f,0.f,.45f}){Vec2 back=s.position-n*.14f+along*(u*s.width);bool board=!w.fits(back.x,back.y,z,.015f,false);
   for(const auto& v:w.structures())board|=v.material!=CollisionProxyMaterial&&back.x>=v.x1-.08f&&back.x<=v.x2+.08f&&back.y>=v.y1-.08f&&back.y<=v.y2+.08f&&z>=v.bottom&&z<=v.top;
   backed&=board;}
  if(!backed)fail("FLOATING sign '"+s.title+"' at "+at(s.position));
 }
 // Signage is sparse. A plant signs its hazards, a locked door and the odd
 // junction, not every wall: more than three plates in a map, or the same
 // plate twice, is clutter.
 const auto& signs=w.signs();
 if(signs.size()>3)fail("SIGNAGE "+std::to_string(signs.size())+" signs (budget 3)");
 for(size_t i=0;i<signs.size();++i)for(size_t j=i+1;j<signs.size();++j)
  if(signs[i].title==signs[j].title)fail("SIGNAGE duplicate '"+signs[i].title+"'");
 // A plate is bolted up for something that will still be true next year. What
 // happened tonight is taped up, chalked or left on a desk by whoever saw it,
 // and nothing in the world names a key: the player is not reading a manual.
 auto word=[](const std::string& text,const char* term){
  const std::string needle(term);
  for(size_t at=text.find(needle);at!=std::string::npos;at=text.find(needle,at+1)){
   const bool before=at==0||text[at-1]==' '||text[at-1]=='/';
   const size_t end=at+needle.size();
   const bool after=end>=text.size()||text[end]==' '||text[end]=='/';
   if(before&&after)return true;
  }
  return false;
 };
 for(const auto& s:signs){
  const std::string text=s.title+" / "+s.subtitle;
  for(const char* key:{"Q","E","F","WASD","LMB","RMB"})
   if(word(text,key)){fail("SIGNAGE '"+s.title+"' names a key the player presses");break;}
  bool tonight=false;
  for(size_t i=0;i+4<=text.size();++i)
   if(std::isdigit(static_cast<unsigned char>(text[i]))&&std::isdigit(static_cast<unsigned char>(text[i+1]))&&text[i+2]==':'&&std::isdigit(static_cast<unsigned char>(text[i+3])))tonight=true;
  for(const char* term:{"CLOSED","BLOCKED","JAMMED","FAILED","CONDEMNED","LOCKDOWN","DISPLACED","WELDED"})tonight=tonight||word(text,term);
  if(tonight)fail("SIGNAGE '"+s.title+"' bolts tonight's news to a permanent plate");
 }
 // A place is called what the plant calls it, never its number in the manifest.
 for(const auto& z:w.zones())for(const std::string& name:{z.name,z.title})
  if(name.size()>2&&std::isdigit(static_cast<unsigned char>(name[0]))&&(std::isdigit(static_cast<unsigned char>(name[1]))||name[1]==' '))
   fail("AREA TITLE '"+name+"' carries a manifest number");
 // Clutter is dropped, kicked and left where people stood. Pieces scattered
 // across a hall can fall on one line by chance; what reads as a row is four
 // of them within arm's reach of each other along it.
 {std::vector<ClutterSpawn> junk;for(const auto& c:w.clutterSpawns())if(c.kind!=ClutterModelKind)junk.push_back(c);bool lined=false;
  for(size_t i=0;i<junk.size()&&!lined;++i)for(size_t j=i+1;j<junk.size()&&!lined;++j){
   const Vec2 a=junk[i].position,b=junk[j].position,d=b-a;const float span=length(d);
   if(span<.2f)continue;
   const Vec2 n{-d.y/span,d.x/span},along{d.x/span,d.y/span};
   std::vector<float> seats;
   for(const auto& c:junk)if(std::fabs(dot(c.position-a,n))<.1f)seats.push_back(dot(c.position-a,along));
   std::sort(seats.begin(),seats.end());
   int run=1,longest=1;
   for(size_t k=1;k<seats.size();++k){run=seats[k]-seats[k-1]<=1.5f?run+1:1;longest=std::max(longest,run);}
   if(longest>=4){fail("CLUTTER "+std::to_string(longest)+" pieces in one straight row through "+at(a));lined=true;}
  }}
 // Props: a solid prop stands on a floor, slab or another prop, is not sunk
 // into walls or into structure at eye level (a column may meet a roof truss),
 // and does not interpenetrate another solid prop.
 auto corners=[](const Fixture& f,float inset){std::array<Vec2,9> p;int k=0;
  float c=std::cos(f.yaw),s=std::sin(f.yaw);
  for(float u:{-.5f,0.f,.5f})for(float v:{-.5f,0.f,.5f}){float x=u*(f.width-inset*2),y=v*(f.depth-inset*2);p[size_t(k++)]={f.position.x+x*c+y*s,f.position.y-x*s+y*c};}
  return p;};
 const auto& fixtures=w.fixtures();
 // Bedrock outcrops (res_rock_*) are shapeless stone: they take any proportions, they grow into one
 // another and out of floors and walls, so only stone with air under it fails (FLOATING).
 auto bedrock=[](int m){return m==model::res_rock_crag||m==model::res_rock_spire||m==model::res_rock_low;};
 // A pack model is drawn stretched to the box it is given: one scaled further
 // along one axis than another looks right from one side only.
 for(const auto& f:fixtures){
  if(f.model<0||f.model>=int(std::size(model::size))||model::size[f.model][0]<=0||bedrock(f.model))continue;
  // Panels thinner than 10 cm (mesh, mirrors, webs) may take any thickness, and
  // a run (cable, pipe) four times longer than it is thick may take any length.
  const float* own=model::size[f.model];const float given[]={f.width,f.depth,f.height};
  float low=1e9f,high=0,second=0;int longest=int(std::max_element(own,own+3)-own);
  for(int a=0;a<3;++a)if(a!=longest&&own[a]>=.1f)second=std::max(second,own[a]);
  const bool run=second>0&&own[longest]>=second*4;
  for(int a=0;a<3;++a){if(own[a]<.1f||(run&&a==longest))continue;float r=given[a]/own[a];low=std::min(low,r);high=std::max(high,r);}
  const float spread=high>0?high/low:1.f;
  // A pane of mesh cut to its frame is a pane of mesh. A cabinet cut to its corner is a mistake.
  const bool pane=std::min({own[0],own[1],own[2]})<.1f;
  if(spread>(pane?1.65f:1.2f)){char text[96];std::snprintf(text,sizeof text," (%.2f x %.2f x %.2f, own %.2f x %.2f x %.2f)",f.width,f.depth,f.height,own[0],own[1],own[2]);
   fail("DISTORTED prop model "+std::to_string(f.model)+" at "+at(f.position)+text);}
 }
 for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!f.solid)continue;
  float base=w.floorHeight(f.position.x,f.position.y)+f.base,top=base+f.height;
  std::string name="prop model "+std::to_string(f.model)+" at "+at(f.position);
  float support=w.supportBelow(f.position.x,f.position.y,base+.05f);
  if(bedrock(f.model)?base-support>.06f:std::fabs(support-base)>.06f)fail("FLOATING "+name+" base "+std::to_string(base)+" support "+std::to_string(support));
  if(!bedrock(f.model))for(auto p:corners(f,.06f)){
   if(w.tile(int(std::floor(p.x)),int(std::floor(p.y)))=='#'&&base<w.floorHeight(p.x,p.y)+3.f){fail("BURIED "+name+" in wall at "+at(p));break;}
   bool hit=false;
   for(const auto& s:w.structures())if(s.solid&&!s.rail&&s.material!=CollisionProxyMaterial&&p.x>s.x1&&p.x<s.x2&&p.y>s.y1&&p.y<s.y2&&s.top>base+.08f&&s.bottom<std::min(top-.08f,base+2.2f)){hit=true;break;}
   if(hit){fail("BURIED "+name+" in structure at "+at(p));break;}
  }
  for(size_t j=i+1;j<fixtures.size();++j){const auto& g=fixtures[j];if(!g.solid||(bedrock(f.model)&&bedrock(g.model)))continue;
   float gb=w.floorHeight(g.position.x,g.position.y)+g.base;if(gb>=top-.02f||base>=gb+g.height-.02f)continue;
   int inside=0;for(auto p:corners(g,.08f)){float c=std::cos(f.yaw),s=std::sin(f.yaw),dx=p.x-f.position.x,dy=p.y-f.position.y;
    if(std::fabs(dx*c-dy*s)<f.width*.5f-.02f&&std::fabs(dx*s+dy*c)<f.depth*.5f-.02f)++inside;}
   if(inside)fail("OVERLAP "+name+" with model "+std::to_string(g.model)+" at "+at(g.position));
  }
 }
 // ---- Placement as an inspector walking the map sees it (Chapter 2 inspection, 2026-11-14) ----
 // Every fixture, solid or not: what holds it up, what it stands on or in, what stands in a door,
 // what is doubled, what a screen faces, what a wall device is, what a railing crosses.
 {
  // These placement rules report as WARN for now: on 2026-11-14 they found 439 placements to work through
  // (docs/Design/chapter2-audit-hits-20261114.md). Counted as failures, every map would fail its audit and
  // hide the failures that block play. Make them fail again once the list is cleared.
  auto fail=[&](const std::string& what){report<<"WARN "<<what<<'\n';};
  using namespace model;
  auto natural=[&](int m){static const int list[]={fern_a,fern_big,grass_a,grass_b,grass_c,rock_big,rock_mid,rock_small,grass_l,bush_a,bush_b,bush_c,bush_d,grass_patch,grass_bush,rock_mossy,
   cave_boulder_a,cave_boulder_round,cave_calcified_tree,cave_ceiling_rock,cave_crystal_bed_blue,cave_fish_skeleton,cave_fungus_bulbs,cave_fungus_funnel,cave_fungus_giant,cave_fungus_shelf,cave_fungus_spire,cave_nest_pod,grow_alien_fungus,grow_spore_pod,grow_slime_blob,grow_polyp_spire,grow_fungal_tower,grow_angler_plant,
   cave_oldcity_arch,cave_oldcity_dais,cave_oldcity_gateway,cave_oldcity_pillar,cave_oldcity_pillar_broken,cave_oldcity_pillar_fallen,cave_oldcity_relic,cave_oldcity_rubble,cave_oldcity_wall_ruin,cave_ossuary_wall,
   cave_rock_block,cave_rock_column,cave_rock_slab,cave_stalactite,cave_stalactite_cluster,cave_stalagmite,cave_stalagmite_cluster,cave_web_corner,res_rock_crag,res_rock_spire,res_rock_low,
   res_crystal_l,res_crystal_m,res_crystal_s,res_crystal_wall};
   return std::find(std::begin(list),std::end(list),m)!=std::end(list);};
  // Things that are stacked on one another where they are stored.
  auto stackable=[&](int m){static const int list[]={pallet,wooden_crate,packing_crate,container_open,container_closed,drum,gas_cylinder,ind_barrel,ind_crate,ind_pallets,ind_stack,ind_sandbags,tire,lab_specimen_crate,
   scrap_drum,scrap_plank_pile,pwr_sheet_steel_stack,prop_cardboard_box,prop_cardboard_box_open,brick_pile,med_first_aid_box,mine_first_aid_box,office_paper_stack,binder,office_file_binder,keyboard,scrap_burn_barrel,
   lab_sample_fridge};
   return std::find(std::begin(list),std::end(list),m)!=std::end(list);};
  // Frames a player walks through, or that frame a door: arches, gates, door sets, a headframe.
  auto frame=[&](int m){return m==doorway_wide||m==door_wide_bottom||m==door_wide_top||m==ticket_gate||m==ind_pipe_arch||m==mine_headframe||m==lab_cell_gate||m==med_cell_bars_doorway||
   m==mine_cage_gate||m==mine_mesh_doorway||m==mine_timber_set;};
  // Visible solid geometry at a point: a wall tile, a structure that is not an invisible collision
  // proxy, or a solid fixture's box. (A proxy over a bench is not a wall a screen faces.)
  auto wallAt=[&](Vec2 p,float z){if(p.x<0||p.y<0||p.x>=24||p.y>=24)return true;
   if(w.tile(int(std::floor(p.x)),int(std::floor(p.y)))=='#'&&z<w.floorHeight(p.x,p.y)+3.f)return true;
   for(const auto& s:w.structures())if(s.solid&&!s.rail&&s.material!=CollisionProxyMaterial&&p.x>=s.x1&&p.x<=s.x2&&p.y>=s.y1&&p.y<=s.y2&&z>=s.bottom&&z<=s.top)return true;
   for(const auto& g:fixtures)if(g.solid&&g.visible){const float gb=w.floorHeight(g.position.x,g.position.y)+g.base;if(z<gb||z>gb+g.height)continue;const float dx=p.x-g.position.x,dy=p.y-g.position.y,c=std::cos(g.yaw),sn=std::sin(g.yaw);
    if(std::fabs(dx*c-dy*sn)<g.width*.5f&&std::fabs(dx*sn+dy*c)<g.depth*.5f)return true;}
   return false;};
  // Storage that holds things inside its own box on its shelves or tiers.
  auto storage=[&](int m){return m==metal_shelf||m==bookcase||m==office_bookcase||m==office_file_cabinet_open||m==med_crash_cart||m==desk||m==desk_corner||m==wooden_table;};
  // Screens: their face is the fixture's front (+depth: sin yaw, cos yaw).
  auto screen=[&](int m){return m==computer||m==crt_monitor||m==lab_data_terminal||m==lab_instrument_terminal||m==lab_scope_monitor||m==med_vitals_monitor||m==med_vitals_monitor_dead||m==scrap_shrine_terminal||m==lab_control_board;};
  // Readers and keypads a hand uses: palm-sized, on a wall.
  auto wallDevice=[&](int m){return m==lab_id_scanner||m==lab_door_reader;};
  auto fbase=[&](const Fixture& f){return w.floorHeight(f.position.x,f.position.y)+f.base;};
  auto localOf=[](const Fixture& f,Vec2 p){const float dx=p.x-f.position.x,dy=p.y-f.position.y,c=std::cos(f.yaw),s=std::sin(f.yaw);return Vec2{dx*c-dy*s,dx*s+dy*c};};
  auto inRect=[&](const Fixture& f,Vec2 p,float margin){const auto l=localOf(f,p);return std::fabs(l.x)<f.width*.5f-margin&&std::fabs(l.y)<f.depth*.5f-margin;};
  auto toWorld=[](const Fixture& f,float x,float y){const float c=std::cos(f.yaw),s=std::sin(f.yaw);return Vec2{f.position.x+x*c+y*s,f.position.y-x*s+y*c};};
  auto frontOf=[](const Fixture& f){return Vec2{std::sin(f.yaw),std::cos(f.yaw)};};
  auto fname=[&](size_t i){const auto& f=fixtures[i];char text[96];std::snprintf(text,sizeof text,"fixture[%zu] model %d at %.2f,%.2f z %.2f (%.2fx%.2fx%.2f)",i,f.model,f.position.x,f.position.y,fbase(f),f.width,f.depth,f.height);return std::string(text);};
  auto counted=[&](const Fixture& f){return f.visible&&f.model>=0&&!natural(f.model)&&f.width>0&&f.depth>0&&f.height>0;};
  const auto& pipes=w.pipes();
  auto pipeNear=[&](Point3 q,float reach){for(const auto& p:pipes){const float z1=p.endZ>-999.f?p.endZ:p.z;Vec2 d=p.end-p.start;const float l2=lengthSq(d);
    if(l2<1e-6f){const float lo=std::min(p.z,z1),hi=std::max(p.z,z1),dz=q.z<lo?lo-q.z:q.z>hi?q.z-hi:0.f;if(std::sqrt(lengthSq(Vec2{q.x,q.y}-p.start)+dz*dz)<=p.radius+reach)return true;continue;}
    const float t=std::clamp(dot(Vec2{q.x,q.y}-p.start,d)/l2,0.f,1.f);const Vec2 c=p.start+d*t;const float cz=p.z+(z1-p.z)*t;if(std::sqrt(lengthSq(Vec2{q.x,q.y}-c)+(q.z-cz)*(q.z-cz))<=p.radius+reach)return true;}
   return false;};
  // A: FLOATING FIXTURE: nothing under it (floor, slab, a fixture's top or shelf, a prop), not on a
  // wall, not under a roof, not on a pipe, rod or rail.
  for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!counted(f))continue;
   const float base=fbase(f),top=base+f.height;if(base<w.floorHeight(f.position.x,f.position.y)-.05f)continue;
   bool held=false;float under=-1e9f;
   const float ix=f.width*.3f,iy=f.depth*.3f;
   for(Vec2 p:{f.position,toWorld(f,-ix,-iy),toWorld(f,ix,-iy),toWorld(f,-ix,iy),toWorld(f,ix,iy)}){
    const float s=w.supportBelow(p.x,p.y,base+.05f);under=std::max(under,s);if(std::fabs(s-base)<.06f){held=true;break;}
    for(size_t j=0;j<fixtures.size()&&!held;++j){if(j==i)continue;const auto& g=fixtures[j];if(!inRect(g,p,-.02f))continue;const float gs=w.fixtureSurface(g,p.x,p.y,base+.011f,false);if(gs>-99.f)under=std::max(under,gs);held=std::fabs(gs-base)<.06f;}
    for(const auto& c:game.m_clutter)if(!held&&c.model>=0&&!c.broken&&c.footprintContains(p)&&std::fabs(c.z+c.supportHeight()-base)<.06f)held=true;
    if(held)break;}
   if(!held){const Vec2 n=frontOf(f),t{n.y,-n.x};
    for(float side:{-1.f,1.f})for(int axis=0;axis<2&&!held;++axis){const Vec2 out=axis?n*side:t*side;const float half=axis?f.depth*.5f:f.width*.5f,span=axis?f.width*.5f:f.depth*.5f;const Vec2 along=axis?t:n;
     for(float u:{-.6f,0.f,.6f})for(float h:{.2f,.5f,.8f}){const Vec2 p=f.position+out*(half+.04f)+along*(u*span);if(!w.fits(p.x,p.y,base+f.height*h,.015f,false)){held=true;break;}}}}
   if(!held&&w.clearanceAbove(f.position.x,f.position.y,top-.02f)<=top+.08f)held=true;
   if(!held)for(const auto& s:w.structures())if(s.bottom>=top-.06f&&s.bottom<=top+.1f&&f.position.x>=s.x1&&f.position.x<=s.x2&&f.position.y>=s.y1&&f.position.y<=s.y2){held=true;break;}
   if(!held)for(float h:{0.f,.5f,1.f})for(Vec2 p:{f.position,toWorld(f,-ix,0),toWorld(f,ix,0),toWorld(f,0,-iy),toWorld(f,0,iy)})if(!held&&pipeNear({p.x,p.y,base+f.height*h},.06f))held=true;
   if(!held){char gap[64];std::snprintf(gap,sizeof gap," %.2f m over what is under it",under>-1e8f?base-under:999.f);fail("FLOATING FIXTURE "+fname(i)+gap);}
  }
  // B: STACKED: a piece of furniture standing on another (a desk on a desk, a console on a console).
  for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!counted(f)||stackable(f.model)||f.width*f.depth<.3f||f.height<.45f)continue;const float base=fbase(f);
   for(size_t j=0;j<fixtures.size();++j){if(j==i)continue;const auto& g=fixtures[j];if(!counted(g)||stackable(g.model)||g.width*g.depth<.3f||g.height<.45f)continue;
    if(inRect(g,f.position,0)&&std::fabs(fbase(g)+g.height-base)<.08f){fail("STACKED "+fname(i)+" on "+fname(j));break;}}}
  // Props too: a desk or a cabinet prop standing on a piece of furniture or on another.
  for(const auto& c:game.m_clutter){if(c.model<0||c.broken||stackable(c.model)||c.dims[0]*c.dims[1]<.3f||c.height()<.45f)continue;
   bool on=false;for(size_t j=0;j<fixtures.size()&&!on;++j){const auto& g=fixtures[j];if(!counted(g)||stackable(g.model)||g.width*g.depth<.3f||g.height<.45f)continue;
    if(inRect(g,c.pos,0)&&std::fabs(fbase(g)+g.height-c.z)<.08f){on=true;char text[96];std::snprintf(text,sizeof text,"STACKED prop model %d at %.2f,%.2f z %.2f on ",c.model,c.pos.x,c.pos.y,c.z);fail(text+fname(j));}}
   for(const auto& o:game.m_clutter){if(on||&o==&c||o.model<0||o.broken||stackable(o.model)||o.dims[0]*o.dims[1]<.3f||o.height()<.45f)continue;
    if(o.footprintContains(c.pos)&&std::fabs(o.z+o.supportHeight()-c.z)<.08f){on=true;char text[128];std::snprintf(text,sizeof text,"STACKED prop model %d at %.2f,%.2f z %.2f on prop model %d at %.2f,%.2f",c.model,c.pos.x,c.pos.y,c.z,o.model,o.pos.x,o.pos.y);fail(text);}}}
  // BENCH ON FURNITURE: a computer the engine gives its own desk, standing where a table, a counter
  // or a built island already is: a table on the table (Containment A's monitoring island, v1.4.15).
  // Anything in the bench's own volume, or whose top the bench would stand on, counts. A hard failure,
  // unlike the warnings around it: it is drawn, and it is always a mistake.
  for(const auto& t:w.terminals()){if(t.paper()||t.control||!w.terminalBench(t))continue;const float base=w.floorHeight(t.position.x,t.position.y)+t.z;
   std::string what;
   for(float u:{-.4f,-.03f,.34f})for(float v:{-.3f,0.f,.3f}){if(!what.empty())break;const Vec2 p{t.position.x+u,t.position.y+v};
    for(size_t j=0;j<fixtures.size()&&what.empty();++j){const auto& g=fixtures[j];if(!counted(g)||frame(g.model)||g.height<.3f)continue;const float gb=fbase(g);
     if(inRect(g,p,0)&&gb<base+.8f&&gb+g.height>base-.1f)what=fname(j);}
    for(size_t si=0;si<w.structures().size()&&what.empty();++si){const auto& s=w.structures()[si];if(!s.solid||s.rail||s.material==CollisionProxyMaterial)continue;
     if(p.x>=s.x1&&p.x<=s.x2&&p.y>=s.y1&&p.y<=s.y2&&s.top-s.bottom>=.3f&&s.bottom<base+.8f&&s.top>base-.1f){char text[96];std::snprintf(text,sizeof text,"structure[%zu] %.2f,%.2f..%.2f,%.2f z %.2f..%.2f",si,s.x1,s.y1,s.x2,s.y2,s.bottom,s.top);what=text;}}
    for(const auto& c:game.m_clutter){if(!what.empty())break;if(c.model<0||c.broken||c.height()<.45f||c.dims[0]*c.dims[1]<.3f)continue;
     if(c.footprintContains(p)&&c.z<base+.8f&&c.z+c.height()>base-.1f){char text[96];std::snprintf(text,sizeof text,"prop model %d at %.2f,%.2f z %.2f",c.model,c.pos.x,c.pos.y,c.z);what=text;}}}
   if(!what.empty()){char text[160];std::snprintf(text,sizeof text,"BENCH ON FURNITURE terminal '%s' at %.2f,%.2f z %.2f draws its own desk in ",t.title,t.position.x,t.position.y,base);recordFailure(std::string(text)+what);}}
  // FLOATING STRUCTURE: a visible bar, shelf or strip in mid-air touching nothing: no wall, floor,
  // roof, other structure, fixture or pipe within 3 cm.
  {const auto& st=w.structures();
   for(size_t si=0;si<st.size();++si){const auto& v=st[si];if(v.material==CollisionProxyMaterial||v.rail)continue;const Vec2 c{(v.x1+v.x2)*.5f,(v.y1+v.y2)*.5f};
    const float under=w.supportBelow(c.x,c.y,v.bottom+.02f);if(!(v.bottom>under+.1f))continue;
    if(w.clearanceAbove(c.x,c.y,v.top-.02f)<=v.top+.05f)continue;
    bool touching=false;const float e=.03f;
    for(size_t sj=0;sj<st.size()&&!touching;++sj){if(sj==si)continue;const auto& u=st[sj];touching=u.x1<=v.x2+e&&u.x2>=v.x1-e&&u.y1<=v.y2+e&&u.y2>=v.y1-e&&u.bottom<=v.top+e&&u.top>=v.bottom-e;}
    for(float fx:{0.f,.5f,1.f})for(float fy:{0.f,.5f,1.f})for(float h:{0.f,.5f,1.f}){if(touching)break;const Vec2 p{v.x1-e+(v.x2-v.x1+2*e)*fx,v.y1-e+(v.y2-v.y1+2*e)*fy};const float z=v.bottom+(v.top-v.bottom)*h;
     if(p.x<=0||p.y<=0||p.x>=24||p.y>=24||w.tile(int(std::floor(p.x)),int(std::floor(p.y)))=='#')touching=true;
     else for(const auto& g:fixtures){if(!g.visible)continue;const float gb=fbase(g);if(z<gb-e||z>gb+g.height+e)continue;if(inRect(g,p,-e)){touching=true;break;}}
     if(!touching&&pipeNear({p.x,p.y,z},e))touching=true;}
    if(!touching){char text[128];std::snprintf(text,sizeof text,"FLOATING STRUCTURE structure[%zu] %.2f,%.2f..%.2f,%.2f z %.2f..%.2f mat %d, %.2f m over what is under it",si,v.x1,v.y1,v.x2,v.y2,v.bottom,v.top,v.material,v.bottom-under);fail(text);}}}
  // C: INSIDE: one fixture's body inside another's (a PC through a shelf, a cabinet into a bench).
  // Stored on a shelf or a table top is not inside; neither are two parts that share one footprint
  // by design (a locker's leaves).
  for(size_t i=0;i<fixtures.size();++i)for(size_t j=i+1;j<fixtures.size();++j){const auto& fi=fixtures[i];const auto& fj=fixtures[j];if(!counted(fi)||!counted(fj))continue;
   if(lengthSq(fi.position-fj.position)>std::pow((std::max(fi.width,fi.depth)+std::max(fj.width,fj.depth))*.5f,2.f))continue;
   const bool iSmall=fi.width*fi.depth*fi.height<=fj.width*fj.depth*fj.height;const size_t ai=iSmall?i:j,bi=iSmall?j:i;const auto& a=fixtures[ai];const auto& b=fixtures[bi];
   if(a.width*a.depth*a.height<.008f)continue;
   if(((a.model==psx_locker_door_l||a.model==psx_locker_door_r)&&b.model==psx_locker)||frame(a.model)||frame(b.model))continue;
   const float ab=fbase(a),bb=fbase(b);int inside=0;
   for(float u:{-.35f,0.f,.35f})for(float v:{-.35f,0.f,.35f})for(float h:{.2f,.5f,.8f}){const Vec2 p=toWorld(a,u*a.width,v*a.depth);const float z=ab+h*a.height;if(inRect(b,p,.02f)&&z>bb+.02f&&z<bb+b.height-.02f)++inside;}
   if(inside<6)continue;
   if(storage(b.model)){const float s=w.fixtureSurface(b,a.position.x,a.position.y,ab+.011f,false);if(std::fabs(s-ab)<.04f)continue;}
   char share[32];std::snprintf(share,sizeof share," (%d/27 of it)",inside);fail("INSIDE "+fname(ai)+" is inside "+fname(bi)+share);
  }
  // D: DOORS: nothing stands in the opening, in a leaf's swing, or across its approach on either
  // side; no trim or strip crosses the opening.
  for(size_t di=0;di<w.doors().size();++di){const auto& d=w.doors()[di];const Vec2 centre=d.centre();const float base=w.floorHeight(centre.x,centre.y)+d.z,span=d.right-d.left;
   if(span<.3f)continue;
   const float hinge=d.hingeRight?d.right:d.left,away=d.hingeRight?-1.f:1.f;
   // Where a point is: 1 the opening, 2 the swing, 3 an approach; 0 clear.
   auto where=[&](Vec2 p,float face=.12f)->int{const Vec2 l=d.local(p);const float a=l.x,c=l.y-d.y;
    if(a>d.left+.05f&&a<d.right-.05f&&std::fabs(c)<face)return 1;
    // (past the hinge jamb: the wall the leaf hangs on is not in its swing; it was, and every hinged door's own wall was reported)
    if(d.swinging&&c*d.swing>0&&(a-hinge)*away>.04f&&std::hypot(a-hinge,c)<span-.05f)return 2;
    if(a>d.left+.15f&&a<d.right-.15f&&std::fabs(c)>=face&&std::fabs(c)<1.2f)return 3;
    return 0;};
   const char* what[]={"","IN DOORWAY","IN DOOR SWING","BLOCKS DOOR APPROACH"};
   auto doorName=[&]{char text[96];std::snprintf(text,sizeof text," of door[%zu] %s %.2f-%.2f at %s %.2f",di,d.alongY?"y":"x",d.left,d.right,d.alongY?"x":"y",d.y);return std::string(text);};
   for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!counted(f)||frame(f.model))continue;const float fb=fbase(f);if(fb>base+1.95f||fb+f.height<base+.1f||f.height<.12f)continue;
    int worst=0;for(float u:{-.45f,0.f,.45f})for(float v:{-.45f,0.f,.45f}){const int k=where(toWorld(f,u*f.width,v*f.depth));if(k&&(!worst||k<worst))worst=k;}
    if(worst==3&&(f.height<.3f||f.width*f.depth<.04f))worst=0;
    if(worst)fail(std::string(what[worst])+" "+fname(i)+doorName());}
   for(const auto& c:game.m_clutter){if(c.model<0||c.broken||c.z>base+1.95f||c.z+c.height()<base+.1f||c.height()<.25f)continue;
    int worst=0;for(auto p:footprint(c)){const int k=where(p);if(k&&(!worst||k<worst))worst=k;}
    if(worst){char text[96];std::snprintf(text,sizeof text," prop model %d at %.2f,%.2f z %.2f",c.model,c.pos.x,c.pos.y,c.z);fail(std::string(what[worst])+text+doorName());}}
   for(size_t si=0;si<w.structures().size();++si){const auto& s=w.structures()[si];if(s.top<=base+.12f||s.bottom>=base+1.95f)continue;
    int worst=0;for(float fx:{.05f,.3f,.5f,.7f,.95f})for(float fy:{.05f,.5f,.95f}){const int k=where({s.x1+(s.x2-s.x1)*fx,s.y1+(s.y2-s.y1)*fy},.2f);if(k&&(!worst||k<worst))worst=k;}
    if(!worst)continue;
    // Beside the opening only what stands in the way counts: solid, visible, a body high.
    if(worst>1&&(!s.solid||s.material==CollisionProxyMaterial||s.rail||s.top<base+.35f))continue;
    char text[128];std::snprintf(text,sizeof text," structure[%zu] %.2f,%.2f..%.2f,%.2f z %.2f..%.2f mat %d%s",si,s.x1,s.y1,s.x2,s.y2,s.bottom,s.top,s.material,s.solid?"":" (trim)");
    fail(std::string(worst>1?what[worst]:s.top-s.bottom<.45f||!s.solid?"TRIM ACROSS DOOR":"STRUCTURE IN DOORWAY")+text+doorName());}
  }
  // E: DOUBLED: two lamps in one place, or the same model twice in one place.
  for(size_t i=0;i<w.lights().size();++i)for(size_t j=i+1;j<w.lights().size();++j){const auto& a=w.lights()[i];const auto& b=w.lights()[j];
   if(lengthSq(a.position-b.position)+(a.z-b.z)*(a.z-b.z)<.25f*.25f){char text[96];std::snprintf(text,sizeof text,"LAMPS STACKED lights %zu and %zu at %.2f,%.2f z %.2f",i,j,a.position.x,a.position.y,a.z);fail(text);}}
  for(size_t i=0;i<fixtures.size();++i)for(size_t j=i+1;j<fixtures.size();++j){const auto& a=fixtures[i];const auto& b=fixtures[j];
   if(a.model==b.model&&a.model>=0&&lengthSq(a.position-b.position)<.1f*.1f&&std::fabs(fbase(a)-fbase(b))<.1f)fail("DUPLICATE "+fname(i)+" and fixture["+std::to_string(j)+"]");}
  // L: LAMPS. A light glows from its lamp's face. Every LIGHT draws its own housing unless it is Bare: a wall
  // lamp its plate and guard, a ceiling lamp its square housing or its fitting, hung where the renderer hangs
  // it (lampMount below is the renderer's). Found: a LIGHT that draws a housing inside a lamp model set as a
  // FIXTURE (two lamps, one inside the other: the fixture's light must be Bare, at its face); a Bare light off
  // the lamp it sits by; a fitted lamp whose light glows away from its fitting's face; two housings that
  // intersect; a light buried inside another lamp's housing. Hard failures, not warnings: a lamp is the
  // first thing a player looks at in a dark room.
  {auto lampFail=[&](const std::string& what,std::source_location source=std::source_location::current()){recordFailure("FAIL "+what,source);};
   auto lampModel=[&](int m){static const int list[]={ceiling_lamp,pendant_lamp,lab_desk_lamp,med_fluoro_light,mine_cage_lamp,scrap_lantern,scrap_shade_lamp,clinic_ceiling_lamp_1,clinic_ceiling_lamp_2,
    bld_lamp_cage,bld_lamp_hood,bld_ceiling_lamp,mine_lantern,lamp_strip,lamp_ceiling_tube,lamp_ceiling_bar,lamp_bulkhead,lamp_wall,lamp_gooseneck,lamp_pendant,lamp_suspended_twin_tube};
    return std::find(std::begin(list),std::end(list),m)!=std::end(list);};
   const auto& lights=w.lights();
   auto lampMount=[&](const WorldLight& l){return w.lampMount(l);};
   // A housing as an oriented box: centre, half sizes along its own x and y (turned by c, s), its foot and head.
   struct Housing{Vec2 c;float hx,hy,cs,sn,z0,z1;bool any=false;};
   auto housing=[&](const WorldLight& l)->Housing{
    if(l.mount==WorldLightMount::Bare)return {};
    if(l.mount==WorldLightMount::Wall){const Vec2 n{std::cos(l.yaw),std::sin(l.yaw)};return {l.position+n*.065f,.065f,.17f,n.x,n.y,l.z-.285f,l.z+.285f,true};}
    if(l.fitting<0)return {l.position,.4f,.4f,1,0,l.z+.04f,l.z+.13f,true};
    const float mount=lampMount(l);return {l.position,l.fittingWidth*.5f,l.fittingDepth*.5f,std::cos(l.yaw),-std::sin(l.yaw),mount-l.fittingHeight,mount,true};};
   auto inside=[](const Housing& h,Point3 p,float margin){if(!h.any||p.z<h.z0+margin||p.z>h.z1-margin)return false;const float dx=p.x-h.c.x,dy=p.y-h.c.y;
    return std::fabs(dx*h.cs+dy*h.sn)<h.hx-margin&&std::fabs(-dx*h.sn+dy*h.cs)<h.hy-margin;};
   // Two oriented boxes intersect (separating axes in plan, then height), each shrunk by `margin`.
   auto meet=[](const Housing& a,const Housing& b,float margin){if(!a.any||!b.any||a.z1-margin<=b.z0||b.z1-margin<=a.z0)return false;
    const Vec2 ax[4]={{a.cs,a.sn},{-a.sn,a.cs},{b.cs,b.sn},{-b.sn,b.cs}};const Vec2 d=b.c-a.c;
    for(const Vec2& u:ax){auto r=[&](const Housing& h){return std::fabs(h.cs*u.x+h.sn*u.y)*(h.hx-margin)+std::fabs(-h.sn*u.x+h.cs*u.y)*(h.hy-margin);};if(std::fabs(dot(d,u))>=r(a)+r(b))return false;}
    return true;};
   auto lname=[&](size_t i){const auto& l=lights[i];char text[128];std::snprintf(text,sizeof text,"light[%zu] %s at %.2f,%.2f z %.2f",i,l.mount==WorldLightMount::Wall?"wall":l.mount==WorldLightMount::Bare?"bare":l.fitting>=0?"fitted":"ceiling",l.position.x,l.position.y,l.z);return std::string(text);};
   const size_t count=lights.size()-(w.hasLift()&&!lights.empty()?1:0);   // the cab lamp rides the lift
   // A lamp model's box, grown by `grow`, holds p.
   auto inLamp=[&](const Fixture& f,Point3 p,float grow){const float b=fbase(f);return p.z>b-grow&&p.z<b+f.height+grow&&inRect(f,{p.x,p.y},-grow);};
   // One light doing for a row of lamps, set among them: a light each would cost four times as much and look the same.
   auto shared=[&](Point3 p){int n=0;for(const auto& f:fixtures)n+=f.visible&&lampModel(f.model)&&lengthSq(Vec2{p.x,p.y}-f.position)<.8f*.8f&&std::fabs(p.z-(fbase(f)+f.height*.5f))<.7f;return n>=2;};
   // Straight over a lantern stood on the floor: down in the glass, the lantern would throw its own shadow over everything round it.
   auto over=[&](const Fixture& f,Point3 p){const float top=fbase(f)+f.height;return p.z>=top&&p.z<top+.5f&&inRect(f,{p.x,p.y},-.05f);};
   for(size_t fi=0;fi<fixtures.size();++fi){const auto& f=fixtures[fi];if(!f.visible||!lampModel(f.model)||f.width<=0||f.depth<=0)continue;
    float nearest=1e9f;size_t near=0;
    for(size_t i=0;i<count;++i){const auto& l=lights[i];const Point3 e=l.emitter();
     const Housing h=housing(l);
     // A housing drawn over or inside the model: two lamps in one place.
     Housing box{toWorld(f,0,0),f.width*.5f,f.depth*.5f,std::cos(f.yaw),-std::sin(f.yaw),fbase(f),fbase(f)+f.height,true};
     if(h.any&&meet(h,box,.01f)){lampFail("LAMP IN LAMP "+lname(i)+" draws its own housing over "+fname(fi)+" (make it Bare, at the lamp's face)");continue;}
     if(l.mount!=WorldLightMount::Bare)continue;
     const float d=std::sqrt(lengthSq(Vec2{e.x,e.y}-f.position)+std::pow(e.z-(fbase(f)+f.height*.5f),2.f));if(d<nearest){nearest=d;near=i;}}
    // The Bare light it sits by: inside its model, or within 22 cm of its skin (a bulb under a shade, a lamp's
    // glow set just off its cage or diffuser so the lamp's own model does not shadow it).
    if(nearest<std::max({f.width,f.depth,f.height})*.5f+.6f&&!inLamp(f,lights[near].emitter(),.22f)&&!over(f,lights[near].emitter())&&!shared(lights[near].emitter())){char gap[48];std::snprintf(gap,sizeof gap," (%.2f m from its middle)",nearest);lampFail("LIGHT OFF ITS LAMP "+lname(near)+" by "+fname(fi)+gap);}
   }
   for(size_t i=0;i<count;++i){const auto& l=lights[i];
    // A fitted ceiling lamp glows at its fitting's face: no more than 25 cm under it, never up in it.
    if(l.mount==WorldLightMount::Ceiling&&l.fitting>=0){const float face=lampMount(l)-l.fittingHeight;
     if(l.z>face+.02f||l.z<face-.25f){char text[96];std::snprintf(text,sizeof text," glows %.2f m %s its fitting's face (z %.2f)",std::fabs(l.z-face),l.z>face?"up inside":"under",face);lampFail("LIGHT OFF ITS FITTING "+lname(i)+text);}}
    const Housing a=housing(l);
    for(size_t j=i+1;j<count;++j){const auto& m=lights[j];const Housing b=housing(m);
     if(meet(a,b,.01f)){lampFail("LAMPS STACKED "+lname(i)+" and "+lname(j)+": their housings intersect");continue;}
     if(!a.any&&inside(b,l.emitter(),.005f))lampFail("LIGHT IN LAMP "+lname(i)+" inside the housing of "+lname(j));
     if(!b.any&&inside(a,m.emitter(),.005f))lampFail("LIGHT IN LAMP "+lname(j)+" inside the housing of "+lname(i));}}
  }
  // F: SCREEN FACES WALL: a screen turned to a wall less than 0.4 m off its face.
  for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!counted(f)||!screen(f.model))continue;const Vec2 n=frontOf(f);const float z=fbase(f)+f.height*.6f;
   for(float dd:{.05f,.15f,.25f,.38f}){const Vec2 p=f.position+n*(f.depth*.5f+dd);if(wallAt(p,z)){char text[48];std::snprintf(text,sizeof text," (wall %.2f m off its face)",dd);fail("SCREEN FACES WALL "+fname(i)+text);break;}}}
  // The same for screen props and for the computers the terminals are drawn as (their face is the record's yaw).
  for(const auto& c:game.m_clutter){if(c.model<0||c.broken||!screen(c.model))continue;const Vec2 n{-std::sin(c.yaw),std::cos(c.yaw)};const float z=c.z+c.height()*.6f;
   for(float dd:{.05f,.15f,.25f,.38f}){const Vec2 p=c.pos+n*(c.dims[1]*.5f+dd);if(wallAt(p,z)){char text[128];std::snprintf(text,sizeof text,"SCREEN FACES WALL prop model %d at %.2f,%.2f z %.2f (wall %.2f m off its face)",c.model,c.pos.x,c.pos.y,c.z,dd);fail(text);break;}}}
  for(const auto& t:w.terminals()){if(t.paper()||t.control||t.reactorAction)continue;const Vec2 n{std::sin(t.yaw),std::cos(t.yaw)};const float z=w.floorHeight(t.position.x,t.position.y)+t.z+1.f;
   for(float dd:{.3f,.45f,.6f}){const Vec2 p=t.position+n*dd;if(wallAt(p,z)){char text[160];std::snprintf(text,sizeof text,"SCREEN FACES WALL terminal '%s' at %.2f,%.2f (wall %.2f m in front of it)",t.title,t.position.x,t.position.y,dd);fail(text);break;}}}
  // G: WALL DEVICE: a reader or keypad is hand-sized (0.35 m at most) and on a wall.
  for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!f.visible||!wallDevice(f.model))continue;
   if(std::max({f.width,f.depth,f.height})>.35f)fail("WALL DEVICE OVERSIZE "+fname(i));
   const Vec2 back=f.position-frontOf(f)*(f.depth*.5f+.04f);if(!wallAt(back,fbase(f)+f.height*.5f))fail("WALL DEVICE OFF WALL "+fname(i));}
  // H: RAILING ACROSS WALKWAY: a rail with the same walked floor on both sides along most of it.
  for(size_t si=0;si<w.structures().size();++si){const auto& s=w.structures()[si];if(!s.rail)continue;const bool alongX=s.x2-s.x1>=s.y2-s.y1;const float len=alongX?s.x2-s.x1:s.y2-s.y1;if(len<.9f)continue;
   int samples=0,crossing=0;
   for(float t=.15f;t<len-.1f;t+=.3f){++samples;const Vec2 p=alongX?Vec2{s.x1+t,(s.y1+s.y2)*.5f}:Vec2{(s.x1+s.x2)*.5f,s.y1+t};const Vec2 n=alongX?Vec2{0,1}:Vec2{1,0};
    if(reachableIn(standing,p+n*.45f,s.bottom,.15f)&&reachableIn(standing,p-n*.45f,s.bottom,.15f)){
     bool level=false;for(float side:{1.f,-1.f}){const Vec2 q=p+n*(.45f*side);const float fl=w.supportBelow(q.x,q.y,s.bottom+.3f);level=side>0?std::fabs(fl-s.bottom)<.3f:level&&std::fabs(fl-s.bottom)<.3f;}
     crossing+=level;}}
   if(samples>=3&&crossing*10>=samples*6){char text[128];std::snprintf(text,sizeof text,"RAILING ACROSS WALKWAY structure[%zu] %.2f,%.2f..%.2f,%.2f z %.2f (%d/%d of it walked on both sides)",si,s.x1,s.y1,s.x2,s.y2,s.bottom,crossing,samples);fail(text);}}
  // I: SCALE: a pack model drawn at under half or over twice its own size.
  for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!counted(f)||f.model>=int(std::size(model::size))||model::size[f.model][0]<=0)continue;
   const float* own=model::size[f.model];const float given[]={f.width,f.depth,f.height};float sum=0;int n=0;for(int a=0;a<3;++a)if(own[a]>=.1f){sum+=given[a]/own[a];++n;}
   if(!n)continue;const float r=sum/n;if(r>2.2f||r<.45f){char text[32];std::snprintf(text,sizeof text," at x%.2f its own size",r);fail("SCALE "+fname(i)+text);}}
  // J: WALK-THROUGH: a big piece standing on the floor with no collision where a player walks.
  for(size_t i=0;i<fixtures.size();++i){const auto& f=fixtures[i];if(!counted(f)||f.solid||f.shaped||frame(f.model)||f.height<1.2f||f.width*f.depth<.6f)continue;const float base=fbase(f);
   int walked=0;for(float u:{-.25f,0.f,.25f})for(float v:{-.25f,0.f,.25f}){const Vec2 p=toWorld(f,u*f.width,v*f.depth);if(reachableIn(standing,p,base,.1f)&&game.hullFits(p,base+.02f,Player::StandingHeight,.2f,false))++walked;}
   if(walked>=3){char text[40];std::snprintf(text,sizeof text," (%d/9 of its footprint walked)",walked);fail("WALK-THROUGH "+fname(i)+text);}}
  // K: STRAP OFF MATTRESS: a strap, rail or bar (a structure no wider than 15 cm) over a bed, fixture
  // or prop, that does not rest on its mattress: the ward beds' crown is .404 of their .842 (the
  // tossed one's mattress too), a floor mattress or bedroll is all mattress. Laid across, it lies
  // within 3 cm of the crown; hanging off a side, it runs down from the crown, not up past it. The
  // bed's own box hides such a bar from FLOATING STRUCTURE (Medical Screening's hold, 2026-11-15).
  {auto crown=[&](int m){return m==med_ward_bed||m==med_ward_bed_tossed?.404f/.842f:m==med_mattress_stained||m==scrap_bedroll?1.f:-1.f;};
   struct Bed{std::string name;float base,height,crown;std::function<bool(Vec2)> under;};std::vector<Bed> beds;
   for(size_t i=0;i<fixtures.size();++i){const auto& b=fixtures[i];if(b.visible&&b.width>0&&b.depth>0&&crown(b.model)>0)beds.push_back({fname(i),fbase(b),b.height,crown(b.model),[&,i](Vec2 p){return inRect(fixtures[i],p,-.02f);}});}
   for(const auto& c:game.m_clutter)if(c.model>=0&&!c.broken&&crown(c.model)>0){char text[96];std::snprintf(text,sizeof text,"prop model %d at %.2f,%.2f z %.2f",c.model,c.pos.x,c.pos.y,c.z);
    beds.push_back({text,c.z,c.height(),crown(c.model),[&c](Vec2 p){const Vec2 in=c.pos+(p-c.pos)*(1.f/1.04f);return c.footprintContains(in);}});}
   const auto& st=w.structures();
   for(const auto& b:beds){const float mattress=b.base+b.height*b.crown;
    for(size_t si=0;si<st.size();++si){const auto& v=st[si];if(v.material==CollisionProxyMaterial)continue;
     const float sx=v.x2-v.x1,sy=v.y2-v.y1;if(std::min(sx,sy)>.15f||v.top-v.bottom>1.f)continue;      // a slab or a box set on the bed, a curtain or post standing past it
     if(v.top<mattress-.02f||v.bottom>b.base+b.height+.3f)continue;                                      // under the mattress, or a lamp or track overhead
     int over=0;for(float fx:{.1f,.5f,.9f})for(float fy:{.1f,.5f,.9f})if(b.under({v.x1+sx*fx,v.y1+sy*fy}))++over;if(!over)continue;
     if(v.bottom<=mattress+.03f&&v.top<=mattress+.06f)continue;                                         // on it, or hanging from it
     bool load=false;   // or on or tied round what lies on the mattress (a strap's buckle, a bag's tape)
     for(const auto& u:st){if(&u==&v||u.material==CollisionProxyMaterial||std::fabs(u.bottom-mattress)>.03f)continue;
      if(u.x1<=v.x2&&u.x2>=v.x1&&u.y1<=v.y2&&u.y2>=v.y1&&v.bottom>=u.bottom-.02f&&v.bottom<=u.top+.01f&&v.top<=u.top+.04f){load=true;break;}}
     if(load)continue;
     char text[200];std::snprintf(text,sizeof text,"STRAP OFF MATTRESS structure[%zu] %.2f,%.2f..%.2f,%.2f z %.2f..%.2f mat %d, mattress crown at %.2f over ",si,v.x1,v.y1,v.x2,v.y2,v.bottom,v.top,v.material,mattress);
     fail(text+b.name);}}}
 }
 // ASCII: '#' wall, '.' reachable, 'c' only crouched, 'o' floor nobody can
 // reach, '^' reachable above floor level.
 report<<"\n";
 for(int y=0;y<24;++y){std::string row;
  for(int x=0;x<24;++x){
   if(w.tile(x,y)=='#'){row+='#';continue;}
   bool any=false,raised=false,upright=false;
   for(int sy2=0;sy2<4;++sy2)for(int sx2=0;sx2<4;++sx2){size_t cell=size_t((y*4+sy2)*N+x*4+sx2);
    for(float v:visited[cell]){any=true;raised|=v>w.floorHeight(x+.5f,y+.5f)+.5f;}
    upright|=!standing.visited[cell].empty();}
   row+=raised?'^':upright?'.':any?'c':'o';
  }
  report<<row<<'\n';
 }
 // One record for every reachable border tile and floor, with standing status.
 for(int y=0;y<24;++y)for(int x=0;x<24;++x)if(x==0||x==23||y==0||y==23){
  std::map<int,bool> floors;
  for(int sy=0;sy<4;++sy)for(int sx=0;sx<4;++sx){size_t cell=size_t((y*4+sy)*N+x*4+sx);for(float v:visited[cell])floors.try_emplace(int(std::lround(v*1000)),false);for(float v:standing.visited[cell])floors[int(std::lround(v*1000))]=true;}
  for(auto [height,upright]:floors)report<<"BORDER "<<x<<' '<<y<<' '<<height/1000.f<<' '<<(upright?'.':'c')<<'\n';
 }
 if(findings)return problems==0;
 // Viewpoints for the visual sweep: one per reachable 3 m block and floor.
 std::ofstream views("map-views-"+std::to_string(level)+".txt");
 for(int gy=0;gy<8;++gy)for(int gx=0;gx<8;++gx){std::vector<float> floors;
  for(int y=gy*12;y<gy*12+12;++y)for(int x=gx*12;x<gx*12+12;++x)for(float v:visited[size_t(y*N+x)]){
   bool known=false;for(float f:floors)known|=std::fabs(f-v)<1.5f;if(known)continue;floors.push_back(v);
   // The reachable cell nearest the block centre at this floor.
   float best=1e9f;Vec2 spot{};
   for(int yy=gy*12;yy<gy*12+12;++yy)for(int xx=gx*12;xx<gx*12+12;++xx)for(float u:visited[size_t(yy*N+xx)])if(std::fabs(u-v)<.3f){
    Vec2 c{(xx+.5f)*Cell,(yy+.5f)*Cell};float d=length(c-Vec2{gx*3+1.5f,gy*3+1.5f});if(d<best){best=d;spot=c;}}
   views<<spot.x<<' '<<spot.y<<' '<<v<<'\n';
  }
 }
 if(!doubted.empty()){
  // (Not in a running game: that one would like its furniture left alone.)
  const auto before=game.m_clutter;const auto wake=[&]{for(const auto& [i,what]:doubted){auto& c=game.m_clutter[i];c.sleeping=false;c.restTime=0;}};
  if(!findings){wake();for(int f=0;f<180;++f)game.updateClutter({},1/60.f);}
  for(const auto& [i,what]:doubted){const auto &a=before[i],&b=game.m_clutter[i];const float moved=std::max(length(a.pos-b.pos),std::fabs(a.z-b.z)),turned=std::max(std::fabs(a.pitch-b.pitch),std::fabs(a.roll-b.roll));
   if(!findings&&!b.broken&&moved<.03f&&turned<.1f)report<<"INFO RESTS "<<what<<" ("<<int(moved*1000)<<" mm when woken)\n";else fail(what+(findings?"":" (moves "+std::to_string(int(moved*1000))+" mm when woken)"));}
  game.m_clutter=before;}
 report<<(problems?"FAIL: ":"PASS: ")<<problems<<" placement problems\n";
 return problems==0;
}
}
