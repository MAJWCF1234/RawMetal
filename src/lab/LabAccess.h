#pragma once
// The feature lab's one door into the engine's privates. Game and
// SoftwareRenderer name LabAccess a friend; nothing else is opened up. Tubes
// stage scenes and read state through these, so a change of a private member
// is mended here once, not in every tube.
//
// Header only: the game's console uses snapshot() (`labsnap NAME`), so the game
// exe needs no lab source file.
#include "game/Game.h"
#include "renderer/SoftwareRenderer.h"
#include "renderer/GpuRenderer.h"
#include "renderer/Projection.h"
#include "audio/AudioEngine.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include "net/Match.h"
// Features still being polished in the main tree: reached only when present.
#if __has_include("renderer/Particles.h")
#include "renderer/Particles.h"
#define RAWMETAL_LAB_HAS_PARTICLES 1
#endif
#if __has_include("renderer/LightProbes.h")
#include "renderer/LightProbes.h"
#define RAWMETAL_LAB_HAS_PROBES 1
#endif
#if __has_include("renderer/ClaireOutside.h")
#include "renderer/ClaireOutside.h"
#define RAWMETAL_LAB_HAS_CLAIRE_OUTSIDE 1
#endif
namespace retro {
struct LabAccess {
 static std::array<int,4> kitSharedActions(SoftwareRenderer& r){return {r.armsMesh().sharedActionResource(),r.shotgunRig().sharedActionResource(),r.macRig().sharedActionResource(),r.rifleRigMesh().sharedActionResource()};}
 static std::array<int,6> kitViewState(SoftwareRenderer& r){return {r.m_kitView?1:0,r.armsMesh().source().resource,r.shotgunRig().source().resource,r.macRig().source().resource,r.rifleRigMesh().source().resource,(r.m_fpShotgunPosed||r.m_fpMacPosed)?1:0};}
 static void equipKitTest(Game& g,WeaponId id){if(id==WeaponId::Sniper)g.grantSniper(20);else if(id==WeaponId::Shotgun){g.m_shotgunOwned=true;g.m_player.pool(id).loaded=5;}equip(g,id);}
 static SoftwareRenderer::Texture skyTexture(int resource){return SoftwareRenderer::loadTexture(resource);}
 static void setSkybox(Game& g,std::string id){g.m_world.setSkybox(std::move(id));}
 // ---- Game ----
 static Player& player(Game& g){return g.m_player;}
 static int& medkits(Game& g){return g.m_medkits;}
 static float& crewClock(Game& g,int id){return g.m_crewClock[size_t(id)];}
 static void unlockAll(Game& g,bool on){g.m_unlockAll=on;}
 static void customMaps(Game& g,std::wstring folder,std::shared_ptr<const CustomCampaign> c){g.m_customMapDirectory=std::move(folder);g.m_customCampaigns.push_back(std::move(c));}
 static int seat(const Game& g){return g.m_netSlot;}
 static std::vector<net::RemotePlayer>& crewDrawn(Game& g){return g.m_crewDrawn;}
 static float swingCost(Game& g){return g.swingCost();}
 static bool openPhoto(Game& g){return g.openPhoto();}
 static int inReach(const Game& g){return g.nearbyClutter();}
 static void hurtSeat(Game& host,int seat,float amount){host.m_match->damage(seat,-1,amount,0);}
 static void placeSeat(Game& host,int seat,int level,Point3 world){host.m_match->placePlayer(seat,level,world);}
 static bool propsClear(const Game& g,Vec2 p,float feet,float height){return g.hullFits(p,feet,height,.20f,false,true);}
 static void setAir(Game& g,float air){g.m_air=air;}
 static bool hurtPlayer(Game& g,float amount){return g.receiveDamage(amount,g.m_player.pos,false,false);}
 static void dentProp(Game& g,size_t i,Point3 at,Point3 way,float joules){g.dentProp(g.m_level,i,at,way,joules);}
 static void dentDoor(Game& g,Point3 at,Point3 way,float joules){g.dentDoor(g.m_level,at,way,joules);}
 // A round that has already found him, whoever fired it.
 static void shootNpc(Game& g,size_t actor,Point3 at,Point3 way,float amount){ShotHit h{};h.kind=ShotKind::Npc;h.level=g.m_friendlyActors[actor].level;h.index=int(actor);h.point=at;h.distance=h.damageDistance=1;g.resolveShot(h,at-way,way,weaponDef(WeaponId::Shotgun).hitscan,false,amount,{ShotKind::Player,g.m_level,0});}
 static void strikeTank(Game& g,size_t actor,Point3 at,Point3 way,float amount){g.strikeFuelTank(actor,at,way,amount,{ShotKind::Player,g.m_level,0});}
 static void blast(Game& g,Point3 at){g.blastProps(at,false);}
 static ShotHit shootAt(Game& g,Point3 from,Point3 to){const HitscanDef gun{};const Point3 v=to-from;const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);const Point3 d=v*(1/l);const auto hit=g.traceShot(from,d,40,-1,false,&gun);g.resolveShot(hit,from,d,gun,true);return hit;}
 static bool lensFits(const Game& g,Point3 p){return g.lensFits(p);}
 static bool screened(const Game& g,Vec2 a,float az,Vec2 b,float bz){return g.propScreens(a,az,b,bz);}
 static void setState(Game& g,StateId id,int value){g.setState(id,value);}
 static int strikeDoor(Game& g,Point3 at,Point3 way,float damage,bool blunt=false){return g.strikeDoor(g.m_level,at,way,damage,blunt);}
 static bool doorLocked(const Game& g,int i){return g.doorLocked(g.m_world.doors()[size_t(i)]);}
 static void useDoor(Game& g,int i){g.useDoor(i);}
 static bool shoulder(Game& g,int i){return g.shoulderDoor(g.m_level,i,-1);}
 static void useGood(Game& g,StateId id){g.useGood(id);}
 static const char* goodRefused(const Game& g,StateId id){const auto* t=g.itemText(id);return t?g.goodRefused(*t):"NO SUCH THING";}
 static bool consume(Game& g,int who,StateId id){return g.consume(who,id,true);}
 static int suppressorLeft(const Game& g,int who){return g.suppressorLeft(who);}
 static Settings& settings(Game& g){return g.m_settings;}
 static float toughness(const Game& g){return g.toughness();}
 static int hardness(const Game& g){return g.hardness();}
 static void startChapter(Game& g,int chapter,bool intro){g.startChapter(chapter,intro);}
 static int& titleSelection(Game& g){return g.m_titleSelection;}
 static auto& nerves(Game& g){return g.m_nerves;}
 static float beatWait(const Game& g,size_t ai){return g.beatWait(g.m_aiMinds.at(ai));}
 static void nervesStep(Game& g,float dt){g.updateNerves(dt);}
 static GuardState guardIs(const Game& g,size_t actor){return g.guardState(actor);}
 static bool guardSees(const Game& g,size_t actor,Vec2 from,float yaw){ActorPose p=g.m_friendlyActors[actor].pose;p.position=from;p.yaw=yaw;return g.guardCanSee(actor,p,g.resolveGuardTarget(actor,{ShotKind::Player,0,0}));}
 static void guardMode(Game& g,size_t actor,GuardState s){g.setState(g.friendlyKey(actor,"guard_mode"),int(s));}
 static void guardKick(Game& g,size_t actor,Vec2 from,Vec2 goal,float dt=1/60.f){ActorPose p=g.m_friendlyActors[actor].pose;p.position=from;g.guardKicksDoor(g.m_world,g.m_level,actor,p,goal,dt);}
 static const char* hint(const Game& g){return g.interactionHint();}
 static void guestAt(Game& g,int id,Vec2 at,float z){Game::RemoteBody b;b.id=id;b.level=g.m_level;b.body.pos=at;b.body.z=z;b.body.health=100;g.m_remoteBodies={b};}
 static float guestHurt(Game& g){float all=0;for(const auto& h:g.m_netHurts)all+=h.amount;return all;}
 static void setCamera(Game& g,Vec2 pos,float z,float yaw,float pitch){g.m_inspectionCamera=true;g.m_player.pos=pos;g.m_player.angle=yaw;g.m_player.pitch=pitch;
  g.m_player.z=z>-998?z:(g.m_world.hasTerrain()?g.groundHeight(pos,float(World::TerrainMaxZ+1)):g.m_world.floorHeight(pos.x,pos.y));}
 static size_t sparkBursts(const Game& g){return g.m_sparkBursts.size();}
 static void showCaption(Game& g,std::string text,float seconds){g.showMessage(std::move(text),seconds,{});}
 static void playerCamera(Game& g){g.m_inspectionCamera=false;}
 static bool hullFits(const Game& g,Vec2 p,float feet,float height){return g.hullFits(p,feet,height);}
 static float groundHeight(const Game& g,Vec2 p){return g.groundHeight(p);}
 static float groundHeight(const Game& g,Vec2 p,float feet){return g.groundHeight(p,feet);}
 static std::vector<Game::Puddle>& puddles(Game& g){return g.m_puddles;}
 static std::vector<Game::LiquidDrop>& liquidDrops(Game& g){return g.m_liquidDrops;}
 static void crossChunk(Game& g){g.crossChunkBoundary();g.updateStreaming(0);}
 static World& world(Game& g){return g.m_world;}
 // Hands somebody a thing from the cupboard and has them drink it on the spot.
 static void takeGood(Game& g,StateId id){g.giveQuestItem(id);g.useGood(id);}
 static std::vector<Enemy>& enemies(Game& g){return g.m_enemies;}
 static void chaseSeen(Game& g,Enemy& e){g.chaseSeen(g.level(),e);}   // what a guest makes of a creature the host has only told it the place of
 static void stepProps(Game& g,float dt,const InputState& input={}){g.updateClutter(input,dt);}
 static auto& friendlies(Game& g){return g.m_friendlyActors;}
 static std::vector<BulletImpact>& impacts(Game& g){return g.m_bulletImpacts;}
 static std::vector<BreakEvent>& breakEvents(Game& g){return g.m_breakEvents;}
 static std::vector<HitBurst>& bursts(Game& g){return g.m_hitBursts;}
 static void hitBurst(Game& g,Point3 p,Point3 dir,ImpactMaterial m,int species,float power,bool kill){g.hitBurst(g.m_level,p,dir,m,species,power,kill);}
 static float& elapsed(Game& g){return g.m_elapsed;}
 static void streaming(Game& g){g.updateStreaming(0);}
 static void spawnCreature(Game& g,const CreatureSpawn& spawn,float awareness=0){g.spawnCreature(spawn,awareness,false);}
 static void loadLevel(Game& g,int level){g.loadLevel(level,false);g.updateStreaming(0);}
 // A man killed where he stands (the damage a hit from `from` does), as play kills him.
 static void killNpc(Game& g,size_t actor,Vec2 from){g.damageFriendly(actor,1e4f,from);}
 static int actorField(const Game& g,size_t actor,std::string_view field){return g.state(g.friendlyKey(actor,field));}
 // His head taken, as a biting creature's kill takes it.
 static void behead(Game& g,size_t actor){g.setState(g.friendlyKey(actor,"headless"),1);g.setState(g.friendlyKey(actor,"headless_at"),int(g.m_elapsed*1000.f));}
 static bool decodeSave(Game& g,const std::string& data){return g.decodeSave(data);}
 static std::string encodeSave(const Game& g){return g.encodeSave();}
 static std::string legacySaveText(Game& g,int version){return g.legacySaveText(version);}
 static std::shared_ptr<const CustomCampaign> campaignOf(const Game& g){return g.m_customCampaign;}
 static const World& chunkWorld(const Game& g,int level){return g.chunkWorld(level);}
 static void ensureChunk(Game& g,int level){if(level!=g.level())g.ensureChunk(level);}   // behind a shut door there is only a shell
 static const World& worldAt(const Game& g,Vec2& at){return g.worldAt(at);}
 static bool resident(const Game& g,int level){return g.chunkResident(level);}
 static bool hullFits(const Game& g,Vec2 at,float feet,bool creatures,bool props){return g.hullFits(at,feet,1.72f,.22f,creatures,props);}
 static int scriptState(const Game &game, StateId id) { return game.state(id); }
 // One whole playthrough (ChapterPlay.cpp): what is left to do, and what the player's hands are on.
 static const std::vector<ScriptEvent>& events(const Game& g){return g.m_scriptEvents;}
 static bool eventFired(const Game& g,StateId id){return std::find(g.m_firedEvents.begin(),g.m_firedEvents.end(),id)!=g.m_firedEvents.end();}
 // Would it go off if somebody stood in its box?
 static bool eventWants(const Game& g,ScriptEvent event){event.scope=ScriptEvent::Scope::Map;auto who=g.players().front();who.level=event.level;return g.scriptEventReadyFor(event,who);}
 static int terminalAhead(const Game& g){return g.nearbyTerminal();}
 static int talkerAhead(const Game& g){return g.nearbyTalker();}
 static std::vector<int> repliesShown(const Game& g){return g.dialogueReplies();}
 static const DialogueNode* talkNode(const Game& g){return g.dialogueNode();}
 static const Clutter* inHand(const Game& g){return g.m_heldClutter<0?nullptr:&g.m_clutter[size_t(g.m_heldClutter)];}
 static const std::vector<Clutter>& propsIn(const Game& g,int level){return level==g.m_level?g.m_clutter:g.m_chunks[size_t(level)].clutter;}
 static const std::vector<Enemy>& bodiesIn(const Game& g,int level){return level==g.m_level?g.m_enemies:g.m_chunks[size_t(level)].enemies;}
 static bool hullFits(const Game& g,Vec2 at,float feet,float height,bool creatures,bool props){return g.hullFits(at,feet,height,.2f,creatures,props);}
 static std::string shove(Game& g,Vec2 by){auto& p=g.m_player;const Vec2 was=p.pos;std::ostringstream o;o<<"shove "<<by.x<<' '<<by.y<<": ease "<<g.easeRound(p,1,by,p.z)<<" to "<<p.pos.x<<' '<<p.pos.y;p.pos=was;g.tryMove(by);o<<", log "<<g.m_logTime<<" locker "<<g.hiddenLocker()<<" view "<<g.lockerViewLocked()<<" npc "<<g.heldNpc()<<" bag "<<g.m_inventoryOpen<<" dead "<<g.dead()<<" drag "<<g.draggingBody()<<" body "<<g.handlingBody()<<" down "<<g.crewWatching();o<<", move to "<<p.pos.x<<' '<<p.pos.y<<", feet "<<p.z<<" ground "<<g.groundHeight(p.pos)<<" here "<<g.hullFits(p.pos,p.z,p.hullHeight());p.pos=was;return o.str();}
 static bool npcWouldTalk(const Game& g,size_t i){const auto& n=g.m_friendlyActors[i];const auto& t=n.track();return t.talk&&g.autonomousActor(t)&&!g.npcIncapacitated(i)&&n.pose.clip!=4&&!(t.deadState&&g.state(t.deadState))&&!factionsHostile(g.npcFaction(t),AiFaction::Player)&&!(t.ai.mode==ActorAiMode::Guard&&g.guardState(i)==GuardState::Alert);}
 static bool talkerReady(const Game& g,int i){return g.nearbyTalker()==i;}
 static int openLog(const Game& g){return g.m_activeLog;}
 static int doorAhead(const Game& g){return g.nearbyInteractionDoor();}
 static bool npcDown(const Game& g,size_t i){const auto& t=g.m_friendlyActors[i].track();return g.npcIncapacitated(i)||(t.deadState&&g.state(t.deadState));}
 static bool npcHostile(const Game& g,size_t i){const auto& t=g.m_friendlyActors[i].track();return t.ai.mode==ActorAiMode::Guard&&factionsHostile(g.npcFaction(t),AiFaction::Player)&&!g.npcHeld(i)&&(!t.ai.enableState||g.state(t.ai.enableState));}
 static int npcMapNumber(const Game& g,size_t i){return g.m_friendlyActors[i].level;}
 static bool scriptDoorLocked(const Game &game, const Door& door) { return game.doorLocked(door); }
 static float scriptLampPower(const Game &game, const WorldLight& lamp) { return game.lampPower(lamp); }
 static int useAuthoredTerminal(Game& game, int index) { return game.operateTerminal(index, 0); }
 static void engineeringTorch(Game& game) {
   game.giveQuestItem(Game::Flashlight);game.setState(stateId("flashlight_on"),1);
 }
 // Why the player cannot go on to `next`: 0 he can; 1 the ground is more than a step up; 2 blocked by the world; 3 by a prop.
 static int moveBlock(const Game& g,Vec2 next){const auto& p=g.m_player;float feet=p.z;const float ground=g.groundHeight(next);if(ground>feet+.215f)return 1;if(ground>feet)feet=ground;
  if(!g.hullFits(next,feet,p.hullHeight(),.2f,false,false))return 2;if(!g.hullFits(next,feet,p.hullHeight()))return 3;return 0;}
 // What a player who will not walk is busy with instead.
 static std::string busyWith(const Game& g){const auto& p=g.m_player;std::ostringstream o;o<<"v "<<g.m_velocity.x<<' '<<g.m_velocity.y<<" ground "<<p.grounded<<" crouch "<<p.crouched<<" prone "<<p.prone<<" climb "<<g.m_climbing<<" swim "<<g.m_swimming<<" haul "<<g.m_haul.on<<" hand "<<g.m_doorHand<<" talk "<<g.talking()<<" grabbed "<<g.m_grabbed<<" stuck "<<g.m_stuckTime;return o.str();}
 static bool damageEnemy(Game& g,Enemy& e,float amount){return g.applyEnemyDamage(e,amount,false,false);}
 static void equip(Game& g,WeaponId id){if(id==WeaponId::Handgun)g.grantHandgun(15);if(id==WeaponId::MachinePistol)g.grantMachinePistol(64);g.equipWeapon(id);}
 // The full-auto state and the spent cases (Casings.cpp).
 static float& spread(Game& g){return g.m_spread;}
 static float& shotCooldown(Game& g){return g.m_shotCooldown;}
 static float& aimBlend(Game& g){return g.m_aimBlend;}
 static void stepCasings(Game& g,float dt){g.updateCasings(dt);}
 static std::vector<Pickup>& pickups(Game& g){return g.m_pickups;}
 static void inventory(Game& g,bool open){g.m_inventoryOpen=open;}
 // The gun rig: one round from the equipped weapon, the bolt or pump taken as already worked, a weapon owned and loaded.
 static void fire(Game& g){g.m_shotCooldown=0;g.shoot();}
 static void own(Game& g,WeaponId id,int loaded){if(id==WeaponId::Shotgun)g.m_shotgunOwned=true;g.m_player.pool(id).loaded=loaded;}
 static void updatePickups(Game& g){g.updatePickups();}
 // A console line, as typed (Summon.cpp and the rest), and what it printed.
 static void console(Game& g,const std::string& line){g.executeConsole(line);}
 static const std::vector<std::string>& consoleLog(const Game& g){return g.m_consoleLog;}
 static const auto& summons(const Game& g){return g.m_summons;}
 // The travelling skin stealer: make the noise it hunts by, and where its body is (-1: only in the walls).
 static void playerNoise(Game& g){g.m_playerNoise={g.m_player.pos,g.m_player.z,g.m_elapsed};}
 // What the skin stealer on this map has in mind: 6 is backing off (SkinbotState::Mode::Retreat), -1 nobody there.
 static int skinbotMode(const Game& g){const auto it=g.m_skinbots.find(g.m_level);return it==g.m_skinbots.end()?-1:int(it->second.mode);}
 // A skin stealer stood where the picture needs it (the map's own if it has one), and kept there: its beat never comes round.
 static void skinbotPut(Game& g,Vec2 at,float z,float yaw){auto& b=g.m_skinbots[g.m_level];b.summoned=true;for(const auto& f:g.m_world.fixtures())if(f.model==skinbot::Model&&f.visible)b.summoned=false;
  b.home=at;b.walker.place(at.x,at.y,yaw,[&](float x,float y,float from){return g.m_world.supportBelow(x,y,from);},z+.3f);}
 static skinbot::Walker* skinbotHold(Game& g,bool still){const auto it=g.m_skinbots.find(g.m_level);if(it==g.m_skinbots.end())return nullptr;auto& b=it->second;if(still){b.huntSwitch=b.wakeSwitch=0;b.wait=1e6f;b.mode=Game::SkinbotState::Mode::Patrol;b.stalled=0;b.pointed=false;}return &b.walker;}
 static int skinbotBodies(const Game& g){return int(g.m_skinbots.size());}
 // Hold a loose part beside the given spot and let it go: true when it went on to a body (CreaturePart).
 static bool offerPart(Game& g,const std::string& name,Vec2 at,float z){
  auto traits=std::make_shared<EntityTraits>();traits->part=name;Clutter c;c.kind=7;c.model=631;c.dims={.2f,.3f,.2f};c.pos=at;c.z=z;c.traits=traits;
  g.m_clutter.push_back(c);g.m_heldClutter=int(g.m_clutter.size())-1;g.interactClutter();return g.m_clutter.back().broken;}
 // The backpack, filled and opened, and driven with the keys the player has.
 static void stockBackpack(Game& g){
  g.giveQuestItem(Game::HandgunItem,1);g.giveQuestItem(Game::MachinePistolItem,1);g.giveQuestItem(Game::SniperItem,1);g.giveQuestItem(Game::Flashlight,1);
  for(const char* name:{"keycard","fuse","document","strange_sample"})g.giveQuestItem(stateId(name),1);
  g.m_medkits=3;g.m_player.health=61;g.m_player.pool(WeaponId::Shotgun).total=24;g.m_player.pool(WeaponId::Handgun).total=36;
  g.m_player.pool(WeaponId::MachinePistol).total=60;g.m_player.pool(WeaponId::Sniper).total=10;}
 static void openBackpack(Game& g){g.m_inventoryOpen=true;g.m_inv={};}
 static int backpackCursor(const Game& g){return g.m_inv.selected;}
 static int backpackDrag(const Game& g){return g.m_inv.drag;}
 // Loose parts lying about that belong to a body (CLUTTER part=), not carried off.
 static std::vector<Enemy>& enemiesIn(Game& g,int level){return level==g.m_level?g.m_enemies:g.m_chunks[size_t(level)].enemies;}
 static void fitParts(Game& g){auto fit=[](std::vector<Clutter>& all){for(auto& c:all)if(c.traits&&!c.traits->part.empty()){c.broken=true;c.sleeping=true;}};fit(g.m_clutter);for(int i=0;i<g.chunkCount();++i)if(i!=g.m_level)fit(g.m_chunks[size_t(i)].clutter);}
 static int looseParts(const Game& g){int n=0;for(const auto& c:g.m_clutter)if(c.traits&&!c.traits->part.empty()&&!c.broken)++n;return n;}
 static int backpackPointer(const Game& g){return g.m_inv.lastX*1000+g.m_inv.lastY;}
 static void emptyPockets(Game& g){g.m_questItems.clear();}
 static void setGod(Game& g,bool on){g.m_god=on;if(on)g.m_player.health=std::max(g.m_player.health,100.f);}
 // A shotgun round from the player's eye at a point, as the player's own shot lands (trace, then resolve).
 static ShotKind fireAt(Game& g,Point3 at,ShotHit* traced=nullptr){const Player& p=g.m_player;const Point3 o{p.pos.x,p.pos.y,p.z+p.stanceEye()};Point3 d{at.x-o.x,at.y-o.y,at.z-o.z};
  const float n=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(n<1e-4f)return ShotKind::None;d=d*(1/n);const auto& gun=weaponDef(WeaponId::Shotgun).hitscan;
  const auto hit=g.traceShot(o,d,40,-1,false,&gun);if(traced)*traced=hit;g.resolveShot(hit,o,d,gun,true);return hit.kind;}
 // A sound raised as if the game had raised it this frame (heard by the audio engine's next update).
 static void raise(Game& g,const SoundEvent& e){g.m_sounds.push_back(e);}
 static void queueSound(Game& g,const SoundEvent& e){g.m_netSounds.push_back(e);}
 static void seedSkinbot(Game& g,std::uint32_t seed){if(auto it=g.m_skinbots.find(g.m_level);it!=g.m_skinbots.end())it->second.walker.curse.seed=seed;}
 static void omitSound(Game& g,Sound sound){std::erase_if(g.m_sounds,[&](const auto& event){return event.sound==sound;});}
 static void mute(Game& g,bool music){g.m_musicEnabled=!music;}
 // ---- AudioEngine, mixed headless (AudioEngine(false)) ----
 static void mix(AudioEngine& a,std::vector<int16_t>& out,size_t frames){const size_t at=out.size();out.resize(at+frames*2);a.mix(out.data()+at,frames);}
 static void silenceScore(AudioEngine& a){a.m_musicGain=0;}
 // What plays: each voice's sound, speech clip (-1 none) and speaker (actor+1, 0 none).
 struct Playing {Sound sound;int speech;size_t speaker;};
 static std::vector<Playing> playing(const AudioEngine& a){std::vector<Playing> out;for(const auto& v:a.m_voices)if(!v.loop)out.push_back({v.sound,v.speech,v.speaker});return out;}
 // Every voice the mixer holds, loops included: what it is, whether it just started (cursor 0),
 // and the level it reaches the ears at (its gain, spatial pan and the bus: score or effects).
 struct Held {Sound sound;int speech;bool loop,fresh,music,spatial;float level,occlusion,filter;Vec2 at;float z;};
 static std::vector<Held> held(const AudioEngine& a){std::vector<Held> out;
  for(const auto& v:a.m_voices){const bool music=v.emitter==-1||v.emitter==-3||v.emitter==AudioEngine::AlertEmitter||(v.emitter<AudioEngine::AreaEmitter&&v.emitter>AudioEngine::AreaEmitter-AudioEngine::AreaScores);
   out.push_back({v.sound,v.speech,v.loop,v.cursor==0,music,v.spatial,v.gain*(v.left+v.right)*.5f*(music?a.m_musicGain:a.m_effectsGain),v.occlusion,v.filterTarget,v.position,v.z});}
  return out;}
 // After an update, before a mix: keep one bus of what the engine holds. 0 the one-shots (steps,
 // shots, cries, impacts, speech), 1 the score, 2 the beds and machines (loops that are not score).
 static void onlyBus(AudioEngine& a,int bus){
  for(auto& v:a.m_voices){const bool music=v.emitter==-1||v.emitter==-2||v.emitter==-3||v.emitter==AudioEngine::AlertEmitter||(v.emitter<AudioEngine::AreaEmitter&&v.emitter>AudioEngine::AreaEmitter-AudioEngine::AreaScores);
   const int of=music?1:v.loop?2:0;if(of!=bus){v.left=v.right=v.smoothLeft=v.smoothRight=0;}}}
 // Keep the actual mixed voice of one sound, for measuring an impact separately from its gunshot.
 static void onlySound(AudioEngine& a,Sound sound){std::erase_if(a.m_voices,[&](const auto& v){return v.sound!=sound;});}
 // Water (WaterFx.cpp): a splash raised as the game raises one; what the AI hears this frame.
 static WaterField& waterField(Game& g){return g.m_waterField;}
 static void waterSplash(Game& g,Point3 at,float power,WaterSplashKind kind,float delay=0){g.raiseWaterSplash(g.m_level,at,{0,0,-1},power,kind,delay);}
 static std::vector<AiStimulus> stimuli(const Game& g){return g.aiStimuli();}
 static Vec2& velocity(Game& g){return g.m_velocity;}
 // Things that break, and what they leave (tubes/Debris.cpp).
 static std::vector<Clutter>& clutter(Game& g){return g.m_clutter;}
 static const Game::RigidStats& rigidStats(const Game& g){return g.m_rigidStats;}
 static std::vector<Game::BodyKnock>& bodyKnocks(Game& g){return g.m_bodyKnocks;}
 static void knock(Game& g,size_t index,Point3 at,Point3 impulse){g.knockClutter(g.m_level,index,at,impulse);}
 static Vec2& carryHandVelocity(Game& g){return g.m_carryHandVelocity;}
 static int entityProperty(Game& g,int level,std::string_view entity,std::string_view key){return g.entityPropertyInt(level,entity,key);}
 static void detonateBarrel(Game& g,int x,int y){g.detonateBarrel(g.m_level,x,y);}
 static void damagePane(Game& g,int index,float amount,Point3 at,Point3 direction){g.damagePane(g.m_level,index,amount,at,direction);}
 static bool damagePane(Game& g,int index,float amount,Point3 at,Point3 direction,PaneBlow blow){return g.damagePane(g.m_level,index,amount,at,direction,blow);}
 // A round of `gun` from `origin` toward `at`, as the player fires it.
 static ShotHit fireFrom(Game& g,Point3 origin,Point3 at,const HitscanDef& gun){Point3 d{at.x-origin.x,at.y-origin.y,at.z-origin.z};const float n=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);d=d*(1/std::max(n,1e-4f));
  const auto hit=g.traceShot(origin,d,40,-1,false,&gun);g.resolveShot(hit,origin,d,gun,true);return hit;}
 static ShotHit trace(Game& g,Point3 origin,Point3 direction,float distance){return g.traceShot(origin,direction,distance);}
 static void landShards(Game& g){g.landShards();}
 // The marks drawn on breaking glass, in each pane's plane (Scene3D records them while asked).
 static void recordGlassDecals(SoftwareRenderer& r,bool on){r.m_recordGlassDecals=on;r.m_glassDecals.clear();}
 static const std::vector<SoftwareRenderer::GlassDecal>& glassDecals(const SoftwareRenderer& r){return r.m_glassDecals;}
 static Vec2& crunchFrom(Game& g){return g.m_glassCrunchLast;}
 static void updateGlass(Game& g,float dt){g.updateGlass(dt);}
 static std::vector<SoundEvent>& sounds(Game& g){return g.m_sounds;}
 static void breakClutter(Game& g,size_t index,Point3 direction){g.breakClutter(g.m_level,index,direction);g.landShards();}
 static void blastProps(Game& g,Point3 at,bool tiles){g.blastProps(at,tiles);}
 static void upset(Game& g,size_t actor,Point3 at,Vec2 push,float hurt){g.upset(actor,at,push,hurt);}
 static void hurtNpc(Game& g,size_t actor,float amount,Vec2 from){g.damageFriendly(actor,amount,from);}
 static void steady(Game& g){g.m_balance={};}
 static void balanceStep(Game& g,float dt){g.updateBalance(dt);}
 static void bareHands(Game& g){g.m_weaponEquipped=false;g.m_holster=1;}
 static void heatStep(Game& g,float dt){g.updateHeat(dt);}
 // The player's hand on the prop in front of him (or off the one he holds), as the use key does.
 static bool grab(Game& g){return g.interactClutter();}
 static bool pocket(Game& g,int prop){return g.pocketClutter(prop);}
 static void knock(Game& g,int prop,Point3 impulse){auto& c=g.m_clutter[size_t(prop)];g.knockClutter(g.m_level,size_t(prop),{c.pos.x,c.pos.y,c.z+c.height()*.5f},impulse);}
 static bool glovePull(Game& g,int prop){return g.physglovePull(prop,1);}
 static void cloth(Game& g,float dt){g.stepCloth(dt);}
 static bool clothBeads(Game& g,int i,std::vector<Point3>& at){int c=0,r=0;float b=0;return g.clothBeads(i,at,c,r,b);}
 static void shootCloth(Game& g,Point3 a,Point3 b){g.shootCloth(a,b);}
 static int held(const Game& g){return g.m_heldClutter;}
 static void hold(Game& g,int prop){g.m_heldClutter=prop;}
 static void smoke(Game& g,float dt){g.updateSmoke(dt);}
 static bool shieldBlow(Game& g,float amount,Vec2 source){return g.shieldBlow(amount,source);}
 static void stepSoft(Game& g,float dt){g.updateSoftBodies(dt);}
 static std::vector<SoftPad>& softPads(Game& g){return g.m_softPads;}
 // ---- SoftwareRenderer ----
 using Corpse=SoftwareRenderer::Corpse;
 static std::unordered_map<std::uint64_t,Corpse>& corpses(SoftwareRenderer& r){return r.m_corpses;}
 static Corpse* humanCorpse(SoftwareRenderer& r,const Game& g,int actor){
  if(actor<0||size_t(actor)>=g.npcActors().size())return nullptr;const auto& n=g.npcActors()[size_t(actor)];
  return r.humanCorpse(g,g.chunkWorld(g.level()),g.level(),n.track(),n.pose,actor,0xA000000000000000ull|std::uint64_t(actor));}
 static Corpse* trackCorpse(SoftwareRenderer& r,const Game& g,int level,size_t track){const World& w=g.chunkWorld(level);if(track>=w.actorTracks().size())return nullptr;
  return r.humanCorpse(g,w,level,w.actorTracks()[track],w.actorPose(track),-1,0xB000000000000000ull|(std::uint64_t(std::uint32_t(level))<<32)|track);}
 // Between tubes (and before a determinism repeat): nothing a scene left in the renderer carries over.
 // The Vulkan renderer behind it (null on the software path), and where library models begin.
 static GpuRenderer* gpu(SoftwareRenderer& r){return r.m_gpu.get();}
 static constexpr int firstLibraryModel(){return SoftwareRenderer::FirstLibraryModel;}
 static void resetRenderer(SoftwareRenderer& r){r.m_corpses.clear();r.m_movers.clear();r.m_corpseClock=0;r.m_goreBursts.clear();r.forgetScene();}
 // The men's bodies: 0-5 the civilians (civilianActorBody), 6.. the cleanup crew (cleanupActorBody).
 static Mesh& humanMesh(SoftwareRenderer& r,int i){return i<6?r.civilianMesh(i):*r.cleanupMeshes()[size_t(i-6)];}
 static int humanMeshes(){return 6+int(kCleanupBodies);}
 // A dead creature's body, as the renderer keeps it (level, slot in the chunk's creatures); and the mesh it was cut from.
 static Carcass* remains(SoftwareRenderer& r,int level,size_t slot){auto it=r.m_remains.find((std::uint64_t(std::uint32_t(level))<<32)|std::uint64_t(slot));return it==r.m_remains.end()||!it->second.carcass.built()?nullptr:&it->second.carcass;}
 static std::vector<MeshTriangle> creatureCorpseMesh(SoftwareRenderer& r,const Enemy& e){std::vector<MeshTriangle> out;r.poseCreatureMesh(e,0,true,out);return out;}
 static const humanoid::Labels& humanParts(SoftwareRenderer& r,int i){return SoftwareRenderer::humanParts(humanMesh(r,i),i<6?i:-1-(i-6));}
 static Point3 cameraPoint(const SoftwareRenderer& r,Point3 p){return r.cameraPoint(p,r.m_view);}
 // The last frame's view depth at a pixel (9999 where nothing was drawn): tubes/Kits.cpp.
 static float depthAt(const SoftwareRenderer& r,int x,int y){return r.m_zbuffer[size_t(y)*size_t(r.width())+size_t(x)];}
 // Plant physbones (tubes/Plants.cpp).
 static PlantBones& plants(SoftwareRenderer& r){return r.m_plants;}
 static bool plantModel(SoftwareRenderer& r,int model){return r.plantModel(model);}
 static const Player& view(const SoftwareRenderer& r){return r.m_view;}
 // The sheet a shard is drawn with, and the sheets its sources are drawn with (Scene3D: a 'B' tile, a
 // 'C' tile, an intact breakable of `material`, a facility model).
 static SoftwareRenderer::ShardLook shardLook(const SoftwareRenderer& r,const Clutter& c){return r.shardLook(c);}
 static const SoftwareRenderer::Texture* tileSheet(const SoftwareRenderer& r,char tile){return tile=='B'?&r.m_barrelTexture:&r.m_crateTexture;}
 static const SoftwareRenderer::Texture* breakableSheet(const SoftwareRenderer& r,int material){return material==22?&r.m_dropCeiling:material==17?&r.m_glassTexture:&r.m_crateTexture;}
 static const SoftwareRenderer::Texture* modelSheet(const SoftwareRenderer& r,int model){return &r.facilityTexture(model,0);}
 static const Mesh& facilityMesh(const SoftwareRenderer& r,int model){return r.m_facilityMeshes[size_t(model)];}
 static const SoftwareRenderer::Texture* modelPart(const SoftwareRenderer& r,int model,int part){return &r.facilityTexture(model,part);}
 static int bloodDecalCount(const SoftwareRenderer& r,SoftwareRenderer::Fluid f,SoftwareRenderer::BloodJob j){return int(r.m_bloodDecals[size_t(f)][size_t(j)].size());}
 static SoftwareRenderer::Fluid fluidOf(int species){const auto& v=SoftwareRenderer::creatureVisuals;return v[size_t(std::clamp(species,0,int(v.size())-1))].fluid;}
 #ifdef RAWMETAL_LAB_HAS_PARTICLES
 static const ParticleStats* particleStats(const SoftwareRenderer& r){return r.m_particleMemory?&r.m_particleMemory->last:nullptr;}
 static ParticleMemory& particleMemory(SoftwareRenderer& r){return r.particleMemory();}
 #endif
 #ifdef RAWMETAL_LAB_HAS_PROBES
 static std::shared_ptr<const ProbeBake> probes(const SoftwareRenderer& r,int level){return level>=0&&size_t(level)<r.m_chunkProbes.size()?r.m_chunkProbes[size_t(level)].bake:nullptr;}
 #endif
 #ifdef RAWMETAL_LAB_HAS_CLAIRE_OUTSIDE
 static const ClaireOutside::Report& claireReport(const SoftwareRenderer& r){return r.m_outsideReport;}
 #endif
 // ---- Multiplayer (src/net): what the Match fills, filled by hand (tubes/MultiplayerUi.cpp) ----
 static std::vector<net::RemotePlayer>& remotePlayers(Game& g){return g.m_remotePlayers;}
 static net::MatchView& matchView(Game& g){return g.m_matchView;}
 static void pickInPack(Game& g,StateId quest){const auto list=g.inventoryItems();for(size_t i=0;i<list.size();++i)if(list[i].quest==quest)g.m_inv.selected=int(i);}
 static void holdScoreboard(Game& g,bool on){g.m_scoreboardHeld=on;}
 static std::vector<std::shared_ptr<const CustomCampaign>>& customCampaigns(Game& g){return g.m_customCampaigns;}
 static void pause(Game& g,bool on){g.m_paused=on;g.m_menuPage=Game::MenuPage::Pause;g.m_menuFromTitle=false;g.m_menuSelection=g.m_matchView.active?PauseMatchLeave:PauseResume;g.m_menuArmed=-1;}
 // SETTINGS on a page (the communication tube); the rows have the keys, on row (or the column when row < 0).
 static void settings(Game& g,SettingsTab tab,int row){g.m_paused=true;g.m_menuFromTitle=false;g.openSettings(tab);if(row>=0){g.m_settingsOnTabs=false;g.m_menuSelection=row;}}
 static void chatTyping(Game& g,const std::string& typed,bool open=true){g.m_chatOpen=open;g.m_chatTyped=typed;}
 static void menuArm(Game& g,int row){g.m_menuSelection=row;g.m_menuArmed=row;}
 static void openMutedList(Game& g){g.m_settingsMuted=true;g.m_settingsOnTabs=false;g.m_menuSelection=1;}
 static void micTest(Game& g,bool on){g.m_micTest=on;}
 static void scoreboardPick(Game& g,int row){g.m_scoreboardPick=row;}
 // The body the local player was last drawn as (-1 before the first frame).
 static int localCharacter(const SoftwareRenderer& r){return r.m_localCharacter;}
 // The body's faces drawn last frame (index, world corners), while collecting.
 // The local body starts afresh (stance, transitions, blends, poser), as on a new game: a tube run
 // again on the same renderer otherwise begins with the last run's stance change.
 static void resetBody(SoftwareRenderer& r){r.m_bodyStance=-1;r.m_bodyTransitionClip=-1;r.m_bodyLastElapsed=-1;r.m_localCharacter=-1;r.m_tpBodyYaw=-1e9f;r.m_tpTurnClip=-1;r.m_tpYawTime=-1;r.m_outsideHitStart=-1e9f;r.m_outsideLandStart=-1e9f;r.m_outsideAir=0;r.m_outsideDamage=0;}
 static void collectBodyFaces(SoftwareRenderer& r,bool on){r.m_collectBodyFaces=on;r.m_drawnBodyFaces.clear();}
 static const std::vector<SoftwareRenderer::DrawnBodyFace>& drawnBodyFaces(const SoftwareRenderer& r){return r.m_drawnBodyFaces;}
 // ---- Snapshot: the scene in play as a lab fixture (console `labsnap NAME`) ----
 // Writes DIR/NAME.lab (world, camera) and DIR/NAME.sav (the game's own save:
 // every state, creature, door and body as play left them). DIR is RM_LAB_FIXTURES
 // or lab/fixtures under the working directory. Returns the .lab path, or "".
 static std::string snapshot(const Game& g,const std::string& name){
  namespace fs=std::filesystem;std::string dir="lab/fixtures";if(const char* e=std::getenv("RM_LAB_FIXTURES"))dir=e;
  std::error_code ec;fs::create_directories(dir,ec);const std::string base=dir+"/"+(name.empty()?"snapshot":name);
  {std::ofstream sav(base+".sav",std::ios::binary);sav<<g.encodeSave();if(!sav)return "";}
  std::ofstream lab(base+".lab");if(!lab)return "";
  const Player& p=g.m_player;char line[256];
  lab<<"# Snapshot of a game in play (console labsnap). The save holds every state, creature, door and body.\n";
  if(g.m_worldId==WorldId::Custom&&g.m_customCampaign)lab<<"world custom \""<<g.m_customCampaign->sourceFile<<"\"\n";
  else if(g.m_worldId==WorldId::Ashfall)lab<<"world ashfall\n";else lab<<"world campaign\n";
  lab<<"map "<<g.m_level<<"\n";
  std::snprintf(line,sizeof line,"camera %.3f %.3f %.3f %.2f %.1f\n",double(p.pos.x),double(p.pos.y),double(p.z),double(p.angle*57.29578f),double(p.pitch));lab<<line;
  lab<<"save "<<fs::path(base+".sav").filename().string()<<"\nframes 60\n";
  return lab?base+".lab":"";
 }
};
}
