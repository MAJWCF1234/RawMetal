#include "../core/FrameProfile.h"
#include "Game.h"
#include "physics/PropQueries.h"
#include "../world/CustomCampaign.h"
#include "../net/Match.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <fstream>
#include <filesystem>

namespace retro {

Game::Game(WorldId id):Game(id,false) {}
Game::Game(WorldId id,bool deferCampaignLoad):m_worldId(id) {
 if(!deferCampaignLoad)restart();
}
void Game::restoreEditorCamera(const Player& camera){
 if(!std::isfinite(camera.pos.x)||!std::isfinite(camera.pos.y)||!std::isfinite(camera.z)||!std::isfinite(camera.angle)||!std::isfinite(camera.pitch))throw std::runtime_error("Invalid editor camera");
 m_player.pos=camera.pos;m_player.z=camera.z;m_player.angle=camera.angle;m_player.pitch=camera.pitch;
 m_player.crouched=camera.crouched;m_player.prone=camera.prone;m_player.eye=camera.eye;m_player.verticalVelocity=0;
}
void Game::adoptEditorCampaign(std::shared_ptr<const CustomCampaign> campaign){
 if(m_worldId!=WorldId::Custom)throw std::runtime_error("Editor reload requires a custom campaign");
 if(!campaign||campaign->maps.empty())throw std::runtime_error("Cannot start an empty custom campaign");
 auto camera=m_player;
 int map=std::clamp(m_level,0,int(campaign->maps.size())-1);
 auto previous=m_customCampaign;
 auto previousKey=m_customCampaignKey;
 m_customCampaign=std::move(campaign);
 m_customCampaignKey=m_customCampaign->key;
 if(m_customCampaigns.empty())m_customCampaigns.push_back(m_customCampaign);else m_customCampaigns.front()=m_customCampaign;
 try{loadLevel(map,false);}catch(...){m_customCampaign=previous;m_customCampaignKey=previousKey;if(!m_customCampaigns.empty())m_customCampaigns.front()=previous;throw;}
   // The renderer keys baked geometry/lighting by each map's static revision.
   // Reusing this Game and World address must not reuse the old fixture/structure
   // VBO of a map that changed; the maps the edit left alone (the same parsed
   // data, shared by LiveCampaign) keep theirs, so one edit rebuilds one map.
   ++m_sessionRevision;
   if(previous&&previous->maps.size()==m_customCampaign->maps.size()){
    ++m_liveEdits;m_mapEdits.resize(m_customCampaign->maps.size(),0u);
    for(size_t i=0;i<m_customCampaign->maps.size();++i)if(previous->maps[i]!=m_customCampaign->maps[i])++m_mapEdits[i];
    // A neighbour the edit reached (a terrain stroke over the seam) is built again from its
    // new data; LiveCampaign keeps every other map's data, so those stay as they are.
    for(int i=0;i<int(m_customCampaign->maps.size())&&i<MaxChunks;++i)
     if(i!=m_level&&previous->maps[size_t(i)]!=m_customCampaign->maps[size_t(i)]&&m_chunks[size_t(i)].resident&&previous->maps[size_t(i)]&&
        !sameTerrainOver(previous->maps[size_t(i)]->terrain.get(),m_customCampaign->maps[size_t(i)]->terrain.get(),
                         m_customCampaign->maps[size_t(i)]->definition.origin.x,m_customCampaign->maps[size_t(i)]->definition.origin.y)){
      m_chunks[size_t(i)].world.unloadGeometry();m_chunks[size_t(i)].resident=false;ensureChunk(i);}
   }
   restoreEditorCamera(camera);
}
void Game::switchEditorMap(std::shared_ptr<const CustomCampaign> campaign,int level){
 if(m_worldId!=WorldId::Custom)throw std::runtime_error("Editor map switch requires a custom campaign");
 if(!campaign||int(campaign->maps.size())!=chunkCount()||level<0||level>=chunkCount())throw std::runtime_error("Editor map switch requires the same campaign");
 storeChunk();
 const int from=m_level;auto previous=m_customCampaign;auto previousKey=m_customCampaignKey;
 m_customCampaign=std::move(campaign);m_customCampaignKey=m_customCampaign->key;
 if(m_customCampaigns.empty())m_customCampaigns.push_back(m_customCampaign);else m_customCampaigns.front()=m_customCampaign;
 try{loadLevel(level,false);}
 catch(...){m_customCampaign=previous;m_customCampaignKey=previousKey;if(!m_customCampaigns.empty())m_customCampaigns.front()=previous;loadLevel(from,false);throw;}
 updateStreaming(0);
}
Game::Game(std::shared_ptr<const CustomCampaign> campaign):m_worldId(WorldId::Custom),m_customCampaign(std::move(campaign)){
 if(!m_customCampaign||m_customCampaign->maps.empty())throw std::runtime_error("Cannot start an empty custom campaign");
 m_customCampaigns.push_back(m_customCampaign);
 m_customCampaignKey=m_customCampaign->key;m_level=std::clamp(m_customCampaign->startMap,0,int(m_customCampaign->maps.size())-1);restart();
}
World Game::makeWorld(int level)const{
 if(m_worldId==WorldId::Custom){
  if(!m_customCampaign||level<0||level>=int(m_customCampaign->maps.size()))throw std::runtime_error("Custom campaign map index is unavailable");
  World made(level,m_customCampaign->maps[size_t(level)]);made.setBeyond(beyondEdges(level));return made;
 }
 World made(level,m_worldId);if(m_worldId==WorldId::Campaign)made.setBeyond(beyondEdges(level));return made;
}
void Game::loadCustomCampaignDirectory(std::wstring directory){
 if(m_asyncLoads){beginCustomCampaignScan(std::move(directory));return;}
 m_customMapDirectory=std::move(directory);std::vector<std::string> errors;
 m_customCampaigns=retro::loadCustomCampaignDirectory(std::filesystem::path(m_customMapDirectory),&errors);
 // Ashfall ships inside the exe: list it whenever no copy is installed beside it.
 if(std::none_of(m_customCampaigns.begin(),m_customCampaigns.end(),[](const auto&c){return c&&c->sourceFile==AshfallMapFile;}))
  try{m_customCampaigns.push_back(loadEmbeddedAshfallCampaign());}catch(const std::exception&e){errors.push_back(std::string("embedded Ashfall: ")+e.what());}
 m_customCampaignErrors=errors;
 std::ofstream report(std::filesystem::path(m_customMapDirectory).parent_path()/"RawMetal-custom-maps.txt",std::ios::trunc);
 report<<"Loaded "<<m_customCampaigns.size()<<" custom campaign pack(s).\n";
 for(const auto& campaign:m_customCampaigns)report<<"OK "<<campaign->sourceFile<<" / "<<campaign->name<<" / "<<campaign->maps.size()<<" map(s)\n";
 for(const auto& error:errors)report<<"ERROR "<<error<<'\n';
}
bool Game::playCampaignFile(const std::wstring& path,std::string& error){
 try{startCustomCampaign(loadCustomCampaignFile(path));return true;}
 catch(const std::exception& failure){error=failure.what();showTitleScreen();m_titleNotice=error;return false;}
}
void Game::showTitleScreen(){
    m_titleScreen=true;m_titleSelection=0;m_customMenuOffset=0;m_titleNotice.clear();m_titlePrevious={};m_menuFromTitle=false;m_customMapsOpen=false;m_openEditor=false;m_editorFresh=true;m_editorProject.clear();
    m_titlePage=TitlePage::Main;
    m_paused=false;m_inventoryOpen=false;m_consoleOpen=false;m_menuPage=MenuPage::Pause;m_menuArmed=-1;m_chatOpen=false;m_chatTyped.clear();
    m_menuSelection=0;m_menuMessage.clear();m_dragSlider=-1;m_suppressFire=true;refreshSaveSlots();
}

void Game::restart(){m_fetchers.clear();m_runPockets.clear();m_fetchClock=m_fetchSeen=m_overClock=m_lostClock=m_takenFor=0;m_runDue=false;m_sayNext=m_sayCount=m_storePart=-1;m_sayQuiet=0;m_saidDown=false;m_pickSwing=m_pickRest=m_jobWait=m_jobClock=0;m_jobSeen=-1;m_jobShift=0;m_effectClock={};m_owed.fill(0);m_seatTaken.fill(false);m_wasDrunk=m_winded=false;m_stamina=1;m_staminaRest=0;m_crewOrders.clear();m_crewDrawn.clear();m_mates.clear();m_matesFor=~0u;m_crewClock.fill(0);m_crewDrip.fill(0);m_crewTreat.fill(0);m_cellClock.clear();m_shiftClock=m_huntOver=m_crewGrace=0;m_watch=-1;m_bodyGrab={};m_bodyGrabReport={};m_limpNpcs.clear();m_bodyPosesIn.clear();m_bodyPosesOut.clear();m_skinbots.clear();m_roam={};m_previousSubdue=false;++m_sessionRevision;m_ambientNext.clear();m_ambientLatch.clear();m_acoustics={};m_hitStopRemaining=0;m_bulletImpacts.clear();m_barrelExplosions.clear();m_breakEvents.clear();m_glassBreaks.clear();m_hazmat={};m_hazmatPushCooldown=0;m_hungSuits.clear();m_suitPushCooldown=0;m_cloths.clear();m_clothShelf.clear();m_clothPoses.clear();m_clothMap=nullptr;m_clothLevel=-1;m_clothPlayerSeen=false;m_inventoryOpen=false;m_equippedWeapon=WeaponId::Shotgun;m_weaponEquipped=true;m_switchTarget=WeaponId::Fists;m_switchRaise=false;m_medkits=0;m_selectedItem=-1;m_itemCells={12,0,2,1,4};m_lastSidearm=WeaponId::Handgun;m_states.clear();m_saveStore={};m_objectives.clear();m_questItems.clear();m_firedEvents.clear();m_scriptEvents.clear();m_friendlyActors.clear();m_summons.clear();m_summonKeys.clear();m_factionOverrides.clear();m_guardShots.clear();m_hazardSoundTimer=0;m_previousFlashlight=false;int start=m_level;for(int level=0;level<chunkCount();++level){loadLevel(level,false,false);storeChunk();if(loadProgressCounter)++*loadProgressCounter;}loadLevel(std::min(start,chunkCount()-1),false);seedScripts();updateStreaming(0);rebuildFriendlyActors();
 // Fresh worlds and restored saves share one zero-time pose initialization.
 // This stamps canonical machinery/NPC state without executing script events
 // or advancing AI work, sounds, healing or finite resource clocks.
 updateMechanisms(0);
 m_handsLowered=m_world.definition().startUnarmed;if(m_handsLowered)equipWeapon(WeaponId::Fists);
}
void Game::equipWeapon(WeaponId id){
 m_switchTarget=WeaponId::Fists;m_switchRaise=false;
 if(id==WeaponId::Fists){m_weaponEquipped=false;m_holster=1.f;return;}
 if(!playerFirearm(id)||!ownsWeapon(id))return;
 if(id!=m_equippedWeapon){m_reloadTimer=0;m_vrChamberEmpty=m_vrPumpBack=false;}
 m_handsLowered=false;m_equippedWeapon=id;m_weaponEquipped=true;m_holster=m_player.pool(id).total>0?0.f:1.f;
 if(sidearm(id))m_lastSidearm=id;else if(id==WeaponId::Shotgun||id==WeaponId::Sniper)m_lastLongGun=id;
}
void Game::selectWeapon(WeaponId id){
 if(id==WeaponId::Fists){equipWeapon(id);return;}
 if(!playerFirearm(id)||!ownsWeapon(id))return;
 if(m_switchTarget!=WeaponId::Fists){m_switchTarget=id==m_equippedWeapon?WeaponId::Fists:id;if(m_switchTarget==WeaponId::Fists)m_switchRaise=true;return;}
 m_handsLowered=false;
 // From empty hands (or a gun already down) the new one comes up from below.
 if(!m_weaponEquipped||unarmed()){if(id!=m_equippedWeapon){m_reloadTimer=0;m_vrChamberEmpty=m_vrPumpBack=false;}m_equippedWeapon=id;m_weaponEquipped=true;m_holster=std::max(m_holster,.97f);m_switchRaise=true;return;}
 if(id==m_equippedWeapon)return;
 // A reload in progress is abandoned: nothing reaches the magazine until it ends.
 if(m_reloadTimer>0){m_reloadTimer=0;m_shotCooldown=0;}
 m_switchTarget=id;m_switchRaise=false;
}
WeaponId Game::wheelWeapon(int delta)const{
 if(delta<0)return WeaponId::Fists;
 if(!m_weaponEquipped)return m_equippedWeapon;
 WeaponId current=m_switchTarget!=WeaponId::Fists?m_switchTarget:m_equippedWeapon,next=current;
 for(int i=0;i<weaponCount();++i){next=nextFirearm(next,1);if(next==current)break;if(ownsWeapon(next)&&m_player.pool(next).total>0)return next;}
 return current;
}
bool Game::applyEnemyDamage(Enemy&enemy,float amount,bool bloodDecal,bool closeHitStop,int level){
 if(level<0)level=m_level;
 if(!enemy.alive)return false;
 // A Snatcher sprawled after its lunge, or a transformed stumbling from a
 // missed leap, is open: hits land harder.
 if((enemy.kind==Enemy::Kind::Snatcher||enemy.kind==Enemy::Kind::Transformed||enemy.kind==Enemy::Kind::Pointer)&&enemy.stalkMode==Enemy::StalkMode::Recover)amount*=1.5f;
 // The transformed's stagger plays through: a hit in its first half does not
 // start it again, so a stream of fire cannot hold it still.
 const bool staggering=enemy.kind==Enemy::Kind::Transformed&&enemy.painFlash>.5f;
 enemy.hp-=amount;if(!staggering)enemy.painFlash=1;m_hitFlash=1;
 // A recurring hunter cannot be finished here: below its threshold it runs
 // (Hunter.cpp), dropping whatever it was doing, and no wound is its last.
 if(enemy.chase>=0){enemy.hp=std::max(enemy.hp,1.f);return false;}   // nor something coming down a duct at you (Chase.cpp)
 if(enemy.hunter){enemy.hp=std::max(enemy.hp,1.f);
  if(enemy.hp<enemy.maxHp*.4f&&enemy.stalkMode!=Enemy::StalkMode::Retreat){enemy.stalkMode=Enemy::StalkMode::Retreat;enemy.stalkTimer=2.4f;enemy.fleeTime=0;enemy.windup=0;enemy.strike=0;enemy.feeding=0;enemy.hideSet=false;if(level==m_level)enemySound(enemy,0,.95f,.78f);}}
 // A badly hurt stalker breaks off to hide before it comes back.
 if(enemy.hp>0&&creatureTraits(enemy.kind).rushSpeed>0&&enemy.hp<enemy.maxHp*.4f&&enemy.stalkMode!=Enemy::StalkMode::Retreat){enemy.stalkMode=Enemy::StalkMode::Retreat;enemy.stalkTimer=2.4f;}
 if(enemy.hp>0)return false;
 // The dead fall from walls and ceilings and stop stalking (a Retreat must not outlive it).
 enemy.deathSurface=enemy.surfaceMode;++enemy.deathSerial;enemy.deathPush={};enemy.deathBlast=false;
 enemy.hp=0;enemy.alive=false;enemy.deathTime=0;enemy.windup=0;enemy.strike=0;enemy.surfaceMode=0;enemy.stalkMode=Enemy::StalkMode::Watch;enemy.stalkTimer=0;if(level==m_level)++m_kills;else ++m_chunks[level].kills;
 if(bloodDecal)m_bulletImpacts.push_back({enemy.pos,friendlyWorld(level).floorHeight(enemy.pos.x,enemy.pos.y)+.012f,{0,0},m_elapsed,level,true,int(enemy.kind)});
 if(closeHitStop)m_hitStopRemaining=.03f;
 if(level==m_level&&enemiesRemaining()==0)sound(Sound::Exit,.75f);
 return true;
}
void Game::storeChunk(){
 auto nav=std::move(m_levelNav);bool ready=m_levelNavReady;
 m_chunks[m_level]={m_world,std::move(nav),ready,m_enemies,m_pickups,m_kills,true,m_clutter};
}
Game Game::chunkView(int level)const{
 perf::Scope frameProfile(perf::ChunkCopy);
 Game view=*this;if(level==m_level)return view;auto&chunk=m_chunks[level];view.m_level=level;view.m_world=chunk.world;view.m_enemies=chunk.enemies;view.m_pickups=chunk.pickups;view.m_kills=chunk.kills;
 view.m_clutter=chunk.clutter;view.m_heldClutter=-1;view.m_player.pos=m_player.pos+chunkOffset(m_level)-chunkOffset(level);return view;
}
const World& Game::worldAt(Vec2& local)const{
 // Convert through world space rather than assuming chunk IDs run north/south.
 // Campaign keeps its existing authored offsets; Ashfall can therefore form a
 // genuine 2D grid with the same collision queries.
 Vec2 global=local+chunkOffset(m_level);int other=m_level;
 // Inside the active chunk it is the active chunk's (two maps of a custom campaign may share an origin).
 if(local.x>=0&&local.x<World::Width&&local.y>=0&&local.y<World::Height)return m_world;
 for(int level=0;level<chunkCount();++level){auto origin=chunkOffset(level);
  if(global.x>=origin.x&&global.x<origin.x+World::Width&&global.y>=origin.y&&global.y<origin.y+World::Height){other=level;break;}
 }
 if(other==m_level)return m_world;
 local=global-chunkOffset(other);return m_chunks[other].world;
}
void Game::crossChunkBoundary(){
 Vec2 global=m_player.pos+chunkOffset(m_level);int next=m_level;
 // Still inside this map: no crossing (another map may share its origin).
 if(m_player.pos.x>=0&&m_player.pos.x<World::Width&&m_player.pos.y>=0&&m_player.pos.y<World::Height)return;
 for(int level=0;level<chunkCount();++level){auto origin=chunkOffset(level);
  if(global.x>=origin.x&&global.x<origin.x+World::Width&&global.y>=origin.y&&global.y<origin.y+World::Height){next=level;break;}
 }
 if(next==m_level)return;int previous=m_level;dropBody();releaseBodyGrab();clearLockerMotion(false); // the path's poses belong to the old chunk
 // Release a captive while their local coordinates still belong to this
 // chunk, before the seam checkpoint serializes the new player ownership.
 if(heldNpc()>=0)releaseNpc(true);
 auto shift=chunkOffset(m_level)-chunkOffset(next);bool carried=holdingClutter();Clutter held;if(carried){held=m_clutter[m_heldClutter];m_clutter.erase(m_clutter.begin()+m_heldClutter);}m_heldClutter=-1;
 // Outdoor pursuers standing at the seam hand off with the player. Without
 // this, changing the active chunk froze an alerted creature one metre behind
 // an invisible ownership boundary even though the terrain itself was seamless.
 std::vector<Enemy> followers;std::vector<AiTargetRef> moved;
 // A recurring hunter on the player's heels, and anything else giving chase,
 // comes through after them in any world: it keeps its place behind the seam and walks in at the crossing
 // (Game::hunterArrive), taking as long as the distance it had to cover.
 const bool open=m_worldId==WorldId::Ashfall;
 // On a co-op host only what hunts him: a guest's hunter stays with the guest (chaseThrough).
 auto hunting=[&](const Enemy&e){return atHeels(e,m_player.pos)&&(m_remoteBodies.empty()||e.target==0);};
 // A companion that is up (not dormant, not held) comes too, from wherever it is on this map, and also if it has not got
 // here yet from the last one. (It had to be within 20 m, so if you ran, it stood in an empty room for the rest of the game.)
 // It goes only where it fits: not into a duct after you.
 auto fitsThrough=[&](const Enemy& e){const Vec2 back{std::clamp(m_player.pos.x,.5f,World::Width-.5f),std::clamp(m_player.pos.y,.5f,World::Height-.5f)};const float wide=std::min(e.radius(),.3f);
  for(Vec2 off:{Vec2{0,0},Vec2{.35f,0},Vec2{-.35f,0},Vec2{0,.35f},Vec2{0,-.35f}}){const Vec2 at=back+off;if(hullFits(at,groundHeight(at,m_player.z+.3f,wide)+.02f,e.hull(),wide,false,false))return true;}return false;};
 auto comes=[&](const Enemy&e){return e.companion()&&e.order==std::uint8_t(SummonOrder::Follow)&&(m_remoteBodies.empty()||e.lead==0)&&e.alive&&!e.frozen&&!(e.wakeState&&!state(e.wakeState))&&fitsThrough(e);};
 if(open||std::any_of(m_enemies.begin(),m_enemies.end(),hunting)||std::any_of(m_enemies.begin(),m_enemies.end(),comes)){
  moved.assign(m_enemies.size(),{});std::vector<Enemy> staying;
  const Vec2 crossing=m_player.pos+shift;
  for(size_t i=0;i<m_enemies.size();++i){auto enemy=m_enemies[i];
   auto local=enemy.pos+shift;
   float outsideX=local.x<0?-local.x:local.x>=World::Width?local.x-World::Width:0;
   float outsideY=local.y<0?-local.y:local.y>=World::Height?local.y-World::Height:0;
   const bool hunter=comes(enemy)||(!open&&hunting(enemy));
   if(hunter||(open&&enemy.alive&&enemy.awareness>0&&std::max(outsideX,outsideY)<1.6f)){
    if(hunter)sendAfter(enemy,previous,local,crossing);
    else{if(enemy.originLevel<0&&!enemy.scriptSpawned){enemy.originLevel=previous;enemy.originHome=enemy.home;}
     enemy.pos={std::clamp(local.x,.24f,23.76f),std::clamp(local.y,.24f,23.76f)};enemy.lastKnown+=shift;enemy.waypoint+=shift;enemy.home=enemy.pos;}
    moved[i]={ShotKind::Enemy,next,-1-int(followers.size())};followers.push_back(enemy);
   }else{moved[i]={ShotKind::Enemy,previous,int(staying.size())};staying.push_back(enemy);}
  }
  if(!followers.empty())m_enemies=std::move(staying);else moved.clear();
 }
 // Loose objects can cross any stitched edge. Transfer ownership only when the
 // object's world-space position belongs to the same destination as the player.
 std::vector<Clutter> following;
 for(auto it=m_clutter.begin();it!=m_clutter.end();){Vec2 objectGlobal=it->pos+chunkOffset(previous);auto origin=chunkOffset(next);
  if(objectGlobal.x>=origin.x&&objectGlobal.x<origin.x+World::Width&&objectGlobal.y>=origin.y&&objectGlobal.y<origin.y+World::Height){
   auto item=*it;item.pos=objectGlobal-origin;following.push_back(item);it=m_clutter.erase(it);
  }else ++it;}
 ensureChunk(next);storeChunk();auto&chunk=m_chunks[next];m_world=chunk.world;m_levelNav=std::move(chunk.nav);m_levelNavReady=chunk.navReady;chunk.nav={};chunk.navReady=false;m_enemies=chunk.enemies;m_pickups=chunk.pickups;m_clutter=chunk.clutter;m_kills=chunk.kills;m_level=next;m_player.pos+=shift;m_vrAimPosition.x+=shift.x;m_vrAimPosition.y+=shift.y;for(auto&hand:m_vrHandPosition){hand.x+=shift.x;hand.y+=shift.y;}for(auto&hand:m_vrPreviousFist){hand.x+=shift.x;hand.y+=shift.y;}
 if(carried){held.pos+=shift;m_heldClutter=int(m_clutter.size());m_clutter.push_back(held);}
 m_clutter.insert(m_clutter.end(),following.begin(),following.end());
 int firstFollower=int(m_enemies.size());
 for(auto&enemy:followers){enemy.z=enemy.arrive>0?m_world.supportBelow(enemy.waypoint.x,enemy.waypoint.y,m_player.z+.25f):m_world.supportBelow(enemy.pos.x,enemy.pos.y,enemy.z+.25f);enemy.lastKnownZ=enemy.homeZ=enemy.z;m_enemies.push_back(enemy);}
 m_playerNoise.pos+=shift;
 for(auto&c:m_casings){c.position.x+=shift.x;c.position.y+=shift.y;}
 for(auto&ref:moved)if(ref.index<0)ref.index=firstFollower-1-ref.index;
 if(!moved.empty())remapEnemyRefs(previous,moved);
 for(auto&event:m_sounds)if(event.spatial||std::isfinite(event.z))event.position+=shift;
 m_activeLog=-1;m_logTime=0;m_pickupNoticeTime=0;
 reportMapHealthLoad();
 // The two Engineering fetch routes lead back to lower-numbered rooms.
 // Save on the far side of the seam, once ownership and player position agree.
 const bool returningWithPart=(previous==199&&state(stateId("eng_breaker_part")))||
                              (previous==183&&state(stateId("eng_keycard")));
 if(m_worldId==WorldId::Custom||(m_worldId==WorldId::Campaign&&
    (next>previous||(returningWithPart&&!dead()))))saveCheckpoint();
}
void Game::loadLevel(int level,bool carry,bool reportHealth) {
    float health=m_player.health;auto pools=m_player.pools;
    // Spilt liquid belongs to the maps it was spilt in: a new map (or a new game) starts dry.
    m_liquidDrops.clear();m_puddles.clear();
    m_climbing=m_climbLatch=m_climbSpent=m_swimming=false;m_haul={};m_climbRest=0;m_takeoff=m_player.z;m_ledgeWant=0;m_ledgeHint=0;m_vrPull={};m_air=1;m_choke=0;m_guestAir.clear();m_photo={};m_shot={};m_shotSeen.clear();m_shotShield.clear();m_doorDents.clear();
    clearLockerMotion(true);m_capture={};m_level=std::clamp(level,0,chunkCount()-1);m_world=makeWorld(m_level);m_levelNav={};m_levelNavReady=false;m_previousJump=false;m_previousUse=false;m_jumpBuffer=0;m_coyote=0;m_activeLog=-1;m_logTime=0;
    m_player = {};
    m_player.pos = m_world.definition().playerStart;
    m_player.angle = m_world.definition().spawnYaw;
    m_player.pitch = m_world.definition().spawnPitch;
    m_player.health = 100.0f;
    // A fresh map: the shotgun's 72 with six in the tube, no 9 mm and no handgun rounds.
    m_player.pools={AmmoPool{},AmmoPool{72,6},AmmoPool{},AmmoPool{}};
    if(carry){m_player.health=health;m_player.pools=pools;}
    m_player.z = startHeight();
    m_player.verticalVelocity = 0.0f;
    m_player.grounded = true;
    m_velocity = {};

    m_enemies.clear();
    for(const auto& spawn:m_world.creatureSpawns())spawnCreature(spawn);
    m_pickups.clear();
    for(const auto& spawn:m_world.pickupSpawns()){m_pickups.push_back({spawn.position,spawn.kind,true,spawn.z,spawn.respawn});m_pickups.back().item=spawn.item;}

    m_previousFire = false;
    m_previousReload = false;m_triggerReset=true;m_reloadLength=0;m_emptyReload=false;
    m_weaponKick = 0.0f; m_reloadTimer=0; m_shotCooldown = 0.0f;
    m_damageFlash = 0.0f;
    m_elapsed = 0.0f;
    m_casings.clear();m_spread=m_recoilDebt=0;   // spent cases belong to the map they fell in
    m_dryFill.clear();m_waterSplashes.clear();m_waterField.still();m_waterFieldTime=0;m_waterFeet=-1e9f;m_wakeWay=0;m_waterSoundsSeen=0;m_waterNpcDown.clear();m_waterDeaths.clear();
    m_kills = 0;
    m_won = false;
    m_hitFlash=0;m_critFlash=0;
    m_weaponMotion={};m_sway={};m_swayVelocity={};m_elbowVelocity=0;m_shotAge=10;
    if(!carry){m_switchTarget=WeaponId::Fists;m_switchRaise=false;}
    if(m_switchTarget!=WeaponId::Fists){m_equippedWeapon=m_switchTarget;m_switchTarget=WeaponId::Fists;}m_switchRaise=false;
    m_holster=firearmPool().total==0?1.f:0.f;m_punchAge=10;m_punchLeft=false;m_guarding=false;m_verticalSpring=m_verticalSpringVelocity=0;
    m_sounds.clear();m_stepDistance=0;m_stepVariant=0;m_stepNoise=0;
    m_pickupNotice.clear();m_pickupNoticeTime=0;m_areaTitle.clear();
    m_darkness=m_flashlightJam=0;m_darknessSettled=false;
    seedClutter();settleLeads(m_level);
    if(m_world.hasLift()&&!m_hazmat.initialized)m_hazmat.seed(m_world);
    updateHungSuits(0);
    if(reportHealth)reportMapHealthLoad();
}
void Game::sound(Sound sound,float gain,float pitch){
 bool foot=footstepSound(sound)||sound==Sound::Land;
 Point3 origin{m_player.pos.x,m_player.pos.y,m_player.z+(foot?.04f:m_player.eye)};
 if(gunshotSound(sound)&&m_vrAimValid)origin=m_vrAimPosition;
 m_sounds.push_back({sound,{origin.x,origin.y},gain,pitch,false,17,origin.z});
}
void Game::enemySound(const Enemy& enemy,int action,float gain,float pitch){const auto& traits=creatureTraits(enemy.kind);
 // The mutated men, the Snatcher and the transformed workers die as men, not with the Brute's
 // roar: one of four death groans, never the last one heard, a shade apart per body.
 if(action==2&&(enemy.kind==CreatureKind::Mutant||enemy.kind==CreatureKind::Snatcher||enemy.kind==CreatureKind::Transformed)){
  const StateId last=stateId("creature_death_last"),deaths=stateId("creature_deaths");const unsigned seed=unsigned(std::lround(std::fabs(enemy.home.x*7+enemy.home.y*13)));
  int pick=int((seed+unsigned(state(deaths)))%4u);if(pick+1==state(last))pick=(pick+1)%4;
  setState(last,pick+1);setState(deaths,state(deaths)+1);
  m_sounds.push_back({Sound(int(Sound::VoxTransformedDeath1)+pick),enemy.pos,gain,pitch*(.94f+.04f*float(seed%4u)),true,19,(enemy.bodyBottom()+enemy.bodyTop())*.5f});return;}
 m_sounds.push_back({Sound(int(Sound::SpiderCall)+traits.voice*3+action),enemy.pos,gain,pitch*traits.voicePitch,true,17,(enemy.bodyBottom()+enemy.bodyTop())*.5f});}

int Game::hostilesRemaining(int level)const{
 perf::count(perf::HostileCensus);
 // Developer mode removes the creatures but not the Cleanup Force. Counting
 // nobody opens the enemy-clear doors and script gates a tester has to pass;
 // the guards themselves still patrol, hunt and go down to a takedown.
 if(m_peaceful)return 0;
 const auto&enemies=level==m_level?m_enemies:m_chunks[level].enemies;int n=int(std::count_if(enemies.begin(),enemies.end(),[](const Enemy&e){return e.alive&&factionsHostile(e.faction,AiFaction::Player);}));
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();if(npc.level==level&&track.ai.mode==ActorAiMode::Guard&&track.ai.armed&&track.health&&autonomousActor(track)&&!npcIncapacitated(i)&&npc.pose.clip!=4&&(!track.deadState||!state(track.deadState))&&guardHostileToPlayer(i))++n;}return n;
}
int Game::enemiesRemaining()const{return hostilesRemaining(m_level);}
const Enemy* Game::targetEnemy()const{
 const Enemy* target=nullptr;float nearest=18;
 Vec2 f{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(auto&e:m_enemies){auto d=e.pos-m_player.pos;float along=dot(d,f);float height=m_player.z+m_player.eye+along*std::tan(m_player.pitch/140.f);
  if(e.alive&&along>0&&along<nearest&&std::fabs(d.x*f.y-d.y*f.x)<.55f&&height>=e.bodyBottom()&&height<=e.bodyTop()&&m_world.rayClear(m_player.pos,m_player.z+m_player.eye,e.pos,height)){target=&e;nearest=along;}
 }return target;
}
bool Game::testCombat(){
 if(weaponCount()<1||weaponDef(WeaponId::Shotgun).cycle.tubeCapacity!=6||hitscanDamageAt(weaponDef(WeaponId::Shotgun).hitscan,3.f)!=34.f||kUnarmedMelee.damage!=28.f)return false;
 for(auto kind:{Enemy::Kind::Huntsman,Enemy::Kind::Wasp,Enemy::Kind::Brute}){
  auto encounter=validationScene(kind);encounter.m_player.pitch=-35;int shots=0;int tube=weaponDef(WeaponId::Shotgun).cycle.tubeCapacity;
  auto&shells=encounter.m_player.pool(WeaponId::Shotgun);
  while(encounter.m_enemies[0].alive&&shots<10){encounter.shoot();++shots;if(shells.loaded==0&&shells.total>0)shells.loaded=std::min(tube,shells.total);}
  int expected=kind==Enemy::Kind::Huntsman?4:kind==Enemy::Kind::Wasp?3:9;
  if(shots!=expected||encounter.m_kills!=1)return false;
 }
 Game g;g.m_enemies.resize(1);g.m_player.pos={3.5f,4.5f};g.m_player.angle=0;g.m_player.pitch=-35;g.m_enemies[0].pos={5.5f,4.5f};
 auto scar=validationScene(Enemy::Kind::Huntsman);scar.m_enemies.clear();scar.m_player.pos={1.5f,1.5f};scar.m_player.angle=kPi;
 scar.shoot();if(scar.bulletImpacts().empty()||int(scar.bulletImpacts().size())>ShotgunPellets)return false;   // one mark at most for each of the eight pellets
 auto barrel=barrelInspection(.06f);if(barrel.world().tile(12,2)!='.'||barrel.barrelExplosions().size()!=1||barrel.barrelExplosions()[0].level!=0)return false;
 g.shoot();if(!g.m_enemies[0].alive||g.m_enemies[0].hp>=110)return false;
 g.shoot();g.shoot();if(!g.m_enemies[0].alive)return false;g.shoot();
 if(g.m_enemies[0].alive||g.m_kills!=1||!g.m_enemies[0].visible())return false;
 if(g.m_enemies[0].dissolve()!=0)return false;
 for(int i=0;i<int((Enemy::CorpseLifetime-Enemy::CorpseFade*.5f)*60);++i)g.update({},1.f/60.f);
 if(!g.m_enemies[0].visible()||g.m_enemies[0].dissolve()<=0||g.m_enemies[0].dissolve()>=1)return false;
 for(int i=0;i<int(Enemy::CorpseFade*60);++i)g.update({},1.f/60.f);
 if(g.m_enemies[0].visible())return false;
 g.restart();g.m_enemies.resize(1);g.m_enemies[0].pos=g.m_player.pos+Vec2{.7f,0};
 g.update({},.05f);if(g.m_player.health!=100||g.m_enemies[0].windup<=0)return false;
 for(int i=0;i<40;++i)g.update({},1.f/60.f);
 if(g.m_player.health>=100)return false;
 auto reload=validationScene(Enemy::Kind::Huntsman);reload.m_player.pool(WeaponId::Shotgun)={8,2};auto revision=reload.sessionRevision();auto position=reload.player().pos;
 const auto&tubeState=reload.player().pool(WeaponId::Shotgun);
 InputState reloadKey{};reloadKey.reload=true;reload.update(reloadKey,.01f);
 if(tubeState.total!=8||tubeState.loaded!=2||reload.sessionRevision()!=revision)return false;
 // Shell by shell, two to an insert: the first pair lands partway through the
 // first insert, the tube is full after the second, and the finish racks it.
 reloadKey.reload=false;for(int i=0;i<int((ShellStart+ShellInsert)*100)+2;++i)reload.update(reloadKey,.01f);
 if(tubeState.loaded!=4)return false;
 for(int i=0;i<int((ShellInsert+ShellFinish)*100)+4;++i)reload.update(reloadKey,.01f);
 if(tubeState.total!=8||tubeState.loaded!=6||lengthSq(reload.player().pos-position)>.0001f)return false;
 InputState scroll{};scroll.weaponScroll=-1;reload.update(scroll,.01f);if(reload.weaponEquipped())return false;
 scroll.weaponScroll=1;reload.update(scroll,.01f);if(!reload.weaponEquipped())return false;
 auto closeShot=validationScene(Enemy::Kind::Huntsman);closeShot.m_player.pos={4.5f,4.5f};closeShot.m_player.angle=0;closeShot.m_player.pitch=-65;closeShot.m_enemies[0].pos={5.3f,4.5f};closeShot.m_enemies[0].hp=20;closeShot.shoot();
 if(closeShot.m_enemies[0].alive)return false;
 // Repeated hits on a corpse must not count another kill or restart death.
 auto kills=closeShot.m_kills;auto decals=closeShot.m_bulletImpacts.size();
 if(closeShot.applyEnemyDamage(closeShot.m_enemies[0],150.f)||closeShot.m_kills!=kills||closeShot.m_bulletImpacts.size()!=decals)return false;
 closeShot.update({},1.f/60.f);closeShot.update({},1.f/60.f);if(closeShot.m_enemies[0].deathTime!=0)return false;
 closeShot.update({},1.f/60.f);if(closeShot.m_enemies[0].deathTime<=0)return false;
 auto closePunch=validationScene(Enemy::Kind::Huntsman);closePunch.m_player.pos={4.5f,4.5f};closePunch.m_player.angle=0;closePunch.m_player.pitch=-65;closePunch.m_enemies[0].pos={5.3f,4.5f};closePunch.m_enemies[0].hp=20;closePunch.punchImpact();
 if(closePunch.m_enemies[0].alive)return false;
 closePunch.update({},1.f/60.f);closePunch.update({},1.f/60.f);if(closePunch.m_enemies[0].deathTime!=0)return false;
 closePunch.update({},1.f/60.f);return closePunch.m_enemies[0].deathTime>0;
}
Game Game::validationScene(Enemy::Kind kind,float deathTime,float windup){
 Game g;g.m_enemies.resize(1);auto&e=g.m_enemies[0];e.kind=kind;e.pos={6.2f,4.5f};e.heading=kPi;e.moving=true;e.gait=2.f;e.windup=windup;e.hp=e.maxHp=kind==Enemy::Kind::Brute?280.f:kind==Enemy::Kind::Wasp?85.f:110.f;
 e.alive=deathTime<0;e.deathTime=std::max(0.f,deathTime);if(creatureTraits(kind).baked)e.hp=e.maxHp=creatureTraits(kind).health;g.m_player.angle=0;return g;
}
Game Game::mapInspection(Vec2 position,float angle,float pitch,int level,bool openDoors,float height,bool sceneryOnly,WorldId id){Game game(id);game.m_inspectionCamera=true;game.loadLevel(level,false);game.m_player.pos=position;game.m_player.z=height==-999?(game.m_world.hasTerrain()?game.groundHeight(position,float(World::TerrainMaxZ+1)):game.m_world.floorHeight(position.x,position.y)):height;game.m_player.angle=angle;game.m_player.pitch=pitch;
 if(sceneryOnly){game.m_enemies.clear();for(auto&chunk:game.m_chunks)chunk.enemies.clear();}
 if(openDoors){for(auto&chunk:game.m_chunks){for(int i=0;i<int(chunk.world.doors().size());++i)chunk.world.openDoor(i);chunk.world.updateDoors(2);}for(int i=0;i<int(game.m_world.doors().size());++i)game.m_world.openDoor(i);game.m_world.updateDoors(2);}game.updateStreaming(0);return game;}
void Game::detonateBarrel(int level,int tx,int ty){
 auto&world=friendlyWorld(level);if(world.tile(tx,ty)!='B')return;
 const float floor=world.floorHeight(tx+.5f,ty+.5f);const Vec2 at{tx+.5f,ty+.5f};world.destroyTile(tx,ty);rouseBodies(level,{float(tx),float(ty),floor},{tx+1.f,ty+1.f,floor+1.2f});
 m_barrelExplosions.push_back({at,floor+.55f,m_elapsed,level});if(m_barrelExplosions.size()>16)m_barrelExplosions.erase(m_barrelExplosions.begin());
 if(m_netPropsHost)m_netBlasts.push_back({level,tx,ty,true,{at.x,at.y,floor+.55f}});
 auto shift=chunkOffset(m_level)-chunkOffset(level);Vec2 here=at-shift;
 if(!m_netPropsRemote)blastProps({here.x,here.y,floor+.55f},false);
 float near=std::clamp(1.f-length(here-m_player.pos)/9.f,0.f,1.f);
 m_verticalSpringVelocity-=.6f+1.2f*near;m_damageFlash=std::max(m_damageFlash,.25f+.55f*near);
 m_sounds.push_back({Sound::LiftCrash,here,1.f,.8f,true,17,floor+.6f});
 // A scorch on the floor, and the barrel's own hull torn into pieces and thrown (the
 // renderer cuts each from the barrel's mesh and sheet; Scene3D draws the tile with yaw x).
 m_bulletImpacts.push_back({at,floor+.012f,{0,0},m_elapsed,level,false,-2,1.f});if(m_bulletImpacts.size()>96)m_bulletImpacts.erase(m_bulletImpacts.begin());
 auto&clutter=level==m_level?m_clutter:m_chunks[level].clutter;
 for(auto&c:Clutter::shards(ShardOf::Barrel,{at.x,at.y,floor+kBarrelSize[2]*.5f},kBarrelSize,-float(tx),6,3.6f,3.8f))clutter.push_back(c);
 if(m_netPropsRemote)return;   // (a guest: the show is his, the harm is the host's)
 auto&enemies=level==m_level?m_enemies:m_chunks[level].enemies;
 // What the blast kills it takes apart.
 for(auto&e:enemies)if(e.alive&&length(e.pos-at)<kUnarmedMelee.barrelRadius&&applyEnemyDamage(e,kUnarmedMelee.barrelDamage,false,false,level)){e.deathBlast=true;e.blastOrigin={at.x,at.y,floor+.3f};
  hitBurst(level,{e.pos.x,e.pos.y,(e.bodyBottom()+e.bodyTop())*.5f},{(e.pos.x-at.x)*.5f,(e.pos.y-at.y)*.5f,.8f},ImpactMaterial::Flesh,int(e.kind),2.2f,true);}
 // Barrels within reach go up in turn.
 int fuse=0;
 for(int y=ty-3;y<=ty+3;++y)for(int x=tx-3;x<=tx+3;++x){if((x==tx&&y==ty)||world.tile(x,y)!='B'||length(Vec2{x+.5f,y+.5f}-at)>2.6f)continue;
  bool queued=false;for(const auto&q:m_pendingBarrels)queued|=q.level==level&&int(std::floor(q.pos.x))==x&&int(std::floor(q.pos.y))==y;if(queued)continue;
  m_pendingBarrels.push_back({{x+.5f,y+.5f},floor,m_elapsed+.18f+.09f*float(fuse++),level});}
}
// A guest hearing of a blast (net/MatchWorld.cpp): all of the noise and none of the damage.
void Game::showBlast(int level,bool barrel,int x,int y,Point3 at){
 if(barrel){detonateBarrel(level,x,y);return;}
 m_barrelExplosions.push_back({{at.x,at.y},at.z,m_elapsed,level});if(m_barrelExplosions.size()>16)m_barrelExplosions.erase(m_barrelExplosions.begin());
 const Vec2 here=Vec2{at.x,at.y}+chunkOffset(level)-chunkOffset(m_level);m_sounds.push_back({Sound::LiftCrash,here,1,.9f,true,20,at.z});}
Game Game::barrelInspection(float age){auto game=mapInspection({12.5f,4.5f},-kPi*.5f,-35,0,false,-999,true);game.shoot();game.m_elapsed=std::max(0.f,age);return game;}

bool Game::lineOfSight(const Vec2& a,const Vec2& b)const{return m_world.rayClear(a,m_world.floorHeight(a.x,a.y)+.75f,b,m_world.floorHeight(b.x,b.y)+.75f);}

void Game::shoot(){
 if(dead()||m_won)return;
 const auto&gun=equippedWeaponDef();auto&rounds=m_player.pool(m_equippedWeapon);
 if(rounds.total<=0||rounds.loaded<=0){sound(gun.cycle.emptySound,.55f);return;}
 --rounds.total;--rounds.loaded;m_weaponKick=1;m_shotAge=0;m_quietShot=suppressed();
 float pitch=m_player.pitch/140.f;Point3 origin{m_player.head().x,m_player.head().y,m_player.z+m_player.eye},direction{std::cos(m_player.angle)*std::cos(pitch),std::sin(m_player.angle)*std::cos(pitch),std::sin(pitch)};
 if(m_vrAimValid){origin=m_vrAimPosition;direction=m_vrAimDirection;}
 float size=std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);if(size>.0001f)direction=direction*(1/size);
 // Full auto: the round leaves anywhere in the bloomed cone (evenly over its disc),
 // then the view climbs and wanders for the next.
 if(gun.cycle.fullAuto){
  const float cone=shotSpread(),turn=nextSpreadRandom()*2*kPi,r=cone*std::sqrt(nextSpreadRandom());
  Point3 side{-direction.y,direction.x,0};float l=std::sqrt(side.x*side.x+side.y*side.y);side=l>1e-4f?side*(1/l):Point3{1,0,0};
  const Point3 up{direction.y*side.z-direction.z*side.y,direction.z*side.x-direction.x*side.z,direction.x*side.y-direction.y*side.x};
  direction=direction+side*(std::cos(turn)*r)+up*(std::sin(turn)*r);size=std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);direction=direction*(1/size);
  m_spread=std::min(gun.cycle.spreadMax,m_spread+gun.cycle.spreadPerShot);
  if(!m_vrAimValid){const float steady=1-(1-gun.cycle.spreadAimed)*.5f*m_aimBlend;   // down the sights it climbs a little less
   const float climb=gun.cycle.recoilClimb*steady*(.85f+.3f*nextSpreadRandom());
   const float before=m_player.pitch;m_player.pitch=std::clamp(m_player.pitch+climb,-210.f,210.f);m_recoilDebt+=m_player.pitch-before;
   m_player.angle=wrapAngle(m_player.angle+(nextSpreadRandom()*2-1)*gun.cycle.recoilYaw*steady);}
 }
 // Each round's own report: a full-auto stream is not one sample repeated.
 const float pitchVary=gun.cycle.fullAuto?.94f+.12f*nextSpreadRandom():1.f;
 m_sounds.push_back({m_quietShot?Sound::PistolQuiet:gun.cycle.fireSound,{origin.x,origin.y},.95f,pitchVary,false,17,origin.z});
 // Quiet is not silent. Whoever is in the room with it knows, and it gets worse as the wipes go.
 if(m_quietShot){m_sounds.back().aiRadius=suppressorLeft(m_netSlot)>10?5.f:8.f;if(!m_match)spendSuppressor(m_netSlot);}
 // The pistols throw their brass with every round (the pump gun when it is worked).
 if(sidearm(m_equippedWeapon)&&!(m_vrAimValid&&vrMagazineGun(m_equippedWeapon)))ejectCasing(m_equippedWeapon==WeaponId::Handgun?1:2,ejectionPort(m_equippedWeapon),ejectionVelocity(m_equippedWeapon));
 // In a match the host traces every shot, its own included (Match.cpp); the flash and recoil stay here.
 if(m_match&&m_match->localShot(origin,direction,int(m_equippedWeapon)))return;
 if(m_equippedWeapon==WeaponId::Shotgun){
  // Eight independent rays from one seed (the same spread a match client re-creates from the host's).
  const std::uint32_t seed=std::uint32_t(nextSpreadRandom()*16777215.f)*2654435761u^std::uint32_t(m_elapsed*1000.f);
  const HitscanDef pellet=pelletDef(gun.hitscan);
  for(int p=0;p<ShotgunPellets;++p){const Point3 d=pelletDirection(direction,seed,p);const auto hit=traceShot(origin,d,pellet.maxRange);resolveShot(hit,origin,d,pellet,true);}
  return;}
 auto hit=traceShot(origin,direction,gun.hitscan.maxRange,-1,false,&gun.hitscan);
 resolveShot(hit,origin,direction,gun.hitscan,true);
}
Game Game::goreInspection(Enemy::Kind kind,int mode,float age,bool empty){
 Game g=validationScene(kind,mode==4?-1.f:0.f);auto&e=g.m_enemies[0];auto&p=g.m_player;const int level=g.m_level;
 p.pos={4.2f,4.5f};p.angle=0;p.z=g.m_world.floorHeight(p.pos.x,p.pos.y);p.pitch=-30;
 e.pos={6.1f,4.5f};e.home=e.pos;e.z=g.m_world.floorHeight(e.pos.x,e.pos.y);e.heading=kPi;e.moving=false;e.deathSerial=1;e.deathSurface=0;
 g.m_elapsed=1;g.m_inspectionCamera=true;
 if(mode==3){p.pos={4.3f,4.5f};p.pitch=-122;}
 if(empty||mode==3){e.alive=false;e.hp=0;e.deathTime=99;}
 if(empty){g.m_elapsed=1+age;return g;}
 if(mode==3){
  for(int m=0;m<int(ImpactMaterial::Count);++m){float x=4.9f+.32f*float(m%5),y=4.5f+(m<5?-.3f:.3f),floor=g.m_world.floorHeight(x,y);
   g.hitBurst(level,{x,y,floor+.01f},{0,0,1},ImpactMaterial(m),-1,1.f,false);
   g.m_bulletImpacts.push_back({{x,y},floor,{0,0},1.f,level,false,0,1.f,m});}
  g.m_elapsed=1+age;return g;}
 if(mode==4){
  e.pos={5.9f,4.5f};e.home=e.pos;e.hp=5*creatureTraits(kind).armour; // one round finishes it (through any hide)
  p.pitch=std::atan2((e.bodyBottom()+e.bodyTop())*.5f-(p.z+p.eye),length(e.pos-p.pos))*140.f;
  g.shoot();p.pitch=-30;
  for(float t=0;t<age;t+=1.f/60)g.update(InputState{},1.f/60);
  return g;}
 e.alive=false;e.hp=0;e.deathTime=age;e.deathPush={1.6f,.2f,.5f};
 if(mode==1){const float top=creatureTraits(kind).top*e.scale;const Point3 eye{p.pos.x,p.pos.y,p.z+p.eye};
  static constexpr float aim[][2]={{.2f,-.1f},{.2f,.1f},{.65f,-.22f},{.65f,.22f},{.9f,0}};
  for(const auto&a:aim){Point3 target{e.pos.x,e.pos.y+a[1]*std::max(1.f,top),e.bodyBottom()+a[0]*(e.bodyTop()-e.bodyBottom())},d=target-eye;
   float distance=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);d=d*(1.f/distance);
   g.m_shotRays.push_back({eye,d,distance,1.f,90.f,3.f,level});g.hitBurst(level,target,d,ImpactMaterial::Flesh,int(kind),1.2f,true);}}
 if(mode==2){e.deathBlast=true;e.blastOrigin={e.pos.x-.4f,e.pos.y,e.z+.2f};e.deathPush={2.2f,0,1.4f};}
 g.m_elapsed=1+age;return g;
}
Game Game::stalkerInspection(int clip,float phase,int view,Enemy::Kind kind){
 auto game=mapInspection({18.6f,18.5f},0,clip==4?-35.f:0.f,3,true,-9,false);
 if(view){game.m_player.pos={21.5f,21.2f};game.m_player.angle=-kPi*.5f;}
 game.m_enemies.resize(1);auto& e=game.m_enemies[0];e={};e.kind=kind;e.pos={21.5f,18.5f};e.z=-9;e.home=e.pos;e.heading=kPi;e.hp=e.maxHp=kind==Enemy::Kind::Warden||!creatureTraits(kind).baked?320.f:creatureTraits(kind).health;
 game.posePreviewCreature(clip,phase);
 return game;
}
// Holds the first creature at one point of a clip: 0 idle, 1 move, 2 attack
// (the kind's own wind-up, then the strike), 3 pain, 4 death. The transformed's
// attack is its leap and bite (the first .15 in the air), and its clip 5 the
// overhead blow (wind-up to .55, then the strike).
void Game::posePreviewCreature(int clip,float phase){
 auto& e=m_enemies.at(0);e.alive=true;e.moving=false;e.windup=e.strike=e.painFlash=e.deathTime=0;e.stalkMode=Enemy::StalkMode::Watch;e.stalkTimer=0;
 const auto& traits=creatureTraits(e.kind);m_elapsed=(phase-e.home.x*.1f)*traits.idleSeconds;
 if(clip==1){e.moving=true;e.gait=phase*2*kPi;}
 if(clip==2&&e.kind==Enemy::Kind::Transformed){if(phase<.15f){e.stalkMode=Enemy::StalkMode::Rush;e.stalkTimer=(1-phase/.15f)*TransformedLeap;}else{e.stalkMode=Enemy::StalkMode::Grab;e.stalkTimer=(1-(phase-.15f)/.85f)*TransformedHold;}}
  else if(clip==2){float contact=creatureTraits(e.kind).contact;if(phase<contact)e.windup=(1-phase/contact)*creatureTraits(e.kind).windup;else e.strike=1-(phase-contact)/(1-contact);}
 if(clip==5){if(phase<.55f)e.windup=(1-phase/.55f)*traits.windup;else e.strike=std::max(.001f,1-(phase-.55f)/.45f);}
 if(clip==3)e.painFlash=1-phase;
 if(clip==4){e.alive=false;e.deathTime=phase*traits.deathSeconds;}
}
// A creature alone on the Maintenance District's lit floor, filmed from the
// front (view 0) or its left side (view 1) far enough back to hold its height.
Game Game::creaturePreview(Enemy::Kind kind,int view){
 const Vec2 at{14.f,12.f};const float floor=-19.f,back=creatureTraits(kind).top*1.9f;
 auto game=mapInspection(view?Vec2{at.x-back,at.y}:Vec2{at.x,at.y-back},view?0.f:kPi*.5f,-5.f,53,true,floor,true);
 game.m_enemies.resize(1);auto& e=game.m_enemies[0];e={};e.kind=kind;e.pos=at;e.z=floor;e.home=e.pos;e.heading=-kPi*.5f;e.hp=e.maxHp=creatureTraits(kind).health;
 game.posePreviewCreature(0,0);
 return game;
}
Game Game::terminalInspection(int level,int terminal){
 Game game;game.loadLevel(level,false);const auto&t=game.world().terminals().at(size_t(terminal));
 game.m_player.pos=t.position+Vec2{0,-1.5f};game.m_player.z=game.world().floorHeight(t.position.x,t.position.y)+t.z;game.m_player.angle=kPi*.5f;
 game.m_activeLog=terminal;game.m_logTime=30;game.m_enemies.clear();return game;
}
void Game::reloadWeapon(){
 const auto&cycle=equippedWeaponDef().cycle;const auto&rounds=firearmPool();
 if(dead()||m_won||holdingClutter()||!m_weaponEquipped||m_switchTarget!=WeaponId::Fists||m_reloadTimer>0||rounds.loaded>=cycle.tubeCapacity||rounds.total<=rounds.loaded)return;
 // A dry magazine takes longer: the slide is back and has to be released.
 m_emptyReload=rounds.loaded<=0&&cycle.emptyReloadTime>0;
 m_reloadTimer=m_reloadLength=m_emptyReload?cycle.emptyReloadTime:cycle.reloadTime;
 if(m_equippedWeapon==WeaponId::Shotgun){const int inserts=(std::min(cycle.tubeCapacity,rounds.total)-rounds.loaded+ShellsPerInsert-1)/ShellsPerInsert;m_reloadTimer=m_reloadLength=ShellStart+inserts*ShellInsert+ShellFinish;}
 m_shotCooldown=std::max(m_shotCooldown,m_equippedWeapon==WeaponId::Shotgun&&rounds.loaded>0?ShellStart:m_reloadTimer);m_weaponKick=cycle.reloadKick;
 m_vrChamberEmpty=m_vrPumpBack=false; // a reload chambers a round
}

void Game::updatePickups() {
    if(dead())return;
    const Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
    for (auto& p : m_pickups) {
        if(!p.active)continue;
        // Underfoot, or up on a desk, shelf or locker within arm's reach and in view.
        const Vec2 delta=p.pos-m_player.pos;const float d=length(delta),rise=pickupHeight(p)-m_player.z;
        const bool over=d<=.45f&&std::fabs(rise)<=.5f;
        const bool reach=!over&&rise>.5f&&rise<=1.25f&&d>=.15f&&d<=.8f&&dot(delta,forward)>d*.6f&&m_world.rayClear(m_player.pos,m_player.z+m_player.eye,p.pos,pickupHeight(p)+.05f);
        if(!over&&!reach)continue;
        if(!canCollectPickup(p))continue;
        if(m_match&&!m_match->m_host){
            m_match->requestPickup(m_level,int(&p-m_pickups.data()));
            continue;
        }
        collectPickup(p);
    }
}

bool Game::canCollectPickup(const Pickup& p)const{
    if(p.kind==Pickup::Kind::Health&&m_player.health>=100)return m_medkits<5&&!crewRule();
    if(p.kind==Pickup::Kind::Medkit)return m_medkits<5;
    if(p.kind==Pickup::Kind::Good)return itemText(p.item)&&goodsCarried(m_netSlot,p.item)+questItemCount(p.item)<9;
    return true;
}

// A guest reaches here only after the host awards this particular box.
void Game::collectPickup(Pickup& p,float awardedHealth){
    if (p.kind == Pickup::Kind::Health) {
        if(awardedHealth==0.f||(awardedHealth<0.f&&m_player.health>=100.f)){
            ++m_medkits;p.active=false;m_pickupNotice="STORED FIRST AID / I TO USE";m_pickupNoticeTime=2;sound(Sound::Pickup,.6f);return;
        }
        const float after=awardedHealth>0?awardedHealth:std::min(100.f,m_player.health+35.f);
        const float gained=std::max(0.f,after-m_player.health);m_player.health=after;
        if(crewRule()&&opsHost())crewMend(m_netSlot);
        m_pickupNotice="RECOVERED "+std::to_string(int(gained))+" HEALTH";
    } else if (p.kind == Pickup::Kind::Good) {
        const auto* item=itemText(p.item);if(!item)return;
        giveQuestItem(p.item);m_pickupNotice="TOOK "+item->name+(item->mends&&crewRule()?" / FOR WHOEVER IS BLEEDING":m_vrInputActive?" / IT IS IN YOUR PACK":" / I TO USE");
    } else if (p.kind == Pickup::Kind::Medkit) {
        ++m_medkits;m_pickupNotice=crewRule()?"TOOK A MEDKIT / FOR A TEAMMATE":"TOOK A MEDKIT / I TO USE";
    } else if (p.kind == Pickup::Kind::MachinePistol) {
        // The MAC-11 itself, a full magazine in it; drawn when it is new, otherwise its rounds.
        const auto&def=playerWeaponDef(WeaponId::MachinePistol);const bool fresh=!hasMachinePistol();
        grantMachinePistol(def.cycle.tubeCapacity);
        m_pickupNotice=std::string(fresh?"TOOK MAC-11 / .380 x ":"TOOK .380 x ")+std::to_string(def.cycle.tubeCapacity);
        if(fresh&&heldNpc()<0&&!takedownActive()&&!holdingClutter())selectWeapon(WeaponId::MachinePistol);
    } else if (p.kind == Pickup::Kind::Handgun) {
        // The pistol itself, a magazine in it; drawn when it is new, otherwise its rounds.
        const auto&def=playerWeaponDef(WeaponId::Handgun);const bool fresh=!hasHandgun();
        grantHandgun(def.cycle.tubeCapacity);
        m_pickupNotice=std::string(fresh?"TOOK HANDGUN / 9MM x ":"TOOK 9MM x ")+std::to_string(def.cycle.tubeCapacity);
        if(fresh&&heldNpc()<0&&!takedownActive()&&!holdingClutter())selectWeapon(WeaponId::Handgun);
    } else if (p.kind == Pickup::Kind::Sniper) {
        // The rifle itself, a magazine in it (the five-round pickup size twice over once it is carried); drawn when it is new.
        const auto&def=playerWeaponDef(WeaponId::Sniper);const bool fresh=!hasSniper();
        grantSniper(fresh?def.cycle.tubeCapacity:def.cycle.pickupAmount);
        m_pickupNotice=std::string(fresh?"TOOK SNIPER RIFLE / .308 x ":"TOOK .308 x ")+std::to_string(fresh?def.cycle.tubeCapacity:def.cycle.pickupAmount);
        if(fresh&&heldNpc()<0&&!takedownActive()&&!holdingClutter())selectWeapon(WeaponId::Sniper);
    } else if (p.kind == Pickup::Kind::Shotgun) {
        // The drop is the gun with a box of shells (a new gun comes loaded); drawn when it is new or the hands are bare.
        const auto&def=playerWeaponDef(WeaponId::Shotgun);const bool fresh=!m_shotgunOwned;m_shotgunOwned=true;
        AmmoPool& shells=m_player.pool(WeaponId::Shotgun);shells.total+=def.cycle.pickupAmount;if(fresh)shells.loaded=std::min(shells.total,def.cycle.tubeCapacity);
        m_pickupNotice="TOOK SHOTGUN / "+std::to_string(def.cycle.pickupAmount)+" SHELLS";
        if((fresh||unarmed())&&heldNpc()<0&&!takedownActive()&&!holdingClutter())selectWeapon(WeaponId::Shotgun);
    } else if (p.kind == Pickup::Kind::SniperAmmo) {
        // A box of .308: it feeds the rifle (and waits for it, like the pistol's 9 mm).
        const int rounds=playerWeaponDef(WeaponId::Sniper).cycle.pickupAmount;m_player.pool(WeaponId::Sniper).total+=rounds;
        m_pickupNotice="COLLECTED "+std::to_string(rounds)+" ROUNDS .308";
    } else {
        // Each box feeds its own gun, whatever is in hand; 9 mm waits for the pistol, .380 for the MAC-11.
        const bool nine=p.kind==Pickup::Kind::HandgunAmmo,mac=p.kind==Pickup::Kind::MacAmmo;const auto&def=playerWeaponDef(nine?WeaponId::Handgun:mac?WeaponId::MachinePistol:WeaponId::Shotgun);
        int rounds=def.cycle.pickupAmount;m_player.pool(def.id).total+=rounds;
        m_pickupNotice="COLLECTED "+std::to_string(rounds)+(nine?" ROUNDS 9MM":mac?" ROUNDS .380":" SHELLS");
    }
    p.active = false;
    m_pickupNoticeTime=2.f;
    sound(Sound::Pickup,.6f,p.kind==Pickup::Kind::Health?1.15f:p.kind==Pickup::Kind::HandgunAmmo?1.08f:p.kind==Pickup::Kind::MacAmmo?1.04f:p.kind==Pickup::Kind::MachinePistol?.9f:p.kind==Pickup::Kind::Handgun?.95f:p.kind==Pickup::Kind::Shotgun?.85f:p.kind==Pickup::Kind::Sniper?.8f:p.kind==Pickup::Kind::SniperAmmo?.92f:1.f);
}
// Every map's taken pickups, not only the one being stood on. `otherwise` is the wait of one the map gave no time (a
// deathmatch's 30 s; 0 never). A guest only counts (`truth` false): the host says when it is back, and a guest who
// inherits the match carries on from the same second instead of losing the guns for good.
void Game::restockPickups(float dt,float otherwise,bool truth){
 for(int level=0;level<chunkCount();++level)for(auto& p:level==m_level?m_pickups:m_chunks[size_t(level)].pickups){
  if(p.active)continue;
  const float wait=p.respawn>0?p.respawn:otherwise;if(wait<=0)continue;
  p.away=std::min(p.away+dt,wait);
  if(truth&&p.away>=wait){p.active=true;p.away=0;}}
}
const Pickup* Game::nearbyPickup()const{
 const Pickup* nearest=nullptr;float distance=2.5f;Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(auto&p:m_pickups){auto delta=p.pos-m_player.pos;float d=length(delta);float z=pickupHeight(p);if(p.active&&std::fabs(m_player.z-z)<.8f&&d<distance&&dot(delta,forward)>d*.6f&&m_world.rayClear(m_player.pos,m_player.z+m_player.eye,p.pos,z+.2f)){nearest=&p;distance=d;}}
 return nearest;
}
bool Game::testPickups(){
 auto g=validationScene(Enemy::Kind::Huntsman,3);g.m_pickups={{{3.5f,4.5f},Pickup::Kind::Health,true}};
 g.updatePickups();if(g.m_pickups[0].active||g.m_medkits!=1)return false;g.m_pickups[0].active=true;
 g.m_player.health=85;g.updatePickups();if(g.m_player.health!=100||g.m_pickups[0].active||g.m_pickupNotice!="RECOVERED 15 HEALTH")return false;
 g.m_pickups={{{3.5f,4.5f},Pickup::Kind::Ammo,true}};int ammo=g.m_player.pool(WeaponId::Shotgun).total;
 g.m_player.z=1;g.updatePickups();if(g.m_player.pool(WeaponId::Shotgun).total!=ammo)return false;
 g.m_player.z=0;g.updatePickups();g.updatePickups();if(g.m_player.pool(WeaponId::Shotgun).total!=ammo+16||g.m_pickups[0].active)return false;
 // respawn=: back after its time, again and again, on whatever map it lies; one without a time stays gone.
 const Vec2 feet=g.m_player.pos;auto wait=[&](float s){for(int i=0,n=int(std::lround(s*20));i<n;++i)g.restockPickups(.05f,0,true);};
 g.m_pickups={{feet,Pickup::Kind::Ammo,true,-999,2},{feet,Pickup::Kind::Ammo,true}};g.updatePickups();if(g.m_pickups[0].active||g.m_pickups[1].active)return false;
 g.m_player.pos.x+=3;wait(1.9f);if(g.m_pickups[0].active)return false;wait(.2f);if(!g.m_pickups[0].active)return false;
 g.m_player.pos=feet;g.updatePickups();if(g.m_pickups[0].active)return false;g.m_player.pos.x+=3;wait(60);if(!g.m_pickups[0].active||g.m_pickups[1].active)return false;
 while(g.chunkCount()<2)g.m_chunks.emplace_back();
 g.m_chunks[1].pickups={{feet,Pickup::Kind::Ammo,false,-999,2}};wait(2.1f);return g.m_chunks[1].pickups[0].active;
}

// A frame: the multiplayer session first (it may make or drop the Match), then the game, then the Match,
// which reads what the player did this frame and sends it, and writes what the others did.
void Game::update(const InputState& input, float dt) {
    // The worker reads this session's configuration. Keep Game immutable until
    // publication; only the external session pumps its transport/sign-in here.
    if(m_loadJob){m_sounds.clear();if(m_netSession){m_netSession->setTalking(false);m_netSession->tick();}if(loadReady())finishLoad();return;}
    updateNet();
    updateVoice(input);
    m_sounds.clear();
    m_sounds.swap(m_netSounds);
    // Whichever way this update leaves, the interface gets its say about what changed on screen.
    struct MenuEar{Game& g;float dt;~MenuEar(){g.menuSounds(dt);}} ear{*this,dt};
    updateFrame(input,dt);
    if(!m_netForeign.empty())updateForeignChunks(dt);   // a co-op host's other occupied maps (ForeignChunks.cpp)
    // The match reads what the player did; while they type a chat line they did nothing but type.
    if(m_match){if(m_chatOpen){InputState idle{};idle.escape=input.escape;idle.chat=input.chat;idle.scoreboard=input.scoreboard;m_match->update(idle,dt);}else m_match->update(input,dt);}
}
void Game::updateFrame(const InputState& input, float dt) {
    if(!input.vrTracked)m_padPrompts=input.padActive;   // the prompts name the pad's buttons while it is the hands' choice
    if(m_loadJob){if(loadReady())finishLoad();return;}
    // Simulate never hands the builder's copy over to the main campaign.
    if(m_pendingMainCampaign){if(m_editorObserver)m_pendingMainCampaign=false;else startMainCampaign();if(loading())return;}
    if(m_hitStopRemaining>0.f){m_hitStopRemaining=std::max(0.f,m_hitStopRemaining-std::clamp(dt,0.f,.05f));return;}
    // While the chat line is open its keys are letters, never gameplay: F, I, Tab and the rest do nothing.
    bool flashlightPressed=!m_chatOpen&&input.flashlight&&!m_previousFlashlight;m_previousFlashlight=input.flashlight;
    m_scoreboardHeld=input.scoreboard&&m_matchView.active&&!m_titleScreen;
    if(m_scoreboardHeld&&!m_chatOpen)updateScoreboardPick(input);else if(!m_scoreboardHeld)m_scoreboardPick=-1;
    m_boardPrevious=input;
    drainSessionEvents();   // the menus own the session's events (MultiplayerMenu.cpp)
    if(m_titleScreen){updateTitle(input);return;}
    if(m_peaceful){m_enemies.clear();for(auto&chunk:m_chunks)chunk.enemies.clear();}
    followDoors();
    bool consolePressed=input.console&&!m_previousConsole;m_previousConsole=input.console;
    if(consolePressed&&!m_chatOpen){m_consoleOpen=!m_consoleOpen;m_suppressFire=true;return;}
    if(m_consoleOpen){updateConsole(input);return;}
    // The chat line has the keys while it is open; the world runs on (a match never stops) with the player still.
    if(m_chatOpen&&!m_chatFeeding){
     updateChat(input);m_previousEscape=input.escape;m_previousChat=input.chat;
     InputState idle{};idle.escape=input.escape;idle.chat=input.chat;idle.scoreboard=input.scoreboard;idle.console=input.console;idle.inventory=input.inventory;idle.flashlight=input.flashlight;
     m_chatFeeding=true;updateFrame(idle,dt);m_chatFeeding=false;m_suppressFire=true;return;
    }
    bool escapePressed=input.escape&&!m_previousEscape;m_previousEscape=input.escape;
    bool inventoryPressed=!m_chatFeeding&&!m_chatOpen&&input.inventory&&!m_previousInventory;m_previousInventory=input.inventory;
    if(m_inventoryOpen&&escapePressed){m_inventoryOpen=false;m_suppressFire=true;return;}
    if(talking()&&escapePressed){closeDialogue();return;}
    // Photo mode: the world holds its breath, except a match's, which cannot; there she stands where she was left.
    if(m_photo.on&&!m_cameraFeeding){
     if(escapePressed){closePhoto();return;}updatePhoto(input,dt);
     if(m_match&&m_matchView.active){InputState idle{};if(m_photo.hand){idle=input;idle.fire=idle.jump=idle.use=idle.reload=false;idle.vrGrip=idle.vrTrigger={};idle.vrMoveForward=idle.vrMoveRight=0;}idle.console=input.console;idle.inventory=input.inventory;idle.flashlight=input.flashlight;m_cameraFeeding=true;updateFrame(idle,dt);m_cameraFeeding=false;m_suppressFire=true;}
     return;}
    // The map has the camera: everything goes on but her. Jump or use lets it go.
    if(m_shot.on&&!m_cameraFeeding&&!m_paused&&!escapePressed){
     if(m_shot.time>.4f&&((input.jump&&!m_previousJump)||input.menuAccept)){m_shot={};m_previousJump=input.jump;m_suppressFire=true;return;}m_previousJump=input.jump;
     InputState idle{};idle.console=input.console;idle.inventory=input.inventory;idle.flashlight=input.flashlight;m_cameraFeeding=true;updateFrame(idle,dt);m_cameraFeeding=false;m_suppressFire=true;return;}
    if(escapePressed){
     if(m_paused&&m_menuPage==MenuPage::Options)settingsEscape();   // the rows, then the page column, then out
     else if(m_paused&&m_menuFromTitle){
      if(m_menuPage==MenuPage::ConfirmLoad){m_menuPage=MenuPage::Load;m_menuSelection=m_pendingSlot;m_menuMessage.clear();}
      else showTitleScreen();
     }else if(m_paused&&m_menuPage!=MenuPage::Pause){
      if(m_menuPage==MenuPage::Overwrite||m_menuPage==MenuPage::ConfirmLoad){m_menuPage=m_menuPage==MenuPage::Overwrite?MenuPage::Save:MenuPage::Load;m_menuSelection=m_pendingSlot;}
      else {m_menuSelection=m_menuPage==MenuPage::Save?PauseSave:m_menuPage==MenuPage::Say?PauseMatchCode:PauseLoad;m_menuPage=MenuPage::Pause;}
      m_menuMessage.clear();
     }else {m_paused=!m_paused;m_menuPage=MenuPage::Pause;m_menuSelection=0;m_menuArmed=-1;m_menuMessage.clear();}
     m_dragSlider=-1;m_menuPrevious=input;m_suppressFire=true;return;
    }
    // A match does not stop for the pause menu: the menu takes the keys while the world runs on without them.
    if(m_paused&&m_match&&!m_menuFromTitle){updateMenu(input);if(m_paused&&!m_titleScreen){m_paused=false;InputState idle{};idle.escape=input.escape;idle.console=input.console;idle.inventory=input.inventory;idle.flashlight=input.flashlight;updateFrame(idle,dt);m_paused=true;m_suppressFire=true;}return;}
    if(m_paused){updateMenu(input);return;}
    // T in a match opens the chat line (not in VR: there is no typing in a headset).
    {const bool chatPressed=input.chat&&!m_previousChat;m_previousChat=input.chat;
     if(chatPressed&&m_match&&m_matchView.active&&m_settings.textChat&&!m_vrInputActive&&!m_chatFeeding){m_chatOpen=true;m_chatTyped.clear();m_suppressFire=true;return;}}
    if(inventoryPressed){m_inventoryOpen=!m_inventoryOpen;m_suppressFire=true;m_inventoryClick=input.fire;m_inventoryUse=input.use;return;}
    if(m_inventoryOpen){updateInventory(input);return;}
    // A conversation keeps the world running; only the player stands and listens.
    const bool wasTalking=talking();
    if(talking())updateDialogue(input,dt);
    if(flashlightPressed){
     // The switch, not the beam: a jammed torch still switches off and back on.
     if(hasFlashlight()){bool on=!state(stateId("flashlight_on"));setState(stateId("flashlight_on"),on?1:0);m_pickupNotice=!on?"FLASHLIGHT / OFF":flashlightJam()>=FlashlightJamTime?"FLASHLIGHT / NO POWER":"FLASHLIGHT / ON";}
     else m_pickupNotice="NO FLASHLIGHT";
     m_pickupNoticeTime=1.25f;
    }
    m_pickupNoticeTime=std::max(0.f,m_pickupNoticeTime-std::min(dt,.05f));updateInfoLines(dt);
    // Entering a major area for the first time on this save: its title card and sting.
    // Shut in a locker, on the way in or out, and for a second and a half of
    // the player's own control after, the card waits, hidden, to fade in from
    // the start; hauled out or bursting out, the moment is the fight's and the
    // card is dropped.
    const bool lockedIn=hiddenLocker()>=0||lockerViewLocked()||(m_lockerView.motion!=LockerMotion::Enter&&m_lockerView.fixture>=0&&m_lockerView.age<m_lockerView.length+1.5f);
    if(lockerViewLocked()&&(m_lockerView.motion==LockerMotion::Caught||m_lockerView.burst))m_areaTitle.clear();
    if(auto title=lockedIn?nullptr:m_world.areaTitle(m_player.pos,m_player.z)){StateId seen=stateId(std::string("area_title:")+title);
     if(!state(seen)){setState(seen,1);m_areaTitle=title;m_areaTitleTime=0;sound(Sound::AreaTitle,.85f);}}
    if(lockedIn)m_areaTitleTime=0;else if(!m_areaTitle.empty()&&(m_areaTitleTime+=std::min(dt,.05f))>=AreaTitleTime)m_areaTitle.clear();
    if(!input.fire)m_suppressFire=false;
    dt = std::min(dt, 0.05f);
    if(input.mute&&!m_previousMute)m_audioMuted=!m_audioMuted;
    if(input.music&&!m_previousMusic)m_musicEnabled=!m_musicEnabled;
    m_previousMute=input.mute;m_previousMusic=input.music;
    if (input.reload && !m_previousReload){if(input.vrTracked)vrReloadButton();else reloadWeapon();}   // VR reloads by hand (VrGuns.cpp)
    m_previousReload = input.reload;
    // Hidden in a locker, holding a guard or in a takedown the hands are busy:
    // the locker and the hold give the gun back themselves when they end.
    const bool handsBusy=hiddenLocker()>=0||lockerViewLocked()||heldNpc()>=0||takedownActive()||captured();
    if(input.weaponScroll&&!handsBusy&&!holdingClutter()){selectWeapon(wheelWeapon(input.weaponScroll));m_suppressFire=true;}
    // 1/2/3/4 pick a weapon directly (fists, shotgun, handgun, MAC-11), but in a conversation the digits are replies.
    {int key=!wasTalking&&!talking()&&input.choice!=m_previousChoice&&input.choice>=1&&input.choice<=5?input.choice:0;m_previousChoice=input.choice;
     if(int pick=input.weaponSlot?input.weaponSlot:key;pick>=1&&pick<=5&&!handsBusy){selectWeapon(WeaponId(pick-1));m_suppressFire=true;}}
    for(auto&e:m_enemies)if(!e.alive)e.deathTime+=dt;
    m_hitFlash=std::max(0.f,m_hitFlash-dt*5.f);m_critFlash=std::max(0.f,m_critFlash-dt);

    // In co-op the world is everybody's. It used to stop dead with the host, monsters hanging in the air, until the host
    // came back; now the dead only lose their hands and feet.
    const bool ghost=dead()&&m_match&&m_matchView.mode==net::Mode::Coop;
    if ((!dead()||ghost) && !m_won) {
        const InputState& given=input;InputState still;still.vrTracked=given.vrTracked;still.vrYaw=given.vrYaw;still.vrPitch=given.vrPitch;
        still.mouseDx=given.mouseDx;still.mouseDy=given.mouseDy;still.controllerLook=given.controllerLook;still.padActive=given.padActive;
        const InputState& input=ghost?still:given;
        m_elapsed += dt;
        std::erase_if(m_waterSplashes,[&](const WaterSplash& s){return m_elapsed-s.time>2.5f;});
        // A locker's choreography holds the controls until the camera lands
        // on the committed pose, so the path always ends where the player is.
        {perf::Scope profile(perf::LockerDoors);updateLockerDoors(dt);}const bool choreographed=lockerViewLocked();
        if(!choreographed&&!talking()){
        if((input.vrTracked||!input.rotateProp||!holdingClutter())&&!(m_physglove.locked&&!input.vrTracked)){   // (the Physgloves hold the look on their target while the middle button is down)
         const float invDt=1.f/std::max(dt,.001f),sens=m_settings.sensitivity,invert=m_settings.invertMouse?-1.f:1.f;
         // The look stick: INVERT LOOK Y turns it over as it does the mouse; aim assist (Controller.cpp) on the pad only.
         Vec2 stickLook=input.vrTracked?Vec2{}:Vec2{input.controllerLook.x,input.controllerLook.y*invert};
         if(input.padActive&&!input.vrTracked)stickLook=aimAssist(stickLook,dt);
         const float yaw=input.mouseDx*.0022f*sens+stickLook.x*dt;
         const float pitch=-input.mouseDy*.308f*sens*invert+stickLook.y*(140.f*dt);
         m_lookYawRate=input.mouseDx*.0022f*sens*invDt+stickLook.x;
         m_lookPitchRate=-input.mouseDy*.308f*sens*invert*invDt+stickLook.y*140.f;
         m_player.angle=input.vrTracked?input.vrYaw:wrapAngle(m_player.angle+yaw);
         m_player.pitch=input.vrTracked?input.vrPitch:clamp(m_player.pitch+pitch,-210.f,210.f);
        }else m_lookYawRate=m_lookPitchRate=0;
        }else{m_velocity={};m_suppressFire=true;m_lookYawRate=m_lookPitchRate=0;}
        // Talking, the view settles on the speaker's face.
        if(m_talk.creature>=0&&size_t(m_talk.creature)<m_enemies.size()){const auto&e=m_enemies[size_t(m_talk.creature)];const Vec2 at=e.pos-m_player.pos;
         // The speaker sits left of centre, so the menu has the right.
         const float want=std::atan2(at.y,at.x)+.22f,k=std::min(1.f,dt*6.f),pitch=std::atan2(e.z+1.35f-m_player.z-m_player.eye,std::max(.3f,length(at)))*140.f;
         m_player.angle=wrapAngle(m_player.angle+std::remainder(want-m_player.angle,2*kPi)*k);m_player.pitch+=(std::clamp(pitch,-60.f,60.f)-m_player.pitch)*k;}
        else if(talking()){const auto&npc=m_friendlyActors[size_t(m_talk.actor)];auto at=npc.pose.position+chunkOffset(npc.level)-chunkOffset(m_level)-m_player.pos;
         float want=std::atan2(at.y,at.x),pitch=std::atan2(npc.pose.z+npc.track().scale*.9f-m_player.z-m_player.eye,std::max(.3f,length(at)))*140.f;float k=std::min(1.f,dt*6.f);
         m_player.angle=wrapAngle(m_player.angle+std::remainder(want-m_player.angle,2*kPi)*k);m_player.pitch+=(std::clamp(pitch,-60.f,60.f)-m_player.pitch)*k;}

        {perf::Scope profile(perf::Mechanisms);updateMechanisms(dt);
        updateLift(dt);
        syncReactorComplex();}
        auto movement=input;if(heldNpc()>=0||takedownActive()||handlingBody()){movement.sprint=false;movement.jump=false;movement.crouch=false;}
        // Shut in a locker the body stays where it is; only the head turns.
        // Crates already sliding and the reset lever carry on without it.
        {perf::Scope profile(perf::Movement);m_stepNoiseAge+=dt;if(hiddenLocker()<0&&!choreographed&&!talking()&&!captured()&&!m_editorObserver){updateMovement(movement,dt);updatePushCrates(movement,dt);}else updatePushCrates(InputState{},dt);}
        updateAir(dt);
        {perf::Scope profile(perf::Stealth);updateExposure(dt);
        updateStealth(input,dt);}
        if(m_world.hasLift()){perf::Scope profile(perf::Movement);
            m_hazmatPushCooldown=std::max(0.f,m_hazmatPushCooldown-dt);
            if(m_hazmat.initialized&&length(m_velocity)>.5f&&m_hazmatPushCooldown<=0){
                int nearest=-1;float nearestDistance=.4f*.4f;
                for(int joint=0;joint<Ragdoll::Count;++joint){auto p=m_hazmat.p[joint];float distance=lengthSq(Vec2{p.x,p.y}-m_player.pos);
                    if(distance<nearestDistance&&p.z>m_player.z&&p.z<m_player.z+.7f){nearest=joint;nearestDistance=distance;}}
                if(nearest>=0){m_hazmat.impulse(nearest,{m_velocity.x*.12f,m_velocity.y*.12f,.08f});m_hazmatPushCooldown=.10f;}
            }
            m_hazmat.update(m_world,dt);
        }
        {perf::Scope profile(perf::Movement);updateHungSuits(dt);}
        // The Simulate camera flies over the edges; the open map stays the open map.
        if(!m_editorObserver){perf::Scope profile(perf::Streaming);crossChunkBoundary();}
        {perf::Scope profile(perf::Scripts);updateScripts(dt);updateAnimations(dt);updateBreakables(dt);
        updateDarkness(dt);}
        {perf::Scope profile(perf::Hazards);updateHazards(dt);updateStorm(dt);
        for(size_t i=0;i<m_pendingBarrels.size();){if(m_elapsed>=m_pendingBarrels[i].time){auto b=m_pendingBarrels[i];m_pendingBarrels.erase(m_pendingBarrels.begin()+long(i));detonateBarrel(b.level,int(std::floor(b.pos.x)),int(std::floor(b.pos.y)));}else ++i;}}
        {perf::Scope profile(perf::Interaction);jamDoors();updateLean(input,dt);updateInteraction(input,dt);updateDoorPlay(input,dt);leanOnDoors(input,dt);}
        perf::Scope streamingProfile(perf::Streaming);updateStreaming(dt);
        // Resident NPCs can operate ordinary doors without the player entering
        // their chunk. Transfer leaves are mirrored by the streamer instead.
        for(int level=0;level<chunkCount();++level)if(level!=m_level&&chunkResident(level))m_chunks[level].world.updateDoors(dt,false);
        streamingProfile.stop();
        bool carryingAtStart=heldNpc()>=0||(holdingClutter()&&(!input.vrTracked||m_vrCarryHand==1));{perf::Scope profile(perf::Clutter);updateClutter(input,dt);}

        // A pending switch lowers the gun in hand, swaps it at the bottom and raises the new one.
        if(m_switchTarget!=WeaponId::Fists&&m_holster>=1.f){m_equippedWeapon=m_switchTarget;m_switchTarget=WeaponId::Fists;m_switchRaise=true;m_vrChamberEmpty=m_vrPumpBack=false;if(sidearm(m_equippedWeapon))m_lastSidearm=m_equippedWeapon;else if(m_equippedWeapon==WeaponId::Shotgun||m_equippedWeapon==WeaponId::Sniper)m_lastLongGun=m_equippedWeapon;}
        const auto&cycle=equippedWeaponDef().cycle;const auto&melee=kUnarmedMelee;auto&rounds=m_player.pool(m_equippedWeapon);
        float oldReload=m_reloadTimer;m_reloadTimer=std::max(0.f,m_reloadTimer-dt);
        if(oldReload>0&&m_reloadLength>0){float before=1-oldReload/m_reloadLength,after=1-m_reloadTimer/m_reloadLength;
         auto cue=[&](float at,Sound s,float gain){if(at>0&&before<at&&after>=at)sound(s,gain);};
         cue(cycle.magOutAt,cycle.magOutSound,.5f);cue(cycle.magInAt,cycle.magInSound,.55f);if(m_emptyReload)cue(cycle.rackAt,cycle.rackSound,.6f);}
        // The magazine is seated: a pump gun also restarts its shot clock for the pump stroke.
        if(oldReload>0&&m_equippedWeapon==WeaponId::Shotgun){
         // Each shell lands partway through its insert; the finish racks the pump.
         const float before=m_reloadLength-oldReload,after=m_reloadLength-m_reloadTimer;const int shells=reloadShells();
         auto landed=[&](float t){return std::clamp(int(std::floor((t-ShellStart)/ShellInsert+1-ShellLands)),0,shells);};
         for(int k=landed(before);k<landed(after);++k){const int room=std::min(cycle.tubeCapacity,rounds.total)-rounds.loaded;if(room>0){rounds.loaded+=std::min(room,ShellsPerInsert);sound(Sound::Pickup,.35f,1.25f);}}
         const float rack=ShellStart+shells*ShellInsert+ShellFinish*.45f;if(before<rack&&after>=rack)sound(cycle.pumpSound,.8f);
         if(m_reloadTimer==0)m_emptyReload=false;}
        else if(oldReload>0&&m_reloadTimer==0){rounds.loaded=std::min(cycle.tubeCapacity,rounds.total);if(cycle.pumpSoundAt>0)m_shotAge=0;m_emptyReload=false;}
        // Full auto carries what is left of the interval into the next one, so it fires at its rate at any frame rate.
        m_shotCooldown=cycle.fullAuto&&m_shotCooldown>0?std::max(-dt,m_shotCooldown-dt):std::max(0.f,m_shotCooldown-dt);
        m_guarding=heldNpc()<0&&!takedownActive()&&input.guard&&unarmed();if(m_guarding)m_punchAge=10;
        // Right mouse with the shotgun up brings it to the eye (not sprinting,
        // reloading, switching or holding someone); about a fifth of a second.
        {const bool riflePose=m_equippedWeapon==WeaponId::Sniper&&!unarmed()&&(reloading()||m_shotCooldown>0);   // the bolt and the reload are worked at the shoulder
         const bool aim=(input.guard||riflePose)&&!unarmed()&&(m_equippedWeapon==WeaponId::Shotgun||m_equippedWeapon==WeaponId::MachinePistol||m_equippedWeapon==WeaponId::Sniper)&&m_holster<.05f&&(!reloading()||m_equippedWeapon==WeaponId::Sniper)&&!m_bodySprint&&heldNpc()<0&&!takedownActive();
         m_aimBlend=std::clamp(m_aimBlend+(aim?dt:-dt)*6.f,0.f,1.f);
         // The sniper rifle: up at the eye the iron sights show for a beat, then the view settles down the scope on its own.
         if(aim&&input.guard&&m_aimBlend>.5f&&m_equippedWeapon==WeaponId::Sniper&&m_shotCooldown<=0&&!reloading()){m_scopeWait=0;m_scopeBlend=std::min(1.f,m_scopeBlend+dt*6.f);}   // at the shoulder the view goes down the tube at once
         else{m_scopeWait=0;m_scopeBlend=std::max(0.f,m_scopeBlend-dt*(aim?4.f:9.f));}}
        float oldPunch=m_punchAge;m_punchAge+=dt;if(!input.vrTracked&&!takedownActive()&&oldPunch<melee.impactAt&&m_punchAge>=melee.impactAt)punchImpact();if(input.vrTracked)updateVrMelee(input,dt);
        // Put away it stays down even straight after a shot (only an emptied gun
        // waits out the last shot before lowering), or it would rise unequipped.
        float lower=!m_weaponEquipped||((m_swimming||m_climbing)&&!input.vrTracked)||(rounds.total<=0&&m_shotAge>cycle.autoHolsterAfter)||m_switchTarget!=WeaponId::Fists?1.f:0.f;
        // A switch moves a little quicker than the empty-gun lower.
        float slew=(m_switchTarget!=WeaponId::Fists||m_switchRaise?3.4f:2.6f)*dt;m_holster+=std::clamp(lower-m_holster,-slew,slew);
        if(m_switchRaise&&(lower>0||m_holster<cycle.raiseHolster||!m_weaponEquipped))m_switchRaise=false;
        // VR: the magazine, slide, shells and pump by hand, and the recoil springs (VrGuns.cpp).
        if(input.vrTracked)updateVrGun(input,dt);
        if(!input.fire)m_triggerReset=true;
        // Firing with a shell in the tube ends a shell-by-shell reload there.
        if(input.fire&&!m_suppressFire&&shellReload()&&rounds.loaded>0&&reloadElapsed()>=ShellStart){m_reloadTimer=0;m_shotCooldown=0;}
        if (input.fire&&!m_suppressFire&&!carryingAtStart && !m_swimming && !m_climbing && !m_haul.on && !eyesUnder() && m_shotCooldown<=0.f && m_reloadTimer<=0.f && !(input.vrTracked&&!vrGunReady())) {
            // Semi-automatic: one round per press, the trigger released before the next.
            // The sniper rifle fires only shouldered (aimBlend up): it cannot be fired from the hip.
            const bool raised=m_weaponEquipped&&m_holster<cycle.raiseHolster&&m_switchTarget==WeaponId::Fists,press=!cycle.semiAuto||m_triggerReset;
            if(rounds.total>0&&rounds.loaded>0&&m_holster<cycle.raiseHolster&&m_switchTarget==WeaponId::Fists&&press&&(m_equippedWeapon!=WeaponId::Sniper||m_aimBlend>=.9f||input.vrTracked)){shoot();m_shotCooldown=(cycle.fullAuto?std::min(0.f,m_shotCooldown):0.f)+cycle.fireCooldown;m_triggerReset=false;if(input.vrTracked)vrShotFired();}
            // Dry: one click a press (a full-auto gun clicks once, not on and on while held).
            else if((cycle.semiAuto||cycle.fullAuto)&&raised&&m_triggerReset&&rounds.loaded<=0){sound(cycle.emptySound,.55f);m_triggerReset=false;m_shotCooldown=std::max(cycle.fireCooldown,.2f);}
            else if(!input.vrTracked&&unarmed()&&!m_guarding){m_handsLowered=false;m_punchAge=0;m_punchLeft=!m_punchLeft;m_shotCooldown=melee.swingCooldown;sound(Sound::PunchSwing,.55f,m_punchLeft?.95f:1.05f);}
        }
        // Console summons' standing orders (Summon.cpp), before anyone thinks.
        updateSummons(dt);
        // Steps, wakes and falls into water raise their splashes before anyone listens.
        updateWater(dt,false);
        // Guard perception consumes this frame's movement, throws and shots.
        updateFriendlyActors(dt,true);
        // The knocked stagger (RigidClutter.cpp): over whatever their minds just chose.
        poseBodyKnocks(dt);updateBalance(dt);updateStrides(dt);
        {perf::Scope profile(perf::Takedown);updateTakedown(dt);}
        // A co-op guest: the host's guards think and fight; here they are posed from its snapshots (Match).
        if(!m_netCreaturesRemote){
        updateEngineerDrones(dt);
        updateGuardCombat(dt);
        {perf::Scope profile(perf::GuardTasks);for(size_t actor=0;actor<m_friendlyActors.size();++actor)if(m_friendlyActors[actor].track().ai.mode==ActorAiMode::Guard&&actorInFrame(m_friendlyActors[actor].level))finishGuardTask(actor);}
        {perf::Scope profile(perf::Grenades);updateTacticalGrenades(dt);}}
        updateFlames(dt);
        updateShots(dt);updateEnemies(dt);updateDry(dt);updateWater(dt,true);updateWaves(dt);
        // AI may walk back into a held prop after the hand sweep; clear that overlap.
        resolveHeldPropBodies();
        {perf::Scope profile(perf::Voices);updateStances(dt);if(!m_netCreaturesRemote)updateNpcVoices(dt);updateAmbience(dt);}
        {perf::Scope profile(perf::Pickups);updatePickups();updateSidearms();if(!m_match)restockPickups(dt,0,true);}   // in a match the Match runs the clock: it does not stop for the inventory
        updateCasings(dt);

        // Campaign completion is explicit through scripted content. Reaching the
        // numerically last compiled chunk is never an implicit ending.
    }

    updateCrew(std::min(dt,.05f));updatePick(std::min(dt,.05f));updateGoods(std::min(dt,.05f));
    if(dead()&&heldNpc()>=0)releaseNpc(true);
    m_previousFire = input.fire;
    m_weaponKick = std::max(0.0f, m_weaponKick - dt * 3.0f);
    m_damageFlash = std::max(0.0f, m_damageFlash - dt * 3.0f);
    updateWeaponMotion(input,dt);
}
void Game::updateWeaponMotion(const InputState& input,float dt){
 const auto&cycle=equippedWeaponDef().cycle;
 if(!m_vrAimValid&&m_shotAge<cycle.pumpSoundAt&&m_shotAge+dt>=cycle.pumpSoundAt){sound(cycle.pumpSound,.65f);   // (VR pumps by hand: VrGuns.cpp)
  // The pump worked back throws the spent shell out of the port (in VR the hand's own stroke does).
  if(m_equippedWeapon==WeaponId::Shotgun&&!dead())ejectCasing(0,ejectionPort(WeaponId::Shotgun),ejectionVelocity(WeaponId::Shotgun));}
 // The rifle's bolt drawn back (the bolt clip's frame 14 of 28, half a second into the shot and then some) throws the spent case out of the open action.
 if(m_equippedWeapon==WeaponId::Sniper&&!m_vrAimValid&&!dead()&&m_shotAge<1.08f&&m_shotAge+dt>=1.08f&&m_shotAge<2.f)ejectCasing(3,ejectionPort(WeaponId::Sniper),ejectionVelocity(WeaponId::Sniper));
 m_shotAge+=dt;
 // Full auto: let go (or between bursts) the climb comes back by its share and the spread settles.
 if(cycle.fullAuto||m_spread>0||m_recoilDebt>0){const bool firing=input.fire&&m_shotAge<cycle.fireCooldown*1.6f;
  if(!firing){m_spread=std::max(0.f,m_spread-cycle.spreadSettle*dt);
   if(m_recoilDebt>0){const float give=std::min(m_recoilDebt,(m_recoilDebt*9.f+4.f)*dt);if(!input.vrTracked)m_player.pitch=std::clamp(m_player.pitch-give*cycle.recoilReturn,-210.f,210.f);m_recoilDebt-=give;}}
  if(!cycle.fullAuto){m_spread=0;m_recoilDebt=0;}}
 float yawRate=input.mouseDx*.0022f*m_settings.sensitivity/std::max(dt,.001f);
 float pitchRate=input.mouseDy*.308f/140.f*m_settings.sensitivity*(m_settings.invertMouse?-1.f:1.f)/std::max(dt,.001f);
 if(!input.vrTracked){yawRate+=input.controllerLook.x;pitchRate-=input.controllerLook.y*(m_settings.invertMouse?-1.f:1.f);}
 Vec2 target{std::clamp(-yawRate*.042f,-.19f,.19f),std::clamp(pitchRate*.035f,-.15f,.15f)};
 // Damped springs are integrated with bounded substeps, independent of render rate.
 int steps=std::max(1,int(std::ceil(dt/.008f)));float step=dt/steps;
 for(int i=0;i<steps;++i){
  m_swayVelocity+=(target-m_sway)* (76.f*step);m_swayVelocity=m_swayVelocity*std::exp(-10.f*step);m_sway+=m_swayVelocity*step;
  m_verticalSpringVelocity+=(-m_verticalSpring*80.f-m_verticalSpringVelocity*10.f)*step;m_verticalSpring+=m_verticalSpringVelocity*step;
  float drive=m_weaponKick*.7f+m_sway.x*3.f-m_player.verticalVelocity*.025f;
  m_elbowVelocity+=(drive-m_weaponMotion.elbow)*45.f*step;
  m_elbowVelocity*=std::exp(-5.5f*step);m_weaponMotion.elbow+=m_elbowVelocity*step;
 }
 float speed=length(m_velocity),bobCycle=std::sin(m_elapsed*9.f);
 m_weaponMotion.yaw=m_sway.x;
 m_weaponMotion.pitch=m_sway.y+m_weaponKick*.065f;
 m_weaponMotion.bob=bobCycle*std::min(speed,4.f)*.0035f+m_verticalSpring;
 m_weaponMotion.back=m_weaponKick*.095f+std::fabs(m_sway.x)*.16f;
 m_weaponMotion.roll=-m_sway.x*.55f;
 float boltSpan=std::max(.001f,cycle.boltEnd-cycle.boltStart);
 m_weaponMotion.bolt=m_shotAge>cycle.boltStart&&m_shotAge<cycle.boltEnd?std::sin((m_shotAge-cycle.boltStart)/boltSpan*kPi)*.06f:0;
 // Running drops the gun to low ready (the pistol draws it); it eases in and snaps back up.
 const bool running=input.sprint&&speed>4.2f&&!m_player.crouched&&m_player.grounded&&m_grabbed<=0;
 m_weaponMotion.sprint+=((running?1.f:0.f)-m_weaponMotion.sprint)*std::min(1.f,dt*(running?7.f:11.f));
}
void Game::punchImpact(){
 const auto&melee=kUnarmedMelee;Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 // In a match, fists go through the host like gunshots so they can hurt other players (deathmatch / friendly fire).
 if(m_match){Point3 origin{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye};
  Point3 direction{forward.x*std::cos(m_player.pitch/140.f),forward.y*std::cos(m_player.pitch/140.f),std::sin(m_player.pitch/140.f)};
  if(m_match->localShot(origin,direction,int(WeaponId::Fists)))return;}
 Enemy* hitEnemy=nullptr;int hitNpc=-1;float nearest=melee.range;
 for(auto&e:m_enemies){auto delta=e.pos-m_player.pos;float range=length(delta);
  float height=m_player.z+m_player.eye+range*std::tan(m_player.pitch/140.f);
  if(e.alive&&range<nearest&&dot(normalized(delta),forward)>melee.facingDot&&height>=e.bodyBottom()-.1f&&height<=e.bodyTop()&&m_world.rayClear(m_player.pos,m_player.z+m_player.eye,e.pos,height)){hitEnemy=&e;hitNpc=-1;nearest=range;}
 }
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();
  if(npc.level!=m_level||!track.health||npc.pose.clip==4||(track.deadState&&state(track.deadState))||(track.ai.enableState&&!state(track.ai.enableState)))continue;
  auto delta=npc.pose.position-m_player.pos;float range=length(delta);float body=friendlyHullHeight(i,track);
  float height=m_player.z+m_player.eye+range*std::tan(m_player.pitch/140.f);
  if(range<nearest&&dot(normalized(delta),forward)>melee.facingDot&&height>=npc.pose.z-.1f&&height<=npc.pose.z+body&&m_world.rayClear(m_player.pos,m_player.z+m_player.eye,npc.pose.position,height)){hitNpc=int(i);hitEnemy=nullptr;nearest=range;}
 }
 if(hitEnemy)applyPunchHit(*hitEnemy);else if(hitNpc>=0)applyNpcPunchHit(size_t(hitNpc));else{
  Point3 origin{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye},direction{forward.x*std::cos(m_player.pitch/140.f),forward.y*std::cos(m_player.pitch/140.f),std::sin(m_player.pitch/140.f)};auto hit=traceShot(origin,direction,melee.range);
  for(const auto&p:hit.passed)if(p.kind==1){auto shift=chunkOffset(m_level)-chunkOffset(p.level);damagePane(p.level,p.index,melee.paneDamage,p.point+Point3{shift.x,shift.y,0},direction,{PaneBlow::Fist});return;}
  if(hit.breakable>=0){auto shift=chunkOffset(m_level)-chunkOffset(hit.level);damagePane(hit.level,hit.breakable,melee.paneDamage,hit.point+Point3{shift.x,shift.y,0},direction,{PaneBlow::Fist});return;}
  for(const auto&p:hit.passed)if(p.kind==2){auto shift=chunkOffset(m_level)-chunkOffset(p.level);auto at=p.point+Point3{shift.x,shift.y,0};knockClutter(p.level,p.index,at,direction*melee.propImpulse);damageClutter(p.level,p.index,melee.damage,at,direction);return;}
  if(hit.kind==ShotKind::Prop){auto shift=chunkOffset(m_level)-chunkOffset(hit.level);auto at=hit.point+Point3{shift.x,shift.y,0};knockClutter(hit.level,hit.index,at,direction*melee.propImpulse);damageClutter(hit.level,hit.index,melee.damage,at,direction);}
  if(hit.kind==ShotKind::Solid)strikeDoor(hit.level,hit.point,direction,melee.damage,true);
 }
}
void Game::applyPunchHit(Enemy&enemy){
 sound(Sound::PunchHit,.65f);m_verticalSpringVelocity+=.25f;enemy.recognition=1;
 bool killed=applyEnemyDamage(enemy,kUnarmedMelee.damage,true,true);
 {Vec2 push=normalized(enemy.pos-m_player.pos);if(killed)enemy.deathPush={push.x*1.6f,push.y*1.6f,.3f};
  hitBurst(m_level,{enemy.pos.x-push.x*.2f,enemy.pos.y-push.y*.2f,enemy.bodyBottom()+(enemy.bodyTop()-enemy.bodyBottom())*.7f},{push.x,push.y,.15f},ImpactMaterial::Flesh,int(enemy.kind),.45f,killed);}
 enemySound(enemy,killed?2:0,killed?.85f:.45f,killed?1.f:1.15f);
}
void Game::applyNpcPunchHit(size_t actor){
 if(actor>=m_friendlyActors.size()||npcIncapacitated(actor))return;const auto&npc=m_friendlyActors[actor];const auto&track=npc.track();
 sound(Sound::PunchHit,.65f);m_verticalSpringVelocity+=.25f;
 bool rearTakedown=canTakedown(actor);
 float damage=rearTakedown?float(track.health):kUnarmedMelee.damage;
 // Go on then. Punch the shield.
 if(const auto o=chunkOffset(npc.level)-chunkOffset(m_level);!rearTakedown){const Vec2 way=normalized(npc.pose.position+o-m_player.pos);const Point3 at{npc.pose.position.x+o.x-way.x*.35f,npc.pose.position.y+o.y-way.y*.35f,npc.pose.z+track.scale*.6f};
  if(shieldStops(actor,at,{way.x,way.y,0})){strikeShield(actor,at,{way.x,way.y,0},damage*.5f,{ShotKind::Player,m_level,0});return;}}
 damageFriendly(actor,damage,m_player.pos,{ShotKind::Player,m_level,0});
 if(rearTakedown)m_hitStopRemaining=std::max(m_hitStopRemaining,.06f);
}
void Game::updateVrMelee(const InputState&input,float dt){
 if(heldNpc()>=0)return;
 const auto&melee=kUnarmedMelee;
 for(int hand=0;hand<2;++hand){m_vrFistCooldown[hand]=std::max(0.f,m_vrFistCooldown[hand]-dt);auto end=m_vrHandPosition[hand],start=m_vrPreviousFist[hand];bool tracked=m_vrHandValid[hand],continuous=m_vrMeleeTracked[hand];m_vrPreviousFist[hand]=end;m_vrMeleeTracked[hand]=tracked;
  if(!tracked||!continuous||!input.vrGrip[hand]||m_vrFistCooldown[hand]>0||(holdingClutter()&&m_vrCarryHand==hand)||(hand==1&&m_weaponEquipped&&!unarmed())||(hand==0&&m_vrSupportGrip))continue;
  auto sweep=end-start;float distance=std::sqrt(sweep.x*sweep.x+sweep.y*sweep.y+sweep.z*sweep.z);auto velocity=m_vrHandVelocity[hand];float speed=std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z);
  if(distance<.008f||distance>.65f||std::max(speed,distance/std::max(.001f,dt))<melee.vrMinSpeed)continue;
  if(!m_world.lightRayClear({start.x,start.y},start.z,{end.x,end.y},end.z))continue;
  if(m_match){auto direction=sweep*(1/distance);if(m_match->localShot(start,direction,int(WeaponId::Fists))){m_vrFistCooldown[hand]=melee.vrCooldown;m_punchLeft=hand==0;sound(Sound::PunchSwing,.35f);continue;}}
  Enemy* hitEnemy=nullptr;int hitNpc=-1;float nearest=2.f;
  for(auto&e:m_enemies)if(e.alive){float horizontal=sweep.x*sweep.x+sweep.y*sweep.y;float t=horizontal>.000001f?std::clamp(((e.pos.x-start.x)*sweep.x+(e.pos.y-start.y)*sweep.y)/horizontal,0.f,1.f):1.f;auto contact=start+sweep*t;
   if(lengthSq(Vec2{contact.x-e.pos.x,contact.y-e.pos.y})>.38f*.38f||contact.z<e.bodyBottom()-.10f||contact.z>e.bodyTop()+.10f||t>=nearest)continue;
   if((e.pos.x-start.x)*sweep.x+(e.pos.y-start.y)*sweep.y<=0||!m_world.rayClear(m_player.pos,m_player.z+m_player.eye,{contact.x,contact.y},contact.z,true,true,true))continue;
   hitEnemy=&e;hitNpc=-1;nearest=t;
  }
  for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();
   if(npc.level!=m_level||!track.health||npc.pose.clip==4||(track.deadState&&state(track.deadState))||(track.ai.enableState&&!state(track.ai.enableState)))continue;
   float body=friendlyHullHeight(i,track);float horizontal=sweep.x*sweep.x+sweep.y*sweep.y;float t=horizontal>.000001f?std::clamp(((npc.pose.position.x-start.x)*sweep.x+(npc.pose.position.y-start.y)*sweep.y)/horizontal,0.f,1.f):1.f;auto contact=start+sweep*t;
   if(lengthSq(Vec2{contact.x-npc.pose.position.x,contact.y-npc.pose.position.y})>.38f*.38f||contact.z<npc.pose.z-.10f||contact.z>npc.pose.z+body+.10f||t>=nearest)continue;
   if((npc.pose.position.x-start.x)*sweep.x+(npc.pose.position.y-start.y)*sweep.y<=0||!m_world.rayClear(m_player.pos,m_player.z+m_player.eye,{contact.x,contact.y},contact.z,true,true,true))continue;
   hitNpc=int(i);hitEnemy=nullptr;nearest=t;
  }
  if(hitEnemy){applyPunchHit(*hitEnemy);m_vrFistCooldown[hand]=melee.vrCooldown;m_punchLeft=hand==0;sound(Sound::PunchSwing,.35f);}
  else if(hitNpc>=0){applyNpcPunchHit(size_t(hitNpc));m_vrFistCooldown[hand]=melee.vrCooldown;m_punchLeft=hand==0;sound(Sound::PunchSwing,.35f);}
  else{auto direction=sweep*(1/distance);auto hit=traceShot(start,direction,distance+.12f);bool contact=false;for(const auto&p:hit.passed)if(p.kind){auto shift=chunkOffset(m_level)-chunkOffset(p.level);auto at=p.point+Point3{shift.x,shift.y,0};if(p.kind==1)damagePane(p.level,p.index,melee.paneDamage,at,direction,{PaneBlow::Fist});else{knockClutter(p.level,p.index,at,direction*melee.propImpulse);damageClutter(p.level,p.index,melee.damage,at,direction);}contact=true;break;}if(!contact&&hit.kind==ShotKind::Prop){auto shift=chunkOffset(m_level)-chunkOffset(hit.level);auto at=hit.point+Point3{shift.x,shift.y,0};knockClutter(hit.level,hit.index,at,direction*melee.propImpulse);damageClutter(hit.level,hit.index,melee.damage,at,direction);contact=true;}if(!contact&&hit.breakable>=0){auto shift=chunkOffset(m_level)-chunkOffset(hit.level);damagePane(hit.level,hit.breakable,melee.paneDamage,hit.point+Point3{shift.x,shift.y,0},direction,{PaneBlow::Fist});contact=true;}if(contact)m_vrFistCooldown[hand]=melee.vrCooldown;
  }
 }
}
__declspec(noinline) bool Game::testVrMelee(){
 auto g=validationScene(Enemy::Kind::Huntsman);g.m_player.pos={4.5f,4.5f};g.m_enemies[0].pos={5.3f,4.5f};g.m_enemies[0].hp=56;InputState input{};input.vrTracked=true;input.vrGrip[0]=true;
 g.setVrHand(0,{4.6f,4.5f,.7f},{1,0,0},true);g.updateVrMelee(input,.05f);if(g.m_enemies[0].hp!=56)return false;
 g.setVrHand(0,{5.1f,4.5f,.7f},{1,0,0},true,{3,0,0});g.updateVrMelee(input,.05f);if(g.m_enemies[0].hp!=28)return false;
 g.setVrHand(0,{5.2f,4.5f,.7f},{1,0,0},true,{3,0,0});g.updateVrMelee(input,.01f);if(g.m_enemies[0].hp!=28)return false;
 for(int i=0;i<50;++i)g.updateVrMelee(input,.01f);if(g.m_enemies[0].hp!=28)return false;
 g.setVrHand(0,{4.6f,4.5f,.7f},{1,0,0},true);input.vrGrip[0]=false;g.updateVrMelee(input,.05f);g.setVrHand(0,{5.1f,4.5f,.7f},{1,0,0},true,{3,0,0});g.updateVrMelee(input,.05f);if(g.m_enemies[0].hp!=28)return false;
 g.setVrHand(0,{4.6f,4.5f,.7f},{1,0,0},true);g.updateVrMelee(input,.05f);input.vrGrip[0]=true;g.setVrHand(0,{5.1f,4.5f,.7f},{1,0,0},true,{3,0,0});g.updateVrMelee(input,.05f);if(g.m_enemies[0].alive||g.kills()!=1)return false;
 auto wall=validationScene(Enemy::Kind::Huntsman);wall.m_player.pos={4.5f,7.95f};wall.m_enemies[0].pos={4.5f,9.1f};wall.setVrHand(0,{4.5f,8.6f,.7f},{0,1,0},true);wall.updateVrMelee(input,.05f);auto hp=wall.m_enemies[0].hp;wall.setVrHand(0,{4.5f,9.1f,.7f},{0,1,0},true,{0,3,0});wall.updateVrMelee(input,.05f);if(wall.m_enemies[0].hp!=hp)return false;
 auto support=validationScene(Enemy::Kind::Huntsman);support.m_player.pos={4.5f,4.5f};support.m_enemies[0].pos={5.3f,4.5f};support.m_enemies[0].hp=56;
 support.setVrAim({4.5f,4.5f,.7f},{1,0,0},true,true);
 support.setVrHand(0,{4.6f,4.5f,.7f},{1,0,0},true);support.updateVrMelee(input,.05f);
 support.setVrHand(0,{5.1f,4.5f,.7f},{1,0,0},true,{3,0,0});support.updateVrMelee(input,.05f);if(support.m_enemies[0].hp!=56)return false;
 support.setVrAim({4.5f,4.5f,.7f},{1,0,0},true,false);
 support.setVrHand(0,{4.6f,4.5f,.7f},{1,0,0},true);support.updateVrMelee(input,.05f);
 support.setVrHand(0,{5.1f,4.5f,.7f},{1,0,0},true,{3,0,0});support.updateVrMelee(input,.05f);if(support.m_enemies[0].hp!=28)return false;
 std::ofstream("vr-melee-test.txt")<<"PASS: gripped swept fist contact, open-hand rejection, cooldown, stationary rejection, lethal hit and wall occlusion\n";return true;
}
bool Game::shieldBlow(float amount,Vec2 source){
 if(!holdingClutter()||amount<=0)return false;auto&c=m_clutter[size_t(m_heldClutter)];if(c.model<0||c.broken)return false;
 // A mug is not a shield: the prop must cover a body's width and be worth swinging at.
 const auto size=c.size();if(std::max(size[0],size[1])<.3f||size[2]<.25f||c.mass()<1.5f)return false;
 Vec2 toSource=source-m_player.pos;const float apart=length(toSource);if(apart<1e-3f)return false;toSource=toSource*(1/apart);
 // The blow's way: from the attacker's reach (an arm's length and a stride out at most) in to the front of the
 // player's body, a forearm's breadth across his upper body. It lands on the prop only if that way meets the
 // prop as it is held and turned (Vectra's box cast against its own shape), not by the side it is held on.
 constexpr float ShieldBlowReach=1.6f;const float reach=std::min(apart,ShieldBlowReach),travel=std::max(.05f,reach-.2f);
 const Point3 from{m_player.pos.x+toSource.x*reach,m_player.pos.y+toSource.y*reach,m_player.z+m_player.eye-.25f},way{-toSource.x,-toSource.y,0};
 vectra::QueryHit met;if(!vectra::boxCastProp(c,from,{.05f,.12f,.3f},vectra::Quat::axisAngle({0,0,1},std::atan2(way.y,way.x)),way,travel,met))return false;
 const Point3 away{-toSource.x,-toSource.y,0},at=met.point;
 sound(c.impactSound(),.9f,.85f);m_verticalSpringVelocity-=.35f;m_damageFlash=std::max(m_damageFlash,.15f);
 const size_t held=size_t(m_heldClutter);damageClutter(m_level,held,amount,at,away);   // a breakable prop bursts in the hands
 if(holdingClutter()&&(c.traits&&c.traits->health>=0?c.traits->health:propTraits(c.model).health)<=0&&c.damage>=ShieldKnockAway*std::clamp(c.mass()/9.f,.5f,3.f)){   // a heavier shield takes more before it goes
  // A prop that will not break is torn out of the hands once it has taken enough.
  c.damage=0;c.velocity=Vec2{away.x,away.y}*(3.f/std::sqrt(std::max(1.f,c.mass())));c.vz=1.f;c.projectile=false;c.sleeping=false;c.restTime=0;m_heldClutter=-1;
 }
 return true;
}
// How hard it is. A deathmatch is always even; a guest in co-op plays the host's.
int Game::hardness()const{
 if(m_match&&m_matchView.mode==net::Mode::Deathmatch)return 1;
 if(m_match&&!opsHost()){const int host=state(stateId("crew_difficulty"));return host?std::clamp(host-1,0,2):1;}
 return std::clamp(m_settings.difficulty,0,2);
}
float Game::toughness()const{static constexpr float by[]{.6f,1.f,1.5f};return by[size_t(hardness())];}
bool Game::receiveDamage(float amount,Vec2 source,bool blockable,bool shieldable){
 if(m_crewGrace>0)return false;   // just gone down to bleeding: one more bite in the same breath does not count
 if(shotShields(m_level))return false;   // she cannot see it coming: the map has her eyes
 if(shieldable&&shieldBlow(amount,source))return false;
 amount*=toughness();
 const auto&melee=kUnarmedMelee;Vec2 facing{std::cos(m_player.angle),std::sin(m_player.angle)};
 bool blocked=blockable&&m_guarding&&unarmed()&&dot(normalized(source-m_player.pos),facing)>melee.guardFrontDot;
 if(blocked){amount*=melee.guardScale;m_verticalSpringVelocity-=.45f;sound(Sound::PunchHit,.35f,.75f);}
 else sound(Sound::Hurt,.7f,.92f);
 if(!m_god&&!numbs(m_netSlot,amount))m_player.health=std::max(0.f,m_player.health-amount);m_damageFlash=blocked?.25f:1.f;
 return true;
}
// ----- The players the minds know (Game.h PlayerView; docs/Systems/multiplayer.md "One path") -----
const std::vector<Game::PlayerView>& Game::players()const{
 // Written in place: a call made while another walks the list leaves it as it was (same entries, same storage).
 // Only the players in the active chunk's frame (its map and the maps stitched beside it): a player on another map
 // of a custom campaign (which may share this one's origin) is not here. In another map's frame on a co-op host
 // (ForeignChunks.cpp) the local player is here only if their map is beside that one, as a stand-in moved into it.
 const bool local=!m_foreignFrame||inPlayerFrame(m_foreignHome);
 size_t n=local?1:0;for(size_t i=0;i<m_remoteBodies.size()&&i<16;++i)n+=inPlayerFrame(m_remoteBodies[i].level);
 if(m_playerViews.size()!=n){m_playerViews.reserve(17);m_playerViews.resize(n);}
 size_t k=0;
 if(local)m_playerViews[k++]=m_foreignFrame?PlayerView{0,true,m_foreignHome,&m_foreignLocal}:PlayerView{0,true,m_level,&m_player};
 for(size_t i=0;i<m_remoteBodies.size()&&i<16&&k<n;++i){const auto& r=m_remoteBodies[i];if(inPlayerFrame(r.level))m_playerViews[k++]={r.id,false,r.level,&r.body};}
 return m_playerViews;
}
const Game::PlayerView* Game::playerById(int id)const{for(const auto& p:players())if(p.id==id)return &p;return nullptr;}
const Game::PlayerView& Game::nearestPlayer(Vec2 at,float z)const{
 const auto& list=players();const PlayerView* best=&list.front();float nearest=1e30f;
 for(const auto& p:list){if(!p.alive())continue;const float dz=p.body->z-z,d=lengthSq(p.body->pos-at)+dz*dz;if(d<nearest){nearest=d;best=&p;}}
 return *best;
}
namespace{const Game::RemoteBody* remoteOf(const std::vector<Game::RemoteBody>& list,int id){for(const auto& r:list)if(r.id==id)return &r;return nullptr;}}
Vec2 Game::playerVelocity(const PlayerView& p)const{if(p.local)return m_velocity;const auto* r=remoteOf(m_remoteBodies,p.id);return r?r->velocity:Vec2{};}
float Game::playerLit(const PlayerView& p)const{if(p.local)return m_playerExposure;const auto* r=remoteOf(m_remoteBodies,p.id);return r?r->lit:1.f;}
bool Game::playerHidden(const PlayerView& p)const{if(p.local)return hiddenLocker()>=0;const auto* r=remoteOf(m_remoteBodies,p.id);return r&&r->hidden;}
bool Game::playerTorch(const PlayerView& p)const{if(p.local)return flashlightOn();const auto* r=remoteOf(m_remoteBodies,p.id);return r&&r->torch;}
bool Game::hurtPlayer(const PlayerView& p,float amount,Vec2 source,bool blockable,bool shieldable){
 if(p.local)return receiveDamage(amount,source,blockable,shieldable);
 if(shotShields(p.level))return false;
 if(amount>0&&p.alive())m_netHurts.push_back({p.id,amount*toughness()});
 return true;
}
Game Game::weaponInspection(int mode,float age){auto game=validationScene(Enemy::Kind::Huntsman,3);
 if(mode==1||mode==3){game.m_player.pool(WeaponId::Shotgun).total=0;game.m_holster=1;game.m_punchAge=age;game.m_punchLeft=false;game.m_guarding=mode==3;}
 else if(mode==2||mode==4){
  // Mode 4 is the handgun, held and fired like mode 2's shotgun.
  if(mode==4){game.giveQuestItem(HandgunItem);game.m_player.pool(WeaponId::Handgun)={36,12};game.equipWeapon(WeaponId::Handgun);}
  game.m_shotAge=age;game.m_weaponKick=std::max(0.f,1-age*3.f);}
 else if(mode>=5&&mode<=9){
  // The handgun's other inspection poses, none of them a fresh shot.
  game.giveQuestItem(HandgunItem);game.m_player.pool(WeaponId::Handgun)={36,mode==6?0:7};game.equipWeapon(WeaponId::Handgun);
  if(mode==5||mode==6){const auto&cycle=playerWeaponDef(WeaponId::Handgun).cycle;game.m_emptyReload=mode==6;game.m_reloadLength=mode==6?cycle.emptyReloadTime:cycle.reloadTime;game.m_reloadTimer=std::max(.0001f,game.m_reloadLength*(1-std::clamp(age,0.f,1.f)));}
  if(mode==7)game.m_weaponMotion.sprint=age;
  if(mode==8){game.m_holster=age;game.m_switchRaise=true;}
  if(mode==9){game.giveQuestItem(Flashlight);game.setState(stateId("flashlight_on"),1);}
 }
 return game;
}
bool Game::testUnarmed(){
 auto game=validationScene(Enemy::Kind::Huntsman);game.m_player.pitch=-65;game.m_player.pool(WeaponId::Shotgun).total=1;game.m_enemies[0].pos=game.m_player.pos+Vec2{.95f,0};
 const auto&shells=game.player().pool(WeaponId::Shotgun);
 InputState input{};input.fire=true;game.update(input,.01f);if(shells.total!=0)return false;
 input.fire=false;for(int i=0;i<110;++i)game.update(input,1.f/120.f);if(!game.unarmed())return false;
 float hp=game.m_enemies[0].hp;input.fire=true;game.update(input,.01f);input.fire=false;
 for(int i=0;i<30;++i)game.update(input,1.f/120.f);if(game.m_enemies[0].hp!=hp-28||shells.total!=0)return false;
 auto blocked=game;blocked.m_player.pos={4.5f,7.95f};blocked.m_player.angle=kPi*.5f;blocked.m_enemies[0].pos={4.5f,9.1f};hp=blocked.m_enemies[0].hp;blocked.punchImpact();if(blocked.m_enemies[0].hp!=hp)return false;
 game.m_pickups={{{game.player().pos},Pickup::Kind::Ammo,true}};game.updatePickups();for(int i=0;i<60;++i)game.update({},1.f/120.f);
 if(game.holster()>.01f||shells.total!=16)return false;
 auto guard=weaponInspection(3,10);guard.receiveDamage(20,guard.player().pos+Vec2{1,0});if(std::fabs(guard.player().health-94)>.01f)return false;
 guard.receiveDamage(20,guard.player().pos-Vec2{1,0});if(std::fabs(guard.player().health-74)>.01f)return false;
 InputState protect{};protect.guard=true;protect.fire=true;guard.update(protect,.02f);if(guard.punchAge()<1)return false;
 std::ofstream("unarmed-test.txt")<<"Last shell lowers weapon, timed punch deals damage, walls block punches, ammo pickup restores shotgun, guard reduces frontal damage by 70 percent, rear damage stays full and guard prevents punching: PASS\n";return true;
}
bool Game::testWeaponMotion(){
 auto run=[](int rate){auto g=validationScene(Enemy::Kind::Huntsman,3);
  for(int i=0;i<rate*5;++i){InputState input{};input.fire=i==0;input.mouseDx=i<rate/2?300.f/rate:0;g.update(input,1.f/rate);}
  return g.weaponMotion();
 };
 auto a=run(60),b=run(120);
 auto turn=[](int rate){auto g=validationScene(Enemy::Kind::Huntsman,3);float peak=0;for(int i=0;i<rate;++i){InputState input{};input.mouseDx=i<rate/2?1800.f/rate:0;g.update(input,1.f/rate);peak=std::max(peak,std::fabs(g.weaponMotion().yaw));}return peak;};
 float fast60=turn(60),fast120=turn(120);if(fast60<.08f||std::fabs(fast60-fast120)>.012f)return false;
 auto stickTurn=[](int rate){
  auto g=validationScene(Enemy::Kind::Huntsman,3);g.m_enemies.clear();
  const float yaw=g.player().angle,pitch=g.player().pitch;
  InputState input{};input.controllerLook={1.2f,.6f};
  for(int tick=0;tick<rate/2;++tick)g.update(input,1.f/rate);
  return Vec2{wrapAngle(g.player().angle-yaw),g.player().pitch-pitch};
 };
 const Vec2 stick60=stickTurn(60),stick120=stickTurn(120);
 if(length(stick60-stick120)>.001f||std::fabs(stick60.x-.6f)>.001f||std::fabs(stick60.y-42.f)>.001f)return false;
 std::ofstream("weapon-physics-test.txt")<<"Fast-turn yaw lag: "<<fast60<<" / "<<fast120<<" radians at 60/120 Hz; recoil and secondary motion settle.\n";
 return std::fabs(a.elbow)<.002f&&std::fabs(b.elbow)<.002f&&std::fabs(a.yaw)<.001f&&std::fabs(a.pitch)<.001f&&std::fabs(a.elbow-b.elbow)<.002f;
}
bool Game::testAudioEvents(){
 auto game=validationScene(Enemy::Kind::Huntsman,3);
 auto contains=[&](Sound value){return std::any_of(game.m_sounds.begin(),game.m_sounds.end(),[&](auto&e){return e.sound==value;});};
 bool steps=false,jump=false,land=false,pump=false;
 for(int i=0;i<150;++i){InputState input{};input.forward=i<65;input.jump=i==70;input.fire=i==125;game.update(input,1.f/60.f);
  for(auto&e:game.m_sounds)steps|=footstepSound(e.sound);
  jump|=contains(Sound::Jump);land|=contains(Sound::Land);pump|=contains(Sound::Pump);
 }
 if(!steps||!jump||!land||!pump)return false;
 for(auto kind:{Enemy::Kind::Huntsman,Enemy::Kind::Wasp,Enemy::Kind::Brute,Enemy::Kind::Mutant,Enemy::Kind::Snatcher,Enemy::Kind::Chimera,Enemy::Kind::Transformed}){
  game=validationScene(kind);game.m_player.pitch=-35;game.m_sounds.clear();game.shoot();
  int voiceKind=creatureTraits(kind).voice;
  if(!contains(Sound::Shot)||!contains(Sound(int(Sound::SpiderCall)+voiceKind*3)))return false;
  for(int attempts=0;game.m_enemies[0].alive&&attempts<32;++attempts){
   if(auto&shells=game.m_player.pool(WeaponId::Shotgun);shells.loaded==0)shells.loaded=std::min(6,shells.total);
   game.shoot();
  }
  if(game.m_enemies[0].alive)return false;
  // The mutated men, the Snatcher and the transformed die as men: one of the Vox groans, never the Brute's roar.
  const bool man=kind==Enemy::Kind::Mutant||kind==Enemy::Kind::Snatcher||kind==Enemy::Kind::Transformed;
  const bool groan=std::any_of(game.m_sounds.begin(),game.m_sounds.end(),[](auto&e){return e.sound>=Sound::VoxTransformedDeath1&&e.sound<=Sound::VoxTransformedDeath4;});
  if(man?(!groan||contains(Sound::BruteDeath)):!contains(Sound(int(Sound::SpiderDeath)+voiceKind*3)))return false;
 }
 game=validationScene(Enemy::Kind::Huntsman,3);game.m_player.pos={1.21f,4.5f};game.m_player.angle=kPi;
 for(int i=0;i<90;++i){InputState input{};input.forward=true;game.update(input,1.f/60.f);for(auto&e:game.m_sounds)if(footstepSound(e.sound))return false;}
 return true;
}

}
namespace retro {
// Following doors (Door::follow): each is driven open while its state holds its value and shut when it does not,
// in the map in play and every resident one. One opens only once every other follower on the same state is shut,
// so an airlock's two hatches on one cycle state are never open together: cycling shuts one, then opens the other.
void Game::followDoors(){
 auto drive=[&](World& w){auto& doors=w.m_doors;
  for(size_t i=0;i<doors.size();++i){const Door& d=doors[i];if(!d.follow||!d.requireState)continue;
   if(d.measured){Door& own=doors[i];own.called=signalStrength(state(d.requireState));own.opening=own.called>.02f;continue;}   // as far as it is told, no airlock about it
   const bool want=state(d.requireState)==d.requireValue;
   if(!want){if(d.opening)w.driveDoor(int(i),false);continue;}
   if(d.opening)continue;
   bool clear=true;for(size_t j=0;j<doors.size()&&clear;++j){const Door& o=doors[j];if(j!=i&&o.follow&&o.requireState==d.requireState&&o.open>.02f)clear=false;}
   if(clear)w.driveDoor(int(i),true);}};
 drive(m_world);
 for(int level=0;level<chunkCount();++level)if(level!=m_level&&chunkResident(level))drive(m_chunks[size_t(level)].world);
}
}
