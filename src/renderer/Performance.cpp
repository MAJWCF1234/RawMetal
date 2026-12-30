#include "Projection.h"
#include "Ink.h"
#include "SoftwareRenderer.h"
#include "GpuRenderer.h"
#include "ElectricFx.h"
#include "FrameWorker.h"
#include "LightVisibility.h"
#include "MinimapCache.h"
#include "../world/TerrainSurfaceCache.h"
#include "../platform/Win32Window.h"
#include "../audio/AudioEngine.h"
#include "../game/EngineRegressionScene.h"
#include "../world/CustomCampaign.h"
#include "../world/ModelIds.h"
#include <chrono>
#include <thread>
#include <fstream>
#include <filesystem>
#include <numeric>
#include <algorithm>
#include <type_traits>
#include <stdexcept>
#include <climits>
#include <new>
namespace retro {
bool SoftwareRenderer::testGameplayRendering(){
 std::ofstream report("gameplay-rendering-test.txt");auto storage=std::make_unique<SoftwareRenderer>(640,360);auto&r=*storage;
 if(!r.enableHardware())return false;
 auto scene=Game::creaturePreview(Enemy::Kind::Chimera,0);scene.posePreviewCreature(2,.6f);r.setEnvironmentInspection(true);
 r.m_shadowBudgetLimit=20000;for(int i=0;i<8;++i)r.render(scene);
 std::vector<uint32_t> reference(r.pixels(),r.pixels()+640*360);bool passed=true;
 for(int budget:{0,1,2200,20000}){r.m_shadowBudgetLimit=budget;r.render(scene);size_t changed=0;int maximum=0;
  for(size_t i=0;i<reference.size();++i){auto a=reference[i],b=r.pixels()[i];if(a!=b)++changed;for(int shift:{0,8,16})maximum=std::max(maximum,std::abs(int((a>>shift)&255)-int((b>>shift)&255)));}
  report<<"shadow probe budget "<<budget<<": "<<changed<<" changed pixels; peak channel difference "<<maximum<<'\n';passed&=maximum<=1;
 }
 report<<(passed?"PASS":"FAIL")<<": a stationary Chimera's lighting is independent of earlier draws consuming the shadow budget\n";
 // A swinging door's leaf was a cached receiver: drawn after the frame's shadow
 // budget ran out it took ambient alone (a black slab on a cold first frame), and
 // each face took the light from the other side of the wall. Every view renders
 // on a cold cache with no budget, then fed: face-on, ten degrees off, both
 // faces, mid-swing, on Vulkan and on the CPU rasteriser. Its corners once took
 // light at the jambs, inside the wall, so the side nearer a lamp read darkest.
 {auto map=regression::room();map->definition.playerStart={7.6f,11.f};
  map->structures.push_back({0,7.9f,7,8.1f,0,8,false,3});map->structures.push_back({8.2f,7.9f,24,8.1f,0,8,false,3});map->structures.push_back({7,7.9f,8.2f,8.1f,2.55f,8,false,3});
  {Door door{7,8.2f,8};door.swinging=true;door.maxOpen=.9f;map->doors.push_back(door);}
  // A lamp on the near (+y) side, one beyond the hinge jamb on that side and a faint one
  // beyond the wall; none saturates the CPU image. The hinge lamp catches a leaf lit from
  // its jambs: a ray from there toward it starts inside the wall, and the hinge reads dark.
  map->lights.push_back({{7.6f,9.7f},2.6f,WorldLightMount::Ceiling,0,.4f,9});map->lights.push_back({{5.6f,9.2f},2.6f,WorldLightMount::Ceiling,0,.3f,9});map->lights.push_back({{7.6f,6.3f},2.6f,WorldLightMount::Ceiling,0,.08f,9});
  struct View{const char*name;float y,yaw,pitch,open;};
  const View views[]={{"near face-on",11,-90,0,0},{"near 10 deg left",11,-80,0,0},{"near 10 deg right",11,-100,0,0},{"near 10 deg up",11,-90,24.4f,0},{"far face-on",5,90,0,0},{"far 10 deg off",5,100,0,0},{"near mid-swing",11,-90,0,.45f}};
  constexpr int W=320,H=180;bool doorPassed=true;
  for(bool vulkan:{true,false}){
   auto storage=std::make_unique<SoftwareRenderer>(W,H);auto&d=*storage;if(vulkan&&!d.enableHardware())return false;d.setEnvironmentInspection(true);if(vulkan)d.m_gpu->setPostProcessing(false);
   float fed[7]{},wall=0;const char*backend=vulkan?"Vulkan":"CPU";
   for(size_t i=0;i<std::size(views);++i){const auto&v=views[i];Game scene(regression::campaign(map));
    auto&p=const_cast<Player&>(scene.player());p.pos={7.6f,v.y};p.angle=v.yaw*kPi/180;p.pitch=v.pitch;const_cast<std::vector<Door>&>(scene.world().doors())[0].open=v.open;
    // Half a metre from the hinge at 1.5 m, on the face toward the viewer.
    const float angle=v.open*kPi*.5f,side=v.y>8?.0465f:-.0465f;
    auto luminance=[&](Point3 at){auto c=d.cameraPoint(at,d.m_view);const float f=Projection{float(W)/H}.focal(float(W));int cx=int(W*.5f+c.x*f/c.z),cy=int(H*.5f-c.y*f/c.z);double sum=0;int n=0;
     for(int y=cy-3;y<=cy+3;++y)for(int x=cx-3;x<=cx+3;++x)if(c.z>.1f&&x>=0&&y>=0&&x<W&&y<H){auto px=d.m_pixels[size_t(y*W+x)];sum+=((px>>16)&255)*.2126+((px>>8)&255)*.7152+(px&255)*.0722;++n;}return float(n?sum/n:-1);};
    const Point3 probe{7+std::cos(angle)*.5f-std::sin(angle)*side,8+std::sin(angle)*.5f+std::cos(angle)*side,1.5f};
    for(auto&cache:d.m_chunkLighting)cache.clear();for(auto&cache:d.m_chunkNormalLighting)cache.clear();for(auto&cache:d.m_chunkSight)cache.clear();if(vulkan)d.m_gpu->clearStaticCaches();
    d.m_shadowBudgetLimit=0;d.render(scene);float starved=luminance(probe);d.m_shadowBudgetLimit=20000;d.render(scene);fed[i]=luminance(probe);
    if(i==0)wall=luminance({6.5f,8.101f,1.5f});
    const bool same=starved>=0&&std::fabs(starved-fed[i])<=std::max(2.f,fed[i]*.08f);doorPassed&=same;
    report<<"Swinging door, "<<backend<<", "<<v.name<<": leaf luminance cold and starved "<<starved<<", fed "<<fed[i]<<(same?"":"  << FAIL")<<'\n';
    // The hinge and edge thirds of the shut leaf's near face, clear of the posts, sill and head.
    auto third=[&](float from,float to){double sum=0;int n=0;for(float u:{from,(from+to)*.5f,to})for(float z:{.6f,1.f,1.4f,1.8f}){const float l=luminance({7+u,8+side,z});if(l>=0){sum+=l;++n;}}return float(n?sum/n:-1);};
    if(i<4){const float hinge=third(.16f,.36f),edge=third(.84f,1.04f);const bool even=hinge>=0&&hinge>=edge;doorPassed&=even;
     report<<"Swinging door, "<<backend<<", "<<v.name<<": hinge third "<<hinge<<", edge third "<<edge<<" (a lamp beyond the hinge jamb)"<<(even?"":"  << FAIL hinge side darker")<<'\n';}
   }
   auto alike=[&](size_t i,size_t reference){return fed[i]>=fed[reference]*.8f&&fed[i]<=fed[reference]*1.25f;};
   const bool offAxis=alike(1,0)&&alike(2,0)&&alike(3,0)&&alike(5,4),sides=fed[0]>fed[4]*1.3f,swing=fed[6]>fed[0]*.5f,lit=!vulkan||fed[0]>=wall*.4f;
   report<<"Swinging door, "<<backend<<": ten degrees off reads as face-on "<<(offAxis?"yes":"NO")<<"; lamp side "<<fed[0]<<" over far side "<<fed[4]<<(sides?"":" NO")<<"; mid-swing "<<fed[6]<<(swing?"":" NO");
   report<<"; leaf "<<fed[0]<<" beside wall "<<wall<<(lit?"":" NO")<<'\n';
   doorPassed&=offAxis&&sides&&swing&&lit;
  }
  report<<(doorPassed?"PASS":"FAIL")<<": a swinging door reads the same cold and fed, face-on and ten degrees off, each face by its own side's light, its hinge side no darker than its edge, mid-swing too\n";passed&=doorPassed;
 }
 passed=testElectricRendering(report)&&passed;
 return passed;
}
__declspec(noinline) bool SoftwareRenderer::testPresentationResize(){
 Win32Window window(DisplayWidth,DisplayHeight,L"RawMetal presentation check");if(!window.valid())return false;
 auto storage=std::make_unique<SoftwareRenderer>(DisplayWidth,DisplayHeight);auto&renderer=*storage;if(!renderer.enableHardware(window.handle()))return false;
 auto scene=Game::mapInspection({3.5f,4.5f},0,0,0,false,0,true);std::ofstream report("presentation-resize-test.txt");
 for(auto size:{std::array<int,2>{1280,720},std::array<int,2>{960,540},std::array<int,2>{1280,720}}){
  if(!SetWindowPos(static_cast<HWND>(window.handle()),nullptr,0,0,size[0],size[1],SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))return false;
  for(int frame=0;frame<8;++frame){if(!window.pump())return false;renderer.render(scene);if(!renderer.hardwareActive())return false;}
  auto actual=renderer.m_gpu->surfaceExtent();report<<"Requested "<<size[0]<<'x'<<size[1]<<"; actual "<<actual.first<<'x'<<actual.second<<'\n';
  if(actual.first!=size[0]||actual.second!=size[1])return false;
 }
 ShowWindow(static_cast<HWND>(window.handle()),SW_MINIMIZE);for(int i=0;i<3;++i){window.pump();renderer.render(scene);}
 ShowWindow(static_cast<HWND>(window.handle()),SW_RESTORE);for(int i=0;i<8;++i){window.pump();renderer.render(scene);}
 bool passed=renderer.hardwareActive();report<<(passed?"PASS":"FAIL")<<": repeated resize, minimize/restore and Vulkan presentation\n";return passed;
}
bool SoftwareRenderer::testProjection(){
 for(float aspect:{16.f/9.f,16.f/10.f,4.f/3.f}){
  Projection p{aspect};
  // y/z=.47 is above the widescreen frame but visible at taller aspects.
  for(float y:{-.47f,.47f}){
   bool projected=std::fabs(y*p.vertical())<=1.f;
   if((p.outside(0,y,1)==0)!=projected||projected!=(aspect<16.f/9.f))return false;
  }
  for(float sign:{-1.f,1.f})for(float fraction:{.999f,1.001f}){
   float y=sign*fraction/p.vertical();
   if((p.outside(0,y,1)==0)!=(fraction<1.f))return false;
  }
 }
 return true;
}
bool SoftwareRenderer::testCreatureAnimation(){
 Mesh mesh(242);std::ofstream report("stalker-animation-test.txt");
 for(int clip=0;clip<5;++clip){mesh.poseCreature(clip,0);auto first=mesh.triangles;float movement=0,deformation=0;
  for(float phase:{.25f,.5f,.75f,1.f}){mesh.poseCreature(clip,phase);
   for(size_t i=0;i<first.size();++i)for(int v=0;v<3;++v){auto p=mesh.triangles[i].v[v].p,d=p-first[i].v[v].p;
    if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||p.y<-.002f)return false;
    movement=std::max(movement,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z));
    auto a=p-mesh.triangles[0].v[0].p,b=first[i].v[v].p-first[0].v[0].p;
    deformation=std::max(deformation,std::fabs(std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z)-std::sqrt(b.x*b.x+b.y*b.y+b.z*b.z)));
   }
  }
  movement*=1.8f/(mesh.maximum.y-mesh.minimum.y);report<<"clip "<<clip<<" maximum vertex motion "<<movement<<" gameplay metres, non-rigid deformation "<<deformation<<'\n';if(!std::isfinite(movement)||movement<.001f||movement>4||deformation<.001f)return false;
 }
 report<<"PASS: five independently deforming skeletal clips, matching topology\n";
 for(auto resource:{std::array<int,2>{272,274},std::array<int,2>{2126,2128},std::array<int,2>{2129,2131}}){
 Mesh mutant(resource[0],"",resource[1]);std::ofstream mutantReport("creature-animation-"+std::to_string(resource[0])+"-test.txt");
 if(mutant.creatureClipCount()<5)return false;
 for(int clip=0;clip<5;++clip){mutant.poseCreature(clip,0);auto first=mutant.triangles;float motion=0;
  for(float phase:{.25f,.5f,.75f,1.f}){mutant.poseCreature(clip,phase);for(size_t i=0;i<first.size();++i)for(int v=0;v<3;++v){auto p=mutant.triangles[i].v[v].p,d=p-first[i].v[v].p;
   if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return false;motion=std::max(motion,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z));}}
  mutantReport<<"clip "<<clip<<" vertex motion "<<motion<<" metres\n";if(motion<.001f||motion>4)return false;
 }
 mutantReport<<"PASS: supplied rig clips and grounded death pose interpolate with matching topology\n";
 }
 // The transformed: the Worker's body on six Mixamo clips. Every frame stands
 // on the floor (it is grounded per frame), the idle near the Worker's height,
 // the death lying low, and the overhead blow lifting the fists from its crouch.
 {Mesh transformed(277,"",2185);std::ofstream transformedReport("creature-animation-transformed-test.txt");
  if(transformed.creatureClipCount()!=6)return false;
  const float rest=transformed.maximum.y-transformed.minimum.y;
  for(int clip=0;clip<6;++clip){transformed.poseCreature(clip,0);auto first=transformed.triangles;float motion=0,low=1e9f,high=-1e9f,peak=-1e9f,start=0;
   for(float phase:{0.f,.25f,.5f,.75f,1.f}){transformed.poseCreature(clip,phase);float top=-1e9f;
    for(size_t i=0;i<first.size();++i)for(int v=0;v<3;++v){auto p=transformed.triangles[i].v[v].p,d=p-first[i].v[v].p;
     if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return false;motion=std::max(motion,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z));low=std::min(low,p.y);top=std::max(top,p.y);}
    high=std::max(high,top);if(phase==0.f)start=top;if(phase==1.f)peak=top;}
   transformedReport<<"clip "<<clip<<" vertex motion "<<motion<<" floor "<<low<<" highest "<<high<<" start height "<<start<<" end height "<<peak<<" of rest "<<rest<<'\n';
   if(motion<.01f||motion>4||low<-.002f||low>.02f)return false;
   if(clip==0&&(high<rest*.85f||high>rest*1.1f))return false;
   if(clip==4&&peak>rest*.45f)return false;
   if(clip==5&&high<start+.08f)return false;
  }
  transformedReport<<"PASS: six grounded clips on the Worker's body; it ends its death lying down and the overhead blow raises its fists\n";
 }
 // The Worker and the five research staff (each with its own anchors) share
 // one six-clip skeletal bake. Staff motion limits scale with rest height.
 std::ofstream workerReport("worker-animation-test.txt");
 constexpr std::array<std::array<int,3>,6> civilians{{{277,278,0},{693,694,695},{697,698,699},{701,702,703},{705,706,707},{709,710,711}}};
 for(const auto&ids:civilians){Mesh worker(ids[0],"",ids[1],ids[2]);const float height=worker.maximum.y-worker.minimum.y,unit=ids[0]==277?1.f:height/1.632f;
  if(worker.creatureClipCount()!=6)return false;
  for(int clip=0;clip<6;++clip){worker.poseCreature(clip,0);auto first=worker.triangles;float motion=0;
   if(clip==0){float low=1e9f,high=-1e9f;for(const auto&t:first)for(const auto&v:t.v){low=std::min(low,v.p.y);high=std::max(high,v.p.y);}
    // Idle stands on its feet at the rest height: no floating, no sinking.
    workerReport<<"model "<<ids[0]<<" idle floor "<<low<<" height "<<high-low<<" of rest "<<height<<'\n';if(low<-.002f||low>.02f*unit||high-low<height*.85f||high-low>height*1.1f)return false;}
   for(float phase:{.25f,.5f,.75f,1.f}){worker.poseCreature(clip,phase);auto hand=worker.poseAnchor(0);if(!std::isfinite(hand.y)||hand.y<-.002f)return false;for(size_t i=0;i<first.size();++i)for(int v=0;v<3;++v){auto p=worker.triangles[i].v[v].p,d=p-first[i].v[v].p;if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||p.y<-.002f)return false;motion=std::max(motion,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z));}}
   workerReport<<"model "<<ids[0]<<" clip "<<clip<<" skeletal vertex motion "<<motion<<'\n';if(motion<.001f*unit||motion>4*unit)return false;
  }
 }
 workerReport<<"PASS: six skeletal clips, grounded poses and interpolated hand attachments on the Worker and five staff models\n";return true;
}
__declspec(noinline) bool SoftwareRenderer::testHardware(bool glazingOnly){
 // Analytic texel/radiance expectations describe native source atlases.
 // Presentation upsampling is exercised by the ordinary gameplay smoke.
 struct NativeAtlasScope {
  int previous=SoftwareRenderer::texturePresentScale();
  NativeAtlasScope(){SoftwareRenderer::setTexturePresentScale(1);}
  ~NativeAtlasScope(){SoftwareRenderer::setTexturePresentScale(previous);}
 } nativeAtlases;
 // Reference checks below compare against the baked vertex lamps; the
 // per-pixel lamp path has its own check at the end.
 // Material expectations are analytic values through the original display curve.
 struct ReferenceDisplayScope {ReferenceDisplayScope(){GpuRenderer::setReferenceDisplay(true);}~ReferenceDisplayScope(){GpuRenderer::setReferenceDisplay(false);}} referenceDisplay;
 struct BakedLampScope {
  bool previous=SoftwareRenderer::pixelLighting();
  BakedLampScope(){SoftwareRenderer::setPixelLighting(false);}
  ~BakedLampScope(){SoftwareRenderer::setPixelLighting(previous);}
 } bakedLamps;
 auto storage=std::make_unique<SoftwareRenderer>(128,72);auto&renderer=*storage;std::ofstream report("vulkan-test.txt");if(!renderer.enableHardware()){report<<renderer.hardwareName()<<'\n';return false;}report<<renderer.hardwareName()<<'\n';bool passed=true;
 // Material checks measure the scene shader itself, before the post pass grade.
 renderer.m_gpu->setPostProcessing(false);
 // The single-source tests specify a black environment. The normal room
 // average reflects indirect light even off a black dielectric.
 renderer.m_gpu->setRoomAlbedo(0.f);
 auto check=[&](bool condition,const char* label){report<<label<<": "<<(condition?"PASS":"FAIL")<<'\n';passed&=condition;};
 // The reference display curve compresses bright values. Compare transmission
 // in linear light, before that curve, rather than dividing displayed bytes.
 auto linearLight=[](int pixel){float target=std::pow(pixel/255.f,2.2f),lo=0,hi=16;for(int i=0;i<24;++i){float x=(lo+hi)*.5f,mapped=(x*(2.51f*x+.03f))/(x*(2.43f*x+.59f)+.14f);if(mapped<target)lo=x;else hi=x;}return (lo+hi)*.5f;};

 if(glazingOnly){Texture white{1,1,{0xffffffffu}};auto draw=[&](bool pane){renderer.m_gpu->begin(128,72);renderer.m_gpu->setView(0,0,0,0,0,128.f/72.f,false,0);renderer.m_gpuFrame=true;auto triangle=[&](const Texture&t,float z){renderer.triangle3D({{-.3f,-.3f,z},0,0},{{.3f,-.3f,z},1,0},{{0,.3f,z},.5f,1},t,1);};triangle(white,2);if(pane){triangle(renderer.m_glassTexture,1.01f);triangle(renderer.m_glassTexture,1);}renderer.m_gpu->finish(renderer.m_pixels);renderer.m_gpuFrame=false;return int(renderer.m_pixels[36*128+64]&255);};int direct=draw(false),through=draw(true);float ratio=linearLight(through)/std::max(.0001f,linearLight(direct));report<<"Glazing linear-light transmission "<<ratio<<" direct "<<direct<<" through "<<through<<'\n';check(ratio>=.70f&&ratio<=.82f,"Glossy glazing preserves 70-80 percent of the room brightness");return passed;}
 static_assert(std::is_aggregate_v<Texture>);
 {
  Texture original{2,1,{0xff010203u,0xff040506u}};auto originalId=original.generation.value;
  Texture copied=original;auto copyId=copied.generation.value;Texture moved=std::move(copied);auto movedId=moved.generation.value;
  Texture assigned;auto oldAssignedId=assigned.generation.value;assigned=original;auto assignedId=assigned.generation.value;
  Texture moveAssigned;moveAssigned=std::move(moved);
  check(originalId!=copyId&&movedId==copyId&&copied.generation.value!=copyId&&assignedId!=originalId&&assignedId!=oldAssignedId&&moveAssigned.generation.value==movedId&&moved.generation.value!=movedId&&moveAssigned.pixels==original.pixels,"Texture copies create fresh generations and moves preserve the transferred atlas identity");
 }
 check(GpuRenderer::testEmissionMips(),"Every emission mip preserves linear intensity, odd edge texels, channel order and half precision");
 check(GpuRenderer::testDiffuseMips(),"Diffuse sRGB mips preserve radiance, odd borders, neutral tint, linear alpha and exact source atlases");
 check(GpuRenderer::testNormalMips(),"Normal mips preserve vector moments, coherence weights, odd edges and finite cancellation");
 check(GpuRenderer::testLampTones(),"Lamp tones: white gels keep the blackbody, gels hold luminance under their cap, packed colour slots round-trip");
 {
  std::vector<const Texture*> gameAtlases{&renderer.m_vrWristTexture,&renderer.m_water,&renderer.m_glassTexture,&renderer.m_ashfallSky,&renderer.m_coastSky,&renderer.m_coastWater,&renderer.m_muzzleFlash,&renderer.m_pumpTexture,&renderer.m_compressorTexture,&renderer.m_pipeTexture,&renderer.m_gateTexture,&renderer.m_pressureWall,&renderer.m_pressureFloor,&renderer.m_pressureMetal,&renderer.m_transferSign,&renderer.m_pumpSign,&renderer.m_controlSign,&renderer.m_surfaceSign,  &renderer.m_liftSign,&renderer.m_liftDispatch,&renderer.m_wall,&renderer.m_floor,&renderer.m_metal,&renderer.m_serviceFloor,&renderer.m_serviceCeiling,&renderer.m_officeCarpet,&renderer.m_arms,&renderer.m_weaponTexture,&renderer.m_enemyTexture,&renderer.m_waspTexture,&renderer.m_bruteTexture,&renderer.m_wingTexture,&renderer.m_medkitTexture,&renderer.m_shellsTexture,&renderer.m_nineTexture,&renderer.m_barrelTexture,&renderer.m_crateTexture,&renderer.m_concrete,&renderer.m_bulkhead,    &renderer.m_hazard,&renderer.m_chemicalSign,  &renderer.m_signRust,&renderer.m_panelMetal,&renderer.m_routePaint,&renderer.m_redPaint,&renderer.m_terminalTexture,&renderer.m_cautionSign,&renderer.m_blood,&renderer.m_wardenTexture,&renderer.m_mutantTexture,&renderer.m_consoleTexture,&renderer.m_feedSign,&renderer.m_returnSign,  &renderer.m_terrainDirt,&renderer.m_terrainRock,&renderer.m_coastSand,&renderer.m_coastRock,&renderer.m_framePaint,&renderer.m_yellowSteel,&renderer.m_redSteel,&renderer.m_paleSteel};
  for(const auto&texture:renderer.m_bloodVariants)gameAtlases.push_back(&texture);for(const auto&texture:renderer.m_hazmatTextures)gameAtlases.push_back(&texture);for(const auto&texture:renderer.m_clutterTextures)gameAtlases.push_back(&texture);for(const auto&texture:renderer.m_workerTextures)gameAtlases.push_back(&texture);for(const auto&texture:renderer.m_staffTextures)gameAtlases.push_back(&texture);for(const auto&texture:renderer.m_noticeSigns)gameAtlases.push_back(&texture);for(const auto&texture:renderer.m_serviceAreaSigns)gameAtlases.push_back(&texture);for(const auto&entry:renderer.m_facilityTextures)gameAtlases.push_back(&entry.second);for(const auto&texture:renderer.m_surfaceTextures)gameAtlases.push_back(&texture);
  std::array<uint64_t,4> statistics{};std::array<double,2> milliseconds{};bool exact=GpuRenderer::testGameDiffuseEncoding(gameAtlases,statistics,milliseconds);
  report<<"Game atlas sRGB encoding: "<<statistics[0]<<" atlases, "<<statistics[1]<<" mip channels; fast / slow "<<milliseconds[0]<<" / "<<milliseconds[1]<<" ms; byte hashes "<<statistics[2]<<" / "<<statistics[3]<<'\n';
  check(exact&&statistics[0]>80&&statistics[1]>1000000&&statistics[2]==statistics[3],"Fast sRGB encoding is byte-identical to the slow reference across every loaded non-additive game atlas");
 }

 {
  std::array<Texture,8> atlases;
  for(size_t i=0;i<atlases.size();++i){auto&t=atlases[i];t=Texture{5,3,std::vector<uint32_t>(15)};
   for(size_t p=0;p<t.pixels.size();++p)t.pixels[p]=0xff000000u|(uint32_t(30+i*19+p*3)<<16)|(uint32_t(43+i*11+p*2)<<8)|uint32_t(21+i*13+p*4);
   prepareDecal(t,true);t.normalLevels.push_back(std::vector<Point3>(15,{.2f,0,std::sqrt(.96f)}));for(const auto&level:t.mips)t.normalLevels.push_back(std::vector<Point3>(level.size(),{.2f,0,std::sqrt(.96f)}));
   t.emission.resize(15);t.relief.resize(15);t.parallaxScale=.008f;t.glossStrength=.32f;
   for(size_t p=0;p<15;++p){t.emission[p]=0xff000000u|(uint32_t(i*23+p*2)<<16)|(uint32_t(17+i*17+p*3)<<8)|uint32_t(13+i*9+p*4);t.relief[p]=uint8_t(p*17);}
  }
  GpuRenderer grouped,immediate;grouped.setPostProcessing(false);immediate.setPostProcessing(false); // Raw shader colours
  grouped.setRoomAlbedo(0.f);immediate.setRoomAlbedo(0.f);
  // Measure atlas transfers independently from the BRDF integration table.
  const auto init=grouped.uploadStatistics();
  check(init==immediate.uploadStatistics()&&init[0]>=1&&init[0]<=4&&init[1]<=init[0]&&init[2]>=1&&init[3]>0,
        "Both renderers start with the same few images of their own (the environment BRDF, and whatever has joined it since)");
  auto drawAtlases=[&](GpuRenderer&gpu){gpu.begin(128,72);gpu.setView(0,0,0,0,0,128.f/72.f,false,0);
   for(size_t i=0;i<atlases.size();++i){float x=-.36f+float(i%4)*.18f,y=-.18f+float(i/4)*.18f;
    MeshVertex a{{x,y,1},0,0},b{{x+.16f,y,1},8,0},c{{x+.16f,y+.16f,1},8,8},d{{x,y+.16f,1},0,8};std::array<Point3,2> directions{{{0,0,1},{}}};std::array<float,2> weights{.7f,0};
    gpu.submit(a,b,c,atlases[i],.8f,directions,weights,.92f,true);gpu.submit(a,c,d,atlases[i],.8f,directions,weights,.92f,true);
   }
   std::vector<uint32_t> result;gpu.finish(result);return result;
  };
  auto uploadStart=std::chrono::steady_clock::now();for(const auto&t:atlases)grouped.prepare(t);auto batchedPixels=drawAtlases(grouped);double groupedMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-uploadStart).count();
  uploadStart=std::chrono::steady_clock::now();for(const auto&t:atlases){immediate.prepare(t);immediate.flushUploads();}auto immediatePixels=drawAtlases(immediate);double immediateMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-uploadStart).count();
  auto groupedStats=grouped.uploadStatistics(),immediateStats=immediate.uploadStatistics();
  size_t coverage=std::count_if(batchedPixels.begin(),batchedPixels.end(),[&](auto p){return p!=batchedPixels.front();});
  report<<"Atlas upload submissions: grouped "<<groupedStats[1]<<", individual "<<immediateStats[1]<<"; staging allocations "<<groupedStats[2]<<" / "<<immediateStats[2]<<"; images "<<groupedStats[0]<<"; bytes "<<groupedStats[3]<<"; prepare+draw "<<groupedMs<<" / "<<immediateMs<<" ms\n";
  check(coverage>100&&batchedPixels==immediatePixels&&groupedStats[0]-init[0]==32&&groupedStats[0]==immediateStats[0]&&groupedStats[3]==immediateStats[3]&&groupedStats[1]-init[1]==1&&immediateStats[1]-init[1]==8&&groupedStats[2]-init[2]<=1&&groupedStats[2]==immediateStats[2],"Batched transfers preserve every pixel of odd diffuse, normal, emission and relief mip payloads");
  auto warmPixels=drawAtlases(grouped);check(warmPixels==batchedPixels&&grouped.uploadStatistics()==groupedStats,"Warmed atlas reuse submits no transfer work or staging allocations");
  Texture dynamic{3,5,std::vector<uint32_t>(15,0xff000000u)};grouped.prepare(dynamic);immediate.prepare(dynamic);immediate.flushUploads();std::fill(dynamic.pixels.begin(),dynamic.pixels.end(),0xffff0000u);grouped.updateDynamic(dynamic);immediate.updateDynamic(dynamic);
  auto drawDynamic=[&](GpuRenderer&gpu){gpu.begin(128,72);gpu.setView(0,0,0,0,0,128.f/72.f,false,0);gpu.submit({{-.3f,-.3f,1},.5f,.5f},{{.3f,-.3f,1},.5f,.5f},{{0,.3f,1},.5f,.5f},dynamic,1,{}, {},.22f,false);std::vector<uint32_t> pixels;gpu.finish(pixels);return pixels;};
  auto dynamicGrouped=drawDynamic(grouped),dynamicImmediate=drawDynamic(immediate);auto dynamicPixel=dynamicGrouped[36*128+64];
  check(dynamicGrouped==dynamicImmediate&&((dynamicPixel>>16)&255)>80&&(dynamicPixel&255)<2&&grouped.uploadStatistics()[2]==groupedStats[2],"Dynamic colour updates flush pending initialization safely and reuse the completed atlas staging buffer");
  auto drawDynamicMinified=[&](GpuRenderer&gpu){gpu.begin(128,72);gpu.setView(0,0,0,0,0,128.f/72.f,false,0);gpu.submit({{-.3f,-.3f,1},0,0},{{.3f,-.3f,1},64,0},{{0,.3f,1},32,64},dynamic,1,{}, {},.22f,false);std::vector<uint32_t> pixels;gpu.finish(pixels);return pixels;};
  auto minifiedDynamic=drawDynamicMinified(grouped),minifiedReference=drawDynamicMinified(immediate);auto minifiedPixel=minifiedDynamic[36*128+64];
  check(minifiedDynamic==minifiedReference&&((minifiedPixel>>16)&255)>80&&(minifiedPixel&255)<2,"Dynamic colour updates regenerate distant mip levels rather than displaying stale black wrist screens");
  {GpuRenderer abandoned;const auto initial=abandoned.uploadStatistics();abandoned.prepare(atlases[0]);Texture malformed{2,2,{0xffabcdefu}};bool rejected=false;try{abandoned.prepare(malformed);}catch(const std::runtime_error&){rejected=true;}
   check(rejected&&initial==init&&abandoned.uploadStatistics()[0]-initial[0]==4&&abandoned.uploadStatistics()[1]==initial[1],"Queued atlases and malformed payload exceptions can be torn down before any transfer submission");}
 }
 Texture red{1,1,{0xffff0000u}},blue{1,1,{0xff0000ffu}},transparent{1,1,{0x00ffffffu}},emissive{1,1,{0xff000000u}},normal{1,1,{0xffffffffu}};
 emissive.emission={0xffffffffu};normal.normalLevels={{{1,0,0}}};NormalLighting lights;lights.directions[0]={1,0,0};lights.weights[0]=1;
 auto begin=[&]{renderer.m_gpu->begin(128,72);renderer.m_gpu->setView(0,0,0,0,0,128.f/72.f,false,0);renderer.m_gpuFrame=true;};
 auto triangle=[&](const Texture&t,float z,float light=1,const NormalLighting* nl=nullptr){renderer.triangle3D({{-.3f,-.3f,z},0,0},{{.3f,-.3f,z},1,0},{{0,.3f,z},.5f,1},t,light,nl);};
 auto finish=[&]{renderer.m_gpu->finish(renderer.m_pixels);renderer.m_gpuFrame=false;return renderer.m_pixels[36*128+64]&0xffffffu;};
 auto redChannel=[](std::uint32_t p){return int((p>>16)&255);};
 auto blueChannel=[](std::uint32_t p){return int(p&255);};
 {
  Texture unpowered{2,2,{0xff647181u,0xff546071u,0xff8796a5u,0xff75818fu}};unpowered.normalLevels={{{.6f,0,.8f},{-.6f,0,.8f},{0,.6f,.8f},{0,-.6f,.8f}}};unpowered.relief={0,85,170,255};unpowered.parallaxScale=.018f;unpowered.glossStrength=.48f;
  NormalLighting zeroPower;zeroPower.directions={{{1,0,0},{0,1,0}}};zeroPower.surfaceNormal={0,0,-1};
  begin();triangle(unpowered,1,.6f,&zeroPower);finish();auto zeroFrame=renderer.m_pixels;
  begin();triangle(unpowered,1,.6f);finish();
  check(zeroFrame==renderer.m_pixels,"Zero-power opaque normal/relief materials match the no-fixture frame exactly");
  Texture unlitWater{1,1,{0xc4000000u}};unlitWater.transparent=true;unlitWater.liquid=true;unlitWater.glossStrength=.48f;unlitWater.normalLevels={{{0,0,1}}};
  begin();triangle(unlitWater,1,1,&zeroPower);auto waterReflection=finish();
  begin();triangle(unlitWater,1,1);auto noWaterFrame=finish();
  // Water used to need a lamp before it showed the sky. Now it always does, so what it is held against is the same sheet, dry.
  Texture dry=unlitWater;dry.liquid=false;begin();triangle(dry,1,1);auto dryFrame=finish();report<<"The same sheet dry "<<blueChannel(dryFrame)<<'\n';
  report<<"Liquid reflection blue / unlit "<<blueChannel(waterReflection)<<" / "<<blueChannel(noWaterFrame)<<'\n';
  check(blueChannel(waterReflection)>blueChannel(dryFrame)+2&&blueChannel(noWaterFrame)>blueChannel(dryFrame)+2,"Zero-power transparent water retains its Fresnel sky reflection");
 }
 {
  Texture diffuseSplit{2,1,{0xffffffffu,0xff000000u}},diffuseChecker{32,32,std::vector<uint32_t>(32*32)},neutralTint{3,5,std::vector<uint32_t>(15,0xff757575u)};
  for(int y=0;y<32;++y)for(int x=0;x<32;++x)diffuseChecker.pixels[size_t(y*32+x)]=((x+y)&1)?0xffffffffu:0xff000000u;
  auto expectedDiffuse=[](float radiance){float linear=radiance*.96f/1.018f*1.05f;float mapped=std::clamp((linear*(2.51f*linear+.03f))/(linear*(2.43f*linear+.59f)+.14f),0.f,1.f);return int(std::round(std::pow(mapped,1.f/2.2f)*255.f));};
  auto filteredDiffuse=[&](const Texture&t,float span,float phase){begin();renderer.m_gpu->clearDepth();MeshVertex a{{-.3f,-.3f,1},phase,phase},b{{.3f,-.3f,1},phase+span,phase},c{{.3f,.3f,1},phase+span,phase+span},d{{-.3f,.3f,1},phase,phase+span};renderer.triangle3D(a,b,c,t,1);renderer.triangle3D(a,c,d,t,1);return finish();};
  auto bilinear=filteredDiffuse(diffuseSplit,0,.5f);int expected=expectedDiffuse(.5f);
  report<<"Diffuse bilinear black/white display value: "<<blueChannel(bilinear)<<"; expected "<<expected<<'\n';
  check(std::abs(blueChannel(bilinear)-expected)<=2&&std::abs(redChannel(bilinear)-blueChannel(bilinear))<=1,"Diffuse bilinear interpolation averages 50 percent linear radiance without a colour tint");
  bool stable=true;report<<"Minified diffuse checker display values:";
  for(float phase:{0.f,.031f,.487f}){auto filtered=filteredDiffuse(diffuseChecker,64,phase);report<<' '<<blueChannel(filtered);stable&=std::abs(blueChannel(filtered)-expected)<=2&&std::abs(redChannel(filtered)-blueChannel(filtered))<=1;}
  report<<"; expected "<<expected<<'\n';check(stable,"Distant sRGB diffuse mip sampling preserves checker radiance across subtexel phases");
  float encoded=117.f/255.f,neutralLinear=std::pow((encoded+.055f)/1.055f,2.4f);auto neutralPixel=filteredDiffuse(neutralTint,64,0);
  check(std::abs(blueChannel(neutralPixel)-expectedDiffuse(neutralLinear))<=2&&redChannel(neutralPixel)==blueChannel(neutralPixel),"Uniform diffuse mip filtering preserves authored neutral sRGB tint");
 }

 {
  const auto& pc=renderer.m_facilityTextures.at("pc_1");auto source=renderer.loadTexture(192);
  bool preserved=pc.width==source.width&&pc.height==source.height&&pc.emission.size()==pc.pixels.size();size_t greenPixels=0;
  if(preserved)for(int y=0;y<pc.height;++y)for(int x=0;x<pc.width;++x){size_t i=size_t(y*pc.width+x);bool screen=x>=24&&x<=149&&y>=25&&y<=117;
   if(!screen)preserved&=pc.pixels[i]==source.pixels[i]&&pc.emission[i]==0;
   else greenPixels+=((pc.emission[i]>>8)&255)>70;
  }
  int screenFaces=0;bool bound=true;
  for(const auto& face:renderer.m_facilityMeshes[11].triangles){float x1=9999,x2=-9999,y1=9999,y2=-9999;for(const auto& v:face.v){float x=v.u*pc.width,y=v.v*pc.height;x1=std::min(x1,x);x2=std::max(x2,x);y1=std::min(y1,y);y2=std::max(y2,y);}
   if(x1<149&&x2>24&&y1<117&&y2>25){++screenFaces;bound&=&renderer.facilityTexture(11,face.part)==&pc;}
  }
  report<<"CRT source preserved "<<preserved<<" bound "<<bound<<"\n";
  report<<"PC CRT atlas: "<<greenPixels<<" green phosphor pixels, "<<screenFaces<<" screen triangles\n";
  check(preserved&&bound&&greenPixels>200&&screenFaces==2,"Native CRT display stays on its two physical screen triangles and preserves every casing/keyboard pixel");
  float u=31.5f/pc.width,v=30.5f/pc.height;
  begin();renderer.triangle3D({{-.3f,-.3f,1},u,v},{{.3f,-.3f,1},u,v},{{0,.3f,1},u,v},pc,0);auto phosphor=finish();int green=int((phosphor>>8)&255);
  check(green>80&&green>redChannel(phosphor)*1.5f&&green>blueChannel(phosphor),"Green CRT phosphor remains visible with zero ambient illumination");
 }
 begin();triangle(red,1);triangle(blue,2);auto pixel=finish();check(redChannel(pixel)>80&&blueChannel(pixel)<redChannel(pixel)/4,"Nearest surface wins depth test");
 begin();triangle(transparent,1);triangle(blue,2);pixel=finish();check((pixel&255)>215&&(pixel&0xff0000u)==0,"Alpha cutout keeps geometry behind visible");
 Texture liquid{1,1,{0xc4ff0000u}};liquid.transparent=true;
 begin();triangle(liquid,1);triangle(blue,2);pixel=finish();
 // The HDR path blends linear radiance before tone mapping, so the blue bed
 // contributes more display-space blue than the former gamma-space blend.
 report<<"HDR water blend RGB: "<<((pixel>>16)&255)<<", "<<((pixel>>8)&255)<<", "<<(pixel&255)<<'\n';
 check(((pixel>>16)&255)>150&&(pixel&255)>110&&(pixel&255)<200&&((pixel>>16)&255)>(pixel&255)+35,"Linear HDR water alpha blends the visible bed before tone mapping");
 begin();triangle(emissive,1,0);auto brightEmission=finish();check(blueChannel(brightEmission)>150,"Emission survives zero ambient illumination");
 renderer.m_emissionScale=.1f;begin();triangle(emissive,1,0);pixel=finish();
 // Match the headless capture and window composite exposure. Display-encoded
 // values are nonlinear: 10% radiance is not 10% pixel value.
 auto expectedEmission=[](float scale){float linear=1.6f*scale*1.05f;float mapped=std::clamp((linear*(2.51f*linear+.03f))/(linear*(2.43f*linear+.59f)+.14f),0.f,1.f);return int(std::round(std::pow(mapped,1.f/2.2f)*255.f));};
 report<<"Emission display values: full "<<blueChannel(brightEmission)<<", dim "<<blueChannel(pixel)<<", expected "<<expectedEmission(.1f)<<'\n';
 check(std::abs(blueChannel(pixel)-expectedEmission(.1f))<=2&&blueChannel(pixel)<blueChannel(brightEmission),"Emergency lamp emission matches linear dimming through display transform");renderer.m_emissionScale=1.f;
 // Keep uploaded source atlases alive throughout the hardware regression.
 Texture split{2,1,{0xff000000u,0xff000000u}},checker{32,32,std::vector<uint32_t>(32*32,0xff000000u)};
 {
  split.emission={0xffffffffu,0xff000000u};
  begin();renderer.triangle3D({{-.3f,-.3f,1},.5f,.5f},{{.3f,-.3f,1},.5f,.5f},{{0,.3f,1},.5f,.5f},split,0);auto bilinear=finish();
  check(std::abs(blueChannel(bilinear)-expectedEmission(.5f))<=2,"Emission bilinear interpolation averages radiance before display encoding");
  checker.emission.resize(32*32);
  for(int y=0;y<32;++y)for(int x=0;x<32;++x)checker.emission[size_t(y*32+x)]=((x+y)&1)?0xffffffffu:0xff000000u;
  bool stable=true;report<<"Distant emission checker display values:";
  for(float phase:{0.f,.031f,.487f}){begin();MeshVertex a{{-.3f,-.3f,1},phase,phase},b{{.3f,-.3f,1},phase+64,phase},c{{.3f,.3f,1},phase+64,phase+64},d{{-.3f,.3f,1},phase,phase+64};renderer.triangle3D(a,b,c,checker,0);renderer.triangle3D(a,c,d,checker,0);auto filtered=finish();report<<' '<<blueChannel(filtered);stable&=std::abs(blueChannel(filtered)-expectedEmission(.5f))<=2;}
  report<<"; expected "<<expectedEmission(.5f)<<'\n';check(stable,"Minified emission retains average brightness without phase-dependent CRT shimmer");
 }
 begin();triangle(normal,1,.5f);auto flat=finish();begin();triangle(normal,1,.5f,&lights);auto relief=finish();check((relief&255)>(flat&255),"Authored normal map affects hardware lighting");
 // A black dielectric isolates specular response from diffuse light. This also
 // verifies flat-normal materials receive the same BRDF as authored neutral maps.
 Texture roughDielectric{1,1,{0xff000000u}},smoothDielectric{1,1,{0xff000000u}},neutralDielectric{1,1,{0xff000000u}};
 roughDielectric.glossStrength=.05f;smoothDielectric.glossStrength=.48f;neutralDielectric.glossStrength=.48f;
 neutralDielectric.normalLevels={{{0,0,1}}};NormalLighting frontal;frontal.directions[0]={0,0,-1};frontal.weights[0]=1;
 {
  std::vector<uint32_t> recycledPixels;const uint32_t* sharedAddress=nullptr;uint64_t oldGeneration=0;uint32_t oldGlow=0;
  {
   Texture oldAtlas{2,1,{0xff000000u,0xff000000u}};oldAtlas.normalLevels={{{1,0,0},{1,0,0}}};oldAtlas.emission={0xffff0000u,0xffff0000u};oldAtlas.glossStrength=.48f;
   sharedAddress=oldAtlas.pixels.data();oldGeneration=oldAtlas.generation.value;begin();triangle(oldAtlas,1,0);oldGlow=finish();recycledPixels=std::move(oldAtlas.pixels);
  }
  Texture newAtlas{2,1,std::move(recycledPixels)};newAtlas.normalLevels={{{0,0,1},{0,0,1}}};newAtlas.emission={0xff0000ffu,0xff0000ffu};newAtlas.glossStrength=.48f;
  bool recycled=newAtlas.pixels.data()==sharedAddress&&newAtlas.generation.value!=oldGeneration;
  begin();triangle(newAtlas,1,0);auto newGlow=finish();
  renderer.m_emissionScale=0;begin();triangle(newAtlas,1,1,&frontal);auto newNormal=finish();renderer.m_emissionScale=1;
  check(recycled&&redChannel(oldGlow)>150&&blueChannel(oldGlow)<2&&blueChannel(newGlow)>150&&redChannel(newGlow)<2&&blueChannel(newNormal)>30,"Recycled identical pixel addresses bind fresh emission and normal maps instead of stale GPU cache entries");
 }
 begin();triangle(roughDielectric,1,1,&frontal);auto roughHighlight=finish();
 begin();triangle(smoothDielectric,1,1,&frontal);auto smoothHighlight=finish();
 begin();triangle(neutralDielectric,1,1,&frontal);auto neutralHighlight=finish();
 report<<"GGX highlight values: rough "<<blueChannel(roughHighlight)<<", smooth "<<blueChannel(smoothHighlight)<<", neutral normal "<<blueChannel(neutralHighlight)<<'\n';
 check(blueChannel(smoothHighlight)>blueChannel(roughHighlight)+3,"GGX smoothness narrows and brightens dielectric highlights");
 check(std::abs(blueChannel(neutralHighlight)-blueChannel(smoothHighlight))<=1,"Flat-normal GGX matches authored neutral normal map");
 // Magnifying a uniform black dielectric must preserve its highlight. The
 // large plane's UVs change by less than 1/300 per pixel, reproducing close
 // architectural surfaces whose valid derivative frame used to be rejected.
 auto planeHighlight=[&](float extent,float uvSpan){
  begin();
  MeshVertex a{{-extent,-extent,1},0,0},b{{extent,-extent,1},uvSpan,0},c{{extent,extent,1},uvSpan,uvSpan},d{{-extent,extent,1},0,uvSpan};
  renderer.triangle3D(a,b,c,neutralDielectric,1,&frontal);renderer.triangle3D(a,c,d,neutralDielectric,1,&frontal);
  return blueChannel(finish());
 };
 auto compactPlane=planeHighlight(.3f,1.f),largePlane=planeHighlight(2.f,1.f),smallUvPlane=planeHighlight(2.f,.05f),tinyUvPlane=planeHighlight(2.f,.0000001f),mirroredPlane=planeHighlight(2.f,-1.f),collapsedPlane=planeHighlight(2.f,0.f);
 report<<"Magnified dielectric highlight values: compact "<<compactPlane<<", large "<<largePlane<<", small UV span "<<smallUvPlane<<", tiny UV span "<<tinyUvPlane<<", mirrored "<<mirroredPlane<<", collapsed "<<collapsedPlane<<'\n';
 check(compactPlane>30&&std::abs(largePlane-compactPlane)<=1&&std::abs(smallUvPlane-compactPlane)<=1&&std::abs(tinyUvPlane-compactPlane)<=1&&std::abs(mirroredPlane-compactPlane)<=1,"Close surfaces retain GGX across magnification, small UV derivatives and mirrored UVs");
 check(collapsedPlane<3,"Collapsed UVs remain finite and do not fabricate a specular frame");
 {
  Texture skewMaterial{1,1,{0xff000000u}};skewMaterial.glossStrength=.48f;skewMaterial.normalLevels={{{.4f,.3f,std::sqrt(.75f)}}};NormalLighting skewLights;skewLights.directions[0]={.4f,.3f,-std::sqrt(.75f)};skewLights.weights[0]=1;
  auto skewPlane=[&](float shear,bool mirrorU,bool mirrorV){begin();float u=mirrorU?-1.f:1.f,v=mirrorV?-1.f:1.f;MeshVertex a{{-.3f,-.3f,1},0,0},b{{.3f,-.3f,1},u,0},c{{.3f,.3f,1},u+shear,v},d{{-.3f,.3f,1},shear,v};renderer.triangle3D(a,b,c,skewMaterial,1,&skewLights);renderer.triangle3D(a,c,d,skewMaterial,1,&skewLights);return blueChannel(finish());};
  auto reference=skewPlane(0,false,false),skewed=skewPlane(.8f,false,false),mirrorUReference=skewPlane(0,true,false),mirrorUSkewed=skewPlane(.8f,true,false),mirrorVReference=skewPlane(0,false,true),mirrorVSkewed=skewPlane(.8f,false,true);
  report<<"Orthonormal/skew GGX: "<<reference<<" / "<<skewed<<"; mirrored U "<<mirrorUReference<<" / "<<mirrorUSkewed<<"; mirrored V "<<mirrorVReference<<" / "<<mirrorVSkewed<<'\n';
  check(reference>5&&std::abs(reference-skewed)<=1&&std::abs(mirrorUReference-mirrorUSkewed)<=1&&std::abs(mirrorVReference-mirrorVSkewed)<=1,"Skewed UV charts retain the orthonormal normal/light response and mirrored axis handedness");
 }
 {
  Texture fogReceiver{1,1,{0xff000000u}};
  auto fogValue=[&](float intensity,float density,bool vertical){begin();if(vertical)renderer.m_gpu->setView(0,0,0,0,kPi*.5f,128.f/72.f,false,0);std::array<float,16> lamps{};lamps[0]=vertical?0.f:2.f;lamps[2]=3;lamps[3]=vertical?1.f:-1.f;renderer.m_gpu->setFogLights(lamps,{intensity,0,0,0});renderer.m_gpu->setAtmosphere({0,0,0,density});renderer.triangle3D({{-1,-1,4},0,0},{{1,-1,4},1,0},{{1,1,4},1,1},fogReceiver,1);renderer.triangle3D({{-1,-1,4},0,0},{{1,1,4},1,1},{{-1,1,4},0,1},fogReceiver,1);return blueChannel(finish());};
  auto full=fogValue(1,.025f,false),dim=fogValue(.2f,.025f,false),disabled=fogValue(0,.025f,false),emptyMedium=fogValue(1,0,false),vertical=fogValue(1,.025f,true);
  report<<"Shaft display values: full "<<full<<", dim "<<dim<<", disabled "<<disabled<<", zero density "<<emptyMedium<<", vertical "<<vertical<<'\n';
  check(full>dim+3&&dim>disabled+3&&disabled==0&&emptyMedium==0&&vertical>3,"Volumetric shafts follow authored power and density, remain transparent when disabled, and work along vertical rays");
 }

 // Opposed filtered normals cancel exactly. The material must retain a
 // finite fully rough lobe instead of normalizing a zero vector into NaN.
 {
  Texture opposingNormals{2,1,{0xff000000u,0xff000000u}};opposingNormals.glossStrength=.48f;opposingNormals.normalLevels={{{1,0,0},{-1,0,0}}};
  auto cancellationPlane=[&](float span){begin();MeshVertex a{{-2,-2,1},0,.5f},b{{2,-2,1},span,.5f},c{{2,2,1},span,.5f+span},d{{-2,2,1},0,.5f+span};renderer.triangle3D(a,b,c,opposingNormals,1,&frontal);renderer.triangle3D(a,c,d,opposingNormals,1,&frontal);return blueChannel(finish());};
  auto minified=cancellationPlane(1024);report<<"Cancelled normal mip highlight: "<<minified<<'\n';check(minified>4&&minified<blueChannel(smoothHighlight),"Fully cancelled normal mips remain finite and filter into a broad rough reflection");
 }
 // A plane first baked from behind must retain its physical lit hemisphere
 // when viewed from the front. The former eye-facing bake erased this highlight.
 NormalLighting backBake;backBake.directions[0]={0,0,1};backBake.weights[0]=1;backBake.surfaceNormal={0,0,1};
 begin();renderer.m_gpu->setView(2,0,0,kPi,0,128.f/72.f,false,0);renderer.m_gpu->beginStaticCache(999,1);triangle(neutralDielectric,1,1,&backBake);renderer.m_gpu->endStaticCache();finish();
 begin();renderer.m_gpu->beginStaticCache(999,1);auto cachedHemisphere=finish();
 begin();renderer.triangle3D({{.3f,-.3f,1},0,0},{{-.3f,-.3f,1},1,0},{{0,.3f,1},.5f,1},neutralDielectric,1,&frontal);auto freshHemisphere=finish();
 report<<"Opposite-side bake GGX: cached "<<blueChannel(cachedHemisphere)<<", fresh "<<blueChannel(freshHemisphere)<<'\n';
 check(std::abs(blueChannel(cachedHemisphere)-blueChannel(freshHemisphere))<=1&&blueChannel(cachedHemisphere)>30,"Static bake keeps physical normals when the first camera is behind a surface");
 // The neighbouring room can be skipped only on full coverage. A gap
 // or a box straddling the floor must remain visible.
 {
  auto& g=*renderer.m_gpu;begin();
  g.addOpaqueWall({-2,-2,-2,0,2,-2});
  g.addOpaqueWall({0,-2,-2,2,2,-2});
  check(g.behindOpaqueWall({-1,-1,-5,1,1,-4})&&
        !g.behindOpaqueWall({-1,-1,-5,1,1,-1})&&
        !g.behindOpaqueWall({-1,-1,-5,5,1,-4}),"Joined floor hides only the completely covered lower room");
  g.setView(0,0,0,0,0,128.f/72.f,false,0);
  g.addOpaqueWall({-2,-2,-2,-.1f,2,-2});g.addOpaqueWall({.1f,-2,-2,2,2,-2});
  check(!g.behindOpaqueWall({-1,-1,-5,1,1,-4}),"Floor opening survives room occlusion");
  finish();
 }
 // A static batch spanning a page break must survive suspension, worker
 // sorting, mapped writes and publication without exposing partial data.
 {
  auto& g=*renderer.m_gpu;constexpr int slot=998;
  begin();triangle(red,1);auto expected=finish();
  begin();bool fresh=g.beginStaticCache(slot,972);
  for(int i=0;i<4095;++i)triangle(red,2);
  g.pauseStaticCache();
  const bool pending=g.cachePending(slot,972)&&!g.staticCacheCurrent(slot,972);
  const bool resumed=g.beginStaticCache(slot,972);
  for(int i=0;i<3;++i)triangle(red,2);
  triangle(red,1);g.endStaticCacheLater();
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  bool installed=false;
  while(std::chrono::steady_clock::now()<deadline){
   if(g.pollStaticCache(slot)){installed=true;break;}
   std::this_thread::yield();
  }
  const bool drawn=installed&&g.drawCached(slot);
  auto actual=finish();
  check(fresh&&pending&&resumed&&drawn&&actual==expected&&expected!=0,"Paged cache resumes and publishes a complete Vulkan draw");
  g.dropStaticCache(slot);
  // The same mesh through the staging slots, at a size that takes several: the picture may not differ by a bit. Then again,
  // wanted at once with half of it on the way, and once more thrown away half way, which must leave the blocks as they were.
  if(g.useStagedStreams()){
   const auto stream=[&](std::uint64_t key){begin();g.beginStaticCache(slot,key);for(int i=0;i<90000;++i)triangle(red,2);triangle(red,1);g.endStaticCacheLater();finish();};
   const auto frames=[&](int most){for(int i=0;i<most;++i){begin();const bool ready=g.pollStaticCache(slot);finish();if(ready)return i+1;std::this_thread::sleep_for(std::chrono::milliseconds(2));}return 0;};
   stream(973);const int took=frames(2000);begin();const bool shown=g.drawCached(slot);const auto staged=finish();
   check(took>3&&shown&&staged==expected,"A map streamed to the card in pieces draws the same picture");
   stream(974);bool rushed=true;for(int i=0;i<400&&!g.streamsUnderway();++i){begin();rushed&=!g.pollStaticCache(slot);finish();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
   begin();rushed&=!g.beginStaticCache(slot,974);const auto hurried=finish();
   check(rushed&&hurried==expected,"Wanted half way, it goes up in one piece and is whole");
   stream(975);for(int i=0;i<400&&!g.streamsUnderway();++i){begin();g.pollStaticCache(slot);finish();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
   g.clearStaticCaches();for(int i=0;i<4;++i){begin();triangle(red,1);finish();}
   check(g.streamPagesUsed()==0,"Thrown away half way, it gives its memory back");
  }else report<<"No plain video memory for streams on this card: skipped\n";
 }
 // Real glazing uses its texture alpha even with a strong specular highlight.
 Texture white{1,1,{0xffffffffu}};begin();triangle(white,2);auto directGlassBackground=finish();
 begin();triangle(white,2);triangle(renderer.m_glassTexture,1.01f);triangle(renderer.m_glassTexture,1);auto throughGlass=finish();
 float glassTransmission=linearLight(blueChannel(throughGlass))/std::max(.0001f,linearLight(blueChannel(directGlassBackground)));report<<"Glazing linear-light transmission "<<glassTransmission<<" direct "<<blueChannel(directGlassBackground)<<" through "<<blueChannel(throughGlass)<<'\n';check(glassTransmission>=.70f&&glassTransmission<=.82f,"Glossy glazing preserves 70-80 percent of the room brightness");
 begin();triangle(red,1);renderer.m_gpu->clearDepth();triangle(blue,2);pixel=finish();check(blueChannel(pixel)>80&&redChannel(pixel)<blueChannel(pixel)/4,"View-model depth range remains independent");
 begin();renderer.triangle3D({{-.3f,-.1f,-.2f},0,0},{{.3f,-.1f,1},1,0},{{0,.3f,1},.5f,1},red,1);finish();size_t coverage=0;for(auto p:renderer.m_pixels)coverage+=(p&0xffffffu)!=0x0c1012u;check(coverage>100,"Near-plane clipping keeps crossing geometry");
 // Positive control with an actual reflective room. Disabling all indirect
 // specular in the shader must fail this check even if the black tests pass.
 Texture blackReceiver{1,1,{0xff000000u}};
 auto reflectRoom=[&](float albedo){renderer.m_gpu->setRoomAlbedo(albedo);begin();triangle(blackReceiver,1);return blueChannel(finish());};
 const int darkRoom=reflectRoom(0),litRoom=reflectRoom(.3f);
 check(darkRoom==0&&litRoom>darkRoom,"A black dielectric reflects a lit room and is black without incident radiance");
 renderer.m_gpu->setRoomAlbedo(-1.f);
 renderer.m_shadowBudgetLimit=10000000;
 // Compare the same lighting inputs. The first play frame can legitimately
 // lack neighbouring probe bakes. Never hide a missing pose by switching to
 // environment inspection, which omits the first-person model.
 auto settleLighting=[&](const Game& g){
  // The first draw fills the atlas. Subsequent views service only
  // three stale lamps per frame. Use the same worst-case window as the
  // lamp test below, ending on a stable image with no pending work.
  for(int pass=0;pass<40;++pass){
   const auto previous=renderer.m_pixels;
   const auto bakes=renderer.m_probeBakesTaken,captures=renderer.m_gpu->reflectionCaptures();
   renderer.render(g);
   if(!renderer.hardwareActive()){check(false,"Lighting setup retained hardware");return;}
   bool pending=false;
   for(int level:renderer.m_renderedChunks){
    auto& f=renderer.m_chunkProbes[size_t(level)].pending;
    if(f.valid()){f.wait();pending=true;}
   }
   const bool stable=previous==renderer.m_pixels;
   if(!pending&&renderer.m_probeBakesTaken==bakes&&renderer.m_gpu->reflectionCaptures()==captures&&
      !renderer.m_gpu->shadowsPending()&&!renderer.m_gpu->reflectionsPending()&&stable)return;
   if(pass==39)report<<"Light setup frame "<<pass+1<<" on map "<<g.level()<<" pending "<<pending
     <<" bakes "<<renderer.m_probeBakesTaken-bakes<<" captures "<<renderer.m_gpu->reflectionCaptures()-captures
     <<" shadows "<<renderer.m_gpu->shadowsPending()<<" reflections "<<renderer.m_gpu->reflectionsPending()
     <<" stable "<<stable<<std::endl;
  }
  check(false,"Probe and shadow work converged before the pixel comparison");
 };
 check(Mesh::testAttachedSkinning(),"Position-only skinning matches full skinning across six shotgun, four pistol and fifteen idle/punch poses");
 check(World::testCollisionCandidates(),"Spatial collision candidates match full scans across ten maps and fixture boundaries");
 for(int mode:{1,2,3,4,5,6,7,8,9}){auto scene=Game::weaponInspection(mode,.16f);report<<"Comparing pose "<<mode<<std::endl;renderer.m_animationWorker=std::make_unique<FrameWorker>();settleLighting(scene);renderer.render(scene);auto parallel=renderer.m_pixels;renderer.m_animationWorker.reset();renderer.render(scene);check(parallel==renderer.m_pixels,"Parallel arm pose matches serial reference");check(renderer.gripError()<.025f,"Hardware weapon grip remains attached");}
 // Compare both cache misses and immediate hits with the original
 // optical query. Axis-aligned and zero length segments exercise the slab
 // tolerance. The second World reuses the level but has a new generation.
 {
  LightVisibility accelerated;
  std::uint64_t previousId=0;
  int errors=0,repeats=0,open=0,blocked=0;
  for(int pass=0;pass<2;++pass){
   auto world=std::make_unique<World>(191);
   const float z=world->floorHeight(12,12);
   std::uint32_t rng=18978u;
   auto sample=[&]{rng=1664525u*rng+1013904223u;return float(rng>>8)/16777216.f;};
   for(int i=0;i<4096;++i){
    Point3 a{24*sample(),24*sample(),z+3*sample()},b{24*sample(),24*sample(),z+3*sample()};
    if(i&1)b.x=a.x;
    if(i&2)b.y=a.y;
    if(i&4)b.z=a.z;
    const bool expected=world->lightRayClear({a.x,a.y},a.z,{b.x,b.y},b.z);
    if(expected)++open;else ++blocked;
    const bool traced=accelerated.clear(*world,a,b);
    const bool cached=accelerated.clear(*world,a,b);
    ++repeats;
    if(traced!=expected||cached!=expected)++errors;
   }
   const auto id=world->lightingGeometrySerial();
   check(id&&id!=previousId,"A reloaded indoor world has a fresh lighting geometry generation");
   previousId=id;
  }
  report<<"Lamp visibility: "<<open<<" clear, "<<blocked<<" blocked, "<<repeats<<" repeated, "<<errors<<" mismatches\n";
  check(open&&blocked&&!errors,"Accelerated indoor lamp rays and exact repeats agree with the original world query");
 }
 World warehouse(16);
 // Warehouse A/B racking (rebuilt freight map): rack A1 stands at x 1.3-4.06,
 // y 3-7, posts on its corners, shelves every 3 m above the floor.
 const float floor=warehouse.floorHeight(12,3);
 check(warehouse.lightRayClear({12,3},floor+.5f,{12,15},floor+.5f),"Warehouse open aisle transmits fixture light");
 check(!warehouse.lightRayClear({1.02f,3.08f},floor+1.5f,{2.f,3.08f},floor+1.5f),"Thin rack post casts an exact shadow");
 check(warehouse.lightRayClear({1.02f,12.1f},floor+1.5f,{2.f,12.1f},floor+1.5f),"Open space beside the rack post stays lit");
 check(!warehouse.lightRayClear({2.6f,5},floor+2.8f,{2.6f,5},floor+3.3f),"A rack shelf blocks light between tiers");
 check(warehouse.lightRayClear({2.6f,2.5f},floor+1.5f,{2.6f,3.6f},floor+1.5f),"Rack bays between the beams transmit light instead of using the player hull envelope");
 check(!warehouse.fits(1.38f,3.08f,floor+1.f,.015f,false,true),"Optical rack-post query remains separate from movement collision");
 auto cachedScene=Game::mapInspection({3.5f,4.5f},0,18,0,false,0,true);renderer.render(cachedScene);auto staticFrame=renderer.m_pixels;double cacheBuildMs=renderer.m_sceneMs;auto cacheHits=renderer.m_gpu->staticCacheHits();renderer.render(cachedScene);double cacheReuseMs=renderer.m_sceneMs;report<<"Static map scene pass: build "<<cacheBuildMs<<" ms, cached "<<cacheReuseMs<<" ms\n";check(renderer.m_gpu->staticCacheHits()>cacheHits,"Static chunk VBO is reused on the next frame");check(staticFrame==renderer.m_pixels,"Cached static chunk keeps the same rendered frame at nonzero pitch");InputState turn{};turn.mouseDx=80;turn.mouseDy=12;cachedScene.update(turn,1.f/60.f);renderer.render(cachedScene);auto turnedFrame=renderer.m_pixels;cacheHits=renderer.m_gpu->staticCacheHits();renderer.render(cachedScene);check(renderer.m_gpu->staticCacheHits()>cacheHits,"Static chunk VBO survives a camera turn");check(turnedFrame==renderer.m_pixels&&turnedFrame!=staticFrame,"Cached geometry transforms correctly after a camera turn");
 // Baked shading must not depend on the camera used for first load. View B
 // through A's reused VBO must match a fresh renderer that starts directly at B.
 auto fresh=std::make_unique<SoftwareRenderer>(128,72);if(!fresh->enableHardware())return false;fresh->m_gpu->setPostProcessing(false);
 auto bakeScene=Game::mapInspection({6,3},1.85f,-4,16,false,-25,true);renderer.render(bakeScene);
 // Move only the inspection camera, preserving the world and VBO cache key.
 auto&inspectionPlayer=const_cast<Player&>(bakeScene.player());inspectionPlayer.pos={16.5f,15.f};inspectionPlayer.angle=-2.1f;inspectionPlayer.pitch=5;
 renderer.render(bakeScene);auto oppositeFrame=renderer.m_pixels;fresh->render(bakeScene);size_t bakeCameraMismatch=0;double bakeCameraError=0;
 for(size_t i=0;i<oppositeFrame.size();++i){auto a=oppositeFrame[i],b=fresh->m_pixels[i];int peak=0;for(int shift:{0,8,16}){int difference=std::abs(int((a>>shift)&255)-int((b>>shift)&255));peak=std::max(peak,difference);bakeCameraError+=difference;}bakeCameraMismatch+=peak>4;}
 report<<"Different initial camera: pixels differing by >4/255 "<<bakeCameraMismatch<<", mean channel error "<<bakeCameraError/(turnedFrame.size()*3)<<'\n';
 check(bakeCameraMismatch<turnedFrame.size()/100&&bakeCameraError/(turnedFrame.size()*3)<.5,"Physical cached normals are independent of the first-load camera");
 for(int level:{5,6,7,9,16}){
  const auto&def=chunkDefinition(WorldId::Campaign,level);auto services=Game::mapInspection(def.playerStart,.6f,-10,level,false,def.spawnHeight,true);
  renderer.m_gpu->clearStaticCaches();renderer.m_cacheFixedServices=true;settleLighting(services);
  renderer.m_gpu->clearStaticCaches();renderer.render(services);auto serviceCold=renderer.m_pixels;double serviceBuildMs=renderer.m_sceneMs;renderer.render(services);double serviceCachedMs=renderer.m_sceneMs;
  check(serviceCold==renderer.m_pixels,"Fixed service VBO remains identical on cache reuse");
  renderer.m_cacheFixedServices=false;renderer.render(services);double serviceReferenceMs=renderer.m_sceneMs;size_t changedServices=0;double serviceError=0;
  for(size_t i=0;i<serviceCold.size();++i){int peak=0;for(int shift:{0,8,16}){int d=std::abs(int((serviceCold[i]>>shift)&255)-int((renderer.m_pixels[i]>>shift)&255));peak=std::max(peak,d);serviceError+=d;}changedServices+=peak>4;}
  report<<"Service cache/reference map "<<level<<": "<<changedServices<<" pixels >4/255; mean error "<<serviceError/(serviceCold.size()*3)<<"; scene build / cached / reference "<<serviceBuildMs<<" / "<<serviceCachedMs<<" / "<<serviceReferenceMs<<" ms\n";
  check(changedServices<serviceCold.size()/100&&serviceError/(serviceCold.size()*3)<.5,"Fixed service cache preserves reference shading and visibility");
  renderer.m_cacheFixedServices=true;
  auto&camera=const_cast<Player&>(services.player());camera.angle+=.45f;camera.pitch+=8;
  renderer.render(services);auto turnedServices=renderer.m_pixels;auto hits=renderer.m_gpu->staticCacheHits();renderer.render(services);
  check(hits<renderer.m_gpu->staticCacheHits()&&turnedServices==renderer.m_pixels,"Ceiling fixtures and services retain stable cached geometry after a camera turn");
  services.giveQuestItem(Game::Flashlight);services.setState(stateId("flashlight_on"),1);renderer.render(services);auto litServices=renderer.m_pixels;renderer.render(services);
  check(litServices==renderer.m_pixels&&litServices!=turnedServices,"Cached ceiling fixtures and services respond to the moving flashlight without rebaking it");
 }
 renderer.m_cacheFixedServices=true;
 {
  auto powered=Game::mapInspection({3.5f,4.5f},0,18,0,false,0,true);renderer.m_gpu->clearStaticCaches();settleLighting(powered);auto bright=renderer.m_pixels;
  auto&lamps=const_cast<std::vector<WorldLight>&>(powered.world().lights());for(auto&lamp:lamps)lamp.intensity=.125f;
  auto builds=renderer.m_staticGeometryBuilds;settleLighting(powered);auto dim=renderer.m_pixels;renderer.render(powered);
  check(renderer.m_staticGeometryBuilds>builds&&dim==renderer.m_pixels&&dim!=bright,"Exact authored lamp power invalidates cached emission and fixture illumination");
 }
 {
  auto physics=Game::physicsInspection(0,0);auto&pane=const_cast<Breakable&>(physics.world().breakables()[0]);pane.trigger=stateId("physics_cache_pane");auto&phone=const_cast<Clutter&>(physics.clutter()[2]);phone.pos={7.4f,8.12f};settleLighting(physics);renderer.m_gpu->clearStaticCaches();renderer.render(physics);auto cold=renderer.m_pixels;auto hits=renderer.m_gpu->staticCacheHits();renderer.render(physics);
  check(cold==renderer.m_pixels&&renderer.m_gpu->staticCacheHits()>hits,"Sleeping model props reuse their per-cell cache with stable pixels");
  auto mainBuilds=renderer.m_staticGeometryBuilds,propBuilds=renderer.m_propGeometryBuilds,paneBuilds=renderer.m_breakableGeometryBuilds;
  auto&item=const_cast<Clutter&>(physics.clutter()[0]);item.sleeping=false;renderer.render(physics);
  check(renderer.m_staticGeometryBuilds==mainBuilds&&renderer.m_propGeometryBuilds==propBuilds+1&&renderer.m_breakableGeometryBuilds==paneBuilds,"Waking a prop rebuilds only its occupied cell");
  renderer.render(physics);double steadyScene=renderer.m_sceneMs;auto paneBegin=std::chrono::steady_clock::now();physics.setState(stateId("physics_cache_pane"),1);physics.update({},1.f/120);renderer.render(physics);report<<"Pane break update + render: "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-paneBegin).count()<<" ms; CPU scene "<<renderer.m_sceneMs<<" ms; steady scene "<<steadyScene<<" ms; spike "<<renderer.m_sceneMs-steadyScene<<" ms; main static builds "<<renderer.m_staticGeometryBuilds-mainBuilds<<'\n';
  check(renderer.m_staticGeometryBuilds==mainBuilds&&renderer.m_breakableGeometryBuilds==paneBuilds+1,"Breaking panes rebuilds only the breakable cache and never the main chunk");
  check(renderer.m_sceneMs-steadyScene<4,"One pane break adds under 4 ms CPU scene time");
  auto&camera=const_cast<Player&>(physics.player());camera.angle+=.3f;renderer.render(physics);auto turned=renderer.m_pixels;hits=renderer.m_gpu->staticCacheHits();renderer.render(physics);check(turned==renderer.m_pixels&&renderer.m_gpu->staticCacheHits()>hits,"Prop and pane caches stay stable after a camera turn");
 }
 {auto fixture=Game::physicsInspection(7,0);settleLighting(fixture);renderer.m_gpu->clearStaticCaches();renderer.render(fixture);auto intact=renderer.m_pixels;auto builds=renderer.m_staticGeometryBuilds;fixture.setState(stateId("fixture_inspection_break"),1);fixture.update({},1.f/120);renderer.render(fixture);check(intact!=renderer.m_pixels&&renderer.m_staticGeometryBuilds==builds,"Breaking a fixture screen updates its bounded part cache without rebuilding the chunk");}
 // Keep the material/lamp comparison independent of campaign art selection
 // and streamed switchable sources, which correctly force pixel lighting.
 auto materialMap=regression::room();materialMap->definition.playerStart={3.5f,4.5f};
 for(int y=1;y<23;++y)materialMap->layers.front().rows[y][6]='#';
 materialMap->lights.push_back({{4.5f,4.5f},2.8f,WorldLightMount::Bare,0,1.5f,10});
 Game reliefScene(regression::campaign(materialMap));const_cast<Player&>(reliefScene.player()).pitch=18;
 float reliefScale=renderer.m_pressureWall.parallaxScale;renderer.m_pressureWall.parallaxScale=0;renderer.m_gpu->clearStaticCaches();renderer.render(reliefScene);auto flatWall=renderer.m_pixels;renderer.m_pressureWall.parallaxScale=reliefScale;renderer.m_gpu->clearStaticCaches();renderer.render(reliefScene);size_t changed=0;for(size_t i=0;i<flatWall.size();++i)changed+=flatWall[i]!=renderer.m_pixels[i];report<<"Parallax material changed pixels at 128x72: "<<changed<<'\n';check(reliefScale>0&&changed>8,"Nearby wall relief changes the Vulkan image");
 {
  // Per-pixel lamps: shadow faces are drawn and the lit image departs from the bake.
  auto&lit=reliefScene;const_cast<Player&>(lit.player()).pitch=-6;
  renderer.m_gpu->clearStaticCaches();renderer.render(lit);auto baked=renderer.m_pixels;
  // Shadow faces are drawn a bounded number of lamps per frame; settle first.
  SoftwareRenderer::setPixelLighting(true);auto faces=renderer.m_gpu->shadowFacesDrawn();std::uint64_t drawn=0;
  for(int settle=0;settle<12;++settle){renderer.render(lit);auto total=renderer.m_gpu->shadowFacesDrawn()-faces;if(total==drawn)break;drawn=total;}
  auto pixel=renderer.m_pixels;renderer.render(lit);bool stable=pixel==renderer.m_pixels&&renderer.m_gpu->shadowFacesDrawn()-faces==drawn;
  size_t changed=0;for(size_t i=0;i<baked.size();++i)changed+=baked[i]!=pixel[i];
  report<<"Per-pixel lamps: "<<drawn<<" shadow faces drawn, "<<changed<<" pixels differ from the bake\n";
  check(drawn>=6&&drawn%6==0&&changed>baked.size()/20,"Per-pixel lamps draw cube shadow faces and relight the static world");
  check(stable,"Lamp shadow maps are reused on the next frame");
  // A colour gel relights the room in its colour; with the post stage on, the
  // coloured shafts and torch scatter join the shadow stage instead of scene.frag.
  auto redMap=std::make_shared<AuthoredMapData>(*materialMap);redMap->lights.back().gel={1,.1f,.06f};auto redGame=std::make_unique<Game>(regression::campaign(redMap));auto&gelled=*redGame;const_cast<Player&>(gelled.player()).pitch=-6;
  auto balance=[](const std::vector<uint32_t>&image){double r=0,g=0,b=0;for(auto p:image){r+=(p>>16)&255;g+=(p>>8)&255;b+=p&255;}return std::array<double,3>{r,g,b};};
  auto settle=[&](Game&scene){for(int i=0;i<12;++i)renderer.render(scene);return renderer.m_pixels;};
  // Post off: scene.frag's lamps and analytic shafts; post on: the shadow stage's shafts.
  {bool previousPost=SoftwareRenderer::postProcessing();
   for(bool post:{false,true}){SoftwareRenderer::setPostProcessing(post);auto w=balance(settle(lit)),g=balance(settle(gelled));
    report<<"Gel balance with post "<<(post?"on":"off")<<" (r/g, r/b): white "<<w[0]/w[1]<<", "<<w[0]/w[2]<<"; red "<<g[0]/g[1]<<", "<<g[0]/g[2]<<'\n';
    check(renderer.m_gpu->postProcessing()==post&&g[0]/g[1]>w[0]/w[1]*1.3&&g[0]/g[2]>w[0]/w[2]*1.3,post?"With the post stage on, a red gel lamp keeps its colour through the coloured shafts and grade":"A red gel lamp lights the static world red per pixel");}
   auto redPost=renderer.m_pixels;gelled.giveQuestItem(Game::Flashlight);gelled.setState(stateId("flashlight_on"),1);auto torchPost=settle(gelled);gelled.setState(stateId("flashlight_on"),0);
   auto rp=balance(redPost),tp=balance(torchPost);size_t torchChanged=0;for(size_t i=0;i<redPost.size();++i)torchChanged+=redPost[i]!=torchPost[i];
   report<<"Torch with post on changes "<<torchChanged<<" pixels\n";
   check(torchChanged>redPost.size()/20&&tp[0]+tp[1]+tp[2]>rp[0]+rp[1]+rp[2],"The torch (lighting plus shadow-stage scatter) only adds light to the post frame");
   SoftwareRenderer::setPostProcessing(previousPost);}
  SoftwareRenderer::setPixelLighting(false);
 }
 check(renderer.hardwareActive(),"Hardware remains active without fallback");report<<(passed?"PASS":"FAIL")<<": Vulkan material / depth / clipping checks\n";return passed;
}
bool SoftwareRenderer::testGpuActors(){
 std::filesystem::create_directories(".build/gpu-actor-compare");
 std::ofstream report("gpu-actor-test.txt");bool passed=true;uint64_t triangles=0;int view=0;
 auto storage=std::make_unique<SoftwareRenderer>(960,540);auto&renderer=*storage;
 if(!renderer.enableHardware())return false;
 report<<renderer.hardwareName()<<" / Vulkan 1.0 actor vertex work\n";
 auto save=[&](const std::vector<uint32_t>&pixels,const char*mode){std::ofstream out(".build/gpu-actor-compare/"+std::to_string(view)+"-"+mode+".ppm",std::ios::binary);out<<"P6\n960 540\n255\n";for(auto p:pixels){char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}};
 auto compare=[&](Game scene){
  renderer.m_gpuActorPreparation=false;renderer.render(scene);renderer.render(scene);auto reference=renderer.m_pixels;
  renderer.m_gpuActorPreparation=true;renderer.m_actorStreamWriting=false;renderer.render(scene);auto scalar=renderer.m_pixels;
  renderer.m_actorStreamWriting=true;renderer.render(scene);auto work=renderer.m_gpu->actorStatistics();triangles+=work[1];
  size_t streamChanged=0;for(size_t i=0;i<scalar.size();++i)streamChanged+=scalar[i]!=renderer.m_pixels[i];
  size_t changed=0,severe=0;uint64_t error=0;int peak=0;
  for(size_t i=0;i<reference.size();++i){int largest=0;for(int shift:{0,8,16}){int d=std::abs(int((reference[i]>>shift)&255)-int((renderer.m_pixels[i]>>shift)&255));largest=std::max(largest,d);error+=d;}changed+=largest>0;severe+=largest>8;peak=std::max(peak,largest);}
  double mean=double(error)/(reference.size()*3);
  // Shader arithmetic may move a few texture-edge samples. Large image or
  // lighting changes fail; retain paired captures for inspection on failure.
  bool same=mean<=.01&&severe<=reference.size()*.0001&&streamChanged==0;
  report<<"View "<<view<<": changed="<<changed<<" >8="<<severe<<" max="<<peak<<" mean="<<mean<<" stream_changed="<<streamChanged<<" actors="<<work[0]<<" triangles="<<work[1]<<' '<<(same?"PASS":"FAIL")<<'\n';report.flush();
  if(view<6||!same){save(reference,"cpu");save(renderer.m_pixels,"gpu");}
  passed&=same&&renderer.hardwareActive();++view;
 };
 renderer.setActorEmitCaching(false);
 for(int role=0;role<kCleanupBodies;++role)compare(Game::cleanupLayerInspection(role,0));
 for(int sample:{8,10,11,12,13})for(int role=0;role<kCleanupBodies;++role)compare(Game::cleanupLayerInspection(role,sample));
 for(int sample:{12,13})for(int role=0;role<kCleanupBodies;++role)compare(Game::cleanupLayerInspection(role,sample,1));
 for(int stage:{0,1,2,7,8,9,10,11})compare(Game::exclusionInspection(stage));
 passed&=triangles>1000;
 for(int role=0;role<kCleanupBodies;++role)for(int sample:{0,7,11}){
  renderer.setActorEmitCaching(true);renderer.m_gpu->clearActorEmitCache();
  for(float phase:{.11f,.41f,.79f}){
   auto scene=Game::cleanupLayerInspection(role,sample,0,phase);
   renderer.render(scene);auto retained=renderer.m_pixels;
   renderer.setActorEmitCaching(false);renderer.render(scene);auto live=renderer.m_pixels;
   renderer.setActorEmitCaching(true);renderer.render(scene);renderer.render(scene);
   size_t changed=0;for(size_t i=0;i<live.size();++i)changed+=live[i]!=retained[i];
   report<<"Animation phase reuse role="<<role<<" sample="<<sample<<" phase="<<phase<<" changed="<<changed<<' '<<(changed==0?"PASS":"FAIL")<<'\n';report.flush();
   passed&=changed==0&&renderer.hardwareActive();
  }
 }
 {
  auto scene=Game::cleanupLayerInspection(0,0);
  renderer.m_gpuActorPreparation=true;renderer.setActorEmitCaching(false);renderer.m_gpu->clearActorEmitCache();
  renderer.render(scene);renderer.render(scene);auto live=renderer.m_pixels;
  renderer.setActorEmitCaching(true);renderer.m_gpu->clearActorEmitCache();
  renderer.render(scene);renderer.render(scene);auto cold=renderer.m_gpu->actorStatistics();
  renderer.render(scene);auto warm=renderer.m_gpu->actorStatistics();
  size_t changed=0;for(size_t i=0;i<live.size();++i)changed+=live[i]!=renderer.m_pixels[i];
  bool reused=warm[2]>cold[2]&&changed==0;
  report<<"Idle emit reuse: hits "<<cold[2]<<"->"<<warm[2]<<" changed_pixels="<<changed<<' '<<(reused?"PASS":"FAIL")<<'\n';
  passed&=reused&&renderer.hardwareActive();
 }
 // A stale retained material must skip only its draw, including cache replay.
 {
  auto&gpu=*renderer.m_gpu;GpuRenderer::ActorMaterial stale{};stale.key=~uint64_t(0);
  MeshVertex a{{0,0,1},0,0},b{{.1f,0,1},1,0},c{{0,.1f,1},0,1};
  gpu.setActorEmitCaching(true);gpu.clearActorEmitCache();
  for(int frame=0;frame<3;++frame){
   gpu.begin(960,540);gpu.setView(0,0,0,0,0,16.f/9.f,false,0);
   auto start=gpu.actorEmitPosition();bool replay=gpu.replayActorEmit(0x1234,0x5678,0);
   if(!replay){gpu.submitActor(a,b,c,0,stale);gpu.commitActorEmit(0x1234,0x5678,start);}
   if(frame==2)passed&=replay;
   gpu.finish(renderer.m_pixels);
  }
  report<<"Missing material survives live and retained draws: PASS\n";
 }
 report<<(passed?"PASS":"FAIL")<<": GPU actor geometry/material/lighting reference; "<<triangles<<" hardware triangles\n";
 return passed;
}
bool SoftwareRenderer::testVisibility(){
 std::ofstream report("visibility-test.txt");bool passed=true;
 auto storage=std::make_unique<SoftwareRenderer>(960,540);auto&renderer=*storage;
 if(!renderer.enableHardware())return false;
 renderer.m_shadowBudgetLimit=10000000;
 int count=0;
 auto compare=[&](Game scene){
  // The reference is a settled frame: lamp shadows streamed in by a changed
  // lamp set finish over several frames by design.
  renderer.m_visibilityCulling=false;renderer.render(scene);renderer.render(scene);
  for(int frame=0;frame<40&&renderer.m_gpu->shadowsPending();++frame)renderer.render(scene);
  renderer.render(scene);auto reference=renderer.m_pixels;
  renderer.m_visibilityCulling=true;renderer.render(scene);size_t changed=0;
  for(size_t i=0;i<reference.size();++i)changed+=reference[i]!=renderer.m_pixels[i];
  if(changed){
   // Keep both frames of a mismatch for inspection.
   auto dump=[&](const std::vector<std::uint32_t>& pixels,const char* suffix){std::ofstream out("visibility-view-"+std::to_string(count)+suffix,std::ios::binary);out<<"P6\n"<<renderer.m_width<<' '<<renderer.m_height<<"\n255\n";
    for(auto p:pixels){char rgb[]={char(p>>16),char(p>>8),char(p)};out.write(rgb,3);}};
   dump(reference,"-unculled.ppm");dump(renderer.m_pixels,"-culled.ppm");
  }
  report<<"View "<<count++<<": "<<changed<<" changed pixels\n";report.flush();passed&=changed==0&&renderer.hardwareActive();
  auto retained=renderer.m_pixels;
  renderer.setPanelCaching(false);
  bool terrainEnabled=TerrainSurfaceCache::enabled.exchange(false),minimapEnabled=MinimapCache::enabled.exchange(false);
  renderer.render(scene);
  TerrainSurfaceCache::enabled=terrainEnabled;MinimapCache::enabled=minimapEnabled;
  renderer.setPanelCaching(true);
  size_t cacheChanged=0;for(size_t i=0;i<retained.size();++i)cacheChanged+=retained[i]!=renderer.m_pixels[i];
  report<<"  Terrain/minimap/panel live reference: "<<cacheChanged<<" changed pixels\n";report.flush();passed&=cacheChanged==0&&renderer.hardwareActive();
 };
 for(int stage=0;stage<12;++stage)compare(Game::exclusionInspection(stage));
 for(int level:{0,3,6,14})for(float angle:{0.f,1.57f,3.14f,4.71f}){
  const auto&def=chunkDefinition(WorldId::Campaign,level);
  compare(Game::mapInspection(def.playerStart,angle,0,level,false,def.spawnHeight,true));
 }
 for(int i=0;i<24;++i){int x=i%3==0?-11:i%3==1?renderer.m_width-41:17+i,y=i%2?-9:renderer.m_height-37;
  auto background=0xff17324au;std::fill(renderer.m_pixels.begin(),renderer.m_pixels.end(),background);
  renderer.setPanelCaching(false);renderer.wornPanel(x,y,73+i,59,i&1,i&2);auto reference=renderer.m_pixels;
  renderer.setPanelCaching(true);
  for(int pass=0;pass<2;++pass){std::fill(renderer.m_pixels.begin(),renderer.m_pixels.end(),background);renderer.wornPanel(x,y,73+i,59,i&1,i&2);passed&=reference==renderer.m_pixels;}
 }
 for(auto bounds:{std::array<int,4>{-2,-2,8,9},{renderer.m_width-3,renderer.m_height-2,10,10},{-10,20,5,5},{5,5,-3,5},{0,0,renderer.m_width,renderer.m_height},{renderer.m_width,0,3,3},{3,4,17,11},{5,5,0,10},{5,5,10,-3},{-3,2,INT_MAX,3}}){
  std::fill(renderer.m_pixels.begin(),renderer.m_pixels.end(),0xff123456u);auto reference=renderer.m_pixels;
  for(int64_t y=std::max(0,bounds[1]);y<std::min<int64_t>(renderer.m_height,int64_t(bounds[1])+bounds[3]);++y)
   for(int64_t x=std::max(0,bounds[0]);x<std::min<int64_t>(renderer.m_width,int64_t(bounds[0])+bounds[2]);++x)reference[size_t(y)*renderer.m_width+size_t(x)]=0xff765432u;
  renderer.rect(bounds[0],bounds[1],bounds[2],bounds[3],0xff765432u);passed&=reference==renderer.m_pixels;
 }
 report<<(passed?"PASS":"FAIL")<<": row rectangle fills match scalar clipping across 10 edge/empty/large-extent cases\n";
 // The blend as it was first written, one channel at a time. Ink.h does three at once and may not differ by a single step.
 {bool inkMatches=true;std::uint32_t seed=2463534242u;auto roll=[&]{seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
  for(int i=0;i<400000&&inkMatches;++i){const std::uint32_t c=roll();std::uint32_t d=roll();if(i%5==0)d=0;else if(i%5==1)d|=0xff000000u;const float alpha=i%7==0?float(roll()%1000+1)*1e-7f:i%7==1?1.f:float(roll()%100000+1)*1e-5f;
   const float below=float(d>>24)/255.f*(1-alpha),out=alpha+below;auto channel=[&](int shift){return std::uint32_t(std::clamp((float((c>>shift)&255)*alpha+float((d>>shift)&255)*below)/std::max(out,1e-4f),0.f,255.f)+.5f);};
   inkMatches=inkOver(d,inkOf(c),alpha)==((std::uint32_t(out*255.f+.5f)<<24)|(channel(16)<<16)|(channel(8)<<8)|channel(0));}
  passed&=inkMatches;report<<(inkMatches?"PASS":"FAIL")<<": interface ink matches the one-channel sums on 400,000 random blends\n";}
 // Compare against the original per-pixel path, including translucent content
 // beneath the fade and tiny alpha values below blend's normalization floor.
 bool gradientsMatch=true;int gradientCases=0;
 for(bool horizontal:{false,true})for(auto background:{0u,0x6017324au,0xff314952u})
 for(auto bounds:{std::array<int,4>{-5,-3,37,24},{renderer.m_width-12,renderer.m_height-6,23,12},{0,0,1,1},{3,4,21,0},{2,7,0,8}}){
  const auto [x,y,w,h]=bounds;
  for(auto range:{std::array<float,2>{.55f,0.f},{0.f,.8f},{.00002f,1.25f}}){
   const auto [from,to]=range;
   std::fill(renderer.m_pixels.begin(),renderer.m_pixels.end(),background);
   for(int yy=std::max(0,y);yy<std::min(renderer.m_height,y+h);++yy)
    for(int xx=std::max(0,x);xx<std::min(renderer.m_width,x+w);++xx){
     const float t=horizontal?float(xx-x)/std::max(1,w-1):float(yy-y)/std::max(1,h-1);
     renderer.blend(xx,yy,0xffe4a231u,from+(to-from)*t);
    }
   const auto expected=renderer.m_pixels;
   std::fill(renderer.m_pixels.begin(),renderer.m_pixels.end(),background);
   renderer.gradient(x,y,w,h,0xffe4a231u,from,to,horizontal);
   gradientsMatch&=expected==renderer.m_pixels;++gradientCases;
  }
 }
 report<<(gradientsMatch?"PASS":"FAIL")<<": HUD gradients against scalar blending across "<<gradientCases<<" cases\n";
 passed&=gradientsMatch;
 report<<(passed?"PASS":"FAIL")<<": retained panels preserve clipping, texture variants and eviction across 24 layouts\n";
 report<<(passed?"PASS":"FAIL")<<": opaque occlusion preserves reference pixels\n";
 return passed;
}
bool SoftwareRenderer::testPerformance(){
 using Clock=std::chrono::steady_clock;std::ofstream report("performance-test.txt");bool passed=true;
 auto measure=[&](const char* name,Game game,int frames,bool simulate,bool sweep){
  SoftwareRenderer renderer(DisplayWidth,DisplayHeight);AudioEngine audio(false);std::vector<double> timings;double updateMax=0,audioMax=0,renderMax=0;
  auto hardwareStart=Clock::now();if(!renderer.enableHardware()){report<<renderer.hardwareName()<<'\n';passed=false;return;}double prepareMs=std::chrono::duration<double,std::milli>(Clock::now()-hardwareStart).count();
  report<<renderer.hardwareName()<<" / full-resolution "<<DisplayWidth<<'x'<<DisplayHeight<<'\n';
  auto startup=Clock::now();renderer.render(game);double firstMs=std::chrono::duration<double,std::milli>(Clock::now()-startup).count();auto uploadStats=renderer.m_gpu->uploadStatistics();report<<"Hardware prepare: "<<prepareMs<<" ms; initial material upload / first frame: "<<firstMs<<" ms; total cold GPU prepare+frame: "<<prepareMs+firstMs<<" ms (startup, excluded)\n";
  report<<"Cold atlas transfers: "<<uploadStats[0]<<" images, "<<uploadStats[1]<<" submissions, "<<uploadStats[2]<<" staging allocations, "<<uploadStats[3]<<" payload bytes\n";
  for(int i=0;i<frames;++i){auto begin=Clock::now();InputState input{};
   if(sweep){input.mouseDx=11.f;input.mouseDy=std::sin(i*.13f)*1.7f;}
   if(simulate||sweep)game.update(input,1.f/60);auto updated=Clock::now();audio.update(game);auto mixed=Clock::now();renderer.render(game);auto rendered=Clock::now();
   updateMax=std::max(updateMax,std::chrono::duration<double,std::milli>(updated-begin).count());audioMax=std::max(audioMax,std::chrono::duration<double,std::milli>(mixed-updated).count());renderMax=std::max(renderMax,std::chrono::duration<double,std::milli>(rendered-mixed).count());
   timings.push_back(std::chrono::duration<double,std::milli>(Clock::now()-begin).count());
   if(timings.back()>50)report<<"Slow frame "<<i<<" phase "<<int(game.world().liftPhase())<<" time "<<game.world().liftPhaseTime()<<" height "<<game.world().liftHeight()<<" scene "<<renderer.m_sceneMs<<" GPU submission/readback "<<renderer.m_submitMs<<" ms\n";
   passed&=renderer.hardwareActive();
  }
  std::sort(timings.begin(),timings.end());double mean=std::accumulate(timings.begin(),timings.end(),0.)/frames,peak=timings.back(),p95=timings[frames*95/100];
  report<<name<<": avg "<<mean<<" ms, p95 "<<p95<<" ms, max "<<peak<<" ms, worst "<<1000/peak<<" FPS; >50ms "<<std::count_if(timings.begin(),timings.end(),[](double t){return t>50;})<<'/'<<frames<<'\n';report.flush();
  report<<"  Stage maxima: update "<<updateMax<<", audio "<<audioMax<<", render "<<renderMax<<" ms\n";report.flush();passed&=peak<=50;
 };
 measure("Foundry turn",Game::mapInspection({3.5f,4.5f},0,0,0,false,0,true),120,false,true);
 measure("Gantry turn",Game::mapInspection({7.5f,12.5f},0,0,2,false,0,true),120,false,true);
 measure("Ashfall terrain and streaming turn",Game(WorldId::Ashfall),120,true,true);
 measure("Lift entry turn",Game::mapInspection({3.5f,2},kPi*.5f,0,3,false,0,true),120,false,true);
 measure("Hazmat impact and settling",Game::hazmatInspection(3),120,true,false);
 measure("Ascent window",Game::liftInspection(5,3),240,true,false);
 measure("Jam and six-floor fall",Game::liftInspection(35,3),600,true,true);
 measure("Reactor balcony turn",Game::liftInspection(World::LiftRideComplete,2),180,false,true);
 auto combat=Game::mapInspection({18,17},kPi*.5f,0,3,false,-9,false);
 measure("Reactor active AI",combat,180,true,true);
 for(int level=6;level<10;++level){const auto& def=chunkDefinition(WorldId::Campaign,level);
  std::string name="Utility chapter "+std::to_string(level+1)+" turn";
  measure(name.c_str(),Game::mapInspection(def.playerStart,.6f,0,level,false,def.spawnHeight,false),120,true,true);
 }
 // Map 51's live intake water arcing in front of the player: hazard arcs, the sparks they spit (stepped
 // against a basin map's solids) and the light they throw, every frame; then turned away from it.
 measure("Live water arcs",Game::mapInspection({10,1.2f},kPi*.5f,-18,51,false,-999,false),120,true,false);
 measure("Live water arcs behind",Game::mapInspection({10,1.2f},kPi*1.5f,-18,51,false,-999,false),120,true,false);
 // The electricity's own share of those frames, and of map 36's pulsed floor with its plant powered: the
 // frame's scene worked out, sparks stepped and bolts built into quads (counted, not rasterised).
 for(int level:{51,36}){auto g=level==51?Game::mapInspection({10,1.2f},kPi*.5f,-18,51,false,-999,false):Game::mapInspection({12.9f,17.4f},-kPi*.5f,-12,36,false,-999,false);
  if(level==36)g.setState(stateId("pwr_gen_online"),1);double worst=0,total=0;long quads=0,sparks=0,bolts=0;constexpr int frames=240;
  for(int i=0;i<frames;++i){g.update({},1.f/60);const auto&p=g.player();auto begin=Clock::now();
   auto stats=ElectricFx::draw(g,g.level(),{p.pos.x,p.pos.y,p.z+p.eye},1.f/Projection{float(DisplayWidth)/DisplayHeight}.focal(float(DisplayWidth)),[&](Point3,Point3,Point3,Point3,const Texture&,float){++quads;});
   const double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();total+=ms;worst=std::max(worst,ms);sparks+=stats.sparks;bolts+=stats.bolts;}
  report<<"Electricity on map "<<level<<": avg "<<total/frames<<" ms, max "<<worst<<" ms a frame; "<<sparks/frames<<" sparks, "<<bolts/frames<<" bolts, "<<quads/frames<<" quads a frame\n";report.flush();passed&=total/frames<=2;
 }
 // The whole frame (update and render) with the electricity drawn and lit, drawn alone, and not there,
 // in turns of twelve frames (the last eight timed, the GPU's late work settled), so the machine's load
 // falls on all three alike: what it costs is the medians' difference.
 for(int level:{51,36}){SoftwareRenderer renderer(DisplayWidth,DisplayHeight);if(!renderer.enableHardware()){passed=false;break;}
  auto g=level==51?Game::mapInspection({10,1.2f},kPi*.5f,-18,51,false,-999,false):Game::mapInspection({12.9f,17.4f},-kPi*.5f,-12,36,false,-999,false);if(level==36)g.setState(stateId("pwr_gen_online"),1);
  std::array<std::vector<double>,3> times;for(int i=0;i<30;++i){g.update({},1.f/60);renderer.render(g);}
  for(int turn=0;turn<30;++turn){electric::shown=2-turn%3;for(int i=0;i<12;++i){auto begin=Clock::now();g.update({},1.f/60);renderer.render(g);if(i>=4)times[size_t(electric::shown)].push_back(std::chrono::duration<double,std::milli>(Clock::now()-begin).count());}}
  electric::shown=2;auto median=[](std::vector<double> v){std::sort(v.begin(),v.end());return v[v.size()/2];};const double lit=median(times[2]),drawn=median(times[1]),none=median(times[0]);
  report<<"Electricity's cost on map "<<level<<" (frame medians): drawn and lit "<<lit<<" ms, drawn unlit "<<drawn<<" ms, none "<<none<<" ms; it costs "<<lit-none<<" ms\n";report.flush();passed&=lit-none<=2;
 }
 // Compare exact output with deck occlusion disabled. Geometry remains present;
 // the optimization must not change what is visible through shaft openings.
 SoftwareRenderer reference(DisplayWidth,DisplayHeight);reference.enableHardware();reference.m_shadowBudgetLimit=10000000;
 for(int view=0;view<6;++view){auto scene=view<3?Game::liftInspection(float(view)*14,3):view==3?Game::liftInspection(World::LiftRideComplete,2):Game::mapInspection({20,15},kPi*.5f,view==4?65.f:-65.f,3,false,-7.5f,true);
  // Warm the static chunk cache before comparing the two visibility modes;
  // the first render also builds lighting and is a different workload.
  reference.m_visibilityCulling=true;reference.render(scene);auto coldFrame=reference.m_pixels;reference.render(scene);auto optimized=reference.m_pixels;
  size_t coldDifference=0;for(size_t i=0;i<optimized.size();++i)coldDifference+=optimized[i]!=coldFrame[i];report<<"Cold/warm view "<<view<<": "<<coldDifference<<" changed pixels\n";passed&=coldDifference==0;
  reference.m_visibilityCulling=false;reference.render(scene);size_t changed=0;
  for(size_t i=0;i<optimized.size();++i)changed+=optimized[i]!=reference.m_pixels[i];
  report<<"Culling/reference view "<<view<<": "<<changed<<" changed pixels\n";report.flush();passed&=changed==0;
 }
 report<<(passed?"PASS":"FAIL")<<": 50 ms total update/audio/render budget; conservative culling equivalence.\n";return passed;
}
bool SoftwareRenderer::testCablePerformance(){
 using Clock=std::chrono::steady_clock;std::ofstream report("diagnostics/pixel-compare/cable-vaults-layout-pass/cable-performance.txt");
 Game game=Game::mapInspection({13.f,6.8f},kPi*.5f,-8.f,6,false,-9.f,false);
 SoftwareRenderer renderer(DisplayWidth,DisplayHeight);if(!renderer.enableHardware()){report<<renderer.hardwareName()<<"\n";return false;}
 std::vector<double> wall,scene,submit;wall.reserve(90);scene.reserve(90);submit.reserve(90);
 for(int frame=0;frame<100;++frame){InputState look{};look.mouseDx=frame<10?0.f:2.f;look.mouseDy=std::sin(frame*.13f);game.update(look,1.f/60.f);
  auto start=Clock::now();renderer.render(game);double elapsed=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
  if(frame>=10){wall.push_back(elapsed);scene.push_back(renderer.m_sceneMs);submit.push_back(renderer.m_submitMs);}
 }
 auto stats=[](std::vector<double>&values){std::sort(values.begin(),values.end());return std::array<double,3>{std::accumulate(values.begin(),values.end(),0.0)/values.size(),values[values.size()*95/100],values.back()};};
 auto w=stats(wall),s=stats(scene),g=stats(submit);
 report<<renderer.hardwareName()<<" / "<<DisplayWidth<<'x'<<DisplayHeight<<" / active Map 6 sump sweep\n"
       <<"wall avg/p95/max: "<<w[0]<<" / "<<w[1]<<" / "<<w[2]<<" ms\n"
       <<"scene-build avg/p95/max: "<<s[0]<<" / "<<s[1]<<" / "<<s[2]<<" ms\n"
       <<"GPU submit+readback avg/p95/max: "<<g[0]<<" / "<<g[1]<<" / "<<g[2]<<" ms\n";
 return w[1]<=50.f;
}
}

namespace retro {
// --each-test=scene-reuse (lab: engine.scene-reuse). The builder's preview builds one game after another
// with one renderer. A new game can sit at the address the last one had, with the same tiles, the same
// lamps and the same edit count; the baked map geometry was keyed on the world's address, so the new scene
// kept drawing the old one's fixtures: crates and barrels the map did not hold, which nothing could delete.
// Scene A (crates and barrels in a row on a blank outdoor map) is drawn, destroyed, and scene B (the same
// map without them) is built in A's own memory and drawn by the same renderer: it must match B drawn by a
// fresh renderer, and not A.
bool SoftwareRenderer::testSceneReuse(std::ostream& report){
 auto pack=[](bool props){
  std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Scene reuse|0\n"
   "MAP|0|Map|0|0|12|3|0|1|4.5|0.34|brutal_wasteland|0|0|0|0|0|-1|0|0|1.570796|0|0\nLAYER|0|0|Ground floor|0|0\n";
  for(int y=0;y<24;++y)t+="ROW|0|0|"+std::to_string(y)+"|"+std::string(24,'.')+"\n";
  t+="LIGHT|0|12|12|4.3|0|0|2|24|4000\nTERRAIN|2026|1|2.5|30|0.45\n";
  if(props)for(int i=0;i<7;++i){const bool crate=i<4;const int x=9+i;
   t+="FIXTURE|0|"+std::to_string(crate?model::ind_crate:model::ind_barrel)+"|"+std::to_string(x)+"|7|0|"+(crate?"0.81|0.81|0.81":"0.53|0.56|0.95")+"|0|1\n";}
  return t+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";};
 const bool probes=lightProbes();setLightProbes(false);
 struct Restore{bool on;~Restore(){setLightProbes(on);}}restore{probes};
 auto draw=[](SoftwareRenderer& r,const Game& g){for(int i=0;i<4;++i)r.render(g);return std::vector<std::uint32_t>(r.pixels(),r.pixels()+size_t(DisplayWidth)*size_t(DisplayHeight));};
 auto differing=[](const std::vector<std::uint32_t>& a,const std::vector<std::uint32_t>& b){size_t n=0;
  for(size_t i=0;i<a.size()&&i<b.size();++i){int d=0;for(int shift:{0,8,16})d=std::max(d,std::abs(int((a[i]>>shift)&255)-int((b[i]>>shift)&255)));n+=d>24;}return n;};
 auto withProps=loadCustomCampaignText(pack(true),"scene-a.rmc"),bare=loadCustomCampaignText(pack(false),"scene-b.rmc");
 auto reused=std::make_unique<SoftwareRenderer>(DisplayWidth,DisplayHeight),fresh=std::make_unique<SoftwareRenderer>(DisplayWidth,DisplayHeight);
 if(!reused->enableHardware(nullptr)||!fresh->enableHardware(nullptr)){report<<"FAIL: the offscreen Vulkan renderer is unavailable\n";return false;}
 reused->setEnvironmentInspection(true);fresh->setEnvironmentInspection(true);
 // One block of memory for both games, so B is built exactly where A was.
 void* memory=::operator new(sizeof(Game),std::align_val_t(alignof(Game)));
 struct Free{void* p;~Free(){::operator delete(p,std::align_val_t(alignof(Game)));}}freeMemory{memory};
 Game* a=new(memory) Game(withProps);a->update({},1.f/60);
 const auto pictureA=draw(*reused,*a);
 const World* worldA=&a->world();const auto epochA=a->renderEpoch(),revisionA=a->staticRevision(0);const auto serialA=a->renderSerial();
 std::string tilesA;for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;++x)tilesA+=a->world().tile(x,y);
 const size_t fixturesA=a->world().fixtures().size();
 a->~Game();
 Game* b=new(memory) Game(bare);
 struct Destroy{Game* g;~Destroy(){g->~Game();}}destroyB{b};
 b->update({},1.f/60);
 std::string tilesB;for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;++x)tilesB+=b->world().tile(x,y);
 bool ok=true;auto check=[&](bool good,const std::string& what){ok&=good;report<<(good?"PASS: ":"FAIL: ")<<what<<'\n';};
 check(fixturesA==7&&b->world().fixtures().empty(),"scene A holds the seven crates and barrels, scene B none");
 check(&b->world()==worldA&&b->renderEpoch()==epochA&&b->staticRevision(0)==revisionA&&tilesA==tilesB,
  "B sits where A was: the same world address, render epoch, edit count and tiles (what an address key could not tell apart)");
 check(b->renderSerial()!=serialA,"B is a different game to the renderer (its own render serial)");
 const auto pictureB=draw(*reused,*b),reference=draw(*fresh,*b);
 const size_t fromA=differing(pictureA,reference),stale=differing(pictureB,reference),pixels=reference.size();
 report<<"pixels that differ: A against B "<<fromA<<", B on the reused renderer against B on a fresh one "<<stale<<" of "<<pixels<<'\n';
 check(fromA>400,"the crates and barrels are in A's picture");
 check(stale<=pixels/400,"B on the renderer that drew A shows none of A's crates and barrels");
 report<<(ok?"PASS":"FAIL")<<": a scene built where the last one was draws only its own content\n";
 return ok;
}
}
