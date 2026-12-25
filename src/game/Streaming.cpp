#include "Game.h"
#include "ai/WalkQueryCache.h"
#include "../world/CampaignExport.h"
#include "../core/FrameProfile.h"
#include <algorithm>
#include <fstream>
namespace retro {
void Game::ensureChunk(int level){
 auto&chunk=m_chunks[level];if(chunk.resident)return;auto doors=chunk.world.doors();bool control=chunk.world.controlReleased();
 auto saved=chunk.world;chunk.world=makeWorld(level);chunk.world.restoreDynamic(saved);chunk.world.restoreDoors(doors);if(control)chunk.world.releaseControl();restoreCrates(chunk.world,level);chunk.resident=true;
}
World Game::previewChunkWorld(int level)const{
 const auto&saved=m_chunks[size_t(level)].world;World world=makeWorld(level);world.restoreDynamic(saved);world.restoreDoors(saved.doors());if(saved.controlReleased())world.releaseControl();restoreCrates(world,level);return world;
}
int Game::boundaryPartner(int level,const Door& door)const{
 // An entry door on the north edge pairs with a transfer door on the
 // neighbour's south edge and vice versa. Several doors may share an edge, so
 // match the nearest in world X instead of the first door with that role.
 auto origin=chunkOffset(m_level),otherOrigin=chunkOffset(level);
 float probeX=origin.x+(door.left+door.right)*.5f;
 const auto& doors=m_chunks[level].world.doors();int best=-1;float distance=2.f;
 for(int candidate=0;candidate<int(doors.size());++candidate){const auto& match=doors[candidate];
  if(!((door.entry&&match.transfer)||(door.transfer&&match.entry)))continue;
  float d=std::fabs(otherOrigin.x+(match.left+match.right)*.5f-probeX);if(d<distance){distance=d;best=candidate;}}
 return best;
}
void Game::useDoor(int index){
 auto door=m_world.doors()[index];m_world.toggleDoor(index);bool opening=!door.opening;
 if(door.entry||door.transfer){
  // Map numbers are authoring IDs, not spatial directions. Find
  // the chunk on the opposite side of this boundary in world coordinates.
  auto origin=chunkOffset(m_level);Vec2 probe{origin.x+(door.left+door.right)*.5f,origin.y+(door.entry?-.05f:24.05f)};
  for(int level=0;level<chunkCount();++level)if(level!=m_level){auto otherOrigin=chunkOffset(level);
   if(probe.x<otherOrigin.x||probe.x>=otherOrigin.x+World::Width||probe.y<otherOrigin.y||probe.y>=otherOrigin.y+World::Height)continue;
   ensureChunk(level);int best=boundaryPartner(level,door);
   if(best>=0&&!doorLocked(m_chunks[level].world.doors()[best]))m_chunks[level].world.setDoor(best,door.open,opening);break;
  }
 }
 // A swinging leaf's own sounds come from it as it moves (updateDoorPlay).
 if(!door.swinging)sound(Sound::Door,.65f);
}
std::shared_ptr<const World::Beyond> Game::beyondEdges(int level)const{
 const auto origin=chunkOffset(level);auto cells=std::make_shared<World::Beyond>();std::vector<int> near;
 for(int other=0;other<chunkCount();++other)if(other!=level){const auto d=chunkOffset(other)-origin;if(std::fabs(d.x)<24.5f&&std::fabs(d.y)<24.5f)near.push_back(other);}
 constexpr int W=World::Width,H=World::Height;bool any=false;
 for(int other:near){
  const auto map=m_worldId==WorldId::Custom?m_customCampaign->maps[size_t(other)]:campaignMapResolved(other);if(!map||map->layers.empty())continue;
  const auto& ground=map->layers.front();const auto d=chunkOffset(other)-origin;const float roof=map->definition.environment==Environment::Outdoor?128.f:map->definition.ceiling;
  for(int i=0;i<int(cells->size());++i){
   const float x=i<W?i+.5f:i<W*2?i-W+.5f:i<W*2+H?-.5f:W+.5f,y=i<W?-.5f:i<W*2?H+.5f:i<W*2+H?i-W*2+.5f:i-W*2-H+.5f;
   const int cx=int(std::floor(x-d.x)),cy=int(std::floor(y-d.y));if(cx<0||cy<0||cx>=W||cy>=H)continue;
   const auto& row=ground.rows[size_t(cy)];(*cells)[size_t(i)]={ground.elevation,roof,true,size_t(cx)>=row.size()||row[size_t(cx)]=='#'};any=true;
  }
 }
 if(!any)return nullptr;return cells;
}
// The room behind an open way is loaded, but the room behind THAT one was not, and two openings in a line showed black.
// Follow the eye through each opening and keep whatever it can reach, no further than three rooms off.
void Game::keepWhatShows(std::vector<char>& needed)const{
 struct Gap{Vec2 a,b;int to;};
 const Vec2 eye=chunkOffset(m_level)+m_player.pos;
 auto cross=[](Vec2 a,Vec2 b){return a.x*b.y-a.y*b.x;};
 auto levelAt=[&](Vec2 p){for(int k=0;k<chunkCount();++k){const auto o=chunkOffset(k);if(p.x>=o.x&&p.x<o.x+24&&p.y>=o.y&&p.y<o.y+24)return k;}return -1;};
 auto gaps=[&](int level){
  std::vector<Gap> out;const World& w=chunkWorld(level);const auto o=chunkOffset(level);
  for(const auto& door:w.doors())if((door.entry||door.transfer)&&(door.opening||door.open>0)){const float y=door.entry?0.f:24.f;out.push_back({o+Vec2{door.left,y},o+Vec2{door.right,y},levelAt(o+Vec2{(door.left+door.right)*.5f,door.entry?-.05f:24.05f})});}
  auto side=[&](bool open,auto cell,auto at,Vec2 out1){if(!open)return;
   for(int i=0;i<24;++i){if(cell(i)=='#')continue;int e=i;while(e<24&&cell(e)!='#')++e;out.push_back({o+at(float(i)),o+at(float(e)),levelAt(o+at((i+e)*.5f)+out1)});i=e;}};
  side(w.openNorthBoundary(),[&](int i){return w.tile(i,0);},[](float t){return Vec2{t,0};},{0,-.05f});
  side(w.openSouthBoundary(),[&](int i){return w.tile(i,23);},[](float t){return Vec2{t,24};},{0,.05f});
  side(w.openWestBoundary(),[&](int i){return w.tile(0,i);},[](float t){return Vec2{0,t};},{-.05f,0});
  side(w.openEastBoundary(),[&](int i){return w.tile(23,i);},[](float t){return Vec2{24,t};},{.05f,0});
  return out;};
 // lo and hi bound what can be seen, hi counter-clockwise of lo.
 auto look=[&](auto& self,int level,int from,Vec2 lo,Vec2 hi,int depth)->void{
  if(depth>0&&!chunkResident(level))return; // it will be, next step
  for(const auto& gap:gaps(level)){
   if(gap.to<0||gap.to==from||gap.to==m_level)continue;
   const Vec2 along=normalized(gap.b-gap.a);const float slack=needed[size_t(gap.to)]||chunkResident(gap.to)?1.6f:.8f; // loaded early, dropped late
   Vec2 a=gap.a-along*slack-eye,b=gap.b+along*slack-eye;if(cross(a,b)<0)std::swap(a,b);
   if(depth>0){if(cross(lo,a)<0)a=lo;if(cross(b,hi)<0)b=hi;if(cross(a,b)<=0||dot(normalized(a)+normalized(b),Vec2{hi.y-lo.y,lo.x-hi.x})<=0)continue;}   // lo+hi is no bisector when your shoulder is on the frame: it points along the wall
   else if(cross(a,b)<.05f)continue; // edge on, or standing in it
   needed[size_t(gap.to)]=1;
   if(depth<2)self(self,gap.to,level,a,b,depth+1);
  }};
 look(look,m_level,-1,{},{},0);
}
void Game::updateStreaming(float dt){
 std::vector<char> friendlyNeeded;friendlyChunksNeeded(friendlyNeeded);
 if(ai::streamingVerify())for(int level=0;level<chunkCount();++level)
  if(bool(friendlyNeeded[size_t(level)])!=friendlyChunkNeeded(level))perf::count(perf::StreamingMismatches);
 // A co-op host keeps every map a player stands on, and the maps beside it, as it keeps its own (m_netKeep).
 for(size_t level=0;level<m_netKeep.size()&&level<friendlyNeeded.size();++level)if(m_netKeep[level])friendlyNeeded[level]=1;
 if(m_worldId==WorldId::Campaign&&m_level<int(friendlyNeeded.size()))keepWhatShows(friendlyNeeded);
 if(m_world.definition().residencyGroup>=0){
  for(int index=0;index<int(m_world.doors().size());++index){const auto& door=m_world.doors()[index];
   if(!door.opening&&door.open>0&&door.rest<0&&door.spans(m_player.pos,-.25f)&&std::fabs(door.across(m_player.pos)-door.y)<.55f)m_world.openDoor(index);
  }
  // Authored residency groups keep a contiguous hall loaded in either campaign.
  auto origin=chunkOffset(m_level);auto global=origin+m_player.pos;
  auto visibleGroups=m_world.visibleResidencyGroups();
  for(int level=0;level<chunkCount();++level)if(level!=m_level){auto other=chunkOffset(level);
   int group=m_chunks[level].world.definition().residencyGroup;
   bool needed=group==m_world.definition().residencyGroup||friendlyNeeded[size_t(level)];
   if(group>=0)needed|=std::find(visibleGroups.begin(),visibleGroups.end(),group)!=visibleGroups.end();
   float dx=std::max({other.x-global.x,0.f,global.x-other.x-24}),dy=std::max({other.y-global.y,0.f,global.y-other.y-24});
   if(dx*dx+dy*dy<36)needed=true;
   // An open seam is a window: whatever stands across it must be there however
   // far back from the edge the player is, or the opening shows as a black wall.
   auto delta=other-origin;
   if(std::fabs(delta.y)<.01f&&std::fabs(delta.x-24)<.01f&&m_world.openEastBoundary())needed=true;
   if(std::fabs(delta.y)<.01f&&std::fabs(delta.x+24)<.01f&&m_world.openWestBoundary())needed=true;
   if(std::fabs(delta.x)<.01f&&std::fabs(delta.y-24)<.01f&&m_world.openSouthBoundary())needed=true;
   if(std::fabs(delta.x)<.01f&&std::fabs(delta.y+24)<.01f&&m_world.openNorthBoundary())needed=true;
   for(const auto& door:m_world.doors())if(door.entry||door.transfer){
    Vec2 probe{origin.x+(door.left+door.right)*.5f,origin.y+(door.entry?-.05f:24.05f)};
    if(probe.x<other.x||probe.x>=other.x+24||probe.y<other.y||probe.y>=other.y+24)continue;
    needed|=door.opening||door.open>0;
    if(needed){ensureChunk(level);auto& target=m_chunks[level].world;
     int partner=boundaryPartner(level,door);if(partner>=0&&!doorLocked(target.doors()[partner]))target.setDoor(partner,door.open,door.opening);
    }
   }
   if(needed)ensureChunk(level);else if(m_chunks[level].resident){m_chunks[level].world.unloadGeometry();m_chunks[level].resident=false;}
  }
  prebuildNavGraph();(void)dt;return;
 }
 if(m_worldId==WorldId::Custom){
  // Runtime campaign packs are capped at 32 tiny 24 m chunks. Keep their
  // authored geometry resident so arbitrary 2D layouts and non-sequential
  // chunk numbering never depend on the built-in campaign's +/-1 streamer.
  for(int level=0;level<chunkCount();++level)if(level!=m_level)ensureChunk(level);
  prebuildNavGraph();(void)dt;return;
 }
 if(m_worldId==WorldId::Ashfall){
  // Directional outdoor streaming. Keep a short safety bubble around the player
  // for seamless turns/crossings, then bias the remaining resident geometry into
  // a forward cone. Chunks well behind the camera release geometry but retain
  // gameplay state, so turning around simply streams them back in.
  Vec2 playerGlobal=chunkOffset(m_level)+m_player.pos;
  Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
  for(int level=0;level<chunkCount();++level)if(level!=m_level){
   auto origin=chunkOffset(level);
   float dx=std::max({origin.x-playerGlobal.x,0.f,playerGlobal.x-(origin.x+World::Width)});
   float dy=std::max({origin.y-playerGlobal.y,0.f,playerGlobal.y-(origin.y+World::Height)});
   bool seamBuffer=dx*dx+dy*dy<=81.f; // 9 m around neighbouring chunk bounds
   Vec2 center=origin+Vec2{World::Width*.5f,World::Height*.5f},to=center-playerGlobal;
   float along=dot(to,forward),lateral=std::fabs(to.x*forward.y-to.y*forward.x);
   float cone=17.f+std::max(0.f,along)*.42f;
   bool inFront=along>-5.f&&along<70.f&&lateral<cone;
   bool keepResident=inFront||seamBuffer||friendlyNeeded[size_t(level)];
   if(m_chunks[level].resident){
    // Hysteresis prevents rapid load/unload thrashing when the player looks
    // sideways across a cone edge.
    float keepCone=cone+8.f;
    keepResident=friendlyNeeded[size_t(level)]||seamBuffer||(along>-14.f&&along<78.f&&lateral<keepCone);
   }
   if(keepResident)ensureChunk(level);
   else if(m_chunks[level].resident){m_chunks[level].world.unloadGeometry();m_chunks[level].resident=false;}
  }
  prebuildNavGraph();(void)dt;return;
 }
 prebuildNavGraph();(void)dt;
}
bool Game::testStreaming(){
 auto fail=[](int stage){std::ofstream("streaming-debug.txt")<<"Failed at stage "<<stage<<'\n';return false;};
 Game game;if(!game.chunkResident(0)||game.chunkResident(1)||game.chunkResident(2))return fail(1);
 game.m_enemies.clear();game.m_pickups.clear();game.m_player.pos={21.5f,20.5f};game.useDoor(int(game.world().doors().size())-1);game.updateStreaming(0);
 if(!game.chunkResident(1))return fail(2);
 for(int i=0;i<180;++i)game.update({},1.f/120);
 game.m_player.pos={21.5f,24.1f};game.crossChunkBoundary();if(game.level()!=1||!game.chunkResident(0))return fail(3);
 game.m_player.pos={3.5f,2.f};game.useDoor(0);game.updateStreaming(0);if(!game.chunkResident(0))return fail(4);
 for(int i=0;i<160;++i)game.update({},1.f/120);
 // A closed gate retains its neighbour while approached, allowing the
 // renderer to warm its cache before the player opens the leaf.
 if(!game.chunkResident(0))return fail(26);
 game.m_player.pos={12,12};game.updateStreaming(0);
 if(game.chunkResident(0)||!game.m_chunks[0].world.structures().empty()||game.m_chunks[0].world.tile(3,4)!='#')return fail(5);
 game.m_player.pos={3.5f,2};game.updateStreaming(0);
 if(!game.chunkResident(0)||game.m_chunks[0].world.tile(3,4)=='#')return fail(27);
 game.useDoor(0);game.updateStreaming(0);if(!game.chunkResident(0)||game.m_chunks[0].world.tile(3,4)=='#')return fail(6);
 for(int i=0;i<160;++i)game.update({},1.f/120);
 // What was cleared here stays cleared. A creature giving chase may have followed from next door (it says so).
 game.m_player.pos={3.5f,-.1f};game.crossChunkBoundary();if(game.level()!=0||!game.pickups().empty()||
  std::any_of(game.enemies().begin(),game.enemies().end(),[](const Enemy&e){return e.originLevel!=1;}))return fail(7);
 Game joined;joined.m_level=4;joined.restart();
 if(!joined.chunkResident(5)||joined.world().tile(0,23)!='#'||joined.world().tile(1,23)=='#'||joined.m_chunks[5].world.tile(0,0)!='#'||joined.m_chunks[5].world.tile(1,0)=='#')return fail(8);
 Vec2 probe{12.f,24.1f};if(joined.worldAt(probe).level()!=5||std::fabs(probe.x-12.f)>.001f||std::fabs(probe.y-.1f)>.001f)return fail(9);
 joined.m_player.pos={12.f,24.1f};joined.crossChunkBoundary();
 if(joined.level()!=5||std::fabs(joined.player().pos.x-12.f)>.001f||std::fabs(joined.player().pos.y-.1f)>.001f||!joined.chunkResident(4))return fail(10);
 // Exercise real movement in both directions, not just a boundary teleport.
 joined.m_player.pos={12,1};joined.m_player.z=-9;joined.m_player.grounded=true;joined.m_player.angle=-kPi*.5f;joined.m_velocity={};
 InputState walking{};walking.forward=true;
 for(int i=0;i<90;++i)joined.update(walking,1.f/120);
 if(joined.level()!=4||!joined.chunkResident(5)||std::fabs(joined.player().z+9)>.001f)return fail(11);
 joined.m_player.angle=kPi*.5f;joined.m_velocity={};
 for(int i=0;i<110;++i)joined.update(walking,1.f/120);
 if(joined.level()!=5||!joined.chunkResident(4)||std::fabs(joined.player().z+9)>.001f)return fail(12);

 // Emergency Generation opens onto the cable trench (38, north) and the Machine
 // Hall deck (42, west): from the middle of its hall both stand loaded.
 {Game seam;seam.m_level=39;seam.restart();seam.m_player.pos={12,12};seam.updateStreaming(0);
  if(seam.level()!=39||!seam.chunkResident(38)||!seam.chunkResident(42))return fail(30);}

 // Ashfall uses the same resident-chunk renderer/collision path in two axes.
 Game ash(WorldId::Ashfall);
 if(ash.world().terrain().size()<200)return fail(16);
 // Default spawn faces roughly east: preload two chunks ahead, but not the far
 // western/southern world. Turning south should drop distant east geometry and
 // pull the southern corridor into memory on the next streaming update.
 if(!ash.chunkResident(1)||!ash.chunkResident(2)||ash.chunkResident(8)||ash.chunkResident(11))return fail(22);
 ash.m_player.angle=kPi*.5f;ash.updateStreaming(0);
 if(!ash.chunkResident(4)||!ash.chunkResident(8)||ash.chunkResident(3))return fail(24);
 ash.m_player.angle=.08f;ash.updateStreaming(0);
 float eastA=ash.world().floorHeight(23.999f,12),eastB=ash.m_chunks[1].world.floorHeight(.001f,12);
 if(std::fabs(eastA-eastB)>.01f)return fail(17);
 ash.m_player.pos={24.10f,12.f};ash.crossChunkBoundary();
 if(ash.level()!=1||std::fabs(ash.player().pos.x-.10f)>.01f||std::fabs(ash.player().pos.y-12.f)>.01f)return fail(18);
 ash.updateStreaming(0);
 if(!ash.chunkResident(0)||!ash.chunkResident(2)||ash.chunkResident(8))return fail(19);
 // The southern neighbour is outside the forward cone at the east crossing.
 // Enter its 9 m safety buffer before requiring it to be resident.
 ash.m_player.pos.y=16.f;ash.updateStreaming(0);
 if(!ash.chunkResident(5))return fail(25);
 float southA=ash.world().floorHeight(12,23.999f),southB=ash.m_chunks[5].world.floorHeight(12,.001f);
 if(std::fabs(southA-southB)>.02f)return fail(20);
 ash.m_player.pos={12.f,24.10f};ash.crossChunkBoundary();
 if(ash.level()!=5||std::fabs(ash.player().pos.x-12.f)>.01f||std::fabs(ash.player().pos.y-.10f)>.01f)return fail(21);
 // The rear service store has a real door. Its closed leaf blocks a sprint;
 // once opened, the back wall still stops the player inside the chunk.
 joined.m_player.pos={19.75f,19.2f};joined.m_player.z=-9;joined.m_velocity={};walking.sprint=true;
 for(int i=0;i<120;++i)joined.update(walking,1.f/120);
 if(joined.player().pos.y>20.7f||joined.player().pos.y<20.2f||!joined.hullFits(joined.player().pos,-9,1)){std::ofstream("streaming-debug.txt")<<"Stage 13 at "<<joined.player().pos.x<<','<<joined.player().pos.y<<','<<joined.player().z<<" level "<<joined.level()<<'\n';return false;}
 joined.useDoor(0);joined.m_world.updateDoors(2);joined.m_velocity={};
 for(int i=0;i<120;++i)joined.update(walking,1.f/120);
 if(joined.player().pos.y<21.1f||joined.player().pos.y>22.8f||!joined.hullFits(joined.player().pos,-9,1))return fail(15);
 // A player can walk up the authored basin ramp without jumping.
 joined.m_player.pos={9,10.f};joined.m_player.z=joined.world().floorHeight(9,10.f);joined.m_player.angle=-kPi*.5f;joined.m_velocity={};walking.sprint=false;
 for(int i=0;i<160;++i)joined.update(walking,1.f/120);
 if(joined.player().pos.y>=8.2f||std::fabs(joined.player().z+9)>.08f)return fail(14);
 // A window can show a distant authored hall while traversal keeps separate
 // residency groups. No open door or campaign-specific map index is required.
 auto vista=std::make_shared<CustomCampaign>();vista->name="Visible hall test";vista->key=123456;
 for(int i=0;i<4;++i){auto map=std::make_shared<AuthoredMapData>();map->name="Vista chunk";
  map->definition={{float(i*72),0},{3,3},0,Environment::Interior,false,3.4f,.3f,i==0?7:i==3?9:8};
  if(i==0)map->visibleResidencyGroups={8};
  AuthoredLayerData floor;for(auto& row:floor.rows)row=std::string(24,'.');map->layers.push_back(std::move(floor));vista->maps.push_back(std::move(map));
 }
 auto view=std::make_unique<Game>(vista);view->updateStreaming(0);
 if(!view->chunkResident(1)||!view->chunkResident(2)||view->chunkResident(3))return fail(28);
 auto viewSave=std::make_unique<Game>(vista);
 if(!viewSave->decodeSave(view->encodeSave())||!viewSave->chunkResident(1)||!viewSave->chunkResident(2)||viewSave->chunkResident(3))return fail(29);
 view->loadLevel(3,false);view->updateStreaming(0);
 if(view->chunkResident(0)||view->chunkResident(1)||view->chunkResident(2))return fail(30);
 std::ofstream("streaming-test.txt")<<"Door streaming and state retention: PASS\nAligned 24x48 seam stays resident, side walls remain continuous, and crossing preserves X: PASS\nWalking across the seam in both directions at reactor elevation: PASS\nAshfall forward-biased residency, turning, east/south crossing and Surface Nets wasteland seams: PASS\nRear store door and wall collision, then walking out of flooded returns: PASS\nAuthored visible halls stay resident without doors, survive save/load, and unload after leaving their viewing map: PASS\n";return true;
}
}
