// The engine's own --each-test entries for the seeded features, runnable in the
// lab build (seconds to rebuild, no packing): `--feature=engine.doors`. Each runs
// with the job folder as its working directory, so its report file lands there.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "renderer/Carcass.h"
#include "renderer/Mesh.h"
#include "renderer/GpuRenderer.h"
#include "vr/VrRuntime.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "net/EosSession.h"
#include "world/CampaignExport.h"
#include "world/CampaignMaps.h"
#include "world/Primitives.h"
#include "world/CustomCampaign.h"
#include "lab/LabFixture.h"
#include "renderer/MinimapCache.h"
#include <algorithm>
namespace retro {bool testDoorLeaves();} // game/Movement.cpp
namespace retro {bool testSkyboxes();}
namespace retro::lab {
namespace {
bool engine(const char* name,const char* summary,bool(*run)()){return add({.name=std::string("engine.")+name,.summary=summary,.standalone=run});}
const bool registered=[]{
 engine("lamp-shadow-budget","Vulkan lamp shadow work stays bounded when streaming grows the atlas",+[]{
  std::ofstream report("lamp-shadow-budget.txt");
  GpuRenderer gpu;
  gpu.setPostProcessing(false);
  std::vector<std::array<float,16>> lamps;
  std::vector<std::uint32_t> pixels;
  auto frame=[&](int count){
   for(int i=int(lamps.size());i<count;++i)
    lamps.push_back({float(i%8)*2.f,float(i/8)*2.f,3.f,8.f,1.f,3000.f,0.f,1.f,0.f,0.f,0.f,0.f,0.f,1.f,1.f,1.f});
   const auto before=gpu.shadowFacesDrawn();
   gpu.begin(128,72);
   gpu.setView(0,0,1.5f,0,0,128.f/72.f,false,0.f);
   gpu.setLamps(lamps,true);
   gpu.finish(pixels);
   return gpu.shadowFacesDrawn()-before;
  };
  const auto initial=frame(16);
  const auto growth=frame(37);
  unsigned frames=1;
  auto total=growth;
  auto peak=growth;
  while(gpu.shadowsPending()&&frames<8){
   const auto faces=frame(37);
   total+=faces;
   peak=std::max(peak,faces);
   ++frames;
  }
  const auto settled=frame(37);
  const bool ok=initial==96&&peak<=72&&total==222&&frames==4&&settled==0&&!gpu.shadowsPending();
  report<<"Initial faces: "<<initial<<"\nAtlas-growth frame faces: "<<growth
        <<"\nPeak after growth: "<<peak<<" faces/frame\nTotal redrawn: "<<total<<" faces in "<<frames
        <<" frames\nSettled frame faces: "<<settled<<'\n'<<(ok?"PASS":"FAIL")<<'\n';
  return ok;
 });
 engine("net-loopback","--net-loopback-test: the in-memory session hub: lobbies, codes, quick match, host hand-over, packets",+[]{std::ofstream r("net-loopback-test.txt");return net::testLoopback(r);});
 engine("decisions","a guard, a creature and a computer player pick what to do next at a placed decision point",+[]{std::ofstream r("decisions-test.txt");return Game::testDecisions(r);});
 engine("operations","the crew rule, power cells, drop-offs and the shift, alone and with two guests",+[]{std::ofstream r("operations-test.txt");return Game::testOperations(r);});
 engine("lifts","LIFT records: their floors, doors, calls and riders, in every look there is",+[]{return Game::testElevators();});
 engine("glass-looks","every kind and colour of glass in a window wall, a pane and a solid; what is refused; and the leaded sheets meet at their edges",+[]{std::ofstream r("glass-looks-test.txt");return testGlassLooks(r);});
 engine("machinery","walls at an angle, movers, belts, carts on rails, pipes, machines and boxes that keep things; copies in rows; a save in the middle; and a guest at the works",+[]{std::ofstream r("machinery-test.txt");return Game::testMachinery(r);});
 engine("signals","every signal box on a wall, by hand, by noise and by light; what obeys them; a save in the middle; and a guest at the button",+[]{std::ofstream r("signals-test.txt");return Game::testSignals(r);});
 engine("minimap","the drawn plan is what the collision says, and stays put while its neighbours are asked for",MinimapCache::test);
 // Computer players against each other on the maps people play them on.
 {static const auto bots=+[](const char* file,int skill){std::ofstream r("bots-test.txt");return net::testBots(r,std::filesystem::path(labRoot())/"custom maps"/file,8,180,skill);};
 engine("bots-arena","eight computer players in the Prototype Arena",+[]{return bots("Prototype Arena.rmc",1);});
 engine("bots-industry","eight computer players in Industry Deathmatch",+[]{return bots("IndustryDeathmatch.rmc",1);});
 engine("bots-easy","eight of the easy ones",+[]{return bots("Prototype Arena.rmc",0);});
 engine("bots-deadly","eight of the deadly ones",+[]{return bots("IndustryDeathmatch.rmc",2);});}
 engine("net","--net-test: matches over the loopback hub: several Games in one process play deathmatch and co-op",+[]{std::ofstream r("net-test.txt");return net::testMatch(r);});
 engine("eos","--eos-test: signs in to Epic's Dev sandbox, hosts a lobby, finds it, leaves (needs the internet and baked keys)",+[]{std::ofstream r("eos-test.txt");return net::testEos(r);});
 engine("vr","--vr-test: the avatar's solve, arms and mirror chain, the fore-end snap, comfort maths and menu, hand hardening (no headset)",+[]{std::ofstream r("vr-test.txt");return VrRuntime::testAll(r);});
 engine("vr-bench","one Quest eye headless at render scales 1-0.7 (timings in vr-bench.txt; passes when Vulkan draws)",+[]{std::ofstream r("vr-bench.txt");return SoftwareRenderer::benchVrEye(r);});
 engine("movement","--each-test=movement: hulls and stances (stand, kneel, prone, VR crawl view), jumps, stairs, the low duct",&Game::testMovement);
 engine("doors","--each-test=doors: weight, hand, shove, sounds, battering, lock fields",&Game::testDoors);
 engine("hearing","--each-test=hearing: who hears what, through what, how far",&Game::testHearing);
 engine("settings","--each-test=settings: the pause menu's rows (sliders, toggles, pull highlight), their persistence, restart and quit",&Game::testSettings);
 engine("controller","--each-test=controller: the pad's motors, its button names in the prompts and aim assist on the look stick",+[]{std::ofstream r("controller-test.txt");return Game::testController(r);});
 engine("scene-reuse","a game built where the last one was (same address, tiles and edit count) draws only its own content",+[]{std::ofstream r("scene-reuse.txt");return SoftwareRenderer::testSceneReuse(r);});
 engine("skyboxes","all 47 purchased skies decode, preserve terrain and switch on the native renderer",&testSkyboxes);
 engine("door-axis","--each-test=door-axis: doors along Y",&Game::testDoorAxis);
 engine("walk-in","--each-test=walk-in: into an open container, up stairs onto a balcony, along its rail",&Game::testWalkIn);
 engine("ai-director","--each-test=ai-director: an AI over a zone, its menace and beat, the LIGHTS, NOISE and LATER blocks",&Game::testAiDirector);
 engine("map-format","--each-test=map-format: named fields, names, overrides, prefabs, properties, FORMAT 2",&Game::testMapFormat);
 engine("door-leaf","--each-test=door-leaf: gate leaves",&testDoorLeaves);
 engine("primitives","--each-test=primitives: every PRIM kind expands, scaled to the player; the new shapes walked",&testPrimitives);
 engine("human-ragdoll","--each-test=human-ragdoll: every Chapter 2 body at rest, a killed guard, a reload",&SoftwareRenderer::testHumanRagdoll);
 engine("body-drag","--each-test=body-drag: a body taken by the hand, dragged, dropped, saved",&SoftwareRenderer::testBodyDrag);
 engine("corpse-hitch","--each-test=corpse-hitch: frame spikes on the way into a room full of dead",&SoftwareRenderer::testCorpseHitch);
 engine("carcass","--carcass-test: creature carcasses fall, fold and come apart",&Carcass::test);
 engine("gore","--gore-test: the carcass test, then creatures shot and blown apart as the renderer draws them",+[]{std::ofstream r("gore-render-test.txt");return Carcass::test()&&SoftwareRenderer::testGore(r);});
 engine("chimera-hunt","--each-test=chimera-hunt: the bite, the meal, the return",&Game::testChimeraHunt);
 // The voices: what the game raises, what the mixer plays, the bank and saves (tubes/DeathVoices.cpp leans on them).
 engine("audio","--audio-test: the bank decodes, masks, speech caps, the mix (smoke; --audio-test=full for every map)",+[]{return AudioEngine::test(false);});
 engine("audio-events","--each-test=audio-events",&Game::testAudioEvents);
 engine("npc-voices","--each-test=npc-voices: who speaks, when, once",&Game::testNpcVoices);
 engine("dialogue","--each-test=dialogue",&Game::testDialogue);
 engine("saves","--each-test=saves",&Game::testSaves);
 // The format 28 section container: formats 1-27 refitted with backups, real saves (copied to a temp folder), damaged and unknown sections, the stores and hooks.
 engine("save-format","save sections: the load paths and backups, damaged and unknown sections, stores, physics hook, the misplaced save folder",+[]{std::ofstream r("save-format.txt");return Game::testSaveFormat(r,Game::SaveTestCore);});
 engine("save-refit-room","custom-room saves of formats 12-27 refit to 28 with backups and re-save byte-exact",+[]{std::ofstream r("save-refit-room.txt");return Game::testSaveFormat(r,Game::SaveTestRoomFormats);});
 engine("save-refit-early","campaign saves of formats 1-6 refit to 28 with backups and re-save byte-exact",+[]{std::ofstream r("save-refit-early.txt");return Game::testSaveFormat(r,Game::SaveTestCampaignEarly);});
 engine("save-refit-late","campaign saves of formats 7-11, 19 and 27 refit to 28 with backups and re-save byte-exact",+[]{std::ofstream r("save-refit-late.txt");return Game::testSaveFormat(r,Game::SaveTestCampaignLate);});
 engine("save-real","real saves from past releases (%LOCALAPPDATA% save folders, lab/fixtures/saves, RM_REAL_SAVES=dir;dir), copied to a temp folder: load, refit, re-save byte-exact",+[]{std::ofstream r("save-real.txt");return Game::testSaveFormat(r,Game::SaveTestRealSaves);});
 engine("saves-in-play","saves written in play on maps 0-109 (deaths, debris, fights, checkpoints, seams) all load; RM_SAVE_MAPS=a-b narrows",+[]{std::ofstream r("saves-in-play.txt");return Game::testSavesInPlay(r);});
 // Saves other builds wrote (RM_LOAD_SAVES=DIR: every *.rms in it): each loads, or is refused with its reason.
 engine("load-saves","every *.rms in RM_LOAD_SAVES loads in this build (old releases' saves upgrade)",+[]{
  std::ofstream r("load-saves.txt");const char* dir=std::getenv("RM_LOAD_SAVES");if(!dir){r<<"FAIL RM_LOAD_SAVES not set\n";return false;}
  bool ok=true;int n=0;std::error_code e;
  for(const auto& f:std::filesystem::directory_iterator(dir,e)){if(f.path().extension()!=".rms")continue;++n;
   std::ifstream in(f.path(),std::ios::binary);std::string data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
   Game g;const bool loaded=LabAccess::decodeSave(g,data);ok&=loaded;
   r<<(loaded?"PASS ":"FAIL ")<<f.path().filename().string()<<" ("<<data.substr(0,data.find('\n'))<<")";if(loaded)r<<" map "<<g.level();else r<<": "<<Game::lastLoadFailure();r<<'\n';r.flush();}
  r<<n<<" saves\n";return ok&&n>0;});
 // The map audit (--map-audit) over campaign maps RM_AUDIT_MAPS=a-b (default all): map-audit-N.txt each.
 {
 // In quarters, side by side: all of it in one go is seventeen minutes, and nobody ever let it finish.
 static const auto quarter=+[](int which){
  int first=0,last=CampaignChunkCount-1;if(const char* r=std::getenv("RM_AUDIT_MAPS"))std::sscanf(r,"%d-%d",&first,&last);
  // Or a few by number: RM_AUDIT_LIST=64,76,192 is "these and no others".
  const char* few=std::getenv("RM_AUDIT_LIST");const std::string list=few?","+std::string(few)+",":"";
  bool all=true;std::ofstream sum("map-audit-summary.txt");
  for(int level=std::max(0,first);level<=last&&level<CampaignChunkCount;++level){if(level%4!=which)continue;if(!list.empty()&&list.find(","+std::to_string(level)+",")==std::string::npos)continue;bool ok=false;try{ok=Game::auditMap(level);}catch(const std::exception& e){sum<<"map "<<level<<" threw "<<e.what()<<'\n';}all&=ok;sum<<"map "<<level<<(ok?" PASS":" FAIL")<<'\n';sum.flush();}
  return all;};
 engine("map-audit-1","--map-audit over every fourth campaign map from 0 (RM_AUDIT_MAPS=a-b); every map-audit-N.txt in the job folder",+[]{return quarter(0);});
 engine("map-audit-2","the same from map 1",+[]{return quarter(1);});
 engine("map-audit-3","the same from map 2",+[]{return quarter(2);});
 engine("map-audit-4","the same from map 3",+[]{return quarter(3);});}
 // The same audit over the custom maps (the Starter Map and the others in "custom maps", or the .rmc files
 // RM_AUDIT_CUSTOM=a.rmc;b.rmc names): each campaign in a folder of its own, map-audit-N.txt for each map.
 engine("map-audit-custom","--map-audit over every map of the custom campaigns in \"custom maps\" (RM_AUDIT_CUSTOM=file;file narrows)",+[]{
  std::vector<std::filesystem::path> files;const auto dir=std::filesystem::path(labRoot())/"custom maps";
  if(const char* only=std::getenv("RM_AUDIT_CUSTOM")){std::string list=only;for(size_t a=0;a<=list.size();){size_t b=list.find(';',a);if(b==std::string::npos)b=list.size();if(b>a)files.push_back(dir/list.substr(a,b-a));a=b+1;}}
  else{std::error_code e;for(const auto& f:std::filesystem::directory_iterator(dir,e))if(f.path().extension()==".rmc")files.push_back(f.path());std::sort(files.begin(),files.end());}
  const auto home=std::filesystem::current_path();bool all=true;std::ofstream sum("map-audit-summary.txt");
  for(const auto& file:files){std::string name=file.stem().string();for(auto& c:name)if(c==' ')c='-';
   std::filesystem::create_directories(home/name);std::filesystem::current_path(home/name);
   try{auto campaign=loadCustomCampaignFile(file);Game g(campaign);
    for(int level=0;level<g.chunkCount();++level){LabAccess::loadLevel(g,level);const bool ok=Game::auditMapScene(g,level);all&=ok;sum<<file.filename().string()<<" map "<<level<<" '"<<campaign->maps[size_t(level)]->name<<"'"<<(ok?" PASS":" FAIL")<<'\n';sum.flush();}}
   catch(const std::exception& e){all=false;sum<<file.filename().string()<<" threw "<<e.what()<<'\n';}
   std::filesystem::current_path(home);}
  return all&&!files.empty();});
 // Map 95's hit engineer flinched at every round and never died: any Cleanup man on a keyed track can.
 engine("radar","the guards on the handset",[]{return Game::testRadar();});
 engine("cleanup-tank-aim","every Cleanup body aimed about: hands, waist, feet",[]{return Mesh::testCleanupTankAim();});
 engine("cleanup-die","every Cleanup man on a keyed track has health and a dead state; 95's sitting engineer is shot dead",+[]{
  std::ofstream r("cleanup-die.txt");bool ok=true;int armed=0;
  for(int level=0;level<CampaignChunkCount;++level){const auto map=campaignMap(level);if(!map)continue;
   for(size_t i=0;i<map->actorTracks.size();++i){const auto& t=map->actorTracks[i];if(t.platform||t.ai.mode!=ActorAiMode::Scripted||!cleanupActorVisual(t.visual)||t.keys.empty())continue;
    if(std::all_of(t.keys.begin(),t.keys.end(),[](const ActorKey& k){return k.clip==4;}))continue;++armed;
    const bool can=t.health>0&&t.deadState&&t.damageState;ok&=can;if(!can)r<<"FAIL map "<<level<<" track "<<i<<" cannot die\n";}}
  r<<armed<<" Cleanup men on keyed tracks across the campaign\n";
  Game g;LabAccess::loadLevel(g,95);World& w=LabAccess::world(g);int who=-1;
  for(size_t i=0;i<w.actorTracks().size();++i){const auto& t=w.actorTracks()[i];if(t.visual==ActorVisual::CleanupEngineer&&t.ai.mode==ActorAiMode::Scripted&&length(w.actorPose(i).position-Vec2{18.6f,14.3f})<.5f)who=int(i);}
  if(who<0){r<<"FAIL no sitting engineer at 18.6,14.3 on map 95\n";return false;}
  const auto& t=w.actorTracks()[size_t(who)];const auto pose=w.actorPose(size_t(who));
  LabAccess::setCamera(g,pose.position-Vec2{2.2f,0},-999,0,0);LabAccess::playerCamera(g);
  int shots=0;for(;shots<12&&!(t.deadState&&g.state(t.deadState));++shots){LabAccess::fireAt(g,{pose.position.x,pose.position.y,pose.z+.7f});g.update({},1.f/60);}
  const bool dead=t.deadState&&g.state(t.deadState);for(int i=0;i<60;++i)g.update({},1.f/60);
  const bool down=LabAccess::world(g).actorPose(size_t(who)).clip==4;
  r<<(dead&&down?"PASS":"FAIL")<<" map 95 engineer (track "<<who<<", health "<<t.health<<") dead after "<<shots<<" rounds, lying down "<<down<<'\n';
  Game loaded;const bool kept=LabAccess::decodeSave(loaded,LabAccess::encodeSave(g))&&loaded.state(t.deadState);r<<(kept?"PASS":"FAIL")<<" his death survives a save\n";
  return ok&&dead&&down&&kept;});
 engine("campaign-maps","--campaign-map-test: every map loads, spawns fit, routes, gates and set pieces",&Game::testCampaignMaps);
 engine("scripting","--each-test=scripting: script events, actions, checkpoints",&Game::testScripting);
 engine("console","--each-test=console: the console, map ids, god, fps",&Game::testConsole);
 engine("friendly-ai","--each-test=friendly-ai: NPC AI, saves of its state",&Game::testFriendlyAI);
 engine("stealth","--each-test=stealth: takedowns, restraint, saves",&Game::testStealth);
 engine("ai","--each-test=ai: guards, hearing, friendly AI and the creatures (Game::testAI)",&Game::testAI);
 engine("creature-schedule","--each-test=creature-schedule: creature schedules, wake, bite and fight timings",&Game::testCreatureSchedule);
 engine("creature-behaviour","--each-test=creature-behaviour",&Game::testCreatureBehaviour);
 engine("machine","--each-test=machine: the cursed equipment",&Game::testMachine);
 engine("summon","console summon: kinds, placement, allegiances, fights, aimed commands, transient through a save",+[]{std::ofstream r("summon-test.txt");return Game::testSummon(r);});
 engine("noclip","console noclip: through walls, up and down, sprint, not saved",+[]{std::ofstream r("noclip-test.txt");return Game::testNoclip(r);});
 engine("streaming","--each-test=streaming: door streaming, seams both ways, Ashfall residency, visible halls",&Game::testStreaming);
 // What breaks and what it leaves (tubes/Debris.cpp works the pieces; these keep the old behaviour).
 engine("clutter","--each-test=clutter: junk and shards lift, fall, land and sound",&Game::testClutter);
 engine("props","--each-test=props: model props, breaking, held and thrown",&Game::testProps);
 engine("glass","--each-test=glass: panes, breakables, blasts",&Game::testGlass);
 engine("physics-stages","--each-test=physics-stages: props through the physics stages",&Game::testPhysicsStages);
 engine("prop-saves","--each-test=prop-saves: props and their state through a save",&Game::testPropSaves);
 engine("combat","--each-test=combat: shots, barrels, melee",&Game::testCombat);
  engine("handgun","--each-test=handgun: firearms, ammo and water surface hits",&Game::testHandgun);
 // The map records (WET joined them): every chunk through the RMC exporter and back, and the worlds kept apart.
 engine("rmc-export","--each-test=rmc-export: every map exported to RMC, loaded back, compared record by record",+[]{return testRmcExportRoundTrip("rmc-export-test.txt");});
 engine("world-isolation","--world-isolation-test: maps keep their own light, wetness and records",&Game::testWorldIsolation);
 #ifdef RAWMETAL_LAB_HAS_PARTICLES
 engine("particles","--each-test=particles: determinism, budgets, walls, records, dressed maps",&testParticles);
 #endif
 #ifdef RAWMETAL_LAB_HAS_PROBES
 engine("light-probes","--each-test=light-probes: bounce, crystal, every map's bake",&testLightProbes);
 #endif
 #ifdef RAWMETAL_LAB_HAS_CLAIRE_OUTSIDE
 engine("third-person","--each-test=third-person: Claire from outside",&SoftwareRenderer::testThirdPerson);
 #endif
 return true;}();
}
}
