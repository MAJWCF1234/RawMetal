#include "Particles.h"
#include "LookTuning.h"
#include "core/BootHardware.h"
#include "../core/FrameProfile.h"
#include "SoftwareRenderer.h"
#include "LeadedGlass.h"
#include "SeaWindows.h"
#include "../platform/Picture.h"
#include "DebugLayer.h"
#include "../game/ai/Navigation.h"
#include "Materials.h"
#include "Wetness.h"
#include "Projection.h"
#include "GpuRenderer.h"
#include "../vr/VrRuntime.h"
#include "FrameWorker.h"
#include "../world/ModelIds.h"
#include "../world/SkyboxCatalog.h"
#include "SignArt.h"
#include "Ink.h"
#include "../core/EditorView.h"
#include "../world/CustomCampaign.h"
#include "../world/CampaignExport.h"
#include <tuple>
#include <filesystem>
#include <fstream>
#include "../core/PackedResource.h"
#include "../core/Math.h"
#include <algorithm>
#include <climits>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <windows.h>
#include <stdexcept>
#include <chrono>
#include <mutex>
#include <thread>
#include <future>
#include <set>
#include <map>
#include <sstream>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "../ThirdParty/stb/stb_image.h"

namespace retro {
namespace {
constexpr float FOV = 75.0f * kPi / 180.0f;
// Native atlases with crisp texel filtering in the shader: PSX texels stay sharp
// up close and mip-filtered at range. tex_up 2/4 restores the bilinear preview.
int g_texturePresentScale = 1;
bool g_crispTexels = true;
bool g_postProcessing = true; // GPU post pass: occlusion, haze, bloom, grade
bool g_pixelLighting = true; // GPU per-pixel lamps with cube shadow maps
bool g_temporalAA = true; // windowed temporal anti-aliasing
SoftwareRenderer::DarkView g_darkView = SoftwareRenderer::DarkView::Auto; // whose eyes the dark is seen with
bool g_tiltShift = true; // windowed tilt-shift stylisation
bool g_thirdPerson = false; // forced third person: the THIRDPERSON console command
int g_detailLayer = 1; // close-up detail grain on per-pixel-lit surfaces (2/3: debug views)
bool g_postOcclusionView = false;
std::uint32_t rgb(int r,int g,int b){return 0xff000000u | (std::uint32_t(r)<<16) | (std::uint32_t(g)<<8) | std::uint32_t(b); }
// Surface-set and structure finishes, resources 2100-2124 then 2150 on, in the
// order of tools/library/surfaces.py: metres per repeat, derived normal
// strength, gloss, the share of albedo that glows above a luma floor, and for a
// dado band its height in metres (drawn once from the floor, paint above).
struct SurfaceFinish {float repeat,normal,gloss,glow=0,glowFloor=0,band=0;};
constexpr int FirstSurfaceFinish=2100,SecondSurfaceFinish=2150,FirstBlockFinishes=25;
constexpr SurfaceFinish surfaceFinishes[]={
 {2.4f,.9f,.08f},{2.f,.7f,.12f},{2.4f,.6f,.06f},            // concrete wall, floor, ceiling
 {1.8f,1.f,.08f},{2.f,.8f,.1f},{3.f,.8f,.06f},              // painted brick
 {1.f,.6f,.36f},{2.4f,.6f,.26f},{1.8f,.5f,.04f},            // clinic tile
 {3.f,.7f,.3f},{2.1f,.6f,.3f},{1.8f,.4f,.1f,.45f,.6f},      // lab panel; luminous ceiling panels
 {3.f,1.3f,.1f},{2.5f,1.1f,.04f},{3.f,1.2f,.06f},           // rock
 {2.f,1.f,.24f},{2.f,1.f,.04f},{2.f,.9f,.2f},               // corrugated
 {2.4f,1.f,.06f},{2.f,1.1f,.04f},                           // mine timber walls, gravel (rock ceiling)
 {3.f,1.1f,.08f},{3.f,1.f,.1f},{2.4f,1.2f,.06f},            // ancient stone
 {1.5f,1.2f,.3f},{1.2f,1.f,.45f,.7f,.2f},                   // resonance growth (34), crystal (35)
 {2.f,.5f,.08f},                                            // clinic paint, above the bands
 {2.3f,.5f,.12f,0,0,1.1f},{2.3f,.5f,.12f,0,0,1.1f},{2.3f,.5f,.12f,0,0,1.1f}, // teal, green, maroon dado bands (36-38)
 {1.2f,.8f,.04f},                                           // ward curtain fabric (39)
 {2.4f,.8f,.06f},{2.4f,.9f,.06f},{2.f,.7f,.08f},            // formwork, board-form, cast concrete (40-42)
 {2.4f,.9f,.05f},{2.4f,.8f,.08f},{1.6f,1.1f,.08f},          // weathered, stained, ribbed concrete (43-45)
 {1.5f,1.f,.3f},{2.f,1.f,.12f},{2.f,1.f,.22f},              // tread plate, rusted steel, metal roofing (46-48)
 {3.f,.8f,.1f},{1.6f,.7f,.2f},{2.f,.9f,.1f},                // asphalt, floor tile, plank floor (49-51)
 // Debug materials 54-80 (resources 2444-2470): one grid tile a metre, flat, barely glossy; water a little wetter.
 {1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},
 {1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},
 {1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.3f,.4f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f},{1,.15f,.04f}};
constexpr int GrowthFinish=23,CrystalFinish=24,PaintFinish=25,TealBandFinish=26,CurtainFinish=29,ArchitectureFinish=30;
constexpr int FirstArchitectureMaterial=40,ArchitectureMaterials=12;
constexpr int DebugFinish=ArchitectureFinish+ArchitectureMaterials,FirstDebugResource=2444;
static_assert(std::size(surfaceFinishes)==DebugFinish+DebugMaterials);
std::vector<std::string> wrapUiText(std::string remaining,size_t columns,size_t limit=3){
 std::vector<std::string> lines;columns=std::max(size_t(1),columns);
 while(!remaining.empty()&&lines.size()<limit){size_t count=std::min(columns,remaining.size());
  if(count<remaining.size()){auto space=remaining.rfind(' ',count);if(space!=std::string::npos&&space>0)count=space;}
  lines.push_back(remaining.substr(0,count));remaining.erase(0,count);while(!remaining.empty()&&remaining.front()==' ')remaining.erase(0,1);
 }
 if(!remaining.empty()&&!lines.empty()&&columns>=3){auto&last=lines.back();last.resize(std::min(last.size(),columns-3));last+="...";}
 return lines;
}
const char* terminalHeader(const Terminal& terminal){
 if(terminal.reactorAction==1)return "C:\\DEPTHWORKS\\CONTROL> R03.EXE";
 if(terminal.reactorAction)return "C:\\DEPTHWORKS\\CONTROL> COOLANT.EXE";
 if(terminal.activateState)return "C:\\DEPTHWORKS\\CONTROL> LOCAL.EXE";
 if(terminal.control)return "C:\\DEPTHWORKS\\CONTROL> DISPATCH.EXE";
 return "C:\\DEPTHWORKS\\LOGS> TYPE SHIFT.LOG";
}
const char* terminalStatus(const Game& game,const Terminal& terminal){
 if(terminal.activateState){
  if(terminal.requireState&&!game.state(terminal.requireState))return "LOCKED / SEE REQUIRED STEP ABOVE";
  if(game.state(terminal.activateState))return terminal.toggleState?"STATUS: MACHINERY PAUSED / USE CONTROL TO RESUME":"STATUS: COMMAND ACCEPTED";
  return "STATUS: LOCAL CONTROL READY";
 }
 if(terminal.reactorAction){switch(game.world().reactorStage()){
  case World::ReactorStage::NoDisk:return "NEXT: TAKE AUTH FLOPPY FROM UPPER WORKBENCH";
  case World::ReactorStage::DiskHeld:return "NEXT: INSERT AUTH FLOPPY AT THE R-03 COMPUTER";
  case World::ReactorStage::DiskLoaded:return "NEXT: PRIME P-01 FEED ON LOWER FLOOR";
  case World::ReactorStage::FeedPrimed:return "NEXT: PRIME P-02 RETURN ON UPPER FLOOR";
  case World::ReactorStage::ReturnPrimed:return "NEXT: RESET INTERLOCK AT THE R-03 COMPUTER";
  case World::ReactorStage::Released:return "STATUS: CIRCULATION ACCEPTED / BULKHEAD RELEASED";
 }}
 if(terminal.control)return game.world().hasLift()?"STATUS: LIFT DISPATCH / FOLLOW CAB PROCEDURE":game.world().controlReleased()?"STATUS: GANTRY CONTROL RELEASED":"STATUS: GANTRY CONTROL READY";
 return "STATUS: SHIFT LOG / READ ONLY";
}
std::uint32_t sampleBilinear(const std::vector<std::uint32_t>& pixels,int width,int height,float x,float y){
 x=std::clamp(x,0.f,float(width-1));y=std::clamp(y,0.f,float(height-1));
 int x0=int(x),y0=int(y),x1=std::min(width-1,x0+1),y1=std::min(height-1,y0+1);
 float fx=x-x0,fy=y-y0;
 auto mix=[](std::uint32_t a,std::uint32_t b,float t){std::uint32_t out=0;for(int c=0;c<4;++c){int shift=c*8;auto av=(a>>shift)&255u,bv=(b>>shift)&255u;out|=unsigned(av*(1-t)+bv*t)<<shift;}return out;};
 auto a=mix(pixels[size_t(y0*width+x0)],pixels[size_t(y0*width+x1)],fx);
 auto b=mix(pixels[size_t(y1*width+x0)],pixels[size_t(y1*width+x1)],fx);
 return mix(a,b,fy);
}
}

const std::array<std::array<unsigned char,5>, 53> glyphs = {{
{{0x7,0x5,0x5,0x5,0x7}},{{0x2,0x6,0x2,0x2,0x7}},{{0x7,0x1,0x7,0x4,0x7}},{{0x7,0x1,0x7,0x1,0x7}},{{0x5,0x5,0x7,0x1,0x1}},
{{0x7,0x4,0x7,0x1,0x7}},{{0x7,0x4,0x7,0x5,0x7}},{{0x7,0x1,0x2,0x2,0x2}},{{0x7,0x5,0x7,0x5,0x7}},{{0x7,0x5,0x7,0x1,0x7}},
{{0x2,0x5,0x7,0x5,0x5}},{{0x6,0x5,0x6,0x5,0x6}},{{0x3,0x4,0x4,0x4,0x3}},{{0x6,0x5,0x5,0x5,0x6}},{{0x7,0x4,0x6,0x4,0x7}},{{0x7,0x4,0x6,0x4,0x4}},
{{0x3,0x4,0x5,0x5,0x3}},{{0x5,0x5,0x7,0x5,0x5}},{{0x7,0x2,0x2,0x2,0x7}},{{0x1,0x1,0x1,0x5,0x2}},{{0x5,0x5,0x6,0x5,0x5}},{{0x4,0x4,0x4,0x4,0x7}},
{{0x5,0x7,0x7,0x5,0x5}},{{0x5,0x7,0x7,0x7,0x5}},{{0x2,0x5,0x5,0x5,0x2}},{{0x6,0x5,0x6,0x4,0x4}},{{0x2,0x5,0x5,0x3,0x1}},{{0x6,0x5,0x6,0x5,0x5}},
{{0x3,0x4,0x2,0x1,0x6}},{{0x7,0x2,0x2,0x2,0x2}},{{0x5,0x5,0x5,0x5,0x7}},{{0x5,0x5,0x5,0x5,0x2}},{{0x5,0x5,0x7,0x7,0x5}},{{0x5,0x5,0x2,0x5,0x5}},
{{0x5,0x5,0x2,0x2,0x2}},{{0x7,0x1,0x2,0x4,0x7}},{{0x0,0x0,0x0,0x0}},{{0x0,0x2,0x0,0x2,0x0}},
{{0x1,0x1,0x2,0x4,0x4}},{{0x0,0x0,0x7,0x0,0x0}},{{0x0,0x0,0x0,0x0,0x2}},{{0x4,0x2,0x1,0x2,0x4}},
{{0x1,0x2,0x4,0x2,0x1}},{{0x5,0x1,0x2,0x4,0x5}},{{0x1,0x2,0x2,0x2,0x1}},{{0x4,0x2,0x2,0x2,0x4}},
// ? ' , " + _ !   For a year every question on every green screen in the building ended in a colon.
{{0x7,0x1,0x2,0x0,0x2}},{{0x2,0x2,0x0,0x0,0x0}},{{0x0,0x0,0x0,0x2,0x4}},{{0x5,0x5,0x0,0x0,0x0}},{{0x0,0x2,0x7,0x2,0x0}},{{0x0,0x0,0x0,0x0,0x7}},{{0x2,0x2,0x2,0x0,0x2}}
}};
int gi(char c){if(c>='0'&&c<='9')return c-'0'; if(c>='A'&&c<='Z')return 10+c-'A'; if(c==' ')return 36;const char* extra="/-.><%()?',\"+_!";auto found=std::strchr(extra,c);return found?38+int(found-extra):37; }

extern std::atomic<long long> g_meshLoadMicros;
namespace {
// RM_STARTUP_PROFILE: where the renderer's setup goes, phase by phase, on stderr.
void startupMark(const char* label){static const bool on=std::getenv("RM_STARTUP_PROFILE")!=nullptr;if(!on)return;
 static auto last=std::chrono::steady_clock::now();auto now=std::chrono::steady_clock::now();
 std::fprintf(stderr,"startup: %-28s %8.1f ms (meshes so far %.1f ms)\n",label,std::chrono::duration<double,std::milli>(now-last).count(),g_meshLoadMicros.load()/1000.0);last=now;}
}
SoftwareRenderer::~SoftwareRenderer(){for(auto& job:m_warmJobs)if(job.valid())job.wait();}
void SoftwareRenderer::warmModel(int model,std::vector<const Texture*>* textures)const{
 if(model<0||model>=int(m_facilityMeshes.size()))return;
 const auto& mesh=m_facilityMeshes[size_t(model)];std::set<int> parts;
 for(const auto& face:mesh.triangles)parts.insert(face.part);
 for(int part:parts){const auto& texture=facilityTexture(model,part);if(textures)textures->push_back(&texture);}
}
// Some fixtures draw additional models without listing them as separate map objects.
static void collectFixtureModels(const World& world,int modelCount,std::vector<int>& models){
 for(const auto& fixture:world.fixtures()){
  if(fixture.model>=0&&fixture.model<modelCount)models.push_back(fixture.model);
  if(fixture.model==model::psx_locker){
   models.push_back(model::psx_locker_door_l);
   models.push_back(model::psx_locker_door_r);
  }
 }
 // Both resident rooms and lookahead need implicit ceiling fittings.
 // Otherwise turning toward an already resident neighbour can trigger
 // the first texture decode synchronously in ceilingLamp.
 for(const auto& light:world.lights())if(light.mount==WorldLightMount::Ceiling){
  const int fitting=light.fitting>=0?light.fitting:4; // Same fallback as ceilingLamp.
  if(fitting<modelCount)models.push_back(fitting);
 }
}
void SoftwareRenderer::warmChunks(const Game& game){
 const int chunks=game.chunkCount();if(int(m_warmKeys.size())<chunks)m_warmKeys.resize(size_t(chunks),0);
 std::erase_if(m_warmJobs,[](const std::shared_future<void>& job){return !job.valid()||job.wait_for(std::chrono::seconds(0))==std::future_status::ready;});
 // Install finished sign art on the render thread. A surprise entry may
 // have already drawn that sign synchronously. Keep the live texture then.
 if(m_signJob.valid()&&m_signJob.wait_for(std::chrono::seconds(0))==std::future_status::ready){
  for(auto& [key,texture]:m_signJob.get()){
   auto [it,inserted]=m_authoredSigns.try_emplace(key,std::move(texture));
   if(inserted&&m_gpu)m_gpu->prepare(it->second);
  }
 }
 // A neighbour's atlases, decoded behind play, go to the GPU a few a frame, ahead of its first sight.
 if(m_gpu){std::vector<const Texture*> batch;{std::lock_guard hold(m_warmLock);const size_t n=std::min<size_t>(8,m_gpuPending.size());batch.assign(m_gpuPending.begin(),m_gpuPending.begin()+std::ptrdiff_t(n));m_gpuPending.erase(m_gpuPending.begin(),m_gpuPending.begin()+std::ptrdiff_t(n));}
  if(!batch.empty())m_gpu->prepare(batch);}
 for(int level=0;level<chunks;++level){
  if(level!=game.level()&&!game.chunkResident(level))continue;
  const World& w=game.chunkWorld(level);const auto& clutter=game.chunkClutter(level);
  // The map by its serial, never its address (a later map can take a freed one's), and the models it holds.
  std::uint64_t key=(w.definitionIdentity().serial*1099511628211ull)^(std::uint64_t(w.worldId())<<56)^std::uint64_t(level+1);
  for(const auto& f:w.fixtures())key=(key^std::uint64_t(f.model+1))*1099511628211ull;for(const auto& c:clutter)key=(key^std::uint64_t(c.model+2))*1099511628211ull;
  for(const auto& light:w.lights())if(light.mount==WorldLightMount::Ceiling)
   key=(key^(std::uint64_t(light.fitting>=0?light.fitting:4)+0x100000000ull))*1099511628211ull;
  if(m_warmKeys[size_t(level)]==key)continue;
  m_warmKeys[size_t(level)]=key;
  std::vector<int> models;
  auto want=[&](int model){if(model>=0&&model<int(m_facilityMeshes.size()))models.push_back(model);};
  collectFixtureModels(w,int(m_facilityMeshes.size()),models);
  for(const auto& c:clutter)want(c.model);
  std::sort(models.begin(),models.end());models.erase(std::unique(models.begin(),models.end()),models.end());
  if(models.empty())continue;
  if(level==game.level()){
   // The map in play: decoded on every core before its first frame, its atlases on the GPU with it.
   std::vector<std::vector<const Texture*>> textures(models.size());
   std::atomic<size_t> next{0};std::exception_ptr failure;std::mutex failureLock;
   const unsigned count=retro::bootHardware().workers();std::vector<std::thread> workers;
   for(unsigned i=0;i<std::min<size_t>(count,models.size());++i)workers.emplace_back([&]{for(size_t k;(k=next++)<models.size();)try{warmModel(models[k],&textures[k]);}catch(...){std::lock_guard hold(failureLock);if(!failure)failure=std::current_exception();}});
   for(auto& worker:workers)worker.join();
   if(failure)std::rethrow_exception(failure);
   if(m_gpu){std::vector<const Texture*> all;for(const auto& list:textures)all.insert(all.end(),list.begin(),list.end());m_gpu->prepare(all);}
  }else{
   // A neighbour streamed in: one background thread, so play keeps its cores.
   m_warmJobs.push_back(std::async(std::launch::async,[this,models]{std::vector<const Texture*> textures;
    for(int model:models)try{warmModel(model,&textures);}catch(...){}
    std::lock_guard hold(m_warmLock);m_gpuPending.insert(m_gpuPending.end(),textures.begin(),textures.end());}));
  }
 }
}
void SoftwareRenderer::prepareAhead(const Game& game){
 // The far side of an open boundary may need a second neighbour as soon
 // as the player crosses. Give it the spare bake budget on the approach.
 static const bool off=GetEnvironmentVariableW(L"RM_NO_BUILD_AHEAD",nullptr,0)>0; // frame-time comparisons
 if(off||!m_gpu||!m_gpuFrame||game.titleScreen()||m_environmentInspection||m_buildBudgetMs<=0||m_buildSpentMs>0)return;
 // Speculative meshes stay resident alongside the rooms in use. Under
 // a 4 GiB ceiling they can force a mid-frame switch to software rendering.
 // Respect a real memory limit as well as the machine's installed RAM.
 static const bool limitedJob=[]{
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
  if(!QueryInformationJobObject(nullptr,JobObjectExtendedLimitInformation,&info,sizeof(info),nullptr))return false;
  const auto flags=info.BasicLimitInformation.LimitFlags;
  constexpr unsigned long long limit=4096ull<<20;
  return ((flags&JOB_OBJECT_LIMIT_PROCESS_MEMORY)&&info.ProcessMemoryLimit<=limit)||
         ((flags&JOB_OBJECT_LIMIT_JOB_MEMORY)&&info.JobMemoryLimit<=limit);
 }();
 const auto ram=retro::bootHardware().totalMiB;
 if(limitedJob||(ram&&ram<=4096))return;
 const auto& here=game.world();
 const Vec2 forward{std::cos(m_view.angle),std::sin(m_view.angle)};
 const bool crossing=(m_view.pos.y<6.f&&forward.y<-.4f&&here.openNorthBoundary())||
                     (m_view.pos.y>18.f&&forward.y>.4f&&here.openSouthBoundary())||
                     (m_view.pos.x<6.f&&forward.x<-.4f&&here.openWestBoundary())||
                     (m_view.pos.x>18.f&&forward.x>.4f&&here.openEastBoundary());
 // Give the initial foreground captures two frames to settle. For an
 // approaching crossing, use the remaining warm-up frames for the next map.
 if(m_buildWarm>0&&(!crossing||m_buildWarm>9||m_vrRendering))return;
 auto rect=[&](int a,int b){const auto p=game.chunkOffset(a),q=game.chunkOffset(b);return std::max(std::fabs(p.x-q.x),std::fabs(p.y-q.y));};
 const Vec2 eye=game.chunkOffset(game.level())+m_view.pos;
 int target=-1;std::uint64_t stamp=0;float best=1e30f;
 for(int level=0;level<game.chunkCount();++level){
  if(level==game.level()||game.chunkResident(level))continue;
  // Only a map a way leads to: through a door or an open edge of a map standing loaded (the map in play's first).
  bool close=false,beside=false;
  const Vec2 there=game.chunkOffset(level);
  for(int other=0;other<game.chunkCount()&&!beside;++other){
   if(other!=game.level()&&!game.chunkResident(other))continue;
   if(rect(level,other)>24.5f)continue;
   const World&from=game.chunkWorld(other);const Vec2 origin=game.chunkOffset(other),delta=there-origin;
   bool way=(std::fabs(delta.y)<.01f&&((delta.x>0&&from.openEastBoundary())||(delta.x<0&&from.openWestBoundary())))||(std::fabs(delta.x)<.01f&&((delta.y>0&&from.openSouthBoundary())||(delta.y<0&&from.openNorthBoundary())));
   for(const auto&door:from.doors())if(!way&&(door.entry||door.transfer)){const Vec2 probe{origin.x+(door.left+door.right)*.5f,origin.y+(door.entry?-.05f:24.05f)};way=probe.x>=there.x&&probe.x<there.x+24&&probe.y>=there.y&&probe.y<there.y+24;}
   if(way){close=true;beside=other==game.level();}
  }
  if(!close)continue;
  const std::uint64_t now=(game.chunkWorld(level).definitionIdentity().serial*1099511628211ull)^(std::uint64_t(game.worldId())<<56)^(std::uint64_t(game.staticRevision(level))<<8)^std::uint64_t(level+1);
  if(auto done=m_aheadDone.find(level);done!=m_aheadDone.end()&&done->second.stamp==now&&m_gpu->staticCacheCurrent(level,done->second.key))continue;
  const auto centre=game.chunkOffset(level)+Vec2{12,12};const float score=lengthSq(centre-eye)+(beside?0.f:1e6f);
  if(score<best){best=score;target=level;stamp=now;}
 }
 if(target<0){m_aheadWorld.reset();m_aheadLevel=-1;return;}
 if(m_aheadLevel!=target||m_aheadStamp!=stamp||!m_aheadWorld){
  // This frame only reads the map in; its models and textures decode behind play.
  m_aheadWorld=std::make_unique<World>(game.previewChunkWorld(target));m_aheadLevel=target;m_aheadStamp=stamp;
  std::vector<int> models;collectFixtureModels(*m_aheadWorld,int(m_facilityMeshes.size()),models);
  std::sort(models.begin(),models.end());models.erase(std::unique(models.begin(),models.end()),models.end());
  // Rasterizing a sign and its mip chain can consume an entire frame.
  // Limit lookahead to one job even if the player reverses direction.
  if(!m_signJob.valid()&&!m_aheadWorld->signs().empty()){
   std::vector<AuthoredSign> needed;
   for(const auto&sign:m_aheadWorld->signs())if(!m_authoredSigns.contains(signKey(sign)))needed.push_back(sign);
   if(!needed.empty())m_signJob=std::async(std::launch::async,[items=std::move(needed)]{
    std::vector<std::pair<std::string,Texture>> ready;
    for(const auto&sign:items)ready.emplace_back(signKey(sign),makeSign(sign));
    return ready;
   });
  }
  m_aheadModels={};
  if(!models.empty()){
   m_warmJobs.push_back(std::async(std::launch::async,[this,models]{std::vector<const Texture*> textures;
   for(int model:models)try{warmModel(model,&textures);}catch(...){}
   std::lock_guard hold(m_warmLock);m_gpuPending.insert(m_gpuPending.end(),textures.begin(),textures.end());}));
   m_aheadModels=m_warmJobs.back();
  }
  return;
 }
 const auto delta=game.chunkOffset(target)+Vec2{12,12}-eye;
 const bool close=lengthSq(delta)<52.f*52.f;
 const bool urgent=crossing&&close&&delta.x*forward.x+delta.y*forward.y>0.f;
 // A distant bake can block on a lazy mesh decoder. Wait for that
 // worker off the render thread. At the boundary, start the architecture
 // while meshes decode so we use the full available crossing budget.
 // m_warmJobs retains ownership even when the target changes.
 if(!urgent&&m_aheadModels.valid()&&m_aheadModels.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
 const double slice=m_vrRendering?2.:urgent?4.:close?2.:1.;
 AheadBuild build{m_aheadWorld.get(),std::min(slice,m_buildBudgetMs)};
 m_ahead=&build;try{drawScene(game,false,target);}catch(...){m_ahead=nullptr;throw;}m_ahead=nullptr;
 if(build.done){m_aheadDone[target]={stamp,build.key};m_aheadWorld.reset();m_aheadLevel=-1;}
}
void SoftwareRenderer::loadWholeLibrary(){
 for(size_t model=0;model<m_facilityMeshes.size();++model)warmModel(int(model));
 for(const auto& [name,entry]:m_libraryTextures)findFacilityTexture(name);
 // The lab reads the material records in a fixed order, whatever was decoded when.
 std::sort(materialRecords().begin(),materialRecords().end(),[](const MaterialRecord& a,const MaterialRecord& b){return a.name!=b.name?a.name<b.name:a.texels<b.texels;});
}
std::array<size_t,4> SoftwareRenderer::libraryResidency()const{
 size_t textures=0;for(const auto& [name,entry]:m_libraryTextures)textures+=entry->ready.load();
 return {m_facilityMeshes.loaded(),m_facilityMeshes.size(),textures,m_libraryTextures.size()};
}
void SoftwareRenderer::setTexturePresentScale(int scale){
 if(scale!=1&&scale!=2&&scale!=4)return;
 g_texturePresentScale=scale;
}
int SoftwareRenderer::texturePresentScale(){return g_texturePresentScale;}
void SoftwareRenderer::setCrispTexels(bool crisp){g_crispTexels=crisp;}
bool SoftwareRenderer::crispTexels(){return g_crispTexels;}
void SoftwareRenderer::setPostProcessing(bool enabled,bool occlusionView){g_postProcessing=enabled;g_postOcclusionView=occlusionView;}
bool SoftwareRenderer::postProcessing(){return g_postProcessing;}
void SoftwareRenderer::setPixelLighting(bool enabled){g_pixelLighting=enabled;}
namespace {bool g_glassLight=true;}
void SoftwareRenderer::setGlassLight(bool enabled){g_glassLight=enabled;}
bool SoftwareRenderer::pixelLighting(){return g_pixelLighting;}
void SoftwareRenderer::setTemporalAA(bool enabled){g_temporalAA=enabled;}
void SoftwareRenderer::grabPresented(std::vector<std::uint32_t>* into){if(m_gpu)m_gpu->grabPresented(into);}
void SoftwareRenderer::setTiltShift(bool enabled){g_tiltShift=enabled;}
void SoftwareRenderer::setDarkView(DarkView view){g_darkView=view;}
void SoftwareRenderer::setThirdPerson(bool enabled){g_thirdPerson=enabled;}
bool SoftwareRenderer::thirdPerson(){return g_thirdPerson;}
bool SoftwareRenderer::tiltShift(){return g_tiltShift;}
bool SoftwareRenderer::temporalAA(){return g_temporalAA;}
void SoftwareRenderer::setDetailLayer(int mode){g_detailLayer=mode;}
int SoftwareRenderer::detailLayer(){return g_detailLayer;}
bool SoftwareRenderer::enableHardware(void* window){
 if(m_gpu)return true;m_gpuWindow=window;
 // Delay-load the system Vulkan loader so unsupported machines can still run.
 static HMODULE loader=LoadLibraryW(L"vulkan-1.dll");
 if(!loader){m_gpuName="Software (Vulkan loader unavailable)";std::ofstream("RawMetal-renderer.txt")<<m_gpuName<<'\n';return false;}
 try{m_gpu=std::make_unique<GpuRenderer>(static_cast<HWND>(window));
  // Every atlas the engine holds, in this order, worked on all cores and uploaded in turn.
  std::vector<GpuRenderer::PrepareItem> queued;auto queue=[&](const Texture& texture){queued.push_back({&texture,nullptr});};
  for(const auto*texture:{&m_ashfallSky,&m_coastSky,&m_coastWater,&m_murkWater,&m_muzzleFlash,&m_pumpTexture,&m_compressorTexture,&m_pipeTexture,&m_gateTexture,&m_pressureWall,&m_pressureWallTop,&m_officeWallTop,&m_pressureFloor,&m_pressureMetal,&m_transferSign,&m_pumpSign,&m_controlSign,&m_surfaceSign,  &m_liftSign,&m_liftDispatch,&m_wall,&m_floor,&m_metal,&m_serviceFloor,&m_serviceCeiling,&m_officeCarpet,&m_arms,&m_weaponTexture,&m_enemyTexture,&m_waspTexture,&m_bruteTexture,&m_wingTexture,&m_medkitTexture,&m_shellsTexture,&m_nineTexture,&m_barrelTexture,&m_crateTexture,&m_concrete,&m_concreteFloor,&m_bulkhead,    &m_hazard,&m_chemicalSign,  &m_signRust,&m_panelMetal,&m_routePaint,&m_redPaint,&m_terminalTexture,&m_cautionSign})queue(*texture);
  for(const auto*texture:{&m_blood,&m_wardenTexture,&m_mutantTexture,&m_snatcherTexture,&m_chimeraTexture,&m_cursedTexture,&m_cursedGlow,&m_minerTexture,&m_minerGlow,&m_pointerTexture,&m_consoleTexture,&m_feedSign,&m_returnSign,  &m_terrainDirt,&m_terrainRock,&m_coastSand,&m_coastRock,&m_framePaint,&m_yellowSteel,&m_redSteel,&m_paleSteel,&m_panelSteel})queue(*texture);for(const auto&texture:m_bloodVariants)queue(texture);
  for(const auto&texture:m_hazmatTextures)queue(texture);
  // Worker/Witness materials are large too. Deferring their mip construction
  // until the first visible limb caused quarter-second gameplay stalls.
  for(const auto&texture:m_workerTextures)queue(texture);
  for(const auto&texture:m_claireTextures)queue(texture);
  if(m_limitatorTexturesReady)for(const auto&texture:m_limitatorTextures)queue(texture);
  if(m_leonTexturesReady)for(const auto&texture:m_leonTextures)queue(texture);
  if(m_kitTexturesReady){for(const auto&texture:m_kitTextures)queue(texture);for(const auto&texture:m_kitFpTextures)queue(texture);}
  for(const auto*texture:{&m_transformedTexture,&m_transformedGloves,&m_transformedBoots})queue(*texture);
  for(const auto&texture:m_transformedSheets)queue(texture);
  for(const auto&texture:m_staffTextures)queue(texture);
  if(!m_logo.pixels.empty())queue(m_logo);
  queue(m_droneTexture);queue(m_handgunTexture);queue(m_flamerTexture);queue(m_macTexture);queue(m_sniperTexture);queue(m_macAmmoTexture);queue(m_rifleAmmoTexture);queue(m_brassTexture);
  for(const auto&texture:m_paperProps)queue(texture);
  for(const auto&role:m_cleanupTextures)for(const auto&texture:role)queue(texture);
  for(const auto&texture:m_clutterTextures)queue(texture);for(const auto&[name,unused]:m_facilityOrder){
   if(auto eager=m_facilityTextures.find(name);eager!=m_facilityTextures.end()){queue(eager->second);continue;}
   if(auto lazy=m_libraryTextures.find(name);lazy!=m_libraryTextures.end()){auto&entry=*lazy->second;if(entry.ready.load())queue(entry.texture);else queued.push_back({nullptr,&entry.sortSlot});}}
  for(const auto&texture:m_surfaceTextures)queue(texture);
  std::vector<Texture> paints;paints.reserve(6);for(uint32_t color:{0xffd1f1dau,0xffdf9849u,0xff53aec4u,0xff343834u,0xffb84728u,0xff302c27u}){paints.push_back(Texture{1,1,{color}});queue(paints.back());}
  m_gpu->prepare(queued);
  startupMark("gpu prepare");m_animationWorker=std::make_unique<FrameWorker>();m_gpuName="Vulkan / "+m_gpu->adapter();std::ofstream("RawMetal-renderer.txt")<<m_gpuName<<'\n';return true;}
 catch(const std::exception&e){m_gpu.reset();m_gpuName="Software fallback: "+std::string(e.what());std::ofstream("RawMetal-renderer.txt")<<m_gpuName<<'\n';return false;}
}
std::uint64_t SoftwareRenderer::vrMirrorFrames()const{return m_gpu?m_gpu->mirrorFrames():0;}
std::array<std::uint64_t,4> SoftwareRenderer::atlasUploadStatistics()const{return m_gpu?m_gpu->uploadStatistics():std::array<std::uint64_t,4>{};}
bool SoftwareRenderer::hardwarePresentsWindow()const{return m_gpu&&(m_gpu->hasSurface()||m_gpu->vrActive());}
SoftwareRenderer::SoftwareRenderer(int w,int h):m_width(w),m_height(h),m_pixels(size_t(w*h)),m_depth(size_t(w),9999.f),m_zbuffer(size_t(w*h),9999.f){startupMark("members (meshes)");m_wall=loadTexture(101);m_floor=loadTexture(102);m_metal=loadTexture(103);m_arms=loadTexture(106);m_weaponTexture=loadTexture(112);m_enemyTexture=loadTexture(113);m_waspTexture=loadTexture(115);m_bruteTexture=loadTexture(117);m_wingTexture=loadTexture(118);
 const char* materialNames[]={"wall_6","wall_7","wall_8","wall_5","floor_1","ceiling_1","vent_1","lamp_1_on","door_1","generator_1","metal_4","metal_3","metal_6","wall_box_2","stairs_1"};
 for(int i=0;i<15;++i)emplaceFacility(materialNames[i],loadTexture(172+i));
 m_serviceCeiling=m_facilityTextures.at("ceiling_1");
 auto liftCeiling=[](std::uint32_t&pixel){for(int shift:{0,8,16}){auto channel=(pixel>>shift)&255u;pixel=(pixel&~(255u<<shift))|(std::min(255u,unsigned(channel*1.8f))<<shift);}};
 for(auto&pixel:m_serviceCeiling.pixels)liftCeiling(pixel);for(auto&level:m_serviceCeiling.mips)for(auto&pixel:level)liftCeiling(pixel);
 deriveSurfaceNormal(m_serviceCeiling,.75f);m_serviceCeiling.glossStrength=.24f;
 m_consoleTexture=loadTexture(241);m_wardenTexture=loadTexture(243);m_mutantTexture=loadTexture(273);m_snatcherTexture=loadTexture(2127);m_chimeraTexture=loadTexture(2130);
 // The cursed equipment: rusted steel with a little sheen; its lamp's lens (the *_glow material) lights
 // itself from its bright texels as a library *_glow finish does, and nothing else on the sheet glows.
 m_cursedTexture=loadTexture(2442);m_cursedTexture.glossStrength=.22f;m_minerTexture=loadTexture(3431);m_minerTexture.glossStrength=.3f;m_pointerTexture=loadTexture(3511);m_pointerTexture.glossStrength=.3f;
 for(int i=0;i<3;++i){auto& t=m_transformedSheets[size_t(i)];t=loadTexture(3514+i*3);deriveSurfaceNormal(t,.35f);t.glossStrength=i==1?.22f:.12f;}
 for(auto [sheet,lit]:{std::pair{&m_cursedTexture,&m_cursedGlow},std::pair{&m_minerTexture,&m_minerGlow}}){auto& glow=*lit;glow=*sheet;glow.emission.resize(glow.pixels.size());
 for(size_t i=0;i<glow.pixels.size();++i){auto p=glow.pixels[i];float y=(((p>>16)&255)*.3f+((p>>8)&255)*.59f+(p&255)*.11f)/255.f;
  float k=std::clamp((y-.28f)/.4f,0.f,1.f);unsigned r=unsigned(((p>>16)&255)*k),g=unsigned(((p>>8)&255)*k),b=unsigned((p&255)*k);glow.emission[i]=0xff000000u|(r<<16)|(g<<8)|b;}}
 for(auto& texture:m_hazmatTextures)texture=loadTexture(246);
 for(int i=0;i<3;++i){m_workerTextures[i]=loadTexture(279+i);deriveSurfaceNormal(m_workerTextures[i],.35f);m_workerTextures[i].glossStrength=.05f;}
 for(int i=0;i<10;++i){auto&texture=m_claireTextures[size_t(i)];texture=loadTexture(2302+i);deriveSurfaceNormal(texture,.3f);texture.glossStrength=i==3||i==4||i==7?.18f:.05f;}
 // The Limitator's two materials (body, head). Without them he is not offered: playerBody gives Claire.
 try{for(int i=0;i<2;++i){auto&texture=m_limitatorTextures[size_t(i)];texture=loadTexture(2293+i);deriveSurfaceNormal(texture,.3f);texture.glossStrength=.05f;}m_limitatorTexturesReady=true;}catch(const std::exception&){m_limitatorTexturesReady=false;}
 // Leon's four flat materials (fur, inner ear and pads, black, metal). Without them he is not offered: playerBody gives the Limitator.
 try{for(int i=0;i<4;++i){auto&texture=m_leonTextures[size_t(i)];texture=loadTexture(2273+i);deriveSurfaceNormal(texture,.3f);texture.glossStrength=.05f;}m_leonTexturesReady=true;}catch(const std::exception&){m_leonTexturesReady=false;}
 try{
  for(int i=0;i<4;++i){auto& texture=m_kitTextures[size_t(i)];texture=loadTexture(3413+i);deriveSurfaceNormal(texture,.2f);texture.glossStrength=.035f;}
  for(int i=0;i<2;++i){auto& t=m_kitFpTextures[size_t(i)];t=loadTexture(3421+i);deriveSurfaceNormal(t,.12f);t.glossStrength=i?.08f:.025f;}
  m_kitTexturesReady=true;
 }catch(const std::exception&){m_kitTexturesReady=false;}
 // The transformed wear the same suit, drained of colour and darkened with
 // ash: half the saturation, two thirds the light, an olive cast.
 {auto scorch=[](std::uint32_t&pixel){float r=float((pixel>>16)&255),g=float((pixel>>8)&255),b=float(pixel&255),grey=r*.3f+g*.59f+b*.11f;
   auto channel=[&](float c,float cast){return std::uint32_t(std::clamp((grey+(c-grey)*.5f)*.66f*cast,0.f,255.f));};
   pixel=(pixel&0xff000000u)|(channel(r,1.02f)<<16)|(channel(g,1.f)<<8)|channel(b,.82f);};
  Texture* scorched[]={&m_transformedTexture,&m_transformedGloves,&m_transformedBoots};
  for(int i=0;i<3;++i){auto&texture=*scorched[i];texture=loadTexture(279+i);for(auto&pixel:texture.pixels)scorch(pixel);for(auto&level:texture.mips)for(auto&pixel:level)scorch(pixel);deriveSurfaceNormal(texture,.35f);texture.glossStrength=.05f;}}
 for(int i=0;i<6;++i){auto&texture=m_staffTextures[size_t(i)];texture=loadTexture(i<4?696+i*4:712+(i-4));deriveSurfaceNormal(texture,.35f);texture.glossStrength=i==5?.2f:.05f;}
 for(int role=0;role<kCleanupBodies;++role){const auto resources=cleanupBodyResources(role);for(int i=0;i<2;++i){auto&texture=m_cleanupTextures[role][i];texture=loadTexture(resources.textures[size_t(i)]);deriveSurfaceNormal(texture,.25f);texture.glossStrength=.12f;}
   auto joints=loadResource(resources.skin);uint32_t corners=0;if(joints.size()<104||std::memcmp(joints.data(),"RMC2",4))throw std::runtime_error("Invalid cleanup attachment calibration");std::memcpy(&corners,joints.data()+100,4);
   const auto&mesh=*cleanupMeshes()[size_t(role)];if(corners!=mesh.triangles.size()*3||joints.size()!=104+size_t(corners)*4)throw std::runtime_error("Cleanup attachment topology mismatch");
   std::memcpy(m_cleanupArms[role].data(),joints.data()+4,72);std::memcpy(m_cleanupPalms[role].data(),joints.data()+76,24);m_cleanupWeights[role].resize(corners);std::memcpy(m_cleanupWeights[role].data(),joints.data()+104,size_t(corners)*4);for(const auto&weight:m_cleanupWeights[role])if(weight[3]>1)throw std::runtime_error("Invalid cleanup arm side");}
 m_handgunTexture=loadTexture(338);deriveSurfaceNormal(m_handgunTexture,.12f);m_handgunTexture.glossStrength=.25f;
 m_flamerTexture=loadTexture(7328);deriveSurfaceNormal(m_flamerTexture,.12f);m_flamerTexture.glossStrength=.2f;
 // Parkerized black: a little sheen, no relief taken from the sheet's noise (it sparkled grey).
 m_macTexture=loadTexture(3354);m_macTexture.glossStrength=.08f;
 m_sniperTexture=loadTexture(3391);m_sniperTexture.glossStrength=.3f;
 m_macAmmoTexture=loadTexture(3356);m_rifleAmmoTexture=loadTexture(3395);m_brassTexture=loadTexture(3358);m_brassTexture.glossStrength=.35f;
 m_droneTexture=loadTexture(335);deriveSurfaceNormal(m_droneTexture,.3f);m_droneTexture.glossStrength=.2f;
 {auto emission=loadTexture(336);if(emission.width!=m_droneTexture.width||emission.height!=m_droneTexture.height)throw std::runtime_error("Drone emission dimensions mismatch");m_droneTexture.emission=std::move(emission.pixels);}
 {Texture missing{64,64,std::vector<std::uint32_t>(64*64)};for(int y=0;y<64;++y)for(int x=0;x<64;++x)missing.pixels[size_t(y*64+x)]=((x/8+y/8)&1)?0xff000000u:0xffff00ffu;prepareDecal(missing,false);m_missingTexture=std::move(missing);}
 m_ironTexture=loadTexture(349);attachNormal(m_ironTexture,350,true,0);m_ironTexture.glossStrength=.22f;
 m_darkMetalTexture=loadTexture(351);attachNormal(m_darkMetalTexture,352,true,0);m_darkMetalTexture.glossStrength=.3f;
 m_rubberTexture=loadTexture(353);attachNormal(m_rubberTexture,354,true,0);m_rubberTexture.glossStrength=.06f;
 m_leatherTexture=loadTexture(355);deriveSurfaceNormal(m_leatherTexture,.25f);m_leatherTexture.glossStrength=.12f;
 m_idFabricTexture=loadTexture(356);m_medkitCaseTexture=loadTexture(357);m_medkitLabelTexture=loadTexture(358);
 m_glassTexture=[](){const int n=128;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
  auto hash=[](int x,int y,unsigned k){unsigned h=unsigned(x)*73856093u^unsigned(y)*19349663u^k;h=(h^(h>>13))*1274126177u;return float((h>>24)&255u)/255.f;};
  auto smooth=[&](float x,float y,unsigned k,int cell){int x0=int(std::floor(x/cell)),y0=int(std::floor(y/cell));float fx=x/cell-x0,fy=y/cell-y0;fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
   auto at=[&](int i,int j){return hash((i%(n/cell)+n/cell)%(n/cell),(j%(n/cell)+n/cell)%(n/cell),k);};
   return at(x0,y0)*(1-fx)*(1-fy)+at(x0+1,y0)*fx*(1-fy)+at(x0,y0+1)*(1-fx)*fy+at(x0+1,y0+1)*fx*fy;};
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){
   float dust=smooth(float(x),float(y),0x51u,32)*.6f+smooth(float(x),float(y),0x77u,8)*.4f;
   float settle=float(y)/n;dust*=.55f+.6f*settle;
   // Soft, even film of grime that gathers toward the bottom edge; faint
   // broad wipe marks; no bright specks (they read as stars, not dust).
   float wipe=std::fabs(std::sin((float(x)*.03f+std::sin(float(y)*.02f)*1.2f)));float smear=std::pow(1.f-wipe,10.f)*smooth(float(x),float(y),0x91u,32)*.5f;
   float a=std::clamp(.115f+dust*.025f+smear*.025f,0.f,.16f);
   float l=std::clamp(.55f+dust*.12f+smear*.1f,0.f,1.f);
   unsigned r=unsigned(l*35.f),g=unsigned(l*40.f),b=unsigned(l*44.f);
   t.pixels[size_t(y*n+x)]=(unsigned(a*255.f)<<24)|(r<<16)|(g<<8)|b;}
  t.transparent=true;t.glossStrength=.9f;return t;}();
 prepareDecal(m_glassTexture,false);
 // The purchased chain-link fence (Shacks, Shanties, Sheds and Gantries pack): wire over nothing, cut out by its alpha.
 m_chainLink=loadTexture(2855);m_chainLink.glossStrength=.35f;
 // A cut shows meat with bone at its middle.
 {auto&red=m_stump[0];red=loadTexture(247);
  for(int y=0;y<red.height;++y)for(int x=0;x<red.width;++x){auto&pixel=red.pixels[size_t(y*red.width+x)];float dx=(x+.5f)/red.width-.5f,dy=(y+.5f)/red.height-.5f,d=std::sqrt(dx*dx+dy*dy);
   float r=float((pixel>>16)&255u),g=float((pixel>>8)&255u),b=float(pixel&255u);
   float bone=std::clamp((.085f-d)/.02f,0.f,1.f),marrow=std::clamp((.04f-d)/.015f,0.f,1.f),ring=std::clamp(1.f-std::fabs(d-.115f)/.03f,0.f,1.f),rim=std::clamp((d-.36f)/.14f,0.f,1.f);
   float grain=.85f+.15f*float(((x*7+y*13)^(x*3))&15)/15.f;
   r*=1-.45f*ring-.35f*rim;g*=1-.45f*ring-.35f*rim;b*=1-.45f*ring-.35f*rim;
   r+=(196.f*grain-r)*bone;g+=(178.f*grain-g)*bone;b+=(150.f*grain-b)*bone;
   r+=(120.f-r)*marrow*.8f;g+=(34.f-g)*marrow*.8f;b+=(30.f-b)*marrow*.8f;
   pixel=0xff000000u|(std::uint32_t(std::clamp(r,0.f,255.f))<<16)|(std::uint32_t(std::clamp(g,0.f,255.f))<<8)|std::uint32_t(std::clamp(b,0.f,255.f));}
  // The other fluids: the wet of the cut takes the fluid's hue (bone stays bone).
  static constexpr float hue[size_t(Fluid::Count)][3]={{1,1,1},{.86f,.95f,.34f},{.30f,.78f,.88f},{.42f,.36f,.30f}};
  for(size_t fluid=1;fluid<size_t(Fluid::Count);++fluid){auto&cut=m_stump[fluid];cut=red;const float lift=fluid==size_t(Fluid::Goo)?18.f:0.f;
   // A machine's cut is torn steel, not meat: a grey of the meat's grain, bright at the rim and the bore,
   // the wet in it black-brown oil.
   if(fluid==size_t(Fluid::Oil)){for(int y=0;y<cut.height;++y)for(int x=0;x<cut.width;++x){auto&pixel=cut.pixels[size_t(y*cut.width+x)];
     const float dx=(x+.5f)/cut.width-.5f,dy=(y+.5f)/cut.height-.5f,d=std::sqrt(dx*dx+dy*dy);
     const float r=float((pixel>>16)&255u),g=float((pixel>>8)&255u),b=float(pixel&255u),grain=(r+g+b)/3.f,wet=std::clamp((r-std::max(g,b))/90.f,0.f,1.f);
     const float bore=std::clamp((.09f-d)/.03f,0.f,1.f),rim=std::clamp(1.f-std::fabs(d-.42f)/.06f,0.f,1.f);
     float steel=46.f+.45f*grain+90.f*rim+70.f*bore;const float oil=.55f*wet*(1-rim);
     const float nr=steel*(1-oil)+40.f*oil,ng=steel*(1-oil)+33.f*oil,nb=(steel+6.f)*(1-oil)+26.f*oil;
     pixel=0xff000000u|(std::uint32_t(std::clamp(nr,0.f,255.f))<<16)|(std::uint32_t(std::clamp(ng,0.f,255.f))<<8)|std::uint32_t(std::clamp(nb,0.f,255.f));}
    continue;}
   for(auto&pixel:cut.pixels){float r=float((pixel>>16)&255u),g=float((pixel>>8)&255u),b=float(pixel&255u),wet=std::clamp((r-std::max(g,b))/90.f,0.f,1.f),value=std::max({r,g,b});
    float nr=r+(value*hue[fluid][0]-r)*wet,ng=g+(value*hue[fluid][1]+lift-g)*wet,nb=b+(value*hue[fluid][2]-b)*wet;
    pixel=0xff000000u|(std::uint32_t(std::clamp(nr,0.f,255.f))<<16)|(std::uint32_t(std::clamp(ng,0.f,255.f))<<8)|std::uint32_t(std::clamp(nb,0.f,255.f));}}
 }
 // The blood decals: each sheet cut into its cells, every cell tinted once per fluid (its grey is wetness).
 {static constexpr int cell[size_t(BloodJob::Count)]={128,96,96,128,32,64};
  for(int job=0;job<int(BloodJob::Count);++job){const Texture sheet=loadTexture(2435+job);const int w=cell[job],h=sheet.height,count=std::max(1,sheet.width/w);
   for(int c=0;c<count;++c)for(size_t fluid=0;fluid<size_t(Fluid::Count);++fluid){Texture t;t.width=w;t.height=h;t.pixels.resize(size_t(w*h));const auto&tint=fluidTint[fluid];
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){const auto src=sheet.pixels[size_t(y*sheet.width+c*w+x)];const float wet=float((src>>16)&255u)/255.f;
     t.pixels[size_t(y*w+x)]=(src&0xff000000u)|(std::uint32_t(tint[0]*wet)<<16)|(std::uint32_t(tint[1]*wet)<<8)|std::uint32_t(tint[2]*wet);}
    t.transparent=true;prepareDecal(t);m_bloodDecals[fluid][size_t(job)].push_back(std::move(t));}}}   // alpha-blended, as every other mark on a surface
 m_blood=loadTexture(249);for(auto&pixel:m_blood.pixels)if((pixel&0xffffffu)<0x100000u)pixel=0;prepareDecal(m_blood);
 for(int species=0;species<int(creatureVisuals.size());++species){auto&variant=m_bloodVariants[size_t(species)];variant=m_blood;const auto&fluidColour=fluidTint[size_t(creatureVisuals[size_t(species)].fluid)];const int tr=fluidColour[0],tg=fluidColour[1],tb=fluidColour[2];
  for(auto&pixel:variant.pixels){float intensity=float(std::max({(pixel>>16)&255u,(pixel>>8)&255u,pixel&255u}))/255.f;auto r=std::uint32_t(tr*intensity),g=std::uint32_t(tg*intensity),b=std::uint32_t(tb*intensity);pixel=(pixel&0xff000000u)|(r<<16)|(g<<8)|b;}prepareDecal(variant);
 }
 emplaceFacility("pc_1",loadTexture(192));emplaceFacility("keyboard_1",loadTexture(193));
 emplaceFacility("machinery_mx_1",loadTexture(143));
 emplaceFacility("transformer_box_hr_2",loadTexture(261));
 emplaceFacility("metal_hr_6_1",loadTexture(262));
  emplaceFacility("wood_1",loadTexture(266));
  emplaceFacility("wooden_crate_8",loadTexture(276));
 emplaceFacility("van_3",loadTexture(268));
 emplaceFacility("metal_2_1",loadTexture(269));
 emplaceFacility("vent_4",loadTexture(287));
 emplaceFacility("wooden_crate_hx_2_1",loadTexture(289));
 emplaceFacility("electronics_etx_part_1",loadTexture(291));
 emplaceFacility("keypad_1",loadTexture(293));
 // OFFICE pack models bind by their OBJ usemtl names.
 const char* officeMaterials[]={"desk_2","computer","tv","office_chair_black","file_cabinet_large","file_cabinet","desk_phone","mug","watercooler","coffee_machine","bookcase","Binders"};
 for(int i=0;i<12;++i)emplaceFacility(officeMaterials[i],loadTexture(374+i));
 // Mega Pack industrial set pieces bind by their OBJ usemtl names.
 const char* industrialMaterials[]={"metal_hr_1","metal_hr_2","metal_hr_1_dark_smooth","metal_floor_mx_1","grate_hm_1_1","steel_beams_hr_1","pipe_mp_1","valve_1"};
 for(int i=0;i<8;++i)emplaceFacility(industrialMaterials[i],loadTexture(407+i));
 // Freight set pieces (models 47-55) from the same library, also by usemtl.
 const char* freightMaterials[]={"shipping_containers_mx_1","metal_barrel_mp_1","vending_machine_1","planks_hr_2","Road_Blocks","concrete_hr_1","gas_cylinder_mx_1"};
 for(int i=0;i<7;++i)emplaceFacility(freightMaterials[i],loadTexture(436+i));
 // Metro pack (models 56-61): the subway car and station furniture. Material
 // names carry a metro_ prefix so they never collide with other packs.
 const char* metroMaterials[]={"metro_Door","metro_Floor","metro_Trains","metro_Trains_01","metro_metal","metro_metal_01","metro_metal_02","metro_metal_03","metro_metal_04","metro_seats","metro_automatic_ticket_gate","metro_ticket_machine","metro_trash_can","metro_metro_map","metro_Chair"};
 for(int i=0;i<15;++i)emplaceFacility(metroMaterials[i],loadTexture(449+i));
 emplaceFacility("metro_Glass",m_glassTexture);
 emplaceFacility("metro_Vending_machine",loadTexture(465));
startupMark("core textures"); // Library imports (tools/library/register.py): "material resource" per line. Each is
 // decoded and finished the first time a model asks for it (findFacilityTexture), not here.
 {auto text=loadResource(466);std::istringstream lines(std::string(text.begin(),text.end()));std::string material;int resource=0;
  while(lines>>material>>resource)if(m_facilityOrder.emplace(material,0),!m_facilityTextures.count(material)&&!m_libraryTextures.count(material)){auto entry=std::make_unique<LibraryTexture>();entry->resource=resource;m_libraryTextures.emplace(material,std::move(entry));}}
startupMark("library textures"); for(int area=0;area<3;++area){m_areaWalls[size_t(area)]=loadTexture(415+area*2);attachNormal(m_areaWalls[size_t(area)],416+area*2,true,0);
  m_areaFloors[size_t(area)]=loadTexture(421+area*2);attachNormal(m_areaFloors[size_t(area)],422+area*2,true,0);}
 m_areaWalls[1].glossStrength=.2f;m_areaWalls[2].glossStrength=.16f;
 // Lit screens: desk CRTs show a green terminal, CCTV sets a camera feed.
 for(auto [material,resource]:{std::pair{"computer",394},std::pair{"tv",395}}){auto&screen=m_facilityTextures.at(material);auto emission=loadTexture(resource);
  if(emission.width!=screen.width||emission.height!=screen.height)throw std::runtime_error("Office screen emission dimensions mismatch");screen.emission=std::move(emission.pixels);}
 m_officeWall=loadTexture(386);attachNormal(m_officeWall,387,true,0);
 m_dropCeiling=loadTexture(388);attachNormal(m_dropCeiling,389,true,0);
 m_securityCarpet=loadTexture(390);attachNormal(m_securityCarpet,391,true,0);
 m_officeTile=loadTexture(392);attachNormal(m_officeTile,393,true,0);m_officeTile.glossStrength=.18f;
 const char* forkliftMaterials[]={"fl_tire.bmp_fl_tire.png","fl_back.bmp_fl_back.png","fl_front.bmp_fl_front.png","fl_grey.bmp_fl_grey.png","fl_lift.bmp_fl_lift.png","fl_top.bmp_fl_top.png","fl_side.bmp_fl_side.png","fl_gate.bmp_fl_gate.png"};
 for(int i=0;i<8;++i)emplaceFacility(forkliftMaterials[i],loadTexture(295+i));
 // A pale painted shipping finish retains the supplied atlas's grain,
 // seams and black shipment stamp; the embedded source pixels stay intact.
 {auto&packing=m_facilityTextures.at("wooden_crate_hx_2_1");for(auto&pixel:packing.pixels){
   unsigned gray=((pixel>>16&255)*30+(pixel>>8&255)*59+(pixel&255)*11)/100;
   float variation=(float(gray)-92.f)*.82f;
   auto channel=[&](int base){return unsigned(std::clamp(int(base+variation),0,255));};
   if(gray>30)pixel=(pixel&0xff000000u)|(channel(184)<<16)|(channel(191)<<8)|channel(176);
  }prepareDecal(packing,false);}
 {auto&console=m_facilityTextures.at("electronics_etx_part_1");auto emission=loadTexture(292);
  if(console.width!=emission.width||console.height!=emission.height)throw std::runtime_error("Console emission dimensions mismatch");
  console.emission=std::move(emission.pixels);
  // The CRT face is a separate material in the supplied mesh. Place native
  // green status graphics inside its UV island, preserving the bezel atlas.
  auto screen=console;screen.emission.assign(screen.pixels.size(),0);
  for(int y=327;y<=370;++y)for(int x=377;x<=441;++x)screen.pixels[size_t(y*screen.width+x)]=rgb(8,19+(y%2)*2,14);
  auto mark=[&](int x,int y,std::uint32_t color){size_t i=size_t(y*screen.width+x);screen.pixels[i]=color;screen.emission[i]=color;};
  auto label=[&](int x,int y,const char*str){for(;*str;++str,x+=4){auto glyph=glyphs[size_t(gi(*str))];for(int row=0;row<5;++row)for(int col=0;col<3;++col)if(glyph[row]&(1<<(2-col)))mark(x+col,y+row,rgb(69,178,117));}};
  label(382,332,"SYSTEM 02");label(382,343,"LINK READY");
  for(int row=0;row<3;++row)for(int x=382;x<428-row*9;++x)mark(x,354+row*4,rgb(32,107,73));
  emplaceFacility("electronics_etx_part_1_screen",std::move(screen));
 }
 m_officeCarpet=loadTexture(270);deriveSurfaceNormal(m_officeCarpet,.6f);m_officeCarpet.glossStrength=.04f;
 {auto emission=loadTexture(194);auto&lamp=m_facilityTextures.at("lamp_1_on");if(emission.width!=lamp.width||emission.height!=lamp.height)throw std::runtime_error("Lamp emission dimensions mismatch");lamp.emission=std::move(emission.pixels);}
 // Remove fine grain before it becomes relief and gets baked into the
 // mip chain. Reject high-contrast neighbours to preserve receiver edges.
 {
  auto& t=m_weaponTexture;
  const auto source=t.pixels;
  for(int y=1;y<t.height-1;++y)for(int x=1;x<t.width-1;++x){
   const int i=y*t.width+x;
   const auto center=source[i];
   int r=0,g=0,b=0,total=0;
   for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
    const auto p=source[i+dy*t.width+dx];
    const auto delta=[&](int shift){return std::abs(int((p>>shift)&255)-int((center>>shift)&255));};
    if((p>>24)!=(center>>24)||std::max({delta(0),delta(8),delta(16)})>32)continue;
    const int weight=(dx?1:2)*(dy?1:2);
    r+=weight*((p>>16)&255);g+=weight*((p>>8)&255);b+=weight*(p&255);total+=weight;
   }
   const auto mean=[&](int v){return unsigned((v+total/2)/total);};
   t.pixels[i]=(center&0xff000000u)|(mean(r)<<16)|(mean(g)<<8)|mean(b);
  }
 }
 m_arms.glossStrength=.06f;deriveSurfaceNormal(m_weaponTexture,.14f);
 m_barrelTexture=loadTexture(122);m_crateTexture=loadTexture(124);m_concrete=loadTexture(125);deriveSurfaceNormal(m_concrete,1.35f);m_bulkhead=loadTexture(126);m_bulkhead.glossStrength=.48f;
 for(int i=0;i<6;++i)m_clutterTextures[i]=loadTexture(152+i*2);
 m_medkitTexture=loadTexture(134);m_shellsTexture=loadTexture(136);m_nineTexture=loadTexture(105);
 m_terminalTexture=loadTexture(137);m_cautionSign=loadTexture(138);prepareDecal(m_cautionSign);
 m_muzzleFlash=loadTexture(139);m_muzzleFlash.additive=true;prepareDecal(m_muzzleFlash);
 m_pumpTexture=loadTexture(141);m_compressorTexture=loadTexture(143);m_pipeTexture=loadTexture(145);m_gateTexture=loadTexture(147);
 // Industrial painted steel catches broad fixture highlights without reading as chrome.
 m_pumpTexture.glossStrength=.28f;m_compressorTexture.glossStrength=.36f;
 m_pipeTexture.glossStrength=.42f;m_gateTexture.glossStrength=.32f;
 m_pressureWall=loadTexture(148);m_pressureFloor=loadTexture(149);deriveSurfaceNormal(m_pressureFloor,2.6f);m_pressureMetal=loadTexture(150);
 // Worn paint/concrete remain dielectrics. Smoothness tunes GGX lobe width;
 // keep opaque values below .5 because surface.z also carries blend flags.
 m_wall.glossStrength=.16f;m_floor.glossStrength=.24f;
 m_pressureWall.glossStrength=.20f;m_pressureFloor.glossStrength=.32f;
 m_pressureMetal.glossStrength=.44f;m_concrete.glossStrength=.08f;
 // Physical response is shared by every use of the imported material.
 // A name both in the library and set up above after it was read (the forklift's, the console
 // screen's) kept the library's texture: the first emplace won.
 for(const auto& [name,entry]:m_libraryTextures)m_facilityTextures.erase(name);
 for(auto&[name,texture]:m_facilityTextures)finishFacilityTexture(name,texture);

 {auto&computer=m_facilityTextures.at("pc_1");
  if(computer.width!=348||computer.height!=307)throw std::runtime_error("Computer CRT atlas dimensions mismatch");
  // Mesh 191's screen is polygon 86: sampled atlas coordinates
  // x21.38..152.62, y22.72..120.46. No other polygon overlaps this island.
  // Leave its dark rim, bezel, keyboard and casing pixels exactly as supplied.
  // Add phosphor after deriving the original glass/case normals: glyphs must
  // emit light from the display, rather than becoming embossed surface relief.
  computer.emission.assign(computer.pixels.size(),0);
  for(int y=25;y<=117;++y)for(int x=24;x<=149;++x){size_t index=size_t(y*computer.width+x);computer.pixels[index]=rgb(4,13+y%2,9);computer.emission[index]=rgb(1,4+y%2,2);}
  auto mark=[&](int x,int y,std::uint32_t color,std::uint32_t glow){if(x<24||x>149||y<25||y>117)return;size_t index=size_t(y*computer.width+x);computer.pixels[index]=color;computer.emission[index]=glow;};
  auto label=[&](int x,int y,const char* str,int scale,std::uint32_t color,std::uint32_t glow){for(;*str;++str,x+=4*scale){auto glyph=glyphs[size_t(gi(*str))];for(int row=0;row<5;++row)for(int col=0;col<3;++col)if(glyph[row]&(1<<(2-col)))for(int j=0;j<scale;++j)for(int i=0;i<scale;++i)mark(x+col*scale+i,y+row*scale+j,color,glow);}};
  auto green=rgb(38,132,78),emission=rgb(19,93,49),dim=rgb(23,84,49),dimEmission=rgb(9,45,23);
  label(30,30,"DEPTHWORKS",2,rgb(59,178,103),rgb(34,128,68));
  for(int x=30;x<=143;++x)mark(x,43,dim,dimEmission);
  label(30,48,"LOCAL RECORDS",1,green,emission);label(30,58,"> TERMINAL READY",1,green,emission);
  label(34,73,"01 OPERATIONS",1,dim,dimEmission);label(34,83,"02 MAINTENANCE",1,dim,dimEmission);label(34,93,"03 TRANSFER LOG",1,dim,dimEmission);
  for(int x=30;x<=143;++x)mark(x,104,dim,dimEmission);
  label(30,109,">",1,green,emission);for(int y=109;y<114;++y)for(int x=38;x<41;++x)mark(x,y,green,emission);
  prepareDecal(computer,false);
 }

 m_ashfallSky=loadTexture(252);if(std::abs(m_ashfallSky.width*3-m_ashfallSky.height*4)<=4)m_ashfallSky.clampEdges=true;else prepareDecal(m_ashfallSky,false);
 m_terrainDirt=loadTexture(253);attachNormal(m_terrainDirt,254,true,0);
 m_terrainRock=loadTexture(255);attachNormal(m_terrainRock,256);
 // Coastal materials retain the source's coarse texture and normal relief,
 // but shift its albedo toward pale stone and sand without new packed assets.
 auto coastalTint=[](Texture& texture,int red,int green,int blue){
  auto remap=[&](std::uint32_t pixel){int gray=int(((pixel>>16)&255)*.30f+((pixel>>8)&255)*.58f+(pixel&255)*.12f);
   float variation=(gray-100.f)*.60f;auto channel=[&](int base){return std::uint32_t(std::clamp(int(base+variation),0,255));};
   return (pixel&0xff000000u)|(channel(red)<<16)|(channel(green)<<8)|channel(blue);
  };
  for(auto& pixel:texture.pixels)pixel=remap(pixel);
  for(auto& mip:texture.mips)for(auto& pixel:mip)pixel=remap(pixel);
 };
 m_coastRock=m_terrainRock;coastalTint(m_coastRock,205,199,185);
 m_coastSand=m_terrainDirt;coastalTint(m_coastSand,195,181,152);
 // A lightweight wraparound panorama: bright coastal haze with broad cloud
 // forms, generated here so the same sky ships inside the standalone EXE.
 m_coastSky={512,256,std::vector<std::uint32_t>(512*256)};
 auto hash=[](int i,int j)->float{
  unsigned n=unsigned(i*374761393+j*668265263);n=(n^(n>>13))*1274126177u;
  return float(n&2047u)/2047.f;
 };
 auto vnoise=[&](float px,float py){
  int ix=int(std::floor(px)),iy=int(std::floor(py));
  float fx=px-float(ix),fy=py-float(iy);
  fx=fx*fx*(3.f-2.f*fx);fy=fy*fy*(3.f-2.f*fy);
  float bl=hash(ix,iy),br=hash(ix+1,iy),tl=hash(ix,iy+1),tr=hash(ix+1,iy+1);
  return (bl*(1.f-fx)+br*fx)*(1.f-fy)+(tl*(1.f-fx)+tr*fx)*fy;
 };
 for(int y=0;y<256;++y)for(int x=0;x<512;++x){
  float v=float(y)/255.f,lon=float(x)/512.f*2.f*kPi;
  float skyH=std::clamp((.5f-v)*2.f,0.f,1.f);
  float skyR=185.f+(52.f-185.f)*std::pow(skyH,.75f);
  float skyG=212.f+(125.f-212.f)*std::pow(skyH,.75f);
  float skyB=242.f+(220.f-242.f)*std::pow(skyH,.75f);
  if(v>.5f){
   float below=std::clamp((v-.5f)*4.f,0.f,1.f);
   skyR=skyR*(1.f-below)+165.f*below;skyG=skyG*(1.f-below)+195.f*below;skyB=skyB*(1.f-below)+222.f*below;
  }
  float elev=(.5f-v)*kPi*.5f;
  Point3 dir{std::cos(elev)*std::cos(lon),std::cos(elev)*std::sin(lon),std::sin(elev)};
  Point3 sun{std::cos(.65f)*std::cos(1.8f),std::cos(.65f)*std::sin(1.8f),std::sin(.65f)};
  float cosTheta=std::max(0.f,dir.x*sun.x+dir.y*sun.y+dir.z*sun.z);
  float aureole=std::pow(cosTheta,14.f)*.45f+std::pow(cosTheta,64.f)*.65f;
  skyR+=aureole*80.f;skyG+=aureole*65.f;skyB+=aureole*35.f;
  if(v<.48f){
   float planeDist=.20f/std::max(.5f-v,.04f);
   float cx=lon*2.2f+dir.x*planeDist*.35f,cy=dir.y*planeDist*.35f;
   float n=vnoise(cx*1.8f,cy*1.8f)*.58f+vnoise(cx*3.6f,cy*3.6f)*.28f+vnoise(cx*7.2f,cy*7.2f)*.14f;
   float cloud=std::clamp((n-.47f)*4.2f,0.f,1.f)*std::clamp((.48f-v)*6.f,0.f,1.f);
   if(cloud>0.f){
    float lit=std::clamp(.65f+cosTheta*.35f+(n-.47f)*.8f,0.f,1.f);
    float cr=180.f+lit*70.f,cg=198.f+lit*54.f,cb=225.f+lit*30.f;
    skyR=skyR*(1.f-cloud)+cr*cloud;skyG=skyG*(1.f-cloud)+cg*cloud;skyB=skyB*(1.f-cloud)+cb*cloud;
   }
  }
  int ir=std::clamp(int(skyR),0,255),ig=std::clamp(int(skyG),0,255),ib=std::clamp(int(skyB),0,255);
  m_coastSky.pixels[size_t(y*512+x)]=rgb(ir,ig,ib);
 }
 prepareDecal(m_coastSky,false);
 m_water=loadTexture(250);attachNormal(m_water,251,true,0);m_water.transparent=true;m_water.liquid=true;m_water.glossStrength=.92f;auto coolantTint=[](uint32_t pixel){return 0xd6000000u|((pixel>>16&255)*90/100<<16)|((pixel>>8&255)*92/100<<8)|((pixel&255)*80/100);};for(auto& pixel:m_water.pixels)pixel=coolantTint(pixel);for(auto& mip:m_water.mips)for(auto& pixel:mip)pixel=coolantTint(pixel);
 m_murkWater=m_water;{auto murk=[](uint32_t pixel){const unsigned l=((pixel>>16&255)+(pixel>>8&255)+(pixel&255))/3;return 0xf0000000u|((l*30/100+8)<<16)|((l*34/100+12)<<8)|(l*30/100+10);};for(auto& pixel:m_murkWater.pixels)pixel=murk(pixel);for(auto& mip:m_murkWater.mips)for(auto& pixel:mip)pixel=murk(pixel);m_murkWater.glossStrength=.45f;}attachNormal(m_wall,187);attachNormal(m_pressureWall,188);attachNormal(m_bulkhead,189);attachNormal(m_floor,190,true,0);
 m_serviceFloor=m_floor;
 auto liftServiceFloor=[](std::uint32_t&pixel){for(int shift:{0,8,16}){auto channel=(pixel>>shift)&255u;pixel=(pixel&~(255u<<shift))|(std::min(255u,unsigned(channel*1.45f))<<shift);}};
 for(auto&pixel:m_serviceFloor.pixels)liftServiceFloor(pixel);for(auto&level:m_serviceFloor.mips)for(auto&pixel:level)liftServiceFloor(pixel);
 m_serviceFloor.glossStrength=.42f;
 m_coastWater=loadTexture(250);attachNormal(m_coastWater,251,true,0);m_coastWater.transparent=true;m_coastWater.liquid=true;m_coastWater.glossStrength=.90f;
 auto seaTint=[](std::uint32_t pixel){int gray=int(((pixel>>16)&255)*.30f+((pixel>>8)&255)*.59f+(pixel&255)*.11f);int delta=(gray-100)/3;
  return 0x58000000u|(std::uint32_t(std::clamp(32+delta,0,255))<<16)|(std::uint32_t(std::clamp(92+delta,0,255))<<8)|std::uint32_t(std::clamp(148+delta,0,255));};
for(auto&pixel:m_coastWater.pixels)pixel=seaTint(pixel);for(auto&mip:m_coastWater.mips)for(auto&pixel:mip)pixel=seaTint(pixel);
 m_hazard=loadTexture(127);m_chemicalSign=loadTexture(128);m_signRust=loadTexture(131);m_panelMetal=loadTexture(132);
 // Keep the source steel's rust, scratches and tonal variation. Compressing
 // a dark panel into a narrow blue tint made structural beams look untextured.
 m_framePaint=m_pressureMetal;
 // Charcoal protective finish keeps rack uprights distinct from cargo and
 // concrete. Preserve the oxide/scratch variation instead of flattening it.
 for(auto& pixel:m_framePaint.pixels){
  unsigned r=(pixel>>16)&255,g=(pixel>>8)&255,b=pixel&255;
  unsigned gray=(r*30+g*59+b*11)/100;
  pixel=0xff000000u|((unsigned(r*.22f+gray*.24f))<<16)|((unsigned(g*.25f+gray*.26f))<<8)|unsigned(b*.25f+gray*.26f);
 }
 deriveSurfaceNormal(m_framePaint,.65f);m_framePaint.glossStrength=.18f;
 // Opaque worn industrial paint. Broad housings need real material coverage;
 // the transparent floor-marking decals are unsuitable for their surfaces.
 // The panel-metal source is almost uniform (std dev 2.5/255), so paint over
 // it came out one flat tone. Take the grain from the rusted pressure-works
 // plate instead, as a deviation from its mean so overall brightness is kept.
 auto paintedSteel=[&](unsigned pigment){
  Texture result=m_pressureMetal;
  for(auto& pixel:result.pixels){
   float grain=float(((pixel>>16)&255)+((pixel>>8)&255)+(pixel&255))/765.f;
   unsigned value=0xff000000u;
   for(int channel=0;channel<3;++channel){
    float paint=float((pigment>>(channel*8))&255)*std::clamp(.46f+(grain-.52f)*2.2f,.2f,.95f);
    float exposed=float((pixel>>(channel*8))&255)*.5f;
    value|=unsigned(std::clamp(paint*.9f+exposed*.1f,0.f,255.f))<<(channel*8);
   }
   pixel=value;
  }
  result.mips.clear();result.normalLevels.clear();result.relief.clear();
  prepareDecal(result,true);deriveSurfaceNormal(result,1.f);result.glossStrength=.34f;
  return result;
 };
 m_yellowSteel=paintedSteel(0xffb79b39u);m_redSteel=paintedSteel(0xffa34330u);m_paleSteel=paintedSteel(0xffb4bcb1u);
 // Structure material 2 (ducts, enclosures, housings) was the bare near-black
 // panel metal; give it the same worn grey-green paint.
 m_panelSteel=paintedSteel(0xff6d7a70u);
 for(auto*decal:{&m_hazard,&m_chemicalSign})prepareDecal(*decal);
 m_routePaint=makePaint(0xffb99348u);m_redPaint=makePaint(0xff954732u);
 m_transferSign=makeSign("PRESSURE WORKS","TRANSFER / 02",0xffa7a766u);m_pumpSign=makeSign("PUMP HALL","HIGH PRESSURE",0xffa7a766u);
 m_controlSign=makeSign("CONTROL GALLERY","SWITCHGEAR",0xffa7a766u);m_surfaceSign=makeSign("SURFACE LIFT","EXTRACTION",0xffa7a766u);
 m_liftSign=makeSign("FREIGHT / 03","MAX LOAD 4000 KG",0xffd7ac64u);m_liftDispatch=makeSign("SURFACE / UP","DISPATCH CONTROL",0xff9fceaeu);
 m_feedSign=makeSign("FEED","P-01",0xffd7ac64u);m_returnSign=makeSign("RETURN","P-02",0xff53aec4u);
 for(int kind=0;kind<3;++kind)m_paperProps[size_t(kind)]=makePaperProp(Readable(kind+1));
 m_noticeSigns[0]=makeSign("FREIGHT SERVICES","ACCESS SUSPENDED",0xffa7a766u);m_noticeSigns[1]=makeSign("PRIMARY UTILITIES","SERVICE ACCESS",0xffa7a766u);m_noticeSigns[2]=makeSign("ENERGY RESEARCH","SEALED",0xffc8392du);
 m_serviceAreaSigns[0]=makeSign("SERVICE STORES","SPARES / MAINTENANCE",0xff53aec4u);
 m_serviceAreaSigns[1]=makeSign("PRIMARY UTILITIES","PERMIT REQUIRED",0xffd7ac64u);
 m_serviceAreaSigns[2]=makeSign("SALVAGE DISPATCH","WASTE HANDLING",0xff9fceaeu);
 // Surface sets (World.h Surface) and structure finishes 26-35.
 static_assert(std::tuple_size_v<decltype(m_surfaceTextures)> ==std::size(surfaceFinishes));
 for(size_t i=0;i<m_surfaceTextures.size();++i)m_surfaceTextures[i]=loadSurfaceFinish(int(i));
 // Dado bands: drawn once from the floor to their height, the clinic paint above.
 for(size_t i=0;i<m_surfaceTextures.size();++i)if(surfaceFinishes[i].band>0){m_surfaceTextures[i].band=surfaceFinishes[i].band;m_surfaceTextures[i].above=&m_surfaceTextures[PaintFinish];}
 auto surface=[&](int set,int wall,int floor,int ceiling){m_surfaceSets[size_t(set)]={&m_surfaceTextures[size_t(wall)],&m_surfaceTextures[size_t(floor)],&m_surfaceTextures[size_t(ceiling)],
  {surfaceFinishes[wall].repeat,surfaceFinishes[wall].repeat},surfaceFinishes[floor].repeat,surfaceFinishes[ceiling].repeat};};
 surface(SurfaceConcrete,0,1,2);surface(SurfaceBrick,3,4,5);surface(SurfaceClinicTile,6,7,8);surface(SurfaceLabPanel,9,10,11);
 surface(SurfaceRock,12,13,14);surface(SurfaceCorrugated,15,16,17);surface(SurfaceMineTimber,18,19,14);surface(SurfaceStone,20,21,22);
 // Painted clinic walls on the clinic's tile floor and drop ceiling.
 surface(SurfacePaintedTeal,TealBandFinish,7,8);surface(SurfacePaintedGreen,TealBandFinish+1,7,8);surface(SurfacePaintedMaroon,TealBandFinish+2,7,8);
 // Pressure and office plaster are the finishes maps already use, at their repeats.
 m_surfaceSets[SurfacePressure]={&m_pressureWall,&m_pressureFloor,&m_facilityTextures.at("ceiling_1"),{2,3},.5f,.5f};
 m_surfaceSets[SurfacePressure].plate=&m_floor;
 for(int area=0;area<3;++area)m_surfaceSets[size_t(SurfaceFoundry+area)]={&m_areaWalls[size_t(area)],&m_areaFloors[size_t(area)],&m_facilityTextures.at("ceiling_1"),{2,3},2.f,.5f,&m_floor};
 m_surfaceSets[SurfaceService]={&m_pressureWall,&m_pressureFloor,&m_serviceCeiling,{2,3},.5f,.5f,&m_serviceFloor,.82f};
 m_surfaceSets[SurfaceOfficePlaster]={&m_officeWall,&m_securityCarpet,&m_dropCeiling,{1.3f,2},1,1};
 // Physically based materials (Materials.h): every surface takes a class (painted metal, bare steel,
 // rust, chrome, concrete, glazed tile, lab vinyl, bare and varnished wood, fabric, rubber, plastic,
 // glass...) with its physical range of roughness and its metalness, and a surface map derived from its
 // own albedo (grime and pits rougher, worn edges smoother, rust and paint chips their own material),
 // so a highlight breaks up across a surface the way it does on a real one instead of one even smear.
startupMark("engine textures"); m_concreteFloor=m_concrete;
 {std::vector<MaterialJob> jobs;auto apply=[&](Texture& t,Material m,const char* name){jobs.push_back({&t,int(m),name});};
  for(auto& [name,t]:m_facilityTextures){if(t.additive)continue;
   apply(t,Material(facilityMaterial(name,t)),name.c_str());}
  // Surface sets and structure finishes, in surfaceFinishes order. Floor tile is worn vinyl-composition
  // or quarry tile (no floor here is a glazed mirror); glazed tile is a wall finish.
  using M=Material;
  constexpr Material finishes[]={M::Concrete,M::SealedConcrete,M::Concrete, M::Plaster,M::Plaster,M::Plaster, M::GlazedTile,M::GlazedTile,M::Plaster,
   M::Plastic,M::Vinyl,M::Plastic, M::Stone,M::Stone,M::Stone, M::PaintedMetal,M::PaintedMetal,M::PaintedMetal, M::BareWood,M::Ground,
   M::Stone,M::Stone,M::Stone, M::Stone,M::Crystal, M::Plaster, M::Plastic,M::Plastic,M::Plastic, M::Fabric,
   M::Concrete,M::Concrete,M::Concrete, M::Concrete,M::Concrete,M::Concrete, M::BareSteel,M::Rust,M::Aluminium, M::Ground,M::Vinyl,M::VarnishedWood,
   // debug materials 54-80: flat prototype paint, all of them plastic so the grid reads the same everywhere
   M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic,M::Plastic};
  static_assert(std::size(finishes)==std::tuple_size_v<decltype(m_surfaceTextures)>);
  for(size_t i=0;i<m_surfaceTextures.size();++i)apply(m_surfaceTextures[i],finishes[i],("finish "+std::to_string(i)).c_str());
  const std::pair<Texture*,Material> named[]={
   {&m_wall,M::Plaster},{&m_floor,M::SealedConcrete},{&m_metal,M::BareSteel},{&m_serviceFloor,M::SealedConcrete},{&m_serviceCeiling,M::Plaster},
   {&m_pressureWall,M::Concrete},{&m_pressureFloor,M::BareSteel},{&m_pressureMetal,M::BareSteel},{&m_bulkhead,M::PaintedMetal},
   {&m_pumpTexture,M::PaintedMetal},{&m_compressorTexture,M::PaintedMetal},{&m_pipeTexture,M::PaintedMetal},{&m_gateTexture,M::PaintedMetal},
   {&m_barrelTexture,M::PaintedMetal},{&m_crateTexture,M::BareWood},{&m_concrete,M::Concrete},{&m_concreteFloor,M::SealedConcrete},{&m_framePaint,M::PaintedMetal},
   {&m_yellowSteel,M::PaintedMetal},{&m_redSteel,M::PaintedMetal},{&m_paleSteel,M::PaintedMetal},{&m_panelSteel,M::PaintedMetal},
   {&m_ironTexture,M::BareSteel},{&m_darkMetalTexture,M::BareSteel},{&m_rubberTexture,M::Rubber},{&m_leatherTexture,M::Leather},
   {&m_officeTile,M::Vinyl},{&m_officeWall,M::Plaster},{&m_dropCeiling,M::Plaster},{&m_securityCarpet,M::Fabric},{&m_officeCarpet,M::Fabric},
   {&m_areaWalls[0],M::Plaster},{&m_areaWalls[1],M::Plaster},{&m_areaWalls[2],M::Plaster},{&m_areaFloors[0],M::SealedConcrete},{&m_areaFloors[1],M::SealedConcrete},{&m_areaFloors[2],M::SealedConcrete},
   {&m_handgunTexture,M::BareSteel},{&m_flamerTexture,M::PaintedMetal},{&m_brassTexture,M::BareSteel},{&m_weaponTexture,M::BareSteel},{&m_terrainDirt,M::Ground},{&m_terrainRock,M::Stone},{&m_coastRock,M::Stone},{&m_coastSand,M::Ground},
   {&m_cursedTexture,M::Rust},{&m_minerTexture,M::PaintedMetal},{&m_droneTexture,M::PaintedMetal},{&m_arms,M::Clothing}};
  for(auto [t,m]:named)apply(*t,m,"engine");
  // The worn shotgun is less reflective than the default bare steel.
  m_weaponTexture.glossStrength=.28f;
  for(auto& t:m_workerTextures)apply(t,M::Clothing,"worker");for(auto& t:m_claireTextures)apply(t,M::Clothing,"claire");for(auto& t:m_staffTextures)apply(t,M::Clothing,"staff");if(m_limitatorTexturesReady)for(auto& t:m_limitatorTextures)apply(t,M::Clothing,"limitator");if(m_leonTexturesReady)for(auto& t:m_leonTextures)apply(t,M::Clothing,"leon");if(m_kitTexturesReady)for(auto& t:m_kitTextures)apply(t,M::Clothing,"kit");
  for(auto* t:{&m_transformedTexture,&m_transformedGloves,&m_transformedBoots})apply(*t,M::Clothing,"transformed");
  for(auto& t:m_transformedSheets)apply(t,M::Clothing,"transformed");
  for(auto& role:m_cleanupTextures)for(auto& t:role)apply(t,M::Clothing,"cleanup");
  for(auto* water:{&m_water,&m_murkWater,&m_coastWater})apply(*water,M::Water,"water");
  apply(m_glassTexture,M::Glass,"glass");
  applyMaterials(jobs);}startupMark("material jobs");
 // These two were painted as a whole wall, foot to head: damp and a tide line at the bottom, dark blocks and a plank.
 // Tiled, a tall hall had flooded four times and an office wore a striped jumper. Once each, then clean wall.
 m_pressureWallTop=wallRows(m_pressureWall,0,128,true);m_pressureWall.band=3.f;m_pressureWall.above=&m_pressureWallTop;
 m_officeWallTop=wallRows(m_officeWall,0,113,false);m_officeWall.band=2.f;m_officeWall.above=&m_officeWallTop;
 m_logo=loadEmbeddedPng(2);m_logo.clampEdges=true;
}
SoftwareRenderer::Texture SoftwareRenderer::loadSurfaceFinish(int index){
 const auto& finish=surfaceFinishes[size_t(index)];
 const int resource=index>=DebugFinish?FirstDebugResource+index-DebugFinish:index<FirstBlockFinishes?FirstSurfaceFinish+index:SecondSurfaceFinish+index-FirstBlockFinishes;
 auto texture=loadTexture(resource);
 if(texture.width!=256||texture.height!=256)throw std::runtime_error("Surface finish "+std::to_string(resource)+" must be 256 x 256");
 deriveSurfaceNormal(texture,finish.normal);texture.glossStrength=finish.gloss;
 // The lab ceiling glows through its diffuser panels, crystal from inside its
 // facets: emission follows the albedo above a luma floor, like material 25.
 if(finish.glow>0){texture.emission.resize(texture.pixels.size());
  for(size_t i=0;i<texture.pixels.size();++i){auto p=texture.pixels[i];float r=float((p>>16)&255),g=float((p>>8)&255),b=float(p&255);
   float k=finish.glow*std::clamp(((r*.3f+g*.59f+b*.11f)/255.f-finish.glowFloor)/(1-finish.glowFloor),0.f,1.f);
   texture.emission[i]=0xff000000u|(unsigned(r*k)<<16)|(unsigned(g*k)<<8)|unsigned(b*k);}}
 return texture;
}
const SoftwareRenderer::Texture* SoftwareRenderer::finishMaterial(int material)const{
 switch(material){
  case 26:return m_surfaceSets[SurfaceRock].wall;
  case 27:return m_surfaceSets[SurfaceClinicTile].wall;
  case 28:return m_surfaceSets[SurfaceLabPanel].wall;
  case 29:return m_surfaceSets[SurfaceCorrugated].wall;
  case 31:return m_surfaceSets[SurfaceBrick].wall;
  case 32:return m_surfaceSets[SurfaceMineTimber].wall;
  case 33:return m_surfaceSets[SurfaceStone].wall;
  case 34:return &m_surfaceTextures[GrowthFinish];
  case 35:return &m_surfaceTextures[CrystalFinish];
  case 36:case 37:case 38:return &m_surfaceTextures[size_t(TealBandFinish+material-36)];
  case 39:return &m_surfaceTextures[CurtainFinish];
 }
 if(material>=FirstArchitectureMaterial&&material<FirstArchitectureMaterial+ArchitectureMaterials)return &m_surfaceTextures[size_t(ArchitectureFinish+material-FirstArchitectureMaterial)];
 if(debugMaterial(material))return &m_surfaceTextures[size_t(DebugFinish+material-FirstDebugMaterial)];
 return nullptr;
}
// A repaint, done the way the engine's own door enamel is: copy a finish and work on its texels (MadeMaterial.h).
const SoftwareRenderer::Texture& SoftwareRenderer::madeTexture(const MadeMaterial& made,const Texture& base){
 std::uint64_t key=1469598103934665603ull;auto mix=[&](std::uint64_t v){key=(key^v)*1099511628211ull;};
 mix(base.generation.value);mix(made.pictureKey);mix(std::uint64_t(made.red)<<16|std::uint64_t(made.green)<<8|std::uint64_t(made.blue));mix(std::uint64_t(made.red2)<<16|std::uint64_t(made.green2)<<8|std::uint64_t(made.blue2));
 mix(std::uint64_t(made.world)|std::uint64_t(made.seamless)<<1|std::uint64_t(made.stretch)<<2);
 for(float v:{made.tint,made.brightness,made.contrast,made.shine,made.metal,made.glow,made.bumps,made.size,made.weather,made.dirt,made.wet,made.two})mix(std::bit_cast<std::uint32_t>(v));
 for(const auto& have:m_made)if(have.key==key)return *have.texture;
 auto out=std::make_unique<Texture>(base);Texture& t=*out;t.band=0;t.above=nullptr;t.sortSlot=0;
 // Their picture, on this one's plaster. (Its grain does not fit any more, so it goes; the wear below is ours to do.)
 if(made.picture&&!made.picture->pixels.empty()){t.width=made.picture->width;t.height=made.picture->height;t.pixels=made.picture->pixels;for(auto& p:t.pixels)p|=0xff000000u;t.surfaceMap.clear();t.normalLevels.clear();t.emission.clear();t.mips.assign(1,{});}
 // Some bases (the hazard stripes) are loaded as decals, which stop at their edges instead of repeating. A material
 // covers walls. Left clamped, anything mapped past the first tile took one edge texel and came out a flat brown.
 t.clampEdges=false;
 t.mapping=std::uint8_t((made.world?1:0)|(made.stretch?2:0));
 const int w=std::max(1,t.width),h=std::max(1,t.height);const bool sized=t.pixels.size()==size_t(w)*h;
 // Seam repair: near an edge, fade into a copy taken from half a tile away, which has no edge there.
 if(made.seamless&&sized){const auto from=t.pixels;const auto surface=t.surfaceMap;
  for(int y=0;y<h;++y)for(int x=0;x<w;++x){const float share=madeSeamShare((x+.5f)/w,(y+.5f)/h);if(share<=0)continue;
   const size_t here=size_t(y)*w+x,there=size_t((y+h/2)%h)*w+size_t((x+w/2)%w);
   auto blend=[&](std::uint32_t a,std::uint32_t b){std::uint32_t result=0;for(int c=0;c<4;++c){const float x0=float((a>>(c*8))&255),x1=float((b>>(c*8))&255);result|=std::uint32_t(x0+(x1-x0)*share+.5f)<<(c*8);}return result;};
   t.pixels[here]=blend(from[here],from[there]);if(surface.size()==from.size())t.surfaceMap[here]=blend(surface[here],surface[there]);}}
 double sum=0;for(auto p:t.pixels)sum+=((p>>16)&255)*.2126+((p>>8)&255)*.7152+(p&255)*.0722;
 const float mean=float(std::max(1.,sum/double(std::max<size_t>(1,t.pixels.size()))));
 const bool surfaced=t.surfaceMap.size()==t.pixels.size();
 auto paint=[&](std::vector<std::uint32_t>& texels,int tw,int th,bool surface){
  if(texels.size()!=size_t(tw)*th)return;
  for(int y=0;y<th;++y)for(int x=0;x<tw;++x){const size_t i=size_t(y)*tw+x;auto& p=texels[i];
   const float rough=surface?float(t.surfaceMap[i]&255)/255.f:.8f;
   const auto done=madeTexel(made,float((p>>16)&255),float((p>>8)&255),float(p&255),rough,mean,(x+.5f)/tw,(y+.5f)/th);
   p=(p&0xff000000u)|(std::uint32_t(done.r)<<16)|(std::uint32_t(done.g)<<8)|std::uint32_t(done.b);
   if(surface){const float r=done.rough+(.07f-done.rough)*made.shine;const auto metal=std::max<std::uint32_t>((t.surfaceMap[i]>>8)&255u,std::uint32_t(made.metal*255));
    t.surfaceMap[i]=(t.surfaceMap[i]&0xffff0000u)|(metal<<8)|std::uint32_t(std::clamp(r,0.f,1.f)*255);}}};
 paint(t.pixels,w,h,surfaced);
 // The distant copies are made from the finished texture. Painting each one separately left the seam repair on the
 // full size only: walk away from a repaired wall and its seams came back.
 if(!t.mips.empty())prepareDecal(t,false);
 const float dull=1.f-std::clamp(made.weather*.55f+made.dirt*.7f,0.f,.9f);
 t.glossStrength*=dull;t.polish*=dull;
 const float gloss=std::max(made.shine,made.wet*.8f*dull);
 if(gloss>0||made.metal>0){t.glossStrength=std::max(t.glossStrength,gloss*.55f);t.polish=std::max(t.polish,gloss*.8f);t.metalness=std::max(t.metalness,made.metal);}
 const float bumps=made.bumps*(1.f-made.wet*.35f);
 for(auto& level:t.normalLevels)for(auto& n:level){n.x*=bumps;n.y*=bumps;const float length=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);if(length>1e-5f){n.x/=length;n.y/=length;n.z/=length;}}
 if(made.glow>0){t.emission.resize(t.pixels.size());for(size_t i=0;i<t.pixels.size();++i){const auto p=t.pixels[i];std::uint32_t lit=0xff000000u;for(int c=0;c<3;++c)lit|=std::uint32_t(float((p>>(c*8))&255)*made.glow)<<(c*8);t.emission[i]=lit;}}
 Vec2 repeat=finishRepeat(base);if(repeat.x<=0||&base==&m_officeWall)repeat={2,2};
 m_made.push_back({key,std::move(out),made.picture?made.size:repeat.x*made.size,made.picture?float(made.picture->height)/float(std::max(1,made.picture->width)):1.f,bool(made.picture)});
 return *m_made.back().texture;
}
const SoftwareRenderer::Texture& SoftwareRenderer::leadedGlass(Glaze kind,int colour){
 const auto [found,fresh]=m_leaded.try_emplace({int(kind),colour});Texture& t=found->second;if(!fresh)return t;
 if(kind==Glaze::Block){t=loadTexture(7347);leaded::block(t.pixels,t.width,t.height,colour,colour==-2);t.mips.clear();}
 else{t.width=t.height=leaded::Side;t.pixels=leaded::sheet(kind,colour,colour==-2);}
 if(colour==-2){applyMaterial(t,int(kind==Glaze::Block?Material::Concrete:Material::PaintedMetal),"lead");return t;}
 t.transparent=true;applyMaterial(t,int(Material::Glass),glazeWord(kind));return t;}
Vec2 SoftwareRenderer::finishRepeat(const Texture& texture)const{
 for(const auto& [what,sheet]:m_leaded)if(&texture==&sheet){const float r=leaded::repeat(Glaze(what.first));return {r,r};}
 for(const auto& made:m_made)if(&texture==made.texture.get())return {made.repeat,made.repeat*made.tall};
 for(size_t i=0;i<m_surfaceTextures.size();++i)if(&texture==&m_surfaceTextures[i])return {surfaceFinishes[i].repeat,surfaceFinishes[i].repeat};
 if(&texture==&m_pressureWall||&texture==&m_pressureWallTop)return {2,3};
 if(&texture==&m_officeWall)return {1.3f,2};
 if(&texture==&m_officeWallTop)return {1.3f,2.f*113/256};
 return {};
}
// Every facility texture's shared finish (engine and library alike): calibrated albedo for the
// dark supplied atlases, gloss, and the surface normal derived from the albedo.
void SoftwareRenderer::finishFacilityTexture(const std::string& name,Texture& texture){
  bool wood=name=="wood_1"||name=="wooden_crate_8"||name=="wooden_crate_hx_2_1";
  // This supplied crate atlas averages only 31/255 red. Calibrate its wood
  // albedo before linear lighting; increasing room ambient hid every shadow.
  if(name=="wooden_crate_8"||name=="wood_1"){for(auto&pixel:texture.pixels)for(int shift:{0,8,16}){auto channel=(pixel>>shift)&255u;pixel=(pixel&~(255u<<shift))|(std::min(255u,unsigned(channel*2.2f))<<shift);}prepareDecal(texture,false);}

  // The research-receiving specimen crate and holding cage ship with metal
  // atlases averaging 25-64/255; lit like any other albedo they fall to a flat
  // black silhouette in a lit room. Same calibration as the wood above.
  // The wire-mesh fences and cell bars (mean 13-27/255) get the same lift.
  float steelLift=name=="lab_specimen_crate_metal_crate_3"||name=="med_holding_cage_metal_hr_2"||name=="med_holding_cage_metal_floor_mx_1"||name=="wall_6"||name=="wall_7"||name=="vending_machine_1"?2.6f:name=="mine_mesh_fence_fence"||name=="mine_mesh_doorway_fence"?3.5f:name.starts_with("med_cell_bars")||name=="lab_cell_gate_metal_4"?2.6f:0.f;
  if(steelLift>0.f){for(auto&pixel:texture.pixels)for(int shift:{0,8,16}){auto channel=(pixel>>shift)&255u;pixel=(pixel&~(255u<<shift))|(std::min(255u,unsigned(channel*steelLift))<<shift);}prepareDecal(texture,false);}

  bool wall=name.starts_with("wall_")&&name!="wall_box_2";
  texture.glossStrength=wood?.06f:wall?.10f:name=="pc_1"?.20f:.32f;
  deriveSurfaceNormal(texture,name=="fl_tire.bmp_fl_tire.png"?.18f:wood?.65f:wall?.8f:.45f);
  if(name=="fl_tire.bmp_fl_tire.png")texture.glossStrength=.02f;
  // Mushrooms are not painted steel. They move now, and at .32 every facet that swung past a lamp went off like a camera.
  if(name.starts_with("grow_")||name.starts_with("cave_fungus_")||name.starts_with("cave_nest_"))texture.glossStrength=name.starts_with("grow_slime")?.12f:.05f;
  if(name=="electronics_etx_part_1_screen")texture.glossStrength=.34f;
}
int SoftwareRenderer::facilityMaterial(const std::string& name,const Texture& t){
 return int(t.liquid?Material::Water:t.crystal?Material::Crystal:t.transparent&&name.find("glass")!=std::string::npos?Material::Glass:classifyMaterial(name));}
// A library texture as the eager start-up made it: decoded, its lamp/glow/glass finish by
// name, the shared finish, then its physical material.
SoftwareRenderer::Texture SoftwareRenderer::libraryTexture(const std::string& material,int resource){
 auto texture=loadTexture(resource);
   // A pack's lit ceiling-lamp panel ("..ceiling_lamp_N_on"): its tubes are
   // printed amber, so they go to a neutral white the lamp's own colour
   // temperature tints, and glow from the bright texels like the lab diffuser.
   if(material.find("ceiling_lamp_")!=std::string::npos&&material.ends_with("_on")){texture.emission.resize(texture.pixels.size());
    for(size_t i=0;i<texture.pixels.size();++i){auto p=texture.pixels[i];float y=(((p>>16)&255)*.3f+((p>>8)&255)*.59f+(p&255)*.11f)/255.f;
     float k=std::clamp((y-.35f)/.5f,0.f,1.f);unsigned v=unsigned(std::min(255.f,y*255.f*(1+k*.35f)));
     texture.pixels[i]=(p&0xff000000u)|(v<<16)|(v<<8)|std::min(255u,v+6);unsigned e=unsigned(v*k);texture.emission[i]=0xff000000u|(e<<16)|(e<<8)|e;}}
   // "..._glow": the material lights itself from its own bright texels (a resonance
   // cell's veins, seams and motes); its dark texels stay dark and take the room's light.
   if(material.ends_with("_glow")){texture.emission.resize(texture.pixels.size());
    for(size_t i=0;i<texture.pixels.size();++i){auto p=texture.pixels[i];float y=(((p>>16)&255)*.3f+((p>>8)&255)*.59f+(p&255)*.11f)/255.f;
     float k=std::clamp((y-.28f)/.4f,0.f,1.f);unsigned r=unsigned(((p>>16)&255)*k),g=unsigned(((p>>8)&255)*k),b=unsigned((p&255)*k);
     texture.emission[i]=0xff000000u|(r<<16)|(g<<8)|b;}
    // Resonance crystal: polished mineral that glints and mirrors the room, its glow in its cores.
    if(material.starts_with("res_crystal_")){texture.crystal=true;texture.glossStrength=.78f;}}
   // "..._glass": a protective pane drawn in the blended pass; the texture's alpha is
   // its opacity (a light tint, denser at streaks and frosted rims), with a gloss sheen.
   if(material.ends_with("_glass")){texture.transparent=true;texture.glossStrength=.45f;}
 finishFacilityTexture(material,texture);
 if(!texture.additive)applyMaterial(texture,facilityMaterial(material,texture),material.c_str());
 return texture;
}
const SoftwareRenderer::Texture* SoftwareRenderer::findFacilityTexture(const std::string& name)const{
 if(auto found=m_facilityTextures.find(name);found!=m_facilityTextures.end())return &found->second;
 auto lazy=m_libraryTextures.find(name);if(lazy==m_libraryTextures.end())return nullptr;
 auto& entry=*lazy->second;
 if(!entry.ready.load(std::memory_order_acquire))std::call_once(entry.once,[&]{
  entry.texture=libraryTexture(name,entry.resource);
  entry.texture.sortSlot=entry.sortSlot;
  entry.ready.store(true,std::memory_order_release);
 });
 return &entry.texture;
}
const SoftwareRenderer::Texture& SoftwareRenderer::facilityTexture(int mesh,int part)const{
 if(mesh<0||mesh>=int(m_facilityMeshes.size()))throw std::runtime_error("Invalid facility mesh index "+std::to_string(mesh));
 const auto& model=m_facilityMeshes[size_t(mesh)];
 if(part>=0&&part<int(model.materialNames.size())){
  const auto& name=model.materialNames[size_t(part)];
  if(const auto* found=findFacilityTexture(name))return *found;
 }
 // The three service-map FBX files each ship with one documented texture, but
 // their internal material labels are exporter metadata and are not guaranteed
 // to match the PNG stem. Bind those meshes by authored asset identity instead
 // of crashing when ufbx reports a different material name.
 static constexpr const char* serviceTexture[]={"machinery_mx_1","transformer_box_hr_2","metal_hr_6_1"};
 if(mesh>=12&&mesh<=14)return m_facilityTextures.at(serviceTexture[mesh-12]);
 if(mesh==15||mesh==18||mesh==19)return m_facilityTextures.at("wood_1");
 if(mesh==16)return m_facilityTextures.at("van_3");
 if(mesh==17)return m_facilityTextures.at("wooden_crate_8");
 if(mesh==20)return m_facilityTextures.at("vent_4");
 if(mesh==21)return m_facilityTextures.at("wooden_crate_hx_2_1");
 // Blender's FBX includes an untextured lever material named "Material".
 // Its handle and housing use the supplied console atlas, while the screen
 // and keypad materials bind separately through their source names above.
 if(mesh==22)return m_facilityTextures.at("electronics_etx_part_1");
 // Unresolved materials draw as the missing-texture checker instead of
 // dropping the GPU session; each one is listed once for replacement.
 std::string material=part>=0&&part<int(model.materialNames.size())?model.materialNames[size_t(part)]:"<invalid part>";
 static std::mutex reportedLock;static std::set<std::string> reported;
 {std::lock_guard lock(reportedLock);if(reported.insert(std::to_string(mesh)+"/"+material).second)std::ofstream("RawMetal-missing-textures.txt",std::ios::app)<<"facility mesh "<<mesh<<", part "<<part<<", material "<<material<<'\n';}
 return m_missingTexture;
}
SoftwareRenderer::Texture SoftwareRenderer::makePaint(std::uint32_t color){
 Texture paint{64,64,std::vector<std::uint32_t>(64*64)};
 for(int y=0;y<64;++y)for(int x=0;x<64;++x){auto rust=sample(m_signRust,x/64.f,y/64.f);unsigned wear=(rust>>16)&255;auto p=shade(color,.58f+wear/200.f);paint.pixels[y*64+x]=(p&0xffffffu)|(wear>97?0u:0xff000000u);}
 prepareDecal(paint,false);return paint;
}
void SoftwareRenderer::prepareDecal(Texture&texture,bool clampEdges){
 texture.clampEdges=clampEdges;texture.mips.clear();int width=texture.width,height=texture.height;auto pixels=texture.pixels;
 while(width>1||height>1){int nextWidth=std::max(1,width/2),nextHeight=std::max(1,height/2);std::vector<std::uint32_t> next(size_t(nextWidth*nextHeight));
  for(int y=0;y<nextHeight;++y)for(int x=0;x<nextWidth;++x){unsigned channels[4]{};for(int j=0;j<2;++j)for(int i=0;i<2;++i){auto p=pixels[std::min(height-1,y*2+j)*width+std::min(width-1,x*2+i)];for(int c=0;c<4;++c)channels[c]+=(p>>(c*8))&255;}
   next[y*nextWidth+x]=(channels[0]/4)|((channels[1]/4)<<8)|((channels[2]/4)<<16)|((channels[3]/4)<<24);
  }texture.mips.push_back(next);pixels=std::move(next);width=nextWidth;height=nextHeight;
 }
}
// Material: 0 body, 1 gloves, 2 boots, 3 respirator (Scene3D's civilian parts).
const SoftwareRenderer::Texture& SoftwareRenderer::civilianTexture(int body,int material)const{
 if(body<=0)return m_workerTextures[size_t(std::clamp(material,0,2))];
 if(body<5)return m_staffTextures[size_t(body-1)];
 return material==1||material==2?m_workerTextures[size_t(material)]:m_staffTextures[material==3?5:4];
}
SoftwareRenderer::Texture SoftwareRenderer::loadTexture(int id){
 auto resource=loadResource(id);
 Texture t; int channels=0;
 bool raw=resource.size()>=12&&!std::memcmp(resource.data(),"RMT1",4);
 if(raw){std::memcpy(&t.width,resource.data()+4,4);std::memcpy(&t.height,resource.data()+8,4);
  if(t.width<=0||t.height<=0||uint64_t(t.width)*t.height*4!=resource.size()-12)throw std::runtime_error("Invalid packed texture dimensions");}
 auto pixels=raw?resource.data()+12:stbi_load_from_memory(resource.data(),int(resource.size()),&t.width,&t.height,&channels,4);
 if(!pixels)throw std::runtime_error("Invalid embedded texture");
 t.pixels.resize(size_t(t.width)*size_t(t.height));
 for(size_t i=0;i<t.pixels.size();++i)t.pixels[i]=(std::uint32_t(pixels[i*4+3])<<24)|(rgb(pixels[i*4],pixels[i*4+1],pixels[i*4+2])&0xffffffu);
 if(!raw)stbi_image_free(pixels); return t;
}
SoftwareRenderer::Texture SoftwareRenderer::loadEmbeddedPng(int id){
 // Branding assets ride as raw RCDATA beside the ICON — not RMZ1 pack slots.
 auto module=GetModuleHandleW(nullptr);auto res=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
 if(!res)throw std::runtime_error("Missing embedded branding PNG");
 auto handle=LoadResource(module,res);auto bytes=static_cast<const unsigned char*>(LockResource(handle));auto size=SizeofResource(module,res);
 if(!bytes||!size)throw std::runtime_error("Empty embedded branding PNG");
 Texture t;int channels=0;auto pixels=stbi_load_from_memory(bytes,int(size),&t.width,&t.height,&channels,4);
 if(!pixels||t.width<=0||t.height<=0)throw std::runtime_error("Invalid embedded branding PNG");
 t.pixels.resize(size_t(t.width)*size_t(t.height));
 for(size_t i=0;i<t.pixels.size();++i)t.pixels[i]=(std::uint32_t(pixels[i*4+3])<<24)|(rgb(pixels[i*4],pixels[i*4+1],pixels[i*4+2])&0xffffffu);
 stbi_image_free(pixels);return t;
}
std::uint32_t SoftwareRenderer::sample(const Texture&t,float u,float v,float lod){
 if(t.clampEdges){u=std::clamp(u,0.f,1.f);v=std::clamp(v,0.f,1.f);}else{u-=std::floor(u);v-=std::floor(v);}
 if(t.mips.empty())return t.pixels[size_t(std::min(t.height-1,int(v*t.height))*t.width+std::min(t.width-1,int(u*t.width)))];
 lod=std::clamp(lod,0.f,float(t.mips.size()));int level=int(lod);
 auto fetch=[&](int index){int width=std::max(1,t.width>>index),height=std::max(1,t.height>>index);auto&pixels=index?t.mips[index-1]:t.pixels;return pixels[size_t(std::min(height-1,int(v*height))*width+std::min(width-1,int(u*width)))];};
 auto a=fetch(level);if(size_t(level)==t.mips.size())return a;auto b=fetch(level+1);float blend=lod-level;std::uint32_t result=0;
 for(int channel=0;channel<4;++channel){int shift=channel*8;auto value=unsigned(((a>>shift)&255)*(1-blend)+((b>>shift)&255)*blend);result|=value<<shift;}return result;
}
const SoftwareRenderer::Texture* SoftwareRenderer::mapSky(int resource){
 if(resource<=0)return nullptr;
 if(m_mapSkyResource==resource&&!m_mapSky.pixels.empty())return &m_mapSky;
 // Paid skies are RCDATA PNGs in assets.rc. loadTexture covers the release EXE
 // and the lab's loose RMT1 path from the same resource IDs.
 m_mapSky=loadTexture(resource);
 if(std::abs(m_mapSky.width*3-m_mapSky.height*4)<=4)m_mapSky.clampEdges=true;
 else prepareDecal(m_mapSky,false);
 m_mapSkyResource=resource;
 if(m_gpu)m_gpu->prepare(m_mapSky);
 return &m_mapSky;
}
void SoftwareRenderer::drawSky(const Game& game){
 const auto& world=game.world();m_skyBall=0;
 if(!world.outdoors())return;
 const Texture* sky=nullptr;
 if(const auto* def=findSkybox(world.skyboxId())){
  if(def->resource>=2800)sky=mapSky(def->resource);
  else if(def->resource==252||def->id=="brutal_wasteland")sky=world.coast()?&m_coastSky:&m_ashfallSky;
  // Catalog entries with resource 0 (industrial_night, zone_overcast) keep the
  // clear colour / haze only — no panorama texture.
 }else return; // Unregistered MAP.skybox: no panorama (editor custom IDs included).
 if(!sky||sky->pixels.empty())return;
 // Support the two common single-image sky formats used by the supplied pack:
 // a 4x3 horizontal cube cross, or an equirectangular panorama. The sky is
 // camera-centred and goes through the normal triangle path, so software and
 // Vulkan render the same environment without a second texture implementation.
 // (Far enough out to be behind the longest view there is. It was 80 m for years, and a mountain at 90 was behind the sky.)
 constexpr float radius=1800.f;m_skyBall=radius;const auto& player=m_view;Point3 eye{player.pos.x,player.pos.y,player.z+player.eye};
 auto point=[&](Point3 direction,float u,float v){
  auto camera=cameraPoint(eye+direction*radius,game);
  return MeshVertex{camera,u,v,1.f+std::max(0.f,camera.z)*.018f};
 };
 if(std::abs(sky->width*3-sky->height*4)<=4){
  struct Face{int column,row;Point3 tl,tr,br,bl;};
  // Standard horizontal cross, remapped from Y-up cubemap coordinates to the
  // game's Z-up world: up / left-front-right-back / down.
  const Face faces[]={
   {1,0,{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}},
   {0,1,{-1,-1,1},{-1,1,1},{-1,1,-1},{-1,-1,-1}},
   {1,1,{-1,1,1},{1,1,1},{1,1,-1},{-1,1,-1}},
   {2,1,{1,1,1},{1,-1,1},{1,-1,-1},{1,1,-1}},
   {3,1,{1,-1,1},{-1,-1,1},{-1,-1,-1},{1,-1,-1}},
   {1,2,{-1,1,-1},{1,1,-1},{1,-1,-1},{-1,-1,-1}}
  };
  const float du=1.f/4,dv=1.f/3;
  for(const auto& face:faces){
   float u0=face.column*du,u1=(face.column+1)*du,v0=face.row*dv,v1=(face.row+1)*dv;
   auto a=point(face.tl,u0,v0),b=point(face.tr,u1,v0),c=point(face.br,u1,v1),d=point(face.bl,u0,v1);
   triangle3D(a,b,c,*sky,1.f);triangle3D(a,c,d,*sky,1.f);
  }
  return;
 }
 constexpr int slices=32,bands=16;
 for(int y=0;y<bands;++y){
  float v0=float(y)/bands,v1=float(y+1)/bands;
  float lat0=kPi*.5f-v0*kPi,lat1=kPi*.5f-v1*kPi;
  for(int x=0;x<slices;++x){
   float u0=float(x)/slices,u1=float(x+1)/slices;
   float lon0=(u0-.5f)*2*kPi,lon1=(u1-.5f)*2*kPi;
   auto direction=[](float longitude,float latitude){float ring=std::cos(latitude);return Point3{ring*std::cos(longitude),ring*std::sin(longitude),std::sin(latitude)};};
   auto a=point(direction(lon0,lat0),u0,v0),b=point(direction(lon1,lat0),u1,v0);
   auto c=point(direction(lon1,lat1),u1,v1),d=point(direction(lon0,lat1),u0,v1);
   triangle3D(a,b,c,*sky,1.f);triangle3D(a,c,d,*sky,1.f);
  }
 }
}
void SoftwareRenderer::clear(std::uint32_t c){
 // A Vulkan window frame clears the scene attachment in its render pass. The
 // CPU pixel buffer is only the transparent HUD overlay and is cleared just
 // before that overlay is drawn, so clearing it to the scene background here
 // is a redundant full-frame write. Keep the clear for captures and software.
 if(m_gpuFrame&&hardwarePresentsWindow())return;
 std::fill(m_pixels.begin(),m_pixels.end(),c);
}
void SoftwareRenderer::put(int x,int y,std::uint32_t c){if(m_ui!=1.f){rect(x,y,1,1,c);return;}if(x>=0&&y>=0&&x<m_width&&y<m_height)m_pixels[size_t(y*m_width+x)]=c;}
void SoftwareRenderer::rect(int x,int y,int w,int h,std::uint32_t c){
 if(w<=0||h<=0)return;
 const int W=canvasW(),H=canvasH();
 int left=std::max(0,cx(x)),top=std::max(0,cy(y));
 int right=std::min(W,cx(int(std::min<int64_t>(INT_MAX/4,int64_t(x)+w)))),bottom=std::min(H,cy(int(std::min<int64_t>(INT_MAX/4,int64_t(y)+h))));
 if(m_ui!=1.f){right=std::max(right,std::min(W,left+1));bottom=std::max(bottom,std::min(H,top+1));}   // a layout pixel never rounds away
 if(left>=right||top>=bottom)return;
 for(int row=top;row<bottom;++row)std::fill_n(m_pixels.data()+size_t(row)*W+left,right-left,c);
}
// A picture into a layout rectangle, nearest texel, at whatever the canvas is.
void SoftwareRenderer::blitLayout(const std::uint32_t* src,int srcW,int srcH,int srcStride,int x,int y,int w,int h,bool opaque){
 const int W=canvasW(),H=canvasH(),x0=cx(x),y0=cy(y),x1=cx(x+w),y1=cy(y+h);if(x1<=x0||y1<=y0)return;
 for(int py=std::max(0,y0);py<std::min(H,y1);++py){const int sy=std::min(srcH-1,(py-y0)*srcH/(y1-y0));auto*row=m_pixels.data()+size_t(py)*W;
  for(int px=std::max(0,x0);px<std::min(W,x1);++px){const int sx=std::min(srcW-1,(px-x0)*srcW/(x1-x0));const auto s=src[size_t(sy)*srcStride+sx];row[px]=opaque?(0xff000000u|s):s;}}
}
SoftwareRenderer::StudySaved SoftwareRenderer::beginStudy(){
 StudySaved s{m_width,m_height,m_pw,m_ph,m_ui};
 if(m_ui==1.f){m_pw=m_width;m_ph=m_height;}
 m_ui=float(m_pw)/1600.f;m_width=1600;m_height=900;
 if(m_ui==1.f)m_ui=1.0001f;   // HACK: 1 means "no canvas" to the primitives; a 1600 canvas is one, so nudge it
 return s;
}
void SoftwareRenderer::endStudy(const StudySaved& s){m_width=s.w;m_height=s.h;m_pw=s.pw;m_ph=s.ph;m_ui=s.ui;}
std::uint32_t SoftwareRenderer::shade(std::uint32_t c,float s)const{int r=int(((c>>16)&255)*s),g=int(((c>>8)&255)*s),b=int((c&255)*s);return rgb(std::clamp(r,0,255),std::clamp(g,0,255),std::clamp(b,0,255));}
void SoftwareRenderer::text(int x,int y,const char* s,std::uint32_t c,int sc){for(;*s;++s,x+=4*sc){auto g=glyphs[size_t(gi(char(std::toupper((unsigned char)*s))))];for(int yy=0;yy<5;++yy)for(int xx=0;xx<3;++xx)if(g[size_t(yy)]&(1<<(2-xx)))rect(x+xx*sc,y+yy*sc,sc,sc,c);}}
// UI type: installed Windows faces rasterised once per size into grayscale
// coverage, then alpha-blended. The HUD texture's alpha reaches the
// composite pass, so translucent panels and soft glyph edges survive.
// The cache is SignArt.h's, shared with the sign plates and the builder's designer.
namespace {
using UiFace=signart::Face;
const UiFace& uiFace(int face,int size){return signart::face(face>=6?std::min(face,10):std::clamp(face,0,3),size);}   // 6: bold mono; 7-9: the study's Tahoma, Tahoma bold, mono
unsigned uiGlyphIndex(char c){return signart::glyphIndex(c);}
}
// On a canvas the face is set at the canvas size and the pen walks canvas pixels; widths come back in layout pixels.
int SoftwareRenderer::uiTextWidth(const char* s,int face,int size,int tracking)const{
 if(m_ui!=1.f){auto&f=uiFace(face,std::max(4,int(size*m_ui+.5f)));float w=0;for(;*s;++s)w+=f.glyphs[uiGlyphIndex(*s)].advance+tracking*m_ui;return int(w/m_ui+.5f);}
 auto&f=uiFace(face,size);int w=0;for(;*s;++s)w+=f.glyphs[uiGlyphIndex(*s)].advance+tracking;return w;}
// Every face and size the interface is set in (whoever adds one adds it here, or the first to read it waits for it).
// The first message card of the game used to stop it for a tenth of a second while Windows drew an alphabet.
void SoftwareRenderer::warmFonts(){
 m_fontsAt=m_ui;m_fontWarmer=std::jthread([scale=m_ui](std::stop_token stop){Particles::blendedAtlas();Particles::glowAtlas();   // and the sheets the first puff of steam is cut from: sixteen milliseconds
  static constexpr std::pair<int,int> set[]={{9,16},{9,14},{2,32},{7,18},{9,15},{9,11},{9,13},{2,34},{2,42},{2,44},{2,45},{2,46},{2,54},{2,78},{2,105},{6,12},{6,13},{6,16},{6,17},{6,19},{6,21},{6,23},{7,19},{7,20},{7,21},{7,22},{7,24},{7,28},{7,30},{8,18},{8,20},{8,21},{8,29},{9,8},{9,9},{9,17},{9,18},{9,19},{9,20},{9,22},{9,23},{9,31},{9,44},{9,64},{0,11},{1,12},{6,8}};
  for(const auto& [which,size]:set){if(stop.stop_requested())return;signart::face(which,scale==1.f?size:std::max(4,int(size*scale+.5f)));}});
}
int SoftwareRenderer::uiText(int x,int y,const char* s,std::uint32_t c,int face,int size,float alpha,int tracking){
 if(m_ui!=1.f){auto&f=uiFace(face,std::max(4,int(size*m_ui+.5f)));
  float pen=float(cx(x));const int top=cy(y),start=cx(x);
  for(;*s;++s){auto&g=f.glyphs[uiGlyphIndex(*s)];const int px=int(pen+.5f);
   // A letter is mostly the paper round it. Eight empty pixels at a stride.
   for(int yy=0;yy<f.height;++yy){const auto* line=g.alpha.data()+size_t(yy)*f.width;
    for(int xx=0;xx<f.width;++xx){std::uint64_t eight;if(xx+8<=f.width&&(std::memcpy(&eight,line+xx,8),eight==0)){xx+=7;continue;}
     if(auto cover=line[xx])blendCanvas(px-4+xx,top+yy,c,alpha*cover/255.f);}}
   pen+=g.advance+tracking*m_ui;}
  return int((pen-start)/m_ui+.5f);}
 auto&f=uiFace(face,size);int pen=x;
 for(;*s;++s){auto&g=f.glyphs[uiGlyphIndex(*s)];
  for(int yy=0;yy<f.height;++yy)for(int xx=0;xx<f.width;++xx)if(auto cover=g.alpha[size_t(yy)*f.width+xx])blend(pen-4+xx,y+yy,c,alpha*cover/255.f);
  pen+=g.advance+tracking;}
 return pen-x;
}
// Drop-in for the 5-pixel font on screens that moved to UI type.
void SoftwareRenderer::label(int x,int y,const char* s,std::uint32_t c,int scale){
 if(scale>=3)uiText(x,y-7,s,c,0,26);else if(scale==2)uiText(x,y-4,s,c,0,17);else uiText(x,y-3,s,c,0,11,1,1);
}
void SoftwareRenderer::blend(int x,int y,std::uint32_t c,float alpha){
 if(m_ui!=1.f){fill(x,y,1,1,c,alpha);return;}
 blendCanvas(x,y,c,alpha);
}
void SoftwareRenderer::blendCanvas(int x,int y,std::uint32_t c,float alpha){
 const int W=canvasW(),H=canvasH();
 if(alpha<=0||x<0||y<0||x>=W||y>=H)return;
 if(m_wearOn&&(alpha*=wearAt(x,y))<=0)return;
 if(m_scanOn&&int(float(y)/m_ui)%3==2)alpha*=.54f;alpha=std::min(alpha,1.f);
 auto& d=m_pixels[size_t(y)*W+x];d=inkOver(d,inkOf(c),alpha);
}
void SoftwareRenderer::fill(int x,int y,int w,int h,std::uint32_t c,float alpha){
 if(alpha<=0||w<=0||h<=0)return;alpha=std::min(alpha,1.f);
 const int W=canvasW(),H=canvasH();
 int X0=cx(x),X1=cx(x+w),Y0=cy(y),Y1=cy(y+h);if(m_ui!=1.f){X1=std::max(X1,X0+1);Y1=std::max(Y1,Y0+1);}   // a hairline stays a line
 const int x0=std::max(0,X0),x1=std::min(W,X1),y0=std::max(0,Y0),y1=std::min(H,Y1);if(x0>=x1)return;
 // What blend() writes for c at full alpha over anything, or at any alpha over the
 // cleared (transparent black) HUD canvas, without its per-pixel float maths.
 const std::uint32_t over=(std::uint32_t(alpha*255.f+.5f)<<24)|(c&0xffffffu);const bool opaque=alpha>=1.f,exact=alpha>=1e-4f;
 if(m_wearOn){for(int yy=y0;yy<y1;++yy){auto*row=m_pixels.data()+size_t(yy)*W;
  for(int xx=x0;xx<x1;++xx){auto&d=row[xx];if(opaque||(d==0&&exact))d=over;else blendCanvas(xx,yy,c,alpha);}}return;}
 const __m128 ink=inkOf(c);
 for(int yy=y0;yy<y1;++yy){auto*row=m_pixels.data()+size_t(yy)*W;
  if(opaque){std::fill(row+x0,row+x1,over);continue;}
  const float a=m_scanOn&&int(float(yy)/m_ui)%3==2?alpha*.54f:alpha;
  // What is underneath is mostly the same as next door, and so is the answer.
  std::uint32_t was=0,now=exact?over:inkOver(0,ink,a);
  __m128i was4=_mm_setzero_si128(),now4=_mm_set1_epi32(int(now));
  for(int xx=x0;xx<x1;){
   if(xx+4<=x1){auto* q=reinterpret_cast<__m128i*>(row+xx);if(_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_loadu_si128(q),was4))==0xffff){_mm_storeu_si128(q,now4);xx+=4;continue;}}
   auto&d=row[xx++];if(d!=was){was=d;now=d==0&&exact?over:inkOver(d,ink,a);was4=_mm_set1_epi32(int(was));now4=_mm_set1_epi32(int(now));}d=now;}}
}
void SoftwareRenderer::gradient(int x,int y,int w,int h,std::uint32_t c,float from,float to,bool horizontal){
 if(m_ui!=1.f){   // on a canvas: the same fade, a canvas pixel at a time
  const float s=m_ui;const auto saved=m_ui;const int X0=cx(x),X1=cx(x+w),Y0=cy(y),Y1=cy(y+h),W=canvasW(),H=canvasH();(void)s;
  m_ui=1.f;const int lw=m_width,lh=m_height;m_width=W;m_height=H;
  struct Back{SoftwareRenderer&r;float ui;int w,h;~Back(){r.m_ui=ui;r.m_width=w;r.m_height=h;}} back{*this,saved,lw,lh};
  gradient(X0,Y0,X1-X0,Y1-Y0,c,from,to,horizontal);return;}
 // Vertical fades have constant coverage across each scanline. fill handles
 // clear HUD pixels in bulk and blends over existing art and software frames.
 if(!horizontal){
  for(int yy=std::max(0,y);yy<std::min(m_height,y+h);++yy){
   const float t=float(yy-y)/std::max(1,h-1);
   fill(x,yy,w,1,c,from+(to-from)*t);
  }
  return;
 }
 if(m_wearOn||m_scanOn){for(int yy=std::max(0,y);yy<std::min(m_height,y+h);++yy)for(int xx=std::max(0,x);xx<std::min(m_width,x+w);++xx){
  float t=float(xx-x)/std::max(1,w-1);blend(xx,yy,c,from+(to-from)*t);}return;}
 // A column has one strength all the way down, and usually one thing under it.
 const int x0=std::max(0,x),x1=std::min(m_width,x+w),y0=std::max(0,y),y1=std::min(m_height,y+h);if(x0>=x1||y0>=y1)return;
 struct Column {float alpha;std::uint32_t was,now;};static thread_local std::vector<Column> columns;columns.resize(size_t(x1-x0));const __m128 ink=inkOf(c);
 for(int xx=x0;xx<x1;++xx){auto& k=columns[size_t(xx-x0)];const float t=float(xx-x)/std::max(1,w-1);k.alpha=std::min(from+(to-from)*t,1.f);k.was=0;k.now=k.alpha>0?inkOver(0,ink,k.alpha):0;}
 for(int yy=y0;yy<y1;++yy){auto*row=m_pixels.data()+size_t(yy)*m_width+x0;
  for(auto& k:columns){auto& d=*row++;if(k.alpha<=0)continue;if(d!=k.was){k.was=d;k.now=inkOver(d,ink,k.alpha);}d=k.now;}}
}
void SoftwareRenderer::frame(int x,int y,int w,int h,std::uint32_t c,float alpha){fill(x,y,w,1,c,alpha);fill(x,y+h-1,w,1,c,alpha);fill(x,y+1,1,h-2,c,alpha);fill(x+w-1,y+1,1,h-2,c,alpha);}
// Smoked glass with a hairline edge and red corner ticks.
void SoftwareRenderer::uiPanel(int x,int y,int w,int h){
 fill(x,y,w,h,rgb(6,5,5),.78f);frame(x,y,w,h,rgb(236,228,214),.10f);
 const auto red=rgb(214,32,26);fill(x,y,6,1,red,1);fill(x,y,1,6,red,1);fill(x+w-6,y+h-1,6,1,red,1);fill(x+w-1,y+h-6,1,6,red,1);
}
// Facility signage (SignArt.h): the enamelled graphite plate for plain words,
// or any designed sign, the same pixels the campaign builder previews.
SoftwareRenderer::Texture SoftwareRenderer::makeSign(const char* title,const char* subtitle,std::uint32_t accent){
 signart::Design design;design.title=title;design.subtitle=subtitle;design.accent=accent;return makeSign(design,0);
}
std::string SoftwareRenderer::signKey(const AuthoredSign& sign){
  const bool designed=sign.style||sign.icon||sign.ink||sign.picture;
  std::string key=sign.title+'\n'+sign.subtitle+'\n'+std::to_string(sign.accent);
  if(designed){unsigned long long pictureHash=1469598103934665603ull;if(sign.picture)for(auto p:sign.picture->pixels){pictureHash^=p;pictureHash*=1099511628211ull;}char extra[96];std::snprintf(extra,sizeof extra,"\n%d|%d|%u|%llx|%.3f",sign.style,sign.icon,unsigned(sign.ink),pictureHash,sign.width/sign.height);key+=extra;}
  return key;
}
SoftwareRenderer::Texture SoftwareRenderer::makeSign(const AuthoredSign& sign){
 signart::Design design;design.title=sign.title;design.subtitle=sign.subtitle;design.accent=sign.accent;design.style=sign.style;design.icon=sign.icon;design.ink=sign.ink;
 signart::Image picture;if(sign.picture){picture.width=sign.picture->width;picture.height=sign.picture->height;picture.pixels=sign.picture->pixels;design.art=&picture;}
 return makeSign(design,sign.height>0?sign.width/sign.height:0);
}
SoftwareRenderer::Texture SoftwareRenderer::makeSign(const signart::Design& design,float aspect){
 auto art=signart::draw(design,aspect);
 // Paint on a wall is an alpha cutout, so it takes the wall's own per-pixel lamp light.
 Texture sign{art.width,art.height,std::move(art.pixels)};
 prepareDecal(sign);return sign;
}


void SoftwareRenderer::wornPanel(int x,int y,int width,int height,bool recess,bool materialPanel){
 if(m_vrRendering){rect(x,y,width,height,0xff041008u);rect(x+1,y+1,width-2,height-2,0xff000000u);return;}
 rect(x+2,y+3,width,height,rgb(5,4,3));
 const auto&texture=materialPanel?(recess?m_panelMetal:m_signRust):m_metal;
 std::array<int,6> key{x,y,width,height,int(recess),int(materialPanel)};
 PanelRaster* retained=nullptr;bool reuse=false;
 if(m_panelCaching&&width>0&&height>0&&int64_t(width)*height<=65536){
  for(auto&entry:m_panelRasters)if(entry.key==key&&entry.textureGeneration==texture.generation.value&&!entry.pixels.empty()){retained=&entry;reuse=true;break;}
  if(!retained){retained=&m_panelRasters[m_nextPanelRaster++%m_panelRasters.size()];retained->key=key;retained->textureGeneration=texture.generation.value;retained->pixels.resize(size_t(width)*height);}
 }
 if(!reuse){
 for(int yy=0;yy<height;++yy)for(int xx=0;xx<width;++xx){
  unsigned grain=unsigned((xx+x)*7349)^unsigned((yy+y)*19391);grain=(grain^(grain>>7))*1597;
  auto c=materialPanel?sample(recess?m_panelMetal:m_signRust,(xx+x)/256.f,(yy+y)/180.f):sample(m_metal,(xx+x)/91.f,(yy+y)/67.f);
  float light=materialPanel?(recess?1.15f:.85f):(recess?.27f:.54f);light+=(grain%11)*.007f;
  int edge=std::min({xx,yy,width-1-xx,height-1-yy});
  if(edge==0)c=rgb(24,17,12),light=1;
  else if(edge==1)c=yy<height/2?rgb(113,96,71):rgb(27,22,17),light=1;
  else if(edge<4&&grain%9==0)c=rgb(126,81,42),light=.9f;
  auto pixel=shade(c,light);if(retained)retained->pixels[size_t(yy)*width+xx]=pixel;else put(x+xx,y+yy,pixel);
 }
 }
 if(retained&&m_ui!=1.f)blitLayout(retained->pixels.data(),width,height,width,x,y,width,height,false);
 else if(retained){int left=std::max(0,x),right=std::min(m_width,x+width);
  if(right>left)for(int yy=std::max(0,y);yy<std::min(m_height,y+height);++yy)
   std::copy_n(retained->pixels.data()+size_t(yy-y)*width+left-x,right-left,m_pixels.data()+size_t(yy)*m_width+left);
 }
 if(width>40&&height>20){for(int dx:{5,width-6})for(int dy:{5,height-6}){
  rect(x+dx-2,y+dy-2,5,5,rgb(17,13,9));rect(x+dx-1,y+dy-1,3,3,rgb(96,86,69));
  rect(x+dx-1,y+dy,3,1,rgb(31,25,20));put(x+dx-1,y+dy-1,rgb(159,140,101));
 }}
}
void SoftwareRenderer::drawHud(const Game& game){
 m_promptBoxes.clear();
 const auto&p=game.player();
 const auto paper=rgb(236,228,214),muted=rgb(146,138,128),amber=rgb(232,160,60),red=rgb(214,32,26);
 const char* zone=game.world().zoneName(p.pos,p.z);
 const char* mapLabel=zone?zone:game.world().custom()?game.world().customMapName():!game.world().campaign()?"ASHFALL / SURFACE":CampaignMapNames[game.level()];
 const auto bone=rgb(236,228,214),black=rgb(0,0,0);
 // Shut in a locker the leaves are all there is to see, but for the band of
 // vent holes punched through them: Scene3D draws the real leaves from inside
 // as it does while they swing (the door textures' alpha cuts the holes), so
 // the frame they meet and every frame after are the same pixels. All that is
 // added here, once they have met, is what the men outside make of the player.
 const bool locker=game.hiddenLocker()>=0;
 if(game.lockerShutView()>=1&&game.lockerViewFixture()>=0){
  const int index=game.lockerViewFixture();const auto&f=game.world().fixtures()[size_t(index)];const auto&v=m_view;
  const float c=std::cos(f.yaw),s=std::sin(f.yaw);const Vec2 out{c,-s};
  const float cy=std::cos(v.angle),sy2=std::sin(v.angle),cp=std::cos(v.pitch/140.f),sp=std::sin(v.pitch/140.f),focal=Projection{float(m_width)/m_height}.focal(float(m_width));
  const Point3 eye{v.pos.x,v.pos.y,v.z+v.eye},forward{cy*cp,sy2*cp,sp},right{-sy2,cy,0},up{-cy*sp,-sy2*sp,cp};
  const Vec2 plane=f.position+out*(f.width*.5f-.01f);const float cover=1;
 // What the men outside make of the player still reads through the steel: a
  // man at the doors is the one thing a hider must be able to see.
  if(cover>=.5f)for(size_t i=0;i<game.npcActors().size();++i){const auto&npc=game.npcActors()[i];if(npc.level!=game.level())continue;
   const auto card=game.guardCard(i);if(card.kind==Game::GuardCardKind::None)continue;
   const Vec2 at=npc.pose.position;if((at.x-plane.x)*out.x+(at.y-plane.y)*out.y<.1f||lengthSq(at-plane)>36.f)continue;
   const Point3 head{at.x,at.y,npc.pose.z+npc.track().scale*1.12f+.1f},d{head.x-eye.x,head.y-eye.y,head.z-eye.z};
   const float depth=d.x*forward.x+d.y*forward.y+d.z*forward.z;if(depth<.05f)continue;
   const int sx=std::clamp(int(m_width*.5f+(d.x*right.x+d.y*right.y+d.z*right.z)/depth*focal),12,m_width-12),sy=std::clamp(int(m_height*.5f-(d.x*up.x+d.y*up.y+d.z*up.z)/depth*focal),16,m_height-40);
   const bool bang=card.kind==Game::GuardCardKind::Alert;const char* mark=bang?"!":"?";
   const auto tone=bang||card.kind==Game::GuardCardKind::Hunting?rgb(255,58,36):rgb(255,std::uint32_t(208-104*std::clamp(card.fill,0.f,1.f)),64);
   uiText(sx-uiTextWidth(mark,0,26,0)/2,sy,mark,tone,0,26,cover);}
 }
 // Shut in the HUD is down to what hiding needs: the hint, the radar and the
 // alarm line. Vitals, the gun and the objective drain away over the fifth of
 // a second the leaves take to meet and come back as they fly open; notices
 // and title cards wait until the player steps out.
 const float hud=game.lockerViewFixture()>=0?1-game.lockerShutView():1.f;const bool shut=hud<=.5f;
 char b[80];
 if(hud>0){gradient(0,0,m_width,46,black,.55f*hud,0.f,false);
 drawStudyHudCard(game,hud);}
 drawMinimap(game);
 // Under the radar, the keys worth knowing (the study's belt).
 if(hud>0&&!shut)drawStudyBelt(game,hud);
 // Status: type over a floor shadow, no slab. Vitals left, weapon right, as Half-Life's suit drew them.
 if(hud>0){gradient(0,m_height-74,m_width,74,black,0.f,.8f*hud,false);
 drawStudyVitals(game,hud);if(!game.crewWatching())drawStudyAmmo(game,hud);
 if(!game.unarmed()){const auto ammo=game.hudAmmo();
  // A magazine reads 0 until it seats: no prompt while the change is under way.
  if(ammo.loaded==0&&!game.reloading())uiText(m_width/2-uiTextWidth("RELOAD  [R]",0,12,2)/2,m_height/2+24,"RELOAD  [R]",red,0,12,hud,2);}
 std::snprintf(b,sizeof(b),"PURGED  %02d / %02d",game.kills(),game.contactsMet());if(!game.enemies().empty()&&game.countsContacts())uiText(m_width/2-uiTextWidth(b,0,10,2)/2,m_height-20,b,muted,0,10,.8f*hud,2);
 if(game.hasFlashlight()){float jam=game.flashlightJam();const char* light=!game.state(stateId("flashlight_on"))?"LIGHT OFF":jam>=Game::FlashlightJamTime?"NO POWER":jam>0?"LIGHT FAILING":"LIGHT ON";uiText(m_width/2-uiTextWidth(light,0,10,2)/2,m_height-34,light,game.flashlightOn()?amber:muted,0,10,.8f*hud,2);}}
 auto cross=game.hitFlash()>0?red:paper;int cx=m_width/2,cy=m_height/2;
 // In third person the shot still leaves Claire's eye, not the lens over her
 // shoulder: the cross marks where her aim first meets something solid.
 if(m_bodyOutside&&g_thirdPerson){const auto&p=game.player();const auto&w=game.world();const float pitch=p.pitch/140.f;
  const Point3 eye{p.pos.x,p.pos.y,p.z+p.eye},aim{std::cos(p.angle)*std::cos(pitch),std::sin(p.angle)*std::cos(pitch),std::sin(pitch)};
  float reach=40;for(float t=.25f;t<=40.f;t+=.25f){Point3 q=eye+aim*t;if(q.x<.05f||q.y<.05f||q.x>23.95f||q.y>23.95f||!w.rayClear({eye.x,eye.y},eye.z,{q.x,q.y},q.z)){reach=t;break;}}
  const Point3 hit=eye+aim*reach;const auto&v=m_view;const float vy=std::cos(v.angle),vx=std::sin(v.angle),cp=std::cos(v.pitch/140.f),sp=std::sin(v.pitch/140.f),focal=Projection{float(m_width)/m_height}.focal(float(m_width));
  const Point3 lens{v.pos.x,v.pos.y,v.z+v.eye},forward{vy*cp,vx*cp,sp},right{-vx,vy,0},up{-vy*sp,-vx*sp,cp},d=hit-lens;const float depth=d.x*forward.x+d.y*forward.y+d.z*forward.z;
  if(depth>.1f){cx=std::clamp(int(m_width*.5f+(d.x*right.x+d.y*right.y+d.z*right.z)/depth*focal),8,m_width-8);cy=std::clamp(int(m_height*.5f-(d.x*up.x+d.y*up.y+d.z*up.z)/depth*focal),8,m_height-8);}}
 // On a prop the Physgloves can pull, the cross draws in a little and cools to the outline's steel grey (Scene3D).
 const bool pullable=game.physgloves().target>=0&&game.hitFlash()<=0;const int gap=pullable?5:7;if(pullable)cross=rgb(196,210,224);
  // The scope: a ring closes in on the picture, a fine cross and a mil dot mark the aim; a head hit reads HEAD.
 if(const float scope=game.scopeBlend();scope>.2f&&!locker){
  // Down the tube: black outside the circle, a soft dark falloff over its outer sixth, a duplex reticle (a hair cross opening at the middle,
  // heavier posts out to the rim) and a small red centre dot. The picture inside is the narrowed lens (render: Projection::horizontal).
  const float a=std::clamp((scope-.2f)/.45f,0.f,1.f);const int radius=int(m_height*.47f);const float edge=.84f;
  for(int y=0;y<m_height;++y){const int dy=y-cy;const int inside=std::abs(dy)<radius?int(std::sqrt(float(radius*radius-dy*dy))):0;
   fill(0,y,std::max(0,cx-inside),1,0xff000000u,a);fill(std::min(m_width,cx+inside),y,std::max(0,m_width-(cx+inside)),1,0xff000000u,a);
   if(inside<=0)continue;
   const float ey=float(radius)*edge;const int innerHalf=std::abs(dy)<ey?int(std::sqrt(ey*ey-float(dy*dy))):0;
   auto shade=[&](int x){const float dx=float(x-cx),r=std::sqrt(dx*dx+float(dy*dy))/float(radius);if(r<=edge||r>1.f)return;const float t=(r-edge)/(1.f-edge);blend(x,y,0xff000000u,t*t*.75f*a);};
   for(int x=cx-inside;x<cx-innerHalf;++x)shade(x);for(int x=cx+innerHalf+1;x<=cx+inside;++x)shade(x);}
  const auto line=rgb(8,8,8);const int gapR=std::max(3,radius/20),hair=int(radius*.55f),post=int(radius*.93f);
  fill(cx+gapR,cy,hair-gapR,1,line,.8f*a);fill(cx-hair,cy,hair-gapR,1,line,.8f*a);fill(cx,cy-hair,1,hair-gapR,line,.8f*a);fill(cx,cy+gapR,1,hair-gapR,line,.8f*a);
  fill(cx+hair,cy-1,post-hair,3,line,.9f*a);fill(cx-post,cy-1,post-hair,3,line,.9f*a);fill(cx-1,cy-post,3,post-hair,line,.9f*a);fill(cx-1,cy+hair,3,post-hair,line,.9f*a);
  fill(cx-1,cy-1,3,3,rgb(214,32,26),.9f*a);
 }
 if(game.critFlash()>0)uiText(cx-uiTextWidth("HEAD",0,13,2)/2,cy+30,"HEAD",rgb(214,32,26),0,13,std::min(1.f,game.critFlash()),2);
 if(!locker&&game.scopeBlend()<=.2f){fill(cx-gap,cy,4,1,cross,.85f);fill(cx+gap-3,cy,4,1,cross,.85f);fill(cx,cy-gap,1,4,cross,.85f);fill(cx,cy+gap-3,1,4,cross,.85f);blend(cx,cy,cross,.6f);}
 if(auto target=shut?nullptr:game.targetEnemy();target&&target->chase<0&&target->staged<=0){   // (what is chasing you does not come with a name tag)
  int x=m_width/2-65,y=m_height-60;
  uiText(x,y-6,target->name(),paper,0,11,1,1);
  fill(x,y+8,130,3,bone,.15f);fill(x,y+8,int(130*std::max(0.f,target->hp)/target->maxHp),3,target->windup>0?amber:red,1);
 }
 bool transferReleased=false;
 for(const auto& door:game.world().doors())if(door.transfer&&(door.requireEnemiesClear||door.requireControl||door.requireState)&&!game.doorLocked(door))transferReleased=true;
 if(shut)transferReleased=false;
 if(transferReleased){const char* m="TRANSFER INTERLOCK RELEASED";int w=uiTextWidth(m,0,11,2);gradient(cx-w/2-30,86,w/2+30,16,black,0.f,.7f,true);gradient(cx,86,w/2+30,16,black,.7f,0.f,true);uiText(cx-w/2,87,m,amber,0,11,1,2);}
 // ALERT while a guard here has you, EVASION and its
 // clock while his squad still hunts you out of sight, then their CAUTION
 // clock running down while they keep looking.
 if(int alarm=game.guardAlarm();alarm&&!game.dead()&&!game.won()){
  const bool evasion=alarm==Game::AlarmEvasion;const int left=evasion?game.guardEvasion():alarm;
  if(alarm==Game::AlarmAlert)std::snprintf(b,sizeof(b),"ALERT");else{int s=(left+999)/1000;std::snprintf(b,sizeof(b),evasion?"EVASION  %d:%02d":"CAUTION  %d:%02d",s/60,s%60);}
  int w=uiTextWidth(b,0,13,3),y=transferReleased?108:88;if(game.areaTitleAlpha()>0&&!locker)y=std::max(y,m_height/6+std::max(22,m_height/14)+12);
  gradient(cx-w/2-30,y-3,w/2+30,20,black,0.f,.7f,true);gradient(cx,y-3,w/2+30,20,black,.7f,0.f,true);
  // A full red bar while they have you; the red-orange one drains with the
  // hunt's clock, the amber one with Caution's.
  const auto tone=alarm==Game::AlarmAlert?rgb(244,62,46):evasion?rgb(255,112,36):amber;uiText(cx-w/2,y,b,tone,0,13,alarm==Game::AlarmAlert&&(int(game.elapsed()*3)&1)?.75f:1.f,3);
  fill(cx-w/2,y+16,w,2,tone,alarm==Game::AlarmAlert?.85f:.18f);
  if(evasion)fill(cx-w/2,y+16,int(int64_t(w)*left/std::max(1,game.guardEvasionPeak())),2,tone,.85f);else if(alarm>0)fill(cx-w/2,y+16,w*alarm/Game::CautionMs,2,amber,.85f);
 }
 // Major-area title card: thin, wide-set capitals across the top with a soft
 // glow, fading in and out the first time the player enters the area.
 if(float a=game.areaTitleAlpha();a>0&&!game.dead()&&!locker){const char* title=game.areaTitle().c_str();
  int size=std::max(22,m_height/14),track=size/3,w=uiTextWidth(title,1,size,track),x=cx-w/2,y=m_height/6;
  for(auto [dx,dy]:{std::pair{-2,0},{2,0},{0,-2},{0,2}})uiText(x+dx,y+dy,title,bone,1,size,a*.08f,track);
  uiText(x+1,y+2,title,black,1,size,a*.45f,track);uiText(x,y,title,rgb(250,248,242),1,size,a,track);}
 drawOperations(game);
 if((game.dead()&&!game.crewWatching())||game.won()){const std::string restart=game.padPrompt(game.won()?"ESC  CONTINUE":"ESC  RETRY");
  const auto saved=beginStudy();
  studyEnd(mapLabel,game.won()?"Sector cleared":"You died",game.dead(),game.won()?"The interlock lets go. The way down is open.":"Signal lost. Restore the last checkpoint or start again.",restart.c_str(),game.dead()?.55f:.35f);
  endStudy(saved);}
 // Hurt: the edges of the frame go red and close in, as the study's does.
 if(const float hurt=std::min(1.f,game.damageFlash()*2.f);hurt>0){const auto tint=rgb(150,22,14);const int ew=m_width/7,eh=m_height/5;
  gradient(0,0,ew,m_height,tint,.55f*hurt,0.f,true);gradient(m_width-ew,0,ew,m_height,tint,0.f,.55f*hurt,true);
  gradient(0,0,m_width,eh,tint,.45f*hurt,0.f,false);gradient(0,m_height-eh,m_width,eh,tint,0.f,.45f*hurt,false);}
 if(shut){}
 else if(game.audioMuted())uiText(36,78,"AUDIO MUTED  [M]",muted,6,8,1,1);
 else if(!game.musicEnabled())uiText(36,78,"MUSIC OFF  [N]",muted,6,8,1,1);
 auto promptPanel=[&](int bottom,const char* message,std::uint32_t color){
  if(game.talking())return;   // the speaker's card is the only thing asking you anything
  if(m_ui!=1.f&&std::strlen(message)<90){drawStudyPrompt(bottom,message,color);return;}   // the study's projected prompt
  int maxWidth=std::max(24,m_width-120);auto rows=wrapUiText(message,size_t(std::max(1,(maxWidth-28)/6)));
  int longest=0;for(const auto&line:rows)longest=std::max(longest,uiTextWidth(line.c_str(),1,13));
  int width=std::min(maxWidth,longest+28),height=8+int(rows.size())*15,left=cx-width/2,top=bottom-height;
  fill(left,top,width,height,rgb(10,17,19),.72f);frame(left,top,width,height,rgb(181,199,190),.12f);fill(left,top,2,height,color==paper?rgb(255,173,57):color,1);
  for(size_t i=0;i<rows.size();++i)uiText(left+14,top+3+int(i)*15,rows[i].c_str(),color,1,13);
 };
 // A notice never sits on a locker's vent band (BODY STOWED, said facing the
 // doors just shut on him): the band of the nearest locker ahead is projected
 // and the panel goes above it, or below it if there is no room above.
 auto offVents=[&](int bottom,int height){
  const auto&v=m_view;const float ca=std::cos(v.angle),sa=std::sin(v.angle),cp=std::cos(v.pitch/140.f),sp=std::sin(v.pitch/140.f),focal=Projection{float(m_width)/m_height}.focal(float(m_width));
  const Point3 eye{v.pos.x,v.pos.y,v.z+v.eye},forward{ca*cp,sa*cp,sp},right{-sa,ca,0},up{-ca*sp,-sa*sp,cp};
  for(const auto&f:game.world().fixtures()){if(f.model!=model::psx_locker||!f.visible||lengthSq(f.position-v.pos)>9.f)continue;
   const Vec2 out{std::cos(f.yaw),-std::sin(f.yaw)},side{-out.y,out.x},plane=f.position+out*(f.width*.5f);const float sz=f.depth/.9f,sy=f.height/2.2969f,floor=game.world().floorHeight(f.position.x,f.position.y)+f.base;
   float top=1e9f,low=-1e9f,left=1e9f,rightmost=-1e9f;bool ahead=true;
   for(float across:{-.45f*sz,.45f*sz})for(float h:{1.31f,1.385f}){const Vec2 p=plane+side*across;const Point3 d{p.x-eye.x,p.y-eye.y,floor+h*sy-eye.z};
    const float depth=d.x*forward.x+d.y*forward.y+d.z*forward.z;if(depth<.1f){ahead=false;break;}
    const float x=m_width*.5f+(d.x*right.x+d.y*right.y+d.z*right.z)/depth*focal,y=m_height*.5f-(d.x*up.x+d.y*up.y+d.z*up.z)/depth*focal;
    top=std::min(top,y);low=std::max(low,y);left=std::min(left,x);rightmost=std::max(rightmost,x);}
   if(!ahead||rightmost<m_width*.3f||left>m_width*.7f||low<bottom-height-6||top>bottom+6)continue;
   bottom=top-8-height>60?int(top)-8:std::min(m_height-8,int(low)+10+height);}
  return bottom;};
 if(game.pickupNoticeTime()>0&&!shut){
  // A line that names a body standing here ("D4: ...") floats over its head; anything else sits where captions sit.
  const std::string& said=game.pickupNotice();const auto colon=said.find(':');Point3 head;bool floated=false;
  if(colon!=std::string::npos&&colon<=16&&game.speakerHead(std::string_view(said).substr(0,colon),head)){
   const Point3 p=cameraPoint(head+Point3{0,0,.32f},game);
   if(p.z>.6f){const float focal=Projection{float(m_width)/m_height}.focal(float(m_width));const int sx=int(m_width*.5f+p.x*focal/p.z),sy=int(m_height*.5f-p.y*focal/p.z);
    const auto lines=wrapUiText(said,38,3);const int w=250,h=8+13*int(lines.size()),x=std::clamp(sx-w/2,6,m_width-w-6),y=std::clamp(sy-h,6,m_height-h-80);
    fill(x,y,w,h,rgb(6,8,7),.7f);int row=y+5;for(const auto&line:lines){label(x+8,row,line.c_str(),paper);row+=13;}floated=true;}}
  if(!floated)promptPanel(offVents(m_height-65,23),said.c_str(),paper);}
 if(auto caption=game.actorCaption();!caption.empty()&&game.logTime()<=0)promptPanel(m_height-112,std::string(caption).c_str(),paper);
 else if(auto pickup=shut?nullptr:game.nearbyPickup()){
  const ItemText* good=pickup->kind==Pickup::Kind::Good?game.itemText(pickup->item):nullptr;
  const char* message=good?good->name.c_str():pickup->kind==Pickup::Kind::Medkit?"MEDKIT":pickup->kind==Pickup::Kind::Ammo?"12 GA / 16 SHELLS":pickup->kind==Pickup::Kind::HandgunAmmo?"9MM / 12 ROUNDS":pickup->kind==Pickup::Kind::MacAmmo?".380 / 32 ROUNDS":pickup->kind==Pickup::Kind::MachinePistol?"MAC-11 / .380 x 32":pickup->kind==Pickup::Kind::Handgun?"HANDGUN / 9MM":pickup->kind==Pickup::Kind::Shotgun?"SHOTGUN / 12 GA":pickup->kind==Pickup::Kind::Sniper?"SNIPER RIFLE / .308":pickup->kind==Pickup::Kind::SniperAmmo?".308 / 10 ROUNDS":p.health>=100?"FIRST AID / HEALTH FULL":"FIRST AID / 35 HEALTH";
  promptPanel(m_height-65,message,amber);
 }
 // Shut in, the hint sits low on the steel under the vent band, off the
 // holes and the floor in front of the doors that they show.
 if(auto hint=game.interactionHint();hint&&game.logTime()<=0)promptPanel(shut&&locker?m_height-10:m_height-88,game.padPrompt(hint).c_str(),paper);   // the pad's buttons while it is in use
 // Held (LockerCapture.cpp): the struggle, a bar under the prompt that each press fills.
 if(const float struggle=game.captureStruggle();struggle>=0&&game.interactionHint()){const int w=188,x=cx-w/2,y=std::min((shut&&locker?m_height-10:m_height-88)+4,m_height-10); // under the prompt, clear of a caption above it
  fill(x,y,w,8,rgb(6,5,5),.78f);fill(x+1,y+1,int(std::round((w-2)*std::clamp(struggle,0.f,1.f))),6,struggle>.75f?amber:red,1);frame(x,y,w,8,rgb(236,228,214),.22f);}
 if(!shut&&game.logTime()<=0)drawInfoLines(game);
 drawTerminal(game);
}
// The shift across the top, and whoever is in trouble down the left (Operations.cpp decides what it says).
void SoftwareRenderer::drawOperations(const Game& game){
 const auto v=game.opsView();const auto bone=rgb(236,228,214),black=rgb(0,0,0),amber=rgb(232,160,60),red=rgb(234,52,40);const int cx=m_width/2;
 if(v.dark>0)fill(0,0,m_width,m_height,black,v.dark);
 if(v.over){const auto saved=beginStudy();studyEnd(v.overLines[0].c_str(),"Game over",true,v.overLines[1].c_str(),nullptr,.82f);endStudy(saved);
  const auto& next=v.overLines[2];uiText(cx-uiTextWidth(next.c_str(),0,12,2)/2,m_height*62/100,next.c_str(),bone,0,12,.7f,2);return;}
 if(v.shift){
  // The clock is the thing you glance at, so it is the big one. Everything else gets out of its way.
  const auto tone=v.lost||v.hurry?red:bone;const int cw=uiTextWidth(v.clock.c_str(),1,26,3),y=16;
  gradient(cx-170,y-8,170,58,black,0.f,.62f,true);gradient(cx,y-8,170,58,black,.62f,0.f,true);
  uiText(cx-cw/2,y+8,v.clock.c_str(),tone,1,26,v.hurry&&(int(game.elapsed()*2)&1)?.6f:1.f,3);
  const int tw=uiTextWidth(v.title.c_str(),0,10,2);uiText(cx-tw/2,y-4,v.title.c_str(),v.lost?red:bone,0,10,.75f,2);
  if(!v.count.empty()){const int w=uiTextWidth(v.count.c_str(),0,11,1),x=cx-cw/2-22-w;uiText(x,y+13,v.count.c_str(),v.part>=1?amber:bone,0,11,1,1);fill(x,y+29,w,2,bone,.2f);fill(x,y+29,int(w*v.part),2,amber,1);}
  // What he wants on top of that. One line, under the clock, and gone the moment it is done.
  if(!v.job.empty()){const int gw=uiTextWidth(v.job.c_str(),0,11,1),kw=uiTextWidth(v.jobClock.c_str(),0,11,1),pw=uiTextWidth(v.jobPays.c_str(),0,11,1),all=gw+kw+pw+28,x=cx-all/2,jy=y+44;
   gradient(cx-all/2-40,jy-4,all/2+40,20,black,0.f,.62f,true);gradient(cx,jy-4,all/2+40,20,black,.62f,0.f,true);
   uiText(x,jy,v.job.c_str(),bone,0,11,1,1);uiText(x+gw+14,jy,v.jobClock.c_str(),v.jobHurry?red:bone,0,11,.8f,1);uiText(x+gw+kw+28,jy,v.jobPays.c_str(),amber,0,11,1,1);}
  for(int i=0;i<v.warnings;++i){const int x=cx+cw/2+22+i*14;fill(x,y+16,9,9,i<v.warned?red:bone,i<v.warned?1.f:.18f);frame(x,y+16,9,9,bone,.3f);}
 }
 int y=m_height/2-int(v.crew.size())*9;
 for(const auto& line:v.crew){const int w=uiTextWidth(line.text.c_str(),0,11,1);gradient(20,y-2,w+40,16,black,.6f,0.f,true);fill(20,y-2,2,16,line.bad?red:amber,1);uiText(30,y,line.text.c_str(),line.bad?red:bone,0,11,1,1);y+=19;}
 if(!v.self.empty()){const int w=uiTextWidth(v.self.c_str(),0,12,1),at=m_height-128;gradient(cx-w/2-40,at-4,w/2+40,22,black,0.f,.72f,true);gradient(cx,at-4,w/2+40,22,black,.72f,0.f,true);uiText(cx-w/2,at,v.self.c_str(),red,0,12,1,1);}
}
// A terminal open on screen: the personnel computer full screen, or the
// local-control panel. The desktop HUD and the VR panel both draw it.
// Lying in the world a sheet is too small to read: stock, and lines of writing
// that end ragged the way real lines do.
SoftwareRenderer::Texture SoftwareRenderer::makePaperProp(Readable kind){
 const bool sticky=kind==Readable::Sticky,letter=kind==Readable::Letter;
 const int W=sticky?32:64,H=sticky?32:88;
 Texture sheet{W,H,std::vector<std::uint32_t>(size_t(W)*H)};
 // Handled, not new: clean white read as a hole in the desk.
 const std::uint32_t stock=sticky?rgb(176,156,74):letter?rgb(156,149,132):rgb(150,144,125);
 const std::uint32_t ink=sticky?rgb(30,30,30):letter?rgb(70,70,74):rgb(52,66,120);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x){
  std::uint32_t c=stock;
  if(!letter&&!sticky&&y>8&&(y-10)%6==0)c=rgb(118,128,140);
  const int pitch=sticky?7:6,first=sticky?6:8,line=(y-first)/pitch,lineTop=first+line*pitch;
  const bool writing=y>=first&&y-lineTop<2&&line<(sticky?3:12);
  const unsigned h=unsigned(line+1)*2654435761u;const int end=W-6-int((h>>8)%unsigned(W/3));
  if(writing&&x>=5&&x<end&&(x*7+line*3)%11!=0)c=ink;
  sheet.pixels[size_t(y)*W+x]=c;
 }
 prepareDecal(sheet);return sheet;
}
// Paper is read in the hand, not on a screen: the sheet fills the middle of the
// view with the room dimmed behind it. A printout is typed, a note or log book
// is in pen on ruled paper, a sticky note is in marker.
void SoftwareRenderer::drawPaper(const Game& game,int index){drawStudyPaper(game,index);}
void SoftwareRenderer::drawTerminal(const Game& game){
 if(game.logTime()<=0||game.activeLog()<0)return;
 const auto& log=game.world().terminals()[size_t(game.activeLog())];
 if(log.paper()){drawPaper(game,game.activeLog());return;}
 // Logs, controls and personnel computers all come up on the study's CRT now.
 drawStudyTerminal(game,game.activeLog(),terminalHeader(log),terminalStatus(game,log));
}

// Personnel computers open full screen: the CRT front from the OFFICE atlas,
// with a Depthworks OS desktop on its glass. Messages that play at this
// terminal's position form the conversation in the main window.
void SoftwareRenderer::drawComputer(const Game& game,int index){
 const auto& log=game.world().terminals()[size_t(index)];
 const auto& atlas=m_facilityTextures.at("computer");
 constexpr int CropW=129,CropH=112,GlassX=14,GlassY=17,GlassW=99,GlassH=79,Scale=3;
 const int left=(m_width-CropW*Scale)/2,top=std::max(0,(m_height-CropH*Scale)/2);
 rect(0,0,m_width,m_height,0xb4000000u);
 if(m_ui!=1.f){std::vector<std::uint32_t> crop(size_t(CropW*CropH));for(int y=0;y<CropH;++y)for(int x=0;x<CropW;++x)crop[size_t(y*CropW+x)]=atlas.pixels[size_t(std::min(atlas.height-1,y))*atlas.width+std::min(atlas.width-1,x)];
  blitLayout(crop.data(),CropW,CropH,CropW,left,top,CropW*Scale,CropH*Scale,true);}
 else for(int y=0;y<CropH*Scale;++y)for(int x=0;x<CropW*Scale;++x){
  int px=left+x,py=top+y;if(px<0||py<0||px>=m_width||py>=m_height)continue;
  int sx=std::min(atlas.width-1,x/Scale),sy=std::min(atlas.height-1,y/Scale);
  m_pixels[size_t(py)*m_width+px]=0xff000000u|(atlas.pixels[size_t(sy)*atlas.width+sx]&0xffffffu);
 }
 const int sx=left+GlassX*Scale,sy=top+GlassY*Scale,sw=GlassW*Scale,sh=GlassH*Scale;
 const auto glass=rgb(5,13,9),bar=rgb(18,64,36),panel=rgb(9,26,16),green=rgb(87,225,123),bright=rgb(150,255,172),dim=rgb(47,136,76);
 rect(sx,sy,sw,sh,glass);for(int y=sy;y<sy+sh;y+=2)rect(sx,y,sw,1,rgb(3,9,6));
 auto right=[&](int x,int y,const std::string& value,std::uint32_t color){text(x-int(value.size())*4,y,value.c_str(),color);};
 rect(sx,sy,sw,11,bar);text(sx+4,sy+3,"DEPTHWORKS SECUREOS 3.1",bright);right(sx+sw-4,sy+3,"LOCAL / NIGHT SHIFT",green);
 auto messages=game.terminalMessages(index);
 const int menuW=58;rect(sx,sy+11,menuW,sh-22,panel);
 const char* items[]={"CCTV","LOGS","MAIL","CHAT"};int selected=messages.empty()?1:3;
 for(int i=0;i<4;++i){int y=sy+18+i*12;if(i==selected){rect(sx+2,y-2,menuW-4,10,bar);text(sx+6,y,"> ",bright);}text(sx+14,y,items[i],i==selected?bright:dim);}
 const int wx=sx+menuW+4,wy=sy+15,ww=sw-menuW-8,wh=sh-30;
 rect(wx,wy,ww,wh,dim);rect(wx+1,wy+1,ww-2,wh-2,glass);rect(wx+1,wy+1,ww-2,9,bar);
 std::string title=messages.empty()?std::string(log.title):std::string("DIRECT LINE / ")+[&]{std::string who=messages.front()->caption;auto colon=who.find(':');return colon==std::string::npos?std::string("CHAT"):who.substr(0,colon);}();
 text(wx+4,wy+3,wrapUiText(title,size_t((ww-8)/4),1).front().c_str(),bright);
 const size_t columns=size_t((ww-10)/4);const int lineH=8,bodyTop=wy+14,bodyRows=(wh-18)/lineH;
 struct Line{std::string text;std::uint32_t color;int indent;};std::vector<Line> body;
 if(messages.empty()){
  for(const char* value:{log.line1,log.line2}){for(auto& line:wrapUiText(value,columns,6))body.push_back({line,green,0});body.push_back({"",green,0});}
 }else for(const auto* cue:messages){
  bool own=cue->caption.rfind("YOU:",0)==0;bool first=true;
  for(auto& line:wrapUiText(cue->caption,columns-(own?3:0),4)){body.push_back({line,first?(own?dim:bright):(own?dim:green),own?12:0});first=false;}
 }
 // The remote end's typing cursor is a block.
 bool typing=game.terminalConversationActive(index);if(typing)body.push_back({"",bright,0});
 int start=std::max(0,int(body.size())-bodyRows),row=0;
 for(int i=start;i<int(body.size());++i,++row)text(wx+5+body[size_t(i)].indent,bodyTop+row*lineH,body[size_t(i)].text.c_str(),body[size_t(i)].color);
 if(typing&&int(game.elapsed()*2)%2==0)rect(wx+5,bodyTop+(row-1)*lineH,4,6,bright);
 rect(sx,sy+sh-11,sw,11,bar);text(sx+4,sy+sh-8,terminalStatus(game,log),green);right(sx+sw-4,sy+sh-8,"E / CLOSE",bright);
}

void SoftwareRenderer::drawVrStatus(const Game&game){
 rect(0,0,m_width,m_height,0xff000000u);constexpr auto green=0xff69ff8au;char data[100];
 if(game.logTime()>0&&game.activeLog()>=0){const auto&log=game.world().terminals()[game.activeLog()];
  text(24,20,log.paper()?(log.readable==Readable::Letter?"PAPER / PRINTED":log.readable==Readable::Sticky?"PAPER / STICKY NOTE":"PAPER / HANDWRITTEN"):log.reactorAction||log.activateState||log.control?"TERMINAL / LOCAL CONTROL":"TERMINAL / SHIFT LOG",green,3);
  text(24,60,log.title,green,2);int row=95;auto lines=[&](const char*value){for(const auto&line:wrapUiText(value,70,4)){if(row>=250)break;text(24,row,line.c_str(),green,2);row+=22;}};
  lines(log.line1);row+=12;lines(log.line2);if(!log.paper())text(24,270,terminalStatus(game,log),green);text(24,307,log.paper()?"PUT IT DOWN":"CLOSE TERMINAL",green,3);return;
 }
 text(24,20,"DEPTHWORKS / FIELD TERMINAL",green,3);rect(24,46,592,2,green);
 std::snprintf(data,sizeof(data),"HEALTH %03d",int(game.player().health));text(24,67,data,green,5);
 rect(24,106,592,16,0xff082510u);rect(24,106,int(592*std::clamp(game.player().health/100.f,0.f,1.f)),16,green);
 // The firearm in hand (or last drawn): its magazine and reserve.
 {const auto&rounds=game.firearmPool();const bool nine=game.activeFirearm()==WeaponId::Handgun,mac=game.activeFirearm()==WeaponId::MachinePistol;std::snprintf(data,sizeof(data),"%s %02d / %02d",nine?"9MM":mac?".380":"SHELLS",rounds.loaded,std::max(0,rounds.total-rounds.loaded));text(24,142,data,green,4);}
 std::snprintf(data,sizeof(data),"CONTACTS %02d / PURGED %02d",game.enemiesRemaining(),game.kills());text(24,185,data,green,3);
 text(24,222,game.world().custom()?game.world().customMapName():game.world().campaign()?CampaignMapNames[game.level()]:"ASHFALL EXCLUSION ZONE",green,2);text(24,245,game.equippedWeapon()==WeaponId::Handgun?"HANDGUN EQUIPPED":game.equippedWeapon()==WeaponId::MachinePistol?"MAC-11 EQUIPPED":game.equippedWeapon()==WeaponId::Shotgun?"SHOTGUN EQUIPPED":"EMPTY HANDS",green,2);
 if(auto hint=game.interactionHint())text(24,272,game.padPrompt(hint).c_str(),green);if(game.pickupNoticeTime()>0)text(290,245,game.pickupNotice().c_str(),green);if(auto caption=game.actorCaption();!caption.empty())text(24,260,std::string(caption).c_str(),green);
 // Map and contacts remain available on the device, never across the headset view.
 for(int y=0;y<24;++y)for(int x=0;x<24;++x)if(game.world().solid(x+.5f,y+.5f))rect(530+x*3,180+y*3,3,3,0xff0b3417u);const auto&p=game.player();rect(530+int(p.pos.x*3),180+int(p.pos.y*3),3,3,green);for(const auto&e:game.enemies())if(e.alive&&lengthSq(e.pos-p.pos)<36)rect(530+int(e.pos.x*3),180+int(e.pos.y*3),3,3,green);auto exit=game.world().exitPoint();rect(530+int(exit.x*3),180+int(exit.y*3),4,4,green);
 rect(24,292,266,50,0xff082510u);text(42,307,"INVENTORY",green,3);rect(334,292,282,50,0xff082510u);text(354,307,"MENU / SAVE",green,3);
}
// Alyx-style VR presentation: no HUD across the view. Small textures, drawn on
// the renderer's own canvas and copied out, for the displays that ride on the
// hands and float ahead; all additive, so black is clear glass and text glows.
void SoftwareRenderer::prepareVrDisplays(const Game& game){
 auto stamp=[&](Texture& texture,int width,int height,const auto& draw){
  std::fill(m_pixels.begin(),m_pixels.end(),0xff000000u);draw();
  if(texture.pixels.size()!=size_t(width*height)){texture={width,height,std::vector<std::uint32_t>(size_t(width*height))};texture.clampEdges=true;texture.additive=true;}
  for(int y=0;y<height;++y)std::copy_n(m_pixels.begin()+size_t(y)*size_t(m_width),width,texture.pixels.begin()+size_t(y)*size_t(width));
  m_gpu->updateDynamic(texture);
 };
 const auto glass=rgb(150,225,255),dim=rgb(24,44,54),warn=rgb(255,96,60);
 // Health: ten cells on the back of the left hand, red below 30.
 const int health=int(std::clamp(game.player().health,0.f,100.f));
 if(health!=m_vrHealthShown){m_vrHealthShown=health;stamp(m_vrHealthTexture,128,24,[&]{const int lit=(health+9)/10;for(int i=0;i<10;++i)rect(4+i*12,5,10,14,i<lit?(health<30?warn:glass):dim);});}
 // The load in the gun, and the reserve beside it.
 // The key folds in the firearm, so a switch between equal counts restamps it.
 const auto&rounds=game.firearmPool();const int load=rounds.loaded,reserve=std::max(0,rounds.total-load);
 const int ammoKey=(int(game.activeFirearm())<<24)|(game.reloading()?1<<23:0)|(std::min(load,127)<<16)|std::min(reserve,65535); // a magazine is at most 12, a save at most 9999
 if(ammoKey!=m_vrAmmoShown){m_vrAmmoShown=ammoKey;stamp(m_vrAmmoTexture,128,64,[&]{char text[16];std::snprintf(text,sizeof text,"%d",load);uiText(10,4,text,load?glass:warn,0,44);
  if(game.reloading())uiText(62,8,"LOADING",rgb(255,190,90),0,14,1,1);std::snprintf(text,sizeof text,"%d",reserve);uiText(74,30,text,rgb(90,140,160),0,20);});}
 // The frame-rate readout (VR COMFORT): the compositor's measure of the game's frame rate and GPU time, the
 // display's rate and the render scale, refreshed a few times a second.
 if(game.settings().vrFrameRate&&++m_vrRateFrames>=20){m_vrRateFrames=0;const auto&t=VrRuntime::active()->timing();char text[96];
  std::snprintf(text,sizeof text,"%.0f FPS / %.0f HZ  GPU %.1f MS  %d%%%s",t.frameMs>0?1000.f/t.frameMs:0.f,t.hz,t.gpuMs,int(t.scale*100+.5f),game.settings().vrRenderScale>0?"":" AUTO");
  if(m_vrRateShown!=text){m_vrRateShown=text;const bool slow=t.frameMs>0&&1000.f/t.frameMs<t.hz*.95f;stamp(m_vrRateTexture,512,32,[&]{const int w=uiTextWidth(text,3,18);uiText(256-w/2,6,text,slow?warn:glass,3,18);});}}
 // Area titles fade in and out as on the desktop.
 const float titleAlpha=game.areaTitleAlpha();
 if(std::fabs(titleAlpha-m_vrTitleShown)>.01f){m_vrTitleShown=titleAlpha;stamp(m_vrTitleTexture,512,64,[&]{if(titleAlpha<=0)return;const char* title=game.areaTitle().c_str();const int size=34,track=10,width=uiTextWidth(title,1,size,track);uiText(256-width/2,10,title,rgb(250,248,242),1,size,titleAlpha,track);});}
 // Subtitles, or the newest info line.
 std::string caption(game.actorCaption());if(caption.empty()&&!game.infoLines().empty())caption=game.infoLines().back().text;
 if(caption.empty())caption=game.vrChatCaption();   // a match's newest chat line or notice (no chat box in a headset)
 // With nothing else to say, the strip carries the guards' alarm: ALERT, the Evasion clock, or the Caution clock.
 const int alarm=caption.empty()&&!game.dead()&&!game.won()?game.guardAlarm():0;
 if(alarm==Game::AlarmAlert)caption="ALERT";else if(alarm){const bool evasion=alarm==Game::AlarmEvasion;const int s=((evasion?game.guardEvasion():alarm)+999)/1000;char clock[24];std::snprintf(clock,sizeof clock,evasion?"EVASION  %d:%02d":"CAUTION  %d:%02d",s/60,s%60);caption=clock;}
 if(caption!=m_vrCaptionShown){m_vrCaptionShown=caption;const auto tone=alarm==Game::AlarmAlert?rgb(244,62,46):alarm==Game::AlarmEvasion?rgb(255,112,36):alarm>0?rgb(232,160,60):rgb(235,235,230);stamp(m_vrCaptionTexture,512,72,[&]{int y=4;for(const auto& row:wrapUiText(caption,size_t(64),3)){const int width=uiTextWidth(row.c_str(),1,18);uiText(256-width/2,y,row.c_str(),tone,1,18);y+=22;}});}
}
// A save is being rebuilt on a worker: the frame goes dark under a bar that
// fills as its chunks are built, instead of the window hanging.
void SoftwareRenderer::drawLoading(const Game& game){
 const auto bone=rgb(236,233,222),dim=rgb(160,174,172),paint=rgb(255,173,57),black=rgb(0,0,0);
 if(!hardwarePresentsWindow())for(auto&p:m_pixels)p=shade(p,.1f);
 fill(0,0,m_width,m_height,black,.86f);for(int y=0;y<m_height;y+=2)fill(0,y,m_width,1,black,.18f);
 (void)bone;(void)dim;
 // The study's loading card, low on the left: the mark and where it is going, the place in worn capitals, the bar.
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Mono=9,Bold=6,Impact=2;
 uiBakeAt(Bake_s_logo,85,550,1,62,56);uiTextIn(157,554,48,"DEPTHWORKS  /  LOADING",rgb(232,174,92),Bold,17,1,3);
 std::string label=game.loadLabel();for(auto&c:label)c=char(std::toupper((unsigned char)c));
 while(label.size()>4&&uiTextWidth(label.c_str(),Impact,78,1)>1426)label=label.substr(0,label.size()-4)+"...";
 uiWorn(87,622,78,label.c_str(),rgb(226,223,202),Impact,78,1);
 fill(87,744,1426,6,rgb(131,143,141),.333f);
 char text[24];
 if(game.loadIndeterminate()){
  static const auto began=std::chrono::steady_clock::now();
  const float phase=float(std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count(),1.5)/1.5);
  const int seg=1426/5;fill(87+int(float(1426-seg)*phase),744,seg,6,paint,1);std::snprintf(text,sizeof text,"PLEASE WAIT");
 }else{fill(87,744,std::max(6,int(1426.f*game.loadProgress())),6,rgb(240,180,90),1);std::snprintf(text,sizeof text,"%d%%",int(game.loadProgress()*100.f+.5f));}
 uiTextIn(87,775,20,"PREPARING SCENE",rgb(226,223,202),Mono,17,1,1);uiTextRight(1513,775,20,text,rgb(232,174,92),Bold,17,1,1);
 (void)black;
}
// drawTitle: FrontEnd.cpp.

void SoftwareRenderer::drawSettings(const Game& game){
 if(game.menuPage()==Game::MenuPage::Pause||game.menuPage()==Game::MenuPage::Say){drawPauseMenu(game);return;}
 if(game.menuPage()==Game::MenuPage::Options){drawSettingsMenu(game);return;}
 drawStudySaves(game);
}
// A conversation, as a hologram: the card hangs beside the speaker's head (Game::dialogueCard says where; the pointer
// uses the same numbers), a thin throw of light back to the head, the name, the line typing itself out, the replies
// in the title's amber hologram rows with the chosen one hot. Scanlines over all of it, a flicker under.
void SoftwareRenderer::drawDialogue(const Game& game){
 auto talk=game.dialogueView();if(!talk)return;const auto card=game.dialogueCard();
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);r.m_scanOn=false;}} back{*this,saved};
 constexpr int Mono=9,Bold=6,Tahoma=7,TahomaBold=8,W=Game::DialogueCard::Width;
 (void)Bold;
 const auto holo=rgb(255,176,74),hot=rgb(255,224,166),cream=rgb(240,228,200);
 const float t=game.elapsed(),flick=.88f+.12f*std::sin(t*23.f)*std::sin(t*3.7f),open=std::clamp(talk->age/.18f,0.f,1.f);
 const int x=card.x,y=card.y,h=card.height();
 // The throw: from the head to the card's near edge, a fan of faint light and two bright edges.
 if(card.onScreen){const int ex=card.headX<x?x:x+W;
  auto ray=[&](int x0,int y0,int x1,int y1,float a){const int n=std::max(std::abs(x1-x0),std::abs(y1-y0));for(int i=0;i<=n;i+=2){const float k=float(i)/std::max(1,n);fill(x0+int((x1-x0)*k),y0+int((y1-y0)*k),2,2,holo,a*(.35f+.65f*k));}};
  for(int i=0;i<=8;++i)ray(card.headX,card.headY,ex,y+h*i/8,.06f*open*flick);
  ray(card.headX,card.headY,ex,y,.35f*open);ray(card.headX,card.headY,ex,y+h,.35f*open);
  for(int r=6;r>0;--r)fill(card.headX-r,card.headY-r,2*r,2*r,holo,.08f*open);fill(card.headX-2,card.headY-2,4,4,hot,.9f*open);}
 m_scanOn=!m_vrRendering;   // the headset's own pass scans everything
 // The card: a breath of amber and the title's corner brackets.
 fill(x,y,W,h,rgb(255,157,46),.07f*flick*open);fill(x,y,W,h,rgb(8,6,3),.35f*open);
 const auto edge=holo;const float ea=.55f*open;
 fill(x,y,22,1,edge,ea);fill(x,y,1,22,edge,ea);fill(x+W-22,y,22,1,edge,ea);fill(x+W-1,y,1,22,edge,ea);
 fill(x,y+h-1,22,1,edge,ea);fill(x,y+h-22,1,22,edge,ea);fill(x+W-22,y+h-1,22,1,edge,ea);fill(x+W-1,y+h-22,1,22,edge,ea);
 auto glowText=[&](int tx,int ty,int th,const char* s,std::uint32_t c,int face,int size,float a,int tracking){
  uiTextIn(tx-1,ty,th,s,holo,face,size,.22f*a,tracking);uiTextIn(tx+1,ty,th,s,holo,face,size,.22f*a,tracking);return uiTextIn(tx,ty,th,s,c,face,size,a,tracking);};
 std::string who=talk->speaker;for(auto& c:who)c=char(std::toupper((unsigned char)c));
 glowText(x+26,y+14,20,who.c_str(),holo,Bold,17,flick*open,3);fill(x+26,y+38,40,2,holo,.8f*open);
 // The line types itself out, about ninety letters a second, on the card's own breaks.
 size_t left=size_t(talk->age*90.f)+1;int ly=y+Game::DialogueCard::Top;
 for(const auto& l:card.lines){if(!left)break;const std::string part=l.substr(0,std::min(left,l.size()));left-=std::min(left,l.size());
  glowText(x+26,ly,Game::DialogueCard::LineH,part.c_str(),cream,Tahoma,21,open,0);ly+=Game::DialogueCard::LineH;}
 for(int i=0;i<card.count;++i){const int ry=card.rowsY+i*Game::DialogueCard::Step;const bool on=i==talk->selected;
  if(on){for(int k=0;k<W-12;k+=6)fill(x+6+k,ry,6,Game::DialogueCard::RowH,rgb(255,157,46),.30f*open*(1.f-float(k)/float(W)));fill(x+6,ry,3,Game::DialogueCard::RowH,hot,open);}
  char n[4];std::snprintf(n,sizeof n,"%d",i+1);uiTextIn(x+22,ry,Game::DialogueCard::RowH,n,on?hot:holo,Mono,15,(on?1.f:.6f)*open);
  std::string reply=talk->replies[size_t(i)];while(reply.size()>4&&uiTextWidth(reply.c_str(),TahomaBold,21,1)>W-90)reply=reply.substr(0,reply.size()-4)+"...";
  glowText(x+48,ry,Game::DialogueCard::RowH,reply.c_str(),on?hot:holo,TahomaBold,21,(on?1.f:.82f)*flick*open,1);
  if(on)uiTextIn(x+W-40,ry,Game::DialogueCard::RowH,">",hot,Mono,19,open);}
}
void SoftwareRenderer::drawInventory(const Game& game){
 if(!hardwarePresentsWindow())for(auto&pixel:m_pixels)pixel=shade(pixel,.22f);
 const auto paper=rgb(226,220,205),amber=rgb(214,150,60),red=rgb(214,32,26),muted=rgb(138,132,118),slate=rgb(16,18,16),steel=rgb(40,44,40);
 using I=Game::Inv;
 fill(0,0,m_width,m_height,rgb(0,0,0),.55f);
 // Render the weapon's resting pose once per fixed slot, drag or inspection
 // size. The supersampled depth buffer also gives us an edge light and contact
 // shadows between the grip, receiver and barrel without a second mesh pass.
 auto icon=[&](const Mesh& mesh,const Texture& texture,int ix,int iy,int width,int height,bool profile,WeaponId id=WeaponId::Fists){
  if(width<12||height<12||mesh.triangles.empty())return;
  const bool weapon=id!=WeaponId::Fists;
  auto composite=[&](const InventoryIcon& art){
   for(int y=0;y<height;++y)for(int x=0;x<width;++x){
    const auto pixel=art.pixels[size_t(y*width+x)];
    if(pixel)blend(ix+x,iy+y,pixel,float(pixel>>24)/255.f);
   }
  };
  if(weapon)for(const auto& art:m_inventoryIcons)if(art.id==id&&art.width==width&&art.height==height){composite(art);return;}
  const auto& tris=weapon&&!mesh.bindTriangles().empty()?mesh.bindTriangles():mesh.triangles;
  // The loose ejection shell belongs to the pump animation.
  auto visible=[&](const MeshTriangle& t){return id!=WeaponId::Shotgun||t.part!=3;};
  const int ss=weapon?3:1,iw=width*ss,ih=height*ss;
  const auto center=(mesh.minimum+mesh.maximum)*.5f;
  auto project=[&](Point3 p){
   p=p-center;
   if(!profile)return Point3{p.x*.94f+p.z*.34f,p.y,p.z*.94f-p.x*.34f};
   if(!weapon)return Point3{-p.z,p.y,p.x};
   // The MAC is authored muzzle-forward on the opposite axis.
   if(id==WeaponId::MachinePistol){p.x=-p.x;p.z=-p.z;}
   // Slightly above and behind the stock. Leave the sights clear of the barrel.
   const float x=-.9781f*p.z-.2079f*p.x,z=-.2079f*p.z+.9781f*p.x;
   const float y=.9613f*p.y+.2756f*z;
   return Point3{.9986f*x-.0523f*y,.0523f*x+.9986f*y,.9613f*z-.2756f*p.y};
  };
  float x0=1e9f,x1=-1e9f,y0=1e9f,y1=-1e9f;
  for(const auto& t:tris)if(visible(t))for(const auto& v:t.v){
   const auto p=project(v.p);x0=std::min(x0,p.x);x1=std::max(x1,p.x);y0=std::min(y0,p.y);y1=std::max(y1,p.y);
  }
  const int pad=weapon?5:2;
  const float scale=std::min(float(iw-2*pad*ss)/std::max(.001f,x1-x0),float(ih-2*pad*ss)/std::max(.001f,y1-y0));
  std::vector<float> depth(size_t(iw*ih),1e9f);
  std::vector<std::uint32_t> color(weapon?size_t(iw*ih):0);
  for(const auto& t:tris){
   if(!visible(t))continue;
   Point3 p[3];for(int k=0;k<3;++k)p[k]=project(t.v[k].p);
   float diffuse=1,strip=0;
   if(weapon){
    const auto u=p[1]-p[0],v=p[2]-p[0];
    Point3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
    const float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);if(len<1.e-12f)continue;
    n=n*((n.z>0?-1.f:1.f)/len);
    // Broad overhead work light, narrow cool reflection, low bounce from the case.
    const float key=std::max(0.f,-.38f*n.x+.84f*n.y-.39f*n.z);
    diffuse=.57f+1.16f*key+.20f*std::max(0.f,n.x);
    const float reflectY=-2*n.z*n.y;
    strip=std::pow(std::max(0.f,1-std::fabs(reflectY-.85f)),6.f)*106
         +std::pow(std::max(0.f,1-std::fabs(reflectY+.68f)),5.f)*43;
   }
   for(auto& q:p){q.x=iw*.5f+(q.x-(x0+x1)*.5f)*scale;q.y=ih*.5f-(q.y-(y0+y1)*.5f)*scale;q.z*=scale;}
   float det=(p[1].y-p[2].y)*(p[0].x-p[2].x)+(p[2].x-p[1].x)*(p[0].y-p[2].y);if(std::fabs(det)<.001f)continue;
   int left=std::max(0,int(std::floor(std::min({p[0].x,p[1].x,p[2].x})))),right=std::min(iw-1,int(std::ceil(std::max({p[0].x,p[1].x,p[2].x}))));
   int top=std::max(0,int(std::floor(std::min({p[0].y,p[1].y,p[2].y})))),bottom=std::min(ih-1,int(std::ceil(std::max({p[0].y,p[1].y,p[2].y}))));
   for(int py=top;py<=bottom;++py)for(int px=left;px<=right;++px){float a=((p[1].y-p[2].y)*(px+.5f-p[2].x)+(p[2].x-p[1].x)*(py+.5f-p[2].y))/det,b=((p[2].y-p[0].y)*(px+.5f-p[2].x)+(p[0].x-p[2].x)*(py+.5f-p[2].y))/det,c=1-a-b;
    if(a<0||b<0||c<0)continue;float z=a*p[0].z+b*p[1].z+c*p[2].z;if(z>=depth[py*iw+px])continue;depth[py*iw+px]=z;
    const auto albedo=sample(texture,a*t.v[0].u+b*t.v[1].u+c*t.v[2].u,a*t.v[0].v+b*t.v[1].v+c*t.v[2].v);
    if(!weapon){put(ix+px,iy+py,albedo);continue;}
    const float r=float((albedo>>16)&255),g=float((albedo>>8)&255),blue=float(albedo&255);
    // The stock and steel share an atlas. Preserve the grain in warm texels
    // while letting the cooler blued metal carry the narrow reflection.
    const float wood=std::clamp((r-blue-5.f)/30.f,0.f,1.f);
    // A broad softbox reflection breaks up large, flat, dark metal faces.
    const float across=(float(px)/iw-.42f)*3.4f;
    const float sheen=std::max(0.f,1-across*across)*std::min(1.f,diffuse);
    const float glint=(strip+sheen*16.f)*(1-.85f*wood);
    const float light=diffuse*(1+.19f*wood);
    // Roll off polished highlights instead of clipping the pistol slide.
    auto byte=[](float x){return int(x<180.f?x:180.f+75.f*(x-180.f)/(x-105.f));};
    color[size_t(py*iw+px)]=rgb(byte(r*light+.88f*glint),byte(g*light+glint),byte(blue*light+1.1f*glint));
   }
  }
  if(!weapon)return;
  auto& art=m_inventoryIcons.emplace_back(InventoryIcon{id,width,height,std::vector<std::uint32_t>(size_t(width*height))});
  for(int y=0;y<height;++y)for(int x=0;x<width;++x){
   int r=0,g=0,b=0,coverage=0;
   for(int sy=0;sy<ss;++sy)for(int sx=0;sx<ss;++sx){
    const int j=(y*ss+sy)*iw+x*ss+sx;
    auto c=color[size_t(j)];if(!c)continue;
    const float z=depth[size_t(j)];
    const float occlusion=(depth[j-ss*iw]<z-ss? .23f:0.f)+(depth[j-ss]<z-ss? .15f:0.f);
    const float edge=(depth[j-ss*iw]>z+ss? .76f:0.f)+(depth[j-ss]>z+ss? .24f:0.f);
    const int cr=(c>>16)&255,cg=(c>>8)&255,cb=c&255;
    const float rim=edge*(cr>cb+15?54.f:86.f);
    auto edgeLight=[&](int value){return int(value*(1-occlusion)+rim*(1-value/255.f));};
    r+=edgeLight(cr);g+=edgeLight(cg);b+=edgeLight(cb);
    ++coverage;
   }
   if(coverage)art.pixels[size_t(y*width+x)]=(rgb(r/coverage,g/coverage,b/coverage)&0xffffffu)|(std::uint32_t(coverage*255/(ss*ss))<<24);
  }
  // Soft drop shadow baked into the transparent margin, independent of panel colour.
  for(int y=4;y<height;++y)for(int x=3;x<width-1;++x){
   auto& pixel=art.pixels[size_t(y*width+x)];if(pixel)continue;
   int opacity=0;
   for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
    const auto above=art.pixels[size_t((y-3+dy)*width+x-2+dx)];
    if(above&0xffffffu)opacity+=int(above>>24);
   }
   pixel=std::uint32_t(opacity/16)<<24;
  }
  composite(art);
 };
 // Something to use up: its own model, stood up and lit from the left like everything else on the shelf.
 auto goodsPicture=[&](int model,int ix,int iy,int width,int height){
  const auto& mesh=m_facilityMeshes[size_t(model)];if(width<12||height<12||mesh.triangles.empty())return;
  const auto mid=(mesh.minimum+mesh.maximum)*.5f,size=mesh.maximum-mesh.minimum;const float turn=.5f,c=std::cos(turn),s=std::sin(turn),wide=size.x*c+size.z*s;
  constexpr int SS=2;const int iw=width*SS,ih=height*SS;const float scale=std::min((iw-6*SS)/std::max(.001f,wide),(ih-4*SS)/std::max(.001f,size.y+size.z*.25f));
  std::vector<float> depth(size_t(iw*ih),1e9f);std::vector<std::uint32_t> colour(size_t(iw*ih));
  for(const auto& t:mesh.triangles){Point3 p[3];for(int k=0;k<3;++k){const auto q=t.v[k].p-mid;const float x=q.x*c+q.z*s,z=q.z*c-q.x*s;p[k]={iw*.5f+x*scale,ih*.5f-(q.y-z*.22f)*scale,z*scale};}
   const Point3 u=p[1]-p[0],v=p[2]-p[0];Point3 n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};const float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);if(len<1e-9f||std::fabs(n.z)<.001f*len)continue;n=n*((n.z>0?-1.f:1.f)/len);
   const float lit=.78f+.34f*std::max(0.f,-.45f*n.x-.6f*n.y-.66f*n.z);const Texture& skin=facilityTexture(model,t.part);
   const float det=(p[1].y-p[2].y)*(p[0].x-p[2].x)+(p[2].x-p[1].x)*(p[0].y-p[2].y);if(std::fabs(det)<.001f)continue;
   const int x0=std::max(0,int(std::min({p[0].x,p[1].x,p[2].x}))),x1=std::min(iw-1,int(std::max({p[0].x,p[1].x,p[2].x}))+1),y0=std::max(0,int(std::min({p[0].y,p[1].y,p[2].y}))),y1=std::min(ih-1,int(std::max({p[0].y,p[1].y,p[2].y}))+1);
   for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float a=((p[1].y-p[2].y)*(x+.5f-p[2].x)+(p[2].x-p[1].x)*(y+.5f-p[2].y))/det,b=((p[2].y-p[0].y)*(x+.5f-p[2].x)+(p[0].x-p[2].x)*(y+.5f-p[2].y))/det,g=1-a-b;
    if(a<0||b<0||g<0)continue;const float z=a*p[0].z+b*p[1].z+g*p[2].z;auto& d=depth[size_t(y*iw+x)];if(z>=d)continue;d=z;
    const auto k=sample(skin,a*t.v[0].u+b*t.v[1].u+g*t.v[2].u,a*t.v[0].v+b*t.v[1].v+g*t.v[2].v);auto ch=[&](int at){return std::min(255,int(float((k>>at)&255)*lit));};colour[size_t(y*iw+x)]=0xff000000u|unsigned(ch(16)<<16|ch(8)<<8|ch(0));}}
  for(int y=0;y<height;++y)for(int x=0;x<width;++x){int r=0,g=0,b=0,n=0;for(int j=0;j<SS;++j)for(int i=0;i<SS;++i)if(const auto q=colour[size_t((y*SS+j)*iw+x*SS+i)]){r+=(q>>16)&255;g+=(q>>8)&255;b+=q&255;++n;}
   if(n)blend(ix+x,iy+y,rgb(r/n,g/n,b/n),float(n)/(SS*SS));}
 };
 // No picture for this gun yet? Write its name in the box and get on with your life.
 auto picture=[&](const Game::InvItem&it,int x,int y,int w,int h){
  if(it.weapon){const auto id=WeaponId(it.key-1000);switch(id){
   case WeaponId::Shotgun:icon(m_weaponMesh,m_weaponTexture,x,y,w,h,true,id);break;
   case WeaponId::Sniper:icon(m_sniperMesh,m_sniperTexture,x,y,w,h,true,id);break;
   case WeaponId::Handgun:icon(m_handgunMesh,m_handgunTexture,x,y,w,h,true,id);break;
   case WeaponId::MachinePistol:icon(m_macMesh,m_macTexture,x,y,w,h,true,id);break;
   default:break;}return;}
  if(it.key>=2000){switch(WeaponId(it.key-2000)){
   case WeaponId::Shotgun:icon(m_shellsMesh,m_shellsTexture,x,y,w,h,false);break;
   case WeaponId::MachinePistol:icon(m_macAmmoMesh,m_macAmmoTexture,x,y,w,h,false);break;
   default:icon(m_nineMesh,m_nineTexture,x,y,w,h,false);break;}return;}
  if(it.key==2)icon(m_medkitMesh,m_medkitTexture,x,y,w,h,true);
  if(it.look>=0)goodsPicture(it.look,x,y,w,h);
 };
 // The pack, to the study (the interface study's locker, which MJ called almost perfect: a physical case, never a
 // hologram). The case, its panels and keys are the study's own pixels (p_base); the mounts, cargo boxes, badge and
 // DRAW plate are its pictures put where Game::Inv says; the rest is set in its type at its measured boxes.
 (void)paper;(void)amber;(void)red;(void)muted;(void)slate;(void)steel;
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Mono=9,Bold=6,Tahoma=7,TahomaBold=8,Impact=2;
 const auto cream=rgb(224,217,191),sand=rgb(195,187,163),ice=rgb(174,201,172),label=rgb(219,208,181);
 const auto items=game.inventoryItems();const int chosen=std::clamp(game.inventoryCursor(),0,std::max(0,int(items.size())-1));
 auto up=[](std::string s){for(auto&c:s)c=char(std::toupper((unsigned char)c));return s;};
 uiBake(Bake_p_base);
 float weight=0;int used=0;for(const auto&it:items){weight+=it.weight;if(it.cell>=0)used+=it.w*it.h;}
 char b[96];
 uiBake(Bake_p_weight);std::snprintf(b,sizeof b,"%.2f KG",weight);uiTextIn(1192,61,32,b,rgb(223,216,189),Mono,22);
 uiKeylink(I::CloseX,I::CloseY+1,game.padPrompt("I").c_str(),"Close",16);
 // The wearer's tag: the badge, name, job, health, heartbeat, ten cells.
 {const int c=std::clamp(game.settings().character,0,3);uiBake(Bake_p_badge0+c);
  const char* who=c==3?"KIT":c==2?"LEON":c==1?"THE LIMITATOR":"CLAIRE";const char* job=c==0?"PRIVATE SECURITY":c==1?"CLEANUP FORCE":"MULTIPLAYER";   // the study's crew list
  uiTextIn(300,185,33,who,rgb(7,8,7),Impact,32,.6f,1);uiTextIn(298,182,33,who,cream,Impact,32,1,1);uiTextIn(298,224,21,job,sand,Mono,17,1,1);
  const int hp=std::clamp(int(game.player().health),0,100);const auto tone=hp<30?rgb(255,86,69):ice;
  fill(306,272,6,20,tone,1);fill(299,279,20,6,tone,1);
  std::snprintf(b,sizeof b,"%d",hp);const int hw=uiTextIn(327,263,38,b,tone,Mono,31);uiTextIn(327+hw+8,272,20,"/ 100",sand,Mono,17);
  uiEkg(423,267,90,29,tone,.95f,game.elapsed(),float(hp));
  for(int i=0;i<10;++i)fill(297+int(i*17.6f),310,14,6,hp>i*10?rgb(174,194,161):rgb(193,210,205),hp>i*10?1.f:.28f);}
 // The mounts: what is on each, whether it is in the hand, its rounds.
 auto rounds=[&](const Game::InvItem& it){
  const auto& pool=game.player().pool(WeaponId(it.key-1000));
  std::snprintf(b,sizeof b,"%d LOADED   %d RES",pool.loaded,pool.reserve());
  return std::string(b);
 };
 for(int s=0;s<I::Slots;++s){const auto r=Game::inventorySlotRect(s);const Game::InvItem* on=nullptr;int index=-1;
  for(int i=0;i<int(items.size());++i)if(items[size_t(i)].slot==s){on=&items[size_t(i)];index=i;}
  const bool lit=index==chosen&&on;uiBakeAt(lit?Bake_p_mount_s:Bake_p_mount,r.x-8,r.y-(lit?9:8));
  uiTextIn(r.x+21,r.y+17,20,s<I::LargeSlots?"LONG GUN":"SIDEARM",label,Mono,17,1,1);
  if(!on){uiTextRight(r.x+393,r.y+17,20,"EMPTY",sand,Mono,17,.7f,1);continue;}
  uiTextRight(r.x+393,r.y+17,20,on->held?"IN HAND":"HOLSTERED",ice,Mono,17,1,1);
  picture(*on,r.x+19,r.y+33,375,123);
  uiTextIn(r.x+20,r.y+156,23,up(on->name).c_str(),cream,Mono,19,1,1);uiTextRight(r.x+393,r.y+156,23,rounds(*on).c_str(),ice,Mono,16,1,1);}
 // The backpack: lamps a cell in four, the count, then what rides in it.
 {const int lamps=I::Cols*I::Rows/4,lit=(used+3)/4;for(int i=0;i<lamps;++i)fill(819+i*8,177,6,9,i<lit?rgb(233,177,92):rgb(58,52,39),1);
  std::snprintf(b,sizeof b,"%d / %d",used,I::Cols*I::Rows);uiTextRight(1012,165,22,b,sand,Mono,17,1,1);}
 for(int i=0;i<int(items.size());++i){const auto&it=items[size_t(i)];if(it.slot>=0||it.cell<0)continue;const auto r=Game::inventoryRect(it);const bool on=i==chosen;
  const int kind=it.w>=5?Bake_p_cargo52:it.w>=2?Bake_p_cargo22:Bake_p_cargo11;
  if(it.w==it.h||it.w>=5)uiBakeAt(kind+(on?1:0),r.x-5,r.y-5,1,r.w+10,r.h+10);
  else{fill(r.x,r.y,r.w,r.h,on?rgb(131,99,59):rgb(90,85,70),1);frame(r.x,r.y,r.w,r.h,on?rgb(228,179,97):rgb(118,106,80),1);}
  if(it.key>=2000)picture(it,r.x+3,r.y+13,r.w-6,r.h-17);
  else picture(it,r.x+5,r.y+5,r.w-10,r.h-10);
  if(!it.weapon&&(it.key==100||(it.key==101&&it.look<0)))uiTextIn(r.x+6,r.y,r.h,up(it.name).substr(0,size_t(r.w/10)).c_str(),cream,Mono,15);
  if(it.key>=2000){
   // The pack counts every round carried. Keep label and count on separate lines even when
   // everything is loaded and the HUD quite correctly says zero reserve.
   fill(r.x+2,r.y+2,r.w-4,14,rgb(18,16,12),.92f);
   uiTextIn(r.x+(r.w-uiTextWidth("TOTAL",Bold,12,1))/2,r.y+2,14,"TOTAL",sand,Bold,12,1,1);
   const auto n=std::to_string(it.count);
   const int nw=uiTextWidth(n.c_str(),Mono,17)+6;
   fill(r.x+r.w-2-nw,r.y+r.h-20,nw,18,rgb(18,16,12),.98f);
   uiTextRight(r.x+r.w-5,r.y+r.h-20,18,n.c_str(),cream,Mono,17);
  }else if(it.weapon||it.count>1){
   const auto n=it.weapon?std::to_string(game.player().pool(WeaponId(it.key-1000)).loaded)+" LOADED":std::to_string(it.count);
   const int nw=uiTextWidth(n.c_str(),Mono,15)+8;
   fill(r.x+r.w-3-nw,r.y+r.h-23,nw,20,rgb(18,16,12),1);uiTextIn(r.x+r.w+1-nw,r.y+r.h-23,20,n.c_str(),cream,Mono,15);
  }
 }
 // What is chosen: its kind and weight, its picture on the bench, its name, what it is, what it holds.
 if(!items.empty()){const auto&it=items[size_t(chosen)];
  uiTextIn(1081,166,21,it.weapon?"WEAPON":it.key>=2000?"AMMUNITION":"ITEM",cream,Bold,17,1,1);
  std::snprintf(b,sizeof b,"%.2f KG",it.weight);uiTextRight(1475,163,21,b,sand,Mono,17,1,1);
  picture(it,1106,212,343,173);
  std::string name=up(it.name);while(name.size()>4&&uiTextWidth(name.c_str(),Impact,42,1)>395)name=name.substr(0,name.size()-4)+"...";
  uiTextIn(1083,424,43,name.c_str(),rgb(7,8,7),Impact,42,.6f,1);uiTextIn(1081,421,43,name.c_str(),rgb(221,220,209),Impact,42,1,1);
  const bool hasRounds=it.weapon||it.key>=2000;
  const WeaponId gun=hasRounds?WeaponId(it.key-(it.weapon?1000:2000)):WeaponId::Fists;
  if(hasRounds){
   const auto& pool=game.player().pool(gun);
   std::snprintf(b,sizeof b,"%s   /   %d TOTAL",up(playerWeaponDef(gun).cycle.caliber).c_str(),pool.total);
  }else std::snprintf(b,sizeof b,"%d CARRIED",it.count);
  uiTextIn(1081,472,21,b,rgb(239,184,110),Mono,17,1,1);
  // The blurb, wrapped to the panel at the study's 19 px Tahoma.
  {std::vector<std::string> lines;std::string line,word;std::string text=it.text+' ';
   for(char ch:text){if(ch!=' '){word+=ch;continue;}const std::string next=line.empty()?word:line+' '+word;if(uiTextWidth(next.c_str(),Tahoma,19)>395&&!line.empty()){lines.push_back(line);line=word;}else line=next;word.clear();}
   if(!line.empty())lines.push_back(line);if(lines.size()>3){lines.resize(3);lines.back()+="...";}
   for(size_t i=0;i<lines.size();++i)uiTextIn(1081,509+int(i)*24,24,lines[i].c_str(),cream,Tahoma,19);}
  if(hasRounds){const auto& pool=game.player().pool(gun);const int cap=std::max(1,playerWeaponDef(gun).cycle.tubeCapacity);
   fill(1081,579,395,1,rgb(168,183,172),.26f);fill(1081,619,395,1,rgb(168,183,172),.26f);
   uiTextIn(1081,590,19,"LOADED",cream,Mono,15,1,1);const int shown=std::min(cap,16);for(int i=0;i<shown;++i)fill(1262+int(i*10.2f),602,8,6,i*cap/shown<pool.loaded?rgb(174,194,161):rgb(193,210,205),i*cap/shown<pool.loaded?1.f:.28f);
   std::snprintf(b,sizeof b,"%d / %d",pool.loaded,cap);uiTextRight(1476,590,19,b,cream,Mono,15,1,1);
   uiTextIn(1081,631,19,"RESERVE",cream,Mono,15,1,1);std::snprintf(b,sizeof b,"%d ROUNDS",pool.reserve());uiTextRight(1476,631,19,b,cream,Mono,15,1,1);}
  const bool usable=it.weapon||it.key==2||!it.verb.empty();
  uiBake(Bake_p_solid,0,0,usable?1.f:.35f);
  const std::string verb=it.weapon?(it.held?"PUT AWAY":"DRAW"):!it.verb.empty()?up(it.verb):it.key==2?"USE  +35":it.key==101?"FOR OTHERS":"NO USE";
  uiTextIn(I::UseX+23,I::UseY,I::ButtonH,verb.c_str(),rgb(19,17,14),TahomaBold,20,usable?1.f:.5f,2);
  if(usable)uiArrow(1238,716,rgb(19,17,14));
  if(it.weapon&&it.slot>=0)uiTextIn(I::StowX+14,I::UseY+2,I::ButtonH,"STOW",rgb(221,220,209),Bold,17,1,1);
  else if(game.canGive(it))uiTextIn(I::StowX+15,I::UseY+2,I::ButtonH,"GIVE",rgb(221,220,209),Bold,17,1,1);}
 // Where you are, at the foot of the case.
 {const auto& p=game.player();const char* zone=game.world().zoneName(p.pos,p.z);
  std::string place=zone?zone:game.world().custom()?game.world().customMapName():!game.world().campaign()?"ASHFALL":CampaignMapNames[game.level()];
  uiTextRight(1494,813,23,up(place).c_str(),rgb(198,190,167),Mono,17,1,1);}
 // A drag, over everything (field.js): where it came from fades to a third, the grid shows where it would land in
 // green or red, a slot of its size lights in brass, and the thing itself rides under the pointer.
 if(const auto drag=game.inventoryDrag();drag.item>=0&&drag.item<int(items.size())){
  const auto& it=items[size_t(drag.item)];
  const auto from=it.slot>=0?Game::inventorySlotRect(it.slot):Game::inventoryRect(it);
  fill(from.x,from.y,from.w,from.h,rgb(24,24,20),.62f);
  if(drag.slot>=0){const auto r=Game::inventorySlotRect(drag.slot);fill(r.x,r.y,r.w,r.h,rgb(130,90,40),.42f);frame(r.x,r.y,r.w,r.h,rgb(251,186,95),1);}
  else if(drag.cellX>=0)fill(I::GridX+drag.cellX*I::Cell,I::GridY+drag.cellY*I::Cell,it.w*I::Cell,it.h*I::Cell,drag.fits?rgb(84,236,198):rgb(251,60,42),drag.fits?.29f:.36f);
  picture(it,drag.x-drag.grabX,drag.y-drag.grabY,it.w*I::Cell,it.h*I::Cell);}
}
void SoftwareRenderer::drawConsole(const Game& game){
 // The study's console box, bottom left, grown to hold the last few lines of the log over its field.
 const auto saved=beginStudy();struct Back{SoftwareRenderer&r;StudySaved s;~Back(){r.endStudy(s);}} back{*this,saved};
 constexpr int Mono=9,Bold=6;
 auto&log=game.consoleLog();const size_t shown=std::min<size_t>(log.size(),7),first=log.size()-shown;
 const int h=31+20+16+int(shown)*22+12+49+15+28+27,x=70,w=780,y=815-h;
 uiNine(Bake_s_chat,x-12,y-12,w+24,h+24,16);
 uiTextIn(98,y+31,20,"CONSOLE",rgb(232,174,92),Bold,17,1,3);uiTextRight(822,y+31,20,"DEPTHWORKS / RAWMETAL",rgb(184,181,164),Mono,15,1,2);
 int ly=y+31+20+16;for(size_t i=first;i<log.size();++i,ly+=22){std::string l=log[i].substr(0,160);while(l.size()>4&&uiTextWidth(l.c_str(),Mono,15)>724)l.resize(l.size()-1);uiTextIn(98,ly,22,l.c_str(),rgb(195,201,198),Mono,15);}
 const int fy=ly+12;uiBakeAt(Bake_s_field,96,fy-2,1,728,53);
 const std::string typed="> "+game.consoleLine()+(int(game.elapsed()*2)&1?"_":" ");uiTextIn(112,fy,49,typed.c_str(),rgb(245,233,200),Mono,17);
 const int k=uiKeylink(98,fy+64,"ENTER","Run");uiKeylink(98+k+14,fy+64,"ESC","Close");
}
// The plants' springs for this frame: the bodies lying among them push too.
// The pools close the eye, nearest first, for the shaders: what each takes out of the light and gives back.
// Six bits each way, an eighth of a metre a second a step; scene.frag waterRun undoes it.
static float flowCode(const WaterVolume& v){auto bits=[](float f){return float(std::clamp(int(std::lround(f*8))+32,0,63));};return bits(std::cos(v.heading)*v.current)+64*bits(std::sin(v.heading)*v.current);}
void SoftwareRenderer::sendWater(const Game& game){
 std::vector<std::pair<float,std::array<float,16>>> close;const Vec2 origin=game.chunkOffset(game.level());const Vec2 eye=m_view.pos+origin;const float eyeZ=m_view.z+m_view.eye;
 for(int level=0;level<game.chunkCount();++level){if(!game.chunkResident(level))continue;const auto&w=game.chunkWorld(level);if(w.waterVolumes().empty())continue;
  const Vec2 o=game.chunkOffset(level);const float bank=w.layers().empty()?0.f:w.layers().front().elevation;
  for(const auto&v:w.waterVolumes()){if(waterFilm(v,bank))continue;
   const float dx=std::max({v.x1+o.x-eye.x,eye.x-v.x2-o.x,0.f}),dy=std::max({v.y1+o.y-eye.y,eye.y-v.y2-o.y,0.f}),away=dx*dx+dy*dy;if(away>80*80)continue;
   // Coolant is teal, a ditch is the colour of a ditch. The colour is what survives: the rest of the light goes first.
   auto part=[&](int shift,float clear,float foul){return v.colour>=0?std::pow(float(v.colour>>shift&255)/255.f,2.2f):clear+(foul-clear)*std::sqrt(v.murk);};
   const float c[3]={part(16,.20f,.13f),part(8,.62f,.15f),part(0,.70f,.10f)};const float mean=std::max(.05f,1-(c[0]+c[1]+c[2])/3),dull=.25f+.6f*v.murk;
   std::array<float,16> r{v.x1+o.x,v.y1+o.y,v.x2+o.x,v.y2+o.y,v.surface,v.bed,v.waves,v.foam+4*flowCode(v)+(v.tank?16384.f:0.f)};
   const float sight=v.sight(),glow=.115f*(1+.9f*v.murk);
   for(int k=0;k<3;++k){r[size_t(8+k)]=3.f/sight*(dull+(1-dull)*(1-c[k])/mean);r[size_t(12+k)]=c[k]*glow;}
   r[11]=sight;r[15]=v.murk;close.push_back({away,r});}}
 std::stable_sort(close.begin(),close.end(),[](const auto&a,const auto&b){return a.first<b.first;});
 float over=-1000;int in=-1;std::vector<std::array<float,16>> rows;for(const auto&n:close){if(rows.size()>=size_t(GpuRenderer::MaxBasins))break;
  if(in<0&&n.first<=0&&n.second[4]>eyeZ&&(n.second[7]<16384.f||n.second[5]<eyeZ)){in=int(rows.size());over=n.second[4]-eyeZ;}rows.push_back(n.second);}
 // The dry rooms among them: post.frag takes them out of the water between the eye and what it sees, which is what makes a
 // window in one look out at the sea. The whole room counts, and what is over the water in one that is filling.
 std::vector<std::pair<float,std::array<float,8>>> dry;if(in>=0||!rows.empty())for(int level=0;level<game.chunkCount();++level){if(!game.chunkResident(level))continue;const auto&w=game.chunkWorld(level);const Vec2 o=game.chunkOffset(level);
  for(const auto& r:w.dryRooms()){if(r.gone())continue;const float dx=std::max({r.x1+o.x-eye.x,eye.x-r.x2-o.x,0.f}),dy=std::max({r.y1+o.y-eye.y,eye.y-r.y2-o.y,0.f}),dz=std::max({r.bottom-eyeZ,eyeZ-r.top,0.f});
   dry.push_back({dx*dx+dy*dy+dz*dz,{r.x1+o.x,r.y1+o.y,r.x2+o.x,r.y2+o.y,r.level(),r.top,r.ripples,float(level*1024+int(&r-w.dryRooms().data()))}});}}
 std::stable_sort(dry.begin(),dry.end(),[](const auto&a,const auto&b){return a.first<b.first;});if(dry.size()>size_t(GpuRenderer::MaxDry))dry.resize(size_t(GpuRenderer::MaxDry));
 std::vector<std::array<float,8>> boxes;for(const auto& d:dry)boxes.push_back(d.second);
 // And where the sea looks in (SeaWindows.h). Worked out when something changes, not every frame: it is a lot of asking about.
 std::vector<std::pair<float,std::array<float,8>>> lit;
 for(size_t b=0;b<boxes.size();++b){const int id=int(boxes[b][7]),level=id/1024,room=id%1024;boxes[b][7]=0;const auto& w=game.chunkWorld(level);
  std::uint64_t key=1469598103934665603ull;auto mix=[&](std::uint64_t v){key^=v;key*=1099511628211ull;};mix(w.definitionIdentity().serial);
  for(const auto& r:w.dryRooms())mix(r.gone()?3:r.fill>0?std::uint64_t(16+r.fill*200):1);for(const auto i:w.brokenBreakables())mix(std::uint64_t(i)+77);
  auto& known=m_seaWindows[level];if(known.first!=key){known.first=key;known.second=seaWindows(w);}
  const Vec2 o=game.chunkOffset(level);for(const auto& s:known.second)if(s.room==room){const Vec2 to=Vec2{s.cx(),s.cy()}+o-eye;lit.push_back({lengthSq(to),{s.x1+o.x,s.y1+o.y,s.x2+o.x,s.y2+o.y,s.z1,s.z2,float(s.way+8*int(b)),s.depth}});}}
 std::stable_sort(lit.begin(),lit.end(),[](const auto&a,const auto&b){return a.first<b.first;});if(lit.size()>size_t(GpuRenderer::MaxSeaWindows))lit.resize(size_t(GpuRenderer::MaxSeaWindows));
 std::vector<std::array<float,8>> windows;for(const auto& l:lit)windows.push_back(l.second);
 m_gpu->setWater(rows,over,in,boxes,windows);
 const auto& waves=game.waterField();static thread_local std::vector<std::int16_t> texels;
 if(waves.awake()&&!rows.empty()){if(m_waveSerial!=waves.serial()||texels.empty()){texels.resize(size_t(WaterField::N)*WaterField::N*4);waves.pack(texels.data());m_waveSerial=waves.serial();}
  m_gpu->setWaves(texels.data(),waves.serial(),WaterField::N,WaterField::Cell,waves.x0(),waves.y0());}
 else m_gpu->setWaves(nullptr,0,WaterField::N,WaterField::Cell,0,0);
}
void SoftwareRenderer::forgetScene(){m_lightingGame=0;m_cullStats.clear();m_plants.forget();for(auto& r:m_lampRests)r.clear();if(m_gpu)m_gpu->forgetLivePaint();}
void SoftwareRenderer::setLivePainting(bool on){m_livePainting=on;m_plants.setLive(on);if(m_gpu)m_gpu->setLivePaint(on);}
bool SoftwareRenderer::livePaintingMoving()const{return m_plants.sprouting()||(m_gpu&&m_gpu->livePaintMoving());}
void SoftwareRenderer::updatePlants(const Game& game){
 std::vector<PlantBones::Pusher> bodies;
 for(auto&[slot,corpse]:m_corpses){if(!corpse.carcass.built()||corpse.seen<game.elapsed()-.5f)continue;const Point3 c=corpse.carcass.centre();bodies.push_back({game.level(),{c.x,c.y,c.z-.25f},std::min(.6f,corpse.carcass.radius()*.45f),.45f,{}});}
 for(auto&[key,remains]:m_remains){if(!remains.carcass.built())continue;const Point3 c=remains.carcass.centre();bodies.push_back({int(key>>32),{c.x,c.y,c.z-.25f},std::min(.8f,remains.carcass.radius()*.45f),.5f,{}});}
 m_plants.update(game,bodies,game.elapsed());}
#include "MapDiagnostics.inc"

// A baked map leaves a quarter of a million remembered light samples behind it, each its own little allocation. Freed on the
// main thread that was thirty milliseconds, on the frame you came through the door. Somebody else can take the bins out.
void SoftwareRenderer::dropLighting(int level,bool lightOnly){
 auto& light=m_chunkLighting[size_t(level)];auto& normal=m_chunkNormalLighting[size_t(level)];auto& sight=m_chunkSight[size_t(level)];
 if(lightOnly?light.size()<20000:light.size()+normal.size()+sight.size()<20000){light.clear();if(!lightOnly){normal.clear();sight.clear();}return;}
 auto old=std::make_shared<std::tuple<std::decay_t<decltype(light)>,std::decay_t<decltype(normal)>,std::decay_t<decltype(sight)>>>();std::get<0>(*old)=std::move(light);light={};
 if(!lightOnly){std::get<1>(*old)=std::move(normal);std::get<2>(*old)=std::move(sight);normal={};sight={};}
 std::erase_if(m_rubbish,[](const std::future<void>& f){return f.wait_for(std::chrono::seconds(0))==std::future_status::ready;});
 m_rubbish.push_back(std::async(std::launch::async,[old=std::move(old)]()mutable{old.reset();}));
}
// The Builder's outlines. What the room hides of one is drawn faint: a box you can see all of from every side is a tangle,
// and nobody could tell which end of it was at the front.
void SoftwareRenderer::drawEditorGuides(const Game& game){
 const auto& eye=game.player();const auto& world=game.world();
 const EditorLens lens{eye.pos.x,eye.pos.y,eye.z+eye.eye,eye.angle,eye.pitch/140.f,Projection{float(m_height)/float(m_width)}.focal(float(m_width)),float(m_width),float(m_height),m_editorAspect};
 // The canvas is stretched over the pane, so a round dot on it is not one on the glass.
 const float squash=std::clamp((float(m_height)/float(m_width))/std::max(.05f,m_editorAspect),.4f,2.5f);
 const int wide=squash<1?std::max(1,int(std::lround(2/squash))):2,tall=squash>1?std::max(1,int(std::lround(2*squash))):2;
 const bool look=m_editorGuides.size()<=160;   // a ray per bit of line; a whole campaign of rooms does not get them
 const auto shade=[](std::uint32_t c,float k){return 0xff000000u|(std::uint32_t(((c>>16)&255)*k)<<16)|(std::uint32_t(((c>>8)&255)*k)<<8)|std::uint32_t((c&255)*k);};
 struct Bit{int x0,y0,x1,y1;std::uint32_t color;bool seen;};std::vector<Bit> bits;struct Knob{int x,y;std::uint32_t color;};std::vector<Knob> knobs;
 for(const auto& guide:m_editorGuides){
  float ax=guide.ax,ay=guide.ay,az=guide.az,bx=guide.bx,by=guide.by,bz=guide.bz;
  const float da=lens.depth(ax,ay,az),db=lens.depth(bx,by,bz);if(da<.04f&&db<.04f)continue;const bool clippedA=da<.04f,clippedB=db<.04f;
  if(clippedA){const float t=(.04f-da)/(db-da);ax+=(bx-ax)*t;ay+=(by-ay)*t;az+=(bz-az)*t;}
  if(clippedB){const float t=(.04f-db)/(da-db);bx+=(ax-bx)*t;by+=(ay-by)*t;bz+=(az-bz)*t;}
  float x0,y0,x1,y1;if(!lens.project(ax,ay,az,x0,y0)||!lens.project(bx,by,bz,x1,y1))continue;
  const std::uint32_t color=guide.kind==1?0xffffc66du:guide.kind==2?0xff78dfefu:guide.kind==4?0xff67cfe4u:0xffa2d5adu;
  const float metres=std::sqrt((bx-ax)*(bx-ax)+(by-ay)*(by-ay)+(bz-az)*(bz-az));const int parts=look?std::clamp(int(metres/.2f)+1,2,40):1;
  float lx=x0,ly=y0;
  for(int i=1;i<=parts;++i){const float t=float(i)/parts,m=(float(i)-.5f)/parts;float sx,sy;if(!lens.project(ax+(bx-ax)*t,ay+(by-ay)*t,az+(bz-az)*t,sx,sy))continue;
   // A little toward the eye, or every line lying on a floor is hidden by the floor it lies on.
   const Vec2 at{ax+(bx-ax)*m,ay+(by-ay)*m};const float h=az+(bz-az)*m;const float k=1-std::min(.5f,.08f/std::max(.1f,lens.depth(at.x,at.y,h)));
   const bool seen=!look||world.rayClear({lens.x,lens.y},lens.z,{lens.x+(at.x-lens.x)*k,lens.y+(at.y-lens.y)*k},lens.z+(h-lens.z)*k);
   if(std::max(std::fabs(lx),std::fabs(sx))<60000&&std::max(std::fabs(ly),std::fabs(sy))<60000)bits.push_back({int(std::lround(lx)),int(std::lround(ly)),int(std::lround(sx)),int(std::lround(sy)),color,seen});lx=sx;ly=sy;}
  if(guide.kind>=1&&guide.kind<=3){if(!clippedA)knobs.push_back({int(x0),int(y0),color});if(!clippedB)knobs.push_back({int(x1),int(y1),color});}}
 const auto stroke=[&](const Bit& b,int w,int h,std::uint32_t c,int dash){const int dx=b.x1-b.x0,dy=b.y1-b.y0,steps=std::min(4096,std::max({1,std::abs(dx),std::abs(dy)}));
  for(int s=0;s<=steps;++s){if(dash&&((b.x0+b.y0+s)/dash&1))continue;const int x=b.x0+int(std::lround(float(dx)*s/steps)),y=b.y0+int(std::lround(float(dy)*s/steps));if(x>=0&&x<m_width&&y>=0&&y<m_height)rect(x-w/2,y-h/2,w,h,c);}};
 for(const auto& b:bits)if(!b.seen)stroke(b,std::max(1,wide/2),std::max(1,tall/2),shade(b.color,.55f),4);
 for(const auto& b:bits)if(b.seen)stroke(b,wide+2,tall+2,0xff101a20u,0);
 for(const auto& b:bits)if(b.seen)stroke(b,wide,tall,b.color,0);
 for(const auto& k:knobs)if(k.x>=0&&k.x<m_width&&k.y>=0&&k.y<m_height){const int w=wide*3+1,h=tall*3+1;rect(k.x-w/2-2,k.y-h/2-2,w+4,h+4,0xff182428u);rect(k.x-w/2,k.y-h/2,w,h,k.color);}
}
void SoftwareRenderer::loseHardware(const char* why,const Game& game){
 m_gpu.reset();m_gpuName="Software fallback: "+std::string(why);std::ofstream("RawMetal-renderer.txt")<<m_gpuName<<'\n';
 // Mid-session fallbacks are rare and look like a sudden quality drop; keep an appended record for diagnosis.
 std::ofstream("RawMetal-renderer-events.txt",std::ios::app)<<"Vulkan frame failed, falling back to software: "<<why<<" (map "<<game.level()<<" at "<<game.player().pos.x<<','<<game.player().pos.y<<")\n";
 if(++m_gpuLosses<=3)m_gpuAsk=std::chrono::steady_clock::now()+std::chrono::seconds(m_gpuLosses*m_gpuLosses);}
void SoftwareRenderer::askHardwareAgain(){
 if(m_gpu||m_gpuLosses<1||m_gpuLosses>3||std::chrono::steady_clock::now()<m_gpuAsk)return;
 m_stages.clear();m_stageCells.clear();
 if(enableHardware(m_gpuWindow))std::ofstream("RawMetal-renderer-events.txt",std::ios::app)<<"Vulkan is back\n";
 else if(++m_gpuLosses<=3)m_gpuAsk=std::chrono::steady_clock::now()+std::chrono::seconds(m_gpuLosses*m_gpuLosses);}
void SoftwareRenderer::render(const Game& game){
 askHardwareAgain();
 // The sniper rifle's scope narrows the lens while it is at the eye; the game's own lens comes back after the frame.
 struct LensRestore{float was=Projection::horizontal;~LensRestore(){Projection::horizontal=was;}} lensRestore;
 if(!m_vrRendering&&game.scopeBlend()>0){const float k=game.scopeBlend();Projection::horizontal=Projection::gameHorizontal*(1.f+(kSniperZoom-1.f)*k*k*(3.f-2.f*k));}
 if(!m_vrRendering&&game.cameraAway())Projection::horizontal=Projection::gameHorizontal*game.lensZoom();
 // An inspection frame on Vulkan (a test, a shot) is drawn once the light it is drawn with has
 // settled: lamp shadows that were still being drawn, reflection probes not yet captured and probe
 // bakes taken in during a frame change the next one, so it is drawn again until a frame changes
 // none of them (a few at most). Play is never held up: each catches up over its own frames.
 if(m_environmentInspection&&m_gpu&&!m_settlingFrame&&!m_vrRendering){m_settlingFrame=true;
  try{for(int pass=0;pass<60;++pass){const auto faces=m_gpu->shadowFacesDrawn(),captures=m_gpu->reflectionCaptures(),bakes=m_probeBakesTaken;
    // Three lamps a frame is for play. A map with 200 of them used up all sixty passes and had its picture taken before the reflections went in.
    m_gpu->drawAllShadowsNext();render(game);
    if(!m_gpu||(faces==m_gpu->shadowFacesDrawn()&&captures==m_gpu->reflectionCaptures()&&bakes==m_probeBakesTaken&&!m_gpu->shadowsPending()&&!m_gpu->reflectionsPending()))break;}}
  catch(...){m_settlingFrame=false;throw;}
  m_settlingFrame=false;return;}
 auto start=std::chrono::steady_clock::now();auto afterSubmission=start;bool finishing=false;m_view=game.view();if(m_vrScripted&&m_vrViewSet)m_view=m_vrView;
 m_bodyOutside=false;
 // A lens position the camera may take: in sight of her head and with room
 // round it (a .4 m box clear of walls, pillars, props and doors).
 auto clearLens=[&](Point3 from,Point3 p){const auto&w=game.world();if(p.x<.25f||p.y<.25f||p.x>23.75f||p.y>23.75f||!w.rayClear({from.x,from.y},from.z,{p.x,p.y},p.z))return false;
  for(float x:{-.2f,.2f})for(float y:{-.2f,.2f})if(!w.fits(p.x+x,p.y+y,p.z-.2f,.4f))return false;return true;};
 if(m_bodyOrbit>0){const float bearing=m_view.angle+m_bodyOrbitYaw;const Vec2 from=m_view.pos;float reach=m_bodyOrbit;
  for(float r=.4f;r<=m_bodyOrbit;r+=.1f){Vec2 q=from+Vec2{std::cos(bearing),std::sin(bearing)}*r;if(!clearLens({from.x,from.y,m_view.z+1.f},{q.x,q.y,m_view.z+1.f})){reach=std::max(.4f,r-.3f);break;}}
  m_view.pos+=Vec2{std::cos(bearing),std::sin(bearing)}*reach;m_view.angle=bearing+kPi;m_view.pitch=-14.f;m_view.eye=1.f;m_bodyOutside=true;}
 else if(game.cameraAway()&&!m_vrRendering)m_bodyOutside=true;
 else if(g_thirdPerson&&!m_vrRendering&&!m_environmentInspection&&!game.titleScreen()&&!game.inspectionCamera()&&game.hiddenLocker()<0&&!game.lockerViewLocked()){
  // Over the right shoulder: out to her shoulder first (.55 m aside, .12 m
  // up), then 1.75 m back along the look, each leg stopped short of anything
  // solid, and the lens kept .2 m clear of every surface so it never sits in
  // a wall. It snaps in when blocked and eases back out, so it does not pop.
  const float pitch=m_view.pitch/140.f,yaw=m_view.angle;
  const Point3 head{m_view.pos.x,m_view.pos.y,m_view.z+m_view.eye};
  const Point3 side{-std::sin(yaw),std::cos(yaw),0},look{std::cos(pitch)*std::cos(yaw),std::cos(pitch)*std::sin(yaw),std::sin(pitch)};
  auto leg=[&](Point3 from,Point3 step,int steps){float reach=1;for(int i=1;i<=steps;++i){float t=i/float(steps);if(!clearLens(from,from+step*t)){reach=std::max(0.f,(i-2)/float(steps));break;}}return reach;};
  // Aiming draws the lens in over the shoulder.
  const float aim=game.aimBlend(),distance=1.75f-.65f*aim;
  const Point3 sideStep=side*(.55f-.1f*aim)+Point3{0,0,.12f};const Point3 shoulder=head+sideStep*leg(head,sideStep,12);
  float back=distance*leg(shoulder,look*-distance,28);
  const Point3 up{-std::cos(yaw)*std::sin(pitch),-std::sin(yaw)*std::sin(pitch),std::cos(pitch)};
  for(int i=0;i<8&&back>0;++i){const Point3 lens=shoulder-look*back;bool clear=true;
   for(Point3 d:{side*.2f,side*-.2f,up*.2f,up*-.2f,look*-.2f})clear=clear&&clearLens(lens,lens+d);if(clear)break;back=std::max(0.f,back-.18f);}
  const float now=game.elapsed();if(m_tpTime<0||now<m_tpTime||now-m_tpTime>.5f)m_tpBack=back;
  else m_tpBack=back<m_tpBack?back:m_tpBack+(back-m_tpBack)*std::min(1.f,(now-m_tpTime)*6.f);
  m_tpTime=now;
  const Point3 lens=shoulder-look*m_tpBack;m_view.pos={lens.x,lens.y};m_view.z=lens.z-m_view.eye;m_bodyOutside=true;
 }
 m_cleanupReachError=m_cleanupFingerError=m_cleanupBarrelError=0;
 m_cleanupEdgeStretch=1;
 bool directPresentation=hardwarePresentsWindow();
 if(m_lightingGame!=game.renderSerial()||m_lightingWorld!=game.worldId()||m_lightingSession!=game.renderEpoch()){
  m_chunkLighting={};m_chunkNormalLighting={};m_chunkSight={};m_chunkLightCells={};m_chunkLightCounts={};m_chunkLightSourceKeys={};
  if(m_gpu)m_gpu->clearStaticCaches();
  m_aheadWorld.reset();m_aheadLevel=-1;m_aheadDone.clear();m_stages.clear();
  m_cullIndexes.clear();
  m_plants.clear();
  m_corpses.clear();m_corpseWarmCursor=0;m_grabView={};m_followed.clear();
  m_lightingGame=game.renderSerial();m_lightingWorld=game.worldId();m_lightingSession=game.renderEpoch();m_buildWarm=12;
  for(int level=0;level<Game::MaxChunks;++level)m_chunkStaticSeen[size_t(level)]=game.staticRevision(level);
 }
 // One map's content changed (a live edit in the campaign builder): its baked
 // light is stale and its geometry key (Scene3D) no longer matches, so that map
 // rebuilds; every other map keeps its buffers and its bakes.
 else for(int level=0;level<game.chunkCount()&&level<Game::MaxChunks;++level)if(m_chunkStaticSeen[size_t(level)]!=game.staticRevision(level)){
  m_chunkStaticSeen[size_t(level)]=game.staticRevision(level);dropLighting(level);
  m_chunkLightCells[size_t(level)].clear();m_chunkLightCounts[size_t(level)]=0;m_chunkLightSourceKeys[size_t(level)]=0;
 }
 int logicalWidth=m_width,logicalHeight=m_height;
 bool nativeTarget=directPresentation&&m_gpu&&(m_gpu->hasSurface()||m_gpu->vrActive());
 int fullWidth=logicalWidth,fullHeight=logicalHeight;
 if(nativeTarget){auto extent=m_gpu->surfaceExtent();m_width=std::max(1,int(extent.first*game.renderScale()));m_height=std::max(1,int(extent.second*game.renderScale()));}
 bool scaled=!nativeTarget&&game.renderScale()<1;
 if(scaled){m_width=std::max(1,int(fullWidth*game.renderScale()));m_height=std::max(1,int(fullHeight*game.renderScale()));m_scenePixels.resize(size_t(m_width*m_height));m_sceneZ.resize(size_t(m_width*m_height));m_pixels.swap(m_scenePixels);m_zbuffer.swap(m_sceneZ);}
 const int sceneWidth=m_width,sceneHeight=m_height;m_editorAspect=float(sceneHeight)/float(std::max(1,sceneWidth));   // the pane's shape, for the Builder's outlines
 m_renderedChunks.clear();m_buildSpentMs=m_buildWarm>0?(--m_buildWarm,-1e12):0; // a fresh scene bakes all at once for its first frames
 // Chunks drawn: within the full-detail range (48 m) as always; a longer view distance adds the chunks out to it
 // as far LODs (m_farChunk, Scene3D drawScene), lamps and per-pixel lighting stay with the near ones.
 const float viewReach=std::max(Game::fullDetailRange(),game.viewDistance()-22.f);
 auto chunkGap=[&](int level){auto here=game.chunkOffset(game.level())+m_view.pos,other=game.chunkOffset(level);
  float dx=std::max({other.x-here.x,0.f,here.x-other.x-24}),dy=std::max({other.y-here.y,0.f,here.y-other.y-24});return std::sqrt(dx*dx+dy*dy);};
 auto nearbyFull=[&](int level){if(level==game.level())return true;if(!game.chunkResident(level))return false;if(game.worldId()!=WorldId::Custom)return true;return chunkGap(level)<=Game::fullDetailRange();};
 // A chunk turns far past the range and near again 4 m inside it, so one on the line does not rebuild each frame.
 if(m_chunkFar.size()<size_t(Game::MaxChunks))m_chunkFar.assign(size_t(Game::MaxChunks),0);
 auto isFar=[&](int level){char& state=m_chunkFar[size_t(level)];const float gap=chunkGap(level);state=gap>Game::fullDetailRange()-(state?4.f:0.f);return state!=0;};
 auto nearby=[&](int level){if(level==game.level())return true;if(!game.chunkResident(level))return false;if(game.worldId()!=WorldId::Custom)return true;return chunkGap(level)<=viewReach;};
 warmChunks(game);
 struct CorpseBudgetRestore{bool& active;bool previous;~CorpseBudgetRestore(){active=previous;}} corpseBudgetRestore{m_corpseBudgetActive,m_corpseBudgetActive};
 m_corpseBudgetActive=!m_environmentInspection&&!game.titleScreen();
 if(!m_vrReuseScene){m_corpseWorkMs=0;m_corpseBuilds=0;m_corpseSteps=0;m_corpseWatched=0;if(++m_corpseFrame==0)++m_corpseFrame;}
 retireRisen(game);
 // Warm nearby dead bodies before they are on screen. Play draw uses the same budget.
 // Round-robin unsettled bodies only — skip already-asleep ones so slots are not wasted on the first few.
 // Covers map-laid tracks (B slots) and autonomous NPCs (A slots).
 if(!game.titleScreen()&&m_cleanupInspectionStage==0&&!m_vrReuseScene){
  const float now=game.elapsed();
  if(now+.001f<m_corpseClock){m_corpses.clear();m_corpseWarmCursor=0;}
  m_corpseClock=now;
  const Vec2 here=game.chunkOffset(game.level())+m_view.pos;
  constexpr float warmReach=24.f;
  struct WarmBody{int level,actor;std::uint64_t slot;const ActorTrack* track;ActorPose pose;};
  std::vector<WarmBody> bodies;
  auto candidate=[&](int level,const ActorTrack& track,const ActorPose& pose,int actor,std::uint64_t slot){
   if(level<0||level>=game.chunkCount()||!nearby(level)||!humanActorVisual(track.visual)||pose.clip!=4||track.platform||track.suspensionTop>pose.z)return;
   const Vec2 at=game.chunkOffset(level)+pose.position;if(std::hypot(at.x-here.x,at.y-here.y)>warmReach)return;
   bodies.push_back({level,actor,slot,&track,pose});};
  for(size_t i=0;i<game.npcActors().size();++i){const auto&npc=game.npcActors()[i];
   if(npc.level<0||npc.level>=game.chunkCount()||!nearby(npc.level)||!npc.definition||
      (npc.summon?size_t(0):npc.homeActor)>=npc.definition->actorTracks.size())continue;
   if(!game.autonomousActor(npc.track())||game.npcStowed(i)||!game.npcDeath(i).dead)continue;
   candidate(npc.level,npc.track(),npc.pose,int(i),0xA000000000000000ull|i);}
  for(int level=0;level<game.chunkCount();++level){if(!nearby(level))continue;const World& w=game.chunkWorld(level);
   for(size_t i=0;i<w.actorTracks().size();++i){const auto&track=w.actorTracks()[i];if(game.autonomousActor(track))continue;
    candidate(level,track,w.actorPose(i),-1,0xB000000000000000ull|(std::uint64_t(std::uint32_t(level))<<32)|i);}}
  // At most one brand-new body per frame (mesh+rig build is hundreds of ms); already-built
  // unsettled ones may take a short non-eager slice each, capped so a room cannot stall.
  // Campaign neighbours share a world XY band within warmReach while still resident from streaming;
  // spending the one build slot on them leaves the room you are entering on the authored clip.
  // Custom campaigns keep multi-chunk warm (real origins) but still prefer the map you stand on.
  if(!bodies.empty()){
   const bool localWaiting=std::any_of(bodies.begin(),bodies.end(),[&](const WarmBody& body){
    if(body.level!=game.level())return false;
    const auto existing=m_corpses.find(body.slot);
    return existing==m_corpses.end()||!existing->second.carcass.built();});
   const bool campaign=game.worldId()!=WorldId::Custom;
   m_corpseWarmCursor%=bodies.size();int warmedNew=0,warmedSlice=0;
   for(size_t examined=0;examined<bodies.size()&&(warmedNew<1||warmedSlice<3)&&(!m_corpseBudgetActive||(m_corpseWorkMs<CorpseBudgetMs&&m_corpseSteps<CorpseStepLimit));++examined){
    const auto&body=bodies[m_corpseWarmCursor];m_corpseWarmCursor=(m_corpseWarmCursor+1)%bodies.size();
    const auto existing=m_corpses.find(body.slot);
    const bool built=existing!=m_corpses.end()&&existing->second.carcass.built();
    if(built&&existing->second.carcass.asleep())continue;
    if(!built&&(warmedNew>=1||!corpseBuildAllowed()))continue;
    if(!built&&(campaign||localWaiting)&&body.level!=game.level())continue;
    if(built&&warmedSlice>=3)continue;
    if(!humanCorpse(game,game.chunkWorld(body.level),body.level,*body.track,body.pose,body.actor,body.slot,false))continue;
    if(built)++warmedSlice;else ++warmedNew;}
  }else m_corpseWarmCursor=0;}
 if(!game.titleScreen()&&!m_vrReuseScene)updateBodyGrab(game);
 // Both the scene and the viewmodel worker ask for the selected body.
 // Finish lazy character/arm construction on the render thread before either
 // can publish or replace those meshes while the other is already using them.
 // Whose arms are drawn is chosen here too: tracked hands (VR) never go through prepareViewModel.
 if(!game.titleScreen())m_kitView=playerBody(game.settings().character).character==3;
 const bool trackedHands=(m_vrRendering||m_vrScripted)&&!game.titleScreen();
 const bool showViewModel=!game.titleScreen()&&!game.crewWatching()&&!m_environmentInspection&&!m_bodyOutside&&
     ((game.hiddenLocker()<0&&!game.lockerViewLocked())||game.lockerHands());
 const bool poseVisible=showViewModel&&game.scopeBlend()<=.2f&&
     (!game.handsLowered()||game.heldNpc()>=0||game.lockerHands());
 // The arms are posed on the worker from the very start of the frame: the room is drawn so much quicker than it was that
 // it had begun to stand about waiting for her elbows.
 bool posing=false;m_poseReady=false;
 if(m_gpu&&!trackedHands&&poseVisible&&m_animationWorker&&!game.holdingClutter()&&!m_vrReuseScene){posing=true;m_animationWorker->start([&]{prepareViewModel(game);});}
 auto scene=[&]{
  const bool parallel=std::exchange(posing,false);
  try{
   const float background=1.f-game.darkness();clear(rgb(int(12*background),int(16*background),int(18*background)));
   {perf::Scope profile(perf::Sky);drawSky(game);}
   drawScene(game);m_renderedChunks.push_back(game.level());for(int level=0;level<game.chunkCount();++level)if(level!=game.level()&&nearby(level)){m_farChunk=isFar(level);drawScene(game,false,level);m_farChunk=false;m_renderedChunks.push_back(level);}
   prepareAhead(game);
   if(parallel){perf::Scope profile(perf::PoseWait);m_animationWorker->wait();m_poseReady=true;}if(trackedHands)drawTrackedHands(game);else if(showViewModel)drawViewModel(game);m_poseReady=false;
  }catch(...){if(parallel)m_animationWorker->wait();m_poseReady=false;throw;}
 };
 m_residue=0;
 if(m_gpu){try{if(m_vrReuseScene)m_gpu->beginReuse();else m_gpu->begin(m_width,m_height);auto origin=game.chunkOffset(game.level());float muzzleFlash=game.muzzleFlash();m_gpu->setView(m_view.pos.x+origin.x,m_view.pos.y+origin.y,m_view.z+m_view.eye,m_view.angle,m_view.pitch/140.f,float(m_width)/std::max(1,m_height),game.flashlightOn(),muzzleFlash,game.elapsed());
  std::array<float,16> fogLights{};std::array<float,4> fogPowers{};std::array<float,4> distances{144.f,144.f,144.f,144.f};std::array<Point3,4> fogTones;fogTones.fill(WorldLight{}.tone());
  const auto&world=game.world();if(!world.outdoors())for(const auto&lamp:world.lights()){
   if(lamp.mount==WorldLightMount::Wall||lamp.intensity<=0)continue;
   // A switched-off lamp keeps its slot at zero power, so shafts never swap.
   float dx=lamp.position.x-m_view.pos.x,dy=lamp.position.y-m_view.pos.y,d2=dx*dx+dy*dy;
   float floor=world.floorHeight(lamp.position.x,lamp.position.y)+.08f;
   float top=std::min(lamp.z,world.clearanceAbove(lamp.position.x,lamp.position.y,floor)-.04f);
   float bottom=std::max(floor,top-4.5f);
   float ahead=dx*std::cos(m_view.angle)+dy*std::sin(m_view.angle);
   float eyeZ=m_view.z+m_view.eye;
   // Distance only: a facing test swapped lamps in and out of the four post
   // slots while turning, popping lamp shadows and glow.
   if(top-bottom<.8f||floor>eyeZ+2.f||top<eyeZ-2.f||d2>=distances[3])continue;(void)ahead;
   int slot=3;while(slot>0&&d2<distances[slot-1]){distances[slot]=distances[slot-1];fogPowers[slot]=fogPowers[slot-1];fogTones[slot]=fogTones[slot-1];for(int c=0;c<4;++c)fogLights[slot*4+c]=fogLights[(slot-1)*4+c];--slot;}
   distances[slot]=d2;fogPowers[slot]=lamp.intensity*game.lampPower(lamp);fogTones[slot]=lamp.tone();fogLights[slot*4]=lamp.position.x+origin.x;fogLights[slot*4+1]=lamp.position.y+origin.y;fogLights[slot*4+2]=top;fogLights[slot*4+3]=bottom;
  }
  // Per-pixel lamps: every resident lamp in world space, in stable order so
  // shadow maps are reused until the set itself changes.
  // Animated authored lighting needs the per-frame lamp buffer even when the
  // diagnostic vertex-bake option is selected. Keep this decision independent
  // of power/state so switching never invalidates geometry or shadows.
  bool pixelLighting=g_pixelLighting;
  for(int level=0;level<game.chunkCount()&&!pixelLighting;++level){
   if(!nearbyFull(level))continue;
   const auto&chunk=game.chunkWorld(level);
   pixelLighting=!chunk.darkZones().empty()||std::any_of(chunk.lights().begin(),chunk.lights().end(),[](const WorldLight&light){return light.switchable();});
  }
  if(pixelLighting!=m_pixelLighting){m_pixelLighting=pixelLighting;m_chunkLighting={};m_chunkNormalLighting={};m_chunkSight={};m_gpu->clearStaticCaches();}
  // Switchable lamps keep their full intensity in the list (a stable key and
  // shadow maps) and their power goes in per frame beside it.
  {std::vector<std::array<float,16>> lamps;std::vector<float> powers;std::vector<std::uint8_t> casts;
   for(int level=0;level<game.chunkCount();++level){if(!nearbyFull(level))continue;
    const auto&chunk=game.chunkWorld(level);auto offset=game.chunkOffset(level);
    // The roof over a lamp: asked again when the map changes, and once a second in case it changed quietly.
    auto&roofs=m_lampRoofs[size_t(level)];const std::uint64_t stamp=(std::uint64_t(chunk.definitionIdentity().serial)*1099511628211ull^game.staticRevision(level))*1099511628211ull^game.renderSerial();
    if(roofs.stamp!=stamp||roofs.height.size()!=chunk.lights().size()||++roofs.age>60+level%30){roofs.stamp=stamp;roofs.age=0;roofs.height.clear();for(const auto&lamp:chunk.lights())roofs.height.push_back(chunk.clearanceAbove(lamp.position.x,lamp.position.y,lamp.z));}
    for(const auto&lamp:chunk.lights()){if((chunk.hasLift()&&&lamp==&chunk.lights().back())||lamp.intensity<=0)continue;auto e=lamp.emitter();game.hungLampAt(lamp,e);lamps.push_back({e.x+offset.x,e.y+offset.y,e.z,lamp.range*lookLampReach(),lamp.intensity*lookLampPunch(),lamp.kelvin,lamp.tint,(lamp.shadows?1.f:-1.f)*(game.lampBeam(lamp)+(lamp.switchable()?16.f:0.f)),lamp.fittingWidth*.5f,lamp.fittingDepth*.5f,roofs.height[size_t(&lamp-chunk.lights().data())]-lamp.fittingHeight,roofs.height[size_t(&lamp-chunk.lights().data())],lamp.yaw,lamp.gel.x,lamp.gel.y,lamp.gel.z});powers.push_back(game.lampPower(lamp));casts.push_back(lamp.casts);}
   }
   if(lamps.size()>256){Point3 eye{m_view.pos.x+origin.x,m_view.pos.y+origin.y,m_view.z+m_view.eye};
    std::vector<std::pair<float,size_t>> order;for(size_t i=0;i<lamps.size();++i){float dx=lamps[i][0]-eye.x,dy=lamps[i][1]-eye.y,dz=lamps[i][2]-eye.z;order.push_back({dx*dx+dy*dy+dz*dz,i});}
    std::nth_element(order.begin(),order.begin()+256,order.end());order.resize(256);std::sort(order.begin(),order.end(),[](const auto&a,const auto&b){return a.second<b.second;});
    std::vector<std::array<float,16>> nearest;std::vector<float> nearestPowers;std::vector<std::uint8_t> nearestCasts;for(auto&entry:order){nearestCasts.push_back(casts[entry.second]);nearest.push_back(lamps[entry.second]);nearestPowers.push_back(powers[entry.second]);}lamps.swap(nearest);powers.swap(nearestPowers);casts.swap(nearestCasts);}
   m_gpu->setLamps(lamps,m_pixelLighting,g_detailLayer);m_gpu->setLampPowers(powers);m_gpu->setLampCasts(casts);
   // The coloured panes the light comes through (GlassLight.h), nearest first: a map with a cathedral in it has more than we will carry.
   {std::vector<glasslight::Pane> panes;for(int level=0;g_glassLight&&level<game.chunkCount();++level){if(!nearbyFull(level))continue;const auto offset=game.chunkOffset(level);
     for(auto p:glasslight::panes(game.chunkWorld(level))){p.at.x+=offset.x;p.at.y+=offset.y;panes.push_back(p);}}
    if(panes.size()>1){const Point3 eye{m_view.pos.x+origin.x,m_view.pos.y+origin.y,m_view.z+m_view.eye};auto away=[&](const glasslight::Pane& p){const float x=p.at.x-eye.x,y=p.at.y-eye.y,z=p.at.z-eye.z;return x*x+y*y+z*z;};
     std::stable_sort(panes.begin(),panes.end(),[&](const auto& a,const auto& b){return away(a)<away(b);});}
    m_gpu->setColouredGlass(panes);}
  }
  // Sun cascades: three view-frustum slices, each a texel-snapped square in
  // the light's frame so the shadow edge does not crawl as the camera moves.
  {std::array<float,56> sunData{};const auto sun=world.sun();sunData[7]=outdoorRain(world);
   if(sun.intensity>0){
    sunData[0]=sun.direction.x;sunData[1]=sun.direction.y;sunData[2]=sun.direction.z;sunData[3]=sun.intensity*(1.f-.9f*game.stormIntensity());sunData[4]=sun.r;sunData[5]=sun.g;sunData[6]=sun.b;
    auto cross=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};Point3 forward=sun.direction*-1.f,right=cross(forward,Point3{0,0,1});float rl=std::sqrt(right.x*right.x+right.y*right.y+right.z*right.z);right=right*(1.f/std::max(rl,1e-4f));Point3 up=cross(right,forward);
    const auto&p=m_view;float cy=std::cos(p.angle),sy=std::sin(p.angle),cp=std::cos(p.pitch/140.f),sp=std::sin(p.pitch/140.f);
    Point3 eye{p.pos.x+origin.x,p.pos.y+origin.y,p.z+p.eye},viewForward{cy*cp,sy*cp,sp};float aspect=float(m_width)/std::max(1,m_height);
    const float splits[4]={.3f,7.f,22.f,70.f};
    for(int c=0;c<3;++c){float n=splits[c],f=splits[c+1],cd=(n+f)*.5f;Point3 centre=eye+viewForward*cd;
     float hx=f/1.3f,hy=f/(1.3f*aspect),r=std::sqrt((f-cd)*(f-cd)+hx*hx+hy*hy),texel=2.f*r/2048.f;
     auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
     float sr=dot(centre,right),su=dot(centre,up);centre=centre-right*(sr-std::floor(sr/texel)*texel)-up*(su-std::floor(su/texel)*texel);
     float* k=sunData.data()+8+c*16;k[0]=centre.x;k[1]=centre.y;k[2]=centre.z;k[3]=texel;k[4]=right.x;k[5]=right.y;k[6]=right.z;k[7]=1.f/r;k[8]=up.x;k[9]=up.y;k[10]=up.z;k[11]=1.f/r;k[12]=forward.x;k[13]=forward.y;k[14]=forward.z;k[15]=1.f/90.f;
    }
   }
   m_gpu->setSun(sunData);}
  {const auto tone=world.skyAmbientTone();if(m_gpu)m_gpu->setSkyAmbient(tone.x,tone.y,tone.z,world.outdoors(),world.skyExposure());}
  m_gpu->setLens(game.photo().on&&game.photo().soft?float(game.photo().soft):game.settings().depthOfField,game.settings().lensEffects);
  m_gpu->setEditorFloors(m_editorFloors,game.chunkOffset(game.level()));m_gpu->setFogLights(fogLights,fogPowers,fogTones);m_gpu->setCrispTexels(g_crispTexels);m_gpu->setTemporalAA(g_temporalAA);m_gpu->setTiltShift(g_tiltShift);m_gpu->setPostProcessing(g_postProcessing&&game.settings().postEffects,g_postOcclusionView);
  // The air the eye is in: its zone's, its map's or the environment's, eased between them.
  std::array<float,4> atmosphere=game.haze();
  sendWater(game);
  m_gpu->setSkyStyle(world.driftingClouds()?1:0);m_gpu->setStorm(game.stormIntensity());
  // Underwater the post pass does the fog by the metre (post.frag). Without it, the headset included, it is this haze.
  if(world.waterSurface(m_view.pos.x,m_view.pos.y,m_view.z+m_view.eye)>m_view.z+m_view.eye+.03f){if(m_gpu->postProcessing())atmosphere={};else atmosphere={.10f,.20f,.22f,.085f};}
  // True darkness: haze goes black (it still swallows distance), the ambient
  // fill and exposure lift go, and a shot lights the room out to 12 m.
  // An ash storm closes the haze in to a brown wall and takes the light down with it.
  if(const float storm=game.stormIntensity();storm>0){const std::array<float,4> ash{.26f,.21f,.17f,.075f};for(size_t c=0;c<4;++c)atmosphere[c]+=(ash[c]-atmosphere[c])*storm;}
  const float darkness=game.darkness();for(int c=0;c<3;++c)atmosphere[size_t(c)]*=1.f-darkness;
  const float gloom=std::min(1.f,darkness+game.stormIntensity()*.5f);
  // The eyes (DarkVision.h). A capture shows the camera's picture unless it is asked for the player's.
  {const bool wanted=g_darkView==DarkView::Auto?m_gpu->hasSurface()||m_vrRendering:g_darkView!=DarkView::Off;
   const float target=wanted&&!game.titleScreen()?game.darkVision()*game.settings().darkVision:0.f,now=game.elapsed(),dt=now-m_eyesAt;m_eyesAt=now;
   // A pinned view is what it says, now; only play eases from one box's word to the next.
   if(m_eyeStrength<0||!(dt>=0&&dt<1)){m_eyes=DarkEyes{};m_eyeStrength=target;}else if(g_darkView!=DarkView::Auto&&g_darkView!=DarkView::Live)m_eyeStrength=target;else m_eyeStrength+=std::clamp(target-m_eyeStrength,-dt/.8f,dt/.8f);
   m_residue=darkResidue()*m_eyeStrength;
   if(m_eyeStrength<=0)m_gpu->setDarkVision(0,1,0,0);
   else{
    auto meter=m_gpu->darkMeter();
    // No exposure stage (a headset, or effects switched off): the light on the player stands in for the light in the view.
    if(!m_gpu->postProcessing()||m_vrRendering||!meter.valid){
     if(m_eyes.dark<0||now-m_eyeLightAt>.1f||now<m_eyeLightAt){m_eyeLightAt=now;m_eyeLight=game.hiddenLocker()>=0?0.f:game.lightAt(m_view.pos,m_view.z+m_view.eye,false);}
     meter={m_eyeLight*.11f,m_eyeLight*.2f+muzzleFlash*.8f,true};}
    m_eyes.step(dt,meter,game.flashlightOn()?.35f:1.f);
    const float shimmer=game.settings().darkNoise*(m_vrRendering?.35f:1.f);
    if(g_darkView==DarkView::Fresh||g_darkView==DarkView::Adapted)m_gpu->setDarkVision(-m_eyeStrength,g_darkView==DarkView::Adapted?1.f:0.f,shimmer,now);
    else m_gpu->setDarkVision(m_eyes.dark*m_eyeStrength,m_eyes.adapted,shimmer,now);
   }}
  m_gpu->setDarkness(gloom,.045f-.033f*gloom,game.weaponFlashes(),m_residue);
  // The board's grade belongs indoors (World::displayGrade). Walking out of a door it fades over a second or so;
  // a load, a capture jump or a stall snaps it, or a map shot comes out half in the last map's look.
  {const auto now=std::chrono::steady_clock::now();const float target=world.displayGrade(),dt=std::chrono::duration<float>(now-m_gradeAt).count();
   const float dx=m_view.pos.x-m_gradeX,dy=m_view.pos.y-m_gradeY;
   m_grade=m_grade<0||!(dt<1.f)||dx*dx+dy*dy>16.f?target:m_grade+(target-m_grade)*(1.f-std::exp(-dt/.6f));
   m_gradeAt=now;m_gradeX=m_view.pos.x;m_gradeY=m_view.pos.y;m_gpu->setGrade(m_grade);}
  m_gpu->setAtmosphere(atmosphere);{const auto fade=game.viewFade(m_view.pos,m_view.angle,.9f);m_gpu->setViewFade(fade.start,fade.end,fade.voidTone,m_skyBall);}m_gpu->setActorEmitCaching(m_actorEmitCaching);if(dropHardware){dropHardware=false;throw std::runtime_error("the lab asked for it");}m_gpuFrame=true;auto a=std::chrono::steady_clock::now();perf::costs[perf::RenderSetup]+=std::chrono::duration<double,std::milli>(a-start).count();if(!m_vrReuseScene)scene();if(!m_vrReuseScene)updatePlants(game);m_gpu->setPlants(m_plants.gpu().data(),m_plants.gpu().size());auto b=std::chrono::steady_clock::now();
  // The vertices are all in; packing and recording them needs nothing more from the game, and the HUD nothing from them.
  finishing=directPresentation&&m_animationWorker&&!m_vrRendering&&!m_environmentInspection&&!debuglayer::visible&&!m_editorMapDiagnostics;
  if(finishing)m_animationWorker->start([this,profiling=perf::enabled]{perf::enabled=profiling;perf::costs.fill(0);const auto from=std::chrono::steady_clock::now();m_gpu->finish(m_pixels);m_finishCosts=perf::costs;m_finishMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count();});
  else m_gpu->finish(m_pixels);
  auto c=std::chrono::steady_clock::now();afterSubmission=c;m_sceneMs=std::chrono::duration<double,std::milli>(b-a).count();m_submitMs=std::chrono::duration<double,std::milli>(c-b).count();m_gpuFrame=false;}
  catch(const std::exception&e){if(m_vrRendering)throw;m_gpuFrame=false;loseHardware(e.what(),game);m_width=logicalWidth;m_height=logicalHeight;m_pixels.resize(size_t(m_width*m_height));m_zbuffer.resize(size_t(m_width*m_height));directPresentation=false;nativeTarget=false;scene();}}
 else scene();
 bool underwater=!game.titleScreen()&&game.world().waterSurface(m_view.pos.x,m_view.pos.y,m_view.z+m_view.eye)>m_view.z+m_view.eye+.03f;
 if(!directPresentation&&underwater){
  const auto source=m_pixels;const bool fogged=m_gpu&&m_gpu->postProcessing();const float t=game.elapsed();
  std::vector<int> down(static_cast<size_t>(m_width));for(int x=0;x<m_width;++x){const float u=float(x)/m_width;down[size_t(x)]=int(std::lround(.8f*std::sin(t*1.7f+u*14)*.0017f*std::sin(3.14159f*u)*m_height));}
  for(int y=0;y<m_height;++y){const float v=float(y)/m_height;const int across=int(std::lround((std::sin(t*2.1f+v*19)+.5f*std::sin(t*3.3f-v*41))*.0017f*std::sin(3.14159f*v)*m_width));
   for(int x=0;x<m_width;++x){auto c=source[size_t(std::clamp(y+down[size_t(x)],0,m_height-1)*m_width+std::clamp(x+across,0,m_width-1))];
    if(!fogged){const unsigned r=(c>>16&255u)*4/10,g=(c>>8&255u)*8/10,b=(c&255u)*9/10;c=(r<<16)|(g<<8)|b;}
    m_pixels[size_t(y*m_width+x)]=0xff000000u|(c&0xffffffu);
   }
  }
 }
 // CPU twin of the composite alarm wash for captures and the software path.
 if(float alarm=!directPresentation?game.alarmPulse()*.55f:0.f;alarm>0){
  const float r=1+.45f*alarm,g=1-.70f*alarm,bl=1-.76f*alarm;const unsigned lift=unsigned(9*alarm);
  for(auto&c:m_pixels){unsigned cr=std::min(255u,unsigned((c>>16&255u)*r)+lift),cg=unsigned((c>>8&255u)*g),cb=unsigned((c&255u)*bl);c=(c&0xff000000u)|(cr<<16)|(cg<<8)|cb;}
 }
 if(scaled){int scaledWidth=m_width,scaledHeight=m_height;m_width=fullWidth;m_height=fullHeight;m_pixels.swap(m_scenePixels);m_zbuffer.swap(m_sceneZ);
  int previousSourceY=-1;
  for(int y=0;y<m_height;++y){
   const int sourceY=y*scaledHeight/m_height;
   auto* row=m_pixels.data()+size_t(y)*m_width;
   if(sourceY==previousSourceY){
    std::copy_n(row-m_width,m_width,row);
   }else{
    const auto* source=m_scenePixels.data()+size_t(sourceY)*scaledWidth;
    for(int x=0;x<m_width;++x)row[x]=source[x*scaledWidth/m_width];
    previousSourceY=sourceY;
   }
  }
 }
 if(nativeTarget){m_width=logicalWidth;m_height=logicalHeight;}
 // The HUD canvas (m_ui): as wide as the window, 1280 to 1920, or the study's own 1600 for --ui-inspection, which
 // lays the scene under it. Swapped back however the frame ends; m_hud keeps the last canvas for uiCanvas().
 struct CanvasBack{SoftwareRenderer&r;bool on=false;~CanvasBack(){if(on){r.m_pixels.swap(r.m_hud);r.m_ui=1;}}} canvasBack{*this};
 // VR takes the study canvas only while a panel or a conversation is up: 1600 x 900 sent every frame costs the headset.
 const bool vrPanel=m_vrRendering&&VrRuntime::active()&&(VrRuntime::active()->titlePanel()||game.talking());
 if(!m_environmentInspection&&(vrPanel||(!m_vrRendering&&(directPresentation||m_uiCapture)))){
  int cw=1600;if(!m_vrRendering&&!m_uiCapture&&m_gpu&&m_gpu->hasSurface())cw=std::clamp(int(m_gpu->surfaceExtent().first),1280,1920);
  const int ch=cw*m_height/m_width;const bool known=m_hudW==cw&&m_hudH==ch&&m_hudInk.size()==size_t(ch)&&m_hud.size()==size_t(cw)*size_t(ch);m_hud.resize(size_t(cw)*size_t(ch));m_hudW=cw;m_hudH=ch;
  // Most of the canvas is nothing. Wipe the rows that were written on last time, if the last frame said which.
  if(directPresentation&&known){for(int y=0;y<ch;++y)if(m_hudInk[size_t(y)])std::fill_n(m_hud.data()+size_t(y)*cw,cw,0u);}
  else if(directPresentation||m_vrRendering)std::fill(m_hud.begin(),m_hud.end(),0u);
  else for(int y=0;y<ch;++y){const auto*src=m_pixels.data()+size_t(y*m_height/ch)*m_width;auto*row=m_hud.data()+size_t(y)*cw;for(int x=0;x<cw;++x)row[x]=src[x*m_width/cw];}
  m_hudInk.clear();m_pixels.swap(m_hud);m_pw=cw;m_ph=ch;m_ui=float(cw)/float(m_width);canvasBack.on=true;if(directPresentation&&m_fontsAt!=m_ui)warmFonts();
 }
 else if(directPresentation)std::fill(m_pixels.begin(),m_pixels.end(),0u);
#include "DebugLayer.inc"
 if(!m_environmentInspection){if(game.titleScreen())drawTitle(game);else {if(m_vrRendering){std::fill(m_pixels.begin(),m_pixels.end(),0u);drawTerminal(game);}else if(!(game.paused()&&(game.menuPage()==Game::MenuPage::Pause||game.menuPage()==Game::MenuPage::Say||game.menuPage()==Game::MenuPage::Options))){if(!game.remotePlayers().empty())drawNameTags(game);if(game.cameraAway())drawCameraCard(game);else if(!game.inventoryOpen()&&!game.paused()&&!game.consoleOpen())drawHud(game);/* the study's pages stand alone */if(game.inMatch())drawMatchHud(game);}if(game.consoleOpen())drawConsole(game);else if(game.paused())drawSettings(game);else if(game.inventoryOpen())drawInventory(game);else if(game.talking())drawDialogue(game);}if(game.loading())drawLoading(game);}
 if(!m_editorGuides.empty())drawEditorGuides(game);
 if(m_vrRendering){auto [x,y]=VrRuntime::active()->pointer();if(x>=0&&y>=0){rect(x-4,y-4,9,9,0xff101010u);rect(x-3,y-1,7,3,0xfff4f4f0u);rect(x-1,y-3,3,7,0xfff4f4f0u);}}
 // In the headset the interface is light thrown into the room, not a screen: what is dark thins out to nothing (a
 // projector cannot draw black), what is bright stays, and every third line of the study's own scan drops back.
 if(vrPanel&&m_pw>0){const float k=float(m_ph)/900.f;
  for(int y=0;y<m_ph;++y){const bool scan=int(float(y)/k)%3==2;auto* row=m_pixels.data()+size_t(y)*m_pw;
   for(int x=0;x<m_pw;++x){auto& p=row[x];const unsigned a=p>>24;if(!a)continue;
    const float lit=float(std::max({(p>>16)&255u,(p>>8)&255u,p&255u}))/255.f,keep=std::min(1.f,.18f+1.5f*lit)*(scan?.55f:1.f);
    p=(p&0xffffffu)|(std::uint32_t(float(a)*keep)<<24);}}}
 auto overlayEnd=std::chrono::steady_clock::now();perf::costs[perf::Overlay]+=std::chrono::duration<double,std::milli>(overlayEnd-afterSubmission).count();float ms=std::chrono::duration<float,std::milli>(overlayEnd-start).count();m_frameMs=m_frameMs==0?ms:m_frameMs*.9f+ms*.1f;
 if(game.showFps()){char info[96];std::snprintf(info,sizeof(info),"%s %dX%d RENDER %.1F MS / %.0F FPS",m_gpu?"VULKAN":"CPU",sceneWidth,sceneHeight,m_frameMs,1000.f/std::max(.01f,m_frameMs));text(12,m_height-50,info,rgb(225,200,130));}
 m_presentMs=0;
 if(finishing)try{const auto from=std::chrono::steady_clock::now();m_animationWorker->wait();perf::costs[perf::PoseWait]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count();m_submitMs=m_finishMs;for(size_t i=0;i<m_finishCosts.size();++i)perf::costs[i]+=m_finishCosts[i];}
  catch(const std::exception&e){loseHardware(e.what(),game);directPresentation=false;}
 if(directPresentation){auto presentStart=std::chrono::steady_clock::now();float sceneDim=game.loading()?.08f:game.titleScreen()?titleExposure(game):game.paused()?.25f:game.inventoryOpen()?.22f:game.breathDim();float shotKick=std::max(std::clamp(1.f-game.shotAge()/.10f,0.f,1.f)*(game.weaponKick()>.85f&&!game.unarmed()?1.f:0.f),game.damageFlash()*.65f);if(canvasBack.on&&!m_vrRendering){const int cw=canvasW(),ch=canvasH();m_hudInk.assign(size_t(ch),0);for(int y=0;y<ch;++y){const auto* row=m_pixels.data()+size_t(y)*cw;int x=0;const __m128i none=_mm_setzero_si128();
   for(;x+16<=cw;x+=16){const auto* q=reinterpret_cast<const __m128i*>(row+x);if(_mm_movemask_epi8(_mm_cmpeq_epi8(_mm_or_si128(_mm_or_si128(_mm_loadu_si128(q),_mm_loadu_si128(q+1)),_mm_or_si128(_mm_loadu_si128(q+2),_mm_loadu_si128(q+3))),none))!=0xffff)break;}
   if(x+16<=cw)m_hudInk[size_t(y)]=1;else for(;x<cw;++x)if(row[x]){m_hudInk[size_t(y)]=1;break;}}}
  m_gpu->present(m_pixels.data(),canvasW(),canvasH(),underwater,sceneDim,game.damageFlash(),shotKick,game.alarmPulse(),m_hudInk.empty()?nullptr:m_hudInk.data());m_presentMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-presentStart).count();}
}
}








namespace retro {
void SoftwareRenderer::saveSunCascades(const char*prefix){if(m_gpu)m_gpu->saveSunCascades(prefix);}
std::uint64_t SoftwareRenderer::shadowFacesDrawn()const{return m_gpu?m_gpu->shadowFacesDrawn():0;}
bool SoftwareRenderer::saveSceneCapture(const char*path){
 if(!m_gpu)return false;std::vector<uint32_t> pixels;std::vector<float> depth;int width=0,height=0;m_gpu->captureScene(pixels,width,height,&depth);
 // Planar depth beside the image (raw float32), for offline composite previews.
 if(!depth.empty()){std::ofstream depthFile(std::string(path)+".depth",std::ios::binary);depthFile.write(reinterpret_cast<const char*>(depth.data()),std::streamsize(depth.size()*sizeof(float)));}
 std::ofstream file(path,std::ios::binary);file<<"P6\n"<<width<<" "<<height<<"\n255\n";for(auto p:pixels){char rgb[]={char(p>>16),char(p>>8),char(p)};file.write(rgb,3);}return true;
}
// The frame in her hand, cut out of the eye that was just drawn. No second picture is rendered: it is what you saw.
bool SoftwareRenderer::photographEye(const Game& game,int eye,std::vector<std::uint32_t>& out,int width,int height){
 if(!m_gpu||!m_gpu->vrActive()||!VrRuntime::active())return false;std::array<std::array<float,2>,4> at{};
 const auto clip=VrRuntime::active()->eye(eye,game).clip;std::vector<std::uint32_t> pixels;m_gpu->captureVrEye(pixels);const auto [w,h]=m_gpu->surfaceExtent();
 const float drawn=VrRuntime::active()->timing().scale;
 if(!photoCorners(clip,game.photo().frame,float(w)*drawn,float(h)*drawn,at))return false;
 return cutPicture(pixels,w,h,at,out,width,height);
}
void SoftwareRenderer::saveVrEye(const char*path){std::vector<uint32_t> pixels;m_gpu->captureVrEye(pixels);auto [width,height]=m_gpu->surfaceExtent();std::ofstream file(path,std::ios::binary);file<<"P6\n"<<width<<" "<<height<<"\n255\n";for(auto p:pixels){char rgb[]={char(p>>16),char(p>>8),char(p)};file.write(rgb,3);}}
void SoftwareRenderer::renderVrScripted(const Game&game,const Player* view){
 auto*runtime=VrRuntime::active();if(!runtime){render(game);return;}
 m_vrViewSet=view!=nullptr;if(view)m_vrView=*view;
 m_vrScripted=true;m_vrPose=runtime->avatar(game);m_vrPoseReady=m_vrPose.active&&!game.titleScreen();if(m_vrPoseReady)m_vrSolve=solveAvatar(m_vrPose,game.elapsed());
 try{render(game);}catch(...){m_vrScripted=false;m_vrPoseReady=false;m_vrViewSet=false;throw;}
 m_vrScripted=false;m_vrPoseReady=false;m_vrViewSet=false;
}
void SoftwareRenderer::renderVrEye(const Game&game,int eye){
 if(!m_gpu||!m_gpu->vrActive())throw std::runtime_error("VR requires the Vulkan renderer");
 m_vrRendering=true;
 try{m_gpu->setVrEye(eye,VrRuntime::active()->eye(eye,game).clip);if(eye==0){
  if(!game.titleScreen())prepareVrDisplays(game);
  // The avatar's pose (after eye() has sampled the hands as late as it can) and its solve, once for both eyes:
  // the body pass and drawTrackedHands both draw from it.
  m_vrPose=VrRuntime::active()->avatar(game);m_vrPoseReady=m_vrPose.active&&!game.titleScreen();
  m_gpu->setVrRenderScale(VrRuntime::active()->timing().scale);   // both eyes at this frame's render scale
  if(m_vrPoseReady)m_vrSolve=solveAvatar(m_vrPose,game.elapsed());}m_vrReuseScene=eye==1;render(game);m_vrReuseScene=false;}
 catch(...){m_vrRendering=false;m_vrReuseScene=false;throw;}
 m_vrRendering=false;
}// --sign-render-test: a wall of designed signs (every plate style, symbols, lettering
// colour and a SIGN_ART picture) beside an original plate, read from campaign text,
// drawn by Vulkan and the CPU rasteriser into .build/sign-render, and the loader's
// rejections. The original plate must keep its 512 x 144 enamel texture.
bool SoftwareRenderer::testSigns(std::ostream& report){
 bool ok=true;auto check=[&](bool pass,const std::string& what){report<<(pass?"PASS: ":"FAIL: ")<<what<<'\n';ok&=pass;};
 try{
  signart::Image logo;logo.width=32;logo.height=16;logo.pixels.resize(512);
  for(int y=0;y<16;++y)for(int x=0;x<32;++x)logo.pixels[size_t(y*32+x)]=((x/4+y/4)&1)?0xffd8302cu:0xfff0e8d8u;
  auto room=[&](const std::string& records){
   std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Sign render test|0\nMAP|0|Signs|0|0|2|12|0|0|4.5|0.7|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
   for(int y=0;y<24;++y)t+="ROW|0|0|"+std::to_string(y)+"|"+(y==0||y==23?std::string(24,'#'):"#"+std::string(10,'.')+std::string(13,'#'))+'\n';
   t+="LIGHT|0|7|8|3.2|0|0|2.4|12|4200\nLIGHT|0|7|12|3.2|0|0|2.4|12|4200\nLIGHT|0|7|16|3.2|0|0|2.4|12|4200\n";
   return t+records+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";};
  const char* designs[8]={"PUMP HALL|HIGH PRESSURE|10987878","DANGER|HIGH VOLTAGE|15907876|1|2","NO ENTRY|AUTHORISED STAFF ONLY|12853788|2|7","KEEP OUT||14210248|3|0",
   "LIFT|FREIGHT|2056094|4|4","NIGHT SHIFT|pump 3 is leaking again|8368344|5|0","FIRST AID||2056094|6|0||logo","REACTOR|CONTROLLED AREA|15907876|0|8|16777215"};
  std::string signs="SIGN_ART|logo|32|16|"+signart::base64(logo.pixels)+'\n';
  for(int i=0;i<8;++i){char head[96];std::snprintf(head,sizeof head,"SIGN|0|%.2f|%.2f|%.2f|3|1.1|-1.5707964|",i==3?10.99:10.95,7.0+3.3*(i%4),i<4?.55:1.95);signs+=head+std::string(designs[i])+'\n';}
  auto campaign=loadCustomCampaignText(room(signs),"sign-render.rmc");const auto& read=campaign->maps[0]->signs;
  check(read.size()==8&&read[1].style==1&&read[1].icon==2&&read[3].style==3&&read[7].ink==0xffffffffu&&read[6].picture&&read[6].picture->width==32&&read[6].picture->pixels==logo.pixels,
   "SIGN style, symbol, ink and SIGN_ART picture load");
  SoftwareRenderer textures(64,64);
  auto plain=textures.makeSign(read[0]);check(plain.width==512&&plain.height==144&&!plain.transparent,"the original plate stays a 512x144 enamel texture");
  auto legacy=textures.makeSign(read[0].title.c_str(),read[0].subtitle.c_str(),read[0].accent);check(plain.pixels==legacy.pixels,"a SIGN record without design fields draws the original plate");
  auto paint=textures.makeSign(read[3]);check(!paint.transparent&&(paint.pixels[0]>>24)==0,"a stencil sign is paint on the wall (an alpha cutout lit like the wall)");
  auto shaped=textures.makeSign(read[1]);check(shaped.width==512&&std::abs(shaped.height-int(512/(3/1.1f)))<=1,"a designed sign is drawn at its own proportions");
  // The loader refuses what it can not draw.
  auto refuses=[&](const std::string& records){try{loadCustomCampaignText(room(records),"bad.rmc");return false;}catch(const std::exception&){return true;}};
  check(refuses("SIGN|0|5|5|1|1|1|0|A|B|0|9\n")&&refuses("SIGN|0|5|5|1|1|1|0|A|B|0|0|11\n")&&refuses("SIGN|0|5|5|1|1|1|0|A|B|0|6|0|0|missing\n")&&
        refuses("SIGN_ART|bad|2|2|AAAA\n")&&refuses("SIGN_ART|big|300|10|"+signart::base64(std::vector<std::uint32_t>(3000))+'\n'),
   "unknown style/symbol, missing or malformed SIGN_ART are rejected");
  // Both renderers draw the wall, and the signs change it.
  std::filesystem::create_directories(".build/sign-render");
  for(int hardware=1;hardware>=0;--hardware){
   auto draw=[&](const std::shared_ptr<const CustomCampaign>& c,const char* file){
    auto renderer=std::make_unique<SoftwareRenderer>(DisplayWidth*3/2,DisplayHeight*3/2);renderer->setEnvironmentInspection(true);
    if(hardware&&!renderer->enableHardware(nullptr))throw std::runtime_error("offscreen Vulkan renderer did not start");
    auto owned=std::make_unique<Game>(c);auto& scene=*owned;scene.update({},1.f/60);auto camera=scene.player();camera.pos={1.25f,11.95f};camera.angle=0;camera.pitch=0;scene.restoreEditorCamera(camera);
    for(int i=0;i<8;++i)renderer->render(scene);
    std::vector<std::uint32_t> pixels(renderer->pixels(),renderer->pixels()+size_t(renderer->m_width)*renderer->m_height);
    std::ofstream ppm(std::string(".build/sign-render/")+file+".ppm",std::ios::binary);ppm<<"P6\n"<<renderer->m_width<<' '<<renderer->m_height<<"\n255\n";
    for(auto p:pixels){char rgb[3]{char((p>>16)&255),char((p>>8)&255),char(p&255)};ppm.write(rgb,3);}
    return pixels;};
   auto bare=draw(loadCustomCampaignText(room("SIGN_ART|logo|32|16|"+signart::base64(logo.pixels)+'\n'),"bare.rmc"),hardware?"gpu-bare":"cpu-bare");
   auto signed_=draw(campaign,hardware?"gpu-signs":"cpu-signs");
   size_t changed=0;for(size_t i=0;i<bare.size();++i){auto p=bare[i],q=signed_[i];if(std::abs(int((p>>16)&255)-int((q>>16)&255))+std::abs(int((p>>8)&255)-int((q>>8)&255))+std::abs(int(p&255)-int(q&255))>24)++changed;}
   check(changed>bare.size()/20,std::string(hardware?"Vulkan":"CPU")+": the sign wall changes "+std::to_string(changed)+" of "+std::to_string(bare.size())+" pixels");
  }
 }catch(const std::exception& error){check(false,std::string("error: ")+error.what());}
 return ok;
}
}
