#include "platform/Picture.h"
#include "world/SkinbotWalker.h"
#include "renderer/RenderProfile.h"
#include "core/FrameProfile.h"
#include "core/NeuralTexture.h"
#ifdef _WIN32
#include "game/Game.h"
#include "game/FilmPuppet.h"
#include "renderer/Projection.h"
#include "game/ai/DecisionClock.h"
#include "game/ai/WalkQueryCache.h"
#include "game/ai/StateLookupHints.h"
#include "world/CollisionQueryBatch.h"
#include "world/TerrainSurfaceCache.h"
#include "renderer/MinimapCache.h"
#include "world/CustomCampaign.h"
#include "world/Primitives.h"
#include "vr/VrRuntime.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "net/EosSession.h"
#include <windows.h>
#include <psapi.h>
#pragma comment(lib,"psapi.lib")
#include <commctrl.h>
#include <shellapi.h>
#include <iostream>
#include <cstdlib>
#include <map>
#include "world/CampaignMaps.h"
#include "world/CampaignExport.h"
#pragma comment(lib,"shell32.lib")
#include "renderer/GpuRenderer.h"
#include "renderer/SoftwareRenderer.h"
#include "renderer/DebugLayer.h"
#include "renderer/Carcass.h"
#include "renderer/Particles.h"
#include "platform/Win32Window.h"
#include "platform/GraphicsBoot.h"
#include "platform/TitleFilm.h"
#include "platform/EditorPreview.h"
#include "audio/AudioEngine.h"
#include <chrono>
#include <atomic>
#include <thread>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <sstream>
#include <queue>
#include <exception>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>
namespace retro{bool testDoorLeaves();} // game/Movement.cpp
namespace retro{bool testSkyboxes();}

// Own argv strings for the lifetime of every dispatch, including exception handling.
struct CommandArguments {
 std::vector<std::wstring> values;
 explicit CommandArguments(const wchar_t* line=GetCommandLineW()){int count=0;auto argv=CommandLineToArgvW(line,&count);if(!argv)throw std::runtime_error("Cannot parse command line");for(int i=1;i<count;++i)values.emplace_back(argv[i]);LocalFree(argv);}
 const wchar_t* find(std::wstring_view flag)const{
  for(const auto& value:values)if(value==flag||(flag.back()==L'='?value.starts_with(flag):(value.starts_with(flag)&&value.size()>flag.size()&&value[flag.size()]==L'=')))return value.c_str();
  return nullptr;
 }
 // Value of `flag=` (quotes around the path stripped), or the argument after a bare `flag`.
 // Paths with spaces need either "--flag=path with spaces" or --flag "path with spaces".
 std::wstring valueOf(std::wstring_view flag)const{
  auto strip=[](std::wstring v){if(v.size()>=2&&((v.front()==L'"'&&v.back()==L'"')||(v.front()==L'\''&&v.back()==L'\'')))v=v.substr(1,v.size()-2);return v;};
  if(!flag.empty()&&flag.back()==L'='){if(auto p=find(flag))return strip(p+flag.size());
   const std::wstring bare(flag.substr(0,flag.size()-1));for(size_t i=0;i+1<values.size();++i)if(values[i]==bare)return strip(values[i+1]);}
  else if(auto p=find(flag)){const std::wstring v=p;const auto eq=v.find(L'=');if(eq!=std::wstring::npos)return strip(v.substr(eq+1));}
  return {};
 }
 bool automated()const{for(const auto& value:values){auto flag=value.substr(0,value.find(L'='));for(auto marker:{L"test",L"shot",L"audit",L"inspection",L"video",L"dump",L"performance",L"benchmark",L"profile",L"--map-",L"--residency",L"--editor-",L"smoke"})if(flag.find(marker)!=std::wstring::npos)return true;}return false;}
};
static const CommandArguments& commandArguments(){static const CommandArguments args;return args;}
// The shipped folder keeps "custom maps" beside the exe; a shortcut may start the game anywhere.
static std::wstring customMapsFolder(){
 std::wstring exe(MAX_PATH,L'\0');DWORD n=0;
 while((n=GetModuleFileNameW(nullptr,exe.data(),DWORD(exe.size())))>=exe.size())exe.resize(exe.size()*2);
 std::error_code ec;auto beside=std::filesystem::path(exe.substr(0,n)).parent_path()/L"custom maps";
 return (n>0&&std::filesystem::is_directory(beside,ec)?beside:std::filesystem::current_path()/L"custom maps").wstring();
}
static void applyRenderSwitches(bool withoutPost=false,bool withoutPixel=false){
 const auto& args=commandArguments();
 retro::SoftwareRenderer::setPostProcessing(!args.find(L"--nopost")&&(args.find(L"--post-ao")||!withoutPost),args.find(L"--post-ao")!=nullptr);
 retro::SoftwareRenderer::setPixelLighting(!withoutPixel&&!args.find(L"--nopixel"));
 retro::SoftwareRenderer::setLightProbes(!args.find(L"--no-probes"));
}
__declspec(noinline) static int neuralTextureRuntimeTest(int W,int H,bool vulkan){
 std::ofstream report("neural-texture-runtime-test.txt");
 auto before=retro::neuralTextureReconstructionCount();auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);
 if(vulkan&&!renderer->enableHardware())return 36;
 auto scene=retro::Game::exclusionInspection(2);renderer->render(scene);
 auto loaded=retro::neuralTextureReconstructionCount();
 for(int frame=0;frame<240;++frame){retro::InputState input{};input.mouseDx=3;scene.update(input,1.f/60);renderer->render(scene);}
 auto afterFrames=retro::neuralTextureReconstructionCount();int scale=retro::SoftwareRenderer::texturePresentScale();
 retro::SoftwareRenderer::setTexturePresentScale(scale==1?2:1);renderer->render(scene);retro::SoftwareRenderer::setTexturePresentScale(scale);renderer->render(scene);
 auto afterAtlasChanges=retro::neuralTextureReconstructionCount();
 report<<"Startup neural reconstructions: "<<loaded-before<<"\nAdditional reconstructions across 240 frames: "<<afterFrames-loaded<<"\nAdditional reconstructions across atlas scale changes: "<<afterAtlasChanges-afterFrames<<"\n";
 bool passed=loaded>before&&afterFrames==loaded&&afterAtlasChanges==afterFrames;report<<(passed?"PASS":"FAIL")<<'\n';return passed?0:75;
}
__declspec(noinline) static int vrSmokeTest(int W,int H,bool inspect=false){
     std::ofstream report("vr-smoke-test.txt");retro::VrRuntime runtime;std::string error;if(!runtime.initialize(error)){report<<"UNAVAILABLE: "<<error;return 61;}
     retro::Win32Window mirror(W,H,L"Depthworks VR spectator test");auto scene=retro::Game::mapInspection({11.3f,3.5f},1.570796f);auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware(mirror.handle())){report<<renderer->hardwareName();return 36;}
     auto start=std::chrono::steady_clock::now();int submitted=0;if(inspect){scene.equipWeapon(retro::WeaponId::Shotgun);retro::perf::enabled=true;retro::perf::costs={};}int limit=inspect?1350:12;double waitMs=0,updateMs=0,leftMs=0,rightMs=0;std::string poses;
     auto lap=[](std::chrono::steady_clock::time_point& t){auto now=std::chrono::steady_clock::now();double ms=std::chrono::duration<double,std::milli>(now-t).count();t=now;return ms;};
     while(submitted<limit&&std::chrono::steady_clock::now()-start<std::chrono::seconds(inspect?30:15)){mirror.pump();retro::InputState input{};auto t=std::chrono::steady_clock::now();if(!runtime.update(scene,input,1.f/90))break;if(!runtime.trackingValid())continue;waitMs+=lap(t);scene.update(input,1.f/90);updateMs+=lap(t);renderer->renderVrEye(scene,0);leftMs+=lap(t);renderer->renderVrEye(scene,1);rightMs+=lap(t);++submitted;if(inspect&&submitted%225==1)poses+="frame "+std::to_string(submitted)+"\n"+runtime.poseReport();if(inspect&&submitted==1){renderer->saveVrEye("vr-eye.ppm");std::ofstream("vr-inspection-ready.txt")<<"ready";}if(inspect&&submitted%225==0)renderer->saveVrEye(("vr-eye-"+std::to_string(submitted/225)+".ppm").c_str());}
     auto extent=runtime.extent();report<<"Desktop mirror frames: "<<renderer->vrMirrorFrames()<<"\n";report<<renderer->hardwareName()<<"\nEye resolution: "<<extent.first<<" x "<<extent.second<<"\nStereo frames submitted: "<<submitted<<"\nMenu panel: 2 metres away / 1.4 metres wide\n";for(int hand=0;hand<2;++hand)report<<"Hand "<<hand<<": tracked="<<runtime.hands()[hand].tracked<<", articulated="<<runtime.hands()[hand].articulated<<"\n";if(submitted){report<<"Per stereo frame (ms): poses/wait "<<waitMs/submitted<<", game "<<updateMs/submitted<<", left eye "<<leftMs/submitted<<", right eye "<<rightMs/submitted<<"\n";for(int i=0;i<retro::perf::Count;++i)if(retro::perf::costs[size_t(i)]>0)report<<"  "<<retro::perf::names[i]<<" "<<retro::perf::costs[size_t(i)]/submitted<<"\n";report<<poses;}report.flush();return submitted==limit&&renderer->vrMirrorFrames()>0?0:62;

}
__declspec(noinline) static int cableLayoutInspection(int width,int height){
 auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(width,height);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
 struct View{const char*name;retro::Vec2 p;float z,yaw,pitch;};
 constexpr std::array<View,6> views{{
  {"cable-entry",{5.5f,5.5f},-9,.65f,-5},
  {"cable-trench",{13,6.8f},-9,retro::kPi*.5f,-8},
  {"cable-breaker",{17.8f,11},-9,0,-4},
  {"cable-south-route",{13,16.5f},-9,-retro::kPi*.5f,-5},
  {"cable-terminal-remote",{18.6f,11.9f},-9,0,-3},
  // Inspect the maintenance terminal head-on from the open west aisle.
  {"cable-terminal-maintenance",{6.1f,6.4f},-9,0,-4}
 }};
 auto capture=[&](const std::string&name,const retro::Game&scene){renderer.render(scene);
  std::ofstream frame(name+".ppm",std::ios::binary);frame<<"P6\n"<<width<<' '<<height<<"\n255\n";
  for(int i=0;i<width*height;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}
 };
 for(const auto&view:views){
  capture(view.name,retro::Game::mapInspection(view.p,view.yaw,view.pitch,6,false,view.z,true));
  capture(std::string(view.name)+"-gameplay",retro::Game::mapInspection(view.p,view.yaw,view.pitch,6,false,view.z,false));
 }
 return 0;
}
__declspec(noinline) static int gpuActorPerformance(){
 using Clock=std::chrono::steady_clock;
 retro::Win32Window window(retro::DisplayWidth,retro::DisplayHeight,L"Depthworks actor comparison");if(!window.valid())return 1;
 ShowWindow(static_cast<HWND>(window.handle()),SW_HIDE);
 auto renderer=std::make_unique<retro::SoftwareRenderer>(retro::DisplayWidth,retro::DisplayHeight);if(!renderer->enableHardware(window.handle()))return 36;
 auto game=retro::Game::exclusionInspection(12);retro::AudioEngine audio(true);retro::perf::enabled=false;
 std::ofstream report("gpu-actor-performance.txt"),csv("gpu-actor-performance.csv");
 report<<renderer->hardwareName()<<" / paired native renders of the same simulation state, alternating order\n";
 csv<<"frame,cpu_scene,cpu_submit,cpu_present,cpu_render,gpu_scene,gpu_submit,gpu_present,gpu_render\n";
 std::array<std::array<std::vector<double>,4>,2> samples;
 for(int frame=-30;frame<720&&window.pump();++frame){
  retro::InputState input{};input.mouseDx=11;input.mouseDy=std::sin(frame*.13f)*1.7f;game.update(input,1.f/60);audio.update(game,false);
  std::array<std::array<double,4>,2> timings{};
  for(int pass=0;pass<2;++pass){int mode=(pass+(frame&1))&1;renderer->setGpuActorPreparation(mode!=0);auto start=Clock::now();renderer->render(game);auto stages=renderer->frameStages();
   timings[mode]={stages[0],stages[1],stages[2],std::chrono::duration<double,std::milli>(Clock::now()-start).count()};
  }
  if(frame<0)continue;
  csv<<frame;for(int mode=0;mode<2;++mode)for(int stage=0;stage<4;++stage){samples[mode][stage].push_back(timings[mode][stage]);csv<<','<<timings[mode][stage];}csv<<'\n';
 }
 for(int mode=0;mode<2;++mode)for(int stage=0;stage<4;++stage){auto&values=samples[mode][stage];if(values.size()!=720)return 1;std::sort(values.begin(),values.end());
  report<<(mode?"GPU ":"CPU ")<<std::array<const char*,4>{"scene","submit","present","render"}[stage]<<" avg/p95/p99_ms="<<std::accumulate(values.begin(),values.end(),0.)/values.size()<<'/'<<values[values.size()*95/100]<<'/'<<values[values.size()*99/100]<<'\n';
 }
 report<<"final_health="<<game.player().health<<"\n";
 return renderer->hardwareActive()?0:36;
}
// The player's body (Claire) in play: a new game's first room, filmed in the
// windowed path looking down (standing, walking, running, sprinting, strafing,
// crouched, falling) and from outside at three bearings, each pose under the
// same input the player gives. .build/body/NN-name.ppm, body-inspection.txt.
__declspec(noinline) static int bodyInspection(){
 retro::Win32Window window(1920,1080,L"Depthworks body inspection");if(!window.valid())return 1;ShowWindow(static_cast<HWND>(window.handle()),SW_HIDE);
 auto renderer=std::make_unique<retro::SoftwareRenderer>(1920,1080);if(!renderer->enableHardware(window.handle()))return 36;
 std::filesystem::create_directories(".build/body");std::ofstream report("body-inspection.txt");int shot=0;retro::SoftwareRenderer::setTiltShift(false);
 auto game=retro::Game::bodyInspection();
 const auto start=game.player();
 struct Pose{const char* name;bool forward,back,left,right,sprint,crouch,jump;int frames;};
 const Pose poses[]={{"idle",0,0,0,0,0,0,0,40},{"walk",1,0,0,0,0,0,0,50},{"back",0,1,0,0,0,0,0,40},{"strafe-right",0,0,0,1,0,0,0,40},{"sprint",1,0,0,0,1,0,0,40},{"crouch",0,0,0,0,0,1,0,40},{"crouch-walk",1,0,0,0,0,1,0,50},{"jump",0,0,0,0,0,0,1,14}};
 // Views: looking down, from behind, beside, three-quarter, then the forced
 // third-person camera as the player gets it.
 for(const auto&pose:poses)for(int view=0;view<5;++view){
  auto&player=const_cast<retro::Player&>(game.player());player=start;player.pitch=view==0?-195.f:view==4?-10.f:0.f;
  retro::SoftwareRenderer::setThirdPerson(view==4);
  renderer->setBodyOrbit(view==0||view==4?0.f:2.6f,view==1?retro::kPi:view==2?retro::kPi*.5f:retro::kPi*.25f);
  for(int i=0;i<pose.frames&&window.pump();++i){retro::InputState input{};input.forward=pose.forward;input.back=pose.back;input.left=pose.left;input.right=pose.right;input.sprint=pose.sprint;input.crouch=pose.crouch;input.jump=pose.jump&&i==0;
   game.update(input,1.f/60);renderer->render(game);}
  char file[96];std::snprintf(file,sizeof(file),".build/body/%02d-%s-%s.ppm",shot++,pose.name,std::array<const char*,5>{"down","behind","side","quarter","third"}[view]);renderer->saveSceneCapture(file);
  report<<file<<" speed "<<retro::length(game.playerVelocity())<<" gait "<<game.bodyGait()<<" grounded "<<game.player().grounded<<" crouched "<<game.player().crouched<<'\n';
 }
 // Her hands on the gun, close: right, front-right, front-left, left.
 for(int view=0;view<4;++view){auto&player=const_cast<retro::Player&>(game.player());player=start;player.pitch=0;retro::SoftwareRenderer::setThirdPerson(false);
  renderer->setBodyOrbit(.9f,std::array<float,4>{-retro::kPi*.5f,-retro::kPi*.2f,retro::kPi*.2f,retro::kPi*.5f}[view]);
  for(int i=0;i<40&&window.pump();++i){game.update(retro::InputState{},1.f/60);renderer->render(game);}
  char file[96];std::snprintf(file,sizeof(file),".build/body/%02d-hands-%d.ppm",shot++,view);renderer->saveSceneCapture(file);report<<file<<'\n';
 }
 // Her own arms in first person, looking ahead: the shotgun held, walked,
 // fired and reloaded, then bare fists and a jab.
 renderer->setBodyOrbit(0,0);
 struct View{const char* name;bool forward,fire,reload,fists;int frames,capture;bool crouch=false;float pitch=0;bool prone=false;};
 const View views[]={{"fp-idle",0,0,0,0,40,39},{"fp-walk",1,0,0,0,40,39},{"fp-fire",0,1,0,0,40,5},{"fp-reload",0,0,1,0,90,45},{"fp-fists",0,0,0,1,40,39},{"fp-jab",0,1,0,1,40,8},{"fp-crouch",0,0,0,0,40,39,true},{"fp-crouch-low",0,0,0,0,40,39,true,-90.f},{"fp-crouch-down",0,0,0,0,40,39,true,-195.f},{"fp-crouch-walk",1,0,0,0,50,49,true,-90.f},{"fp-stand-down",0,0,0,0,40,39,false,-195.f},{"fp-walk-down",1,0,0,0,50,49,false,-150.f},{"fp-prone",0,0,0,0,60,59,false,0,true},{"fp-prone-down",0,0,0,0,60,59,false,-120.f,true},{"fp-prone-crawl",1,0,0,0,70,69,false,-60.f,true}};
 bool proneOn=false;for(const auto&view:views){auto&player=const_cast<retro::Player&>(game.player());player=start;player.pitch=view.pitch;if(view.fists)game.stowWeapon();else if(game.unarmed())game.equipWeapon(retro::WeaponId::Shotgun);
  for(int i=0;i<view.frames&&window.pump();++i){retro::InputState input{};input.forward=view.forward;input.fire=view.fire&&i==0;input.reload=view.reload&&i==0;input.crouch=view.crouch;input.prone=i==0&&view.prone!=proneOn;if(input.prone)proneOn=view.prone;game.update(input,1.f/60);renderer->render(game);
   if(i==view.capture){char file[96];std::snprintf(file,sizeof(file),".build/body/%02d-%s.ppm",shot++,view.name);renderer->saveSceneCapture(file);report<<file<<'\n';}}
 }
 // Third person as played: aiming, firing, reloading, and turning on the spot.
 {retro::SoftwareRenderer::setThirdPerson(true);renderer->setBodyOrbit(0,0);
  if(proneOn){retro::InputState z{};z.prone=true;game.update(z,1.f/60);z.prone=false;for(int i=0;i<60;++i)game.update(z,1.f/60);proneOn=false;}   // stand up from the prone views
  if(game.unarmed())game.equipWeapon(retro::WeaponId::Shotgun);
  struct Act{const char* name;int frames,capture;bool aim,fire,reload;float turn;};
  const Act acts[]={{"tp-aim",40,39,true,false,false,0},{"tp-fire",30,6,true,true,false,0},{"tp-reload",120,70,false,false,true,0},{"tp-turn",60,25,false,false,false,1.3f},{"tp-turned",90,89,false,false,false,1.3f}};
  for(const auto&act:acts){auto&player=const_cast<retro::Player&>(game.player());player=start;player.pitch=-10;
   auto&rounds=const_cast<retro::Player&>(game.player()).pool(retro::WeaponId::Shotgun);rounds={30,act.reload?2:6};
   for(int i=0;i<act.frames&&window.pump();++i){retro::InputState input{};input.guard=act.aim;input.fire=act.fire&&i==0;input.reload=act.reload&&i==0;
    if(act.turn!=0&&i==0)player.angle+=act.turn;game.update(input,1.f/60);renderer->render(game);
    if(i==act.capture){char file[96];std::snprintf(file,sizeof(file),".build/body/%02d-%s.ppm",shot++,act.name);renderer->saveSceneCapture(file);report<<file<<"\n";}}}}
 renderer->setBodyOrbit(0,0);retro::SoftwareRenderer::setThirdPerson(false);report<<"PASS: rendered\n";return renderer->hardwareActive()?0:36;
}
// Windowed-path repro: walk the Security Office corridors into walls and
// corners for many frames, at a native-sized hidden window, and report any
// frame where Vulkan drops to the software fallback or the frame time spikes.
__declspec(noinline) static int approachTest(){
 retro::Win32Window window(1920,1080,L"Depthworks approach test");if(!window.valid())return 1;ShowWindow(static_cast<HWND>(window.handle()),SW_HIDE);
 auto renderer=std::make_unique<retro::SoftwareRenderer>(1920,1080);if(!renderer->enableHardware(window.handle()))return 36;
 std::ofstream report("approach-test.txt");report<<renderer->hardwareName()<<'\n';
 auto game=commandArguments().find(L"--foundry")?retro::Game::mapInspection({3.5f,4.5f},0,-6,0,false,0,true):retro::Game::prologueInspection(2);bool ok=true;int frame=0;std::filesystem::create_directories(".build/approach");
 struct Leg{float yaw;int frames;bool forward;};
 // Face each corridor wall and walk into it, then back off, then a corner.
 for(auto leg:{Leg{0.f,90,true},Leg{3.14159f,60,true},Leg{1.5708f,120,true},Leg{-1.5708f,120,true},Leg{0.8f,120,true},Leg{2.4f,120,true},Leg{0.f,30,false}}){
  for(int i=0;i<leg.frames&&window.pump();++i,++frame){
   retro::InputState input{};input.forward=leg.forward;input.mouseDx=std::sin(frame*.21f)*6.f;input.mouseDy=std::cos(frame*.17f)*2.f;
   auto&player=const_cast<retro::Player&>(game.player());if(i==0)player.angle=leg.yaw;
   game.update(input,1.f/60);renderer->render(game);
   if(!renderer->hardwareActive()){report<<"frame "<<frame<<": "<<renderer->hardwareName()<<" at "<<player.pos.x<<','<<player.pos.y<<" yaw "<<player.angle<<'\n';ok=false;break;}
   if(frame%15==0)renderer->saveSceneCapture((".build/approach/frame-"+std::to_string(frame)+".ppm").c_str());
   if(frame%30==0)report<<"frame "<<frame<<" pos "<<player.pos.x<<','<<player.pos.y<<" yaw "<<player.angle<<" frame_ms "<<renderer->frameStages()[0]+renderer->frameStages()[1]<<'\n';
  }
  if(!ok)break;
 }
 report<<(ok?"PASS":"FAIL")<<": Vulkan survives walking into Security Office walls\n";return ok?0:21;
}
__declspec(noinline) static int ashfallPerformance(bool yardOnly=false,bool sustained=false,bool cpuActors=false,bool uncachedAi=false,bool fullRateAi=false,bool deepProfile=false){
 using Clock=std::chrono::steady_clock;auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
 retro::Win32Window window(retro::DisplayWidth,retro::DisplayHeight,L"Depthworks Ashfall frame profile");if(!window.valid())return 1;ShowWindow(static_cast<HWND>(window.handle()),SW_HIDE);
 auto renderer=std::make_unique<retro::SoftwareRenderer>(retro::DisplayWidth,retro::DisplayHeight);if(!renderer->enableHardware(window.handle()))return 36;
 renderer->setGpuActorPreparation(!cpuActors);
 renderer->setPanelCaching(commandArguments().find(L"--uncached-panels")==nullptr);
 renderer->setActorEmitCaching(commandArguments().find(L"--uncached-actor-emit")==nullptr);
 const int measured=sustained?3600:240;
 retro::AudioEngine audio(sustained);std::ofstream report("ashfall-performance.txt"),csv("ashfall-performance.csv");
 report<<renderer->hardwareName()<<" / native window / "<<retro::DisplayWidth<<'x'<<retro::DisplayHeight<<" / 30 simulated warmup + "<<measured<<" measured frames\nCPU wall timings, including native window presentation; not GPU timestamps.\n";
 if(sustained)report<<"Sustained lab: 60 simulated seconds; extended player health; live muted device mixer; deep instrumentation "<<(deepProfile?"enabled":"disabled")<<". Device="<<audio.available()<<'\n';
 csv<<"scene,frame,total_ms,simulation_ms,audio_ms,scene_ms,submit_ms,present_ms,health";for(auto name:retro::perf::names)csv<<","<<name;csv<<",static_builds,atlas_images,atlas_submissions,atlas_bytes,actor_lighting,actor_mesh,actor_triangle_sample_ms,route_queries,route_hits,terrain_queries,terrain_hits,cpu_growth_frames,gpu_buffer_growths,minimap_queries,minimap_rebuilds,state_queries,state_hint_hits\n";
 struct Case{const char*name;int kind;};
 for(auto test:{Case{"exclusion-arrival",0},Case{"exclusion-yard",2},Case{"exclusion-lure",1},Case{"ashfall-terrain",-1},Case{"campaign-receiving",-2},Case{"campaign-reactor",-3}}){
  if((yardOnly||sustained)&&test.kind!=2)continue;auto start=Clock::now();auto game=test.kind>=0?retro::Game::exclusionInspection(sustained?12:test.kind):test.kind==-1?retro::Game(retro::WorldId::Ashfall):test.kind==-2?retro::Game::mapInspection({1.4f,20},0,0,14,false,-25,false):retro::Game::mapInspection({18,17},retro::kPi*.5f,0,3,false,-9,false);
  game.setAiQueryCaching(!uncachedAi);
  game.setAiDecisionScheduling(!fullRateAi);
  game.setNavAuthority(commandArguments().find(L"--lattice-walk-probes")==nullptr);
  report<<test.name<<" construction_ms="<<ms(start,Clock::now())<<" ai_query_cache="<<!uncachedAi<<" nav_authority="<<(commandArguments().find(L"--lattice-walk-probes")==nullptr)<<'\n';std::array<std::vector<double>,6> samples;
  for(int frame=-30;frame<measured&&window.pump();++frame){retro::InputState input{};input.mouseDx=11;input.mouseDy=std::sin(frame*.13f)*1.7f;
   if(frame==0){retro::CollisionQueryBatch::resetStatistics();retro::ai::DecisionClock::resetStatistics();retro::ai::WalkQueryCache::resetStatistics();retro::TerrainSurfaceCache::resetStatistics();retro::ai::StateLookupHints::resetStatistics();retro::MinimapCache::resetStatistics();retro::perf::cpuGrowthFrames=retro::perf::gpuBufferGrowths=0;}
   retro::perf::enabled=!sustained||deepProfile;retro::perf::costs.fill(0);retro::perf::actorCosts.fill(0);retro::perf::actorTriangleCounter=0;auto a=Clock::now();game.update(input,1.f/60);auto b=Clock::now();audio.update(game,!sustained);auto c=Clock::now();renderer->render(game);auto d=Clock::now();auto stages=renderer->frameStages();
   if(frame<0){if(frame==-30)report<<"first_frame_ms="<<ms(a,d)<<'\n';continue;}
   std::array<double,6> values={ms(a,d),ms(a,b),ms(b,c),stages[0],stages[1],stages[2]};
   csv<<test.name<<','<<frame;for(auto value:values)csv<<','<<value;csv<<','<<game.player().health;for(auto value:retro::perf::costs)csv<<','<<value;auto uploads=renderer->atlasUploadStatistics();auto terrain=retro::TerrainSurfaceCache::statistics();auto minimap=retro::MinimapCache::statistics();csv<<','<<renderer->staticGeometryBuilds()<<','<<uploads[0]<<','<<uploads[1]<<','<<uploads[3]<<','<<retro::perf::actorCosts[0]<<','<<retro::perf::actorCosts[1]<<','<<retro::perf::actorCosts[2]<<','<<retro::ai::WalkQueryCache::statistics.queries<<','<<retro::ai::WalkQueryCache::statistics.hits<<','<<terrain.queries<<','<<terrain.hits<<','<<retro::perf::cpuGrowthFrames<<','<<retro::perf::gpuBufferGrowths<<','<<minimap.queries<<','<<minimap.rebuilds<<','<<retro::ai::StateLookupHints::statistics.queries<<','<<retro::ai::StateLookupHints::statistics.hits<<'\n';
   for(size_t i=0;i<values.size();++i)samples[i].push_back(values[i]);
  }
  const char* names[]={"total","simulation","audio","scene","submit","present"};
  for(size_t i=0;i<samples.size();++i){auto&v=samples[i];if(v.size()!=size_t(measured))return 1;std::sort(v.begin(),v.end());report<<names[i]<<" avg/p50/p95/p99/max_ms="<<std::accumulate(v.begin(),v.end(),0.)/v.size()<<'/'<<v[v.size()/2]<<'/'<<v[v.size()*95/100]<<'/'<<v[v.size()*99/100]<<'/'<<v.back()<<'\n';}
  auto queryStats=retro::CollisionQueryBatch::statistics();report<<"ai_queries="<<queryStats.queries<<" hits="<<queryStats.hits<<'\n';
  auto routeStats=retro::ai::WalkQueryCache::statistics;report<<"route_queries="<<routeStats.queries<<" hits="<<routeStats.hits<<" invalidations="<<routeStats.invalidations<<'\n';
  auto terrainStats=retro::TerrainSurfaceCache::statistics();report<<"terrain_queries="<<terrainStats.queries<<" hits="<<terrainStats.hits<<" cpu_growth_frames="<<retro::perf::cpuGrowthFrames<<" gpu_buffer_growths="<<retro::perf::gpuBufferGrowths<<'\n';
  auto stateStats=retro::ai::StateLookupHints::statistics;report<<"state_queries="<<stateStats.queries<<" hint_hits="<<stateStats.hits<<'\n';
  auto minimapStats=retro::MinimapCache::statistics();report<<"minimap_queries="<<minimapStats.queries<<" rebuilds="<<minimapStats.rebuilds<<'\n';
  for(int lane=0;lane<2;++lane){auto stats=retro::ai::DecisionClock::statistics[size_t(lane)];report<<(lane?"planning":"sensing")<<" polls="<<stats.polls<<" runs="<<stats.runs<<" wakes="<<stats.wakes<<'\n';}
  report<<"final_health="<<game.player().health<<"\n\n";report.flush();csv.flush();
 }
 return 0;
}
// --perf-profile=FILE: where a frame goes when the AI is awake. One scene per
// line, "name level x y feet yaw(deg) pitch frames [options]" (x y "start start"
// for the map's player start; feet "-" for the floor), run with the real campaign: N frames of
// Game::update(input,1/60), the muted mixer and a real render (presented to
// a hidden window, as the game does), each timed with QueryPerformanceCounter
// (steady_clock), plus every perf:: section and query
// counter for that frame. Options, in any order after frames:
//   clear              remove the chunk's own creatures first
//   spawn KIND N       add N creatures (huntsman wasp brute warden mutant snatcher
//                      chimera, or 0-6) on the floor under the player (within a
//                      storey of his feet), `far` metres off
//   far D              their minimum distance from the player (default 6)
//   wake               every creature hunts the player for the whole run (as a
//                      heard shot wakes it, refreshed each frame) and every guard
//                      hostile to him in a resident chunk is told where he is
//                      (at the start and every two seconds)
//   creatures          as wake, creatures only
//   caution            the guard squads of this chunk on Caution first
//   set a,b,c          switch these states on first
//   warm N             unmeasured frames first (default 30)
//   walk               hold forward (area crossings: stutter at a seam)
//   scale P            internal render scale as a percentage (same steps as VIDEO)
//   still              no mouse sweep (default: the Ashfall profile's sweep)
//   open               every door in every chunk swung open first (--map-shots' open views)
// God mode keeps the player standing, so the AI never stops on a death.
// Switches: --perf-software (the CPU rasteriser; default Vulkan),
// --perf-settings=FILE (apply saved settings before any scene scale override),
// --perf-norender, --perf-bare (no section timers: the update/render totals
// alone, to measure what the timers cost), --perf-leaf (time fits, support
// and structure sweeps too; costly at their call rates), --perf-out=PREFIX
// (default perf-profile: PREFIX.txt summary, PREFIX.csv one row per frame),
// --perf-offscreen (no window: Vulkan reads each frame back instead of presenting).
// --perf-profile-census writes perf-census.txt: every campaign map's
// creatures, guards and the collision lists its queries walk.
__declspec(noinline) static int perfProfile(const wchar_t* listArgument){
 using Clock=std::chrono::steady_clock;auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
 const auto& args=commandArguments();
 std::filesystem::path listPath(listArgument);std::ifstream list{listPath};
 std::string prefix="perf-profile";if(auto out=args.find(L"--perf-out="))prefix=std::filesystem::path(out+11).string();
 // The summary must not overwrite the scene list it is reading.
 std::error_code same;if(std::filesystem::equivalent(listPath,prefix+".txt",same)||std::filesystem::equivalent(listPath,prefix+".csv",same))return 21;
 std::ofstream report(prefix+".txt"),csv(prefix+".csv");
 if(!list){report<<"ERROR: cannot open scene list "<<listPath.string()<<'\n';return 21;}
 const bool bare=args.find(L"--perf-bare")!=nullptr,render=args.find(L"--perf-norender")==nullptr,software=args.find(L"--perf-software")!=nullptr;
 retro::perf::leafTimers=args.find(L"--perf-leaf")!=nullptr;
 retro::GpuRenderer::playPace=true;retro::MinimapCache::sliced=true;   // as in play. Without it the map was drawn whole in one frame, which nobody playing ever sees
 // The game's own present path: a (hidden) window of the game's size that
 // Vulkan presents to, or that the software frame is blitted into.
 // --perf-offscreen renders without a window (Vulkan reads the frame back).
 const bool offscreen=args.find(L"--perf-offscreen")!=nullptr;
 std::unique_ptr<retro::Win32Window> window;std::unique_ptr<retro::SoftwareRenderer> renderer;
 if(render){
  if(!offscreen){window=std::make_unique<retro::Win32Window>(retro::DisplayWidth,retro::DisplayHeight,L"Depthworks perf profile");if(!window->valid())return 1;ShowWindow(static_cast<HWND>(window->handle()),SW_HIDE);
   // The default window is tiny, which flatters the graphics card. Time it at the size people actually play.
   if(auto size=args.find(L"--perf-window=")){int w=0,h=0;if(std::swscanf(size+14,L"%dx%d",&w,&h)==2)SetWindowPos(static_cast<HWND>(window->handle()),nullptr,0,0,w,h,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);}}
  renderer=std::make_unique<retro::SoftwareRenderer>(retro::DisplayWidth,retro::DisplayHeight);
  if(!software&&!renderer->enableHardware(window?window->handle():nullptr))report<<"Vulkan unavailable ("<<renderer->hardwareName()<<"); software rasteriser\n";}
 retro::AudioEngine audio(false);
 // Report the actual presentation size, independent of the HUD canvas.
 RECT output{0,0,retro::DisplayWidth,retro::DisplayHeight};
 if(window&&!GetClientRect(static_cast<HWND>(window->handle()),&output)){
  report<<"ERROR: cannot query presentation dimensions\n";return 21;
 }
 report<<"Scene list: "<<listPath.string()<<"\nRenderer: "<<(!render?"none":renderer->hardwareActive()?renderer->hardwareName():std::string("software rasteriser"))<<" at "<<(output.right-output.left)<<'x'<<(output.bottom-output.top)<<(!render?"":offscreen?", offscreen (frame read back)":", hidden window present")
       <<"\nSection timers: "<<(bare?"off (--perf-bare)":retro::perf::leafTimers?"on, leaf queries timed too":"on (fits/support/structure counted, not timed)")<<"\nDt 1/60 per update; times are CPU wall ms per frame (QueryPerformanceCounter).\n"
       <<"Nesting: friendly holds civilians, guard_mind, guard_threat, locker_witness, guard_schedule, walk, stacked_waypoint (guards); mechanisms holds civilians; enemies holds enemy_* and stacked_waypoint (creatures);\n"
       <<"         guard_mind holds guard_threat, locker_witness, guard_schedule; guard_schedule holds intent, route, graph_*, walk, room, post; enemy_stacked holds stacked_waypoint;\n         streaming holds chunk_needed; door_requests sits in enemies (aware door-openers) and friendly (moving guards).\n\n";
 report.flush();
 const char* kindNames[]={"huntsman","wasp","brute","warden","mutant","snatcher","chimera"};
 auto kindOf=[&](const std::string& word)->int{for(int i=0;i<7;++i)if(word==kindNames[i])return i;if(word.size()==1&&word[0]>='0'&&word[0]<='6')return word[0]-'0';return -1;};
 // Per-frame columns: frame totals, every section, every counter, each creature kind's ms and runs.
 std::vector<std::string> columns={"frame_ms","update_ms","audio_ms","render_ms","render_scene_ms","render_submit_ms","render_present_ms"};
 const size_t sectionBase=columns.size();for(auto name:retro::perf::names)columns.push_back(name);
 const size_t counterBase=columns.size();for(auto name:retro::perf::counterNames)columns.push_back(name);
 columns.push_back("state_lookups");columns.push_back("walk_cache_queries");columns.push_back("walk_cache_hits");
 const size_t kindBase=columns.size();for(auto name:kindNames){columns.push_back(std::string(name)+"_ms");columns.push_back(std::string(name)+"_runs");}
 // The same queries made while rendering (light rays, actor lighting, the HUD's state reads).
 const size_t renderBase=columns.size();for(auto name:retro::perf::counterNames)columns.push_back(std::string("render_")+name);columns.push_back("render_state_lookups");
 // The optional pulse trace measures only application response. The
 // CPU returns from presentation before the physical display scans out.
 const bool inputTrace=args.find(L"--perf-input")!=nullptr;
 std::ofstream response;
 if(inputTrace){
  if(!window||!render){report<<"ERROR: --perf-input requires a presenting window.\n";return 21;}
  response.open(prefix+"-input.csv");
  if(!response){report<<"ERROR: cannot create the input trace.\n";return 21;}
  response<<"scene,frame,dx,yaw_delta,update_ms,submit_return_ms,vulkan_present,thread_cpu_ms,process_page_faults,private_mib\n";
 }
 // Diagnostic samples bracket the existing clock interval. Windows
 // thread times are coarse and page faults include soft faults. Neither
 // alone proves disk I/O or a stall in a specific simulation subsystem.
 struct InputCounters{unsigned long long cpu=0;DWORD faults=0;size_t bytes=0;bool valid=false;};
 auto inputCounters=[]{
  FILETIME created{},exited{},kernel{},user{};
  PROCESS_MEMORY_COUNTERS_EX mem{};mem.cb=sizeof(mem);
  if(!GetThreadTimes(GetCurrentThread(),&created,&exited,&kernel,&user)||
     !GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem)))return InputCounters{};
  auto ticks=[](FILETIME t){return (static_cast<unsigned long long>(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
  return InputCounters{ticks(kernel)+ticks(user),mem.PageFaultCount,mem.PrivateUsage,true};
 };
 // Sections the renderer owns; the rest belong to Game::update.
 auto renderSection=[](size_t cost){using namespace retro::perf;for(Cost c:{Scene,Actor,Prop,Skin,Sky,ViewModel,PoseWait,RenderSetup,FenceWait,Overlay,GpuAllocation,GpuRecord,GpuWait,GpuReadback,GpuShadows,GpuScene,GpuOcclusion,GpuShafts,GpuExposure,GpuCompose,GpuTaa,GpuComposite})if(cost==size_t(c))return true;return false;};
 csv<<"scene,frame";for(const auto&c:columns)csv<<','<<c;csv<<'\n';
 std::string line;int scenes=0;
 while(std::getline(list,line)){
  if(line.empty()||line[0]=='#')continue;
  std::istringstream fields(line);std::string name,xText,yText,feetText;int level=0,frames=0;float yaw=0,pitch=0;
  if(!(fields>>name>>level>>xText>>yText>>feetText>>yaw>>pitch>>frames)){report<<"SKIP malformed line: "<<line<<"\n\n";continue;}
  // "start start -" stands at the map's own player start.
  const float x=xText=="start"?std::nanf(""):std::stof(xText),y=yText=="start"?std::nanf(""):std::stof(yText),feet=feetText=="-"?-999.f:std::stof(feetText);
  bool clear=false,wake=false,guards=false,caution=false,still=false,open=false,shove=false,walk=false;int propCount=0,scalePercent=-1;int warm=30;float distance=6;std::vector<std::pair<int,int>> spawns;std::vector<std::string> states;std::string word;
  while(fields>>word){
   if(word=="clear")clear=true;else if(word=="wake"){wake=true;guards=true;}else if(word=="creatures")wake=true;else if(word=="caution")caution=true;else if(word=="still")still=true;else if(word=="walk")walk=true;else if(word=="open")open=true;
   else if(word=="props")fields>>propCount;else if(word=="shove")shove=true;
   else if(word=="scale")fields>>scalePercent;else if(word=="warm")fields>>warm;else if(word=="far")fields>>distance;
   else if(word=="spawn"){std::string kind;int count=0;fields>>kind>>count;int k=kindOf(kind);if(k<0){report<<"SKIP unknown creature kind "<<kind<<'\n';continue;}spawns.push_back({k,count});}
   else if(word=="set"){std::string names;fields>>names;std::istringstream each(names);std::string state;while(std::getline(each,state,','))states.push_back(state);}
   else report<<"note: ignored option "<<word<<'\n';
  }
  // Allow the same custom-pack camera used by --zone-shots to run through
  // the regular window, simulation and presentation path. Explicit XY and
  // a ground-relative start keep the two camera setups comparable.
  const auto pack=args.find(L"--zone-pack=");
  if(pack){
   if(!std::filesystem::is_regular_file(pack+12)||!std::isfinite(x)||!std::isfinite(y)||feetText!="-"||open){
    report<<"ERROR: --zone-pack needs a readable pack, numeric x y, ground height (-) and authored doors.\n";
    return 21;
   }
   retro::Game::s_zoneInspectionPack=pack+12;
  }
  auto built=Clock::now();
  auto scene=pack?retro::Game::zoneInspection(level,{x,y},yaw,pitch):retro::Game::perfScene(level,{x,y},feet,yaw,pitch,open);
  if(pack&&scene.level()!=level){report<<"ERROR: zone loaded a different level.\n";return 21;}
  double buildMs=ms(built,Clock::now());
  if(auto settingsArg=args.find(L"--perf-settings=")){
   const auto* settings=settingsArg+16;
   if(!std::filesystem::is_regular_file(settings)){report<<"ERROR: cannot open benchmark settings file\n";return 21;}
   scene.loadSettings(settings);
  }
  if(scalePercent>=0)scene.setRenderScale(scalePercent/100.f);
  for(const auto&state:states)scene.setState(retro::stateId(state));
  if(caution)for(size_t i=0;i<scene.npcActors().size();++i)if(scene.npcActors()[i].level==scene.level())scene.startGuardCaution(i);
  if(clear)scene.perfClearCreatures();
  std::string placed;if(propCount)placed=" props "+std::to_string(scene.perfSpawnProps(propCount))+"/"+std::to_string(propCount);for(auto [kind,count]:spawns){int n=scene.perfSpawn(retro::CreatureKind(kind),count,distance);placed+=" "+std::string(kindNames[kind])+" "+std::to_string(n)+"/"+std::to_string(count);}
  report<<"== "<<name<<" ("<<int(std::lround(scene.renderScale()*100))<<"% scale, GPU post "<<(scene.settings().postEffects?"on":"off")<<"): level "<<level<<" at ("<<scene.player().pos.x<<", "<<scene.player().pos.y<<") feet "<<scene.player().z<<", yaw "<<yaw<<", pitch "<<pitch<<"; "<<frames<<" measured frames after "<<warm<<" warm-up"
        <<(wake?guards?"; wake: creatures and guards":"; wake: creatures":"; no wake")<<(placed.empty()?"":"; spawned"+placed)<<"\n   scene build "<<buildMs<<" ms\n   at start: "<<scene.perfPopulation()<<'\n';
  std::vector<std::vector<double>> samples(columns.size());double firstFrame=0;std::uint64_t lastBuilds=0;std::array<size_t,4> lastResidency{};
  for(int frame=-warm;frame<frames;++frame){
   retro::InputState input{};input.forward=walk;
   if(!still){input.mouseDx=11;input.mouseDy=std::sin(frame*.13f)*1.7f;}
   if(inputTrace){input.mouseDx=((frame+warm)%2)?-11.f:11.f;input.mouseDy=0;}
   if(wake)scene.perfWake(guards&&((frame+warm)%120==0));
   scene.perfHold();if(shove&&(frame+warm)%120==0)scene.perfShoveProps();
   retro::perf::resetFrame();retro::perf::enabled=!bare;
   retro::ai::StateLookupHints::resetStatistics();retro::ai::WalkQueryCache::resetStatistics();
   if(window)window->pump();
   const auto cpuBefore=inputTrace&&frame>=0?inputCounters():InputCounters{};
   const float beforeYaw=inputTrace?scene.player().angle:0.f;
   auto a=Clock::now();scene.update(input,1.f/60);auto b=Clock::now();
   const auto updateCounts=retro::perf::counts;const auto updateLookups=retro::ai::StateLookupHints::statistics.queries;
   audio.update(scene,false);auto c=Clock::now();
   if(render){renderer->render(scene);if(window&&!renderer->hardwarePresentsWindow())window->present(renderer->pixels(),renderer->width(),renderer->height());}auto d=Clock::now();
   const auto cpuAfter=inputTrace&&frame>=0?inputCounters():InputCounters{};
   retro::perf::enabled=false;
   if(render){const auto bake=renderer->takeBakeWorst();const auto res=renderer->libraryResidency();const auto builds=renderer->staticGeometryBuilds();
    if(frame>=0&&ms(a,d)>30){report<<"   SPIKE frame "<<frame<<": "<<ms(a,d)<<" ms on level "<<scene.level()<<" | worst bake main/far/fixtures "<<bake[0]<<'/'<<bake[1]<<'/'<<bake[2]<<" | builds +"<<builds-lastBuilds<<" | meshes +"<<res[0]-lastResidency[0]<<" textures +"<<res[2]-lastResidency[2]<<" | resident";for(int l=0;l<scene.chunkCount();++l)if(scene.chunkResident(l))report<<' '<<l;report<<'\n';}
    lastBuilds=builds;lastResidency=res;}
   if(frame==-warm)firstFrame=ms(a,d);
   if(frame<0)continue;
   if(inputTrace){
    const float delta=std::remainder(scene.player().angle-beforeYaw,6.28318530718f);
    response<<name<<','<<frame<<','<<input.mouseDx<<','<<delta<<','<<ms(a,b)<<','<<ms(a,d)<<','<<renderer->hardwarePresentsWindow();
    if(cpuBefore.valid&&cpuAfter.valid)
     response<<','<<double(cpuAfter.cpu-cpuBefore.cpu)/10000.<<','<<(cpuAfter.faults-cpuBefore.faults)<<','<<cpuAfter.bytes/(1024.*1024.);
    else response<<",,,";
    response<<'\n';
    if(!response||!std::isfinite(delta)||delta*input.mouseDx<=0){
     report<<"ERROR: input pulse did not turn the camera on frame "<<frame<<" in "<<name<<"\n";
     return 21;
    }
   }
   std::vector<double> row(columns.size());auto stages=render?renderer->frameStages():std::array<double,3>{};
   row[0]=ms(a,d);row[1]=ms(a,b);row[2]=ms(b,c);row[3]=ms(c,d);row[4]=stages[0];row[5]=stages[1];row[6]=stages[2];
   for(size_t i=0;i<retro::perf::Count;++i)row[sectionBase+i]=retro::perf::costs[i];
   for(size_t i=0;i<retro::perf::CounterCount;++i){row[counterBase+i]=double(updateCounts[i]);row[renderBase+i]=double(retro::perf::counts[i]-updateCounts[i]);}
   row[counterBase+retro::perf::CounterCount]=double(updateLookups);row[renderBase+retro::perf::CounterCount]=double(retro::ai::StateLookupHints::statistics.queries-updateLookups);
   row[counterBase+retro::perf::CounterCount+1]=double(retro::ai::WalkQueryCache::statistics.queries);row[counterBase+retro::perf::CounterCount+2]=double(retro::ai::WalkQueryCache::statistics.hits);
   for(size_t k=0;k<7;++k){row[kindBase+2*k]=retro::perf::creatureCosts[k];row[kindBase+2*k+1]=retro::perf::creatureRuns[k];}
   csv<<name<<','<<frame;for(auto value:row)csv<<','<<value;csv<<'\n';
   for(size_t i=0;i<row.size();++i)samples[i].push_back(row[i]);
  }
  // With a swapchain the CPU buffer only contains the HUD. Capture one
  // unsampled presentation of the final simulation state so the queue
  // wait for the screenshot cannot affect the measured frame distribution.
  if(render&&args.find(L"--perf-shot")!=nullptr){
   std::vector<std::uint32_t> presented;
   int width=renderer->width(),height=renderer->height();
   const bool grab=window&&renderer->hardwarePresentsWindow();
   if(grab){
    window->pump();renderer->grabPresented(&presented);renderer->render(scene);
    renderer->grabPresented(nullptr);
    RECT bounds{};GetClientRect(static_cast<HWND>(window->handle()),&bounds);
    width=int(bounds.right);height=int(bounds.bottom);
   }
   const auto* pixels=grab?presented.data():renderer->pixels();
   if(width<=0||height<=0||!pixels||(grab&&presented.size()!=size_t(width)*size_t(height))){
    report<<"ERROR: capture dimensions do not match the output surface.\n";return 21;
   }
   std::ofstream shot(prefix+"-"+name+".ppm",std::ios::binary);
   shot<<"P6\n"<<width<<' '<<height<<"\n255\n";
   for(size_t i=0;i<size_t(width)*size_t(height);++i){const auto p=pixels[i];const char rgb[]={char(p>>16),char(p>>8),char(p)};shot.write(rgb,3);}
   if(!shot){report<<"ERROR: frame capture write failed.\n";return 21;}
  }
  report<<"   ended on level "<<scene.level()<<" at ("<<scene.player().pos.x<<", "<<scene.player().pos.y<<")\n";
  report<<"   at end:   "<<scene.perfPopulation()<<"\n   first frame "<<firstFrame<<" ms; player health held "<<scene.player().health<<'\n';
  if(frames<=0){report<<'\n';continue;}
  struct Stat{double mean,p50,p95,p99,max;};
  auto stat=[](std::vector<double> v){std::sort(v.begin(),v.end());double sum=std::accumulate(v.begin(),v.end(),0.);auto at=[&](double q){return v[std::min(v.size()-1,size_t(q*double(v.size())))];};return Stat{sum/double(v.size()),at(.5),at(.95),at(.99),v.back()};};
  char buffer[256];
  auto print=[&](const char* label,const Stat& s,const char* unit="ms"){std::snprintf(buffer,sizeof buffer,"   %-24s %9.3f %9.3f %9.3f %9.3f %9.3f %s\n",label,s.mean,s.p50,s.p95,s.p99,s.max,unit);report<<buffer;};
  report<<"                            mean       p50       p95       p99       max\n";
  for(size_t i=0;i<sectionBase;++i)print(columns[i].c_str(),stat(samples[i]));
  // Spikes: frames whose update alone misses a 60 Hz frame.
  int over=0,overHalf=0;for(double v:samples[1]){over+=v>16.667;overHalf+=v>8.333;}
  report<<"   update over 16.7 ms: "<<over<<" frames; over 8.3 ms: "<<overHalf<<" frames of "<<frames<<'\n';
  if(!bare){
   report<<"   sections (ms per frame), by mean:\n";std::vector<std::pair<double,size_t>> order;
   for(size_t i=0;i<retro::perf::Count;++i){auto s=stat(samples[sectionBase+i]);if(s.max>0)order.push_back({s.mean,i});}
   std::sort(order.rbegin(),order.rend());for(auto [mean,i]:order)print((std::string(retro::perf::names[i])+(renderSection(i)?" (render)":"")).c_str(),stat(samples[sectionBase+i]));
   report<<"   creature kinds (whole updateEnemies body per creature):\n";
   for(size_t k=0;k<7;++k){auto runs=stat(samples[kindBase+2*k+1]);if(runs.max<=0)continue;auto cost=stat(samples[kindBase+2*k]);
    std::snprintf(buffer,sizeof buffer,"   %-24s %9.3f %9.3f %9.3f %9.3f %9.3f ms; %.2f updates/frame, %.4f ms per update\n",kindNames[k],cost.mean,cost.p50,cost.p95,cost.p99,cost.max,runs.mean,runs.mean>0?cost.mean/runs.mean:0.);report<<buffer;}
  }
  report<<"   calls per frame in Game::update (mean / p95 / max; counted even with --perf-bare):\n";
  for(size_t i=counterBase;i<kindBase;++i){auto s=stat(samples[i]);if(s.max<=0)continue;std::snprintf(buffer,sizeof buffer,"   %-24s %12.1f %12.0f %12.0f\n",columns[i].c_str(),s.mean,s.p95,s.max);report<<buffer;}
  report<<"   calls per frame while rendering:\n";
  for(size_t i=renderBase;i<columns.size();++i){auto s=stat(samples[i]);if(s.max<=0)continue;std::snprintf(buffer,sizeof buffer,"   %-24s %12.1f %12.0f %12.0f\n",columns[i].c_str(),s.mean,s.p95,s.max);report<<buffer;}
  // The worst frames and what filled them.
  std::vector<std::pair<double,size_t>> worst;for(size_t f=0;f<samples[1].size();++f)worst.push_back({samples[1][f],f});std::sort(worst.rbegin(),worst.rend());
  report<<"   worst updates:\n";
  for(size_t w=0;w<std::min<size_t>(5,worst.size());++w){size_t f=worst[w].second;std::snprintf(buffer,sizeof buffer,"   frame %4zu update %8.3f ms:",f,worst[w].first);report<<buffer;
   if(!bare){std::vector<std::pair<double,size_t>> top;for(size_t i=0;i<retro::perf::Count;++i)if(!renderSection(i))top.push_back({samples[sectionBase+i][f],i});std::sort(top.rbegin(),top.rend());
    for(size_t t=0;t<6&&t<top.size()&&top[t].first>0;++t){std::snprintf(buffer,sizeof buffer," %s %.2f",retro::perf::names[top[t].second],top[t].first);report<<buffer;}}
   for(auto counter:{retro::perf::FloodFills,retro::perf::FloodNoRoute,retro::perf::StackedCalls,retro::perf::StackedNoRoute,retro::perf::Navigable,retro::perf::FitsCalls,retro::perf::RayClearSteps}){std::snprintf(buffer,sizeof buffer," | %s %.0f",retro::perf::counterNames[counter],samples[counterBase+counter][f]);report<<buffer;}
   report<<'\n';}
  report<<'\n';report.flush();csv.flush();++scenes;
 }
 report<<scenes<<" scenes profiled\n";return scenes>0?0:21;
}
static int cableWindowPerformance(){
 retro::Win32Window window(retro::DisplayWidth,retro::DisplayHeight,L"RawMetal Map 6 Frame Test");
 if(!window.valid())return 1;
 auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(retro::DisplayWidth,retro::DisplayHeight);auto& renderer=*rendererStorage;
 if(!renderer.enableHardware(window.handle()))return 36;
 auto game=retro::Game::mapInspection({13.f,6.8f},retro::kPi*.5f,-8.f,6,false,-9.f,false);
 for(int i=0;i<30&&window.pump();++i){game.update({},1.f/60.f);renderer.render(game);}
 std::vector<double> frames;frames.reserve(120);
 for(int i=0;i<120&&window.pump();++i){retro::InputState look{};look.mouseDx=2.f;look.mouseDy=std::sin(i*.13f);
  game.update(look,1.f/60.f);auto start=std::chrono::steady_clock::now();renderer.render(game);
  frames.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
 if(frames.empty())return 1;std::sort(frames.begin(),frames.end());
 std::ofstream report("diagnostics/pixel-compare/cable-vaults-layout-pass/cable-window-performance.txt");
 report<<renderer.hardwareName()<<" / native window / "<<retro::DisplayWidth<<'x'<<retro::DisplayHeight<<" / async presentation\n"
       <<"Map 6 active sump sweep, 30 warmup + "<<frames.size()<<" measured frames\n"
       <<"CPU frame submission avg/p50/p95/max: "
       <<std::accumulate(frames.begin(),frames.end(),0.0)/frames.size()<<" / "<<frames[frames.size()/2]<<" / "<<frames[frames.size()*95/100]<<" / "<<frames.back()<<" ms\n"
       <<"This times the real windowed submission path; the offscreen readback benchmark is reported separately.\n";
 return 0;
}
__declspec(noinline) static int freightInspection(int W,int H){
 auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;
 std::filesystem::create_directories("diagnostics/freight-district");
 std::ofstream("diagnostics/freight-district/model-report.txt")<<renderer->modelReport();
 for(int level=10;level<retro::FreightDistrictEnd;++level){
  const auto& chunk=retro::CampaignChunks[level];
  auto scene=retro::Game::mapInspection(chunk.playerStart,retro::kPi*.5f,-8,level,true,chunk.spawnHeight,true);
  renderer->render(scene);std::ofstream frame("diagnostics/freight-district/map-"+std::to_string(level)+".ppm",std::ios::binary);
  frame<<"P6\n"<<W<<' '<<H<<"\n255\n";
  for(int i=0;i<W*H;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}
 }
 return 0;
}
__declspec(noinline) static int freightDetailInspection(int W,int H){
 auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;
 std::filesystem::create_directories("diagnostics/freight-details");
 struct View{const char* name;int level;retro::Vec2 p;float z,yaw,pitch;};
 const View views[]={
  {"freight-service-corridor",10,{4.4f,3},-12,retro::kPi*.5f,8},
  {"freight-equipment-bay",10,{15,9},-12,.65f,-8},
  {"freight-service-ceiling",10,{3.8f,9.3f},-12,retro::kPi*.5f,100},
  {"receiving-inspection-island",14,{12,10},-25,.65f,-4},
  {"warehouse-vehicle-bay",16,{13.5f,3},-25,1.05f,-8},
  {"warehouse-arrival",16,{12,2},-25,.85f,18},
  {"warehouse-forklift-profile",16,{9.3f,4},-25,.37f,-10},
  {"warehouse-dispatch",16,{10,11},-25,2.1f,-8},
  {"warehouse-wall-services",17,{20.8f,3},-25,retro::kPi*.5f,18},
  {"receiving-van",14,{15,3},-25,.80f,-3},
  {"intake-pallets",15,{10,9},-25,2.55f,-18},
  {"warehouse-cargo",16,{6,3},-25,1.85f,-4},
  {"manifest-office",20,{7,3},-7,1.9f,-18},
  {"manifest-terminal-front",20,{5.5f,5},-7,retro::kPi*.5f,-35},
  {"platform-board",25,{12,4.5f},-25,retro::kPi*.5f,12},
  {"depot-engine",27,{12,7},-25,.55f,4},
  {"inspection-chassis",28,{17,3},-28,retro::kPi*.5f,12},
  {"depot-gantry",29,{20.8f,8},-19,retro::kPi,-90},
  {"warehouse-break-corner",16,{7,16},-25,retro::kPi*.5f,-8},
  {"warehouse-chemical-hold",17,{14,18},-25,0,-6},
  {"manifest-records-bays",20,{12,10},-7,0,-5},
  {"platform-benches",25,{12,8},-25,1.f,-12},
  {"tunnel-service-bypass",30,{9,10},-25,retro::kPi*.5f,-4}
 };
 std::ofstream cacheReport("diagnostics/freight-details/static-cache.txt");cacheReport<<renderer->hardwareName()<<" / repeated fixed-camera screenshots\n";
 for(const auto& view:views){
  auto scene=retro::Game::mapInspection(view.p,view.yaw,view.pitch,view.level,true,view.z,true);
  renderer->render(scene);auto builds=renderer->staticGeometryBuilds();
  renderer->render(scene);renderer->render(scene);
  auto rebuilds=renderer->staticGeometryBuilds()-builds;cacheReport<<view.name<<": static rebuilds "<<rebuilds<<'\n';if(rebuilds)return 35;
  std::ofstream frame(std::string("diagnostics/freight-details/")+view.name+".ppm",std::ios::binary);frame<<"P6\n"<<W<<' '<<H<<"\n255\n";
  for(int i=0;i<W*H;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}
 }
 return 0;
}
__declspec(noinline) static int freightArtInspection(int W,int H){
 auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;
 renderer->setEnvironmentInspection(true);
 struct View{const char* name;int level;retro::Vec2 p;float z,yaw,pitch;};
 const View views[]={
  {"freight-service-corridor",10,{4.4f,3},-12,retro::kPi*.5f,8},
  {"freight-equipment-bay",10,{15,9},-12,.65f,-8},
  {"receiving-inspection-island",14,{12,10},-25,.65f,-4},
  {"freight-service-ceiling",10,{3.8f,9.3f},-12,retro::kPi*.5f,100},
  {"warehouse-vehicle-bay",16,{13.5f,3},-25,1.05f,-8},
  {"warehouse-arrival",16,{12,2},-25,.85f,18},
  {"warehouse-forklift-profile",16,{9.3f,4},-25,.37f,-10},
  {"warehouse-dispatch",16,{10,11},-25,2.1f,-8},
  {"transfer-stair-descent",22,{6.6f,3},-7,1.15f,-25},
  {"sorting-pusher",23,{12,3},-25,retro::kPi*.5f,3},
  {"yard-cradle",24,{4,13},-25,retro::kPi*.5f,10},
  {"warehouse-wall-services",17,{20.8f,3},-25,retro::kPi*.5f,18},
  {"intake-bay",15,{12,9},-25,retro::kPi*.5f,12},
  {"warehouse-canyon",16,{12,3},-25,retro::kPi*.5f,32},
  {"warehouse-aisle",16,{6,3},-25,1.85f,-4},
  {"pit-workshop",28,{12,2},-28,1.25f,18},
  {"pit-chassis",28,{17,3},-28,retro::kPi*.5f,12},
  {"pit-toolbay",28,{20.5f,16},-25,-retro::kPi*.5f,-4},
  {"depot-railhead",27,{12,3},-25,1.0f,-4},
  {"pit-frame",28,{14,4},-25,1.1f,-8},
  {"manifest-wing",20,{7,3},-7,1.9f,-18},
  {"manifest-lookback",20,{4.5f,3},-7,-retro::kPi*.5f,-4},
  {"manifest-canyon-view",20,{4.5f,.65f},-7,-retro::kPi*.5f,-32},
  {"manifest-records",20,{8.5f,9},-7,2.6f,-12},
  {"platform-axis",25,{12,3},-25,retro::kPi*.5f,0},
  {"bore-axis",30,{12,2},-25,retro::kPi*.5f,0},
  {"bore-cables",30,{18.5f,4},-25,1.05f,-8},
  {"junction-signal-bay",31,{5,13.2f},-25,-1.95f,-10},
  {"junction-signal-console",31,{3.25f,11.65f},-25,-retro::kPi*.5f,-15},
  {"legacy-pressure",1,{3.5f,3.5f},0,.8f,-6},
  {"legacy-gantry",2,{7.5f,12.5f},0,.8f,-6},
  {"legacy-reactor",3,{3.5f,3.5f},0,.8f,-6},
  {"legacy-service",4,{6.5f,4},-9,retro::kPi*.5f,-6},
  {"legacy-coolant",5,{12,5},-9,retro::kPi*.5f,-6},
  {"legacy-foundry",0,{3.5f,4.5f},0,.8f,-5},
  {"legacy-cable",6,{13,6.8f},-9,retro::kPi*.5f,-8},
  {"legacy-pump",7,{6.5f,5.5f},-12,retro::kPi*.5f,-6},
  {"legacy-waste",9,{15,6.5f},-12,retro::kPi*.5f,-8}
 };
 for(const auto&v:views){auto scene=retro::Game::mapInspection(v.p,v.yaw,v.pitch,v.level,true,v.z,true);renderer->render(scene);
  std::ofstream frame(std::string(v.name)+".ppm",std::ios::binary);frame<<"P6\n"<<W<<' '<<H<<"\n255\n";
  for(int i=0;i<W*H;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}
}return 0;
}
__declspec(noinline) static int freightActorInspection(int W,int H){
 auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
 for(int age:{1,2200,4200,6300,6800,9700,10600,12500})for(int view=0;view<2;++view){
  auto scene=retro::Game::mapInspection(view?retro::Vec2{12.5f,13}:retro::Vec2{7.6f,9.5f},view?.7f:.69f,view?-15.f:-62.f,13,true,view?-25.f:-19.f,true);
  scene.setState(retro::stateId("receiving_worker_encounter_ms"),1);
  for(int time=0;time<age;time+=10)scene.updateMechanisms(.01f);
  renderer->render(scene);
  std::ofstream out("worker-"+std::to_string(age)+(view?"-close.ppm":"-balcony.ppm"),std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
 }return 0;
}
// Maps 0-2 (Foundry, Pressure Works, Turbine Gantry): five views each.
__declspec(noinline) static int earlyMapsInspection(int W,int H){
     auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/early-maps");
     struct View{const char* name;int level;retro::Vec2 p;float z,yaw,pitch;bool creatures=false;};
     static constexpr std::array<View,17> views{{
      {"foundry-creature",0,{5.5f,4.9f},0,0,-10,true},{"pressure-creature",1,{4.5f,11.5f},0,retro::kPi*.5f,-10,true},
      {"foundry-spawn",0,{3.5f,4.5f},0,0,-4},{"foundry-furnace",0,{7,11.5f},0,0,-6},{"foundry-hall",0,{12.5f,14.5f},0,-retro::kPi*.5f,-4},
      {"foundry-south",0,{4.5f,19},0,0,-4},{"foundry-east",0,{20.5f,12},0,retro::kPi,-4},
      {"pressure-entry",1,{3.5f,3.5f},0,retro::kPi*.5f,-6},{"pressure-pumps",1,{6,12.5f},0,0,-6},{"pressure-east",1,{19,13},0,retro::kPi,-4},
      {"pressure-south",1,{5,20},0,0,-4},{"pressure-north",1,{12,4},0,0,-4},
      {"gantry-entry",2,{3,4},0,0,-6},{"gantry-west",2,{2.5f,12.5f},0,-.2f,-6},{"gantry-core",2,{12.5f,15.5f},0,-retro::kPi*.5f,-6},
      {"gantry-east",2,{20,15.5f},0,retro::kPi,-4},{"gantry-catwalk",2,{8.5f,2.5f},3,retro::kPi*.5f,-14}
     }};
     for(const auto& view:views){
      auto scene=retro::Game::mapInspection(view.p,view.yaw,view.pitch,view.level,false,view.z,!view.creatures);renderer->render(scene);
      std::ofstream frame(std::string(".build/early-maps/")+view.name+".ppm",std::ios::binary);frame<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}
     }
     return 0;
}
__declspec(noinline) static int campaignInspection(int W,int H,bool lockersOnly=false,bool cableLockersOnly=false){
     auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;
     struct View{const char* name;int level;retro::Vec2 p;float z,yaw,pitch;bool openDoors=false;};
     static constexpr std::array<View,26> views{{
      {"cable-entry",6,{5.5f,5.5f},-9,.65f,-5},{"cable-trench",6,{13,6.8f},-9,retro::kPi*.5f,-8},
      {"cable-breaker",6,{17.8f,11},-9,0,-4},{"annex-entry",7,{10,8},-9,-2.35f,-10},
      {"annex-lower",7,{6.5f,5.5f},-12,retro::kPi*.5f,-6},{"annex-upper",7,{18.2f,18.2f},-4,0,-8},
      {"junction-bridge",8,{5,8},-4,.35f,-12},{"waste-deck",9,{8,6.5f},-9,.85f,-12},
      {"waste-press",9,{15,6.5f},-12,retro::kPi*.5f,-8},
      {"waste-compactor",9,{11.f,6.5f},-12,.65f,-8},
      {"annex-support-under",7,{17.2f,6.5f},-12,0,-3},
      {"annex-support-deck",7,{21.5f,6.5f},-4,retro::kPi,0},
      {"junction-support-under",8,{12,7.5f},-9,0,-3},
      {"junction-service-bays",8,{11.f,14.f},-9,.55f,-4},
      {"junction-bridge-lamps",8,{13,7},-4,0,0},
      {"annex-pump-control",7,{10.25f,10.5f},-12,0,-8},
      {"annex-operator-room",7,{20.4f,18.3f},-4,.85f,-10},
      {"junction-distribution",8,{11.3f,9.5f},-9,1.f,-8},
      {"junction-stores",8,{3.8f,6.1f},-9,-retro::kPi*.5f,-10},
      {"junction-utilities",8,{3.1f,18.6f},-9,retro::kPi*.5f,-8,true},
      {"junction-freight",8,{20.5f,3.3f},-4,-retro::kPi*.5f,-8,true},
      {"waste-receiving",9,{8.8f,10.1f},-12,retro::kPi,-30},
      {"waste-safe-press",9,{12,7},-12,.65f,-8},
      {"waste-dispatch",9,{20.2f,19.2f},-12,retro::kPi*.5f,-8},
      {"waste-lockers",9,{4.1f,9.2f},-9,2.5f,-4},
      {"cable-west-lockers",6,{7.1f,20.f},-9,retro::kPi,-4}
     }};
     for(const auto& view:views){
      if(lockersOnly&&std::string_view(view.name)!="waste-lockers")continue;
      if(cableLockersOnly&&std::string_view(view.name)!="cable-west-lockers")continue;
      auto scene=retro::Game::mapInspection(view.p,view.yaw,view.pitch,view.level,view.openDoors,view.z,true);renderer->render(scene);
      std::ofstream frame(std::string(view.name)+".ppm",std::ios::binary);frame<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}
     }return 0;
    }
__declspec(noinline) static int windowPerformance(const wchar_t* commandLine,int W,int H){
        const bool doorsOnly=commandArguments().find(L"--door-performance-window")!=nullptr;
        const bool freightOnly=commandArguments().find(L"--freight-performance-window")!=nullptr;
        const bool servicesOnly=doorsOnly||freightOnly||commandArguments().find(L"--service-performance-window")!=nullptr;
        retro::Win32Window benchWindow(W,H,L"RawMetal Vulkan Performance");if(!benchWindow.valid())return 1;
        auto assetStart=std::chrono::steady_clock::now();
        auto benchRendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& benchRenderer=*benchRendererStorage;
        double assetMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-assetStart).count();
        auto hardwareStart=std::chrono::steady_clock::now();if(!benchRenderer.enableHardware(benchWindow.handle()))return 36;
        double hardwareMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-hardwareStart).count();
        std::ofstream report(doorsOnly?"door-performance-window.txt":freightOnly?"freight-performance-window.txt":servicesOnly?"service-performance-window.txt":"performance-window.txt");
        RECT benchmarkClient{};GetClientRect(static_cast<HWND>(benchWindow.handle()),&benchmarkClient);
        report<<"Presentation: "<<benchmarkClient.right<<"x"<<benchmarkClient.bottom<<" / 30 warmup frames per scene / "<<(doorsOnly?240:120)<<" measured frames\n";
        report<<benchRenderer.hardwareName()<<" / native Win32 swapchain / async present (2 frames in flight)\n";
        report<<"Present mode: IMMEDIATE preferred (uncapped), MAILBOX fallback, FIFO last resort\n\n";
        report<<"Renderer asset construction: "<<assetMs<<" ms; hardware prepare: "<<hardwareMs<<" ms (excluded from warm timing)\n";
        // Same scenes as --performance-test but using the real windowed present path.
        struct Scene{const char* name;retro::Game game;int frames;bool simulate;bool sweep;};
        std::vector<Scene> scenes;
        if(!servicesOnly){
        scenes.push_back({"Foundry turn",retro::Game::mapInspection({3.5f,4.5f},0,0,0,false,0,true),120,false,true});
        scenes.push_back({"Gantry turn",retro::Game::mapInspection({7.5f,12.5f},0,0,2,false,0,true),120,false,true});
        scenes.push_back({"Ashfall terrain + streaming",retro::Game(retro::WorldId::Ashfall),120,true,true});
        scenes.push_back({"Lift entry turn",retro::Game::mapInspection({3.5f,2},retro::kPi*.5f,0,3,false,0,true),120,false,true});
        scenes.push_back({"Hazmat settling",retro::Game::hazmatInspection(3),120,true,false});
        scenes.push_back({"Ascent window",retro::Game::liftInspection(5,3),120,true,false});
        scenes.push_back({"Reactor balcony turn",retro::Game::liftInspection(retro::World::LiftRideComplete,2),120,false,true});
        scenes.push_back({"Reactor active AI",retro::Game::mapInspection({18,17},retro::kPi*.5f,0,3,false,-9,false),120,true,true});
        }
        for(int level=servicesOnly?7:6;level<10;++level){
            const auto& def=retro::chunkDefinition(retro::WorldId::Campaign,level);
            scenes.push_back({nullptr,retro::Game::mapInspection(def.playerStart,.6f,0,level,false,def.spawnHeight,false),120,true,true});
        }
        std::vector<std::string> sceneNames{"Foundry turn","Gantry turn","Ashfall terrain + streaming","Lift entry turn","Hazmat settling","Ascent window","Reactor balcony turn","Reactor active AI","Utility chapter 7","Utility chapter 8","Utility chapter 9","Utility chapter 10"};
        if(servicesOnly)sceneNames={"Pump Annex","Utility Junction","Waste Handling"};
        if(freightOnly){
            scenes.clear();sceneNames.clear();
            for(int level:{13,14,16,20,25,27,28,29}){
                const auto& def=retro::CampaignChunks[level];
                scenes.push_back({nullptr,retro::Game::mapInspection(def.playerStart,.6f,-8,level,true,def.spawnHeight,false),120,true,true});
                sceneNames.push_back(retro::CampaignMapNames[level]);
            }
        }
        if(doorsOnly){
            scenes.clear();sceneNames.clear();
            for(int level:{0,2,6,7,8,9}){
                auto world=std::make_unique<retro::World>(level);if(world->doors().empty())continue;const auto& door=world->doors().front();
                const retro::Vec2 normal=door.normal(),camera=door.centre()+normal*2.f;
                scenes.push_back({nullptr,retro::Game::mapInspection(camera,std::atan2(-normal.y,-normal.x),0,level,false,world->floorHeight(camera.x,camera.y)+door.z,true),240,false,false});
                sceneNames.push_back("Door cycle / map "+std::to_string(level));
            }
            report<<"Door diagnostic: fixed camera, all leaves cycle closed/open/closed; no AI simulation.\n";
        }
        bool doorCacheStable=true;
        for(int s=0;s<int(scenes.size());++s){
            auto& sc=scenes[s];
            const char* sname=sc.name?sc.name:sceneNames[s].c_str();
            // Update window title so we can see progress.
            std::wstring title=L"RawMetal Benchmark [";title+=std::to_wstring(s+1);title+=L"/";title+=std::to_wstring(scenes.size());title+=L"] ";
            for(const char* c=sname;*c;++c)title+=wchar_t(*c);
            SetWindowTextW(static_cast<HWND>(benchWindow.handle()),title.c_str());
            // Warm static caches and GPU pipelines before collecting frame times.
            for(int warm=0;warm<30;++warm){auto warmStart=std::chrono::steady_clock::now();benchRenderer.render(sc.game);if(warm==0){
                double coldMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-warmStart).count();
                report<<sname<<" first render: "<<coldMs<<" ms (cache construction; excluded from warm timing)\n";
                if(s==0)report<<"Total cold renderer assets + hardware prepare + first frame: "<<assetMs+hardwareMs+coldMs<<" ms\n";
                auto uploads=benchRenderer.atlasUploadStatistics();report<<"  atlas totals: "<<uploads[0]<<" images / "<<uploads[1]<<" transfer submissions / "<<uploads[2]<<" staging allocations / "<<uploads[3]<<" payload bytes\n";
            }}
            auto buildsBefore=benchRenderer.staticGeometryBuilds();
            std::vector<double> frameMs;frameMs.reserve(sc.frames);
            std::array<double,3> stageTotal{};
            auto wallStart=std::chrono::steady_clock::now();
            for(int frame=0;frame<sc.frames&&benchWindow.pump();++frame){
                retro::InputState input{};
                if(sc.sweep){input.mouseDx=11.f;input.mouseDy=std::sin(frame*.13f)*1.7f;}
                auto begin=std::chrono::steady_clock::now();
                if(doorsOnly){
                    // Only the inspection game is mutated: gameplay gates and streaming
                    // are covered by the campaign/streaming tests separately.
                    auto& world=const_cast<retro::World&>(sc.game.world());
                    float pose=frame<120?float(frame)/119.f:float(239-frame)/119.f;
                    for(int door=0;door<int(world.doors().size());++door)world.setDoor(door,pose,frame<120);
                }
                if(sc.simulate||sc.sweep)sc.game.update(input,1.f/60.f);
                benchRenderer.render(sc.game);
                double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
                frameMs.push_back(elapsed);auto stages=benchRenderer.frameStages();for(int i=0;i<3;++i)stageTotal[i]+=stages[i];
                if(elapsed>25)report<<"  slow frame "<<frame<<": total "<<elapsed<<" / scene "<<stages[0]<<" / submit "<<stages[1]<<" / present "<<stages[2]<<" ms\n";
            }
            double wallMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-wallStart).count();
            if(frameMs.size()!=size_t(sc.frames)){report<<sname<<": window closed early\n";return 1;}
            std::sort(frameMs.begin(),frameMs.end());
            double avg=std::accumulate(frameMs.begin(),frameMs.end(),0.0)/frameMs.size();
            double p95=frameMs[frameMs.size()*95/100];
            double p99=frameMs[frameMs.size()*99/100];
            double peak=frameMs.back();
            double wallFps=frameMs.size()*1000.0/wallMs;
            report<<sname<<":\n";
            report<<"  avg scene/submit/present: "<<stageTotal[0]/sc.frames<<" / "<<stageTotal[1]/sc.frames<<" / "<<stageTotal[2]/sc.frames<<" ms\n";
            report<<"  wall-clock FPS: "<<wallFps<<" (actual throughput)\n";
            report<<"  avg frame time: "<<avg<<" ms = "<<1000.0/avg<<" FPS\n";
            report<<"  p95 frame time: "<<p95<<" ms = "<<1000.0/p95<<" FPS\n";
            report<<"  p99 frame time: "<<p99<<" ms\n";
            report<<"  max frame time: "<<peak<<" ms = "<<1000.0/peak<<" FPS\n\n";
            if(doorsOnly||freightOnly){auto rebuilds=benchRenderer.staticGeometryBuilds()-buildsBefore;doorCacheStable&=rebuilds==0;report<<"  static map rebuilds during motion: "<<rebuilds<<"\n\n";}
            report.flush();
        }
        report<<"Done.\n";
        return (doorsOnly||freightOnly)&&!doorCacheStable?35:0;
}
// Switchable lamps and true darkness, rendered (frames in .build/darkness,
// numbers in darkness-render-test.txt): a gated lamp off at load, on and off
// again by its state (power only: no static rebuild or shadow redraw), a dark
// zone near black, the same view lit by one shot, and the torch jammed then back.
static bool darknessTestMode(bool software){
 if(!retro::Game::testDarkness())return false;
 constexpr int W=640,H=360;std::ofstream report("darkness-render-test.txt");bool ok=true;
 auto check=[&](bool pass,const char*name){ok&=pass;report<<(pass?"PASS ":"FAIL ")<<name<<'\n';report.flush();};
 auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);const bool vulkan=!software&&renderer->enableHardware();
 if(!software&&!vulkan){report<<"Vulkan required for cache/shadow evidence: "<<renderer->hardwareName()<<'\n';return false;}
 report<<(vulkan?"Vulkan ":"Software renderer ")<<renderer->hardwareName()<<'\n';renderer->setEnvironmentInspection(true);
 // A 16 m room with crates and barrels, a gated ceiling lamp, a gated failing
 // wall tube and a dormant Warden ahead; all of it a jamming dark zone.
 std::string text="--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Darkness render fixture|0\nMAP|0|Room|0|0|12|18.5|0|0|3.6|0.3|industrial_night|0|0|0|0|0|0|0|0|-1.5708|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int row=0;row<24;++row){std::string cells(24,'#');if(row>=3&&row<21)for(int x=4;x<20;++x)cells[size_t(x)]='.';
  if(row==8){cells[6]=cells[7]='C';cells[17]='B';}if(row==13){cells[5]='C';cells[18]=cells[17]='B';}if(row==6)cells[10]=cells[11]=cells[12]='C';
  text+="ROW|0|0|"+std::to_string(row)+"|"+cells+"\n";}
 text+="LIGHT|0|12|10|3.3|0|0|1.5|11|3400|0|test_lamp|1|0||||\nLIGHT|0|4|15|2|1|0|1|7|5600|0.3|test_lamp|1|0||||0.5\nDARK|0|4|3|20|21|-10|10|test_dark|1|0|1\n--- CUSTOM_CAMPAIGN_DATA_END ---\n";
 std::shared_ptr<const retro::CustomCampaign> parsed;
 try{parsed=retro::loadCustomCampaignText(text,"darkness-render-fixture.txt");}catch(const std::exception&e){report<<"fixture: "<<e.what()<<'\n';return false;}
 auto map=std::make_shared<retro::AuthoredMapData>(*parsed->maps[0]);map->creatureSpawns.push_back({retro::CreatureKind::Warden,{15.f,11.5f},-999.f,1.f,0.f,retro::stateId("darkness_fixture_never")});
 auto campaign=std::make_shared<retro::CustomCampaign>(*parsed);campaign->maps[0]=map;retro::Game game(campaign);
 std::filesystem::create_directories(".build/darkness");
 auto frame=[&](const char*name){renderer->render(game);if(vulkan)check(renderer->hardwareActive(),"Rendered evidence stays on Vulkan");const auto*pixels=renderer->pixels();double sum=0,creatureSum=0;unsigned creaturePeak=0;
  std::ofstream out(std::string(".build/darkness/")+name+".ppm",std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";
  for(int i=0;i<W*H;++i){auto p=pixels[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);sum+=.2126*double((p>>16)&255)+.7152*double((p>>8)&255)+.0722*double(p&255);}
  for(int y=160;y<235;++y)for(int x=475;x<520;++x){auto p=pixels[y*W+x];double l=.2126*double((p>>16)&255)+.7152*double((p>>8)&255)+.0722*double(p&255);creatureSum+=l;creaturePeak=std::max(creaturePeak,unsigned(l));}
  if(std::strcmp(name,"3-dark")==0)check(creatureSum/(45*75)<.1,"The creature has no self-lit floor in darkness");
  if(std::strcmp(name,"4-dark-muzzle-flash")==0)check(creatureSum/(45*75)>1&&creaturePeak>20,"The shot reveals the creature above the floor (numeric ROI)");
  double mean=sum/(W*H);report<<"creature ROI mean "<<creatureSum/(45*75)<<", peak "<<creaturePeak<<'\n';report<<name<<": mean luminance "<<mean<<" / 255, darkness "<<game.darkness()<<", torch "<<game.flashlightOn()<<'\n';return mean;};
 auto step=[&](int frames,retro::InputState first={}){for(int i=0;i<frames;++i){game.update(first,1.f/60.f);first={};}};
 step(1);double loadOff=frame("0-load-lamp-off");
 auto builds=renderer->staticGeometryBuilds();auto faces=renderer->shadowFacesDrawn();
 game.setState(retro::stateId("test_lamp"),1);step(1);double on=frame("1-lamp-on");
 game.setState(retro::stateId("test_lamp"),0);step(1);double off=frame("2-lamp-off");
 check(on>off*1.25&&on>off+.5,"The gated lamp lights the room when its state is set and goes out when cleared");
 check(std::fabs(loadOff-off)<std::max(1.5,off*.15),"A lamp off at load is dark on its very first frame");
 check(renderer->staticGeometryBuilds()==builds&&renderer->shadowFacesDrawn()==faces,"Switching a lamp changes power only: no static rebuild, no shadow redraw");
 game.setState(retro::stateId("test_dark"),1);step(30);double dark=frame("3-dark");
 check(game.darkness()==1&&dark<1.0,"Inside an active dark zone the room renders black");
 game.setState(retro::stateId("test_lamp"),1);step(1);double darkLamp=frame("3b-dark-lamp-on");
 check(darkLamp>dark+1,"Lamps still illuminate an active dark zone");
 game.setState(retro::stateId("test_lamp"),0);step(1);
 retro::InputState fire{};fire.fire=true;step(1,fire);double flash=frame("4-dark-muzzle-flash");
 check(flash>6&&flash>dark*8,"One shot lights the room and the creature for an instant");
 step(30);double after=frame("5-dark-after-flash");check(after<1.0,"The room falls black again after the flash");
 renderer->setEnvironmentInspection(false);step(60);step(1,fire);frame("6-dark-flash-viewmodel");step(60);frame("6b-dark-viewmodel");renderer->setEnvironmentInspection(true);
 game.giveQuestItem(retro::Game::Flashlight);game.setState(retro::stateId("flashlight_on"),1);step(120);double jammed=frame("7-flashlight-jammed");
 check(!game.flashlightOn()&&jammed<1.0,"The jammed torch gives no light inside the zone");
 game.setState(retro::stateId("test_dark"),0);step(30);
 game.setState(retro::stateId("flashlight_on"),0);double torchOff=frame("8a-zone-left-torch-off");
 std::vector<std::uint32_t> torchBaseline(renderer->pixels(),renderer->pixels()+W*H);
 game.setState(retro::stateId("flashlight_on"),1);double torch=frame("8-flashlight-restored");
 // The CPU path has no HDR shoulder; compare the illuminated pixels as well
 // as the mean so the beam must visibly brighten a meaningful part of the room.
 int torchPixels=0;double torchPeak=0;for(int i=0;i<W*H;++i){auto a=torchBaseline[size_t(i)],b=renderer->pixels()[i];double delta=.2126*(int((b>>16)&255)-int((a>>16)&255))+.7152*(int((b>>8)&255)-int((a>>8)&255))+.0722*(int(b&255)-int(a&255));torchPixels+=delta>5;torchPeak=std::max(torchPeak,delta);}
 report<<"restored torch: "<<torchPixels<<" pixels brighten by >5/255, peak delta "<<torchPeak<<'\n';
 check(game.flashlightOn()&&torch>torchOff&&torchPixels>256&&torchPeak>20,"Switching the zone off brings the torch back");
 game.setState(retro::stateId("test_lamp"),1);step(1);frame("9-lamp-on-torch");
 report<<"static geometry builds "<<builds<<" -> "<<renderer->staticGeometryBuilds()<<", lamp shadow faces "<<faces<<" -> "<<renderer->shadowFacesDrawn()<<'\n';
 check(renderer->staticGeometryBuilds()==builds&&renderer->shadowFacesDrawn()==faces,"Darkness, flashes and lamp power never rebuild static caches or shadows");
 report<<(ok?"ALL PASSED":"FAILED")<<'\n';return ok;
}
static bool darknessTest(){return darknessTestMode(false);}
// Crashes leave RawMetal-crash.txt: the exception and its offset in the
// executable, which the linker map (.build/RawMetal.map) resolves to a function.
static LONG WINAPI writeCrashReport(EXCEPTION_POINTERS* info){
    auto base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    auto address=reinterpret_cast<std::uintptr_t>(info->ExceptionRecord->ExceptionAddress);
    if(FILE* file=std::fopen("RawMetal-crash.txt","w")){
        std::fprintf(file,"exception 0x%08lx at RawMetal.exe+0x%llx\n",info->ExceptionRecord->ExceptionCode,static_cast<unsigned long long>(address-base));
        // Return addresses on the stack near the fault, for a rough call chain.
        auto* stack=reinterpret_cast<std::uintptr_t*>(info->ContextRecord->Rsp);
        for(int i=0;i<256;++i){auto value=stack[i];if(value>base&&value<base+0x4000000)std::fprintf(file,"  stack RawMetal.exe+0x%llx\n",static_cast<unsigned long long>(value-base));}
        std::fclose(file);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
// Frame spacing for the film flags (--chimera-kill-frames, --machine-frames): RM_FILM_STEP 60 Hz
// ticks between frames, 1-60; unset, every quarter second as the tests expect.
static int filmStep(){const char* env=std::getenv("RM_FILM_STEP");const int v=env?std::atoi(env):15;return v>=1&&v<=60?v:15;}
static bool commandArgumentsTest(){
 std::ofstream report("command-arguments-test.txt");bool ok=true;
 CommandArguments args(L"RawMetal.exe --nopost \"--map-shots=folder with spaces/views.txt\" --zone-shots=\"another path/list.txt\" --each-test=movement --nopixel");
 auto check=[&](bool value,const char* label){ok&=value;report<<(value?"PASS ":"FAIL ")<<label<<'\n';};
 check(args.find(L"--map-shots=")&&std::wstring(args.find(L"--map-shots=")+12)==L"folder with spaces/views.txt","quoted map list value");
 check(args.find(L"--zone-shots=")&&std::wstring(args.find(L"--zone-shots=")+13)==L"another path/list.txt","quoted zone list value");
 check(args.find(L"--each-test=")&&std::wstring(args.find(L"--each-test=")+12)==L"movement","value consumes one argument");
 check(args.find(L"--nopost")&&args.find(L"--nopixel"),"switches anywhere");
 check(!args.find(L"--map-shot=")&&!args.find(L"--pixel"),"exact flag boundaries");
 // --editor-validate with spaces: whole flag=value quoted, value quoted, or path as the next argument (Builder).
 CommandArguments whole(L"RawMetal.exe \"--editor-validate=custom maps/Space Test.rmc\"");
 CommandArguments value(L"RawMetal.exe --editor-validate=\"custom maps/Space Test.rmc\"");
 CommandArguments next(L"RawMetal.exe --editor-validate \"custom maps/Space Test.rmc\"");
 check(whole.valueOf(L"--editor-validate=")==L"custom maps/Space Test.rmc","editor-validate whole-arg path with spaces");
 check(value.valueOf(L"--editor-validate=")==L"custom maps/Space Test.rmc","editor-validate quoted-value path with spaces");
 check(next.valueOf(L"--editor-validate=")==L"custom maps/Space Test.rmc","editor-validate following-arg path with spaces");
 for(auto flag:{L"--zone-shots=a",L"--creature-video=1",L"--vr-hand-dump",L"--map-shots=a",L"--map-shot=0",L"--map-audit=0"}){CommandArguments automation((std::wstring(L"RawMetal.exe ")+flag).c_str());check(automation.automated(),"automation suppresses dialog");}
 check(!CommandArguments(L"RawMetal.exe --vulkan --vr").automated(),"interactive startup retains error dialog");
 return ok;
}
static bool contentIntegrityTest(){
 std::ofstream report("content-integrity-test.txt");int problems=0;
 for(auto name:{"receiving_cleanup","receiving_breach"})report<<"HASH "<<name<<' '<<retro::stateId(name)<<'\n';
 auto inspect=[&](const std::string& world,int count,auto load){
  std::map<retro::StateId,std::string> events;
  for(int level=0;level<count;++level){try{auto w=load(level);std::map<retro::StateId,size_t> timers;
   for(size_t i=0;i<w.scriptEvents().size();++i){auto id=w.scriptEvents()[i].id;std::string record="map "+std::to_string(level)+" scriptEvent["+std::to_string(i)+"]";auto [it,unique]=events.emplace(id,record);if(!unique){++problems;report<<world<<" duplicate event id="<<id<<" "<<it->second<<" and "<<record<<'\n';}}
   for(size_t i=0;i<w.timedSequences().size();++i){auto id=w.timedSequences()[i].timerState;auto [it,unique]=timers.emplace(id,i);if(!unique){++problems;report<<world<<" map "<<level<<" duplicate timerState="<<id<<" timedSequence["<<it->second<<"] and ["<<i<<"]\n";}}
  }catch(const std::exception& e){++problems;report<<world<<" map "<<level<<" load error: "<<e.what()<<'\n';}}
 };
 for(auto id:{retro::WorldId::Campaign,retro::WorldId::Ashfall})inspect(id==retro::WorldId::Campaign?"Campaign":"Ashfall",retro::worldChunkCount(id),[&](int level){return retro::World(level,id);});
 for(auto load:{retro::loadEmbeddedAshfallCampaign,retro::loadEmbeddedExclusionZoneCampaign})try{auto campaign=load();inspect(campaign->name,int(campaign->maps.size()),[&](int level){return retro::World(level,campaign->maps[size_t(level)]);});}catch(const std::exception& e){++problems;report<<"Built-in campaign load error: "<<e.what()<<'\n';}
 report<<(problems?"FAIL ":"PASS ")<<problems<<" integrity problems\n";return problems==0;
}
// VIDEO settings, checked on what actually reaches a (hidden) window.
static int videoSettingsTest(){
 std::ofstream report("video-settings-test.txt");
 retro::Win32Window window(retro::DisplayWidth,retro::DisplayHeight,L"Depthworks video test");if(!window.valid())return 1;
 ShowWindow(static_cast<HWND>(window.handle()),SW_HIDE);
 retro::SoftwareRenderer renderer(retro::DisplayWidth,retro::DisplayHeight);
 if(!renderer.enableHardware(window.handle())){report<<"SKIP no Vulkan\n";return 0;}
 auto east=retro::Game::mapInspection({12,12},0,0,0,true),south=retro::Game::mapInspection({12,12},retro::kPi*.5f,0,0,true);
 auto shown=[&](const retro::Game& g,int frames){std::vector<std::uint32_t> pixels;for(int i=0;i<frames;++i){window.pump();if(i==frames-1)renderer.grabPresented(&pixels);renderer.render(g);}return pixels;};
 // Share of pixels that visibly differ between two grabs.
 auto changed=[](const std::vector<std::uint32_t>&a,const std::vector<std::uint32_t>&b){if(a.empty()||a.size()!=b.size())return -1.0;size_t n=0;
  for(size_t i=0;i<a.size();++i){int most=0;for(int s=0;s<24;s+=8)most=std::max(most,std::abs(int((a[i]>>s)&255)-int((b[i]>>s)&255)));n+=most>12;}return 100.0*double(n)/double(a.size());};
 bool ok=true;auto check=[&](bool good,const char* what,double value){ok&=good;report<<(good?"PASS ":"FAIL ")<<what<<": "<<value<<"% of pixels\n";};
 for(float scale:{1.f,.5f,.25f})for(bool post:{true,false}){
  for(auto* g:{&east,&south}){g->setRenderScale(scale);g->testPostEffects(post);}
  report<<"scale "<<int(scale*100)<<" post "<<(post?"on":"off")<<'\n';
  shown(east,60);const auto first=shown(east,1),second=shown(east,1);
  check(changed(first,second)>=0&&changed(first,second)<(scale<1?.1:1.0),"  standing still holds still",changed(first,second));
  const auto turned=shown(south,12);
  check(changed(second,turned)>10,"  turning changes the picture",changed(second,turned));
 }
 report<<(ok?"PASS":"FAIL")<<'\n';return ok?0:21;
}
// How good is a shrunk picture? Compare what each render scale shows with the full-size picture of the same
// view: standing still (does it shimmer, how close is it) and just after a slow turn (does it smear).
// Writes taa-quality.txt and a few 1:1 crops. It measures; it does not pass or fail.
static int taaQualityTest(){
 std::ofstream report("taa-quality.txt");
 retro::Win32Window window(1280,720,L"Depthworks resolve test");if(!window.valid())return 1;
 ShowWindow(static_cast<HWND>(window.handle()),SW_HIDE);
 retro::SoftwareRenderer renderer(retro::DisplayWidth,retro::DisplayHeight);
 if(!renderer.enableHardware(window.handle())){report<<"SKIP no Vulkan\n";return 0;}
 auto view=[&](float yaw){return retro::Game::mapInspection({12,12},yaw,0,0,true);};
 auto shown=[&](retro::Game& g,float scale,int frames){g.setRenderScale(scale);g.testPostEffects(true);std::vector<std::uint32_t> pixels;for(int i=0;i<frames;++i){window.pump();if(i==frames-1)renderer.grabPresented(&pixels);renderer.render(g);}return pixels;};
 auto error=[](const std::vector<std::uint32_t>&a,const std::vector<std::uint32_t>&b){double sum=0;for(size_t i=0;i<a.size()&&i<b.size();++i)for(int s=0;s<24;s+=8)sum+=std::abs(int((a[i]>>s)&255)-int((b[i]>>s)&255));return a.empty()?-1.0:sum/double(a.size()*3);};
 auto moved=[](const std::vector<std::uint32_t>&a,const std::vector<std::uint32_t>&b){size_t n=0;for(size_t i=0;i<a.size()&&i<b.size();++i){int most=0;for(int s=0;s<24;s+=8)most=std::max(most,std::abs(int((a[i]>>s)&255)-int((b[i]>>s)&255)));n+=most>8;}return a.empty()?-1.0:100.0*double(n)/double(a.size());};
 auto save=[&](const char* name,const std::vector<std::uint32_t>&pixels){std::ofstream out(name,std::ios::binary);out<<"P6\n";RECT bounds{};GetClientRect(static_cast<HWND>(window.handle()),&bounds);
  const size_t w=std::max(1,int(bounds.right)),h=pixels.size()/w;out<<w<<' '<<h<<"\n255\n";for(auto c:pixels){const char rgb[3]={char((c>>16)&255),char((c>>8)&255),char(c&255)};out.write(rgb,3);}};
 if(commandArguments().find(L"--taa-motion-test")){
  // A moving character alone, then the foreground model too. Capture the actual
  // history and a settled render of the same final pose at the same scale.
  for(bool foreground:{false,true})for(float scale:{.5f,.25f}){
   auto g=retro::Game::stalkerInspection(1,0);
   auto initial=shown(g,scale,32);
   if(initial.empty())return 21;
   std::vector<std::uint32_t> moving;
   for(int frame=1;frame<=14;++frame){
    retro::InputState input{};input.fire=foreground&&frame==2;
    g.update(input,1.f/60);g.posePreviewCreature(1,float(frame)/22.f);
    moving=shown(g,scale,1);
   }
   const auto settled=shown(g,scale,32);
   if(settled.size()!=initial.size()||moving.size()!=initial.size())return 21;
   const auto stem=std::string(foreground?"motion-":"actor-")+std::to_string(int(scale*100));
   save((stem+"-start.ppm").c_str(),initial);save((stem+"-moving.ppm").c_str(),moving);save((stem+"-settled.ppm").c_str(),settled);
   report<<stem<<" changed % "<<moved(initial,settled)<<" moving vs settled mean absolute RGB error "<<error(moving,settled)<<" pixels over 8 % "<<moved(moving,settled)<<'\n';
  }
  return 0;
 }
 const float start=.35f,end=start+.18f;
 auto still=view(start);
 const auto truth=shown(still,1.f,100);
 save("taa-truth.ppm",truth);
 // The same slow turn at full size, each pose given time to settle: what every moving frame ought to look like.
 constexpr int Steps=18;
 auto pose=[&](retro::Game& g,int i){auto camera=g.player();camera.angle=start+(end-start)*float(i)/float(Steps);g.restoreEditorCamera(camera);};
 std::vector<std::vector<std::uint32_t>> ideal;for(int i=0;i<=Steps;++i){pose(still,i);ideal.push_back(shown(still,1.f,20));}
 report<<"scale | still: pixels changing % | still: error | moving: error | moving: crawl (how much the error jumps frame to frame)\n";
 for(float scale:{1.f,.75f,.5f,.35f,.25f}){
  pose(still,0);shown(still,scale,90);
  double shimmer=0;auto last=shown(still,scale,1);for(int i=0;i<12;++i){auto next=shown(still,scale,1);shimmer+=moved(last,next);last=std::move(next);}
  const double off=error(last,truth);save(("taa-still-"+std::to_string(int(scale*100))+".ppm").c_str(),last);
  double moving=0,crawl=0;std::vector<std::uint32_t> previous=last;
  for(int i=1;i<=Steps;++i){pose(still,i);auto pixels=shown(still,scale,1);moving+=error(pixels,ideal[size_t(i)]);
   // The picture is allowed to change as the view turns. What it adds on top of the ideal change is crawl.
   double sum=0;for(size_t k=0;k<pixels.size();++k){const int a=int((pixels[k]>>8)&255)-int((ideal[size_t(i)][k]>>8)&255),b=int((previous[k]>>8)&255)-int((ideal[size_t(i-1)][k]>>8)&255);sum+=std::abs(a-b);}
   crawl+=sum/double(pixels.size());previous=pixels;
   if(i==Steps)save(("taa-turned-"+std::to_string(int(scale*100))+".ppm").c_str(),pixels);}
  report<<int(scale*100)<<" | "<<shimmer/12<<" | "<<off<<" | "<<moving/Steps<<" | "<<crawl/Steps<<'\n';
 }
 return 0;
}
// Every made-material control, rendered. The software renderer, so it needs no GPU and says the same every time.
// This exists because "World aligned" once painted a wall flat brown and every other test was perfectly happy.
static bool madeMaterialTest(){
 std::ofstream report("made-material-test.txt");bool ok=true;
 // size: the pattern's size. Keep it small, so the wall needs many repeats. A wall barely one tile wide let a
 // clamped texture pass (this check was run against the bug it was written for, and slept through it).
 auto shot=[&](const std::string& tail,int base,const char* size="0.8"){
  std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|M|0\nMAP|0|M|0|0|12|4|0|0|4|0.9|industrial_night|0|0|0|0|0|-1|0|0|0\nLAYER|0|0|Floor|0|0\n";
  for(int y=0;y<24;++y)t+="ROW|0|0|"+std::to_string(y)+"|"+std::string(24,'.')+"\n";
  t+="MATERIAL|0|200|m|"+std::to_string(base)+"|200|170|90|0.35|1|1|0|0|0|1|"+std::string(size)+tail+"\n";
  // Three boxes of different heights make one wall across the view.
  t+="STRUCT|0|10|7|11.3|7.4|0|2.6|0|200\nSTRUCT|0|11.3|7|12.6|7.4|0|1.1|0|200\nSTRUCT|0|11.3|7|12.6|7.4|1.1|2.6|0|200\nSTRUCT|0|12.6|7|14|7.4|0|2.6|0|200\n";
  t+="LIGHT|0|12|5|3.5|0|0|1.4|9|4500\n--- CUSTOM_CAMPAIGN_DATA_END ---\n";
  auto campaign=retro::loadCustomCampaignText(t,"made-check.rmc");auto game=std::make_unique<retro::Game>(campaign);
  auto camera=game->player();camera.pos={12,4.6f};camera.angle=retro::kPi*.5f;camera.pitch=0;game->restoreEditorCamera(camera);
  retro::SoftwareRenderer renderer(retro::DisplayWidth,retro::DisplayHeight);renderer.render(*game);
  // The middle of the picture is all wall.
  const auto& all=renderer.pixels();std::vector<float> wall;const int w=renderer.width(),h=renderer.height();
  for(int y=h*3/10;y<h*6/10;++y)for(int x=w*3/10;x<w*7/10;++x){const auto c=all[size_t(y)*w+x];wall.push_back(((c>>16)&255)*.3f+((c>>8)&255)*.59f+(c&255)*.11f);}
  return wall;};
 auto difference=[](const std::vector<float>& a,const std::vector<float>& b){double sum=0;for(size_t i=0;i<a.size()&&i<b.size();++i)sum+=std::fabs(a[i]-b[i]);return a.empty()?0.0:sum/double(a.size());};
 auto detail=[](const std::vector<float>& a){double mean=0,sum=0;for(float v:a)mean+=v;mean/=double(std::max<size_t>(1,a.size()));for(float v:a)sum+=std::fabs(v-mean);return sum/double(std::max<size_t>(1,a.size()));};
 auto check=[&](bool good,const std::string& what,double value){ok&=good;report<<(good?"PASS ":"FAIL ")<<what<<": "<<value<<'\n';};
 try{
  // |weather|dirt|wet|red2|green2|blue2|two|world|seamless|stretch
  const std::pair<const char*,const char*> ageing[]={{"weathering changes the wall","|0.95|0|0|60|60|60|0|0|0|0"},{"dirt changes the wall","|0|0.9|0|60|60|60|0|0|0|0"},
   {"wetness changes the wall","|0|0|0.95|60|60|60|0|0|0|0"},{"a second dye changes the wall","|0|0|0|30|90|120|0.95|0|0|0"}};
  const auto plain=shot("",31);
  for(const auto& [what,tail]:ageing){const double d=difference(plain,shot(tail,31));check(d>2.0,what,d);}
  // Mapping and seams on the hazard stripes, a base loaded as a decal: the one that used to go flat.
  const auto stripes=shot("",13,"0.12");check(detail(stripes)>3.0,"the plain stripes show a pattern",detail(stripes));
  const auto brick=shot("",31,"0.12");
  check(detail(stripes)>detail(brick)*1.5,"stripes repeat across the whole wall (a clamped decal smears flat)",detail(stripes)/std::max(.01,detail(brick)));
  const auto aligned=shot("|0|0|0|60|60|60|0|1|0|0",13,"0.12");
  check(detail(aligned)>detail(stripes)*.5,"world aligned keeps its pattern",detail(aligned));
  check(difference(stripes,aligned)>2.0,"world aligned moves the pattern",difference(stripes,aligned));
  const auto unstretched=shot("|0|0|0|60|60|60|0|0|0|1",13,"0.12");check(detail(unstretched)>detail(stripes)*.5,"no stretching keeps its pattern",detail(unstretched));
  const auto whole=shot("",13,"0.5");const auto joined=shot("|0|0|0|60|60|60|0|0|1|0",13,"0.5");check(difference(whole,joined)>1.0&&detail(joined)>detail(whole)*.35,"repairing seams changes the tile and keeps it a tile",difference(whole,joined));
 }catch(const std::exception& e){report<<"FAIL "<<e.what()<<'\n';ok=false;}
 report<<(ok?"PASS":"FAIL")<<'\n';return ok;
}
static bool loadValidationTest(){
 std::ofstream report("load-validation-test.txt");bool ok=true;
 auto base=[](){auto m=std::make_shared<retro::AuthoredMapData>();m->name="Validation fixture";retro::AuthoredLayerData layer{};layer.name="floor";for(auto& row:layer.rows)row=std::string(24,'.');m->layers.push_back(layer);return m;};
 auto rejected=[&](const char* name,auto mutate){auto map=base();mutate(*map);try{retro::World w(7,map);report<<"FAIL accepted "<<name<<'\n';ok=false;}catch(const std::exception& e){std::string message=e.what();bool named=message.find("map 7")!=std::string::npos&&message.find("[0]")!=std::string::npos;ok&=named;report<<(named?"PASS ":"FAIL unindexed ")<<name<<": "<<message;}};
 rejected("door bounds",[](auto& m){retro::Door d;d.left=5;d.right=4;m.doors.push_back(d);});
 rejected("door maxOpen",[](auto& m){retro::Door d;d.left=1;d.right=2;d.maxOpen=0;m.doors.push_back(d);});
 rejected("structure",[](auto& m){m.structures.push_back({1,1,1,2,3,2});});
 rejected("compactor",[](auto& m){retro::Compactor c{};c.period=0;m.compactors.push_back(c);});
 rejected("fixture core",[](auto& m){retro::Fixture f{};f.core=1.1f;m.fixtures.push_back(f);});
 rejected("sequence duration",[](auto& m){retro::TimedSequence t;t.durationMs=0;m.timedSequences.push_back(t);});
 rejected("sequence cue",[](auto& m){retro::TimedSequence t;t.timerState=1;t.finishState=2;m.timedSequences.push_back(t);retro::SequenceCue c;c.timerState=1;c.timeMs=t.durationMs+1;m.sequenceCues.push_back(c);});
 rejected("sequence finish",[](auto& m){retro::TimedSequence t;t.finishAtMs=t.durationMs+1;m.timedSequences.push_back(t);});
 rejected("sequence interval",[](auto& m){retro::TimedSequence t;t.soundIntervalMs=-1;m.timedSequences.push_back(t);});
 rejected("event id",[](auto& m){retro::ScriptEvent e;e.x2=e.y2=24;m.scriptEvents.push_back(e);});
 rejected("event region",[](auto& m){retro::ScriptEvent e;e.id=1;e.requireState=2;m.scriptEvents.push_back(e);});
 rejected("terminal under the floor",[](auto& m){retro::AuthoredTerminalData t;t.z=-15;m.terminals.push_back(t);});
 try{auto m=base();retro::Door d;d.left=0;d.right=24;m->doors.push_back(d);retro::TimedSequence t;t.timerState=1;t.finishState=2;t.finishAtMs=1;m->timedSequences.push_back(t);retro::SequenceCue c;c.timerState=1;c.timeMs=t.durationMs;m->sequenceCues.push_back(c);retro::World w(7,m);report<<"PASS boundary values\n";}catch(const std::exception& e){ok=false;report<<"FAIL boundary values "<<e.what()<<'\n';}
 // Exercise the custom parser as well as direct C++ authored records.
 std::string custom="--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Validation|0\nMAP|0|Validation|0|0|2|2|0|0|8|0.3|industrial_night|0|0|0|0|0\nLAYER|0|0|floor|0|0\n";
 for(int row=0;row<24;++row)custom+="ROW|0|0|"+std::to_string(row)+"|........................\n";
 for(auto record:{"TERRAIN|1|-29|2|34|0.45","TERRAIN|1|28|3|34|0.45","DOOR|0|3|2|4|0|0|0|0|0|-1","STRUCT|0|1|1|1|2|0|2|0|0","COMPACTOR|0|1|1|2|2|0|2|0"}){
  try{retro::loadCustomCampaignText(custom+record+"\n--- CUSTOM_CAMPAIGN_DATA_END ---\n","validation.txt");ok=false;report<<"FAIL parser accepted "<<record<<'\n';}catch(const std::exception& e){report<<"PASS parser rejected "<<record<<": "<<e.what()<<'\n';}
 }
 // Actor visuals are appended: the last one parses, the value past it does not.
 for(int visual:{int(retro::LastActorVisual),int(retro::LastActorVisual)+1}){
  std::string record="ACTOR|0|staff_clock|"+std::to_string(visual)+"|1.7|0|0|0";bool last=visual==int(retro::LastActorVisual);
  const std::string body="TIMED_SEQUENCE|0|staff_clock|staff_clock_done|0|0|24|24|-100|100|60000|60000|0|0|0|0|1|1\n"+record+"\nACTOR_KEY|0|0|0|5|4.5|0|0|4|1\nACTOR_KEY|0|0|60000|5|4.5|0|0|4|1";
  try{auto parsed=retro::loadCustomCampaignText(custom+body+"\n--- CUSTOM_CAMPAIGN_DATA_END ---\n","validation.txt");bool staff=last&&parsed->maps.at(0)->actorTracks.at(0).visual==retro::LastActorVisual;ok&=staff;report<<(staff?"PASS":"FAIL")<<" parser accepted "<<record<<'\n';}
  catch(const std::exception& e){ok&=!last;report<<(last?"FAIL":"PASS")<<" parser rejected "<<record<<": "<<e.what()<<'\n';}
 }
 // The Investigator's scripted takes run to clip 9; the staff stop at 5.
 for(auto [visual,clip,accepted]:{std::tuple{retro::ActorVisual::Investigator,9,true},std::tuple{retro::ActorVisual::Investigator,10,false},std::tuple{retro::ActorVisual::LabTech,6,false}}){
  std::string key="|0|"+std::to_string(clip)+"|0.5",record="ACTOR|0|staff_clock|"+std::to_string(int(visual))+"|1.8|0|0|0";
  const std::string body="TIMED_SEQUENCE|0|staff_clock|staff_clock_done|0|0|24|24|-100|100|60000|60000|0|0|0|0|1|1\n"+record+"\nACTOR_KEY|0|0|0|5|4.5|0"+key+"\nACTOR_KEY|0|0|60000|5|4.5|0"+key;
  bool parsed=true;try{retro::loadCustomCampaignText(custom+body+"\n--- CUSTOM_CAMPAIGN_DATA_END ---\n","validation.txt");}catch(const std::exception&){parsed=false;}
  ok&=parsed==accepted;report<<(parsed==accepted?"PASS":"FAIL")<<" actor visual "<<int(visual)<<" clip "<<clip<<(parsed?" accepted":" rejected")<<'\n';
 }
 report<<(ok?"PASS":"FAIL")<<'\n';return ok;
}
static int menuLoadingTest(const std::wstring& directory){
 std::ofstream report("menu-loading-test.txt");bool ok=true;
 auto check=[&](bool pass,const char* what){report<<(pass?"PASS ":"FAIL ")<<what<<'\n';report.flush();ok&=pass;};
 retro::net::LoopbackHub hub;auto session=hub.connect("Loading check");
 auto game=std::make_unique<retro::Game>();game->showTitleScreen();game->setAsyncLoads(true);game->setNetSession(session.get());
 session->tick();session->fakeVoiceRoom=true;session->setTalking(true);
 double longest=0;int ticks=0;
 auto wait=[&]{const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
  while(game->loading()&&std::chrono::steady_clock::now()<deadline){const auto before=std::chrono::steady_clock::now();game->update({},.001f);longest=std::max(longest,std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count());++ticks;Sleep(1);}
  check(!game->loading(),"loading job completes");return !game->loading();};
 auto request=[&](auto action,const char* label){const auto before=std::chrono::steady_clock::now();action();const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-before).count();report<<label<<" request seconds="<<seconds<<'\n';check(seconds<.1,"request returns within 100 ms");check(game->loading(),label);return game->loading();};
 check(session->voiceStatus().transmitting,"push-to-talk was active before loading");
 if(!request([&]{game->loadCustomCampaignDirectory(directory);},"initial catalog scan is asynchronous"))return 1;
 check(!session->voiceStatus().transmitting,"loading request closes push-to-talk immediately");game->update({},.001f);
 check(!session->voiceStatus().transmitting,"releasing push-to-talk during loading closes transmission");
 if(session->voiceStatus().transmitting||!wait())return 1;
 check(game->customCampaignCount()>=2,"completed catalog includes built-in campaigns");
 auto key=[&](bool retro::InputState::*member){retro::InputState input{};input.*member=true;game->update(input,.001f);game->update({},.001f);};
 key(&retro::InputState::menuDown);
 if(!request([&]{retro::InputState input{};input.menuAccept=true;game->update(input,.001f);},"Custom Maps menu refresh is asynchronous"))return 1;
 check(game->customMapsOpen()&&std::string(game->loadLabel())=="LOADING CUSTOM MAPS"&&game->loadIndeterminate(),"Custom Maps shows its loading label and indeterminate bar");
 {auto renderer=std::make_unique<retro::SoftwareRenderer>(640,360);renderer->render(*game);
  std::ofstream picture("custom-maps-loading.bmp",std::ios::binary);BITMAPFILEHEADER file{};BITMAPINFOHEADER info{};
  file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(info);file.bfSize=file.bfOffBits+640*360*4;
  info.biSize=sizeof(info);info.biWidth=640;info.biHeight=-360;info.biPlanes=1;info.biBitCount=32;
  picture.write(reinterpret_cast<const char*>(&file),sizeof file);picture.write(reinterpret_cast<const char*>(&info),sizeof info);picture.write(reinterpret_cast<const char*>(renderer->pixels()),640*360*4);}
 if(!wait())return 1;
 // Refresh a private fixture: an invalid neighbor must be reported, and file changes must be seen.
 const auto fixture=std::filesystem::current_path()/"catalog-refresh-fixture";std::filesystem::create_directories(fixture);
 std::string text="--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Loading fixture|0\nMAP|0|Room|0|0|12|12|0|0|5|0.3|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int y=0;y<24;++y)text+="ROW|0|0|"+std::to_string(y)+"|########################\n";
 // A real 24 m room, with the player on open floor.
 for(size_t at=0;(at=text.find("|########################",at))!=std::string::npos;){const size_t lineStart=text.rfind("ROW|",at);const auto number=text.substr(lineStart+8,at-lineStart-8);if(number!="0"&&number!="23")text.replace(at+1,24,"#......................#");at+=25;}
 text+="--- CUSTOM_CAMPAIGN_DATA_END ---\n";
 {std::ofstream(fixture/"Fixture.rmc")<<text;std::ofstream(fixture/"Broken.rmc")<<"not a campaign\n";}
 if(!request([&]{game->loadCustomCampaignDirectory(fixture.wstring());},"changed directory refresh is asynchronous")||!wait())return 1;
 check(game->customCampaignCount()==3&&!game->customCampaignErrors().empty(),"valid maps and built-ins remain available beside a rejected map");
 {std::filesystem::remove(fixture/"Fixture.rmc");const auto at=text.find("Loading fixture");text.replace(at,15,"Refreshed fixture");std::ofstream(fixture/"Changed.rmc")<<text;}
 if(!request([&]{game->loadCustomCampaignDirectory(fixture.wstring());},"second directory refresh is asynchronous")||!wait())return 1;
 int selected=-1;for(int row=0;row<game->titleRows();++row)if(game->customMenuLabel(row)=="Refreshed fixture")selected=row;
 check(selected>=0&&game->customCampaignCount()==3,"refresh sees removed and changed campaign files");if(selected<0)return 1;
 for(int i=0;i<selected;++i)key(&retro::InputState::menuDown);
 game->setDeveloperMode(true);const auto settings=game->settings();const int catalogCount=game->customCampaignCount();
 const auto saveDirectory=std::filesystem::current_path()/"loading-check-saves";std::filesystem::create_directories(saveDirectory);game->setSaveDirectory(saveDirectory.wstring());
 if(!request([&]{retro::InputState input{};input.menuAccept=true;game->update(input,.001f);},"custom campaign start is asynchronous")||!wait())return 1;
 check(!game->titleScreen()&&game->worldId()==retro::WorldId::Custom,"selected custom campaign starts after loading");
 check(game->netSession()==session.get()&&game->developerMode()&&game->customCampaignCount()==catalogCount&&game->settings().master==settings.master&&game->settings().playerName==settings.playerName,"campaign start preserves session, developer mode, catalog and settings");
 check(game->saveSlot(0),"campaign start preserves the save directory");
 const auto position=game->player().pos;game->inspectAt(position+retro::Vec2{1,0},0);
 if(!request([&]{game->loadSlot(0);},"saved game load remains asynchronous")||!wait())return 1;
 check(retro::length(game->player().pos-position)<.01f,"saved game still restores the player");
 game->showTitleScreen();
 if(!request([&]{retro::InputState input{};input.menuAccept=true;game->update(input,.001f);},"New Game start is asynchronous")||!wait())return 1;
 check(!game->titleScreen()&&game->worldId()==retro::WorldId::Campaign&&game->level()==retro::PrologueChunk,"New Game starts in the prologue after loading");
 game->showTitleScreen();
 if(!request([&]{game->loadCustomCampaignDirectory(fixture.wstring());},"shutdown while catalog loads is safe"))return 1;
 game.reset();check(true,"destroying a loading Game joins its worker before member teardown");
 check(ticks>0&&longest<.1,"game updates stay below 100 ms while loading");
 report<<"update peak seconds="<<longest<<" ticks="<<ticks<<'\n';report<<(ok?"ALL PASSED":"FAILED")<<'\n';return ok?0:1;
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR commandLine,int){
    SetUnhandledExceptionFilter(writeCrashReport);
    try {
    retro::TerrainSurfaceCache::enabled=commandArguments().find(L"--uncached-terrain-surfaces")==nullptr;
    retro::MinimapCache::enabled=commandArguments().find(L"--uncached-minimap")==nullptr;
    // Keep renderer storage on the heap throughout this entry point. The
    // many mutually exclusive inspection branches otherwise reserve their
    // large renderer objects in one native stack frame before dispatch.
    constexpr int W=retro::DisplayWidth,H=retro::DisplayHeight;
    // Render A/B switches apply to every mode below, inspections included.
    applyRenderSwitches();
    if(auto path=commandArguments().find(L"--campaign-export-test="))return retro::testCampaignEditingExport(path+23);
    if(auto path=commandArguments().find(L"--layer-export-test="))return retro::testLayerEditingExport(path+20);
    if(auto path=commandArguments().find(L"--corridor-export-test="))return retro::testCorridorEditingExport(path+23);
    // Careful: this runs before your override maps are loaded. It checks the maps baked into the exe
    // and ignores your edit without a word. To check what you just changed, use --map-audit.
    if(auto path=commandArguments().valueOf(L"--map-health=");!path.empty())
        return retro::Game::runMapHealth(path.c_str(),commandArguments().valueOf(L"--map-health-campaign="));
    if(commandArguments().find(L"--map-health-count"))
        return retro::Game::runMapHealth(nullptr,commandArguments().valueOf(L"--map-health-campaign="));
    if(auto path=commandArguments().valueOf(L"--editor-validate=");!path.empty())return retro::validateEditorCampaign(path);
    // A custom campaign as the Custom Maps menu loads it (the folder report too), then played headless.
    // How long a player waits after picking a custom map: parse and check every map in it, then build the first one.
    if(auto path=commandArguments().find(L"--custom-map-load=")){const auto from=std::chrono::steady_clock::now();auto campaign=retro::loadCustomCampaignFile(path+18);const auto parsed=std::chrono::steady_clock::now();
     auto game=std::make_unique<retro::Game>(campaign);const auto built=std::chrono::steady_clock::now();
     std::ofstream("custom-map-load.txt")<<"load and check seconds "<<std::chrono::duration<double>(parsed-from).count()<<"\nstart game seconds "<<std::chrono::duration<double>(built-parsed).count()<<'\n';return 0;}
    if(auto path=commandArguments().find(L"--custom-map-smoke=")){retro::Game menu;menu.loadCustomCampaignDirectory(customMapsFolder());std::ofstream report("RawMetal-custom-map-smoke.txt");return retro::Game::customMapSmoke(path+19,report)?0:21;}
    // Campaign maps as .rmc: --dev-campaign, --export-rmc, --campaign-map-list, --campaign-overrides
    // and their proofs (world/CampaignExport.cpp). -1: none of them was asked for.
    if(const int code=retro::campaignRmcCommands(commandArguments().values);code>=0)return code;
    if(auto path=commandArguments().find(L"--editor-pack=")){
     retro::EditorPreviewOptions options;options.pack=path+14;
     if(auto v=commandArguments().find(L"--editor-control="))options.control=v+17;
     if(auto v=commandArguments().find(L"--editor-status="))options.status=v+16;
     if(auto v=commandArguments().find(L"--editor-host="))options.parent=reinterpret_cast<HWND>(std::stoull(v+14));
     if(auto v=commandArguments().find(L"--editor-frames="))options.frames=std::stoi(v+16);
     if(auto v=commandArguments().find(L"--editor-capture="))options.capture=v+17;
     options.hidden=commandArguments().find(L"--editor-hidden")!=nullptr;
     return retro::runEditorPreview(options);
    }
    if(commandArguments().find(L"--no-impostors"))retro::SoftwareRenderer::s_impostors=false;
    if(commandArguments().find(L"--smooth"))retro::SoftwareRenderer::setCrispTexels(false); // A/B: plain bilinear texels
    if(commandArguments().find(L"--notilt"))retro::SoftwareRenderer::setTiltShift(false); // A/B: no tilt-shift
    // Whose eyes a capture has in the dark: --eyes=off (a camera's, the default), fresh (just in from the light) or adapted.
    if(auto arg=commandArguments().find(L"--eyes=")){using View=retro::SoftwareRenderer::DarkView;const std::wstring_view who=arg+7;retro::SoftwareRenderer::setDarkView(who.starts_with(L"adapted")?View::Adapted:who.starts_with(L"fresh")?View::Fresh:View::Off);}
    if(commandArguments().find(L"--notaa"))retro::SoftwareRenderer::setTemporalAA(false); // A/B: MSAA only
    if(commandArguments().find(L"--nodetail"))retro::SoftwareRenderer::setDetailLayer(0); // A/B: no close-up grain
    if(commandArguments().find(L"--detail-field"))retro::SoftwareRenderer::setDetailLayer(2); // debug: raw detail field
    if(commandArguments().find(L"--detail-normal"))retro::SoftwareRenderer::setDetailLayer(3); // debug: detail normal
    if(commandArguments().find(L"--detail-uv"))retro::SoftwareRenderer::setDetailLayer(4); // debug: texel coordinate sawtooth
    if(commandArguments().find(L"--detail-mag"))retro::SoftwareRenderer::setDetailLayer(5); // debug: uv magnitude and surface class
    if(commandArguments().find(L"--detail-nmap"))retro::SoftwareRenderer::setDetailLayer(6); // debug: normal map sample before detail
    if(commandArguments().find(L"--detail-ppt"))retro::SoftwareRenderer::setDetailLayer(7); // debug: pixels per texel and detail cell coordinate
    if(commandArguments().find(L"--detail-sun"))retro::SoftwareRenderer::setDetailLayer(8); // debug: sun visibility, N.L, cascade
    if(commandArguments().find(L"--detail-light"))retro::SoftwareRenderer::setDetailLayer(9); // debug: ambient (r), lamp (g), not per-pixel lit (b)
    if(commandArguments().find(L"--detail-probes"))retro::SoftwareRenderer::setDetailLayer(10); // debug: the light probes' fill alone
    if(commandArguments().find(L"--detail-finish"))retro::SoftwareRenderer::setDetailLayer(11); // debug: crystal (red), metal (blue), polish (grey)
    if(commandArguments().find(L"--minimap-cache-test"))return retro::MinimapCache::test()?0:35;
    if(auto arg=commandArguments().find(L"--perf-profile="))return perfProfile(arg+15);
    if(commandArguments().find(L"--perf-profile-census")){std::ofstream out("perf-census.txt");retro::Game::perfCensus(out);return out?0:21;}
    if(commandArguments().find(L"--neural-texture-runtime-test"))return neuralTextureRuntimeTest(W,H,commandArguments().find(L"--vulkan")!=nullptr);
    if(commandArguments().find(L"--stealth-test")){bool stealth=retro::Game::testStealth(),caution=retro::Game::testCaution();return stealth&&caution?0:21;}
    if(commandArguments().find(L"--exclusion-test"))return retro::Game::testExclusion()?0:21;
    if(commandArguments().find(L"--exclusion-authoring-test"))return retro::Game::testExclusionAuthoring()?0:21;
    if(commandArguments().find(L"--prologue-test"))return retro::Game::testPrologue()?0:21;
    if(commandArguments().find(L"--ui-inspection")){
     auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/ui-preview");
     renderer->captureUi(true);   // the overlay at the study's 1600 x 900, over the scene
     for(int view=0;view<28;++view){auto scene=retro::Game::uiInspection(view);if(view==22){auto before=retro::Game::uiInspection(0);renderer->render(before);}renderer->render(scene);const int cw=renderer->uiCanvasWidth(),ch=renderer->uiCanvasHeight();std::ofstream out(".build/ui-preview/view-"+std::to_string(view)+".ppm",std::ios::binary);out<<"P6\n"<<cw<<' '<<ch<<"\n255\n";for(int i=0;i<cw*ch;++i){auto p=renderer->uiCanvas()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(auto pack=commandArguments().valueOf(L"--map-walk=");!pack.empty())return retro::Game::walkCampaign(pack);
    if(auto arg=commandArguments().find(L"--map-audit=")){
     int level=_wtoi(arg+12);try{return retro::Game::auditMap(level)?0:21;}
     catch(const std::exception& e){std::ofstream("map-audit-"+std::to_string(level)+".txt")<<"ERROR loading map "<<level<<": "<<e.what()<<'\n';throw;}
    }
    if(commandArguments().find(L"--map-tour")){
     // Authored viewpoints through a rebuilt map: x, y, eye z (floor), yaw (deg), pitch.
     struct View{float x,y,z,yaw,pitch;};
     int level=0;if(auto arg=commandArguments().find(L"--map-tour="))level=_wtoi(arg+11);
     static const std::vector<View> tours[4]={
      {{3.5f,4.5f,0,0,0},{8,2.2f,0,60,-6},{12,5.5f,0,90,-4},{21.5f,6,0,180,-6},{11,8.6f,0,90,-8},{4.5f,12,0,0,-6},{8,15.5f,0,-60,-4},{21,8.9f,2.6f,180,-18},{20.5f,15.5f,0,-90,0},{2,15,0,90,-4},{2.5f,18,0,0,-4},{8,21.5f,0,-90,-4},{17,18,0,45,-6},{21.5f,19.5f,0,90,-4}},
      {},{},{}};
     const auto& views=tours[std::clamp(level,0,3)];
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/tour");
     for(size_t i=0;i<views.size();++i){const auto&v=views[i];
      auto scene=retro::Game::mapInspection({v.x,v.y},v.yaw*retro::kPi/180.f,v.pitch,level,true,v.z,true);
      renderer->render(scene);
      std::ofstream out(".build/tour/view-"+std::to_string(level)+"-"+std::to_string(i)+".ppm",std::ios::binary);out<<"P6\n"<<960<<' '<<540<<"\n255\n";
      for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
     }
     return 0;
    }
    if(auto arg=commandArguments().find(L"--residency=")){
     // Which chunks stream in at a map's spawn: the streaming footprint.
     int level=_wtoi(arg+12);const auto& def=retro::chunkDefinition(retro::WorldId::Campaign,level);
     auto game=retro::Game::mapInspection(def.playerStart,0,0,level,false,def.spawnHeight,true);std::ofstream out("residency.txt");
     for(int other=0;other<game.chunkCount();++other)if(other==level||game.chunkResident(other))out<<other<<' ';
     out<<'\n';return 0;
    }
    if(auto arg=commandArguments().find(L"--map-dump=")){
     // Every collision and render primitive of a map, for inspection.
     int level=_wtoi(arg+11);auto game=retro::Game::mapInspection({12,12},0,0,level,false,0,true);const auto& w=game.world();
     std::ofstream out("map-dump-"+std::to_string(level)+".txt");
     for(const auto& s:w.structures())out<<"S "<<s.x1<<' '<<s.y1<<' '<<s.x2<<' '<<s.y2<<" z "<<s.bottom<<' '<<s.top<<" rail "<<s.rail<<" mat "<<s.material<<'\n';
     for(const auto& f:w.fixtures())out<<"F "<<f.model<<" at "<<f.position.x<<' '<<f.position.y<<" base "<<f.base<<" size "<<f.width<<' '<<f.depth<<' '<<f.height<<" yaw "<<f.yaw<<" solid "<<f.solid<<'\n';
     // Model props: z is absolute, yaw turns the other way to a fixture's.
     for(const auto& c:game.clutter())if(c.model>=0)out<<"C "<<c.model<<" at "<<c.pos.x<<' '<<c.pos.y<<" z "<<c.z<<" size "<<c.dims[0]<<' '<<c.dims[1]<<' '<<c.dims[2]<<" yaw "<<c.yaw<<" tilt "<<c.pitch<<' '<<c.roll<<'\n';
     for(const auto& l:w.lights())out<<"L "<<l.position.x<<' '<<l.position.y<<" z "<<l.z<<" mount "<<int(l.mount)<<" yaw "<<l.yaw<<'\n';
     for(const auto& p:w.pipes())out<<"P "<<p.start.x<<' '<<p.start.y<<" -> "<<p.end.x<<' '<<p.end.y<<" z "<<p.z<<" r "<<p.radius<<" endZ "<<p.endZ<<'\n';
     for(size_t i=0;i<w.leads().size();++i){const auto& l=w.leads()[i];const auto& r=w.leadRopes()[i];out<<"LEAD "<<l.anchor.x<<' '<<l.anchor.y<<" z "<<l.anchor.z<<" prop "<<l.prop<<" length "<<l.length<<" live "<<l.live<<" torn "<<r.torn;if(!r.points.empty())out<<" tip "<<r.points.back().x<<' '<<r.points.back().y<<' '<<r.points.back().z;out<<'\n';}
     for(const auto& d:w.doors())out<<"D "<<d.left<<'-'<<d.right<<(d.alongY?" x ":" y ")<<d.y<<" z "<<d.z<<" transfer "<<d.transfer<<" entry "<<d.entry<<" swing "<<d.swinging<<'\n';
     for(const auto& t:w.terminals())out<<"T "<<t.position.x<<' '<<t.position.y<<" z "<<t.z<<" '"<<t.title<<"'\n";
     for(size_t i=0;i<w.layers().size();++i){out<<"LAYER "<<w.layers()[i].name<<" z "<<w.layers()[i].elevation<<'\n';for(auto& r:w.layers()[i].rows)out<<r<<'\n';}
     return 0;
    }
    if(auto arg=commandArguments().find(L"--map-shot=")){
     // One inspection frame: --map-shot=level,x,y,feet,yaw(deg),pitch[,creatures]
     int level=0,creatures=0;float x=0,y=0,z=0,yaw=0,pitch=0;
     swscanf_s(arg+11,L"%d,%f,%f,%f,%f,%f,%d",&level,&x,&y,&z,&yaw,&pitch,&creatures);
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!renderer->enableHardware())return 36;
     auto scene=retro::Game::mapInspection({x,y},yaw*retro::kPi/180.f,pitch,level,true,z,creatures==0);
     renderer->render(scene);std::filesystem::create_directories(".build/shot");
     std::ofstream out(".build/shot/shot.ppm",std::ios::binary);out<<"P6\n"<<960<<' '<<540<<"\n255\n";
     for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
     return 0;
    }
    if(commandArguments().find(L"--card-shot")){
     // The overhead markers on an alerted squad, near and far: .build/shot/card-near.ppm, card-far.ppm.
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!renderer->enableHardware())return 36;std::filesystem::create_directories(".build/shot");
     for(auto [name,distance]:{std::pair{"near",4.f},std::pair{"far",12.f}}){auto scene=retro::Game::cardInspection(distance);renderer->render(scene);
      std::ofstream out(std::string(".build/shot/card-")+name+".ppm",std::ios::binary);out<<"P6\n960 540\n255\n";
      for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--dialogue-shot")){
     // The conversation panel over a lit room: .build/shot/dialogue.ppm.
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!renderer->enableHardware())return 36;
     auto scene=retro::Game::dialogueInspection();renderer->render(scene);std::filesystem::create_directories(".build/shot");
     std::ofstream out(".build/shot/dialogue.ppm",std::ios::binary);out<<"P6\n960 540\n255\n";
     for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
     return scene.talking()?0:21;
    }
    if(commandArguments().find(L"--locker-view-test")){
     // The shut and the first frame out, rendered from inside the lockers of
     // maps 57 (west wall) and 59 (bunk room): frame by frame through the way
     // in, the picture across the frame the leaves meet (the view counts as
     // shut in) and across E may change by under 0.5 (mean absolute difference
     // per channel, 0-255): the leaves are the same pixels either side. The
     // frames around both are kept in .build/shot/locker-view-*.ppm.
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/shot");std::ofstream report("locker-view-test.txt");bool ok=true;
     struct Spot{int level;float x,y,yaw;};
     for(const Spot spot:{Spot{57,2.55f,3.47f,180},Spot{59,17.4f,15.25f,90}}){
      auto scene=retro::Game::mapInspection({spot.x,spot.y},spot.yaw*retro::kPi/180.f,0,spot.level,true,-999,true);scene.stowWeapon();
      std::vector<std::uint32_t> previous;auto frame=[&](const std::string& name,bool keep){renderer->render(scene);const auto*px=renderer->pixels();std::vector<std::uint32_t> now(px,px+960*540);double sum=0;
       if(!previous.empty())for(size_t k=0;k<now.size();++k)for(int shift:{0,8,16})sum+=std::abs(int(now[k]>>shift&255)-int(previous[k]>>shift&255));
       if(keep){std::ofstream out(".build/shot/locker-view-"+std::to_string(spot.level)+"-"+name+".ppm",std::ios::binary);out<<"P6\n960 540\n255\n";for(auto p:now){char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
       previous=std::move(now);return float(sum/(960.*540.*3.));};
      retro::InputState use{};use.use=true;frame("start",false);scene.update(use,1.f/60.f);frame("e",false);
      float across=-1,after=-1,still=0;int shutAt=-1;
      for(int i=1;i<=90;++i){const bool was=scene.lockerShutView()>=1;scene.update({},1.f/60.f);const bool now=scene.lockerShutView()>=1;
       char name[16];std::snprintf(name,sizeof(name),"j%03d",i);const float diff=frame(name,i>=50&&(shutAt<0||i<=shutAt+2)); // the frames round the shut
       if(!was&&now&&shutAt<0){shutAt=i;across=diff;}else if(shutAt>0&&i==shutAt+1)after=diff;else if(shutAt>0&&i>shutAt+1)still=std::max(still,diff);}
      // Out: E, and the frame it is drawn on.
      scene.update(use,1.f/60.f);const float out=frame("o000",true);float rise=0;for(int i=1;i<=8;++i){scene.update({},1.f/60.f);char name[16];std::snprintf(name,sizeof(name),"o%03d",i);rise=std::max(rise,frame(name,true));}
      const bool pass=shutAt>0&&across>=0&&across<.5f&&out<.5f;ok&=pass;
      report<<(pass?"PASS":"FAIL")<<" map "<<spot.level<<": the leaves meet on frame "<<shutAt<<" ("<<shutAt/60.f<<" s), the picture changes by "<<across<<" across it ("<<after<<" the frame after, at most "<<still<<" while shut); "
            <<"E changes it by "<<out<<", then at most "<<rise<<" a frame as the hands come up\n";
     }
     return ok?0:21;
    }
    if(auto arg=commandArguments().find(L"--map-shots=")){
     // Many inspection frames: each line "name level x y feet yaw(deg) pitch".
     // An optional trailing "fire N" fires the gun once and advances N frames;
     // "wait N" just advances N frames (title cards, timed sequences);
     // "set a,b,c" switches those states on first (powered plant, solved puzzles).
     // "caution N" puts the guard squads of that chunk on Caution, then waits N frames.
     // --clean-shots leaves out the hands and HUD. --play-size draws at the size the game is played at, which is
     // the only size a HUD can honestly be judged at.
     const bool played=commandArguments().find(L"--play-size")!=nullptr;const int W=played?retro::DisplayWidth:960,H=played?retro::DisplayHeight:540;
     std::wstring listPath(arg+12);std::ifstream list{std::filesystem::path(listPath)};std::string line;
     if(!list){std::ofstream("map-shots.txt")<<"ERROR: cannot open list file: "<<std::filesystem::path(listPath).string()<<'\n';return 21;}
     std::ofstream("map-shots.txt")<<"List: "<<std::filesystem::path(listPath).string()<<'\n';
     // --software draws them with the CPU rasteriser instead of Vulkan.
     auto renderer=std::make_unique<retro::SoftwareRenderer>(W,H);if(!commandArguments().find(L"--software")&&!renderer->enableHardware())return 36;
     renderer->setEnvironmentInspection(commandArguments().find(L"--clean-shots")!=nullptr);
     std::filesystem::create_directories(".build/shot");
     size_t captures=0;
     while(std::getline(list,line)){
      std::istringstream fields(line);std::string name,action;int level=0,frames=0;float x=0,y=0,z=0,yaw=0,pitch=0;
      if(!(fields>>name>>level>>x>>y>>z>>yaw>>pitch))continue;fields>>action;
      auto scene=retro::Game::mapInspection({x,y},yaw*retro::kPi/180.f,pitch,level,true,z,true);
      if(action=="set"){std::string states;fields>>states;std::istringstream each(states);std::string state;
       while(std::getline(each,state,',')){auto eq=state.find('=');scene.setState(retro::stateId(state.substr(0,eq)),eq==std::string::npos?1:std::stoi(state.substr(eq+1)));}action="wait";frames=2; // set a,b=5000: states on, or to a value (a timer's clock)
       // ...then optionally another action and its frames ("set md_triage_dark pistol-light 30"); a trailing watch stays put.
       const auto mark=fields.tellg();std::string next;if(fields>>next&&next!="watch"){action=next;fields>>frames;}else{fields.clear();fields.seekg(mark);}}
      else fields>>frames;
      if(action=="caution"){for(size_t i=0;i<scene.npcActors().size();++i)if(scene.npcActors()[i].level==scene.level())scene.startGuardCaution(i);action="wait";}
      if(action=="fire"){scene.update({},1.f/60.f);scene.equipWeapon(retro::WeaponId::Shotgun);int loaded=scene.player().pool(retro::WeaponId::Shotgun).loaded;retro::InputState fire{};fire.fire=true;scene.update(fire,.02f);
       const int after=scene.player().pool(retro::WeaponId::Shotgun).loaded;const bool fired=after<loaded;std::ofstream("map-shots.txt",std::ios::app)<<(fired?"SHOTGUN ":"FAILED SHOTGUN ")<<name<<" loaded "<<loaded<<" -> "<<after<<'\n';if(!fired)return 21;
       for(int i=0;i<frames;++i)scene.update({},1.f/60.f);}
      // "sidearms N": the level's sidearm carriers killed, N frames for them to fall beside their pistols.
      else if(action=="sidearms"){scene.downSidearmCarriers();scene.stowWeapon();for(int i=0;i<frames;++i)scene.update({},1.f/60.f);std::ofstream("map-shots.txt",std::ios::app)<<"SIDEARMS "<<name<<' '<<scene.droppedSidearms().size()<<'\n';}
      // "pistol N": the handgun granted and drawn, N frames held; "pistol-fire N" fires it first.
      // "pistol-reload N" fires five and starts a magazine change N frames before the picture; "pistol-empty N"
      // fires the magazine dry first (the longer reload, the slide released at the end);
      // "pistol-sprint N" runs forward N frames; "pistol-switch N" draws it from the shotgun,
      // N frames into the switch; "pistol-light N" holds it with the torch on.
      // "pistol-switch-out N" puts it away for the shotgun, "pistol-holster N" for the fists,
      // and "pistol-from-fists N" draws it from empty hands, each N frames in.
      else if(action.rfind("pistol",0)==0){scene.update({},1.f/60.f);scene.grantHandgun(36);
       if(action=="pistol-switch"){scene.equipWeapon(retro::WeaponId::Shotgun);for(int i=0;i<30;++i)scene.update({},1.f/60.f);scene.selectWeapon(retro::WeaponId::Handgun);}
       else if(action=="pistol-from-fists"){scene.equipWeapon(retro::WeaponId::Fists);for(int i=0;i<30;++i)scene.update({},1.f/60.f);scene.selectWeapon(retro::WeaponId::Handgun);}
       else scene.equipWeapon(retro::WeaponId::Handgun);
       if(action=="pistol-switch-out"||action=="pistol-holster"){for(int i=0;i<30;++i)scene.update({},1.f/60.f);scene.selectWeapon(action=="pistol-holster"?retro::WeaponId::Fists:retro::WeaponId::Shotgun);}
       if(action=="pistol-light"){scene.giveQuestItem(retro::Game::Flashlight);scene.setState(retro::stateId("flashlight_on"),1);}
       int loaded=scene.player().pool(retro::WeaponId::Handgun).loaded;retro::InputState fire{};fire.fire=true;
       if(action=="pistol-fire")scene.update(fire,.02f);
       // A tactical change spends five rounds first; an empty one the whole magazine.
       if(action=="pistol-reload"||action=="pistol-empty")for(int shot=0;shot<40&&scene.player().pool(retro::WeaponId::Handgun).loaded>(action=="pistol-empty"?0:7);++shot){scene.update(fire,.02f);for(int i=0;i<14;++i)scene.update({},1.f/60.f);}
       if(action=="pistol-reload"||action=="pistol-empty"){retro::InputState reload{};reload.reload=true;scene.update(reload,1.f/60.f);}
       const int after=scene.player().pool(retro::WeaponId::Handgun).loaded;
       const bool ok=action=="pistol-switch"?scene.weaponSwitchTarget()==retro::WeaponId::Handgun:action=="pistol-switch-out"?scene.weaponSwitchTarget()==retro::WeaponId::Shotgun:action=="pistol-holster"?!scene.weaponEquipped():action=="pistol-from-fists"?scene.activeFirearm()==retro::WeaponId::Handgun&&scene.weaponSwitchPhase()==2:scene.activeFirearm()==retro::WeaponId::Handgun&&(action!="pistol-fire"||after<loaded)&&(action!="pistol-reload"&&action!="pistol-empty"||scene.reloading());
       std::ofstream("map-shots.txt",std::ios::app)<<(ok?"HANDGUN ":"FAILED HANDGUN ")<<action<<' '<<name<<" loaded "<<loaded<<" -> "<<after<<'\n';if(!ok)return 21;
       retro::InputState run{};run.forward=action=="pistol-sprint";run.sprint=run.forward;
       for(int i=0;i<frames;++i)scene.update(run,1.f/60.f);}
      else{scene.stowWeapon();
       // "hide N": E at the locker in front, then N frames looking out of it.
       if(action=="hide"){retro::InputState use{};use.use=true;scene.update(use,1.f/60.f);action="wait";}
       // "shut N": the map's doors shut again (every inspection opens them), then N frames.
       if(action=="shut"){scene.shutDoors();action="wait";}
       // "swing N": the doors shut, then set opening, N frames into the swing.
       // "ajar P": every door held still P percent open (a mid-swing leaf for inspection).
       if(action=="swing"||action=="ajar"){scene.shutDoors();auto&world=const_cast<retro::World&>(scene.world());for(int i=0;i<int(world.doors().size());++i)world.setDoor(i,action=="ajar"?std::min(frames/100.f,world.doors()[size_t(i)].maxOpen):0.f,action=="swing");if(action=="ajar")frames=0;action="wait";}
       // Locker sequences, each from shut in (E, then 70 frames for the way in):
       // "out N" E again, N frames; "peek D" the head turned D degrees;
       // "yank N" the nearest guard is put at the doors and hauls them out, N frames; "knock N" LMB, N frames.
       // "burst N": the nearest guard stands at the doors checking them and the player bursts out into him, N frames.
       // "use N": press E at what is in reach (a note, a screen), then N frames.
       if(action=="use"){retro::InputState use{};use.use=true;scene.update(use,1.f/60.f);for(int i=0;i<frames;++i)scene.update({},1.f/60.f);frames=0;}
       if(action=="out"||action=="peek"||action=="yank"||action=="knock"||action=="burst"){retro::InputState use{};use.use=true;scene.update(use,1.f/60.f);for(int i=0;i<70;++i)scene.update({},1.f/60.f);
        if(action=="burst"){scene.stageLockerBurst();scene.update(use,1.f/60.f);}
        if(action=="out")scene.update(use,1.f/60.f);
        if(action=="peek"){retro::InputState look{};look.mouseDx=decltype(look.mouseDx)(frames*retro::kPi/180.f/.0022f);scene.update(look,1.f/60.f);frames=2;}
        if(action=="yank")scene.stageLockerCatch();
        if(action=="knock"){retro::InputState knock{};knock.fire=true;scene.update(knock,1.f/60.f);}
        action="wait";}
       // "caught N": hide, then the nearest guard comes for that locker as a witness (walk, reach, haul).
       // "stow N": the nearest guard knocked out and dragged behind the player, then E stows him.
       // "reach N": as caught, but he starts a few steps off the doors (the walk up, stop, reach and haul in 2-3 s).
       // "tumble N": stow, 100 frames, then the nearest guard, a few steps off, checks that locker and the body falls out.
       if(action=="caught"||action=="reach"){retro::InputState use{};use.use=true;scene.update(use,1.f/60.f);scene.inspectLockerGuard(false,action=="reach");action="wait";}
       if(action=="stow"||action=="tumble"){scene.inspectLockerGuard(true);retro::InputState use{};use.use=true;scene.update(use,1.f/60.f);
        if(action=="tumble"){for(int i=0;i<100;++i)scene.update({},1.f/60.f);scene.inspectLockerGuard(false,true);}
        action="wait";}
       // "flee N [back|left|right] [K]": wait (up to 10 s) for a guard to have the player, run
       // that way K frames (default back, 50), then N frames: the ALERT latch, EVASION, Caution.
       if(action=="flee"){std::string way="back";int run=50;fields>>way>>run;for(int i=0;i<600&&scene.guardAlarm()!=retro::Game::AlarmAlert;++i)scene.update({},1.f/60.f);
        retro::InputState step{};step.sprint=true;step.back=way=="back";step.left=way=="left";step.right=way=="right";for(int i=0;i<run;++i)scene.update(step,1.f/60.f);action="wait";}
       if(action=="wait")for(int i=0;i<frames;++i)scene.update({},1.f/60.f);}
      // A trailing "watch x y feet yaw pitch" draws the result from that fixed
      // observer instead of the player's eyes (a guard at the doors, a stow),
      // without the player's fists and HUD, which are not the observer's.
      std::string watch;float wx=0,wy=0,wz=0,wyaw=0,wpitch=0;const bool watching=fields>>watch&&watch=="watch"&&fields>>wx>>wy>>wz>>wyaw>>wpitch;
      if(watching)scene.inspectLockerWatch({wx,wy},wz,wyaw*retro::kPi/180.f,wpitch);
      renderer->setEnvironmentInspection(watching||commandArguments().find(L"--clean-shots")!=nullptr);
      renderer->render(scene);++captures;
      std::ofstream out(".build/shot/"+name+".ppm",std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int k=0;k<W*H;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
     }
     std::ofstream("map-shots.txt",std::ios::app)<<"Rendered "<<captures<<" views; post="<<retro::SoftwareRenderer::postProcessing()<<" pixel="<<retro::SoftwareRenderer::pixelLighting()<<'\n';
     return 0;
    }
    if(auto arg=commandArguments().find(L"--map-sweep=")){
     // Every reachable 3 m block of a map (map-views-N.txt from --map-audit),
     // photographed facing north, east, south and west.
     int level=_wtoi(arg+12);std::ifstream list("map-views-"+std::to_string(level)+".txt");
     if(!list){std::ofstream("map-sweep.txt")<<"ERROR: cannot open list file map-views-"<<level<<".txt\n";return 21;}
     auto renderer=std::make_unique<retro::SoftwareRenderer>(640,360);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/sweep");float x,y,z;int index=0;
     while(list>>x>>y>>z){
      for(int facing=0;facing<4;++facing){
       auto scene=retro::Game::mapInspection({x,y},facing*retro::kPi*.5f,-4,level,true,z,true);
       renderer->render(scene);
       std::ofstream out(".build/sweep/"+std::to_string(level)+"-"+std::to_string(index)+"-"+std::to_string(facing)+".ppm",std::ios::binary);out<<"P6\n"<<640<<' '<<360<<"\n255\n";
       for(int k=0;k<640*360;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
      }
      std::ofstream(".build/sweep/"+std::to_string(level)+"-"+std::to_string(index)+".txt")<<x<<' '<<y<<' '<<z;
      ++index;
     }
     return 0;
    }
    if(commandArguments().find(L"--prologue-inspection")){
     const int width=commandArguments().find(L"--native-capture")?1920:960,height=commandArguments().find(L"--native-capture")?1080:540;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/prologue-preview");
     for(int stage=0;stage<15;++stage){auto scene=retro::Game::prologueInspection(stage);renderer->render(scene);std::ofstream out(".build/prologue-preview/view-"+std::to_string(stage)+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(auto pack=commandArguments().find(L"--zone-pack="))retro::Game::s_zoneInspectionPack=pack+12;
    if(auto arg=commandArguments().find(L"--zone-shots=")){
     // Exclusion Zone views: each line "name map x y yaw(deg) pitch [lift m]".
     // --no-impostors renders the same views with every real mesh (A/B for
     // Painterly Horizon LOD); the atlases are written beside the views.
     std::ifstream list{std::filesystem::path(arg+13)};std::string line;
     if(!list){std::ofstream("zone-shots.txt")<<"ERROR: cannot open list file: "<<std::filesystem::path(arg+13).string()<<'\n';return 21;}
     std::ofstream("zone-shots.txt")<<"List: "<<std::filesystem::path(arg+13).string()<<'\n';
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/shot");
     while(std::getline(list,line)){
      std::istringstream fields(line);std::string name;int level=0;float x=0,y=0,yaw=0,pitch=0,lift=0;
      if(!(fields>>name>>level>>x>>y>>yaw>>pitch))continue;fields>>lift;
      // An optional "storm S": the view S seconds into the campaign's ash storm.
      std::string action;float stormAt=-1;if(fields>>action&&action=="storm")fields>>stormAt;
      auto scene=retro::Game::zoneInspection(level,{x,y},yaw,pitch,lift);
      if(const auto*cycle=scene.stormCycle();cycle&&stormAt>=0){scene.setState(retro::stateId("storm_clock"),cycle->calmMs+cycle->warningMs+int(stormAt*1000));scene.setState(retro::stateId("storm_phase"),2);}
      renderer->render(scene);
      std::ofstream out(".build/shot/"+name+".ppm",std::ios::binary);out<<"P6\n"<<960<<' '<<540<<"\n255\n";
      for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
      if(std::getenv("RM_STRAY"))renderer->dumpBakes(".build/shot/"+name+".bakes.txt");
     }
     if(std::getenv("RM_STRAY"))return 0;
     // Steady-state frame cost of each view (static caches warm), for A/B runs.
     {std::ifstream again{std::filesystem::path(arg+13)};if(!again){std::ofstream("zone-shots.txt",std::ios::app)<<"ERROR: cannot reopen list file for timings\n";return 21;}std::ofstream timing(std::string(".build/shot/timing")+(retro::SoftwareRenderer::s_impostors?"":"-real")+".txt");
      while(std::getline(again,line)){std::istringstream fields(line);std::string name;int level=0;float x=0,y=0,yaw=0,pitch=0,lift=0;
       if(!(fields>>name>>level>>x>>y>>yaw>>pitch))continue;fields>>lift;auto scene=retro::Game::zoneInspection(level,{x,y},yaw,pitch,lift);
       for(int i=0;i<5;++i)renderer->render(scene);auto start=std::chrono::steady_clock::now();std::array<double,3> stages{};
       for(int i=0;i<40;++i){renderer->render(scene);auto s=renderer->frameStages();for(int k=0;k<3;++k)stages[size_t(k)]+=s[size_t(k)]/40;}
       timing<<name<<' '<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/40<<" ms (scene "<<stages[0]<<", gpu "<<stages[1]<<", present "<<stages[2]<<")\n";
       // --perf-variants: the same view with the post pass, then per-pixel
       // lighting (lamps and sun cascades), switched off, to find the cost.
       if(commandArguments().find(L"--perf-variants"))for(int variant=0;variant<2;++variant){
        applyRenderSwitches(variant==0,variant==1);
        for(int i=0;i<5;++i)renderer->render(scene);double gpu=0;for(int i=0;i<20;++i){renderer->render(scene);gpu+=renderer->frameStages()[1]/20;}
        timing<<"  without "<<(variant?"pixel lighting":"post")<<" (post="<<retro::SoftwareRenderer::postProcessing()<<", pixel="<<retro::SoftwareRenderer::pixelLighting()<<"): gpu "<<gpu<<'\n';
        applyRenderSwitches();}}}
     renderer->saveImpostors(".build/shot/impostor");
     return 0;
    }
    if(commandArguments().find(L"--exclusion-inspection")){
     constexpr int width=960,height=540;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     const bool dumpCascades=commandArguments().find(L"--sun-cascades")!=nullptr;
     std::filesystem::create_directories(".build/exclusion-preview");std::ofstream report(".build/exclusion-preview/runtime.txt");report<<renderer->hardwareName()<<'\n';
     for(int stage:{0,1,2,3,4,5,6,7,8,9,10,11,13,14,15,16}){auto scene=retro::Game::exclusionInspection(stage);renderer->render(scene);if(dumpCascades&&stage==13)renderer->saveSunCascades(".build/exclusion-preview/cascade");std::ofstream out(".build/exclusion-preview/view-"+std::to_string(stage)+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}report<<"view "<<stage<<" health="<<scene.player().health<<" npcs="<<scene.npcActors().size()<<" gripError="<<renderer->gripError()<<'\n';}
     return 0;
    }
    if(commandArguments().find(L"--guard-combat-test"))return retro::Game::testGuardCombat()?0:21;
    if(commandArguments().find(L"--terrain-query-test")){
     bool passed=retro::World::testCollisionCandidates();
     std::ofstream("terrain-query-test.txt")<<(passed?"PASS":"FAIL")<<": indexed collision queries match the full reference\n";
     return passed?0:21;
    }
    if(commandArguments().find(L"--ai-query-test"))return retro::Game::testAiQueryBatch()?0:21;
    if(commandArguments().find(L"--ai-decision-test"))return retro::Game::testAiDecisionClock()?0:21;
    if(commandArguments().find(L"--guard-tactics-test"))return retro::Game::testGuardTactics()?0:21;
    if(commandArguments().find(L"--guard-policy-test"))return retro::Game::testGuardPolicy()?0:21;
    if(commandArguments().find(L"--guard-defense-test"))return retro::Game::testGuardDefense()?0:21;
    if(commandArguments().find(L"--guard-pursuit-test"))return retro::Game::testGuardPursuit()?0:21;
    if(commandArguments().find(L"--guard-actions-test"))return retro::Game::testGuardActions()?0:21;
    if(commandArguments().find(L"--guard-roles-test"))return retro::Game::testGuardRoles()?0:21;
    if(commandArguments().find(L"--guard-table-test"))return retro::Game::testGuardTable()?0:21;
    if(commandArguments().find(L"--nav-graph-test"))return retro::Game::testNavGraph()?0:21;
    if(commandArguments().find(L"--summon-test")){
        std::ofstream report("summon-test.txt");
        return retro::Game::testSummon(report)?0:21;
    }
    if(commandArguments().find(L"--creature-behaviour-test"))return retro::Game::testCreatureBehaviour()?0:21;
    if(commandArguments().find(L"--engine-regression-test"))return retro::Game::testEngineRegression()?0:21;
    if(commandArguments().find(L"--gameplay-fixes-test"))return retro::Game::testGameplayFixes()?0:21;
    if(commandArguments().find(L"--gameplay-rendering-test"))return retro::SoftwareRenderer::testGameplayRendering()?0:21;
    if(commandArguments().find(L"--carcass-test"))return retro::Carcass::test()?0:21;
    // A creature at the locker (the knock, the doors torn open, the hold, thrown off) for
    // each kind with hands, drawn from the player's eyes into .build/locker-capture.
    if(commandArguments().find(L"--locker-capture-shots")){
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!commandArguments().find(L"--software")&&!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/locker-capture");std::ofstream log("locker-capture-shots.txt");
     auto shot=[&](retro::Game& scene,const std::string& name){for(int i=0;i<3;++i)renderer->render(scene);std::ofstream out(".build/locker-capture/"+name+".ppm",std::ios::binary);out<<"P6\n960 540\n255\n";
      for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}};
     retro::InputState use{};use.use=true;retro::InputState knock{};knock.fire=true;const float frame=1.f/60;
     for(int kind:{int(retro::CreatureKind::Mutant),int(retro::CreatureKind::Transformed),int(retro::CreatureKind::Snatcher),int(retro::CreatureKind::Warden)}){
      auto scene=retro::Game::lockerCaptureScene(kind);const std::string tag=retro::creatureTraits(retro::CreatureKind(kind)).name;
      scene.update(use,frame);for(int i=0;i<75;++i)scene.update({},frame);scene.update(knock,frame);
      int waited=0;for(;waited<60*20&&scene.captureStruggle()<0;++waited)scene.update({},frame);
      log<<tag<<": hidden "<<(scene.hiddenLocker()>=0)<<", held after "<<waited*frame<<" s\n";if(scene.captureStruggle()<0)continue;
      shot(scene,tag+"-0-grab");for(int i=0;i<20;++i)scene.update({},frame);shot(scene,tag+"-1-held");
      for(int i=0;i<45;++i)scene.update(i%8<4?use:retro::InputState{},frame);shot(scene,tag+"-2-struggle");
      int mashed=0;for(;mashed<60*10&&scene.captureStruggle()>=0;++mashed)scene.update(mashed%8<4?use:retro::InputState{},frame);
      for(int i=0;i<30;++i)scene.update({},frame);shot(scene,tag+"-3-free");log<<"  thrown off after "<<mashed*frame<<" s more, health "<<scene.player().health<<"\n";}
     return 0;
    }
    // R-117's staged kill in Containment A (chunk 96), stepped at 60 Hz and drawn every quarter
    // second from the player's way in, then up close on the body: .build/chimera-kill/NNN.ppm.
    if(commandArguments().find(L"--chimera-kill-frames")){
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!commandArguments().find(L"--software")&&!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/chimera-kill");std::ofstream log("chimera-kill-frames.txt");
     auto shot=[&](retro::Game& scene,int n){renderer->render(scene);char name[64];std::snprintf(name,sizeof name,".build/chimera-kill/%03d.ppm",n);std::ofstream out(name,std::ios::binary);out<<"P6\n960 540\n255\n";
      for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}};
     auto scene=retro::Game::chimeraStage(96,{6.4f,12.6f},-15,-.07f,-6);int n=0;const float frame=1.f/60;
     const int step=filmStep();   // RM_FILM_STEP: 60 Hz ticks between frames (15 = four a second; 2 = 30 fps, for the trailer)
     for(int i=0;i<60*24;++i){scene.chimeraFilm(scene.elapsed()>15.5f);scene.update({},frame);if(i%step==0){shot(scene,n++);log<<n-1<<' '<<scene.chimeraFilmLine()<<'\n';}}
     return 0;
    }
    // --film=LIST (capture only, for the trailers): one live scene stepped at 60 Hz with the player held at an
    // anchor, each frame drawn clean from its own camera into .build/film/NAME.ppm, with film-log.txt naming
    // where every creature of the chunk is. Lines: "stage LEVEL X Y FEET YAW PITCH [a,b,c]" (Game::chimeraStage,
    // the anchor) or "machine N" (Game::machineScene) first; then "anchor X Y FEET YAW PITCH", "set a,b,c",
    // "torch", "shut", "door I OPEN [swing]", "tick N", and "f NAME TICKS X Y FEET YAW PITCH" (step, then draw).
    // "custom MAP X Y FEET YAW PITCH FILE" first films a custom campaign (FILE, the rest of the line; MAP its
    // map, the anchor map-local): the Campaign Builder's Film cameras write such a list. --film-out=DIR puts
    // the frames there instead of .build/film. The Filmmaker's keyed takes add "pose aK|eK X Y FEET YAW CLIP PHASE"
    // (a person or creature held for the take, game/FilmPuppet.h; "pose aK off" lets go) and an optional last
    // field on "f": the lens's field of view in degrees across (0 or none: the game's own).
    if(auto arg=commandArguments().find(L"--film=")){
     std::ifstream list{std::filesystem::path(arg+7)};if(!list)return 21;std::vector<std::string> lines;for(std::string l;std::getline(list,l);)lines.push_back(l);
     if(lines.empty())return 21;
     std::istringstream head(lines[0]);std::string kind;int level=0;float hx=0,hy=0,hz=0,hyaw=0,hpitch=0;std::string sets;head>>kind;
     if(kind=="machine")head>>level;else if(!(head>>level>>hx>>hy>>hz>>hyaw>>hpitch))return 21;
     std::shared_ptr<retro::CustomCampaign> custom;
     if(kind=="custom"){std::string file;std::getline(head,file);while(!file.empty()&&(file.front()==' '||file.front()=='\t'))file.erase(0,1);while(!file.empty()&&(file.back()=='\r'||file.back()==' '))file.pop_back();
      try{custom=std::make_shared<retro::CustomCampaign>(*retro::loadCustomCampaignFile(std::filesystem::u8path(file)));if(level<0||level>=int(custom->maps.size()))throw std::runtime_error("no map "+std::to_string(level));custom->startMap=level;}
      catch(const std::exception& e){std::ofstream("film-log.txt")<<"ERROR: "<<file<<": "<<e.what()<<'\n';return 21;}}
     else head>>sets;
     // "game LEVEL X Y FEET YAW PITCH [a,b,c]": the staged scene saved and loaded into a fresh game, so it plays
     // as the game does (not an inspection camera): Claire's body under the camera, the replay camera can see her.
     auto make=[&]{if(kind=="machine")return retro::Game::machineScene(level);
      if(custom){retro::Game fresh(custom);fresh.update({},1.f/60);fresh.inspectLockerWatch({hx,hy},hz,hyaw*retro::kPi/180.f,hpitch);return fresh;}
      auto staged=retro::Game::chimeraStage(level,{hx,hy},hz,hyaw*retro::kPi/180.f,hpitch);
      if(kind!="game")return staged;std::filesystem::create_directories(".build/filmsave");staged.setSaveDirectory(L".build/filmsave");
      {std::istringstream each(sets);std::string st;while(std::getline(each,st,',')){auto eq=st.find('=');if(!st.empty())staged.setState(retro::stateId(st.substr(0,eq)),eq==std::string::npos?1:std::stoi(st.substr(eq+1)));}}
      staged.saveSlot(0);retro::Game fresh;fresh.setAsyncLoads(false);fresh.setSaveDirectory(L".build/filmsave");fresh.loadSlot(0);return fresh;};
     retro::Game scene=make();
     auto apply=[&](const std::string& states){std::istringstream each(states);std::string s;while(std::getline(each,s,',')){auto eq=s.find('=');if(!s.empty())scene.setState(retro::stateId(s.substr(0,eq)),eq==std::string::npos?1:std::stoi(s.substr(eq+1)));}};
     apply(sets);
     float ax=scene.player().pos.x,ay=scene.player().pos.y,az=scene.player().z,ayaw=scene.player().angle,apitch=scene.player().pitch;
     auto renderer=std::make_unique<retro::SoftwareRenderer>(960,540);if(!commandArguments().find(L"--software")&&!renderer->enableHardware())return 36;
     std::filesystem::path filmDir=".build/film";if(auto out=commandArguments().find(L"--film-out="))filmDir=out+11;
     renderer->setEnvironmentInspection(true);std::filesystem::create_directories(filmDir);std::ofstream log("film-log.txt");
     // Gameplay takes (capture only): "play" lets go of the anchor and the player is driven by input; "hud 1"
     // draws the hands and HUD; "rec NAME" draws every second tick from the player's eyes into
     // .build/film/NAME_NNNN.ppm until "stop", and logs each tick's game sounds to film-sounds.txt (tick, sound,
     // gain) for the mix. Input: "in N KEYS [MDX MDY]" (KEYS a comma list of w,a,s,d,sprint,crouch,jump,fire,
     // use,reload,flash,guard,subdue,1,2,3 or '-'; fire/use/reload/flash/1-3 press on the first tick only);
     // "look T N [KEYS]" eases the view onto a target over N ticks, "track T N [KEYS]" follows it (T: eK an enemy's
     // chest, hK its head, nK a person's chest, gK his head, or x,y,z); "pos X Y FEET YAW PITCH" puts the player
     // there; "weapon shotgun|handgun|fists"; "reach" / "yank" stage the nearest guard coming for the locker;
     // "census" logs every creature and person in the chunk.
     bool play=false,recording=false;int recFrame=0,ticks=0;std::string recName;std::ofstream soundLog("film-sounds.txt");
     bool camSet=false;float camX=0,camY=0;std::vector<retro::FilmPuppet> puppets;
     auto drawTo=[&](const std::string& name){
      // The replay camera: a fixed point in the room, turned on the player (the renderer's body orbit, aimed there).
      if(camSet){const auto&pl=scene.player();const float dx=camX-pl.pos.x,dy=camY-pl.pos.y;renderer->setBodyOrbit(std::max(.5f,std::hypot(dx,dy)),retro::wrapAngle(std::atan2(dy,dx)-pl.angle));}
      renderer->render(scene);if(camSet)renderer->setBodyOrbit(0,0);std::ofstream out(filmDir/(name+".ppm"),std::ios::binary);out<<"P6\n960 540\n255\n";for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}};
     auto hold=[&]{if(!play)scene.inspectLockerWatch({ax,ay},az,ayaw,apitch);};
     auto step=[&](const retro::InputState& in){hold();scene.update(in,1.f/60.f);retro::applyFilmPuppets(scene,puppets);++ticks;
      for(const auto&s:scene.sounds())soundLog<<ticks<<' '<<(recording?recName:std::string("-"))<<' '<<recFrame<<' '<<int(s.sound)<<' '<<s.gain<<' '<<s.pitch<<' '<<(s.spatial?std::hypot(s.position.x-scene.player().pos.x,s.position.y-scene.player().pos.y):0.f)<<'\n';
      if(recording&&ticks%2==0){char n[32];std::snprintf(n,sizeof n,"_%04d",recFrame++);drawTo(recName+n);}};
     auto tick=[&](int n){for(int i=0;i<n;++i)step({});};
     auto keysOf=[&](const std::string& keys,bool first){retro::InputState in{};std::istringstream each(keys);std::string k;while(std::getline(each,k,',')){
       if(k=="w")in.forward=true;else if(k=="s")in.back=true;else if(k=="a")in.left=true;else if(k=="d")in.right=true;else if(k=="sprint")in.sprint=true;else if(k=="crouch")in.crouch=true;else if(k=="guard")in.guard=true;
       else if(first){if(k=="fire")in.fire=true;else if(k=="use")in.use=true;else if(k=="reload")in.reload=true;else if(k=="flash")in.flashlight=true;else if(k=="jump")in.jump=true;else if(k=="subdue")in.subdue=true;else if(k=="1"||k=="2"||k=="3")in.choice=k[0]-'0';}}
      return in;};
     auto target=[&](const std::string& t,retro::Point3& p)->bool{if(t.size()<2)return false;const char c=t[0];
      if(c=='e'||c=='h'){const auto&foes=scene.chunkEnemies(scene.level());const size_t k=std::stoul(t.substr(1));if(k>=foes.size())return false;const auto&q=foes[k];p={q.pos.x,q.pos.y,q.z+(q.bodyTop()-q.z)*(c=='h'?.85f:.55f)};return true;}
      if(c=='n'||c=='g'){const size_t k=std::stoul(t.substr(1));if(k>=scene.npcActors().size())return false;const auto&a=scene.npcActors()[k].pose;p={a.position.x,a.position.y,a.z+(c=='g'?1.6f:1.15f)};return true;}
      float x=0,y=0,z=0;if(std::sscanf(t.c_str(),"%f,%f,%f",&x,&y,&z)==3){p={x,y,z};return true;}return false;};
     auto aimInput=[&](retro::InputState& in,const retro::Point3& p,float u){const auto&pl=scene.player();const float eye=pl.z+pl.eye;
      const float yaw=std::atan2(p.y-pl.pos.y,p.x-pl.pos.x),pitch=std::atan2(p.z-eye,std::hypot(p.x-pl.pos.x,p.y-pl.pos.y))*140.f;const float sens=scene.settings().sensitivity;
      // A steady hand: at most 1.6 degrees and 2.5 pitch units a tick, so the weapon's sway never throws it about.
      const float dyaw=std::clamp(retro::wrapAngle(yaw-pl.angle)*u,-.028f,.028f),dpitch=std::clamp((pitch-pl.pitch)*u,-2.5f,2.5f);
      in.mouseDx=dyaw/(.0022f*sens);in.mouseDy=-dpitch/(.308f*sens)*(scene.settings().invertMouse?-1.f:1.f);};
     for(size_t li=1;li<lines.size();++li){std::istringstream f(lines[li]);std::string op;if(!(f>>op)||op[0]=='#')continue;
      if(op=="play"){play=true;continue;}
      if(op=="pose"){retro::FilmPuppet p;if(retro::readFilmPuppet(f,p)){retro::holdFilmPuppet(puppets,p);retro::applyFilmPuppet(scene,p);}else log<<"pose: unreadable: "<<lines[li]<<'\n';continue;}
      if(op=="anim"){if(!retro::readFilmAnim(f,scene.level(),scene.m_animPreview))log<<"anim: unreadable: "<<lines[li]<<'\n';continue;}
      if(op=="portrait"){int on=0;f>>on;renderer->setFilmPortrait(on==1);continue;}
      if(op=="hud"){int on=1;f>>on;renderer->setEnvironmentInspection(!on);continue;}
      if(op=="rec"){f>>recName;recFrame=0;recording=true;continue;}
      if(op=="stop"){recording=false;continue;}
      // "cam rel BEARING DIST": the replay camera that far off the player's facing (0 ahead, 90 left), pulled in
      // until it can see the player's chest; "cam off".
      // "cam auto DIST [B1 B2 ...]": the first of those bearings (default a fan from ahead-left round to behind)
      // with DIST m clear of walls and props; failing that, the bearing with the most room.
      if(op=="cam"&&f.peek()!=EOF){const auto mark=f.tellg();std::string x;f>>x;if(x=="auto"){float dist=3;f>>dist;std::vector<float> bearings;for(float b;f>>b;)bearings.push_back(b);
        if(bearings.empty())bearings={50,-50,80,-80,30,-30,110,-110,140,-140,180,0};const auto&pl=scene.player();const auto&w=scene.world();float best=-1,bestA=0;
        for(float b:bearings){const float a=pl.angle+b*retro::kPi/180.f;float d=0;for(float r=.6f;r<=dist+.01f;r+=.1f){const retro::Vec2 c{pl.pos.x+std::cos(a)*r,pl.pos.y+std::sin(a)*r};if(!w.rayClear(pl.pos,pl.z+1.f,c,pl.z+1.f)||!w.fits(c.x-.2f,c.y-.2f,pl.z+.8f,.4f)||!w.fits(c.x+.2f,c.y+.2f,pl.z+.8f,.4f)||!w.fits(c.x-.2f,c.y+.2f,pl.z+.8f,.4f)||!w.fits(c.x+.2f,c.y-.2f,pl.z+.8f,.4f))break;d=r;}
         if(d>best+.3f){best=d;bestA=a;}if(d>=dist-.05f)break;}
        const float d=std::max(.8f,best-.3f);camX=pl.pos.x+std::cos(bestA)*d;camY=pl.pos.y+std::sin(bestA)*d;camSet=true;log<<"cam auto "<<camX<<' '<<camY<<" ("<<d<<" m at "<<(bestA-pl.angle)*180.f/retro::kPi<<")\n";continue;}
       f.clear();f.seekg(mark);}
      if(op=="cam"){std::string x;f>>x;if(x=="off")camSet=false;else if(x=="rel"){float bearing=0,dist=3;f>>bearing>>dist;const auto&pl=scene.player();const auto&w=scene.world();
        const float a=pl.angle+bearing*retro::kPi/180.f;float d=dist;for(;d>.8f;d-=.1f){const retro::Vec2 c{pl.pos.x+std::cos(a)*d,pl.pos.y+std::sin(a)*d};if(w.rayClear(pl.pos,pl.z+1.f,c,pl.z+1.f)&&w.fits(c.x,c.y,pl.z+.3f,.4f))break;}
        camX=pl.pos.x+std::cos(a)*d;camY=pl.pos.y+std::sin(a)*d;camSet=true;log<<"cam "<<camX<<' '<<camY<<" ("<<d<<" m)\n";}
       else{camX=std::stof(x);f>>camY;camSet=true;}continue;}
      // "near T R [DEG]": the player put R m from the target, facing it, at the first bearing (from DEG, in 20 degree
      // steps) with a clear line to it and room to stand.
      if(op=="near"){std::string t;float r=5,deg=0;f>>t>>r>>deg;retro::Point3 p{};if(!target(t,p))continue;const auto&w=scene.world();bool found=false;
       for(int k=0;k<54&&!found;++k){const float rr=r-float(k/18)*1.2f;const int j=k%18;const float a=(deg+(j%2?-1:1)*20.f*float((j+1)/2))*retro::kPi/180.f;const retro::Vec2 at{p.x+std::cos(a)*rr,p.y+std::sin(a)*rr};const float feet=w.floorHeight(at.x,at.y);
        if(std::fabs(feet-(p.z-1.f))>1.6f||!w.fits(at.x,at.y,feet+.35f,1.3f,false)||!w.rayClear(at,feet+1.4f,{p.x,p.y},p.z,true,false))continue;
        const float yaw=std::atan2(p.y-at.y,p.x-at.x);scene.inspectLockerWatch(at,feet,yaw,0);ax=at.x;ay=at.y;az=feet;ayaw=yaw;apitch=0;found=true;log<<"near "<<t<<" at "<<at.x<<' '<<at.y<<' '<<feet<<" yaw "<<yaw*180.f/retro::kPi<<'\n';}
       if(!found)log<<"near "<<t<<": no place\n";continue;}
      if(op=="console"){std::string text;std::getline(f,text);while(!text.empty()&&text[0]==' ')text.erase(0,1);retro::InputState open{};open.console=true;step(open);step({});
       retro::InputState type{};type.textInput=text+"\r";step(type);step(open);step({});continue;}
      if(op=="pos"){float x=0,y=0,z=0,yaw=0,pitch=0;f>>x>>y>>z>>yaw>>pitch;scene.inspectLockerWatch({x,y},z,yaw*retro::kPi/180.f,pitch);ax=x;ay=y;az=scene.player().z;ayaw=yaw*retro::kPi/180.f;apitch=pitch;continue;}
      if(op=="weapon"){std::string w;f>>w;if(w=="handgun"){scene.grantHandgun(36);scene.equipWeapon(retro::WeaponId::Handgun);}else if(w=="fists")scene.equipWeapon(retro::WeaponId::Fists);else if(w=="none")scene.stowWeapon();else scene.equipWeapon(retro::WeaponId::Shotgun);continue;}
      if(op=="in"){int n=0;std::string keys;float mdx=0,mdy=0;f>>n>>keys>>mdx>>mdy;for(int i=0;i<n;++i){auto in=keysOf(keys,i==0);in.mouseDx=mdx;in.mouseDy=mdy;step(in);}continue;}
      if(op=="look"||op=="track"){std::string t,keys;int n=0;f>>t>>n>>keys;retro::Point3 p{};
       for(int i=0;i<n;++i){auto in=keysOf(keys,i==0);if(target(t,p)){const float u=op=="look"?1.f/float(std::max(1,n-i))*(1.f+1.5f*std::sin(retro::kPi*float(i)/float(n))):.12f;aimInput(in,p,std::min(1.f,u));}step(in);}continue;}
      if(op=="reach"){retro::InputState use{};use.use=true;step(use);scene.inspectLockerGuard(false,true);continue;}
      if(op=="yank"){scene.stageLockerCatch();continue;}
      // "hp eK V": stage a creature's health for the take (a puppet that goes down in two rounds, not five).
      // "hurt nK V": a person's wounds staged so V health is left (two rounds, not ten).
      if(op=="hurt"){std::string t;int v=0;f>>t>>v;const size_t k=t.size()>1?std::stoul(t.substr(1)):0;if(k<scene.npcActors().size()){const auto&tr=scene.npcActors()[k].track();if(tr.damageState)scene.setState(tr.damageState,std::max(0,tr.health-v));}continue;}
      if(op=="hp"){std::string t;float v=0;f>>t>>v;const size_t k=t.size()>1?std::stoul(t.substr(1)):0;auto&foes=const_cast<std::vector<retro::Enemy>&>(scene.chunkEnemies(scene.level()));if(k<foes.size())foes[k].hp=v;continue;}
      if(op=="census"){log<<"census level "<<scene.level()<<" t="<<scene.elapsed()<<" player "<<scene.player().pos.x<<' '<<scene.player().pos.y<<' '<<scene.player().z<<" yaw "<<scene.player().angle*180.f/retro::kPi<<" hp "<<scene.player().health<<" alarm "<<scene.guardAlarm()<<'\n';const auto&foes=scene.chunkEnemies(scene.level());
       for(size_t e=0;e<foes.size();++e){const auto&q=foes[e];log<<"  e"<<e<<' '<<q.name()<<' '<<q.pos.x<<' '<<q.pos.y<<' '<<q.z<<" alive="<<q.alive<<" sleep="<<q.sleeping()<<" hp="<<q.hp<<'\n';}
       for(size_t i=0;i<scene.npcActors().size();++i){const auto&a=scene.npcActors()[i];if(a.level!=scene.level())continue;log<<"  n"<<i<<' '<<a.pose.position.x<<' '<<a.pose.position.y<<' '<<a.pose.z<<" visual="<<int(a.track().visual)<<" hp="<<a.track().health<<" dead="<<(a.track().deadState&&scene.state(a.track().deadState))<<" damage="<<(a.track().damageState?scene.state(a.track().damageState):-1)<<" mode="<<int(scene.guardState(i))<<'\n';}
       const auto&doors=scene.world().doors();for(size_t i=0;i<doors.size();++i){const auto&d=doors[i];log<<"  d"<<i<<(d.alongY?" alongY x=":" y=")<<d.y<<" from "<<d.left<<" to "<<d.right<<" z="<<d.z<<" swing="<<d.swinging<<" leaf="<<d.leaf<<" open="<<d.open<<" entry="<<d.entry<<" transfer="<<d.transfer<<" lock="<<(d.requireState!=0)<<'\n';}
       const auto&terms=scene.world().terminals();for(size_t i=0;i<terms.size();++i)log<<"  t"<<i<<' '<<terms[i].position.x<<' '<<terms[i].position.y<<" z="<<terms[i].z<<' '<<(terms[i].title?terms[i].title:"")<<'\n';continue;}
      if(op=="anchor"){float yaw=0;f>>ax>>ay>>az>>yaw>>apitch;ayaw=yaw*retro::kPi/180.f;}
      else if(op=="set"){std::string s;f>>s;apply(s);}
      else if(op=="torch"){scene.giveQuestItem(retro::Game::Flashlight);scene.setState(retro::stateId("flashlight_on"),1);}
      else if(op=="shut")scene.shutDoors();
      // Film lighting (capture only): "lights S" scales every lamp, "ambient A" sets the room's fill,
      // "lamp X Y Z POWER RANGE KELVIN [R G B]" hangs a bare key or rim lamp (a gel in R G B).
      else if(op=="lights"){float s=1;f>>s;for(auto&l:const_cast<std::vector<retro::WorldLight>&>(scene.world().lights()))l.intensity*=s;}
      else if(op=="ambient"){float a=0;f>>a;const_cast<float&>(scene.world().definition().ambient)=a;}
      // "dark": the whole chunk a true-dark zone (no ambient fill, exposure never metered up), torch left working.
      else if(op=="dark"){retro::DarkZone z{};z.x1=z.y1=-100;z.x2=z.y2=200;z.jamFlashlight=false;const_cast<std::vector<retro::DarkZone>&>(scene.world().darkZones()).push_back(z);}
      else if(op=="lamp"){retro::WorldLight l{};float x=0,y=0;f>>x>>y>>l.z>>l.intensity>>l.range>>l.kelvin;l.position={x,y};l.mount=retro::WorldLightMount::Bare;float r=1,g=1,b=1;if(f>>r>>g>>b)l.gel={r,g,b};
       const_cast<std::vector<retro::WorldLight>&>(scene.world().lights()).push_back(l);}
      else if(op=="door"){int i=0;float open=0;std::string swing;f>>i>>open>>swing;auto&world=const_cast<retro::World&>(scene.world());if(i>=0&&i<int(world.doors().size()))world.setDoor(i,open,swing=="swing");}
      else if(op=="tick"){int n=0;f>>n;tick(n);}
      else if(op=="f"){std::string name;int n=0;float x=0,y=0,z=0,yaw=0,pitch=0,fov=0;if(!(f>>name>>n>>x>>y>>z>>yaw>>pitch))continue;f>>fov;tick(n);
       scene.inspectLockerWatch({x,y},z,yaw*retro::kPi/180.f,pitch);retro::applyFilmPuppets(scene,puppets);retro::Projection::setFieldOfView(fov);renderer->render(scene);retro::Projection::setFieldOfView(0);hold();
       std::ofstream out(filmDir/(name+".ppm"),std::ios::binary);out<<"P6\n960 540\n255\n";for(int k=0;k<960*540;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}
       log<<name<<" t="<<scene.elapsed();const auto&foes=scene.chunkEnemies(scene.level());
       for(size_t e=0;e<foes.size();++e){const auto&q=foes[e];log<<" | e"<<e<<' '<<q.name()<<' '<<q.pos.x<<' '<<q.pos.y<<' '<<q.z<<" alive="<<q.alive<<" sleep="<<q.sleeping()<<" feed="<<q.feeding<<" clip="<<q.visualClip<<" head="<<q.heading;}
       log<<'\n';}}
     return 0;
    }
    // A campaign map's own sound, mixed to a WAV (ambience-preview-CHUNK.wav); several chunks as a,b,c.
    if(auto arg=commandArguments().find(L"--ambience-preview=")){std::ofstream report("ambience-preview.txt");bool ok=true;std::wstringstream list(arg+19);std::wstring item;
     while(std::getline(list,item,L',')){const int chunk=_wtoi(item.c_str());if(chunk<0||chunk>=retro::CampaignChunkCount){ok=false;continue;}ok&=retro::AudioEngine::previewAmbience(chunk,report);report.flush();}
     return ok?0:21;}
    if(commandArguments().find(L"--sign-render-test")){std::ofstream report("sign-render-test.txt");return retro::SoftwareRenderer::testSigns(report)?0:21;}
    if(commandArguments().find(L"--gore-test")){std::ofstream report("gore-render-test.txt");return retro::Carcass::test()&&retro::SoftwareRenderer::testGore(report)?0:21;}
    if(commandArguments().find(L"--creature-schedule-test"))return retro::Game::testCreatureSchedule()?0:21;
    if(commandArguments().find(L"--civilian-schedule-test"))return retro::Game::testCivilianSchedule()?0:21;
    if(commandArguments().find(L"--guard-patient-test"))return retro::Game::testGuardPatient()?0:21;
    if(commandArguments().find(L"--guard-cover-test"))return retro::Game::testGuardCover()?0:21;
    if(commandArguments().find(L"--guard-schedule-test"))return retro::Game::testGuardSchedule()?0:21;
    if(commandArguments().find(L"--guard-danger-test"))return retro::Game::testGuardDanger()?0:21;
    if(commandArguments().find(L"--guard-danger-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     std::filesystem::create_directories("diagnostics/guard-danger-20261011");const char*names[]={"danger-ready","danger-escape","danger-clear"};
     for(int stage=0;stage<3;++stage){auto scene=retro::Game::guardDangerInspection(stage);renderer->render(scene);std::ofstream out(std::string("diagnostics/guard-danger-20261011/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--engineer-drone-test"))return retro::Game::testEngineerDrones()?0:21;
    if(commandArguments().find(L"--squad-support-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     std::filesystem::create_directories("diagnostics/squad-support-20261012");const char*names[]={"patient-withdraw","medic-kit","patient-resume"};
     for(int stage=0;stage<3;++stage){auto scene=retro::Game::squadSupportInspection(stage);renderer->render(scene);std::ofstream out(std::string("diagnostics/squad-support-20261012/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--engineer-support-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     std::filesystem::create_directories("diagnostics/engineer-support-20261012");const char*names[]={"terminal-deploy","five-drone-fleet","terminal-maintenance","pistol-support","pad-equip","pad-stow"};
     for(int stage=0;stage<6;++stage){auto scene=retro::Game::engineerSupportInspection(stage);renderer->render(scene);std::ofstream out(std::string("diagnostics/engineer-support-20261012/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--tactical-grenade-test"))return retro::Game::testTacticalGrenades()?0:21;
    if(commandArguments().find(L"--kill-squad-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     std::filesystem::create_directories("diagnostics/kill-squad-20261011");std::ofstream report("diagnostics/kill-squad-20261011/playground-runtime.txt");report<<renderer->hardwareName()<<'\n';const char*names[]={"cleanup-ready","cleanup-grenade","cleanup-fire","cleanup-pursuit","cleanup-engineer-throw","cleanup-assault-close","cleanup-sharpshooter-close","cleanup-heavy-close","cleanup-medic-close","cleanup-rusher-close","cleanup-drone","cleanup-medkit-opening","cleanup-medkit-treatment","cleanup-medkit-healed"};
     int firstStage=0,lastStage=13;if(auto flag=commandArguments().find(L"--kill-squad-stage=")){wchar_t*end=nullptr;long selected=std::wcstol(flag+19,&end,10);if(end==flag+19||selected<0||selected>13)return 21;firstStage=lastStage=int(selected);}
     for(int stage=firstStage;stage<=lastStage;++stage){auto scene=retro::Game::killSquadInspection(stage);report<<names[stage]<<": PASS health="<<scene.player().health<<" grenades="<<scene.tacticalGrenades().size()<<" drones="<<scene.engineerDrones().size();
      for(size_t actor=0;actor<scene.npcActors().size();++actor){const auto&npc=scene.npcActors()[actor];if(npc.homeLevel!=1||npc.track().ai.mode!=retro::ActorAiMode::Guard)continue;
       if(npc.track().ai.role==retro::GuardSquadRole::Medic)report<<" treatment="<<scene.npcWeaponPose(actor).treatment;
       if(npc.track().ai.role==retro::GuardSquadRole::Heavy)report<<" patientDamage="<<scene.state(npc.track().damageState);
       report<<" npc"<<actor<<"="<<npc.level<<'/'<<npc.pose.position.x<<','<<npc.pose.position.y<<" role="<<int(npc.track().ai.role)<<" clip="<<npc.pose.clip<<" phase="<<npc.pose.phase;}
      report<<'\n';report.flush();renderer->render(scene);std::ofstream out(std::string("diagnostics/kill-squad-20261011/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--investigator-inspection")){
     // The Investigator through drawActor, front and side: every clip at five
     // phases (unarmed, as a scripted actor plays them) and the armed guard.
     constexpr int width=960,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     const std::string directory="diagnostics/investigator";std::filesystem::create_directories(directory);
     const char*clips[]={"idle","walk","fire","hit","death","pistol-ready","radio","reading","pointing","directing"};
     for(int clip=-1;clip<=retro::lastActorClip(retro::ActorVisual::Investigator);++clip)for(int step=0;step<5;++step)for(int view=0;view<2;++view){auto scene=retro::Game::civilianInspection(6,clip,step*.25f,view);renderer->render(scene);
      std::ofstream out(directory+"/"+(clip<0?"armed":clips[clip])+"-"+std::to_string(step*25)+(view?"-side":"-front")+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";
      for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--civilian-inspection")){
     // The Worker and the research staff, front and side, through drawActor:
     // each baked clip at a mid phase, death at its end, and armed.
     constexpr int width=960,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     const std::string directory="diagnostics/civilian-models";std::filesystem::create_directories(directory);
     const char*bodies[]={"worker","scientist","senior-scientist","female-scientist","female-doctor","lab-tech"};
     struct Pose{const char*name;int clip;float phase;};constexpr Pose poses[]={{"idle",0,.3f},{"walk",1,.25f},{"punch",2,.5f},{"hit",3,.5f},{"death",4,1.f},{"crouch",5,.3f},{"armed",-1,.3f}};
     for(int body=0;body<6;++body)for(const auto&pose:poses)for(int view=0;view<2;++view){auto scene=retro::Game::civilianInspection(body,pose.clip,pose.phase,view);renderer->render(scene);
      std::ofstream out(directory+"/"+bodies[body]+"-"+pose.name+(view?"-side":"-front")+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";
      for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--cleanup-layer-inspection")){
     constexpr int width=960,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     int inspectionStage=0;if(auto flag=commandArguments().find(L"--cleanup-layer-stage="))inspectionStage=int(std::wcstol(flag+22,nullptr,10));if(inspectionStage<0||inspectionStage>3)return 21;renderer->setCleanupInspectionStage(inspectionStage);
     std::string inspectionDirectory="diagnostics/animation-repair-20261013/native";if(inspectionStage)inspectionDirectory+="-stage-"+std::to_string(inspectionStage);std::filesystem::create_directories(inspectionDirectory);
     const char*roles[]={"assault","engineer","sharpshooter","heavy","medic","rusher","investigator","incinerator","riotguard"};const char*poses[]={"idle","walk","walk-wrap","aim-up","aim-down","aim-left","aim-right","crouch","fire","reload","support","death","crouch-aim-up","crouch-aim-down","low-ready","crouch-walk"};
     auto filter=[&](const wchar_t*prefix,int maximum){auto flag=commandArguments().find(prefix);if(!flag)return -1;auto value=flag+std::wcslen(prefix);wchar_t*end=nullptr;long selected=std::wcstol(value,&end,10);return end==value||selected<0||selected>maximum?-2:int(selected);};
     int roleFilter=filter(L"--cleanup-layer-role=",retro::kCleanupBodies-1),sampleFilter=filter(L"--cleanup-layer-sample=",15);if(roleFilter<-1||sampleFilter<-1)return 21;
     float phase=-1;if(auto flag=commandArguments().find(L"--cleanup-layer-phase=")){wchar_t*end=nullptr;phase=float(std::wcstod(flag+22,&end));if(end==flag+22||!std::isfinite(phase)||phase<0||phase>1)return 21;inspectionDirectory+="-phase-"+std::to_string(phase);std::filesystem::create_directories(inspectionDirectory);}
     std::string reportName=inspectionDirectory+"/attachments";if(roleFilter>=0)reportName+="-role-"+std::to_string(roleFilter);if(sampleFilter>=0)reportName+="-sample-"+std::to_string(sampleFilter);
     std::ofstream report(reportName+".csv");report<<"role,pose,view,wristReachError,fingerEdgeError,barrelError,wholeMeshEdgeStretch\n";bool passed=true;
     for(int role=0;role<retro::kCleanupBodies;++role)for(int sample=0;sample<16;++sample)for(int view=0;view<2;++view){if(roleFilter>=0&&role!=roleFilter||sampleFilter>=0&&sample!=sampleFilter)continue;auto scene=retro::Game::cleanupLayerInspection(role,sample,view,phase);renderer->render(scene);
      auto errors=renderer->cleanupAttachmentErrors();report<<roles[role]<<','<<poses[sample]<<','<<view<<','<<errors[0]<<','<<errors[1]<<','<<errors[2]<<','<<errors[3]<<'\n';report.flush();passed&=errors[0]<.02f&&errors[1]<.00002f&&errors[2]<.002f&&errors[3]<8.f;
      auto name=inspectionDirectory+"/"+roles[role]+"-"+poses[sample]+(view?"-side":"-front")+".ppm";std::ofstream out(name,std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";
      for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return passed?0:47;
    }
    if(commandArguments().find(L"--guard-policy-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;renderer->setEnvironmentInspection(true);
     std::filesystem::create_directories("diagnostics/guard-policy-20261011");std::ofstream report("diagnostics/guard-policy-20261011/playground-runtime.txt");report<<renderer->hardwareName()<<'\n';const char*names[]={"squad-activated","squad-alert","squad-fire","squad-reload-cover"};
     for(int stage=0;stage<4;++stage){auto scene=retro::Game::guardPolicyInspection(stage);report<<names[stage]<<": PASS health="<<scene.player().health<<" target-damage="<<scene.state("ash_target_damage");for(size_t i=0;i<scene.npcActors().size();++i){const auto&npc=scene.npcActors()[i];auto weapon=scene.npcWeaponPose(i);report<<" npc"<<i<<"="<<int(scene.guardState(i))<<'/'<<npc.pose.position.x<<','<<npc.pose.position.y<<" flash="<<weapon.flash;}report<<'\n';
      renderer->render(scene);std::ofstream out(std::string("diagnostics/guard-policy-20261011/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--guard-tactics-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     renderer->setEnvironmentInspection(true);
     std::filesystem::create_directories("diagnostics/guard-tactics-20261011");std::ofstream report("diagnostics/guard-tactics-20261011/playground-runtime.txt");report<<renderer->hardwareName()<<'\n';const char*names[]={"guard-covered","guard-reposition","guard-clear-fire"};
     for(int stage=0;stage<3;++stage){auto scene=retro::Game::guardTacticsInspection(stage);const auto&npc=scene.npcActors().at(0);auto weapon=scene.npcWeaponPose(0);bool passed=weapon.armed&&(stage<2?scene.player().health==100:scene.player().health==82&&weapon.flash>0);report<<names[stage]<<": "<<(passed?"PASS":"FAIL")<<" health="<<scene.player().health<<" position="<<npc.pose.position.x<<','<<npc.pose.position.y<<" raise="<<weapon.raise<<" flash="<<weapon.flash<<'\n';if(!passed)return 21;
      renderer->render(scene);std::ofstream out(std::string("diagnostics/guard-tactics-20261011/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--guard-combat-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories("diagnostics/guard-combat-20261011");std::ofstream report("diagnostics/guard-combat-20261011/playground-runtime.txt");report<<renderer->hardwareName()<<'\n';const char*names[]={"guard-unarmed-control","guard-low-ready","guard-aim","guard-fire","guard-fire-side"};
     for(int stage=-1;stage<4;++stage){auto scene=retro::Game::guardCombatInspection(stage);auto weapon=scene.npcWeaponPose(0);bool passed=stage<0?!weapon.armed:weapon.armed&&(stage<2||weapon.flash>0&&scene.player().health==82);report<<names[stage+1]<<": "<<(passed?"PASS":"FAIL")<<" health="<<scene.player().health<<" raise="<<weapon.raise<<" flash="<<weapon.flash<<" muzzle="<<weapon.muzzle.x<<','<<weapon.muzzle.y<<','<<weapon.muzzle.z<<'\n';if(!passed)return 21;
      renderer->render(scene);std::ofstream out(std::string("diagnostics/guard-combat-20261011/")+names[stage+1]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--guard-inspection")){
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories("diagnostics/guard-pass-20261010");std::ofstream report("diagnostics/guard-pass-20261010/playground-runtime.txt");report<<renderer->hardwareName()<<'\n';
     const char*names[]={"guard-patrol","guard-alert","guard-investigate"};
     for(int stage=0;stage<3;++stage){auto scene=retro::Game::guardInspection(stage);auto expected=stage==0?retro::GuardState::Patrol:stage==1?retro::GuardState::Alert:retro::GuardState::Investigate;
      bool passed=scene.npcActors().size()>=1&&scene.guardState(0)==expected;report<<names[stage]<<": "<<(passed?"PASS":"FAIL")<<" state="<<int(scene.guardState(0))<<" pose="<<scene.npcActors()[0].pose.position.x<<','<<scene.npcActors()[0].pose.position.y<<'\n';if(!passed)return 21;
      renderer->render(scene);std::ofstream out(std::string("diagnostics/guard-pass-20261010/")+names[stage]+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";
      for(int i=0;i<width*height;++i){auto p=renderer->pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }report<<"Actual custom pack: complete patrol with hidden player, recognition, distraction: PASS\n";return 0;
    }
    if(commandArguments().find(L"--renderer-window-inspection")){
     retro::Win32Window window(W,H,L"RawMetal / Renderer Inspection");if(!window.valid())return 1;
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware(window.handle()))return 36;
     auto scene=commandArguments().find(L"--fixture")?retro::Game::mapInspection({4.5f,6.5f},retro::kPi*.5f,-14,0,false,0,true):retro::Game::mapInspection({6.8f,12},.25f,12,18,false,-13,true);
     std::filesystem::remove("window-inspection.ready");
     for(int frame=0;frame<720&&window.pump();++frame){renderer.render(scene);if(frame==30)std::ofstream("window-inspection.ready")<<reinterpret_cast<std::uintptr_t>(window.handle());Sleep(16);}
     return 0;
    }
    if(commandArguments().find(L"--physics-inspection")){
     constexpr int w=1280,h=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(w,h);if(commandArguments().find(L"--vulkan")&&!renderer->enableHardware())return 36;
     struct View{int view;float seconds;const char*name;};const View views[]={{0,0,"desk-before"},{0,.15f,"desk-shot-015"},{0,2,"desk-shot-2"},{1,0,"monitor-0"},{1,.1f,"monitor-01"},{1,.4f,"monitor-04"},{1,2,"monitor-2"},{2,0,"holds-0"},{3,0,"holds-1"},{4,0,"holds-2"},{5,0,"holds-3"},{6,2,"litter"},{7,0,"fixture-intact"},{7,1,"fixture-broken"},
      {8,-1,"pane-cracked"},{8,.05f,"pane-break-005"},{8,.3f,"pane-break-03"},{8,.7f,"pane-break-07"},{8,1.2f,"pane-break-12"},{8,3,"pane-settled"},{9,1.6f,"pane-floor-16"},{9,3,"pane-floor"}};
     for(const auto&v:views){auto scene=retro::Game::physicsInspection(v.view,v.seconds);renderer->render(scene);std::ofstream out(std::string("physics-")+v.name+".ppm",std::ios::binary);out<<"P6\n"<<w<<' '<<h<<"\n255\n";for(int pixel=0;pixel<w*h;++pixel){auto p=renderer->pixels()[pixel];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}return 0;
    }
    if(commandArguments().find(L"--electric-inspection")){
     // A live lead torn off a cell (Game::electricInspection) as a time sequence: elec-NNNN.ppm (-vulkan
     // with --vulkan) at 0, 1/30, 2/30, 4/30, 8/30, 0.5, 1 and 1.5 s after the tear (NNNN in ms);
     // --electric-inspection=clip every 1/30 s from -0.2 to 3 s, =slow every 1/120 s from -0.05 to
     // 1.5 s (quarter speed at 30 fps); --electric-view=1 from close by, =2 a round striking the wall,
     // =3 a live floor powered (times from the round, the power). electric-inspection.txt has
     // each frame's tear age and the strongest light the arc throws.
     constexpr int w=1280,h=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(w,h);const bool gpu=commandArguments().find(L"--vulkan")!=nullptr;if(gpu&&!renderer->enableHardware())return 36;
     renderer->setEnvironmentInspection(true);const auto*chosen=commandArguments().find(L"--electric-view=");const int view=chosen?std::clamp(_wtoi(chosen+16),0,3):0;
     std::vector<float> times{0,1/30.f,2/30.f,4/30.f,8/30.f,.5f,1,1.5f};std::string mode="key";
     if(commandArguments().find(L"--electric-inspection=clip")){mode="clip";times.clear();for(int i=-6;i<=90;++i)times.push_back(i/30.f);}
     if(commandArguments().find(L"--electric-inspection=slow")){mode="slow";times.clear();for(int i=-6;i<=180;++i)times.push_back(i/120.f);}
     std::ofstream report("electric-inspection.txt");
     for(size_t i=0;i<times.size();++i){float age=-1;auto scene=retro::Game::electricInspection(times[i],view,&age);renderer->render(scene);
      char name[64];if(mode=="key")std::snprintf(name,sizeof(name),"elec-%04d%s.ppm",int(std::lround(times[i]*1000)),gpu?"-vulkan":"");else std::snprintf(name,sizeof(name),"elec-%s-%04d%s.ppm",mode.c_str(),int(i),gpu?"-vulkan":"");
      std::ofstream out(name,std::ios::binary);out<<"P6\n"<<w<<' '<<h<<"\n255\n";for(int pixel=0;pixel<w*h;++pixel){auto p=renderer->pixels()[pixel];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
      float light=0;for(const auto&f:scene.weaponFlashes())light=std::max(light,f.strength);
      report<<name<<": tear age "<<age<<" s, strongest transient light "<<light<<'\n';}
     return 0;
    }
    if(commandArguments().find(L"--lead-inspection")){
     // The test lead bay (Game::leadInspection): lead-panel, -terminals, -seated, -carried, -tearing,
     // -torn, -dangling, -bare, -reloaded and -loose (-vulkan with --vulkan), and lead-inspection.txt
     // with each frame's tear age, the panel's pilot lamp, where the cell is and each cable's end.
     constexpr int w=1280,h=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(w,h);const bool gpu=commandArguments().find(L"--vulkan")!=nullptr;if(gpu&&!renderer->enableHardware())return 36;
     renderer->setEnvironmentInspection(commandArguments().find(L"--hud")==nullptr); // no hands or HUD unless asked
     std::ofstream report("lead-inspection.txt");const char* names[]={"panel","terminals","seated","carried","tearing","torn","dangling","bare","reloaded","loose"};
     for(int view=0;view<10;++view){float age=-1;auto scene=retro::Game::leadInspection(view,&age);renderer->render(scene);std::ofstream out(std::string("lead-")+names[view]+(gpu?"-vulkan":"")+".ppm",std::ios::binary);out<<"P6\n"<<w<<' '<<h<<"\n255\n";for(int pixel=0;pixel<w*h;++pixel){auto p=renderer->pixels()[pixel];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
      int torn=0;for(const auto&r:scene.world().leadRopes())torn+=r.torn;report<<names[view]<<": tear age "<<age<<" s, leads torn "<<torn<<" of "<<scene.world().leadRopes().size()<<", holding "<<scene.holdingClutter()<<", health "<<scene.player().health;
      for(const auto&l:scene.world().leads())if(l.lamp>=0){report<<", pilot "<<scene.lampPower(scene.world().lights()[size_t(l.lamp)]);break;}
      if(!scene.clutter().empty())report<<", cell "<<scene.clutter()[0].pos.x<<','<<scene.clutter()[0].pos.y<<" z "<<scene.clutter()[0].z;
      for(const auto&r:scene.world().leadRopes())if(!r.points.empty())report<<", end "<<r.points.back().x<<','<<r.points.back().y<<" z "<<r.points.back().z<<(r.sleeping?" still":" moving");report<<'\n';}
     return 0;
    }
    if(commandArguments().find(L"--lead-clip")){
     // The tear as a clip: lead-clip-NNN.ppm (-vulkan with --vulkan), 30 frames a second for 2.5 s from a plug pulling off.
     constexpr int w=960,h=540;auto renderer=std::make_unique<retro::SoftwareRenderer>(w,h);const bool gpu=commandArguments().find(L"--vulkan")!=nullptr;if(gpu&&!renderer->enableHardware())return 36;
     renderer->setEnvironmentInspection(true);
     for(int k=0;k<75;++k){auto scene=retro::Game::leadInspection(100+k);renderer->render(scene);char name[64];std::snprintf(name,sizeof name,"lead-clip%s-%03d.ppm",gpu?"-vulkan":"",k);std::ofstream out(name,std::ios::binary);out<<"P6\n"<<w<<' '<<h<<"\n255\n";
      for(int pixel=0;pixel<w*h;++pixel){auto p=renderer->pixels()[pixel];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--barrel-inspection")){
     constexpr int inspectW=1280,inspectH=720;auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(inspectW,inspectH);auto& renderer=*rendererStorage;
     if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
     for(const auto&phase:std::array<std::pair<float,const char*>,3>{{{.06f,"barrel-fireball"},{.25f,"barrel-flames"},{.70f,"barrel-smoke"}}}){
      auto scene=retro::Game::barrelInspection(phase.first);renderer.render(scene);
      std::ofstream out(std::string(phase.second)+".ppm",std::ios::binary);out<<"P6\n"<<inspectW<<' '<<inspectH<<"\n255\n";
      for(int i=0;i<inspectW*inspectH;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }
     return 0;
    }
    if(commandArguments().find(L"--shading-inspection")){
     constexpr int inspectW=1920,inspectH=1080;auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(inspectW,inspectH);auto& renderer=*rendererStorage;
     if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
     struct View{retro::Vec2 position;float yaw,pitch;int level;float z;const char*name;};
     const View views[]={
      {{3.5f,5.35f},0,0,0,-999.f,"corridor-light"},
      {{3.5f,5.35f},retro::kPi,130.f,0,-999.f,"fixture-shaft"},
      {{4.5f,6.5f},retro::kPi*.5f,-14.f,0,0.f,"fixture-depth"},
      {{8.5f,9.f},0,0,5,-9.4f,"coolant-depth"},
      {{6.8f,12.f},.25f,12.f,18,-13.f,"warehouse-d-block"}
     };
     for(const auto&view:views){auto scene=retro::Game::mapInspection(view.position,view.yaw,view.pitch,view.level,false,view.z,true);renderer.render(scene);
      std::ofstream out(std::string(view.name)+".ppm",std::ios::binary);out<<"P6\n"<<inspectW<<' '<<inspectH<<"\n255\n";
      for(int i=0;i<inspectW*inspectH;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--coast-inspection")){
     constexpr int testW=1280,testH=720;auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(testW,testH);auto& renderer=*rendererStorage;
     if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
     struct View{int level;retro::Vec2 local;float yaw,pitch;const char*name;};
     const View views[]={
      {13,{8.f,12.f},0,-10.f,"coast-from-shelf"},
      {13,{12.f,12.f},0,-22.f,"coast-underwater-terrain"},
      {13,{19.f,12.f},retro::kPi,-8.f,"coast-from-water"},
      {7,{21.f,12.f},0,0.f,"coast-from-ashfall"},
       {13,{10.f,12.f},0.f,-8.f,"coast-towards-ocean"}};
     for(const auto&view:views){auto scene=retro::Game::mapInspection(view.local,view.yaw,view.pitch,view.level,false,view.local.x>18.f&&view.level==13?4.f:-999.f,true,retro::WorldId::Ashfall);renderer.render(scene);
      std::ofstream out(std::string(view.name)+".ppm",std::ios::binary);out<<"P6\n"<<testW<<' '<<testH<<"\n255\n";
      for(int i=0;i<testW*testH;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--terrain-seam-inspection")){
     constexpr int testW=1920,testH=1080;auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(testW,testH);auto& renderer=*rendererStorage;
     if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
     struct View{int level;retro::Vec2 local;float yaw;const char*name;};
     const View views[]={
      {0,{23.5f,12.f},0,"east-into-east-chunk"},{1,{.5f,12.f},retro::kPi,"west-into-west-chunk"},
      {1,{23.5f,12.f},0,"east-into-next-chunk"},{2,{.5f,12.f},retro::kPi,"west-into-previous-chunk"},
      {0,{12.f,23.5f},retro::kPi*.5f,"north-into-south-chunk"},{4,{12.f,.5f},-retro::kPi*.5f,"south-into-north-chunk"},
      {4,{23.5f,12.f},0,"row-east-into-east-chunk"},{5,{.5f,12.f},retro::kPi,"row-west-into-west-chunk"}};
     for(const auto&view:views){auto scene=retro::Game::mapInspection(view.local,view.yaw,0,view.level,false,-999,true,retro::WorldId::Ashfall);renderer.render(scene);
      std::ofstream out(std::string(view.name)+".ppm",std::ios::binary);out<<"P6\n"<<testW<<' '<<testH<<"\n255\n";
      for(int i=0;i<testW*testH;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return 0;
    }
    if(commandArguments().find(L"--world-isolation-test")||commandArguments().find(L"--ashfall-inspection")){
     if(commandArguments().find(L"--world-isolation-test"))return retro::Game::testWorldIsolation()?0:44;
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;
     if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
     for(int level=0;level<retro::worldChunkCount(retro::WorldId::Ashfall);++level){
      auto spawn=retro::chunkDefinition(retro::WorldId::Ashfall,level).playerStart;
      auto scene=retro::Game::mapInspection(spawn,.6f,0,level,false,-999,true,retro::WorldId::Ashfall);renderer.render(scene);
      std::ofstream out("isolated-world-"+std::to_string(level)+".ppm",std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }
     return 0;
    }
    if(commandArguments().find(L"--water-wall-inspection")){
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!commandArguments().find(L"--software")&&!renderer.enableHardware())return 36;
     for(int view=0;view<10;++view){auto scene=view<8?retro::Game::mapInspection({8,6},view*retro::kPi*.25f,0,3,false,0,true):retro::Game::mapInspection({9,7.8f},retro::kPi*.5f,-55,5,false,-9,true);
      if(view==9)scene.update({},.05f);renderer.render(scene);
      std::ofstream out("water-wall-"+std::to_string(view)+".ppm",std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--darkness-test-software"))return darknessTestMode(true)?0:48;
    if(commandArguments().find(L"--darkness-test"))return darknessTest()?0:48;
    if(commandArguments().find(L"--flashlight-test")){
     if(!retro::Game::testFlashlight())return 43;
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;
     if(!commandArguments().find(L"--software")&&!renderer.enableHardware())return 36;
     auto scene=retro::Game::mapInspection({6.5f,1.5f},1.4f,0,4,false,-9,true);
     std::vector<std::uint32_t> before;std::ofstream report("flashlight-test.txt");
     for(int on=0;on<2;++on){if(on){scene.giveQuestItem(retro::Game::Flashlight);retro::InputState key{};key.flashlight=true;scene.update(key,.01f);}
      for(int warm=0;warm<8;++warm)renderer.render(scene);
      auto start=std::chrono::steady_clock::now();for(int frame=0;frame<20;++frame)renderer.render(scene);
      report<<"light "<<on<<" ms/frame "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/20<<'\n';
      std::ofstream out(on?"flashlight-on.ppm":"flashlight-off.ppm",std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
      if(!on)before.assign(renderer.pixels(),renderer.pixels()+W*H);
     }
     int brighter=0;for(int y=60;y<H-60;++y)for(int x=80;x<W-80;++x){int i=y*W+x;auto a=before[i],b=renderer.pixels()[i];if(int(b&255)+int((b>>8)&255)+int((b>>16)&255)>int(a&255)+int((a>>8)&255)+int((a>>16)&255)+12)++brighter;}
     report<<"Brighter scene pixels: "<<brighter<<'\n';return brighter>100?0:43;
    }
    if(commandArguments().find(L"--campaign-extension-test"))return retro::Game::testCampaignExtension()?0:46;
    if(commandArguments().find(L"--cable-layout-inspection"))return cableLayoutInspection(W,H);
    if(commandArguments().find(L"--cable-performance-test"))return retro::SoftwareRenderer::testCablePerformance()?0:35;
    if(commandArguments().find(L"--cable-window-performance-test"))return cableWindowPerformance();
    if(commandArguments().find(L"--freight-inspection"))return freightInspection(W,H);
    if(commandArguments().find(L"--freight-detail-inspection"))return freightDetailInspection(commandArguments().find(L"--native-capture")?1920:W,commandArguments().find(L"--native-capture")?1080:H);
    if(commandArguments().find(L"--freight-art-inspection"))return freightArtInspection(commandArguments().find(L"--native-capture")?1920:W,commandArguments().find(L"--native-capture")?1080:H);
    if(commandArguments().find(L"--freight-actor-inspection"))return freightActorInspection(W,H);
    if(commandArguments().find(L"--cable-locker-inspection"))return campaignInspection(W,H,false,true);
    if(commandArguments().find(L"--early-maps-inspection"))return earlyMapsInspection(960,540);
    if(commandArguments().find(L"--campaign-inspection"))return campaignInspection(W,H);
    if(commandArguments().find(L"--waste-locker-inspection"))return campaignInspection(W,H,true);
    if(commandArguments().find(L"--megamap-inspection")){
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!commandArguments().find(L"--software")&&!renderer.enableHardware())return 36;
     std::ofstream report("megamap-inspection.txt");bool ok=true;
     for(int level:{4,5}){retro::World w(level);for(auto&s:w.structures()){bool valid=s.bottom>=-9.01f&&s.top<=-4.79f;ok&=valid;report<<"map "<<level<<" structure "<<s.x1<<','<<s.y1<<" z "<<s.bottom<<".."<<s.top<<" in room "<<valid<<'\n';}
      bool blocks=level==4?!w.fits(8.9f,6,-9,1):!w.fits(17.35f,22,-9,1);ok&=blocks;report<<"collision present "<<blocks<<'\n';}
     // Exercise the real standing hull, step height, door swing and water bed.
     // A fixed -9 flood-fill incorrectly rejects raised decks and ramps.
     ok&=retro::Game::testServiceMaps();
     struct View{std::string name;int level;retro::Vec2 p;float yaw,pitch;};
     std::vector<View> views={{"gallery-entry",4,{6.5f,1.5f},1.4f,0},{"gallery-bays",4,{11.f,12.f},2.65f,-8},{"gallery-seam",4,{12.f,22.f},retro::kPi*.5f,0},{"coolant-seam",5,{12.f,2.f},-retro::kPi*.5f,0},{"coolant-pools",5,{12.f,6.5f},retro::kPi*.5f,-14},{"coolant-equipment",5,{18.f,12.f},.9f,-6},{"coolant-bulkhead",5,{19.5f,21.3f},retro::kPi*.5f,0}};
     for(int level:{4,5})for(int angle=0;angle<8;++angle)views.push_back({std::string(level==4?"gallery":"coolant")+"-sweep-"+std::to_string(angle),level,{12,12},angle*retro::kPi*.25f,-8});
     views.push_back({"gallery-workbay",4,{6.5f,9.5f},-2.1f,-6});
     views.push_back({"coolant-riser",5,{19.f,20.f},-.8f,0});
     for(auto v:views){
      auto scene=retro::Game::mapInspection(v.p,v.yaw,v.pitch,v.level,false,-9,true);renderer.render(scene);
      auto start=std::chrono::steady_clock::now();for(int frame=0;frame<12;++frame)renderer.render(scene);
      report<<v.name<<" warm render ms/frame "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/12<<'\n';
      std::ofstream out(v.name+".ppm",std::ios::binary);out<<"P6\n"<<W<<' '<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }
     return ok&&retro::Game::testStreaming()?0:42;
    }
    if(commandArguments().find(L"--hazmat-test")){
     bool passed=retro::Game::testHazmat();auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;renderer.enableHardware();
     for(int view=0;view<3;++view){auto scene=retro::Game::hazmatInspection(view);renderer.render(scene);std::ofstream out("hazmat-"+std::to_string(view)+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     return passed?0:41;
    }
    if(commandArguments().find(L"--stalker-test")){
     if(!retro::SoftwareRenderer::testCreatureAnimation()||!retro::Game::testAI())return 40;
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
     for(int view=0;view<2;++view)for(int clip=0;clip<5;++clip)for(int frame=0;frame<5;++frame){auto scene=retro::Game::stalkerInspection(clip,.01f+frame*.245f,view);renderer.render(scene);
      std::ofstream out(std::string(view?"stalker-side-":"stalker-")+std::to_string(clip)+"-"+std::to_string(frame)+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(auto arg=commandArguments().find(L"--gore-inspection=")){
     // How deaths look: gore-K-M-N.ppm for kind K (0-8), mode M (0 fell, 1 shot apart, 2 blast, 4 a live kill) at
     // successive ages; K=9 (or "fade") is one body through its fade (gore-fade-N) and a round into each material
     // (gore-material-N). Before the cursed equipment (kind 8) that was K=8.
     const bool fade=std::wstring(arg+18).rfind(L"fade",0)==0;const int kind=fade?retro::CreatureKindCount:_wtoi(arg+18);if(kind<0||kind>retro::CreatureKindCount)return 1;
     constexpr int inspectW=1280,inspectH=720;auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(inspectW,inspectH);auto& renderer=*rendererStorage;
     if(!commandArguments().find(L"--gore-software")&&!renderer.enableHardware())return 36;
     const bool handsShown=commandArguments().find(L"--gore-hands")!=nullptr;
     auto shot=[&](const retro::Game& scene,const std::string& name,bool play=false){renderer.setEnvironmentInspection(!handsShown&&!play);renderer.render(scene);
      std::ofstream out(name+".ppm",std::ios::binary);out<<"P6\n"<<inspectW<<' '<<inspectH<<"\n255\n";
      for(int i=0;i<inspectW*inspectH;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}};
     if(kind<retro::CreatureKindCount){
      static constexpr float fell[]={.12f,.4f,1.f,3.f},apart[]={.15f,.6f,3.f},live[]={.05f,1.1f,2.6f};
      const std::string stem="gore-"+std::to_string(kind)+"-";int n=0;
      for(float age:fell)shot(retro::Game::goreInspection(retro::Enemy::Kind(kind),0,age),stem+"0-"+std::to_string(n++));n=0;
      for(float age:apart)shot(retro::Game::goreInspection(retro::Enemy::Kind(kind),1,age),stem+"1-"+std::to_string(n++));n=0;
      for(float age:apart)shot(retro::Game::goreInspection(retro::Enemy::Kind(kind),2,age),stem+"2-"+std::to_string(n++));n=0;
      for(float age:live)shot(retro::Game::goreInspection(retro::Enemy::Kind(kind),4,age),stem+"4-"+std::to_string(n++),true);
     }else{
      static constexpr float fade[]={3.f,11.6f,12.5f,13.4f,14.3f,14.9f},chips[]={.08f,.3f,2.f};int n=0;
      for(float age:fade)shot(retro::Game::goreInspection(retro::Enemy::Kind::Mutant,0,age),"gore-fade-"+std::to_string(n++));n=0;
      for(float age:chips)shot(retro::Game::goreInspection(retro::Enemy::Kind::Mutant,3,age),"gore-material-"+std::to_string(n++));
     }return 0;
    }
    if(auto arg=commandArguments().find(L"--creature-inspection=")){
     // Any kind's clips (five; the transformed's six) at four phases, front and side: creature-K-clip-frame[-side].ppm.
     const int kind=_wtoi(arg+22);if(kind<0||kind>=retro::CreatureKindCount)return 1;
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
     const int clips=kind==int(retro::CreatureKind::Transformed)?6:5;
     for(int view=0;view<2;++view)for(int clip=0;clip<clips;++clip)for(int frame=0;frame<4;++frame){
      auto scene=retro::Game::stalkerInspection(clip,.05f+frame*.3f,view,retro::Enemy::Kind(kind));renderer.render(scene);
      std::ofstream out("creature-"+std::to_string(kind)+"-"+std::to_string(clip)+"-"+std::to_string(frame)+(view?"-side":"")+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";
      for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--machine-frames")){
     // The cursed equipment's electrical death (0) and the lure across chunk 92's split feed (1), every
     // quarter second: machine-frames/S-NN.ppm, and machine-frames/log.txt with where it is and how it fares.
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
     std::filesystem::create_directories("machine-frames");std::ofstream log("machine-frames/log.txt");
     const int step=filmStep();   // RM_FILM_STEP, as --chimera-kill-frames
     for(int which=0;which<2;++which){auto g=retro::Game::machineScene(which);const int frames=(which?60:36)*15/step;
      for(int frame=0;frame<frames;++frame){if(frame)for(int i=0;i<step;++i)g.update({},1.f/60);renderer.render(g);
       const auto&list=g.chunkEnemies(g.level());log<<which<<' '<<frame<<' '<<g.elapsed();
       if(!list.empty()){const auto&e=list[0];log<<" pos "<<e.pos.x<<','<<e.pos.y<<" alive "<<e.alive<<" asleep "<<e.sleeping()<<" shorted "<<e.shorted<<" hp "<<e.hp<<" clip "<<e.visualClip;}
       log<<'\n';char file[64];std::snprintf(file,sizeof(file),"machine-frames/%d-%02d.ppm",which,frame);
       std::ofstream out(file,std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}}
     return 0;
    }
    if(auto arg=commandArguments().find(L"--creature-video=")){
     // Every clip of one kind on a single 30 fps timeline, front and side, at
     // the timing the game plays it: creature-video/K-front-NNNN.ppm and
     // K-side-NNNN.ppm, with creature-video/K-timeline.txt naming each frame's clip.
     const int kind=_wtoi(arg+17);if(kind<0||kind>=retro::CreatureKindCount)return 1;
     const auto& traits=retro::creatureTraits(retro::CreatureKind(kind));
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
     renderer.setEnvironmentInspection(true);std::filesystem::create_directories("creature-video");
     retro::Game views[2]={retro::Game::creaturePreview(retro::Enemy::Kind(kind),0),retro::Game::creaturePreview(retro::Enemy::Kind(kind),1)};
     struct Segment{const char* name;int clip;float seconds;};
      const float attack=traits.windup+traits.strikeSeconds;
      const float contact=traits.contact;
     const float pain=1.f/traits.painDecay;
     // The transformed's attack is its leap and two-second pin; its overhead
     // blow is a sixth clip, its wind-up then the strike.
     const bool transformed=kind==int(retro::CreatureKind::Transformed);
     const float bite=retro::TransformedLeap+retro::TransformedHold,overhead=traits.windup+traits.strikeSeconds;
     std::vector<Segment> timeline{{"IDLE",0,traits.idleSeconds*1.5f},{"MOVE",1,2.5f},{"ATTACK",2,transformed?bite:attack},{"ATTACK",2,transformed?bite:attack},{"PAIN",3,pain},{"PAIN",3,pain}};
     if(transformed)timeline.insert(timeline.end(),{{"OVERHEAD",5,overhead},{"OVERHEAD",5,overhead}});
     timeline.push_back({"DEATH",4,traits.deathSeconds+.8f});
     std::ofstream names("creature-video/"+std::to_string(kind)+"-timeline.txt");int frame=0;
     for(const auto& s:timeline)for(int f=0;f<int(s.seconds*30);++f,++frame){const float t=f/30.f;float phase=0;
      if(s.clip==0)phase=std::fmod(t/traits.idleSeconds,1.f);
      else if(s.clip==1)phase=std::fmod(t*traits.speed*traits.gaitPerMetre/(2*retro::kPi),1.f);
      else if(s.clip==2&&transformed)phase=t<retro::TransformedLeap?.15f*t/retro::TransformedLeap:std::min(1.f,.15f+.85f*(t-retro::TransformedLeap)/retro::TransformedHold);
       else if(s.clip==2)phase=t<traits.windup?contact*t/traits.windup:std::min(1.f,contact+(1-contact)*(t-traits.windup)/traits.strikeSeconds);
      else if(s.clip==5)phase=t<traits.windup?.55f*t/traits.windup:std::min(1.f,.55f+.45f*(t-traits.windup)/traits.strikeSeconds);
      else if(s.clip==3)phase=std::min(1.f,t/pain);
      else phase=std::min(1.f,t/traits.deathSeconds);
      names<<frame<<' '<<s.name<<'\n';
      for(int v=0;v<2;++v){views[v].posePreviewCreature(s.clip,phase);renderer.render(views[v]);char file[64];std::snprintf(file,sizeof(file),"creature-video/%d-%s-%04d.ppm",kind,v?"side":"front",frame);
       std::ofstream out(file,std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
     }
     return 0;
    }
    if(commandArguments().find(L"--hearing-test"))return retro::Game::testHearing()?0:21;
    if(commandArguments().find(L"--guard-ai-test"))return retro::Game::testGuardAI()?0:21;
    if(commandArguments().find(L"--friendly-ai-test"))return retro::Game::testFriendlyAI()?0:21;
    if(commandArguments().find(L"--stance-test"))return retro::Game::testStance()?0:21;
    if(commandArguments().find(L"--dialogue-test"))return retro::Game::testDialogue()?0:21;
    if(commandArguments().find(L"--storm-test"))return retro::Game::testStorm()?0:21;
    if(commandArguments().find(L"--zone-people-test"))return retro::Game::testZonePeople()?0:21;
    if(commandArguments().find(L"--physics-ai-test"))return !retro::Game::testMovement()?19:!retro::Game::testAI()?21:!retro::Game::testClutter()?22:0;
    // --terminal-inspection=LEVEL,TITLE: the first terminal or paper on that map
    // whose title contains TITLE, rendered open as the player reads it.
    if(auto arg=commandArguments().find(L"--terminal-inspection=")){
     const std::wstring value(arg+22);const auto comma=value.find(L',');if(comma==std::wstring::npos)return 2;
     const int level=_wtoi(value.substr(0,comma).c_str());std::string title;for(auto c:value.substr(comma+1))title+=char(c);
     auto probe=retro::Game::mapInspection({12,12},0,0,level,false,-999,false);int index=-1;
     for(size_t i=0;i<probe.world().terminals().size()&&index<0;++i)if(std::string(probe.world().terminals()[i].title).find(title)!=std::string::npos)index=int(i);
     if(index<0)return 2;
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
     auto scene=retro::Game::terminalInspection(level,index);renderer.render(scene);
     std::filesystem::create_directories(".build/shot");std::ofstream out(".build/shot/terminal-"+std::to_string(level)+"-"+std::to_string(index)+".ppm",std::ios::binary);
     out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}return 0;
    }
    if(commandArguments().find(L"--freight-repair-inspection")){
     auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 36;
     const char* names[]={"repair-van","repair-machinery","repair-cage","repair-intake-header","repair-terminal-warehouse","repair-terminal-legacy","repair-van-left","repair-van-right"};
     for(int view=0;view<8;++view){auto scene=view==0?retro::Game::mapInspection({15,3},.8f,-3,14,true,-25,true):view==1?retro::Game::mapInspection({12,3},retro::kPi*.5f,-8,11,true,-12,true):view==2?retro::Game::mapInspection({12,7},retro::kPi*.5f,-15,12,true,-12,true):view==3?retro::Game::mapInspection({12,21},retro::kPi*.5f,55,15,true,-25,true):view==6?retro::Game::mapInspection({15.5f,8},0,-12,14,true,-25,true):view==7?retro::Game::mapInspection({22.5f,8},retro::kPi,-12,14,true,-25,true):retro::Game::terminalInspection(view==4?16:0);
      renderer.render(scene);std::ofstream out(std::string(names[view])+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
     }return 0;
    }
    if(commandArguments().find(L"--mutant-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!renderer.enableHardware())return 49;
        const char* names[]={"mutant-baseline","mutant-walk","mutant-lunge","mutant-death","mutant-warehouse","mutant-depot","mutant-death-baseline"};
        for(int view=0;view<7;++view){auto scene=view==0?retro::Game::mapInspection({3.5f,4.5f},0,0,0,false,0,true):view==3?retro::Game::stalkerInspection(4,.87f,0,retro::Enemy::Kind::Mutant):view==4?retro::Game::mapInspection({12,14.5f},-retro::kPi*.5f,-3,17,true,-25,false):view==5?retro::Game::mapInspection({17.3f,19},0,0,27,true,-25,false):view==6?retro::Game::mapInspection({18.6f,18.5f},0,-35,3,true,-9,true):retro::Game::validationScene(retro::Enemy::Kind::Mutant,-1.f,view==2?.22f:0.f);
         renderer.render(scene);std::ofstream out(std::string(names[view])+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";
         for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
        }return 0;
    }
    if(commandArguments().find(L"--warden-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;renderer.enableHardware();
        for(int view=0;view<2;++view){
         auto scene=view==0?retro::Game::validationScene(retro::Enemy::Kind::Warden,-1,.9f):retro::Game::mapInspection({19.2f,18.5f},0,0,3,true,-9,false);renderer.render(scene);
         std::ofstream out(view==0?"warden.ppm":"warden-reactor.ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";
         for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
        }return 0;
    }
    if(commandArguments().find(L"--lift-test"))return retro::Game::testLift()?0:32;
    if(commandArguments().find(L"--reactor-test"))return retro::Game::testReactor()?0:37;
    if(commandArguments().find(L"--save-test"))return retro::Game::testSaves()?0:38;
    if(commandArguments().find(L"--npc-voice-test"))return retro::Game::testNpcVoices()?0:13;
    if(commandArguments().find(L"--shaft-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!commandArguments().find(L"--software"))renderer.enableHardware();int index=0;
        for(float seconds:{0.f,9.f,17.f,25.f,29.f,35.f,38.7f,39.6f,42.f,48.f}){auto scene=retro::Game::liftInspection(seconds,8);renderer.render(scene);std::ofstream out("shaft-"+std::to_string(index++)+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
        return 0;
    }
    if(commandArguments().find(L"--plant-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!commandArguments().find(L"--software"))renderer.enableHardware();
        auto save=[&](const char* name,const retro::Game& scene){renderer.render(scene);std::ofstream out(name,std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}};
        save("plant-feed.ppm",retro::Game::mapInspection({6.3f,16.95f},retro::kPi*.5f,5,3,false,-9,true));
        save("plant-return.ppm",retro::Game::liftInspection(48,7));
        save("plant-arrival.ppm",retro::Game::mapInspection({10.2f,6.8f},1.2f,0,3,false,0,true));
        save("plant-freight.ppm",retro::Game::mapInspection({3.1f,8.15f},0,-10,3,false,0,true));
        save("plant-freight-low.ppm",retro::Game::mapInspection({3.4f,7.1f},.55f,-35,3,false,0,true));
        save("plant-winch.ppm",retro::Game::mapInspection({15.3f,9.4f},.7f,0,3,false,0,true));
        save("plant-cab.ppm",retro::Game::liftInspection(0,8));return 0;
    }
    if(commandArguments().find(L"--repair-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!commandArguments().find(L"--software"))renderer.enableHardware();
        auto save=[&](const char* name,const retro::Game& scene){renderer.render(scene);std::ofstream out(name,std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}};
        save("repair-wall.ppm",retro::Game::mapInspection({17,20},0,0,3,false,-9,true));
        save("repair-stairs.ppm",retro::Game::mapInspection({21.8f,11.5f},2.04f,15,3,false,-9,true));
        save("repair-stairs-top.ppm",retro::Game::mapInspection({21.8f,18.5f},-2.1f,-35,3,false,-6,true));
        save("repair-sign.ppm",retro::Game::liftInspection(0,3));
        auto menu=retro::Game::liftInspection(retro::World::LiftRideComplete);menu.setSaveDirectory(L"inspection-empty-saves");retro::InputState input{};input.escape=true;menu.update(input,.01f);save("repair-pause.ppm",menu);
        auto click=[&](int row){menu.update({},.01f);retro::InputState i{};i.fire=true;i.pointerX=retro::MenuLayout::clickX(row,retro::MenuLayout::strips(menu.menuPage()==retro::Game::MenuPage::Save,menu.menuPage()==retro::Game::MenuPage::Load),(menu.menuPage()==retro::Game::MenuPage::Overwrite||menu.menuPage()==retro::Game::MenuPage::ConfirmLoad));i.pointerY=retro::MenuLayout::clickY(row,retro::MenuLayout::strips(menu.menuPage()==retro::Game::MenuPage::Save,menu.menuPage()==retro::Game::MenuPage::Load),(menu.menuPage()==retro::Game::MenuPage::Overwrite||menu.menuPage()==retro::Game::MenuPage::ConfirmLoad));menu.update(i,.01f);};
        auto pauseClick=[&](int row){menu.update({},.01f);retro::InputState i{};i.fire=true;i.pointerX=retro::PauseMenuLayout::clickX();i.pointerY=retro::PauseMenuLayout::clickY(row,false);menu.update(i,.01f);};
        pauseClick(retro::PauseSave);save("repair-save.ppm",menu);click(3);pauseClick(retro::PauseLoad);save("repair-load.ppm",menu);click(0);save("repair-confirm.ppm",menu);return 0;
    }
    if(commandArguments().find(L"--console-test"))return retro::Game::testConsole()?0:34;
    if(commandArguments().find(L"--controls-test"))return retro::Game::testCombat()&&retro::Game::testSettings()?0:39;
    if(commandArguments().find(L"--presentation-resize-test"))return retro::SoftwareRenderer::testPresentationResize()?0:36;
    if(commandArguments().find(L"--gpu-actor-test"))return retro::SoftwareRenderer::testGpuActors()?0:35;
    if(commandArguments().find(L"--gpu-actor-performance"))return gpuActorPerformance();
    if(commandArguments().find(L"--visibility-test"))return retro::SoftwareRenderer::testVisibility()?0:35;
    if(commandArguments().find(L"--performance-test")){
     // Its scenes are whole Games passed by value through nested measures,
     // which overflow the main thread's 1 MB stack: run it on a 256 MB one.
     bool passed=false;HANDLE thread=CreateThread(nullptr,size_t(256)<<20,[](void*result)->DWORD{*static_cast<bool*>(result)=retro::SoftwareRenderer::testPerformance();return 0;},&passed,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr);
     if(!thread)return 35;WaitForSingleObject(thread,INFINITE);CloseHandle(thread);return passed?0:35;}
    if(commandArguments().find(L"--lab-profile"))return ashfallPerformance(true,true,false,false,false,true);
    if(commandArguments().find(L"--lab-performance"))return ashfallPerformance(true,true,commandArguments().find(L"--cpu-actor-preparation")!=nullptr,commandArguments().find(L"--uncached-ai-queries")!=nullptr,commandArguments().find(L"--full-rate-ai-decisions")!=nullptr);
    if(commandArguments().find(L"--approach-test"))return approachTest();
    if(commandArguments().find(L"--body-inspection"))return bodyInspection();
    // Claire from outside: frames for the eye (--third-person-inspection); --third-person starts over her shoulder.
    if(commandArguments().find(L"--third-person-inspection"))return retro::SoftwareRenderer::thirdPersonInspection();
    if(commandArguments().find(L"--third-person"))retro::SoftwareRenderer::setThirdPerson(true);
    if(commandArguments().find(L"--ashfall-performance")||commandArguments().find(L"--ashfall-performance-yard"))return ashfallPerformance(commandArguments().find(L"--ashfall-performance-yard")!=nullptr,false,commandArguments().find(L"--cpu-actor-preparation")!=nullptr,commandArguments().find(L"--uncached-ai-queries")!=nullptr,commandArguments().find(L"--full-rate-ai-decisions")!=nullptr);
    if(commandArguments().find(L"--performance-window")||commandArguments().find(L"--service-performance-window")||commandArguments().find(L"--door-performance-window")||commandArguments().find(L"--freight-performance-window"))return windowPerformance(commandLine,W,H);
    if(commandArguments().find(L"--glazing-test"))return retro::SoftwareRenderer::testHardware(true)?0:36;
     if(commandArguments().find(L"--vulkan-test"))return retro::SoftwareRenderer::testHardware()?0:36;
    if(commandArguments().find(L"--cleanup-split-test"))return retro::Mesh::testCleanupTankAim()?0:47;
    if(commandArguments().find(L"--lift-audio-test"))return retro::AudioEngine::testLiftMix()?0:33;
    if(commandArguments().find(L"--lift-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;if(!commandArguments().find(L"--software"))renderer.enableHardware();int index=0;
        for(float seconds:{0.f,7.f,21.f,34.f,48.f,48.f,48.f,48.f,48.f,48.f,48.f}){auto scene=retro::Game::liftInspection(seconds,index>=7?index-3:index>=5?index-4:index==1?3:0);renderer.render(scene);
            std::ofstream out("lift-"+std::to_string(index++)+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";
            for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}}
        return 0;
    }
    if(auto audioTest=commandArguments().find(L"--audio-test")){
        bool full=false;if(std::wcsstr(audioTest,L"=full"))full=true;else if(std::wcsstr(audioTest,L"=smoke"))full=false;
        return retro::AudioEngine::test(full)?0:13;
    }
    if(commandArguments().find(L"--audio-device-test"))return retro::AudioEngine::testDevice()?0:15;
    if(commandArguments().find(L"--environment-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;
        auto save=[&](const std::string&name){std::ofstream out(name+".ppm",std::ios::binary);out<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}};
        const retro::Vec2 centers[]={{16.f,2.5f},{4.f,10.5f},{11.5f,11.f},{11.f,2.5f}};
        for(int target=0;target<4;++target)for(int side=0;side<4;++side){float a=side*retro::kPi*.5f+.3f;auto center=centers[target];auto position=center+retro::Vec2{std::cos(a),std::sin(a)}*2.8f;
            auto scene=retro::Game::mapInspection(position,a+retro::kPi,-30,target<2?0:target-1,true,0,true);renderer.render(scene);save("machine-"+std::to_string(target)+"-"+std::to_string(side));}
        for(int side=0;side<2;++side){auto scene=retro::Game::mapInspection({4.5f,side?10.5f:6.5f},side?-retro::kPi*.5f:retro::kPi*.5f,0,0,false,0,true);renderer.render(scene);save("square-door-"+std::to_string(side));}
        retro::World world;bool inspected[4]{};const retro::Vec2 normals[]={{-1,0},{1,0},{0,-1},{0,1}};
        for(int y=0;y<24;++y)for(int x=0;x<24;++x)if(world.tile(x,y)=='#'&&(x*3+y)%9==0)for(int side=0;side<4;++side){auto n=normals[side];if(inspected[side]||world.tile(x+int(n.x),y+int(n.y))=='#')continue;
            auto face=retro::Vec2{x+.5f,y+.5f}+n*.5f;if(!world.wallSpaceFree(face,{-n.y,n.x},.68f,.65f,1.33f))continue;auto position=face+n*1.4f+retro::Vec2{-n.y,n.x}*.25f;if(!world.fits(position.x,position.y,0,1))continue;
            auto delta=face-position;auto scene=retro::Game::mapInspection(position,std::atan2(delta.y,delta.x),20,0,false,0,true);renderer.render(scene);save("wall-vent-"+std::to_string(side));inspected[side]=true;}
        for(int level=0;level<3;++level){retro::World map(level);int count=0;for(auto&light:map.lights()){
            auto position=light.position+retro::Vec2{0,1.4f};float feet=map.floorHeight(position.x,position.y);if(!map.fits(position.x,position.y,feet,1))continue;
            auto scene=retro::Game::mapInspection(position,-retro::kPi*.5f,std::atan2(light.z-feet-.78f,1.4f)*140,level,false,feet,true);renderer.render(scene);save("ceiling-light-"+std::to_string(level)+"-"+std::to_string(count));if(++count==2)break;}}
        return 0;
    }
    if(commandArguments().find(L"--service-inspection")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;
        if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
        struct View{int level;retro::Vec2 position;float angle;bool openDoors=false;};
        const View views[]={
            {4,{6.5f,2.5f},1.0f},{4,{12.f,7.f},1.57f},{4,{12.f,16.f},0.f},
            {5,{12.f,2.5f},1.57f},{5,{11.5f,9.f},0.f},{5,{12.f,15.f},0.f},
            {5,{19.75f,19.2f},1.57f},{5,{19.75f,19.2f},1.57f,true}};
        for(int i=0;i<int(std::size(views));++i){const auto&v=views[i];
            auto scene=retro::Game::mapInspection(v.position,v.angle,0,v.level,v.openDoors,-9,true);
            renderer.render(scene);std::ofstream out("service-"+std::to_string(i)+".ppm",std::ios::binary);
            out<<"P6\n"<<W<<" "<<H<<"\n255\n";
            for(int p=0;p<W*H;++p){auto color=renderer.pixels()[p];char rgb[]={char(color>>16),char(color>>8),char(color)};out.write(rgb,3);}
        }
        return 0;
    }
    if(commandArguments().find(L"--chapter-sequence-test"))return retro::Game::testChapterSequences()?0:63;
    if(commandArguments().find(L"--chapter-route-test"))return retro::Game::testChapterRoute()?0:62;
    if(commandArguments().find(L"--service-map-test"))return retro::Game::testServiceMaps()?0:45;
    if(commandArguments().find(L"--mechanisms-test"))return retro::Game::testMechanisms()?0:39;
    if(commandArguments().find(L"--campaign-map-test")||commandArguments().find(L"--freight-district-test"))return retro::Game::testCampaignMaps()?0:37;
    if(commandArguments().find(L"--streaming-test"))return retro::Game::testStreaming()?0:26;
    if(commandArguments().find(L"--render-benchmark")){
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;std::ofstream report("render-benchmark.txt");
        const retro::Vec2 positions[]={{3.5f,4.5f},{7.5f,12.5f},{20.5f,11.5f}};
        for(auto position:positions){auto scene=retro::Game::mapInspection(position,0);renderer.render(scene);auto start=std::chrono::steady_clock::now();
            for(int i=0;i<30;++i)renderer.render(scene);
            auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/30;
            report<<position.x<<", "<<position.y<<": "<<ms<<" ms/frame (render only)\n";
        }return 0;
    }
    if(commandArguments().find(L"--menu-session-test")){std::ofstream report("menu-session-test.txt");return retro::Game::testComfortMenu(report)?0:1;}
    if(auto path=commandArguments().find(L"--menu-loading-test="))return menuLoadingTest(path+20);
    if(commandArguments().find(L"--command-arguments-test"))return commandArgumentsTest()?0:21;
    if(commandArguments().find(L"--content-integrity-test"))return contentIntegrityTest()?0:21;
    if(commandArguments().find(L"--load-validation-test"))return loadValidationTest()?0:21;
    if(commandArguments().find(L"--video-settings-test"))return videoSettingsTest();
    if(commandArguments().find(L"--taa-quality-test")||commandArguments().find(L"--taa-motion-test"))return taaQualityTest();
    if(commandArguments().find(L"--each-test")){
        // The smoke chain's game tests, every one run independently: a failure
        // early in the chain must not hide the result of everything after it.
        const std::pair<const char*,bool(*)()> tests[]={{"skinbot-rig",+[]{std::ofstream r("skinbot-rig-test.txt");return retro::skinbot::testSkinbotRig(r);}},{"skinbot-walk",+[]{std::ofstream r("skinbot-walk-test.txt");return retro::skinbot::testSkinbotWalk(r);}},
         {"debug-layer",[](){
          using namespace retro;
          using namespace debuglayer;
          auto game=std::make_unique<Game>(Game::mapInspection({3.5f,4.5f},0.f));
          InputState input{};input.console=true;game->update(input,.01f);
          bool passed=game->consoleOpen()&&visible==0;
          auto command=[&](const char* text,unsigned expected){
           InputState typed{};typed.textInput=std::string(text)+"\r";game->update(typed,.01f);
           passed&=visible==expected;
          };
          command("debuglayer",All);
          command("debuglayer colliders",Colliders);
          command("debuglayer lights",Lights);
          command("debuglayer chunks",Chunks);
          command("debuglayer hazards",Hazards);
          command("debuglayer stats",Stats);
          command("debuglayer off extra",Stats);
          command("debuglayer off",0);
          command("debuglayer map",MapDiagnostics);
          command("debuglayer map",0);
          command("debuglayer nav",Navigation);
          command("debuglayer issues",Issues);
          command("debug_layer all",All);
          command("debuglayer",0);
          command("debuglayer colliders",Colliders);
          InputState close{};close.escape=true;game->update(close,.01f);
          auto renderer=std::make_unique<SoftwareRenderer>(320,180);
          renderer->render(*game);
          const auto* pixels=renderer->pixels();
          passed&=std::find(pixels,pixels+320*180,Stroke)!=pixels+320*180;
          visible=0;
          renderer->render(*game);
          pixels=renderer->pixels();
          passed&=std::find(pixels,pixels+320*180,Stroke)==pixels+320*180;
          renderer->setEnvironmentInspection(true);
          renderer->setEditorMapDiagnostics(true);
          for(int slice=0;slice<64;++slice)renderer->prepareMapDiagnostics(*game);
          renderer->render(*game);
          pixels=renderer->pixels();
          passed&=std::find(pixels,pixels+320*180,NavigationStroke)!=pixels+320*180;
          renderer->setEditorMapDiagnostics(false);
          renderer->render(*game);
          pixels=renderer->pixels();
          passed&=std::find(pixels,pixels+320*180,NavigationStroke)==pixels+320*180;
          return passed;
         }},
         {"projection",retro::SoftwareRenderer::testProjection},{"command-arguments",commandArgumentsTest},{"content-integrity",contentIntegrityTest},{"load-validation",loadValidationTest},
         {"skyboxes",retro::testSkyboxes},{"glass-looks",[]{std::ofstream r("glass-looks-test.txt");return retro::testGlassLooks(r);}},{"signals",[]{std::ofstream r("signals-test.txt");return retro::Game::testSignals(r);}},{"machinery",[]{std::ofstream r("machinery-test.txt");return retro::Game::testMachinery(r);}},{"operations",[]{std::ofstream r("operations-test.txt");return retro::Game::testOperations(r);}},
         {"hazmat",retro::Game::testHazmat},{"creature-animation",retro::SoftwareRenderer::testCreatureAnimation},{"cleanup-tank-aim",retro::Mesh::testCleanupTankAim},
         {"combat",retro::Game::testCombat},{"weapon-motion",retro::Game::testWeaponMotion},{"audio-events",retro::Game::testAudioEvents},
         {"settings",retro::Game::testSettings},{"inventory",retro::Game::testInventory},{"flashlight",retro::Game::testFlashlight},
         {"multiplayer-menu",[](){std::ofstream report("multiplayer-menu-test.txt");return retro::Game::testMultiplayerMenu(report);}},
         {"radar",retro::Game::testRadar},
         {"pickups",retro::Game::testPickups},{"movement",retro::Game::testMovement},{"progression",retro::Game::testProgression},
         {"ai",retro::Game::testAI},{"creature-behaviour",retro::Game::testCreatureBehaviour},{"chimera-hunt",retro::Game::testChimeraHunt},{"machine",retro::Game::testMachine},{"gantry",retro::Game::testGantry},{"lift",retro::Game::testLift},{"reactor",retro::Game::testReactor},
         {"engine-regression",retro::Game::testEngineRegression},{"gameplay-fixes",retro::Game::testGameplayFixes},{"saves",retro::Game::testSaves},{"systems",retro::Game::testSystems},{"console",retro::Game::testConsole},
         {"lift-mix",retro::AudioEngine::testLiftMix},{"glass",retro::Game::testGlass},{"physics-stages",retro::Game::testPhysicsStages},{"props",retro::Game::testProps},{"clutter",retro::Game::testClutter},{"service-maps",retro::Game::testServiceMaps},
         {"streaming",retro::Game::testStreaming},{"unarmed",retro::Game::testUnarmed},{"npc-voices",retro::Game::testNpcVoices},
         {"mechanisms",retro::Game::testMechanisms},{"lifts",retro::Game::testElevators},{"campaign-maps",retro::Game::testCampaignMaps},{"crates",retro::Game::testCrates},
         {"chapter-route",retro::Game::testChapterRoute},{"chapter-sequence",retro::Game::testChapterSequences},{"darkness",darknessTest},
         {"caution",retro::Game::testCaution},
         {"lockers",retro::Game::testLockers},
         {"locker-guards",retro::Game::testLockerGuards},
         {"locker-capture",retro::Game::testLockerCapture},
         {"door-leaf",retro::testDoorLeaves},{"door-axis",retro::Game::testDoorAxis},{"walk-in",retro::Game::testWalkIn},{"ai-director",retro::Game::testAiDirector},{"sniper",retro::Game::testSniper},{"map-format",retro::Game::testMapFormat},{"made-material",madeMaterialTest},{"doors",retro::Game::testDoors},
         {"ambience",retro::Game::testAmbience},{"reverb",retro::AudioEngine::testReverb},
         {"alarm",retro::Game::testAlarm},
         {"alert-music",retro::AudioEngine::testAlertMusic},
         {"stance",retro::Game::testStance},
         {"dialogue",retro::Game::testDialogue},
         {"storm",retro::Game::testStorm},
         {"zone-people",retro::Game::testZonePeople},
         {"handgun",retro::Game::testHandgun},
         {"human-ragdoll",retro::SoftwareRenderer::testHumanRagdoll},{"body-drag",retro::SoftwareRenderer::testBodyDrag},{"corpse-hitch",retro::SoftwareRenderer::testCorpseHitch},{"starter-corpse-hitch",retro::SoftwareRenderer::testStarterCorpseHitch},{"third-person",retro::SoftwareRenderer::testThirdPerson},
         {"scripting",retro::Game::testScripting},
         {"light-probes",retro::testLightProbes},{"world-isolation",retro::Game::testWorldIsolation},
         {"primitives",retro::testPrimitives},
         {"particles",retro::testParticles}};
        std::ofstream report("each-test.txt");int failed=0;
        const wchar_t* only=commandArguments().find(L"--each-test=");
        for(const auto& [name,run]:tests){
         // --each-test=a,b,c runs just those (lanes of the suite in parallel processes)
         if(only){const std::wstring wanted=L","+std::wstring(only+12)+L",",mine=L","+std::wstring(name,name+std::strlen(name))+L",";if(wanted.find(mine)==std::wstring::npos)continue;}
         auto start=std::chrono::steady_clock::now();bool ok=false;
         try{ok=run();}catch(const std::exception& e){report<<name<<" threw "<<e.what()<<'\n';}
         failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<name<<" "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<"s\n";report.flush();
        }
        // A name asked for that is no test fails loudly (a stray character once skipped six tests silently).
        if(only){std::wstring list(only+12);list+=L",";for(size_t a=0,b;(b=list.find(L',',a))!=std::wstring::npos;a=b+1){const std::wstring wanted=list.substr(a,b-a);if(wanted.empty())continue;
          bool known=false;for(const auto& t:tests)known|=std::wstring(t.first,t.first+std::strlen(t.first))==wanted;
          if(!known){++failed;report<<"FAIL unknown test '"<<std::string(wanted.begin(),wanted.end())<<"'\n";}}}
        report<<(failed?"FAILED ":"ALL PASSED ")<<failed<<'\n';std::cout<<(failed?"FAILED ":"ALL PASSED ")<<failed<<'\n';return failed?1:0;
    }
    if(commandArguments().find(L"--smoke-test")){
        retro::Game game;
        game.loadCustomCampaignDirectory(customMapsFolder());
        auto rendererStorage=std::make_unique<retro::SoftwareRenderer>(W,H);auto& renderer=*rendererStorage;
        if(commandArguments().find(L"--vulkan")&&!renderer.enableHardware())return 36;
        std::ofstream("model-report.txt")<<renderer.modelReport();
        if(!renderer.validate3D())return 7;
        if(!retro::Game::testHazmat())return 41;
        if(!retro::SoftwareRenderer::testCreatureAnimation())return 40;
        if(!retro::Mesh::testCleanupTankAim())return 47;
        if(!retro::Game::testCombat())return 9;
        if(!retro::Game::testWeaponMotion())return 11;
        if(!retro::Game::testAudioEvents())return 12;
        if(!retro::Game::testSettings())return 16;
        if(!retro::Game::testInventory())return 31;
        if(!retro::Game::testFlashlight())return 43;
        if(!retro::Game::testPickups())return 18;
        if(!retro::Game::testMovement())return 19;
        if(!retro::Game::testProgression())return 20;
        if(!retro::Game::testAI())return 21;
        if(!retro::Game::testGantry())return 24;
        if(!retro::Game::testLift())return 32;
        if(!retro::Game::testReactor())return 37;
        if(!retro::Game::testSaves())return 38;
        if(!retro::Game::testSystems())return 42;
        if(!retro::Game::testConsole())return 34;
        if(!retro::AudioEngine::testLiftMix())return 33;
        if(!retro::Game::testClutter())return 25;
        if(!retro::Game::testServiceMaps())return 45;
        if(!retro::Game::testStreaming())return 26;
        if(!retro::Game::testUnarmed())return 22;
        {auto wide=retro::Win32Window::viewport(1280,600),normal=retro::Win32Window::viewport(960,540);
         if(wide.left!=320||wide.top!=120||wide.right-wide.left!=640||wide.bottom-wide.top!=360||normal.left!=160||normal.top!=90||normal.right!=800||normal.bottom!=450)return 17;
        }
        if(!retro::AudioEngine::test())return 13;
        if(!retro::Game::testNpcVoices())return 13;
        for(int model=0;model<27;++model){
            renderer.previewModel(model,1.1f);
            std::ofstream preview("model-"+std::to_string(model)+".ppm",std::ios::binary);preview<<"P6\n"<<W<<" "<<H<<"\n255\n";
            for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};preview.write(rgb,3);}
        }
        {
            retro::Game animation=retro::Game::validationScene(retro::Enemy::Kind::Huntsman,3);
            float maxError=0;
            for(int frame=0;frame<150;++frame){retro::InputState motion{};
                motion.mouseDx=frame<80?std::sin(frame*.17f)*80.f:0;
                motion.mouseDy=frame<80?std::cos(frame*.13f)*40.f:0;
                motion.fire=frame==35;motion.jump=frame==65;
                animation.update(motion,1.f/60.f);renderer.render(animation);maxError=std::max(maxError,renderer.gripError());
                if(frame==36||frame==48||frame==80){std::ofstream shot("weapon-motion-"+std::to_string(frame)+".ppm",std::ios::binary);shot<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};shot.write(rgb,3);}}
            }
            std::ofstream("attachment-test.txt")<<"150 frames: recoil, sway, jump and settle\nMaximum wrist-to-socket error: "<<maxError<<" metres\n";
            if(maxError>.025f)return 10;
            // The pistol: three shots, sway, a jump, a magazine change and a sprint.
            retro::Game pistol=retro::Game::weaponInspection(4,10);float pistolError=0;
            for(int frame=0;frame<240;++frame){retro::InputState motion{};
                motion.mouseDx=frame<80?std::sin(frame*.17f)*80.f:0;motion.mouseDy=frame<80?std::cos(frame*.13f)*40.f:0;
                motion.fire=frame==20||frame==40||frame==60;motion.jump=frame==70;motion.reload=frame==100;motion.forward=motion.sprint=frame>=200;
                pistol.update(motion,1.f/60.f);renderer.render(pistol);pistolError=std::max(pistolError,renderer.gripError());
            }
            std::ofstream("attachment-test.txt",std::ios::app)<<"Pistol, 240 frames: three shots, sway, jump, reload and sprint\nMaximum wrist-to-socket error: "<<pistolError<<" metres\n";
            if(pistolError>.025f)return 10;
        }
        bool reachable[24][24]{};
        std::queue<std::pair<int,int>> pending;
        pending.push({3,4});reachable[4][3]=true;
        while(!pending.empty()){
            auto [x,y]=pending.front();pending.pop();
            const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
            for(int d=0;d<4;++d){int nx=x+dx[d],ny=y+dy[d];
                if(nx>=0&&ny>=0&&nx<24&&ny<24&&!reachable[ny][nx]&&!game.world().solid(nx+.5f,ny+.5f)){
                    reachable[ny][nx]=true;pending.push({nx,ny});
                }
            }
        }
        auto reached=[&](retro::Vec2 p){int x=int(p.x),y=int(p.y);return x>=0&&y>=0&&x<24&&y<24&&reachable[y][x];};
        for(const auto& e:game.enemies())if(!reached(e.pos))return 3;
        for(const auto& p:game.pickups())if(!reached(p.pos))return 4;
        if(!reachable[22][21])return 5;
        int walkable=0;for(int y=0;y<24;++y)for(int x=0;x<24;++x)if(!game.world().solid(x+.5f,y+.5f)){if(!reachable[y][x]){std::ofstream("map-test.txt")<<"Isolated open tile "<<x<<","<<y;return 14;}++walkable;}
        std::ofstream("map-test.txt")<<"All "<<walkable<<" walkable tiles connected; every enemy, pickup and extraction reachable.\n";
        retro::InputState input{};
        for(int frame=0;frame<120;++frame)game.update(input,1.f/60.f);
        renderer.render(game);
        std::ofstream out("smoke-frame.ppm",std::ios::binary);
        out<<"P6\n"<<W<<" "<<H<<"\n255\n";
        for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}
        auto saveFrame=[&](const char* name){std::ofstream frame(name,std::ios::binary);frame<<"P6\n"<<W<<" "<<H<<"\n255\n";for(int i=0;i<W*H;++i){auto p=renderer.pixels()[i];char rgb[]={char(p>>16),char(p>>8),char(p)};frame.write(rgb,3);}};
        {auto impact=retro::Game::mapInspection({3.5f,6.5f},retro::kPi,0,0,false,0,true);renderer.render(impact);saveFrame("impact-before.ppm");retro::InputState fire{};fire.fire=true;impact.update(fire,.02f);if(impact.bulletImpacts().empty())return 47;for(auto&mark:impact.bulletImpacts())if(retro::length(mark.pos-impact.player().pos)<.3f)return 47;for(int i=0;i<24;++i)impact.update({},1.f/60.f);renderer.render(impact);saveFrame("impact-inspection.ppm");}
        {auto basin=retro::Game::mapInspection({8.5f,9.f},0,0,5,false,-9.4f,true);retro::InputState duck{};duck.crouch=true;for(int i=0;i<30;++i)basin.update(duck,1.f/60.f);renderer.render(basin);saveFrame("underwater-inspection.ppm");}
        {auto title=game;title.showTitleScreen();renderer.render(title);saveFrame("title-menu.ppm");}
        {auto inventory=game;retro::InputState open{};open.inventory=true;inventory.update(open,.01f);renderer.render(inventory);saveFrame("inventory-menu.ppm");}
        {auto console=game;retro::InputState consoleInput{};consoleInput.console=true;console.update(consoleInput,.01f);consoleInput={};consoleInput.textInput="maps\rmap reactor\r";console.update(consoleInput,.01f);renderer.render(console);saveFrame("developer-console.ppm");}
        for(int kind=0;kind<7;++kind)for(int stage=0;stage<3;++stage){auto scene=retro::Game::clutterInspection(kind,stage==0?0:stage==1?.3f:5.f);renderer.render(scene);saveFrame(("clutter-tumble-"+std::to_string(kind)+"-"+std::to_string(stage)+".ppm").c_str());}
        {const retro::Vec2 positions[]={{7.5f,4.5f},{4.8f,17.4f},{6.5f,20.5f},{6.5f,3.5f},{16.5f,11.5f},{17.5f,9.5f},{21.5f,20.5f}};
           const float yaw[]={2.3f,1.570796f,-.7f,.2f,-1.5f,0,1.570796f},pitch[]={50,45,-45,-45,-30,-90,15};
         for(int i=0;i<7;++i){auto scene=retro::Game::mapInspection(positions[i],yaw[i],pitch[i],2,true,i>=2&&i<=5?3.f:0.f);renderer.render(scene);saveFrame(("gantry-view-"+std::to_string(i)+".ppm").c_str());}
          auto lift=retro::Game::mapInspection({11.3f,3.5f},1.570796f);retro::InputState use{};use.use=true;lift.update(use,.01f);renderer.render(lift);saveFrame("clutter-held.ppm");
        }
        {std::ofstream placement("placement-test.txt");
         for(int level=0;level<2;++level){retro::World world(level);
          for(auto& prop:world.props()){
           float base=world.floorHeight(prop.position.x,prop.position.y);
           for(float dx:{-prop.halfSize.x,0.f,prop.halfSize.x})for(float dy:{-prop.halfSize.y,0.f,prop.halfSize.y}){
            float x=prop.position.x+dx,y=prop.position.y+dy;
            if(std::fabs(world.floorHeight(x,y)-base)>.005f||world.tile(int(x),int(y))=='#'){placement<<"Unsupported prop "<<prop.kind<<" in chunk "<<level;return 23;}
           }
          }
         }placement<<"All machinery footprints rest on continuous floor; no wall intersections: PASS\n";
         const retro::Vec2 positions[]={{20.5f,20.f},{22.5f,21.7f},{3.5f,1.5f},{19.5f,8.2f},{18.5f,10.6f},{22.f,12.f},{8.5f,12.5f}};
         const float yaw[]={1.25f,2.24f,-1.570796f,1.3f,0,-2.53f,3.14159f};
         const float pitch[]={65,115,75,40,10,-15,-35};
         for(int i=0;i<7;++i){auto scene=retro::Game::mapInspection(positions[i],yaw[i],pitch[i],i<2?0:1,true);renderer.render(scene);saveFrame(("placement-"+std::to_string(i)+".ppm").c_str());}
        }
        {const retro::Vec2 positions[]={{3.5f,1.5f},{9.f,9.f},{16.5f,13.f},{20.5f,12.f},{15.f,20.5f}};
         const float angles[]={.7f,.7f,-.3f,2.8f,.15f};
         for(int i=0;i<5;++i){auto scene=retro::Game::mapInspection(positions[i],angles[i],-12,1);renderer.render(scene);saveFrame(("pressureworks-"+std::to_string(i)+".ppm").c_str());}
         auto outward=retro::Game::mapInspection({21.5f,22.8f},1.570796f,0,0,true);renderer.render(outward);saveFrame("chunk-seam-out.ppm");
         auto returning=retro::Game::mapInspection({3.5f,1.3f},-1.570796f,0,1,true);renderer.render(returning);saveFrame("chunk-seam-back.ppm");
        }
        {auto menuGame=game;retro::InputState menuInput{};menuInput.escape=true;menuGame.update(menuInput,.02f);renderer.render(menuGame);saveFrame("pause-menu.ppm");
         menuGame.openSettings(retro::SettingsTab::Audio);menuGame.update({},.02f);renderer.render(menuGame);saveFrame("settings-menu.ppm");menuGame.openSettings(retro::SettingsTab::Controller);menuGame.update({},.02f);renderer.render(menuGame);saveFrame("settings-controls.ppm");
         retro::InputState drag{};drag.fire=true;drag.pointerX=retro::SettingsLayout::SliderX+15;drag.pointerY=retro::SettingsLayout::rowY(0)+8;menuGame.update(drag,.02f);renderer.render(menuGame);saveFrame("slider-low.ppm");
         drag.pointerX=retro::SettingsLayout::SliderX+60;drag.pointerY+=50;menuGame.update(drag,.02f);renderer.render(menuGame);saveFrame("slider-high.ppm");
        }
        {for(int mode:{1,2,3,4,5,6})for(int stage=0;stage<4;++stage){auto pose=retro::Game::weaponInspection(mode,mode==2||mode==4?stage*.028f:mode>=5?stage*.25f:stage==0?10.f:stage*.12f);renderer.render(pose);saveFrame(("weapon-pass-"+std::to_string(mode)+"-"+std::to_string(stage)+".ppm").c_str());}
         auto fists=retro::Game::weaponInspection(1,.16f);for(int angle=0;angle<4;++angle){renderer.inspectRig(fists,angle*1.570796f,.25f);saveFrame(("fist-rig-"+std::to_string(angle)+".ppm").c_str());}
        }
        {const retro::Vec2 positions[]={{2.7f,6.8f},{2.7f,10.2f},{19.f,7.f},{18.7f,10.5f},{11.f,15.f},{9.7f,17.5f}};const float yaw[]={1.55f,-1.55f,1.35f,-1.1f,1.6f,-.75f};
         for(int i=0;i<6;++i){auto scene=retro::Game::mapInspection(positions[i],yaw[i],18);renderer.render(scene);saveFrame(("door-inspection-"+std::to_string(i)+".ppm").c_str());}
        }
        {auto health=retro::Game::mapInspection({12.f,5.5f},0,-40);renderer.render(health);saveFrame("pickup-health.ppm");
         auto ammo=retro::Game::mapInspection({4.5f,6.2f},1.570796f,-45);renderer.render(ammo);saveFrame("pickup-ammo.ppm");}
        {const retro::Vec2 positions[]={{4.5f,5.3f},{5.8f,5.4f},{4.5f,1.5f},{7.5f,6.2f},{4.5f,7.2f},{21.5f,21.f}};
         const float angles[]={1.570796f,2.062f,1.570796f,1.570796f,1.570796f,1.570796f},pitch[]={50,45,20,28,-75,35};
         for(int i=0;i<6;++i){auto scene=retro::Game::mapInspection(positions[i],angles[i],pitch[i]);renderer.render(scene);saveFrame(("signage-"+std::to_string(i)+".ppm").c_str());}
        }
        {const retro::Vec2 positions[]={{3.5f,4.5f},{7.5f,12.5f},{20.5f,17.5f},{4.5f,6.5f}};const float angles[]={0,0,1.570796f,1.570796f};
         for(int i=0;i<4;++i){auto scene=retro::Game::mapInspection(positions[i],angles[i]);renderer.render(scene);saveFrame(("map-"+std::to_string(i)+".ppm").c_str());}
        }
        {const retro::Vec2 positions[]={{20.5f,15.7f},{20.5f,11.5f},{9.3f,14.5f},{13.5f,14.5f},{4.5f,7.f}};
         const float angles[]={-1.570796f,1.570796f,0,-1.570796f,1.570796f},pitch[]={0,-20,0,35,20};
         for(int i=0;i<5;++i){auto scene=retro::Game::mapInspection(positions[i],angles[i],pitch[i]);renderer.render(scene);saveFrame(("client-map-"+std::to_string(i)+".ppm").c_str());
          if(i==4){retro::InputState use{};use.use=true;scene.update(use,.02f);use.use=false;for(int frame=0;frame<150;++frame)scene.update(use,1.f/120.f);renderer.render(scene);saveFrame("bulkhead-open.ppm");}
         }
         auto log=retro::Game::mapInspection({2.2f,4.2f},1.570796f);retro::InputState use{};use.use=true;log.update(use,.02f);renderer.render(log);saveFrame("shift-log.ppm");
        }
        {auto rigScene=retro::Game::validationScene(retro::Enemy::Kind::Huntsman,3);
         for(int pose=0;pose<2;++pose){if(pose){retro::InputState trigger{};trigger.fire=true;rigScene.update(trigger,1.f/60.f);}
          const float yaw[]={0,1.570796f,-1.570796f,0,3.14159f,.7f},pitch[]={0,0,0,1.20f,0,.5f};
          for(int angle=0;angle<6;++angle){renderer.inspectRig(rigScene,yaw[angle],pitch[angle]);saveFrame(("rig-"+std::to_string(pose)+"-"+std::to_string(angle)+".ppm").c_str());}
         }
         // The pistol rig, idle and just fired.
         for(int pose=0;pose<2;++pose){auto pistol=retro::Game::weaponInspection(4,pose?.028f:10.f);const float yaw[]={0,1.570796f,-1.570796f,0,3.14159f,.7f},pitch[]={0,0,0,1.20f,0,.5f};
          for(int angle=0;angle<6;++angle){renderer.inspectRig(pistol,yaw[angle],pitch[angle]);saveFrame(("pistol-rig-"+std::to_string(pose)+"-"+std::to_string(angle)+".ppm").c_str());}}
        }
        for(int kind=0;kind<3;++kind)for(int state=0;state<4;++state){auto scene=retro::Game::validationScene(static_cast<retro::Enemy::Kind>(kind),state==2?.35f:state==3?2.5f:-1.f,state==1?.4f:0);
            renderer.render(scene);saveFrame(("encounter-"+std::to_string(kind)+"-"+std::to_string(state)+".ppm").c_str());
        }
        {auto scene=retro::Game::mapInspection({3.5f,5.35f},0,0,0,false,-999,true);renderer.render(scene);saveFrame("beam-inspection.ppm");}
        input.fire=true;game.update(input,1.f/60.f);renderer.render(game);saveFrame("firing-frame.ppm");
        input.fire=false;input.mouseDy=-90;input.jump=true;game.update(input,1.f/60.f);input.mouseDy=0;input.jump=false;
        for(int i=0;i<16;++i)game.update(input,1.f/60.f);
        renderer.render(game);saveFrame("jump-look-frame.ppm");
        return out && game.player().health>0 ? 0 : 2;
    }
    if(commandArguments().find(L"--vr-inspection-test"))return vrSmokeTest(W,H,true);
    if(commandArguments().find(L"--vr-smoke-test"))return vrSmokeTest(W,H);
    if(commandArguments().find(L"--vr-hand-dump")){
     // The tracked-hand mesh open and closed, as OBJ files for offline inspection.
     retro::Mesh arms(111);int file=0;
     for(bool left:{false,true})for(float curl:{0.f,1.f}){std::ofstream obj(std::string("vr-hand-")+(left?"left":"right")+(curl>0?"-closed":"-open")+".obj");int n=0;
      for(const auto&t:arms.trackedHand(left,{curl,curl,curl,curl,curl})){for(const auto&v:t.v)obj<<"v "<<v.p.x<<' '<<v.p.y<<' '<<v.p.z<<'\n';obj<<"f "<<n+1<<' '<<n+2<<' '<<n+3<<'\n';n+=3;}++file;}
     {retro::Mesh weapon(109);std::ofstream obj("vr-weapon.obj");int n=0;for(const auto&t:weapon.triangles){for(const auto&v:t.v)obj<<"v "<<v.p.x<<' '<<v.p.y<<' '<<v.p.z<<'\n';obj<<"f "<<n+1<<' '<<n+2<<' '<<n+3<<'\n';n+=3;}}
     // The pistol held: the right hand closed on its grip (pistolCurls) and the
     // pistol, both in the skeletal hand frame (across, palm, -forward). The gun
     // frame sits 7.5 cm along the knuckles and 3 cm into the palm with right =
     // -palm, up = across and back = -forward (VrRuntime sampleHand).
     {retro::Mesh pistol(337);std::ofstream obj("vr-pistol-hold.obj");int n=0;obj<<"o hand\n";
      for(const auto&t:arms.trackedHand(false,retro::SoftwareRenderer::pistolCurls({.5f,.5f,.5f,.5f,.5f}))){for(const auto&v:t.v)obj<<"v "<<v.p.x<<' '<<v.p.y<<' '<<v.p.z<<'\n';obj<<"f "<<n+1<<' '<<n+2<<' '<<n+3<<'\n';n+=3;}
      obj<<"o pistol\n";for(const auto&t:pistol.triangles){for(const auto&v:t.v){auto g=retro::SoftwareRenderer::vrPistolPoint(v.p,true);obj<<"v "<<g.y<<' '<<.03f-g.x<<' '<<g.z-.075f<<'\n';}obj<<"f "<<n+1<<' '<<n+2<<' '<<n+3<<'\n';n+=3;}
      if(n)++file;}
     return file==5?0:1;}
    if(commandArguments().find(L"--title-return-test")){
     // Play, then quit to the title through the pause menu, and keep drawing:
     // the Exclusion Zone, a campaign chunk and the body-inspection room.
     constexpr int width=960,height=540;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     std::ofstream report("title-return-test.txt");int step=0;
     for(int scene=0;scene<3;++scene){auto game=scene==0?retro::Game::exclusionInspection(0):scene==1?retro::Game::bodyInspection():retro::Game::weaponInspection(4,10);
      for(int i=0;i<90;++i){retro::InputState in{};in.forward=i<40;in.crouch=i>50&&i<70;game.update(in,1.f/60.f);renderer->render(game);}
      report<<"scene "<<scene<<" played\n";report.flush();
      retro::InputState esc{};esc.escape=true;game.update(esc,1.f/60.f);renderer->render(game);game.update({},1.f/60.f);
      for(int i=0;i<11;++i){retro::InputState down{};down.menuDown=true;game.update(down,1.f/60.f);game.update({},1.f/60.f);}
      retro::InputState accept{};accept.menuAccept=true;game.update(accept,1.f/60.f);
      report<<"scene "<<scene<<" title "<<game.titleScreen()<<"\n";report.flush();
      for(int i=0;i<120;++i){game.update({},1.f/60.f);renderer->render(game);++step;}
      report<<"scene "<<scene<<" title drawn 120 frames\n";report.flush();}
     // A mouse click on QUIT TO TITLE, the button still held, the pointer left
     // where the title screen's QUIT GAME row is: the game must stay open.
     {auto game=retro::Game::exclusionInspection(0);for(int i=0;i<30;++i)game.update({},1.f/60.f);
      retro::InputState esc{};esc.escape=true;game.update(esc,1.f/60.f);game.update({},1.f/60.f);
      for(int i=0;i<11;++i){retro::InputState down{};down.menuDown=true;game.update(down,1.f/60.f);game.update({},1.f/60.f);}
      retro::InputState held{};held.menuAccept=true;held.fire=true;held.pointerX=retro::pointerFromStudy(retro::TitleMenuLayout::MainX+20);held.pointerY=retro::pointerFromStudy(retro::TitleMenuLayout::mainRowY(retro::TitleQuit)+20);
      // QUIT TO TITLE asks again: the first press only arms it.
      {retro::InputState once{};once.menuAccept=true;game.update(once,1.f/60.f);game.update({},1.f/60.f);}
      report<<"armed by the first press: "<<(game.menuArmed()==retro::PauseQuit?"yes":"no")<<"\n";
      for(int i=0;i<10;++i){game.update(held,1.f/60.f);renderer->render(game);}
      const bool open=game.titleScreen()&&!game.quitRequested();report<<"held click on quit-to-title over the title QUIT row: "<<(open?"title stays":"GAME QUIT")<<"\n";
      if(!open){report<<"FAIL\n";return 12;}}
     report<<"PASS\n";return 0;}
    if(commandArguments().find(L"--arms-inspection")){
     // Claire's first-person arms close up: the shotgun idle and just fired,
     // fists and the pistol, each as played and then the rig from eight sides
     // at arm's length. .build/arms/NAME.ppm
     constexpr int width=1280,height=720;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/arms");std::ofstream report("arms-inspection.txt");bool bad=false;
     auto save=[&](const std::string& name){std::ofstream out(".build/arms/"+name+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int k=0;k<width*height;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}};
     struct Pose{const char* name;int mode;float age;};
     const float yaw[]={0,.785398f,1.570796f,2.356194f,3.14159f,-2.356194f,-1.570796f,-.785398f};
     for(const auto&pose:{Pose{"shotgun",2,10},Pose{"shotgun-fired",2,.03f},Pose{"fists",1,10},Pose{"pistol",4,10}}){
      auto scene=retro::Game::weaponInspection(pose.mode,pose.age);renderer->render(scene);save(std::string(pose.name)+"-view");
      if(pose.mode==2){auto c=renderer->shotgunContact();report<<pose.name<<" contact left-wrap "<<c.leftWrap<<" m right-wrap "<<c.rightWrap<<" m trigger "<<c.trigger<<" m"<<char(10);if(renderer->fpShotgunPosed()&&(c.leftWrap>.05f||c.trigger>.03f))bad=true;}
      for(int side=0;side<2;++side){auto r=renderer->armsGripReport(side);report<<pose.name<<(side?" left":" right")<<" reach "<<r.reach<<" wrist-twist "<<r.wristTwist<<" deg elbow-twist "<<r.elbowTwist<<" deg palm-curl "<<r.palmCurl<<" elbow "<<r.elbow.x<<' '<<r.elbow.y<<' '<<r.elbow.z<<"\n";
       if(pose.mode!=1&&!(pose.mode==2&&renderer->fpShotgunPosed())&&(r.palmCurl<=0||r.wristTwist>55||r.elbowTwist>45||r.reach>.97f))bad=true;}
      for(int angle=0;angle<8;++angle){renderer->inspectRig(scene,yaw[angle],angle%2?.45f:.1f,{.12f,-.24f,.70f},.80f);save(std::string(pose.name)+"-"+std::to_string(angle));}}
     // Right mouse held: the shotgun comes to the eye, square, sights on the crosshair.
     {auto aimed=retro::Game::weaponInspection(2,10);retro::InputState hold{};hold.guard=true;for(int i=0;i<30;++i)aimed.update(hold,1.f/60.f);renderer->render(aimed);save("shotgun-aimed-view");
      {auto c=renderer->shotgunContact();report<<"shotgun-aimed contact left-wrap "<<c.leftWrap<<" m right-wrap "<<c.rightWrap<<" m trigger "<<c.trigger<<" m"<<char(10);if(renderer->fpShotgunPosed()&&(c.leftWrap>.05f||c.trigger>.03f))bad=true;}report<<"shotgun aimed blend "<<aimed.aimBlend()<<"\n";if(aimed.aimBlend()<.99f)bad=true;
      for(int side=0;side<2;++side){auto r=renderer->armsGripReport(side);report<<"shotgun-aimed "<<(side?"left":"right")<<" reach "<<r.reach<<" wrist-twist "<<r.wristTwist<<" deg elbow-twist "<<r.elbowTwist<<" deg palm-curl "<<r.palmCurl<<"\n";
       if(!renderer->fpShotgunPosed()&&(r.palmCurl<=0||r.wristTwist>55||r.elbowTwist>45||r.reach>.97f))bad=true;}
      for(int angle=0;angle<8;angle+=2){renderer->inspectRig(aimed,yaw[angle],.1f,{.05f,-.15f,.60f},.80f);save("shotgun-aimed-"+std::to_string(angle));}}
     // Turning and swaying with the shotgun up: no wrist may wring or jump.
     {auto sway=retro::Game::weaponInspection(2,10);float worst[2]{},jump[2]{},last[2]{-1,-1};
      for(int frame=0;frame<60;++frame){retro::InputState input{};input.mouseDx=std::sin(frame*.21f)*90.f;input.mouseDy=std::cos(frame*.17f)*30.f;sway.update(input,1.f/60.f);renderer->render(sway);
       for(int side=0;side<2;++side){auto r=renderer->armsGripReport(side);worst[side]=std::max({worst[side],r.wristTwist,r.elbowTwist*55.f/45.f});if(last[side]>=0)jump[side]=std::max(jump[side],std::fabs(r.wristTwist-last[side]));last[side]=r.wristTwist;}
       if(frame==20||frame==40)save("shotgun-sway-"+std::to_string(frame));}
      for(int side=0;side<2;++side){report<<"shotgun sway "<<(side?"left":"right")<<" worst wrist-twist "<<worst[side]<<" deg, biggest frame jump "<<jump[side]<<" deg\n";if(!renderer->fpShotgunPosed()&&(worst[side]>55||jump[side]>8))bad=true;}}
     // The torch on what carries it: the shotgun's rail at the hip, aimed, walking,
     // crouched, fired and reloading, the pistol's dust cover held and through a
     // shot and a reload, the left wrist with empty hands and in the guard. Its
     // bracket (the saddle, on the wrist) must touch what holds it: 3 cm at most.
     {auto lit=[](retro::Game g){g.giveQuestItem(retro::Game::Flashlight);g.setState(retro::stateId("flashlight_on"),1);return g;};
      struct Torch{const char* name;int mode;float age;int frames;std::function<void(retro::InputState&,int)> act;};
      const std::vector<Torch> torches={{"shotgun-hip",2,10,0,{}},{"shotgun-aim",2,10,30,[](retro::InputState&in,int){in.guard=true;}},
       {"shotgun-walk",2,10,24,[](retro::InputState&in,int){in.forward=true;}},{"shotgun-crouch",2,10,40,[](retro::InputState&in,int){in.crouch=true;}},
       {"shotgun-fired",2,.03f,0,{}},{"shotgun-reload",2,10,100,[](retro::InputState&in,int i){in.fire=i==0;in.reload=i==70;}},
       {"pistol",4,10,0,{}},{"pistol-shot",4,.05f,0,{}},{"pistol-reload",5,.55f,0,{}},{"fists",1,10,0,{}},{"fists-guard",3,10,0,{}}};
      float worstTorch=0;
      for(const auto&t:torches){auto scene=lit(retro::Game::weaponInspection(t.mode,t.age));for(int i=0;i<t.frames;++i){retro::InputState in{};t.act(in,i);scene.update(in,1.f/60.f);}
       renderer->render(scene);save("torch-"+std::string(t.name)+"-view");
       const float gap=renderer->torchGap();report<<"torch "<<t.name<<" bracket gap "<<gap<<" m"<<(t.mode==2&&renderer->fpShotgunPosed()?" (baked clips)":"")<<(scene.reloading()?" (reloading)":"")<<"\n";worstTorch=gap<0?1e9f:std::max(worstTorch,gap);
       renderer->inspectRig(scene,1.570796f,.2f,{.12f,-.24f,.70f},.80f);save("torch-"+std::string(t.name)+"-side");}
      report<<"torch worst bracket gap "<<worstTorch<<" m (0.03 allowed)\n";if(!(worstTorch<=.03f))bad=true;}
     report<<(bad?"FAIL":"PASS")<<": palms curl to their palm side, wrists under 55 degrees of twist and elbows under 45, none jumping 8 in a frame while swaying, no arm past 97% of its reach, the torch on its mount\n";return bad?11:0;}
    if(commandArguments().find(L"--pistol-inspection")){
     // The player's pistol held (Game::weaponInspection modes 4-9) on the GPU:
     // idle, a shot through its rise, both reloads through every phase, low
     // ready, a switch raise and the torch; then the rig from six sides.
     constexpr int width=960,height=540;auto renderer=std::make_unique<retro::SoftwareRenderer>(width,height);if(!renderer->enableHardware())return 36;
     std::filesystem::create_directories(".build/shot");float worst=0,contact=0;std::ofstream report("pistol-inspection.txt");
     auto save=[&](const std::string& name){std::ofstream out(".build/shot/pistol-"+name+".ppm",std::ios::binary);out<<"P6\n"<<width<<' '<<height<<"\n255\n";for(int k=0;k<width*height;++k){auto px=renderer->pixels()[k];char rgb[]={char(px>>16),char(px>>8),char(px)};out.write(rgb,3);}};
     struct Pose{const char* name;int mode;float age;};
     const Pose poses[]={{"idle",4,10},{"shot-012",4,.012f},{"shot-028",4,.028f},{"shot-050",4,.05f},{"shot-090",4,.09f},{"shot-160",4,.16f},
      {"reload-05",5,.05f},{"reload-14",5,.14f},{"reload-18",5,.18f},{"reload-26",5,.26f},{"reload-40",5,.40f},{"reload-44",5,.44f},{"reload-47",5,.47f},{"reload-50",5,.50f},{"reload-55",5,.55f},{"reload-60",5,.60f},{"reload-72",5,.72f},{"reload-90",5,.90f},
      {"empty-00",6,.0f},{"empty-14",6,.14f},{"empty-50",6,.50f},{"empty-60",6,.60f},{"empty-72",6,.72f},{"empty-79",6,.79f},{"empty-83",6,.83f},{"empty-85",6,.85f},{"empty-92",6,.92f},
      {"sprint-50",7,.5f},{"sprint-100",7,1},{"switch-25",8,.25f},{"switch-50",8,.5f},{"switch-75",8,.75f},{"light",9,0}};
     for(const auto&pose:poses){auto scene=retro::Game::weaponInspection(pose.mode,pose.age);renderer->render(scene);save(pose.name);worst=std::max(worst,renderer->gripError());contact=std::max(contact,renderer->pistolContact());report<<pose.name<<" grip error "<<renderer->gripError()<<" fingers "<<renderer->pistolContact()<<" m\n";}
     const float yaw[]={0,1.570796f,-1.570796f,0,3.14159f,.7f},pitch[]={0,0,0,1.20f,0,.5f};
     for(const auto&pose:{Pose{"rig",4,10},Pose{"rig-reload",5,.55f},Pose{"rig-empty",6,.79f},Pose{"rig-light",9,0}})for(int angle=0;angle<6;++angle){auto scene=retro::Game::weaponInspection(pose.mode,pose.age);renderer->inspectRig(scene,yaw[angle],pitch[angle],renderer->pistolGripView(scene)+retro::Point3{0,-.02f,.06f},.40f);save(std::string(pose.name)+"-"+std::to_string(angle));}
     // A correct hold measures about .07-.08 m (the rig's hands are large for the
     // pistol); a hand slid off the grip or a finger off the trigger goes past .095.
     report<<"worst grip error "<<worst<<"\nworst finger contact "<<contact<<" m\n";return worst<.025f&&contact<.095f?0:10;}
    if(commandArguments().find(L"--net-loopback-test")){std::ofstream report("net-loopback-test.txt");return retro::net::testLoopback(report)?0:61;}
    if(commandArguments().find(L"--net-test")){std::ofstream report("net-test.txt");return retro::net::testMatch(report)?0:62;}
    if(commandArguments().find(L"--eos-test")){std::ofstream report("eos-test.txt");return retro::net::testEos(report)?0:63;}
    if(commandArguments().find(L"--vr-test")){std::ofstream report("vr-test.txt");const bool passed=retro::VrRuntime::testAll(report);return passed?0:60;}
    bool vrMode=commandArguments().find(L"--vr")!=nullptr;
    // Double-clicked with a headset SteamVR can see: ask PC or VR. Without one there is nothing to ask.
    // Every double-click launch records what detection saw in RawMetal-vr.txt, so a missing choice is diagnosable.
    retro::VrDetection vrDetection;if(!*commandLine){vrDetection=retro::VrRuntime::detectHeadset();std::ofstream("RawMetal-vr.txt")<<"VR choice "<<(vrDetection.offered?"offered":"not offered")<<": "<<vrDetection.reason<<'\n'<<vrDetection.log;}
    if(!*commandLine&&vrDetection.offered){TASKDIALOG_BUTTON buttons[]={{100,L"Play on PC"},{101,L"Play in VR"}};TASKDIALOGCONFIG dialog{};dialog.cbSize=sizeof(dialog);dialog.pszWindowTitle=L"Depthworks";dialog.pszMainInstruction=L"How would you like to play?";dialog.pszContent=L"VR requires SteamVR and a connected headset.";dialog.cButtons=2;dialog.pButtons=buttons;dialog.nDefaultButton=100;dialog.dwCommonButtons=TDCBF_CANCEL_BUTTON;int choice=0;HRESULT result=TaskDialogIndirect(&dialog,&choice,nullptr,nullptr);if(FAILED(result))throw std::runtime_error("Could not open the PC/VR launch chooser");if(choice==IDCANCEL)return 0;vrMode=choice==101;}
    std::unique_ptr<retro::VrRuntime> vrRuntime;
    if(vrMode){vrRuntime=std::make_unique<retro::VrRuntime>();std::string error;if(!vrRuntime->initialize(error))throw std::runtime_error(error);}
    const bool startupLoadingTest=commandArguments().find(L"--startup-loading-test")!=nullptr;
    auto startupLastPump=std::chrono::steady_clock::now();double startupPumpGap=0;
    auto noteStartupPump=[&]{auto now=std::chrono::steady_clock::now();startupPumpGap=std::max(startupPumpGap,std::chrono::duration<double>(now-startupLastPump).count());startupLastPump=now;};
    retro::Win32Window window(W,H,L"Depthworks",nullptr,!startupLoadingTest);
    if(!window.valid()) return 1;
    // The world, the renderer's assets and the GPU take seconds to come up. They
    // load on a worker while this thread paints the loading screen and answers
    // Windows, so the window is never a frozen, "not responding" sheet.
    wchar_t settingsFolder[32768]{};DWORD settingsLength=GetEnvironmentVariableW(L"LOCALAPPDATA",settingsFolder,32768);
    std::wstring settingsPath=settingsLength>0&&settingsLength<32768?std::wstring(settingsFolder)+L"\\RawMetal\\settings.ini":L"";
    // Who made it, while it loads. Only for somebody who just started the game: a headset has nothing to show it on yet, and
    // whoever wrote a command line is in a hurry. (--title-film: in a hurry to see the film.)
    std::unique_ptr<retro::TitleFilm> film;
    if(!vrMode&&(!*commandLine||commandArguments().find(L"--title-film"))){float master=1;if(std::ifstream saved{std::filesystem::path(settingsPath)};!(saved>>master)||!std::isfinite(master))master=1;film=std::make_unique<retro::TitleFilm>(window.handle(),master);}
    if(!film)window.showLoading(0,L"LOADING");
    // Multiplayer: the EOS session (Offline when this copy has no keys). Making it is cheap; its first tick starts
    // the SDK unpack and sign-in in the background. The loading screen ticks it until the game exists; from then
    // Game::update ticks it once a frame. Declared before the game, so the game (and any match over the session)
    // goes first and the session then leaves its lobby and shuts EOS down.
    std::unique_ptr<retro::net::Session> netSession=retro::net::makeEosSession();
    std::unique_ptr<retro::Game> gameStorage;std::unique_ptr<retro::SoftwareRenderer> rendererStorage;std::unique_ptr<retro::AudioEngine> audioStorage;
    const bool simulatedBoot=commandArguments().find(L"--simulate-low-spec")!=nullptr;
    retro::simulateWeakBoot.store(simulatedBoot,std::memory_order_relaxed);
    const auto diagnostics = settingsPath.empty() ? std::filesystem::path{} :
        std::filesystem::path(settingsPath).parent_path() / (simulatedBoot?"game-boot-simulation":"game-boot");
    retro::GraphicsBoot boot(diagnostics);
    const bool softwareRequested=simulatedBoot || commandArguments().find(L"--software")!=nullptr;
    const bool recovering=boot.recovering() && !commandArguments().find(L"--vulkan");
    boot.log<<"Loading world"<<std::endl;
    std::atomic<int> loadStage{0};std::atomic<bool> loadDone{false};std::exception_ptr loadFailure;
    std::thread loader([&]{
     try{
      auto g=std::make_unique<retro::Game>();auto&game=*g;if(commandArguments().find(L"--dev"))game.setDeveloperMode(true);
      loadStage=1;boot.log<<"Loading maps and settings"<<std::endl;
      game.loadCustomCampaignDirectory(customMapsFolder());
      bool exclusionZone=commandArguments().find(L"--exclusion-zone")!=nullptr||commandArguments().find(L"--guard-lab")!=nullptr;
      bool directStart=commandArguments().find(L"--surface-lift")!=nullptr||exclusionZone;
      if(exclusionZone)game=retro::Game(retro::loadEmbeddedExclusionZoneCampaign());
      else if(commandArguments().find(L"--surface-lift"))game=retro::Game::mapInspection({3.5f,2.f},retro::kPi*.5f,0,3,false,0);
      // Builds 1.0.4-1.5.0 wrote saves and settings beside %LOCALAPPDATA%\RawMetal (a lost backslash): bring them in.
      if(settingsLength>0&&settingsLength<32768)retro::Game::adoptMisplacedSaves(std::wstring(settingsFolder));
      if(!settingsPath.empty())game.loadSettings(settingsPath);
      if(settingsLength>0&&settingsLength<32768)game.setSaveDirectory(std::wstring(settingsFolder)+L"\\RawMetal\\saves");
      // Loads build the saved game on a worker so the window keeps answering Windows.
      if(!directStart)game.showTitleScreen();
      game.setAsyncLoads(true);
      loadStage=2;boot.log<<"Loading textures and models"<<std::endl;
      auto r=std::make_unique<retro::SoftwareRenderer>(W,H);auto&renderer=*r;
      renderer.setGpuActorPreparation(commandArguments().find(L"--cpu-actor-preparation")==nullptr);
      game.setAiQueryCaching(commandArguments().find(L"--uncached-ai-queries")==nullptr);
      game.setAiDecisionScheduling(commandArguments().find(L"--full-rate-ai-decisions")==nullptr);
      game.setNavAuthority(commandArguments().find(L"--lattice-walk-probes")==nullptr);
      loadStage=3;
      bool graphicsStarted=false;
      if(vrMode || (!softwareRequested && !recovering)){
       boot.log<<"Trying Vulkan"<<std::endl;
       if(!vrMode)boot.graphicsActive(true);
       graphicsStarted=renderer.enableHardware(window.handle());
       if(!vrMode)boot.graphicsActive(false);
       boot.log<<renderer.hardwareName()<<std::endl;
       if(vrMode && !graphicsStarted)throw std::runtime_error("SteamVR requires Vulkan hardware rendering: "+renderer.hardwareName());
      }else{
       boot.log<<(softwareRequested?"Software requested":"Software recovery after interrupted graphics startup; use --vulkan to retry")<<std::endl;
      }
      loadStage=4;boot.log<<"Opening audio"<<std::endl;
      auto a=std::make_unique<retro::AudioEngine>();
      // Finish cold geometry/pipeline work while this thread owns the renderer
      // and the window thread continues to pump and paint the loading screen.
      if(!vrMode){
       loadStage=5;boot.log<<"Preparing first frame"<<std::endl;
       if(graphicsStarted)boot.graphicsActive(true);
       renderer.render(game);renderer.render(game);
       if(graphicsStarted)boot.graphicsActive(false);
      }
      boot.log<<"Startup complete"<<std::endl;
      gameStorage=std::move(g);rendererStorage=std::move(r);audioStorage=std::move(a);
     }catch(...){loadFailure=std::current_exception();}
     loadDone=true;
    });
    {// Progress eases toward each stage's end on its usual duration (world 1.3 s, assets 6 s, GPU 3.6 s).
     const float from[]={0,.08f,.25f,.60f,.82f,.94f},to[]={.08f,.25f,.60f,.82f,.94f,.99f},expected[]={1.3f,8.f,6.f,3.6f,2.f,.8f};const wchar_t* status[]={L"LOADING THE WORLD",L"LOADING CUSTOM MAPS",L"LOADING TEXTURES AND MODELS",L"STARTING THE RENDERER",L"LOADING AUDIO",L"PREPARING THE FIRST FRAME"};
     auto stageStart=std::chrono::steady_clock::now();int shown=0;bool closed=false;
     while(!loadDone||film){
      if(!closed&&!window.pump())closed=true;noteStartupPump();
      if(film&&(closed||!film->tick()))film.reset();
      int stage=loadStage;if(stage!=shown){shown=stage;stageStart=std::chrono::steady_clock::now();}
      float t=std::chrono::duration<float>(std::chrono::steady_clock::now()-stageStart).count();
      if(!closed&&!film)window.showLoading(from[shown]+(to[shown]-from[shown])*(1-std::exp(-1.6f*t/expected[shown])),status[shown]);
      netSession->tick();   // sign-in can start while the world loads (no Game yet to tick it)
      Sleep(16);
     }
     loader.join();if(closed)return 0;
     if(loadFailure)std::rethrow_exception(loadFailure);
    }
    window.showLoading(1,L"STARTING THE RENDERER");
    auto& game=*gameStorage;auto& renderer=*rendererStorage;
    game.setNetSession(netSession.get());
    auto& audio=*audioStorage;
    std::ofstream("RawMetal-audio.txt")<<(audio.available()?"Stereo audio device opened. ":"No audio output device could be opened. ")<<int(retro::Sound::Count)<<" embedded samples loaded.";
    if(startupLoadingTest){
     window.pump();noteStartupPump();const double beforeFrameGap=startupPumpGap;const auto frameStart=std::chrono::steady_clock::now();
     renderer.render(game);const double firstFrame=std::chrono::duration<double>(std::chrono::steady_clock::now()-frameStart).count();window.pump();noteStartupPump();
     for(int frame=1;frame<8;++frame){renderer.render(game);window.pump();noteStartupPump();}
     std::ofstream report("startup-loading-test.txt");report<<"startup before first frame peak gap seconds="<<beforeFrameGap<<"\nfirst frame seconds="<<firstFrame<<"\nstartup main-thread peak gap seconds="<<startupPumpGap<<'\n'<<(startupPumpGap<.25?"PASS":"FAIL")<<" startup stays responsive through audio and first frame\n";return startupPumpGap<.25?0:1;
    }
    using clock=std::chrono::steady_clock; auto last=clock::now(); float titleTimer=0;
    // Without this the game renders as fast as the card can go, which in a quiet corridor means a space heater
    // drawing frames nobody will ever see. Windows' normal Sleep naps up to 15 ms too long, hence the fancy timer.
    HANDLE nap=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    auto due=clock::now();int screenHz=60;float hzTimer=1.f;
    retro::MinimapCache::sliced=true;   // in play the floor plan is drawn up a little each frame; nobody should feel a map being made
    while(window.pump()){
        auto now=clock::now(); float dt=std::chrono::duration<float>(now-last).count(); last=now;
        bool wasPaused=game.paused();bool menuOpen=game.titleScreen()||wasPaused||game.inventoryOpen()||game.talking()||game.consoleOpen();window.setTalkKey(game.settings().pushToTalkKey);window.setPadOptions(game.settings().pad);auto input=window.input(menuOpen||vrMode,!vrMode&&game.inventoryOpen()?dt:0.f);if(vrRuntime&&!vrRuntime->update(game,input,dt))break;if(vrRuntime&&!vrRuntime->trackingValid())continue;if(vrRuntime&&game.match())game.setNetAvatar(vrRuntime->avatar(game));game.update(input,dt);window.setRumble(vrMode?retro::Vec2{}:game.padRumble());window.setMenu(game.titleScreen()||game.paused()||game.inventoryOpen()||game.talking()||game.consoleOpen());
        if(((wasPaused&&!game.paused())||game.takeSettingsSave())&&!settingsPath.empty())game.saveSettings(settingsPath);
        if(game.quitRequested())break;
        // The picture is the frame on the screen, as big as the window, without the keys along the bottom.
        const bool picture=game.photo().shoot&&!vrRuntime;std::vector<std::uint32_t> taken;if(picture&&renderer.hardwarePresentsWindow())renderer.grabPresented(&taken);
        audio.update(game,vrMode||window.focused()); if(vrRuntime){renderer.renderVrEye(game,0);renderer.renderVrEye(game,1);
            if(game.photo().shoot){std::vector<std::uint32_t> shot;const bool got=renderer.photographEye(game,1,shot,1920,1080);game.photoSaved(got?retro::savePicture(shot.data(),1920,1080):std::string());}}
        else {renderer.prepareMapDiagnostics(game);renderer.render(game);} if(!renderer.hardwarePresentsWindow())window.present(renderer.pixels(),renderer.width(),renderer.height());
        if(picture){renderer.grabPresented(nullptr);RECT area{};GetClientRect(window.handle(),&area);const bool whole=!taken.empty()&&taken.size()==size_t(area.right)*size_t(area.bottom);
            game.photoSaved(whole?retro::savePicture(taken.data(),area.right,area.bottom):renderer.hardwarePresentsWindow()?std::string():retro::savePicture(renderer.pixels(),renderer.width(),renderer.height()));}
        // Which screen are we on, and how fast is it? Asked once a second, in case the window gets dragged.
        hzTimer+=dt;if(hzTimer>=1.f){hzTimer=0;MONITORINFOEXW screen{};screen.cbSize=sizeof screen;DEVMODEW mode{};mode.dmSize=sizeof mode;
            if(GetMonitorInfoW(MonitorFromWindow(window.handle(),MONITOR_DEFAULTTONEAREST),&screen)&&EnumDisplaySettingsW(screen.szDevice,ENUM_CURRENT_SETTINGS,&mode)&&mode.dmDisplayFrequency>1)screenHz=int(mode.dmDisplayFrequency);}
        // The headset keeps its own time; leave VR alone or someone gets sick.
        if(!vrRuntime){const int choice=std::clamp(game.settings().frameCap,0,4);const int caps[]={screenHz,30,60,120,0};int fps=caps[choice];
            if(!window.focused())fps=fps?std::min(fps,30):30;
            if(fps){due+=std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0/fps));
                if(const auto left=due-clock::now();left>clock::duration::zero()){LARGE_INTEGER wait{};wait.QuadPart=-std::chrono::duration_cast<std::chrono::nanoseconds>(left).count()/100;
                    if(nap&&SetWaitableTimer(nap,&wait,0,nullptr,nullptr,FALSE))WaitForSingleObject(nap,100);else Sleep(DWORD(std::chrono::duration_cast<std::chrono::milliseconds>(left).count()));}
                else due=clock::now();}   // running late: don't try to catch up by sprinting
            else due=clock::now();}
        titleTimer+=dt; if(titleTimer>.25f){titleTimer=0; wchar_t t[128];if(game.titleScreen())std::swprintf(t,128,L"Depthworks");else std::swprintf(t,128,L"Depthworks | HP %.0f | %ls %d | Monsters %d",game.player().health,game.activeFirearm()==retro::WeaponId::Handgun?L"9mm":L"Shells",game.firearmPool().total,game.enemiesRemaining());window.setCaption(t);}
    }
    if(nap)CloseHandle(nap);
    if(!settingsPath.empty())game.saveSettings(settingsPath);
    return 0;
    }catch(const std::exception& error){
        std::ofstream("RawMetal-error.txt")<<error.what();
        // Automated runs report through the exit code and RawMetal-error.txt; a
        // modal dialog would hang the test runner.
        bool automated=commandArguments().automated();
        if(automated)std::cerr<<error.what()<<'\n';
        if(!automated)MessageBoxA(nullptr,error.what(),"Depthworks could not start",MB_OK|MB_ICONERROR);
        return 8;
    }
}
#else
#include <iostream>
#include <cstdlib>
int main(){std::cout<<"This demo targets Win32. Build it on Windows with MSVC or MinGW.\n";return 0;}
#endif
