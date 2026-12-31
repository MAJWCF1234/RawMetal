#include "../core/FrameProfile.h"
#include "World.h"
#include "ModelIds.h"
#include "WalkShapes.h"
#include "PrimitiveKinds.h"
#include "CollisionQueryBatch.h"
#include "TerrainSurfaceCache.h"
#include "../core/Ray.h"
#include "CampaignMaps.h"
#include "CampaignExport.h"
#include "SkyboxCatalog.h"
#include <utility>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <limits>
#include <sstream>
#include <fstream>
#include <cstdlib>
#include <set>
#include <atomic>
#include <bit>
#include <cstdio>

namespace retro {
std::uint64_t MapSerial::next(){static std::atomic<std::uint64_t> last{0};return ++last;}
namespace {
std::atomic<uint64_t> nextTerrainRevision{1};
constexpr MapRows ashfallRegion(int region){
 MapRows rows={
  "........................","........................","........................","........................",
  "........................","........................","........................","........................",
  "........................","........................","........................","........................",
  "........................","........................","........................","........................",
  "........................","........................","........................","........................",
  "........................","........................","........................","........................"};
 switch(region){
  case 0: rows[10]="..................CC....";rows[18]=".....##.................";break;
  case 1: rows[5]="...B....................";rows[17]="....................##..";break;
  case 2: rows[11]="................CC......";rows[20]="..##....................";break;
  case 3: rows[6]="....##..................";rows[18]="..................B.....";break;
  case 4: rows[4]="...................##...";rows[19]="....CC..................";break;
  case 5: rows[8]="..B.....................";rows[21]="..................##....";break;
  case 6: rows[6]="................CC......";rows[17]="...##...................";break;
  case 7: rows[9]="....................B...";rows[20]=".....##.................";break;
  case 8: rows[7]="...CC...................";rows[18]="...................##...";break;
  case 9: rows[5]="..................##....";rows[19]="....B...................";break;
  case 10: rows[8]=".....##.................";rows[21]=".................CC.....";break;
  case 11: rows[6]="....................##..";rows[18]="....CC..................";break;
 }
 return rows;
}
static_assert([]{for(int i=0;i<AshfallChunkCount;++i)for(auto row:ashfallRegion(i))if(row.size()!=24)return false;return true;}(),"Ashfall rows must be exactly 24 cells");

constexpr std::array<std::string_view,72> AshfallVoxelTop{{
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111222221111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111122222223222222111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111222333333333332111111111111111111111111111111111111122222111111111",
 "111111111111112222222221111112223333333333333111111111111222222222111111111111222222322222211111",
 "111111111112222223332222222212233432222222223111111222222223333322222222111112223332222222221111",
 "111111111112333333333333332222233432222222223111112222333333333333333222211122333332111111112111",
 "111111111112334444444443333222334432222222223111112233334444444444433332221122334432111111112111",
 "111111111112344455555444443322334432222222223111112333444445555544444333221122344532111111112111",
 "111111111112355555555555443322334432222222223111112334445555555555544433221223344532111111112211",
 "111111111112355666666655443332233432222222223111113333333333336665554433322223344532111111112211",
 "111111222222355667776655544332233432222222223111113222222222237666554443322223344532111111112211",
 "111111233333356677777665544333223333333333333211111211111111237766555443322122344532111111112111",
 "111111223344555667776655544332222333333333332211111211111111237666554443322122334432222222222111",
 "111111223334455666666655443332222222223222222211111211111111236665554433322122333333333333322111",
 "111111122334455555555555443322111111222221111111111211111111235555544433221112223333333332221111",
 "111111122334444455555444443322111111111111111111111211111111235544444333221111222222322222211111",
 "111111122233334444444443333222111111111111111111111211111111234444433332221111111122222111111111",
 "111111112223333333333333332221111111111111111111112211111111233333333222211111111111111111111111",
 "111111111222222223332222222211111111111111111111111211111111233322222222111111111111111111111111",
 "111111111111112222222221111111111111111111111111111111111222222222111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111222222211111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111122222222222222222111111111111111111111111111111111111111111122222111111111",
 "111111111222111111112222223333333332222221111111111111111111111111111111111111222222222222211111",
 "111111222222222111112233333333433333333221111111111112222222222211111111111122222233333222222111",
 "112222222222222222222233344444444444333222111111222222222222222222222111111122233333333333222111",
 "112222233333332222222333444455555444433322111122222111111111233332222221111222333334443333322211",
 "112233333333333332222333445555555554433322211122222111111111233333333221111223334444444443332211",
 "122233334444433332222334445566666554443322211222222111111111234444433222111223344445554444332211",
 "111111111111111132223334455566666555443332211222111111111111111144433322111223344555555544332211",
 "111111111111111111111111111111116554443322212222111111111111111111111111111111114555655544333221",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111222222221111",
 "122211111111123311111111111111111111111111111111111333333333336511111111111111111111222222221111",
 "122211111111123332222222223333331111111111111111111455666666666554443322211223341111222222221111",
 "122211111111123332221122222222222222111111112211111455555666555554433322211223344443222222222211",
 "112211111111123332211111111222222211111111111211111445555555555544433322111223334443222222222211",
 "112211111111122222211111111111111111111111111211111444444444444444433222111222333333222222222211",
 "112211111111122222211111111111111111111111111111111333344444443333333221111122233333222222222111",
 "111111222222222111111111111111111111111111111111111233333333333332222221111122222233222222222111",
 "111111111222111111111111111111111111111111111111111222222333222222222111111111222222222222211111",
 "111111111111111111111111111111111111111111111111111112222222222211111111111111111122222111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111112222222111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111222222222222222221111111111111111111",
 "111111111111111222222211111111111111111111111111111111111222222222333332222222221111111112111111",
 "111111111112222222222222221111111111111111111111111111112222233333333333333322222111112222222111",
 "111111112222222333333322222221111111111222222111111111112223333333444443333333222112222222222222",
 "111111112222233333333333332221111112222222333111112211122233334444444444444333322212222222222222",
 "111111111111233444444433333221111122233333333111112221122233344444455544444433322212111111112322",
 "111111111111234444444444433222111222222222222222223322122233344455555555544433322222111111112332",
 "111111111111234555555544433322111222111111112222223322222333444555556555554443332222111111112332",
 "111111111111235555555554433322211222111111112222223322222333444555666665554443332222111111112332",
 "111111111111235566666554443322212232111111112222223332223333333556666666555444333222111111112332",
 "111111111111235566666555443332212232111111112222223222222222223555666665554443332222111111112333",
 "111111111111235566666554443322212332111111112222223211111111123555556555554443332222111111112332",
 "111111222222235555555554433322212232111111112322222211111111123455555555544433322222222222222332",
 "111111122333334555555544433322112232111111112322222211111111123444455544444433322222333333333332",
 "111111122233444444444444433222111222222222222322222211111111123444444444444333322222333344433332",
 "111111112233333444444433333221111223333333333322222211111111123333444443333333222112233333333322",
 "111111112223333333333333332221111223333444444422222211111111123333333333333322222112222333332222",
 "111111112222222333333322222221111122233333333322222211111111122222333332222222221112222222222222",
 "111111111112222222222222221111111112222222333222222211111111122222222222222221111111112222222111",
 "111111111111111222222211111111111111111222222222111111111111111112222222111111111111111112111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111",
 "111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111"
}};
static_assert([]{for(auto row:AshfallVoxelTop)if(row.size()!=96)return false;return true;}(),"Ashfall voxel rows must be 96 cells wide");
int ashfallVoxelTop(int worldX,int worldY){
 if(worldX>=96){
  // The old eastern seam remains at height one. A walkable stone shelf rises
  // inland, then falls through sea level into an actual submerged seabed.
  int x=worldX-96;
  int shelf=std::clamp((x-2)/4,0,2);
  int y=std::clamp(worldY,0,71);
  int bend=int(std::round(1.5*std::sin(y*.19)+.7*std::sin(y*.47)));
  int erosion=std::max(0,x-9+bend);
  return std::clamp(1+shelf-(erosion*3)/4,-9,4);
 }
 if(worldX<0||worldY<0||worldX>=96||worldY>=72)return 1;
 char value=AshfallVoxelTop[size_t(worldY)][size_t(worldX)];
 return value>='0'&&value<='9'?value-'0':1;
}
bool authoredAshfallVoxel(int worldX,int worldY,int worldZ){
 return worldZ<=ashfallVoxelTop(worldX,worldY);
}
std::uint8_t authoredAshfallMaterial(int worldX,int worldY,int worldZ){
 int top=ashfallVoxelTop(worldX,worldY);
 if(worldX>=96)return top<=1?TerrainSoil:TerrainRock;
 return worldZ<top-1||top>=5?TerrainRock:TerrainSoil;
}
// Exclusion Zone outdoor packs sample world XY (origin+local) so stitched custom
// chunks share one continuous Surface Nets field. Keep gradients soft — steep
// authored cliffs explode triangle count and tear at chunk seams.
// The authored terrain shape is sampled by TerrainField.h (shared with the Campaign Builder).
static_assert(World::TerrainMinZ+1==TerrainFieldLowestTop&&World::TerrainMaxZ-2==TerrainFieldHighestTop,"TerrainField.h tops must match the voxel range");
int exclusionVoxelTop(int worldX,int worldY){
 // Forward facility pad on map 0 stays level so walls and NPCs sit cleanly.
 if(worldX>=5&&worldX<=17&&worldY>=10&&worldY<=19)return 2;
 float hx=worldX*.19f,hy=worldY*.15f;
 float wave=std::sin(hx)*.55f+std::cos(hy)*.45f+std::sin((hx+hy)*.33f)*.35f;
 return std::clamp(2+int(std::lround(wave)),1,3);
}
bool authoredExclusionVoxel(int worldX,int worldY,int worldZ){
 return worldZ<=exclusionVoxelTop(worldX,worldY);
}
std::uint8_t authoredExclusionMaterial(int worldX,int worldY,int worldZ){
 int top=exclusionVoxelTop(worldX,worldY);
 return worldZ<top-1||top>=3?TerrainRock:TerrainSoil;
}

bool insideFixture(const Fixture&fixture,float x,float y,float margin=0){
 float dx=x-fixture.position.x,dy=y-fixture.position.y,c=std::cos(fixture.yaw),s=std::sin(fixture.yaw);
 return std::fabs(dx*c-dy*s)<fixture.width*fixture.core*.5f+margin&&std::fabs(dx*s+dy*c)<fixture.depth*fixture.core*.5f+margin;
}
constexpr float ShelfTiers[]={.17f,.54f,.92f};
// Shelf tops and thickness as parts of the height, read off the meshes.
struct OpenRack {int model;float tiers[4],thick;};
constexpr OpenRack openRacks[]={{model::mine_shelving,{.1151f,.4103f,.7055f,1.f},.025f},{model::store_shelf_metal,{.1667f,.4444f,.7222f,1.f},.011f}};
const OpenRack* openRack(int model){for(const auto& r:openRacks)if(r.model==model)return &r;return nullptr;}
bool benchTerminal(const World& world,const Terminal& terminal){
 if(terminal.paper())return terminal.paperOnBench();
 // An authored height means the CRT sits on existing furniture or a built island —
 // do not invent a second freestanding desk (Containment A's monitoring table).
 if(terminal.z>.2f)return false;
 (void)world;return terminal.desk&&!terminal.control&&terminal.reactorAction==0;
} // Reactor consoles keep their own housing.
bool insideTerminal(const World& world,const Terminal& terminal,float x,float y){
 if(terminal.paper()&&!terminal.paperOnBench())return false; // the wall or the desk does the colliding
 if(benchTerminal(world,terminal))return x>terminal.position.x-.48f&&x<terminal.position.x+.42f&&std::fabs(y-terminal.position.y)<.36f;
 return std::fabs(x-terminal.position.x)<.27f&&std::fabs(y-terminal.position.y)<.18f;
}
float terminalHeight(const World& world,const Terminal& terminal,float x,float y){
 if(!benchTerminal(world,terminal))return .95f;
 if(terminal.paper())return .815f; // the bench top: no monitor, no keyboard
 float yaw=terminal.yaw,c=std::cos(yaw),s=std::sin(yaw);
 float dx=x-terminal.position.x,dy=y-terminal.position.y;
 // The monitor has its own narrow footprint. Treating its full height as a
 // desk-sized box made objects stand on invisible space beside the screen.
 if(std::fabs(dx*c-dy*s)<.1932545f&&std::fabs(dx*s+dy*c)<.266175f)return 1.32005f;
 float frontX=std::sin(yaw)*.22f,frontY=std::cos(yaw)*.22f;
 if(std::fabs((dx-frontX)*c-(dy-frontY)*s)<.14f&&std::fabs((dx-frontX)*s+(dy-frontY)*c)<.105f)return .85f;
 return .815f;
}
}

bool World::terminalBench(const Terminal& terminal)const{return benchTerminal(*this,terminal);}
namespace {const SkyboxDef* litSky(const World& w){const auto* sky=w.outdoors()?findSkybox(w.skyboxId()):nullptr;return sky&&sky->sunIntensity>=0?sky:nullptr;}}
namespace {const SkyboxDef* skyRow(const World& w){return w.authored()?findSkybox(w.skyboxId()):nullptr;}}
bool World::driftingClouds()const{if(definition().clouds>=0)return definition().clouds>0;const auto* sky=skyRow(*this);return sky&&sky->clouds;}
bool World::wildlife()const{if(definition().wildlife>=0)return definition().wildlife>0;const auto* sky=skyRow(*this);return sky&&sky->wildlife;}
float World::musicLevel()const{if(definition().musicLevel>=0)return definition().musicLevel;const auto* sky=skyRow(*this);return sky?sky->music:1.f;}
float World::displayGrade()const{if(definition().grade>=0)return definition().grade;return outdoors()?0.f:1.f;}
float World::skyViewDistance()const{const auto* sky=skyRow(*this);return sky?std::max(0.f,sky->viewDistance):0.f;}
float World::skyWetness()const{const auto* sky=skyRow(*this);return sky?sky->wetness:-1.f;}
SunLight World::sun()const{
 if(!outdoors())return {};SunLight s;const auto& own=definition();
 auto aim=[&](float turn,float height){const float az=turn*kPi/180.f,el=height*kPi/180.f;s.direction={std::cos(el)*std::cos(az),std::cos(el)*std::sin(az),std::sin(el)};};
 if(const auto* sky=litSky(*this)){aim(sky->sunAzimuth,sky->sunElevation);s.intensity=sky->sunIntensity;s.r=sky->sunR;s.g=sky->sunG;s.b=sky->sunB;}
 else{const Point3 d{.50f,.30f,.55f};const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);s.direction={d.x/l,d.y/l,d.z/l};s.intensity=2.1f;s.r=1.f;s.g=.92f;s.b=.80f;}
 // The map's own sun over the sky's: whichever of turn, height, strength and colour it names.
 if(own.sunTurn>-900||own.sunHeight>=0)aim(own.sunTurn>-900?own.sunTurn:std::atan2(s.direction.y,s.direction.x)*180.f/kPi,own.sunHeight>=0?own.sunHeight:std::asin(std::clamp(s.direction.z,-1.f,1.f))*180.f/kPi);
 if(own.sunStrength>=0)s.intensity=own.sunStrength;
 if(own.sunColour[0]>=0){s.r=own.sunColour[0];s.g=own.sunColour[1];s.b=own.sunColour[2];}
 return s;
}
float World::outdoorAmbient()const{
 if(const auto* sky=litSky(*this);sky&&sky->ambient>=0)return sky->ambient*std::clamp(definition().ambient/.3f,.25f,3.f);
 return sun().intensity>0?.26f:.48f;
}
Point3 World::skyAmbientTone()const{if(const auto* sky=litSky(*this))return {sky->ambientR,sky->ambientG,sky->ambientB};return {1,1,1};}
float World::skyExposure()const{if(const auto* sky=litSky(*this))return sky->exposure;return 1.f;}
void World::buildPopulation(){
 using C=CreatureKind;using P=PickupKind;
 if(!campaign()){
  if(coast()){
   // Keep encounters on the dry headland; the eastern half of each chunk is
   // submerged and ordinary grounded actors cannot navigate its seabed.
   m_creatureSpawns.push_back({C::Wasp,{5.5f,17.5f},-999});
   if(m_level==13)m_pickupSpawns.push_back({{4.5f,7.5f},P::Ammo});
   return;
  }
  const Vec2 encounter[]={{18.5f,18.5f},{5.5f,18.5f},{18.5f,5.5f},{5.5f,5.5f}};
  auto p=encounter[m_level%4];
  if(m_level%5!=3)m_creatureSpawns.push_back({m_level%4==2?C::Wasp:m_level%6==5?C::Brute:C::Huntsman,p,-999});
  if(m_level==6||m_level==10)m_creatureSpawns.push_back({C::Wasp,{19.5f,18.5f},-999});
  if(m_level%3==0)m_pickupSpawns.push_back({{4.5f,19.5f},P::Ammo});
  if(m_level==5||m_level==11)m_pickupSpawns.push_back({{20.5f,4.5f},P::Health});
  int junk=2+(m_level%2);
  for(int i=0;i<junk;++i)m_clutterSpawns.push_back({(i+m_level)%6,{3.5f+i*1.4f,20.5f-float((i+m_level)%2)*1.2f},-999,(i+m_level)*.7f});
  return;
 }
}

World::World(int level,std::shared_ptr<const AuthoredMapData> map):m_level(level),m_worldId(WorldId::Custom){loadAuthoredMap(std::move(map));}
void World::settleExclusionFacilityOnTerrain(){
 if(!m_exclusionTerrain||!m_mapData)return;
 // Inside a footing, things stand on its floor (Footing.h); elsewhere on the land.
 auto ground=[&](float x,float y){if(const auto* a=footingAreaAt(x,y))return a->surface;return terrainSurfaceBelow(x,y,float(TerrainMaxZ+1));};
 // Structures use absolute heights, while props/fixtures/terminals already add
 // their local floor in rendering AND collision. Lifting those offsets again
 // placed the controls in mid-air. Ground screens on their own footprint;
 // a sloping approach must not bury most of its intended concealment height.
 // The newest shapes go up as one thing, by the lowest ground under the lot of them. (The old ones let every box find its own
 // feet, which is why a ramp up a hillside collides like a dropped pack of cards. There are maps built round that.)
 std::vector<char> lifted(m_structures.size(),0);
 for(const auto& p:m_mapData->primitives){if(!p.count||p.first+p.count>m_structures.size()||m_structures[p.first].shape<ShapeOverhang)continue;
  float x1=1e9f,y1=1e9f,x2=-1e9f,y2=-1e9f;for(size_t i=p.first;i<p.first+p.count;++i){const auto& s=m_structures[i];x1=std::min(x1,s.x1);y1=std::min(y1,s.y1);x2=std::max(x2,s.x2);y2=std::max(y2,s.y2);lifted[i]=1;}
  if(m_structures[p.first].fixedHeight)continue;
  float low=1000;const int nx=std::max(1,int(std::ceil((x2-x1)*2))),ny=std::max(1,int(std::ceil((y2-y1)*2)));for(int y=0;y<=ny;++y)for(int x=0;x<=nx;++x)low=std::min(low,ground(x1+(x2-x1)*float(x)/nx,y1+(y2-y1)*float(y)/ny));
  for(size_t i=p.first;i<p.first+p.count;++i){m_structures[i].bottom+=low;m_structures[i].top+=low;}}
 for(auto&s:m_structures){if(s.fixedHeight||lifted[size_t(&s-m_structures.data())])continue;
  // A draped flooring lies on the ground itself: nothing to collide with, drawn over the land.
  if(s.drape){s.solid=false;continue;}
  float low=1000,high=-1000;
  int nx=std::max(1,int(std::ceil((s.x2-s.x1)*2))),ny=std::max(1,int(std::ceil((s.y2-s.y1)*2)));
  for(int y=0;y<=ny;++y)for(int x=0;x<=nx;++x){float z=ground(s.x1+(s.x2-s.x1)*float(x)/nx,s.y1+(s.y2-s.y1)*float(y)/ny);low=std::min(low,z);high=std::max(high,z);}
  s.bottom+=low;s.top+=high;
 }
 // `cave=1` (map format 2) on a FIXTURE, CLUTTER, CREATURE, PICKUP, LIGHT, EMITTER, SIGN, HUNG_SUIT or TERMINAL: measured from the floor of
 // the carved underground under it (caveFloor), not the land's top: a lantern in a cave, not on the hill.
 auto caveRecord=[&](const char* tag,size_t ordinal){const auto it=m_mapData->recordFields.find(recordFieldKey(tag,"",int(ordinal)));
  if(it==m_mapData->recordFields.end())return false;const auto* field=findNamedField(it->second,"cave");return field&&field->value=="1";};
 auto groundOf=[&](const char* tag,size_t ordinal,float x,float y){return caveRecord(tag,ordinal)?caveFloor(x,y):ground(x,y);};
 for(size_t i=0;i<m_fixtures.size()&&i<m_mapData->fixtures.size();++i)if(caveRecord("FIXTURE",i)){auto& f=m_fixtures[i];f.base+=caveFloor(f.position.x,f.position.y)-floorHeight(f.position.x,f.position.y);}
 for(size_t i=0;i<m_clutterSpawns.size();++i){auto& c=m_clutterSpawns[i];if(c.z>-100)c.z+=groundOf("CLUTTER",i,c.position.x,c.position.y);}
 // Hazards and emitters are authored relative to the ground at their centre.
 for(auto&h:m_hazards){float z=ground((h.x1+h.x2)*.5f,(h.y1+h.y2)*.5f);h.bottom+=z;h.top+=z;}
 for(size_t i=0;i<m_particleEmitters.size();++i){auto& e=m_particleEmitters[i];e.z+=groundOf("EMITTER",i,e.position.x,e.position.y);}
 for(size_t i=0;i<m_creatureSpawns.size();++i){auto& c=m_creatureSpawns[i];if(c.z>-100)c.z+=groundOf("CREATURE",i,c.position.x,c.position.y);}
 for(size_t i=0;i<m_pickupSpawns.size();++i){auto& p=m_pickupSpawns[i];if(p.z>-100)p.z+=groundOf("PICKUP",i,p.position.x,p.position.y);}
 auto data=std::make_shared<AuthoredMapData>(*m_mapData);
 // The collision panes were grounded with the other structures. Keep the
 // authored breakable boxes used by shots, effects and rendering identical.
 for(int i=0;i<int(data->breakables.size());++i){const auto&s=m_structures[breakableStructure(i)];data->breakables[i].bottom=s.bottom;data->breakables[i].top=s.top;}
 data->definition.spawnHeight+=ground(data->definition.playerStart.x,data->definition.playerStart.y);   // over the ground, like everything else out here
 for(size_t i=0;i<data->signs.size();++i){auto& sign=data->signs[i];sign.z+=groundOf("SIGN",i,sign.position.x,sign.position.y);}
 for(auto&lead:data->leads){lead.anchor.z+=ground(lead.anchor.x,lead.anchor.y);lead.end.z+=ground(lead.end.x,lead.end.y);}
 for(size_t i=0;i<data->hungSuits.size();++i){auto& suit=data->hungSuits[i];suit.hook.z+=groundOf("HUNG_SUIT",i,suit.hook.x,suit.hook.y);}
 // Everyone who reads a terminal adds the land's own floor to its height, so one in a cave carries the drop.
 for(size_t i=0;i<data->terminals.size();++i)if(caveRecord("TERMINAL",i)){auto& t=data->terminals[i];t.z+=caveFloor(t.position.x,t.position.y)-floorHeight(t.position.x,t.position.y);}
 // Like hazards, a shelter's height band is measured from the ground at its centre.
 for(auto&s:data->shelters){float z=ground((s.x1+s.x2)*.5f,(s.y1+s.y2)*.5f);s.bottom+=z;s.top+=z;}
 for(auto&hint:data->navHints)hint.z+=ground(hint.position.x,hint.position.y);
 for(auto& c:data->chases)for(auto& p:c.path)p.z+=ground(p.x,p.y);
 for(auto& d:data->decisions)d.z+=ground(d.position.x,d.position.y);for(auto& c:data->choices)c.z+=ground(c.position.x,c.position.y);
 for(size_t i=0;i<m_lights.size();++i){auto& light=m_lights[i];light.z+=groundOf("LIGHT",i,light.position.x,light.position.y);}
 for(auto&sequence:data->timedSequences)if(sequence.x1>=0&&sequence.y1>=0&&sequence.x2<=Width&&sequence.y2<=Height){
  float low=1000,high=-1000;for(float y=sequence.y1;y<=sequence.y2;y+=.5f)for(float x=sequence.x1;x<=sequence.x2;x+=.5f){float z=ground(x,y);low=std::min(low,z);high=std::max(high,z);}
  sequence.bottom+=low;sequence.top+=high;
 }
 for(auto&track:data->actorTracks){
  for(auto&key:track.keys)key.z=ground(key.position.x,key.position.y);
  for(auto&point:track.ai.patrol)point.z=ground(point.position.x,point.position.y);
  for(auto&key:track.idleKeys)key.z=ground(key.position.x,key.position.y);
 }
 adoptMapData(std::move(data));
 m_actorPoses.clear();for(const auto&track:m_mapData->actorTracks)m_actorPoses.push_back(track.idleKeys.empty()?sampleActor(track,0):sampleActorKeys(track.idleKeys,0,true));
 m_structureCells.assign(size_t(Width*Height),{});
 if(m_structures.size()>65535)throw std::runtime_error("Exclusion facility exceeds the collision structure capacity");
 for(size_t index=0;index<m_structures.size();++index){const auto&s=m_structures[index];
  for(int y=int(std::floor(s.y1-.001f));y<=int(std::floor(s.y2+.001f));++y)for(int x=int(std::floor(s.x1-.001f));x<=int(std::floor(s.x2+.001f));++x)
   if(x>=0&&x<Width&&y>=0&&y<Height)m_structureCells[size_t(y*Width+x)].push_back(static_cast<uint16_t>(index));}
 m_fixtureRotation.clear();m_thinFixtures.clear();
 m_collisionCells={};m_collisionAll={};
}
StationLook stationLook(const Station& s){
 using K=Station::Kind;StationLook look{-1,0,0,0};
 switch(s.kind){case K::MedBay:look={model::med_ward_bed,2.f,.9f,.8f};break;case K::Socket:look={model::mine_portable_generator,.9f,1.f,.8f};break;
  case K::Charger:look={model::pwr_control_cabinet,.8f,.4f,1.6f};break;case K::DropOff:look={model::mine_ore_cart,1.8f,1.3f,1.5f};break;case K::Store:look={-1,.16f,.16f,.24f};break;default:break;}
 if(s.look==-1)look.model=-1;else if(s.look>=0)look.model=s.look;
 return look;
}
SignalLook signalLook(const SignalPart& s){
 using K=SignalPart::Kind;SignalLook look{model::mach_wall_box,.3f,.15f,.4f};
 switch(s.kind){case K::Button:look={model::bld_lift_button,.12f,.03f,.44f};break;case K::Switch:look={model::pwr_breaker_lever,.31f,.2f,.32f};break;
  case K::Dial:look={model::lab_pressure_gauge,.24f,.09f,.34f};break;case K::Light:look={model::pwr_ammeter_box,.23f,.1f,.37f};break;case K::Sound:look={model::lab_pa_horn,.25f,.28f,.22f};break;default:break;}
 if(s.look==-1)look.model=-1;else if(s.look>=0)look.model=s.look;
 return look;
}
// On top of the generator; at the foot of the charging cabinet, which is too tall to reach over.
Point3 stationSeat(const Station& s){
 if(s.kind==Station::Kind::Charger&&s.look==-2)return {s.position.x+std::sin(s.yaw)*.38f,s.position.y+std::cos(s.yaw)*.38f,s.z+.02f};
 return {s.position.x,s.position.y,s.z+(s.look==-1?.02f:stationLook(s).height+.01f)};
}
void World::loadAuthoredMap(std::shared_ptr<const AuthoredMapData> map){
 // Which map this is, taken from the authored record: the played copy is ours alone and may be swapped under us.
 m_definitionSource=map.get();m_definitionSerial=map?map->serial.value:0;
 map=playedMap(std::move(map)); // map format 2 overrides (EntityTraits.cpp)
 m_lightSolids.clear();m_lightNodes.clear();
 m_collisionCells={};m_collisionAll={};
 if(!map)throw std::runtime_error("Missing authored map data");
 if(map->layers.empty())throw std::runtime_error("Authored map has no floor layers");
 // Collect every malformed record so an author can repair a map in one pass.
 std::ostringstream invalid;
 auto reject=[&](const char* kind,size_t index,const std::string& values){
  std::string record="map "+std::to_string(m_level)+" ("+map->name+") "+kind+"["+std::to_string(index)+"] "+values;
  invalid<<record<<'\n';
 };
 for(size_t i=0;i<map->doors.size();++i){const auto& d=map->doors[i];if(!(d.left>=0&&d.left<d.right&&d.right<=24&&d.maxOpen>0&&d.maxOpen<=1))reject("door",i,"left="+std::to_string(d.left)+" right="+std::to_string(d.right)+" maxOpen="+std::to_string(d.maxOpen));
  else if(d.alongY&&(d.entry||d.transfer))reject("door",i,"a seam door (entry or transfer) stands on a north or south edge, along X");}
 for(size_t i=0;i<map->structures.size();++i){const auto& v=map->structures[i];if(!(v.bottom<=v.top&&v.x2>v.x1&&v.y2>v.y1))reject("structure",i,"bounds="+std::to_string(v.x1)+","+std::to_string(v.y1)+","+std::to_string(v.x2)+","+std::to_string(v.y2)+" bottom="+std::to_string(v.bottom)+" top="+std::to_string(v.top));}
 for(size_t i=0;i<map->compactors.size();++i)if(!(map->compactors[i].period>0))reject("compactor",i,"period="+std::to_string(map->compactors[i].period));
 for(size_t i=0;i<map->fixtures.size();++i)if(!(map->fixtures[i].core>=0&&map->fixtures[i].core<=1))reject("fixture",i,"core="+std::to_string(map->fixtures[i].core));
 for(size_t i=0;i<map->timedSequences.size();++i){const auto& v=map->timedSequences[i];
  if(v.durationMs<=0||v.finishAtMs<1||v.finishAtMs>v.durationMs||v.soundIntervalMs<0)reject("timedSequence",i,"durationMs="+std::to_string(v.durationMs)+" finishAtMs="+std::to_string(v.finishAtMs)+" soundIntervalMs="+std::to_string(v.soundIntervalMs));
  for(size_t j=0;j<map->sequenceCues.size();++j){const auto& cue=map->sequenceCues[j];if(cue.timerState==v.timerState&&(cue.timeMs<0||cue.timeMs>v.durationMs))reject("sequenceCue",j,"sequence="+std::to_string(i)+" timerState="+std::to_string(v.timerState)+" timeMs="+std::to_string(cue.timeMs)+" durationMs="+std::to_string(v.durationMs));}
 }
 // updateScripts checks the region for every event, including state-gated events.
 for(size_t i=0;i<map->scriptEvents.size();++i){const auto& e=map->scriptEvents[i];if(!e.id||e.x2<=e.x1||e.y2<=e.y1)reject("scriptEvent",i,"id="+std::to_string(e.id)+" bounds="+std::to_string(e.x1)+","+std::to_string(e.y1)+","+std::to_string(e.x2)+","+std::to_string(e.y2));}
 for(size_t i=0;i<map->clutterSpawns.size();++i){const auto&v=map->clutterSpawns[i];if(v.kind<0||v.kind>7||(v.kind==7&&(v.model<0||v.model>=FacilityModelCount||!(v.width>0&&v.width<=3.f&&v.depth>0&&v.depth<=3.f&&v.height>0&&v.height<=3.f)||!std::isfinite(v.position.x)||!std::isfinite(v.position.y)||!std::isfinite(v.z)||!std::isfinite(v.yaw)||!std::isfinite(v.pitch)||!std::isfinite(v.roll))))reject("prop",i,"invalid model, dimensions or pose");}
 for(size_t i=0;i<map->breakables.size();++i){const auto&v=map->breakables[i];if(!(v.x1>=.3f&&v.y1>=.3f&&v.x2<=23.7f&&v.y2<=23.7f&&v.x2>v.x1&&v.y2>v.y1&&v.bottom<v.top&&std::isfinite(v.bottom)&&std::isfinite(v.top)&&v.health>=0&&std::isfinite(v.health)&&v.fixture>=-1&&v.fixture<int(map->fixtures.size())&&(v.fixture<0||v.part!=0)&&(v.material==17||v.material==10||v.material==22||v.material==23)))reject("breakable",i,"invalid bounds, material or terrain");}
 // A lead hangs from a point in the map, clips to a model prop (or nothing) and is a cable: centimetres thick, at most twelve metres.
 for(size_t i=0;i<map->leads.size();++i){const auto&v=map->leads[i];auto finite=[](Point3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);};
  if(!(finite(v.anchor)&&finite(v.end)&&finite(v.offset)&&v.anchor.x>=0&&v.anchor.x<=Width&&v.anchor.y>=0&&v.anchor.y<=Height&&v.length>=.1f&&v.length<=12&&v.radius>=.002f&&v.radius<=.05f&&v.material>=0&&v.material<=8&&v.prop>=-1&&v.prop<int(map->clutterSpawns.size())&&(v.prop<0||(!v.loose&&map->clutterSpawns[size_t(v.prop)].kind==ClutterModelKind))))reject("lead",i,"invalid anchor, length, radius, material or prop");
  const int ports=int(leadPorts().size());if(!(finite(v.socket)&&finite(v.terminal)&&v.panel>=-1&&v.panel<int(map->fixtures.size())&&v.lamp>=-1&&v.lamp<int(map->lights.size())&&v.socketPort>=-1&&v.socketPort<ports&&v.terminalPort>=-1&&v.terminalPort<ports))reject("lead",i,"invalid panel, socket, terminal or lamp");}
 // Three breakers once sat 15 metres under their own room and nothing said a word. Now something does.
 for(size_t i=0;i<map->terminals.size();++i){const auto&t=map->terminals[i];const float floor=map->layers.front().elevation,roof=map->definition.ceiling;
  if(!(t.z>=-.5f&&(roof<=floor||floor+t.z<=roof+.5f)))reject("terminal",i,"'"+t.title+"' height="+std::to_string(t.z)+": measured from the floor (0 stands on it), so this one is "+(t.z<0?"under the floor":"above the ceiling"));}
 if(!invalid.str().empty())throw std::runtime_error(invalid.str());
 const auto& lift=map->cargoLift;
 if(lift.x1!=lift.x2||lift.y1!=lift.y2||lift.lower!=lift.upper){
  if(lift.x1>=lift.x2||lift.y1>=lift.y2||lift.lower>=lift.upper||lift.speed<=0||!lift.callState||!lift.releaseState||!lift.positionState||!lift.downState||!lift.arrivedState||!lift.descendedState)throw std::runtime_error("Invalid authored cargo lift or control states");
 }
 for(const auto& sequence:map->timedSequences)if(!sequence.timerState||!sequence.finishState||sequence.durationMs<1||sequence.durationMs>3600000||sequence.finishAtMs<1||sequence.finishAtMs>sequence.durationMs||sequence.soundIntervalMs<0||sequence.x1>sequence.x2||sequence.y1>sequence.y2||sequence.bottom>sequence.top||sequence.gain<0||sequence.pitch<=0)throw std::runtime_error("Invalid authored timed sequence");
 for(const auto& s:map->timedSequences)if(s.sightActor<-1||s.sightActor>=int(map->actorTracks.size())||!std::isfinite(s.sightDistance)||s.sightDistance<=0)throw std::runtime_error("Invalid sequence sight target");
 auto timerExists=[&](StateId id){return std::any_of(map->timedSequences.begin(),map->timedSequences.end(),[&](const auto& s){return s.timerState==id;});};
 for(const auto& track:map->actorTracks){
  const auto& ai=track.ai;
  if(int(ai.mode)<0||int(ai.mode)>3||!std::isfinite(ai.speed)||ai.speed<=0||ai.speed>4||!std::isfinite(ai.followDistance)||ai.followDistance<1.2f||ai.followDistance>5||!std::isfinite(ai.dangerRange)||ai.dangerRange<2||ai.dangerRange>20||(ai.mode!=ActorAiMode::Scripted&&(!humanActorVisual(track.visual)||track.platform)))throw std::runtime_error("Invalid actor AI configuration");
  if(int(ai.faction)<0||int(ai.faction)>5||(ai.squad&&ai.mode!=ActorAiMode::Guard))throw std::runtime_error("Invalid actor faction or guard squad");
  if(ai.grenades<0||ai.grenades>4||((ai.suppress||ai.grenades)&&(ai.mode!=ActorAiMode::Guard||!ai.armed)))throw std::runtime_error("Tactical combat requires an armed guard and bounded grenade inventory");
  if(ai.weapon<1||ai.weapon>3||(ai.weapon>=2&&(ai.mode!=ActorAiMode::Guard||!ai.armed)))throw std::runtime_error("Invalid actor firearm");
  // Only an armed guard with a pistol (guardHandgun's rule) has one to drop.
  if(ai.dropsSidearm&&(ai.mode!=ActorAiMode::Guard||!ai.armed||!(ai.weapon==2||ai.role==GuardSquadRole::Medic||ai.role==GuardSquadRole::Engineer)))throw std::runtime_error("Only an armed handgun guard can drop a sidearm");
  if(int(ai.role)<0||int(ai.role)>int(LastGuardRole)||(ai.role!=GuardSquadRole::Default&&(ai.mode!=ActorAiMode::Guard||!ai.armed||!ai.squad)))throw std::runtime_error("Squad roles require an equipped guard and a named squad");
  if(ai.mode==ActorAiMode::Guard){
   if(!std::isfinite(ai.sightRange)||ai.sightRange<1||ai.sightRange>30||!std::isfinite(ai.sightDot)||ai.sightDot<0||ai.sightDot>.99f||ai.recognitionMs<100||ai.recognitionMs>5000||ai.searchMs<250||ai.searchMs>30000||ai.patrol.empty()||ai.patrol.size()>64)throw std::runtime_error("Invalid guard AI configuration");
   for(const auto& point:ai.patrol)if(!std::isfinite(point.position.x)||!std::isfinite(point.position.y)||point.position.x<.25f||point.position.x>23.75f||point.position.y<.25f||point.position.y>23.75f||!std::isfinite(point.z)||std::fabs(point.z)>100||point.pauseMs<0||point.pauseMs>60000)throw std::runtime_error("Invalid guard patrol point");
   if(ai.aimMs<100||ai.aimMs>3000||ai.recoveryMs<300||ai.recoveryMs>5000||!std::isfinite(ai.attackRange)||ai.attackRange<1||ai.attackRange>18||!std::isfinite(ai.attackDamage)||ai.attackDamage<1||ai.attackDamage>100)throw std::runtime_error("Invalid guard weapon configuration");
  }else if(!ai.patrol.empty()||ai.sightRange!=11||ai.sightDot!=.65f||ai.recognitionMs!=600||ai.searchMs!=4000||ai.alertState||ai.armed||ai.aimMs!=650||ai.recoveryMs!=1000||ai.attackRange!=9||ai.attackDamage!=18)throw std::runtime_error("Guard configuration requires Guard actor AI mode");
  if(!timerExists(track.timerState)||track.scale<=0||track.scale>20||!std::isfinite(track.scale)||track.keys.size()<2||track.keys.front().timeMs!=0||track.footprint.x<=0||track.footprint.y<=0||track.thickness<=0||!std::isfinite(track.footprint.x)||!std::isfinite(track.footprint.y)||!std::isfinite(track.thickness))throw std::runtime_error("Invalid authored actor track");
  int previous=-1;for(const auto& k:track.keys){if(k.timeMs<=previous||k.timeMs>3600000||!std::isfinite(k.position.x)||!std::isfinite(k.position.y)||!std::isfinite(k.z)||!std::isfinite(k.yaw)||!std::isfinite(k.phase)||k.phase<0||k.phase>64||k.lookAtActor<-1||k.lookAtActor>=int(map->actorTracks.size())||k.clip<0||k.clip>lastActorClip(track.visual))throw std::runtime_error("Invalid actor pose key");previous=k.timeMs;}
  if(!track.idleKeys.empty()){
   if(track.idleKeys.size()<2||track.idleKeys.front().timeMs!=0||track.idleUntilMs<1||track.approachUntilMs<=track.idleUntilMs||track.approachUntilMs>track.keys.back().timeMs)throw std::runtime_error("Invalid actor prelude");
   int previous=-1;for(const auto& k:track.idleKeys){if(k.timeMs<=previous||k.timeMs>3600000||!std::isfinite(k.position.x)||!std::isfinite(k.position.y)||!std::isfinite(k.z)||!std::isfinite(k.yaw)||!std::isfinite(k.phase)||k.phase<0||k.phase>64||k.clip<0||k.clip>lastActorClip(track.visual)||k.lookAtActor!=-1)throw std::runtime_error("Invalid actor idle key");previous=k.timeMs;}
  }
  if(track.health<0||track.health>100000||(track.health&&(!track.damageState||!track.deadState)))throw std::runtime_error("Invalid actor health states");
 }
 // Every conversation an actor opens and every reply's next line is in this map.
 auto node=[&](StateId id){return std::any_of(map->dialogue.begin(),map->dialogue.end(),[&](const DialogueNode&n){return n.id==id;});};
 for(const auto& track:map->actorTracks)if(track.talk&&!node(track.talk))throw std::runtime_error("Actor opens a dialogue node this map does not have");
 for(const auto& n:map->dialogue){// Up to six replies may be written; states gate them, and at most four show at once.
  if(n.line.empty()||n.replies.size()>16)throw std::runtime_error("Dialogue node needs a line and at most sixteen replies");
  for(const auto& reply:n.replies)if(reply.text.empty()||(reply.next&&!node(reply.next)))throw std::runtime_error("Dialogue reply has no text or leads to a missing node");}
 for(const auto& cue:map->sequenceCues)if(!timerExists(cue.timerState)||cue.timeMs<0||int(cue.sound)<0||int(cue.sound)>=int(Sound::Count)||cue.gain<0||cue.pitch<=0||!std::isfinite(cue.gain)||!std::isfinite(cue.pitch)||std::isinf(cue.z))throw std::runtime_error("Invalid actor sequence cue");
 for(const auto& layer:map->layers){
  if(!std::isfinite(layer.elevation)||!std::isfinite(layer.thickness)||layer.thickness<0)throw std::runtime_error("Invalid authored layer elevation or thickness");
  for(const auto& row:layer.rows)if(row.size()!=Width)throw std::runtime_error("Authored map rows must match the chunk width");
 }
 for(const auto& fixture:map->fixtures)if(fixture.model<0||fixture.model>=FacilityModelCount||fixture.width<=0||fixture.depth<=0||fixture.height<=0)throw std::runtime_error("Invalid authored fixture model or dimensions (model "+std::to_string(fixture.model)+" at "+std::to_string(fixture.position.x)+","+std::to_string(fixture.position.y)+")");
 for(const auto& light:map->lights)if(!std::isfinite(light.position.x)||!std::isfinite(light.position.y)||!std::isfinite(light.z)||!std::isfinite(light.yaw)||!std::isfinite(light.intensity)||!std::isfinite(light.range)||int(light.mount)<0||int(light.mount)>int(WorldLightMount::Bare)||light.intensity<0||light.intensity>8||light.range<=0||light.range>24)throw std::runtime_error("Invalid authored light mount or influence");
 for(const auto& light:map->lights)if(!std::isfinite(light.kelvin)||light.kelvin<1000||light.kelvin>12000||!std::isfinite(light.tint)||light.tint< -1||light.tint>1||!(light.gel.x>=0&&light.gel.x<=1&&light.gel.y>=0&&light.gel.y<=1&&light.gel.z>=0&&light.gel.z<=1&&light.gel.x+light.gel.y+light.gel.z>0)||!std::isfinite(light.period)||!std::isfinite(light.onTime)||!std::isfinite(light.phase)||!std::isfinite(light.flicker)||light.period<0||light.onTime<0||light.onTime>light.period||light.flicker<0||light.flicker>1)throw std::runtime_error("Invalid authored light switching: finite light colour/timing, gel channels 0-1 and not black, period >= 0, on-time within the period, flicker 0-1");
 for(const auto& zone:map->darkZones)if(!std::isfinite(zone.x1)||!std::isfinite(zone.y1)||!std::isfinite(zone.x2)||!std::isfinite(zone.y2)||!std::isfinite(zone.bottom)||!std::isfinite(zone.top)||zone.x1>=zone.x2||zone.y1>=zone.y2||zone.bottom>=zone.top||zone.x2<=0||zone.y2<=0||zone.x1>=Width||zone.y1>=Height)throw std::runtime_error("Invalid authored dark zone: a non-empty box overlapping its map");
 for(const auto& sign:map->signs)if(!std::isfinite(sign.width)||!std::isfinite(sign.height)||!std::isfinite(sign.z)||!std::isfinite(sign.yaw)||!std::isfinite(sign.position.x)||!std::isfinite(sign.position.y)||sign.width<=0||sign.height<=0)throw std::runtime_error("Invalid authored sign dimensions");
 for(const auto& prop:map->props)if(prop.kind<0||prop.kind>=4)throw std::runtime_error("Invalid authored prop model");
 if(!validHaze(map->definition.haze)||std::any_of(map->zones.begin(),map->zones.end(),[](const AuthoredZone&z){return !validHaze(z.haze);}))throw std::runtime_error("Invalid authored haze: colour channels 0-1 and density 0-.1 (or negative for the environment's own)");
 for(int surface:{map->wallSurface,map->floorSurface,map->ceilingSurface})if(surface<SurfaceDefault||surface>=SurfaceCount)throw std::runtime_error("Invalid authored surface set");
 for(const auto& stair:map->stairs)if(stair.steps<1||stair.steps>4096||stair.x1>=stair.x2||stair.y1>=stair.y2||stair.bottom>stair.top||!std::isfinite(stair.treadThickness)||stair.treadThickness<.025f||stair.treadThickness>.5f)throw std::runtime_error("Invalid authored staircase");
 m_mapData=std::move(map);
 m_actorPoses.clear();for(const auto& track:m_mapData->actorTracks)m_actorPoses.push_back(track.idleKeys.empty()?sampleActor(track,0):sampleActorKeys(track.idleKeys,0,true));
 m_openNorthBoundary=m_mapData->openNorth;m_openSouthBoundary=m_mapData->openSouth;
 m_openWestBoundary=m_mapData->openWest;m_openEastBoundary=m_mapData->openEast;
 m_doors=m_mapData->doors;
 // A swinging leaf authored ajar (open, not opening) is left where it stands.
 for(auto&d:m_doors)if(d.swinging&&!d.opening&&d.open>0&&d.rest<0)d.rest=std::min(d.open,d.maxOpen);
 m_props=m_mapData->props;m_fixtures=m_mapData->fixtures;m_pipes=m_mapData->pipes;m_lights=m_mapData->lights;for(auto&l:m_lights)if(l.prop>=0||!l.rides.empty())l.propLevel=level();
 m_creatureSpawns=m_mapData->creatureSpawns;m_pickupSpawns=m_mapData->pickupSpawns;m_clutterSpawns=m_mapData->clutterSpawns;
 // Chairs on the floor are loose: a thrown crate or a body knocks them over wherever they were
 // authored (desk sets placed them as fixed fixtures). The fixture stays, hidden and not solid, so
 // fixture indices other records hold do not move.
 for(auto&f:m_fixtures)if((f.model==model::office_chair||f.model==model::wooden_chair||f.model==model::lab_boardroom_chair)&&f.visible&&!f.anchored&&f.base<.05f){
  m_clutterSpawns.push_back({ClutterModelKind,f.position,-999,-f.yaw,f.model,f.width,f.depth,f.height});m_clutterSpawns.back().traits=f.traits;f.visible=false;f.solid=false;}
 // Every extinguisher on every wall is one you can take (Smoke.cpp), and so is whatever else says attached=. After the chairs, so nobody's place in the list
 // moves; how high it hangs waits for the floor to be there (the end of this).
 std::vector<std::pair<size_t,float>> hung;
 for(auto&f:m_fixtures)if((f.model==model::med_extinguisher||(f.traits&&f.traits->attached>0))&&f.visible&&!f.anchored){
  hung.push_back({m_clutterSpawns.size(),f.base});m_clutterSpawns.push_back({ClutterModelKind,f.position,0,-f.yaw,f.model,f.width,f.depth,f.height});m_clutterSpawns.back().traits=f.traits;f.visible=false;f.solid=false;}
 // What grows here and should not is a prop that has put down roots: fire does to it whatever fire does (Heat.cpp), it is saved,
 // a guest is told, and the Incinerator has something to do all day. burns=0 on the FIXTURE leaves it as scenery.
 // (The cave funguses, the nest pods, webs, meat. Not the crystals. Those drink fire.)
 auto growth=[](int m){return (m>=model::cave_fungus_bulbs&&m<=model::cave_nest_pod)||m==model::cave_web_corner||m==model::hor_cobweb||m==model::hor_cobweb_wide||m==model::hor_meat||(m>=model::grow_alien_fungus&&m<=model::grow_angler_plant);};
 for(auto&f:m_fixtures){const int burns=f.traits?f.traits->burns:-1;if(!f.visible||f.anchored||burns==0||!(burns>0||growth(f.model)))continue;
  auto t=std::make_shared<EntityTraits>(f.traits?*f.traits:EntityTraits{});t->burns=1;t->anchored=1;if(t->material<0)t->material=int(PropMaterial::Organic);if(t->health<0)t->health=70;
  if(!f.solid&&t->mass<0)t->mass=4;   // (light enough to walk through, as it was)
  hung.push_back({m_clutterSpawns.size(),f.base});m_clutterSpawns.push_back({ClutterModelKind,f.position,0,-f.yaw,f.model,f.width,f.depth,f.height});m_clutterSpawns.back().traits=t;f.visible=false;f.solid=false;}
 // The crew's stations stand there like any other furniture, on the end so nobody's fixture numbers move.
 for(const auto& s:m_mapData->stations)if(const auto look=stationLook(s);look.model>=0)m_fixtures.push_back({look.model,s.position,s.z,look.width,look.depth,look.height,s.yaw,s.kind!=Station::Kind::Store});   // (what is for sale stands on something solid; it is not solid itself)
 for(const auto& s:m_mapData->signals)if(const auto look=signalLook(s);look.model>=0)m_fixtures.push_back({look.model,s.position,s.z,look.width,look.depth,look.height,s.yaw,false});
 m_waterVolumes=m_mapData->waterVolumes;m_dryRooms.clear();for(const auto& z:m_mapData->zones)if(z.dry)m_dryRooms.push_back({z.x1,z.y1,z.x2,z.y2,z.bottom,z.top,z.flood,z.floodSeconds,0,false,z.full,z.ripples});
 m_hazards=m_mapData->hazards;m_particleEmitters=m_mapData->emitters;m_compactors=m_mapData->compactors;m_structures=m_mapData->structures;
 for(auto& s:m_structures)if(s.placed)s.solid=false;   // (what is at an angle is somebody else's business from here on: Machinery.cpp)
 // An open shipping container is a room you walk into: its one solid box gives way to unseen walls in the
 // model's own shape (two sides, the back, the roof and a low floor), its mouth left open. Only a container
 // turned in quarter steps (the walls are axis-aligned boxes); one at another angle keeps its box.
 for(auto&f:m_fixtures){
  if(f.model!=model::container_open||!f.solid||!f.visible)continue;
  const float q=f.yaw/(kPi*.5f),k=std::round(q);if(std::fabs(q-k)>.02f)continue;
  // The body in the model's own metres (container-open.obj: x -1.25..1.25, z -5.4..5.4, y 0..2.5; its swung
  // doors make the mesh's box x -1.51..1.95, z -5.4..6.54, so the fixture's box centres on 0.219, 0.568).
  auto lx=[&](float ox){return (ox-.2186f)/3.4616f*f.width;};auto ly=[&](float oz){return (oz-.5675f)/11.935f*f.depth;};
  const float base=floorHeight(f.position.x,f.position.y)+f.base,c=std::cos(f.yaw),s=std::sin(f.yaw);
  auto box=[&](float x0,float x1,float y0,float y1,float z0,float z1){
   float ax=1e9f,ay=1e9f,bx=-1e9f,by=-1e9f;
   for(float u:{x0,x1})for(float v:{y0,y1}){const float wx=f.position.x+u*c+v*s,wy=f.position.y-u*s+v*c;ax=std::min(ax,wx);bx=std::max(bx,wx);ay=std::min(ay,wy);by=std::max(by,wy);}
   Structure st{ax,ay,bx,by,base+z0,base+z1};st.material=CollisionProxyMaterial;st.solid=true;m_structures.push_back(st);};
  const float h=f.height/2.5f;
  box(lx(-1.25f),lx(-1.18f),ly(-5.4f),ly(5.4f),0,f.height);            // the sides
  box(lx(1.18f),lx(1.25f),ly(-5.4f),ly(5.4f),0,f.height);
  box(lx(-1.25f),lx(1.25f),ly(-5.4f),ly(-5.3f),0,f.height);            // the back
  box(lx(-1.25f),lx(1.25f),ly(-5.4f),ly(5.4f),2.35f*h,f.height);       // the roof
  box(lx(-1.18f),lx(1.18f),ly(-5.3f),ly(5.4f),0,.15f*h);               // the floor, a step up
  f.solid=false;
 }
 // A fixture's collision as boxes in its own frame (metres: u across, v along the depth from its middle, z up from
 // its base), placed in the world. A quarter turn on flat ground keeps each box one structure. Any other turn, or a
 // fixture tilted with the ground under it, is laid on a 10 cm grid of upright columns: a column holds every height
 // span of every box its square touches (tested on the box's axes and the world's, so a thin wall at a slant is
 // never missed), raised with the ground's tilt at its middle; runs of equal columns along x join into one
 // structure per span. So stairs, arches and pipes stay walkable at any turn, size and tilt.
 struct LocalBox{float u0,u1,v0,v1,z0,z1;};
 auto layShape=[&](const Fixture& f,const std::vector<LocalBox>& boxes){
  const float base=floorHeight(f.position.x,f.position.y)+f.base,c=std::cos(f.yaw),sn=std::sin(f.yaw);
  const float q=f.yaw/(kPi*.5f),k=std::round(q);
  auto corners=[&](const LocalBox& bx,float& ax,float& ay,float& ex,float& ey){ax=ay=1e9f;ex=ey=-1e9f;
   for(float u:{bx.u0,bx.u1})for(float v:{bx.v0,bx.v1}){const float wx=f.position.x+u*c+v*sn,wy=f.position.y-u*sn+v*c;ax=std::min(ax,wx);ex=std::max(ex,wx);ay=std::min(ay,wy);ey=std::max(ey,wy);}};
  if(std::fabs(q-k)<=.02f&&f.slopeX==0&&f.slopeY==0){
   for(const auto& bx:boxes){float ax,ay,ex,ey;corners(bx,ax,ay,ex,ey);Structure st{ax,ay,ex,ey,base+bx.z0,base+bx.z1};st.material=CollisionProxyMaterial;st.solid=true;m_structures.push_back(st);}
   return;}
  constexpr float G=.1f;
  const float hx=(std::fabs(c)*f.width+std::fabs(sn)*f.depth)*.5f,hy=(std::fabs(sn)*f.width+std::fabs(c)*f.depth)*.5f;
  const int nx=std::max(1,int(std::ceil(2*hx/G))),ny=std::max(1,int(std::ceil(2*hy/G)));const float ox=f.position.x-nx*G*.5f,oy=f.position.y-ny*G*.5f;
  std::vector<std::array<float,4>> world(boxes.size());for(size_t i=0;i<boxes.size();++i)corners(boxes[i],world[i][0],world[i][1],world[i][2],world[i][3]);
  using Spans=std::vector<std::pair<float,float>>;
  auto column=[&](int ix,int iy){Spans out;const float cx=ox+(ix+.5f)*G,cy=oy+(iy+.5f)*G,dx=cx-f.position.x,dy=cy-f.position.y;
   const float lu=dx*c-dy*sn,lv=dx*sn+dy*c,r=(std::fabs(c)+std::fabs(sn))*G*.5f,lift=dx*f.slopeX+dy*f.slopeY;
   for(size_t i=0;i<boxes.size();++i){const auto& bx=boxes[i];const auto& w=world[i];
    if(lu+r<=bx.u0||lu-r>=bx.u1||lv+r<=bx.v0||lv-r>=bx.v1)continue;
    if(w[2]<=cx-G*.5f||w[0]>=cx+G*.5f||w[3]<=cy-G*.5f||w[1]>=cy+G*.5f)continue;
    out.push_back({base+lift+bx.z0,base+lift+bx.z1});}
   std::sort(out.begin(),out.end());Spans merged;
   for(const auto& sp:out){if(!merged.empty()&&sp.first<=merged.back().second+.001f)merged.back().second=std::max(merged.back().second,sp.second);else merged.push_back(sp);}
   for(auto& sp:merged){sp.first=std::round(sp.first*100.f)/100.f;sp.second=std::round(sp.second*100.f)/100.f;}   // to the centimetre (never up a step: a 0.2 m riser must stay under the 0.215 m step), so neighbours on a tilt still join
   return merged;};
  for(int iy=0;iy<ny;++iy){int start=0;Spans run=column(0,iy);
   for(int ix=1;ix<=nx;++ix){Spans next=ix<nx?column(ix,iy):Spans{};
    if(ix<nx&&next==run)continue;
    for(const auto& sp:run){Structure st{ox+start*G,oy+iy*G,ox+ix*G,oy+(iy+1)*G,sp.first,sp.second};st.material=CollisionProxyMaterial;st.solid=true;m_structures.push_back(st);}
    start=ix;run=std::move(next);}}};
 // Stairs and openings that are not a cube. A staircase or a wall with a doorway placed as a fixture is one solid box,
 // so a walker met a wall where the steps were and could not pass under an arch. Their one box gives way to unseen
 // shapes in the model's own proportions: a flight of steps (a body that climbs 0.2 m a step, high end at the model's
 // -z), or two piers and a lintel round a clear opening.
 for(auto&f:m_fixtures){
  if(!f.solid||!f.visible)continue;
  struct Shape{int model;bool steps;float width,depth,height,openHalf,openHeight;float pier=0,plateau=0;};   // the model's own metres; pier: a centre post between two openings; plateau: a ramp's flat top (depth)
  static const Shape shapes[]={
   {model::bld_stairs_concrete,true,2.f,4.08f,3.2f,0,0},{model::bld_stairs_wood,true,2.f,4.04f,3.2f,0,0},{model::bld_stairs_short,true,4.f,2.08f,1.7f,0,0},
   {model::bld_wall_doorway,false,4.f,.42f,3.f,.5f,2.36f},{model::bld_doorway_frame,false,4.08f,.2f,3.f,.5f,2.36f},{model::bld_doorway_wide,false,4.f,.42f,3.f,.8f,2.36f},   // (opened to the swinging leaf's height: tools/library/open_doorways.py)
   {model::bld_wall_tunnel_mouth,false,4.06f,.16f,3.f,.8f,2.38f},
   {model::blast_door_frame,false,2.997f,.56f,2.47f,1.f,2.05f},   // (the ring alone: tools/library/open_blast_frame.py)
   {model::bld_doorway_double,false,4.09f,.2f,3.f,1.5f,2.18f,.5f},                       // two 1 m openings either side of a centre post
   {model::cave_oldcity_gateway,false,3.f,1.11f,3.f,.7f,2.2f},   // (the 1.8 m arch is lower than a walker: it stays a solid block)
   {model::bld_ramp,true,1.4f,4.f,1.f,0,0,0,2.f}};   // a 2 m slope up to a 2 m flat top
  const Shape* s=nullptr;for(const auto& candidate:shapes)if(candidate.model==f.model)s=&candidate;if(!s)continue;
  const float sx=f.width/s->width,sy=f.depth/s->depth,sz=f.height/s->height;
  std::vector<LocalBox> boxes;
  auto box=[&](float x0,float x1,float v0,float v1,float z0,float z1){boxes.push_back({x0*sx,x1*sx,v0*sy,v1*sy,z0*sz,z1*sz});};   // x across, v along the depth, in the model's metres
  if(s->steps){
   if(s->plateau>0){   // a ramp: the slope over the front part of the depth, then the flat top
    const float slope=s->depth-s->plateau;const int n=std::max(3,int(std::lround(s->height/.2f)));const float run=slope/float(n);
    for(int i=0;i<n;++i){const float v1=s->depth*.5f-float(i)*run;box(-s->width*.5f,s->width*.5f,v1-run,v1,0,s->height*float(i+1)/float(n));}
    box(-s->width*.5f,s->width*.5f,-s->depth*.5f,-s->depth*.5f+s->plateau,0,s->height);
   }else{
   const int steps=std::max(3,int(std::lround(s->height/.2f)));const float run=s->depth/float(steps);
   for(int i=0;i<steps;++i){const float v1=s->depth*.5f-float(i)*run;box(-s->width*.5f,s->width*.5f,v1-run,v1,0,s->height*float(i+1)/float(steps));}   // the low end at +v (i = 0), the high end at -v
   }
  }else{
   const float hw=s->width*.5f,hd=s->depth*.5f;
   box(-hw,-s->openHalf,-hd,hd,0,s->height);box(s->openHalf,hw,-hd,hd,0,s->height);        // the piers either side
   box(-s->openHalf,s->openHalf,-hd,hd,s->openHeight,s->height);                           // the lintel over the opening
   if(s->pier>0)box(-s->pier,s->pier,-hd,hd,0,s->openHeight);                              // the post between a double opening
  }
  layShape(f,boxes);f.solid=false;f.shaped=true;
 }
 // The mine entrance: a tunnel whose earth floor climbs 1.5 m from its mouth, rock either side and over it.
 // The shower stall: two walls and a door side (its leaf ajar inward), the fourth side open to walk in by.
 for(auto&f:m_fixtures){
  if(!f.solid||!f.visible)continue;
  std::vector<LocalBox> boxes;
  if(f.model==model::mine_entrance){
   const float sx=f.width/3.86f,sy=f.depth/8.276f,sz=f.height/4.82f;
   constexpr int Steps=10;const float run=8.276f/Steps;
   for(int i=0;i<Steps;++i){const float v0=-4.138f+float(i)*run,v1=v0+run,climb=1.55f*(float(i)+.5f)/Steps;
    boxes.push_back({-1.58f*sx,1.58f*sx,v0*sy,v1*sy,0,(.04f+climb)*sz});          // the floor: .155 m a step, walked up
    boxes.push_back({-1.58f*sx,1.58f*sx,v0*sy,v1*sy,(3.f+climb)*sz,4.82f*sz});}   // the roof
   for(float side:{-1.f,1.f})boxes.push_back({std::min(side*1.58f,side*1.93f)*sx,std::max(side*1.58f,side*1.93f)*sx,-4.138f*sy,4.138f*sy,0,4.82f*sz});
  }else if(f.model==model::bath_stall_open){
   const float sx=f.width/2.13f,sy=f.depth/1.542f,sz=f.height/2.4f;
   auto box=[&](float x0,float x1,float v0,float v1){boxes.push_back({x0*sx,x1*sx,v0*sy,v1*sy,0,2.4f*sz});};
   box(-1.065f,-1.01f,-.771f,.771f);box(-1.065f,1.065f,-.771f,-.71f);box(-1.065f,1.065f,.70f,.771f);
   box(-.31f,1.05f,.55f,.70f);   // the leaf, standing ajar
  }else continue;
  layShape(f,boxes);f.solid=false;f.shaped=true;
 }
 // Every other model that is not a cube (an arch, a culvert, a pipe, a tunnel piece, a staircase, a frame, a bed or a
 // table to get under) collides as its mesh's solid part (WalkShapes.h, generated from the space a prone body can
 // reach in it), so a walker passes under, crouches or crawls through, and climbs it as drawn; a fixture with
 // breakable parts or a soft pad keeps its box (their own code reads it).
 static const bool walkShapesOff=std::getenv("RM_NO_WALK_SHAPES")!=nullptr;   // A/B against the old boxes (tests)
 for(int i=0;i<int(m_fixtures.size());++i){auto&f=m_fixtures[size_t(i)];
  if(walkShapesOff||!f.solid||!f.visible||f.core<1||fixtureHasParts(i))continue;
  if(f.model>=0&&f.model<int(std::size(model::soft))&&model::soft[f.model][1]>0)continue;
  // The models fixtureSurface shapes by hand (shelves, bookcases, desks, chairs, carts, cells) keep that.
  static constexpr int handMade[]={model::anl_cell_cap,model::anl_cell_charged,model::anl_cell_spent,model::bookcase,model::desk,model::desk_corner,model::fur_dining_table,model::lab_boardroom_chair,model::lab_field_meter,
   model::med_crash_cart,model::med_wheelchair,model::metal_shelf,model::mine_shelving,model::office_bookcase,model::office_chair,model::office_file_cabinet_open,model::store_shelf_metal,model::platform_chair,model::wooden_chair,model::wooden_table};
  if(std::find(std::begin(handMade),std::end(handMade),f.model)!=std::end(handMade))continue;
  const auto* e=walkshapes::find(f.model);if(!e)continue;
  // Set down smaller than a body's way through (a cabinet made a bench), it is furniture again: its box holds what stands on it.
  const bool steps=f.model==model::bld_stairs_short||f.model==model::bld_stairs_concrete||f.model==model::bld_stairs_wood||f.model==model::bld_stairs_landing;
  // A culvert stays a way through while its mouth (.78 of its height inside) still takes a prone body (.58 m).
  const bool crawlway=f.model==model::bld_culvert&&f.height*.78f>=.62f;
  if(f.height<1.2f&&!steps&&!crawlway)continue;
  std::vector<LocalBox> boxes;boxes.reserve(size_t(e->count));
  for(int b=e->first;b<e->first+e->count;++b){const auto& bx=walkshapes::boxes[b];
   boxes.push_back({walkshapes::at(bx.x0)*f.width,walkshapes::at(bx.x1)*f.width,walkshapes::at(bx.y0)*f.depth,walkshapes::at(bx.y1)*f.depth,(walkshapes::at(bx.z0)+.5f)*f.height,(walkshapes::at(bx.z1)+.5f)*f.height});}
  layShape(f,boxes);f.solid=false;f.shaped=true;
 }
 m_scriptEvents=m_mapData->scriptEvents;
 // An AI that drives its zone's lamps: each lamp in the zone answers to it (the first AI whose zone holds it).
 m_aiAgents=m_mapData->aiAgents;
 for(auto& lamp:m_lights)for(size_t a=0;a<m_aiAgents.size()&&lamp.directed<0;++a){const auto& ai=m_aiAgents[a];const auto at=lamp.emitter();
  if(ai.lights&&ai.contains(at.x,at.y,at.z)){lamp.directed=int(a);lamp.directedLevel=level();}}
 m_pushCrates=m_mapData->pushCrates;m_cratePlates=m_mapData->cratePlates;
 for(auto& crate:m_pushCrates){crate.home=crate.position;crate.z=m_mapData->layers.empty()?crate.z:m_mapData->layers.front().elevation+crate.z;}
 m_cargoLift=m_mapData->cargoLift;m_cargoLiftHeight=m_cargoLift.lower;
 m_layers.reserve(m_mapData->layers.size());
 // Boundary doors are bounded apertures. The tall hall above their frames is
 // solid structure, not a second route over a locked door into another floor.
 for(const auto& door:m_doors)if(door.entry||door.transfer){
  float base=m_mapData->layers.front().elevation+door.z,top=m_mapData->definition.ceiling;
  Vec2 lo,hi;door.box(door.left,door.right,door.y-.14f,door.y+.14f,lo,hi);
  if(top>base+2.65f)m_structures.push_back({lo.x,lo.y,hi.x,hi.y,base+2.65f,top,false,3});
 }
 for(const auto& source:m_mapData->layers){
  MapRows rows{};for(size_t row=0;row<rows.size();++row)rows[row]=source.rows[row];
  m_layers.push_back({source.name,source.elevation,source.thickness,rows,source.deck,source.edge,source.railing,source.deckTurn});
 }
 m_terminals.reserve(m_mapData->terminals.size());
 for(const auto& source:m_mapData->terminals)m_terminals.push_back({source.position,source.title.c_str(),source.line1.c_str(),source.line2.c_str(),source.z,source.control,source.reactorAction,source.activateState,source.toggleState,source.yaw,source.requireState,source.readable,source.taped,source.surface,source.prompt.c_str(),source.desk,source.info.c_str()});
 m_breakableFirst=int(m_structures.size());m_brokenBreakables.clear();m_breakableDamage.assign(breakables().size(),0);m_breakableAge.assign(breakables().size(),0);m_paneGlass.assign(breakables().size(),{});
 m_leadRopes.assign(leads().size(),{});for(size_t i=0;i<m_leadRopes.size();++i)m_leadRopes[i].torn=leads()[i].loose;
 m_jointStates.assign(joints().size(),{});for(size_t i=0;i<m_jointStates.size();++i){const auto& j=joints()[i];auto& s=m_jointStates[i];s.target=j.target;s.speed=j.speed;}
 for(const auto&b:breakables())m_structures.push_back({b.x1,b.y1,b.x2,b.y2,b.bottom,b.top,false,b.material});
 // A pre-cracked pane (BREAKABLE cracked=, GLAZING pane x) starts with its star cracks, the same ones every load;
 // they are hits like any other, so a save keeps them with the rest.
 for(int i=0;i<int(breakables().size());++i)if(const int n=breakables()[size_t(i)].cracks;n>0&&breakables()[size_t(i)].material==17){
  const auto f=paneFrame(i);const auto seed=glass::paneSeed(level(),i);
  for(int k=0;k<n;++k)addPaneHit(i,{f.width*(.15f+.7f*glass::hashUnit(seed,700,std::uint32_t(k))),f.height*(.2f+.65f*glass::hashUnit(seed,701,std::uint32_t(k))),0.f,.3f+.25f*glass::hashUnit(seed,702,std::uint32_t(k))});}

 // Footings (Footing.h): their floors are where things in them stand; grounding leaves them be.
 m_footingAreas.clear();
 for(const auto& footing:m_mapData->footings){if(footing.structure>=m_structures.size())continue;m_structures[footing.structure].fixedHeight=true;
  const float ground=m_layers.empty()?0.f:m_layers.front().elevation;
  if(footing.land||std::fabs(footing.spec.bottom-ground)<.06f)for(const auto& part:footing.parts)m_footingAreas.push_back({part.x1,part.y1,part.x2,part.y2,part.surface});}
 raiseElevators();
 buildLayers(m_mapData->stairs);
  // Sources mounted inside a cargo cab travel with it. The cab draws its own
  // ceiling panel/emergency housing, so do not suspend a second fitting in it.
  if(m_cargoLift.upper>m_cargoLift.lower)for(auto&l:m_lights)
   if(insideCargoLift(l.position.x,l.position.y)&&l.z>m_cargoLift.lower+.1f&&l.z<=m_cargoLift.lower+2.4f){l.cargoLift=true;l.mount=WorldLightMount::Bare;l.shadows=false;}
 // Keep recessed sources below their own opaque housing, including custom fittings.
 for(auto&l:m_lights)if(l.mount==WorldLightMount::Ceiling&&l.fitting>=0){float mount=clearanceAbove(l.position.x,l.position.y,l.z);l.z=std::min(l.z,mount-l.fittingHeight-.06f);}
 if(hasLift())refreshReactorTerminals();
 // Outdoor terrain skies own a world-space Surface Nets heightfield so the
 // facility and NPCs sit on dirt/rock instead of a flat authored slab.
 if(outdoors()&&m_mapData->definition.land&&terrainSkybox(m_mapData->skybox)){
  m_exclusionTerrain=true;m_internalWallHeight=2.8f;buildTerrain();settleExclusionFacilityOnTerrain();
 }
 const bool footed=!m_mapData->footings.empty();if(footed)buildFootings();
 if(splitFinishes()||footed)indexStructureCells();
 // After the land has had its say about how high things stand.
 for(const auto&[at,base]:hung){auto& s=m_clutterSpawns[at];s.z=floorHeight(s.position.x,s.position.y)+base;}
 stockMachinery();raiseMachinery();
 m_ladders.clear();for(const auto& p:m_mapData->primitives)if(p.kind=="ladder"&&p.count&&p.first<m_structures.size()){
  const auto size=prim::resolve(p.kind,p.w,p.d,p.h);const auto [fx,fy]=prim::forward(p.facing);const auto& rail=m_structures[p.first];
  m_ladders.push_back({{p.x,p.y},{fx,fy},size.w*.5f,size.d,rail.bottom,rail.top});}
}
const AuthoredZone* World::airlessZone(float x,float y,float z)const{
 if(m_mapData)for(const auto& a:m_mapData->zones)if(a.airless&&x>=a.x1&&x<a.x2&&y>=a.y1&&y<a.y2&&z>=a.bottom&&z<a.top)return &a;
 return nullptr;
}

World::World(int level,WorldId id):m_worldId(id) {
 if(worldChunkCount(id)<=0)throw std::invalid_argument("Custom worlds require authored map data");
 m_level=std::clamp(level,0,worldChunkCount(m_worldId)-1);
 // A campaign override (campaign-overrides/NN.rmc) stands in for the C++ map.
 if(campaign())if(auto map=campaignMapResolved(m_level)){loadAuthoredMap(std::move(map));return;}
 buildPopulation();
 if(horrorMode()){
  const char* regionNames[]={
   "Ashfall / west approach","Ashfall / ridge road","Ashfall / dry interchange","Ashfall / east escarpment",
   "Ashfall / motel flats","Ashfall / relay crossroads","Ashfall / scrap basin","Ashfall / utility mesa",
   "Ashfall / south wash","Ashfall / dead subdivision","Ashfall / breaker yard","Ashfall / evacuation edge",
   "Ashfall Coast / north headland","Ashfall Coast / tidal shelf","Ashfall Coast / south bluffs"};
  auto rows=ashfallRegion(m_level);
  m_layers={{regionNames[m_level],0,0,rows}};
  int col=m_level>=12?4:m_level%4,row=m_level>=12?m_level-12:m_level/4;
  m_openWestBoundary=col>0;m_openEastBoundary=col<4;
  m_openNorthBoundary=row>0;m_openSouthBoundary=row<2;
  m_internalWallHeight=2.8f;
  buildTerrain();
  if(coast()){
   // One ocean record drives water physics and the visible sea; the terrain
   // mesh continues several metres beneath it for a proper shallow shelf.
   m_waterVolumes.push_back({0,0,24,24,-9.f,-.45f});
   buildLayers({});return;
  }

  constexpr Vec2 pads[]={{7,7},{15,8},{8,16},{16,9},{8,14},{16,16},{7,7},{16,15},{8,8},{16,10},{8,15},{16,8}};
  auto pad=pads[m_level];
  float base=floorHeight(pad.x,pad.y);
  auto junkShack=[&](float cx,float cy,float width,float depth,float height,int material,int variant){
   float x0=cx-width*.5f,x1=cx+width*.5f,y0=cy-depth*.5f,y1=cy+depth*.5f,t=.16f,door=.62f;
   m_structures.push_back({x0,y1-t,x1,y1,base,base+height,false,material});
   m_structures.push_back({x0,y0,x0+t,y1,base,base+height,false,material});
   if(variant!=2)m_structures.push_back({x1-t,y0,x1,y1,base,base+height*(variant?0.72f:1.f),false,material});
   m_structures.push_back({x0,y0,cx-door,y0+t,base,base+height,false,material});
   m_structures.push_back({cx+door,y0,x1,y0+t,base,base+height,false,material});
   if(variant==0)m_structures.push_back({x0+t,y0+t,cx-.15f,y1-t,base+height,base+height+.12f,false,2});
   if(variant==1)m_structures.push_back({cx+.25f,y0+t,x1-t,y1-t,base+height*.82f,base+height*.94f,false,2});
  };
  auto junkWall=[&](float x,float y,float length,bool alongY){
   if(alongY)m_structures.push_back({x-.10f,y,x+.10f,y+length,base,base+1.55f,false,3});
   else m_structures.push_back({x,y-.10f,x+length,y+.10f,base,base+1.55f,false,3});
  };

  switch(m_level){
   case 0:
    junkShack(pad.x,pad.y,5.6f,4.6f,2.35f,3,1);
    m_props.push_back({1,{pad.x+2.8f,pad.y+1.2f},1.1f,1.9f,kPi*.5f,{.30f,.95f},0});
    m_fixtures.push_back({8,{pad.x-2.35f,pad.y+.4f},.65f,.7f,.20f,1.f,kPi*.5f,true});
    break;
   case 1:
    junkWall(pad.x-2.5f,pad.y+1.8f,5.f,false);
    m_fixtures.push_back({6,{pad.x+1.3f,pad.y-.6f},0,1.8f,.55f,.95f,.25f,true});
    break;
   case 2:
    junkShack(pad.x,pad.y,6.2f,5.2f,2.5f,3,2);
    m_props.push_back({0,{pad.x-2.8f,pad.y+2.6f},1.35f,2.2f,.2f,{1.1f,.66f},0});
    break;
   case 3:
    junkWall(pad.x-3.f,pad.y,6.f,false);
    junkWall(pad.x+1.8f,pad.y-2.2f,4.4f,true);
    break;
   case 4:
    junkShack(pad.x,pad.y,5.2f,4.4f,2.2f,2,0);
    m_fixtures.push_back({7,{pad.x+1.9f,pad.y},0,1.7f,.5f,1.8f,kPi*.5f,true});
    break;
   case 5:
    junkShack(pad.x,pad.y,6.0f,5.2f,2.45f,3,0);
    m_props.push_back({0,{pad.x+3.4f,pad.y-1.4f},1.45f,2.35f,kPi*.5f,{1.15f,.7f},0});
    m_fixtures.push_back({8,{pad.x-2.55f,pad.y+.8f},.7f,.7f,.20f,1.f,kPi*.5f,true});
    break;
   case 6:
    junkWall(pad.x-2.6f,pad.y-2.f,5.2f,false);
    junkWall(pad.x-2.6f,pad.y-2.f,4.f,true);
    m_props.push_back({2,{pad.x+2.2f,pad.y+1.5f},.35f,3.5f,.4f,{1.7f,.18f},0});
    break;
   case 7:
    junkShack(pad.x,pad.y,5.8f,5.f,2.5f,2,1);
    m_fixtures.push_back({6,{pad.x-2.6f,pad.y+2.2f},0,1.7f,.55f,.95f,kPi*.5f,true});
    break;
   case 8:
    m_props.push_back({1,{pad.x+1.8f,pad.y},1.05f,1.8f,.7f,{.28f,.9f},0});
    break;
   case 9:
    junkShack(pad.x,pad.y,6.4f,4.8f,2.3f,3,2);
    junkWall(pad.x-3.5f,pad.y+2.9f,4.5f,false);
    break;
   case 10:
    junkWall(pad.x-3.f,pad.y-2.7f,6.f,false);
    junkWall(pad.x-3.f,pad.y+2.7f,6.f,false);
    m_fixtures.push_back({6,{pad.x,pad.y},0,2.2f,.7f,1.15f,.35f,true});
    m_props.push_back({0,{pad.x+3.1f,pad.y+.8f},1.35f,2.2f,kPi*.5f,{1.1f,.66f},0});
    break;
   case 11:
    junkShack(pad.x,pad.y,7.2f,5.8f,2.65f,3,0);
    junkWall(pad.x-4.f,pad.y+3.4f,8.f,false);
    m_fixtures.push_back({7,{pad.x+3.2f,pad.y+1.5f},0,1.8f,.5f,1.8f,kPi*.5f,true});
    break;
  }

  const auto wallCount=m_structures.size();
  for(size_t i=0;i<wallCount;++i){const auto wall=m_structures[i];if(std::fabs(wall.bottom-base)>.01f)continue;
   float bottom=base;
   for(float x=wall.x1;x<=wall.x2+.001f;x+=.2f)for(float y=wall.y1;y<=wall.y2+.001f;y+=.2f)
    bottom=std::min(bottom,floorHeight(x,y)-.12f);
   if(bottom<base-.02f)m_structures.push_back({wall.x1,wall.y1,wall.x2,wall.y2,bottom,base,false,3});
  }
  const char* relayLines[]={
   "WEST APPROACH / NO CIVIL TRAFFIC.","RIDGE ROAD / POWER LINES DOWN.","DRY INTERCHANGE / EAST ROUTE OPEN.","EAST ESCARPMENT / LONG RANGE VISIBILITY.",
   "MOTEL FLATS / STRUCTURES UNSAFE.","RELAY CROSSROADS / GRID INTERMITTENT.","SCRAP BASIN / SALVAGE SCATTERED.","UTILITY MESA / SUBSTATION DEAD.",
   "SOUTH WASH / FLASH FLOOD CHANNEL.","DEAD SUBDIVISION / NO RESPONSE.","BREAKER YARD / HIGH VOLTAGE ISOLATED.","EVACUATION EDGE / OUTER GATE LOST."};
  if(m_level==0||m_level==5||m_level==11)
   m_terminals={{{pad.x,pad.y-1.6f},"ASHFALL FIELD RELAY",relayLines[m_level],"96 X 72 M SURFACE GRID / LOCAL LINK.",0,false}};
  buildLayers({});return;
 }
 throw std::runtime_error("No builder for campaign map "+std::to_string(m_level));
}
void World::buildLights(int startX,int startY){
 for(int y=startY;y<Height-1;y+=4)for(int x=startX;x<Width-1;x+=5)if(tile(x,y)!='#')
  for(const auto&span:spansAt(x,y))if(span.ceiling-span.floor>1.8f)m_lights.push_back({{x+.5f,y+.35f},span.ceiling-.15f});
}
std::size_t World::terrainSampleIndex(int sx,int sy,int sz)const{
 return size_t((sz*TerrainSamplesY+sy)*TerrainSamplesX+sx);
}
void World::buildTerrainBounds(){
 m_terrainRevision=nextTerrainRevision.fetch_add(1,std::memory_order_relaxed);
 m_terrainTops.assign(size_t(TerrainSamplesX)*TerrainSamplesY,255);
 for(int z=0;z<TerrainSamplesZ;++z)for(int y=0;y<TerrainSamplesY;++y)for(int x=0;x<TerrainSamplesX;++x)
  if(m_terrainDensity[terrainSampleIndex(x,y,z)]>0)m_terrainTops[size_t(y*TerrainSamplesX+x)]=static_cast<std::uint8_t>(z);
}
int World::groundKind(float worldX,float worldY)const{
 if(!m_exclusionTerrain||!m_mapData||!m_mapData->terrain||m_mapData->terrain->ground.empty())return -1;
 return authoredGroundKind(*m_mapData->terrain,worldX,worldY);
}
Haze World::haze(Vec2 p,float z)const{
 if(m_mapData)for(const auto& zone:m_mapData->zones)if(zone.haze[3]>=0&&p.x>=zone.x1&&p.x<zone.x2&&p.y>=zone.y1&&p.y<zone.y2&&z>=zone.bottom&&z<zone.top)return zone.haze;
 if(definition().haze[3]>=0)return definition().haze;
 if(outdoors()&&std::string_view(skyboxId())=="brutal_wasteland")return coast()?Haze{.62f,.74f,.85f,.006f}:Haze{.39f,.39f,.40f,.012f};
 // A catalog sky with its own air (make_skies.py's: night, storm, dawn...) hazes the land to match it.
 if(outdoors())if(const auto* sky=findSkybox(skyboxId());sky&&sky->hazeDensity>=0)return {sky->hazeR,sky->hazeG,sky->hazeB,sky->hazeDensity};
 return outdoors()?Haze{.43f,.52f,.62f,.010f}:Haze{.11f,.15f,.18f,.008f};
}
// The only way to swap a loaded map's record. Tile rows, layer names and terminal text are views into it, and settling a map
// onto the land used to re-point the terminals and forget the rows. If nobody else held the old record (any map with a
// window wall, a breach or an override plays its own copy) the rows read freed memory, and whatever bytes were lying there
// spelled walls and barrels in a field. A different field every time. Enjoy.
void World::adoptMapData(std::shared_ptr<const AuthoredMapData> data){
 const auto old=std::exchange(m_mapData,std::move(data)); // held to the end: the old text is what we compare against
 for(size_t i=0;i<m_layers.size()&&i<m_mapData->layers.size();++i){const auto& source=m_mapData->layers[i];
  m_layers[i].name=source.name;for(size_t row=0;row<source.rows.size();++row)m_layers[i].rows[row]=source.rows[row];}
 // A line the game has since rewritten (the reactor's) points at its own text, so it is left alone.
 for(size_t i=0;old&&i<m_terminals.size()&&i<old->terminals.size()&&i<m_mapData->terminals.size();++i){
  auto& t=m_terminals[i];const auto& was=old->terminals[i];const auto& now=m_mapData->terminals[i];
  auto point=[](const char*& text,const std::string& a,const std::string& b){if(text==a.c_str())text=b.c_str();};
  point(t.title,was.title,now.title);point(t.line1,was.line1,now.line1);point(t.line2,was.line2,now.line2);point(t.prompt,was.prompt,now.prompt);point(t.info,was.info,now.info);t.z=now.z;}
}
void World::setSkybox(std::string id){
 if(!m_mapData||m_mapData->skybox==id)return;
 auto data=std::make_shared<AuthoredMapData>(*m_mapData);
 data->skybox=std::move(id);
 adoptMapData(std::move(data));
}
void World::buildTerrain(){
 m_terrain.clear();
 const size_t samples=size_t(TerrainSamplesX)*TerrainSamplesY*TerrainSamplesZ;
 m_terrainDensity.assign(samples,0);m_terrainMaterial.assign(samples,0);
 const auto origin=definition().origin;
 // The land's top is the same all the way down a column. This used to ask again for every metre of depth, three times:
 // forty seconds of noise to load the biggest map.
 const TerrainShape* authored=m_exclusionTerrain&&m_mapData?m_mapData->terrain.get():nullptr;
 m_terrainCuts.clear();
 if(authored)for(TerrainCut k:authored->cuts){k.x1-=origin.x;k.x2-=origin.x;k.y1-=origin.y;k.y2-=origin.y;if(k.x2>-3&&k.x1<Width+3&&k.y2>-3&&k.y1<Height+3)m_terrainCuts.push_back(k);}
 std::vector<float> walked;   // fine land: where each column is walked
 if(authored&&authored->fine)for(int sy=0;sy<TerrainSamplesY;++sy)for(int sx=0;sx<TerrainSamplesX;++sx)walked.push_back(terrainFineWalked(*authored,int(origin.x)+sx-TerrainBorder,int(origin.y)+sy-TerrainBorder));
 std::vector<int> tops;constexpr int topsX=TerrainSamplesX+1;auto topAt=[&](int sx,int sy){return tops[size_t(sy)*topsX+size_t(sx)];};
 if(m_exclusionTerrain&&m_mapData&&m_mapData->terrain){tops.reserve(size_t(topsX)*(TerrainSamplesY+1));
  for(int sy=0;sy<=TerrainSamplesY;++sy)for(int sx=0;sx<topsX;++sx)
   tops.push_back(authoredTerrainTop(*m_mapData->terrain,int(origin.x)+sx-TerrainBorder,int(origin.y)+sy-TerrainBorder));}
 for(int sz=0;sz<TerrainSamplesZ;++sz)for(int sy=0;sy<TerrainSamplesY;++sy)for(int sx=0;sx<TerrainSamplesX;++sx){
  int lx=sx-TerrainBorder,ly=sy-TerrainBorder,z=TerrainMinZ-1+sz;
  int wx=int(origin.x)+lx,wy=int(origin.y)+ly;
  bool solid;std::uint8_t material;
  if(m_exclusionTerrain&&m_mapData&&m_mapData->terrain){
   // Authored campaign terrain: soil on top, rock beneath and on the high,
   // steep ground where the surface breaks away from its neighbours.
   const auto& shape=*m_mapData->terrain;int top=topAt(sx,sy);
   int relief=std::max(std::abs(topAt(sx+1,sy)-top),std::abs(topAt(sx,sy+1)-top));
   // Painted (zone) terrain keeps its cover on high ground; only sharp relief is rock.
   material=z<top-1||relief>=2||(shape.ground.empty()&&top>=shape.base+shape.amplitude*.7f)?TerrainRock:TerrainSoil;
   // The underground (CAVE records, CaveField.h): the carved field, its changed samples cave rock.
   if(shape.caveVolume&&shape.caveVolume->contains(wx,wy,z)){
    const auto& v=*shape.caveVolume;const auto at=v.at(wx,wy,z);
    m_terrainDensity[terrainSampleIndex(sx,sy,sz)]=v.density[at];
    m_terrainMaterial[terrainSampleIndex(sx,sy,sz)]=v.touched[at]?TerrainCave:terrainPadAt(shape,wx,wy)?TerrainSoil:material;continue;}
   // A footing's pad (TerrainField.h) puts the ground at its exact height; elsewhere the voxel tops.
   if(!shape.flats.empty()&&terrainPadAt(shape,wx,wy)){
    const int density=terrainColumnDensity(shape,wx,wy,z);
    m_terrainDensity[terrainSampleIndex(sx,sy,sz)]=std::int8_t(density);m_terrainMaterial[terrainSampleIndex(sx,sy,sz)]=TerrainSoil;continue;}
   if(!walked.empty()){m_terrainDensity[terrainSampleIndex(sx,sy,sz)]=std::int8_t(terrainFineDensity(walked[size_t(sy)*TerrainSamplesX+size_t(sx)],z));m_terrainMaterial[terrainSampleIndex(sx,sy,sz)]=material;continue;}
   solid=z<=top;
  }else{
   solid=m_exclusionTerrain?authoredExclusionVoxel(wx,wy,z):authoredAshfallVoxel(wx,wy,z);
   material=m_exclusionTerrain?authoredExclusionMaterial(wx,wy,z):authoredAshfallMaterial(wx,wy,z);
  }
  m_terrainDensity[terrainSampleIndex(sx,sy,sz)]=solid?32:-32;
  m_terrainMaterial[terrainSampleIndex(sx,sy,sz)]=material;
 }

 buildTerrainBounds();
 constexpr int corner[8][3]={{0,0,0},{1,0,0},{0,1,0},{1,1,0},{0,0,1},{1,0,1},{0,1,1},{1,1,1}};
 constexpr int edges[12][2]={{0,1},{1,3},{3,2},{2,0},{4,5},{5,7},{7,6},{6,4},{0,4},{1,5},{2,6},{3,7}};
 constexpr int cellsX=TerrainSamplesX-1,cellsY=TerrainSamplesY-1,cellsZ=TerrainSamplesZ-1;
 auto cellSlot=[=](int cx,int cy,int cz){return size_t((cz*cellsY+cy)*cellsX+cx);};
 std::vector<int> cellVertex(size_t(cellsX)*cellsY*cellsZ,-1);
 std::vector<TerrainVertex> vertices;
 std::vector<std::uint8_t> materials;
 vertices.reserve(Width*Height*10);materials.reserve(Width*Height*10);
 // What is drawn is the land with the cuts out of it. The samples themselves keep the land: queries take the cuts off them
 // exactly (terrainDensity), and a sample a metre away is no way to remember where a wall was.
 std::vector<char> missing;if(!m_terrainCuts.empty()){missing.assign(samples,0);
  for(const auto& k:m_terrainCuts)for(int sz=0;sz<TerrainSamplesZ;++sz)for(int sy=0;sy<TerrainSamplesY;++sy)for(int sx=0;sx<TerrainSamplesX;++sx)
   if(k.holds(float(sx-TerrainBorder),float(sy-TerrainBorder),float(TerrainMinZ-1+sz)))missing[terrainSampleIndex(sx,sy,sz)]=1;}
 auto cutAt=[&](int x,int y,int z){return !missing.empty()&&missing[terrainSampleIndex(x+TerrainBorder,y+TerrainBorder,z-(TerrainMinZ-1))]!=0;};
 auto sample=[&](int x,int y,int z){
  if(cutAt(x,y,z))return -1.f;
  int sx=x+TerrainBorder,sy=y+TerrainBorder,sz=z-(TerrainMinZ-1);
  return float(m_terrainDensity[terrainSampleIndex(sx,sy,sz)])/32.f;
 };
 auto sampleMaterial=[&](int x,int y,int z){
  int sx=x+TerrainBorder,sy=y+TerrainBorder,sz=z-(TerrainMinZ-1);
  return m_terrainMaterial[terrainSampleIndex(sx,sy,sz)];
 };
 auto cellIndex=[&](int x,int y,int z)->int{
  if(x<-1||x>Width||y<-1||y>Height||z<TerrainMinZ-1||z>TerrainMaxZ)return -1;
  return cellVertex[cellSlot(x+1,y+1,z-(TerrainMinZ-1))];
 };

 for(int cz=0;cz<cellsZ;++cz)for(int cy=0;cy<cellsY;++cy)for(int cx=0;cx<cellsX;++cx){
  int x=cx-1,y=cy-1,z=TerrainMinZ-1+cz;float d[8];bool positive=false,negative=false;
  for(int i=0;i<8;++i){d[i]=sample(x+corner[i][0],y+corner[i][1],z+corner[i][2]);positive|=d[i]>0;negative|=d[i]<=0;}
  if(!positive||!negative)continue;
  float px=0,py=0,pz=0;int crossings=0;std::uint8_t material=0;float strongest=0;
  for(int i=0;i<8;++i)if(d[i]>strongest){strongest=d[i];material=sampleMaterial(x+corner[i][0],y+corner[i][1],z+corner[i][2]);}
  for(const auto&e:edges){
   int a=e[0],b=e[1];if((d[a]>0)==(d[b]>0))continue;
   float t=d[a]/(d[a]-d[b]);
   px+=x+corner[a][0]+(corner[b][0]-corner[a][0])*t;
   py+=y+corner[a][1]+(corner[b][1]-corner[a][1])*t;
   pz+=z+corner[a][2]+(corner[b][2]-corner[a][2])*t;
   ++crossings;
  }
  if(!crossings)continue;
  float inv=1.f/crossings;px*=inv;py*=inv;pz*=inv;
  // On the edge of a cut the corner goes where the wall is, not somewhere in the middle of the metre it is in.
  if(!missing.empty()){int gone=0;for(int i=0;i<8;++i)if(cutAt(x+corner[i][0],y+corner[i][1],z+corner[i][2]))gone|=1<<i;
   if(gone){float at[3]={px,py,pz},sum[3]={};int count[3]={};bool held[3]={};const int base[3]={x,y,z};
    for(const auto&e:edges){const int a=e[0],b=e[1];if((d[a]>0)==(d[b]>0))continue;const int axis=corner[a][0]!=corner[b][0]?0:corner[a][1]!=corner[b][1]?1:2;
     const bool cutA=gone>>a&1,cutB=gone>>b&1;
     if(cutA==cutB){const float t=d[a]/(d[a]-d[b]);sum[axis]+=base[axis]+corner[a][axis]+(corner[b][axis]-corner[a][axis])*t;++count[axis];continue;}
     for(const auto& k:m_terrainCuts){const int in=cutA?a:b,out=cutA?b:a;if(!k.holds(float(x+corner[in][0]),float(y+corner[in][1]),float(z+corner[in][2])))continue;
      const float lo=axis==0?k.x1:axis==1?k.y1:k.bottom,hi=axis==0?k.x2:axis==1?k.y2:k.top;at[axis]=corner[out][axis]<corner[in][axis]?lo:hi;held[axis]=true;}}
    for(int axis=0;axis<3;++axis)if(!held[axis]&&count[axis])at[axis]=sum[axis]/float(count[axis]);
    px=at[0];py=at[1];pz=at[2];}}
  TerrainVertex v{px,py,pz,(origin.x+px)*.18f,(origin.y+py)*.18f};
  int index=int(vertices.size());vertices.push_back(v);materials.push_back(material);cellVertex[cellSlot(cx,cy,cz)]=index;
 }
 auto emit=[&](int ia,int ib,int ic,int id,float nx,float ny,float nz,std::uint8_t material){
  if(ia<0||ib<0||ic<0||id<0)return;
  auto a=vertices[size_t(ia)],b=vertices[size_t(ib)],c=vertices[size_t(ic)],d=vertices[size_t(id)];
  float ux=b.x-a.x,uy=b.y-a.y,uz=b.z-a.z,vx=c.x-a.x,vy=c.y-a.y,vz=c.z-a.z;
  float cx=uy*vz-uz*vy,cy=uz*vx-ux*vz,cz=ux*vy-uy*vx;
  if(cx*nx+cy*ny+cz*nz>=0){m_terrain.push_back({a,b,c,material});m_terrain.push_back({a,c,d,material});}
  else {m_terrain.push_back({a,d,c,material});m_terrain.push_back({a,c,b,material});}
 };
 for(int z=TerrainMinZ;z<=TerrainMaxZ;++z)for(int y=0;y<Height;++y)for(int x=0;x<Width;++x){
  float a=sample(x,y,z),b=sample(x+1,y,z);if((a>0)!=(b>0)){
   std::uint8_t mat=a>0?sampleMaterial(x,y,z):sampleMaterial(x+1,y,z);if(cutAt(x,y,z)||cutAt(x+1,y,z))mat=TerrainRock;float n=a>0?1.f:-1.f;
   emit(cellIndex(x,y-1,z-1),cellIndex(x,y,z-1),cellIndex(x,y,z),cellIndex(x,y-1,z),n,0,0,mat);
  }
  a=sample(x,y,z);b=sample(x,y+1,z);if((a>0)!=(b>0)){
   std::uint8_t mat=a>0?sampleMaterial(x,y,z):sampleMaterial(x,y+1,z);if(cutAt(x,y,z)||cutAt(x,y+1,z))mat=TerrainRock;float n=a>0?1.f:-1.f;
   emit(cellIndex(x-1,y,z-1),cellIndex(x-1,y,z),cellIndex(x,y,z),cellIndex(x,y,z-1),0,n,0,mat);
  }
  if(z<TerrainMaxZ){a=sample(x,y,z);b=sample(x,y,z+1);if((a>0)!=(b>0)){
   std::uint8_t mat=a>0?sampleMaterial(x,y,z):sampleMaterial(x,y,z+1);if(cutAt(x,y,z)||cutAt(x,y,z+1))mat=TerrainRock;float n=a>0?1.f:-1.f;
   emit(cellIndex(x-1,y-1,z),cellIndex(x,y-1,z),cellIndex(x,y,z),cellIndex(x-1,y,z),0,0,n,mat);
  }}
 }
}
float World::terrainDensity(float x,float y,float z)const{
 if(m_terrainDensity.empty())return -1;
 for(const auto& k:m_terrainCuts)if(k.holds(x,y,z))return -1;
 float sx=std::clamp(x+TerrainBorder,0.f,float(TerrainSamplesX-1));
 float sy=std::clamp(y+TerrainBorder,0.f,float(TerrainSamplesY-1));
 float sz=std::clamp(z-float(TerrainMinZ-1),0.f,float(TerrainSamplesZ-1));
 int x0=std::min(TerrainSamplesX-2,int(std::floor(sx))),y0=std::min(TerrainSamplesY-2,int(std::floor(sy))),z0=std::min(TerrainSamplesZ-2,int(std::floor(sz)));
 int x1=x0+1,y1=y0+1,z1=z0+1;float tx=sx-x0,ty=sy-y0,tz=sz-z0;
 auto d=[&](int ix,int iy,int iz){return float(m_terrainDensity[terrainSampleIndex(ix,iy,iz)])/32.f;};
 auto mix=[](float a,float b,float t){return a+(b-a)*t;};
 float a=mix(d(x0,y0,z0),d(x1,y0,z0),tx),b=mix(d(x0,y1,z0),d(x1,y1,z0),tx);
 float c=mix(d(x0,y0,z1),d(x1,y0,z1),tx),e=mix(d(x0,y1,z1),d(x1,y1,z1),tx);
 return mix(mix(a,b,ty),mix(c,e,ty),tz);
}
namespace {
// One vertical query reuses its exact XY interpolation and density layers.
// The cache lives only on this query's stack: edits, chunks and callers cannot
// observe stale terrain, and concurrent read-only queries never share state.
class TerrainColumn {
 static constexpr int X=World::Width+3,Y=World::Height+3,Z=World::TerrainMaxZ-World::TerrainMinZ+3;static_assert(Z<=64,"ready is one bit a layer");
 const std::vector<std::int8_t>& samples;const std::vector<TerrainCut>* cuts=nullptr;float px=0,py=0;
 int base;float tx,ty;
 float upperAir=std::numeric_limits<float>::infinity();
 mutable std::array<float,Z> layers;
 mutable std::uint64_t ready=0;
 float layer(int z)const{
  auto bit=std::uint64_t{1}<<z;if(ready&bit)return layers[size_t(z)];
  int at=z*X*Y+base;
  auto d=[&](int offset){return float(samples[size_t(at+offset)])/32.f;};
  auto mix=[](float a,float b,float t){return a+(b-a)*t;};
  float a=mix(d(0),d(1),tx),b=mix(d(X),d(X+1),tx);
  float value=mix(a,b,ty);layers[size_t(z)]=value;ready|=bit;return value;
 }
public:
 TerrainColumn(const std::vector<std::int8_t>& data,const std::vector<std::uint8_t>& tops,float x,float y,const std::vector<TerrainCut>& missing):samples(data),px(x),py(y){
  for(const auto& k:missing)if(k.over(x,y)){cuts=&missing;break;}
  float sx=std::clamp(x+1,0.f,float(X-1)),sy=std::clamp(y+1,0.f,float(Y-1));
  int ix=std::min(X-2,int(std::floor(sx))),iy=std::min(Y-2,int(std::floor(sy)));
  base=iy*X+ix;tx=sx-ix;ty=sy-iy;
  if(tops.size()==size_t(X*Y)){int highest=-1;
   for(int offset:{0,1,X,X+1})if(tops[size_t(base+offset)]!=255)highest=std::max(highest,int(tops[size_t(base+offset)]));
   // Tighten the conservative corner bound at this exact XY, using the
   // same interpolated layers as the reference density. Above the highest
   // positive layer the field is linear, so its zero crossing bounds air.
   // A positive final layer remains solid under clamped queries above it.
   if(highest==Z-1&&layer(highest)>0)return;
   while(highest>=0&&layer(highest)<=0)--highest;
   if(highest<0)upperAir=float(World::TerrainMinZ-1);
   else{float solid=layer(highest),air=layer(highest+1);
    upperAir=float(World::TerrainMinZ-1+highest)+solid/(solid-air)+.001f;
   }
  }
 }
 float airTop()const{return upperAir;}
 bool cut()const{return cuts!=nullptr;}   // the ends of a cut fall where they like, so nobody may skip along a metre of it
 float operator()(float z)const{
  if(cuts)for(const auto& k:*cuts)if(k.holds(px,py,z))return -1;
  float sz=std::clamp(z-float(World::TerrainMinZ-1),0.f,float(Z-1));
  int iz=std::min(Z-2,int(std::floor(sz)));float tz=sz-iz;
  float a=layer(iz),b=layer(iz+1);return a+(b-a)*tz;
 }
};
template<class Density> int slabSteps(const Density& density,int steps){if constexpr(requires{density.cut();})if(density.cut())return 1;return steps;}
template<class Density> float terrainFloor(float feet,const Density& density,float airTop=std::numeric_limits<float>::infinity()){
 float high=std::min(feet+.04f,float(World::TerrainMaxZ+1));
 if(high>airTop)high-=std::floor((high-airTop)*8)*.125f;
 float highD=density(high);
 while(high-.125f>=World::TerrainMinZ-1){
  // Density is linear between integer Z samples. Skip only samples in
  // that same slab, retaining the original eighth-metre query lattice.
  int steps=slabSteps(density,std::max(1,int((high-std::floor(high))*8)));
  float low=high-steps*.125f,lowD=density(low);
  if(highD<=0&&lowD>0){
   for(float probe=high-.125f;probe>low;probe-=.125f){if(density(probe)>0){low=probe;break;}high=probe;}
   float solid=low,air=high;for(int i=0;i<8;++i){float mid=(solid+air)*.5f;if(density(mid)>0)solid=mid;else air=mid;}return (solid+air)*.5f;
  }
  high=low;highD=lowD;
 }
 return float(World::TerrainMinZ-1);
}
template<class Density> float terrainCeiling(float feet,float limit,const Density& density){
 float low=feet+.03f,lowD=density(low);if(lowD>0)return feet;
 // Only a surface below the hull's top can reject that hull. Keep one
 // full original sample beyond the limit to retain crossing/refinement ties.
 float end=std::min(float(World::TerrainMaxZ+1),limit+.125f);
 while(low+.125f<=end){
  int steps=slabSteps(density,std::max(1,int((std::floor(low)+1-low)*8)));
  steps=std::min(steps,int((end-low)*8));
  // Rounding can pass the loop test with under one sample left to `end`
  // (a 1.78 m hull from some feet): that is the end, not a step of zero.
  if(steps<1)break;
  float high=low+steps*.125f,highD=density(high);
  if(lowD<=0&&highD>0){
   for(float probe=low+.125f;probe<high;probe+=.125f){if(density(probe)>0){high=probe;break;}low=probe;}
   float air=low,solid=high;for(int i=0;i<8;++i){float mid=(air+solid)*.5f;if(density(mid)>0)solid=mid;else air=mid;}return (air+solid)*.5f;
  }
  low=high;lowD=highD;
 }
 return 128.f;
}
}
float World::terrainSurfaceBelow(float x,float y,float feet)const{
 if(m_terrainDensity.empty())return 0;
 return TerrainSurfaceCache::below(m_terrainRevision,x,y,feet,[&]{TerrainColumn density(m_terrainDensity,m_terrainTops,x,y,m_terrainCuts);return terrainFloor(feet,density,density.airTop());});
}
bool World::hasCaves()const{return !m_terrainCuts.empty()||(m_exclusionTerrain&&m_mapData&&m_mapData->terrain&&m_mapData->terrain->caveVolume);}
float World::caveFloor(float x,float y)const{
 const float top=terrainSurfaceBelow(x,y,float(TerrainMaxZ+1));
 if(!hasCaves())return top;
 // Down from the land's top through the rock to the first carved air, then down to its floor.
 for(float z=top-.6f;z>float(TerrainMinZ);z-=.25f)if(terrainDensity(x,y,z)<=0)return terrainSurfaceBelow(x,y,z);
 return top;
}
bool World::underRock(float x,float y,float z)const{
 if(!hasCaves()||x<0||y<0||x>=Width||y>=Height)return false;
 return terrainSurfaceAbove(x,y,z)<float(TerrainMaxZ)+.5f&&terrainSurfaceBelow(x,y,float(TerrainMaxZ+1))>z+.5f;
}
float World::terrainSurfaceAbove(float x,float y,float feet)const{
 if(m_terrainDensity.empty())return 128.f;
 TerrainColumn density(m_terrainDensity,m_terrainTops,x,y,m_terrainCuts);
 if(feet+.03f>=density.airTop())return 128.f;
 return terrainCeiling(feet,128.f,density);
}
ImpactMaterial World::impactMaterial(Point3 point,Point3 normal)const{
 using M=ImpactMaterial;
 auto finish=[](int surface,M legacy){switch(surface){case SurfaceConcrete:case SurfaceBrick:return M::Concrete;case SurfacePressure:case SurfaceLabPanel:case SurfaceCorrugated:return M::Metal;case SurfaceClinicTile:return M::Tile;case SurfaceRock:case SurfaceStone:return M::Rock;case SurfaceMineTimber:return M::Wood;case SurfaceOfficePlaster:case SurfacePaintedTeal:case SurfacePaintedGreen:case SurfacePaintedMaroon:return M::Plaster;default:return legacy;}};
 for(const auto& d:m_doors)if((d.leaf==3||d.leaf==4||d.boards)&&!d.broken){const Vec2 c=d.centre();const float sill=floorHeight(c.x,c.y)+d.z;if(std::fabs(normal.z)<.5f&&d.onLeaf(point,sill,d.open,d.boards?.08f:.02f)){
   if(d.leaf==3||d.boardAt(point.z-sill)>=0)return M::Wood;if(d.leaf==4&&!d.glassOut&&d.paneAt(point.z-sill))return M::Glass;}}
 // The smallest built thing the point lies on.
 const Structure* struck=nullptr;float least=1e30f;const float skin=.035f;
 for(const auto&s:m_structures){if(point.x<s.x1-skin||point.x>s.x2+skin||point.y<s.y1-skin||point.y>s.y2+skin||point.z<s.bottom-skin||point.z>s.top+skin)continue;float volume=(s.x2-s.x1)*(s.y2-s.y1)*(s.top-s.bottom);if(volume<least){least=volume;struck=&s;}}
 if(struck)switch(struck->material){
  case 2:case 7:case 8:case 11:case 12:case 13:case 18:case 19:case 20:case 28:case 29:return M::Metal;
  case 9:case 17:case 35:return M::Glass;
  case 10:case 32:return M::Wood;
  case 25:case 26:case 33:case 34:return M::Rock;
  case 24:case 27:return M::Tile;
  case 21:case 22:case 36:case 37:case 38:return M::Plaster;
  case 23:case 39:return M::Fabric;
  case 3:return finish(wallSurface(),M::Concrete);
  default:return M::Concrete;}
 if(normal.z>.5f){
  if(outdoors()){const auto o=definition().origin;return groundKind(point.x+o.x,point.y+o.y)==GroundGravel?M::Rock:M::Dirt;}
  if(metalFloor(int(std::floor(point.x)),int(std::floor(point.y))))return M::Metal;
  return finish(floorSurface(),M::Concrete);}
 if(normal.z<-.5f)return finish(ceilingSurface(),M::Concrete);
 return finish(wallSurface(),M::Concrete);
}
namespace {
// How far to the nearest bank along one edge, when other water comes up to that edge for part of its length.
float openEdge(float off,float t,float lo,float hi,const std::vector<std::pair<float,float>>& open){
 float left=t,right=t;bool in=false;
 for(const auto& [a,b]:open)if(a<=t&&b>=t){in=true;left=std::min(left,a);right=std::max(right,b);}
 if(!in)return off;
 for(bool grew=true;grew;){grew=false;for(const auto& [a,b]:open)if(a<=right+1e-3f&&b>=left-1e-3f&&(a<left||b>right)){left=std::min(left,a);right=std::max(right,b);grew=true;}}
 float along=1e9f;if(left>lo+1e-3f)along=t-left;if(right<hi-1e-3f)along=std::min(along,right-t);
 return along>1e8f?1e9f:std::sqrt(off*off+along*along);
}
}
float World::shoreOf(const WaterVolume& w,float x,float y)const{
 float nearest=1e9f;
 for(int side=0;side<4;++side){const bool across=side<2;const float edge=side==0?w.x1:side==1?w.x2:side==2?w.y1:w.y2,off=std::fabs((across?x:y)-edge);if(off>=.85f)continue;
  std::vector<std::pair<float,float>> open;
  for(const auto& o:m_waterVolumes){if(&o==&w||o.tank||std::fabs(o.surface-w.surface)>.05f)continue;const float a=across?o.x1:o.y1,b=across?o.x2:o.y2;
   if(edge<a-.02f||edge>b+.02f||(side%2?b<edge+.05f:a>edge-.05f))continue;   // it has to carry on past the edge
   open.push_back({across?o.y1:o.x1,across?o.y2:o.x2});}
  nearest=std::min(nearest,openEdge(off,across?y:x,across?w.y1:w.x1,across?w.y2:w.x2,open));}
 return nearest;
}
float World::floorHeight(float x,float y)const{
 if(!m_footingAreas.empty())if(const auto* a=footingAreaAt(x,y))return a->surface; // a footing's floor (Footing.h)
 if(outdoors())return hasTerrain()?terrainSurfaceBelow(x,y,float(TerrainMaxZ+1)):(m_layers.empty()?0.f:m_layers.front().elevation);
 for(const auto& water:m_waterVolumes)if(!water.tank&&x>=water.x1&&x<water.x2&&y>=water.y1&&y<water.y2){
  float shore=std::min({x-water.x1,water.x2-x,y-water.y1,water.y2-y});
  // Where the water goes on into the next box of it there is no shore, only the box's edge. Without this a river has
  // a weir up to the bank at every bend, and everything that floats down it stops there for good.
  if(shore<.85f&&m_waterVolumes.size()>1)shore=shoreOf(water,x,y);
  float bank=m_layers.empty()?-9.f:m_layers.front().elevation;
  return bank+(water.bed-bank)*std::clamp(shore/.85f,0.f,1.f);
 }
 if(m_mapData)return m_layers.empty()?definition().spawnHeight:m_layers.front().elevation;
 return -9.f; // Coolant Return
}
float World::waterSurface(float x,float y)const{
 for(const auto& water:m_waterVolumes)if(x>=water.x1&&x<water.x2&&y>=water.y1&&y<water.y2)return water.surface;
 return -1000.f;
}
float World::waterSurface(float x,float y,float z)const{
 const auto* water=waterAt(x,y,z);float surface=water?water->surface:-1000.f;if(m_dryRooms.empty()||surface<-999.f)return surface;
 for(const auto& r:m_dryRooms)if(!r.gone()&&r.holds(x,y,z))return r.fill>0?std::min(surface,r.level()):-1000.f;
 for(const auto& r:m_dryRooms)if(!r.gone()&&z<r.bottom&&r.over(x,y))surface=std::min(surface,r.level());
 return surface;
}
float World::ceilingHeight(float x,float y)const{
 if(outdoors())return 128.f;
 if(m_mapData)return definition().ceiling;
 return -5.6f; // Coolant Return
}
void World::buildCollisionCandidates()const{
 m_fixtureRotation.clear();m_thinFixtures.clear();
 m_collisionCells={};m_collisionAll={};for(auto&cells:m_collisionCells)cells.resize(Width*Height);
 auto add=[&](int kind,size_t index,float x1,float y1,float x2,float y2){
  m_collisionAll[kind].push_back(index);
  for(int y=std::max(0,int(std::floor(y1-.001f)));y<=std::min(Height-1,int(std::floor(y2+.001f)));++y)
   for(int x=std::max(0,int(std::floor(x1-.001f)));x<=std::min(Width-1,int(std::floor(x2+.001f)));++x)m_collisionCells[kind][y*Width+x].push_back(index);
 };
 for(size_t i=0;i<m_fixtures.size();++i){
  const auto& f=m_fixtures[i];float cosine=std::cos(f.yaw),sine=std::sin(f.yaw);
  if(f.solid&&std::min(f.width,f.depth)*f.core<.2f)m_thinFixtures.push_back(m_fixtureRotation.size());
  m_fixtureRotation.push_back({cosine,sine});float c=std::fabs(cosine),s=std::fabs(sine);
  float hx=(f.width*c+f.depth*s)*.5f,hy=(f.width*s+f.depth*c)*.5f;
  // solid expands each local fixture axis by .2, including rotated corners.
  hx=std::max(hx,(f.width*f.core*.5f+.2f)*c+(f.depth*f.core*.5f+.2f)*s);
  hy=std::max(hy,(f.width*f.core*.5f+.2f)*s+(f.depth*f.core*.5f+.2f)*c);
  add(0,i,f.position.x-hx,f.position.y-hy,f.position.x+hx,f.position.y+hy);
  // wallSpaceFree tests only the query's axes. Preserve its conservative
  // projected-rectangle hits, which can extend beyond the rotated footprint.
  float radius=(f.width+f.depth)*.5f;
  add(3,i,f.position.x-radius,f.position.y-radius,f.position.x+radius,f.position.y+radius);
 }
 for(size_t i=0;i<m_props.size();++i){const auto&p=m_props[i];add(1,i,p.position.x-p.halfSize.x-.2f,p.position.y-p.halfSize.y-.2f,p.position.x+p.halfSize.x+.2f,p.position.y+p.halfSize.y+.2f);}
 for(size_t i=0;i<m_terminals.size();++i){const auto&t=m_terminals[i];
  // Lift-control consoles can travel without changing the terminal count.
  // Include them in every cell; the original exact tests still decide hits.
  if(t.control){add(2,i,0,0,Width,Height);continue;}
  // solid uses the terminal integer cell even for paper on a wall.
  bool desk=benchTerminal(*this,t);
  float cx=float(int(t.position.x)),cy=float(int(t.position.y));
  add(2,i,std::min(t.position.x-(desk?.48f:.27f),cx<=0?cx-1:cx),std::min(t.position.y-(desk?.36f:.18f),cy<=0?cy-1:cy),std::max(t.position.x+(desk?.42f:.27f),cx>=0?cx+1:cx),std::max(t.position.y+(desk?.36f:.18f),cy>=0?cy+1:cy));
 }
}
std::span<const size_t> World::collisionCandidates(int kind,float x,float y)const{
 if(m_collisionCells[0].empty()||m_collisionAll[0].size()!=m_fixtures.size()||m_collisionAll[1].size()!=m_props.size()||m_collisionAll[2].size()!=m_terminals.size())buildCollisionCandidates();
 int ix=int(std::floor(x)),iy=int(std::floor(y));
 if(!m_collisionCandidatesEnabled||ix<0||iy<0||ix>=Width||iy>=Height)return m_collisionAll[kind];
 return m_collisionCells[kind][iy*Width+ix];
}
bool World::insideFixtureCandidate(size_t index,float x,float y,float margin)const{
 const auto& f=m_fixtures[index];if(!m_collisionCandidatesEnabled)return insideFixture(f,x,y,margin);const auto& rotation=m_fixtureRotation[index];
 float dx=x-f.position.x,dy=y-f.position.y,c=rotation.x,s=rotation.y;
 return std::fabs(dx*c-dy*s)<f.width*f.core*.5f+margin&&std::fabs(dx*s+dy*c)<f.depth*f.core*.5f+margin;
}
std::span<const size_t> World::wallCandidates(Vec2 center,Vec2 along,float width,std::vector<size_t>& scratch)const{
 auto all=collisionCandidates(3,-1,-1);
 // The exact test uses the supplied basis without normalizing it.
 float norm=dot(along,along);if(!(norm>0))return all;
 Vec2 normal{-along.y,along.x};float tangent=width*.5f+.02f;
 float hx=(std::fabs(along.x)*tangent+std::fabs(normal.x)*.06f)/norm;
 float hy=(std::fabs(along.y)*tangent+std::fabs(normal.y)*.06f)/norm;
 float x1=center.x-hx,y1=center.y-hy,x2=center.x+hx,y2=center.y+hy;
 if(!m_collisionCandidatesEnabled||x1<0||y1<0||x2>=Width||y2>=Height)return all;
 scratch.clear();for(int y=int(std::floor(y1));y<=int(std::floor(y2));++y)for(int x=int(std::floor(x1));x<=int(std::floor(x2));++x){const auto& cell=m_collisionCells[3][y*Width+x];scratch.insert(scratch.end(),cell.begin(),cell.end());}
 std::sort(scratch.begin(),scratch.end());scratch.erase(std::unique(scratch.begin(),scratch.end()),scratch.end());return scratch;
}
namespace {
bool collisionVerify(){static const bool enabled=[] {const char* value=std::getenv("RAWMETAL_COLLISION_VERIFY");return value&&std::string_view(value)=="1";}();return enabled;}
struct CollisionVerification {
 std::array<uint64_t,4> queries{},mismatches{};
 ~CollisionVerification(){const char* names[]={"solid","wall_space_free","clearance_above","spans_at"};for(size_t i=0;i<queries.size();++i)if(queries[i])std::fprintf(stderr,"collision_verify %s queries=%llu mismatches=%llu\n",names[i],static_cast<unsigned long long>(queries[i]),static_cast<unsigned long long>(mismatches[i]));}
};
thread_local CollisionVerification collisionVerification;
void verifyCollision(size_t kind,bool equal){++collisionVerification.queries[kind];if(!equal)++collisionVerification.mismatches[kind];}
bool sameFloat(float a,float b){return std::bit_cast<uint32_t>(a)==std::bit_cast<uint32_t>(b);}
bool sameSpans(const std::vector<Span>& a,const std::vector<Span>& b){if(a.size()!=b.size())return false;for(size_t i=0;i<a.size();++i)if(!sameFloat(a[i].floor,b[i].floor)||!sameFloat(a[i].ceiling,b[i].ceiling)||a[i].flags!=b[i].flags)return false;return true;}
}
__declspec(noinline) bool World::testCollisionCandidates(){
 // A map with taped paper builds its grid once and keeps it.
 for(int level:{14,15,58}){World world(level);bool taped=false;for(const auto&t:world.terminals())taped|=t.paper()&&!t.paperOnBench();
  world.fits(12,12,world.floorHeight(12,12),1.f);const auto* cells=world.m_collisionCells[2].data();world.fits(6,6,world.floorHeight(6,6),1.f);
  if(!taped||world.m_collisionAll[2].size()!=world.terminals().size()||world.m_collisionCells[2].data()!=cells)return false;}
 for(int level:{0,1,3,5,6,7,8,9,14,16,20}){World world(level);std::vector<Vec2> samples;
  for(int y=-1;y<=Height;++y)for(int x=-1;x<=Width;++x)samples.push_back({x+.137f,y+.713f});
  for(const auto&f:world.fixtures())for(float u:{-.51f,-.49f,0.f,.49f,.51f})for(float v:{-.51f,-.49f,0.f,.49f,.51f}){float c=std::cos(f.yaw),s=std::sin(f.yaw);samples.push_back({f.position.x+u*f.width*c+v*f.depth*s,f.position.y-u*f.width*s+v*f.depth*c});}
  for(auto p:samples)for(float offset:{-.04f,.02f,.5f,1.5f,3.f})for(bool cavities:{false,true}){
   float feet=world.floorHeight(p.x,p.y)+offset;world.m_collisionCandidatesEnabled=true;bool optimized=world.fits(p.x,p.y,feet,.015f,false,cavities);float support=world.supportHeight(p.x,p.y,false,cavities),below=world.supportBelow(p.x,p.y,feet);
   world.m_collisionCandidatesEnabled=false;bool reference=world.fits(p.x,p.y,feet,.015f,false,cavities);
   if(optimized!=reference||support!=world.supportHeight(p.x,p.y,false,cavities)||below!=world.supportBelow(p.x,p.y,feet))return false;
  }
  world.m_collisionCandidatesEnabled=true;
  uint32_t random=uint32_t(level+1);auto unit=[&]{random=random*1664525u+1013904223u;return float(random>>8)/16777216.f;};
  for(int sample=0;sample<10000;++sample){Vec2 from{unit()*26-1,unit()*26-1},to=from+Vec2{unit()*8-4,unit()*8-4};float feet=world.floorHeight(from.x,from.y)+unit()*3-.1f,height=.3f+unit()*1.8f;
   if(world.structureSegmentClear(from,feet,to,height)!=world.structureSegmentClear(from,feet,to,height,false))return false;
  }
  for(const auto&s:world.structures())for(float offset:{-.2001f,-.1999f,0.f,.1999f,.2001f}){
   Vec2 from{s.x1+offset,(s.y1+s.y2)*.5f},to{s.x2+offset,from.y};float feet=s.bottom+.03f;
   if(world.structureSegmentClear(from,feet,to,1.6f)!=world.structureSegmentClear(from,feet,to,1.6f,false))return false;
  }
 }
 // A short shot trace on a basin map (a spark's step, an arc's reach) asks only what is filed under the
 // cells it crosses: the same fraction and normal as walking every solid.
 for(int level:{47,49,51,52}){World world(level);uint32_t random=uint32_t(level*7+3);auto unit=[&]{random=random*1664525u+1013904223u;return float(random>>8)/16777216.f;};
  for(int sample=0;sample<20000;++sample){Point3 from{unit()*24,unit()*24,0};from.z=world.floorHeight(from.x,from.y)+unit()*2.6f-.2f;Point3 to=from+Point3{unit()*1.8f-.9f,unit()*1.8f-.9f,unit()*1.8f-.9f},fast,slow;
   world.m_collisionCandidatesEnabled=true;const float a=world.shotFraction(from,to,fast);world.m_collisionCandidatesEnabled=false;const float b=world.shotFraction(from,to,slow);world.m_collisionCandidatesEnabled=true;
   if(a!=b||(b<1&&(fast.x!=slow.x||fast.y!=slow.y||fast.z!=slow.z))){std::fprintf(stderr,"shot_fraction_indexed level %d sample %d: %g against %g\n",level,sample,double(a),double(b));return false;}}}
 // Isolated leaf comparison uses the preserved returning signature on both
 // paths. A checksum keeps both timed loops observable under optimisation.
 {
  World racks(19);racks.buildCollisionCandidates();uint64_t checksum=0;
  for(bool indexed:{false,true})for(bool spans:{false,true}){
   auto start=std::chrono::steady_clock::now();
   constexpr int samples=200000;
   for(int i=0;i<samples;++i){int x=(i*17)%Width,y=(i/Width*13)%Height;
    if(spans){auto result=indexed?racks.spansAt(x,y):racks.spansAtReference(x,y);checksum+=result.size();}
    else checksum+=indexed?racks.solidIndexed(x+.5f,y+.5f):racks.solidReference(x+.5f,y+.5f);
   }
   double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/samples;
   std::fprintf(stderr,"racks_leaf %s %s ns_per_query=%.3f checksum=%llu\n",spans?"spans_at":"solid",indexed?"indexed":"reference",ns,static_cast<unsigned long long>(checksum));
  }
 }
 // Every compiled campaign chunk and every Ashfall chunk, at exact eighth-metre
 // positions and seeded jitter. The compiled campaign count is authoritative.
 uint64_t checked=0;
 for(WorldId id:{WorldId::Campaign,WorldId::Ashfall})for(int level=0;level<worldChunkCount(id);++level){
  World world(level,id);uint32_t seed=uint32_t(level+1);auto unit=[&]{seed=seed*1664525u+1013904223u;return float(seed>>8)/16777216.f;};
  world.buildCollisionCandidates();std::vector<Span> optimizedSpans;
  for(float doorState:{0.f,.5f,1.f}){
   for(size_t i=0;i<world.m_doors.size();++i)world.setDoor(int(i),doorState,false);
   for(int iy=0;iy<=Height*8;++iy)for(int ix=0;ix<=Width*8;++ix)for(int jitter=0;jitter<2;++jitter){
    float x=ix*.125f+(jitter?(unit()-.5f)*.125f:0),y=iy*.125f+(jitter?(unit()-.5f)*.125f:0);
    if(world.solidIndexed(x,y)!=world.solidReference(x,y)){std::fprintf(stderr,"solid mismatch %d %d %g %g\n",int(id),level,x,y);return false;}
    // spansAt accepts integer cells; exercise every cell including the border,
    // once per door state, rather than repeating the same integer query 128 times.
    if(!jitter&&ix%8==0&&iy%8==0){world.spansAtIndexed(ix/8,iy/8,optimizedSpans);if(!sameSpans(optimizedSpans,world.spansAtReference(ix/8,iy/8)))return false;}
    float floor=world.floorHeight(x,y);
    for(float offset:{-.04f,.02f,1.5f,3.f}){
     float feet=floor+offset;
     if(!sameFloat(world.clearanceAboveIndexed(x,y,feet),world.clearanceAboveReference(x,y,feet)))return false;
     float angle=unit()*2*kPi;Vec2 along{std::cos(angle),std::sin(angle)};
     if(world.wallSpaceFreeIndexed({x,y},along,1.2f,feet,feet+1.8f)!=world.wallSpaceFreeReference({x,y},along,1.2f,feet,feet+1.8f)){std::fprintf(stderr,"wall mismatch %d %d %g %g\n",int(id),level,x,y);return false;}
     ++checked;
    }
   }
  }
  std::fprintf(stderr,"collision differential world=%d chunk=%d checks=%llu mismatches=0\n",int(id),level,static_cast<unsigned long long>(checked));
 }
 // Compare terrain acceleration against the original fixed-step queries,
 // including synthetic stacked floors/overhangs and fractional starts.
 World terrain(0,WorldId::Ashfall);
 auto reference=[&](float x,float y,float feet,bool above){
  float start=above?feet+.03f:std::min(feet+.04f,float(TerrainMaxZ+1));
  float previous=start,d=terrain.terrainDensity(x,y,start);
  if(above&&d>0)return feet;
  for(float z=start+(above?.125f:-.125f);above?z<=TerrainMaxZ+1:z>=TerrainMinZ-1;z+=above?.125f:-.125f){
   float next=terrain.terrainDensity(x,y,z);
   if(d<=0&&next>0){float air=previous,solid=z;for(int i=0;i<8;++i){float mid=(air+solid)*.5f;if(terrain.terrainDensity(x,y,mid)>0)solid=mid;else air=mid;}return (air+solid)*.5f;}
   previous=z;d=next;
  }
  return above?128.f:float(TerrainMinZ-1);
 };
 for(int shape=0;shape<3;++shape){
  if(shape)for(int z=0;z<TerrainSamplesZ;++z)for(int y=0;y<TerrainSamplesY;++y)for(int x=0;x<TerrainSamplesX;++x){
   int value=shape==1?(((z+x/3+y/4)%7)<3?32:-32):((x*17+y*23+z*13)%65-32);
   terrain.m_terrainDensity[terrain.terrainSampleIndex(x,y,z)]=static_cast<int8_t>(value);
  }
  terrain.buildTerrainBounds();
  for(float x:{-100.f,-.1f,.001f,1.137f,7.51f,12.f,23.999f,24.1f,100.f})for(float y:{.013f,3.71f,12.5f,23.99f}){
   TerrainColumn column(terrain.m_terrainDensity,terrain.m_terrainTops,x,y,terrain.m_terrainCuts);
   float surface=reference(x,y,float(TerrainMaxZ+1),false);
   for(float offset:{-.030f,-.02501f,-.025f,-.02499f,0.f,.030f}){float feet=surface+offset;
    if(terrain.terrainSurfaceBelow(x,y,feet+.03f)!=reference(x,y,feet+.03f,false))return false;
   }
   for(int z=-105;z<=176;++z){float feet=z*.125f+.037f;
    if(column(feet)!=terrain.terrainDensity(x,y,feet))return false;
    if(feet>=column.airTop()&&column(feet)>0)return false;
    float originalFloor=reference(x,y,feet+.03f,false);
    if(feet-.125f>=column.airTop()){
     if(feet<originalFloor-.025f||reference(x,y,feet,true)!=128.f)return false;
     for(float z=feet+.04f;z<feet+5.f;z+=.16f)if(terrain.terrainDensity(x,y,z)>0)return false;
    }
    if(terrain.terrainSurfaceBelow(x,y,feet)!=reference(x,y,feet,false)||terrain.terrainSurfaceAbove(x,y,feet)!=reference(x,y,feet,true))return false;
    float full=reference(x,y,feet,true);
    for(float height:{.01f,.4f,1.1f,1.6f,2.4f,5.f}){
     float bounded=terrainCeiling(feet,feet+height,[&](float probe){return terrain.terrainDensity(x,y,probe);});
     if((feet+height>full+.005f)!=(feet+height>bounded+.005f))return false;
    }
   }
  }
 }
 // Retained height results are exact, copy-safe and invalidated when an
 // immutable density field is rebuilt. A reference query bypasses all memos.
 if(TerrainSurfaceCache::enabled.load(std::memory_order_relaxed)){
  TerrainSurfaceCache::resetStatistics();World original(0,WorldId::Ashfall);
  for(int i=0;i<1000;++i){float x=float(i%31)*.731f-.15f,y=float(i%29)*.811f-.2f,z=float(i%7)-2.037f;
   float cached=original.terrainSurfaceBelow(x,y,z),again=original.terrainSurfaceBelow(x,y,z);
   CollisionQueryBatch reference(&original,false);float full=original.terrainSurfaceBelow(x,y,z);
   if(std::bit_cast<uint32_t>(cached)!=std::bit_cast<uint32_t>(again)||std::bit_cast<uint32_t>(cached)!=std::bit_cast<uint32_t>(full))return false;
  }
  if(TerrainSurfaceCache::statistics().hits<1000)return false;
  float before=original.terrainSurfaceBelow(12,12,13);World copy=original;
  auto hits=TerrainSurfaceCache::statistics().hits;if(copy.terrainSurfaceBelow(12,12,13)!=before||TerrainSurfaceCache::statistics().hits!=hits+1)return false;
  std::fill(copy.m_terrainDensity.begin(),copy.m_terrainDensity.end(),int8_t(-32));copy.buildTerrainBounds();
  if(copy.terrainSurfaceBelow(12,12,13)!=float(TerrainMinZ-1)||original.terrainSurfaceBelow(12,12,13)!=before)return false;
  auto queries=TerrainSurfaceCache::statistics().queries;{CollisionQueryBatch reference(&original,false);original.terrainSurfaceBelow(12,12,13);}
  if(TerrainSurfaceCache::statistics().queries!=queries)return false;
 }
 return true;
}
float World::supportHeight(float x,float y,bool dynamic,bool shelfCavities)const{
 for(auto index:collisionCandidates(0,x,y)){const auto&fixture=m_fixtures[index];if(fixture.solid&&fixture.base<.025f&&insideFixtureCandidate(index,x,y)){
  if(shelfCavities)continue;
  return floorHeight(fixture.position.x,fixture.position.y)+fixture.base+fixture.height;
 }}
 for(auto index:collisionCandidates(1,x,y)){const auto&p=m_props[index];if(p.base<.025f&&std::fabs(x-p.position.x)<p.halfSize.x&&std::fabs(y-p.position.y)<p.halfSize.y)return floorHeight(p.position.x,p.position.y)+p.base+p.height;}
 for(auto index:collisionCandidates(2,x,y)){const auto&terminal=m_terminals[index];if((dynamic||!hasLift()||!terminal.control)&&terminal.z==0&&insideTerminal(*this,terminal,x,y))return floorHeight(terminal.position.x,terminal.position.y)+terminalHeight(*this,terminal,x,y);}
 float floor=floorHeight(x,y);switch(tile(int(std::floor(x)),int(std::floor(y)))){
 case '#':return wallHeight(int(std::floor(x)),int(std::floor(y)));case 'C':return floor+.60f;case 'B':return floor+1.1f;
 case 'T':return floor+2.62f;default:return noLand()?-1000.f:floor;
 }
}
bool World::doorStops(float x,float y,float feet,float height,int what)const{
 perf::count(perf::DoorBlocks);
 for(size_t index=0;index<m_doors.size();++index){const auto&door=m_doors[index];
  if((what&&door.seeThrough())||door.broken)continue;
  float open=m_doorPlan.open&&index<m_doorPlan.open->size()&&(*m_doorPlan.open)[index]?door.maxOpen:door.open;
  if(door.swinging){
   const float width=door.width();
   const Vec2 hinge=door.hinge(),axis=door.leafAxis(open);
   Vec2 delta=Vec2{x,y}-hinge;
   // The round end starts at the pin, not around it. Around it, it stuck out of the far side of the
   // wall by a hand's width, and anyone sliding along that wall past an open door stopped dead on nothing.
   float along=std::clamp(dot(delta,axis),std::min(.15f,width*.5f),width);
   Vec2 nearest=hinge+axis*along;
   if(lengthSq(Vec2{x,y}-nearest)<.15f*.15f){const Vec2 c=door.centre();float base=floorHeight(c.x,c.y)+door.z;
    // Its pane: the eye goes through it, and once it is out so does anything small enough to go between the boards.
    if(door.glazed()&&(what==1||door.glassOut)&&along>Door::GlassStile&&along<width-Door::GlassStile&&door.paneClear(feet-base,feet+height-base))continue;
    if(feet+height>base+.015f&&feet<base+door.swingHeight())return true;
   }
  }else if(door.spans({x,y})&&std::fabs(door.across({x,y})-door.y)<.13f){const Vec2 c=door.centre();float base=floorHeight(c.x,c.y)+door.z;
   const float bottom=base+open*door.liftHeight();if(feet+height>bottom+.015f&&feet<bottom+door.slabHeight())return true;
  }
 }
 return false;
}
// A lamp hangs flush under what is above it: the next slab or roof is its mounting surface, and a plain
// housing hangs from it on rods. A lamp in a freight cab's shaft sits flush (the cab's roof above it is no
// mounting surface, and rods to it would run up through the cab floor). A fitted lamp with more than 1.5 m
// clear above its fitting (a kit set down under open sky, a roofless room) keeps its fitting just over its
// light, and so does a plain housing in a custom map under open sky: hung from the top of the map, 128 m
// up, the lamp seems not to be there. Custom maps hang their lamps as the campaign's authored maps do:
// before, every one of them drew its fitting 13 cm over its light wherever the ceiling was (a kit's tube
// 7 cm under the slab, a clinic lamp 13, a twin tube 18, the glow up inside the fitting).
float World::lampMount(const WorldLight& light)const{
 if(!authored()||insideCargoLift(light.position.x,light.position.y))return light.z+.13f;
 const float above=clearanceAbove(light.position.x,light.position.y,light.z);
 if(light.fitting>=0)return above>light.z+.1f+light.fittingHeight+1.5f?light.z+.1f+light.fittingHeight:above;
 return custom()&&above>light.z+12.f?light.z+.13f:above;
}
float World::clearanceHeight(float x,float y,float feet)const{
 float height=ceilingHeight(x,y);for(auto&door:m_doors)if(door.spans({x,y})&&std::fabs(door.across({x,y})-door.y)<.62f){
  const Vec2 c=door.centre();float header=floorHeight(c.x,c.y)+door.z+door.headFoot();if(feet<header-.05f)height=std::min(height,header);}
 return height;
}
World::DoorHead World::doorHead(const Door& door)const{
 DoorHead head;if(door.swinging)return head;
 const Vec2 c=door.centre();const float base=floorHeight(c.x,c.y)+door.z,roof=ceilingHeight(c.x,c.y),foot=std::min(base+door.headFoot()+.5f,roof);
 head.bottom=head.top=foot;if(roof<=foot+.05f)return head;
 constexpr float Step=.05f,Half=.5f;
 const auto solid=[&](float along,float across,float z){const Vec2 p=door.world(along,door.y+across);return !fits(p.x,p.y,z,.01f,false);};
 float tops[2]{},front=-Half,back=Half;
 for(int side=0;side<2;++side){
  // The wall beside this jamb, just over the frame: the solid nearest the leaf's line, out to the frame's own depth.
  float along=0,at=9;for(float reach:{.1f,.3f}){along=side?door.right+reach:door.left-reach;
   for(float d=0;d<Half&&at>1;d+=.04f)for(float across:{d,-d})if(at>1&&solid(along,across,foot+.04f))at=across;
   if(at<1)break;}
  if(at>1){head.why=side?DoorHead::NoWallRight:DoorHead::NoWallLeft;return head;}   // a door standing free, or at the end of its wall: the frame is all there is
  float lo=at,hi=at;
  const Vec2 p=door.world(along,door.y+at);int owner=-1;
  for(auto i:structureIndices(p.x,p.y)){const auto& s=m_structures[i];if(s.solid&&p.x>=s.x1&&p.x<s.x2&&p.y>=s.y1&&p.y<s.y2&&foot+.04f<s.top&&foot+.05f>s.bottom){owner=int(i);if(s.material!=CollisionProxyMaterial)break;}}
  if(owner>=0){const auto& s=m_structures[size_t(owner)];const float a=door.across({s.x1,s.y1})-door.y,b=door.across({s.x2,s.y2})-door.y;lo=std::min(a,b);hi=std::max(a,b);
   if(head.structure<0&&s.material!=CollisionProxyMaterial&&s.shape==ShapeBox)head.structure=owner;}
  else{while(lo>-Half&&solid(along,lo-.01f,foot+.04f))lo-=.01f;while(hi<Half&&solid(along,hi+.01f,foot+.04f))hi+=.01f;}
  front=std::max(front,lo);back=std::min(back,hi);
  float z=foot+.04f;while(z<roof-.02f&&solid(along,at,z))z+=Step;
  if(z<roof-.02f){float open=z,shut=z-Step;for(int i=0;i<6;++i){const float mid=(open+shut)*.5f;(solid(along,at,mid)?shut:open)=mid;}z=shut;}else z=roof;
  tops[side]=z;
 }
 if(back-front<.02f){head.why=DoorHead::Askew;return head;}   // the two sides are different walls that only pass by each other
 if(front<.04f-Half)front=-Half;if(back>Half-.04f)back=Half;
 // Whatever the mapmaker already built over the door stays theirs, if it fills the wall's whole thickness. A thin
 // panel in a thick wall left a niche over the door: the head goes round it. Fill only what is still open.
 const float top=std::min(tops[0],tops[1]),mid=(door.left+door.right)*.5f,inset=std::min(.04f,(back-front)*.4f);
 const auto filled=[&](float z){return solid(mid,front+inset,z)&&solid(mid,back-inset,z);};
 float z=foot;while(z<top-.02f&&filled(z+.02f))z+=Step;
 if(z>=top-.02f){head.why=DoorHead::Built;return head;}
 float end=z;while(end<top-.02f&&!filled(end+.02f))end+=Step;
 head.bottom=z>foot?std::max(foot,z-Step):foot;head.top=std::min(end,top);if(head.top>top-.06f)head.top=top;
 head.front=front;head.back=back;head.toRoof=head.top>=roof-.02f;
 return head;
}
// How high the wall over a door stops light and shot: as high as it is drawn, no higher.
float World::doorHeadTop(const Door& door)const{
 const Vec2 c=door.centre();const float roof=ceilingHeight(c.x,c.y);if(door.swinging)return roof;
 const DoorHead head=doorHead(door);return head?head.top:std::min(roof,floorHeight(c.x,c.y)+door.z+door.headFoot()+.5f);
}
void World::buildLightOcclusion()const{
 m_hollows.clear();for(const auto& f:m_fixtures)if(f.traits&&f.traits->hollow)m_hollows.push_back({{f.position.x,f.position.y,floorHeight(f.position.x,f.position.y)+f.base+f.height*.5f},{f.width*.5f,f.depth*.5f,f.height*.5f},std::cos(f.yaw),std::sin(f.yaw)});
 m_lightSolids.clear();m_lightNodes.clear();
 auto box=[&](float x1,float y1,float x2,float y2,float bottom,float top){if(x2<=x1||y2<=y1||top<=bottom)return;m_lightSolids.push_back({{(x1+x2)*.5f,(y1+y2)*.5f,(bottom+top)*.5f},{(x2-x1)*.5f,(y2-y1)*.5f,(top-bottom)*.5f}});};
 auto oriented=[&](Vec2 p,float width,float depth,float bottom,float top,float yaw){m_lightSolids.push_back({{p.x,p.y,(bottom+top)*.5f},{width*.5f,depth*.5f,(top-bottom)*.5f},std::cos(yaw),std::sin(yaw)});};
 if(noLand()){}else if(m_mapData||level()>=6)box(0,0,Width,Height,-100,floorHeight(12,12)-.025f);
 else for(int y=0;y<Height*2;++y)for(int x=0;x<Width*2;++x)box(x*.5f,y*.5f,(x+1)*.5f,(y+1)*.5f,-100,floorHeight(x*.5f+.25f,y*.5f+.25f)-.025f);
 // Adjacent ceiling cells at exactly the same height have one solid union.
 // Keep every height boundary and the original one-metre thickness, while
 // avoiding hundreds of redundant BVH leaves in large constant-height halls.
 std::array<float,Width*Height> ceilings{};std::array<bool,Width*Height> covered{};
 for(int y=0;y<Height;++y)for(int x=0;x<Width;++x)ceilings[size_t(y*Width+x)]=ceilingHeight(x+.5f,y+.5f);
 for(int y=0;y<Height;++y)for(int x=0;x<Width;++x){
  if(covered[size_t(y*Width+x)])continue;float ceiling=ceilings[size_t(y*Width+x)];int right=x+1,bottom=y+1;
  while(right<Width&&!covered[size_t(y*Width+right)]&&ceilings[size_t(y*Width+right)]==ceiling)++right;
  while(bottom<Height){bool same=true;for(int column=x;column<right;++column)if(covered[size_t(bottom*Width+column)]||ceilings[size_t(bottom*Width+column)]!=ceiling){same=false;break;}if(!same)break;++bottom;}
  for(int row=y;row<bottom;++row)for(int column=x;column<right;++column)covered[size_t(row*Width+column)]=true;
  box(float(x),float(y),float(right),float(bottom),ceiling,ceiling+1);
 }
 for(int y=0;y<Height;++y)for(int x=0;x<Width;++x){float floor=floorHeight(x+.5f,y+.5f);char t=tile(x,y);
  if(t=='#'||t=='C'||t=='B'||t=='T')box(float(x),float(y),float(x+1),float(y+1),floor,t=='#'?wallHeight(x,y):floor+(t=='C'?.60f:t=='B'?1.1f:2.62f));
 }
 for(const auto&s:m_structures){
  // Glass and painted floor markings do not cast an opaque box shadow.
  if(seeThroughMaterial(s.material)||paintSkin(s)||s.placed)continue;
  // A ramp, column, arch or vault shadows through its collision proxies, not its bounds.
  if(s.shape!=ShapeBox)continue;
  if(!s.rail){box(s.x1,s.y1,s.x2,s.y2,s.bottom,s.top);continue;}
  // Movement uses the whole guardrail envelope; light passes between its bars.
  if(s.top-s.bottom>1.5f){
   if(hasLift()){box(s.x1,s.y1,s.x2,s.y2,s.bottom,s.bottom+.16f);box(s.x1,s.y1,s.x2,s.y2,s.bottom+.92f,s.bottom+.96f);
    int bars=std::max(1,int(std::max(s.x2-s.x1,s.y2-s.y1)/.4f));for(int i=1;i<=bars;++i){float t=float(i)/(bars+1),x=s.x1+(s.x2-s.x1)*t,y=s.y1+(s.y2-s.y1)*t;box(x-.012f,y-.012f,x+.012f,y+.012f,s.bottom+.16f,s.top-.07f);}
   }else box(s.x1+.012f,s.y1+.012f,s.x2-.012f,s.y2-.012f,s.bottom+.012f,s.top-.08f);
  }
  box(s.x1,s.y1,s.x2,s.y2,s.top-.07f,s.top);box(s.x1,s.y1,s.x1+.055f,s.y1+.055f,s.bottom,s.top-.07f);box(s.x2-.055f,s.y2-.055f,s.x2,s.y2,s.bottom,s.top-.07f);
 }
 for(const auto& p:m_placements)if(!p.moves())for(const auto& b:p.boxes)if(!b.mesh&&b.lid<0&&(b.structure<0||!seeThroughMaterial(m_structures[size_t(b.structure)].material))&&b.x2>b.x1&&b.y2>b.y1&&b.top>b.bottom){
  const Point3 m=p.now.out(Point3{(b.x1+b.x2)*.5f,(b.y1+b.y2)*.5f,(b.bottom+b.top)*.5f});m_lightSolids.push_back({m,{(b.x2-b.x1)*.5f,(b.y2-b.y1)*.5f,(b.top-b.bottom)*.5f},p.now.c,-p.now.s});}
 for(const auto&f:m_fixtures)if(f.solid){float base=floorHeight(f.position.x,f.position.y)+f.base;
  if(f.model==7){for(float tier:ShelfTiers){float top=base+f.height*tier;oriented(f.position,f.width,f.depth,top-.045f,top,f.yaw);}
   float c=std::cos(f.yaw),s=std::sin(f.yaw);for(float x:{-f.width*.5f+.02f,f.width*.5f-.02f})for(float y:{-f.depth*.5f+.02f,f.depth*.5f-.02f})oriented({f.position.x+x*c+y*s,f.position.y-x*s+y*c},.04f,.04f,base,base+f.height,f.yaw);
  }else if(const auto* rack=openRack(f.model)){for(float t:rack->tiers)oriented(f.position,f.width,f.depth,base+f.height*(t-rack->thick),base+f.height*t,f.yaw);
   const float c=std::cos(f.yaw),s=std::sin(f.yaw);for(float x:{-f.width*.5f+.02f,f.width*.5f-.02f})for(float y:{-f.depth*.5f+.02f,f.depth*.5f-.02f})oriented({f.position.x+x*c+y*s,f.position.y-x*s+y*c},.04f,.04f,base,base+f.height,f.yaw);
  }else if(f.model==19||f.model==18){
   float c=std::cos(f.yaw),s=std::sin(f.yaw),top=f.model==19?base+f.height:base+f.height*.48f;
   oriented(f.position,f.width,f.depth,top-.05f,top,f.yaw);
   for(float x:{-f.width*.5f+.05f,f.width*.5f-.05f})for(float y:{-f.depth*.5f+.05f,f.depth*.5f-.05f})oriented({f.position.x+x*c+y*s,f.position.y-x*s+y*c},.05f,.05f,base,top-.05f,f.yaw);
   if(f.model==18){Vec2 back{f.position.x+(f.depth*.5f-.03f)*s,f.position.y+(f.depth*.5f-.03f)*c};oriented(back,f.width,.05f,top,base+f.height,f.yaw);}
  }else oriented(f.position,f.width,f.depth,base,base+f.height,f.yaw);
 }
 for(const auto&p:m_props){float base=floorHeight(p.position.x,p.position.y)+p.base;box(p.position.x-p.halfSize.x,p.position.y-p.halfSize.y,p.position.x+p.halfSize.x,p.position.y+p.halfSize.y,base,base+p.height);}
 for(const auto&t:m_terminals){if((hasLift()&&t.control)||(t.paper()&&!t.paperOnBench()))continue;float base=floorHeight(t.position.x,t.position.y)+t.z;
  if(benchTerminal(*this,t)&&t.paper())box(t.position.x-.48f,t.position.y-.36f,t.position.x+.42f,t.position.y+.36f,base+.74f,base+.815f);
  else if(benchTerminal(*this,t)){box(t.position.x-.48f,t.position.y-.36f,t.position.x+.42f,t.position.y+.36f,base+.74f,base+.815f);oriented(t.position,.386509f,.53235f,base+.815f,base+1.32005f,t.yaw);}
  else oriented(t.position,.54f,.36f,base,base+.95f,t.yaw);
 }
 for(const auto&d:m_doors){const Vec2 c=d.centre();Vec2 lo,hi;d.box(d.left,d.right,d.y-.10f,d.y+.10f,lo,hi);float base=floorHeight(c.x,c.y)+d.z;box(lo.x,lo.y,hi.x,hi.y,base+d.headFoot(),doorHeadTop(d));}
 auto bounds=[](const LightSolid&s){float hx=std::fabs(s.cosine)*s.half.x+std::fabs(s.sine)*s.half.y,hy=std::fabs(s.sine)*s.half.x+std::fabs(s.cosine)*s.half.y;return std::pair{s.center-Point3{hx,hy,s.half.z},s.center+Point3{hx,hy,s.half.z}};};
 auto build=[&](auto&&self,int begin,int end)->int{int index=int(m_lightNodes.size());LightNode node;node.begin=begin;node.end=end;node.minimum={10000,10000,10000};node.maximum={-10000,-10000,-10000};
  for(int i=begin;i<end;++i){auto [lo,hi]=bounds(m_lightSolids[i]);node.minimum={std::min(node.minimum.x,lo.x),std::min(node.minimum.y,lo.y),std::min(node.minimum.z,lo.z)};node.maximum={std::max(node.maximum.x,hi.x),std::max(node.maximum.y,hi.y),std::max(node.maximum.z,hi.z)};}
  m_lightNodes.push_back(node);if(end-begin<=4)return index;
  auto extent=node.maximum-node.minimum;int axis=extent.x>=extent.y&&extent.x>=extent.z?0:extent.y>=extent.z?1:2;auto coordinate=[&](const LightSolid&s){return axis==0?s.center.x:axis==1?s.center.y:s.center.z;};int middle=(begin+end)/2;
  std::nth_element(m_lightSolids.begin()+begin,m_lightSolids.begin()+middle,m_lightSolids.begin()+end,[&](const auto&a,const auto&b){return coordinate(a)<coordinate(b);});
  int left=self(self,begin,middle),right=self(self,middle,end);m_lightNodes[index].left=left;m_lightNodes[index].right=right;return index;
 };
 if(!m_lightSolids.empty())build(build,0,int(m_lightSolids.size()));
 static std::atomic<std::uint64_t> nextLightSerial{1};
 m_lightSerial=nextLightSerial.fetch_add(1,std::memory_order_relaxed);
}
bool World::inHollow(Point3 p)const{
 if(m_lightNodes.empty())buildLightOcclusion();
 for(const auto& s:m_hollows){const Point3 d=p-s.center;if(std::fabs(d.z)<s.half.z&&std::fabs(d.x*s.cosine-d.y*s.sine)<s.half.x&&std::fabs(d.x*s.sine+d.y*s.cosine)<s.half.y)return true;}
 return false;
}
bool World::lightRayClear(Vec2 a,float az,Vec2 b,float bz)const{
 perf::count(perf::LightRay);
 // Terrain and shaped water beds retain the volumetric reference trace.
 if(outdoors()||!m_waterVolumes.empty())return rayClear(a,az,b,bz,false,false,true);
 if(m_lightNodes.empty())buildLightOcclusion();
 Point3 origin{a.x,a.y,az},delta{b.x-a.x,b.y-a.y,bz-az};
 auto intersects=[](Point3 o,Point3 d,Point3 lo,Point3 hi){float nearT=.0001f,farT=.9999f;
  auto slab=[&](float p,float v,float lower,float upper){if(std::fabs(v)<.000001f)return p>=lower-.00001f&&p<=upper+.00001f;float t1=(lower-p)/v,t2=(upper-p)/v;if(t1>t2)std::swap(t1,t2);nearT=std::max(nearT,t1);farT=std::min(farT,t2);return farT>nearT;};
  return slab(o.x,d.x,lo.x,hi.x)&&slab(o.y,d.y,lo.y,hi.y)&&slab(o.z,d.z,lo.z,hi.z);
 };
 if(m_lightNodes.empty())return true;std::array<int,64> pending{};int count=1;pending[0]=0;
 while(count){const auto&node=m_lightNodes[pending[--count]];if(!intersects(origin,delta,node.minimum,node.maximum))continue;
  if(node.left>=0){pending[count++]=node.left;pending[count++]=node.right;continue;}
  for(int i=node.begin;i<node.end;++i){const auto&s=m_lightSolids[i];auto p=origin-s.center;Point3 local{p.x*s.cosine-p.y*s.sine,p.x*s.sine+p.y*s.cosine,p.z},direction{delta.x*s.cosine-delta.y*s.sine,delta.x*s.sine+delta.y*s.cosine,delta.z};
   if(intersects(local,direction,s.half*-1.f,s.half))return false;
  }
 }return true;
}
// Whatever is on a mover and in the way. Not in the tree above, and the renderer must never hear of it there: it keeps the
// answers, and a wall that had moved on went on throwing its shadow where it used to be.
bool World::movingClear(Point3 from,Point3 delta)const{
 if(m_placedMoving.empty())return true;
 for(size_t i:m_placedMoving){const auto& p=m_placements[i];if(rayBoxFraction(from,delta,{p.x1,p.y1,p.bottom},{p.x2,p.y2,p.top})>=1)continue;
  const Point3 o=p.now.in(from),d{delta.x*p.now.c+delta.y*p.now.s,-delta.x*p.now.s+delta.y*p.now.c,delta.z};
  for(const auto& b:p.boxes)if(!b.mesh&&(b.structure<0||!seeThroughMaterial(m_structures[size_t(b.structure)].material))&&rayBoxFraction(o,d,{b.x1,b.y1,b.bottom},{b.x2,b.y2,b.top})<.9999f)return false;}
 return true;
}
float World::lightRayHit(Point3 a,Point3 b,Point3& normal)const{
 if(m_lightNodes.empty())buildLightOcclusion();
 normal={0,0,0};if(m_lightNodes.empty())return 1.f;
 const Point3 delta=b-a;float best=1.f;
 // Entry fraction of a ray into a box (local frame), or 2 when it misses or starts inside.
 auto enter=[](Point3 o,Point3 d,Point3 lo,Point3 hi,float limit,int& axis,float& side){float nearT=-1e30f,farT=limit;axis=-1;side=0;
  const float p[3]={o.x,o.y,o.z},v[3]={d.x,d.y,d.z},l[3]={lo.x,lo.y,lo.z},h[3]={hi.x,hi.y,hi.z};
  for(int k=0;k<3;++k){if(std::fabs(v[k])<1e-9f){if(p[k]<l[k]||p[k]>h[k])return 2.f;continue;}
   float t1=(l[k]-p[k])/v[k],t2=(h[k]-p[k])/v[k];float s=-1.f;if(t1>t2){std::swap(t1,t2);s=1.f;}
   if(t1>nearT){nearT=t1;axis=k;side=s;}farT=std::min(farT,t2);if(farT<nearT)return 2.f;}
  return nearT>=0.f&&axis>=0?nearT:2.f;};
 std::array<int,64> pending{};int count=1;pending[0]=0;
 while(count){const auto&node=m_lightNodes[pending[--count]];int axis;float side;
  // A node is entered before `best` or the ray starts inside it.
  {bool inside=a.x>=node.minimum.x&&a.y>=node.minimum.y&&a.z>=node.minimum.z&&a.x<=node.maximum.x&&a.y<=node.maximum.y&&a.z<=node.maximum.z;
   if(!inside&&enter(a,delta,node.minimum,node.maximum,best,axis,side)>=best)continue;}
  if(node.left>=0){pending[size_t(count++)]=node.left;pending[size_t(count++)]=node.right;continue;}
  for(int i=node.begin;i<node.end;++i){const auto&s=m_lightSolids[size_t(i)];auto p=a-s.center;
   Point3 local{p.x*s.cosine-p.y*s.sine,p.x*s.sine+p.y*s.cosine,p.z},direction{delta.x*s.cosine-delta.y*s.sine,delta.x*s.sine+delta.y*s.cosine,delta.z};
   float t=enter(local,direction,s.half*-1.f,s.half,best,axis,side);if(t>=best)continue;best=t;
   // The entered face's normal, turned back from the solid's own frame.
   Point3 n{axis==0?side:0.f,axis==1?side:0.f,axis==2?side:0.f};normal={n.x*s.cosine+n.y*s.sine,-n.x*s.sine+n.y*s.cosine,n.z};
  }
 }
 return best;
}
bool World::insideLightSolid(Point3 q)const{
 if(m_lightNodes.empty())buildLightOcclusion();
 if(m_lightNodes.empty())return false;std::array<int,64> pending{};int count=1;pending[0]=0;
 while(count){const auto&node=m_lightNodes[pending[--count]];
  if(q.x<node.minimum.x||q.y<node.minimum.y||q.z<node.minimum.z||q.x>node.maximum.x||q.y>node.maximum.y||q.z>node.maximum.z)continue;
  if(node.left>=0){pending[size_t(count++)]=node.left;pending[size_t(count++)]=node.right;continue;}
  for(int i=node.begin;i<node.end;++i){const auto&s=m_lightSolids[size_t(i)];auto p=q-s.center;Point3 local{p.x*s.cosine-p.y*s.sine,p.x*s.sine+p.y*s.cosine,p.z};
   if(std::fabs(local.x)<s.half.x&&std::fabs(local.y)<s.half.y&&std::fabs(local.z)<s.half.z)return true;}
 }return false;
}
bool World::rayClear(Vec2 a,float az,Vec2 b,float bz,bool doors,bool dynamic,bool shelfCavities,bool sight)const{
 auto delta=b-a;float dz=bz-az;int steps=std::max(1,int(std::ceil(std::sqrt(lengthSq(delta)+dz*dz)/.12f)));
 perf::count(perf::RayClear);perf::count(perf::RayClearSteps,uint64_t(steps-1));
 for(int i=1;i<steps;++i){float t=float(i)/steps;auto p=a+delta*t;float z=az+(bz-az)*t;
  if(!fits(p.x,p.y,z,.015f,dynamic,shelfCavities)|| (doors&&doorBlocks(p.x,p.y,z,.015f,sight)))return false;
 }return true;
}
bool World::curtainBetween(Vec2 a,float az,Vec2 b,float bz)const{
 const auto& all=cloths();
 for(int i=0;i<int(all.size());++i){const auto& c=all[size_t(i)];if(c.kind!=ClothKind::Curtain||(i<64&&(m_curtainsDown>>i&1)))continue;
  const Vec2 r{c.to.x-c.at.x,c.to.y-c.at.y},d=b-a,o{c.at.x-a.x,c.at.y-a.y};const float k=d.x*r.y-d.y*r.x;if(std::fabs(k)<1e-6f)continue;
  const float t=(o.x*r.y-o.y*r.x)/k,u=(o.x*d.y-o.y*d.x)/k;if(t<=0||t>=1||u<0||u>1)continue;
  const float z=az+(bz-az)*t,top=c.at.z+(c.to.z-c.at.z)*u;if(z<=top&&z>=top-(c.drop>0?c.drop:1.6f))return true;}
 return false;}
bool World::navigable(int x,int y,int nx,int ny,float height)const{
 perf::count(perf::Navigable);
 if(solid(nx+.5f,ny+.5f))return false;
 float floor=floorHeight(nx+.5f,ny+.5f);
 return std::fabs(floor-floorHeight(x+.5f,y+.5f))<=.45f&&clearanceHeight(nx+.5f,ny+.5f)-floor>=height&&!doorBlocks(nx+.5f,ny+.5f,floor,height);
}
// A swinging leaf has weight. A hand eases it off the latch, it carries, and it
// is braked short of where it is going so it arrives with a little way on: an
// opening leaf knocks its stop and settles back onto it, a closing one latches
// (a slam when it comes in hard), and one left mid-swing (rest) eases to a halt
// there. Steps of at most 1/120 s, so one long step (a test's updateDoors(2))
// lands where the frames would. Sliding doors keep their steady drive.
static void swingStep(Door& d,float dt){
 constexpr float Top=1.35f,Accel=5.f,Brake=3.f,Arrive=.25f,Rebound=.35f,SlamSpeed=1.15f;
 // What is in its way (jamLo, jamHi) is the end of its swing for now, and it stops there without the bounce.
 const float lo=std::clamp(d.jamLo,0.f,std::max(0.f,d.open)),hi=std::max(std::min(d.maxOpen,d.jamHi),std::min(d.open,d.maxOpen));
 const float target=std::clamp(d.rest>=0?d.rest:d.opening?d.maxOpen:0.f,lo,hi);
 const bool toStop=d.rest<0;
 for(float left=dt;left>1e-6f;){const float h=std::min(left,1.f/120);left-=h;
  if((d.open>=hi&&hi<d.maxOpen&&d.velocity>0)||(d.open<=lo&&lo>0&&d.velocity<0)){d.open=d.velocity>0?hi:lo;if(std::fabs(d.velocity)>.15f)d.hit|=Door::HitStop;d.velocity=0;d.coasting=false;}
  const float gap=target-d.open,distance=std::fabs(gap);
  if(d.coasting){
   // Shoved: no hand on it, it runs on and slows; it bangs off a stop, and comes
   // back under the hand (opening) once it is all but still.
   d.velocity-=std::copysign(std::min(std::fabs(d.velocity),1.4f*h),d.velocity);d.open+=d.velocity*h;
   if(d.open>=d.maxOpen&&d.velocity>0){d.open=d.maxOpen;d.hit|=d.velocity>1.1f?Door::HitSlam:Door::HitStop;d.velocity=-d.velocity*Rebound;}
   if(d.open<=0&&d.velocity<0){d.open=0;d.hit|=d.velocity<-SlamSpeed?Door::HitSlam:Door::HitLatch;d.velocity=0;}
   if(std::fabs(d.velocity)<.08f)d.coasting=false;
   continue;}
  if(distance<.0005f&&std::fabs(d.velocity)<.03f){d.open=target;d.velocity=0;continue;}
  if(d.velocity==0&&distance>.01f)d.hit|=Door::HitStart;
  const float arrive=toStop?Arrive:0.f,want=(gap>0?1.f:-1.f)*std::min(Top,std::sqrt(arrive*arrive+2*Brake*distance));
  const float rate=(std::fabs(want)>std::fabs(d.velocity)&&want*d.velocity>=0)?Accel:Brake*3;
  d.velocity+=std::clamp(want-d.velocity,-rate*h,rate*h);d.open+=d.velocity*h;
  if(d.open>=d.maxOpen&&d.velocity>0){d.open=d.maxOpen;if(d.velocity>.15f)d.hit|=Door::HitStop;d.velocity=d.velocity>.15f?-d.velocity*Rebound:0.f;}
  if(d.open<=0&&d.velocity<0){d.open=0;d.hit|=d.velocity<-SlamSpeed?Door::HitSlam:Door::HitLatch;d.velocity=0;}
 }
}
// (A doorway to the next map belongs to its pair and moves when you use it. One that follows a state has nobody to wait for: it
// stood shut in the picture from next door while its own room had it jammed half open.)
void World::updateDoors(float dt,bool includeTransfers){for(auto&door:m_doors)if(includeTransfers||door.follow||(!door.entry&&!door.transfer)){
 door.knock=std::max(0.f,door.knock-dt);
 if(door.swinging&&!door.entry&&!door.transfer)swingStep(door,dt);
 else if(door.measured){const float to=door.called*door.maxOpen,step=dt*.85f;door.open+=std::clamp(to-door.open,-step,step);}
 else door.open=std::clamp(door.open+(door.opening?1.f:-1.f)*dt*.85f,0.f,door.maxOpen);}}
bool World::openDoor(int index){if(index<0||size_t(index)>=m_doors.size()||(m_doors[index].opening&&m_doors[index].rest<0))return false;m_doors[index].opening=true;m_doors[index].rest=-1;return true;}
bool World::toggleDoor(int index){if(index<0||size_t(index)>=m_doors.size())return false;m_doors[index].opening=!m_doors[index].opening;m_doors[index].rest=-1;return true;}
int World::nearbyDoor(Vec2 position,Vec2 forward,float feet)const{
 int best=-1;float distance=2.f;
 for(size_t i=0;i<m_doors.size();++i){auto&d=m_doors[i];if(d.burntOut)continue;Vec2 closest=d.nearestOnLine(position,.2f);auto delta=closest-position;float lengthTo=length(delta);
  const Vec2 c=d.centre();if(std::fabs(feet-floorHeight(c.x,c.y)-d.z)>1.25f)continue;
  if(lengthTo<distance&&dot(delta,forward)>-.15f){best=int(i);distance=lengthTo;}
 }return best;
}

char World::tile(int x, int y) const {
    if (x < 0 || y < 0 || x >= Width || y >= Height || m_layers.empty() || size_t(x)>=m_layers.front().rows[y].size()) return '#';
    for(auto p:m_destroyedTiles)if(p.first==x&&p.second==y)return '.';
    return m_layers.front().rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)];
}

bool World::solid(float x, float y) const {
 auto result=solidIndexed(x,y);if(collisionVerify())verifyCollision(0,result==solidReference(x,y));return result;
}
bool World::solidIndexed(float x, float y) const {
    perf::count(perf::Solid);
    for(auto index:collisionCandidates(0,x,y)){const auto&fixture=m_fixtures[index];if(fixture.solid&&insideFixtureCandidate(index,x,y,.2f))return true;}
    for(auto index:collisionCandidates(1,x,y)){const auto&p=m_props[index];if(std::fabs(x-p.position.x)<p.halfSize.x+.2f&&std::fabs(y-p.position.y)<p.halfSize.y+.2f)return true;}
    for(auto index:collisionCandidates(2,x,y)){const auto&terminal=m_terminals[index];if(terminal.z==0&&int(x)==int(terminal.position.x)&&int(y)==int(terminal.position.y))return true;}
    const char t = tile(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)));
    return t=='#'||t=='C'||t=='B'||t=='T';
}
bool World::wallSpaceFree(Vec2 center,Vec2 along,float width,float bottom,float top)const{
 auto result=wallSpaceFreeIndexed(center,along,width,bottom,top);if(collisionVerify())verifyCollision(1,result==wallSpaceFreeReference(center,along,width,bottom,top));return result;
}
bool World::wallSpaceFreeIndexed(Vec2 center,Vec2 along,float width,float bottom,float top)const{
 Vec2 normal{-along.y,along.x};
 thread_local std::vector<size_t> scratch;
 for(auto index:wallCandidates(center,along,width,scratch)){const auto&f=m_fixtures[index];float base=floorHeight(f.position.x,f.position.y)+f.base;if(base>=top||base+f.height<=bottom)continue;
  Vec2 a{m_fixtureRotation[index].x,-m_fixtureRotation[index].y},b{-a.y,a.x},delta=f.position-center;
  float tangentExtent=std::fabs(dot(along,a))*f.width*.5f+std::fabs(dot(along,b))*f.depth*.5f;
  float normalExtent=std::fabs(dot(normal,a))*f.width*.5f+std::fabs(dot(normal,b))*f.depth*.5f;
  if(std::fabs(dot(delta,along))<tangentExtent+width*.5f+.02f&&std::fabs(dot(delta,normal))<normalExtent+.06f)return false;
 }return true;
}
std::vector<Vec2> World::machines()const{
 std::vector<Vec2> result;for(auto&fixture:m_fixtures)if(fixture.model==6)result.push_back(fixture.position);for(auto&p:m_props)if(p.kind<2)result.push_back(p.position);return result;
}

bool World::isExit(float x, float y) const {
    return tile(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y))) == 'X';
}

void World::buildLayers(std::span<const Staircase> stairs){
 m_lightSolids.clear();m_lightNodes.clear();
 const size_t authoredStructures=m_structures.size();
 auto edgeRail=[&](Structure rail){
  if(!rail.rail){m_structures.push_back(rail);return;}
  bool alongX=rail.x2-rail.x1>=rail.y2-rail.y1;std::vector<Structure> pieces{rail};
  for(size_t i=0;i<authoredStructures&&!pieces.empty();++i){const auto&o=m_structures[i];
   if(!o.rail||std::fabs(o.bottom-rail.bottom)>.025f||o.top<rail.top-.001f||alongX!=(o.x2-o.x1>=o.y2-o.y1))continue;
   float separation=alongX?std::max({o.y1-rail.y2,rail.y1-o.y2,0.f}):std::max({o.x1-rail.x2,rail.x1-o.x2,0.f});
   if(separation>.01f)continue;
   std::vector<Structure> next;
   for(auto p:pieces){float lo=alongX?p.x1:p.y1,hi=alongX?p.x2:p.y2,cutLo=alongX?o.x1:o.y1,cutHi=alongX?o.x2:o.y2;
    if(cutHi<=lo||cutLo>=hi){next.push_back(p);continue;}
    if(cutLo-lo>.065f){auto a=p;if(alongX)a.x2=cutLo;else a.y2=cutLo;next.push_back(a);}
    if(hi-cutHi>.065f){auto b=p;if(alongX)b.x1=cutHi;else b.y1=cutHi;next.push_back(b);}
   }pieces.swap(next);
  }
  m_structures.insert(m_structures.end(),pieces.begin(),pieces.end());
 };
 for(const auto& layer:m_layers){
  for(auto row:layer.rows)if(row.size()!=Width)throw std::runtime_error("Invalid map layer row width");
  {const float z=layer.elevation;
  // Upper-layer '.' remains empty, as the custom-map guide specifies.
  // '=' is a catwalk; '#' is native wall geometry up to the map ceiling.
  if(&layer!=&m_layers.front())for(int y=0;y<Height;++y)for(int x=0;x<Width;){
   char tile=layer.rows[y][x];if(tile!='#'||this->tile(x,y)=='#'){++x;continue;}
   int start=x;while(x<Width&&layer.rows[y][x]==tile&&this->tile(x,y)!='#')++x;
   Structure slab{float(start),float(y),float(x),float(y+1),z,definition().ceiling};
   slab.layerSurface=1;if(slab.top>slab.bottom)m_structures.push_back(slab);
  }
  }
  if(layer.thickness<=0)continue;
  const float z=layer.elevation, underside=z-layer.thickness;
  const bool collarWall=hasLift()&&z==0;
  const float railHeight=collarWall?2.7f:.55f;
  // Wall backing above a deck edge takes the chunk's wall finish, not the grating's.
  const int wallBacker=authored()?3:0;
  auto deck=[&](int x,int y){return x>=0&&y>=0&&x<Width&&y<Height&&layer.rows[y][x]=='=';};
  auto joinedDeck=[&](int x,int y){
   if(x<0||y<0||x>=Width||y>=Height)return false;
   for(const auto&other:m_layers)if(other.thickness>0&&std::fabs(other.elevation-z)<.001f&&other.rows[y][x]=='=')return true;
   return false;
  };
  auto wallBeside=[&](int x,int y){return tile(x,y)=='#'&&wallHeight(x,y)>z+.025f&&floorHeight(x+.5f,y+.5f)<z+railHeight;};
  auto stairConnection=[&](float x,float y){
   if(hasLift()&&z==0&&x>=11&&x<=13&&y>=7.9f&&y<=10)return true;
   if(!m_elevators.empty()&&elevatorEdge(x,y,z))return true;
   // A flight that starts a few centimetres off the landing still starts at the landing. Nobody fences off the top step of
   // their own stairs, except us, on five staircases, for three weeks.
   constexpr float Off=.08f;
   for(const auto& stair:stairs)if(x>=stair.x1-(stair.alongY?0:Off)&&x<stair.x2+(stair.alongY?0:Off)&&y>=stair.y1-(stair.alongY?Off:0)&&y<stair.y2+(stair.alongY?Off:0)){
    float t=std::clamp(stair.alongY?(y-stair.y1)/(stair.y2-stair.y1):(x-stair.x1)/(stair.x2-stair.x1),0.f,1.f);
    if(!stair.ascending)t=1-t;
    float top=stair.bottom+(stair.top-stair.bottom)*(std::min(stair.steps-1,int(t*stair.steps))+1)/stair.steps;
    // The first/last tread can differ from the landing by one legal step.
    // A guardrail across that connection seals otherwise walkable stairs.
    if(std::fabs(top-z)<.215f)return true;
   }
   // PRIM ramps/stairs are expanded into solid proxy steps. A real landing
   // within one legal step opens its edge rail, just like a STAIR record.
   for(size_t i=0;i<authoredStructures;++i){const auto& p=m_structures[i];if(p.solid&&x>=p.x1&&x<p.x2&&y>=p.y1&&y<p.y2&&((p.material==CollisionProxyMaterial&&std::abs(p.top-z)<.215f)||(p.shape==ShapeBox&&p.top-p.bottom<=.55f&&std::abs(p.top-z)<.06f)))return true;}
   return false;
  };
  for(int y=0;y<Height;++y)for(int x=0;x<Width;){
   if(!deck(x,y)){++x;continue;}int start=x;while(x<Width&&deck(x,y))++x;
   std::vector<Structure> deckPieces{{float(start),float(y),float(x),float(y+1),underside,z}};
   if(layer.deck>=0||layer.edge>=0)deckPieces.front().material=layer.edge>=0?layer.edge:layer.deck;
   for(size_t i=0;i<authoredStructures&&!deckPieces.empty();++i){const auto& f=m_structures[i];
    // A floor slab or landing built down into the deck replaces it there. A
    // plate resting on the deck (a column base, a mat, a floor line) does not:
    // cutting under it opened a pocket through the deck below the plate.
    if(!f.solid||f.shape!=ShapeBox||f.top<z-.03f||f.top>z+.06f||f.top-f.bottom>.55f||f.bottom>=z-.01f)continue;
    std::vector<Structure> next;for(auto part:deckPieces){float a=std::max(part.x1,f.x1),b=std::max(part.y1,f.y1),c=std::min(part.x2,f.x2),d=std::min(part.y2,f.y2);
     if(a>=c||b>=d){next.push_back(part);continue;}auto add=[&](float x0,float y0,float x1,float y1){if(x1-x0>.0001f&&y1-y0>.0001f){auto piece=part;piece.x1=x0;piece.y1=y0;piece.x2=x1;piece.y2=y1;next.push_back(piece);}};
     add(part.x1,part.y1,a,part.y2);add(c,part.y1,part.x2,part.y2);add(a,part.y1,c,b);add(a,d,c,part.y2);}
    deckPieces.swap(next);}
   for(const auto& e:m_elevators)if(z>e.stops.front()-.05f&&z<e.stops.back()+e.tall){constexpr float T=.07f; // the shaft through it
    std::vector<Structure> next;for(auto part:deckPieces){float a=std::max(part.x1,e.x1-T),b=std::max(part.y1,e.y1-T),c=std::min(part.x2,e.x2+T),d=std::min(part.y2,e.y2+T);
     if(a>=c||b>=d){next.push_back(part);continue;}auto add=[&](float x0,float y0,float x1,float y1){if(x1-x0>.0001f&&y1-y0>.0001f){auto piece=part;piece.x1=x0;piece.y1=y0;piece.x2=x1;piece.y2=y1;next.push_back(piece);}};
     add(part.x1,part.y1,a,part.y2);add(c,part.y1,part.x2,part.y2);add(a,part.y1,c,b);add(a,d,c,part.y2);}
    deckPieces.swap(next);}
   // A named deck finish (LAYER deck=) is the walking face: a 4 cm top over
   // the edge finish (edge=, the fascia and underside). Without either, as before.
   // Split once the map stands on its ground (splitFinishes), so on terrain the face keeps the deck's height.
   if(layer.edge>=0&&layer.deck!=layer.edge&&z-underside>.06f)for(auto& piece:deckPieces){piece.topFinish=layer.deck>=0?layer.deck:0;piece.topTurn=layer.deckTurn;}
   else for(auto& piece:deckPieces)piece.turn=layer.deckTurn;
   m_structures.insert(m_structures.end(),deckPieces.begin(),deckPieces.end());
  }
  for(int y=1;y<Height-1;++y)for(int x=1;x<Width-1;++x)if(deck(x,y)){
   if(!joinedDeck(x-1,y)&&!wallBeside(x-1,y)&&!stairConnection(x-.001f,y+.5f)){
     edgeRail({float(x),float(y),x+.055f,y+1.f,z,z+railHeight,!collarWall,collarWall?3:layer.railing>=0?layer.railing:0,true,ShapeBox,0,0,layer.railing>=0&&!collarWall});
   }
   if(!joinedDeck(x+1,y)&&!wallBeside(x+1,y)&&!stairConnection(x+1.001f,y+.5f)){
     edgeRail({x+.945f,float(y),x+1.f,y+1.f,z,z+railHeight,!collarWall,collarWall?3:layer.railing>=0?layer.railing:0,true,ShapeBox,0,0,layer.railing>=0&&!collarWall});
   }
   if(!joinedDeck(x,y-1)&&!wallBeside(x,y-1)&&!stairConnection(x+.5f,y-.001f)){
     edgeRail({float(x),float(y),x+1.f,y+.055f,z,z+railHeight,!collarWall,collarWall?3:layer.railing>=0?layer.railing:0,true,ShapeBox,0,0,layer.railing>=0&&!collarWall});
   }
   if(!joinedDeck(x,y+1)&&!wallBeside(x,y+1)&&!stairConnection(x+.5f,y+1.001f)){
     edgeRail({float(x),y+.945f,x+1.f,y+1.f,z,z+railHeight,!collarWall,collarWall?3:layer.railing>=0?layer.railing:0,true,ShapeBox,0,0,layer.railing>=0&&!collarWall});
   }
  }
 }
 for(const auto& stair:stairs)for(int step=0;step<stair.steps;++step){
  float lo=float(step)/stair.steps,hi=float(step+1)/stair.steps;
  float top=stair.bottom+(stair.top-stair.bottom)*(stair.ascending?hi:1-lo);
  m_structures.push_back({
   stair.alongY?stair.x1:stair.x1+(stair.x2-stair.x1)*lo,
   stair.alongY?stair.y1+(stair.y2-stair.y1)*lo:stair.y1,
   stair.alongY?stair.x2:stair.x1+(stair.x2-stair.x1)*hi,
   stair.alongY?stair.y1+(stair.y2-stair.y1)*hi:stair.y2,stair.openUnderside?top-stair.treadThickness:stair.bottom,top,false,stair.openUnderside?2:hasLift()?4:0});
  m_structures.back().turn=stair.treadTurn; // STAIR treadturn=
  // Named finishes (STAIR tread=, riser=): the tread is the walking face, a
  // 4 cm top over the riser finish (the step's front and body). Without them, as before.
  if(stair.tread>=0||stair.riser>=0){auto& body=m_structures.back();
   const int tread=stair.tread>=0?stair.tread:body.material==4?0:body.material,riser=stair.riser>=0?stair.riser:tread;
   body.material=riser;
   if(tread!=riser&&body.top-body.bottom>.06f){body.topFinish=tread;body.topTurn=stair.treadTurn;body.turn=0;} // split by splitFinishes: the riser stays as laid
  }
  if(stair.sideRails){
   // Side guards have the same tread-local elevation in rendering, optical
   // occlusion and hull collision. They leave the under-stair space open.
   float x1=stair.alongY?stair.x1:stair.x1+(stair.x2-stair.x1)*lo;
   float x2=stair.alongY?stair.x2:stair.x1+(stair.x2-stair.x1)*hi;
   float y1=stair.alongY?stair.y1+(stair.y2-stair.y1)*lo:stair.y1;
   float y2=stair.alongY?stair.y1+(stair.y2-stair.y1)*hi:stair.y2;
   // stringer= finishes the side guards; without it, as before.
   const int side=stair.stringer>=0?stair.stringer:2;const bool finished=stair.stringer>=0;
   // The guards as drawn are not what a walker meets: each step's piece started at that step's height, so
   // climbing near the edge a body met the next step's piece as a ledge too high to step and had to jump.
   // Unseen guards in their place reach two metres below each tread (never under the stair's foot), a smooth
   // wall up the flight with nothing to catch on, and the space under a tall open stair stays clear.
   auto guard=[&](float gx1,float gy1,float gx2,float gy2){
    m_structures.push_back({gx1,gy1,gx2,gy2,top,top+1.05f,true,side,false,ShapeBox,0,0,finished});
    Structure wall{gx1,gy1,gx2,gy2,std::max(stair.bottom,top-2.f),top+1.05f};wall.material=CollisionProxyMaterial;wall.solid=true;m_structures.push_back(wall);};
   if(stair.alongY){guard(x1,y1,x1+.07f,y2);guard(x2-.07f,y1,x2,y2);}
   else{guard(x1,y1,x2,y1+.07f);guard(x1,y2-.07f,x2,y2);}
  }
 }
  // End guardrails at real walls/columns. Keep original structure indices:
  // breakable ownership refers to them, so split rails append new pieces.
  const size_t structureCount=m_structures.size();
  for(size_t i=0;i<structureCount;++i)if(m_structures[i].rail){
   auto original=m_structures[i];bool alongX=original.x2-original.x1>=original.y2-original.y1;
   std::vector<Structure> pieces{original};
   for(size_t j=0;j<structureCount&&!pieces.empty();++j){const auto&o=m_structures[j];
    if(o.rail||!o.solid||o.material==1||o.material==6||o.material==CollisionProxyMaterial||o.bottom>original.bottom+.001f||o.top<original.top-.001f)continue;
    if(alongX?(o.y1>original.y1+.001f||o.y2<original.y2-.001f):(o.x1>original.x1+.001f||o.x2<original.x2-.001f))continue;
    std::vector<Structure> next;
    for(auto p:pieces){float lo=alongX?p.x1:p.y1,hi=alongX?p.x2:p.y2,cutLo=alongX?o.x1:o.y1,cutHi=alongX?o.x2:o.y2;
     if(cutHi<=lo||cutLo>=hi){next.push_back(p);continue;}
     if(cutLo-lo>.065f){auto a=p;if(alongX)a.x2=cutLo-.004f;else a.y2=cutLo-.004f;next.push_back(a);}
     if(hi-cutHi>.065f){auto b=p;if(alongX)b.x1=cutHi+.004f;else b.y1=cutHi+.004f;next.push_back(b);}
    }pieces.swap(next);
   }
   if(pieces.empty()){m_structures[i].x2=m_structures[i].x1;m_structures[i].solid=false;m_structures[i].rail=false;}
   else{m_structures[i]=pieces.front();for(size_t j=1;j<pieces.size();++j)m_structures.push_back(pieces[j]);}
  }
  m_structureCells.resize(Width*Height);
 if(m_structures.size()>65535)throw std::runtime_error("Map exceeds the collision structure capacity");
 for(size_t index=0;index<m_structures.size();++index){
  const auto&s=m_structures[index];
  for(int y=int(std::floor(s.y1-.001f));y<=int(std::floor(s.y2+.001f));++y)for(int x=int(std::floor(s.x1-.001f));x<=int(std::floor(s.x2+.001f));++x)
   if(x>=0&&x<Width&&y>=0&&y<Height)m_structureCells[y*Width+x].push_back(static_cast<uint16_t>(index));
 }
}
void World::indexStructureCells(){
 m_structureCells.assign(size_t(Width*Height),{});
 if(m_structures.size()>65535)throw std::runtime_error("Map exceeds the collision structure capacity");
 for(size_t index=0;index<m_structures.size();++index){const auto&s=m_structures[index];
  for(int y=int(std::floor(s.y1-.001f));y<=int(std::floor(s.y2+.001f));++y)for(int x=int(std::floor(s.x1-.001f));x<=int(std::floor(s.x2+.001f));++x)
   if(x>=0&&x<Width&&y>=0&&y<Height)m_structureCells[size_t(y*Width+x)].push_back(static_cast<uint16_t>(index));}
 m_collisionCells={};m_collisionAll={};m_lightSolids.clear();m_lightNodes.clear();
}
// Named finishes are split off their structure only once it stands where it will
// stay (after grounding on terrain): every piece of a stair tread, a deck or a
// trimmed flooring then shares the one height grounding gave the whole. New pieces
// are appended, so record indices (breakables, rails) keep pointing where they did.
// STRUCT footing= (Footing.h): the slab under each level piece in the record's material
// (its cap ring split off by splitFinishes), a plinth of `base` down to the land (or the
// floor below), posts for stilts, steps between terraces and from a raised door down to
// the ground outside. Everything here keeps the heights it is given (fixedHeight).
void World::buildFootings(){
 auto landAt=[&](float x,float y){return terrainSurfaceBelow(x,y,float(TerrainMaxZ+1));};
 for(const auto& f:m_mapData->footings){
  if(f.structure>=m_structures.size()||f.parts.empty())continue;
  const Structure record=m_structures[f.structure];
  const int base=f.base>=0?f.base:42; // cast concrete
  const bool land=f.land&&hasTerrain();
  auto add=[&](float x1,float y1,float x2,float y2,float bottom,float top,int material){
   if(x2-x1>.001f&&y2-y1>.001f&&top-bottom>.005f){Structure s{x1,y1,x2,y2,bottom,top,false,material};s.fixedHeight=true;m_structures.push_back(s);}};
  // The lowest land under a piece (half-metre lattice, edges in a hair).
  auto lowest=[&](float x1,float y1,float x2,float y2){float low=1e9f;const int nx=std::max(1,int(std::ceil((x2-x1)*2))),ny=std::max(1,int(std::ceil((y2-y1)*2)));
   for(int j=0;j<=ny;++j)for(int k=0;k<=nx;++k)low=std::min(low,landAt(x1+.01f+(x2-x1-.02f)*float(k)/float(nx),y1+.01f+(y2-y1-.02f)*float(j)/float(ny)));return low;};
  for(size_t i=0;i<f.parts.size();++i){const auto& p=f.parts[i];
   Structure slab=record;slab.x1=p.x1;slab.y1=p.y1;slab.x2=p.x2;slab.y2=p.y2;slab.bottom=p.slab;slab.top=p.surface;slab.fixedHeight=true;
   if(f.cap>=0){slab.trim=f.cap;slab.trimWidth=f.capWidth;}
   if(i==0)m_structures[f.structure]=slab;else m_structures.push_back(slab);
   if(f.spec.mode==FootingStilts&&land){
    // Posts at the corners and every 2.4 m or less between, down into the land.
    auto spots=[](float a,float b){std::vector<float> out;const int n=std::max(1,int(std::ceil((b-a-.2f)/2.4f)));for(int k=0;k<=n;++k)out.push_back(a+.1f+(b-a-.2f)*float(k)/float(n));return out;};
    for(float y:spots(p.y1,p.y2))for(float x:spots(p.x1,p.x2)){const float foot=landAt(x,y)-.2f;add(x-.1f,y-.1f,x+.1f,y+.1f,foot,p.slab,base);}
   }else{
    const float foot=land?std::min(p.level,lowest(p.x1,p.y1,p.x2,p.y2))-.05f:p.level;
    if(p.slab-foot>.012f)add(p.x1,p.y1,p.x2,p.y2,foot,p.slab,base);
   }
  }
  // Steps between terraces: on the lower one, against the higher one's edge.
  for(size_t i=0;i+1<f.parts.size();++i){const auto& a=f.parts[i];const auto& b=f.parts[i+1];const float rise=b.surface-a.surface;
   if(std::fabs(rise)<.02f)continue;
   const bool alongX=std::fabs(b.x1-a.x2)<1e-3f&&b.x2>a.x2+1e-3f;
   const auto& low=rise>0?a:b;const int risers=int(std::ceil(std::fabs(rise)/.18f));
   const float edge=alongX?a.x2:a.y2,toward=rise>0?-1.f:1.f; // from the boundary into the lower terrace
   const float depth=std::min(.3f,((alongX?low.x2-low.x1:low.y2-low.y1)-.2f)/float(std::max(1,risers-1)));
   for(int k=1;k<risers;++k){const float top=low.surface+std::fabs(rise)*float(risers-k)/float(risers);
    const float n0=edge+toward*float(k-1)*depth,n1=edge+toward*float(k)*depth,lo=std::min(n0,n1),hi=std::max(n0,n1);
    if(alongX)add(lo,low.y1,hi,low.y2,low.slab,top,record.material);else add(low.x1,lo,low.x2,hi,low.slab,top,record.material);}
  }
  // A raised door: steps from its sill down to the ground outside.
  if(f.steps)for(const auto& door:m_doors){const Vec2 mid=door.centre();
   for(const auto& p:f.parts){
    const bool near=mid.x>=p.x1-.75f&&mid.x<=p.x2+.75f&&mid.y>=p.y1-.75f&&mid.y<=p.y2+.75f;
    if(!near)continue;
    const float dx1=std::fabs(mid.x-p.x1),dx2=std::fabs(mid.x-p.x2),dy1=std::fabs(mid.y-p.y1),dy2=std::fabs(mid.y-p.y2);
    // Its outward side: the footprint edge it stands on, across the door's own run.
    float ox=0,oy=0,edge=0;
    if(door.alongY&&std::min(dx1,dx2)<=.75f){ox=dx1<dx2?-1.f:1.f;edge=dx1<dx2?p.x1:p.x2;}
    else if(!door.alongY&&std::min(dy1,dy2)<=.75f){oy=dy1<dy2?-1.f:1.f;edge=dy1<dy2?p.y1:p.y2;}
    else continue;
    const float half=door.width()*.5f+.15f;
    const float outside=land?landAt(ox!=0?edge+ox*1.2f:mid.x,oy!=0?edge+oy*1.2f:mid.y):f.spec.bottom;
    const float drop=p.surface-outside;if(drop<=.25f)break;
    const int risers=int(std::ceil(drop/.18f));const float sign=ox+oy;
    for(int k=1;k<risers;++k){const float top=p.surface-drop*float(k)/float(risers),n0=edge+sign*float(k-1)*.3f,n1=edge+sign*float(k)*.3f,lo=std::min(n0,n1),hi=std::max(n0,n1);
     const float x1=ox!=0?lo:mid.x-half,x2=ox!=0?hi:mid.x+half,y1=oy!=0?lo:mid.y-half,y2=oy!=0?hi:mid.y+half;
     const float foot=land?lowest(x1,y1,x2,y2)-.15f:outside;add(x1,y1,x2,y2,std::min(foot,top-.05f),top,base);}
    break;}
  }
 }
}
bool World::splitFinishes(){
 bool split=false;const size_t count=m_structures.size();
 for(size_t i=0;i<count;++i){
  if(m_structures[i].trim>=0&&m_structures[i].trimWidth>0&&!m_structures[i].rail&&m_structures[i].shape==ShapeBox){
   auto s=m_structures[i];const float w=std::min(s.trimWidth,std::min(s.x2-s.x1,s.y2-s.y1)*.5f);
   Structure band=s;band.material=s.trim;band.trim=-1;band.trimWidth=0;band.topFinish=-1;band.turn=0;
   auto add=[&](float x1,float y1,float x2,float y2){if(x2-x1>.001f&&y2-y1>.001f){auto b=band;b.x1=x1;b.y1=y1;b.x2=x2;b.y2=y2;m_structures.push_back(b);}};
   add(s.x1,s.y1,s.x2,s.y1+w);add(s.x1,s.y2-w,s.x2,s.y2);add(s.x1,s.y1+w,s.x1+w,s.y2-w);add(s.x2-w,s.y1+w,s.x2,s.y2-w);
   auto& inner=m_structures[i];inner.trim=-1;inner.trimWidth=0;
   if(s.x2-s.x1-2*w>.001f&&s.y2-s.y1-2*w>.001f){inner.x1+=w;inner.y1+=w;inner.x2-=w;inner.y2-=w;}
   else{inner.x2=inner.x1;inner.solid=false;} // all trim: the bands are the whole of it
   split=true;
  }
  auto& s=m_structures[i];
  if(s.topFinish>=0){const int finish=s.topFinish;s.topFinish=-1;
   if(s.top-s.bottom>.06f&&s.x2>s.x1){auto face=s;face.bottom=s.top-.04f;face.material=finish;face.turn=s.topTurn;s.top=face.bottom;m_structures.push_back(face);split=true;}}
 }
 return split;
}
float World::wallHeight(int x,int y)const{return outdoors()?floorHeight(x+.5f,y+.5f)+(m_internalWallHeight>0?m_internalWallHeight:definition().ceiling):m_internalWallHeight>0&&x>0&&x<Width-1&&y>0&&y<Height-1?m_internalWallHeight:ceilingHeight(x+.5f,y+.5f);}
float World::supportBelow(float x,float y,float feet,bool cavities)const{
 if(cavities)return supportBelowUncached(x,y,feet,true);
 perf::LeafScope queryProfile(perf::Support);perf::count(perf::SupportCalls);
 auto*batch=CollisionQueryBatch::active(this);float value;
 if(batch&&batch->find(CollisionQueryBatch::SupportBelow,x,y,feet,0,0,value))return value;
 value=supportBelowUncached(x,y,feet);
 if(batch)batch->store(CollisionQueryBatch::SupportBelow,x,y,feet,0,0,value);
 return value;
}
// A padded fixture (a ward bed, a couch: model::soft) is solid to its padding's top over the padding's
// rect and to its full height round it, for props and bodies alike: one stands on the mattress, not
// on the bed's bounding box.
static bool paddedFixture(int model){return model>=0&&model<int(std::size(model::soft))&&model::soft[model][1]>0;}
float World::supportBelowUncached(float x,float y,float feet,bool cavities)const{
 float fixtureTop=-100;
 for(auto index:collisionCandidates(0,x,y)){const auto&f=m_fixtures[index];if(f.solid&&insideFixtureCandidate(index,x,y,cavities?.001f:0)){
  float base=floorHeight(f.position.x,f.position.y)+f.base;
  if(cavities){fixtureTop=std::max(fixtureTop,fixtureSurface(f,x,y,feet,false));continue;}
  // Padded: its padding's top (or its full height round it) holds what is up at or over it.
  if(paddedFixture(f.model)){const float top=fixtureSurface(f,x,y,feet,false);if(top<=feet+.025f)fixtureTop=std::max(fixtureTop,top);continue;}
  if(f.model==7)for(float tier:ShelfTiers){float top=base+f.height*tier;if(top<=feet+.025f)fixtureTop=std::max(fixtureTop,top);}
  else if(base+f.height<=feet+.025f)fixtureTop=std::max(fixtureTop,base+f.height);
 }}
 for(auto index:collisionCandidates(1,x,y)){const auto&p=m_props[index];if(p.base<.025f&&std::fabs(x-p.position.x)<p.halfSize.x&&std::fabs(y-p.position.y)<p.halfSize.y){float top=floorHeight(p.position.x,p.position.y)+p.base+p.height;if(top<=feet+.025f)fixtureTop=std::max(fixtureTop,top);}}
 float result=hasTerrain()?terrainSurfaceBelow(x,y,feet+.03f):noLand()?-1000.f:floorHeight(x,y),base=supportHeight(x,y);if(base<=feet+.025f)result=base;
 result=std::max(result,fixtureTop);
 for(auto index:collisionCandidates(2,x,y)){const auto&terminal=m_terminals[index];if(insideTerminal(*this,terminal,x,y)){
  float top=floorHeight(terminal.position.x,terminal.position.y)+terminal.z+terminalHeight(*this,terminal,x,y);
  if(top<=feet+.025f)result=std::max(result,top);
 }}
 if(insideLift(x,y)&&m_liftHeight<=feet+.025f)result=std::max(result,m_liftHeight);
 if(insideCargoLift(x,y)&&m_cargoLiftHeight<=feet+.025f)result=std::max(result,m_cargoLiftHeight);
 if(!m_elevators.empty())result=std::max(result,elevatorSupport(x,y,feet));
 if(!m_placements.empty())result=std::max(result,placedSupport(x,y,0,feet));
 for(const auto& c:m_pushCrates)if(std::fabs(x-c.position.x)<c.size*.5f&&std::fabs(y-c.position.y)<c.size*.5f&&c.z+c.size<=feet+.025f)result=std::max(result,c.z+c.size);
 for(size_t i=0;i<actorTracks().size();++i){const auto& t=actorTracks()[i];const auto& p=m_actorPoses[i];if(t.platform&&std::fabs(x-p.position.x)<=t.footprint.x*.5f&&std::fabs(y-p.position.y)<=t.footprint.y*.5f&&p.z<=feet+.025f)result=std::max(result,p.z);}
 for(auto index:structureIndices(x,y)){auto&s=m_structures[index];if(s.solid&&x>=s.x1&&x<s.x2&&y>=s.y1&&y<s.y2&&s.top<=feet+.025f&&!paneColumnOpen(index,x,y,s.bottom,s.top-s.bottom))result=std::max(result,s.top);}
 return result;
}
float World::planFloor(float x,float y,float feet)const{
 float floor=hasTerrain()?terrainSurfaceBelow(x,y,feet+.03f):noLand()?-1000.f:floorHeight(x,y);
 if(!m_placements.empty())floor=std::max(floor,placedSupport(x,y,0,feet));
 for(auto index:structureIndices(x,y)){const auto& s=m_structures[index];if(s.solid&&x>=s.x1&&x<s.x2&&y>=s.y1&&y<s.y2&&s.top<=feet+.025f)floor=std::max(floor,s.top);}
 return floor;
}
float World::structureSupportBelow(float x,float y,float radius,float feet)const{
 float top=placedSupport(x,y,radius,feet);
 auto support=[&](const Structure&s){if(s.solid&&s.x2>s.x1&&s.y2>s.y1&&s.top<=feet+.025f&&
  x+radius>s.x1+.0001f&&x-radius<s.x2-.0001f&&y+radius>s.y1+.0001f&&y-radius<s.y2-.0001f)top=std::max(top,s.top);};
 if(!m_collisionCandidatesEnabled||m_structureCells.empty()){for(const auto&s:m_structures)support(s);return top;}
 int x0=std::max(0,int(std::floor(x-radius))),x1=std::min(Width-1,int(std::floor(x+radius)));
 int y0=std::max(0,int(std::floor(y-radius))),y1=std::min(Height-1,int(std::floor(y+radius)));
 for(int cy=y0;cy<=y1;++cy)for(int cx=x0;cx<=x1;++cx)for(auto index:m_structureCells[cy*Width+cx])support(m_structures[index]);
 return top;
}
float World::paintHeight(float x,float y,float feet)const{
 float top=std::max(floorHeight(x,y),structureSupportBelow(x,y,0,feet+.3f));const int cx=int(std::floor(x)),cy=int(std::floor(y));
 if(!m_structureCells.empty()&&cx>=0&&cy>=0&&cx<Width&&cy<Height)for(auto index:m_structureCells[size_t(cy*Width+cx)]){const auto& s=m_structures[index];if(!s.solid&&s.top>top&&s.top<top+.12f&&s.top<=feet+.12f&&x>s.x1&&x<s.x2&&y>s.y1&&y<s.y2)top=s.top;}
 return top;}
bool World::railPerch(float x,float y,float radius,float feet,Vec2& across,float& side)const{
 if(planFloor(x,y,feet)>feet-.1f&&!hasTerrain()&&!noLand()&&floorHeight(x,y)>feet-.1f)return false;
 bool perched=false;
 const int x0=std::max(0,int(std::floor(x-radius))),x1=std::min(Width-1,int(std::floor(x+radius))),y0=std::max(0,int(std::floor(y-radius))),y1=std::min(Height-1,int(std::floor(y+radius)));
 if(m_structureCells.empty())return false;
 for(int cy=y0;cy<=y1;++cy)for(int cx=x0;cx<=x1;++cx)for(auto index:m_structureCells[size_t(cy*Width+cx)]){const auto& s=m_structures[index];
  if(!s.solid||s.top>feet+.03f||s.top<feet-.1f||x+radius<=s.x1||x-radius>=s.x2||y+radius<=s.y1||y-radius>=s.y2)continue;
  const float w=s.x2-s.x1,d=s.y2-s.y1;if(std::min(w,d)>(s.rail?.12f:.075f)||s.top-s.bottom<.3f&&!s.rail)return false;   // something here is wide enough to stand on after all
  if(!perched||std::min(w,d)<.075f){across=w<d?Vec2{1,0}:Vec2{0,1};side=w<d?x-(s.x1+s.x2)*.5f:y-(s.y1+s.y2)*.5f;}
  perched=true;}
 return perched;
}
float World::clearanceAbove(float x,float y,float feet,bool cavities)const{
 if(cavities){float top=hasTerrain()?std::min(clearanceHeight(x,y,feet),terrainSurfaceAbove(x,y,feet)):clearanceHeight(x,y,feet);for(auto index:collisionCandidates(0,x,y)){const auto&f=m_fixtures[index];if(f.solid&&insideFixtureCandidate(index,x,y))top=std::min(top,fixtureSurface(f,x,y,feet,true));}for(auto index:structureIndices(x,y)){const auto&s=m_structures[index];if(s.solid&&x>=s.x1&&x<s.x2&&y>=s.y1&&y<s.y2&&s.bottom>feet+.025f)top=std::min(top,s.bottom);}return top;}
 auto result=clearanceAboveIndexed(x,y,feet);if(collisionVerify())verifyCollision(2,sameFloat(result,clearanceAboveReference(x,y,feet)));return result;
}
float World::clearanceAboveIndexed(float x,float y,float feet)const{
 float ceiling=hasTerrain()?std::min(clearanceHeight(x,y,feet),terrainSurfaceAbove(x,y,feet)):clearanceHeight(x,y,feet);
 for(auto index:collisionCandidates(0,x,y)){const auto&f=m_fixtures[index];if(f.solid&&insideFixtureCandidate(index,x,y)){
  float base=floorHeight(f.position.x,f.position.y)+f.base;
  if(f.model==7)for(float tier:ShelfTiers){float underside=base+f.height*tier-.045f;if(underside>feet+.025f)ceiling=std::min(ceiling,underside);}
  else if(base>feet+.025f)ceiling=std::min(ceiling,base);
 }}
 for(auto index:collisionCandidates(1,x,y)){const auto&p=m_props[index];if(std::fabs(x-p.position.x)<p.halfSize.x&&std::fabs(y-p.position.y)<p.halfSize.y){float base=floorHeight(p.position.x,p.position.y)+p.base;if(base>feet+.025f)ceiling=std::min(ceiling,base);}}
 if(insideLift(x,y)&&feet<m_liftHeight+2.6f)ceiling=std::min(ceiling,m_liftHeight+2.6f);
 if(insideCargoLift(x,y)&&feet<m_cargoLiftHeight+2.4f)ceiling=std::min(ceiling,m_cargoLiftHeight+2.4f);
 if(!m_elevators.empty())ceiling=std::min(ceiling,elevatorCeiling(x,y,feet));
 if(!m_placements.empty())ceiling=std::min(ceiling,placedCeiling(x,y,feet));
 for(const auto& c:m_pushCrates)if(std::fabs(x-c.position.x)<c.size*.5f&&std::fabs(y-c.position.y)<c.size*.5f&&c.z>=feet+.025f)ceiling=std::min(ceiling,c.z);
 for(auto index:structureIndices(x,y)){auto&s=m_structures[index];if(s.solid&&x>=s.x1&&x<s.x2&&y>=s.y1&&y<s.y2&&s.bottom>=feet+.025f&&!paneColumnOpen(index,x,y,s.bottom,s.top-s.bottom))ceiling=std::min(ceiling,s.bottom);}
 for(auto index:collisionCandidates(2,x,y)){const auto&t=m_terminals[index];float base=floorHeight(t.position.x,t.position.y)+t.z;if(base>feet+.025f&&insideTerminal(*this,t,x,y))ceiling=std::min(ceiling,base);}
 return ceiling;
}
bool World::fits(float x,float y,float feet,float height,bool dynamic,bool shelfCavities)const{
 perf::LeafScope queryProfile(perf::Fits);perf::count(perf::FitsCalls);
 auto*batch=CollisionQueryBatch::active(this);float value;uint32_t flags=uint32_t(dynamic)|(uint32_t(shelfCavities)<<1);
 if(batch&&batch->find(CollisionQueryBatch::Fits,x,y,feet,height,flags,value))return value!=0;
 bool result=fitsUncached(x,y,feet,height,dynamic,shelfCavities);
 if(batch)batch->store(CollisionQueryBatch::Fits,x,y,feet,height,flags,result?1.f:0.f);
 return result;
}
bool World::crateBlocks(float x,float y,float feet,float height,int except)const{
 for(size_t i=0;i<m_pushCrates.size();++i){if(int(i)==except)continue;const auto& c=m_pushCrates[i];const float half=c.size*.5f;
  if(std::fabs(x-c.position.x)<half&&std::fabs(y-c.position.y)<half&&feet<c.z+c.size-.025f&&feet+height>c.z+.025f)return true;}
 return false;
}
bool World::fitsUncached(float x,float y,float feet,float height,bool dynamic,bool shelfCavities)const{
 perf::count(perf::FitsComputed);
 if(dynamic&&crateBlocks(x,y,feet,height))return false;
 if(dynamic)for(size_t i=0;i<actorTracks().size();++i){const auto& t=actorTracks()[i];const auto& p=m_actorPoses[i];if(t.platform&&std::fabs(x-p.position.x)<t.footprint.x*.5f&&std::fabs(y-p.position.y)<t.footprint.y*.5f&&feet<p.z-.025f&&feet+height>p.z-t.thickness)return false;}
 if(dynamic&&!m_elevators.empty()&&elevatorBlocks(x,y,0,feet,height))return false;
 if(!m_placements.empty()&&placedBlocks(x,y,0,feet,height,dynamic))return false;
 if(dynamic&&insideCargoLift(x,y)&&feet<m_cargoLiftHeight-.025f&&feet+height>m_cargoLiftHeight-.18f)return false;
 if(dynamic&&insideCargoLift(x,y)&&feet<m_cargoLiftHeight+2.52f&&feet+height>m_cargoLiftHeight+2.4f)return false;
 if(dynamic&&insideLift(x,y)&&feet<m_liftHeight+2.8f&&feet+height>m_liftHeight-.25f){
  if(feet<m_liftHeight-.025f||feet+height>m_liftHeight+2.605f)return false;
  if(x<10.12f||x>13.88f)return false;
  bool northOpen=m_liftPhase==LiftPhase::Ready&&x>11&&x<13;
  bool southOpen=m_liftPhase==LiftPhase::Crashed&&m_liftTimer>=3.65f&&x>11&&x<13;
  if((y<10.12f&&!northOpen)||(y>13.88f&&!southOpen))return false;
 }
 if(hasTerrain()){
  TerrainColumn density(m_terrainDensity,m_terrainTops,x,y,m_terrainCuts);
  if(feet-.125f<density.airTop()||feet+height>128.f+.005f){
   float support=terrainFloor(feet+.03f,density),ceiling=terrainCeiling(feet,feet+height,density);
   if(feet<support-.025f||feet+height>ceiling+.005f)return false;
   for(float z=feet+.04f;z<feet+height-.02f;z+=.16f)if(density(z)>0)return false;
  }
  char terrainTile=tile(int(std::floor(x)),int(std::floor(y)));
  if(terrainTile=='#'||terrainTile=='C'||terrainTile=='B'||terrainTile=='T'){
   float base=floorHeight(x,y),top=terrainTile=='#'?wallHeight(int(std::floor(x)),int(std::floor(y))):base+(terrainTile=='C'?.60f:terrainTile=='B'?1.1f:2.62f);
   if(feet<top-.025f&&feet+height>base+.005f)return false;
  }
 }else if(feet<supportHeight(x,y,dynamic,shelfCavities)-.025f||feet+height>clearanceHeight(x,y,feet)+.005f)return false;
 for(auto index:collisionCandidates(0,x,y)){const auto&f=m_fixtures[index];if(f.solid&&insideFixtureCandidate(index,x,y)){
  float base=floorHeight(f.position.x,f.position.y)+f.base;
  if(shelfCavities||paddedFixture(f.model)){
   float above=fixtureSurface(f,x,y,feet,true),below=fixtureSurface(f,x,y,feet,false);
   // A surface intersects this vertical segment, or the point starts inside it (padding: deeper than it gives).
   const float give=paddedFixture(f.model)&&model::propSize[f.model][2]>0?model::soft[f.model][1]*f.height/model::propSize[f.model][2]*1.4f:0.f;
   if(above<feet+height-.005f||below>feet+.025f+give)return false;
  }else if(feet<base+f.height-.025f&&feet+height>base+.005f)return false;
 }}
 for(auto index:collisionCandidates(1,x,y)){const auto&p=m_props[index];if(std::fabs(x-p.position.x)<p.halfSize.x&&std::fabs(y-p.position.y)<p.halfSize.y){float base=floorHeight(p.position.x,p.position.y)+p.base;if(feet<base+p.height-.025f&&feet+height>base+.005f)return false;}}
 for(auto index:structureIndices(x,y)){auto&s=m_structures[index];if(s.solid&&x>=s.x1&&x<s.x2&&y>=s.y1&&y<s.y2&&feet<s.top-.025f&&feet+height>s.bottom+.005f&&!paneColumnOpen(index,x,y,std::max(feet,s.bottom+.005f),std::min(feet+height,s.top-.025f)-std::max(feet,s.bottom+.005f)))return false;}
 for(auto index:collisionCandidates(2,x,y)){const auto&t=m_terminals[index];if(!dynamic&&hasLift()&&t.control)continue;float base=floorHeight(t.position.x,t.position.y)+t.z;if(insideTerminal(*this,t,x,y)&&feet<base+terminalHeight(*this,t,x,y)-.025f&&feet+height>base)return false;}
 return true;
}
// A body is asked about at nine points, 20 cm apart. A mesh fence is 6 cm thick. For a year every route planner in the
// game walked straight through it, and then the legs stood there with their nose in the wire.
bool World::thinFixtureSegmentClear(Vec2 start,float feet,Vec2 goal,float height,float radius)const{
 for(const size_t index:m_thinFixtures){if(index>=m_fixtures.size())return true;const auto& f=m_fixtures[index];if(!f.solid||paddedFixture(f.model))continue;
  const float hx=f.width*f.core*.5f+radius-.02f,hy=f.depth*f.core*.5f+radius-.02f,far=hx+hy;
  if(std::min(start.x,goal.x)>f.position.x+far||std::max(start.x,goal.x)<f.position.x-far||std::min(start.y,goal.y)>f.position.y+far||std::max(start.y,goal.y)<f.position.y-far)continue;
  const float base=floorHeight(f.position.x,f.position.y)+f.base;if(base+f.height<=feet+.265f||base>=feet+height-.005f)continue;
  const Vec2 turn=m_fixtureRotation[index];auto local=[&](Vec2 p){const Vec2 d=p-f.position;return Vec2{d.x*turn.x-d.y*turn.y,d.x*turn.y+d.y*turn.x};};
  const Vec2 a=local(start),b=local(goal);
  // Already up against it: along it or away is fine, out the other side is not.
  if(std::fabs(a.x)<hx&&std::fabs(a.y)<hy){const bool flat=f.depth<=f.width;if((flat?a.y*b.y:a.x*b.x)<0)return false;continue;}
  if(rayBoxFraction({a.x,a.y,0},{b.x-a.x,b.y-a.y,0},{-hx,-hy,-1},{hx,hy,1})<1)return false;}
 return true;
}
bool World::structureSegmentClear(Vec2 start,float feet,Vec2 goal,float height,bool indexed,float radius)const{
 if(!placedSegmentClear(start,feet,goal,height,radius))return false;
 auto clear=[&](const Structure&s){
   if(!s.solid||s.x2<=s.x1||s.y2<=s.y1||s.top<=s.bottom)return true;
  if(s.top<=feet+.265f||s.bottom>=feet+height-.005f)return true;
  return !(rayBoxFraction({start.x,start.y,feet},{goal.x-start.x,goal.y-start.y,0},
    {s.x1-radius+.0001f,s.y1-radius+.0001f,s.bottom-height+.005f},{s.x2+radius-.0001f,s.y2+radius-.0001f,s.top-.025f})<1);
 };
  float lowX=std::min(start.x,goal.x)-radius-.0001f,lowY=std::min(start.y,goal.y)-radius-.0001f;
  float highX=std::max(start.x,goal.x)+radius+.0001f,highY=std::max(start.y,goal.y)+radius+.0001f;
 auto all=[&]{for(const auto&s:m_structures)if(!clear(s))return false;return true;};
 // Sweeps outside the indexed map and long diagonals use the full reference.
 if(!indexed||!m_collisionCandidatesEnabled||m_structureCells.size()!=Width*Height||!(lowX>=0&&lowY>=0&&highX<Width&&highY<Height))return all();
 int x0=int(std::floor(lowX)),y0=int(std::floor(lowY)),x1=int(std::floor(highX)),y1=int(std::floor(highY));
 if((x1-x0+1)*(y1-y0+1)>64)return all();
 for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x)for(auto index:m_structureCells[y*Width+x])if(!clear(m_structures[index]))return false;
 return true;
}
bool World::railBlocksHull(float x,float y,float radius,float feet,float height)const{
 if(m_structureCells.empty())return false;
 int x0=std::max(0,int(std::floor(x-radius))),x1=std::min(Width-1,int(std::floor(x+radius)));
 int y0=std::max(0,int(std::floor(y-radius))),y1=std::min(Height-1,int(std::floor(y+radius)));
 for(int cy=y0;cy<=y1;++cy)for(int cx=x0;cx<=x1;++cx)for(auto index:m_structureCells[cy*Width+cx]){
   const auto&s=m_structures[index];if(!s.solid||(!s.rail&&!isBreakableStructure(index)))continue;
  if(x+radius<=s.x1||x-radius>=s.x2||y+radius<=s.y1||y-radius>=s.y2)continue;
  if(feet<s.top-.025f&&feet+height>s.bottom+.005f)return true;
 }
 return false;
}
bool World::structureBlocksHull(float x,float y,float radius,float feet,float height)const{
 if(!m_placements.empty()&&placedBlocks(x,y,radius,feet,height))return true;
 auto blocks=[&](const Structure&s){return s.solid&&s.x2>s.x1&&s.y2>s.y1&&
  x+radius>s.x1+.0001f&&x-radius<s.x2-.0001f&&y+radius>s.y1+.0001f&&y-radius<s.y2-.0001f&&
  feet<s.top-.025f&&feet+height>s.bottom+.005f;};
 if(!m_collisionCandidatesEnabled||m_structureCells.empty()){for(const auto&s:m_structures)if(blocks(s))return true;return false;}
 int x0=std::max(0,int(std::floor(x-radius))),x1=std::min(Width-1,int(std::floor(x+radius)));
 int y0=std::max(0,int(std::floor(y-radius))),y1=std::min(Height-1,int(std::floor(y+radius)));
 for(int cy=y0;cy<=y1;++cy)for(int cx=x0;cx<=x1;++cx)for(auto index:m_structureCells[cy*Width+cx])if(blocks(m_structures[index]))return true;
 return false;
}
void World::setCargoLiftHeight(float z){
 float delta=z-m_cargoLiftHeight;m_cargoLiftHeight=z;
 for(auto&light:m_lights)if(light.cargoLift)light.z+=delta;
}
std::vector<Span> World::spansAt(int x,int y)const{
 std::vector<Span> result;spansAt(x,y,result);return result;
}
void World::spansAt(int x,int y,std::vector<Span>& result)const{
 spansAtIndexed(x,y,result);if(collisionVerify())verifyCollision(3,sameSpans(result,spansAtReference(x,y)));
}
void World::spansAtIndexed(int x,int y,std::vector<Span>& result)const{
 perf::count(perf::SpansAt);
 float px=x+.5f,py=y+.5f,roof=ceilingHeight(px,py);thread_local std::vector<std::pair<float,float>> solids;solids.clear();solids.push_back({-100.f,supportHeight(px,py)});
 for(auto index:collisionCandidates(0,px,py)){const auto&f=m_fixtures[index];if(f.solid&&f.base>.025f&&insideFixtureCandidate(index,px,py)){float base=floorHeight(px,py)+f.base;solids.push_back({base,base+f.height});}}
 for(auto index:collisionCandidates(1,px,py)){const auto&p=m_props[index];if(p.base>.025f&&std::fabs(px-p.position.x)<p.halfSize.x&&std::fabs(py-p.position.y)<p.halfSize.y){float base=floorHeight(px,py)+p.base;solids.push_back({base,base+p.height});}}
 for(auto index:structureIndices(px,py)){auto&s=m_structures[index];if(s.solid&&px>=s.x1&&px<s.x2&&py>=s.y1&&py<s.y2)solids.push_back({s.bottom,s.top});}
 std::sort(solids.begin(),solids.end());result.clear();float bottom=-100.f;
 for(auto solid:solids){if(solid.first>bottom)result.push_back({bottom,solid.first,0});bottom=std::max(bottom,solid.second);}
 if(bottom<roof)result.push_back({bottom,roof,0});return;
}
bool World::solidReference(float x, float y) const {

    for(const auto&fixture:m_fixtures)if(fixture.solid&&insideFixture(fixture,x,y,.2f))return true;
    for(auto&p:m_props)if(std::fabs(x-p.position.x)<p.halfSize.x+.2f&&std::fabs(y-p.position.y)<p.halfSize.y+.2f)return true;
    for(auto&terminal:m_terminals)if(terminal.z==0&&int(x)==int(terminal.position.x)&&int(y)==int(terminal.position.y))return true;
    const char t = tile(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)));
    return t=='#'||t=='C'||t=='B'||t=='T';
}
bool World::wallSpaceFreeReference(Vec2 center,Vec2 along,float width,float bottom,float top)const{
 Vec2 normal{-along.y,along.x};
 for(auto&f:m_fixtures){float base=floorHeight(f.position.x,f.position.y)+f.base;if(base>=top||base+f.height<=bottom)continue;
  Vec2 a{std::cos(f.yaw),-std::sin(f.yaw)},b{-a.y,a.x},delta=f.position-center;
  float tangentExtent=std::fabs(dot(along,a))*f.width*.5f+std::fabs(dot(along,b))*f.depth*.5f;
  float normalExtent=std::fabs(dot(normal,a))*f.width*.5f+std::fabs(dot(normal,b))*f.depth*.5f;
  if(std::fabs(dot(delta,along))<tangentExtent+width*.5f+.02f&&std::fabs(dot(delta,normal))<normalExtent+.06f)return false;
 }return true;
}
float World::clearanceAboveReference(float x,float y,float feet)const{
 float ceiling=hasTerrain()?std::min(clearanceHeight(x,y,feet),terrainSurfaceAbove(x,y,feet)):clearanceHeight(x,y,feet);
 for(auto&f:m_fixtures)if(f.solid&&insideFixture(f,x,y)){
  float base=floorHeight(f.position.x,f.position.y)+f.base;
  if(f.model==7)for(float tier:ShelfTiers){float underside=base+f.height*tier-.045f;if(underside>feet+.025f)ceiling=std::min(ceiling,underside);}
  else if(base>feet+.025f)ceiling=std::min(ceiling,base);
 }
 for(auto&p:m_props)if(std::fabs(x-p.position.x)<p.halfSize.x&&std::fabs(y-p.position.y)<p.halfSize.y){float base=floorHeight(p.position.x,p.position.y)+p.base;if(base>feet+.025f)ceiling=std::min(ceiling,base);}
 if(insideLift(x,y)&&feet<m_liftHeight+2.6f)ceiling=std::min(ceiling,m_liftHeight+2.6f);
 if(insideCargoLift(x,y)&&feet<m_cargoLiftHeight+2.4f)ceiling=std::min(ceiling,m_cargoLiftHeight+2.4f);
 if(!m_elevators.empty())ceiling=std::min(ceiling,elevatorCeiling(x,y,feet));
 if(!m_placements.empty())ceiling=std::min(ceiling,placedCeiling(x,y,feet));
 for(const auto& c:m_pushCrates)if(std::fabs(x-c.position.x)<c.size*.5f&&std::fabs(y-c.position.y)<c.size*.5f&&c.z>=feet+.025f)ceiling=std::min(ceiling,c.z);
 for(auto index:structureIndices(x,y)){auto&s=m_structures[index];if(s.solid&&x>=s.x1&&x<s.x2&&y>=s.y1&&y<s.y2&&s.bottom>=feet+.025f&&!paneColumnOpen(index,x,y,s.bottom,s.top-s.bottom))ceiling=std::min(ceiling,s.bottom);}
 for(auto&t:m_terminals){float base=floorHeight(t.position.x,t.position.y)+t.z;if(base>feet+.025f&&insideTerminal(*this,t,x,y))ceiling=std::min(ceiling,base);}
 return ceiling;
}
std::vector<Span> World::spansAtReference(int x,int y)const{

 float px=x+.5f,py=y+.5f,roof=ceilingHeight(px,py);std::vector<std::pair<float,float>> solids={{-100.f,supportHeight(px,py)}};
 for(auto&f:m_fixtures)if(f.solid&&f.base>.025f&&insideFixture(f,px,py)){float base=floorHeight(px,py)+f.base;solids.push_back({base,base+f.height});}
 for(auto&p:m_props)if(p.base>.025f&&std::fabs(px-p.position.x)<p.halfSize.x&&std::fabs(py-p.position.y)<p.halfSize.y){float base=floorHeight(px,py)+p.base;solids.push_back({base,base+p.height});}
 for(auto index:structureIndices(px,py)){auto&s=m_structures[index];if(s.solid&&px>=s.x1&&px<s.x2&&py>=s.y1&&py<s.y2)solids.push_back({s.bottom,s.top});}
 std::sort(solids.begin(),solids.end());std::vector<Span> result;float bottom=-100.f;
 for(auto solid:solids){if(solid.first>bottom)result.push_back({bottom,solid.first,0});bottom=std::max(bottom,solid.second);}
 if(bottom<roof)result.push_back({bottom,roof,0});return result;
}
bool World::destroyTile(int x,int y){if(x<0||y<0||x>=Width||y>=Height||m_layers.empty()||tile(x,y)=='.')return false;if(tile(x,y)!='C'&&tile(x,y)!='B')return false;m_destroyedTiles.push_back({x,y});m_lightSolids.clear();m_lightNodes.clear();return true;}
}

namespace retro {
float World::fixtureSurface(const Fixture&f,float x,float y,float feet,bool ceiling)const{
 float base=floorHeight(f.position.x,f.position.y)+f.base,result=ceiling?1000.f:-100.f;
 float dx=x-f.position.x,dy=y-f.position.y,c=std::cos(f.yaw),s=std::sin(f.yaw),u=std::fabs(dx*c-dy*s),v=std::fabs(dx*s+dy*c);
 auto slab=[&](float lo,float hi){lo+=base;hi+=base;if(ceiling){if(hi>feet+.025f)result=std::min(result,std::max(feet,lo));}else if(lo<=feet+.025f)result=std::max(result,hi);};
 bool table=f.model==model::desk||f.model==model::desk_corner||f.model==model::wooden_table||f.model==model::fur_dining_table;
 bool chair=f.model==model::platform_chair||f.model==model::office_chair||f.model==model::wooden_chair||f.model==model::lab_boardroom_chair||f.model==model::med_wheelchair;
 if(f.model==model::metal_shelf){for(float t:ShelfTiers)slab(f.height*t-.045f,f.height*t);if(u>f.width*.5f-.04f&&v>f.depth*.5f-.04f)slab(0,f.height);}
 // Racks with open shelves. They were solid bricks once, and everything on them stood inside the brick.
 else if(const auto* rack=openRack(f.model)){for(float t:rack->tiers)slab(f.height*(t-rack->thick),f.height*t);if(u>f.width*.5f-.04f&&v>f.depth*.5f-.04f)slab(0,f.height);}
 else if(f.model==model::bookcase){for(float t:{.013196f,.208428f,.405952f,.60448f,.804564f,1.f})slab(f.height*(t-.009f),f.height*t);if(u>f.width*.5f-.025f||dy*c+dx*s>f.depth*.5f-.025f)slab(0,f.height);}
 else if(f.model==model::office_bookcase){for(float t:{.012f,.2624f,.534f,.7668f,1.f})slab(f.height*t-.03f,f.height*t);if(u>f.width*.5f-.025f||dy*c+dx*s>f.depth*.5f-.025f)slab(0,f.height);}
 else if(table){slab(f.height-.065f,f.height);if(u>f.width*.5f-.07f&&v>f.depth*.5f-.07f)slab(0,f.height);}
 else if(chair){float seat=f.model==model::med_wheelchair?.57f:f.model==model::platform_chair?.525f:.5f;slab(f.height*(seat-.07f),f.height*seat);if(u>f.width*.5f-.055f&&v>f.depth*.5f-.055f)slab(0,f.height*.5f);if(dy*c+dx*s>f.depth*.5f-.07f)slab(f.height*.5f,f.height);}
 else if(f.model==model::med_crash_cart){slab(f.height*.18f,f.height*.21f);slab(f.height*.77f,f.height*.809f);if(u>f.width*.5f-.035f&&v>f.depth*.5f-.035f)slab(0,f.height);}
 else if(f.model==model::office_file_cabinet_open){for(float t:{.04f,.5f,1.f})slab(f.height*t-.03f,f.height*t);if(u>f.width*.5f-.04f||dy*c+dx*s>f.depth*.5f-.04f)slab(0,f.height);}
 else if(paddedFixture(f.model)&&model::propSize[f.model][0]>0&&model::propSize[f.model][1]>0&&model::propSize[f.model][2]>0){
  const auto&k=model::soft[f.model];const auto&own=model::propSize[f.model];const float mx=(dx*c-dy*s)*own[0]/f.width,mz=(dx*s+dy*c)*own[1]/f.depth;
  if(mx>=k[2]&&mx<=k[3]&&mz>=k[4]&&mz<=k[5])slab(0,f.height*k[0]/own[2]);else slab(0,f.height);}
 else slab(0,f.height);
 return result;
}
// --- Leads: each cable a verlet rope -------------------------------------------------------------
// The test set's sockets (the octagonal binding posts on its front, + on the left facing them) and
// its pilot lens on the front plate above and between them; the cell's binding posts on its lid
// (build_resonance_cells.py POST), on the charged and the spent cell and on a pulled cap.
std::span<const LeadPort> leadPorts(){
 static const LeadPort ports[]={
  {model::lab_field_meter,"+",{-.030f,-.1485f,.0555f},{0,-1,0}},{model::lab_field_meter,"-",{.030f,-.1485f,.0555f},{0,-1,0}},{model::lab_field_meter,"lamp",{0,-.1335f,.086f},{0,-1,0}},
  {model::anl_cell_charged,"+",{-.048f,0,.405f},{0,0,1}},{model::anl_cell_charged,"-",{.048f,0,.405f},{0,0,1}},
  {model::anl_cell_spent,"+",{-.048f,0,.405f},{0,0,1}},{model::anl_cell_spent,"-",{.048f,0,.405f},{0,0,1}},
  {model::anl_cell_cap,"+",{-.048f,0,.140f},{0,0,1}},{model::anl_cell_cap,"-",{.048f,0,.140f},{0,0,1}}};
 return ports;}
int leadPort(int model,std::string_view name){const auto p=leadPorts();for(size_t i=0;i<p.size();++i)if(p[i].model==model&&p[i].name==name)return int(i);return -1;}
Point3 fixturePort(const Fixture& f,const LeadPort& port,float floor,Point3* out){
 // As Scene3D places the fixture's model: its frame turned by -yaw, at its own size.
 const auto&s=model::size[f.model];const float c=std::cos(f.yaw),n=std::sin(f.yaw),x=port.at.x*f.width/s[0],y=port.at.y*f.depth/s[1];
 if(out)*out={port.out.x*c+port.out.y*n,-port.out.x*n+port.out.y*c,port.out.z};
 return {f.position.x+x*c+y*n,f.position.y-x*n+y*c,floor+f.base+port.at.z*f.height/s[2]};}
Point3 propPort(int model,float width,float depth,float height,const LeadPort& port){const auto&s=model::size[model];return {port.at.x*width/s[0],port.at.y*depth/s[1],port.at.z*height/s[2]};}
std::string seatTestLead(AuthoredMapData& m,Lead& l,int panel,std::string_view socket,std::string_view terminal){
 const auto ports=leadPorts();const float floor=m.layers.empty()?0.f:m.layers.front().elevation;
 if(panel>=0){if(panel>=int(m.fixtures.size()))return "no fixture "+std::to_string(panel)+" for its panel";const auto&f=m.fixtures[size_t(panel)];
  const int s=leadPort(f.model,socket);if(s<0||socket=="lamp")return "fixture "+std::to_string(panel)+" has no socket '"+std::string(socket)+"'";
  l.panel=panel;l.socketPort=s;l.anchor=fixturePort(f,ports[size_t(s)],floor,&l.socket);
  // One pilot a panel, lit while the circuit holds: any lead on it tearing sets its state.
  for(const auto&o:m.leads)if(o.panel==panel&&o.lamp>=0&&&o!=&l)l.lamp=o.lamp;
  if(const int lens=leadPort(f.model,"lamp");l.lamp<0&&lens>=0){Point3 up{};const auto p=fixturePort(f,ports[size_t(lens)],floor,&up)+up*.008f;
   WorldLight pilot{{p.x,p.y},p.z,WorldLightMount::Bare};pilot.intensity=.12f;pilot.range=.9f;pilot.kelvin=1900;pilot.gel={1,.3f,.07f};pilot.shadows=false;
   pilot.enabledState=stateId("lead_circuit/"+m.name+"/"+std::to_string(panel));pilot.invert=true;l.lamp=int(m.lights.size());m.lights.push_back(pilot);}
  // A lead already pulled off leaves its panel dark from the start.
  if(l.loose&&l.lamp>=0)m.lights[size_t(l.lamp)].enabledState=0;}
 if(!terminal.empty()){if(l.prop<0||l.prop>=int(m.clutterSpawns.size()))return "a terminal needs the prop it is on";const auto&c=m.clutterSpawns[size_t(l.prop)];
  const int t=leadPort(c.model,terminal);if(t<0)return "prop "+std::to_string(l.prop)+" has no terminal '"+std::string(terminal)+"'";
  l.terminalPort=t;l.offset=propPort(c.model,c.width,c.depth,c.height,ports[size_t(t)]);l.terminal=ports[size_t(t)].out;}
 return {};}
namespace {
// Fixed 1/120 s steps: a frame runs one or two. Damping (air and the cable's own
// stiffness) lets a dropped lead swing a few times and come to rest in about three seconds.
constexpr float LeadStep=1.f/120,LeadGravity=9.81f,LeadDamping=1.8f,LeadBend=.8f;
int leadPointCount(float length){return std::clamp(int(std::lround(length/.08f))+1,10,16);}
float leadSpan(Point3 a,Point3 b){auto d=b-a;return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}
float leadDot(Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Point3 ropeAnchor(const Lead& l,const LeadRope& r){return r.anchorOverride?r.liveAnchor:l.anchor;}
// How far a plug's boot holds the cable off the clip's face before it bends away: about half a
// segment, at most 5 cm.
float leadBoot(float segment){return std::min(segment*.45f,.05f);}
// How far `p` must move to leave the prop's box grown by `grow`, out through the nearest face.
Point3 leadBodyExit(const LeadBody& b,Point3 p,float grow){
 const auto d=p-b.centre;int face=-1;float least=1e9f,side=1;
 for(int j=0;j<3;++j){const float q=leadDot(d,b.axis[j]),depth=b.half[j]+grow-std::fabs(q);if(depth<=0)return {};if(depth<least){least=depth;face=j;side=q<0?-1.f:1.f;}}
 return b.axis[face]*(least*side);
}
// What a test lead's plugs hold still besides the anchor and the clip: the point its socket's
// boot holds a segment straight out along `socket`, and, seated on a terminal, the point a
// segment out of its right-angle plug: PlugHead up the post's axis (as the prop is turned) and
// level from there, swivelled toward `toward` (where the cable runs), so the cable leaves the
// plug in line with its boot. Torn, the plug is still on the cable's end: that point carries its weight.
struct LeadPins{bool gland=false,seated=false;Point3 glandAt{},plugAt{},up{};};
LeadPins leadPins(const Lead& l,size_t n,float segment,const Point3* end,const LeadBody* body,Point3 toward,Point3 anchor){
 LeadPins p;if(n<5)return p;
 if(const float g=std::sqrt(leadDot(l.socket,l.socket));g>1e-6f){p.gland=true;p.glandAt=anchor+l.socket*(segment/g);}
 if(end&&l.plugged()){const auto&t=l.terminal;Point3 up=body?body->axis[0]*t.x+body->axis[1]*t.y+body->axis[2]*t.z:t;
  if(const float u=std::sqrt(leadDot(up,up));u>1e-6f){up=up*(1/u);auto side=toward-*end;side=side-up*leadDot(side,up);float s=std::sqrt(leadDot(side,side));
   if(s<1e-4f){side=std::fabs(up.z)<.9f?Point3{-up.y,up.x,0}:Point3{1,0,0};side=side-up*leadDot(side,up);s=std::sqrt(leadDot(side,side));}
   p.seated=true;p.up=up;p.plugAt=*end+up*Lead::PlugHead+side*(std::sqrt(std::max(segment*segment-Lead::PlugHead*Lead::PlugHead,0.f))/s);}}
 return p;}
// How freely a point moves: 0 held (anchor, clip, the plugs' pins), a torn plug's end a third.
float leadWeight(const Lead& l,const LeadPins& p,size_t k,size_t n,bool end){return k==0||(p.gland&&k==1)||(end&&k==n-1)||(p.seated&&k==n-2)?0.f:!end&&k==n-1&&l.plugged()?.35f:1.f;}
// Keep a clipped cable off its prop (its box brought down to the clip's level). The point beside
// the clip stands off the clip's face, as a plug's boot holds a lead out of its terminal (a
// seated plug holds it already); then each point, and the cable between points (five samples a
// segment), is pushed out of the box, the held points fixed.
void clearLeadBody(LeadRope& r,const LeadBody& prop,float radius,float segment,const LeadPins& pins){
 const size_t n=r.points.size();if(n<3)return;
 int face=2;float side=1;const auto b=leadBodyAtClip(prop,r.points[n-1],&face,&side);const auto normal=b.axis[face]*side;auto&boot=r.points[n-2];
 if(!pins.seated){const float out=leadDot(boot-b.centre,normal),need=b.half[face]+radius+leadBoot(segment);if(out<need)boot=boot+normal*(need-out);}
 for(size_t k=0;k+2<n;++k){auto&a=r.points[k];auto&c=r.points[k+1];const float wa=k==0||(pins.gland&&k==1)?0.f:1.f,wc=pins.seated&&k+1==n-2?0.f:1.f;
  for(float t:{0.f,.25f,.5f,.75f,1.f}){const float ca=wa*(1-t),cc=wc*t,s=ca*ca+cc*cc;if(s<1e-6f)continue;const auto exit=leadBodyExit(b,a+(c-a)*t,radius);
   if(exit.x!=0||exit.y!=0||exit.z!=0){a=a+exit*(ca/s);c=c+exit*(cc/s);}}}
}
// One step: integrate, hold each segment to its length (alternating sweeps from both ends,
// the pinned ends immovable), its bends to its stiffness and the cable off the clipped prop,
// then the floor and solids under it.
void stepLeadRope(const World& w,const Lead& l,LeadRope& r,float h,const Point3* end,const LeadBody* body,float damping){
 const size_t n=r.points.size();const float segment=l.length/float(n-1),keep=std::exp(-damping*h);const Point3 anchor=ropeAnchor(l,r);
 const auto pins=leadPins(l,n,segment,end,body,r.points[n-3],anchor);r.plugUp=pins.up;auto weight=[&](size_t k){return leadWeight(l,pins,k,n,end!=nullptr);};
 auto pin=[&]{r.points[0]=r.previous[0]=anchor;if(pins.gland)r.points[1]=r.previous[1]=pins.glandAt;if(pins.seated)r.points[n-2]=r.previous[n-2]=pins.plugAt;};pin();
 // A clip pulled past the cable's length: the lead runs taut and straight between its boots, off its prop.
 if(end&&leadSpan(anchor,*end)>=l.length){const size_t a=pins.gland?1:0,b=pins.seated?n-2:n-1;const Point3 from=r.points[a],to=pins.seated?pins.plugAt:*end;
  for(size_t k=a;k<=b;++k)r.points[k]=from+(to-from)*(float(k-a)/float(b-a));r.points[n-1]=*end;if(body)clearLeadBody(r,*body,l.radius,segment,pins);r.previous=r.points;return;}
 for(size_t k=1;k<n;++k)if(weight(k)>0){auto v=(r.points[k]-r.previous[k])*keep;r.previous[k]=r.points[k];r.points[k]=r.points[k]+v+Point3{0,0,-LeadGravity*h*h};}
 if(end){r.previous[n-1]=r.points[n-1];r.points[n-1]=*end;}
 for(int pass=0;pass<10;++pass){for(size_t j=0;j+1<n;++j){const size_t s=pass%2?n-2-j:j;auto&a=r.points[s];auto&b=r.points[s+1];
   const float wa=weight(s),wb=weight(s+1);if(wa+wb<=0)continue;auto d=b-a;float span=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(span<1e-6f)continue;
   auto fix=d*((span-segment)/(span*(wa+wb)));a=a+fix*wa;b=b-fix*wb;}
  // The cable's own stiffness: two segments on, points stay at least 1.6 segments apart, so no
  // point turns it more than about 75 degrees and a bend out of a boot or over an edge is a curve.
  for(size_t j=0;j+2<n;++j){auto&a=r.points[j];auto&c=r.points[j+2];const float wa=weight(j),wc=weight(j+2),least=segment*LeadBend*2;if(wa+wc<=0)continue;
   auto d=c-a;const float span=std::sqrt(leadDot(d,d));if(span>=least||span<1e-6f)continue;auto fix=d*((span-least)/(span*(wa+wc)));a=a+fix*wa;c=c-fix*wc;}
  if(body&&end)clearLeadBody(r,*body,l.radius,segment,pins);}
 for(size_t k=1;k<n;++k){if(weight(k)<=0)continue;auto&p=r.points[k];const auto&was=r.previous[k];if(p.x<0||p.y<0||p.x>=World::Width||p.y>=World::Height)continue;
  // Into a cabinet, a bench or a wall: back out the way it came.
  if(!w.fits(p.x,p.y,p.z-l.radius,l.radius*2,false,true)&&w.fits(was.x,was.y,p.z-l.radius,l.radius*2,false,true)){p.x=was.x;p.y=was.y;}
  const float floor=w.supportBelow(p.x,p.y,std::max(p.z,was.z)+.02f)+l.radius;
  // Lying on the floor or a bench top it grips: a creep under 15 cm/s stops dead (a cable
  // draped over an edge stays put); dragged faster, half its sideways speed goes each step.
  if(p.z<floor){p.z=floor;const float dx=p.x-was.x,dy=p.y-was.y;
   if(dx*dx+dy*dy<.15f*h*.15f*h){p.x=was.x;p.y=was.y;r.previous[k]=p;}else r.previous[k]={p.x-dx*.5f,p.y-dy*.5f,p.z};}
 }
}
}
void World::hangLead(int i,const Point3* end,const LeadBody* body){
 const auto&l=leads().at(size_t(i));auto&r=m_leadRopes.at(size_t(i));const int n=leadPointCount(l.length);const float segment=l.length/float(n-1);const Point3 anchor=ropeAnchor(l,r);
 // A socketed lead hangs from the end of its boot, a segment out of the socket.
 const auto pins=leadPins(l,size_t(n),segment,end,body,l.socketed()?anchor+l.socket*segment:anchor,anchor);const int first=pins.gland?1:0;r.plugUp=pins.up;
 r.points.assign(size_t(n),anchor);if(pins.gland)r.points[1]=pins.glandAt;const Point3 a=r.points[size_t(first)];
 // On a prop the cable leaves its clip straight out of the face (seated on a terminal, up out
 // of its plug) for a segment and hangs from there.
 Point3 b=end?*end:a;float cable=l.length-segment*float(first);
 if(pins.seated){b=pins.plugAt;cable-=segment;}else if(end&&body){int face=2;float side=1;leadBodyAtClip(*body,*end,&face,&side);b=*end+body->axis[face]*(side*segment);cable-=segment;}
 if(end&&leadSpan(a,b)<cable*.999f){
  // A parabola through both ends, sagged until its arc is the cable's length
  // (within millimetres of the catenary it hangs in), laid out evenly along it.
  constexpr int fine=64;std::array<Point3,fine+1> curve{};
  auto bend=[&](float sag){float arc=0;for(int k=0;k<=fine;++k){float s=float(k)/fine;curve[size_t(k)]=a+(b-a)*s-Point3{0,0,sag*4*s*(1-s)};if(k)arc+=leadSpan(curve[size_t(k-1)],curve[size_t(k)]);}return arc;};
  float lo=0,hi=l.length;for(int k=0;k<40;++k){float mid=(lo+hi)*.5f;(bend(mid)<cable?lo:hi)=mid;}bend(lo);
  float walked=0;size_t k=1;
  for(int p=first+1;p<n-1;++p){const float want=segment*float(p-first);while(k<fine&&walked+leadSpan(curve[k-1],curve[k])<want){walked+=leadSpan(curve[k-1],curve[k]);++k;}
   const float piece=leadSpan(curve[k-1],curve[k]);r.points[size_t(p)]=curve[k-1]+(curve[k]-curve[k-1])*(piece>1e-6f?std::clamp((want-walked)/piece,0.f,1.f):0.f);}
  r.points.back()=*end;
 }else if(end)for(int p=first;p<n;++p)r.points[size_t(p)]=a+(*end-a)*(float(p-first)/float(n-1-first));
 else{
  // Limp: laid as a dropped cable lies. Each point hangs straight down from the last onto what
  // is under it there, as far as a segment goes, and the rest of the segment runs along the lie
  // over what it rests on, so the cable runs off a bench's edge and down; a wall or a cabinet in
  // the way turns it aside. The lie: a loose lead's `end`; a torn one's out of its socket's boot,
  // else toward where its prop was put (its `end` is unused).
  Point3 toward=l.end;
  if(!l.loose&&l.prop>=0){if(std::hypot(l.socket.x,l.socket.y)>.3f*std::sqrt(leadDot(l.socket,l.socket)))toward=a+Point3{l.socket.x,l.socket.y,0};
   else if(l.prop<int(clutterSpawns().size())){const auto s=clutterSpawns()[size_t(l.prop)].position;toward={s.x,s.y,a.z};}}
  Vec2 run{toward.x-a.x,toward.y-a.y};const float along=length(run);run=along>.01f?run*(1/along):Vec2{1,0};
  auto open=[&](Point3 q){return q.x>=0&&q.y>=0&&q.x<Width&&q.y<Height&&fits(q.x,q.y,q.z-l.radius,l.radius*2,false,true);};
  Point3 p=a;
  for(int k=first+1;k<n;++k){const float under=supportBelow(p.x,p.y,p.z+.02f)+l.radius,drop=std::clamp(p.z-under,0.f,segment),flat=std::sqrt(std::max(segment*segment-drop*drop,0.f));p.z-=drop;
   if(flat>1e-4f)for(const Vec2 way:{run,Vec2{-run.y,run.x},Vec2{run.y,-run.x},run*-1.f})if(const Point3 q{p.x+way.x*flat,p.y+way.y*flat,p.z};open(q)){p=q;run=way;break;}
   r.points[size_t(k)]=p;}
 }
 // Never laid through the bench or cabinet under its sag: a point the shape puts inside one
 // starts on its top (the steps keep a cable out of solids only as it moves into them).
 {const float high=std::max(a.z,b.z)+.02f;for(size_t k=size_t(first)+1;k+1<r.points.size();++k){auto&p=r.points[k];
  if(!fits(p.x,p.y,p.z-l.radius,l.radius*2,false,true))p.z=std::max(p.z,supportBelow(p.x,p.y,high)+l.radius);}}
 r.previous=r.points;r.rest=0;
 // Limp, it is only laid: left awake, stepping lets it fall and settle with its own damping
 // (heavy damping here would hold an overhang out in the air, and asleep it would stay there).
 if(!end){r.sleeping=false;return;}
 // Heavy damping takes out what is left of the shape's error, so a map opens on still cables.
 for(int k=0;k<90;++k)stepLeadRope(*this,l,r,LeadStep,end,body,30.f);
 // A sag laid through the prop it ends on comes out over the prop's top as a hump: let it fall
 // (lightly damped, at most three seconds) until no free point stands 2 cm above both its ends.
 auto crest=[&]{float top=-1e9f;for(size_t k=size_t(first)+1;k+2<r.points.size();++k)top=std::max(top,r.points[k].z);return top;};
 const float rim=std::max(r.points[size_t(first)].z,r.points[r.points.size()-2].z)+.02f;
 for(int k=0;k<360&&crest()>rim;++k)stepLeadRope(*this,l,r,LeadStep,end,body,4.f);
 r.previous=r.points;r.sleeping=true;
}
float World::leadUnrest(int i,float seconds,const Point3* end,const LeadBody* body)const{
 const auto&l=leads().at(size_t(i));LeadRope r=m_leadRopes.at(size_t(i));if(r.points.size()<2)return 0;const auto start=r.points;r.previous=r.points;float moved=0;
 for(int k=0;k<int(seconds/LeadStep+.5f);++k){stepLeadRope(*this,l,r,LeadStep,end,body,LeadDamping);for(size_t j=0;j<start.size();++j)moved=std::max(moved,leadSpan(r.points[j],start[j]));}
 return moved;}
LeadPlug leadPlug(const Lead& l,const LeadRope& r,float support){
 const size_t n=r.points.size();if(n<2)return {};auto unit=[](Point3 v){const float s=std::sqrt(leadDot(v,v));return s>1e-6f?v*(1/s):Point3{};};
 auto crossed=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
 const Point3 end=r.points[n-1];
 if(!r.torn&&(r.plugUp.x!=0||r.plugUp.y!=0||r.plugUp.z!=0)){const auto up=unit(r.plugUp);return {end,up,unit(r.points[n-2]-(end+up*Lead::PlugHead))};}
 // Torn: hanging, the body stands out square to the cable, its pin down (gravity less its pull
 // along the cable); lying, it is on its side, square to the cable and level. It turns from one
 // to the other over the last 4 cm the end comes down to what it rests on.
 const auto side=unit(r.points[n-2]-end);auto down=Point3{0,0,-1}+side*side.z;if(leadDot(down,down)<1e-4f)down=crossed(side,{1,0,0});
 auto lie=crossed(side,{0,0,1});if(leadDot(lie,lie)<1e-4f)lie=crossed(side,{1,0,0});
 const float hang=std::clamp((end.z-support-l.radius)/.04f,0.f,1.f);const auto up=unit(unit(lie)*(1-hang)+unit(down)*-hang);
 LeadPlug p{end-up*Lead::PlugHead,up,side};
 // Lifted clear of what is under it: it lies on its body, not sunk to the cable's centre.
 if(const float low=leadPlugLowest(p,l.radius);low<support)p.tip.z+=support-low;
 return p;}
float leadPlugLowest(const LeadPlug& p,float radius){
 // As Scene3D draws it: the pin 13 mm out of the tip, the body to 31 mm up the axis (its widest
 // ring 1.56 radii), the boot from the head (PlugHead up) 42 mm toward the cable.
 auto low=[](Point3 a,Point3 b,float r){const auto d=b-a;const float s=std::sqrt(leadDot(d,d)),z=s>1e-6f?d.z/s:1.f;return std::min(a.z,b.z)-r*std::sqrt(std::max(0.f,1-z*z));};
 const Point3 head=p.tip+p.up*Lead::PlugHead;
 return std::min({low(p.tip-p.up*.013f,p.tip,.0026f),low(p.tip,p.tip+p.up*.031f,radius*1.56f),low(head+p.side*.004f,head+p.side*.042f,radius*1.32f)});}
void World::stepLead(int i,float dt,const Point3* end,const LeadBody* body){
 const auto&l=leads().at(size_t(i));auto&r=m_leadRopes.at(size_t(i));
 if(r.points.size()<2||r.previous.size()!=r.points.size()){hangLead(i,end,body);return;}
 if(dt<=0)return;
 const int steps=std::clamp(int(std::ceil(dt/LeadStep-.001f)),1,8);const float h=dt/float(steps);float fastest=0;
 for(int s=0;s<steps;++s){stepLeadRope(*this,l,r,h,end,body,LeadDamping);for(size_t k=1;k<r.points.size();++k)fastest=std::max(fastest,leadSpan(r.points[k],r.previous[k])/h);}
 for(const auto&p:r.points)if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)){hangLead(i,end,body);return;}
 // Still for half a second (nothing faster than 5 cm/s): asleep until its prop moves.
 r.rest=fastest<.05f?r.rest+dt:0.f;if(r.rest>.5f){r.sleeping=true;r.previous=r.points;}
}

const char* propJointWord(PropJointKind kind){switch(kind){case PropJointKind::Hinge:return "hinge";case PropJointKind::Ball:return "ball";case PropJointKind::Slider:return "slider";case PropJointKind::Weld:return "weld";
 case PropJointKind::Rope:return "rope";case PropJointKind::Chain:return "chain";case PropJointKind::Spring:return "spring";case PropJointKind::Distance:return "rod";case PropJointKind::Pulley:return "pulley";case PropJointKind::Winch:return "winch";}return "rope";}
bool parsePropJointWord(std::string_view w,PropJointKind& out){
 for(int k=0;k<=int(PropJointKind::Winch);++k)if(w==propJointWord(PropJointKind(k))){out=PropJointKind(k);return true;}
 if(w=="distance"){out=PropJointKind::Distance;return true;}return false;}
const char* clothWord(ClothKind kind){switch(kind){case ClothKind::Strap:return "strap";case ClothKind::Cable:return "cable";default:return "curtain";}}
bool parseClothWord(std::string_view w,ClothKind& out){
 for(int k=0;k<=int(ClothKind::Cable);++k)if(w==clothWord(ClothKind(k))){out=ClothKind(k);return true;}return false;}
}
