#include "Game.h"
#include "../core/FrameProfile.h"
#include <algorithm>
#include <cmath>
// Several maps at once (docs/Systems/multiplayer.md "Several maps"). A co-op host runs every map a player stands
// on, not only its own. Everything that thinks (creatures, guards, people, scripts) was written against the active
// chunk: m_world, m_enemies, m_clutter, the players in its frame. So another map gets a frame of its own: for a
// moment it is the active chunk (ChunkFrame swaps it in and the host's own map out, keeping both whole), its minds
// run against the players on it, and the host's map comes back. Doors and props of every resident map already
// run in the host's own frame (updateStreaming, updateClutter), so they are not run twice.
namespace retro {

bool Game::stitchedTo(int a,int b)const{
 if(a==b)return true;if(a<0||b<0||a>=chunkCount()||b>=chunkCount())return false;
 const Vec2 d=chunkOffset(a)-chunkOffset(b);
 if(std::fabs(d.x)<.01f&&std::fabs(d.y)<.01f)return false;   // two maps on one origin: not side by side
 return std::max(0.f,std::fabs(d.x)-World::Width)<.5f&&std::max(0.f,std::fabs(d.y)-World::Height)<.5f;
}
int Game::frameFor(int level)const{
 const int home=m_foreignFrame?m_foreignHome:m_level;
 if(m_netForeign.empty()||level<0||level==home)return home;
 auto occupied=[&](int l){return size_t(l)<m_netForeign.size()&&m_netForeign[size_t(l)]&&l!=home;};
 if(occupied(level))return level;
 if(stitchedTo(level,home))return home;
 for(int l=0;l<int(m_netForeign.size());++l)if(occupied(l)&&stitchedTo(l,level))return l;
 return home;
}
bool Game::inPlayerFrame(int level)const{return level==m_level||(chunkResident(level)&&stitchedTo(level,m_level));}

Game::ChunkFrame::ChunkFrame(Game& game,int lvl):g(game),home(game.m_level),level(lvl){
 if(lvl==home||lvl<0||lvl>=g.chunkCount()||!g.chunkResident(lvl))return;
 auto& a=g.m_chunks[size_t(home)];auto& f=g.m_chunks[size_t(lvl)];
 // The live active map into its own slot, the other map into the active one (a three-way turn: nothing copied).
 std::swap(a.world,g.m_world);std::swap(g.m_world,f.world);
 std::swap(a.enemies,g.m_enemies);std::swap(g.m_enemies,f.enemies);
 std::swap(a.pickups,g.m_pickups);std::swap(g.m_pickups,f.pickups);
 std::swap(a.clutter,g.m_clutter);std::swap(g.m_clutter,f.clutter);
 std::swap(a.kills,g.m_kills);std::swap(g.m_kills,f.kills);
 std::swap(a.nav,g.m_levelNav);std::swap(g.m_levelNav,f.nav);
 std::swap(a.navReady,g.m_levelNavReady);std::swap(g.m_levelNavReady,f.navReady);
 homeResident=a.resident;a.resident=true;g.m_level=lvl;swapped=true;
 held=g.m_heldClutter;carry=g.m_carryClutter;g.m_heldClutter=g.m_carryClutter=-1;
 sounds.swap(g.m_sounds);noise=g.m_playerNoise;g.m_playerNoise={};
 // Bodies are kept in the active chunk's frame.
 delta=g.chunkOffset(home)-g.chunkOffset(lvl);for(auto& r:g.m_remoteBodies)r.body.pos+=delta;
 g.m_foreignFrame=true;g.m_foreignHome=home;g.turnCloths(level);
 g.m_foreignLocal=g.m_player;g.m_foreignLocal.pos+=delta;
}
Game::ChunkFrame::~ChunkFrame(){
 if(!swapped)return;
 auto& a=g.m_chunks[size_t(home)];auto& f=g.m_chunks[size_t(level)];
 // What sounded on that map is heard here only across a seam beside this one.
 std::vector<SoundEvent> there;there.swap(g.m_sounds);g.m_sounds.swap(sounds);
 if(g.m_netPropsHost&&!g.stitchedTo(home,level))for(const auto& s:there)g.m_netHeard.push_back({level,s});
 if(g.stitchedTo(home,level))for(auto s:there){if(s.spatial||std::isfinite(s.z))s.position=s.position-delta;g.m_sounds.push_back(s);}
 for(auto& r:g.m_remoteBodies)r.body.pos=r.body.pos-delta;
 g.m_playerNoise=noise;g.m_heldClutter=held;g.m_carryClutter=carry;
 g.m_foreignFrame=false;g.m_foreignHome=-1;g.m_level=home;g.turnCloths(home);a.resident=homeResident;
 std::swap(g.m_world,f.world);std::swap(a.world,g.m_world);
 std::swap(g.m_enemies,f.enemies);std::swap(a.enemies,g.m_enemies);
 std::swap(g.m_pickups,f.pickups);std::swap(a.pickups,g.m_pickups);
 std::swap(g.m_clutter,f.clutter);std::swap(a.clutter,g.m_clutter);
 std::swap(g.m_kills,f.kills);std::swap(a.kills,g.m_kills);
 std::swap(g.m_levelNav,f.nav);std::swap(a.nav,g.m_levelNav);
 std::swap(g.m_levelNavReady,f.navReady);std::swap(a.navReady,g.m_levelNavReady);
}

// After the host's own frame: each other occupied map's minds, in that map's frame.
void Game::updateForeignChunks(float dt){
 if(m_netForeign.empty()||m_titleScreen||m_loadJob||m_netCreaturesRemote)return;
 dt=std::clamp(dt,0.f,.05f);if(dt<=0)return;
 for(int level=0;level<chunkCount()&&size_t(level)<m_netForeign.size();++level){
  if(level==m_level||!m_netForeign[size_t(level)])continue;
  if(!chunkResident(level))ensureChunk(level);
  ChunkFrame frame(*this,level);if(!frame.swapped||players().empty())continue;
  for(auto& e:m_enemies)if(!e.alive)e.deathTime+=dt;
  {perf::Scope profile(perf::Scripts);updateScripts(dt);}
  updateFriendlyActors(dt,false);updateFriendlyActors(dt,true);
  updateEngineerDrones(dt);
  updateGuardCombat(dt);
  for(size_t actor=0;actor<m_friendlyActors.size();++actor)if(m_friendlyActors[actor].level==level&&m_friendlyActors[actor].track().ai.mode==ActorAiMode::Guard)finishGuardTask(actor);
  updateTacticalGrenades(dt);
  updateSummons(dt);updateAnimations(dt);   // a companion on that map follows whoever is there, and what waits for somebody has got somebody
  updateEnemies(dt);
  // Its curtains only while something is eating them: every guest swings his own, and the host cannot see these.
  if(!m_world.cloths().empty()&&clothStirs(level))stepCloth(dt);
  // Crates somebody has set sliding here. (The shove being wound up is the host's own, on his own map.)
  {const float shove=m_crateShove;updatePushCrates(InputState{},dt);m_crateShove=shove;}
 }
}

// Something at that player's heels: near enough, awake, and not busy with a meal.
bool Game::atHeels(const Enemy& e,Vec2 prey){
 return (e.hunter||e.state==Enemy::State::Chase)&&e.alive&&e.awareness>0&&e.arrive<=0&&e.feeding<=0&&!e.wakeState&&e.stalkMode!=Enemy::StalkMode::Retreat&&length(e.pos-prey)<12.f;
}
// Puts it behind the seam in the new map's coordinates; it walks in at the crossing (hunterArrive), taking as long as
// the distance it had to cover.
void Game::sendAfter(Enemy& e,int from,Vec2 local,Vec2 crossing){
 if(e.originLevel<0&&!e.scriptSpawned){e.originLevel=from;e.originHome=e.home;}
 const Vec2 in=crossing.y<1?Vec2{0,1}:crossing.y>World::Height-1?Vec2{0,-1}:crossing.x<1?Vec2{1,0}:crossing.x>World::Width-1?Vec2{-1,0}:normalized(crossing-local);
 e.pos=local;e.waypoint=crossing+in*.7f;e.arrive=std::clamp(length(local-e.waypoint)/std::max(1.f,creatureTraits(e.kind).speed*1.3f),.5f,e.companion()?25.f:8.f)+.5f;
 e.lastKnown=crossing;e.home=e.waypoint;
}
// The open zone needs none of this: everything there walks over the seams by itself.
void Game::chaseThrough(int player,int from,int to,Vec2 global,float z){
 if(m_worldId==WorldId::Ashfall||from==to||!stitchedTo(from,to)||!chunkResident(from))return;
 auto listOf=[&](int l)->std::vector<Enemy>&{return l==m_level?m_enemies:m_chunks[size_t(l)].enemies;};
 const Vec2 there=global-chunkOffset(from),crossing=global-chunkOffset(to),shift=chunkOffset(from)-chunkOffset(to);
 auto comes=[&](const Enemy& e){return (e.target==player&&atHeels(e,there))||(e.companion()&&e.order==std::uint8_t(SummonOrder::Follow)&&e.lead==player&&e.alive&&!e.frozen&&e.arrive<=0&&!(e.wakeState&&!state(e.wakeState)));};
 if(std::none_of(listOf(from).begin(),listOf(from).end(),comes))return;
 ensureChunk(to);auto& left=listOf(from);auto& joined=listOf(to);const World& ground=chunkWorld(to);
 std::vector<Enemy> staying;std::vector<AiTargetRef> moved(left.size());
 for(size_t i=0;i<left.size();++i){
  if(!comes(left[i])){moved[i]={ShotKind::Enemy,from,int(staying.size())};staying.push_back(left[i]);continue;}
  Enemy e=left[i];sendAfter(e,from,e.pos+shift,crossing);
  e.z=ground.supportBelow(e.waypoint.x,e.waypoint.y,z+.25f);e.lastKnownZ=e.homeZ=e.z;
  moved[i]={ShotKind::Enemy,to,int(joined.size())};joined.push_back(e);
 }
 left=std::move(staying);remapEnemyRefs(from,moved);
}

// The Match's teleport to another map: the map left keeps its state (a player may still be on it).
void Game::enterChunk(int level){
 level=std::clamp(level,0,std::max(0,chunkCount()-1));if(level==m_level)return;
 dropBody();clearLockerMotion(true);if(heldNpc()>=0)releaseNpc(true);m_heldClutter=m_carryClutter=-1;
 ensureChunk(level);storeChunk();auto& chunk=m_chunks[size_t(level)];
 m_world=chunk.world;m_levelNav=std::move(chunk.nav);m_levelNavReady=chunk.navReady;chunk.nav={};chunk.navReady=false;
 m_enemies=chunk.enemies;m_pickups=chunk.pickups;m_clutter=chunk.clutter;m_kills=chunk.kills;m_level=level;
 m_casings.clear();m_sounds.clear();m_netSounds.clear();std::erase_if(m_liquidDrops,[&](const auto& d){return !chunkResident(d.level);});std::erase_if(m_puddles,[&](const auto& p){return !chunkResident(p.level);});m_activeLog=-1;m_logTime=0;m_capture={};
}
}
