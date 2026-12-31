#include "../game/Stride.h"
#include "LookTuning.h"
#include "LeadedGlass.h"
#include "ShadowFilm.h"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "BoxSurfaces.h"
#include "ExteriorLighting.h"
#include "ShapeCulling.h"
#include "DistantGround.h"
#include "LightVisibility.h"
#include <chrono>
#include "SoftMesh.h"
#include "Growths.h"
#include "../game/Growth.h"
#include "../game/physics/PropBodies.h"
#include "Materials.h"
#include "Wetness.h"
#include "../world/SkinbotRig.h"
#include "../game/CreatureAnimation.h"
#include "../world/ModelIds.h"
#include "../world/GlassFracture.h"
#include "../world/Primitives.h"
#include "Projection.h"
#include "RenderProfile.h"
#include "../core/FrameProfile.h"
#include "../core/Tune.h"
#include "SoftwareRenderer.h"
#include "GpuRenderer.h"
#include "ElectricFx.h"
#include "GoreFx.h"
#include "EyeShine.h"
#include "Humanoid.h"
#include "../game/GetUp.h"
#include "Limber.h"
#include "Particles.h"
#include "WaterRipples.h"
#include "../core/Tune.h"
#include "../vr/VrRuntime.h"
#include <algorithm>
#include <bit>
#include <map>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <mutex>
namespace retro {
// Skin and clothes that have been on fire: black in patches first and then all over, by where they are on the sheet (so it
// stays put on whoever is wearing it).
static void charSkin(MeshTriangle& face,float burnt){const float charred=std::clamp(1.7f*std::sqrt(burnt),0.f,1.7f);
 for(auto& v:face.v){const float n=.5f+.25f*std::sin(v.u*29.f+v.v*13.f)+.25f*std::sin(v.v*37.f-v.u*11.f);v.light*=1-.93f*std::clamp(charred-n*.7f,0.f,1.f);}}
const SoftwareRenderer::Texture& SoftwareRenderer::lookFace(const Texture& base,const EntityTraits& look){
 if(!look.tinted&&look.emissive<=0)return base;
 auto bits=[](float v){return std::uint64_t(std::lround(std::clamp(v,0.f,8.f)*255));};
 std::uint64_t key=std::uint64_t(reinterpret_cast<std::uintptr_t>(&base))*1099511628211ull;
 for(float f:{look.tint.x,look.tint.y,look.tint.z,look.emissive})key=(key^bits(f))*1099511628211ull;
 auto found=m_lookFaces.find(key);if(found!=m_lookFaces.end())return found->second;
 Texture face=base;
 // Texels are display-encoded: the tint multiplies them as written (a grey crate tinted
 // 1,0.4,0.4 reads red), each channel held to 255.
 auto tint=[&](std::uint32_t p){unsigned c[3]={(p>>16)&255u,(p>>8)&255u,p&255u};const float k[3]={look.tint.x,look.tint.y,look.tint.z};
  for(int i=0;i<3;++i)c[i]=unsigned(std::min(255.f,float(c[i])*k[i]+.5f));return (p&0xff000000u)|(c[0]<<16)|(c[1]<<8)|c[2];};
 if(look.tinted){for(auto& p:face.pixels)p=tint(p);for(auto& level:face.mips)for(auto& p:level)p=tint(p);}
 if(look.emissive>0){
  // It glows in its own (tinted) colour, `emissive` times its texel, over what it already gave off.
  if(face.emission.size()!=face.pixels.size())face.emission.assign(face.pixels.size(),0xff000000u);
  for(size_t i=0;i<face.pixels.size();++i){const auto p=face.pixels[i],e=face.emission[i];unsigned c[3];
   for(int k=0;k<3;++k){const int shift=16-8*k;c[k]=unsigned(std::min(255.f,float((e>>shift)&255u)+float((p>>shift)&255u)*look.emissive));}
   face.emission[i]=0xff000000u|(c[0]<<16)|(c[1]<<8)|c[2];}}
 return m_lookFaces.emplace(key,std::move(face)).first->second;
}
// A lamp in another colour (a creature's eyeshine=, when it has a lamp for an eye).
const SoftwareRenderer::Texture& SoftwareRenderer::glowFace(const Texture& base,int rgb){
 const std::uint64_t key=(std::uint64_t(reinterpret_cast<std::uintptr_t>(&base))*1099511628211ull^std::uint64_t(rgb))*1099511628211ull+1;
 const auto found=m_lookFaces.find(key);if(found!=m_lookFaces.end())return found->second;
 Texture face=base;for(auto& p:face.emission){const unsigned lit=std::max({(p>>16)&255u,(p>>8)&255u,p&255u});p=0xff000000u;for(int k=0;k<3;++k)p|=(lit*((unsigned(rgb)>>(8*k))&255u)/255u)<<(8*k);}
 return m_lookFaces.emplace(key,std::move(face)).first->second;
}
const SoftwareRenderer::Texture& SoftwareRenderer::lookedTexture(int model,int part,const EntityTraits* look){
 if(!look)return facilityTexture(model,part);
 const Texture& base=look->texture>=0&&look->texture<int(m_facilityMeshes.size())?facilityTexture(look->texture,0):facilityTexture(model,part);
 return look->looks()?lookFace(base,*look):base;
}
const SoftwareRenderer::Texture& SoftwareRenderer::lampFace(const Texture& base,Point3 tone){
 const float peak=std::max({tone.x,tone.y,tone.z,1e-4f});
 // Emission bytes are display-encoded: the linear filter goes in as its 1/2.2 power.
 const std::array<float,3> filter{std::pow(tone.x/peak,1/2.2f),std::pow(tone.y/peak,1/2.2f),std::pow(tone.z/peak,1/2.2f)};
 std::uint64_t key=std::uint64_t(reinterpret_cast<std::uintptr_t>(&base))*1099511628211ull;
 for(float f:filter)key=(key^std::uint64_t(std::lround(f*63)))*1099511628211ull;
 auto found=m_lampFaces.find(key);if(found!=m_lampFaces.end())return found->second;
 Texture face=base;
 // Each texel keeps its brightness (its peak channel, the brightest raised to
 // full) and takes the lamp's colour.
 unsigned brightest=1;for(auto p:face.emission)brightest=std::max({brightest,(p>>16)&255u,(p>>8)&255u,p&255u});
 for(auto&p:face.emission){float level=float(std::max({(p>>16)&255u,(p>>8)&255u,p&255u}))*255.f/float(brightest);unsigned c[3];for(int i=0;i<3;++i)c[i]=unsigned(std::lround(level*filter[size_t(i)]));p=(p&0xff000000u)|(c[0]<<16)|(c[1]<<8)|c[2];}
 return m_lampFaces.emplace(key,std::move(face)).first->second;
}
// First-person weapon meshes are normalized to their physical footprint, not
// to the player collision height. Scaling them with the taller world hull
// made a standard rifle render almost two metres long on screen.
namespace {
constexpr float kViewModelScale=1.15f;
// The viewmodel frames its arms about this rig-space point: the centre of the
// original arm rig's default (relax) pose. Fixed, so a different arm mesh
// (Claire's own, resource 111) keeps the tuned shoulders, grips and framing.
constexpr Point3 kArmsRigCenter{0.f,1.515185f,.171566f};
// Shotgun wrist offsets from the trigger and support sockets (view units).
// Claire's right hand closes round the stock's wrist behind the trigger guard,
// her left at the back of the fore-end, as far as her reach holds it through sway and recoil.
// Sockets in the Remington's own coordinates: the right hand on the stock's
// narrow wrist behind the trigger guard (z 1.0-1.5), the left on the rear half
// of the pump's wooden fore-end (z -3.0 to -1.5, measured from the model).
constexpr Point3 kTriggerSocket{.02f,.70f,1.10f},kSupportSocket{-.064f,1.10f,-2.30f};
constexpr Point3 kTriggerWrist{.045f,-.035f,-.04f},kSupportWrist{-.085f,-.01f,-.03f};
// The shotgun's hands keep the frames the rig was tuned to (trigger palm to
// the stock, support palm up under the fore-end); the trigger elbow points out
// and a little down, as a shouldered long gun is held, instead of folding down
// under the gun with the forearm stood upright and the wrist wrung.
const Mesh::ArmHold kShotgunHoldDefault{{Point3{0,.65f,.76f},Point3{-.95f,0,.312f}},{Point3{1,0,0},Point3{0,1,0}},2,{Point3{-1.f,-.3f,-.25f},Point3{}},{false,true},.5f};
// RAWMETAL_SHOTGUN_HANDS ("fRx fRy fRz pRx pRy pRz fLx fLy fLz pLx pLy pLz
// eRx eRy eRz eLx eLy eLz swingLeft roll") and RAWMETAL_SHOTGUN_SOCKETS ("tx ty tz
// sx sy sz") override the hand frames and sockets for tuning.
Mesh::ArmHold shotgunHold(){Mesh::ArmHold h=kShotgunHoldDefault;if(const char*e=std::getenv("RAWMETAL_SHOTGUN_HANDS")){float v[20];
 if(std::sscanf(e,"%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f",v,v+1,v+2,v+3,v+4,v+5,v+6,v+7,v+8,v+9,v+10,v+11,v+12,v+13,v+14,v+15,v+16,v+17,v+18,v+19)==20){
  h.forward={Point3{v[0],v[1],v[2]},Point3{v[6],v[7],v[8]}};h.palm={Point3{v[3],v[4],v[5]},Point3{v[9],v[10],v[11]}};
  h.elbow={Point3{v[12],v[13],v[14]},Point3{v[15],v[16],v[17]}};h.swingOnly={false,v[18]>.5f};h.forearmRoll=v[19];}}return h;}
Point3 shotgunSocket(bool support){Point3 t=kTriggerSocket,sp=kSupportSocket;if(const char*e=std::getenv("RAWMETAL_SHOTGUN_SOCKETS"))std::sscanf(e,"%f %f %f %f %f %f",&t.x,&t.y,&t.z,&sp.x,&sp.y,&sp.z);return support?sp:t;}
// Where the shotgun and her arms sit in view space (chosen from a sweep so the
// stock clears the frame, the gun and arms sit as close as her fists do, the
// trigger elbow bends at about 57% of her reach
// and the support arm at 89%, with room for sway and recoil): the gun's centre, the arm
// rig's centre, the gun turned in toward the crosshair (radians), and the
// wrist offsets from the trigger and support sockets. RAWMETAL_SHOTGUN_VIEW
// ("gx gy gz ax ay az toe tx ty tz sx sy sz scale tilt roll") overrides it for tuning.
struct ShotgunView{Point3 gun{.16f,-.18f,.64f},arms{.20f,-.30f,.38f};float toe=.08f;Point3 trigger=kTriggerWrist,support=kSupportWrist;float scale=1.3f;float tilt=0,roll=0;};   // scale: the gun and her arms at the size of her body under them
ShotgunView shotgunLayout(ShotgunView v,const char*variable){if(const char*e=std::getenv(variable))std::sscanf(e,"%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f",&v.gun.x,&v.gun.y,&v.gun.z,&v.arms.x,&v.arms.y,&v.arms.z,&v.toe,&v.trigger.x,&v.trigger.y,&v.trigger.z,&v.support.x,&v.support.y,&v.support.z,&v.scale,&v.tilt,&v.roll);
 // The whole assembly grows about the arm rig's centre: gun, sockets and arms
 // keep their proportions, so the reach and the grip are unchanged.
 v.gun=v.arms+(v.gun-v.arms)*v.scale;v.trigger=v.trigger*v.scale;v.support=v.support*v.scale;return v;}
// Hip: the gun's axis runs from off the bottom-right, the stock tucked under
// her shoulder, to the crosshair. Aimed (right mouse): square to the view, the
// bead and the receiver's top on the crosshair. RAWMETAL_SHOTGUN_AIM tunes the
// aimed layout as RAWMETAL_SHOTGUN_VIEW does the hip.
ShotgunView shotgunView(float aim=0){
 ShotgunView hip{};hip.gun={.172f,-.186f,.570f};hip.arms={.212f,-.306f,.402f};hip.toe=.26f;hip.tilt=.18f;
 ShotgunView sights{};sights.gun={.043f,-.191f,.500f};sights.arms={.083f,-.311f,.332f};sights.toe=0;sights.tilt=0;   // centre ends at (.031,-.155,.55): bore on the crosshair line
 hip=shotgunLayout(hip,"RAWMETAL_SHOTGUN_VIEW");if(aim<=0)return hip;
 sights=shotgunLayout(sights,"RAWMETAL_SHOTGUN_AIM");const float t=aim*aim*(3-2*aim);
 auto mix=[&](Point3 a,Point3 b){return a+(b-a)*t;};ShotgunView v=hip;
 v.gun=mix(hip.gun,sights.gun);v.arms=mix(hip.arms,sights.arms);v.trigger=mix(hip.trigger,sights.trigger);v.support=mix(hip.support,sights.support);
 v.toe=hip.toe+(sights.toe-hip.toe)*t;v.tilt=hip.tilt+(sights.tilt-hip.tilt)*t;v.roll=hip.roll+(sights.roll-hip.roll)*t;v.scale=hip.scale+(sights.scale-hip.scale)*t;return v;}
// Toe turns the muzzle in toward the crosshair; tilt raises it, dropping the stock.
Point3 shotgunPlace(const ShotgunView&v,Point3 p){const float c=std::cos(v.toe),sn=std::sin(v.toe),tc=std::cos(v.tilt),ts=std::sin(v.tilt),rc=std::cos(v.roll),rs=std::sin(v.roll);
 // Roll turns the receiver's side toward the eye (about the bore), then tilt
 // raises the muzzle, then toe turns it in.
 const float x=p.x*rc-p.y*rs,y=p.x*rs+p.y*rc,z=-p.z;const float y2=y*tc+z*ts,z2=-y*ts+z*tc;return Point3{x*c+z2*sn+v.gun.x,y2+v.gun.y,-x*sn+z2*c+v.gun.z};}
// Claire's textures (resources 2302-2311, in this order) by FBX material name:
// her body and her first-person arms both carry her materials.
static int claireMaterial(const Mesh&mesh,int part){
 static constexpr const char* kit[]={"KitBody","KitSuit","KitHair","KitLashes","KitHands","KitNails"};
 if(part>=0&&size_t(part)<mesh.materialNames.size())for(int m=0;m<6;++m)if(mesh.materialNames[size_t(part)].find(kit[m])!=std::string::npos)return m;
 static constexpr const char* materials[]={"SOCKS","BELTS","PANTS","BOOTS","VEST","SKIRT","JACKET","MASK","EYES","HAIR"};
 if(part>=0&&size_t(part)<mesh.materialNames.size())for(int m=0;m<10;++m)if(mesh.materialNames[size_t(part)].find(materials[m])!=std::string::npos)return m;
 return -1;
}
// How a gun-holding civilian's baked body takes the arm attachment, in its
// rest-OBJ space (civilianActorBody order: Worker, then the five staff).
// Joints are the FBX RightArm/LeftArm, ForeArm and Hand in the pose that
// RawMetalClutterImport --skin-rest exports (its listing prints them); palms
// point from Hand toward Middle1 (Index1 where the rig has no Middle1).
// `unit` is the rest height over the Worker's 1.632, scaling the mask's
// distances; the torso axis splits the sides and the band bounds arm
// vertices: from .26 units below the wrists (bare fingers hang to about .24;
// the light suit's gloves follow by material) to .17 above the shoulders.
// Bare hands have no glove material: `fingers` extends the arm chain from the
// wrist along the palm (fingertips at Hand + palm * fingers) so the whole hand
// joins the grip. The Worker keeps its original hand-tuned values.
struct CivilianRig {std::array<Point3,2> shoulders,elbows,hands,palms;float torsoX,torsoZ,sideSplit,bandLow,bandHigh,pullStart,unit,fingers;};
constexpr std::array<CivilianRig,6> kCivilianRigs{{
 {{{{-.299655f,1.128231f,.062529f},{.175621f,1.137175f,.208664f}}},{{{-.320979f,1.004710f,-.043664f},{.235904f,.985455f,.190558f}}},{{{-.455896f,.685732f,-.040689f},{.244775f,.711805f,.402681f}}},
  {{{-.017374f,-.105655f,.031950f},{.020742f,-.075568f,.078422f}}},-.085f,.10f,-.1f,.55f,1.30f,.66f,1.f,0},
 {{{{-0.547253f,3.60615f,-0.0740935f},{0.312347f,3.60615f,-0.0846731f}}},{{{-0.713854f,2.99819f,-0.00719324f},{0.478948f,2.99819f,-0.00706265f}}},{{{-0.817165f,2.39903f,0.22525f},{0.58226f,2.39903f,0.22548f}}},
  {{{-0.0629246f,-0.272458f,0.127924f},{0.0649639f,-0.273789f,0.124002f}}},-0.117453f,-0.0555683f,-0.117453f,1.67221f,4.08138f,2.59672f,2.79547f,2.2f},
 {{{{-0.49371f,3.55719f,-0.0917704f},{0.299881f,3.55719f,-0.0909463f}}},{{{-0.734385f,2.93329f,-0.11308f},{0.540556f,2.93329f,-0.118474f}}},{{{-0.835041f,2.29881f,-0.0457228f},{0.641212f,2.29881f,-0.0424704f}}},
  {{{-0.0161463f,-0.290415f,0.0870152f},{0.024676f,-0.292103f,0.0789926f}}},-0.0969143f,-0.063972f,-0.0969143f,1.58121f,4.02639f,2.5045f,2.76f,2.2f},
 {{{{-0.41536f,3.685f,-0.0267333f},{0.327459f,3.685f,-0.0300128f}}},{{{-0.687445f,3.17155f,-0.0157767f},{0.599544f,3.17155f,-0.0117012f}}},{{{-0.944825f,2.62909f,0.00320618f},{0.856924f,2.62909f,0.0011927f}}},
  {{{-0.19006f,-0.239095f,0.0249561f},{0.197376f,-0.233138f,0.0245304f}}},-0.0439507f,-0.0198611f,-0.0439507f,1.90475f,4.15861f,2.71382f,2.78592f,2.2f},
 {{{{-0.455447f,3.66273f,-0.0464635f},{0.343809f,3.66273f,-0.0446663f}}},{{{-0.846065f,3.11828f,-0.0595233f},{0.734426f,3.11828f,-0.0570286f}}},{{{-1.19234f,2.65597f,-0.0651441f},{1.0807f,2.65597f,-0.0655766f}}},
  {{{-0.159059f,-0.26061f,0.0216822f},{0.154528f,-0.264f,0.0106013f}}},-0.0558194f,-0.0318954f,-0.0558194f,1.93250f,4.13577f,2.59176f,2.78258f,2.2f},
 {{{{-0.170945f,1.14816f,0.00725444f},{0.149303f,1.15564f,0.102785f}}},{{{-0.189157f,1.04289f,-0.0831918f},{0.200698f,1.02632f,0.0873293f}}},{{{-0.315382f,0.744461f,-0.0802804f},{0.209169f,0.770415f,0.285742f}}},
  {{{-0.0260366f,-0.0960641f,0.0277716f},{0.0252621f,-0.0618565f,0.0788231f}}},-0.000731455f,0.0199785f,-0.000731455f,0.612948f,1.31533f,0.83484f,0.939381f,0},
}};
// A field terminal is authored geometry in the actor's metre-sized frame.
// Its working surface tilts toward both the operator and a standing observer.
struct FieldTerminalFrame {
 Point3 center{},right{},up{},normal{};float size=1;
 Point3 point(float x,float y,float z=0)const{return center+(right*x+up*y+normal*z)*size;}
};
FieldTerminalFrame fieldTerminalFrame(const ActorPose&pose,float scale,bool working){
 Point3 right{std::cos(pose.yaw),-std::sin(pose.yaw),0},forward{std::sin(pose.yaw),std::cos(pose.yaw),0},up{0,0,1};float size=scale/1.6f;
 Point3 center=Point3{pose.position.x,pose.position.y,pose.z}+(right*(working?-.035f:-.29f)+forward*(working?.31f:.045f)+up*(working?1.02f:.86f))*size;
 return working?FieldTerminalFrame{center,right,forward*-.8f+up*.6f,forward*.6f+up*.8f,size}:FieldTerminalFrame{center,forward,up,right*-1.f,size};
}
Point3 fieldTerminalHand(const FieldTerminalFrame&frame,int side,float touch){
 return side?frame.point(.095f,-.035f,.037f+.010f*touch):frame.point(-.183f,-.02f,-.025f);
}
FieldTerminalFrame heldFieldTerminalFrame(Point3 wrist,Point3 palm,float yaw,float scale){
 // The direct texting take owns the arms and fingers. Attach a compact pad
 // to its holding palm instead of pulling both authored hands onto a large
 // fixed panel. The wrist carries it into and out of the pocket as well.
 auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
 auto unit=[&](Point3 p,Point3 fallback){float length=std::sqrt(dot(p,p));return length>.0001f?p*(1.f/length):fallback;};
 Point3 actorRight{std::cos(yaw),-std::sin(yaw),0},vertical{0,0,1},forward{std::sin(yaw),std::cos(yaw),0};
 Point3 right=unit(palm*-1.f,actorRight);
 if(dot(right,actorRight)<0)right=right*-1.f;
 Point3 upHint=std::fabs(right.z)<.9f?vertical:forward;
 Point3 up=unit(upHint-right*dot(upHint,right),actorRight);
 Point3 normal=unit({up.y*right.z-up.z*right.y,up.z*right.x-up.x*right.z,up.x*right.y-up.y*right.x},forward);
 float size=scale/1.6f;
 return {wrist-right*(.065f*size)+up*(.045f*size)+normal*(.005f*size),right,up,normal,size*.45f};
}
struct MedicalCaseFrame {
 Point3 center{},right{},forward{},up{0,0,1};float size=1;
 Point3 point(float x,float y,float z)const{return center+(right*x+forward*y+up*z)*size;}
};
MedicalCaseFrame medicalCaseFrame(Point3 actorBase,float yaw,float size){
 Point3 right{std::cos(yaw),-std::sin(yaw),0},forward{std::sin(yaw),std::cos(yaw),0},up{0,0,1};
 // Place the entire open box ahead of the chest; fit the hands to its rim.
 // A box hung from an arbitrary donor palm could pass through the abdomen.
 return {actorBase+(forward*.35f+up*.99f)*size,right,forward,up,size};
}
}
SoftwareRenderer::PlayerBody& SoftwareRenderer::playerBody(int character){
 if(character==3&&!m_kitMesh&&!m_kitFailed){
  try{
   auto body=std::make_unique<Mesh>(3410,"",3411,3412);
   if(body->creatureClipCount()<unsigned(ClaireOutside::ClipCount)||!m_kitTexturesReady)throw std::runtime_error("Kit body incomplete");
   m_kitArms=std::make_unique<Mesh>(3417);m_kitShotgun=std::make_unique<Mesh>(3418);
   m_kitMac=std::make_unique<Mesh>(3419);m_kitRifle=std::make_unique<Mesh>(3420);
   m_kitArms->shareActionsFrom(m_armsMesh);m_kitShotgun->shareActionsFrom(m_fpShotgun);
   m_kitMac->shareActionsFrom(m_fpMac);m_kitRifle->shareActionsFrom(m_fpRifle);
   if(!m_kitArms->bones||!m_kitShotgun->bones||!m_kitMac->bones||!m_kitRifle->bones)throw std::runtime_error("Kit viewmodels incomplete");
   m_kitMesh=std::move(body);
   for(size_t i=0;i<m_kitArmTextures.size();++i)m_kitArmTextures[i]=i==4||i==5?m_kitFpTextures[i-4]:m_kitTextures[i<4?i:0];
  }catch(const std::exception&){m_kitFailed=true;}
 }
 if(character==3&&m_kitMesh){
  auto& body=m_playerBodies[3];
  if(!body.mesh){body.character=3;body.mesh=m_kitMesh.get();body.armTextures=&m_kitArmTextures;classifyPlayerBody(body);}
  return body;
 }
 if(character==3)character=2;
 // Leon is loaded the first time he is asked for; if his files are missing or do
 // not load (or his bank is not the 40 clips), he is the Limitator.
 if(character==2&&!m_leonMesh&&!m_leonFailed){
  try{auto mesh=std::make_unique<Mesh>(2270,"",2271,2272);if(mesh->creatureClipCount()<unsigned(ClaireOutside::ClipCount)||!m_leonTexturesReady)throw std::runtime_error("incomplete");m_leonMesh=std::move(mesh);}
  catch(const std::exception&){m_leonFailed=true;}
  // The arms of the viewmodel and the VR avatar are Claire's in his fur: every
  // material of hers is his fur's flat white. A material of hers cut out by its
  // alpha (the belts' straps) keeps its cut, in the same fur.
  if(m_leonMesh){const Texture& fur=m_leonTextures[0];
   double r=0,g=0,b=0;for(auto p:fur.pixels){r+=(p>>16)&255;g+=(p>>8)&255;b+=p&255;}const double n=std::max<size_t>(1,fur.pixels.size());
   for(size_t m=0;m<m_leonArmTextures.size();++m){m_leonArmTextures[m]=fur;const Texture& hers=m_claireTextures[m];bool cut=false;for(auto p:hers.pixels)if((p>>24)<128){cut=true;break;}if(!cut)continue;
    Texture t;t.width=hers.width;t.height=hers.height;t.pixels.resize(hers.pixels.size());
    for(size_t i=0;i<hers.pixels.size();++i){const auto p=hers.pixels[i];const double y=(((p>>16)&255)*.3+((p>>8)&255)*.59+(p&255)*.11)/128.;
     auto c=[&](double v){return std::uint32_t(std::clamp(v/n*y,0.,255.));};t.pixels[i]=(p&0xff000000u)|(c(r)<<16)|(c(g)<<8)|c(b);}
    deriveSurfaceNormal(t,.3f);t.glossStrength=fur.glossStrength;m_leonArmTextures[m]=std::move(t);}}}
 if(character==2&&!m_leonMesh)character=1;
 // The Limitator is loaded the first time he is asked for; if his files are
 // missing or do not load (or his bank is not the 40 clips), he is Claire.
 if(character==1&&!m_limitatorMesh&&!m_limitatorFailed){
  try{auto mesh=std::make_unique<Mesh>(2290,"",2291,2292);if(mesh->creatureClipCount()<unsigned(ClaireOutside::ClipCount)||!m_limitatorTexturesReady)throw std::runtime_error("incomplete");m_limitatorMesh=std::move(mesh);}
  catch(const std::exception&){m_limitatorFailed=true;}
  // The arms of the viewmodel and the VR avatar are Claire's in his clothes:
  // her sleeve materials take his sleeve, and BOOTS (her arm skin and gloves)
  // his glove, each the part of his body texture his forearm or hand faces use.
  if(m_limitatorMesh){const Mesh& mesh=*m_limitatorMesh;const auto& bind=mesh.bindTriangles();const auto& index=mesh.creatureVertexIndices();const Texture& sheet=m_limitatorTextures[0];
   auto crop=[&](std::initializer_list<const char*> bones){const auto weight=mesh.creatureBoneWeights(bones);std::vector<float> us,vs;
    for(size_t f=0;f<bind.size();++f){float w=0,u=0,v=0;for(int c=0;c<3;++c){const size_t corner=f*3+size_t(c);if(corner<index.size()&&index[corner]<weight.size())w+=weight[index[corner]]/3.f;u+=bind[f].v[c].u/3.f;v+=bind[f].v[c].v/3.f;}
     if(w>.6f){us.push_back(u-std::floor(u));vs.push_back(v-std::floor(v));}}
    Texture t=sheet;if(us.size()<6)return t;
    std::sort(us.begin(),us.end());std::sort(vs.begin(),vs.end());const size_t a=us.size()/10,b=us.size()-1-us.size()/10;
    const int x0=int(us[a]*sheet.width),x1=int(us[b]*sheet.width),y0=int(vs[a]*sheet.height),y1=int(vs[b]*sheet.height);if(x1-x0<8||y1-y0<8)return t;
    t=Texture{};t.width=x1-x0;t.height=y1-y0;t.pixels.resize(size_t(t.width)*size_t(t.height));
    for(int y=0;y<t.height;++y)for(int x=0;x<t.width;++x)t.pixels[size_t(y)*size_t(t.width)+size_t(x)]=sheet.pixels[size_t(y0+y)*size_t(sheet.width)+size_t(x0+x)]|0xff000000u;
    deriveSurfaceNormal(t,.3f);t.glossStrength=sheet.glossStrength;return t;};
   const Texture sleeve=crop({"ForeArm_L","ForeArm_R"}),glove=crop({"Hand_L","Hand_R"});
   for(size_t m=0;m<m_limitatorArmTextures.size();++m)m_limitatorArmTextures[m]=m==3?glove:sleeve;
   // A material of hers cut out by its alpha (the belts' straps) keeps its
   // cut, in his sleeve's colour: an opaque crop there showed a stray sliver.
   double r=0,g=0,b=0;for(auto p:sleeve.pixels){r+=(p>>16)&255;g+=(p>>8)&255;b+=p&255;}const double n=std::max<size_t>(1,sleeve.pixels.size());
   for(size_t m=0;m<m_claireTextures.size();++m){const Texture& hers=m_claireTextures[m];bool cut=false;for(auto p:hers.pixels)if((p>>24)<128){cut=true;break;}if(!cut)continue;
    Texture t;t.width=hers.width;t.height=hers.height;t.pixels.resize(hers.pixels.size());
    for(size_t i=0;i<hers.pixels.size();++i){const auto p=hers.pixels[i];const double y=(((p>>16)&255)*.3+((p>>8)&255)*.59+(p&255)*.11)/128.;
     auto c=[&](double v){return std::uint32_t(std::clamp(v/n*y,0.,255.));};t.pixels[i]=(p&0xff000000u)|(c(r)<<16)|(c(g)<<8)|c(b);}
    deriveSurfaceNormal(t,.3f);m_limitatorArmTextures[m]=std::move(t);}}}
 if(character!=2&&(character!=1||!m_limitatorMesh))character=0;
 auto& body=m_playerBodies[size_t(character)];
 if(!body.mesh){body.character=character;body.mesh=character==2?m_leonMesh.get():character?m_limitatorMesh.get():&m_claireMesh;body.armTextures=character==2?&m_leonArmTextures:character?&m_limitatorArmTextures:&m_claireTextures;classifyPlayerBody(body);}
 return body;
}
// Classified once, on the bind pose: each face's texture by material name, the
// head (above the neck), the eyes (her facing), and what first person leaves
// out (the head, and the arms, for which the viewmodel's arms stand in).
void SoftwareRenderer::classifyPlayerBody(PlayerBody& body){
 const Mesh& mesh=*body.mesh;const auto&bind=mesh.bindTriangles();Point3 low{1e9f,1e9f,1e9f},high{-1e9f,-1e9f,-1e9f};
 for(const auto&t:bind)for(const auto&v:t.v){low.x=std::min(low.x,v.p.x);low.y=std::min(low.y,v.p.y);high.x=std::max(high.x,v.p.x);high.y=std::max(high.y,v.p.y);}
 const float height=high.y-low.y,middle=(low.x+high.x)*.5f;
 body.faceTexture.assign(bind.size(),nullptr);body.faceHidden.assign(bind.size(),0);body.headFace.assign(bind.size(),0);body.eyeFace.assign(bind.size(),0);
 float headSum=0;int headSamples=0;
 for(size_t f=0;f<bind.size();++f){bool head=true;for(const auto&v:bind[f].v)head=head&&(v.p.y-low.y)/height>.88f;body.headFace[f]=head;
  if(head)for(const auto&v:bind[f].v){headSum+=(v.p.y-low.y)/height;++headSamples;}}
 body.headHeight=headSamples?headSum/headSamples:.93f;
 if(body.character==0){
  for(size_t f=0;f<bind.size();++f){const int texture=std::max(0,claireMaterial(mesh,bind[f].part));body.faceTexture[f]=&m_claireTextures[size_t(texture)];bool hidden=texture>=7;
   for(const auto&v:bind[f].v){const float y=(v.p.y-low.y)/height,x=std::fabs(v.p.x-middle)/height;hidden=hidden||y>.85f||x>.118f||(x>.08f&&y>.66f);}
   body.faceHidden[f]=hidden;body.eyeFace[f]=texture==8;}
  return;}
 // The Limitator: his head material is the hood and mask; first person leaves
 // it out with anything his arm bones carry (shoulder pads to gloves), as hers.
 std::vector<float> arm=mesh.creatureBoneWeights({"Arm_L","Arm_R","ForeArm_L","ForeArm_R","Hand_L","Hand_R",
  "Thumb1_L","Thumb2_L","Thumb3_L","Index1_L","Index2_L","Index3_L","Middle1_L","Middle2_L","Middle3_L","Ring1_L","Ring2_L","Ring3_L","Pinky1_L","Pinky2_L","Pinky3_L",
  "Thumb1_R","Thumb2_R","Thumb3_R","Index1_R","Index2_R","Index3_R","Middle1_R","Middle2_R","Middle3_R","Ring1_R","Ring2_R","Ring3_R","Pinky1_R","Pinky2_R","Pinky3_R"});
 const auto& index=mesh.creatureVertexIndices();
 // Leon: a flat colour a material (by name), the head the faces his head bone carries (ears and all, so the
 // head's middle and his facing are his head's, not the ears'), and first person leaves out the head and arms.
 if(body.character==2||body.character==3){
  const std::vector<float> headWeight=mesh.creatureBoneWeights({"Head"});
  auto carried=[&](const std::vector<float>& w,size_t f){float s=0;for(int c=0;c<3;++c){const size_t corner=f*3+size_t(c);if(corner<index.size()&&index[corner]<w.size())s+=w[index[corner]]/3.f;}return s;};
  float front=-1e9f,back=1e9f,sum=0;int samples=0;
  for(size_t f=0;f<bind.size();++f){body.headFace[f]=carried(headWeight,f)>.5f;
   if(body.headFace[f])for(const auto&v:bind[f].v){front=std::max(front,v.p.z);back=std::min(back,v.p.z);sum+=(v.p.y-low.y)/height;++samples;}}
  body.headHeight=samples?sum/samples:.87f;
  static constexpr const char* leonMaterials[]={"LeonFur","LeonInner","LeonBlack","LeonMetal"};
  static constexpr const char* kitMaterials[]={"KitBody","KitSuit","KitHair","KitLashes"};
  const auto& materials=body.character==3?kitMaterials:leonMaterials;
  for(size_t f=0;f<bind.size();++f){const int part=bind[f].part;int texture=0;
   if(part>=0&&size_t(part)<mesh.materialNames.size())for(int m=0;m<4;++m)if(mesh.materialNames[size_t(part)].find(materials[m])!=std::string::npos)texture=m;
   body.faceTexture[f]=body.character==3?&m_kitTextures[size_t(texture)]:&m_leonTextures[size_t(texture)];
   float y=0,z=0,side=0;for(int c=0;c<3;++c){y=std::max(y,(bind[f].v[c].p.y-low.y)/height);side=std::max(side,std::fabs(bind[f].v[c].p.x-middle)/height);z+=bind[f].v[c].p.z/3.f;}
   body.faceHidden[f]=body.headFace[f]||y>.85f||carried(arm,f)>.5f||(side>.08f&&y>.66f);
   body.eyeFace[f]=body.headFace[f]&&z>back+(front-back)*.7f;}
  return;}
 float headFront=-1e9f,headBack=1e9f;
 for(size_t f=0;f<bind.size();++f)if(body.headFace[f])for(const auto&v:bind[f].v){headFront=std::max(headFront,v.p.z);headBack=std::min(headBack,v.p.z);}
 for(size_t f=0;f<bind.size();++f){const int part=bind[f].part;const bool headMaterial=part>=0&&size_t(part)<mesh.materialNames.size()&&mesh.materialNames[size_t(part)].find("Head")!=std::string::npos;
  body.faceTexture[f]=&m_limitatorTextures[headMaterial?1:0];
  float carried=0,y=0,z=0,side=0;for(int c=0;c<3;++c){const size_t corner=f*3+size_t(c);if(corner<index.size()&&index[corner]<arm.size())carried+=arm[index[corner]]/3.f;y=std::max(y,(bind[f].v[c].p.y-low.y)/height);side=std::max(side,std::fabs(bind[f].v[c].p.x-middle)/height);z+=bind[f].v[c].p.z/3.f;}
  body.faceHidden[f]=headMaterial||y>.85f||carried>.5f||(side>.08f&&y>.66f);   // as hers: the shoulders past the chest
  body.eyeFace[f]=body.headFace[f]&&z>headBack+(headFront-headBack)*.7f;}
}
bool SoftwareRenderer::validate3D(){
 if(!testNormalMapping())return false;
 {for(Mesh*cleanupMesh:cleanupMeshes()){const auto&rest=cleanupMesh->bindTriangles();
  bool head=false,body=false;for(const auto&face:rest){if(face.part<0||size_t(face.part)>=cleanupMesh->materialNames.size())return false;const auto&name=cleanupMesh->materialNames[size_t(face.part)];head|=name.find("head")!=std::string::npos;body|=name.find("body")!=std::string::npos;}
  if(!head||!body)return false;
  // Natural idle is a posed clip. The repaired OBJ is the immutable bind mesh.
  if(!cleanupMesh->hasCreatureLayerPose())return false;
  float walkMotion=0,deathTop=0;for(int clip=0;clip<6;++clip){cleanupMesh->poseCreature(clip,clip==4&&cleanupMesh->hasDirectCreatureMotion()?1.f:.6f);for(size_t i=0;i<rest.size();++i)for(int v=0;v<3;++v){auto p=cleanupMesh->triangles[i].v[v].p;if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||p.y<-.003f||p.y>2.f)return false;if(clip==1)walkMotion+=std::fabs(p.z-rest[i].v[v].p.z);if(clip==4)deathTop=std::max(deathTop,p.y);}}if(walkMotion<1||deathTop>1)return false;}}
 {for(float phase:{0.f,.25f,.6f,1.f}){m_cleanupMedic.poseCreature(6,phase);for(const auto&t:m_cleanupMedic.triangles)for(const auto&v:t.v)if(!std::isfinite(v.p.x)||!std::isfinite(v.p.y)||!std::isfinite(v.p.z)||v.p.y<-.003f||v.p.y>2.1f)return false;
  for(float yaw:{0.f,kPi*.5f,-kPi*.5f,kPi})for(float size:{.5f,1.f,1.25f}){Point3 base{2,3,.2f};auto kit=medicalCaseFrame(base,yaw,size);for(float x:{-.18f,.18f})for(float y:{-.13f,.13f})for(float z:{-.13f,.25f}){auto delta=kit.point(x,y,z)-base;float clearance=delta.x*kit.forward.x+delta.y*kit.forward.y;if(clearance<.219f*size)return false;}}
 }m_cleanupMedic.poseCreature(0,0);}
 if(m_cleanupEngineer.hasDirectCreatureMotion()){
  auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
  for(int clip:{6,7,8})for(float phase:{0.f,.25f,.5f,.75f,1.f}){
   if(unsigned(clip)>=m_cleanupEngineer.creatureClipCount())return false;
   m_cleanupEngineer.poseCreature(clip,phase);
   const auto&hand=m_cleanupEngineer.creatureLayerPose().arms[1];
   auto world=[](Point3 p){return Point3{p.x,p.z,p.y};};
   auto frame=heldFieldTerminalFrame(world(hand[2]),world(hand[3]),0,1.6f);
   for(auto axis:{frame.right,frame.up,frame.normal})if(!std::isfinite(axis.x)||!std::isfinite(axis.y)||!std::isfinite(axis.z)||std::fabs(dot(axis,axis)-1.f)>.0001f)return false;
   if(std::fabs(dot(frame.right,frame.up))>.0001f||std::fabs(dot(frame.up,frame.normal))>.0001f||std::fabs(dot(frame.right,frame.normal))>.0001f)return false;
   auto offset=frame.center-world(hand[2]);if(dot(offset,offset)>.01f)return false;
  }
  m_cleanupEngineer.poseCreature(0,0);
 }
 // Verify the legacy terminal's physical grips against the imported Engineer's
 // calibrated arm lengths, including scale and rotation. This catches a
 // stretched or floating tool before relying on a favourable camera angle.
 if(!m_cleanupEngineer.hasDirectCreatureMotion())for(float yaw:{0.f,kPi*.5f,-kPi*.5f,kPi})for(float height:{.8f,1.6f,2.f}){
  ActorPose pose;pose.position={8,8};pose.z=.5f;pose.yaw=yaw;auto terminal=fieldTerminalFrame(pose,height,true);
  float c=std::cos(yaw),s=std::sin(yaw),scale=height/std::max(.01f,m_cleanupEngineer.maximum.y-m_cleanupEngineer.minimum.y);
  auto world=[&](Point3 p){return Point3{pose.position.x+(p.x*c+p.z*s)*scale,pose.position.y+(-p.x*s+p.z*c)*scale,pose.z+p.y*scale};};
  for(int side=0;side<2;++side){const auto&joint=m_cleanupArms[1][side];auto shoulder=world(joint[0]),elbow=world(joint[1]),hand=world(joint[2]);
   auto length=[](Point3 p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};float reach=length(elbow-shoulder)+length(hand-elbow);
   for(float touch:{-1.f,0.f,1.f}){auto target=fieldTerminalHand(terminal,side,touch);if(!std::isfinite(target.x)||!std::isfinite(target.y)||!std::isfinite(target.z)||length(target-shoulder)>reach+.003f||target.z<pose.z+height*.40f||target.z>pose.z+height*.8f)return false;}
  }
 }
 {auto&lamp=m_facilityTextures.at("lamp_1_on");if(lamp.emission.size()!=lamp.pixels.size()||std::none_of(lamp.emission.begin(),lamp.emission.end(),[](auto p){return (p&255)>128;}))return false;
  Texture emissive{1,1,{0xff000000u}};emissive.emission={0xffffffffu};clear(0);std::fill(m_zbuffer.begin(),m_zbuffer.end(),9999.f);
  triangle3D({{-.3f,-.3f,1},0,0},{{.3f,-.3f,1},1,0},{{0,.3f,1},.5f,1},emissive,0);
  if((m_pixels[size_t((m_height/2)*m_width+m_width/2)]&0xffffffu)!=0xffffffu)return false;
 }
 // Standalone decals clamp at their edges, and distant detail averages instead of aliasing.
 if(m_facilityTextures.at("wooden_crate_hx_2_1").mips.empty())return false;
 if(m_hazard.mips.empty()||sample(m_hazard,1,1)!=m_hazard.pixels.back()||sample(m_hazard,-1,-1)!=m_hazard.pixels.front())return false;
 Texture checker{8,8,std::vector<std::uint32_t>(64)};for(int y=0;y<8;++y)for(int x=0;x<8;++x)checker.pixels[y*8+x]=(x+y)%2?0xffffffffu:0xff000000u;
 prepareDecal(checker);auto distant=sample(checker,.13f,.67f,3);if((distant&255)<126||(distant&255)>128)return false;
 for(const char*name:{"hand.R","hand.L"}){auto p=armsMesh().bonePosition(name);Point3 target=name[5]=='R'?Point3{-.025f,1.55f,.223f}:Point3{-.025f,1.60f,.49f};auto d=p-target;if(d.x*d.x+d.y*d.y+d.z*d.z>.0004f)return false;}
 if(armsMesh().bones<10||m_enemyMesh.triangles.size()<100||m_weaponMesh.triangles.size()<100)return false;
 const size_t junkTriangles[]={50,150,86,12,94,172};
 for(size_t i=0;i<6;++i)if(m_clutterMeshes[i].triangles.size()!=junkTriangles[i]||m_clutterTextures[i].pixels.empty())return false;
 for(int model=0;model<int(m_facilityMeshes.size());++model){auto&mesh=m_facilityMeshes[model];if(mesh.triangles.empty())return false;for(const auto&face:mesh.triangles)if(facilityTexture(model,face.part).pixels.empty())return false;}
 armsMesh().pose(0,0);auto before=armsMesh().triangles;armsMesh().pose(1,1);
 float delta=0;for(size_t i=0;i<before.size();++i)for(int j=0;j<3;++j){auto d=before[i].v[j].p-armsMesh().triangles[i].v[j].p;delta+=d.x*d.x+d.y*d.y+d.z*d.z;}
 if(delta<.0001f)return false;
 clear(0);std::fill(m_zbuffer.begin(),m_zbuffer.end(),9999.f);
 triangle3D({{-.3f,-.3f,1},0,0},{{.3f,-.3f,1},1,0},{{0,.3f,1},.5f,1},m_wall,1);
 auto index=size_t((m_height/2)*m_width+m_width/2);auto color=m_pixels[index];
 triangle3D({{-.6f,-.6f,2},0,0},{{.6f,-.6f,2},1,0},{{0,.6f,2},.5f,1},m_floor,1);
 if(std::fabs(m_zbuffer[index]-1)>1e-4f||m_pixels[index]!=color)return false;
 std::fill(m_zbuffer.begin(),m_zbuffer.end(),9999.f);
 triangle3D({{-.3f,-.1f,-.2f},0,0},{{.3f,-.1f,1},1,0},{{0,.3f,1},.5f,1},m_wall,1);
 size_t coverage=0;for(auto z:m_zbuffer){if(!std::isfinite(z)||z<.059f)return false;if(z<9999)++coverage;}
 return coverage>100;
}
void SoftwareRenderer::previewModel(int model,float angle){
 clear(0xff283038);std::fill(m_zbuffer.begin(),m_zbuffer.end(),9999.f);
 Mesh* meshes[]={&m_weaponMesh,&armsMesh(),&m_enemyMesh,&m_waspMesh,&m_bruteMesh,&m_pumpMesh,&m_compressorMesh,&m_pipeMesh,&m_gateMesh,&m_clutterMeshes[0],&m_clutterMeshes[1],&m_clutterMeshes[2],&m_clutterMeshes[3],&m_clutterMeshes[4],&m_clutterMeshes[5]};
 Texture* textures[]={&m_weaponTexture,&m_arms,&m_enemyTexture,&m_waspTexture,&m_bruteTexture,&m_pumpTexture,&m_compressorTexture,&m_pipeTexture,&m_gateTexture,&m_clutterTextures[0],&m_clutterTextures[1],&m_clutterTextures[2],&m_clutterTextures[3],&m_clutterTextures[4],&m_clutterTextures[5]};
 auto&mesh=model>=15?m_facilityMeshes.at(model-15):*meshes[std::clamp(model,0,14)];auto&texture=*textures[std::clamp(model,0,14)];
 Point3 center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;
 float scale=2.0f/std::max({range.x,range.y,range.z});
 for(auto face:mesh.triangles){for(auto&v:face.v){auto p=(v.p-center)*scale;float x=p.x*std::cos(angle)+p.z*std::sin(angle),z=-p.x*std::sin(angle)+p.z*std::cos(angle);v.p={x,p.y*.94f-z*.34f,3.f+z*.94f+p.y*.34f};}triangle3D(face.v[0],face.v[1],face.v[2],model>=15?facilityTexture(model-15,face.part):texture,1.15f);}
}
static Point3 cross3(Point3 a,Point3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static float goreDot(Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
// Where a ray meets a triangle (either side), as a distance along it.
static bool rayTriangle(const MeshTriangle&f,Point3 o,Point3 d,float&t){
 Point3 e1=f.v[1].p-f.v[0].p,e2=f.v[2].p-f.v[0].p,h=cross3(d,e2);float a=goreDot(e1,h);if(std::fabs(a)<1e-9f)return false;
 float inv=1.f/a;Point3 s=o-f.v[0].p;float u=goreDot(s,h)*inv;if(u<0||u>1)return false;
 Point3 q=cross3(s,e1);float v=goreDot(d,q)*inv;if(v<0||u+v>1)return false;
 t=goreDot(e2,q)*inv;return t>.01f;}
// The point of a triangle nearest to a point.
static Point3 closestOnTriangle(const MeshTriangle&f,Point3 p){
 Point3 a=f.v[0].p,b=f.v[1].p,c=f.v[2].p,ab=b-a,ac=c-a,ap=p-a;
 float d1=goreDot(ab,ap),d2=goreDot(ac,ap);if(d1<=0&&d2<=0)return a;
 Point3 bp=p-b;float d3=goreDot(ab,bp),d4=goreDot(ac,bp);if(d3>=0&&d4<=d3)return b;
 float vc=d1*d4-d3*d2;if(vc<=0&&d1>=0&&d3<=0){float v=d1/std::max(1e-12f,d1-d3);return a+ab*v;}
 Point3 cp=p-c;float d5=goreDot(ab,cp),d6=goreDot(ac,cp);if(d6>=0&&d5<=d6)return c;
 float vb=d5*d2-d1*d6;if(vb<=0&&d2>=0&&d6<=0){float w=d2/std::max(1e-12f,d2-d6);return a+ac*w;}
 float va=d3*d6-d5*d4;if(va<=0&&(d4-d3)>=0&&(d5-d6)>=0){float w=(d4-d3)/std::max(1e-12f,(d4-d3)+(d5-d6));return b+(c-b)*w;}
 float sum=va+vb+vc;if(std::fabs(sum)<1e-12f)return a;float denom=1.f/sum,v=vb*denom,w=vc*denom;return a+ab*v+ac*w;}
static constexpr Point3 kPistolMuzzle{0,.0463f,.176f};   // the handgun mesh's own frame, as the pivots further down
Point3 SoftwareRenderer::cameraPoint(Point3 v,const Game&)const{return cameraPoint(v,m_view);}
Point3 SoftwareRenderer::cameraPoint(Point3 v,const Player&p)const{
float yaw=p.angle,pitch=p.pitch/140.f;
 static thread_local float previousYaw=999,previousPitch=999,cy=1,sy=0,cp=1,sp=0;
 if(yaw!=previousYaw){cy=std::cos(yaw);sy=std::sin(yaw);previousYaw=yaw;}if(pitch!=previousPitch){cp=std::cos(pitch);sp=std::sin(pitch);previousPitch=pitch;}
 float x=v.x-p.pos.x,y=v.y-p.pos.y,z=v.z-(p.z+p.eye);
 float forward=x*cy+y*sy;
 return {-x*sy+y*cy,z*cp-forward*sp,forward*cp+z*sp};
}
void SoftwareRenderer::triangle3D(MeshVertex a,MeshVertex b,MeshVertex c,const Texture& texture,float light,const NormalLighting* normalLighting){
 ++m_trianglesSubmitted;
 // With no fixture power an opaque surface has exactly unit diffuse response
 // and zero specular light. Water still needs its tangent frame for Fresnel.
 // Per-pixel lamps keep the tangent frame (and normal map) even with no baked light.
 const float wet=m_triangleWet;m_triangleWet=0;
 const Projection projection{float(m_width)/m_height};
 bool needsClipping=false;
 if(!m_gpuFrame){
  const auto outsideA=projection.outside(a.p.x,a.p.y,a.p.z);
  const auto outsideB=projection.outside(b.p.x,b.p.y,b.p.z);
  const auto outsideC=projection.outside(c.p.x,c.p.y,c.p.z);
  if(outsideA & outsideB & outsideC){m_triangleAir.fill(NoBounceAir);return;}
  needsClipping=(outsideA | outsideB | outsideC)!=0;
 }
 bool tangentActive=normalLighting!=nullptr&&(texture.transparent||normalLighting->weights[0]!=0.f||normalLighting->weights[1]!=0.f||(m_pixelLighting&&m_staticGeometryBuild));bool normalActive=tangentActive&&!texture.normalLevels.empty();std::array<Point3,2> tangentLights{};float flatResponse=.22f;
 auto dot=[](Point3 p,Point3 q){return p.x*q.x+p.y*q.y+p.z*q.z;};
 auto unitWithSquared=[&](Point3 v,float squared){
  if(squared>1.e-30f&&squared<1.e30f)return v*(1/std::sqrt(squared));
  // Rescaling is needed only for extreme magnitudes, rather than adding three
  // divisions to every ordinary model triangle in the animation path.
  float scale=std::max({std::fabs(v.x),std::fabs(v.y),std::fabs(v.z)});if(!(scale>0)||!std::isfinite(scale))return Point3{};
  v={v.x/scale,v.y/scale,v.z/scale};return v*(1/std::sqrt(dot(v,v)));
 };
 auto unit=[&](Point3 v){return unitWithSquared(v,dot(v,v));};
 if(tangentActive){
  auto e1=b.p-a.p,e2=c.p-a.p;float du1=b.u-a.u,dv1=b.v-a.v,du2=c.u-a.u,dv2=c.v-a.v;
  // UV magnitude is not degeneracy: atlas islands and magnified surfaces may
  // have tiny spans. Rescale before testing the relative angle of the axes.
  float uvScale=std::max({std::fabs(du1),std::fabs(dv1),std::fabs(du2),std::fabs(dv2)});
  if(!(uvScale>0)||!std::isfinite(uvScale)){normalActive=false;tangentActive=false;}
  else{
   du1/=uvScale;dv1/=uvScale;du2/=uvScale;dv2/=uvScale;
   float det=du1*dv2-du2*dv1,uvAreaScale=(du1*du1+dv1*dv1)*(du2*du2+dv2*dv2);
   if(!(uvAreaScale>0&&det*det>uvAreaScale*.00000001f)){normalActive=false;tangentActive=false;}
   else{
    float handedness=det<0?-1.f:1.f;
    auto tangent=unit((e1*dv2-e2*dv1)*handedness),rawBitangent=(e2*du1-e1*du2)*handedness;
    // A skewed UV map must still use an orthonormal lighting frame. Keep the
    // source V direction instead of reconstructing B from a facing normal,
    // which would silently reverse mirrored atlas islands.
    auto bitangent=unit(rawBitangent-tangent*dot(tangent,rawBitangent)),geometricNormal=cross3(tangent,bitangent);
    float geometricSquared=dot(geometricNormal,geometricNormal),authoredSquared=dot(normalLighting->surfaceNormal,normalLighting->surfaceNormal);
    Point3 normal;bool frameValid=false;
    if(authoredSquared>.5f&&geometricSquared>1.e-30f&&geometricSquared<1.e30f){
     // In unit()'s ordinary finite range the geometric normal is guaranteed
     // valid, then discarded in favour of the authored receiver normal. Skip
     // that unused normalization while keeping the final N math identical.
     normal=unitWithSquared(normalLighting->surfaceNormal,authoredSquared);frameValid=true;
    }else{
     normal=unitWithSquared(geometricNormal,geometricSquared);frameValid=dot(normal,normal)>.5f;
     if(frameValid){if(authoredSquared>.5f)normal=unitWithSquared(normalLighting->surfaceNormal,authoredSquared);else if(dot(normal,a.p)>0)normal=normal*-1;}
    }
    if(!frameValid){normalActive=false;tangentActive=false;}
    else{
     for(int i=0;i<2;++i){auto lightDirection=normalLighting->directions[i];tangentLights[i]={dot(tangent,lightDirection),dot(bitangent,lightDirection),dot(normal,lightDirection)};flatResponse+=normalLighting->weights[i]*std::max(0.f,tangentLights[i].z);}
    }
   }
  }
 }
 if(m_gpuFrame){m_gpu->submit(a,b,c,texture,light,tangentLights,tangentActive?normalLighting->weights:std::array<float,2>{},flatResponse,normalActive,m_emissionScale,m_dissolve,&m_triangleAir,texture.soft||m_card.vessel||m_card.radius>0||m_card.tint?&m_card:nullptr);m_triangleAir.fill(NoBounceAir);return;}
 m_triangleAir.fill(NoBounceAir);
 // The CPU's physically based material, a cheaper match of scene.frag's: per texel roughness, metalness
 // and cavity from the surface map; the split-sum table at the face's NoV; the diffuse takes what the
 // lobe does not reflect (1 - E), a metal none; the lobe sees the light falling here times half a room's
 // mean albedo (scene.frag's fallback where no probe covers a point uses the ambient alone; the CPU's
 // light here holds the lamps' direct light too, which a reflection does not see). The rasteriser lights sRGB
 // bytes by a factor; that is linear light times the factor's 2.2 power, so the lobe is added in linear
 // light and the sum encoded back: with no surface map the result is the old one exactly.
 static const std::array<float,256> linearByte=[]{std::array<float,256> t{};for(int i=0;i<256;++i)t[size_t(i)]=std::pow(i/255.f,2.2f);return t;}();
 static const std::array<std::uint8_t,4096> encodeLinear=[]{std::array<std::uint8_t,4096> t{};for(int i=0;i<4096;++i)t[size_t(i)]=std::uint8_t(std::lround(std::pow(i/4095.f,1/2.2f)*255.f));return t;}();
 const bool material=cpuMaterials()&&!texture.surfaceMap.empty()&&!texture.transparent&&!texture.additive&&texture.surfaceMap.size()==texture.pixels.size();
 float faceNoV=1.f;
 if(material||wet>0){const Point3 n=cross3(b.p-a.p,c.p-a.p),centre=(a.p+b.p+c.p)*(1.f/3.f);const float nl=std::sqrt(dot(n,n)),cl=std::sqrt(dot(centre,centre));
  faceNoV=nl>1e-9f&&cl>1e-6f?std::clamp(std::fabs(dot(n,centre))/(nl*cl),.02f,1.f):1.f;}
 auto materialShade=[&](std::uint32_t texel,float U,float V,float level)->std::uint32_t{
  const int tx=std::min(texture.width-1,int((U-std::floor(U))*texture.width)),ty=std::min(texture.height-1,int((V-std::floor(V))*texture.height));
  const std::uint32_t m=texture.surfaceMap[size_t(ty*texture.width+tx)];
  const float rough=float(m&255u)/255.f,metal=float((m>>8)&255u)/255.f,cavity=float((m>>16)&255u)/255.f;
  const auto ab=envBrdf(faceNoV,rough);const float dielectric=.04f*ab[0]+ab[1],e1=std::max(ab[0]+ab[1],.01f);
  const float lightLinear=std::pow(std::max(level,0.f),2.2f),diffuse=(1-metal)*(1-dielectric),seen=lightLinear*.15f*cavity;
  std::uint32_t out=0xff000000u;
  for(int shift=0;shift<24;shift+=8){const float albedo=linearByte[(texel>>shift)&255u];
   const float f0=.04f+(albedo-.04f)*metal,lobe=(f0*ab[0]+ab[1])*(1+f0*(1/e1-1));
   const float v=albedo*lightLinear*diffuse+seen*lobe;
   out|=std::uint32_t(v>=1.f?255u:encodeLinear[size_t(std::max(v,0.f)*4095.f)])<<shift;}
  return out;};
 // A wet floor (m_triangleWet): darker where water soaks in, and the water's own film mirrors the
 // room's light by its Fresnel (F0 .02), as scene.frag and post.frag do per pixel.
 const float wetCoat=wet>0?(.02f+.98f*std::pow(1.f-faceNoV,5.f))*wet:0.f;
 auto wetShade=[&](std::uint32_t c,float level)->std::uint32_t{
  const float lightLinear=std::pow(std::max(level,0.f),2.2f)*.3f*wetCoat,soak=1.f-.34f*wet;std::uint32_t out=c&0xff000000u;
  for(int shift=0;shift<24;shift+=8){const float v=linearByte[(c>>shift)&255u]*soak+lightLinear;out|=std::uint32_t(v>=1.f?255u:encodeLinear[size_t(std::max(v,0.f)*4095.f)])<<shift;}
  return out;};
 // Clip in camera space before perspective division; preserve UVs at intersections.
 MeshVertex input[8]={a,b,c},output[8];int count=3;
 for(int plane=0;needsClipping && plane<5;++plane){
  auto distance=[&](MeshVertex v){switch(plane){case 0:return v.p.z-Projection::nearPlane;case 1:return v.p.z+v.p.x*Projection::horizontal;case 2:return v.p.z-v.p.x*Projection::horizontal;case 3:return v.p.z+v.p.y*projection.vertical();default:return v.p.z-v.p.y*projection.vertical();}};
  int next=0;
  for(int i=0;i<count;++i){auto v=input[i],w=input[(i+1)%count];float d=distance(v),e=distance(w);
   if(d>=0)output[next++]=v;
   if((d>=0)!=(e>=0)){float t=d/(d-e);output[next++]={v.p+(w.p-v.p)*t,v.u+(w.u-v.u)*t,v.v+(w.v-v.v)*t,v.light+(w.light-v.light)*t};}
  }
  count=next;if(count<3)return;std::copy(output,output+count,input);
 }
 struct P{float x,y,iz,u,v,light;};float focal=projection.focal(float(m_width));
 auto project=[&](MeshVertex v){float iz=1.f/v.p.z;return P{m_width*.5f+v.p.x*focal*iz,m_height*.5f-v.p.y*focal*iz,iz,v.u*iz,v.v*iz,v.light*iz};};
 for(int t=1;t<count-1;++t){P A=project(input[0]),B=project(input[t]),C=project(input[t+1]);
  float area=(B.x-A.x)*(C.y-A.y)-(B.y-A.y)*(C.x-A.x);if(std::fabs(area)<.001f)continue;
  float inverseArea=1.f/area;
  auto derivative=[&](float a,float b,float c){return Vec2{((b-a)*(C.y-A.y)-(c-a)*(B.y-A.y))*inverseArea,((c-a)*(B.x-A.x)-(b-a)*(C.x-A.x))*inverseArea};};
  auto depthDerivative=derivative(A.iz,B.iz,C.iz),uDerivative=derivative(A.u,B.u,C.u),vDerivative=derivative(A.v,B.v,C.v);
  float normalLod=0;
  if(normalActive){
   float zc=3.f/(A.iz+B.iz+C.iz),uc=(A.u+B.u+C.u)*zc/3,vc=(A.v+B.v+C.v)*zc/3;
   float ux=(uDerivative.x-uc*depthDerivative.x)*zc*texture.width,uy=(uDerivative.y-uc*depthDerivative.y)*zc*texture.width;
   float vx=(vDerivative.x-vc*depthDerivative.x)*zc*texture.height,vy=(vDerivative.y-vc*depthDerivative.y)*zc*texture.height;
   normalLod=std::max(0.f,.5f*std::log2(std::max({1.f,ux*ux+vx*vx,uy*uy+vy*vy})));
  }
  int left=std::max(0,int(std::floor(std::min({A.x,B.x,C.x})))),right=std::min(m_width-1,int(std::ceil(std::max({A.x,B.x,C.x}))));
  int top=std::max(0,int(std::floor(std::min({A.y,B.y,C.y})))),bottom=std::min(m_height-1,int(std::ceil(std::max({A.y,B.y,C.y}))));
  // Clip each scanline to the triangle before per-pixel depth/material work.
  // Conservative bounds retain the existing barycentric edge coverage rule.
  for(int y=top;y<=bottom;++y){float py=y+.5f,lo=float(right+1),hi=float(left-1);
   auto edge=[&](const P& p,const P& q){if(py<std::min(p.y,q.y)||py>std::max(p.y,q.y)||std::fabs(q.y-p.y)<.000001f)return;float x=p.x+(py-p.y)*(q.x-p.x)/(q.y-p.y);lo=std::min(lo,x);hi=std::max(hi,x);};
   edge(A,B);edge(B,C);edge(C,A);
   int rowLeft=std::max(left,int(std::floor(lo-.5f))-1),rowRight=std::min(right,int(std::ceil(hi-.5f))+1);
   for(int x=rowLeft;x<=rowRight;++x){float px=x+.5f;
   float u=((B.x-px)*(C.y-py)-(B.y-py)*(C.x-px))*inverseArea,v=((C.x-px)*(A.y-py)-(C.y-py)*(A.x-px))*inverseArea,w=1.f-u-v;
   if(u<0||v<0||w<0)continue;float iz=A.iz*u+B.iz*v+C.iz*w,z=1.f/iz;size_t index=size_t(y*m_width+x);
   if(z>=m_zbuffer[index])continue;
   // A corpse on its way out goes pixel by pixel.
   if(m_dissolve>0){unsigned h=unsigned(x)*374761393u+unsigned(y)*668265263u;h=(h^(h>>13))*1274126177u;if(float((h>>16)&1023u)/1023.f<m_dissolve)continue;}
   float U=(A.u*u+B.u*v+C.u*w)*z,V=(A.v*u+B.v*v+C.v*w)*z,lod=0;
   if(normalActive)lod=normalLod;
   else if(!texture.mips.empty()){
    float ux=(uDerivative.x-U*depthDerivative.x)*z*texture.width,uy=(uDerivative.y-U*depthDerivative.y)*z*texture.width;
    float vx=(vDerivative.x-V*depthDerivative.x)*z*texture.height,vy=(vDerivative.y-V*depthDerivative.y)*z*texture.height;
    lod=std::max(0.f,.5f*std::log2(std::max({1.f,ux*ux+vx*vx,uy*uy+vy*vy})));
   }
   auto texel=sample(texture,U,V,lod);
   // A particle card: on toward its flipbook's next frame, its opacity, and faded where it nears the
   // surface behind it (the depth already drawn there), as scene.frag fades it on the GPU.
   float cardAlpha=1.f;
   if(texture.soft){
    if(m_card.blend>0){const auto next=sample(texture,U+m_card.step,V,lod);const float t=m_card.blend;unsigned mixed=0;
     for(int shift=0;shift<32;shift+=8)mixed|=unsigned(std::lround(float((texel>>shift)&255u)*(1-t)+float((next>>shift)&255u)*t))<<shift;texel=mixed;}
    cardAlpha=m_card.opacity;if(m_card.soft>0&&m_zbuffer[index]<1e20f)cardAlpha*=std::clamp((m_zbuffer[index]-z)/m_card.soft,0.f,1.f);
    if(float(texel>>24)*cardAlpha<1.f)continue;}
   if((texel>>24)==0||(!texture.transparent&&(texel>>24)<128))continue;
   float vertexLight=(A.light*u+B.light*v+C.light*w)*z;
   if(normalActive){auto n=sampleNormal(texture,U,V,lod);float response=.22f;
    for(int i=0;i<2;++i)response+=normalLighting->weights[i]*std::max(0.f,dot(n,tangentLights[i]));
    vertexLight*=std::clamp(response/flatResponse,.35f,1.8f);
   }
   if(texture.additive){auto old=m_pixels[index];float alpha=float(texel>>24)/255.f*(texture.soft?cardAlpha*vertexLight:1.f);unsigned result=0xff000000u;
    for(int channel=0;channel<3;++channel){float tint=channel==0?.35f:channel==1?.72f:1.f;unsigned value=std::min(255u,unsigned((old>>(channel*8))&255)+unsigned(((texel>>(channel*8))&255)*alpha*light*tint));result|=value<<(channel*8);}put(x,y,result);
   }else{if(!texture.transparent)m_zbuffer[index]=z;const float level=light*vertexLight/(1.f+z*.018f);auto color=material?materialShade(texel,U,V,level):shade(texel,level);if(wet>0)color=wetShade(color,level);
    if(!texture.emission.empty()){
     int ex=std::min(texture.width-1,int((U-std::floor(U))*texture.width)),ey=std::min(texture.height-1,int((V-std::floor(V))*texture.height));auto glow=texture.emission[size_t(ey*texture.width+ex)];unsigned result=0xff000000u;
     for(int channel=0;channel<3;++channel){unsigned value=std::min(255u,unsigned((color>>(channel*8))&255)+unsigned(((glow>>(channel*8))&255)*1.6f*m_emissionScale));result|=value<<(channel*8);}color=result;
    }if(texture.transparent){auto old=m_pixels[index];float alpha=float(texel>>24)/255.f*cardAlpha;unsigned result=0xff000000u;for(int channel=0;channel<3;++channel){int shift=channel*8;result|=unsigned(((color>>shift)&255)*alpha+((old>>shift)&255)*(1-alpha))<<shift;}color=result;}put(x,y,color);}
   }
  }
 }
}
// A creature's mesh put where it stands in its level: posed from its clips if it is a baked kind,
// deformed here if it is not. For a corpse it is the pose it died in, held still: what its body is cut from.
SoftwareRenderer::CreatureStance SoftwareRenderer::poseCreatureMesh(const Enemy& e,float elapsed,bool corpse,std::vector<MeshTriangle>& out){
 const bool baked=creatureTraits(e.kind).baked,wasp=e.kind==Enemy::Kind::Wasp,brute=e.kind==Enemy::Kind::Brute||e.kind==Enemy::Kind::Warden;
 auto&mesh=creatureMesh(e);
 // The Hollowed on the floor is a suit with the air out: a third of its height, filling before it stands.
 const float filled=std::clamp((1-e.rise/HollowedRise)/.35f,0.f,1.f),slack=e.rise>0?.3f+.7f*filled*filled*(3-2*filled):1.f;
 if(baked){
  if(corpse&&e.rise>0){auto p=e;p.alive=true;const auto s=creatureAnimationSample(p,elapsed);mesh.poseCreature(s.clip,s.phase);}   // shot before it got up
  else if(corpse){int clip=0;float phase=0;
   // Not its death clip: the clip it was in when it was killed.
   if(e.visualClip==4){if(e.previousVisualClip>=0&&e.previousVisualClip!=4){clip=e.previousVisualClip;phase=e.previousVisualPhase;}}
   else if(e.visualClip>=0){clip=e.visualClip;phase=e.visualPhase;}
   mesh.poseCreature(clip,phase);}
  else{auto p=creatureAnimationSample(e,elapsed);
   if(e.visualClip==p.clip&&e.visualTransition<1){float blend=e.visualTransition*e.visualTransition*(3-2*e.visualTransition);mesh.poseCreatureBlend(e.previousVisualClip,e.previousVisualPhase,p.clip,p.phase,blend);}
   else mesh.poseCreature(p.clip,p.phase);}
 }
 Point3 center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;
 float scale=e.scale*(baked?(creatureTraits(e.kind).top-.05f)/std::max(.01f,range.y):(wasp?1.35f:brute?2.25f:1.5f)/std::max({range.x,range.y,range.z}));
 float angle=e.heading,wind=!corpse&&e.windup>0?std::sin(e.windup*5.f)*.12f:0;int surface=corpse?e.deathSurface:e.surfaceMode;
 out=mesh.triangles;
 // Crawling a CHASE: its hands and feet go where the ground is, and the rest of it bends to reach them (Handholds.h).
 const World* on=!corpse&&baked&&e.chase>=0&&e.kind==Enemy::Kind::Miner?m_poseWorld:nullptr;if(on&&size_t(e.chase)>=on->chases().size())on=nullptr;
 float dive=0;if(on){const auto& line=on->chases()[size_t(e.chase)];dive=std::asin(std::clamp(line.heading(e.along).z,-1.f,1.f));
  static std::map<int,std::pair<humanoid::Labels,handholds::Stride>> known;const int key=5000+int(e.kind)*64;auto [entry,fresh]=known.try_emplace(key);if(fresh)entry->second.first=humanoid::label(mesh.bindTriangles());
  const auto& skin=limber::skinOf(key,entry->second.first,mesh.bindTriangles());if(fresh)entry->second.second=handholds::learn(mesh,skin,5);const auto& stride=entry->second.second;
  if(skin.ok&&stride.ok&&skin.corner.size()==mesh.triangles.size()*3){
   const auto holds=handholds::holds(stride,line,*on,e.along,Enemy::CrawlCycle,scale);m_crawlHolds=holds;const float c=std::cos(angle),s=std::sin(angle),cp=std::cos(dive),sp=std::sin(dive);
   const auto inside=[&](Point3 p,float up){const float dx=p.x-e.pos.x,dy=p.y-e.pos.y,f=dx*c+dy*s,h=p.z-e.z-.015f;return Point3{(-dx*s+dy*c)/scale+center.x,(-f*sp+h*cp)/scale-range.y*.5f+center.y+up,(f*cp+h*sp)/scale+center.z};};
   balance::Pose pose;pose.handHold={e.strike>0?.25f:1.f,e.strike>0?.25f:1.f};pose.footHold={1,1};std::array<Point3,2> hand{},foot{};
   for(size_t i=0;i<4;++i){const float up=stride.limb[i].rest+range.y*.5f;(i<2?hand[i]:foot[i-2])=inside(holds[i].at,up);}
   limber::apply(skin,limber::bend(skin,mesh.triangles,pose,foot,hand,{1,0,0},0,0,{},false),mesh.triangles,out);}}
 if(m_heldPose&&baked){const int key=5000+int(e.kind)*64+e.model()%64;static std::map<int,humanoid::Labels> told;auto [labels,fresh]=told.try_emplace(key);if(fresh)labels->second=humanoid::label(mesh.bindTriangles());
  const auto& skin=limber::skinOf(key,labels->second,mesh.bindTriangles());   // a thing with six legs has no knees we know the name of, and keeps its clip
  if(skin.ok&&skin.corner.size()==mesh.triangles.size()*3)limber::apply(skin,limber::posed(skin,mesh.triangles,m_heldPose->head,m_heldPose->joint,-1),mesh.triangles,out);}
 for(auto&face:out)for(auto&v:face.v){Point3 p=(v.p-center)*scale;float localY=p.z,height=(p.y+range.y*scale*.5f)*slack;
  if(dive!=0){const float f=localY*std::cos(dive)-height*std::sin(dive);height=localY*std::sin(dive)+height*std::cos(dive);localY=f;}   // over the edge head first
  if(!baked){
   if(wasp){height+=.60f;if(!corpse){height+=.065f*std::sin(elapsed*4.f+e.pos.x);if(face.part==1)height+=std::sin(elapsed*36.f)*std::fabs(p.x)*.9f;}}
   else if(!corpse){
    if(brute){float sway=e.moving?std::sin(e.gait)*.07f:0;p.x+=sway*height;height+=std::fabs(sway)*.18f;}
    else if(std::fabs(p.x)>.21f){
     // Alternate leg groups rotate around their body attachment; feet lift only while walking.
     float phase=e.gait+(p.x<0?3.14159f:0.f)+std::floor((p.z+.7f)*4.f)*3.14159f;float stride=e.moving?std::sin(phase)*.16f:0;
     localY+=stride*(std::fabs(p.x)-.18f);height+=std::max(0.f,e.moving?std::cos(phase)*.10f:0.f);}
   }
   if(!corpse){height+=wind*(1-std::min(1.f,std::fabs(p.x)));localY+=e.strike*.22f;localY-=e.painFlash*.035f;}
  }
  if(e.heldRoll!=0){const float c=std::cos(e.heldRoll),s=std::sin(e.heldRoll),mid=range.y*scale*.12f,h=height-mid;height=mid+h*c-p.x*s;p.x=p.x*c+h*s;}   // about its spine, once it is down
  if(e.heldPitch!=0){const float c=std::cos(e.heldPitch),s=std::sin(e.heldPitch),f=localY*c-height*s;height=localY*s+height*c;localY=f;}   // nose up, about the ground it stands on
  if(e.kind==Enemy::Kind::Huntsman&&surface==1)v.p={e.pos.x+e.surfaceNormal.x*(height-.5f)-p.x*std::sin(angle),e.pos.y+e.surfaceNormal.y*(height-.5f)+p.x*std::cos(angle),e.z+localY+.5f};
  else if(e.kind==Enemy::Kind::Huntsman&&surface==2)v.p={e.pos.x+localY*std::cos(angle)-p.x*std::sin(angle),e.pos.y+localY*std::sin(angle)+p.x*std::cos(angle),e.z+1.05f-height};
  else v.p={e.pos.x+localY*std::cos(angle)-p.x*std::sin(angle),e.pos.y+localY*std::sin(angle)+p.x*std::cos(angle),e.z+height+.015f};
 }
 return {range,scale};
}
// A dead man is a body (Carcass), as a dead creature is: his mesh in the pose he died in, let go
// under its own weight. A man killed in play falls from where the death clip had him when he went
// (on his feet, or already down), thrown away from what hit him, on the death clip's clock while it
// runs and the session's after. A body the map lays down (a track that ends lying dead) is let go
// from its lying pose a little above the floor and has come to rest before it is first seen, so a
// level opens on bodies lying as they fell, limbs on the floor, off the edge of whatever they were
// laid over. The same body from the same start comes to rest the same way, so a reload or a second
// look shows it as it was. Nothing for the living, the restrained or the hung.
// Kept by body model (a civilian's index, a cleanup role as -1-role): every renderer's copy of a model is the same shape.
const humanoid::Labels& SoftwareRenderer::humanParts(const Mesh& mesh,int civilianBody){
 static std::mutex guard;static std::map<int,humanoid::Labels> made;std::lock_guard lock(guard);
 auto found=made.find(civilianBody);if(found!=made.end())return found->second;
 humanoid::Labels labels;
 if(civilianBody>=0&&size_t(civilianBody)<kCivilianRigs.size()){const auto&r=kCivilianRigs[size_t(civilianBody)];
  // The rig's sides are the hands' (0 the right): ordered left to right across the body here by x.
  humanoid::Arms arms{{{r.shoulders[0],r.elbows[0],r.hands[0]},{r.shoulders[1],r.elbows[1],r.hands[1]}}};
  if(arms[0][0].x>arms[1][0].x)std::swap(arms[0],arms[1]);labels=humanoid::label(mesh.bindTriangles(),&arms);}
 else labels=humanoid::label(mesh.bindTriangles());
 return made.emplace(civilianBody,std::move(labels)).first->second;}
void SoftwareRenderer::corpseLands(const Game& game,int level,Point3 centre,float radius,Carcass& body){
 std::vector<Carcass::Land> lands;const float r=radius+.5f;
 if(centre.x<r||centre.y<r||centre.x>float(World::Width)-r||centre.y>float(World::Height)-r)for(int other=0;other<game.chunkCount();++other){
  if(other==level||!game.chunkResident(other)||!game.mapsJoined(level,other))continue;const Vec2 d=game.chunkOffset(other)-game.chunkOffset(level);
  if(centre.x>d.x-r&&centre.x<d.x+float(World::Width)+r&&centre.y>d.y-r&&centre.y<d.y+float(World::Height)+r)lands.push_back({other,d});}
 if(lands.empty())body.lands({},{});else body.lands(std::move(lands),[&game](int other)->const World*{return game.chunkResident(other)?&game.chunkWorld(other):nullptr;});
}
void SoftwareRenderer::corpseSolids(const Game& game,int level,Point3 centre,float radius,int selfActor,std::vector<Carcass::Solid>& out){
 const float now=game.elapsed(),reach=radius+1.5f;
 auto close=[&](Point3 c,float size){return std::fabs(c.x-centre.x)<reach+size&&std::fabs(c.y-centre.y)<reach+size&&std::fabs(c.z-centre.z)<reach+size+1.f;};
 // Whose things: his own map's, and those of the maps joined to it where he lies near enough the line to touch them.
 const auto from=[&](int other,Vec2 shift){
 for(const auto&c:game.chunkClutter(other)){if(c.broken)continue;const auto size=c.size();const float h=c.height();if(std::max(size[0],size[1])<.2f||h<.06f)continue;
  Carcass::Solid s;s.centre={c.pos.x+shift.x,c.pos.y+shift.y,c.z+h*.5f};if(!close(s.centre,std::max(size[0],size[1])))continue;
  if(std::fabs(c.pitch)+std::fabs(c.roll)<.1f){s.half={size[0]*.5f,size[1]*.5f,h*.5f};s.yaw=c.yaw;}else{const auto e=c.extent();s.half={e[0],e[1],e[2]};}
  // Its share of a man's 75 kg when it hits him.
  s.velocity={c.velocity.x,c.velocity.y,c.vz};s.shove=c.mass()/(c.mass()+75.f);s.prop=other==level&&c.model>=0&&!vectra::legacyProps();out.push_back(s);}   // (only his own map's props are in the solver with him)
 // The living move: their velocity is how far they went since last looked at.
 auto mover=[&](std::uint64_t key,Point3 at){auto&m=m_movers[key];if(m.time>=0&&now>m.time&&now-m.time<.5f)m.velocity=(at-m.at)*(1.f/(now-m.time));else if(now!=m.time)m.velocity={};if(now!=m.time){m.at=at;m.time=now;}return m.velocity;};
 const Vec2 home=game.chunkOffset(level);   // (where they were is kept in the world's coordinates: two bodies either side of a seam ask after the same man)
 auto body=[&](std::uint64_t key,Point3 feet,float half,float height,float shove){Carcass::Solid s;s.centre={feet.x,feet.y,feet.z+height*.5f};s.half={half,half,height*.5f};s.velocity=mover(key,s.centre+Point3{home.x,home.y,0});s.shove=shove;if(close(s.centre,half))out.push_back(s);};
 if(other==level){const Vec2 his=game.chunkOffset(game.level())-game.chunkOffset(level);const Player&p=game.player();body(0,{p.pos.x+his.x,p.pos.y+his.y,p.z},.22f,p.hullHeight(),.4f);}
 {const auto&list=game.chunkEnemies(other);for(size_t i=0;i<list.size();++i){const auto&e=list[i];if(!e.alive)continue;body(1ull<<60|std::uint64_t(std::uint32_t(other))<<32|i,{e.pos.x+shift.x,e.pos.y+shift.y,e.z},std::max(.15f,e.hull()*.8f),std::max(.3f,e.bodyTop()-e.z),.8f);}}
 {const auto&men=game.npcActors();for(size_t i=0;i<men.size();++i){const auto&n=men[i];if(int(i)==selfActor||n.level!=other||n.pose.clip==4)continue;body(2ull<<60|i,{n.pose.position.x+shift.x,n.pose.position.y+shift.y,n.pose.z},.22f,n.track().scale,.6f);}}
 };
 from(level,{});
 for(int other=0;other<game.chunkCount();++other){if(other==level||!game.chunkResident(other)||!game.mapsJoined(level,other))continue;const Vec2 d=game.chunkOffset(other)-game.chunkOffset(level);
  if(centre.x>d.x-reach-1&&centre.x<d.x+World::Width+reach+1&&centre.y>d.y-reach-1&&centre.y<d.y+World::Height+reach+1)from(other,d);}
}
void SoftwareRenderer::publishPose(const Game& game,bool creature,int level,std::uint64_t slot,std::uint64_t signature,const Carcass& carcass,float& published,bool& publishedAsleep,const std::array<float,4>& laid){
 if(!carcass.built()||(carcass.age()==published&&carcass.asleep()==publishedAsleep))return;published=carcass.age();publishedAsleep=carcass.asleep();
 const auto p=carcass.pose();CorpsePose c;c.level=level;c.slot=slot;c.signature=signature;c.creature=creature;c.age=p.age;c.asleep=p.asleep;c.shoved=p.shoved;c.cut=p.cut;c.sections=p.sections;c.laid=laid;
 c.loaded=carcass.metProps();   // (his death alone won't lay him like this again: made afresh, he is laid from here)
 game.corpsePoses()[{creature,level,slot}]=std::move(c);}
bool SoftwareRenderer::restoreSaved(const Game& game,bool creature,int level,std::uint64_t slot,std::uint64_t signature,Carcass& carcass){
 auto&book=game.corpsePoses();const auto it=book.find({creature,level,slot});if(it==book.end()||!it->second.loaded||it->second.signature!=signature)return false;
 const auto&k=it->second;Carcass::Pose p;p.age=k.age;p.asleep=k.asleep;p.shoved=k.shoved;p.cut=k.cut;p.sections=k.sections;return carcass.restorePose(p);}
void SoftwareRenderer::advanceCorpse(Carcass& carcass,const World& world,float target,bool watched){
 perf::Scope stepCost(perf::CorpseStep);
 if(!m_corpseBudgetActive){carcass.advance(world,target);return;}
 const auto start=std::chrono::steady_clock::now();
 // A fall being watched (a death, a body just shot) keeps real time: held to the shared milliseconds it paid one
 // tick a frame or none and fell in slow motion. Up to three ticks a frame each (real time down to 20 frames a
 // second), twelve between them all.
 if(watched){const int most=std::clamp(CorpseWatchedLimit-m_corpseWatched,0,3);
  const int paid=carcass.advanceLimited(world,target,most,std::chrono::steady_clock::time_point::max());m_corpseWatched+=paid;
  m_corpseWorkMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();return;}
 const double remaining=std::max(0.,CorpseBudgetMs-m_corpseWorkMs);
 const auto deadline=start+std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double,std::milli>(remaining));
 m_corpseSteps+=carcass.advanceLimited(world,target,std::max(0,CorpseStepLimit-m_corpseSteps),deadline);
 m_corpseWorkMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
}

// The turn that best takes one set of points onto another (Horn's quaternion, by power iteration): how far a man has to roll.
struct BestTurn {
 double s[3][3]{};Point3 from{},to{};
 void add(Point3 a,Point3 b){const double u[3]{a.x-from.x,a.y-from.y,a.z-from.z},v[3]{b.x-to.x,b.y-to.y,b.z-to.z};for(int i=0;i<3;++i)for(int j=0;j<3;++j)s[i][j]+=u[i]*v[j];}
 std::array<float,4> solve()const{
  double n[4][4]{{s[0][0]+s[1][1]+s[2][2],s[1][2]-s[2][1],s[2][0]-s[0][2],s[0][1]-s[1][0]},{0,s[0][0]-s[1][1]-s[2][2],s[0][1]+s[1][0],s[2][0]+s[0][2]},{0,0,-s[0][0]+s[1][1]-s[2][2],s[1][2]+s[2][1]},{0,0,0,-s[0][0]-s[1][1]+s[2][2]}};
  double shift=1e-9;for(int i=0;i<4;++i)for(int j=i;j<4;++j){n[j][i]=n[i][j];shift+=std::fabs(n[i][j])*(i==j?1:2);}
  double q[4]{1,.01,.013,.017};for(int k=0;k<160;++k){double w[4]{},l=0;for(int i=0;i<4;++i){w[i]=shift*.5*q[i];for(int j=0;j<4;++j)w[i]+=n[i][j]*q[j];l+=w[i]*w[i];}l=1/std::sqrt(std::max(l,1e-300));for(int i=0;i<4;++i)q[i]=w[i]*l;}
  const double sign=q[0]<0?-1:1;return {float(q[0]*sign),float(q[1]*sign),float(q[2]*sign),float(q[3]*sign)};}
};
Point3 rolled(const std::array<float,4>& q,Point3 p){const Point3 u{q[1],q[2],q[3]},t=cross3(u,p)*2;return p+t*q[0]+cross3(u,t);}
// Nobody lies where a man is standing. His ragdoll goes the moment he is not down, drawn or not: the props' solver had it on
// loan, and crates went on resting on somebody who had left.
void SoftwareRenderer::retireRisen(const Game& game){
 const auto& men=game.npcActors();const float now=game.elapsed();
 std::erase_if(m_corpses,[&](auto& entry){const auto slot=entry.first;auto& body=entry.second;if((slot>>60)!=0xA)return false;const size_t actor=size_t(slot&0x0FFFFFFFFFFFFFFFull);
  if(actor>=men.size()||men[actor].pose.clip==4||!body.carcass.built())return false;const auto& n=men[actor];
  if(getup::rising(n.track().visual,n.pose.clip)&&body.level==n.level){auto& r=m_risings[slot];r.seen=now;const auto& now3=body.carcass.triangles();r.from.assign(cleanupMeshes()[size_t(cleanupActorBody(n.track().visual))]->triangles.size(),{});
   for(size_t i=0;i<now3.size()&&i<body.faces.size();++i)if(size_t(body.faces[i])<r.from.size())for(int v=0;v<3;++v)r.from[size_t(body.faces[i])][size_t(v)]=now3[i].v[v].p;}
  game.corpsePoses().erase({false,body.level,slot});return true;});
 std::erase_if(m_risings,[&](const auto& e){const size_t actor=size_t(e.first&0x0FFFFFFFFFFFFFFFull);return actor>=men.size()||!getup::rising(men[actor].track().visual,men[actor].pose.clip);});
}
SoftwareRenderer::Corpse* SoftwareRenderer::humanCorpse(const Game& game,const World& w,int level,const ActorTrack& track,const ActorPose& pose,int actor,std::uint64_t slot,bool eager){
 static const bool enabled=[]{const char* v=std::getenv("RM_RAGDOLL");return !v||v[0]!='0';}();
 if(!enabled||!humanActorVisual(track.visual)||pose.clip!=4||track.platform||track.suspensionTop>pose.z)return nullptr;
 const float now=game.elapsed();
 // The clock ran back (a load, a new game): nothing kept is true any more.
 if(now+.001f<m_corpseClock)m_corpses.clear();m_corpseClock=now;
 bool headless=false,live=false;float from=1,age=1e4f;Point3 push{};const balance::Fall* fall=nullptr;
 if(actor>=0){
  const auto death=game.npcDeath(size_t(actor));
  // A knocked-out man taken hold of is limp too, from the end of his lying clip.
  if(!death.dead){if(!game.npcLimp(size_t(actor))){const auto stale=m_corpses.find(slot);if(stale!=m_corpses.end()&&stale->second.moved)m_corpses.erase(stale);return nullptr;}}
  headless=game.npcHeadless(size_t(actor));from=death.dead?death.from:1.f;push=death.push;if(death.dead&&!death.done){age=death.age;live=true;}
  // Lost his balance a moment ago: he falls from how he stood, not from flat on his back.
  if(!death.dead)if(const auto* f=balance::fallOf(game,size_t(actor));f&&now-f->at<5.f){fall=f;from=0;age=now-f->at;live=true;push={f->push.x,f->push.y,0};}
 }else if(!(track.deadState&&game.state(track.deadState))){
  // Laid down by the map: the track ends with him lying dead. One that dies on its track has lain
  // as long as its clock has run since the clip reached its end; one that starts dead, for ever.
  const auto&keys=track.keys;auto down=[](const ActorKey&k){return k.clip==4&&k.phase>=.999f;};
  if(pose.phase<.999f||keys.empty()||!down(keys.back()))return nullptr;
  for(size_t k=keys.size()-1;k>0;--k)if(down(keys[k])&&!down(keys[k-1])){const float since=float(game.state(track.timerState)-keys[k].timeMs)*.001f;if(since>=0&&since<8.f){age=since;live=true;}break;}
 }
 const bool cleanup=cleanupActorVisual(track.visual);const int role=cleanup?cleanupActorBody(track.visual):0,body=std::max(0,civilianActorBody(track.visual));
 auto mix=[](std::uint64_t h,float v){return (h^(std::uint64_t(std::bit_cast<std::uint32_t>(v))+0x9e3779b97f4a7c15ull+(h<<6)+(h>>2)));};
 std::uint64_t signature=mix(mix(mix(mix(mix(mix(std::uint64_t(level)*1315423911ull+std::uint64_t(track.visual),track.scale),pose.position.x),pose.position.y),pose.z),pose.yaw),from)^(headless?0x5bd1e995ull:0);
 // The death that made him, to the millimetre: a save's body is his when this matches (a load can leave his pose a
 // float's last bits from where it was).
 auto mixq=[](std::uint64_t h,float v,float per){return h^(std::uint64_t(std::llround(double(v)*per))+0x9e3779b97f4a7c15ull+(h<<6)+(h>>2));};
 const std::uint64_t identity=mixq(mixq(mixq(mixq(mixq(mixq(std::uint64_t(level)*1315423911ull+std::uint64_t(track.visual),track.scale,1000),pose.position.x,500),pose.position.y,500),pose.z,500),pose.yaw,500),from,1000)^(headless?0x5bd1e995ull:0);
 const auto cached=m_corpses.find(slot);
 const bool rebuild=cached==m_corpses.end()||(!cached->second.moved&&cached->second.signature!=signature)||(actor>=0&&cached->second.downs!=game.npcDowns(size_t(actor)))||!cached->second.carcass.built();
 if(rebuild&&!corpseBuildAllowed())return nullptr; // drawActor falls back to the authored death clip
 auto&corpse=m_corpses[slot];corpse.seen=now;corpse.level=level;
 if(rebuild){const int downs=actor>=0?game.npcDowns(size_t(actor)):0;
  perf::Scope buildCost(perf::CorpseBuild);
  const auto buildStart=std::chrono::steady_clock::now();
  struct BuildCharge{bool active;int& count;double& ms;std::chrono::steady_clock::time_point start;
   ~BuildCharge(){if(active){++count;ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}}}
   charge{m_corpseBudgetActive,m_corpseBuilds,m_corpseWorkMs,buildStart};
  Mesh& mesh=cleanup?*cleanupMeshes()[size_t(role)]:civilianMesh(body);
  corpse=Corpse{};corpse.signature=signature;corpse.seen=now;corpse.level=level;corpse.downs=downs;
  // After a load, laid exactly where the save had him laid, so his body is made the same to the bit.
  const CorpsePose* saved=nullptr;{const auto&book=game.corpsePoses();const auto it=book.find({false,level,slot});if(it!=book.end()&&it->second.loaded&&it->second.signature==identity)saved=&it->second;}
  const float laidX=saved?saved->laid[0]:pose.position.x,laidY=saved?saved->laid[1]:pose.position.y,laidZ=saved?saved->laid[2]:pose.z,laidYaw=saved?saved->laid[3]:pose.yaw;
  corpse.laid={laidX,laidY,laidZ,laidYaw};
  mesh.poseCreature(fall?0:4,from);
  const float scale=track.scale/std::max(.01f,mesh.maximum.y-mesh.minimum.y),c=std::cos(laidYaw),s=std::sin(laidYaw);
  const Vec2 over=fall?fall->pose.lean:Vec2{};const float overDrop=.5f*(over.x*over.x+over.y*over.y);
  auto transform=[&](Point3 p){const float up=p.y*scale;return Point3{laidX+(p.x*c+p.z*s)*scale+over.x*up,laidY+(-p.x*s+p.z*c)*scale+over.y*up,laidZ+up*(1-overDrop)};};
  std::vector<MeshTriangle> reeling;const auto* standing=&mesh.triangles;
  if(fall){const auto&supple=limber::skinOf(cleanup?-1-role:body,humanParts(mesh,cleanup?-1-role:body),mesh.bindTriangles());
   if(supple.ok&&supple.corner.size()==mesh.triangles.size()*3){limber::apply(supple,limber::bendAt(supple,mesh.triangles,fall->pose,{laidX,laidY,laidZ},laidYaw,scale,over,false),mesh.triangles,reeling);standing=&reeling;}}
  // A head a bite took is not part of him.
  const float neckY=mesh.minimum.y+(mesh.maximum.y-mesh.minimum.y)*.855f;const auto&rest=mesh.bindTriangles();
  std::vector<MeshTriangle> posed;posed.reserve(mesh.triangles.size());corpse.faces.reserve(mesh.triangles.size());
  for(size_t i=0;i<mesh.triangles.size();++i){
   if(headless&&i<rest.size()&&(rest[i].v[0].p.y+rest[i].v[1].p.y+rest[i].v[2].p.y)/3.f>neckY)continue;
   MeshTriangle face=(*standing)[i];for(auto&v:face.v)v.p=transform(v.p);posed.push_back(face);corpse.faces.push_back(int(i));}
  if(posed.empty()){m_corpses.erase(slot);return nullptr;}
  // Clear of the floor under him before he is let go: a clip's last frame can have a hand or a heel
  // through it, and a body that starts in the floor is pushed out of it, not laid on it.
  float rise=0;for(size_t i=0;i<posed.size();i+=3)for(const auto&v:posed[i].v){const float floor=w.supportBelow(v.p.x,v.p.y,std::max(v.p.z,laidZ)+.05f);if(floor>-50.f)rise=std::max(rise,floor+.03f-v.p.z);}
  rise=std::min(rise,.25f);if(!live&&actor<0)rise=std::max(rise,.03f);
  for(auto&face:posed)for(auto&v:face.v)v.p.z+=rise;
  // His parts, found once per body model from its rest pose: the joints turn as a man's do.
  static const bool rigged=[]{const char* v=std::getenv("RM_RAGDOLL_RIG");return !v||v[0]!='0';}();
  const humanoid::Labels&parts=humanParts(mesh,cleanup?-1-role:body);const bool told=rigged&&parts.ok;
  Carcass::Rig rig=told?humanoid::rig(parts,mesh.bindTriangles(),corpse.faces):Carcass::Rig{};
  // The rest pose turned (and mirrored) as he is laid into the world, so it differs from his posed
  // body only by how each part has turned.
  auto turn=[&](Point3 p){return Point3{(p.x*c+p.z*s)*scale,(-p.x*s+p.z*c)*scale,p.y*scale};};
  for(auto&face:rig.bind)for(auto&v:face.v)v.p=turn(v.p);rig.forward=turn(rig.forward);
  corpseLands(game,level,{pose.position.x,pose.position.y,pose.z},2,corpse.carcass);
  corpse.carcass.build(posed,w,push,track.scale/1.7f,unsigned(slot*2654435761ull)^unsigned(slot>>32)*40503u^0x2545f491u,.05f,told?&rig:nullptr);
  corpse.live=live;corpse.base=now-(live?age:0.f);if(fall)corpse.moved=true;   // (a round that finishes him on the floor must not stand him up again)
  // A fall being watched takes the round that killed him (fired the moment he died) on the part it hit,
  // and every round after; one first seen after it ended takes only rounds from now on.
  corpse.rayClock=live?corpse.base-.25f:now;corpse.lastSeen=now;
  // After a load: the pose the save kept for this body (the same death), not its fall made again; only rounds fired
  // from now on reach it.
  if(saved&&restoreSaved(game,false,level,slot,identity,corpse.carcass)){corpse.rayClock=now;corpse.moved=corpse.carcass.shoved();}
 }
 // A fall still being watched runs on its clock; one first seen after it ended has already ended.
 auto&carcass=corpse.carcass;
 if(live)corpse.base=now-age;
 const bool clocked=live||corpse.live;
 {std::vector<Carcass::Solid> solids;corpseSolids(game,level,carcass.centre(),carcass.radius(),actor,solids);carcass.solids(std::move(solids));corpseLands(game,level,carcass.centre(),carcass.radius(),carcass);}
 // Rounds put into him: each shoves the part it meets, where it meets it (a shotgun's pellets each), at
 // the moment it was fired. His body is never shot apart.
 static const bool rounds=[]{const char* v=std::getenv("RM_CORPSE_ROUNDS");return !v||v[0]!='0';}();
 if(rounds){float newest=corpse.rayClock;const Vec2 here=game.chunkOffset(level);
  for(const auto&ray:game.shotRays()){if(ray.time<=corpse.rayClock||ray.time>now+.001f)continue;
   const Vec2 shift=game.chunkOffset(ray.level)-here;const Point3 origin{ray.origin.x+shift.x,ray.origin.y+shift.y,ray.origin.z};
   if(clocked&&ray.time-corpse.base>carcass.age()){
    advanceCorpse(carcass,w,ray.time-corpse.base,true);
    if(m_corpseBudgetActive&&carcass.age()+1.f/120<ray.time-corpse.base)break;
   }
   newest=std::max(newest,ray.time);
   std::vector<Carcass::Event> events;carcass.strike(Carcass::Ray{origin,ray.direction,ray.range+.5f,ray.damage,ray.impulse,false},events);}
  corpse.rayClock=newest;}
 const float frame=std::clamp(now-corpse.lastSeen,0.f,.1f);corpse.lastSeen=now;
 const float target=clocked?now-corpse.base:1e4f;
 // A missed prewarm must not turn first visibility into twenty seconds of simulation.
 // Play advances at most one cold slice per body per render frame; inspections retain eager posing.
 // In a hand its ticks are paid by the hand (BodyGrabView.cpp).
 if(carcass.holding()){}
 else if(target>=1e3f){if(!carcass.asleep()&&!carcass.shoved()){
   if(m_corpseBudgetActive){
    if(corpse.warmFrame!=m_corpseFrame&&m_corpseSteps<CorpseStepLimit&&m_corpseWorkMs<CorpseBudgetMs){
     corpse.warmFrame=m_corpseFrame;advanceCorpse(carcass,w,carcass.age()+.12f);
    }
   }else if(eager)for(int guard=0;guard<4&&!carcass.asleep();++guard)carcass.advance(w,carcass.age()+5.f);
   else carcass.advance(w,carcass.age()+.12f);
  }else{
   // The frames add up: asked for less than half a tick past its clock (over 120 frames a second) it never stepped.
   corpse.owed=std::clamp(corpse.owed,carcass.age(),carcass.age()+.1f)+frame;advanceCorpse(carcass,w,corpse.owed,carcass.shoved());}}
 else advanceCorpse(carcass,w,target,true);
 publishPose(game,false,level,slot,identity,carcass,corpse.published,corpse.publishedAsleep,corpse.laid);
 game.publishBody(level,slot,clocked||carcass.asleep()||carcass.shoved()||carcass.holding(),carcass.guest());
 // Winded, he will want to get up: which way up he is, and where his hips and shoulders are.
 if(actor>=0&&cleanup&&game.npcWinded(size_t(actor))){const auto& part=humanParts(*cleanupMeshes()[size_t(role)],-1-role).part;const auto& rest=cleanupMeshes()[size_t(role)]->bindTriangles();const auto& now3=carcass.triangles();
  struct Mean {Point3 sum{};int n=0;void add(Point3 p){sum=sum+p;++n;}Point3 of()const{return n?sum*(1.f/float(n)):Point3{};}} hips,chest,front,back;float middle=0;int many=0;
  auto depth=[&](size_t f){return (rest[f].v[0].p.z+rest[f].v[1].p.z+rest[f].v[2].p.z)/3;};
  for(int pass=0;pass<2;++pass)for(size_t i=0;i<now3.size()&&i<corpse.faces.size();++i){const size_t f=size_t(corpse.faces[i]);if(f>=part.size()||(part[f]!=humanoid::Chest&&part[f]!=humanoid::Pelvis))continue;
   if(!pass){if(part[f]==humanoid::Chest){middle+=depth(f);++many;}continue;}
   const Point3 at=(now3[i].v[0].p+now3[i].v[1].p+now3[i].v[2].p)*(1.f/3);if(part[f]==humanoid::Pelvis){hips.add(at);continue;}chest.add(at);(depth(f)>middle/float(std::max(1,many))?front:back).add(at);}
  if(hips.n&&chest.n&&front.n&&back.n)game.reportLying(size_t(actor),{hips.of(),chest.of(),front.of()-back.of(),front.of().z<back.of().z,level,now});}
 // Bodies no longer drawn are let go after a while: the same one is made the same way again.
 if(m_corpses.size()>64)std::erase_if(m_corpses,[&](const auto&entry){return entry.second.seen<now-30.f;});
 return &corpse;
}
// A light shaft's light (STRUCT material 53), worked out once from the world it falls in. Its box is lit
// in at the top of the side away from `facing` and down to the floor at the facing side: that slant is the
// light's way. Over the face it comes in by (across the box's width, up its height) a grid of points; at
// each, whether the light comes through there (nothing between the point and the light's side: the
// breach's hole and the glass let it, the wall round them does not) and where the ray from it lands (the
// floor, or the first thing in its way: a bench, a pillar, a wall). The cards are laid between these
// points, so a shaft starts at the opening's outline and stops where it is caught, never past a wall.
const LightShaftShape& lightShaftShape(const World& w,size_t index){
 static std::mutex lock;static std::map<std::tuple<std::uint64_t,size_t,std::uint64_t>,LightShaftShape> cache;   // by the map (its serial, world and slot: never its address), the shaft and its box
 const Structure& s=w.structures()[index];const auto identity=w.definitionIdentity();
 const std::uint64_t id=identity.serial*1099511628211ull^(std::uint64_t(identity.world)<<40)^std::uint64_t(std::uint32_t(identity.level));
 std::uint64_t key=1469598103934665603ull;
 for(float v:{s.x1,s.y1,s.x2,s.y2,s.bottom,s.top,float(s.facing&3),float(w.structures().size())})key=(key^std::bit_cast<std::uint32_t>(v))*1099511628211ull;
 std::lock_guard guard(lock);
 if(cache.size()>512)cache.clear();
 auto [found,fresh]=cache.try_emplace({id,index,key});LightShaftShape& shape=found->second;if(!fresh)return shape;
 const int f=s.facing&3;const Vec2 forward=f==0?Vec2{0,1}:f==1?Vec2{1,0}:f==2?Vec2{0,-1}:Vec2{-1,0},side{forward.y,-forward.x};
 const float cx=(s.x1+s.x2)*.5f,cy=(s.y1+s.y2)*.5f,hw=(f%2?s.y2-s.y1:s.x2-s.x1)*.5f,hd=(f%2?s.x2-s.x1:s.y2-s.y1)*.5f,height=s.top-s.bottom;
 auto P=[&](float u,float v,float z){return Point3{cx+side.x*u+forward.x*v,cy+side.y*u+forward.y*v,z};};
 const Point3 run{forward.x*2*hd,forward.y*2*hd,-height};const Point3 along=run*(1.f/std::max(std::sqrt(goreDot(run,run)),1e-4f));
 const int columns=std::clamp(int(std::ceil(2*hw/.1f))+1,4,48),rows=std::clamp(int(std::ceil(height/.1f))+1,4,48);
 shape.columns=columns;shape.rows=rows;const size_t n=size_t(columns*rows);
 shape.from.resize(n);shape.to.resize(n);shape.fade.assign(n,0.f);shape.lands.assign(n,0);
 std::vector<std::uint8_t> open(n,0);Point3 normal;
 for(int j=0;j<rows;++j)for(int i=0;i<columns;++i){const size_t k=size_t(j*columns+i);
  const float u=-hw+2*hw*float(i)/float(columns-1),z=s.bottom+height*float(j)/float(rows-1);
  const Point3 e=P(u,-hd,z);shape.from[k]=shape.to[k]=e;
  if(z<=s.bottom+.01f)continue;
  // Lit here when nothing stands between this point (a little way into the room) and the light's side.
  const Point3 in=e+along*.25f;if(w.lightRayHit(in,in-along*1.75f,normal)<.999f)continue;
  // Where it lands: the floor at the box's bottom, or the first solid in its way.
  const Point3 start=e+along*.02f,end=e+run*((z-s.bottom)/height);
  const float hit=std::min(w.lightRayHit(start,end,normal),1.f);
  shape.to[k]=start+(end-start)*hit;shape.lands[k]=hit>=.999f||normal.z>.7f;open[k]=1;}
 // Soft at the opening's edges: a point fades by how far it lies (across, and up or down) from the nearest
 // point the light does not come through, or from the box's edge.
 const float du=2*hw/float(columns-1),dz=height/float(rows-1);
 auto ease=[](float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);};
 for(int j=0;j<rows;++j)for(int i=0;i<columns;++i){const size_t k=size_t(j*columns+i);if(!open[k])continue;
  int a=0,b=0,c=0,d=0;
  while(i-a-1>=0&&open[size_t(j*columns+i-a-1)])++a;while(i+b+1<columns&&open[size_t(j*columns+i+b+1)])++b;
  while(j-c-1>=0&&open[size_t((j-c-1)*columns+i)])++c;while(j+d+1<rows&&open[size_t((j+d+1)*columns+i)])++d;
  shape.fade[k]=ease((float(std::min(a,b))+.5f)*du/.45f)*ease((float(std::min(c,d))+.5f)*dz/.35f);}
 return shape;
}
// Which faces of a model are on the inside of it, for FIXTURE hollow=1: the ones that see more of the model whichever side of them you
// look from. (Not by how they are wound: the pack that has the ducts winds the straight ones inside out and the bends outside in.)
// 0 outside; otherwise which way along its own normal the open middle is. Worked out once a model.
static const std::vector<signed char>& innerFaces(int model,const std::vector<MeshTriangle>& faces){
 static std::mutex guard;static std::map<int,std::vector<signed char>> known;std::lock_guard<std::mutex> lock(guard);
 auto [found,fresh]=known.try_emplace(model);auto& inner=found->second;if(!fresh)return inner;inner.assign(faces.size(),0);
 constexpr int Looks=16;
 for(size_t i=0;i<faces.size();++i){const auto& f=faces[i];Point3 n=cross3(f.v[1].p-f.v[0].p,f.v[2].p-f.v[0].p);const float len=std::sqrt(goreDot(n,n));if(len<1e-9f)continue;n=n*(1/len);
  Point3 u=cross3(n,std::fabs(n.x)<.7f?Point3{1,0,0}:Point3{0,1,0});u=u*(1/std::sqrt(goreDot(u,u)));const Point3 v=cross3(n,u),from=(f.v[0].p+f.v[1].p+f.v[2].p)*(1/3.f);
  int met[2]={0,0};float far_[2]={0,0};   // on this side and on that: how many looks met metal, and how far off it was
  for(int side=0;side<2;++side)for(int k=0;k<Looks;++k){const float up=.25f+.7f*(float(k)+.5f)/Looks,round=float(k)*2.39996f,out=std::sqrt(1-up*up);
   const Point3 d=n*(side?-up:up)+u*(out*std::cos(round))+v*(out*std::sin(round));float nearest=1e9f;
   for(size_t j=0;j<faces.size();++j)if(float t=0;j!=i&&rayTriangle(faces[j],from,d,t))nearest=std::min(nearest,t);
   if(nearest<1e8f){++met[side];far_[side]+=nearest;}}
  // A duct open at both ends still has metal in most directions. The outside of one has it in next to none.
  if(std::min(met[0],met[1])*5>=Looks*2)inner[i]=far_[0]/float(met[0])>far_[1]/float(met[1])?1:-1;}
 return inner;
}
void SoftwareRenderer::drawScene(const Game& game,bool clearDepth,int level){
 static const Texture* leafPane=nullptr;   // the windows' own pane sheet, for the doors
 perf::Scope frameProfile(perf::Scene);
 if(clearDepth&&!m_gpuFrame)std::fill(m_zbuffer.begin(),m_zbuffer.end(),std::numeric_limits<float>::infinity());
 // Opt-in CPU stage trace. Keep the stream buffered and isolate trace runs from benchmarks.
 static const bool traceChunks=std::getenv("RM_TRACE_CHUNKS")!=nullptr;
 static thread_local int traceFrame=0;
 if(traceChunks&&(level<0||level==game.level())&&!m_ahead)++traceFrame;
 auto traceStart=traceChunks?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
 auto tracePhase=[&](const char* tag){
  if(!traceChunks)return;
  static thread_local std::ofstream log("chunk-time.csv");
  auto now=std::chrono::steady_clock::now();
  double us=std::chrono::duration<double,std::micro>(now-traceStart).count();
  if(us>=3.)log<<traceFrame<<','<<game.level()<<','<<level<<','<<int(m_ahead!=nullptr)<<','<<tag<<','<<us<<'\n';
  traceStart=std::chrono::steady_clock::now();
 };
 struct TraceExit { decltype(tracePhase)& mark;~TraceExit(){mark("exit");} } traceExit{tracePhase};
 if(level<0)level=game.level();const auto&w=m_ahead?*m_ahead->world:game.chunkWorld(level);
 const float dormantFloor=game.dormantBelow(level);
 auto player=m_view;player.pos+=game.chunkOffset(game.level())-game.chunkOffset(level);
 // One immutable camera basis per chunk draw, rather than thread-local angle
 // comparisons and player lookups at every triangle corner and light probe.
 const float cameraCy=std::cos(player.angle),cameraSy=std::sin(player.angle);
 const float cameraCp=std::cos(player.pitch/140.f),cameraSp=std::sin(player.pitch/140.f);
 auto cameraPoint=[&](Point3 point,const Game&){
  float x=point.x-player.pos.x,y=point.y-player.pos.y,z=point.z-(player.z+player.eye);
  float forward=x*cameraCy+y*cameraSy;
  return Point3{-x*cameraSy+y*cameraCy,z*cameraCp-forward*cameraSp,forward*cameraCp+z*cameraSp};
 };
 auto&m_lightingCache=m_chunkLighting[w.level()];
 // Architecture and fixture lighting are baked from immovable occluders.
 // Door leaves render separately at their exact pose; invalidating a whole
 // chunk at each animation step caused repeated shadow bakes and uploads.
 if(m_lightingCache.size()>250000)dropLighting(w.level());
 bool movingGeometry=false;
 int shadowBudget=m_shadowBudgetLimit;
 // Rebuilding a VBO for a different World instance must retain valid probe
 // samples for the same authored sources. Invalidate only actual source edits,
 // before binning or probing, rather than discarding prior neighbor bakes.
 std::uint64_t fixedLightSourceKey=1469598103934665603ull;
 auto hashLightSource=[&](std::uint64_t value){fixedLightSourceKey^=value;fixedLightSourceKey*=1099511628211ull;};
 hashLightSource(w.lights().size());
 for(const auto&light:w.lights())if(!light.cargoLift&&!(w.hasLift()&&&light==&w.lights().back())){
  hashLightSource(static_cast<std::uint64_t>(light.mount));
  for(float value:{light.position.x,light.position.y,light.z,light.yaw,light.intensity,light.range,light.kelvin,light.tint,light.gel.x,light.gel.y,light.gel.z})hashLightSource(std::bit_cast<std::uint32_t>(value));
 }
 if(m_chunkLightSourceKeys[w.level()]!=fixedLightSourceKey){
  m_chunkLightSourceKeys[w.level()]=fixedLightSourceKey;dropLighting(w.level());m_chunkLightCells[w.level()].clear();m_chunkLightCounts[w.level()]=0;
 }
 tracePhase("keyed");
 // Light probes (LightProbes.h): this map's baked fill and crystal glow once its bake has landed
 // (the map in play waits for its first; one streaming in uses the flat room bounce until then).
 const ProbeBake* probeBake=m_farChunk?nullptr:chunkProbes(game,level,w,fixedLightSourceKey,level==game.level()||m_environmentInspection);
 tracePhase("probes");
 const IrradianceVolume* probes=probeBake&&!probeBake->volume.empty()?&probeBake->volume:nullptr;
 if(m_gpuFrame&&m_gpu&&!m_ahead)m_gpu->useProbes(level,probeBake,m_chunkProbes[size_t(level)].key,game.chunkOffset(level));
 auto probeFill=[&](Point3 p,Point3 n){const auto s=probes->sample(p,n);return probeShoulder((s[0]*.2126f+s[1]*.7152f+s[2]*.0722f)*ProbeGain);};
 // Outdoors the sky's share of the flat ambient follows how much sky the point sees.
 auto skyOpen=[&](Point3 p,Point3 n){return probes&&w.outdoors()?.45f+.55f*probes->sample(p,n)[3]:1.f;};
 tracePhase("floor");
 // A light's pose is immutable during a draw. Reuse its exact emitter and
 // shadow samples instead of evaluating wall-lamp trigonometry per receiver.
 const auto sun=w.sun();
 const float outdoorFill=w.outdoors()?w.outdoorAmbient():0.f; // the sky's flat fill (World::outdoorAmbient)
 // Dynamic geometry and the vertex-lit fallback take an unshadowed sun term;
 // static caches get the shadowed per-pixel sun in the scene shader.
 auto sunTerm=[&](Point3 normal){return sun.intensity>0?sun.intensity*.4f*std::max(0.f,normal.x*sun.direction.x+normal.y*sun.direction.y+normal.z*sun.direction.z):0.f;};
 struct LightFrame {Point3 emitter,target;std::array<Point3,3> shadowSamples;};
 std::vector<LightFrame> lightFrames;lightFrames.reserve(w.lights().size());
 for(const auto&light:w.lights()){
  auto emitter=light.emitter(),target=light.shadowTarget();
  Point3 spread=light.mount==WorldLightMount::Wall?Point3{-std::sin(light.yaw)*.45f,std::cos(light.yaw)*.45f,0}:Point3{1,0,0};
  lightFrames.push_back({emitter,target,{{target+spread*-.18f,target+spread*0.f,target+spread*.18f}}});
 }
 // Switchable lamps (state, timer, flicker) never enter a baked value: each
 // keeps its unpowered contribution beside the cache and is scaled by its power
 // per frame. Vulkan uses per-pixel lamps for these maps; the CPU fallback
 // scales the cached contributions directly. Darkness removes only ambient.
 const float darkness=ownDarkness(game);
 std::vector<float> lampPowers(w.lights().size(),1.f);std::vector<std::uint8_t> lampSwitchable(w.lights().size(),0);bool anySwitchable=false;
 for(size_t i=0;i<w.lights().size()&&i<2000;++i){const auto&light=w.lights()[i];if(!light.switchable()||(w.hasLift()&&i+1==w.lights().size()))continue;lampSwitchable[i]=1;anySwitchable=true;lampPowers[i]=game.lampPower(light);}
 auto lampPower=[&](size_t source){return lampPowers[source];};
 auto ambientDarkness=[&]{return m_staticGeometryBuild?0.f:darkness;};
 constexpr std::uint64_t AmbientTag=1ull<<53,OpenTag=2047ull<<53,AirTag=2046ull<<53;auto lampTag=[](size_t source){return std::uint64_t(source+2)<<53;};  // lampTag counts up from 2: a map would need 2044 lamps to meet AirTag
 // Bin lights in 4 m cells; a stacked map must not scan every storey's lamps
 // for each surface sample. The radius test below remains the exact filter.
 auto&lightCells=m_chunkLightCells[w.level()];
 auto lightCell=[](Point3 p){int x=std::clamp(int(std::floor((p.x+4)/4)),0,7),y=std::clamp(int(std::floor((p.y+4)/4)),0,7),z=std::clamp(int(std::floor((p.z+12)/4)),0,7);return (z*8+y)*8+x;};
 auto rebuildLightCells=[&]{
 lightCells.assign(512,{});m_chunkLightCounts[w.level()]=w.lights().size();
 for(const auto& light:w.lights()){
  if(w.hasLift()&&&light==&w.lights().back())continue;
  auto emitter=lightFrames[size_t(&light-w.lights().data())].emitter;
  for(int z=0;z<8;++z)for(int y=0;y<8;++y)for(int x=0;x<8;++x){
   auto separation=[](float p,int cell,float origin){float lo=cell==0?-1000.f:origin+cell*4,hi=cell==7?1000.f:origin+(cell+1)*4;return std::max({lo-p,0.f,p-hi});};
   float dx=separation(emitter.x,x,-4),dy=separation(emitter.y,y,-4),dz=light.cargoLift?0.f:separation(emitter.z,z,-12);
   if(dx*dx+dy*dy+dz*dz<=light.range*light.range+.01f)lightCells[(z*8+y)*8+x].push_back(size_t(&light-w.lights().data()));
  }
 }
 };
 if(lightCells.empty()||m_chunkLightCounts[w.level()]!=w.lights().size())rebuildLightCells();
 // Merge authored deck runs into opaque rectangles. Only reject a complete
 // projected bounding box covered by one rectangle: shaft/stair openings stay
 // visible at every camera height, with no arbitrary floor-distance cutoff.
 std::vector<Structure> occluders;
 if(w.hasLift()&&m_visibilityCulling)for(const auto&layer:w.layers())if(layer.thickness>0){
  size_t first=occluders.size();
  for(int y=0;y<24;++y)for(int x=0;x<24;){if(layer.rows[y][x]!='='){++x;continue;}int begin=x;while(x<24&&layer.rows[y][x]=='=')++x;
   bool joined=false;for(size_t i=first;i<occluders.size();++i){auto&o=occluders[i];if(o.x1==begin&&o.x2==x&&o.y2==y){o.y2=float(y+1);joined=true;break;}}
   if(!joined)occluders.push_back({float(begin),float(y),float(x),float(y+1),layer.elevation-layer.thickness,layer.elevation});
  }
 }
 // Only actual opaque box draws qualify. Rails, glass, the faceted vessel
 // and collision-only proxies do not fill their collision bounds visually.
 if(m_visibilityCulling)for(const auto&s:w.structures())
  // Material 30 was missing here, so every invisible collider hid whatever stood behind it. A monster
  // behind a cage was simply not drawn. The comment above had promised otherwise the whole time.
  if(!s.rail&&!s.drape&&!s.placed&&!paintSkin(s)&&s.shape==ShapeBox&&s.material!=1&&s.material!=6&&s.material!=9&&s.material!=CollisionProxyMaterial&&!seeThroughMaterial(s.material)&&
     s.top-s.bottom>=1.5f&&std::max(s.x2-s.x1,s.y2-s.y1)>=1.5f&&
     s.x2>s.x1&&s.y2>s.y1)occluders.push_back(s);
 Point3 eye{player.pos.x,player.pos.y,player.z+player.eye};
 // Use only real wall faces of the camera room. Each run ends at a gap or a
 // doorway. Never use collision hulls or an assumed full-height tile.
 if(m_gpuFrame&&m_visibilityCulling&&!m_ahead&&level==game.level()&&!w.outdoors()&&!w.hasTerrain()&&
    w.authored()&&eye.x>=0&&eye.x<24&&eye.y>=0&&eye.y<24&&w.tile(int(eye.x),int(eye.y))!='#'){
  const auto offset=game.chunkOffset(level);
  for(int face=0;face<4;++face){
   const bool alongY=face<2;const int side=(face&1)?23:0;
   const float plane=side?23.f:1.f;
   const float axis=alongY?eye.x:eye.y;
   if(side?axis>plane-.3f:axis<plane+.3f)continue;
   auto wall=[&](int j){return w.tile(alongY?side:j,alongY?j:side)=='#'&&
    w.tile(alongY?(side?22:1):j,alongY?j:(side?22:1))!='#';};
   for(int i=0;i<24;){
    if(!wall(i)){++i;continue;}
    const int from=i;float bottom=-1e9f,top=1e9f;
    while(i<24&&wall(i)){
     bottom=std::max(bottom,w.floorHeight(alongY?plane:i+.5f,alongY?i+.5f:plane));
     top=std::min(top,w.wallHeight(alongY?side:i,alongY?i:side));++i;
    }
    if(i-from<2||top-bottom<1.f)continue;
    m_gpu->addOpaqueWall({offset.x+(alongY?plane:from),offset.y+(alongY?from:plane),bottom,
                          offset.x+(alongY?plane:i),offset.y+(alongY?i:plane),top});
   }
  }
 }
 // The walls of the room you're standing in hide next door's furniture too. Nobody had told next door.
 const Vec2 roomShift=game.chunkOffset(level);
 if(m_visibilityCulling&&!m_ahead){
  if(level==game.level()){m_roomOccluders=occluders;for(auto&o:m_roomOccluders){o.x1+=roomShift.x;o.x2+=roomShift.x;o.y1+=roomShift.y;o.y2+=roomShift.y;}}
  else for(auto o:m_roomOccluders){o.x1-=roomShift.x;o.x2-=roomShift.x;o.y1-=roomShift.y;o.y2-=roomShift.y;occluders.push_back(o);}
 }
 // Everything that moves asks all of these, so ask the ones that fill the view. A crate across the hall hides nothing.
 constexpr size_t MostOccluders=40;
 if(occluders.size()>MostOccluders){
  auto fills=[&](const Structure&s){const float x=std::clamp(eye.x,s.x1,s.x2)-eye.x,y=std::clamp(eye.y,s.y1,s.y2)-eye.y,z=std::clamp(eye.z,s.bottom,s.top)-eye.z;
   const float w=s.x2-s.x1,d=s.y2-s.y1,h=s.top-s.bottom;return (std::fabs(x)>.01f?d*h:0.f)/std::max(.25f,x*x+y*y+z*z)+(std::fabs(y)>.01f?w*h:0.f)/std::max(.25f,x*x+y*y+z*z)+(std::fabs(z)>.01f?w*d:0.f)/std::max(.25f,x*x+y*y+z*z);};
  std::vector<std::pair<float,size_t>> order;order.reserve(occluders.size());for(size_t i=0;i<occluders.size();++i)order.push_back({-fills(occluders[i]),i});
  std::nth_element(order.begin(),order.begin()+MostOccluders,order.end());
  std::vector<Structure> best;best.reserve(MostOccluders);for(size_t i=0;i<MostOccluders;++i)best.push_back(occluders[order[i].second]);occluders.swap(best);
 }
 std::sort(occluders.begin(),occluders.end(),[&](const Structure&a,const Structure&b){
  auto distance=[&](const Structure&s){float x=std::clamp(eye.x,s.x1,s.x2)-eye.x,y=std::clamp(eye.y,s.y1,s.y2)-eye.y,z=std::clamp(eye.z,s.bottom,s.top)-eye.z;return x*x+y*y+z*z;};
  return distance(a)<distance(b);
 });
 // Something being drawn as it was made and seen where it is now (World Placement): turned, shifted, and a lid lifted first.
 const Pose* turnedBy=nullptr;float tippedBy=0;Point3 tipAbout{};
 auto placedAt=[&](Point3 p){if(tippedBy!=0){const float cs=std::cos(tippedBy),sn=std::sin(tippedBy),y=p.y-tipAbout.y,z=p.z-tipAbout.z;p.y=tipAbout.y+y*cs-z*sn;p.z=tipAbout.z+y*sn+z*cs;}return turnedBy->out(p);};
 auto hidden=[&](Point3 a,Point3 b){
  if(m_staticGeometryBuild||turnedBy)return false;
  for(const auto&o:occluders){
   // Project all eight bound corners onto a separating slab plane. Requiring
   // complete coverage by one solid rectangle preserves every doorway/edge.
   float lo[]={o.x1,o.y1,o.bottom},hi[]={o.x2,o.y2,o.top};
   float e[]={eye.x,eye.y,eye.z},mn[]={a.x,a.y,a.z},mx[]={b.x,b.y,b.z};
   for(int axis=0;axis<3;++axis){
    if(!((e[axis]>hi[axis]+.03f&&mx[axis]<lo[axis]-.03f)||(e[axis]<lo[axis]-.03f&&mn[axis]>hi[axis]+.03f)))continue;
    float plane=(lo[axis]+hi[axis])*.5f;bool covered=true;
    for(int side=0;side<2&&covered;++side){float t=(plane-e[axis])/((side?mx[axis]:mn[axis])-e[axis]);
     for(int other=0;other<3;++other)if(other!=axis){
      float p=e[other]+(mn[other]-e[other])*t,q=e[other]+(mx[other]-e[other])*t;
      if(std::min(p,q)<lo[other]+.005f||std::max(p,q)>hi[other]-.005f){covered=false;break;}
     }
    }
    if(covered)return true;
   }
  }return false;
 };
 float farPlane=w.outdoors()?game.viewDistance():std::max(160.f,w.definition().viewDistance>0?game.viewDistance():0.f);
 // VR headsets outrun the desktop frustum; keep sphere/edge culling but widen
 // the planes so peripheral geometry does not pop at the HMD borders.
 const Projection projection{float(m_width)/m_height};
 float hx=m_vrRendering?.72f:Projection::horizontal,hy=m_vrRendering?1.15f:projection.vertical(),hr=m_vrRendering?1.95f:std::sqrt(1+hx*hx),vr=m_vrRendering?2.65f:std::sqrt(1+hy*hy);
 auto outside=[&](Point3 p){if(m_staticGeometryBuild)return 0u;if(!m_vrRendering)return projection.outside(p.x,p.y,p.z)|(p.z>farPlane?32u:0u);unsigned mask=0;if(p.z<Projection::nearPlane)mask|=1;if(p.z+p.x*hx<0)mask|=2;if(p.z-p.x*hx<0)mask|=4;if(p.z+p.y*hy<0)mask|=8;if(p.z-p.y*hy<0)mask|=16;if(p.z>farPlane)mask|=32;return mask;};
 auto sphereVisible=[&](Point3 point,float radius){if(m_staticGeometryBuild)return true;
  if(turnedBy)point=placedAt(point);
  if(m_gpuFrame&&m_gpu->shadowsNear({point.x+roomShift.x,point.y+roomShift.y,point.z},radius))return true;   // out of sight, but its shadow is not
  if(!m_visibilityCulling)return true;auto p=cameraPoint(point,game);if(!(p.z+radius>Projection::nearPlane&&p.z-radius<farPlane&&p.z+p.x*hx+radius*hr>0&&p.z-p.x*hx+radius*hr>0&&p.z+p.y*hy+radius*vr>0&&p.z-p.y*hy+radius*vr>0))return false;
  // In the view cone is not the same as in view. Headsets keep the cone alone: their eyes are not where the player's is.
  if(m_vrRendering||m_ahead||!m_gpuFrame)return true;
  const Point3 reach{radius,radius,radius},lo=point-reach,hi=point+reach;if(hidden(lo,hi))return false;
  return level==game.level()||!m_gpu->behindOpaqueWall({roomShift.x+lo.x,roomShift.y+lo.y,lo.z,roomShift.x+hi.x,roomShift.y+hi.y,hi.z});};
 auto flashPitch=player.pitch/140.f,flashCp=std::cos(flashPitch),flashSp=std::sin(flashPitch);
 Point3 flashForward{std::cos(player.angle)*flashCp,std::sin(player.angle)*flashCp,flashSp};
 bool flashlightEnabled=game.flashlightOn();int flashlightRayBudget=4096;
 const float muzzleFlash=game.muzzleFlash(),muzzleFalloff=.045f-.033f*game.darkness();
 Point3 muzzlePoint{eye.x+flashForward.x*.42f,eye.y+flashForward.y*.42f,eye.z+flashForward.z*.42f-.10f};
 // NPC gun flashes in darkness, sparks and arcs light the room too (world space to this chunk).
 const auto weaponFlashes=game.weaponFlashes();const auto chunkOrigin=game.chunkOffset(level);
 auto flashlightContribution=[&](Point3 point,Point3 normal){
  if(!flashlightEnabled)return 0.f;Point3 delta=point-eye;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;if(d2<.04f||d2>196.f)return 0.f;
  float distance=std::sqrt(d2),along=(delta.x*flashForward.x+delta.y*flashForward.y+delta.z*flashForward.z)/distance;if(along<=.80f)return 0.f;
  float cone=std::clamp((along-.80f)/.16f,0.f,1.f);cone=cone*cone*(3.f-2.f*cone);
  float nl=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z),facing=.65f;if(nl>.00001f)facing=.30f+.70f*std::fabs((normal.x*delta.x+normal.y*delta.y+normal.z*delta.z)/(nl*distance));
  // Never treat an untested receiver as visible when the ray budget runs out.
  if(flashlightRayBudget<=0)return 0.f;
  if(flashlightRayBudget>0){--flashlightRayBudget;float startT=0.f;
   if(eye.x<.01f&&delta.x>0)startT=std::max(startT,(.01f-eye.x)/delta.x);if(eye.x>23.99f&&delta.x<0)startT=std::max(startT,(23.99f-eye.x)/delta.x);
   if(eye.y<.01f&&delta.y>0)startT=std::max(startT,(.01f-eye.y)/delta.y);if(eye.y>23.99f&&delta.y<0)startT=std::max(startT,(23.99f-eye.y)/delta.y);
   startT=std::clamp(startT,0.f,.98f);auto start=eye+delta*startT;
   if(!w.rayClear({start.x,start.y},start.z,{point.x,point.y},point.z,true,false))return 0.f;
  }
  // Match the surface and haze shaders, including the zero slope at both ends.
  const float t=std::clamp((14.f-distance)/2.5f,0.f,1.f);
  return cone*facing*1.9f/(1.f+d2*.020f)*(t*t*(3.f-2.f*t));
 };
 // Sparks and arcs: a small source near the wall, so a steeper falloff and a gentler gain than a gun's,
 // all of them summed under a soft shoulder -- this rasteriser has no tone curve, and several strikes at
 // once must lift a wall, not burn it white (the Vulkan path holds them in its display curve).
 const float electricFalloff=.55f-.4f*game.darkness();constexpr float ElectricShoulder=.75f;
 auto muzzleContribution=[&](Point3 point,Point3 normal){
  float total=0.f,electric=0.f;
  for(int flash=0;flash<=int(weaponFlashes.size());++flash){float strength=flash==0?muzzleFlash:weaponFlashes[size_t(flash-1)].strength;if(strength<=0.f)continue;
   const auto&f=weaponFlashes[size_t(std::max(flash-1,0))];auto delta=point-(flash==0?muzzlePoint:Point3{f.at.x-chunkOrigin.x,f.at.y-chunkOrigin.y,f.at.z});
   const float reach2=flash==0?144.f:f.reach*f.reach;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;if(d2>=reach2)continue;
   float distance=std::sqrt(std::max(.001f,d2));float facing=.35f+.65f*std::fabs(normal.x*delta.x+normal.y*delta.y+normal.z*delta.z)/distance;
   float edge=1.f-d2/reach2;
   if(flash==0||f.muzzle)total+=strength*1.4f*edge*edge*facing/(1.f+d2*muzzleFalloff);else electric+=strength*.7f*edge*edge*facing/(1.f+d2*electricFalloff);
  }
  return electric>0?total+ElectricShoulder*(1.f-std::exp(-electric/ElectricShoulder)):total;
 };
 // Bounce (WorldLight::bounce): a lamp lights its room and the room returns a
 // share to every face in it, even one turned from the lamp, so a model's far
 // side or a wall under an overhead lamp is never pitch black. The face joins
 // the room through the air in front of it, lifted toward its own ceiling;
 // the lamp must see that point, so no bounce passes a wall, a deck or a slab,
 // and a room with no lit lamp stays dark. scene.frag tests the same point.
 auto bounceProbe=[&](Point3 point,Point3 normal){
  Point3 p=point+normal*.3f;
  if(w.outdoors()||!w.fits(p.x,p.y,p.z,.01f,false,false))return p;
  p.z=std::max(p.z,std::min(w.clearanceAbove(p.x,p.y,p.z)-.6f,p.z+3.f));return p;
 };
 // The open-air bounce point's height for the last static per-pixel sample (GPU vertex data).
 float illuminationAir=SoftwareRenderer::NoBounceAir;
 // Only visibility is reused. Ambient, flashlights, current light power
 // and the probe response still evaluate for the current simulation frame.
 bool volumeChecked=false;
 std::uint64_t volumeKey=0;
 auto visibleToLight=[&](Point3 a,Point3 b){
  static const bool verify=std::getenv("RM_VERIFY_LIGHT_RAYS")!=nullptr;
  static const bool reference=std::getenv("RM_REFERENCE_LIGHT_RAYS")!=nullptr;
  auto original=[&]{return w.lightRayClear({a.x,a.y},a.z,{b.x,b.y},b.z);};
  if(reference)return original();
  if(!m_lampVisibility)m_lampVisibility=std::make_shared<LightVisibility>();
  if(!volumeChecked){
   volumeChecked=true;
   if(!m_ahead)volumeKey=m_lampVisibility->volumeKey(w,game.renderSerial(),game.staticRevision(level));
  }
  const bool visible=m_lampVisibility->clear(w,a,b,volumeKey);
  if(verify){
   static std::ofstream log("light-ray-checks.txt");
   static uint64_t checked=0,errors=0;
   if(original()!=visible){
    ++errors;
    if(errors<=16)log<<"mismatch "<<w.level()<<" "<<a.x<<" "<<a.y<<" "<<a.z<<" "<<b.x<<" "<<b.y<<" "<<b.z<<std::endl;
   }
   if((++checked%10000)==0)log<<checked<<" compared "<<errors<<" mismatches"<<std::endl;
  }
  return visible;
 };
 auto illumination=[&](Point3 point,Point3 normal){
  float normalLength=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);if(normalLength<.00001f)return .7f;normal=normal*(1/normalLength);
  illuminationAir=SoftwareRenderer::NoBounceAir;
  if(movingGeometry){
   const float dark=ambientDarkness();
   float brightness=((w.outdoors()?outdoorFill*skyOpen(point,normal):w.definition().ambient*.13f*lookAmbient())+.04f*lookAmbient()*std::max(normal.z,0.f))*(1.f-dark);
   Point3 room{};bool roomReady=false;
   // With probes the room's return comes from them, each lamp's flat share under it at half weight.
   if(probes)brightness+=probeFill(point,normal)*(w.inHollow(point)?.35f:1.f);
   // The lamps as the per-pixel pass draws them (LookTuning lookLampReach/lookLampPunch), so a body, a prop and the
   // player's hands stand in the same pools of light as the room round them.
   const float reachIn=1.f/(lookLampReach()*lookLampReach()),punch=lookLampPunch();
   for(auto source:lightCells[lightCell(point)]){const auto& fixture=w.lights()[source];auto delta=lightFrames[source].emitter-point;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;float weight=fixture.reach(delta,d2*reachIn)*punch*lampPower(source);if(d2<.001f||weight<=0)continue;
    if(float bounce=fixture.bounce(d2*reachIn)*punch*lampPower(source)*(probes&&!fixture.switchable()?.5f:1.f);bounce>.002f){if(!roomReady){room=bounceProbe(point,normal);roomReady=true;}
     auto target=lightFrames[source].target;if(!fixture.shadows||visibleToLight(room,target))brightness+=bounce;}
    float distance=std::sqrt(d2),facing=std::max(0.f,normal.x*delta.x+normal.y*delta.y+normal.z*delta.z)/distance;if(facing<=0)continue;
    auto start=point+delta*(.04f/distance),target=lightFrames[source].target;float visibility=!fixture.shadows||visibleToLight(start,target)?1.f:.04f;
    brightness+=visibility*facing*weight;
   }
   return std::clamp(brightness*(.35f+.65f*w.liftLampPower())+sunTerm(normal)+flashlightContribution(point,normal)+muzzleContribution(point,normal),.075f*(1.f-dark),4.f);
  }
  // Static fixture lighting is cached; the player-mounted flashlight is added
  // afterward because its cone moves every frame with yaw and pitch.
  auto positionBits=[](float value){return std::uint64_t(std::clamp(int(std::round(value*64))+2048,0,4095));};
  auto normalBits=[](float value){return std::uint64_t(std::clamp(int(std::round(value*15))+15,0,30));};
  // Static caches with per-pixel lamps bake ambient and contact occlusion only.
  const bool pixelLamps=m_pixelLighting&&m_staticGeometryBuild;
  auto key=positionBits(point.x)|(positionBits(point.y)<<12)|(positionBits(point.z)<<24)|(normalBits(normal.x)<<36)|(normalBits(normal.y)<<41)|(normalBits(normal.z)<<46)|(pixelLamps?1ull<<52:0ull);
  // Beside the fixed value (ambient, fixed lamps, sun) the cache keeps the
  // ambient share (AmbientTag) and each switchable lamp's unpowered share.
  const float dark=ambientDarkness();
  float brightness=0,ambient=0,switched=0,openness=1.f;auto cached=m_lightingCache.find(key);
  if(cached!=m_lightingCache.end()){brightness=cached->second;
   if(auto share=m_lightingCache.find(key|OpenTag);share!=m_lightingCache.end())openness=share->second;
   if(dark>0){auto share=m_lightingCache.find(key|AmbientTag);if(share!=m_lightingCache.end())ambient=share->second;}
   if(anySwitchable&&!pixelLamps)for(auto source:lightCells[lightCell(point)])if(lampSwitchable[source]){float power=lampPower(source);if(power<=0)continue;
    auto share=m_lightingCache.find(key|lampTag(source));if(share!=m_lightingCache.end())switched+=power*share->second;}
  }
  else{
   // Probe the free hemisphere around the receiver. This darkens recesses and
   // floor/wall junctions from the actual map solids, including terrain, while
   // leaving open surfaces alone. The result is baked with the static vertices.
   float accessibility=1.f;
   // Terrain is already faceted by its mesh. World::fits performs a full
   // volumetric terrain trace, so thousands of hemisphere probes during a
   // streaming rebuild would stall the frame; reserve them for indoor solids.
   if(!w.outdoors()){
    Point3 outward=normal;
    auto freeAt=[&](Point3 p){return w.fits(p.x,p.y,p.z,.01f,false,false);};
    if(!freeAt(point+outward*.09f)&&freeAt(point-outward*.09f))outward=outward*-1.f;
    Point3 reference=std::fabs(outward.z)<.82f?Point3{0,0,1}:Point3{0,1,0};
    Point3 tangent=cross3(outward,reference);float tangentLength=std::sqrt(tangent.x*tangent.x+tangent.y*tangent.y+tangent.z*tangent.z);
    if(tangentLength>.00001f)tangent=tangent*(1.f/tangentLength);
    Point3 bitangent=cross3(outward,tangent);normal=outward;
    float occlusion=0.f;
    for(Point3 direction:{tangent,tangent*-1.f,bitangent,bitangent*-1.f}){
     for(float radius:{.28f,.70f}){
      Point3 probe=point+outward*(.09f+radius*.48f)+direction*radius;
      if(!freeAt(probe)){occlusion+=radius<.5f?.65f:.35f;break;}
     }
    }
    accessibility=1.f-.68f*occlusion*.25f;
   }
   openness=accessibility*accessibility;if(openness<1.f&&shadowBudget>0)m_lightingCache.emplace(key|OpenTag,openness);
   ambient=brightness=((w.outdoors()?outdoorFill*(pixelLamps?1.f:skyOpen(point,normal)):w.definition().ambient*.13f*lookAmbient())+.04f*lookAmbient()*std::max(normal.z,0.f))*accessibility;
   Point3 room{};bool roomReady=false;
   if(!pixelLamps)for(auto source:lightCells[lightCell(point)]){const auto&fixture=w.lights()[source];if(fixture.cargoLift)continue;auto light=lightFrames[source].emitter;
    if(std::fabs(light.x-point.x)>fixture.range||std::fabs(light.y-point.y)>fixture.range)continue;
    auto delta=light-point;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;float weight=fixture.reach(delta,d2);if(weight<=0||d2<.001f)continue;
    float distance=std::sqrt(d2),facing=std::max(0.f,normal.x*delta.x+normal.y*delta.y+normal.z*delta.z)/distance;
    float side=normal.x*delta.x+normal.y*delta.y+normal.z*delta.z>=0?1.f:-1.f;auto origin=point+normal*(side*.025f)+delta*(.025f/distance);
    float visibility=0;
    for(auto target:lightFrames[source].shadowSamples){if(shadowBudget<=0)continue;--shadowBudget;visibility+=!fixture.shadows||visibleToLight(origin,target)?1.f:.04f;}
    float contribution=(visibility/3.f)*(.04f+.96f*facing)*weight;
    if(float bounce=fixture.bounce(d2)*(probes&&!fixture.switchable()?.5f:1.f);bounce>.002f&&shadowBudget>0){if(!roomReady){room=bounceProbe(point,normal);roomReady=true;}auto target=lightFrames[source].target;
     --shadowBudget;if(!fixture.shadows||visibleToLight(room,target))contribution+=bounce;}
    if(!lampSwitchable[source])brightness+=contribution;
    else{switched+=lampPower(source)*contribution;if(shadowBudget>0)m_lightingCache.emplace(key|lampTag(source),contribution);}
   }
   if(!pixelLamps)brightness+=sunTerm(normal);
   if(!pixelLamps&&probes)brightness+=probeFill(point,normal);
   // A per-pixel static bake never darkens on the CPU (the shader scales it).
   if(shadowBudget>0){m_lightingCache.emplace(key,brightness);if(!pixelLamps)m_lightingCache.emplace(key|AmbientTag,ambient);}
  }
  // The shader lights a per-pixel bake's bounce from this open-air point's height. It sat outside the cache, so every
  // corner four floor tiles share asked for it four times: three collision queries and a ceiling search each, cache hit
  // or not, which was most of what a bake slice spent. It only depends on the map's solids, like everything else keyed here.
  if(pixelLamps){const auto airKey=key|AirTag;if(const auto known=m_lightingCache.find(airKey);known!=m_lightingCache.end())illuminationAir=known->second;else{
   Point3 out=normal;if(!w.outdoors()&&!w.fits(point.x+out.x*.09f,point.y+out.y*.09f,point.z+out.z*.09f,.01f,false,false)&&w.fits(point.x-out.x*.09f,point.y-out.y*.09f,point.z-out.z*.09f,.01f,false,false))out=out*-1.f;
   illuminationAir=bounceProbe(point,out).z;if(shadowBudget>0)m_lightingCache.emplace(airKey,illuminationAir);}}
  // The least light anything gets. This was a flat .075, which is more than any indoor map's own ambient comes to (.46 of it is
  // .06): every unlit corner in the game was the same grey, whatever its map said and however shut in it was. Now the map's
  // ambient moves it, and a corner is darker than the middle of the wall.
  const float least=w.outdoors()?.075f:.075f*std::clamp(w.definition().ambient/.3f,.35f,1.5f)*openness;
  brightness=std::clamp(brightness-ambient*dark+switched,least*lookAmbient()*(1.f-dark),1.4f);
  float carried=0;
  if(!m_staticGeometryBuild)for(auto source:lightCells[lightCell(point)]){const auto&fixture=w.lights()[source];if(!fixture.cargoLift)continue;
   auto delta=lightFrames[source].emitter-point;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
   if(d2>.001f)carried+=fixture.falloff(d2)*lampPower(source)*std::max(0.f,normal.x*delta.x+normal.y*delta.y+normal.z*delta.z)/std::sqrt(d2);
  }
  return std::clamp(brightness+carried+(m_staticGeometryBuild?0.f:flashlightContribution(point,normal)+muzzleContribution(point,normal)),.075f*(1.f-dark),4.f);
 };
 auto remembered=[&](std::uint64_t key,auto ask){auto&seen=m_chunkSight[w.level()];
  if(const auto found=seen.find(key);found!=seen.end())return found->second;
  if(seen.size()>400000)seen.clearShare(key);   // somebody has been doing a LOT of sightseeing
  const bool answer=ask();seen.emplace(key,answer);return answer;};
 auto normalLightingAt=[&](Point3 center){
  if(m_pixelLighting&&m_staticGeometryBuild)return NormalLighting{};
  auto bits=[](float value){return uint64_t(std::clamp(int(std::round(value*64))+2048,0,4095));};
  uint64_t key=bits(center.x)|(bits(center.y)<<12)|(bits(center.z)<<24);auto&cache=m_chunkNormalLighting[w.level()];
  // Two strongest lights by current power: a switchable lamp in reach keeps the cell uncached.
  bool uncached=movingGeometry;if(anySwitchable&&!uncached)for(auto source:lightCells[lightCell(center)])if(lampSwitchable[source]){uncached=true;break;}
  auto found=uncached?cache.end():cache.find(key);
  if(found==cache.end()){
   NormalLighting lights;
   for(auto source:lightCells[lightCell(center)]){const auto&fixture=w.lights()[source];
    auto delta=lightFrames[source].emitter-center;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;
    float weight=fixture.reach(delta,d2)*lampPower(source);if(weight<=0||d2<.001f)continue;
    // A visibility ray can only reduce this upper bound. If the lamp cannot
    // beat the second retained light, it cannot affect either material slot.
    if(weight<=lights.weights[1])continue;
    auto start=center+delta*(.04f/std::sqrt(d2));
    if(!uncached&&shadowBudget<=0)continue;
    auto target=lightFrames[source].target;if(!uncached)--shadowBudget;
    // A flickering lamp changes how bright it is, not what's in its way. Things that move share an answer
    // with anything within a hand's width of them. If you can see the difference, you're not playing the game.
    auto clear=[&]{return visibleToLight(start,target);};
    const auto spot=movingGeometry?1ull<<62|(bits(std::round(center.x*4)/4)|(bits(std::round(center.y*4)/4)<<12)|(bits(std::round(center.z*4)/4)<<24)):key;
    if(fixture.shadows&&!remembered(spot|std::uint64_t(source&0x3fff)<<36,clear))weight*=.04f;
    if(weight<=lights.weights[1])continue;
    int slot=weight>lights.weights[0]?0:1;if(slot==0){lights.weights[1]=lights.weights[0];lights.directions[1]=lights.directions[0];}
    lights.weights[slot]=weight;lights.directions[slot]=delta*(1/std::sqrt(d2));
   }
   if(uncached||shadowBudget<=0){auto origin=cameraPoint(center,game);for(auto&direction:lights.directions)direction=cameraPoint(center+direction,game)-origin;return lights;}
   found=cache.emplace(key,lights).first;
  }
  auto result=found->second;auto origin=cameraPoint(center,game);
  for(auto&direction:result.directions)direction=cameraPoint(center+direction,game)-origin;
  return result;
 };
 // Land knows which way up it is: its mesh came out of a height field. Asking the physics about every corner of every hill was
 // most of the cost of a far map coming into view, and past the edge of the map there is no physics to ask.
 bool knowsUp=false;
 auto surfaceNormal=[&](Point3 point,Point3 normal){
  float length=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);if(length<.00001f)return Point3{};normal=normal*(1.f/length);
  // Which way is outside? Same deal: ask once per spot unless the thing is on the move.
  auto backwards=[&]{return !w.fits(point.x+normal.x*.09f,point.y+normal.y*.09f,point.z+normal.z*.09f,.01f,false,true)&&w.fits(point.x-normal.x*.09f,point.y-normal.y*.09f,point.z-normal.z*.09f,.01f,false,true);};
  auto bits=[](float v,float scale,int bias,int top){return std::uint64_t(std::clamp(int(std::round(v*scale))+bias,0,top));};
  const std::uint64_t spot=1ull<<63|bits(point.x,64,2048,4095)|bits(point.y,64,2048,4095)<<12|bits(point.z,64,2048,4095)<<24|bits(normal.x,15,15,30)<<36|bits(normal.y,15,15,30)<<41|bits(normal.z,15,15,30)<<46;
  if(!knowsUp&&(movingGeometry?backwards():remembered(spot,backwards)))normal=normal*-1.f;
  return cameraPoint(point+normal,game)-cameraPoint(point,game);
 };
 bool objectLighting=false;float objectLight=1,objectAir=SoftwareRenderer::NoBounceAir;const NormalLighting*objectNormalLighting=nullptr;
 // While a ceiling lamp's fitting draws: its tone, which its glowing parts take.
 const Point3*fittingTone=nullptr;
 // The fixture being drawn's map format 2 look (tint=, emissive=, texture=), or none.
 const EntityTraits*facilityLook=nullptr;
 // The CPU rasteriser's stand-in for reflections: a polished or metal face takes the probes' light
 // from the way it mirrors the eye, by Fresnel (metal strongly face-on).
 auto probeSheen=[&](Point3 p,Point3 n,const Texture&t){
  // A surface map is shaded per texel by the rasteriser (triangle3D), its reflection included.
  if(m_gpuFrame||!probes||!t.surfaceMap.empty()||(t.metalness<=0&&t.polish<.3f))return 0.f;
  float nl=std::sqrt(goreDot(n,n));Point3 v=p-eye;float vl=std::sqrt(goreDot(v,v));if(nl<1e-5f||vl<1e-4f)return 0.f;n=n*(1.f/nl);v=v*(1.f/vl);if(goreDot(n,v)>0)n=n*-1.f;
  const float facing=std::max(0.f,-goreDot(n,v)),f0=.04f+.68f*t.metalness,fresnel=f0+(1.f-f0)*std::pow(1.f-facing,5.f);
  const auto mirrored=probes->sample(p,v-n*(2.f*goreDot(v,n)));
  return probeShoulder((mirrored[0]*.2126f+mirrored[1]*.7152f+mirrored[2]*.0722f)*ProbeGain)*fresnel*std::min(1.f,t.polish+t.metalness);};
 // A material turn (Structure::turn; SURFACE wallturn=, floorturn=, ceilingturn=): the texture is
 // turned about its origin on the face. aspect is the tile's metres along v over its metres along
 // u, so a turned tile keeps its size and shape in metres. A quarter turn is exact; no turn (every
 // map made before turns) leaves the coordinates untouched, so those maps draw as they always did.
 float uvTurnC=1,uvTurnS=0;
 auto setTurn=[&](float degrees){
  degrees=std::fmod(degrees,360.f);if(degrees<0)degrees+=360.f;
  if(degrees==0){uvTurnC=1;uvTurnS=0;}else if(degrees==90){uvTurnC=0;uvTurnS=1;}else if(degrees==180){uvTurnC=-1;uvTurnS=0;}else if(degrees==270){uvTurnC=0;uvTurnS=-1;}
  else{const float r=degrees*(kPi/180.f);uvTurnC=std::cos(r);uvTurnS=std::sin(r);}};
 auto turned=[&]{return uvTurnS!=0||uvTurnC!=1;};
 auto turnUv=[&](float& u,float& v,float aspect){const float a=u*uvTurnC-v*uvTurnS*aspect,b=u*uvTurnS/aspect+v*uvTurnC;u=a;v=b;};
 // A face's tile aspect from its corners and texture scale (metres per tile along v over along u).
 auto faceAspect=[](Point3 a,Point3 b,Point3 d,Vec2 uvScale){
  const auto len=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  if(std::fabs(uvScale.x)<1e-6f||std::fabs(uvScale.y)<1e-6f)return 1.f;
  const float mu=len(b-a)/std::fabs(uvScale.x),mv=len(d-a)/std::fabs(uvScale.y);
  return mu>1e-6f&&mv>1e-6f&&std::isfinite(mv/mu)?mv/mu:1.f;};
 // Cached ranges are tested on submission. For uncached geometry in
 // neighbouring rooms, test the actual face before its lighting and mesh
 // expansion. One opaque rectangle must cover the entire projected box.
 const bool otherRoom=m_gpuFrame&&m_visibilityCulling&&!m_vrRendering&&!m_ahead&&level!=game.level();
 const Vec2 roomOrigin=game.chunkOffset(level);
 auto behindRoomWall=[&](Point3 a,Point3 b,Point3 c,Point3 d,std::uint64_t candidates=~0ull){
  if(!otherRoom||m_staticGeometryBuild)return false;
  return m_gpu->behindOpaqueWall({
    roomOrigin.x+std::min({a.x,b.x,c.x,d.x}),roomOrigin.y+std::min({a.y,b.y,c.y,d.y}),std::min({a.z,b.z,c.z,d.z}),
    roomOrigin.x+std::max({a.x,b.x,c.x,d.x}),roomOrigin.y+std::max({a.y,b.y,c.y,d.y}),std::max({a.z,b.z,c.z,d.z})},candidates);
 };
 // One long wall can be a quarter of a thousand lit cells and ten milliseconds, and a map built ahead of the player only
 // looked at its watch between walls. Now it looks at every cell (one under a dozen lamps is a millisecond by itself; the watch is nothing) and picks the wall up where it left it. Only for units
 // that draw nothing except through here (halfUnits): anything else would be drawn twice.
 bool halfUnits=false;int unitCell=0,resumeCell=0,stopCell=-1;std::function<bool()> cellLate;
 auto cellTurn=[&]{
  if(!halfUnits||!m_staticGeometryBuild)return true;if(stopCell>=0)return false;const int n=unitCell++;
  if(n<resumeCell)return false;if(n>resumeCell&&cellLate()){stopCell=n;return false;}return true;};
 auto tri=[&](MeshVertex a,MeshVertex b,MeshVertex c,const Texture&t,float light,bool screened=false){
  if(!cellTurn())return;
  if(turnedBy){a.p=placedAt(a.p);b.p=placedAt(b.p);c.p=placedAt(c.p);}
  if(turned()){turnUv(a.u,a.v,1.f);turnUv(b.u,b.v,1.f);turnUv(c.u,c.v,1.f);}
  perf::ActorTriangleScope profile;
  if(!m_staticGeometryBuild&&std::max({a.p.z,b.p.z,c.p.z})<dormantFloor)return;
  auto A=cameraPoint(a.p,game),B=cameraPoint(b.p,game),C=cameraPoint(c.p,game);if(outside(A)&outside(B)&outside(C))return;
  if(!screened&&behindRoomWall(a.p,b.p,c.p,c.p))return;
  const bool needsNormalLighting=!objectLighting&&(!t.normalLevels.empty()||t.glossStrength>0);
  Point3 worldCenter{},worldNormal{};
  if(needsNormalLighting)worldCenter=(a.p+b.p+c.p)*(1.f/3.f);
  if(!objectLighting&&(light<1.5f||needsNormalLighting))worldNormal=cross3(b.p-a.p,c.p-a.p);
  // A per-pixel static bake carries only ambient in objectLight; the shader
  // multiplies its lamps by the face light, so the bake rides in the vertex
  // light as it does for walls (scaling the face light cut models' lamps ~12x).
  if(objectLighting){if(m_pixelLighting&&m_staticGeometryBuild&&light<1.5f){a.light*=objectLight;b.light*=objectLight;c.light*=objectLight;m_triangleAir.fill(objectAir);}else light*=objectLight;}
  else if(light<1.5f){std::array<float,3> air;a.light=illumination(a.p,worldNormal);air[0]=illuminationAir;b.light=illumination(b.p,worldNormal);air[1]=illuminationAir;c.light=illumination(c.p,worldNormal);air[2]=illuminationAir;m_triangleAir=air;
   if(const float sheen=probeSheen((a.p+b.p+c.p)*(1.f/3.f),worldNormal,t);sheen>0){a.light+=sheen;b.light+=sheen;c.light+=sheen;}}
  // The CPU's wet floors (scene.frag reads the same mask per pixel): a floor-facing face takes the
  // mask's wet at its corners where it lies on the mask's floor, and outdoors the rain where it sees sky.
  if(!m_gpuFrame&&probeBake&&!t.transparent&&!t.additive){const Point3 n=cross3(b.p-a.p,c.p-a.p);const float nl=std::sqrt(goreDot(n,n));
   if(nl>1e-9f&&std::fabs(n.z)/nl>.8f){float wet=0;for(const auto* v:{&a.p,&b.p,&c.p})wet+=probeBake->ground.wet.floorWet(v->x,v->y,v->z)/3.f;
    if(const float rain=outdoorRain(w);rain>0&&probes){const Point3 centre=(a.p+b.p+c.p)*(1.f/3.f);wet=std::max(wet,rain*std::clamp((probes->sample(centre,{0,0,1})[3]-.55f)/.3f,0.f,1.f)*.7f);}
    m_triangleWet=wet;}}
  a.p=A;b.p=B;c.p=C;
  if(objectNormalLighting&&(!t.normalLevels.empty()||t.glossStrength>0))triangle3D(a,b,c,t,light,objectNormalLighting);
  else if(needsNormalLighting){auto lights=normalLightingAt(worldCenter);lights.surfaceNormal=surfaceNormal(worldCenter,worldNormal);triangle3D(a,b,c,t,light,&lights);}
  else triangle3D(a,b,c,t,light);
 };
 bool clipArchitecture=false;int surfaceOwner=-1;std::vector<SurfaceBox> surfaceBoxes;
 // Faces buried in other solids (ShapeCulling.h): the map's solids as convex pieces, set while the
 // architecture is drawn; null draws every face.
 const cull::CullIndex* cullIndex=nullptr;std::vector<cull::Polygon> cullParts,cellParts;double cullClipSeconds=0;int cullCut=0,cullBuried=0;
 auto passStarted=std::chrono::steady_clock::now();std::uint64_t trianglesBefore=m_trianglesSubmitted;bool architectureDrawn=false;
 auto emitQuad=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light,Vec2 uvScale=Vec2{1,1},Vec2 uvOffset=Vec2{}){
  if(turnedBy){a=placedAt(a);b=placedAt(b);c=placedAt(c);d=placedAt(d);}
  if(!m_staticGeometryBuild&&std::max({a.z,b.z,c.z,d.z})<dormantFloor)return;
  if(outside(cameraPoint(a,game))&outside(cameraPoint(b,game))&outside(cameraPoint(c,game))&outside(cameraPoint(d,game)))return;
  if(behindRoomWall(a,b,c,d))return;
  // A flat face (a floor decal a hand's breadth above the floor) is tested as a box at least 5 cm
  // tall, or the occlusion test calls it hidden behind the very floor it lies on.
  {const float low=std::min({a.z,b.z,c.z,d.z}),high=std::max({std::max({a.z,b.z,c.z,d.z}),low+.05f});
   if(hidden({std::min({a.x,b.x,c.x,d.x}),std::min({a.y,b.y,c.y,d.y}),low},{std::max({a.x,b.x,c.x,d.x}),std::max({a.y,b.y,c.y,d.y}),high}))return;}
  auto size=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  // Sample large architectural surfaces on a regular grid so light and shadow
  // gradients do not expose the two triangles of an entire wall or door.
  int columns=1,rows=1;
  if(light<1.5f&&(t.mips.empty()||!t.normalLevels.empty())){columns=std::clamp(int(std::ceil(size(b-a))),1,16);rows=std::clamp(int(std::ceil(size(d-a))),1,16);}
  bool floorFace=std::fabs(a.z-b.z)<.001f&&std::fabs(a.z-d.z)<.001f;
  bool wallFace=std::fabs(a.x-d.x)<.001f&&std::fabs(a.y-d.y)<.001f&&d.z>a.z+.4f;
  if(floorFace&&light<1.5f){auto center=(a+c)*.5f;
   bool nearWall=false;for(auto offset:{Vec2{-.55f,0},Vec2{.55f,0},Vec2{0,-.55f},Vec2{0,.55f}})
    nearWall|=w.tile(int(std::floor(center.x+offset.x)),int(std::floor(center.y+offset.y)))=='#';
   if(nearWall){columns=std::max(columns,3);rows=std::max(rows,3);}
   // Gloss/normal materials keep top-two fixture weights flat per cell. On a
   // 1 m ceiling tile that snaps the corona to the map grid; denser samples
   // let falloff cross tile seams instead of stair-stepping at each edge.
   if(center.z>eye.z+.35f&&(!t.normalLevels.empty()||t.glossStrength>0)){
    columns=std::max(columns,4);rows=std::max(rows,4);
    for(const auto&fixture:w.lights()){
     if(fixture.mount!=WorldLightMount::Ceiling)continue;
     float dx=fixture.position.x-center.x,dy=fixture.position.y-center.y;
     if(dx*dx+dy*dy<=fixture.range*fixture.range*.36f){columns=std::max(columns,6);rows=std::max(rows,6);break;}
    }
   }
  }
  auto normal=cross3(b-a,c-a);std::array<MeshVertex,289> vertices;std::array<float,289> airs;airs.fill(NoBounceAir);
  for(int y=0;y<=rows;++y)for(int x=0;x<=columns;++x){float u=float(x)/columns,v=float(y)/rows;auto p=a+(b-a)*u+(d-a)*v;
   vertices[size_t(y*(columns+1)+x)]={cameraPoint(p,game),u*uvScale.x+uvOffset.x,(1-v)*uvScale.y+uvOffset.y,-1.f};
  }
  if(turned()){const float aspect=faceAspect(a,b,d,uvScale);for(int i=0;i<(rows+1)*(columns+1);++i)turnUv(vertices[size_t(i)].u,vertices[size_t(i)].v,aspect);}
  for(int y=0;y<rows;++y)for(int x=0;x<columns;++x){if(!cellTurn())continue;int i=y*(columns+1)+x;auto &A=vertices[i],&B=vertices[i+1],&C=vertices[i+columns+2],&D=vertices[i+columns+1];
   if(outside(A.p)&outside(B.p)&outside(C.p)&outside(D.p))continue;
   auto illuminate=[&](MeshVertex&v,int ix,int iy){if(v.light<0){auto p=a+(b-a)*(float(ix)/columns)+(d-a)*(float(iy)/rows);v.light=light<1.5f?illumination(p,normal)+probeSheen(p,normal,t):1.f;if(light<1.5f)airs[size_t(&v-vertices.data())]=illuminationAir;
    if(floorFace&&light<1.5f){bool nearWall=false;
     for(auto offset:{Vec2{-.24f,0},Vec2{.24f,0},Vec2{0,-.24f},Vec2{0,.24f}})
      nearWall|=w.tile(int(std::floor(p.x+offset.x)),int(std::floor(p.y+offset.y)))=='#';
     if(nearWall)v.light*=.75f;
    }else if(wallFace&&light<1.5f){v.light*=.72f+.28f*std::clamp((p.z-a.z)/.4f,0.f,1.f);}
   }};
   illuminate(A,x,y);illuminate(B,x+1,y);illuminate(C,x+1,y+1);illuminate(D,x,y+1);
   NormalLighting lights;const NormalLighting* normalState=nullptr;
   if((!t.normalLevels.empty()||t.glossStrength>0)){auto center=a+(b-a)*((x+.5f)/columns)+(d-a)*((y+.5f)/rows);lights=normalLightingAt(center);lights.surfaceNormal=surfaceNormal(center,normal);normalState=&lights;}
   m_triangleAir={airs[size_t(i)],airs[size_t(i+1)],airs[size_t(i+columns+2)]};triangle3D(A,B,C,t,light,normalState);
   m_triangleAir={airs[size_t(i)],airs[size_t(i+columns+2)],airs[size_t(i+columns+1)]};triangle3D(A,C,D,t,light,normalState);}
 };
 // The visible parts of a face cut where it reaches into another solid (parts in its own s, t):
 // lit on the same grid, with the same corrections and texture coordinates, as emitQuad lights
 // the whole face, so a cut face matches its uncut neighbours.
 auto emitQuadPiece=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light,Vec2 uvScale,Vec2 uvOffset,bool skipBoxes){
  if(!m_staticGeometryBuild&&std::max({a.z,b.z,c.z,d.z})<dormantFloor)return;
  if(outside(cameraPoint(a,game))&outside(cameraPoint(b,game))&outside(cameraPoint(c,game))&outside(cameraPoint(d,game)))return;
  if(behindRoomWall(a,b,c,d))return;
  auto size=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  int columns=1,rows=1;
  if(light<1.5f&&(t.mips.empty()||!t.normalLevels.empty())){columns=std::clamp(int(std::ceil(size(b-a))),1,16);rows=std::clamp(int(std::ceil(size(d-a))),1,16);}
  const bool floorFace=std::fabs(a.z-b.z)<.001f&&std::fabs(a.z-d.z)<.001f;
  const bool wallFace=std::fabs(a.x-d.x)<.001f&&std::fabs(a.y-d.y)<.001f&&d.z>a.z+.4f;
  if(floorFace&&light<1.5f){auto center=(a+c)*.5f;bool nearWall=false;
   for(auto offset:{Vec2{-.55f,0},Vec2{.55f,0},Vec2{0,-.55f},Vec2{0,.55f}})nearWall|=w.tile(int(std::floor(center.x+offset.x)),int(std::floor(center.y+offset.y)))=='#';
   if(nearWall){columns=std::max(columns,3);rows=std::max(rows,3);}
   if(center.z>eye.z+.35f&&(!t.normalLevels.empty()||t.glossStrength>0)){columns=std::max(columns,4);rows=std::max(rows,4);
    for(const auto&fixture:w.lights()){if(fixture.mount!=WorldLightMount::Ceiling)continue;float dx=fixture.position.x-center.x,dy=fixture.position.y-center.y;
     if(dx*dx+dy*dy<=fixture.range*fixture.range*.36f){columns=std::max(columns,6);rows=std::max(rows,6);break;}}}}
  const auto normal=cross3(b-a,c-a);
  auto lit=[&](Point3 p,float& air){air=NoBounceAir;if(light>=1.5f)return 1.f;float l=illumination(p,normal)+probeSheen(p,normal,t);air=illuminationAir;
   if(floorFace){bool nearWall=false;for(auto offset:{Vec2{-.24f,0},Vec2{.24f,0},Vec2{0,-.24f},Vec2{0,.24f}})nearWall|=w.tile(int(std::floor(p.x+offset.x)),int(std::floor(p.y+offset.y)))=='#';if(nearWall)l*=.75f;}
   else if(wallFace)l*=.72f+.28f*std::clamp((p.z-a.z)/.4f,0.f,1.f);return l;};
  auto cut=[](cull::Polygon& poly,bool alongT,float bound,bool keepAbove){cull::Polygon out;
   for(size_t i=0;i<poly.size();++i){const auto& A=poly[i];const auto& B=poly[(i+1)%poly.size()];const float pa=alongT?A.b:A.a,pb=alongT?B.b:B.a;
    const bool ain=keepAbove?pa>=bound:pa<=bound,bin=keepAbove?pb>=bound:pb<=bound;if(ain)out.push_back(A);
    if(ain!=bin){const float k=(bound-pa)/(pb-pa);out.push_back({A.p+(B.p-A.p)*k,A.a+(B.a-A.a)*k,A.b+(B.b-A.b)*k});}}
   poly.swap(out);};
  std::vector<MeshVertex> vs;std::vector<float> airs;const bool turning=turned();const float aspect=turning?faceAspect(a,b,d,uvScale):1.f;
  for(int y=0;y<rows;++y)for(int x=0;x<columns;++x){
   if(!cellTurn())continue;
   const float s0=float(x)/columns,s1=float(x+1)/columns,t0=float(y)/rows,t1=float(y+1)/rows;
   NormalLighting lights;const NormalLighting* normalState=nullptr;bool lightsReady=false;
   // Each cell cut on its own: a cell the solids do not reach stays the two triangles it was.
   const cull::Polygon cell{{a+(b-a)*s0+(d-a)*t0,s0,t0},{a+(b-a)*s1+(d-a)*t0,s1,t0},{a+(b-a)*s1+(d-a)*t1,s1,t1},{a+(b-a)*s0+(d-a)*t1,s0,t1}};
   const auto started=std::chrono::steady_clock::now();
   if(!cullIndex->clip(cell,surfaceOwner,skipBoxes,cellParts))cellParts={cell};
   cullClipSeconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
   for(const auto& piece:cellParts){
    if(piece.size()<3||cull::polygonArea(piece)<1e-8f)continue;
    if(!lightsReady&&(!t.normalLevels.empty()||t.glossStrength>0)){auto center=a+(b-a)*((x+.5f)/columns)+(d-a)*((y+.5f)/rows);lights=normalLightingAt(center);lights.surfaceNormal=surfaceNormal(center,normal);normalState=&lights;lightsReady=true;}
    vs.clear();airs.clear();
    for(const auto& v:piece){const Point3 p=a+(b-a)*v.a+(d-a)*v.b;float air;const float l=lit(p,air);vs.push_back({cameraPoint(p,game),v.a*uvScale.x+uvOffset.x,(1-v.b)*uvScale.y+uvOffset.y,l});if(turning)turnUv(vs.back().u,vs.back().v,aspect);airs.push_back(air);}
    for(size_t i=1;i+1<vs.size();++i){if(outside(vs[0].p)&outside(vs[i].p)&outside(vs[i+1].p))continue;m_triangleAir={airs[0],airs[i],airs[i+1]};triangle3D(vs[0],vs[i],vs[i+1],t,light,normalState);}}}
 };
 // Whose faces the culling cuts: the map's tiles and the solids it indexed (not glass, rails, or
 // a breach's broken pieces, which keep the faces they always had).
 auto cullOwner=[&]{return cullIndex&&surfaceOwner>=0&&(surfaceOwner<World::Width*World::Height||cullIndex->hasOwner(surfaceOwner));};
 auto clipFace=[&](const cull::Polygon& face,bool skipBoxes){
  const auto started=std::chrono::steady_clock::now();const bool cut=cullIndex->clip(face,surfaceOwner,skipBoxes,cullParts);
  cullClipSeconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();if(cut)++(cullParts.empty()?cullBuried:cullCut);return cut;};
 auto cullQuad=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light,Vec2 uvScale,Vec2 uvOffset){
  if(cullOwner()){
   // A face square to the axes has had the boxes cut from it already (exposedBoxFace).
   const auto u=b-a,v=d-a;auto single=[](Point3 e){int n=0;for(float c:{e.x,e.y,e.z})n+=std::fabs(c)>.000001f;return n==1;};
   const bool square=single(u)&&single(v)&&single(cross3(u,v));
   if(clipFace({{a,0,0},{b,1,0},{c,1,1},{d,0,1}},square)){if(!cullParts.empty())emitQuadPiece(a,b,c,d,t,light,uvScale,uvOffset,square);return;}}
  emitQuad(a,b,c,d,t,light,uvScale,uvOffset);
 };
 auto quad=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light,Vec2 uvScale=Vec2{1,1},Vec2 uvOffset=Vec2{}){
  if(!clipArchitecture){emitQuad(a,b,c,d,t,light,uvScale,uvOffset);return;}
  auto u=b-a,v=d-a;
  for(auto p:exposedBoxFace(a,b,d,surfaceOwner,surfaceBoxes))
   cullQuad(a+u*p.u0+v*p.v0,a+u*p.u1+v*p.v0,a+u*p.u1+v*p.v1,a+u*p.u0+v*p.v1,t,light,
    {uvScale.x*(p.u1-p.u0),uvScale.y*(p.v1-p.v0)},{uvOffset.x+uvScale.x*p.u0,uvOffset.y+uvScale.y*(1-p.v1)});
 };
 // A triangle of the architecture (a shape's slope or cap): cut like a face, drawn as before.
 auto fan=[&](const cull::Polygon& poly,const Texture&t,float light){
  for(size_t i=1;i+1<poly.size();++i)tri({poly[0].p,poly[0].a,poly[0].b},{poly[i].p,poly[i].a,poly[i].b},{poly[i+1].p,poly[i+1].a,poly[i+1].b},t,light);};
 auto archTri=[&](MeshVertex a,MeshVertex b,MeshVertex c,const Texture&t,float light){
  if(clipArchitecture&&cullOwner()&&clipFace({{a.p,a.u,a.v},{b.p,b.u,b.v},{c.p,c.u,c.v}},false)){for(const auto& part:cullParts)fan(part,t,light);return;}
  tri(a,b,c,t,light);
 };
 // A face of a new PRIM shape (texture coordinates in a, b): cut, then lit on a metre grid.
 auto shapeFace=[&](const cull::Polygon& face,const Texture&t){
  std::vector<cull::Polygon> cells;cull::gridSplit(face,1.f,cells);const bool cut=clipArchitecture&&cullOwner();
  for(const auto& cell:cells){if(cut&&clipFace(cell,false)){for(const auto& part:cullParts)fan(part,t,1.f);}else fan(cell,t,1.f);}
 };
 Texture lamp{1,1,{0xffd1f1dau}},amber{1,1,{0xffdf9849u}},blue{1,1,{0xff53aec4u}};
 const Texture& iron=m_ironTexture;Texture red{1,1,{0xffb84728u}};
 // Swinging service doors are enamelled steel: a pigment over the fine grain of
 // the clinic paint finish (the pack surface above finish 36's band), its luma
 // taken relative to its mean so each plate reads at its pigment's brightness.
 // A grey-green leaf in a darker grey frame; the rusted bulkhead iron and the
 // near-black panel metal they had read as one dark slab under any lamp.
 auto enamel=[&](std::uint32_t pigment,float gloss){Texture t=*finishMaterial(36)->above;double sum=0;for(auto p:t.pixels)sum+=((p>>16)&255)*.2126+((p>>8)&255)*.7152+(p&255)*.0722;const float mean=float(std::max(1.,sum/double(std::max<size_t>(1,t.pixels.size()))));
  auto paint=[&](std::uint32_t&p){const float grain=std::clamp((((p>>16)&255)*.2126f+((p>>8)&255)*.7152f+(p&255)*.0722f)/mean,.7f,1.25f);std::uint32_t out=p&0xff000000u;for(int c=0;c<3;++c)out|=std::uint32_t(std::clamp(float((pigment>>(c*8))&255)*grain,0.f,255.f))<<(c*8);p=out;};
  for(auto&p:t.pixels)paint(p);for(auto&mip:t.mips)for(auto&p:mip)paint(p);t.emission.clear();t.glossStrength=gloss;return t;};
 static const Texture doorLeaf=enamel(0xff7d8a83u,.3f),doorFrame=enamel(0xff585f5cu,.22f);
 Texture cabWindow{1,1,{0xff30464bu}};cabWindow.glossStrength=.46f;
 auto boxFaces=[&](Point3 a,Point3 b,const Texture&texture,float light){
  if(hidden(a,b))return;
  // Architectural repeats are measured in metres, never stretched over a deck.
  // Pack finishes (surface sets, materials 26-35) repeat at their own scale on every map.
  const Vec2 finish=finishRepeat(texture);
  auto face=[&](Point3 A,Point3 B,Point3 C,Point3 D,float intensity){auto length3=[](Point3 p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};
   // Hazard paint is a clamped strip. Fit it once before subdivision.
   if(&texture==&m_hazard){quad(A,B,C,D,texture,intensity);return;}
   if(texture.mapping&&finish.x>0){const auto o=w.definition().origin;const Point3 at{A.x+o.x,A.y+o.y,A.z},u=B-A,v=D-A;const float lu=std::max(1e-5f,length3(u)),lv=std::max(1e-5f,length3(v));
    // v runs DOWN a face here (emitQuad gives the top the small number), so the world offset is taken from D and
    // negated. Taken from A, every box of a different height got its own pattern: the very thing this switch is for.
    // Only the fraction of a tile matters, so keep the numbers small: world coordinates are hundreds of tiles in.
    const float uo=(at.x*u.x+at.y*u.y+at.z*u.z)/lu/finish.x,vo=-((D.x+o.x)*v.x+(D.y+o.y)*v.y+D.z*v.z)/lv/finish.y;
    quad(A,B,C,D,texture,intensity,{lu/finish.x,lv/finish.y},{uo-std::floor(uo),vo-std::floor(vo)});return;}
   // The band maps once from the floor (texture bottom) to the band's height.
   if(texture.band>0){const float h=(b.z-a.z)/texture.band;if(std::fabs(D.z-A.z)>.001f){quad(A,B,C,D,texture,intensity,{length3(B-A)/finish.x,h},{0,1-h});return;}
    const Texture& top=texture.above?*texture.above:texture;const Vec2 per=finishRepeat(top);quad(A,B,C,D,top,intensity,{length3(B-A)/per.x,length3(D-A)/per.y});return;}
   quad(A,B,C,D,texture,intensity,finish.x>0?Vec2{length3(B-A)/finish.x,length3(D-A)/finish.y}:Vec2{length3(B-A),length3(D-A)});};
  if(m_staticGeometryBuild||turnedBy||eye.y<=a.y)face({a.x,a.y,a.z},{b.x,a.y,a.z},{b.x,a.y,b.z},{a.x,a.y,b.z},light);
  if(m_staticGeometryBuild||turnedBy||eye.y>=b.y)face({b.x,b.y,a.z},{a.x,b.y,a.z},{a.x,b.y,b.z},{b.x,b.y,b.z},light*.8f);
  if(m_staticGeometryBuild||turnedBy||eye.x<=a.x)face({a.x,b.y,a.z},{a.x,a.y,a.z},{a.x,a.y,b.z},{a.x,b.y,b.z},light*.85f);
  if(m_staticGeometryBuild||turnedBy||eye.x>=b.x)face({b.x,a.y,a.z},{b.x,b.y,a.z},{b.x,b.y,b.z},{b.x,a.y,b.z},light);
  if(m_staticGeometryBuild||turnedBy||eye.z>=b.z)face({a.x,a.y,b.z},{b.x,a.y,b.z},{b.x,b.y,b.z},{a.x,b.y,b.z},light*1.1f);
  if(m_staticGeometryBuild||turnedBy||eye.z<=a.z)face({a.x,b.y,a.z},{b.x,b.y,a.z},{b.x,a.y,a.z},{a.x,a.y,a.z},light*.88f);
 };
 // A dado band stands on the floor: a box whose foot meets the floor beside it
 // takes the band once up to its height and the paint above; a box raised off
 // the floor (a header, a shelf) is all paint.
 auto box=[&](Point3 a,Point3 b,const Texture&texture,float light){
  if(texture.band<=0||!texture.above){boxFaces(a,b,texture,light);return;}
  const Vec2 c{(a.x+b.x)*.5f,(a.y+b.y)*.5f};bool grounded=false;
  for(Vec2 p:{Vec2{a.x-.3f,c.y},Vec2{b.x+.3f,c.y},Vec2{c.x,a.y-.3f},Vec2{c.x,b.y+.3f}})grounded|=std::fabs(w.floorHeight(p.x,p.y)-a.z)<.06f;
  if(!grounded){boxFaces(a,b,*texture.above,light);return;}
  if(b.z>a.z+texture.band){boxFaces({a.x,a.y,a.z+texture.band},b,*texture.above,light);b.z=a.z+texture.band;}
  boxFaces(a,b,texture,light);
 };
 // A door's parts are written in its own frame (x along the span, y across the
 // wall, z up: Door::world). Boxes map straight across; a face's corners are
 // wound back when the frame is mirrored (a door along Y), so it faces the same
 // side and its picture reads the right way round.
 auto doorBox=[&](const Door& d,float a0,float a1,float c0,float c1,float z0,float z1,const Texture&texture,float light){Vec2 lo,hi;d.box(a0,a1,c0,c1,lo,hi);box({lo.x,lo.y,z0},{hi.x,hi.y,z1},texture,light);};
 auto doorFace=[](const Door& d,Point3 a,Point3 b,Point3 c,Point3 e){std::array<Point3,4> q{d.world(a.x,a.y,a.z),d.world(b.x,b.y,b.z),d.world(c.x,c.y,c.z),d.world(e.x,e.y,e.z)};if(d.mirrored()){std::swap(q[0],q[1]);std::swap(q[2],q[3]);}return q;};
 auto doorQuad=[&](const Door& d,Point3 a,Point3 b,Point3 c,Point3 e,const Texture&t,float light){const auto q=doorFace(d,a,b,c,e);quad(q[0],q[1],q[2],q[3],t,light);};
 // Low-sided, capped pipes retain a cylindrical silhouette without dense meshes.
 static const auto cylinderRing=[](){std::array<Vec2,11> ring{};for(int i=0;i<10;++i){float angle=i*kTwoPi/10;ring[i]={std::cos(angle),std::sin(angle)};}ring[10]=ring[0];return ring;}();
 auto cylinder=[&](Point3 a,Point3 b,float radius,const Texture&texture){
  Point3 axis=b-a;float length=std::sqrt(axis.x*axis.x+axis.y*axis.y+axis.z*axis.z);if(length<.001f)return;
  axis=axis*(1.f/length);Point3 u=cross3(axis,std::fabs(axis.z)>.9f?Point3{0,1,0}:Point3{0,0,1});
  u=u*(1.f/std::sqrt(u.x*u.x+u.y*u.y+u.z*u.z));Point3 v=cross3(axis,u);
  if(!sphereVisible((a+b)*.5f,length*.5f+radius))return;
  if(hidden({std::min(a.x,b.x)-radius,std::min(a.y,b.y)-radius,std::min(a.z,b.z)-radius},{std::max(a.x,b.x)+radius,std::max(a.y,b.y)+radius,std::max(a.z,b.z)+radius}))return;
  // (Somebody's own picture goes round it in one piece. Ten slivers of the same one is fine for rust and not for a face.)
  Vec2 own{};for(const auto& made:m_made)if(&texture==made.texture.get()&&made.own)own={made.repeat,made.repeat*made.tall};
  for(int i=0;i<10;++i){const auto current=cylinderRing[i],next=cylinderRing[i+1];auto p=(u*current.x+v*current.y)*radius,q=(u*next.x+v*next.y)*radius;
   if(own.x>0){const float u0=radius*.6283f*float(i)/own.x,u1=radius*.6283f*float(i+1)/own.x,down=length/own.y;const Point3 pa=a+p,qa=a+q,pb=b+p,qb=b+q;
    archTri({pa,u0,down},{qa,u1,down},{qb,u1,0},texture,1.f);archTri({pa,u0,down},{qb,u1,0},{pb,u0,0},texture,1.f);}
   else quad(a+p,a+q,b+q,b+p,texture,1.f,{radius*.63f,length});
   // Planar cap UVs preserve a continuous texture and a nonzero tangent
   // determinant. The former centre/diagonal UVs were collinear, disabling
   // normal/gloss lighting and stretching each cap triangle into a stripe.
   Vec2 uvP{.5f+.5f*current.x,.5f+.5f*current.y},uvQ{.5f+.5f*next.x,.5f+.5f*next.y};
   archTri({a,.5f,.5f},{a+q,uvQ.x,uvQ.y},{a+p,uvP.x,uvP.y},texture,.8f);
   archTri({b,.5f,.5f},{b+p,uvP.x,uvP.y},{b+q,uvQ.x,uvQ.y},texture,.8f);
  }
 };
 struct ExteriorLight {std::array<Point3,6> normals;std::array<float,6> brightness{};std::array<NormalLighting,6> gloss{};bool hasGloss;std::array<float,6> air{};};
 auto exteriorLight=[&](Point3 center,float width,float depth,float height,float yaw,bool gloss){
  float c=std::cos(yaw),s=std::sin(yaw);ExteriorLight result{{{{c,-s,0},{-c,s,0},{s,c,0},{-s,-c,0},{0,0,1},{0,0,-1}}},{},{},gloss};
  // Probes outside the oriented hull avoid self-shadowing at a solid centre.
  for(size_t i=0;i<6;++i){float extent=i<2?width*.5f:i<4?depth*.5f:height*.5f;auto probe=center+result.normals[i]*(extent+.035f);
   result.brightness[i]=illumination(probe,result.normals[i]);result.air[i]=illuminationAir;if(gloss){result.gloss[i]=normalLightingAt(probe);result.gloss[i].surfaceNormal=cameraPoint(probe+result.normals[i],game)-cameraPoint(probe,game);}
  }return result;
 };
 NormalLighting blendedExteriorGloss;
 auto selectFaceLight=[&](const ExteriorLight& lights,Point3 normal,Point3 outward){
  // Keep mixed-winding imports on their physical exterior, then blend the
  // probes instead of switching the entire face at a 45-degree boundary.
  if(normal.x*outward.x+normal.y*outward.y+normal.z*outward.z<0)normal=normal*-1.f;
  const auto weights=exteriorLightingWeights(lights.normals,normal);
  objectLight=0;float air=0,airWeight=0;blendedExteriorGloss={};
  for(size_t i=0;i<6;++i){const float w=weights[i];objectLight+=lights.brightness[i]*w;
   if(lights.air[i]>SoftwareRenderer::NoBounceAir*.5f){air+=lights.air[i]*w;airWeight+=w;}
   if(lights.hasGloss)for(size_t k=0;k<2;++k){const float energy=lights.gloss[i].weights[k]*w;
    blendedExteriorGloss.weights[k]+=energy;
    blendedExteriorGloss.directions[k]=blendedExteriorGloss.directions[k]+lights.gloss[i].directions[k]*energy;}}
  objectAir=airWeight>1.e-6f?air/airWeight:SoftwareRenderer::NoBounceAir;
  if(lights.hasGloss){
   for(size_t k=0;k<2;++k){auto& d=blendedExteriorGloss.directions[k];const float len=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    if(len>1.e-8f){d=d*(1.f/len);blendedExteriorGloss.weights[k]=len;}else{d={};blendedExteriorGloss.weights[k]=0;}}
   const float len=std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z);
   if(len>1.e-8f){normal=normal*(1.f/len);blendedExteriorGloss.surfaceNormal=cameraPoint(normal,game)-cameraPoint({},game);}
   objectNormalLighting=&blendedExteriorGloss;
  }else objectNormalLighting=nullptr;
 };
 tracePhase("setup");
 if(level==game.level()){const auto&v=m_view;auto hands=exteriorLight({v.pos.x,v.pos.y,v.z+v.eye-.25f},.45f,.45f,.5f,kPi*.5f-v.angle,false);
  m_handNormals=hands.normals;m_handLight=hands.brightness;m_handLightReady=true;}
 auto prop=[&](Mesh&mesh,const Texture&texture,float x,float y,float height,float yaw,float footprint=.94f,float base=-999.f){
 perf::Scope propProfile(perf::Prop);const GpuRenderer::Models model(m_gpuFrame?m_gpu.get():nullptr);
  if(base==-999.f)base=w.floorHeight(x,y);if(!m_staticGeometryBuild&&base+height<dormantFloor)return;Point3 receiver{x,y,base+height*.5f};if(!sphereVisible(receiver,std::max(height,footprint)))return;
  if(hidden({x-footprint,y-footprint,base},{x+footprint,y+footprint,base+height}))return;
  if(base-w.floorHeight(x,y)<.15f){
   static const Texture contact=[](){Texture t{16,16,std::vector<std::uint32_t>(16*16)};t.transparent=true;t.clampEdges=true;
    for(int row=0;row<16;++row)for(int column=0;column<16;++column){float u=(column-7.5f)/7.5f,v=(row-7.5f)/7.5f,r=u*u+v*v;
     unsigned alpha=unsigned(std::clamp((1.f-r)*.42f,0.f,1.f)*255.f);t.pixels[size_t(row*16+column)]=alpha<<24;}return t;}();
   float radius=footprint*.62f,z=w.floorHeight(x,y)+.019f;
   quad({x-radius,y-radius,z},{x+radius,y-radius,z},{x+radius,y+radius,z},{x-radius,y+radius,z},contact,1.6f);
  }
  objectLighting=true;
  auto lights=exteriorLight(receiver,footprint,footprint,height,yaw,texture.glossStrength>0);
  Point3 center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;
  float scale=std::min(height/std::max(.001f,range.y),footprint/std::max(range.x,range.z));
  float cosine=std::cos(yaw),sine=std::sin(yaw);
  for(auto face:mesh.triangles){for(auto&vertex:face.v){auto p=(vertex.p-center)*scale;vertex.p={x+p.x*cosine+p.z*sine,y-p.x*sine+p.z*cosine,base+p.y+range.y*scale*.5f};}
   auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);float light=.72f+.3f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z));tri(face.v[0],face.v[1],face.v[2],texture,light);
  }
  objectLighting=false;objectNormalLighting=nullptr;objectAir=SoftwareRenderer::NoBounceAir;
 };
 // Repeated fixtures share source meshes and material parts. Resolve each
 // used part once per draw, preserving the documented fallback bindings.
 struct FacilityMaterials {std::vector<const Texture*> parts;bool ready=false,hasGloss=false;};
 std::array<FacilityMaterials,FacilityModelCount> facilityMaterials;
 std::uint32_t looseModel=0;   // which of this map's loose models this is, in the order they are drawn
 // The shadow film: every face of a body turned to the lamp, laid flat on the floor away from it, then made one shape
 // (ShadowFilm.h). Gathered face by face and sent in one go as the body was, flat as it is.
 struct Film{Point3 emitter{};Vec2 at{};float floor=0,feet=0;bool level=false;float reach=4;bool fades=true;float strength=1;} film;float filmStrength=1;
 static thread_local std::vector<MeshTriangle> filmFaces;
 auto filmBegin=[&](Point3 emitter,Vec2 at,float feet,float reach=4){filmFaces.clear();if(m_gpuFrame&&m_gpu->shadowsNear({at.x+roomShift.x,at.y+roomShift.y,player.z+.8f},0))reach=0;   // it is throwing a real one
 film={emitter,at,w.paintHeight(at.x,at.y,feet),feet,w.oneFloor(),reach,true,filmStrength};if(w.outdoors()||film.floor>w.floorHeight(at.x,at.y)+.15f)film.level=true;};   // up on something: that is his floor. (Hills: thrown flat, then laid on them.)
 auto filmFace=[&](const MeshTriangle&face){
  const Point3 a=face.v[0].p,b=face.v[1].p,d=face.v[2].p,e=film.emitter,n=cross3(b-a,d-a),mid=(a+b+d)*(1.f/3.f);
  // Only the faces turned to the lamp: the far side of him lands in the same place.
  if(n.x*(e.x-mid.x)+n.y*(e.y-mid.y)+n.z*(e.z-mid.z)<=0)return;
  MeshTriangle flat{};const Point3 from[3]={a,b,d};
  for(int i=0;i<3;++i){const Point3 p=from[i];const float down=e.z-p.z;if(down<.25f)return;
   const float factor=(e.z-(film.level?film.floor:w.floorHeight(p.x,p.y)))/down,x=e.x+(p.x-e.x)*factor,y=e.y+(p.y-e.y)*factor;
   if(x<.05f||y<.05f||x>23.95f||y>23.95f||(x-film.at.x)*(x-film.at.x)+(y-film.at.y)*(y-film.at.y)>film.reach*film.reach)return;
   flat.v[i].p={x,y,0};}
  filmFaces.push_back(flat);};
 auto filmEnd=[&]{
  if(filmFaces.empty())return;
  // A little darker at his feet than it was all over, and gone by the end of its reach.
  static const Texture shade=[](){Texture t{shadowfilm::Ramp,1,{}};for(int i=0;i<shadowfilm::Ramp;++i)t.pixels.push_back(std::uint32_t(shadowfilm::rampAt(i)*0x78/63)<<24);t.transparent=true;return t;}();
  static thread_local std::vector<MeshTriangle> once;
  shadowfilm::merge(filmFaces,film.at,film.fades?film.reach:0,[&](float x,float y){const float z=w.paintHeight(x,y,film.feet);return z<film.floor-.6f?-1e9f:std::max(z,film.fades?z:film.floor)+.025f;},once,film.strength);filmFaces.swap(once);if(filmFaces.empty())return;
  static const std::array<Point3,6> sides{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
  const int sheet=m_gpuFrame&&m_gpuActorPreparation?m_gpu->beginActor(sides,{},{},game.chunkOffset(level),player.pos,{film.at.x,film.at.y,film.floor}):-1;
  if(sheet<0){for(auto&f:filmFaces){for(auto&v:f.v)v.p=cameraPoint(v.p,game);triangle3D(f.v[0],f.v[1],f.v[2],shade,1.f);}filmFaces.clear();return;}
  const auto stream=m_gpu->beginActorStream(filmFaces.size());const auto material=m_gpu->prepareActorMaterial(shade,1.f);
  for(size_t i=0;i<filmFaces.size();++i)GpuRenderer::writeActorTriangle(stream.triangles[i],filmFaces[i],sheet,material,1.f);
  m_gpu->actorStreamRun(stream.start,std::uint32_t(filmFaces.size()),material);m_gpu->endActorStream(stream,std::uint32_t(filmFaces.size()));filmFaces.clear();};
 // Whose shadow it is: the lamp that lights him most, not the one he happens to be nearest. A second lamp fills in what the
 // first one leaves, so two that are even make a faint shadow, and walking from one to the other does not flick it over.
 auto filmLamp=[&](Vec2 at,float feet,float top){
  const WorldLight* best=nullptr;float first=0,second=0;filmStrength=1;
  for(const auto&source:w.lights()){const auto e=source.emitter();const float power=source.intensity*lampPower(size_t(&source-w.lights().data())),dx=e.x-at.x,dy=e.y-at.y,dz=e.z-feet,flat=dx*dx+dy*dy,d2=flat+dz*dz,r2=source.range*source.range;
   if(source.intensity<=0||power<=source.intensity*.05f||e.z<=top+.2f||flat>=49||d2>=r2)continue;
   const float t=1-d2/r2;float s=power*t*t/(1+d2*.12f)*dz/std::sqrt(d2);if(s<=second)continue;
   Point3 n{};if(w.shotFraction({at.x,at.y,std::min(top,feet+1.2f)},{e.x,e.y,e.z-.12f},n)<.97f)s*=.2f;   // (behind a wall, or glass)
   if(s>first){second=first;first=s;best=&source;}else second=std::max(second,s);}
  if(best)filmStrength=.6f+.4f*(1-second/first);return best;};
 // Out of doors it is the sun's, if he is standing in it. It keeps its shape further out than a lamp's does and there is only the one.
 // Until now a man in a field at noon had a smudge under his boots, and the car next to him had a shadow.
 Point3 filmFrom{};float filmReach=4;
 auto filmSource=[&](Vec2 at,float feet,float top){
  const float away=length(at-player.pos);filmReach=4;
  if(!w.outdoors()){const WorldLight* lamp=away<15?filmLamp(at,feet,top):nullptr;if(lamp)filmFrom=lamp->emitter();return lamp!=nullptr;}
  const Point3 way=sun.direction;if(sun.intensity<=0||way.z<=.25f||away>=25)return false;
  const Point3 chest{at.x,at.y,std::min(top,feet+1.2f)};Point3 n{};if(w.shotFraction(chest,chest+way*30,n)<.97f)return false;
  filmFrom=Point3{at.x,at.y,feet}+way*60;filmStrength=1;filmReach=(top-feet)*length(Vec2{way.x,way.y})/way.z*2+1.5f;return true;};
 const SoftPad* facilitySoft=nullptr;   // the pad pressing the next padded fixture drawn (SoftBodies)
 // The way to the nearest lamp over pressed padding at `at` (straight up, a little off, without one).
 auto softLight=[&](Point3 at){Point3 best{.3f,.2f,.93f};float nearest=1e9f;
  for(const auto&l:w.lights()){if(l.intensity<=0)continue;const auto e=l.emitter();if(e.z<at.z+.3f)continue;const Point3 d{e.x-at.x,e.y-at.y,e.z-at.z};const float d2=d.x*d.x+d.y*d.y+d.z*d.z;if(d2<nearest){nearest=d2;best=d;}}
  const float l=std::sqrt(best.x*best.x+best.y*best.y+best.z*best.z);return best*(1/l);};
 float modelPitch=0,modelRoll=0;   // an authored animation's model, tipped while it is drawn
 const skinbot::Walker*posedWalker=nullptr;   // an authored animation's skinbot, while it is drawn
 auto facility=[&](int model,float x,float y,float base,float width,float depth,float height,float yaw,unsigned parts=~0u,int partFixture=-1,float slopeX=0.f,float slopeY=0.f){
  if(!m_staticGeometryBuild)++looseModel;
  auto&mesh=m_facilityMeshes[model];Point3 center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;
  // The skinbot is drawn where it has walked to, not where it was put.
  const skinbot::Walker*walker=model==skinbot::Model?(posedWalker?posedWalker:game.skinbotWalker()):nullptr;
  if(walker){x=walker->x;y=walker->y;base=walker->z;yaw=walker->yaw;}
  if(!m_staticGeometryBuild&&base+height<dormantFloor)return;Point3 receiver{x,y,base+height*.5f};if(!sphereVisible(receiver,std::max({width,depth,height})))return;
  float radius=std::max(width,depth);if(hidden({x-radius,y-radius,base},{x+radius,y+radius,base+height}))return;
  std::uint64_t wallMask=~0ull;
  // For a rigid model the extrema of the transformed mesh lie within
  // the rotated box. Reject an entirely covered model before lighting it.
  if(otherRoom&&!m_staticGeometryBuild&&!walker&&!facilitySoft&&!modelPitch&&!modelRoll&&!slopeX&&!slopeY){
   const float cs=std::abs(std::cos(yaw)),sn=std::abs(std::sin(yaw));
   Point3 h{.5f*(cs*std::abs(width)+sn*std::abs(depth))+.01f,.5f*(sn*std::abs(width)+cs*std::abs(depth))+.01f,.5f*std::abs(height)+.01f};
   if(behindRoomWall(receiver-h,receiver+h,receiver-h,receiver+h))return;
   // The wall list stays fixed during this model. Only walls overlapping
   // the projected hull can possibly hide one of its triangles.
   if(mesh.triangles.size()>=32){
    const auto lo=receiver-h,hi=receiver+h;
    wallMask=m_gpu->opaqueWallCandidates({roomOrigin.x+lo.x,roomOrigin.y+lo.y,lo.z,
                                         roomOrigin.x+hi.x,roomOrigin.y+hi.y,hi.z});
   }
  }
  objectLighting=true;
  auto&materials=facilityMaterials[size_t(model)];
  if(!materials.ready){
   int lastPart=0;for(const auto&face:mesh.triangles)lastPart=std::max(lastPart,face.part);
   materials.parts.resize(size_t(lastPart)+1);
   for(const auto&face:mesh.triangles){
    auto*&texture=materials.parts[size_t(face.part)];
    if(!texture){texture=&facilityTexture(model,face.part);materials.hasGloss|=texture->glossStrength>0;}
   }
   materials.ready=true;
  }
  float c=std::cos(yaw),s=std::sin(yaw);
  auto lights=exteriorLight(receiver,width,depth,height,yaw,materials.hasGloss);
  const bool hollow=facilityLook&&facilityLook->hollow;auto within=hollow?exteriorLight(receiver,0,0,0,yaw,materials.hasGloss):ExteriorLight{};
  // The room's bounce is looked for up under its ceiling. In here the ceiling is the lid, and looking through it let the whole hall in.
  // Neither is the hall what this metal reflects. The shader is told by the height: nothing real is four kilometres up (scene.frag inHollow).
  if(hollow){within.air.fill(receiver.z+4096.f);for(float& b:within.brightness)b*=.65f;}   // (and a third of the room's glow stays outside)
  const std::vector<signed char>*inner=hollow&&!facilitySoft?&innerFaces(model,mesh.triangles):nullptr;size_t faceAt=~size_t{0};
  Point3 flatNormal{};   // a bent padded face is lit as it lies flat: its dent shades by the bend alone (no glint off the slope)
  float softFace=1;      // and its lamps by its vertices' pressed shade (the per-pixel lamps ride the face light, not the vertex)
  auto drawFace=[&](const MeshTriangle&face){
   if(!m_staticGeometryBuild){
    const auto a=face.v[0].p,b=face.v[1].p,c=face.v[2].p;
    if(outside(cameraPoint(a,game))&outside(cameraPoint(b,game))&outside(cameraPoint(c,game)))return;
    if(behindRoomWall(a,b,c,c,wallMask))return;
   }
   auto n=facilitySoft?flatNormal:cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);
   // (Standing a model up in the map swaps two of its axes, which turns every normal round. Hence the minus.)
   if(const int in=inner&&faceAt<inner->size()?-(*inner)[faceAt]:0)selectFaceLight(within,n*float(in),n*float(in));
   else selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);
   // Pack exports include thin panels and mixed winding. Keep both sides;
   // the shared depth buffer selects the visible exterior without opening holes.
   float light=(.8f+.25f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z)))*softFace;
   const Texture*texture=materials.parts[size_t(face.part)];
   if(facilityLook&&facilityLook->looks())texture=&lookedTexture(model,face.part,facilityLook);
   if(fittingTone&&!texture->emission.empty())texture=&lampFace(*texture,*fittingTone);
   tri(face.v[0],face.v[1],face.v[2],*texture,light,true);
  };
  const Point3 softL=facilitySoft?softLight({x,y,base+height}):Point3{0,0,1};
  // A loose model goes to the GPU the way a creature does: faces as they stand, one light record for the lot. The walking
  // machine alone was costing more than the room it walked in.
  const float modelReach=std::max({width,depth,height});
  const int gpuModel=m_gpuFrame&&m_gpuActorPreparation&&!m_staticGeometryBuild&&!facilitySoft&&partFixture<0&&m_dissolve<=0.f&&!turned()&&mesh.triangles.size()>=12&&cameraPoint(receiver,game).z+modelReach*2.f<farPlane
   ?m_gpu->beginActor(lights.normals,lights.brightness,lights.gloss,game.chunkOffset(level),player.pos,receiver,true):-1;
  GpuRenderer::ActorStream modelFaces;std::uint32_t modelSent=0,modelRun=0;int modelPart=-1;GpuRenderer::ActorMaterial modelMaterial{};
  static thread_local std::vector<std::pair<bool,GpuRenderer::ActorMaterial>> modelMaterials;
  auto sendFace=[&](const MeshTriangle&face){
   if(std::max({face.v[0].p.z,face.v[1].p.z,face.v[2].p.z})<dormantFloor)return;
   if(face.part!=modelPart){if(modelSent>modelRun)m_gpu->actorStreamRun(modelFaces.start+modelRun,modelSent-modelRun,modelMaterial);modelRun=modelSent;modelPart=face.part;
    auto&entry=modelMaterials[size_t(face.part)];
    if(!entry.first){const Texture*texture=materials.parts[size_t(face.part)];if(facilityLook&&facilityLook->looks())texture=&lookedTexture(model,face.part,facilityLook);
     if(fittingTone&&!texture->emission.empty())texture=&lampFace(*texture,*fittingTone);entry={true,m_gpu->prepareActorMaterial(*texture,m_emissionScale)};}
    modelMaterial=entry.second;}
   const auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);
   GpuRenderer::writeActorTriangle(modelFaces.triangles[modelSent++],face,gpuModel,modelMaterial,.8f+.25f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z)));
  };
  // Its legs are bent to where its feet are (SkinbotWalker.h), and all of it leans as it stands.
  std::array<skinbot::Pose,skinbot::LegCount> legs{};if(walker)for(int k=0;k<skinbot::LegCount;++k)legs[size_t(k)]=walker->legPose(k);
  // Which leg and section each material is (-1 the body), and the body's lean, once for the whole draw.
  std::vector<std::pair<int,int>> sectionsOf;skinbot::Walker::Leaner leaning{};
  if(walker){leaning=walker->leaner();for(const auto&name:mesh.materialNames){int leg=0,section=0;sectionsOf.push_back(skinbot::sectionOf(name,leg,section)?std::make_pair(leg,section):std::make_pair(-1,0));}}
  if(gpuModel>=0){
   // Each corner is moved once however many faces meet at it, and a model that has not moved since the last frame is not moved at all.
   std::uint64_t identity=0xA0761D6478BD642Full;auto mixIn=[&](std::uint64_t v){identity^=v+0x9e3779b97f4a7c15ull+(identity<<6)+(identity>>2);};
   auto mixFloats=[&](std::initializer_list<float> list){for(float v:list)mixIn(std::bit_cast<std::uint32_t>(v));};
   mixIn(std::uint64_t(model));mixIn(reinterpret_cast<std::uintptr_t>(facilityLook));mixFloats({x,y,base,width,depth,height,yaw,modelPitch,modelRoll,slopeX,slopeY,m_emissionScale,dormantFloor});
   if(fittingTone)mixFloats({fittingTone->x,fittingTone->y,fittingTone->z});
   if(walker){mixFloats({leaning.cp,leaning.sp,leaning.cr,leaning.sr,leaning.height,walker->curse.breath,walker->curse.headYaw,walker->curse.headPitch,walker->curse.headRoll});for(const auto&leg:walker->feet)mixFloats({leg.at.x,leg.at.y,leg.at.z});}
   const std::uint64_t emitKey=0x4d4f444c00000000ull|std::uint64_t(level)<<20|looseModel;const std::uint32_t emitFrom=m_gpu->actorEmitPosition();
   if(!walker&&m_gpu->replayActorEmit(emitKey,identity,gpuModel)){objectLighting=false;objectNormalLighting=nullptr;objectAir=SoftwareRenderer::NoBounceAir;return;}
   modelFaces=m_gpu->beginActorStream(mesh.triangles.size());modelMaterials.assign(materials.parts.size(),{});
   const auto&weld=mesh.welded();static thread_local std::vector<Point3> moved;moved.resize(weld.points.size());
   const Point3 unit{width/std::max(.001f,range.x),height/std::max(.001f,range.y),depth/std::max(.001f,range.z)};
   const bool tipped=modelPitch!=0||modelRoll!=0;const float cp=std::cos(modelPitch),sp=std::sin(modelPitch),cr=std::cos(modelRoll),sr=std::sin(modelRoll);
   for(size_t i=0;i<weld.points.size();++i){Point3 p=weld.points[i].p;
    if(walker&&size_t(weld.points[i].part)<sectionsOf.size()){const auto[leg,section]=sectionsOf[size_t(weld.points[i].part)];skinbot::V q{p.x,p.y,p.z};q=leg>=0?skinbot::moveVertex(leg,section,legs[size_t(leg)],q):walker->skin(q);q=leaning(q);p={q.x,q.y,q.z};}
    p=p-center;p={p.x*unit.x,p.y*unit.y,p.z*unit.z};
    if(tipped){p={p.x,p.y*cp+p.z*sp,-p.y*sp+p.z*cp};p={p.x*cr-p.y*sr,p.x*sr+p.y*cr,p.z};}
    const float ex=p.x*c+p.z*s,ey=-p.x*s+p.z*c;moved[i]={x+ex,y+ey,base+p.y+height*.5f+ex*slopeX+ey*slopeY};}
   for(size_t f=0;f<mesh.triangles.size();++f){MeshTriangle face=mesh.triangles[f];for(int k=0;k<3;++k)face.v[k].p=moved[weld.corners[f*3+size_t(k)]];sendFace(face);}
   if(modelSent>modelRun)m_gpu->actorStreamRun(modelFaces.start+modelRun,modelSent-modelRun,modelMaterial);m_gpu->endActorStream(modelFaces,modelSent);
   if(!walker)m_gpu->commitActorEmit(emitKey,identity,emitFrom);
   objectLighting=false;objectNormalLighting=nullptr;objectAir=SoftwareRenderer::NoBounceAir;return;
  }
  for(auto face:facilitySoft?softmesh::refined(model,mesh):mesh.triangles){++faceAt;
   if(walker&&size_t(face.part)<sectionsOf.size()){const auto[leg,section]=sectionsOf[size_t(face.part)];
    for(auto&v:face.v){skinbot::V q{v.p.x,v.p.y,v.p.z};q=leg>=0?skinbot::moveVertex(leg,section,legs[size_t(leg)],q):walker->skin(q);q=leaning(q);v.p={q.x,q.y,q.z};}}
   auto place=[&](Point3 p){p={p.x*width/std::max(.001f,range.x),p.y*height/std::max(.001f,range.y),p.z*depth/std::max(.001f,range.z)};if(modelPitch!=0||modelRoll!=0){const float cp=std::cos(modelPitch),sp=std::sin(modelPitch),cr=std::cos(modelRoll),sr=std::sin(modelRoll);p={p.x,p.y*cp+p.z*sp,-p.y*sp+p.z*cp};p={p.x*cr-p.y*sr,p.x*sr+p.y*cr,p.z};}const float ex=p.x*c+p.z*s,ey=-p.x*s+p.z*c;return Point3{x+ex,y+ey,base+p.y+height*.5f+ex*slopeX+ey*slopeY};};
   if(facilitySoft){const Point3 a=place(face.v[0].p-center);flatNormal=cross3(place(face.v[1].p-center)-a,place(face.v[2].p-center)-a);}
   softFace=facilitySoft?0.f:1.f;
   for(auto&v:face.v){auto p=v.p-center;if(facilitySoft){const float bent=softmesh::bend(model,*facilitySoft,mesh,v.p),k=softmesh::shade(model,*facilitySoft,mesh,v.p,bent,softL);p.y-=bent;v.light*=k;softFace+=k/3;}v.p=place(p);}
   if(partFixture<0||unsigned(face.part)>=32||(parts&(1u<<face.part))!=0){drawFace(face);continue;}
   std::vector<std::array<MeshVertex,3>> pieces{{{face.v[0],face.v[1],face.v[2]}}};
   if(partFixture>=0)for(int j=0;j<int(w.breakables().size());++j){const auto&part=w.breakables()[j];if(part.fixture!=partFixture||w.breakableIntact(j)||(parts&part.part)!=0||unsigned(face.part)>=32||!(part.part&(1u<<face.part)))continue;
    std::vector<std::array<MeshVertex,3>> remaining;
    for(const auto&piece:pieces){std::vector<MeshVertex> inside(piece.begin(),piece.end());
     // Subtract the authored part box. Keep and triangulate each outside
     // polygon, preserving its UVs, rather than dropping a whole bezel face.
     for(int plane=0;plane<6&&!inside.empty();++plane){int axis=plane/2;float sign=plane%2?-1.f:1.f;float bound=axis==0?(plane%2?part.x2:part.x1):axis==1?(plane%2?part.y2:part.y1):(plane%2?part.top:part.bottom);
      auto distance=[&](const MeshVertex&v){float value=axis==0?v.p.x:axis==1?v.p.y:v.p.z;return (value-bound)*sign;};std::vector<MeshVertex> keep,outside;
      for(size_t k=0;k<inside.size();++k){const auto&v=inside[k];const auto&next=inside[(k+1)%inside.size()];float d=distance(v),nd=distance(next);bool in=d>=-.00001f,nin=nd>=-.00001f;(in?keep:outside).push_back(v);if(in!=nin){float t=std::clamp(d/(d-nd),0.f,1.f);MeshVertex cross{v.p+(next.p-v.p)*t,v.u+(next.u-v.u)*t,v.v+(next.v-v.v)*t,v.light+(next.light-v.light)*t};keep.push_back(cross);outside.push_back(cross);}}
      for(size_t k=1;k+1<outside.size();++k)remaining.push_back({outside[0],outside[k],outside[k+1]});inside=std::move(keep);
     }
    }pieces=std::move(remaining);
   }
   for(const auto&piece:pieces){for(int k=0;k<3;++k)face.v[k]=piece[k];drawFace(face);
   }
  }
  objectLighting=false;objectNormalLighting=nullptr;objectAir=SoftwareRenderer::NoBounceAir;
 };
 // parts: 1 the backing and guard, 2 the diffuser, 3 both. A switchable lamp
 // keeps its body in the static chunk and draws its diffuser per frame, lit
 // by its power (dark glass when off).
 auto wallLamp=[&](const WorldLight& light,int parts,float power){
  // Backing, recessed diffuser and a real steel guard share the authored wall
  // pose. Wall lamps are part of the static chunk, rather than animated meshes.
  float cosine=std::cos(light.yaw),sine=std::sin(light.yaw);
  auto point=[&](float side,float depth,float height){return Point3{light.position.x-sine*side+cosine*depth,light.position.y+cosine*side+sine*depth,light.z+height};};
  if(!sphereVisible(point(0,.08f,0),.36f))return;
  auto profile=[](float width,float height,float bevel){return std::array<Vec2,8>{{{-width+bevel,-height},{width-bevel,-height},{width,-height+bevel},{width,height-bevel},{width-bevel,height},{-width+bevel,height},{-width,height-bevel},{-width,-height+bevel}}};};
  const auto outer=profile(.17f,.285f,.055f),inner=profile(.128f,.23f,.04f);
  if(parts&1)for(int i=0;i<8;++i){int next=(i+1)%8;auto a=outer[size_t(i)],b=outer[size_t(next)],u=inner[size_t(i)],v=inner[size_t(next)];
   quad(point(a.x,.012f,a.y),point(b.x,.012f,b.y),point(b.x,.075f,b.y),point(a.x,.075f,a.y),m_panelMetal,.95f);
   quad(point(a.x,.075f,a.y),point(b.x,.075f,b.y),point(v.x,.081f,v.y),point(u.x,.081f,u.y),m_panelMetal,1.f);
   tri({point(0,.012f,0),.5f,.5f},{point(b.x,.012f,b.y),(b.x+.17f)/.34f,(b.y+.285f)/.57f},{point(a.x,.012f,a.y),(a.x+.17f)/.34f,(a.y+.285f)/.57f},m_panelMetal,.8f);
  }
  static const Texture diffuser=[](){Texture t{1,1,{0xfff9d9a1u}};t.emission={0xffffc873u};return t;}();
  const bool lit=light.intensity>0&&power>.02f;const Texture& lens=lit?diffuser:cabWindow;
  float previousEmission=m_emissionScale;m_emissionScale=light.intensity*power;
  // A self-lit diffuser keeps its vertex light: power dims its face with its glow.
  if(parts&2)for(int i=0;i<8;++i){int next=(i+1)%8;auto a=inner[size_t(i)],b=inner[size_t(next)];
   MeshVertex centre{point(0,.13f,0),.5f,.5f,power},left{point(a.x,.105f,a.y),(a.x+.128f)/.256f,(a.y+.23f)/.46f,power},right{point(b.x,.105f,b.y),(b.x+.128f)/.256f,(b.y+.23f)/.46f,power};
   tri(centre,left,right,lens,lit?1.6f:.9f);
  }
  m_emissionScale=previousEmission;
  if(!(parts&1))return;
  auto guard=[&](float x1,float y1,float z1,float x2,float y2,float z2){
   quad(point(x1,y1,z1),point(x2,y1,z1),point(x2,y1,z2),point(x1,y1,z2),m_panelMetal,.8f);
   quad(point(x2,y2,z1),point(x1,y2,z1),point(x1,y2,z2),point(x2,y2,z2),m_panelMetal,.9f);
   quad(point(x1,y2,z1),point(x1,y1,z1),point(x1,y1,z2),point(x1,y2,z2),m_panelMetal,.85f);
   quad(point(x2,y1,z1),point(x2,y2,z1),point(x2,y2,z2),point(x2,y1,z2),m_panelMetal,.85f);
   quad(point(x1,y1,z2),point(x2,y1,z2),point(x2,y2,z2),point(x1,y2,z2),m_panelMetal,.95f);
   quad(point(x1,y2,z1),point(x2,y2,z1),point(x2,y1,z1),point(x1,y1,z1),m_panelMetal,.75f);
  };
  for(float side:{-.082f,.082f})guard(side-.009f,.143f,-.246f,side+.009f,.163f,.246f);
  for(float height:{-.14f,0.f,.14f})guard(-.141f,.14f,height-.009f,.141f,.163f,height+.009f);
  for(float height:{-.256f,.256f})guard(-.105f,.076f,height-.016f,.105f,.151f,height+.016f);
  // Four fasteners and the conduit socket sit on the backing, with no rods
  // extending toward a ceiling several storeys above the light.
  for(float side:{-.132f,.132f})for(float height:{-.239f,.239f})guard(side-.015f,.076f,height-.015f,side+.015f,.088f,height+.015f);
  guard(-.032f,.015f,.278f,.032f,.068f,.335f);
 };
 // The far terrain pass returns after drawing its land cache. Submit the
 // water separately before that pass, also during an LOD cache handover.
 // Keep puddles and indoor basins in their usual late pass.
 // A rectangle with holes in it, as rectangles.
 struct Patch {float x1,y1,x2,y2;};
 auto holed=[](std::vector<Patch>& all,float x1,float y1,float x2,float y2){std::vector<Patch> left;for(const auto& p:all){if(x1>=p.x2||x2<=p.x1||y1>=p.y2||y2<=p.y1){left.push_back(p);continue;}
   const float a=std::max(x1,p.x1),b=std::min(x2,p.x2);if(p.x1<a)left.push_back({p.x1,p.y1,a,p.y2});if(b<p.x2)left.push_back({b,p.y1,p.x2,p.y2});if(p.y1<y1)left.push_back({a,p.y1,b,y1});if(y2<p.y2)left.push_back({a,y2,b,p.y2});}all=std::move(left);};
 auto drawBasins=[&]{
  const auto&water=w.coast()?m_coastWater:m_water;
  // One continuous quad per basin avoids cracks between individually rasterized
  // ripples. Moving normal-mapped UVs still gives the surface visible motion.
  // The waves on it (game.waterField()) are the shader's to draw. Where there is no such shader (the software renderer,
  // the headset) the surface is cut fine where they run, lifted by their height and tilted by their slope.
  const ripples::Field rings{(m_gpuFrame&&!m_vrRendering)?nullptr:&game.waterField(),game.chunkOffset(level)};float bx,by,cx,cy;const bool quiet=!rings.bounds(bx,by,cx,cy);const float ringTilt=tune("water.ripple_tilt",2.5f),ringShade=tune("water.ripple_shade",22.f);
  for(const auto& basin:w.waterVolumes()){
   float bank=w.layers().front().elevation;
   if(waterFilm(basin,bank))continue;   // a puddle: the floor's wetness shows it (Wetness.cpp)
   float inset=(w.hasTerrain()||w.coast()||basin.tank)?0.f:.85f*std::clamp((bank-basin.surface)/std::max(.001f,bank-basin.bed),0.f,1.f);
   // A side that runs into more water at the same level has no bank there: the two are one sheet.
   auto joins=[&](float x,float y){for(const auto& o:w.waterVolumes())if(&o!=&basin&&std::fabs(o.surface-basin.surface)<.01f&&x>=o.x1&&x<=o.x2&&y>=o.y1&&y<=o.y2)return true;return false;};
   const float mx=(basin.x1+basin.x2)*.5f,my=(basin.y1+basin.y2)*.5f,over=.02f;
   float left=basin.x1+(joins(basin.x1-over,my)?0.f:inset),right=basin.x2-(joins(basin.x2+over,my)?0.f:inset),near=basin.y1+(joins(mx,basin.y1-over)?0.f:inset),far=basin.y2-(joins(mx,basin.y2+over)?0.f:inset);
   float z=basin.surface+.004f;
   // Standing water darkens and greys with its murk; the ripples still move on it.
   const auto&sheet=basin.murk>0?m_murkWater:water;const float shade=1.05f*(1-.55f*basin.murk),now=game.elapsed();const Vec2 run=Vec2{std::cos(basin.heading),std::sin(basin.heading)}*basin.current;
   // All sectors of a terrain basin share one world-space wave phase.
   const auto origin=w.definition().origin;
   auto U=[&](float x){return (w.hasTerrain()?(origin.x+x)*.45f:(x-left)*.45f+left)+now*(.014f-run.x*.45f);};
   auto V=[&](float y){return (w.hasTerrain()?-(origin.y+y)*.45f:(far-y)*.45f+near)+now*(run.y*.45f-.008f);};
   // Dry rooms (ZONE dry=): the surface stops where one comes up through it, and each has a surface of its own, under its
   // floor where there is a way down into the water and over it once the water has been let in.
   if(!w.dryRooms().empty()){std::vector<Patch> top{{left,near,right,far}};for(const auto& r:w.dryRooms())if(!r.gone()&&r.bottom<z&&r.top>z)holed(top,r.x1,r.y1,r.x2,r.y2);
    const auto lay=[&](const Patch& p,float h){quad({p.x1,p.y1,h},{p.x2,p.y1,h},{p.x2,p.y2,h},{p.x1,p.y2,h},sheet,shade,{(p.x2-p.x1)*.45f,(p.y2-p.y1)*.45f},{U(p.x1),V(p.y2)});};
    for(const auto& p:top)lay(p,z);
    for(const auto& r:w.dryRooms()){const float h=r.level();if(r.gone()||h>=z)continue;std::vector<Patch> own{{std::max(r.x1,left),std::max(r.y1,near),std::min(r.x2,right),std::min(r.y2,far)}};if(own[0].x1>=own[0].x2||own[0].y1>=own[0].y2)continue;
     for(const auto& o:w.dryRooms())if(&o!=&r&&!o.gone()&&h>=o.level()+.01f&&h<o.top)holed(own,o.x1,o.y1,o.x2,o.y2);for(const auto& p:own)lay(p,h);}
    continue;}
   if(m_farChunk||quiet||basin.surface<dormantFloor){quad({left,near,z},{right,near,z},{right,far,z},{left,far,z},sheet,shade,{(right-left)*.45f,(far-near)*.45f},{U(left),V(far)});continue;}
   const auto cells=ripples::cut(rings,left,near,right,far);
   for(const auto&c:cells.still)quad({c.x1,c.y1,z},{c.x2,c.y1,z},{c.x2,c.y2,z},{c.x1,c.y2,z},sheet,shade,{(c.x2-c.x1)*.45f,(c.y2-c.y1)*.45f},{U(c.x1),V(c.y2)});
   const int n=std::clamp(cells.fine,1,16);std::array<MeshVertex,17*17> grid;const Point3 up{0,0,1};
   for(const auto&c:cells.moving){
    if(outside(cameraPoint({c.x1,c.y1,z},game))&outside(cameraPoint({c.x2,c.y1,z},game))&outside(cameraPoint({c.x2,c.y2,z},game))&outside(cameraPoint({c.x1,c.y2,z},game)))continue;
    if(hidden({c.x1,c.y1,z-.03f},{c.x2,c.y2,z+.05f}))continue;
    // Lit as emitQuad lights its grid: at the cell's corners, across it bilinearly; its two lamps once.
    float lit[4];{int k=0;for(Point3 p:{Point3{c.x1,c.y1,z},Point3{c.x2,c.y1,z},Point3{c.x1,c.y2,z},Point3{c.x2,c.y2,z}})lit[k++]=illumination(p,up)+probeSheen(p,up,sheet);}
    const NormalLighting lamps=normalLightingAt({(c.x1+c.x2)*.5f,(c.y1+c.y2)*.5f,z});
    // A crest catches more of the room's light and a trough less (the CPU path has no reflection to
    // show the tilt; on the GPU it adds to it).
    for(int j=0;j<=n;++j)for(int i=0;i<=n;++i){const float u=float(i)/n,v=float(j)/n,x=c.x1+(c.x2-c.x1)*u,y=c.y1+(c.y2-c.y1)*v,h=rings.height(x,y);
     grid[size_t(j*(n+1)+i)]={cameraPoint({x,y,z+h},game),U(x),V(y),((lit[0]*(1-u)+lit[1]*u)*(1-v)+(lit[2]*(1-u)+lit[3]*u)*v)*(1+std::clamp(h*ringShade,-.35f,.45f))};}
    for(int j=0;j<n;++j)for(int i=0;i<n;++i){const auto&A=grid[size_t(j*(n+1)+i)],&B=grid[size_t(j*(n+1)+i+1)],&C=grid[size_t((j+1)*(n+1)+i+1)],&D=grid[size_t((j+1)*(n+1)+i)];
     if(outside(A.p)&outside(B.p)&outside(C.p)&outside(D.p))continue;
     const float x=c.x1+(c.x2-c.x1)*(i+.5f)/n,y=c.y1+(c.y2-c.y1)*(j+.5f)/n;const Vec2 g=rings.slope(x,y)*ringTilt;
     const float l=std::sqrt(g.x*g.x+g.y*g.y+1);const Point3 at{x,y,z},normal{-g.x/l,-g.y/l,1/l};
     NormalLighting cell=lamps;cell.surfaceNormal=cameraPoint(at+normal,game)-cameraPoint(at,game);
     triangle3D(A,B,C,sheet,shade,&cell);triangle3D(A,C,D,sheet,shade,&cell);}
   }
  }
 };
 if(!m_ahead&&w.hasTerrain()&&!w.waterVolumes().empty())drawBasins();
 bool buildStaticGeometry=!m_gpuFrame;
 auto mainBakeStart=std::chrono::steady_clock::now();
 auto spendBake=[&]{const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-mainBakeStart).count();m_buildSpentMs+=ms;m_bakeWorst[m_farChunk?1:0]=std::max(m_bakeWorst[m_farChunk?1:0],ms);};
 int cacheSlot=m_farChunk?FarChunkCaches*Game::MaxChunks+w.level():w.level(); // a far chunk's whole bake is one cache of its own
 std::uint64_t geometryKey=0;
 // The normal draw and the preview share the same keys, tessellation and
 // cursor. Preview captures never submit a draw into the current room.
 auto resumeService=[&](int slot,std::uint64_t key)->size_t{
  auto found=m_stages.find(slot);if(found==m_stages.end())return 0;
  const auto stage=found->second;m_stages.erase(found);
  return stage.first==key?size_t(stage.second):0;
 };
 auto pauseService=[&](int slot,std::uint64_t key,size_t next){
  if(!m_ahead||std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-mainBakeStart).count()<m_ahead->sliceMs)return false;
  m_gpu->pauseStaticCache();m_stages[slot]={key,int(next)};m_staticGeometryBuild=false;return true;
 };
 // The light source sits 4 cm beneath the luminous underside.
 auto ceilingLamp=[&](const WorldLight&light,float mount,float power){
  // A lamp face is the brightest thing in its room: past the bloom threshold, in the lamp's colour.
  m_emissionScale=light.intensity*power*6.f;const Point3 tone=light.tone();fittingTone=&tone;
  if(light.fitting>=0){facility(light.fitting,light.position.x,light.position.y,mount-light.fittingHeight,light.fittingWidth,light.fittingDepth,light.fittingHeight,light.yaw);fittingTone=nullptr;
   // The glass on these two is painted on and it is always painted dark. A lit lamp with dark glass is a lamp in a museum.
   if(power>0&&(light.fitting==model::mine_cage_lamp||light.fitting==model::scrap_lantern)){static const Texture flame=[]{Texture t{1,1,{0xffffd9a0u}};t.emission={0xffffa850u};return t;}();
    const float x=light.position.x,y=light.position.y,r=light.fittingWidth*.36f,z=mount-light.fittingHeight*.7f,h=light.fittingHeight*.2f;box({x-r,y-r,z-h},{x+r,y+r,z+h},flame,1.6f);}
   // In a tall room the fitting hangs by a rod. These used to just float there. If it's sitting on a bench, leave it be.
   const float roof=w.clearanceAbove(light.position.x,light.position.y,light.z);
   if(roof>mount+.025f&&roof<mount+12.f&&light.z-w.supportBelow(light.position.x,light.position.y,light.z)>.7f){
    const float x=light.position.x,y=light.position.y;box({x-.012f,y-.012f,mount},{x+.012f,y+.012f,roof},iron,.9f);}
   return;}
  facility(4,light.position.x,light.position.y,light.z+.04f,.8f,.8f,.09f,0);fittingTone=nullptr;
  if(w.authored()){
   // The next slab or roof above this lamp is its actual mounting surface.
   // Low bay lamps in tall rooms need visible suspension, rather than floating.
   float top=light.z+.13f;
   if(mount>top+.025f)for(float dx:{-.26f,.26f}){
    float x=light.position.x+dx,y=light.position.y;
    box({x-.018f,y-.018f,top},{x+.018f,y+.018f,mount},iron,.9f);
    box({x-.065f,y-.065f,mount-.035f},{x+.065f,y+.065f,mount},m_panelMetal,.9f);
   }
  }
 };
 // Fixed lamps and suspension rods use the same world-space shader lighting
 // as cached architecture. The moving reactor lift lamp remains per-frame.
 // Retain the reference path for software rendering and cache comparisons.
 // Where a lamp hangs from: World::lampMount, the rule the map audit checks by.
 auto lampMount=[&](const WorldLight&light){return w.lampMount(light);};
 const bool cacheCeilingLamps=m_gpuFrame&&m_cacheFixedServices;
 // The ceiling over a lamp is where it was last frame. One answer per lamp for as long as the map's geometry stands.
 auto mountOf=[&](const WorldLight&light){
  auto&kept=m_lampMounts[size_t(level)];const size_t i=size_t(&light-w.lights().data());
  if(kept.key!=geometryKey||kept.height.size()!=w.lights().size()){kept.key=geometryKey;kept.height.assign(w.lights().size(),std::numeric_limits<float>::quiet_NaN());}
  if(std::isnan(kept.height[i]))kept.height[i]=lampMount(light);return kept.height[i];};
 tracePhase("hands");
 auto fixedMounts=[&](){
 if(cacheCeilingLamps){
  struct CeilingMount {const WorldLight*light;float mount;};std::vector<CeilingMount> mounts;mounts.reserve(w.lights().size());
  std::uint64_t key=geometryKey;auto hash=[&](std::uint64_t value){key^=value;key*=1099511628211ull;};
  for(const auto&light:w.lights())if(light.mount==WorldLightMount::Ceiling&&!(w.hasLift()&&&light==&w.lights().back())&&!lampSwitchable[size_t(&light-w.lights().data())]){
   float mount=mountOf(light);
   mounts.push_back({&light,mount});
   for(float value:{light.position.x,light.position.y,light.z,light.intensity,mount,float(light.fitting),light.yaw,light.kelvin,light.tint,light.gel.x,light.gel.y,light.gel.z})hash(std::bit_cast<std::uint32_t>(value));
  }
  if(mounts.empty())m_gpu->dropStaticCache(2*Game::MaxChunks+w.level()); // none now: the last ones' cache goes (the shadow and reflection passes walk every cache)
  const int slot=2*Game::MaxChunks+w.level();
  if(m_ahead&&!mounts.empty()&&m_gpu->cacheFinishing(slot,key))return m_gpu->pollStaticCache(slot);
  if(m_ahead&&!mounts.empty()&&m_gpu->staticCacheCurrent(slot,key))return true;
  if(!mounts.empty()&&!m_gpu->cachePending(slot,key))m_stages.erase(slot);
  if(!mounts.empty()&&m_gpu->beginStaticCache(slot,key)){
   int previousBudget=shadowBudget;m_staticGeometryBuild=true;shadowBudget=400000;
   const float emission=m_emissionScale;
   size_t i=resumeService(slot,key);
   for(;i<mounts.size();++i){
    const auto& entry=mounts[i];ceilingLamp(*entry.light,entry.mount,1.f);
    if(i+1<mounts.size()&&pauseService(slot,key,i+1)){
     m_emissionScale=emission;shadowBudget=previousBudget;return false;
    }
   }
   if(m_ahead)m_emissionScale=emission;
   m_staticGeometryBuild=false;shadowBudget=previousBudget;
   if(m_ahead){m_gpu->endStaticCacheLater();return false;}
   m_gpu->endStaticCache();
  }
 }
 return true;
 };
 auto fixedPipes=[&](){
 // Pipes and their mounting brackets do not animate. Keep the complete
 // geometry in a separate world-space VBO instead of retessellating cylinders,
 // probing physical normals and resampling light as the camera turns.
 const int pipeShadowBudget=shadowBudget;
 const bool cachePipes=m_gpuFrame&&m_cacheFixedServices&&!w.pipes().empty();
 const int slot=Game::MaxChunks+w.level();
 if(m_ahead&&(!cachePipes||m_gpu->staticCacheCurrent(slot,geometryKey)))return true;
 if(m_ahead&&m_gpu->cacheFinishing(slot,geometryKey))return m_gpu->pollStaticCache(slot);
 if(m_gpuFrame&&!cachePipes)m_gpu->dropStaticCache(Game::MaxChunks+w.level());
 if(cachePipes&&!m_gpu->cachePending(slot,geometryKey))m_stages.erase(slot);
 const bool buildPipes=!cachePipes||m_gpu->beginStaticCache(Game::MaxChunks+w.level(),geometryKey);
 if(cachePipes&&buildPipes){m_staticGeometryBuild=true;shadowBudget=400000;}
 const size_t startPipe=cachePipes&&buildPipes?resumeService(slot,geometryKey):0;
 if(buildPipes)for(size_t i=startPipe;i<w.pipes().size();++i){
  const auto& pipe=w.pipes()[i];
  if(m_ahead&&i>startPipe&&pauseService(slot,geometryKey,i)){shadowBudget=pipeShadowBudget;return false;}
  float endZ=pipe.endZ>-999?pipe.endZ:pipe.z;
  cylinder({pipe.start.x,pipe.start.y,pipe.z},{pipe.end.x,pipe.end.y,endZ},pipe.radius,pipe.material==6?iron:pipe.material==5?m_paleSteel:pipe.material==4?m_redSteel:pipe.material==3?m_yellowSteel:pipe.material==2?m_panelSteel:pipe.material==1?m_metal:m_pipeTexture);
  if(pipe.endZ>-999)continue; // Vertical drops terminate inside solid equipment.
  float distance=length(pipe.end-pipe.start);int supports=std::max(1,int(std::ceil(distance/3.f)));
  for(int i=0;i<=supports;++i){
   Vec2 p=pipe.start+(pipe.end-pipe.start)*(float(i)/supports);
   float roof=w.ceilingHeight(p.x,p.y);
   box({p.x-.025f,p.y-.025f,pipe.z+pipe.radius},{p.x+.025f,p.y+.025f,roof},iron,.9f);
   box({p.x-pipe.radius-.04f,p.y-.045f,pipe.z-pipe.radius-.04f},{p.x+pipe.radius+.04f,p.y+.045f,pipe.z-pipe.radius},iron,.9f);
  }
 }
 if(cachePipes&&buildPipes){
  m_staticGeometryBuild=false;shadowBudget=pipeShadowBudget;
  if(m_ahead){m_gpu->endStaticCacheLater();return false;}
  m_gpu->endStaticCache();
 }
 return true;
 };
 tracePhase("services");
 // The bake as numbered units in the order it draws them. A map built ahead stops once its slice is spent and
 // takes up at that unit on a later frame; a map in sight bakes every unit left at once.
 int resumeUnit=0,stopUnit=-1,bakedUnits=0,unitNow=-1,cellsDone=0;
 // While changing detail keep the last complete mesh visible until its replacement
 // has finished sorting. Never defer a first sight, live edit or the player's map.
 const int farSlot=FarChunkCaches*Game::MaxChunks+w.level();
 const int previousLod=m_farChunk?w.level():farSlot;
 // A far map coming over the horizon is in no hurry either: it is behind the haze, and nobody was looking at it a moment ago.
 const bool arriving=m_farChunk&&!m_environmentInspection&&m_gpuFrame&&!m_gpu->hasStaticMesh(farSlot);
 const bool swapping=m_gpuFrame&&!m_ahead&&level!=game.level()&&m_buildBudgetMs>0&&m_buildWarm==0&&
                     m_buildSpentMs>=0&&(arriving||m_gpu->hasStaticMesh(previousLod));
 auto standIn=[&]{
  m_gpu->drawCached(previousLod);
  if(m_farChunk)for(int c=0;c<9;++c)m_gpu->drawCached(FixtureCellCaches*Game::MaxChunks+w.level()*9+c);
 };
 const double slice=m_ahead?m_ahead->sliceMs:swapping?std::min(2.,m_buildBudgetMs-m_buildSpentMs):0.;
 cellLate=[&]{if(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-mainBakeStart).count()<slice)return false;stopUnit=unitNow;return true;};
 auto bakeUnit=[&](int unit){
  halfUnits=false;if(unit<resumeUnit||stopUnit>=0)return false;
  if((m_ahead||swapping)&&bakedUnits&&std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-mainBakeStart).count()>=slice){stopUnit=unit;return false;}
  // A crate or a barrel standing in for a tile brings its own model along; everything else in these two ranges is plain cells.
  const auto plain=[&]{if(unit>=102000&&unit<1000000)return true;if(unit<100010||unit>=100010+World::Width*World::Height)return false;const char tile=w.tile((unit-100010)%World::Width,(unit-100010)/World::Width);return tile!='C'&&tile!='B';};
  halfUnits=(m_ahead||swapping)&&plain();unitNow=unit;unitCell=0;resumeCell=unit==resumeUnit?cellsDone:0;
  ++bakedUnits;return true;};
 constexpr int TileUnits=100010,HorizonUnit=100900,DrapeUnit=101000,StructureUnits=102000,FixtureUnits=1000000,TailUnits=2000000;
 if(m_gpuFrame){
  std::uint64_t key=1469598103934665603ull;
  auto hash=[&](std::uint64_t value){key^=value;key*=1099511628211ull;};
  auto hashFloat=[&](float value){hash(std::bit_cast<std::uint32_t>(value));};   // was an llround each, forty thousand a frame
  // Reading every wall, desk and sign in the county to find that none of them moved was a third of a millisecond a frame.
  // What is known to change a map (its revision, its definition, its lamps) is asked every frame; the whole reading is done
  // every eighth, in case something moved without telling anyone. Pictures and inspections always read it all.
  std::uint64_t stamp=1469598103934665603ull;
  for(std::uint64_t v:{std::uint64_t(game.worldId()),std::uint64_t(game.staticRevision(w.level())),std::uint64_t(w.level())*2+m_farChunk,std::uint64_t(w.definitionIdentity().serial),
   std::uint64_t(m_faceCulling)|std::uint64_t(m_pixelLighting)<<1,std::uint64_t(fixedLightSourceKey),!m_pixelLighting&&probes?std::uint64_t(m_chunkProbes[size_t(level)].key):0,std::uint64_t(w.fixtures().size())<<32|w.structures().size(),game.renderSerial()}){stamp^=v;stamp*=1099511628211ull;}
  auto&read=m_mapKeys[size_t(level)][m_farChunk?1:0];
  if(!m_ahead&&!m_environmentInspection&&m_buildWarm==0&&read.stamp==stamp&&read.age<8+level%5){++read.age;key=read.key;}
  else{
  hash(std::uint64_t(game.worldId()));hash(game.staticRevision(w.level()));hash(std::uint64_t(w.level()));if(m_farChunk)hash(0xfa5c0de);
  // Which map, by its definition's serial, never the world's address: the builder's preview builds
  // one game after another, a new one can sit where the last one was with the same tiles and the same
  // edit count, and an address key then kept the old scene's fixtures in the picture, undeletable.
  // What the bake draws is in the key too: every fixture, structure, prop and sign.
  hash(w.definitionIdentity().serial);
  for(const auto& f:w.fixtures()){hash(std::uint64_t(f.model+1)|std::uint64_t(f.visible)<<32);for(float v:{f.position.x,f.position.y,f.base,f.width,f.depth,f.height,f.yaw})hashFloat(v);}
  // The breakable cache owns the changing bounds of a shattered pane.
  // The static draw and its clipping index already exclude its collision box.
  for(const auto& s:w.structures()){if(w.isBreakableStructure(int(&s-w.structures().data())))continue;hash(std::uint64_t(s.shape)|std::uint64_t(s.facing)<<8|std::uint64_t(s.material+1)<<16);for(float v:{s.x1,s.y1,s.x2,s.y2,s.bottom,s.top})hashFloat(v);}
  for(const auto& p:w.placements())if(p.first>=0){hash(std::uint64_t(p.first)<<20|std::uint64_t(p.mover+1));if(!p.moves())for(float v:{p.now.c,p.now.s,p.now.x,p.now.y,p.now.z})hashFloat(v);}
  for(const auto& s:w.structures())if(s.glass>=0||s.glaze!=Glaze::Clear)hash(std::uint64_t(s.glass+1)|std::uint64_t(s.glaze)<<32|1ull<<40);
  for(const auto& p:w.props()){hash(std::uint64_t(p.kind+1));for(float v:{p.position.x,p.position.y,p.base,p.height,p.yaw})hashFloat(v);}
  for(const auto& s:w.signs()){for(float v:{s.position.x,s.position.y,s.z,s.yaw,s.width,s.height})hashFloat(v);}
  // Revision: tile crates/barrels + authored props bake into the static VBO.
  hash(5);
  // Buried faces left out or drawn (setFaceCulling): a switch rebuilds the bake.
  hash(m_faceCulling?11:12);
  // Reusing a renderer across maps at the same address must not retain the
  // previous map's finishes, even when its tiles and lamps are identical.
  for(int surface:{w.wallSurface(),w.floorSurface(),w.ceilingSurface()})hash(std::uint64_t(surface+1));
  for(size_t i=0;i<w.structures().size();++i)if(!w.isBreakableStructure(int(i)))hash(std::uint64_t(w.structures()[i].material));
  // A repainted material bakes again when its paint changes.
  for(const auto& m:w.madeMaterials()){hash(std::uint64_t(m.slot)<<32|std::uint64_t(m.base));hash(m.pictureKey);hash(std::uint64_t(m.red2)<<24|std::uint64_t(m.green2)<<16|std::uint64_t(m.blue2)<<8|std::uint64_t(m.world|m.seamless<<1|m.stretch<<2));for(float v:{m.weather,m.dirt,m.wet,m.two})hashFloat(v);hash(std::uint64_t(m.red)<<16|std::uint64_t(m.green)<<8|std::uint64_t(m.blue));for(float v:{m.tint,m.brightness,m.contrast,m.shine,m.metal,m.glow,m.bumps,m.size})hashFloat(v);}
  // Material turns: a turned floor bakes again (no turn adds nothing, so older maps keep their keys).
  for(const auto& s:w.structures())if(s.turn!=0&&!w.isBreakableStructure(int(&s-w.structures().data())))hashFloat(s.turn);
  for(float turn:{w.wallTurn(),w.floorTurn(),w.ceilingTurn()})if(turn!=0)hashFloat(turn);
  if(w.skirting()>=0){hash(std::uint64_t(w.skirting()+1)<<8);hashFloat(w.skirtHeight());}
  for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;++x)hash(static_cast<unsigned char>(w.tile(x,y)));
  for(const auto&door:w.doors()){for(float value:{door.left,door.right,door.y,door.z})hashFloat(value);hash(std::uint64_t(door.alongY)|std::uint64_t(door.hingeRight)<<1);}
  // Authored lamp power may change independently of the map/session. Use exact
  // float bits so even a small power change refreshes emission and baked light.
  hash(fixedLightSourceKey);
  // A vertex-lit bake (no per-pixel lamps) carries the probes' fill in its vertices.
  if(!m_pixelLighting&&probes)hash(m_chunkProbes[size_t(level)].key);
  if(!m_ahead)read={stamp,key,0};
  }
  // A chunk's bake (its main cache, or its far LOD) waits for a frame with budget left, unless it is the player's own
  // map; meanwhile the other LOD's caches stand in, so it never blinks out. The other LOD goes once this one stands.
  if(swapping&&m_gpu->cacheFinishing(cacheSlot,key)){
   if(!m_gpu->pollStaticCache(cacheSlot)){standIn();return;}
  }
  if(swapping&&slice<=0&&!m_gpu->staticCacheCurrent(cacheSlot,key)){standIn();return;}
  if(m_ahead){
   m_ahead->key=key;
   if(m_gpu->cacheFinishing(cacheSlot,key)){m_gpu->pollStaticCache(cacheSlot);return;}
   if(m_gpu->staticCacheCurrent(cacheSlot,key)){
    geometryKey=key;m_ahead->done=fixedMounts()&&fixedPipes();return;
   }
  }
 if(!m_ahead&&!m_gpu->staticCacheCurrent(cacheSlot,key)&&!m_gpu->cachePending(cacheSlot,key)&&!m_gpu->cacheFinishing(cacheSlot,key)&&level!=game.level()&&m_buildBudgetMs>0&&m_buildSpentMs>=m_buildBudgetMs){
   if(m_farChunk){m_gpu->drawCached(w.level());for(int c=0;c<9;++c)m_gpu->drawCached(FixtureCellCaches*Game::MaxChunks+w.level()*9+c);}
   else m_gpu->drawCached(farSlot);
   return;}
  mainBakeStart=std::chrono::steady_clock::now();
  if(auto stage=m_stages.find(cacheSlot);stage!=m_stages.end()){if(stage->second.first==key&&m_gpu->cachePending(cacheSlot,key)){resumeUnit=stage->second.second;if(const auto cells=m_stageCells.find(cacheSlot);cells!=m_stageCells.end())cellsDone=cells->second;}m_stages.erase(stage);}
  m_stageCells.erase(cacheSlot);
  buildStaticGeometry=m_gpu->beginStaticCache(cacheSlot,key);
  geometryKey=key;
 }
 m_staticGeometryBuild=m_gpuFrame&&buildStaticGeometry;
 if(m_staticGeometryBuild&&!m_ahead&&!resumeUnit)++m_staticGeometryBuilds;
 // Static lighting is baked once per chunk. A frame-sized ray budget leaves
 // later surfaces at ambient only, producing flat walls and missing shadows.
 if(m_staticGeometryBuild)shadowBudget=400000;
 // An inspection frame (clean shots) is drawn once: the CPU rasteriser lights all of it.
 if(!m_gpuFrame&&m_environmentInspection)shadowBudget=400000;
 // Surface sets (World.h): the map's own wall, floor and ceiling finish, or
 // null for the legacy choice. Finishes are laid in world metres, u along the
 // face and v down world z (or along y on flats), so they run on unbroken
 // across tiles, risers, steps and door fills.
 const SurfaceSet* wallFinish=surfaceSet(w.wallSurface());const SurfaceSet* floorFinish=surfaceSet(w.floorSurface());const SurfaceSet* ceilingFinish=surfaceSet(w.ceilingSurface());
 auto finishQuad=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light,Vec2 repeat){
  const bool alongX=std::fabs(b.x-a.x)>=std::fabs(b.y-a.y),flat=std::fabs(d.z-a.z)<.001f;
  const float u0=alongX?a.x:a.y,u1=alongX?b.x:b.y,v0=flat?(alongX?a.y:a.x):a.z,v1=flat?(alongX?d.y:d.x):d.z,sign=u1<u0?-1.f:1.f;
  quad(a,b,c,d,t,light,{std::fabs(u1-u0)/repeat.x,(v1-v0)/repeat.y},{sign*u0/repeat.x,-v1/repeat.y});
 };

 // Material 25: molten metal, a bright emissive pour under the Foundry's converters.
 static const Texture molten=[](){constexpr int N=64;Texture t{N,N,std::vector<std::uint32_t>(N*N)};t.emission.resize(N*N);
  // Smooth, tileable flow bands with darker cooling crust islands.
  for(int i=0;i<N*N;++i){float u=float(i%N)/N*kPi*2,v=float(i/N)/N*kPi*2;
   float flow=.5f+.25f*std::sin(u*2+std::sin(v*3)*1.2f)+.25f*std::sin(v*2-std::cos(u*3)*.9f);
   float crust=std::clamp((flow-.72f)*4.f,0.f,1.f),heat=1.f-crust*.85f;
   t.pixels[size_t(i)]=0xff000000u|(unsigned(110+145*heat)<<16)|(unsigned(30+70*heat)<<8)|unsigned(10*heat);
   t.emission[size_t(i)]=0xff000000u|(unsigned(255*heat)<<16)|(unsigned(120*heat*heat)<<8)|unsigned(20*heat*heat);}
  return t;}();
 // Materials 26-29, 31-51 are the pack finishes; 3, the wall finish, follows the map's wall surface.
 auto plainTexture=[&](const Structure& s)->const Texture&{
  if(const Texture* finish=s.material==3&&wallFinish?wallFinish->wall:finishMaterial(s.material))return *finish;
  return s.material==ChainLinkMaterial?m_chainLink:s.material==25?molten:s.material==24?m_officeTile:s.material==23?m_securityCarpet:s.material==22?m_dropCeiling:s.material==21?m_officeWall:s.material==20?m_paleSteel:s.material==19?m_redSteel:s.material==18?m_yellowSteel:s.material==17?m_glassTexture:s.material==16?m_blood:s.material==15?m_concrete:s.material==14?m_routePaint:s.material==13?m_hazard:s.material==12?m_framePaint:s.material==11?m_pressureMetal:s.material==10?m_crateTexture:s.material==9?cabWindow:s.material==8?iron:s.material==7?m_bulkhead:s.material==2?m_panelSteel:s.material==3||(w.hasLift()&&s.top-s.bottom>1.5f)?m_pressureWall:w.hasLift()?m_bulkhead:m_floor;};
 // glass=: the same sheet with a colour in it. Church windows, warning lamps, and the one bottle-green pane every works has.
 static std::map<std::pair<const Texture*,int>,Texture> stained;
 auto stain=[&](const Texture& sheet,int colour)->const Texture&{if(colour<0)return sheet;const auto [found,fresh]=stained.try_emplace({&sheet,colour});if(!fresh)return found->second;Texture& t=found->second;t=sheet;
  // (Glass is nearly black where it is clean, so what the sheet has to say is only how much more or less there is here than elsewhere.)
  const auto light=[](std::uint32_t p){return ((p>>16)&255)*.2126f+((p>>8)&255)*.7152f+(p&255)*.0722f;};float usual=0;for(const auto p:sheet.pixels)usual+=light(p);usual=std::max(4.f,usual/float(std::max<size_t>(1,sheet.pixels.size())));
  const auto dye=[&](std::vector<std::uint32_t>& texels){for(auto& p:texels){const float lit=std::clamp(.82f+.18f*light(p)/usual,.8f,1.25f);std::uint32_t out=std::uint32_t(std::clamp(int((p>>24)*.35f)+118,0,215))<<24;for(int c=0;c<3;++c)out|=std::uint32_t(std::clamp(float((colour>>(c*8))&255)*lit,0.f,255.f))<<(c*8);p=out;}};
  dye(t.pixels);for(auto& mip:t.mips)dye(mip);t.transparent=true;return t;};
 auto structureTexture=[&](const Structure& s)->const Texture&{
  if(s.material==17&&leaded::patterned(s.glaze))return leadedGlass(s.glaze,s.glass);
  if(s.glass>=0)return stain(plainTexture(s),s.glass);
  if(madeMaterialSlot(s.material))for(const auto& made:w.madeMaterials())if(made.slot==s.material){Structure like=s;like.material=made.base;return madeTexture(made,plainTexture(like));}
  return plainTexture(s);};
 // SURFACE skirting=: the board along the foot of a wall from a to b (seen from the room, as the wall is), 18 mm proud with a
 // sloped top. openA, openB: that end shows (an outside corner, a doorway), so it gets a cap.
 const Texture* skirt=nullptr;Vec2 skirtRepeat{2,2};
 if(w.skirting()>=0){Structure like{};like.material=w.skirting();skirt=&structureTexture(like);
  // The old materials never say how big their tile is. Divide by that and you get a wall trimmed in NaN.
  if(const Vec2 own=finishRepeat(*skirt);own.x>0&&own.y>0)skirtRepeat=own;}
 auto skirtRun=[&](Point3 a,Point3 b,bool openA,bool openB){
  const float run=std::hypot(b.x-a.x,b.y-a.y);if(run<.02f)return;
  const Point3 along{(b.x-a.x)/run,(b.y-a.y)/run,0},out{-along.y,along.x,0};constexpr float Proud=.018f,Slope=.014f;
  const Point3 up{0,0,w.skirtHeight()},lip{0,0,w.skirtHeight()-Slope};
  if(openA)a=a-along*Proud;if(openB)b=b+along*Proud;
  const Point3 fa=a+out*Proud,fb=b+out*Proud;
  finishQuad(fa,fb,fb+lip,fa+lip,*skirt,1.f,skirtRepeat);
  finishQuad(fa+lip,fb+lip,b+out*.003f+up,a+out*.003f+up,*skirt,1.05f,skirtRepeat);
  if(openA)finishQuad(a,fa,fa+lip,a+lip,*skirt,1.f,skirtRepeat);
  if(openB)finishQuad(fb,b,b+lip,fb+lip,*skirt,1.f,skirtRepeat);
 };
 tracePhase("keys");
 auto drawShape=[&](const Structure& s,const Texture& texture){
  if(hidden({s.x1,s.y1,s.bottom},{s.x2,s.y2,s.top}))return;
  const int f=s.facing&3;const Vec2 forward=f==0?Vec2{0,1}:f==1?Vec2{1,0}:f==2?Vec2{0,-1}:Vec2{-1,0},side{forward.y,-forward.x};
  const float cx=(s.x1+s.x2)*.5f,cy=(s.y1+s.y2)*.5f,hw=(f%2?s.y2-s.y1:s.x2-s.x1)*.5f,hd=(f%2?s.x2-s.x1:s.y2-s.y1)*.5f,z0=s.bottom,z1=s.top,h=z1-z0;
  auto P=[&](float u,float v,float z){return Point3{cx+side.x*u+forward.x*v,cy+side.y*u+forward.y*v,z};};
  Vec2 repeat=finishRepeat(texture);if(repeat.x<=0)repeat={2,2};
  auto length=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  // The solid shapes' faces are cut where they reach into other solids; a breach's broken
  // pieces keep every face.
  const bool solidShape=s.shape<ShapeLip||cull::newShape(s.shape);
  auto planarUV=[&](Point3 n,Point3 at)->MeshVertex{const auto o=w.definition().origin;const Point3 p=texture.mapping?Point3{at.x+o.x,at.y+o.y,at.z}:at;
    if(texture.mapping&2){ // measured along the face itself, so a slope or a dome does not smear it
     const float ln=std::max(1e-6f,length(n));const Point3 face{n.x/ln,n.y/ln,n.z/ln};Point3 u=std::fabs(face.z)>.98f?Point3{1,0,0}:Point3{-face.y,face.x,0};const float lu=std::max(1e-6f,length(u));u={u.x/lu,u.y/lu,u.z/lu};const Point3 v=cross3(face,u);
     return {at,(p.x*u.x+p.y*u.y+p.z*u.z)/repeat.x,-(p.x*v.x+p.y*v.y+p.z*v.z)/repeat.y};}
    const MeshVertex flat=[&]()->MeshVertex{if(std::fabs(n.z)>=std::max(std::fabs(n.x),std::fabs(n.y)))return {at,p.x/repeat.x,p.y/repeat.y};
     return std::fabs(n.x)>std::fabs(n.y)?MeshVertex{at,p.y/repeat.x,-p.z/repeat.y}:MeshVertex{at,p.x/repeat.x,-p.z/repeat.y};}();
    return flat;};
  auto planar=[&](Point3 a,Point3 b,Point3 c){const Point3 n=cross3(b-a,c-a);
   MeshVertex va=planarUV(n,a),vb=planarUV(n,b),vc=planarUV(n,c);
   // Small numbers again: take the same whole number of tiles off all three corners.
   if(texture.mapping){const float du=std::floor(va.u),dv=std::floor(va.v);va.u-=du;vb.u-=du;vc.u-=du;va.v-=dv;vb.v-=dv;vc.v-=dv;}
   if(solidShape)archTri(va,vb,vc,texture,1.f);else tri(va,vb,vc,texture,1.f);};
  auto quadPlanar=[&](Point3 a,Point3 b,Point3 c,Point3 d){planar(a,b,c);planar(a,c,d);};
  auto rect=[&](Point3 a,Point3 b,Point3 c,Point3 d){if(texture.mapping){quadPlanar(a,b,c,d);return;}if(solidShape)quad(a,b,c,d,texture,1.f,{length(b-a)/repeat.x,length(d-a)/repeat.y});else emitQuad(a,b,c,d,texture,1.f,{length(b-a)/repeat.x,length(d-a)/repeat.y});};
  auto axisBox=[&](float u0,float u1,float v0,float v1,float bottom,float top){const auto a=P(u0,v0,bottom),b=P(u1,v1,top);
   box({std::min(a.x,b.x),std::min(a.y,b.y),bottom},{std::max(a.x,b.x),std::max(a.y,b.y),top},texture,1.05f);};
  constexpr int segments=12;
  if(s.shape==ShapeRamp){
   rect(P(-hw,-hd,z0),P(hw,-hd,z0),P(hw,hd,z1),P(-hw,hd,z1));
   rect(P(hw,hd,z0),P(-hw,hd,z0),P(-hw,hd,z1),P(hw,hd,z1));
   rect(P(-hw,hd,z0),P(hw,hd,z0),P(hw,-hd,z0),P(-hw,-hd,z0));
   planar(P(hw,-hd,z0),P(hw,hd,z0),P(hw,hd,z1));planar(P(-hw,-hd,z0),P(-hw,hd,z1),P(-hw,hd,z0));
  }else if(s.shape==ShapeColumn)cylinder({cx,cy,z0},{cx,cy,z1},std::min(hw,hd),texture);
  else if(s.shape==ShapeArch){
   const auto arch=archOpening(hw*2,h);
   axisBox(-hw,-arch.half,-hd,hd,z0,z1);axisBox(arch.half,hw,-hd,hd,z0,z1);
   rect(P(-arch.half,-hd,z1),P(arch.half,-hd,z1),P(arch.half,hd,z1),P(-arch.half,hd,z1));
   for(int k=0;k<segments;++k){
    const float a0=kPi*(1-float(k)/segments),a1=kPi*(1-float(k+1)/segments);
    const float u0=arch.half*std::cos(a0),u1=arch.half*std::cos(a1),i0=z0+arch.spring+arch.half*std::sin(a0),i1=z0+arch.spring+arch.half*std::sin(a1);
    quadPlanar(P(u1,hd,i1),P(u0,hd,i0),P(u0,hd,z1),P(u1,hd,z1));
    quadPlanar(P(u0,-hd,i0),P(u1,-hd,i1),P(u1,-hd,z1),P(u0,-hd,z1));
    rect(P(u0,hd,i0),P(u1,hd,i1),P(u1,-hd,i1),P(u0,-hd,i0));
   }
  }else if(s.shape==ShapeVault){
   const float iw=hw-VaultShell,ih=h-VaultShell;
   for(int k=0;k<segments;++k){
    const float a0=kPi*(1-float(k)/segments),a1=kPi*(1-float(k+1)/segments);
    const float o0=hw*std::cos(a0),o1=hw*std::cos(a1),p0=z0+h*std::sin(a0),p1=z0+h*std::sin(a1);
    const float u0=iw*std::cos(a0),u1=iw*std::cos(a1),q0=z0+ih*std::sin(a0),q1=z0+ih*std::sin(a1);
    rect(P(o0,-hd,p0),P(o1,-hd,p1),P(o1,hd,p1),P(o0,hd,p0));
    rect(P(u0,hd,q0),P(u1,hd,q1),P(u1,-hd,q1),P(u0,-hd,q0));
    quadPlanar(P(u1,hd,q1),P(u0,hd,q0),P(o0,hd,p0),P(o1,hd,p1));
    quadPlanar(P(u0,-hd,q0),P(u1,-hd,q1),P(o1,-hd,p1),P(o0,-hd,p0));
   }
  }else if(s.shape==ShapeDome){
   constexpr int rings=6,sectors=16;const float around=(hw+hd)*.5f;
   auto at=[&](int ring,int sector)->MeshVertex{const float e=kPi*.5f*ring/rings,a=kTwoPi*sector/sectors;
    return {P(hw*std::cos(e)*std::cos(a),hd*std::cos(e)*std::sin(a),z0+h*std::sin(e)),a*around/repeat.x,-h*std::sin(e)/repeat.y};};
   for(int j=0;j<rings;++j)for(int k=0;k<sectors;++k){
    const auto a=at(j,k),b=at(j,k+1),c=at(j+1,k+1),d=at(j+1,k);
    archTri(a,b,c,texture,1.f);if(j+1<rings)archTri(a,c,d,texture,1.f);}
  }else if(s.shape==ShapeStrut){
   const float t=strutSection(hw*2,h);
   rect(P(-hw,-hd,z0+t),P(hw,-hd,z0+t),P(hw,hd,z1),P(-hw,hd,z1));
   rect(P(-hw,hd,z1-t),P(hw,hd,z1-t),P(hw,-hd,z0),P(-hw,-hd,z0));
   rect(P(hw,-hd,z0),P(hw,hd,z1-t),P(hw,hd,z1),P(hw,-hd,z0+t));
   rect(P(-hw,hd,z1-t),P(-hw,-hd,z0),P(-hw,-hd,z0+t),P(-hw,hd,z1));
   rect(P(hw,hd,z1-t),P(-hw,hd,z1-t),P(-hw,hd,z1),P(hw,hd,z1));
   rect(P(-hw,-hd,z0),P(hw,-hd,z0),P(hw,-hd,z0+t),P(-hw,-hd,z0+t));
  }else if(s.shape==ShapeRoundel){
   const auto ring=roundelOpening(hw*2,h);const float r=ring.radius,c=z0+ring.centre;
   axisBox(-hw,-r,-hd,hd,z0,z1);axisBox(r,hw,-hd,hd,z0,z1);
   rect(P(-r,-hd,z1),P(r,-hd,z1),P(r,hd,z1),P(-r,hd,z1));
   rect(P(-r,hd,z0),P(r,hd,z0),P(r,-hd,z0),P(-r,-hd,z0));
   for(int k=0;k<segments;++k){
    const float a0=kPi*(1-float(k)/segments),a1=kPi*(1-float(k+1)/segments);
    const float u0=r*std::cos(a0),u1=r*std::cos(a1),up0=c+r*std::sin(a0),up1=c+r*std::sin(a1),dn0=c-r*std::sin(a0),dn1=c-r*std::sin(a1);
    quadPlanar(P(u1,hd,up1),P(u0,hd,up0),P(u0,hd,z1),P(u1,hd,z1));
    quadPlanar(P(u0,-hd,up0),P(u1,-hd,up1),P(u1,-hd,z1),P(u0,-hd,z1));
    quadPlanar(P(u0,hd,dn0),P(u1,hd,dn1),P(u1,hd,z0),P(u0,hd,z0));
    quadPlanar(P(u1,-hd,dn1),P(u0,-hd,dn0),P(u0,-hd,z0),P(u1,-hd,z0));
    rect(P(u0,hd,up0),P(u1,hd,up1),P(u1,-hd,up1),P(u0,-hd,up0));
    rect(P(u0,-hd,dn0),P(u1,-hd,dn1),P(u1,hd,dn1),P(u0,hd,dn0));
   }
  }else if(cull::newShape(s.shape)){
   // The new PRIM shapes (ShapeCulling.h): their faces, mapped round or projected flat.
   std::vector<cull::ShapePiece> pieces;cull::shapePieces(s,pieces,true);
   for(const auto& piece:pieces)for(const auto& f:piece.faces){if(f.v.size()<3)continue;cull::Polygon face;
    if(f.mapped)for(const auto& v:f.v)face.push_back({v.p,v.u/repeat.x,v.v/repeat.y});
    else{Point3 n{};for(size_t i=0;i<f.v.size();++i){const auto A=f.v[i].p,B=f.v[(i+1)%f.v.size()].p;n.x+=(A.y-B.y)*(A.z+B.z);n.y+=(A.z-B.z)*(A.x+B.x);n.z+=(A.x-B.x)*(A.y+B.y);}
     for(const auto& v:f.v){const auto m=planarUV(n,v.p);face.push_back({v.p,m.u,m.v});}}
    shapeFace(face,texture);}
  }else if(s.shape==ShapeLip||s.shape==ShapeFoot){
   // A breach's broken lip (its lower edge sloping) or foot (its upper edge sloping), skew from u -hw to u +hw.
   const bool lip=s.shape==ShapeLip;
   const float b0=z0,b1=lip?z0+s.skew:z0,t0=z1,t1=lip?z1:z1+s.skew;
   auto both=[&](Point3 a,Point3 b,Point3 c,Point3 d){quadPlanar(a,b,c,d);quadPlanar(a,d,c,b);};
   both(P(-hw,-hd,b0),P(hw,-hd,b1),P(hw,-hd,t1),P(-hw,-hd,t0));
   both(P(-hw,hd,b0),P(hw,hd,b1),P(hw,hd,t1),P(-hw,hd,t0));
   both(P(-hw,-hd,b0),P(-hw,hd,b0),P(hw,hd,b1),P(hw,-hd,b1));
   both(P(-hw,-hd,t0),P(-hw,hd,t0),P(hw,hd,t1),P(hw,-hd,t1));
   both(P(-hw,-hd,b0),P(-hw,hd,b0),P(-hw,hd,t0),P(-hw,-hd,t0));
   both(P(hw,-hd,b1),P(hw,hd,b1),P(hw,hd,t1),P(hw,-hd,t1));
  }else if(s.shape==ShapeShard){
   // A broken chunk: each corner of its box pulled in toward the middle by its own amount, so every face
   // leans its own way (the same chunk every time: the amounts hash from where it is).
   const std::uint32_t seed=std::uint32_t(std::lround(s.x1*997))*73856093u^std::uint32_t(std::lround(s.y1*991))*19349663u^std::uint32_t(std::lround(s.bottom*983))*83492791u;
   const float zm=(z0+z1)*.5f;Point3 c[8];
   for(int k=0;k<8;++k){const float u=(k&1?hw:-hw)*(1-.6f*glass::hashUnit(seed,std::uint32_t(k),1)),v=(k&2?hd:-hd)*(1-.6f*glass::hashUnit(seed,std::uint32_t(k),2));
    const float z=zm+((k&4?z1:z0)-zm)*(1-.5f*glass::hashUnit(seed,std::uint32_t(k),3));c[k]=P(u,v,z);}
   static constexpr int faces[6][4]={{0,2,3,1},{4,5,7,6},{0,1,5,4},{2,6,7,3},{0,4,6,2},{1,3,7,5}};
   for(const auto& q:faces){planar(c[q[0]],c[q[1]],c[q[2]]);planar(c[q[0]],c[q[2]],c[q[3]]);planar(c[q[0]],c[q[2]],c[q[1]]);planar(c[q[0]],c[q[3]],c[q[2]]);}
  }else if(s.shape==ShapeRod){
   // A rod on the slant: from the foot of the box at v -hd to its head at v +hd, its section the box's width.
   const float r=std::min(hw,.012f);const Point3 a=P(0,-hd+r,z0),e=P(0,hd-r,z1);const Point3 run=e-a;const float len=length(run);
   if(len>1e-4f){const Point3 dir=run*(1.f/len),sideV=P(1,0,0)-P(0,0,0),up=cross3(dir,sideV);
    const Point3 o[4]={sideV*r+up*r,sideV*r-up*r,sideV*-r-up*r,sideV*-r+up*r};
    for(int k=0;k<4;++k){const Point3 p0=a+o[k],p1=a+o[(k+1)%4],q1=e+o[(k+1)%4],q0=e+o[k];planar(p0,p1,q1);planar(p0,q1,q0);planar(p0,q1,p1);planar(p0,q0,q1);}}
  }
 };
 // The same board round a wall built of boxes: those in the wall finish, the office wall's, and a storey's own. A side gets it
 // only where a room stands against it, a quarter of a metre at a time, so it stops at whatever the wall runs into.
 auto skirtBox=[&](const Structure& s){
  if(!skirt||s.rail||s.shape!=ShapeBox||s.top-s.bottom<1.2f||!(s.material==3||s.material==21||s.layerSurface==1)||w.hasTerrain())return;
  const Point3 c[4]={{s.x1,s.y1,s.bottom},{s.x1,s.y2,s.bottom},{s.x2,s.y2,s.bottom},{s.x2,s.y1,s.bottom}};
  for(int side=0;side<4;++side){const Point3 a=c[side],b=c[(side+1)%4];const float run=std::hypot(b.x-a.x,b.y-a.y);if(run<.3f)continue;
   const Point3 along{(b.x-a.x)/run,(b.y-a.y)/run,0},out{-along.y,along.x,0};const int steps=std::max(1,int(std::ceil(run/.25f)));
   auto room=[&](int i){const Point3 p=a+along*(run*(float(i)+.5f)/float(steps))+out*.06f;if(p.x<0||p.y<0||p.x>=World::Width||p.y>=World::Height||w.tile(int(p.x),int(p.y))=='#')return false;
    if(!s.layerSurface&&std::fabs(w.floorHeight(p.x,p.y)-s.bottom)>.07f)return false;
    for(const auto& o:w.structures())if(&o!=&s&&o.solid&&!o.rail&&p.x>o.x1&&p.x<o.x2&&p.y>o.y1&&p.y<o.y2&&s.bottom+.1f>o.bottom&&s.bottom+.1f<o.top)return false;
    return true;};
   for(int i=0;i<steps;){if(!room(i)){++i;continue;}int j=i;while(j<steps&&room(j))++j;
    skirtRun(a+along*(run*float(i)/float(steps)),a+along*(run*float(j)/float(steps)),i==0,j==steps);i=j;}}
 };
 // One STRUCT or PRIM solid, wherever `turnedBy` has it: the bake draws the still ones, SceneMachinery.inc the ones on a MOVER.
 auto drawStructure=[&](const Structure& s){
  // Its material's turn (STRUCT/PRIM turn=, a tread's or deck's); a storey's own floor or wall
  // finish turns with the map's surface set too.
  setTurn(s.turn+(s.layerSurface==1?w.wallTurn():s.layerSurface?w.floorTurn():0.f));
  if(s.x2<=s.x1||s.y2<=s.y1||s.top<=s.bottom)return;
  if(s.drape&&w.hasTerrain())return; // drawn over the land above
  if(w.isBreakableStructure(int(&s-w.structures().data())))return;
  if(!m_staticGeometryBuild&&s.top<dormantFloor)return;
  if(s.material==6)return; // Collision only: supplied cabinet mesh is drawn below.
  if(s.material==CollisionProxyMaterial)return;
  if(s.material==LightShaftMaterial)return; // drawn every frame with the air (drawLightShafts)
  // Leaded glass is two things in one place, and the lead goes in front.
  if(s.material==17&&leaded::patterned(s.glaze)){if(s.shape!=ShapeBox)drawShape(s,leadOf(s.glaze));else box({s.x1-.002f,s.y1-.002f,s.bottom},{s.x2+.002f,s.y2+.002f,s.top},leadOf(s.glaze),1.05f);}
  if(s.shape!=ShapeBox){drawShape(s,structureTexture(s));return;}
  if(!sphereVisible({(s.x1+s.x2)*.5f,(s.y1+s.y2)*.5f,(s.bottom+s.top)*.5f},std::max({s.x2-s.x1,s.y2-s.y1,s.top-s.bottom})))return;
  skirtBox(s);
  if(s.layerSurface){
   const auto* finish=s.layerSurface==1?wallFinish:floorFinish;
   const auto& tex=finish?(s.layerSurface==1?*finish->wall:*finish->floor):(s.layerSurface==1?m_pressureWall:m_concrete);
   auto repeat=finish?(s.layerSurface==1?finish->wallRepeat:Vec2{finish->floorRepeat,finish->floorRepeat}):Vec2{2,2};
   const float x=s.x1,y=s.y1,X=s.x2,Y=s.y2,b=s.bottom,t=s.top;
   // Native layer geometry uses the same metre-based surface mapping as the
   // ground floor. Resizing changes repeat count, never texel density.
   auto face=[&](Point3 a,Point3 b,Point3 c,Point3 d){
    if(s.layerSurface==1&&tex.band>0&&tex.above&&std::abs(c.z-a.z)>.001f){
      float bandTop=std::min(c.z,a.z+tex.band),height=(bandTop-a.z)/tex.band;
      Point3 C=c,D=d;C.z=D.z=bandTop;
      float run=std::hypot(b.x-a.x,b.y-a.y),offset=std::abs(b.x-a.x)>=std::abs(b.y-a.y)?a.x:a.y;
      quad(a,b,C,D,tex,1.f,{run/repeat.x,height},{offset/repeat.x,1-height});
      if(c.z>bandTop){a.z=b.z=bandTop;finishQuad(a,b,c,d,*tex.above,1.f,finishRepeat(*tex.above));}
    }else finishQuad(a,b,c,d,tex.band>0&&tex.above?*tex.above:tex,1.f,repeat);
   };
   face({x,y,b},{X,y,b},{X,y,t},{x,y,t});face({X,Y,b},{x,Y,b},{x,Y,t},{X,Y,t});
   face({x,Y,b},{x,y,b},{x,y,t},{x,Y,t});face({X,y,b},{X,Y,b},{X,Y,t},{X,y,t});
   face({x,y,t},{X,y,t},{X,Y,t},{x,Y,t});face({x,Y,b},{X,Y,b},{X,y,b},{x,y,b});return;
  }  if(s.material==1){
   // Faceted containment jacket, with consistent metre-scale panels, centred
   // on its structure (radius 1.16 x the half-width: 1.74 m for a 3 m bay).
   const float cx=(s.x1+s.x2)*.5f,cy=(s.y1+s.y2)*.5f,r=(s.x2-s.x1)*.58f,base=s.bottom;
   for(int side=0;side<12;++side){float a=side*kPi/6,b=(side+1)*kPi/6;float ax=cx+r*std::cos(a),ay=cy+r*std::sin(a),bx=cx+r*std::cos(b),by=cy+r*std::sin(b);
    quad({ax,ay,s.bottom},{bx,by,s.bottom},{bx,by,s.top},{ax,ay,s.top},m_bulkhead,1.f,{.9f,5.6f});
    for(float z:{base+.4f,base+2.5f,base+5.f}){float R=r+.08f,A=cx+R*std::cos(a),B=cy+R*std::sin(a),C=cx+R*std::cos(b),D=cy+R*std::sin(b);quad({A,B,z},{C,D,z},{C,D,z+.16f},{A,B,z+.16f},m_pressureMetal,1.1f,{.94f,.16f});}
    tri({{cx,cy,s.top},.5f,.5f},{{ax,ay,s.top},0,0},{{bx,by,s.top},1,0},m_metal,1.f);
   }
   // Containment vessel spans both reactor maps. Luminous coolant channels
   // and heavy external bands make it readable from below and the balcony.
   const float face=cy-r*1.035f;
   for(float x:{cx-.45f,cx+.3f})for(float z:{base+.6f,base+1.6f,base+3.1f,base+4.1f})box({x,face,z},{x+.06f,face+.08f,z+.65f},blue,1.2f);
   quad({cx+.4f,face-.03f,base+3.3f},{cx-.4f,face-.03f,base+3.3f},{cx-.4f,face-.03f,base+4.1f},{cx+.4f,face-.03f,base+4.1f},m_chemicalSign,1.1f);
  }
  else if(s.material==4){
   // Every tread uses the same concrete body and one inset anti-slip plate.
   box({s.x1,s.y1,s.bottom},{s.x2,s.y2,s.top},m_concrete,1.05f);
   quad({s.x1+.08f,s.y1+.035f,s.top+.003f},{s.x2-.08f,s.y1+.035f,s.top+.003f},{s.x2-.08f,s.y2-.035f,s.top+.003f},{s.x1+.08f,s.y2-.035f,s.top+.003f},m_pressureMetal,1.05f,{s.x2-s.x1-.16f,s.y2-s.y1-.07f});
  }
  else if(!s.rail)box({s.x1,s.y1,s.bottom},{s.x2,s.y2,s.top},structureTexture(s),1.05f);
  else{if(s.top-s.bottom>1.5f){
    if(w.hasLift()){
     // A safety cage must not become an opaque wall around every cab window.
     box({s.x1,s.y1,s.bottom},{s.x2,s.y2,s.bottom+.16f},m_panelMetal,.8f);
     box({s.x1,s.y1,s.bottom+.92f},{s.x2,s.y2,s.bottom+.96f},m_metal,.9f);
     float run=std::max(s.x2-s.x1,s.y2-s.y1);int bars=std::max(1,int(run/.4f));
     for(int i=1;i<=bars;++i){float t=float(i)/(bars+1),x=s.x1+(s.x2-s.x1)*t,y=s.y1+(s.y2-s.y1)*t;
      box({x-.012f,y-.012f,s.bottom+.16f},{x+.012f,y+.012f,s.top-.07f},m_metal,.85f);}
    }else box({s.x1+.012f,s.y1+.012f,s.bottom+.012f},{s.x2-.012f,s.y2-.012f,s.top-.08f},m_floor,.8f);
   }
   // A named railing or stringer finish (LAYER railing=, STAIR stringer=) dresses the cap and posts.
   const Texture& railTex=s.finishedRail?structureTexture(s):m_panelMetal;
   box({s.x1,s.y1,s.top-.07f},{s.x2,s.y2,s.top},railTex,.95f);
   box({s.x1,s.y1,s.bottom},{s.x1+.055f,s.y1+.055f,s.top-.07f},railTex,.9f);
   box({s.x2-.055f,s.y2-.055f,s.bottom},{s.x2,s.y2,s.top-.07f},railTex,.9f);}
 };
 if(buildStaticGeometry){ // Outdoor chunks carry an explicit low-poly mesh generated from the same
 // height field used by collision. This replaces the old flat half-metre floor
 // patches while leaving authored ruins, machinery and props on top.
 // Painterly Horizon LOD, grass into ground: count ground plants per metre so
 // the terrain under a dense patch carries its colour and shade. Near, the
 // real plants stand on it; far, where they fade out, the patch still reads.
 std::vector<std::uint8_t> plantCover;
 if(w.hasTerrain()&&s_impostors){plantCover.assign(size_t(World::Width)*World::Height,0);
  for(const auto&fixture:w.fixtures())if(fixture.visible&&fixture.height<1.4f&&fixture.model>=FirstLibraryModel&&impostorFor(fixture.model))
   for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){int cx=int(fixture.position.x)+dx,cy=int(fixture.position.y)+dy;
    if(cx>=0&&cy>=0&&cx<World::Width&&cy<World::Height){auto&c=plantCover[size_t(cy*World::Width+cx)];c=std::uint8_t(std::min(255,c+(dx||dy?1:2)));}}}
 std::vector<TerrainTriangle> distant;
 if(w.hasTerrain()&&m_farChunk){
  const auto origin=w.definition().origin;
  distant=detail::distantGround(w.terrain(),[&](int x,int y){
   return std::pair{w.groundKind(x+origin.x,y+origin.y),plantCover.empty()?0:int(plantCover[y*World::Width+x])};
  });
 }
 const auto& terrainFaces=distant.empty()?w.terrain():distant;
 knowsUp=w.outdoors();
 if(w.hasTerrain())for(size_t faceIndex=0;faceIndex<terrainFaces.size();++faceIndex){
  if(faceIndex%64==0&&!bakeUnit(int(faceIndex/64))) {faceIndex+=63;continue;}
  const auto& face=terrainFaces[faceIndex];
  MeshVertex a{{face.a.x,face.a.y,face.a.z},0,0};
  MeshVertex b{{face.b.x,face.b.y,face.b.z},0,0};
  MeshVertex c{{face.c.x,face.c.y,face.c.z},0,0};
  // Project texture coordinates on the triangle's dominant plane. The first
  // Surface Nets pass used XY UVs for everything, so near-vertical cliff faces
  // collapsed to a line in texture space and produced the long streaks seen in
  // Ashfall. World-aligned planar UVs keep one texel scale on floors and cliffs.
  Point3 n=cross3(b.p-a.p,c.p-a.p);float ax=std::fabs(n.x),ay=std::fabs(n.y),az=std::fabs(n.z);
  // Exposed slopes use rock; flatter deposits use the purchased dirt material.
  // Terrain never inherits industrial wall panels or metal floor grating.
  bool rocky=face.material==TerrainRock||az<std::max(ax,ay)*1.35f;
  float groundShade=1.f;
  const Texture*terrainMaterial=&(w.coast()?(rocky?m_coastRock:m_coastSand):(rocky?m_terrainRock:m_terrainDirt));
  // Painted zone ground: the authored cover kind under the triangle's centre.
  // Steep faces stay rock; the cover changes per triangle, PSX-style.
  {
   static const char* const groundNames[GroundKinds]={"ground_shortgrass","ground_leafygrass","ground_clover","ground_wild","ground_dry","ground_litter","ground_gravel","ground_mud"};
   const auto origin=w.definition().origin;
   // Painted ground carries over small banks; only real rock (deep relief or
   // high bluffs) shows stone, so one-metre steps read as grassy slopes.
   int kind=face.material==TerrainCave?-1:(az>=std::max(ax,ay)*1.35f||face.material!=TerrainRock)?w.groundKind((a.p.x+b.p.x+c.p.x)/3+origin.x,(a.p.y+b.p.y+c.p.y)/3+origin.y):-1;
   int cover=0;
   if(kind>=0&&kind<=GroundWild&&!plantCover.empty()){int cx=int((a.p.x+b.p.x+c.p.x)/3),cy=int((a.p.y+b.p.y+c.p.y)/3);
    if(cx>=0&&cy>=0&&cx<World::Width&&cy<World::Height)cover=plantCover[size_t(cy*World::Width+cx)];
    if(cover>=4)kind=GroundLeafyGrass;}
   if(kind>=0){if(const auto* found=findFacilityTexture(groundNames[kind]))terrainMaterial=found;}
   groundShade=1.f-.16f*std::min(1.f,cover/8.f);
  }
  // The carved underground (CAVE records): the mine pack's own rock on walls and roofs, its rough soil
  // underfoot (a face looking up is a floor).
  if(face.material==TerrainCave){const bool floor=n.z>0&&az>=std::max(ax,ay)*1.35f;
   auto found=m_facilityTextures.find(floor?"mine_tunnel_straight_soilrough":"mine_tunnel_straight_rocks_w");
   if(found!=m_facilityTextures.end())terrainMaterial=&found->second;else terrainMaterial=&m_terrainRock;}
  auto uv=[&](MeshVertex&v){float wx=v.p.x+w.definition().origin.x,wy=v.p.y+w.definition().origin.y,wz=v.p.z;
   constexpr float scale=.28f;
   if(az>=ax&&az>=ay){v.u=wx*scale;v.v=wy*scale;}
   else if(ax>=ay){v.u=wy*scale;v.v=wz*scale;}
   else {v.u=wx*scale;v.v=wz*scale;}
  };
  uv(a);uv(b);uv(c);
  // Flat triangle lighting preserves the block-authored faceting.
  tri(a,b,c,*terrainMaterial,(w.coast()?1.20f:.96f)*groundShade);
 }
 knowsUp=false;
 // Cached geometry skips the solid scan used only to clip architecture during a bake.
 for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;++x)if(w.tile(x,y)=='#')
  surfaceBoxes.push_back({{float(x),float(y),w.floorHeight(x+.5f,y+.5f)},{float(x+1),float(y+1),w.wallHeight(x,y)},y*World::Width+x});
 for(size_t i=0;i<w.structures().size();++i){const auto&s=w.structures()[i];
  if(s.rail||s.placed||paintSkin(s)||s.shape!=ShapeBox||w.isBreakableStructure(int(i))||s.material==1||s.material==6||s.material==9||seeThroughMaterial(s.material)||s.material==CollisionProxyMaterial||s.x2<=s.x1||s.y2<=s.y1||s.top<=s.bottom)continue;
  surfaceBoxes.push_back({{s.x1,s.y1,s.bottom},{s.x2,s.y2,s.top},World::Width*World::Height+int(i)});
 }
 // The map's solids as convex pieces (ShapeCulling.h), indexed once per change of the map: tiles
 // of wall, then every structure drawn as a solid box or shape, in record order.
 passStarted=std::chrono::steady_clock::now();trianglesBefore=m_trianglesSubmitted;architectureDrawn=true;
 if(m_faceCulling){
  std::uint64_t key=1469598103934665603ull;auto mix=[&](std::uint64_t v){key=(key^v)*1099511628211ull;};auto mixf=[&](float v){mix(std::bit_cast<std::uint32_t>(v));};
  mix(w.definitionIdentity().serial);mix(std::uint64_t(w.worldId()));mix(std::uint64_t(w.level())); // the map, never its address
  for(const auto& b:surfaceBoxes){for(float v:{b.low.x,b.low.y,b.low.z,b.high.x,b.high.y,b.high.z})mixf(v);mix(std::uint64_t(b.owner));}
  for(const auto& st:w.structures()){for(float v:{st.x1,st.y1,st.x2,st.y2,st.bottom,st.top,st.skew,st.shapeB,st.shapeC,st.shapeD,st.shapeE})mixf(v);mix(std::uint64_t(st.shape)|std::uint64_t(st.facing)<<8|std::uint64_t(st.material+1)<<16|std::uint64_t(st.drape)<<40);}
  auto& cached=m_cullIndexes[&w];
  if(!cached.second||key!=cached.first){
   const auto started=std::chrono::steady_clock::now();
   // Only the copied shapes go to the worker. A single job covers the current
   // preview, so looking around never starts a thread per neighbouring map.
   std::shared_ptr<cull::CullIndex> index;
   if(m_indexJob.valid()&&(m_indexJob.wait_for(std::chrono::seconds(0))==std::future_status::ready||
       (key==m_indexKey&&!m_ahead&&!swapping))){
    auto ready=m_indexJob.get();if(m_indexKey==key)index=std::move(ready);
   }
   if(!index&&(m_ahead||swapping)){
    if(!m_indexJob.valid()){
     std::vector<char> keep(w.structures().size());
     for(size_t i=0;i<keep.size();++i)keep[i]=!w.isBreakableStructure(int(i))&&!w.structures()[i].placed;
     m_indexKey=key;
     m_indexJob=std::async(std::launch::async,[boxes=surfaceBoxes,list=w.structures(),keep=std::move(keep)]{
      return cull::buildIndex(boxes,list,World::Width*World::Height,[&](size_t i){return keep[i];});
     });
    }
    m_gpu->pauseStaticCache();m_stages[cacheSlot]={geometryKey,stopUnit>=0?stopUnit:TileUnits};if(stopCell>=0)m_stageCells[cacheSlot]=stopCell;
    m_staticGeometryBuild=false;spendBake();if(swapping)standIn();return;
   }
   if(!index)index=cull::buildIndex(surfaceBoxes,w.structures(),World::Width*World::Height,[&](size_t i){return !w.isBreakableStructure(int(i))&&!w.structures()[i].placed;});
   cached={key,index};
   m_cullStats[&w].indexMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count();m_cullStats[&w].pieces=int(index->pieces.size());}
  cullIndex=cached.second.get();
 }
 clipArchitecture=true;
 for(int y=0;y<World::Height;++y)for(int x=0;x<World::Width;++x){if(!bakeUnit(TileUnits+y*World::Width+x))continue;surfaceOwner=y*World::Width+x;float X=float(x),Y=float(y),Z=w.ceilingHeight(X+.5f,Y+.5f);
  // Only resident chunks reach this renderer; reject off-screen modules early.
  // One upright face of a wall cell (cellX,cellY), from the floor to Z.
  auto wall=[&](float ax,float ay,float bx,float by,int cellX,int cellY,float floorIn=1e9f){
    float dx=bx-ax,dy=by-ay,cx=(ax+bx)*.5f,cy=(ay+by)*.5f;
    float wallBase=floorIn<1e8f?floorIn:w.floorHeight(cx,cy);
    // On the land a wall face reaches down to the lowest ground along it: a face on a slope
    // left a wedge of daylight under its low end when it stood on the ground at its middle.
    if(w.hasTerrain())wallBase=std::min({wallBase,w.floorHeight(ax+(bx-ax)*.02f,ay+(by-ay)*.02f),w.floorHeight(bx-(bx-ax)*.02f,by-(by-ay)*.02f)});
    // The floor is drawn in coarse steps, so beside a basin it starts down before the wall ends. Stand the wall in it.
    else for(const auto& v:w.waterVolumes())if(!v.tank&&v.bed<wallBase-.05f&&cx>v.x1-1&&cx<v.x2+1&&cy>v.y1-1&&cy<v.y2+1){wallBase=std::max(v.bed,wallBase-.4f);break;}
    const Texture& band=wallFinish?*wallFinish->wall:m_pressureWall;const Vec2 wallRepeat=wallFinish?wallFinish->wallRepeat:finishRepeat(band);
    if(band.band>0&&band.above){
     // A painted wall: the dado band once from the floor, the paint above it.
     const float top=std::min(Z,wallBase+band.band),h=(top-wallBase)/band.band;
     quad({ax,ay,wallBase},{bx,by,wallBase},{bx,by,top},{ax,ay,top},band,1.f,{std::hypot(bx-ax,by-ay)/wallRepeat.x,h},{(dx!=0?ax:ay)*(dx<0||dy<0?-1.f:1.f)/wallRepeat.x,1-h});
     setTurn(w.wallTurn()); // the paint above the band turns; the band runs along the floor
     if(Z>top)finishQuad({ax,ay,top},{bx,by,top},{bx,by,Z},{ax,ay,Z},*band.above,1.f,finishRepeat(*band.above));
     setTurn(0);
    }else{setTurn(w.wallTurn());finishQuad({ax,ay,wallBase},{bx,by,wallBase},{bx,by,Z},{ax,ay,Z},band,1.f,wallRepeat);setTurn(0);}
    // Past an outside corner the board runs on by its own thickness, so the two of them meet.
    if(skirt&&Z-wallBase>1.f&&!w.hasTerrain()){const int sx=int(dx),sy=int(dy);skirtRun({ax,ay,wallBase},{bx,by,wallBase},w.tile(cellX-sx,cellY-sy)!='#',w.tile(cellX+sx,cellY+sy)!='#');}
  };
  if(w.tile(x,y)!='#'){
   if((!w.outdoors()||!w.hasTerrain())&&!w.noLand()){
    // Authored outdoor grid maps have no terrain mesh. Draw their floor just
    // like collision does, while terrain worlds keep their existing mesh.
    for(int sy=0;sy<2;++sy)for(int sx=0;sx<2;++sx){float ax=X+sx*.5f,ay=Y+sy*.5f,h=w.floorHeight(ax+.25f,ay+.25f);
     // Grating is grating: a set with its own plate lays it on the metal tiles.
     setTurn(w.floorTurn()); // SURFACE floorturn=: the walking face only
     if(floorFinish){if(floorFinish->plate&&w.metalFloor(x,y))finishQuad({ax,ay,h},{ax+.5f,ay,h},{ax+.5f,ay+.5f,h},{ax,ay+.5f,h},*floorFinish->plate,.8f,{.5f,.5f});
      else finishQuad({ax,ay,h},{ax+.5f,ay,h},{ax+.5f,ay+.5f,h},{ax,ay+.5f,h},*floorFinish->floor,.95f,{floorFinish->floorRepeat,floorFinish->floorRepeat});}
     else quad({ax,ay,h},{ax+.5f,ay,h},{ax+.5f,ay+.5f,h},{ax,ay+.5f,h},w.definition().floorMaterial==FloorMaterial::OfficeCarpet?m_officeCarpet:w.metalFloor(x,y)?m_floor:m_concreteFloor,w.metalFloor(x,y)?.8f:.95f);
     setTurn(0);
     float north=w.floorHeight(ax+.25f,ay-.25f),south=w.floorHeight(ax+.25f,ay+.75f),west=w.floorHeight(ax-.25f,ay+.25f),east=w.floorHeight(ax+.75f,ay+.25f);
     // Over a border the next room's own floor counts, not a guess at it.
     if(const auto* c=sy==0?w.beyond(x,y-1):nullptr;c&&!c->solid)north=c->floor;if(const auto* c=sy==1?w.beyond(x,y+1):nullptr;c&&!c->solid)south=c->floor;
     if(const auto* c=sx==0?w.beyond(x-1,y):nullptr;c&&!c->solid)west=c->floor;if(const auto* c=sx==1?w.beyond(x+1,y):nullptr;c&&!c->solid)east=c->floor;
     // Risers between floor heights: steel plate, or the floor's own finish.
     auto riser=[&](Point3 a,Point3 b,Point3 c,Point3 d){if(floorFinish&&!floorFinish->plate)finishQuad(a,b,c,d,*floorFinish->floor,.9f,{floorFinish->floorRepeat,floorFinish->floorRepeat});else quad(a,b,c,d,m_metal,.9f);};
     if(h>north)riser({ax,ay,north},{ax+.5f,ay,north},{ax+.5f,ay,h},{ax,ay,h});
     if(h>south)riser({ax+.5f,ay+.5f,south},{ax,ay+.5f,south},{ax,ay+.5f,h},{ax+.5f,ay+.5f,h});
     if(h>west)riser({ax,ay+.5f,west},{ax,ay,west},{ax,ay,h},{ax,ay+.5f,h});
     if(h>east)riser({ax+.5f,ay,east},{ax+.5f,ay+.5f,east},{ax+.5f,ay+.5f,h},{ax+.5f,ay,h});
    }

    if(!w.outdoors()){
    // Match floor half-metre patches so lighting probes and gloss weights are
    // not locked to the full 1 m map tile under overhead fixtures.
    const Texture&ceilingTexture=m_facilityTextures.at("ceiling_1");
    setTurn(w.ceilingTurn()); // SURFACE ceilingturn=
    for(int sy=0;sy<2;++sy)for(int sx=0;sx<2;++sx){float ax=X+sx*.5f,ay=Y+sy*.5f;
     if(ceilingFinish)finishQuad({ax,ay+.5f,Z},{ax+.5f,ay+.5f,Z},{ax+.5f,ay,Z},{ax,ay,Z},*ceilingFinish->ceiling,ceilingFinish->ceilingLight,{ceilingFinish->ceilingRepeat,ceilingFinish->ceilingRepeat});
     else quad({ax,ay+.5f,Z},{ax+.5f,ay+.5f,Z},{ax+.5f,ay,Z},{ax,ay,Z},ceilingTexture,.6f);
    }
    setTurn(0);
   // Close ceiling height changes instead of exposing the void between sectors.
   // A surface ceiling carries its finish down the step; legacy maps use plate.
   auto soffit=[&](Point3 a,Point3 b,Point3 c,Point3 d){if(ceilingFinish)finishQuad(a,b,c,d,*ceilingFinish->ceiling,.7f,{ceilingFinish->ceilingRepeat,ceilingFinish->ceilingRepeat});else quad(a,b,c,d,m_metal,.7f);};
   float northCeiling=w.ceilingHeight(X+.5f,Y-.01f),westCeiling=w.ceilingHeight(X-.01f,Y+.5f);
   if(Z>northCeiling&&w.tile(x,y-1)!='#')soffit({X,Y,northCeiling},{X+1,Y,northCeiling},{X+1,Y,Z},{X,Y,Z});
   if(Z>westCeiling&&w.tile(x-1,y)!='#')soffit({X,Y+1,westCeiling},{X,Y,westCeiling},{X,Y,Z},{X,Y+1,Z});
   float southCeiling=w.ceilingHeight(X+.5f,Y+1.01f),eastCeiling=w.ceilingHeight(X+1.01f,Y+.5f);
   if(Z>southCeiling&&w.tile(x,y+1)!='#')soffit({X+1,Y+1,southCeiling},{X,Y+1,southCeiling},{X,Y+1,Z},{X+1,Y+1,Z});
   if(Z>eastCeiling&&w.tile(x+1,y)!='#')soffit({X+1,Y,eastCeiling},{X+1,Y+1,eastCeiling},{X+1,Y+1,Z},{X+1,Y,Z});
   // The join to the next map. Its ceiling is lower: close the step from this side. It has a wall there: that wall's
   // face is ours to draw, since the map it belongs to thinks nobody is out here.
   auto join=[&](int cellX,int cellY,float ax,float ay,float bx,float by){const auto* c=w.beyond(cellX,cellY);if(!c)return;
    const float foot=w.floorHeight(X+.5f,Y+.5f);
    if(c->solid)wall(ax,ay,bx,by,cellX,cellY,foot);
    else if(c->ceiling<Z-.01f){const float low=std::max(c->ceiling,foot);soffit({ax,ay,low},{bx,by,low},{bx,by,Z},{ax,ay,Z});}};
   if(y==0)join(x,-1,X,Y,X+1,Y);
   if(y==World::Height-1)join(x,World::Height,X+1,Y+1,X,Y+1);
   if(x==0)join(-1,y,X,Y+1,X,Y);
   if(x==World::Width-1)join(World::Width,y,X+1,Y,X+1,Y+1);
   }
   }
   // Painted route edges and worn hazard stripes tie the loops together.
   // Route instruction paint removed; safety tape remains at machinery and doors.
   char tile=w.tile(x,y);
   // GPU path bakes tile crates/barrels into the static cache. Software and the
   // static-build pass still emit them here; cached GPU frames skip the redraw.
   if(tile=='C'&&(!m_gpuFrame||m_staticGeometryBuild))prop(m_crateMesh,m_crateTexture,X+.5f,Y+.5f,.85f,(x%2)*1.5708f);
   if(tile=='B'&&(!m_gpuFrame||m_staticGeometryBuild))prop(m_barrelMesh,m_barrelTexture,X+.5f,Y+.5f,1.1f,float(x));
   // T tiles are the machine plinth; the map places converter vessels on it.
   if(tile=='T')box({X,Y,0},{X+1,Y+1,.14f},m_pressureMetal,.9f);
  }else{
   float roof=Z;Z=w.wallHeight(x,y);
   if(Z<roof){
    setTurn(w.wallTurn()); // SURFACE wallturn=
    if(wallFinish)finishQuad({X,Y,Z},{X+1,Y,Z},{X+1,Y+1,Z},{X,Y+1,Z},wallFinish->wall->above?*wallFinish->wall->above:*wallFinish->wall,.8f,wallFinish->wall->above?finishRepeat(*wallFinish->wall->above):wallFinish->wallRepeat);else quad({X,Y,Z},{X+1,Y,Z},{X+1,Y+1,Z},{X,Y+1,Z},m_metal,.8f);
    setTurn(w.ceilingTurn());
    if(!w.outdoors()){if(ceilingFinish)finishQuad({X,Y+1,roof},{X+1,Y+1,roof},{X+1,Y,roof},{X,Y,roof},*ceilingFinish->ceiling,.43f,{ceilingFinish->ceilingRepeat,ceilingFinish->ceilingRepeat});else quad({X,Y+1,roof},{X+1,Y+1,roof},{X+1,Y,roof},{X,Y,roof},m_metal,.43f);}
    setTurn(0);
   }
   if(w.tile(x-1,y)!='#')wall(X,Y,X,Y+1,x,y);
   if(w.tile(x+1,y)!='#')wall(X+1,Y+1,X+1,Y,x,y);
   if(w.tile(x,y-1)!='#')wall(X+1,Y,X,Y,x,y);
   if(w.tile(x,y+1)!='#')wall(X,Y+1,X+1,Y+1,x,y);
  }
 }
 tracePhase("tilework");
 // Past the edge (Horizon.h): what can be seen beyond a map and never reached. Each map draws the land nearest to it
 // (corners belong to corner maps), all of it derived from world position, so neighbouring strips meet without seams.
 if(m_gpuFrame&&s_impostors&&bakeUnit(HorizonUnit))if(const auto* past=w.horizon();past&&past->depth>0){
  // Six metre cells; a strip deeper than the old limit takes them in blocks of sixteen and leaves the far blocks whole.
  const auto origin=w.definition().origin;const float cell=6.f,block=past->depth>400.f?24.f:cell,depth=std::ceil(past->depth/block)*block;
  const float x0=origin.x,y0=origin.y,rx0=x0-depth,rx1=x0+World::Width+depth,ry0=y0-depth,ry1=y0+World::Height+depth;
  // The zone is whatever shape its maps make, not their bounding box: an L of maps has land in its crook. Each
  // cell belongs to the map nearest its middle (the first written on a tie), so nobody paints it twice.
  struct Site{float x,y;int level;bool claims,same;};std::vector<Site> sites;
  for(int level=0;level<game.chunkCount();++level){const auto o=game.chunkOffset(level);
   if(o.x+World::Width>rx0-depth&&o.x<rx1+depth&&o.y+World::Height>ry0-depth&&o.y<ry1+depth){const auto* theirs=game.chunkHorizon(level);
    sites.push_back({o.x,o.y,level,theirs!=nullptr,theirs&&(theirs==past||*theirs==*past)});}}
  auto away2=[](const Site& s,float x,float y){const float dx=std::max({s.x-x,0.f,x-s.x-World::Width}),dy=std::max({s.y-y,0.f,y-s.y-World::Height});return dx*dx+dy*dy;};
  auto outside=[&](float x,float y){float best=1e9f;for(const auto& s:sites)if(s.same)best=std::min(best,away2(s,x,y));return std::sqrt(best);};
  auto inside=[&](float x,float y){for(const auto& s:sites)if(x>=s.x&&x<s.x+World::Width&&y>=s.y&&y<s.y+World::Height)return true;return false;};
  auto mine=[&](float x,float y){const float own=away2({x0,y0,0,true,true},x,y);if(own>depth*depth)return false;
   for(const auto& s:sites)if(s.claims&&s.level!=w.level()){const float d=away2(s,x,y);if(d<own-.001f||(d<own+.001f&&s.level<w.level()))return false;}return true;};
  // Flush with the land at the map's edge (walked half a metre over its height), a little under it further out:
  // any lower at the edge and the sky shows through the crack. A laid floor is where it says it is.
  const TerrainShape* land=w.hasTerrain()?w.terrainShape():nullptr;
  auto ground=[&](float x,float y){const float away=outside(x,y);return horizonFloor(*past,land,x,y,away)+(land?.46f-.71f*std::clamp(away/12.f,0.f,1.f):-.01f);};
  auto roof=[&](float x,float y){return horizonRoof(*past,ground(x,y),x,y,outside(x,y));};
  auto hash=[](int x,int y,unsigned salt){unsigned h=unsigned(x)*73856093u^unsigned(y)*19349663u^salt*83492791u;h^=h>>13;h*=0x5bd1e995u;h^=h>>15;return float(h&0xffffffu)/16777216.f;};
  struct Skin{const Texture* texture;Vec2 perMetre;};
  auto finish=[&](int material){Structure like{};like.material=material;const Texture& t=structureTexture(like);Vec2 repeat=finishRepeat(t);if(repeat.x<=0||repeat.y<=0)repeat={2,2};return Skin{&t,{1.f/repeat.x,1.f/repeat.y}};};
  Skin cover[3]={{&m_terrainDirt,{.28f,.28f}},{&m_terrainDirt,{.28f,.28f}},{&m_terrainDirt,{.28f,.28f}}};
  if(past->ground>=0)cover[0]=cover[1]=cover[2]=finish(past->ground);
  else{const char* names[3]={"ground_leafygrass","ground_wild","ground_litter"};
   for(int i=0;i<3;++i)if(const auto* found=findFacilityTexture(names[i]))cover[i].texture=found;}
  const Skin over=past->roofMaterial>=0?finish(past->roofMaterial):past->ground>=0?cover[0]:Skin{&m_terrainRock,{.28f,.28f}};
  const bool paved=past->ground!=Horizon::None;
  // Outdoors the sun does the work; indoors nothing out there has a lamp, so it gets the map's own dimness.
  const float keptLight=objectLight;objectLight=w.outdoors()?1.f:std::max(.05f,w.definition().ambient);
  objectLighting=true;
  auto both=[&](MeshVertex p,MeshVertex q,MeshVertex r,MeshVertex s,const Texture& t){tri(p,q,r,t,.9f);tri(p,r,s,t,.9f);tri(p,r,q,t,.9f);tri(p,s,r,t,.9f);};
  auto sheet=[&](float gx,float gy,float size,bool above){
   const float cx=std::min(gx+size,rx1),cy=std::min(gy+size,ry1),mx=(gx+cx)*.5f,my=(gy+cy)*.5f;
   float distant=outside(mx,my)/depth,n=hash(int(gx),int(gy),11);
   const Skin& s=above?over:cover[distant>.35f?2:n<.6f?0:1];const Texture& t=*s.texture;
   auto vertex=[&](float x,float y,float drop=0.f){return MeshVertex{{x-origin.x,y-origin.y,above?roof(x,y)+drop:ground(x,y)-drop},x*s.perMetre.x,y*s.perMetre.y};};
   MeshVertex a=vertex(gx,gy),b=vertex(cx,gy),c=vertex(cx,cy),d=vertex(gx,cy);
   if(above){tri(a,c,b,t,.9f);tri(a,d,c,t,.9f);}else{tri(a,b,c,t,.9f);tri(a,c,d,t,.9f);}
   // Where the cell meets a map, its ground runs on a metre under the map's own: that land stops on a
   // sample, not on the line, and the last half metre was a crack with sky in it.
   auto tuck=[&](float ax,float ay,float bx,float by,float ix,float iy){
    MeshVertex p=vertex(ax,ay),q=vertex(bx,by),r=vertex(bx+ix,by+iy,.3f),s=vertex(ax+ix,ay+iy,.3f);
    if(above)both(p,q,r,s,t);else{tri(p,q,r,t,.9f);tri(p,r,s,t,.9f);}};
   if(inside(mx+size,my))tuck(cx,gy,cx,cy,1,0);if(inside(mx-size,my))tuck(gx,gy,gx,cy,-1,0);
   if(inside(mx,my+size))tuck(gx,cy,cx,cy,0,1);if(inside(mx,my-size))tuck(gx,gy,cx,gy,0,-1);
   // A whole block's straight edge against sixteen small ones that follow the lumps: hang a skirt and nobody sees daylight.
   if(size>cell){const float hem=2.f+past->rough;auto skirt=[&](MeshVertex p,MeshVertex q){auto r=q,s=p;r.p.z+=above?hem:-hem;s.p.z+=above?hem:-hem;both(p,q,r,s,t);};
    skirt(a,b);skirt(b,c);skirt(c,d);skirt(d,a);}
  };
  knowsUp=true;
  for(float by=ry0;by<ry1-.01f;by+=block)for(float bx=rx0;bx<rx1-.01f;bx+=block){
   const bool whole=block>cell&&outside(bx+block*.5f,by+block*.5f)>140.f;const float size=whole?block:cell;
   for(float gy=by;gy<by+block-.01f;gy+=size)for(float gx=bx;gx<bx+block-.01f;gx+=size){
    const float mx=(gx+std::min(gx+size,rx1))*.5f,my=(gy+std::min(gy+size,ry1))*.5f;
    if(inside(mx,my)||!mine(mx,my))continue;
    if(paved)sheet(gx,gy,size,false);
    if(past->roofed())sheet(gx,gy,size,true);
   }}
  objectLighting=false;knowsUp=false;
  // Metres to the nearest map of any kind. Corners will not do: a boulder the size of a map can have all four of its
  // corners outside one and still be sitting on the player.
  auto apart=[&](float x,float y){float best=1e9f;for(const auto& s:sites)best=std::min(best,away2(s,x,y));return std::sqrt(best);};
  // Towers: one slab to a plot, some stepped in near the top, and a light on here and there. A plot widens with the
  // strip, so a kilometre of city is a couple of thousand towers and not eighty.
  if(past->towerHigh>0){
   static const Texture warm=[]{Texture t{1,1,{0xffffd9a0u}};t.emission={0xffffb060u};return t;}();
   static const Texture cold=[]{Texture t{1,1,{0xffe8f0ffu}};t.emission={0xffd8e6ffu};return t;}();
   const Skin wall=finish(past->towerMaterial);const float plot=std::max(past->towerSize*1.7f,depth/24.f);
   for(float gy=std::floor(ry0/plot)*plot;gy<ry1;gy+=plot)for(float gx=std::floor(rx0/plot)*plot;gx<rx1;gx+=plot){
    const int ix=int(std::lround(gx/plot)),iy=int(std::lround(gy/plot));
    if(hash(ix,iy,21)>.8f)continue;
    const float x=gx+plot*(.35f+.3f*hash(ix,iy,22)),y=gy+plot*(.35f+.3f*hash(ix,iy,23));
    const float hw=past->towerSize*(.3f+.25f*hash(ix,iy,24)),hd=past->towerSize*(.3f+.25f*hash(ix,iy,25)),reach=std::max(hw,hd);
    if(!mine(x,y)||apart(x,y)<std::max(past->gap,4.f)+reach*1.42f)continue;
    const float tall=hash(ix,iy,26),foot=ground(x,y)-3.f;float top=foot+3.f+past->towerLow+(past->towerHigh-past->towerLow)*tall*tall;
    if(past->roofed()){const float lid=roof(x,y);if(lid<foot+6.f)continue;top=std::min(top,lid+1.f);} // tall enough, and it holds the roof up
    const float lx=x-origin.x,ly=y-origin.y;objectLighting=true;
    auto slab=[&](float w2,float d2,float z0,float z1){
     auto face=[&](Point3 a,Point3 b,float shade){const float u0=std::fabs(a.x-b.x)>std::fabs(a.y-b.y)?a.x:a.y,u1=std::fabs(a.x-b.x)>std::fabs(a.y-b.y)?b.x:b.y;
      const MeshVertex p{{a.x,a.y,z0},u0*wall.perMetre.x,-z0*wall.perMetre.y},q{{b.x,b.y,z0},u1*wall.perMetre.x,-z0*wall.perMetre.y},r{{b.x,b.y,z1},u1*wall.perMetre.x,-z1*wall.perMetre.y},s{{a.x,a.y,z1},u0*wall.perMetre.x,-z1*wall.perMetre.y};
      tri(p,q,r,*wall.texture,shade);tri(p,r,s,*wall.texture,shade);};
     face({lx-w2,ly-d2,0},{lx+w2,ly-d2,0},.9f);face({lx+w2,ly+d2,0},{lx-w2,ly+d2,0},.8f);face({lx-w2,ly+d2,0},{lx-w2,ly-d2,0},.85f);face({lx+w2,ly-d2,0},{lx+w2,ly+d2,0},.85f);
     const MeshVertex a{{lx-w2,ly-d2,z1},0,0},b{{lx+w2,ly-d2,z1},2*w2*wall.perMetre.x,0},c{{lx+w2,ly+d2,z1},2*w2*wall.perMetre.x,2*d2*wall.perMetre.y},d{{lx-w2,ly+d2,z1},0,2*d2*wall.perMetre.y};
     tri(a,b,c,*wall.texture,1.f);tri(a,c,d,*wall.texture,1.f);};
    const bool stepped=hash(ix,iy,27)<.45f;const float step=stepped?foot+(top-foot)*(.55f+.3f*hash(ix,iy,28)):top;
    slab(hw,hd,foot,step);if(stepped)slab(hw*.68f,hd*.68f,step,top);
    // Windows with somebody behind them: they grow with distance, or a far one is less than a pixel and flickers.
    const int lit=int(past->lights*60.f*std::min(1.f,(top-foot)/90.f)+hash(ix,iy,29));
    const float previous=m_emissionScale,s=.4f+outside(x,y)*.0022f;m_emissionScale=2.6f;
    for(int k=0;k<lit;++k){const int side=int(hash(ix,iy,40+k*3)*4)&3;const float z=foot+5.f+(step-foot-7.f)*hash(ix,iy,41+k*3),along=(hash(ix,iy,42+k*3)*2-1)*.85f;if(z<foot+4.f)continue;
     const Texture& t=hash(ix,iy,30)<.7f?warm:cold;const float nx=side==0?-1.f:side==1?1.f:0.f,ny=side==2?-1.f:side==3?1.f:0.f;
     const Point3 p{lx+nx*(hw+.06f)+(nx==0?along*hw:0.f),ly+ny*(hd+.06f)+(ny==0?along*hd:0.f),z};const float ux=nx==0?s*1.6f:0.f,uy=ny==0?s*1.6f:0.f;
     both({{p.x-ux,p.y-uy,z-s*.5f},0,0},{{p.x+ux,p.y+uy,z-s*.5f},0,0},{{p.x+ux,p.y+uy,z+s*.5f},0,0},{{p.x-ux,p.y-uy,z+s*.5f},0,0},t);}
    m_emissionScale=previous;objectLighting=false;
   }
  }
  // Models: one jittered candidate per spacing cell; dense near the edge, thinning toward the far end. Trees and plants
  // are their impostors. Anything solid is its own mesh, and they share a budget: past it, some stay home.
  const float spacing=std::max(past->spacing,depth/80.f);
  struct Standing{int model;float x,y,scale,yaw,keep;};std::vector<Standing> solid;double solidTriangles=0;
  if(!past->models.empty())for(float gy=std::floor(ry0/spacing)*spacing;gy<ry1;gy+=spacing)for(float gx=std::floor(rx0/spacing)*spacing;gx<rx1;gx+=spacing){
   int ix=int(std::floor(gx/spacing)),iy=int(std::floor(gy/spacing));
   float x=gx+hash(ix,iy,1)*spacing,y=gy+hash(ix,iy,2)*spacing;
   if(x<rx0||x>=rx1||y<ry0||y>=ry1||!mine(x,y))continue;
   float away=outside(x,y);if(away<7.f||apart(x,y)<std::max(past->gap,1.5f))continue;
   if(hash(ix,iy,3)>(away<depth*.4f?.95f:.55f))continue;
   const int model=past->models[size_t(hash(ix,iy,4)*past->models.size())%past->models.size()];
   const float scale=past->sizeLow+(past->sizeHigh-past->sizeLow)*hash(ix,iy,5),yaw=hash(ix,iy,6)*6.2831853f;const auto&mesh=m_facilityMeshes[size_t(model)];const float height=(mesh.maximum.y-mesh.minimum.y)*scale;
   if(past->roofed()&&roof(x,y)-ground(x,y)<height)continue;
   const Impostor* impostor=impostorFor(model);
   if(!impostor){const float reach=.5f*scale*std::max(mesh.maximum.x-mesh.minimum.x,mesh.maximum.z-mesh.minimum.z);
    if(apart(x,y)>past->gap+reach*1.42f+1.f){solid.push_back({model,x,y,scale,yaw,hash(ix,iy,7)});solidTriangles+=double(mesh.triangles.size());}continue;}
   GpuRenderer::LodTag tag;tag.impostor=true;tag.lod=1;tag.half=impostor->radius*scale;tag.yaw=yaw;tag.columns=ImpostorColumns;tag.rows=ImpostorRows;
   float lx=x-origin.x,ly=y-origin.y,z=ground(x,y)+height*.5f-.1f;tag.z=z;
   m_gpu->setLodTag(&tag);objectLighting=true;
   MeshVertex a{{lx-1,ly,z-1},-1,-1},b{{lx+1,ly,z-1},1,-1},c{{lx+1,ly,z+1},1,1},d{{lx-1,ly,z+1},-1,1};
   tri(a,b,c,impostor->atlas,.92f);tri(a,c,d,impostor->atlas,.92f);objectLighting=false;m_gpu->setLodTag(nullptr);
  }
  const double room=solidTriangles>0?std::min(1.,150000./solidTriangles):1.;
  for(const auto& s:solid)if(s.keep<=room){const auto&mesh=m_facilityMeshes[size_t(s.model)];const auto size=(mesh.maximum-mesh.minimum)*s.scale;
   // It stands on the lowest ground under it and a little into that: on its middle alone, a big one hung off the hillside.
   const float r=.35f*std::max(size.x,size.z);float foot=ground(s.x,s.y);for(float i:{-r,r})for(float j:{-r,r})foot=std::min(foot,ground(s.x+i,s.y+j));
   facility(s.model,s.x-origin.x,s.y-origin.y,foot-.04f*size.y,size.x,size.z,size.y,s.yaw);}
  objectLight=keptLight;
 }
 // Draped floorings (STRUCT drape=1): a path or patio that follows the land, the
 // ground's own triangles cut to its rectangle and laid 4 cm over it in its material.
 if(w.hasTerrain()&&bakeUnit(DrapeUnit)){
  std::vector<const Structure*> drapes;for(const auto&s:w.structures())if(s.drape&&s.x2>s.x1&&s.y2>s.y1)drapes.push_back(&s);
  if(!drapes.empty())for(const auto&face:w.terrain()){
   const float fx1=std::min({face.a.x,face.b.x,face.c.x}),fx2=std::max({face.a.x,face.b.x,face.c.x}),fy1=std::min({face.a.y,face.b.y,face.c.y}),fy2=std::max({face.a.y,face.b.y,face.c.y});
   const Point3 n=cross3(Point3{face.b.x-face.a.x,face.b.y-face.a.y,face.b.z-face.a.z},Point3{face.c.x-face.a.x,face.c.y-face.a.y,face.c.z-face.a.z});
   if(n.z<=.2f*std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z))continue; // cliffs of the land stay land
   for(const auto* s:drapes){
    if(fx2<=s->x1||fx1>=s->x2||fy2<=s->y1||fy1>=s->y2)continue;
    // Sutherland-Hodgman against the four sides; z follows the triangle's plane.
    std::vector<Point3> poly{{face.a.x,face.a.y,face.a.z},{face.b.x,face.b.y,face.b.z},{face.c.x,face.c.y,face.c.z}};
    auto clip=[&](int axis,float bound,bool keepAbove){std::vector<Point3> out;
     for(size_t i=0;i<poly.size();++i){const Point3 p=poly[i],q=poly[(i+1)%poly.size()];
      const float pv=axis?p.y:p.x,qv=axis?q.y:q.x;const bool pin=keepAbove?pv>=bound:pv<=bound,qin=keepAbove?qv>=bound:qv<=bound;
      if(pin)out.push_back(p);
      if(pin!=qin){const float t=(bound-pv)/(qv-pv);out.push_back({p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t,p.z+(q.z-p.z)*t});}}
     poly.swap(out);};
    clip(0,s->x1,true);if(poly.size()>=3)clip(0,s->x2,false);if(poly.size()>=3)clip(1,s->y1,true);if(poly.size()>=3)clip(1,s->y2,false);
    if(poly.size()<3)continue;
    const Texture& texture=structureTexture(*s);Vec2 repeat=finishRepeat(texture);if(repeat.x<=0)repeat={2,2};
    const auto o=w.definition().origin;setTurn(s->turn);
    auto vertex=[&](Point3 p){return MeshVertex{{p.x,p.y,p.z+.04f},(p.x+o.x)/repeat.x,(p.y+o.y)/repeat.y};};
    for(size_t i=1;i+1<poly.size();++i)tri(vertex(poly[0]),vertex(poly[i]),vertex(poly[i+1]),texture,1.f);
    setTurn(0);
   }
  }
 }
 // Ramps, columns, arches and vaults: true geometry in the structure's bounds,
 // u across and v along its facing. Faces wind outward; UVs are in metres.
 std::vector<int> placedAs;if(!w.placements().empty()){placedAs.assign(w.structures().size(),-1);for(size_t i=0;i<w.placements().size();++i)if(const auto& p=w.placements()[i];p.first>=0)for(int k=0;k<p.count;++k)placedAs[size_t(p.first+k)]=int(i);}
 for(auto&s:w.structures()){
  if(!bakeUnit(StructureUnits+int(&s-w.structures().data())))continue;
  if(m_gpuFrame)m_gpu->nextModule();
  surfaceOwner=World::Width*World::Height+int(&s-w.structures().data());
  if(s.placed){
   const int at=placedAs.empty()?-1:placedAs[size_t(&s-w.structures().data())];if(at<0||w.placements()[size_t(at)].moves())continue;
   // Nothing here is cut to fit its neighbours: they are square and it is not.
   turnedBy=&w.placements()[size_t(at)].now;clipArchitecture=false;const int owner=surfaceOwner;surfaceOwner=-1;drawStructure(s);surfaceOwner=owner;clipArchitecture=true;turnedBy=nullptr;continue;}
  drawStructure(s);
 }
 setTurn(0);
 tracePhase("structure");
 tracePhase("shape");
 // The supplied tape is a straight strip. Lay one continuous strip across each
 // opening, preserving its aspect ratio instead of repeating corner decals per tile.
 }
 clipArchitecture=false;surfaceOwner=-1;cullIndex=nullptr;
 if(architectureDrawn){auto& stats=m_cullStats[&w];stats.clipMs=cullClipSeconds*1000;stats.facesCut=cullCut;stats.facesBuried=cullBuried;stats.triangles=(long long)(m_trianglesSubmitted-trianglesBefore);
 stats.passMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-passStarted).count();stats.pieces=m_faceCulling&&m_cullIndexes.count(&w)?int(m_cullIndexes[&w].second->pieces.size()):0;}
 // Only what stands ON a lift moves with it. The whole map used to be thrown back at the CPU every frame because one corner
 // of it had a lift: the Foundry, the first room anyone sees, was the slowest way to draw a bench we had.
 const bool staticFixtures=true;
 auto onLift=[&](Vec2 p){return w.insideLift(p.x,p.y)||w.insideCargoLift(p.x,p.y);};
 // A far chunk's fixture (m_farChunk): a tree is its impostor alone, a big building keeps its mesh, a rock, wall
 // or wreck is a box in its first texture, a small prop is left out. The same rule on both renderers.
 auto farFixture=[&](const Fixture& fixture,float base){
  const float x=fixture.position.x,y=fixture.position.y,tall=fixture.height,span=std::max(fixture.width,fixture.depth);
  const Impostor* impostor=m_gpuFrame&&m_gpu&&s_impostors&&!hangingPlant(fixture.model)?impostorFor(fixture.model):nullptr;
  if(impostor){
   if(tall<1.4f)return; // ground plants fold into the painted ground
   const auto&mesh=m_facilityMeshes[size_t(fixture.model)];const float scale=tall/std::max(.001f,mesh.maximum.y-mesh.minimum.y);
   GpuRenderer::LodTag tag;tag.impostor=true;tag.lod=1;tag.half=impostor->radius*scale;tag.yaw=fixture.yaw;tag.columns=ImpostorColumns;tag.rows=ImpostorRows;tag.z=base+tall*.5f;
   const float z=tag.z;m_gpu->setLodTag(&tag);objectLighting=true;
   MeshVertex a{{x-1,y,z-1},-1,-1},b{{x+1,y,z-1},1,-1},c{{x+1,y,z+1},1,1},d{{x-1,y,z+1},-1,1};
   tri(a,b,c,impostor->atlas,.92f);tri(a,c,d,impostor->atlas,.92f);objectLighting=false;m_gpu->setLodTag(nullptr);return;}
  if(span>=6.f){facilityLook=fixture.traits.get();facility(fixture.model,x,y,base,fixture.width,fixture.depth,tall,fixture.yaw,~0u,-1,fixture.slopeX,fixture.slopeY);facilityLook=nullptr;return;}
  if(tall<1.2f&&span<2.5f)return;
  const float c=std::cos(fixture.yaw),sn=std::sin(fixture.yaw),hw=fixture.width*.5f,hd=fixture.depth*.5f,z0=base,z1=base+tall;
  auto corner=[&](float i,float j,float z){return Point3{x+c*hw*i-sn*hd*j,y+sn*hw*i+c*hd*j,z};};
  const Texture& skin=facilityTexture(fixture.model,0);objectLighting=true;
  quad(corner(-1,-1,z0),corner(1,-1,z0),corner(1,-1,z1),corner(-1,-1,z1),skin,.9f);quad(corner(1,1,z0),corner(-1,1,z0),corner(-1,1,z1),corner(1,1,z1),skin,.8f);
  quad(corner(-1,1,z0),corner(-1,-1,z0),corner(-1,-1,z1),corner(-1,1,z1),skin,.85f);quad(corner(1,-1,z0),corner(1,1,z0),corner(1,1,z1),corner(1,-1,z1),skin,.85f);
  quad(corner(-1,-1,z1),corner(1,-1,z1),corner(1,1,z1),corner(-1,1,z1),skin,1.f);objectLighting=false;
 };
  // The brush's moss stamps are editable plant handles. On the GPU
  // their extent is baked into the material, never drawn as a flat card.
  // A manually placed library prop keeps its ordinary mesh.
  // The old moss was the green of a snooker table, and every map that used it turned it down with this same tint. The moss
  // is moss now; turned down again it is a stain.
  auto fixtureLook=[&](const Fixture& f)->const EntityTraits*{const auto* t=f.traits.get();
   if(t&&(f.model==model::growth_moss_wall||f.model==model::growth_moss_floor)&&t->tinted&&t->texture<0&&t->emissive==0&&t->tint.x==.4f&&t->tint.y==.42f&&t->tint.z==.3f)return nullptr;
   return t;};
  auto bakeFixture=[&](const Fixture& fixture){
  const GpuRenderer::Models model(m_gpuFrame?m_gpu.get():nullptr);
  if(m_gpuFrame && fixture.traits && (fixture.model==model::growth_moss_wall ||
     (fixture.model==model::growth_moss_floor && std::abs(fixture.base)<.06f))){
   const auto& art=*fixture.traits;
   bool stroke=false;   // (what the brush lays now says so itself, and has no tint to be known by)
   for(const auto& [name,value]:art.properties)
    if(name=="growth" && value=="moss"){if(fixture.model==model::growth_moss_wall)return;stroke=true;}
   // Older brush strokes used a specific tint and an accompanying decay dab.
   // Keep standalone library meshes, ledge props and artist overrides.
   if(stroke || (!fixture.solid && art.tinted && art.properties.empty() && art.texture<0 && art.emissive==0 &&
      art.tint.x==.4f && art.tint.y==.42f && art.tint.z==.3f)){
    for(const auto& dab:w.wearMarks()){
     if(dab.kind!=WearMark::Decay || dab.amount<=0 || dab.x1!=dab.x2 || dab.y1!=dab.y2)continue;
     if(std::hypot(fixture.position.x-dab.x1,fixture.position.y-dab.y1)<dab.width*.5f)return;
    }
   }
  }
  if(m_gpuFrame)m_gpu->nextModule();
  float base=w.floorHeight(fixture.position.x,fixture.position.y)+fixture.base;
  if(m_farChunk){farFixture(fixture,base);return;}
  // Painterly Horizon LOD (any map on the land; it used to check for Ashfall's sky, so every other forest paid full price): repeated foliage
  // carries its real mesh and a shared multi-view impostor in the static
  // cache; the shaders hand one to the other with distance. Ground plants
  // fold into the painted ground beyond a few crossfades.
  // (Not for a hanging creeper: its impostor would bend from the wrong end.)
  const Impostor* impostor=m_gpuFrame&&s_impostors&&w.hasTerrain()&&!hangingPlant(fixture.model)?impostorFor(fixture.model):nullptr;
  GpuRenderer::LodTag tag;
  if(impostor){const auto&mesh=m_facilityMeshes[size_t(fixture.model)];float scale=fixture.height/std::max(.001f,mesh.maximum.y-mesh.minimum.y);
   tag.half=impostor->radius*scale;tag.lod=std::clamp(8.f+7.f*tag.half,12.f,60.f);m_gpu->setLodTag(&tag);}
  // A plant gets its physbones slot: its mesh and its impostor bend in scene.vert.
  // A hanging one is rooted at its top.
  if(m_gpuFrame&&m_gpu&&plantModel(fixture.model)){const bool hangs=hangingPlant(fixture.model);
   m_gpu->setPlantTag(m_plants.add(w.level(),int(&fixture-w.fixtures().data()),{fixture.position.x,fixture.position.y,hangs?base+fixture.height:base},fixture.height,std::max(fixture.width,fixture.depth)*.5f,hangs));}
  facilityLook=fixtureLook(fixture);facility(fixture.model,fixture.position.x,fixture.position.y,base,fixture.width,fixture.depth,fixture.height,fixture.yaw,~0u,-1,fixture.slopeX,fixture.slopeY);facilityLook=nullptr;
  if(impostor){
   tag.impostor=true;tag.z=base+fixture.height*.5f;tag.yaw=fixture.yaw;
   tag.farFade=fixture.height<1.4f?tag.lod*2.6f:0.f;tag.columns=ImpostorColumns;tag.rows=ImpostorRows;
   float x=fixture.position.x,y=fixture.position.y,z=tag.z;
   MeshVertex a{{x-1,y,z-1},-1,-1},b{{x+1,y,z-1},1,-1},c{{x+1,y,z+1},1,1},d{{x-1,y,z+1},-1,1};
   objectLighting=true;tri(a,b,c,impostor->atlas,.92f);tri(a,c,d,impostor->atlas,.92f);objectLighting=false;
  }
  if(m_gpu){m_gpu->setLodTag(nullptr);m_gpu->setPlantTag(-1);}
 };
 auto fixtureBakeable=[&](const Fixture& f){return f.visible&&!onLift(f.position)&&f.model!=skinbot::Model&&!w.fixtureHasParts(int(&f-w.fixtures().data()))&&!soft::isSoft(f.model);};
 // A terrain chunk with many fixtures bakes them in nine 8 m cells of their own (slot FixtureCellCaches, each its own
 // cache): a cell is quick to bake (no hitch when a chunk comes into range), is drawn only while in view, and a
 // frame bakes the cells far from the player only up to its budget (setBuildBudget).
 const bool splitFixtures=m_gpuFrame&&m_gpu&&!m_farChunk&&staticFixtures&&w.hasTerrain()&&w.fixtures().size()>=16;
 // A thick, opaque structural slab can also screen exhibits on another
 // floor. Use its interior plane and exclude proxies, glass and moving parts.
 if(m_gpuFrame&&m_visibilityCulling&&!m_ahead&&!w.hasLift()&&!m_farChunk&&
    (!swapping||!buildStaticGeometry)&&(level==game.level()||(!w.hasTerrain()&&w.outdoors()&&lengthSq(player.pos-Vec2{12,12})<42*42))){
  const auto o=game.chunkOffset(level);
  for(const auto& s:w.structures()){
   if(!s.solid||s.rail||s.drape||s.shape!=ShapeBox||s.material<10||s.material==CollisionProxyMaterial||
      s.material==LightShaftMaterial||seeThroughMaterial(s.material)||w.isBreakableStructure(int(&s-w.structures().data())))continue;
   const float dx=s.x2-s.x1,dy=s.y2-s.y1,dz=s.top-s.bottom;
   if(std::min({dx,dy,dz})<.08f)continue;
   int a=dx>=4&&dy>=4?2:dy>=4&&dz>=2?0:dx>=4&&dz>=2?1:-1;
   if(a<0||(level!=game.level()&&a!=2))continue;
   if(madeMaterialSlot(s.material))continue;
   const auto* tex=finishMaterial(s.material);
   if(!tex||tex->transparent||tex->additive||tex->liquid)continue;
   std::array<float,6> b{o.x+s.x1,o.y+s.y1,s.bottom,o.x+s.x2,o.y+s.y2,s.top};
   float e=a==0?o.x+eye.x:a==1?o.y+eye.y:eye.z;
   if(e>b[a]-.3f&&e<b[a+3]+.3f)continue;
   b[a]=b[a+3]=(b[a]+b[a+3])*.5f;m_gpu->addOpaqueWall(b);
  }
 }
 // The camera room's actual grid cover. Only a contiguous open run with
 // one opaque plane can mask geometry on a different storey. Door openings,
 // grated floors, water, lifts and nonuniform half tiles never bridge a gap.
 if(m_gpuFrame&&m_visibilityCulling&&!m_ahead&&!m_vrRendering&&level==game.level()&&
    !w.outdoors()&&!w.hasTerrain()&&!w.hasLift()&&w.authored()&&w.waterVolumes().empty()){
  const auto offset=game.chunkOffset(level);
  auto opaque=[](const Texture* t){return t&&!t->transparent&&!t->additive&&!t->liquid;};
  for(int roof=0;roof<=1;++roof){
   if(roof&&ceilingFinish&&!opaque(ceilingFinish->ceiling))continue;
   if(!roof&&floorFinish&&!opaque(floorFinish->floor))continue;
   for(int y=0;y<World::Height;++y){
    int start=-1;float z=0;
    for(int x=0;x<=World::Width;++x){
     bool open=x<World::Width&&w.tile(x,y)!='#'&&(roof||!w.metalFloor(x,y));
     float h=0;
     if(open){
      h=roof?w.ceilingHeight(x+.5f,y+.5f):w.floorHeight(x+.25f,y+.25f);
      open=roof?eye.z<h-.3f:(eye.z>h+.3f&&w.floorHeight(x+.75f,y+.25f)==h&&
       w.floorHeight(x+.25f,y+.75f)==h&&w.floorHeight(x+.75f,y+.75f)==h);
     }
     if(start>=0&&(!open||h!=z)){
      if(x-start>=2)m_gpu->addOpaqueWall({offset.x+start,offset.y+y,z,offset.x+x,offset.y+y+1,z});
      start=-1;
     }
     if(open&&start<0){start=x;z=h;}
    }
   }
  }
 }
 if(buildStaticGeometry&&staticFixtures&&!splitFixtures)for(const auto& fixture:w.fixtures())if(fixtureBakeable(fixture)&&bakeUnit(FixtureUnits+int(&fixture-w.fixtures().data())))bakeFixture(fixture);
 if(m_farChunk){ // a far chunk is its one cache: no lamps, doors, signs, props or per-frame extras
  // ...but its lamps still glow: each is a self-lit fitting in the lamp's colour, so a lit district reads across
  // a gulf in the dark (render-distance.md "Underground megastructures"); it lights nothing round it.
  if(buildStaticGeometry&&bakeUnit(TailUnits)){
   static const Texture warm=[]{Texture t{1,1,{0xffffd9a0u}};t.emission={0xffffb060u};return t;}();
   static const Texture cold=[]{Texture t{1,1,{0xffe8f0ffu}};t.emission={0xffd8e6ffu};return t;}();
   const float previous=m_emissionScale;
   for(const auto& light:w.lights()){if(light.intensity<=0)continue;const auto e=light.emitter();const float s=std::clamp((light.range-8.f)*.02f,.05f,.45f); // a room lamp far off is a spark, not a crate
    m_emissionScale=std::max(2.f,light.intensity*3.f)*(.3f+.7f*s/.45f);box({e.x-s,e.y-s,e.z-s},{e.x+s,e.y+s,e.z+s},light.kelvin<4000?warm:cold,1.6f);}
   m_emissionScale=previous;}
  if(m_gpuFrame&&buildStaticGeometry){
   halfUnits=false;if(stopUnit>=0){m_gpu->pauseStaticCache();m_stages[cacheSlot]={geometryKey,stopUnit};if(stopCell>=0)m_stageCells[cacheSlot]=stopCell;}
   else if(swapping)m_gpu->endStaticCacheLater();else m_gpu->endStaticCache();
   spendBake();
  }
  if(m_gpuFrame){
   if(swapping&&buildStaticGeometry)standIn();
   else {m_gpu->dropStaticCache(w.level());for(int c=0;c<9;++c)m_gpu->dropStaticCache(FixtureCellCaches*Game::MaxChunks+w.level()*9+c);}
  }
  m_staticGeometryBuild=false;shadowBudget=m_shadowBudgetLimit;return;}
 tracePhase("fixtures");
 // Slice long tails too. A single unit used to include every lamp,
 // door or sign. Resume at the first unsubmitted record of each group.
 const int doorUnits=TailUnits+int(w.lights().size());
 const int signUnits=doorUnits+int(w.doors().size());
 const int propUnits=signUnits+int(w.signs().size());
 if(buildStaticGeometry)for(size_t i=0;i<w.lights().size();++i)if(w.lights()[i].mount==WorldLightMount::Wall&&bakeUnit(TailUnits+int(i)))wallLamp(w.lights()[i],lampSwitchable[i]?1:3,1.f);
 // A swinging door's posts and head never move, so they bake with the wall they
 // stand in (per-pixel lamps on Vulkan): lit like that wall from the first frame,
 // not left at ambient while a per-frame shadow budget catches up.
 if(buildStaticGeometry)for(const auto&door:w.doors())if(door.swinging&&bakeUnit(doorUnits+int(&door-w.doors().data()))){const Vec2 mid=door.centre();const float base=w.floorHeight(mid.x,mid.y)+door.z;
  // The hinge post is the heavier one, at whichever end the leaf hangs from.
  const float hingeHalf=.09f,latchHalf=.08f,atLeft=door.hingeRight?latchHalf:hingeHalf,atRight=door.hingeRight?hingeHalf:latchHalf;
  // The wall's faces either side, read beside the jambs: the frame stands 2 cm
  // proud of each, whatever the wall's thickness, and an architrave laps from
  // it onto the wall, so the frame meets the wall it is set in. Where no wall
  // is found (a frame standing free) it keeps the old 17 cm.
  float face[2]={.15f,.15f};
  for(int s=0;s<2;++s){const float side=s?1.f:-1.f;float best=1;
   for(float at:{door.left-atLeft-.3f,door.right+atRight+.3f})for(float d=.02f;d<.66f;d+=.02f){const Vec2 p=door.world(at,door.y+side*d);if(w.fits(p.x,p.y,base+1.2f,.02f,false)){if(d>.03f)best=std::min(best,d-.01f);break;}}
   if(best<1)face[s]=std::clamp(best,.05f,.4f);}
  const float back=door.y-face[0]-.02f,front=door.y+face[1]+.02f;
  doorBox(door,door.left-atLeft,door.left+atLeft,back,front,base,base+door.swingHeight()+.13f,doorFrame,1.f);
  doorBox(door,door.right-atRight,door.right+atRight,back,front,base,base+door.swingHeight()+.13f,doorFrame,1.f);
  doorBox(door,door.left,door.right,back,front,base+door.swingHeight(),base+door.swingHeight()+.2f,doorFrame,1.f);
  for(int s=0;s<2;++s){const float c0=s?front:back-.018f,c1=s?front+.018f:back,l=door.left-atLeft,r=door.right+atRight;
   doorBox(door,l-.075f,l,c0,c1,base,base+door.swingHeight()+.275f,doorFrame,.95f);
   doorBox(door,r,r+.075f,c0,c1,base,base+door.swingHeight()+.275f,doorFrame,.95f);
   doorBox(door,l-.075f,r+.075f,c0,c1,base+door.swingHeight()+.2f,base+door.swingHeight()+.275f,doorFrame,.95f);}
  // A brushed threshold strip across the opening: the leaf's foot clears it by a
  // finger, so the gap under a shut door reads as a dark line over bright metal.
  doorBox(door,door.left+atLeft,door.right-atRight,back+.02f,front-.02f,base,base+.008f,m_metal,1.1f);}
 tracePhase("frames");
 if(buildStaticGeometry)for(const auto& sign:w.signs())if(bakeUnit(signUnits+int(&sign-w.signs().data()))){
  // A designed sign (SignArt.h) is drawn at its own proportions, so its key carries them.
  const auto key=signKey(sign);
  auto found=m_authoredSigns.find(key);
  if(found==m_authoredSigns.end()){
   found=m_authoredSigns.emplace(key,makeSign(sign)).first;
   if(m_gpu)m_gpu->prepare(found->second);
  }
  Vec2 side{std::cos(sign.yaw),-std::sin(sign.yaw)};
  auto left=sign.position-side*(sign.width*.5f),right=sign.position+side*(sign.width*.5f);
  quad({left.x,left.y,sign.z},{right.x,right.y,sign.z},{right.x,right.y,sign.z+sign.height},{left.x,left.y,sign.z+sign.height},found->second,1.f);
 }
 tracePhase("signs");
 if(buildStaticGeometry&&staticFixtures)for(const auto&p:w.props())if(!onLift(p.position)&&bakeUnit(propUnits+int(&p-w.props().data()))){
  Mesh* meshes[]={&m_pumpMesh,&m_compressorMesh,&m_pipeMesh,&m_gateMesh};Texture* textures[]={&m_pumpTexture,&m_compressorTexture,&m_pipeTexture,&m_gateTexture};
  prop(*meshes[p.kind],*textures[p.kind],p.position.x,p.position.y,p.height,p.yaw,p.footprint,w.floorHeight(p.position.x,p.position.y)+p.base);
 }
 tracePhase("props");
 if(m_gpuFrame&&buildStaticGeometry){
  halfUnits=false;if(stopUnit>=0){m_gpu->pauseStaticCache();m_stages[cacheSlot]={geometryKey,stopUnit};if(stopCell>=0)m_stageCells[cacheSlot]=stopCell;}else if(m_ahead||swapping)m_gpu->endStaticCacheLater();else m_gpu->endStaticCache();
  spendBake();}
 tracePhase("tail");
 m_staticGeometryBuild=false;
 if(swapping&&buildStaticGeometry){standIn();shadowBudget=m_shadowBudgetLimit;return;}
 if(m_ahead){shadowBudget=m_shadowBudgetLimit;return;}

 if(splitFixtures){
  std::array<std::vector<int>,9> cells;const auto& all=w.fixtures();
  for(int i=0;i<int(all.size());++i)if(fixtureBakeable(all[size_t(i)]))cells[size_t(std::clamp(int(all[size_t(i)].position.x/8.f),0,2)+3*std::clamp(int(all[size_t(i)].position.y/8.f),0,2))].push_back(i);
  for(int c=0;c<9;++c){
   const int slot=FixtureCellCaches*Game::MaxChunks+w.level()*9+c;
   if(cells[size_t(c)].empty()){m_gpu->dropStaticCache(slot);continue;}
   const std::uint64_t cellKey=(geometryKey^std::uint64_t(c+1)*0x9e3779b97f4a7c15ull)*1099511628211ull;
   bool patient=false;
   if(!m_gpu->staticCacheCurrent(slot,cellKey)){
    if(m_gpu->cacheFinishing(slot,cellKey)&&!m_gpu->pollStaticCache(slot))continue;
    const float cx=4.f+8.f*float(c%3),cy=4.f+8.f*float(c/3),gx=std::max(std::fabs(eye.x-cx)-4.f,0.f),gy=std::max(std::fabs(eye.y-cy)-4.f,0.f);
    if(m_buildBudgetMs>0&&m_buildSpentMs>=m_buildBudgetMs&&gx*gx+gy*gy>400.f)continue; // a later frame
    // Nobody is near it and the far map is still standing in for it: plant the trees a few at a time. All of them at once
    // was twenty milliseconds, nine times over, every time a wood came closer.
    patient=gx*gx+gy*gy>400.f&&m_buildBudgetMs>0&&m_buildWarm==0&&!m_environmentInspection&&m_gpu->hasStaticMesh(FarChunkCaches*Game::MaxChunks+w.level());
   }
   const auto bakeStart=std::chrono::steady_clock::now();
   size_t next=0;if(auto stage=m_stages.find(slot);stage!=m_stages.end()){if(stage->second.first==cellKey&&m_gpu->cachePending(slot,cellKey))next=size_t(stage->second.second);m_stages.erase(stage);}
   if(!m_gpu->beginStaticCache(slot,cellKey))continue;
   m_staticGeometryBuild=true;if(!next)++m_staticGeometryBuilds;shadowBudget=400000;
   const auto& cell=cells[size_t(c)];const double cellSlice=std::clamp(m_buildBudgetMs-m_buildSpentMs,.5,4.);
   while(next<cell.size()){bakeFixture(all[size_t(cell[next])]);++next;if(patient&&std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-bakeStart).count()>=cellSlice)break;}
   if(next<cell.size()){m_gpu->pauseStaticCache();m_stages[slot]={cellKey,int(next)};}
   else if(patient)m_gpu->endStaticCacheLater();else m_gpu->endStaticCache();
   m_staticGeometryBuild=false;shadowBudget=m_shadowBudgetLimit;
   {const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-bakeStart).count();m_buildSpentMs+=ms;m_bakeWorst[2]=std::max(m_bakeWorst[2],ms);}
  }
  // The far LOD stands in until every cell of the near one is baked, then goes.
  bool cellsReady=true;for(int c=0;c<9;++c)if(!cells[size_t(c)].empty()&&!m_gpu->staticCacheCurrent(FixtureCellCaches*Game::MaxChunks+w.level()*9+c,(geometryKey^std::uint64_t(c+1)*0x9e3779b97f4a7c15ull)*1099511628211ull))cellsReady=false;
  if(cellsReady)m_gpu->dropStaticCache(FarChunkCaches*Game::MaxChunks+w.level());else m_gpu->drawCached(FarChunkCaches*Game::MaxChunks+w.level());
 }
 else if(m_gpuFrame&&m_gpu&&!m_farChunk)m_gpu->dropStaticCache(FarChunkCaches*Game::MaxChunks+w.level());
 tracePhase("cells");
 // A lamp on a switch spends its life not being switched. One whose power has held still is baked as it stands, like the
 // lamps that have no switch; one that keeps changing its mind is left alone for longer each time (up to twenty seconds).
 // One made to flicker is never asked: every blink had all its neighbours baked again.
 std::vector<std::uint8_t> lampResting(w.lights().size(),0);
 if(cacheCeilingLamps&&anySwitchable){
  auto&rest=m_lampRests[size_t(level)];const float now=game.elapsed();if(rest.size()!=w.lights().size())rest.assign(w.lights().size(),{});
  // Each has a cache of its own. They shared one once, and a single nervous lamp had the whole ceiling baked again.
  for(size_t i=0;i<rest.size();++i){if(!lampSwitchable[i])continue;auto&r=rest[i];const float power=lampPowers[i];
   if(r.power<0)r={power,now-1.f,.75f};
   else if(std::fabs(power-r.power)>1e-4f){if(now-r.since>=r.hold)r.hold=std::min(20.f,r.hold*2);r.power=power;r.since=now;}
   if(now<r.since)r.since=now;
   const auto&light=w.lights()[i];const int slot=(LampCaches+int(i))*Game::MaxChunks+level;
   if(now-r.since<r.hold||((light.flicker>0||light.period>0)&&power>0)||(light.mount!=WorldLightMount::Wall&&light.mount!=WorldLightMount::Ceiling)){m_gpu->dropStaticCache(slot);continue;}
   lampResting[i]=1;
   if(!m_gpu->beginStaticCache(slot,(geometryKey^std::bit_cast<std::uint32_t>(power))*1099511628211ull))continue;
   const int before=shadowBudget;const float emission=m_emissionScale;m_staticGeometryBuild=true;shadowBudget=400000;
   if(light.mount==WorldLightMount::Wall)wallLamp(light,2,power);else ceilingLamp(light,mountOf(light),power);
   m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=before;m_emissionScale=emission;}
 }
 for(size_t i=0;i<w.lights().size();++i)if(lampSwitchable[i]&&!lampResting[i]&&w.lights()[i].mount==WorldLightMount::Wall)wallLamp(w.lights()[i],2,lampPowers[i]);
 // The one-time static bake has its own large shadow-ray allowance. Dynamic
 // fixtures and objects still need their normal per-frame budget on that
 // first frame, otherwise they visibly brighten when the cache is reused.
 shadowBudget=m_shadowBudgetLimit;
 // Heavy crates move, so they are drawn every frame, never baked.
 tracePhase("switch");
 for(const auto& crate:w.pushCrates())facility(model::wooden_crate,crate.position.x,crate.position.y,crate.z,crate.size,crate.size,crate.size,0);
 // Locker leaves swing on the hinges at the outer edges of the open front
 // (the source FBX: left leaf 0.43 wide hung 0.432 left of centre, right 0.443
 // hung 0.441 right, both 0.075 off the floor in the front plane), so they are
 // never part of the fixture. From inside a shut locker its own leaves, vent holes
 // and all, are what the player sees, the same pixels as the frame before they met
 // (no stand-in face to swap to). Shut ones are baked together (slot 46). Any that
 // are open or opening get a cache of their own (slot 48), built again for each step
 // of the swing: lit as moving things they went from blue to olive at first touch.
 {std::uint64_t key=geometryKey,openKey=geometryKey;bool shut=false,open=false;const int openSlot=48*Game::MaxChunks+level;const int lockerSlot=46*Game::MaxChunks+level;const bool bakeShut=m_gpuFrame&&m_pixelLighting;
  auto leafShut=[&](size_t i,int leaf){return bakeShut&&game.lockerDoorOpen(level,int(i),leaf)==0.f;};
  if(bakeShut){for(size_t i=0;i<w.fixtures().size();++i)if(const auto&f=w.fixtures()[i];f.model==model::psx_locker&&f.visible)for(int leaf=0;leaf<2;++leaf){const bool rest=leafShut(i,leaf);auto&k=rest?key:openKey;(rest?shut:open)=true;k^=i*2+size_t(leaf)+1;k*=1099511628211ull;
     if(!rest){k^=std::bit_cast<std::uint32_t>(game.lockerDoorOpen(level,int(i),leaf));k*=1099511628211ull;}}
   if(!shut)m_gpu->dropStaticCache(lockerSlot);if(!open)m_gpu->dropStaticCache(openSlot);}
  for(int pass=shut&&m_gpu->beginStaticCache(lockerSlot,key)?0:1;pass<2;++pass){const bool baking=pass==0||bakeShut;const int before=shadowBudget;
  if(pass==1&&bakeShut&&(!open||!m_gpu->beginStaticCache(openSlot,openKey)))break;
  // (No budget for the swinging ones: what they'd remember is only true for one frame.)
  movingGeometry=!baking;if(baking){m_staticGeometryBuild=true;shadowBudget=pass?0:400000;}
  for(size_t i=0;i<w.fixtures().size();++i){const auto&f=w.fixtures()[i];if(f.model!=model::psx_locker||!f.visible)continue;
   const float sx=f.width/.64f,sz=f.depth/.9f,sy=f.height/2.2969f,c=std::cos(f.yaw),s=std::sin(f.yaw),base=w.floorHeight(f.position.x,f.position.y)+f.base+.075f*sy;
   const Vec2 out{c,-s},side{s,c};
   for(int leaf=0;leaf<2;++leaf){if(leafShut(i,leaf)!=(pass==0))continue;const float hand=leaf?-1.f:1.f,half=(leaf?.2216f:.215f)*sz,angle=game.lockerDoorOpen(level,int(i),leaf)*kPi*(110.f/180.f);
    const Vec2 hinge=f.position+out*(.32f*sx)+side*((leaf?.4412f:.432f)*sz*hand),toward=side*(-hand*std::cos(angle))+out*std::sin(angle),centre=hinge+toward*half;
    facility(leaf?model::psx_locker_door_r:model::psx_locker_door_l,centre.x,centre.y,base,.02f*sx,half*2,2.2f*sy,f.yaw-hand*angle);}
  }if(baking){m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=before;}}
  movingGeometry=false;}
 if(w.cargoLift().upper>w.cargoLift().lower){
  const auto& lift=w.cargoLift();float z=w.cargoLiftHeight();
  const float x1=lift.x1,x2=lift.x2,y1=lift.y1,y2=lift.y2,mx=(x1+x2)*.5f,width=x2-x1,depth=y2-y1;
  const bool released=game.state(lift.downState)!=0,landed=game.state(lift.descendedState)!=0;
  // Same freight-cab kit as the reactor surface lift: deck, kick panels, cage
  // windows, header band, roof light, hoist crosshead and guide rails. The
  // 2.4 m roof matches the platform's collision ceiling.
  static const Texture roofLight=[](){Texture t{1,1,{0xfff2ead2u}};t.emission={0xffe8dcb4u};return t;}();
  static const Texture emergencyLight=[](){Texture t{1,1,{0xff3a1210u}};t.emission={0xff4a0e0au};return t;}();
  // The dead diffuser once the brake lets go: grey plastic, no glow.
  static const Texture roofLightOff=[](){Texture t{1,1,{0xff4a4844u}};return t;}();
  box({x1,y1,z-.25f},{x2,y2,z},m_pressureMetal,1.05f);
  quad({x1+.12f,y1+.12f,z+.004f},{x2-.12f,y1+.12f,z+.004f},{x2-.12f,y2-.12f,z+.004f},{x1+.12f,y2-.12f,z+.004f},m_ironTexture,1.f,{width*.5f,depth*.5f});
  for(float y:{y1+.02f,y2-.18f})quad({x1+.12f,y,z+.01f},{x2-.12f,y,z+.01f},{x2-.12f,y+.16f,z+.01f},{x1+.12f,y+.16f,z+.01f},m_hazard,1.1f);
  for(float x:{x1,x2-.12f}){
   box({x,y1,z},{x+.12f,y2,z+.65f},m_pressureWall,.95f);
   box({x,y1,z+2.0f},{x+.12f,y2,z+2.4f},m_panelMetal,.9f);
   for(float y=y1+.45f;y<y2-.3f;y+=.45f)box({x+.03f,y,z+.65f},{x+.09f,y+.04f,z+2.0f},m_metal,.8f);
   float rail=x<mx?x1+.16f:x2-.22f;box({rail,y1+.2f,z+.82f},{rail+.06f,y2-.2f,z+.89f},m_metal,1.1f);
   box({x+.015f,y1+.5f,z+.13f},{x+.1f,y1+.95f,z+.47f},m_bulkhead,1.05f);
  }
  for(float x:{x1,x2-.16f})for(float y:{y1,y2-.16f})box({x,y,z},{x+.16f,y+.16f,z+2.4f},m_yellowSteel,1.f);
  // Back wall: a solid panel with dispatch lamps, or a split gate that slides
  // open at the lower landing when the cab exits through that side.
  float opening=landed?1.f:0.f;
  for(int leaf=0;leaf<2;++leaf){float half=width*.5f-.16f,left=leaf?mx+opening*half:x1+.16f-opening*half,right=left+half;
   box({left,y2-.12f,z},{right,y2,z+1.1f},m_bulkhead,1.f);box({left,y2-.12f,z+1.8f},{right,y2,z+2.4f},m_bulkhead,1.f);
   for(float post:{left,left+half*.5f,right-.06f})box({post,y2-.12f,z+1.1f},{post+.06f,y2,z+1.8f},m_metal,.8f);}
  auto&signal=released&&!landed&&int(game.elapsed()*4)%2?m_redPaint:amber;
  for(float x:{x1+.5f,x2-.6f})box({x,y2-.2f,z+2.1f},{x+.1f,y2-.12f,z+2.3f},signal,1.8f);
  // Control station on the right wall, facing into the cab.
  box({x2-.2f,y1+.35f,z+1.0f},{x2-.12f,y1+.75f,z+1.45f},m_panelMetal,1.f);
  quad({x2-.201f,y1+.42f,z+1.08f},{x2-.201f,y1+.68f,z+1.08f},{x2-.201f,y1+.68f,z+1.38f},{x2-.201f,y1+.42f,z+1.38f},m_facilityTextures.at("keypad_1"),1.3f);
  box({x1,y1,z+2.4f},{x2,y2,z+2.6f},m_bulkhead,.9f);
  quad({mx-.6f,y1+.6f,z+2.395f},{mx+.6f,y1+.6f,z+2.395f},{mx+.6f,y2-.6f,z+2.395f},{mx-.6f,y2-.6f,z+2.395f},released?roofLightOff:roofLight,1.f);
  // After the cable goes, a small emergency lamp by the door is all that is lit,
  // not the whole ceiling panel painted red.
  if(released)box({mx-.12f,y1+.32f,z+2.32f},{mx+.12f,y1+.44f,z+2.4f},emergencyLight,1.8f);
  box({mx-.7f,y1+.3f,z+2.6f},{mx+.7f,y1+.6f,z+2.85f},m_pressureMetal,.8f);box({mx-.7f,y2-.6f,z+2.6f},{mx+.7f,y2-.3f,z+2.85f},m_pressureMetal,.8f);
  box({mx-.25f,y1+.3f,z+2.85f},{mx+.25f,y2-.3f,z+3.05f},m_pressureMetal,.8f);
  // Hoist cables run up the shaft until the brake lets go; then they trail.
  float cableTop=released?z+3.6f:lift.upper+6.f;
  for(float y:{y1+.45f,y2-.45f})box({mx-.03f,y,z+3.05f},{mx+.03f,y+.06f,cableTop},m_metal,.7f);
  for(float x:{x1-.09f,x2+.02f})box({x,(y1+y2)*.5f-.06f,lift.lower-.2f},{x+.07f,(y1+y2)*.5f+.06f,lift.upper+3.f},m_metal,.75f);
 }
#include "SceneElevator.inc"
 for(const auto& e:w.elevators())drawElevator(e);
#include "SceneMachinery.inc"
 auto stripeBand=[&](float left,float right,float centerY,float offset=0.f){
  float halfWidth=(right-left)*m_hazard.height/m_hazard.width*.5f;
  float height=w.floorHeight((left+right)*.5f,centerY)+offset+.009f;
  quad({left,centerY-halfWidth,height},{right,centerY-halfWidth,height},{right,centerY+halfWidth,height},{left,centerY+halfWidth,height},m_hazard,.85f);
 };
 for(auto&door:w.doors())if(!door.swinging){const float halfWidth=door.width()*m_hazard.height/m_hazard.width*.5f;const Vec2 mid=door.centre();const float height=w.floorHeight(mid.x,mid.y)+door.z+.009f;
  doorQuad(door,{door.left,door.y-halfWidth,height},{door.right,door.y-halfWidth,height},{door.right,door.y+halfWidth,height},{door.left,door.y+halfWidth,height},m_hazard,.85f);}
 for(int y=1;y<World::Height-1;++y)for(int x=1;x<World::Width-1;){
  if(w.tile(x,y)!='G'){++x;continue;}
  int start=x;while(x<World::Width-1&&w.tile(x,y)=='G')++x;
  stripeBand(float(start),float(x),y-.18f);
 }
 // Door lintels and signs are geometry in the world, visible along both routes.
 tracePhase("stripes");
 for(auto&door:w.doors()){
  // x, y: the door's own frame (Door::world), x along its span, y across its wall.
  const Vec2 mid=door.centre();
  float x=(door.left+door.right)*.5f,y=door.y-.5f,half=(door.right-door.left)*.5f;
  float base=w.floorHeight(mid.x,mid.y)+door.z;
  if(door.swinging){
   // The frame is static (above). The leaf moves, so it is lit as moving
   // geometry every frame, as locker leaves are: a cached receiver drawn after
   // the frame's shadow budget ran out took ambient alone and went black. Each
   // face is wound outward, so it takes the light on its own side of the wall.
   const float width=door.width(),leafTop=door.swingHeight();
   Vec2 axis=door.leafAxis(door.open),normal{-axis.y,axis.x};
   Vec2 hinge=door.hinge(),edge=hinge+axis*width;
   // What fire has done to it (game/Heat.cpp): black from the foot up, in patches first.
   const heat::State* fire=game.doorHeat(level,int(&door-w.doors().data()));const float charred=fire?std::clamp(1.6f*std::sqrt(fire->burnt),0.f,1.6f):0.f;
   const auto charAt=[&](Point3 p){if(charred<=0)return 1.f;const float up=std::clamp((p.z-base)/leafTop,0.f,1.f),n=.5f+.25f*std::sin((p.x+p.y)*17.f+p.z*7.f)+.25f*std::sin((p.x-p.y)*21.f-p.z*11.f);return 1-.9f*std::clamp(charred*1.5f-up*.75f-n*.45f,0.f,1.f);};
   auto point=[&](Vec2 p,float side,float z){return Point3{p.x+normal.x*side,p.y+normal.y*side,base+z};};
   // A reader (lock 1, a keycard slot) or a power release (lock 3) on the wall
   // beside the latch post, on both faces: its lamp is red (amber, unpowered)
   // while the door is locked and green once it is not, so a locked door reads
   // as locked before the prompt says so.
   if((door.lock==1||door.lock==3)&&length(mid-player.pos)<18.f){
    static const Texture green{1,1,{0xff49c46au}},dark{1,1,{0xff23272au}};
    const bool locked=game.doorLocked(door);const float at=door.hingeRight?door.left-.33f:door.right+.33f;
    for(float side:{-1.f,1.f}){float face=-1;
     for(float d=.02f;d<.66f;d+=.02f){const Vec2 p=door.world(at,door.y+side*d);if(w.fits(p.x,p.y,base+1.2f,.02f,false)){if(d>.03f)face=d-.005f;break;}}
     if(face<0)continue;const float c0=door.y+side*face,c1=door.y+side*(face+.03f);
     doorBox(door,at-.05f,at+.05f,std::min(c0,c1),std::max(c0,c1),base+1.05f,base+1.25f,door.lock==1?dark:m_panelMetal,.9f);
     if(door.lock==1)doorBox(door,at-.03f,at+.03f,std::min(c1,c1+side*.004f),std::max(c1,c1+side*.004f),base+1.10f,base+1.115f,iron,.8f);
     doorBox(door,at-.012f,at+.012f,std::min(c1,c1+side*.006f),std::max(c1,c1+side*.006f),base+1.19f,base+1.215f,locked?(door.lock==3?amber:red):green,1.7f);}
   }
   movingGeometry=true;
   // A shut leaf's jambs sit on the wall's end faces and its faces inside the wall's
   // thickness, so a ray from a corner toward a lamp beyond that jamb started in the
   // wall, and those corners shaded the whole leaf. Light is taken instead at points
   // set .15 in from the jambs, sill and head and .12 out from the leaf's middle (past
   // a 20 cm wall's face), a column every 30 cm, and blended across the face. The leaf
   // is opaque, so only the face on the eye's side is lit and drawn.
   const Point3 lo{std::min(hinge.x,edge.x)-.05f,std::min(hinge.y,edge.y)-.05f,base},hi{std::max(hinge.x,edge.x)+.05f,std::max(hinge.y,edge.y)+.05f,base+leafTop};
   // A door at either end of its swing is furniture: bake it. The cage bars were first, lit at every corner from across the
   // room; then it turned out a ward full of shut doors spent a tenth of the frame polishing its own handles.
   const auto& bent=game.doorDents(level,int(&door-w.doors().data()));std::uint64_t bentKey=0;for(const auto& d:bent)bentKey=bentKey*0x100000001B3ull^std::uint64_t(std::lround(d.depth*4000)+std::lround((d.at.x+d.at.z*7)*512)*4096ll);
   const int slot=(80+int(&door-w.doors().data()))*Game::MaxChunks+level;
   const bool resting=m_gpuFrame&&m_pixelLighting&&!door.breakable()&&!door.glazed()&&!door.boards&&!(fire&&fire->alight)&&(door.open==0||door.open==1);
   if(!resting&&m_gpuFrame)m_gpu->dropStaticCache(slot);
   if(resting&&!m_gpu->beginStaticCache(slot,geometryKey^(door.open==0?17ull:19ull)^(fire?std::uint64_t(std::lround(fire->burnt*64))*0x9e3779b97f4a7c15ull:0ull)^(door.burntOut?0xb492b66fbe98f273ull:0ull)^bentKey)){movingGeometry=false;continue;}
   const auto doorBudget=shadowBudget;
   if(resting){m_staticGeometryBuild=true;movingGeometry=false;shadowBudget=400000;}
   if(door.burntOut){
    // What is left of it: what the hinges still hold, burnt off at a slant.
    static const Texture coal{1,1,{0xff17130fu}};const float wide=std::min(.16f,width*.16f);
    for(float side:{-1.f,1.f}){const Point3 a=point(hinge+axis*.01f,side*.03f,.02f),b=point(hinge+axis*wide,side*.03f,.02f),c=point(hinge+axis*(wide*.45f),side*.03f,leafTop*.574f),d=point(hinge+axis*(wide*.7f),side*.03f,leafTop*.872f),e=point(hinge+axis*.01f,side*.03f,leafTop-.05f);
     if(side<0){quad(a,b,c,e,coal,1.f);quad(c,d,e,e,coal,1.f);}else{quad(b,a,e,c,coal,1.f);quad(d,c,e,e,coal,1.f);}}
    quad(point(hinge+axis*wide,-.03f,.02f),point(hinge+axis*wide,.03f,.02f),point(hinge+axis*(wide*.45f),.03f,leafTop*.574f),point(hinge+axis*(wide*.45f),-.03f,leafTop*.574f),coal,.9f);
   }
   else if(door.leaf==3){
    // The library's panelled leaf, its handle on it, hung by the edge the handle is not at. Lit as the plain leaf below is.
    const auto& mesh=m_facilityMeshes[model::bld_door_wood];const Point3 lowest=mesh.minimum,range=mesh.maximum-mesh.minimum;
    if(resting||(sphereVisible((lo+hi)*.5f,width*.5f+1.2f)&&!hidden(lo,hi))){
     objectLighting=true;objectLight=1;const float eyeSide=resting?0.f:(eye.x-hinge.x)*normal.x+(eye.y-hinge.y)*normal.y;
     static const EntityTraits stain=[]{EntityTraits t;t.tinted=true;t.tint={1.9f,1.35f,.95f};return t;}();   // (as bought it is nearly black, and so is burnt)
     constexpr int Columns=4,Rows=2;struct Lamp {float light=1;NormalLighting lights{};float air=SoftwareRenderer::NoBounceAir;};std::array<std::array<Lamp,Columns*Rows>,2> lamps;
     for(int s=0;s<2;++s){const float side=s?1.f:-1.f;if(eyeSide*side<-.12f)continue;const Point3 out{normal.x*side,normal.y*side,0};
      for(int k=0;k<Columns*Rows;++k){auto& l=lamps[size_t(s)][size_t(k)];const auto at=point(hinge+axis*std::clamp(width*(float(k%Columns)+.5f)/Columns,.15f,width-.15f),side*.12f,.6f+1.15f*float(k/Columns));
       l.light=illumination(at,out);l.air=illuminationAir;l.lights=normalLightingAt(at);}}
     for(const auto& face:mesh.triangles){auto f=face;Point3 middle{};float away=0;
      for(auto& v:f.v){const float a=(1-(v.p.x-lowest.x)/range.x)*width,across=v.p.z*1.45f,up=(v.p.y-lowest.y)/range.y*leafTop;away+=across;v.p=point(hinge+axis*a,across,up);middle=middle+Point3{a,across,up}*(1/3.f);}
      // (Its mirror image, turned: which way each face winds is settled by which way the mesh's own faced.)
      Point3 n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);const Point3 out{-n.x*axis.x+n.z*normal.x,-n.x*axis.y+n.z*normal.y,n.y};const float size=std::sqrt(out.x*out.x+out.y*out.y+out.z*out.z);if(size<1e-9f)continue;
      const Point3 wound=cross3(f.v[1].p-f.v[0].p,f.v[2].p-f.v[0].p);if(wound.x*out.x+wound.y*out.y+wound.z*out.z<0)std::swap(f.v[1],f.v[2]);
      const float facing=(out.x*normal.x+out.y*normal.y)/size;const int s=std::fabs(facing)>.1f?facing>0:away>0;if(eyeSide*(s?1.f:-1.f)<-.12f)continue;
      const auto& l=lamps[size_t(s)][size_t(std::clamp(int(middle.x/width*Columns),0,Columns-1)+(middle.z>leafTop*.5f?Columns:0))];
      for(auto& v:f.v)v.light*=l.light*charAt(v.p)*(.72f+.28f*std::fabs(facing));
      if(resting)objectAir=l.air;NormalLighting lights=l.lights;const Point3 seat=point(hinge+axis*middle.x,middle.y,middle.z);const Point3 unit=out*(1/size);lights.surfaceNormal=cameraPoint(seat+unit,game)-cameraPoint(seat,game);objectNormalLighting=&lights;
      tri(f.v[0],f.v[1],f.v[2],lookedTexture(model::bld_door_wood,face.part,&stain),1.f);}
     objectNormalLighting=nullptr;objectLighting=false;objectAir=SoftwareRenderer::NoBounceAir;}
   }
   else if(door.glazed()){
    // Enamel to the waist, a rail over the head, a stile each side, and between them the pane, or what is left of it.
    if(sphereVisible((lo+hi)*.5f,width*.5f+1.2f)&&!hidden(lo,hi)){
     const float eyeSide=(eye.x-hinge.x)*normal.x+(eye.y-hinge.y)*normal.y;const float foot=Door::GlassFoot,head=door.glassHead(),stile=Door::GlassStile;
     objectLighting=true;objectLight=1;
     auto sheet=[&](float side,float a0,float a1,float z0,float z1){if(eyeSide*side<-.12f)return;const Point3 out{normal.x*side,normal.y*side,0};
      const auto at=point(hinge+axis*std::clamp((a0+a1)*.5f,.15f,width-.15f),side*.12f,std::clamp((z0+z1)*.5f,.15f,leafTop-.15f));NormalLighting lights=normalLightingAt(at);lights.surfaceNormal=cameraPoint(at+out,game)-cameraPoint(at,game);objectNormalLighting=&lights;
      const float l=side<0?a0:a1,r=side<0?a1:a0,lit=illumination(at,out);auto V=[&](float a,float z){const auto p=point(hinge+axis*a,side*.045f,z);return MeshVertex{p,a*.5f,(leafTop-z)*.5f,lit*charAt(p)};};
      const auto a=V(l,z0),b=V(r,z0),c=V(r,z1),d=V(l,z1);tri(a,b,c,doorLeaf,1.f);tri(a,c,d,doorLeaf,1.f);objectNormalLighting=nullptr;};
     for(float side:{-1.f,1.f}){sheet(side,0,width*.5f,0,foot);sheet(side,width*.5f,width,0,foot);sheet(side,0,width,head,leafTop);sheet(side,0,stile,foot,head);sheet(side,width-stile,width,foot,head);}
     if((eye.x-edge.x)*axis.x+(eye.y-edge.y)*axis.y>0){const float lit=illumination(point(hinge+axis*(width-.15f),0,leafTop*.5f),{axis.x,axis.y,0})*.9f;
      const MeshVertex a{point(edge,-.045f,0),0,leafTop*.5f,lit},b{point(edge,.045f,0),.045f,leafTop*.5f,lit},c{point(edge,.045f,leafTop),.045f,0,lit},d{point(edge,-.045f,leafTop),0,0,lit};tri(a,b,c,doorLeaf,1.f);tri(a,c,d,doorLeaf,1.f);}
     objectLighting=false;
     // The thickness of the frame round the hole, seen from whichever side.
     auto G=[&](float a,float s,float z){return point(hinge+axis*a,s,z);};
     auto both=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture& t,float light){quad(a,b,c,d,t,light);quad(d,c,b,a,t,light);};
     both(G(stile,-.045f,foot),G(width-stile,-.045f,foot),G(width-stile,.045f,foot),G(stile,.045f,foot),doorLeaf,.8f);both(G(stile,-.045f,head),G(width-stile,-.045f,head),G(width-stile,.045f,head),G(stile,.045f,head),doorLeaf,.6f);
     both(G(stile,-.045f,foot),G(stile,.045f,foot),G(stile,.045f,head),G(stile,-.045f,head),doorLeaf,.7f);both(G(width-stile,-.045f,foot),G(width-stile,.045f,foot),G(width-stile,.045f,head),G(width-stile,-.045f,head),doorLeaf,.7f);
     if(!door.glassOut){// lit like the windows beside it, or it is a door with a very clean hole in it
      const float side=eyeSide<0?-1.f:1.f,a0=side<0?stile:width-stile,a1=side<0?width-stile:stile;const Point3 out{normal.x*side,normal.y*side,0},at=point(hinge+axis*(width*.5f),side*.12f,(foot+head)*.5f);
      NormalLighting lights=normalLightingAt(at);lights.surfaceNormal=cameraPoint(at+out,game)-cameraPoint(at,game);objectLighting=true;objectNormalLighting=&lights;
      const float lit=std::max(.35f,illumination(at,out));auto V=[&](float a,float z,float u,float v){return MeshVertex{G(a,0,z),u,v,lit};};const auto p=V(a0,foot,0,0),q=V(a1,foot,1,0),s=V(a1,head,1,1),t=V(a0,head,0,1);const Texture& sheetGlass=leafPane?*leafPane:m_glassTexture;
      tri(p,q,s,sheetGlass,1.05f);tri(p,s,t,sheetGlass,1.05f);objectNormalLighting=nullptr;objectLighting=false;}
     else{// teeth: what the putty kept
      const unsigned seed=unsigned(door.left*64)*131u+unsigned(door.y*64)*977u;const float span=width-stile*2,tall=head-foot;
      for(int k=0;k<11;++k){const unsigned h=(seed+unsigned(k)*7919u)*2654435761u;const float at=float(h>>20&255)/255.f,len=.05f+.13f*float(h>>12&255)/255.f,half=.04f+.05f*float(h>>4&255)/255.f;const int edgeOf=k%4;
       const bool level=edgeOf<2;const float run=level?span:tall,mid1=std::clamp(at*run,half,run-half);
       auto place=[&](float along,float in){return level?G(stile+along,0,edgeOf==0?foot+in:head-in):G(edgeOf==2?stile+in:width-stile-in,0,foot+along);};
       const Point3 a=place(mid1-half,0),b=place(mid1+half,0),c=place(mid1+half*(at-.5f),len);both(a,b,c,c,m_glassTexture,1.2f);}}
    }
   }
   else if(door.leaf==1){
    // A grille gate (Door::seeThrough): a flat-bar frame, rails at the foot, the
    // lock and the head, and round bars every 12 cm, each strip faced on both sides.
    auto strip=[&](float a0,float a1,float z0,float z1,float t){
     quad(point(hinge+axis*a0,-t,z0),point(hinge+axis*a1,-t,z0),point(hinge+axis*a1,-t,z1),point(hinge+axis*a0,-t,z1),iron,1.f);
     quad(point(hinge+axis*a1,t,z0),point(hinge+axis*a0,t,z0),point(hinge+axis*a0,t,z1),point(hinge+axis*a1,t,z1),iron,1.f);
     quad(point(hinge+axis*a1,-t,z0),point(hinge+axis*a1,t,z0),point(hinge+axis*a1,t,z1),point(hinge+axis*a1,-t,z1),iron,.9f);
     quad(point(hinge+axis*a0,t,z0),point(hinge+axis*a0,-t,z0),point(hinge+axis*a0,-t,z1),point(hinge+axis*a0,t,z1),iron,.9f);};
    for(float rail:{0.f,1.02f,leafTop-.07f})strip(0,width,rail,rail+.07f,.03f);if(leafTop>3.2f)strip(0,width,leafTop*.72f,leafTop*.72f+.07f,.03f);
    strip(0,.06f,0,leafTop,.035f);strip(width-.06f,width,0,leafTop,.035f);
    const int bars=std::max(2,int((width-.12f)/.12f));
    for(int b=1;b<bars;++b){const float a=.06f+(width-.12f)*float(b)/bars;strip(a-.012f,a+.012f,.07f,leafTop-.07f,.012f);}
   }
   else if(resting||(sphereVisible((lo+hi)*.5f,width*.5f+1.2f)&&!hidden(lo,hi))){
    const float eyeSide=resting?0.f:(eye.x-hinge.x)*normal.x+(eye.y-hinge.y)*normal.y;const int columns=std::clamp(int(std::ceil(width/.3f)),3,6);constexpr int rows=2;
    objectLighting=true;objectLight=1;
    for(float side:{-1.f,1.f}){if(eyeSide*side<-.12f)continue;
     const Point3 out{normal.x*side,normal.y*side,0};std::array<MeshVertex,7*(rows+1)> grid;
     // Wound outward: the - face runs hinge to edge, the + face edge to hinge.
     auto along=[&](float x){return (side<0?x/columns:1-x/columns)*width;};
     auto sample=[&](float at,float z){return point(hinge+axis*std::clamp(at,.15f,width-.15f),side*.12f,std::clamp(z,.15f,leafTop-.15f));};
     for(int y=0;y<=rows;++y)for(int x=0;x<=columns;++x){const float z=leafTop*y/rows;
      grid[size_t(y*(columns+1)+x)]={point(hinge+axis*along(float(x)),side*.045f,z),float(x)/columns*width*.5f,(1-float(y)/rows)*leafTop*.5f,illumination(sample(along(float(x)),z),out)*charAt(point(hinge+axis*along(float(x)),0,z))};}
     if(resting)objectAir=illuminationAir;
     if(!bent.empty()){
      // Bent: the same light, over a leaf cut fine enough to crease.
      const int fine=columns*5;constexpr int tall=22;std::vector<MeshVertex> cut(size_t((fine+1)*(tall+1)));
      for(int y=0;y<=tall;++y)for(int x=0;x<=fine;++x){const float fx=float(x)/fine*columns,fy=float(y)/tall*rows,z=leafTop*float(y)/tall;const int cx=std::min(int(fx),columns-1),cy=std::min(int(fy),rows-1);const float u=fx-cx,v=fy-cy;
       auto lit=[&](int i,int j){return grid[size_t(j*(columns+1)+i)].light;};float dark=0;const Point3 q=dents::bend(bent,{along(fx),0,z},&dark);
       cut[size_t(y*(fine+1)+x)]={point(hinge+axis*q.x,side*.045f+q.y,q.z),fx/columns*width*.5f,(1-float(y)/tall)*leafTop*.5f,((lit(cx,cy)*(1-u)+lit(cx+1,cy)*u)*(1-v)+(lit(cx,cy+1)*(1-u)+lit(cx+1,cy+1)*u)*v)*(1-.35f*dark)};}
      for(int x=0;x<fine;++x){const auto centre=sample(along((x+.5f)/5),leafTop*.5f);static thread_local NormalLighting lights;if(x%5==0||x==0)lights=normalLightingAt(centre);
       for(int y=0;y<tall;++y){const size_t i=size_t(y*(fine+1)+x);const auto &a=cut[i],&b=cut[i+1],&c=cut[i+size_t(fine)+2],&d=cut[i+size_t(fine)+1];Point3 n=cross3(b.p-a.p,d.p-a.p);const float l=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);n=l>1e-9f?n*(1/l):out;if(n.x*out.x+n.y*out.y<0)n=n*-1.f;
        lights.surfaceNormal=cameraPoint(centre+n,game)-cameraPoint(centre,game);objectNormalLighting=&lights;tri(a,b,c,doorLeaf,1.f);tri(a,c,d,doorLeaf,1.f);}}
      objectNormalLighting=nullptr;continue;}
     for(int x=0;x<columns;++x){const auto centre=sample(along(x+.5f),leafTop*.5f);NormalLighting lights=normalLightingAt(centre);lights.surfaceNormal=cameraPoint(centre+out,game)-cameraPoint(centre,game);objectNormalLighting=&lights;
      for(int y=0;y<rows;++y){const size_t i=size_t(y*(columns+1)+x);tri(grid[i],grid[i+1],grid[i+columns+2],doorLeaf,1.f);tri(grid[i],grid[i+columns+2],grid[i+columns+1],doorLeaf,1.f);}}
     objectNormalLighting=nullptr;
    }
    // The free edge, by the light at the leaf's last column on each side.
    if(resting||(eye.x-edge.x)*axis.x+(eye.y-edge.y)*axis.y>0){float lit[2];for(int s=0;s<2;++s)lit[s]=illumination(point(hinge+axis*(width-.15f),s?.12f:-.12f,leafTop*.5f),{axis.x,axis.y,0})*.9f;
     const MeshVertex a{point(edge,-.045f,0),0,leafTop*.5f,lit[0]},b{point(edge,.045f,0),.045f,leafTop*.5f,lit[1]},c{point(edge,.045f,leafTop),.045f,0,lit[1]},d{point(edge,-.045f,leafTop),0,0,lit[0]};
     tri(a,b,c,doorLeaf,1.f);tri(a,c,d,doorLeaf,1.f);}
    objectLighting=false;objectAir=SoftwareRenderer::NoBounceAir;
   }
   if(door.boards&&!door.broken&&sphereVisible((lo+hi)*.5f,width*.5f+1.2f)){
    // Nailed across the frame, not the leaf: whoever did it was on this side and in a hurry, so none of them is level.
    const Texture& timber=facilityTexture(15,0);const float side=door.swing<0?-1.f:1.f;
    for(int i=0;i<door.boards;++i){const float z=Door::boardHeight(i),lean=.035f*float((i*37+int(door.left*8))%5-2),c0=door.y+side*(.05f+.006f*float(i&1)),c1=c0+side*.03f,a0=door.left-.02f,a1=door.right+.02f;
     auto B=[&](float a,float c,float up){return door.world(a,c,base+z+up+lean*((a-door.left)/std::max(.1f,width)-.5f)*2.f);};
     auto both=[&](Point3 a,Point3 b,Point3 c,Point3 d,float light){quad(a,b,c,d,timber,light,{width,1.f});quad(d,c,b,a,timber,light,{width,1.f});};const float h=Door::BoardHalf;
     both(B(a0,c1,-h),B(a1,c1,-h),B(a1,c1,h),B(a0,c1,h),1.f);both(B(a0,c0,-h),B(a1,c0,-h),B(a1,c0,h),B(a0,c0,h),1.f);both(B(a0,c0,h),B(a1,c0,h),B(a1,c1,h),B(a0,c1,h),1.1f);both(B(a0,c0,-h),B(a1,c0,-h),B(a1,c1,-h),B(a0,c1,-h),.75f);
     for(float a:{a0+.07f,a1-.07f})for(float up:{-.035f,.04f}){const Point3 n0=B(a-.006f,c1+side*.003f,up-.006f),n1=B(a+.006f,c1+side*.003f,up-.006f),n2=B(a+.006f,c1+side*.003f,up+.006f),n3=B(a-.006f,c1+side*.003f,up+.006f);quad(n0,n1,n2,n3,iron,.8f);quad(n3,n2,n1,n0,iron,.8f);}}
   }
   // Its ironmongery, in the leaf's own frame (a from the hinge, s off the leaf's
   // middle toward `normal`), so it turns with the leaf: a lever on a rose at the
   // latch edge on both faces, a kick plate low on both faces, three hinge
   // knuckles on the hinge edge, and a key cylinder under the lever of a door
   // that locks with a key (lock 2, or any lockable leaf that shows no reader).
   auto part=[&](float a0,float a1,float s0,float s1,float z0,float z1,const Texture&t,float light){
    auto P=[&](float a,float s,float z){return point(hinge+axis*a,s,z);};
    quad(P(a0,s0,z0),P(a1,s0,z0),P(a1,s0,z1),P(a0,s0,z1),t,light);quad(P(a1,s1,z0),P(a0,s1,z0),P(a0,s1,z1),P(a1,s1,z1),t,light);
    quad(P(a1,s0,z0),P(a1,s1,z0),P(a1,s1,z1),P(a1,s0,z1),t,light*.9f);quad(P(a0,s1,z0),P(a0,s0,z0),P(a0,s0,z1),P(a0,s1,z1),t,light*.9f);
    quad(P(a0,s0,z1),P(a1,s0,z1),P(a1,s1,z1),P(a0,s1,z1),t,light*1.1f);quad(P(a0,s1,z0),P(a1,s1,z0),P(a1,s0,z0),P(a0,s0,z0),t,light*.8f);};
   if(door.leaf!=1&&!door.burntOut&&(resting||sphereVisible((lo+hi)*.5f,width*.5f+1.2f))){
    const float latchAt=width-.085f;
    // Satin stainless for the lever, rose and kick plate; brass for a key cylinder.
    static const Texture satin=[]{Texture t{1,1,{0xff7f8a94u}};t.glossStrength=.4f;return t;}(),plate=[]{Texture t{1,1,{0xffa7adb2u}};t.glossStrength=.4f;return t;}(),brass=[]{Texture t{1,1,{0xffb89a5cu}};t.glossStrength=.5f;return t;}();
    for(float side:{-1.f,1.f}){auto off=[&](float a,float b){return side<0?std::pair{-b,-a}:std::pair{a,b};};
     if(door.leaf!=3){
     {auto [s0,s1]=off(.045f,.058f);part(latchAt-.035f,latchAt+.035f,s0,s1,.98f,1.10f,satin,1.f);}
     {auto [s0,s1]=off(.058f,.082f);part(latchAt-.15f,latchAt+.012f,s0,s1,1.025f,1.05f,satin,1.05f);}
     {auto [s0,s1]=off(.044f,.053f);part(.03f,width-.03f,s0,s1,.02f,.27f,plate,.95f);}}
     if(door.lock==2||(door.lock==0&&(door.requireState||door.requireEnemiesClear||door.requireControl))){auto [s0,s1]=off(.045f,.06f);part(latchAt-.022f,latchAt+.022f,s0,s1,.86f,.92f,brass,1.f);}
    }
    for(float z:{.22f,leafTop*.477f,leafTop-.33f})part(-.012f,.02f,-.035f,.035f,z,z+.11f,satin,.85f);
   }
   if(resting){m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=doorBudget;}
   movingGeometry=false;continue;
  }
  float headerTop=std::min(base+door.headFoot()+.5f,w.ceilingHeight(mid.x,mid.y)),headerBottom=std::min(base+door.headFoot(),headerTop-.44f);
  if(door.leaf!=1){const float foot=base-.1f,head=std::max(base+door.headFoot()+2.5f,w.ceilingHeight(mid.x,mid.y));if(!sphereVisible({mid.x,mid.y,(foot+head)*.5f},std::hypot(half+.6f,1.2f,(head-foot)*.5f)))continue;}
  // Shut or up, the whole of it (leaf, header, jambs, switches) is one baked thing until it moves.
  const int slot=(80+int(&door-w.doors().data()))*Game::MaxChunks+level;
  const bool resting=m_gpuFrame&&m_pixelLighting&&(door.open==0||door.open==1);
  if(!resting&&m_gpuFrame)m_gpu->dropStaticCache(slot);
  const auto& bent=game.doorDents(level,int(&door-w.doors().data()));std::uint64_t bentKey=0;for(const auto& d:bent)bentKey=bentKey*0x100000001B3ull^std::uint64_t(std::lround(d.depth*4000)+std::lround((d.at.x+d.at.z*7)*512)*4096ll);
  if(resting&&!m_gpu->beginStaticCache(slot,(geometryKey^(door.open==0?23ull:29ull)^(door.opening?0x9e3779b97f4a7c15ull:0ull)^bentKey)*1099511628211ull))continue;
  const auto doorBudget=shadowBudget;if(resting){m_staticGeometryBuild=true;shadowBudget=400000;}
  // A grille gate with no wall a tile deep beside it (a cage's) stands in its own slim frame: no wall header over it.
  const bool freeGate=door.leaf==1&&[&]{for(float side:{door.left-.25f,door.right+.25f}){const Vec2 p=door.world(side,door.y+.5f);if(!w.fits(p.x,p.y,base+1.5f,.02f,false))return false;}return true;}();
  if(freeGate)doorBox(door,x-half,x+half,y-.04f,y+.04f,base+door.headFoot(),base+door.headFoot()+.08f,iron,.9f);
  else doorBox(door,x-half,x+half,y-.12f,y+1.12f,headerBottom,headerTop,m_metal,.8f);
  // Where the walls either side go on above the frame, so does the wall over the door: as thick as they are, as high as
  // they are, in what they are made of (World::doorHead). A door standing free gets its frame and nothing else.
  if(const auto head=freeGate?World::DoorHead{}:w.doorHead(door)){
   const Structure* on=head.structure>=0?&w.structures()[size_t(head.structure)]:nullptr;const float front=door.y+head.front,back=door.y+head.back;
   if(on&&!on->layerSurface){setTurn(on->turn);doorBox(door,x-half,x+half,front,back,head.bottom,head.top,structureTexture(*on),1.05f);setTurn(0);}
   else{
    const Texture& fill=wallFinish?(wallFinish->wall->above?*wallFinish->wall->above:*wallFinish->wall):m_pressureWallTop;
    for(float face:{front,back}){const auto q=doorFace(door,{x-half,face,head.bottom},{x+half,face,head.bottom},{x+half,face,head.top},{x-half,face,head.top});
     if(wallFinish)finishQuad(q[0],q[1],q[2],q[3],fill,.9f,wallFinish->wall->above?finishRepeat(fill):wallFinish->wallRepeat);
     else quad(q[0],q[1],q[2],q[3],fill,.9f,{half*.5f,(head.top-head.bottom)/3.f});
    }
    if(!head.toRoof)doorBox(door,x-half,x+half,front,back,head.top-.01f,head.top,fill,.9f);
   }
   if(head.bottom<headerTop+.01f)doorBox(door,x-half,x+half,front,back,headerTop-.004f,headerTop+.02f,m_metal,.8f);
  }
  float bottom=base+door.open*door.liftHeight();
  if(door.leaf==1){
   // A steel grille gate: a flat-bar frame with rails at the foot, the lock and
   // the head, and round bars every 12 cm. It rises like a bulkhead; sight and
   // sound pass between the bars (World::doorBlocks with sight).
   const float l=door.left,r=door.right,top=bottom+door.slabHeight();
   for(float rail:{bottom,bottom+1.02f,top-.07f})doorBox(door,l,r,door.y-.035f,door.y+.035f,rail,rail+.07f,iron,1.f);
   for(float post:{l,r-.06f})doorBox(door,post,post+.06f,door.y-.04f,door.y+.04f,bottom,top,iron,1.f);
   const int bars=std::max(2,int((r-l-.12f)/.12f));
   for(int b=1;b<bars;++b){const float bx=l+.06f+(r-l-.12f)*float(b)/bars;doorBox(door,bx-.012f,bx+.012f,door.y-.012f,door.y+.012f,bottom+.07f,top-.07f,iron,.95f);}
  }else{
   if(bent.empty())doorBox(door,door.left,door.right,door.y-.11f,door.y+.11f,bottom,bottom+door.slabHeight(),door.leaf==2?doorLeaf:m_bulkhead,1.f);
   else{
    // Bent: its edges as they were, its two faces cut fine and pushed in, the hazard band painted on and bent with them.
    const Texture& skin=door.leaf==2?doorLeaf:m_bulkhead;const float l=door.left,r=door.right,wide=r-l,top=bottom+door.slabHeight(),band=door.leaf==2?0.f:wide*m_hazard.height/m_hazard.width;
    for(float e:{l+.001f,r-.001f})doorBox(door,e-.001f,e+.001f,door.y-.11f,door.y+.11f,bottom,top,skin,1.f);for(float z:{bottom+.001f,top-.001f})doorBox(door,l,r,door.y-.11f,door.y+.11f,z-.001f,z+.001f,skin,1.f);
    // Lit at a few points off each face and blended, as a swinging leaf is: a shadow ray for every crease went through the
    // whole budget by waist height and left the rest of the door black.
    objectLighting=true;objectLight=1;if(resting)objectAir=illuminationAir;
    const Vec2 per=finishRepeat(skin),repeat=per.x>0?Vec2{wide/per.x,door.slabHeight()/per.y}:Vec2{wide,door.slabHeight()};const Vec2 facing=door.normal();
    for(float side:{-1.f,1.f}){const Point3 out{facing.x*side,facing.y*side,0};constexpr int C=5,R=4;float lit[C+1][R+1];
     auto off=[&](float x,float z){return door.world(l+std::clamp(x,.15f,wide-.15f),door.y+side*.2f,bottom+std::clamp(z,.12f,door.slabHeight()-.12f));};
     for(int i=0;i<=C;++i)for(int j=0;j<=R;++j)lit[i][j]=illumination(off(wide*i/C,door.slabHeight()*j/R),out);
     auto light=[&](float x,float z){const float fx=std::clamp(x/wide,0.f,1.f)*C,fz=std::clamp(z/door.slabHeight(),0.f,1.f)*R;const int i=std::min(int(fx),C-1),j=std::min(int(fz),R-1);const float u=fx-i,v=fz-j;return (lit[i][j]*(1-u)+lit[i+1][j]*u)*(1-v)+(lit[i][j+1]*(1-u)+lit[i+1][j+1]*u)*v;};
     auto sheet=[&](float away,float z0,float z1,int across,int up,const Texture& t,Vec2 uv){for(int x=0;x<across;++x){const Point3 centre=off(wide*(side<0?1-(x+.5f)/across:(x+.5f)/across),1.24f);NormalLighting lights=normalLightingAt(centre);
       for(int y=0;y<up;++y){std::array<MeshVertex,4> v;for(int k=0;k<4;++k){const float fx=float(x+(k==1||k==2))/across,fy=float(y+(k>1))/up,at=(side<0?1-fx:fx)*wide,z=z0+(z1-z0)*fy;float dark=0;const Point3 q=dents::bend(bent,{at,0,z},&dark);
         v[size_t(k)]={door.world(l+q.x,door.y+side*away+q.y,bottom+q.z),fx*uv.x,(1-fy)*uv.y,light(at,z)*(1-.35f*dark)};}
        Point3 n=cross3(v[1].p-v[0].p,v[3].p-v[0].p);const float size=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);n=size>1e-9f?n*(1/size):out;const bool wound=n.x*out.x+n.y*out.y>0;if(!wound)n=n*-1.f;
        lights.surfaceNormal=cameraPoint(centre+n,game)-cameraPoint(centre,game);objectNormalLighting=&lights;
        if(wound){tri(v[0],v[1],v[2],t,1.f);tri(v[0],v[2],v[3],t,1.f);}else{tri(v[0],v[2],v[1],t,1.f);tri(v[0],v[3],v[2],t,1.f);}}objectNormalLighting=nullptr;}};
     sheet(.11f,0,door.slabHeight(),24,28,skin,repeat);if(band>0)sheet(.115f,.2f,.2f+band,24,5,m_hazard,{1,1});}
    objectNormalLighting=nullptr;objectLighting=false;objectAir=SoftwareRenderer::NoBounceAir;
   }
   // A painted panel is a clinic or office door: no hazard band across it.
   if(door.leaf!=2&&bent.empty()){float stripeHeight=(door.right-door.left)*m_hazard.height/m_hazard.width;
    doorQuad(door,{door.right,door.y-.115f,bottom+.20f},{door.left,door.y-.115f,bottom+.20f},{door.left,door.y-.115f,bottom+.20f+stripeHeight},{door.right,door.y-.115f,bottom+.20f+stripeHeight},m_hazard,.95f);
    doorQuad(door,{door.left,door.y+.115f,bottom+.20f},{door.right,door.y+.115f,bottom+.20f},{door.right,door.y+.115f,bottom+.20f+stripeHeight},{door.left,door.y+.115f,bottom+.20f+stripeHeight},m_hazard,.95f);}
  }
  for(float jamb:{door.left,door.right}){if(freeGate)doorBox(door,jamb-.03f,jamb+.03f,y-.04f,y+.04f,base,base+2.58f,iron,.9f);
   else doorBox(door,jamb-.055f,jamb+.055f,y-.08f,y+1.08f,base,base+2.75f,m_panelMetal,.85f);}
  // Switch housings attach to the fixed wall on both sides, never to the moving leaf.
  for(float side:{-1.f,1.f}){const float switchX=door.left-.25f;
   float h=base;
   // Mount on the real face of the wall beside the opening, however thick it
   // is; where there is no wall there is no switch, rather than one in the air.
   float face=door.y;bool wallThere=false;
   for(float d=.02f;d<.66f;d+=.02f){const Vec2 probe=door.world(switchX,door.y+side*d);if(w.fits(probe.x,probe.y,h+1.05f,.02f,false)){face=door.y+side*(d-.005f);wallThere=d>.03f;break;}}
   if(!wallThere)continue;
   doorBox(door,switchX-.17f,switchX+.17f,face-.035f,face+.035f,h+.86f,h+1.27f,m_panelMetal,.9f);
   if(side<0)doorQuad(door,{switchX+.14f,face-.04f,h+.89f},{switchX-.14f,face-.04f,h+.89f},{switchX-.14f,face-.04f,h+1.24f},{switchX+.14f,face-.04f,h+1.24f},m_terminalTexture,.85f);
   else doorQuad(door,{switchX-.14f,face+.04f,h+.89f},{switchX+.14f,face+.04f,h+.89f},{switchX+.14f,face+.04f,h+1.24f},{switchX-.14f,face+.04f,h+1.24f},m_terminalTexture,.85f);
   doorBox(door,switchX-.025f,switchX+.025f,face+side*.042f-.005f,face+side*.042f+.005f,h+1.17f,h+1.20f,door.opening?blue:amber,1.55f);
  }
  // Doors carry no area-name plates: title cards announce areas. Only an
  // explicit notice (a door that says why it is shut) is bolted to the header.
  if(door.sign>=CampaignChunkCount&&door.sign<CampaignChunkCount+int(m_noticeSigns.size())){const auto& notice=m_noticeSigns[size_t(door.sign-CampaignChunkCount)];
   float plateHalf=std::min(.8f,half-.05f),plateTop=headerBottom+.06f+plateHalf*2.f/3.56f;
   doorQuad(door,{x+plateHalf,y-.125f,headerBottom+.06f},{x-plateHalf,y-.125f,headerBottom+.06f},{x-plateHalf,y-.125f,plateTop},{x+plateHalf,y-.125f,plateTop},notice,.9f);
   doorQuad(door,{x-plateHalf,y+1.125f,headerBottom+.06f},{x+plateHalf,y+1.125f,headerBottom+.06f},{x+plateHalf,y+1.125f,plateTop},{x-plateHalf,y+1.125f,plateTop},notice,.9f);}
  if(resting){m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=doorBudget;}
 }
 tracePhase("doors");
 for(const auto&p:w.props())if(!m_gpuFrame||onLift(p.position)){Mesh* meshes[]={&m_pumpMesh,&m_compressorMesh,&m_pipeMesh,&m_gateMesh};Texture* textures[]={&m_pumpTexture,&m_compressorTexture,&m_pipeTexture,&m_gateTexture};prop(*meshes[p.kind],*textures[p.kind],p.position.x,p.position.y,p.height,p.yaw,p.footprint,w.floorHeight(p.position.x,p.position.y)+p.base);}
 // Original square fixture proportions, with its top 2 cm below its support.
 movingGeometry=false;
 fixedMounts();
 for(const auto&light:w.lights()){
  if(light.mount!=WorldLightMount::Ceiling)continue;
  movingGeometry=w.hasLift()&&&light==&w.lights().back();
  // Switchable housings draw per frame: their glow follows the lamp's power.
  size_t index=size_t(&light-w.lights().data());
  if(cacheCeilingLamps&&!movingGeometry&&(!lampSwitchable[index]||lampResting[index]))continue;
  if(!movingGeometry&&light.fitting<0&&!sphereVisible({light.position.x,light.position.y,light.z},.6f)&&!sphereVisible({light.position.x,light.position.y,(light.z+mountOf(light))*.5f},std::fabs(mountOf(light)-light.z)*.5f+.4f))continue;
  ceilingLamp(light,movingGeometry?lampMount(light):mountOf(light),movingGeometry?w.liftLampPower():lampPower(index));
 }
 tracePhase("ceiling");
 movingGeometry=false;m_emissionScale=1.f;
 tracePhase("fittings");
 // The rigged one, every frame (where the others are drawn each frame, the loop below has it).
 // A summoned skinbot has no fixture: drawn where it has walked to, as a placed one is.
 if(staticFixtures&&!m_staticGeometryBuild&&!m_farChunk&&level==game.level()&&game.skinbotSummoned()&&!game.animStandsIn(level,-1))if(const auto*walker=game.skinbotWalker()){const bool was=movingGeometry;movingGeometry=true;
  facility(skinbot::Model,walker->x,walker->y,walker->z,2.36f,3.10f,2.4f,walker->yaw);movingGeometry=was;}
 // Authored animations' models: any model of the library, moved, turned, tipped and sized by its keys.
 if(staticFixtures&&!m_staticGeometryBuild&&!m_farChunk)for(const auto&puppet:game.animPuppets(level))if(puppet.rig==AnimRig::Model&&puppet.index>=0&&puppet.index<FacilityModelCount){
  const auto&mesh=m_facilityMeshes[puppet.index];const Point3 range=mesh.maximum-mesh.minimum;const auto&size=puppet.pose.size;
  const bool was=movingGeometry;movingGeometry=true;modelPitch=puppet.pose.pitch;modelRoll=puppet.pose.roll;
  facilityLook=puppet.look.get();   // tint= on its ANIM_SPAWN
  facility(puppet.index,puppet.pos.x,puppet.pos.y,puppet.z,range.x*puppet.scale*size[0],range.z*puppet.scale*size[2],range.y*puppet.scale*size[1],kPi*.5f-puppet.yaw);facilityLook=nullptr;
  modelPitch=modelRoll=0;movingGeometry=was;
  // A car with no shadow is a car on a string. The sun's, out of doors; the shade right under it anywhere else.
  const Point3 body{range.x*puppet.scale*size[0],range.y*puppet.scale*size[1],range.z*puppet.scale*size[2]};const float reach=std::max(body.x,body.z)+body.y;
  if(!turned()&&mesh.triangles.size()<6000&&reach<14&&puppet.z<w.floorHeight(puppet.pos.x,puppet.pos.y)+6&&cameraPoint({puppet.pos.x,puppet.pos.y,puppet.z},game).z>-reach&&cameraPoint({puppet.pos.x,puppet.pos.y,puppet.z},game).z<45){
   const Point3 way=w.outdoors()&&sun.intensity>0&&sun.direction.z>.25f?sun.direction:Point3{0,0,1};
   filmBegin({puppet.pos.x+way.x*60,puppet.pos.y+way.y*60,puppet.z+way.z*60},puppet.pos,puppet.z,reach);film.fades=false;film.strength=1;
   if(std::fabs(puppet.z-film.floor)<.3f){film.floor=std::max(film.floor,puppet.z);film.level=true;}   // on the tarmac it stands on
   const float turn=kPi*.5f-puppet.yaw,cs=std::cos(turn),sn=std::sin(turn);const Point3 mid=(mesh.minimum+mesh.maximum)*.5f;
   for(auto face:mesh.triangles){for(auto& v:face.v){const Point3 p{(v.p.x-mid.x)*puppet.scale*size[0],(v.p.y-mesh.minimum.y)*puppet.scale*size[1],(v.p.z-mid.z)*puppet.scale*size[2]};v.p={puppet.pos.x+p.x*cs+p.z*sn,puppet.pos.y-p.x*sn+p.z*cs,puppet.z+p.y};}filmFace(face);}
   filmEnd();}}
 // Authored animations' skinbots: posed from their keys, limb by limb (Animation.h).
 if(staticFixtures&&!m_staticGeometryBuild&&!m_farChunk)for(const auto&puppet:game.animPuppets(level))if(puppet.rig==AnimRig::Skinbot){
  skinbot::Walker posed;posed.curse.on=false;posed.x=puppet.pos.x;posed.y=puppet.pos.y;posed.z=puppet.z;posed.yaw=kPi*.5f-puppet.yaw;posed.pitch=puppet.pose.pitch;posed.roll=puppet.pose.roll;
  posed.curse.headYaw=-puppet.pose.head[0];posed.curse.headPitch=puppet.pose.head[1];posed.curse.headRoll=puppet.pose.head[2];
  const Vec2 forward{std::cos(puppet.yaw),std::sin(puppet.yaw)},right{-std::sin(puppet.yaw),std::cos(puppet.yaw)};
  for(int leg=0;leg<skinbot::LegCount;++leg){const auto&key=puppet.pose.limb[size_t(leg)];skinbot::W tip=posed.home(leg);
   tip.x+=right.x*key[0]+forward.x*key[1];tip.y+=right.y*key[0]+forward.y*key[1];tip.z=puppet.base+key[2];posed.feet[size_t(leg)]={tip,tip,tip,1};}
  const bool was=movingGeometry;movingGeometry=true;posedWalker=&posed;
  facility(skinbot::Model,posed.x,posed.y,posed.z,2.36f,3.10f,2.4f,posed.yaw);posedWalker=nullptr;movingGeometry=was;}
 // The collection units (CrewRun.cpp), walking for real.
 if(level==game.level()&&staticFixtures&&!m_staticGeometryBuild&&!m_farChunk)for(size_t i=0;i<game.fetcherCount();++i){const auto& unit=game.fetcher(i);
  const bool was=movingGeometry;movingGeometry=true;posedWalker=&unit;facility(skinbot::Model,unit.x,unit.y,unit.z,2.36f,3.10f,2.4f,unit.yaw);posedWalker=nullptr;movingGeometry=was;}
 tracePhase("animations");
 if(staticFixtures&&!m_staticGeometryBuild&&!m_farChunk&&!game.animStandsIn(level,-1)&&!game.skinbotAway(level))for(const auto&fixture:w.fixtures())if(fixture.visible&&fixture.model==skinbot::Model){const bool was=movingGeometry;movingGeometry=true;facility(fixture.model,fixture.position.x,fixture.position.y,w.floorHeight(fixture.position.x,fixture.position.y)+fixture.base,fixture.width,fixture.depth,fixture.height,fixture.yaw);movingGeometry=was;}
 if(!m_farChunk)for(const auto&fixture:w.fixtures())if(fixture.visible&&fixture.model!=skinbot::Model&&onLift(fixture.position)&&!w.fixtureHasParts(int(&fixture-w.fixtures().data()))&&!soft::isSoft(fixture.model)){facilityLook=fixture.traits.get();facility(fixture.model,fixture.position.x,fixture.position.y,w.floorHeight(fixture.position.x,fixture.position.y)+fixture.base,fixture.width,fixture.depth,fixture.height,fixture.yaw,~0u,-1,fixture.slopeX,fixture.slopeY);facilityLook=nullptr;}
 tracePhase("moving-fixtures");
 // Padded fixtures have their own cache, drawn and lit as the static fixtures are: rebuilt only when a pad
 // on them moves (SoftPad::version) or wakes or sleeps, so undeformed they look exactly as they always did.
 {uint64_t key=geometryKey;bool any=false;auto mix=[&](std::uint64_t v){key^=v;key*=1099511628211ull;};
  for(int i=0;i<int(w.fixtures().size());++i){const auto&f=w.fixtures()[size_t(i)];if(!f.visible||w.fixtureHasParts(i)||!soft::isSoft(f.model))continue;any=true;mix(std::uint64_t(i)+1);if(const auto*p=game.softPad(level,i,-1))mix(0x9e3779b97f4a7c15ull+p->version);}
  if(!any&&m_gpuFrame)m_gpu->dropStaticCache(44*Game::MaxChunks+level);
  if(any&&(!m_gpuFrame||m_gpu->beginStaticCache(44*Game::MaxChunks+level,key))){if(m_gpuFrame)m_staticGeometryBuild=true;
   for(int i=0;i<int(w.fixtures().size());++i){const auto&f=w.fixtures()[size_t(i)];if(!f.visible||w.fixtureHasParts(i)||!soft::isSoft(f.model))continue;
    facilitySoft=game.softPad(level,i,-1);facility(f.model,f.position.x,f.position.y,w.floorHeight(f.position.x,f.position.y)+f.base,f.width,f.depth,f.height,f.yaw);facilitySoft=nullptr;}
   if(m_gpuFrame){m_gpu->endStaticCache();m_staticGeometryBuild=false;}}}
 // Seeded debris is derived from persistent tombstones, never a second simulated population.
 const Texture* chipSheetGlass=nullptr;auto chipGlass=[&]()->const Texture&{return chipSheetGlass?*chipSheetGlass:m_glassTexture;};
 tracePhase("lamps");
 auto chips=[&](Vec2 center,float z,float width,int count,int seed){for(int i=0;i<count;++i){unsigned h=(unsigned(i+seed)*2654435761u);float a=float(h%6283)*.001f,r=float((h>>12)%1000)*.001f*width;float x=center.x+std::cos(a)*r,y=center.y+std::sin(a)*r,s=.008f+float((h>>22)%20)*.001f;float floor=w.supportBelow(x,y,z+.1f)+.008f;tri({{x-s,y-s,floor},0,0},{{x+s,y-s,floor},1,0},{{x,y+s,floor},.5f,1},chipGlass(),1.3f);}};
 // Fixture parts have a separate cache; a screen hit never rebuilds the chunk.
 {uint64_t key=geometryKey;bool any=false;for(int i=0;i<int(w.fixtures().size());++i)if(w.fixtureHasParts(i)){any=true;key^=w.fixtureParts(i);key*=1099511628211ull;}
 for(int j=0;j<int(w.breakables().size());++j)if(w.breakables()[j].fixture>=0){key^=(j+1)*(w.breakableIntact(j)?1ull:2ull);key*=1099511628211ull;}
 if(!any&&m_gpuFrame)m_gpu->dropStaticCache(40*Game::MaxChunks+level);
 if(any&&(!m_gpuFrame||m_gpu->beginStaticCache(40*Game::MaxChunks+level,key))){if(m_gpuFrame)m_staticGeometryBuild=true;for(int i=0;i<int(w.fixtures().size());++i)if(w.fixtureHasParts(i)){const auto&f=w.fixtures()[i];if(f.visible){facilityLook=f.traits.get();facility(f.model,f.position.x,f.position.y,w.floorHeight(f.position.x,f.position.y)+f.base,f.width,f.depth,f.height,f.yaw,w.fixtureParts(i),i);facilityLook=nullptr;}}if(m_gpuFrame){m_gpu->endStaticCache();m_staticGeometryBuild=false;}}}
 // Broken glass is the fracture GlassFracture.h works out for each pane: the
 // pieces fall from the hole outward and stay where they land; teeth stay in the frame.
 // Glass as it is seen. Smooth value noise for its grime and frosting:
 static const auto glassNoise=[](float x,float y,unsigned k,float cell){auto h=[&](int i,int j){unsigned v=unsigned(i)*73856093u^unsigned(j)*19349663u^k;v=(v^(v>>13))*1274126177u;return float((v>>24)&255u)/255.f;};
  const float gx=x/cell,gy=y/cell;const int i=int(std::floor(gx)),j=int(std::floor(gy));float fx=gx-float(i),fy=gy-float(j);fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
  return h(i,j)*(1-fx)*(1-fy)+h(i+1,j)*fx*(1-fy)+h(i,j+1)*(1-fx)*fy+h(i+1,j+1)*fx*fy;};
 auto texel=[](float r,float g,float b,float a){auto q=[](float v){return unsigned(std::clamp(v,0.f,1.f)*255.f+.5f);};return (q(a)<<24)|(q(r)<<16)|(q(g)<<8)|q(b);};
 // Each finished as satin glass (Materials.h): lamps glint in it, and on the GPU the probes mirror the room in it by Fresnel.
 static const auto asGlass=[](Texture t,const char*name){t.transparent=true;SoftwareRenderer::applyMaterial(t,int(Material::Glass),name);return t;};
 // A pane's body, laid once over the whole pane: a faint green-grey tint, grime settling toward the sill, wipe smudges and two
 // soft streaks where it catches the room; and the darker green of its edge where it meets the frame.
 static const Texture paneSheet=asGlass([&](){const int n=128;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float u=(float(x)+.5f)/float(n),v=(float(y)+.5f)/float(n);
   const float grime=glassNoise(float(x),float(y),0x51u,24)*.6f+glassNoise(float(x),float(y),0x77u,6)*.4f,settle=std::pow(1-v,2.2f);
   const float wipe=std::fabs(std::sin(u*9.f+std::sin(v*5.f)*1.4f)),smudge=std::pow(1-wipe,8.f)*glassNoise(float(x),float(y),0x91u,20);
   const float streak=std::exp(-std::pow((u+v*.55f-.62f)/.07f,2.f))*.8f+std::exp(-std::pow((u+v*.55f-.88f)/.035f,2.f))*.55f;
   const float dirt=settle*grime;
   t.pixels[size_t(y*n+x)]=texel(.34f+.12f*dirt+.5f*streak,.42f+.07f*dirt+.5f*streak,.41f+.02f*dirt+.5f*streak,.15f+.17f*dirt+.07f*smudge+.13f*streak);}
  return t;}(),"pane glass");
 // The other glazes (World.h Glaze), laid the same way: dirty glass filmed with grime and a brown bloom of it at the
 // sill; tinted bronze; frosted, a milky sheet that lets light and not shapes through. Wired glass is clear glass with
 // its wire grid drawn on it (paneBody).
 static const auto glazeSheet=[&](Glaze kind){const int n=128;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float u=(float(x)+.5f)/float(n),v=(float(y)+.5f)/float(n);
   const float grime=glassNoise(float(x),float(y),0x51u,24)*.6f+glassNoise(float(x),float(y),0x77u,6)*.4f,fine=glassNoise(float(x),float(y),0x3du,3),settle=std::pow(1-v,1.6f);
   const float streak=std::exp(-std::pow((u+v*.55f-.62f)/.07f,2.f))*.6f;
   std::uint32_t c=0;
   if(kind==Glaze::Dirty){const float dirt=std::clamp(.25f+.55f*grime+.5f*settle*grime,0.f,1.f),runs=std::pow(glassNoise(float(x)*4,float(y)*.25f,0x83u,6),3.f)*(1-v);
    c=texel(.36f-.12f*dirt+.3f*streak,.35f-.1f*dirt+.3f*streak,.27f-.08f*dirt+.3f*streak,.34f+.36f*dirt+.2f*runs);}
   else if(kind==Glaze::Tinted)c=texel(.3f+.04f*grime+.4f*streak,.24f+.03f*grime+.4f*streak,.16f+.02f*grime+.4f*streak,.42f+.08f*grime*settle+.1f*streak);
   else if(kind==Glaze::Frosted)c=texel(.8f+.06f*fine,.83f+.06f*fine,.84f+.06f*fine,.62f+.1f*fine+.08f*grime*settle);
   t.pixels[size_t(y*n+x)]=c;}
  return t;};
 static const Texture dirtySheet=asGlass(glazeSheet(Glaze::Dirty),"pane glass dirty"),tintedSheet=asGlass(glazeSheet(Glaze::Tinted),"pane glass tinted"),frostedSheet=asGlass(glazeSheet(Glaze::Frosted),"pane glass frosted");
 static const Texture wireSheet=[&](){Texture t{4,4,std::vector<std::uint32_t>(16,texel(.2f,.21f,.21f,.95f))};t.clampEdges=true;t.glossStrength=.4f;return t;}();
 leafPane=&paneSheet; // the doors are drawn before the windows and want the same glass; one frame late is fine
 auto bodyOf=[&](const Breakable&b)->const Texture&{if(leaded::patterned(b.glaze))return leadedGlass(b.glaze,b.glass);if(b.glass>=0)return stain(b.glaze==Glaze::Frosted?frostedSheet:paneSheet,b.glass);return b.glaze==Glaze::Dirty?dirtySheet:b.glaze==Glaze::Tinted?tintedSheet:b.glaze==Glaze::Frosted?frostedSheet:paneSheet;};
 static const Texture paneEdge=asGlass(Texture{4,4,std::vector<std::uint32_t>(16,texel(.12f,.25f,.21f,.62f))},"pane edge");
 // Cracks: white, at sixteen strengths, glossy enough that a lamp catches them.
 static const auto crackSheets=[&](){std::array<Texture,17> out;for(int a=0;a<=16;++a){auto&t=out[size_t(a)];t={4,4,std::vector<std::uint32_t>(16,texel(.9f,.93f,.93f,.38f*float(a)/16.f))};t.emission.assign(16,texel(.05f*float(a)/16.f,.05f*float(a)/16.f,.05f*float(a)/16.f,1));t.transparent=true;t.clampEdges=true;t.glossStrength=.6f;}return out;}();
 // The crushed star a blow leaves: pulverised white at its heart, broken into flakes toward its edge, thirteen uneven
 // spikes out from it; open in the middle (inner, of its half-width) where a hole goes through.
 auto crushed=[&](float inner){const int n=96;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;const float heartR=inner>.3f?inner+.07f:std::max(.2f,inner+.12f),dense=inner>.3f?.72f:.95f;
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float dx=(float(x)+.5f)/float(n)*2-1,dy=(float(y)+.5f)/float(n)*2-1,r=std::sqrt(dx*dx+dy*dy),a=std::atan2(dy,dx);
   float spikes=0;for(int k=0;k<13;++k){const float at=kTwoPi*(float(k)+.7f*glass::hashUnit(77,std::uint32_t(k)))/13.f,reach=.55f+.45f*glass::hashUnit(78,std::uint32_t(k)),width=.04f+.07f*glass::hashUnit(79,std::uint32_t(k));
    float d=std::fabs(std::remainder(a-at,kTwoPi));spikes=std::max(spikes,std::clamp(1-d/(width*(1.2f-r)),0.f,1.f)*std::clamp(1-r/reach,0.f,1.f)*(.5f+.5f*glass::hashUnit(80,std::uint32_t(k))));}
   const float speck=glassNoise(float(x),float(y),0x5eu,2.f),flakes=glassNoise(float(x),float(y),0x6au,5.f);
   const float heart=std::clamp((heartR-r)/.05f,0.f,1.f)*(.75f+.25f*speck),broken=std::clamp((heartR+.14f-r)/.14f,0.f,1.f)*(flakes>.55f?.8f:.15f);
   float alpha=std::max({heart*dense,broken,spikes*.85f})*std::clamp((1-r)*5,0.f,1.f);if(inner>0)alpha*=std::clamp((r-inner)/.04f,0.f,1.f);
   t.pixels[size_t(y*n+x)]=texel(.97f,.98f,.98f,alpha);}
  t.emission.assign(t.pixels.size(),texel(.3f,.31f,.31f,1));t.transparent=true;t.glossStrength=.45f;return t;};
 static const Texture starSheet=crushed(0),piercedSheet=crushed(.2f),ringSheet=crushed(.48f);
 // The frosted, chipped band round a hole's edge.
 static const Texture frostSheet=[&](){const int n=16;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
  for(int y=0;y<n;++y)for(int x=0;x<n;++x)t.pixels[size_t(y*n+x)]=texel(.92f,.95f,.95f,.25f+.45f*glassNoise(float(x),float(y),0x3cu,3)*(1-float(y)/float(n)));t.transparent=true;t.glossStrength=.45f;return t;}();
 // Shards and grit: dark, clear glass with a glint along one edge.
 static const Texture shardTexture=asGlass([&](){const int n=32;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float v=(float(y)+.5f)/float(n),u=(float(x)+.5f)/float(n),glint=std::clamp((.09f-v)/.06f,0.f,1.f)*(.55f+.45f*std::sin(u*3.1f));
   t.pixels[size_t(y*n+x)]=texel(.07f+.85f*glint,.11f+.83f*glint,.11f+.83f*glint,.2f+.6f*glint);}
  return t;}(),"shard glass");
 chipSheetGlass=&shardTexture;
 // A crack line at each healing opacity (sixteenths) of bullet-resistant glass.
 static const auto crackLines=[](){std::array<Texture,17> out;for(int a=0;a<=16;++a){auto&t=out[size_t(a)];t={4,4,std::vector<std::uint32_t>(16,(unsigned(0x34*a/16)<<24)|0xe2e8e8u)};t.transparent=true;t.clampEdges=true;}return out;}();
 // The pane's own plane (GlassFracture.h), as the game breaks it.
 using PaneFrame=glass::Frame;
 auto paneFrame=[](const Breakable&b){return glass::frame(b.x1,b.y1,b.x2,b.y2,b.bottom,b.top);};
 auto planePoint=[](const PaneFrame&f,Vec2 q,float off=0){return f.at(q,off);};
 auto paneSeed=[&](int i){return glass::paneSeed(level,i);};
 auto paneHit=[&](int i,const PaneFrame&f){if(auto g=game.glassBreak(level,i))return f.clamp(f.local(g->at));if(auto p=w.paneGlass(i))return Vec2{p->hits.back().u,p->hits.back().v};return Vec2{f.width*.5f,f.height*.55f};};
 auto paneDrive=[&](int i,const PaneFrame&f){Vec2 d{};if(auto g=game.glassBreak(level,i))d=normalized(Vec2{g->direction.x,g->direction.y});
  if(length(d)<.5f)d=Vec2{f.normal.x,f.normal.y}*(glass::hashUnit(paneSeed(i),99)<.5f?-1.f:1.f);return d;};
 auto crackEdge=[&](const PaneFrame&f,Vec2 a,Vec2 e,float width,const Texture&t){const Vec2 run=e-a;const float len=length(run);if(len<.002f)return;const Vec2 n=Vec2{-run.y,run.x}*(width*.5f/len);
  for(float side:{-.014f,.014f})quad(planePoint(f,a-n,side),planePoint(f,e-n,side),planePoint(f,e+n,side),planePoint(f,a+n,side),t,1.3f);};
 // A glass pane: its body (holds glass bowed by its strain), its edge where it meets the frame, and,
 // as it breaks a piece at a time, what is left of its lattice, each hit's crushed star and its cracks
 // (radials bright and thick at the heart, tapering and fading out; rings shorter and fainter), and a
 // bright chipped rim round every hole, which lacks all of it.
 auto paneBody=[&](int i,const Breakable&b,const World::PaneGlass*p){const auto f=paneFrame(b);const auto l=glass::lattice(f.width,f.height,paneSeed(i));const bool whole=p&&p->gone.size()==size_t(l.cells());
  const float strain=p?std::clamp(w.breakableDamage(i)/(b.holds?180.f:w.breakableLimit(i)),0.f,1.f):0.f;const Vec2 drive=paneDrive(i,f);
  const float sag=b.holds?.16f*strain*(dot(drive,Vec2{f.normal.x,f.normal.y})<0?-1.f:1.f):0.f;
  auto bow=[&](Vec2 q){return sag*std::sin(kPi*std::clamp(q.x/f.width,0.f,1.f))*std::sin(kPi*std::clamp(q.y/f.height,0.f,1.f));};
  auto gone=[&](Vec2 q){if(!whole||!p->missing)return false;const int c=l.at(f.clamp(q));return c>=0&&p->gone[size_t(c)]!=0;};
  auto vertex=[&](Vec2 q,float side,Vec2 uv){return MeshVertex{f.at(q,side+bow(q)),uv.x,uv.y};};
  const float su=leaded::across(b.glaze,f.width)/f.width,sv=leaded::across(b.glaze,f.height)/f.height;
  auto sheet=[&](Vec2 q){return Vec2{q.x*su,q.y*sv};};
  // A triangle on both faces, `off` out from the middle of the glass.
  auto face=[&](Vec2 a,Vec2 c,Vec2 e,Vec2 ua,Vec2 uc,Vec2 ue,const Texture&t,float off,float light){
   tri(vertex(a,off,ua),vertex(c,off,uc),vertex(e,off,ue),t,light);tri(vertex(a,-off,ua),vertex(e,-off,ue),vertex(c,-off,uc),t,light);};
  const Texture&body=bodyOf(b);
  if(!p){const Vec2 a{0,0},c{f.width,0},e{f.width,f.height},d{0,f.height};face(a,c,e,sheet(a),sheet(c),sheet(e),body,.012f,1.05f);face(a,e,d,sheet(a),sheet(e),sheet(d),body,.012f,1.05f);}
  else for(int c=0;c<l.cells();++c){if(whole&&p->gone[size_t(c)])continue;const auto t=l.triangle(c);face(t[0],t[1],t[2],sheet(t[0]),sheet(t[1]),sheet(t[2]),body,.012f,1.05f);}
  if(leaded::patterned(b.glaze)){const Texture& lead=leadOf(b.glaze);
   if(!p){const Vec2 a{0,0},c{f.width,0},e{f.width,f.height},d{0,f.height};face(a,c,e,sheet(a),sheet(c),sheet(e),lead,.0135f,1.05f);face(a,e,d,sheet(a),sheet(e),sheet(d),lead,.0135f,1.05f);}
   else for(int c=0;c<l.cells();++c){if(whole&&p->gone[size_t(c)])continue;const auto t=l.triangle(c);face(t[0],t[1],t[2],sheet(t[0]),sheet(t[1]),sheet(t[2]),lead,.0135f,1.05f);}}
  // Where it meets the frame: a band of its darker edge, only where glass is left.
  const float band=std::min(.03f,std::min(f.width,f.height)*.1f);
  static const std::vector<std::uint8_t> noneGone;const auto&goneCells=whole?p->gone:noneGone;
  // A mark on the glass, cut to the triangles still standing (glass::onGlass); uv maps a point in the plane to the texture.
  auto mark=[&](const std::vector<Vec2>&poly,auto&&uv,const Texture&t,float off,float light){glass::onGlass(l,goneCells,poly,[&](int,const std::vector<Vec2>&piece){
    if(m_recordGlassDecals)m_glassDecals.push_back({level,i,piece});
    for(size_t m=1;m+1<piece.size();++m)face(piece[0],piece[m],piece[m+1],uv(piece[0]),uv(piece[m]),uv(piece[m+1]),t,off,light);});};
  auto anywhere=[](Vec2 q){return q*8.f;};
  auto strip=[&](Vec2 a,Vec2 c,Vec2 inA,Vec2 inC){if(leaded::patterned(b.glaze))return;const Vec2 a2=a+inA*band,c2=c+inC*band;if(!p){face(a,c,c2,{0,0},{1,0},{1,1},paneEdge,.0125f,1.05f);face(a,c2,a2,{0,0},{1,1},{0,1},paneEdge,.0125f,1.05f);}
   else mark({a,c,c2,a2},anywhere,paneEdge,.0125f,1.05f);};
  const auto nb=whole?l.neighbours():std::vector<std::array<int,3>>{};
  if(!whole){const float W=f.width,H=f.height;strip({0,0},{W,0},{0,1},{0,1});strip({W,0},{W,H},{-1,0},{-1,0});strip({W,H},{0,H},{0,-1},{0,-1});strip({0,H},{0,0},{1,0},{1,0});}
  else for(int c=0;c<l.cells();++c)if(!p->gone[size_t(c)]){const auto k=l.corners(c);const Vec2 centre=l.centre(c);
   for(int e=0;e<3;++e)if(nb[size_t(c)][size_t(e)]<0){const Vec2 a=l.point(k[size_t(e)]),d=l.point(k[size_t((e+1)%3)]);if(!(l.onFrame(k[size_t(e)])&&l.onFrame(k[size_t((e+1)%3)])))continue;
    strip(a,d,normalized(centre-a),normalized(centre-d));}}
  // Wired glass: a 25 mm square wire mesh cast in it, cut where the glass is gone.
  if(b.glaze==Glaze::Wired){const float pitch=.04f,wire=.0012f;
   for(float u=pitch;u<f.width;u+=pitch)mark({{u-wire,0},{u+wire,0},{u+wire,f.height},{u-wire,f.height}},anywhere,wireSheet,.006f,1.f);
   for(float v=pitch;v<f.height;v+=pitch)mark({{0,v-wire},{f.width,v-wire},{f.width,v+wire},{0,v+wire}},anywhere,wireSheet,.006f,1.f);}
  if(!p)return;
  // A crack or a rim line, cut where the glass is gone: it stops at a hole's jagged edge.
  auto line=[&](Vec2 a,Vec2 e,float width,const Texture&t){const Vec2 run=e-a;const float len=length(run);if(len<.002f)return;const Vec2 n=Vec2{-run.y,run.x}*(width*.5f/len);
   mark({a-n,e-n,e+n,a+n},anywhere,t,.014f,1.25f);};
  const float opacity=w.breakableOpacity(i);
  for(int k=0;k<int(p->hits.size());++k){const auto&h=p->hits[size_t(k)];const Vec2 c{h.u,h.v};const float reach=std::clamp(h.strain*.6f+strain*.5f+(h.radius>0?.25f:0.f),0.f,1.f);const std::uint32_t seed=paneSeed(i)*31u+std::uint32_t(k);
   const auto segs=glass::cracks(c,reach,seed);float far=.05f;for(const auto&g:segs)far=std::max(far,length(g.b-c));
   for(size_t j=0;j<segs.size();++j){const auto&g=segs[j];const Vec2 a=f.clamp(g.a),e=f.clamp(g.b),mid=(a+e)*.5f;if(gone(a)&&gone(e)&&gone(mid))continue;const Vec2 run=e-a,out=mid-c;const float len=length(run),ol=length(out);if(len<.002f)continue;
    const bool ring=ol>1e-4f&&std::fabs(dot(run,out))/(len*ol)<.55f;const float fade=std::clamp(1.f-ol/far,0.f,1.f),jitter=.6f+.4f*glass::hashUnit(seed,900,std::uint32_t(j));
    const float strength=(ring?.45f*(.35f+.65f*fade):.35f+.65f*fade)*jitter*opacity;
    // Thin and broken: away from the heart a run is now and then left out.
    if(fade<.7f&&glass::hashUnit(seed,902,std::uint32_t(j))<(ring?.35f:.22f))continue;
    line(a,e,(ring?.0014f:.0016f+.0045f*fade*fade)*(b.holds?1.2f:1.f)*(.8f+.4f*jitter),crackSheets[size_t(std::clamp(int(strength*16+.5f),1,16))]);}
   // The crushed star at every blow: whole where it only starred the glass, a ring of it round a hole; in laminated glass
   // (whose interlayer keeps the crushed glass) wider and denser the harder that spot has been hammered.
   // A thing's own hole (a crate's) has its rim and no star.
   if(h.radius<=.15f){const float local=std::min(3.f,glass::strainAt(p->hits,c));float size=.03f+.03f*h.strain+(b.holds?.065f*local:0.f);
    const float open=h.radius*1.3f;if(open>0&&open>.2f*size)size=std::max(size,open/.48f);const Texture&star=open<=0?starSheet:open<=.2f*size?piercedSheet:ringSheet;
    const float turn=glass::hashUnit(seed,901)*kTwoPi,cs=std::cos(turn)*size,sn=std::sin(turn)*size;const Vec2 ax{cs,sn},ay{-sn,cs};
    const float s2=size*size;auto starUv=[&](Vec2 q){const Vec2 d=q-c;return Vec2{.5f+.5f*dot(d,ax)/s2,.5f+.5f*dot(d,ay)/s2};};
    const std::vector<Vec2> square{c-ax-ay,c+ax-ay,c+ax+ay,c-ax+ay};
    for(int layer=0;layer<(b.holds?1+int(local):1);++layer)mark(square,starUv,star,.0145f+.0005f*float(layer),1.25f);}}
  // A hole's rim, cut into the glass left round it and facing into the hole: a bright chipped edge along it and a
  // frosted band behind that.
  if(whole&&p->missing)for(int c=0;c<l.cells();++c)if(p->gone[size_t(c)]){const auto k=l.corners(c);
   for(int e=0;e<3;++e){const int n=nb[size_t(c)][size_t(e)];if(n<0||p->gone[size_t(n)])continue;const Vec2 a=l.point(k[size_t(e)]),d=l.point(k[size_t((e+1)%3)]),in=l.centre(n);
    const std::uint32_t key=std::uint32_t(c*3+e);const float r1=glass::hashUnit(paneSeed(i),key,1),r2=glass::hashUnit(paneSeed(i),key,2),r3=glass::hashUnit(paneSeed(i),key,3);
    const Vec2 ia=normalized(in-a),id=normalized(in-d),a1=a+ia*(.0012f+.002f*r1),d1=d+id*(.0012f+.002f*r2),a2=a+ia*(.003f+.006f*r2),d2=d+id*(.003f+.006f*r3);
    // Bright only where a lamp's gloss catches it: the edge itself faint, the bruised glass behind it fainter.
    if(r1<.7f)mark({a,d,d1,a1},anywhere,crackSheets[size_t(3+int(4*r3))],.014f,1.25f);mark({a1,d1,d2,a2},anywhere,crackSheets[2],.0135f,1.25f);}}};
 // Grit and splinters a pane leaves on the floor: mostly small, a few bigger pieces near it, most on the side the
 // blow drove them; dark clear glass, each with its glint.
 auto glassGrit=[&](const PaneFrame&f,Vec2 drive,int count,std::uint32_t seed,float floorZ){if(f.flat)return;const Vec2 n{f.normal.x,f.normal.y};const float side=dot(drive,n)<0?-1.f:1.f;
  for(int i=0;i<count;++i){auto h=[&](int k){return glass::hashUnit(seed,std::uint32_t(i),std::uint32_t(k));};
   const float u=-.25f+(f.width+.5f)*h(1),near=h(2)*h(2),d=.04f+1.6f*near*(.4f+.6f*h(3)),across=(h(4)<.8f?side:-side)*d;
   const float size=(.006f+.055f*std::pow(h(5),3.f))*(1.3f-.7f*near);
   const Point3 c=f.origin+f.along*u+Point3{n.x*across,n.y*across,0};const float z=w.supportBelow(c.x,c.y,floorZ+.3f)+.002f+.0003f*float(i%7);if(z<floorZ-1.f)continue;
   const float a=h(6)*kTwoPi;Point3 v[3];for(int k=0;k<3;++k){const float t=a+float(k)*2.f+.7f*h(7+k),r=size*(.55f+.6f*h(10+k));v[k]={c.x+std::cos(t)*r,c.y+std::sin(t)*r,z};}
   tri({v[0],0,0},{v[1],1,0},{v[2],.5f,1},shardTexture,1.05f);}};
 // The pieces of a fallen pane that are shard props (the game drops them) or were gone before it fell.
 auto loosePieces=[&](int i,const PaneFrame&f,const std::vector<glass::Shard>&shards){const auto*p=w.paneGlass(i);const auto l=glass::lattice(f.width,f.height,paneSeed(i));return glass::loosePieces(shards,p?&l:nullptr,p?&p->gone:nullptr);};
 auto falling=[&](int i){for(const auto&e:game.breakEvents())if(e.level==level&&e.pane&&e.index==i){float t=game.elapsed()-e.time;if(t>=0&&t<2.5f)return true;}return false;};
 // One shard t seconds after the break (t<0: settled). The centre goes first
 // along the blow; the rest hangs in the frame until its delay, then drops.
 auto drawShard=[&](const Breakable&from,const PaneFrame&f,const glass::Shard&s,int id,Vec2 drive,float t){
  const Vec2 c=s.shape.centroid();const Point3 c0=planePoint(f,c);const bool blown=s.ring<=1;
  const Vec2 v=drive*(blown?2.2f+1.8f*s.scatter:.25f+.5f*s.scatter)+Vec2{f.along.x,f.along.y}*((s.scatter-.5f)*(blown?1.2f:.4f));const float vz=blown?.6f+.8f*s.scatter:0.f;
  auto at=[&](float te){return Point3{c0.x+v.x*te,c0.y+v.y*te,c0.z+vz*te-4.9f*te*te};};
  const float te=t<0?1e9f:t-s.delay;
  float floor=0,land=0;
  // A shard still attached to the frame has no flight to integrate.
  if(te>0){floor=w.supportBelow(c0.x,c0.y,c0.z);
  for(int pass=0;pass<3;++pass){land=(vz+std::sqrt(vz*vz+19.6f*std::max(0.f,c0.z-floor-.004f)))/9.8f;auto p=at(land);floor=w.supportBelow(p.x,p.y,c0.z);}
  }
  std::array<Point3,10> pts{};
  if(te<=0){for(int k=0;k<s.shape.n;++k)pts[size_t(k)]=planePoint(f,c+(s.shape.p[size_t(k)]-c)*.96f);
   for(int k=0;k<s.shape.n;++k)crackEdge(f,c+(s.shape.p[size_t(k)]-c)*.96f,c+(s.shape.p[size_t((k+1)%s.shape.n)]-c)*.96f,.0012f,crackLines[16]);}
  else if(te<land){auto p=at(te);float a=s.spin*te,b=s.tumble*te,ca=std::cos(a),sa=std::sin(a),cb=std::cos(b),sb=std::sin(b);
   for(int k=0;k<s.shape.n;++k){Vec2 o=s.shape.p[size_t(k)]-c;float x=o.x*ca-o.y*sa,y=o.x*sa+o.y*ca;pts[size_t(k)]=p+f.along*x+f.up*(y*cb)+f.normal*(y*sb);}}
  else{auto p=at(land);float ca=std::cos(s.yaw),sa=std::sin(s.yaw),z=floor+.004f+.0004f*float(id%9);
   for(int k=0;k<s.shape.n;++k){Vec2 o=s.shape.p[size_t(k)]-c;pts[size_t(k)]={p.x+o.x*ca-o.y*sa,p.y+o.x*sa+o.y*ca,z};}}
  // The sheet runs across the whole shard (the pane's own coordinates while it hangs in the frame), so no
  // triangle of its fan carries the sheet's streaks or the shard glint along its own edges.
  // (A red window comes down red: a shard of coloured glass keeps its piece of the sheet all the way to the floor.)
  const bool kept=from.glass>=0||leaded::patterned(from.glaze);
  auto uvOf=[&](int k){const Vec2 q=s.shape.p[size_t(k)];return te<=0||kept?Vec2{q.x*leaded::across(from.glaze,f.width)/f.width,q.y*leaded::across(from.glaze,f.height)/f.height}:Vec2{.5f+(q.x-c.x)*1.5f,.5f+(q.y-c.y)*1.5f};};
  for(int k=1;k+1<s.shape.n;++k){const Vec2 a=uvOf(0),b=uvOf(k),e=uvOf(k+1);tri({pts[0],a.x,a.y},{pts[size_t(k)],b.x,b.y},{pts[size_t(k+1)],e.x,e.y},te<=0||kept?bodyOf(from):shardTexture,1.05f);}};
 auto glassRim=[&](int i,const Breakable& b,const PaneFrame& f){
    const auto seed=paneSeed(i);
    auto sheetAt=[&](Vec2 q){return MeshVertex{planePoint(f,q),q.x*leaded::across(b.glaze,f.width)/f.width,q.y*leaded::across(b.glaze,f.height)/f.height};};
    for(const auto&t:glass::teeth(f.width,f.height,seed)){for(int k=1;k+1<t.n;++k){tri(sheetAt(t.p[0]),sheetAt(t.p[size_t(k)]),sheetAt(t.p[size_t(k+1)]),bodyOf(b),1.05f);tri(sheetAt(t.p[0]),sheetAt(t.p[size_t(k+1)]),sheetAt(t.p[size_t(k)]),bodyOf(b),1.05f);}
     for(int k=1;k<t.n;++k)crackEdge(f,t.p[size_t(k)],t.p[size_t((k+1)%t.n)],.0018f,crackSheets[7]);}
 };
 if(w.breakables().empty()&&m_gpuFrame)m_gpu->dropStaticCache(3*Game::MaxChunks+level);
 if(!w.breakables().empty()){
  // The seeded perimeter and the two possible grit patterns are independent
  // of impact position. Prepare at most one transparent part per frame in
  // the current room. Slots 70..78 lie between fixture cells and doors.
  // A cold break, extra panes and all travelling pieces use the live path.
  constexpr int MaxPrepared=3;
  std::array<int,MaxPrepared> activePane{},baseSlot{},gritSide{};
  int used=0;
  auto prepared=[&](int i){return std::find(activePane.begin(),activePane.begin()+used,i)!=activePane.begin()+used;};
  auto key=geometryKey;
  if(m_gpuFrame){
   int ordinal=0;
   bool built=false;
   for(int i=0;i<int(w.breakables().size())&&ordinal<MaxPrepared;++i){
    const auto& b=w.breakables()[i];
    if(b.material!=17)continue;
    const auto f=paneFrame(b);
    if(f.flat||!bodyOf(b).transparent)continue;
    const int slot=(70+3*ordinal++)*Game::MaxChunks+level;
    std::uint64_t token=geometryKey;
    auto mixPane=[&](std::uint64_t x){token=(token^x)*1099511628211ull;};
    mixPane(paneSeed(i));mixPane(unsigned(b.glaze));mixPane(unsigned(b.glass+1));
    for(float v:{b.x1,b.x2,b.y1,b.y2,b.bottom,b.top})mixPane(std::bit_cast<std::uint32_t>(v));
    if(w.breakableIntact(i)){
     if(built||level!=game.level()||(m_buildBudgetMs>0&&m_buildSpentMs>=m_buildBudgetMs))continue;
     for(int part=0;part<3;++part){
      const int cache=slot+part*Game::MaxChunks;
      if(m_gpu->staticCacheCurrent(cache,token))continue;
      auto start=std::chrono::steady_clock::now();
      if(m_gpu->beginStaticCache(cache,token)){
       const int before=shadowBudget;shadowBudget=400000;m_staticGeometryBuild=true;
       if(!part)glassRim(i,b,f);
       else{
        const float width=std::max(b.x2-b.x1,b.y2-b.y1);
        const Vec2 drive=Vec2{f.normal.x,f.normal.y}*(part==1?1.f:-1.f);
        glassGrit(f,drive,std::clamp(int(width*(b.top-b.bottom)*45),40,240),paneSeed(i)^0x51edu,b.bottom);
       }
       m_gpu->endStaticCache(false);m_staticGeometryBuild=false;shadowBudget=before;
       m_buildSpentMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
       built=true;
      }
      break;
     }
    }else{
     const int grit=slot+(dot(paneDrive(i,f),Vec2{f.normal.x,f.normal.y})<0?2:1)*Game::MaxChunks;
     if(m_gpu->staticCacheCurrent(slot,token)&&m_gpu->staticCacheCurrent(grit,token)){
      activePane[used]=i;baseSlot[used]=slot;gritSide[used]=grit;++used;
      key=(key^std::uint64_t(i+1))*1099511628211ull;
     }
    }
   }
  }
  for(int i=0;i<int(w.breakables().size());++i){key^=std::uint64_t(!w.breakableIntact(i)+1)+(falling(i)?4u:0u);key*=1099511628211ull;
   if(auto p=w.paneGlass(i)){key^=std::uint64_t(p->revision)*977+std::uint64_t(w.breakableOpacity(i)*16)*13+std::uint64_t(p->missing)*7919;key*=1099511628211ull;}
   if(auto g=game.glassBreak(level,i)){key^=std::uint64_t(std::int64_t(g->at.x*256)*31+std::int64_t(g->at.y*256)*977+std::int64_t(g->at.z*256)*7919);key*=1099511628211ull;}}
  bool build=!m_gpuFrame||m_gpu->beginStaticCache(3*Game::MaxChunks+level,key);
  if(build){if(m_recordGlassDecals)std::erase_if(m_glassDecals,[&](const GlassDecal&d){return d.level==level;});if(m_gpuFrame){++m_breakableGeometryBuilds;m_staticGeometryBuild=true;}for(int i=0;i<int(w.breakables().size());++i){const auto&b=w.breakables()[i];bool alongX=b.x2-b.x1>b.y2-b.y1;Vec2 center{(b.x1+b.x2)*.5f,(b.y1+b.y2)*.5f};float width=std::max(b.x2-b.x1,b.y2-b.y1);
   if(w.breakableIntact(i)){if(b.material!=17){box({b.x1,b.y1,b.bottom},{b.x2,b.y2,b.top},b.material==22?m_dropCeiling:m_crateTexture,1.f);continue;}const auto*p=w.paneGlass(i);paneBody(i,b,p);if(p&&p->missing){const auto f=paneFrame(b);glassGrit(f,paneDrive(i,f),std::clamp(int(float(p->missing)*.7f),6,180),paneSeed(i)^0x9e37u,b.bottom);}
   }else if(b.material==17){const auto f=paneFrame(b);const auto seed=paneSeed(i);
    if(!prepared(i))glassRim(i,b,f);
    if(!falling(i)){const auto shards=glass::fracture(f.width,f.height,paneHit(i,f),seed);const Vec2 drive=paneDrive(i,f);const auto loose=loosePieces(i,f,shards);for(int id=0;id<int(shards.size());++id)if(!loose[size_t(id)])drawShard(b,f,shards[size_t(id)],id,drive,-1);}
    if(!prepared(i))glassGrit(f,paneDrive(i,f),std::clamp(int(width*(b.top-b.bottom)*45),40,240),seed^0x51edu,b.bottom);(void)center;
   }
  }if(m_gpuFrame){m_gpu->endStaticCache();m_staticGeometryBuild=false;}}
  for(int k=0;k<used;++k){m_gpu->drawCached(baseSlot[k]);m_gpu->drawCached(gritSide[k]);}
 }
 tracePhase("glass");
 for(const auto&e:game.breakEvents())if(e.level==level){float t=game.elapsed()-e.time;if(t<0||t>2.5f)continue;
  if(e.pane&&e.material==PropMaterial::Glass&&e.index>=0&&e.index<int(w.breakables().size())&&!w.breakableIntact(e.index)){
   const auto f=paneFrame(w.breakables()[size_t(e.index)]);const auto shards=glass::fracture(f.width,f.height,paneHit(e.index,f),paneSeed(e.index));const Vec2 drive=paneDrive(e.index,f);
   const auto loose=loosePieces(e.index,f,shards);for(int id=0;id<int(shards.size());++id)if(!loose[size_t(id)])drawShard(w.breakables()[size_t(e.index)],f,shards[size_t(id)],id,drive,t);}
  int count=e.pane?std::clamp(int(e.width*e.height*12),6,16):propMaterialTraits(e.material).shards;
  // A prop's chips are bits of its own sheet; glass stays glass.
  const Texture&chipSheet=e.model>=0&&e.model<FacilityModelCount&&e.material!=PropMaterial::Glass?facilityTexture(e.model,0):e.material==PropMaterial::Ceramic?m_paleSteel:shardTexture;
  for(int i=0;i<count;++i){float a=i*2.399963f,life=std::min(t,1.4f),r=(.3f+(i%5)*.12f)*life;Point3 p{e.pos.x+std::cos(a)*r+e.direction.x*life*.4f,e.pos.y+std::sin(a)*r+e.direction.y*life*.4f,e.z+e.height*.6f+(1.8f+(i%3)*.4f)*life-7*life*life};float floor=w.floorHeight(p.x,p.y)+.012f;bool landed=p.z<=floor;p.z=std::max(p.z,floor);float size=.012f*(1-std::max(0.f,t-1.5f));Point3 u{std::cos(a+t*9)*size,std::sin(a+t*9)*size,0};tri({p-u,0,0},{p+u,1,0},{p+Point3{0,size,landed?0.f:size},.5f,1},chipSheet,1.5f);}
 }
 auto softPadOf=[&](const Clutter&c)->const SoftPad*{if(!soft::isSoft(c))return nullptr;const auto&list=game.chunkClutter(level);const auto i=&c-list.data();return i>=0&&i<std::ptrdiff_t(list.size())?game.softPad(level,-1,int(i)):nullptr;};
 // The prop the Physgloves point at (Physgloves.cpp): never drawn from the resting cache, its own light untouched, and
 // traced along its silhouette by a thin, faint, cool line (gloveOutline) that breathes slowly; it lights nothing around
 // it and is hidden behind what stands in front of it. The pull highlight setting turns the line off.
 const Clutter* gloveTarget=level==game.level()&&game.physgloves().target>=0&&game.physgloves().target<int(game.clutter().size())?&game.clutter()[size_t(game.physgloves().target)]:nullptr;
 const bool gloveLine=gloveTarget&&game.settings().pullHighlight!=0;
 // Across the line: soft both sides of the edge, strongest on it. The additive tint (scene.frag, the rasteriser) warms
 // red 1, green .72, blue .35, so the sheet is cut the other way: what shows is a pale steel blue-grey.
 static const Texture gloveRim=[]{constexpr int n=16;Texture t{n,1,std::vector<std::uint32_t>(n)};t.additive=true;t.clampEdges=true;
  for(int i=0;i<n;++i){const float across=std::fabs((float(i)+.5f)/n-.5f)*2,a=(1-across)*(1-across);t.pixels[size_t(i)]=(unsigned(a*255.f+.5f)<<24)|(68u<<16)|(108u<<8)|255u;}return t;}();
 std::vector<std::array<Point3,3>> gloveFaces;
 auto gloveOutline=[&]{if(gloveFaces.empty())return;
  // An edge is on the silhouette where a face toward the eye meets one away from it (or a face toward it ends).
  const Point3 eye{player.pos.x,player.pos.y,player.z+player.eye};
  struct Edge{Point3 a,b;int faces=0;bool front=false,back=false;};std::unordered_map<std::uint64_t,Edge> edges;edges.reserve(gloveFaces.size()*2);
  auto cell=[](Point3 p){std::uint64_t h=1469598103934665603ull;for(float v:{p.x,p.y,p.z}){h^=std::uint64_t(std::int64_t(std::llround(v*8192.f)));h*=1099511628211ull;}return h;};
  for(const auto&f:gloveFaces){const Point3 n=cross3(f[1]-f[0],f[2]-f[0]),toward=(f[0]+f[1]+f[2])*(1.f/3.f)-eye;const float facing=n.x*toward.x+n.y*toward.y+n.z*toward.z;
   if(n.x*n.x+n.y*n.y+n.z*n.z<1e-14f)continue;
   for(int k=0;k<3;++k){const Point3 a=f[size_t(k)],b=f[size_t((k+1)%3)];const std::uint64_t ka=cell(a),kb=cell(b);if(ka==kb)continue;
    auto&e=edges[std::min(ka,kb)*0x9e3779b97f4a7c15ull^std::max(ka,kb)];if(!e.faces){e.a=a;e.b=b;}++e.faces;(facing<0?e.front:e.back)=true;}}
  // Breathing, not blinking: a 3.5 s swell between 80 and 100%.
  const float strength=.8f*(.9f+.1f*std::sin(game.elapsed()*1.8f));
  const bool keepObject=objectLighting;objectLighting=false;
  for(const auto&[key,e]:edges){if(!((e.front&&e.back)||(e.faces==1&&e.front)))continue;
   const Point3 mid=(e.a+e.b)*.5f;Point3 toEye=eye-mid;const float dist=std::sqrt(toEye.x*toEye.x+toEye.y*toEye.y+toEye.z*toEye.z);if(dist<.05f)continue;toEye=toEye*(1/dist);
   Point3 side=cross3(e.b-e.a,toEye);const float sl=std::sqrt(side.x*side.x+side.y*side.y+side.z*side.z);if(sl<1e-6f)continue;
   // About three pixels wide wherever it is (its width grows with the distance), lifted 1.5 cm toward the eye off its own faces.
   side=side*(.0026f*dist/sl);const Point3 lift=toEye*std::min(.015f,dist*.01f);
   const MeshVertex A{e.a-side+lift,0,.5f,1},B{e.a+side+lift,1,.5f,1},C{e.b+side+lift,1,.5f,1},D{e.b-side+lift,0,.5f,1};
   tri(A,B,C,gloveRim,strength);tri(A,C,D,gloveRim,strength);}
  objectLighting=keepObject;gloveFaces.clear();};
 // Liquid (Liquids.h): seen through the bottle's glass, which is drawn clear while it holds some, the liquid inside is
 // a translucent tint of its kind (water nearly clear, oil a dark amber, the chemical a glowing green) with a glossy
 // surface: the inner shape (12 sides) cut by its surface plane, the cut drawn as the surface, a little brighter.
 static const std::array<Texture,3> liquidSheets=[]{std::array<Texture,3> out;constexpr unsigned alpha[3]={92u,215u,150u};
  for(int k=0;k<3;++k){const auto& tr=liquid::traits[k];Texture t{4,4,std::vector<std::uint32_t>(16)};const float lift=k==0?.25f:0.f;
   for(int i=0;i<16;++i){const float j=.95f+.05f*float((i*7)%5)/4.f;auto ch=[&](float v){return unsigned(std::clamp((v+lift*(1-v))*j,0.f,1.f)*255);};t.pixels[size_t(i)]=(alpha[k]<<24)|(ch(tr.r)<<16)|(ch(tr.g)<<8)|ch(tr.b);}
   t.transparent=true;SoftwareRenderer::applyMaterial(t,int(Material::Water),"bottled liquid");t.glossStrength=.9f;
   if(tr.glow>0){t.emission.resize(16);for(size_t i=0;i<16;++i){const auto e=t.pixels[i];t.emission[i]=0xff000000u|(unsigned(float((e>>16)&255)*tr.glow)<<16)|(unsigned(float((e>>8)&255)*tr.glow)<<8)|unsigned(float(e&255)*tr.glow);}}
   out[size_t(k)]=std::move(t);}return out;}();
 // With the room behind it to look through, scene.frag traces the liquid itself, and all it wants is somewhere to do it:
 // the inside of the vessel, sixteen sided, a hair fat so the round fits. Both VR and the CPU draw the old one below.
 const bool seenThrough=m_gpuFrame&&m_gpu->seesThrough();
 static const Texture wetSheet=[]{Texture t{1,1,{0xff808080u}};t.transparent=true;t.liquid=true;t.clampEdges=true;return t;}();
 auto glassOf=[&](const Clutter& c,const Texture& t)->const Texture&{if(!c.liquid.holds())return t;
  // The tracer brings the shine along with the liquid, round where the mesh is flat, so all the mesh owes is its tint.
  if(seenThrough){static std::unordered_map<const Texture*,Texture> bare;auto it=bare.find(&t);
   if(it==bare.end()){Texture g;g.width=t.width;g.height=t.height;g.pixels=t.pixels;for(auto& p:g.pixels)p=(p&0xffffffu)|(34u<<24);g.transparent=true;it=bare.emplace(&t,std::move(g)).first;}return it->second;}
  static std::unordered_map<const Texture*,Texture> clear;auto it=clear.find(&t);
  if(it==clear.end()){Texture g=t;for(auto& p:g.pixels)p=(p&0xffffffu)|(66u<<24);g.transparent=true;SoftwareRenderer::applyMaterial(g,int(Material::Glass),"bottle glass");it=clear.emplace(&t,std::move(g)).first;}return it->second;};
 auto liquidIn=[&](const Clutter& c,float mid){const auto& L=c.liquid;if(!L.holds()||(L.level<=.001f&&L.coat<=.01f))return;const auto in=liquid::innerOf(c.model,c.size());
  if(seenThrough){
   const auto size=c.size();auto turn=[&](Point3 p){const auto w=c.rotate(p.x,p.y,p.z);return Point3{w[0],w[1],w[2]};};
   const Point3 centre{c.pos.x,c.pos.y,mid},middle=cameraPoint(centre,game);VesselLook look;look.centre=middle;
   look.axis=cameraPoint(centre+turn({0,0,1}),game)-middle;look.normal=cameraPoint(centre+turn(L.normal),game)-middle;
   look.height=size[2];look.radius=.5f*std::min(size[0],size[1]);look.plane=L.level>.001f?L.plane:-size[2]*2;look.shape=liquid::profileOf(c.model).shape;look.liquid=std::clamp(int(L.kind),0,2);
   look.stir=L.stir;look.froth=L.froth;look.coat=L.coat;
   constexpr int N=16;const float fat=1.03f/std::cos(kPi/N);auto at=[&](int ring,int k){const auto& r=in.ring[size_t(ring)];const float a=float(k%N)*2*kPi/N;return MeshVertex{centre+turn({r.r*fat*std::cos(a),r.r*fat*std::sin(a),r.z}),.5f,.5f,1};};
   m_card={};m_card.vessel=&look;
   for(int k=0;k<N;++k){for(int r=1;r<in.count;++r){const auto a=at(r-1,k),b=at(r-1,k+1),d=at(r,k+1),e=at(r,k);tri(a,b,d,wetSheet,1.f);tri(a,d,e,wetSheet,1.f);}
    const MeshVertex foot{centre+turn({0,0,in.bottom}),.5f,.5f,1},lid{centre+turn({0,0,in.top}),.5f,.5f,1};tri(foot,at(0,k+1),at(0,k),wetSheet,1.f);tri(lid,at(in.count-1,k),at(in.count-1,k+1),wetSheet,1.f);}
   m_card={};return;}
  const Texture& sheet=liquidSheets[size_t(std::clamp(int(L.kind),0,2))];const Point3 n=L.normal;const float pl=L.plane;constexpr int S=12;
  auto world=[&](Point3 p){const auto w=c.rotate(p.x,p.y,p.z);return Point3{c.pos.x+w[0],c.pos.y+w[1],mid+w[2]};};
  auto side=[&](Point3 p){return n.x*p.x+n.y*p.y+n.z*p.z-pl;};
  std::vector<Point3> cut;std::vector<Point3> face,out;std::array<Point3,S> lo{},hi{};
  auto fill=[&](const std::vector<Point3>& poly,float light){out.clear();for(size_t k=0;k<poly.size();++k){const Point3 a=poly[k],b=poly[(k+1)%poly.size()];const float da=side(a),db=side(b);
    if(da<=0)out.push_back(a);if((da<=0)!=(db<=0)){const Point3 p=a+(b-a)*(da/(da-db));out.push_back(p);cut.push_back(p);}}
   for(size_t k=1;k+1<out.size();++k){const MeshVertex A{world(out[0]),.5f,.5f,1},B{world(out[k]),.2f,.8f,1},C{world(out[k+1]),.8f,.2f,1};tri(A,B,C,sheet,light);tri(A,C,B,sheet,light);}};
  // Ring to ring (each a convex prism, cut and capped on its own).
  for(int part=1;part<in.count;++part){const float r=in.ring[size_t(part-1)].r,r1=in.ring[size_t(part)].r,z0=in.ring[size_t(part-1)].z,z1=in.ring[size_t(part)].z;if(z1-z0<.002f)continue;cut.clear();
  for(int i=0;i<S;++i){const float a=float(i)*6.2831853f/S;lo[size_t(i)]={r*std::cos(a),r*std::sin(a),z0};hi[size_t(i)]={r1*std::cos(a),r1*std::sin(a),z1};}
  for(int i=0;i<S;++i){const int j=(i+1)%S;face={lo[size_t(i)],lo[size_t(j)],hi[size_t(j)],hi[size_t(i)]};fill(face,.85f);}
  face.assign(lo.rbegin(),lo.rend());fill(face,.7f);face.assign(hi.begin(),hi.end());fill(face,1.05f);
  if(cut.size()>=3){Point3 m{};for(const auto& p:cut)m=m+p;m=m*(1.f/float(cut.size()));Point3 t1=std::fabs(n.z)<.9f?Point3{-n.y,n.x,0}:Point3{1,0,0};const float tl=std::sqrt(t1.x*t1.x+t1.y*t1.y+t1.z*t1.z);t1=t1*(1/tl);
   const Point3 t2{n.y*t1.z-n.z*t1.y,n.z*t1.x-n.x*t1.z,n.x*t1.y-n.y*t1.x};
   std::sort(cut.begin(),cut.end(),[&](const Point3& a,const Point3& b){const Point3 da=a-m,db=b-m;return std::atan2(da.x*t2.x+da.y*t2.y+da.z*t2.z,da.x*t1.x+da.y*t1.y+da.z*t1.z)<std::atan2(db.x*t2.x+db.y*t2.y+db.z*t2.z,db.x*t1.x+db.y*t1.y+db.z*t1.z);});
   for(size_t k=0;k<cut.size();++k){const MeshVertex A{world(m),.5f,.5f,1},B{world(cut[k]),.1f,.9f,1},C{world(cut[(k+1)%cut.size()]),.9f,.1f,1};tri(A,B,C,sheet,1.2f);tri(A,C,B,sheet,1.2f);}}}};
 auto drawClutter=[&](const Clutter&c){
  if(c.broken){if(c.material()==PropMaterial::Glass||c.material()==PropMaterial::Ceramic)chips(c.pos,c.z,.18f,10,c.model);return;}bool woodShard=c.kind==6;auto size=c.size();
  float mid=c.z+c.height()*.5f;if(!sphereVisible({c.pos.x,c.pos.y,mid},c.footprint()+c.height()))return;
  if(c.model>=0&&std::max({size[0],size[1],size[2]})<.15f&&length(c.pos-player.pos)>16)return;
  if(!w.outdoors()&&(m_staticGeometryBuild||length(c.pos-player.pos)<15.f)){const WorldLight* source=nullptr;float nearest=25.f;
   for(const auto&candidate:w.lights()){auto emitter=candidate.emitter();float dx=emitter.x-c.pos.x,dy=emitter.y-c.pos.y,d2=dx*dx+dy*dy;if(candidate.intensity>0&&lampPower(size_t(&candidate-w.lights().data()))>.05f&&emitter.z>mid+.2f&&d2<candidate.range*candidate.range&&d2<nearest){nearest=d2;source=&candidate;}}
   if(source){static const Texture softShadow=[](){Texture t{16,16,std::vector<std::uint32_t>(16*16)};t.transparent=true;t.clampEdges=true;
     for(int y=0;y<16;++y)for(int x=0;x<16;++x){float dx=(x-7.5f)/7.5f,dy=(y-7.5f)/7.5f,r=dx*dx+dy*dy;unsigned a=unsigned(std::clamp((1.f-r)*.30f,0.f,1.f)*255.f);t.pixels[size_t(y*16+x)]=a<<24;}return t;}();
    auto emitter=source->emitter();float floor=w.floorHeight(c.pos.x,c.pos.y),factor=std::clamp((emitter.z-floor)/std::max(.25f,emitter.z-mid),1.f,3.f);
    float x=emitter.x+(c.pos.x-emitter.x)*factor,y=emitter.y+(c.pos.y-emitter.y)*factor;
    float radius=std::clamp(std::max(size[0],size[1])*.7f*factor,.08f,.75f),z=w.floorHeight(x,y)+.022f;
    if(x>radius&&y>radius&&x<24.f-radius&&y<24.f-radius)quad({x-radius,y-radius,z},{x+radius,y-radius,z},{x+radius,y+radius,z},{x-radius,y+radius,z},softShadow,1.6f);
   }
  }
  objectLighting=true;objectLight=illumination({c.pos.x,c.pos.y,mid},{0,0,1});
  // What fire has done to it (game/Heat.h): blackened, in patches first; and metal hot enough shows it.
  const float charred=c.heat.burnt>0?std::clamp(1.7f*std::sqrt(c.heat.burnt),0.f,1.7f):0.f,soaked=1-.35f*c.heat.wet;const bool scorched=charred>0||soaked<1;
  auto char01=[&](Point3 p){const float n=.5f+.25f*std::sin(p.x*19.f+p.z*7.f)+.25f*std::sin(p.y*23.f-p.x*5.f);return soaked*(1-.9f*std::clamp(charred-n*.7f,0.f,1.f));};
  const int glow=c.material()==PropMaterial::Metal?std::clamp(int((c.heat.over-330)/110),0,3):0;
  if(c.kind==6&&c.shardOf==ShardOf::Glass){
   // A piece of a pane: a thin sheet of its outline, both faces.
   std::array<Vec2,5> outline{};const int n=glass::shardOutline(c.piece,outline);std::array<MeshVertex,5> top{},bottom{};
   for(int k=0;k<n;++k){const float x=outline[size_t(k)].x*size[0],y=outline[size_t(k)].y*size[1];const auto rt=c.rotate(x,y,size[2]*.5f),rb=c.rotate(x,y,-size[2]*.5f);
    top[size_t(k)]={{c.pos.x+rt[0],c.pos.y+rt[1],mid+rt[2]},outline[size_t(k)].x+.5f,outline[size_t(k)].y+.5f};bottom[size_t(k)]={{c.pos.x+rb[0],c.pos.y+rb[1],mid+rb[2]},outline[size_t(k)].x+.5f,outline[size_t(k)].y+.5f};}
   const Breakable*from=c.shardModel>=0&&c.shardModel<int(w.breakables().size())?&w.breakables()[size_t(c.shardModel)]:nullptr;const Texture&sheet=from&&from->material==17&&(from->glass>=0||leaded::patterned(from->glaze))?bodyOf(*from):shardTexture;
   for(int k=1;k+1<n;++k){tri(top[0],top[size_t(k)],top[size_t(k+1)],sheet,1.05f);tri(bottom[0],bottom[size_t(k+1)],bottom[size_t(k)],sheet,1.05f);}
   objectLighting=false;objectNormalLighting=nullptr;movingGeometry=false;return;}
  if(c.model>=0){auto&mesh=m_facilityMeshes[c.model];auto center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;const SoftPad* pad=softPadOf(c);const Point3 softL=pad?softLight({c.pos.x,c.pos.y,c.z+c.height()}):Point3{0,0,1};
   liquidIn(c,mid);   // what it holds, inside its glass (Liquids.h)
   const bool clearGlass=seenThrough&&c.liquid.holds();
   // A mattress bent on its bones (Clutter::bend): its mesh cut fine everywhere and each vertex carried by its segment.
   const bool boned=c.bend[0]!=0||c.bend[1]!=0,bent2=!c.dents.empty();
   static const std::array<EntityTraits,3> redHot=[]{std::array<EntityTraits,3> k;for(int i=0;i<3;++i){k[size_t(i)].tinted=true;k[size_t(i)].tint=i==0?Point3{1,.55f,.45f}:i==1?Point3{1.3f,.5f,.25f}:Point3{1.7f,.7f,.3f};k[size_t(i)].emissive=.5f+.9f*float(i);}return k;}();
   // Dead growth is black right through, not in shadow: a lit room holds a colour up however little of the light is let on to it.
   static const std::array<EntityTraits,6> char6=[]{std::array<EntityTraits,6> k;for(int i=0;i<6;++i){const float l=.82f-.114f*float(i);k[size_t(i)].tinted=true;k[size_t(i)].tint={l,l*.93f,l*.88f};}return k;}();
   const int black=c.heat.burnt>0&&growth::is(c)?std::clamp(int(6*std::sqrt(c.heat.burnt)),1,6):0;
   auto sheetOf=[&](int part)->const Texture&{const auto& t=lookedTexture(c.model,part,c.traits.get());return black?lookFace(t,char6[size_t(black-1)]):glow?lookFace(t,redHot[size_t(glow-1)]):t;};
   // What grows moves (Growths.h). Closer than it likes, it moves more; on fire, it thrashes.
   thread_local std::vector<Point3> stirred;const growths::Stir* stir=!m_staticGeometryBuild&&!boned&&!bent2&&!pad?growths::of(c.model,mesh):nullptr;
   if(stir){auto ramp=[](float a,float b,float x){const float t=std::clamp((x-a)/(b-a),0.f,1.f);return t*t*(3-2*t);};const float away=length(c.pos-player.pos),level01=(1-ramp(growths::Near,growths::Far,away))*(1-ramp(.35f,.95f,c.heat.burnt));
    const float upset=std::max({c.heat.alight?1.f:0.f,std::clamp((c.heat.over-40)/160,0.f,1.f),.4f*(1-ramp(1.2f,3.2f,away))});
    if(level01>0)growths::pose(*stir,game.elapsed(),c.pos.x*.37f+c.pos.y*.61f+c.yaw*.13f,level01,upset,stirred);else stir=nullptr;}
   size_t faceAt=0;
   // Fire takes the water out of it (game/Growth.h): it sinks, hangs over to one side, draws in and wrinkles.
   const float withered=c.heat.burnt>0&&!boned&&!bent2&&growth::is(c)?std::sqrt(std::clamp(c.heat.burnt,0.f,1.f)):0.f;const float hangs=c.pos.x*5.3f+c.pos.y*7.1f;const Vec2 over{std::cos(hangs)*.26f*range.y*withered,std::sin(hangs)*.26f*range.y*withered};
   auto wither=[&](Point3 p){const float up=std::clamp(p.y/std::max(.001f,range.y)+.5f,0.f,1.f),fold=std::sin(p.x*17/std::max(.2f,range.x)+p.y*23/std::max(.2f,range.y))*std::sin(p.z*19/std::max(.2f,range.z)-p.y*11/std::max(.2f,range.y)),in=1-withered*(.12f+.26f*up+.13f*fold);
    return Point3{p.x*in+over.x*up*up,-.5f*range.y+(p.y+.5f*range.y)*(1-withered*(.36f+.05f*fold)),p.z*in+over.y*up*up};};
   for(auto face:boned||bent2?softmesh::refinedAll(c.model,mesh):pad?softmesh::refined(c.model,mesh):mesh.triangles){float faceShade=pad?0.f:1.f;for(auto&v:face.v){auto p=v.p-center;if(stir)p=p+stirred[growths::vertex(*stir,faceAt,int(&v-face.v))];if(withered>0)p=wither(p);if(pad){const float bent=softmesh::bend(c.model,*pad,mesh,v.p),k=softmesh::shade(c.model,*pad,mesh,v.p,bent,softL);p.y-=bent;v.light*=k;faceShade+=k/3;}
    Point3 local{p.x*size[0]/std::max(.001f,range.x),p.z*size[1]/std::max(.001f,range.z),p.y*size[2]/std::max(.001f,range.y)};if(boned)local=vectra::chainSkin(c,local);if(bent2){float dark=0;local=dents::bend(c.dents,local,&dark);v.light*=1-.6f*dark;}if(scorched)v.light*=char01(local);auto r=c.rotate(local.x,local.y,local.z);v.p={c.pos.x+r[0],c.pos.y+r[1],mid+r[2]};}auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);float light=(.8f+.25f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z)))*faceShade;m_card.tint=clearGlass;tri(face.v[0],face.v[1],face.v[2],glassOf(c,sheetOf(face.part)),light);m_card.tint=false;++faceAt;
    if(gloveLine&&&c==gloveTarget)gloveFaces.push_back({face.v[0].p,face.v[1].p,face.v[2].p});}
   if(gloveLine&&&c==gloveTarget)gloveOutline();
  }else if(const auto look=woodShard?shardLook(c):ShardLook{};look.mesh){
   // An eighth of the thing that broke, cut from its own mesh: its faces clipped to that eighth of
   // its box (clean cut edges, its own UVs), drawn with its own sheet about the eighth's centre (Clutter::shards).
   const bool barrel=look.barrel;const Mesh&mesh=*look.mesh;
   const Point3 center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;
   // The barrel is drawn as the tile draws it (uniform, 1.1 m in a .94 m footprint); a prop or fixture at its own size.
   const float uniform=std::min(1.1f/std::max(.001f,range.y),.94f/std::max({.001f,range.x,range.z}));
   const float sx=barrel?uniform:c.from[0]/std::max(.001f,range.x),sy=barrel?uniform:c.from[1]/std::max(.001f,range.z),sz=barrel?uniform:c.from[2]/std::max(.001f,range.y);
   const float ox=(c.piece&1?.25f:-.25f)*range.x*sx,oy=(c.piece&2?.25f:-.25f)*range.z*sy,oz=(c.piece&4?.25f:-.25f)*range.y*sz;
   const float side[3]={c.piece&1?1.f:-1.f,c.piece&4?1.f:-1.f,c.piece&2?1.f:-1.f}; // mesh x, y (up), z
   auto along=[&](const Point3&p,int axis){return (axis==0?p.x-center.x:axis==1?p.y-center.y:p.z-center.z)*side[axis];};
   for(const auto&face:mesh.triangles){
    bool out=false;for(int axis=0;axis<3&&!out;++axis)out=along(face.v[0].p,axis)<0&&along(face.v[1].p,axis)<0&&along(face.v[2].p,axis)<0;if(out)continue;
    std::array<MeshVertex,9> poly{face.v[0],face.v[1],face.v[2]},next{};int n=3;
    for(int axis=0;axis<3&&n>=3;++axis){int m=0;
     for(int k=0;k<n;++k){const auto&a=poly[size_t(k)];const auto&b=poly[size_t((k+1)%n)];const float da=along(a.p,axis),db=along(b.p,axis);
      if(da>=0&&m<9)next[size_t(m++)]=a;
      if((da>=0)!=(db>=0)&&m<9){const float t=da/(da-db);next[size_t(m++)]=MeshVertex{a.p+(b.p-a.p)*t,a.u+(b.u-a.u)*t,a.v+(b.v-a.v)*t,a.light+(b.light-a.light)*t};}}
     poly=next;n=m;}
    if(n<3)continue;
    for(int k=0;k<n;++k){auto&v=poly[size_t(k)];const Point3 p=v.p-center;auto r=c.rotate(p.x*sx-ox,p.z*sy-oy,p.y*sz-oz);v.p={c.pos.x+r[0],c.pos.y+r[1],mid+r[2]};}
    const auto normal=cross3(poly[1].p-poly[0].p,poly[2].p-poly[0].p);const float light=.8f+.25f*std::fabs(normal.z)/std::max(.001f,std::sqrt(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z));
    const Texture&sheet=barrel?*look.sheet:facilityTexture(c.shardModel,face.part);
    for(int k=1;k+1<n;++k)tri(poly[0],poly[size_t(k)],poly[size_t(k+1)],sheet,light);}
  }else if(woodShard){
   // Thin splinter with a broken point and irregular edges; use a strip from
   // the crate's own vertical-grain atlas instead of mapping a whole crate face.
   // A drop-ceiling slab is the same broken outline cut from the tile's own sheet.
   const bool ceilingSlab=c.shardOf==ShardOf::Ceiling;constexpr int points=6;MeshVertex bottom[points],top[points];
   const float x[points]={-.50f,-.29f,.28f,.50f,.31f,-.34f};
   const float y[points]={-.30f,-.50f,-.42f,.02f,.50f,.34f};
   for(int i=0;i<points;++i){float px=x[i]*size[0],py=y[i]*size[1];auto rb=c.rotate(px,py,-size[2]*.5f),rt=c.rotate(px,py,size[2]*.5f);
    float across=.115f+std::clamp(y[i],-.5f,.5f)*.07f,along=.055f+std::clamp(x[i]+.5f,0.f,1.f)*.275f;
    if(ceilingSlab){across=.1f+.12f*float(c.piece%4)+(y[i]+.5f)*.22f;along=.1f+.2f*float(c.piece/4)+(x[i]+.5f)*.3f;}
    bottom[i]={{c.pos.x+rb[0],c.pos.y+rb[1],mid+rb[2]},across,along};top[i]={{c.pos.x+rt[0],c.pos.y+rt[1],mid+rt[2]},across,along};}
   auto uvAt=[&](MeshVertex v,float u,float vv){v.u=u;v.v=vv;return v;};
   const Texture&sheet=*shardLook(c).sheet;
   for(int i=1;i<points-1;++i){tri(top[0],top[i],top[i+1],sheet,1.f);tri(bottom[0],bottom[i+1],bottom[i],sheet,1.f);}
   for(int i=0;i<points;++i){int j=(i+1)%points;auto a=bottom[i],b=bottom[j],d=top[j],e=top[i];a=uvAt(a,.115f,.055f);b=uvAt(b,.185f,.055f);d=uvAt(d,.185f,.33f);e=uvAt(e,.115f,.33f);tri(a,b,d,sheet,1.f);tri(a,d,e,sheet,1.f);}
  }else{
   auto&mesh=m_clutterMeshes[c.kind];auto center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;float scale=std::max({size[0],size[1],size[2]})/std::max({range.x,range.y,range.z});
   for(auto face:mesh.triangles){for(auto&v:face.v){auto p=(v.p-center)*scale;auto r=c.rotate(p.x,p.z,p.y);v.p={c.pos.x+r[0],c.pos.y+r[1],mid+r[2]};}tri(face.v[0],face.v[1],face.v[2],m_clutterTextures[c.kind],1.f);}
  }
  objectLighting=false;objectNormalLighting=nullptr;movingGeometry=false;
 };
 std::array<std::vector<const Clutter*>,36> resting;
 for(const auto&c:game.chunkClutter(level)){if(c.model>=0&&c.sleeping&&!c.broken&&m_gpuFrame&&&c!=gloveTarget&&!c.liquid.holds()&&!c.heat.alight&&c.heat.over<330&&c.heat.wet<=0&&!(growths::moves(c.model)&&length(c.pos-player.pos)<growths::Far)){int cell=std::clamp(int(c.pos.y/4),0,5)*6+std::clamp(int(c.pos.x/4),0,5);resting[cell].push_back(&c);}else drawClutter(c);}
 int cellBakes=0;
 if(m_gpuFrame)for(int cell=0;cell<36;++cell){if(resting[cell].empty()){m_gpu->dropStaticCache(4*Game::MaxChunks+level*36+cell);continue;} // nothing rests there now: its old props gofloat bottom=1000,top=-1000;for(const auto*c:resting[cell]){bottom=std::min(bottom,c->z);top=std::max(top,c->z+c->height());}if(!sphereVisible({(cell%6)*4.f+2,(cell/6)*4.f+2,(bottom+top)*.5f},3.f+(top-bottom)*.5f))continue;
  auto key=geometryKey;auto hash=[&](std::uint64_t value){key^=value;key*=1099511628211ull;};for(const auto*c:resting[cell]){hash(c->model);for(float v:{c->pos.x,c->pos.y,c->z,c->yaw,c->pitch,c->roll,c->dims[0],c->dims[1],c->dims[2]})hash(std::uint64_t(std::llround(v*4096)));if(c->heat.burnt>0)hash(std::uint64_t(1+c->heat.burnt*64));if(const auto*p=softPadOf(*c))hash(0x9e3779b97f4a7c15ull+p->version);}
  // Baking a cell lights every corner of its props the slow static way. A neighbour that has just loaded puts everything
  // in it to sleep at once and rebaked all 36 cells in one frame: 37 ms in the Cable Gallery, from the locker room. Off the
  // player's map two cells a frame bake; the rest are drawn live, as they were while they moved, until their turn comes.
  const int cellSlot=4*Game::MaxChunks+level*36+cell;
  if(level!=game.level()&&cellBakes>=2&&!m_gpu->staticCacheCurrent(cellSlot,key)){m_gpu->dropStaticCache(cellSlot);for(const auto*c:resting[cell])drawClutter(*c);continue;}
  if(m_gpu->beginStaticCache(cellSlot,key)){++cellBakes;++m_propGeometryBuilds;m_staticGeometryBuild=true;for(const auto*c:resting[cell])drawClutter(*c);m_gpu->endStaticCache();m_staticGeometryBuild=false;}
 }
 // Liquid out of its bottle (Liquids.cpp). A stream is drawn as one translucent ribbon through its drops (in the order
 // they left the mouth or hole), turned to face the eye, tapering as it falls and thins, its edges catching the light;
 // where its drops have pulled apart it breaks into droplets. A spill's drops are droplets. A puddle is a soft-edged
 // film: water a dark wet sheen that mirrors the lights, oil darker and glossy, the chemical faintly green and glowing.
 // Each map's own spills only, at its own places (the chunk being drawn), never another map's at the same spot.
 tracePhase("clutter");
 if(!game.puddles().empty()||!game.liquidDrops().empty()){
  auto tint=[](int k,float r,float g,float b){(void)k;auto ch=[](float v){return unsigned(std::clamp(v,0.f,1.f)*255);};return (ch(r)<<16)|(ch(g)<<8)|ch(b);};
  // The ribbon's sheet: across it, bright translucent edges and a clearer middle.
  static const std::array<Texture,3> ribbons=[&]{std::array<Texture,3> out;for(int k=0;k<3;++k){const auto& tr=liquid::traits[k];Texture t{16,2,std::vector<std::uint32_t>(32)};
    for(int x=0;x<16;++x){const float u=(float(x)+.5f)/16.f,edge=std::pow(std::fabs(u-.5f)*2.f,3.f);const float base=k==0?.35f:k==1?.85f:.6f;const float a=std::clamp(base+edge*.45f,0.f,1.f);
     const float l=k==0?.55f+.45f*edge:.2f+.6f*edge;const unsigned c=tint(k,tr.r*(1-l)+l,tr.g*(1-l)+l,tr.b*(1-l)+l);for(int y=0;y<2;++y)t.pixels[size_t(y*16+x)]=(unsigned(a*255)<<24)|c;}
    t.transparent=true;t.clampEdges=true;SoftwareRenderer::applyMaterial(t,int(Material::Water),"liquid stream");t.glossStrength=.95f;
    if(tr.glow>0){t.emission.resize(32);for(size_t i=0;i<32;++i){const auto e=t.pixels[i];t.emission[i]=0xff000000u|(unsigned(float((e>>16)&255)*tr.glow)<<16)|(unsigned(float((e>>8)&255)*tr.glow)<<8)|unsigned(float(e&255)*tr.glow);}}
    out[size_t(k)]=std::move(t);}return out;}();
  // A droplet: a round soft blob of the same.
  static const std::array<Texture,3> beads=[&]{std::array<Texture,3> out;for(int k=0;k<3;++k){const auto& tr=liquid::traits[k];const int n=16;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
    for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float dx=(float(x)+.5f)/n*2-1,dy=(float(y)+.5f)/n*2-1,r=std::sqrt(dx*dx+dy*dy);const float a=std::clamp((1-r)*3.f,0.f,1.f)*(k==1?.9f:.7f);
     const float l=std::clamp(.75f-std::sqrt((dx+.35f)*(dx+.35f)+(dy+.35f)*(dy+.35f))*1.4f,0.f,.75f)+(k==0?.35f:0.f);t.pixels[size_t(y*n+x)]=(unsigned(a*255)<<24)|tint(k,tr.r*(1-l)+l,tr.g*(1-l)+l,tr.b*(1-l)+l);}
    t.transparent=true;t.clampEdges=true;SoftwareRenderer::applyMaterial(t,int(Material::Water),"liquid drop");t.glossStrength=.9f;out[size_t(k)]=std::move(t);}return out;}();
  // A puddle's film: its edge soft and uneven (a few waves round it), dark and wet.
  static const std::array<std::array<Texture,3>,3> films=[&]{std::array<std::array<Texture,3>,3> out;for(int k=0;k<3;++k)for(int v=0;v<3;++v){const int n=64;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};
    const float ph[4]={1.3f*float(v+1),2.9f+float(v),.7f*float(v+2),4.1f-float(v)};
    for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float dx=(float(x)+.5f)/n*2-1,dy=(float(y)+.5f)/n*2-1,r=std::sqrt(dx*dx+dy*dy),th=std::atan2(dy,dx);
     const float edge=.74f+.09f*std::sin(2*th+ph[0])+.06f*std::sin(3*th+ph[1])+.04f*std::sin(5*th+ph[2])+.02f*std::sin(9*th+ph[3]);const float body=std::clamp((edge-r)/.16f,0.f,1.f);
     const float a=body*body*(3-2*body)*(k==0?.62f:k==1?.9f:.55f);
     const float rr=k==0?.05f:k==1?.035f:.16f,gg=k==0?.055f:k==1?.025f:.42f,bb=k==0?.06f:k==1?.012f:.1f;
     t.pixels[size_t(y*n+x)]=(unsigned(a*255)<<24)|tint(k,rr,gg,bb);}
    t.transparent=true;t.clampEdges=true;SoftwareRenderer::applyMaterial(t,int(Material::Water),"puddle");t.glossStrength=k==2?.7f:.97f;
    if(k==2){t.emission.resize(t.pixels.size());for(size_t i=0;i<t.pixels.size();++i){const unsigned a=t.pixels[i]>>24;t.emission[i]=0xff000000u|((a*30/255)<<16)|((a*110/255)<<8)|(a*25/255);}}
    out[size_t(k)][size_t(v)]=std::move(t);}return out;}();
  for(const auto& p:game.puddles()){if(p.level!=level)continue;const int kind=std::clamp(int(p.kind),0,2);const unsigned h=unsigned(std::fabs(p.at.x*91.7f+p.at.y*53.3f))%997u;const auto& t=films[size_t(kind)][h%3u];
   const float r=p.radius*1.25f,turn=float(h)*.0063f,c=std::cos(turn)*r,sn=std::sin(turn)*r,z=p.at.z+.004f;
   const MeshVertex A{{p.at.x-c+sn,p.at.y-sn-c,z},0,0,1},B{{p.at.x+c+sn,p.at.y+sn-c,z},1,0,1},C{{p.at.x+c-sn,p.at.y+sn+c,z},1,1,1},D{{p.at.x-c-sn,p.at.y-sn+c,z},0,1,1};
   tri(A,B,C,t,1.f);tri(A,C,D,t,1.f);}
  const Point3 eye{player.pos.x,player.pos.y,player.z+player.eye};
  auto facing=[&](Point3 at,Point3 along,float half){Point3 to=eye-at;Point3 s{along.y*to.z-along.z*to.y,along.z*to.x-along.x*to.z,along.x*to.y-along.y*to.x};const float l=std::sqrt(s.x*s.x+s.y*s.y+s.z*s.z);
   return l>1e-6f?s*(half/l):Point3{half,0,0};};
  // Liquid in the air bends the room like a lens (scene.frag, surface code 8): all it takes is how thick it is and the light it is in.
  auto wetCard=[&](Point3 at,float radius,bool drop,int kind){objectLighting=true;objectNormalLighting=nullptr;objectLight=illumination(at,{0,0,1});m_card={};m_card.radius=radius;m_card.bead=drop;m_card.liquid=std::clamp(kind,0,2);};
  auto bead=[&](const Game::LiquidDrop& d,float size){const auto& t=beads[size_t(std::clamp(int(d.kind),0,2))];Point3 to=eye-d.p;const float l=std::sqrt(to.x*to.x+to.y*to.y+to.z*to.z);if(l<1e-4f)return;to=to*(1/l);
   Point3 u=std::fabs(to.z)<.95f?Point3{-to.y,to.x,0}:Point3{1,0,0};const float ul=std::sqrt(u.x*u.x+u.y*u.y+u.z*u.z);u=u*(size/ul);const Point3 w{to.y*u.z-to.z*u.y,to.z*u.x-to.x*u.z,to.x*u.y-to.y*u.x};
   const MeshVertex A{d.p-u-w,0,0,1},B{d.p+u-w,1,0,1},C{d.p+u+w,1,1,1},D{d.p-u+w,0,1,1};
   if(seenThrough){wetCard(d.p,size,true,int(d.kind));tri(A,B,C,wetSheet,1.f);tri(A,C,D,wetSheet,1.f);m_card={};objectLighting=false;return;}
   tri(A,B,C,t,1.15f);tri(A,C,D,t,1.15f);};
  std::map<int,std::vector<const Game::LiquidDrop*>> streams;for(const auto& d:game.liquidDrops()){if(d.level!=level)continue;if(d.stream>0)streams[d.stream].push_back(&d);else bead(d,.006f);}
  for(const auto& [id,run]:streams){(void)id;if(run.empty())continue;const auto& t=ribbons[size_t(std::clamp(int(run.back()->kind),0,2))];const float width=run.back()->kind==liquid::Kind::Oil?.013f:.011f;
   // From the newest (at the mouth) down: one ribbon while the drops stay close, droplets once they have pulled apart.
   float along=0;bool broken=false;
   for(size_t k=run.size()-1;k>0;--k){const auto& a=*run[k];const auto& b=*run[k-1];Point3 d=b.p-a.p;const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    if(broken||l>.09f||l<1e-5f){broken=true;bead(b,std::max(.004f,width*.55f));continue;}
    // It thins as it speeds up, and further down it starts to bunch into the drops it is about to be.
    auto thick=[&](float s){const float run=width*std::max(.35f,1-s*.55f);return seenThrough?run*.72f*(1+std::min(.45f,s*.9f)*std::sin(s*95.f-game.elapsed()*38.f)):run;};
    const float w0=thick(along),w1=thick(along+l);along+=l;d=d*(1/l);
    const Point3 s0=facing(a.p,d,w0),s1=facing(b.p,d,w1);const MeshVertex A{a.p-s0,0,0,1},B{a.p+s0,1,0,1},C{b.p+s1,1,1,1},D{b.p-s1,0,1,1};
    if(seenThrough){wetCard((a.p+b.p)*.5f,(w0+w1)*.5f,false,int(a.kind));tri(A,B,C,wetSheet,1.f);tri(A,C,D,wetSheet,1.f);m_card={};objectLighting=false;continue;}
    tri(A,B,C,t,1.2f);tri(A,C,D,t,1.2f);}
   if(run.size()==1)bead(*run[0],width*.6f);}}
 // Electrical leads: a thin tube through each cable's points every frame, lit
 // per point like a moving prop and shaded round its girth, in its pipe finish;
 // its plugs (a test lead's) or a post where it plugs in and the clip on its
 // prop. A torn live end's sparks and arcs, in time with its lead_arc clip, are
 // drawn with all the electricity (ElectricFx, below the hazards).
 auto drawLead=[&](size_t index,bool still){const auto&lead=w.leads()[index];const auto&rope=w.leadRopes()[index];const size_t n=std::min<size_t>(rope.points.size(),24);if(n<2)return;
  Point3 lo=rope.points[0],hi=lo;for(size_t k=0;k<n;++k){const auto&p=rope.points[k];lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
  const float age=game.elapsed()-rope.tornAt;float sinceBurst=0;const float arc=lead.live&&rope.torn?leadArc(age,&sinceBurst):0.f;
  const auto span=hi-lo;if(!still&&(!sphereVisible((lo+hi)*.5f,std::sqrt(span.x*span.x+span.y*span.y+span.z*span.z)*.5f+(arc>0?.6f:.05f))||(arc<=0&&hidden(lo-Point3{.05f,.05f,.05f},hi+Point3{.05f,.05f,.05f}))))return;
  static const Texture insulation[2]={Texture{1,1,{0xff202124u}},Texture{1,1,{0xffa1221au}}};
  const bool links=lead.chain&&lead.material<7;   // a hanging chain; 7 and up is a torn cable
  const Texture&finish=links?m_paleSteel:lead.material>=7?insulation[lead.material-7]:lead.material==6?iron:lead.material==5?m_paleSteel:lead.material==4?m_redSteel:lead.material==3?m_yellowSteel:lead.material==2?m_panelSteel:lead.material==1?m_metal:m_pipeTexture;
  movingGeometry=!still;objectLighting=true;objectLight=1;objectNormalLighting=nullptr;
  // The tube follows the cable's curve through its points (leadCurve), three pieces a segment,
  // so a bend (out of a clip's boot, over a prop's edge, in a sag) is round rather than a
  // corner; the curve bows to the outside of a bend, away from what the cable is bent over.
  // Light is taken at the points and blended along. The segment a plug or a socket's boot
  // holds is drawn straight, so the curve never bows out through the plug's side.
  // Every cable stays. The far ones just stop pretending anyone can count their sides: across a room
  // this thing is thinner than a pixel. Chains keep their links, you'd notice.
  const auto&you=game.player();const Point3 mid=(lo+hi)*.5f;
  const float off=std::hypot(mid.x-you.pos.x,mid.y-you.pos.y,mid.z-(you.z+you.eye))-std::sqrt(span.x*span.x+span.y*span.y+span.z*span.z)*.5f;
  const size_t pieces=still||links||off<7.f?3:off<16.f?2:1;const size_t m=(n-1)*pieces+1;
  std::array<float,24> pointLit{};std::array<float,24*3> lit{};std::array<Point3,24*3> curve{},across{},up{};
  for(size_t k=0;k<n;++k)pointLit[k]=illumination(rope.points[k],{0,0,1});if(still)objectAir=illuminationAir;
  // A seated plug's cable ends in its head, PlugHead up its post; a torn one's at the cable's end.
  const bool seated=!lead.chain&&lead.plugged()&&!rope.torn&&(rope.plugUp.x!=0||rope.plugUp.y!=0||rope.plugUp.z!=0);const Point3 tail=seated?rope.points[n-1]+rope.plugUp*Lead::PlugHead:rope.points[n-1];
  for(size_t k=0;k+1<n;++k)for(size_t s=0;s<pieces;++s){const float t=float(s)/float(pieces);curve[k*pieces+s]=k==0&&lead.socketed()?rope.points[0]+(rope.points[1]-rope.points[0])*t:k+2==n&&lead.plugged()?rope.points[k]+(tail-rope.points[k])*t:leadCurve(rope.points,k,t);lit[k*pieces+s]=pointLit[k]+(pointLit[k+1]-pointLit[k])*t;}
  curve[m-1]=tail;lit[m-1]=pointLit[n-1];
  auto unit=[](Point3 v){float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-6f?v*(1/l):Point3{};};
  auto crossed=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
  for(size_t k=0;k<m;++k){
   // Each ring is carried from the last along the cable, so the tube never twists.
   const auto t=unit(curve[std::min(k+1,m-1)]-curve[k>0?k-1:0]);auto u=k?across[k-1]-t*(across[k-1].x*t.x+across[k-1].y*t.y+across[k-1].z*t.z):crossed(t,std::fabs(t.z)>.9f?Point3{0,1,0}:Point3{0,0,1});
   u=unit(u);if(u.x==0&&u.y==0&&u.z==0)u=unit(crossed(t,std::fabs(t.z)>.9f?Point3{0,1,0}:Point3{0,0,1}));across[k]=u;up[k]=crossed(t,u);}
  const int sides=still||links||off<7.f?6:off<16.f?4:3;
  auto ring=[&](size_t k,int side,float radius){const float a=float(side%sides)*kTwoPi/sides;const auto o=across[k]*std::cos(a)+up[k]*std::sin(a);return MeshVertex{curve[k]+o*radius,float(side)/sides*.05f,float(k)*(.06f/float(pieces)),lit[k]*(.68f+.32f*(.5f+.5f*o.z))};};
  for(size_t k=0;k+1<m;++k){const float radius=links&&(k%pieces==0)?lead.radius*1.55f:lead.radius;for(int side=0;side<sides;++side){auto a=ring(k,side,radius),b=ring(k,side+1,radius),c=ring(k+1,side+1,radius),d=ring(k+1,side,radius);tri(a,b,c,finish,1.f);tri(a,c,d,finish,1.f);}}
  objectLighting=false;
  auto cube=[&](Point3 c,float half,const Texture&t,float light){box(c-Point3{half,half,half},c+Point3{half,half,half},t,light);};
  if(lead.chain&&!links){movingGeometry=false;objectNormalLighting=nullptr;return;}
  if(lead.chain){cube(rope.points[0],lead.radius*1.8f,m_paleSteel,1.05f);cube(rope.points[n-1],lead.radius*1.35f,m_paleSteel,1.05f);movingGeometry=false;objectNormalLighting=nullptr;return;}
  // A test lead's plugs, in the tube's own lighting: from its tip a pin (hidden in the socket or
  // the post it is seated in, bare once torn), a steel ferrule, the moulded body in the lead's
  // colour and a tapering boot the cable leaves in line with (the rope holds the point beyond
  // it). In the panel's socket the plug is straight, with a ribbed grip, inside the socket's
  // collar (+ red, - black); on a post it is a right-angle plug, its body standing on the post
  // and its boot leaving level from the head toward the cable. Torn, the plug hangs pin down
  // off the cable's end, and lies on its side on what the end comes to rest on (leadPlug).
  static const Texture moulding[2]={Texture{1,1,{0xff1b1c1fu}},Texture{1,1,{0xffb1281du}}},collar[2]={Texture{1,1,{0xff121315u}},Texture{1,1,{0xffc8301fu}}};
  auto sleeve=[&](Point3 a,Point3 b,float ra,float rb,const Texture&t,float light,bool capA,bool capB){
   const auto axis=unit(b-a);const auto u=unit(crossed(axis,std::fabs(axis.z)>.9f?Point3{1,0,0}:Point3{0,0,1})),v=crossed(axis,u);constexpr int sides=8;
   auto at=[&](Point3 c,float r,int side){const float q=float(side%sides)*kTwoPi/sides;const auto o=u*std::cos(q)+v*std::sin(q);return MeshVertex{c+o*r,float(side)/sides,0,light*(.66f+.34f*(.5f+.5f*o.z))};};
   for(int side=0;side<sides;++side){tri(at(a,ra,side),at(a,ra,side+1),at(b,rb,side+1),t,1.f);tri(at(a,ra,side),at(b,rb,side+1),at(b,rb,side),t,1.f);
    if(capA)tri(MeshVertex{a,.5f,.5f,light*.62f},at(a,ra,side+1),at(a,ra,side),t,1.f);if(capB)tri(MeshVertex{b,.5f,.5f,light},at(b,rb,side),at(b,rb,side+1),t,1.f);}};
  const float r=lead.radius;const auto&body=moulding[lead.material==8?1:0];
  auto pin=[&](Point3 tip,Point3 out,float light){sleeve(tip-out*.013f,tip-out*.004f,.0019f,.0026f,m_paleSteel,light*1.2f,true,false);sleeve(tip-out*.004f,tip,.0026f,.0021f,m_paleSteel,light*1.2f,false,false);
   sleeve(tip,tip+out*.004f,r*.98f,r*.98f,m_paleSteel,light*1.1f,true,false);};
  auto straight=[&](Point3 tip,Point3 out){const float light=illumination(tip+out*.03f,{0,0,1});pin(tip,out,light);
   sleeve(tip+out*.004f,tip+out*.03f,r*1.38f,r*1.3f,body,light,true,true);for(float g:{.012f,.02f})sleeve(tip+out*g,tip+out*(g+.003f),r*1.48f,r*1.48f,body,light*.85f,true,true);
   sleeve(tip+out*.03f,tip+out*.058f,r*1.3f,r*1.05f,body,light,false,true);};
  auto angled=[&](Point3 tip,Point3 up,Point3 side){const Point3 head=tip+up*Lead::PlugHead;const float light=illumination(head,{0,0,1});pin(tip,up,light);
   sleeve(tip+up*.004f,tip+up*.031f,r*1.48f,r*1.38f,body,light,true,true);sleeve(tip+up*.009f,tip+up*.012f,r*1.56f,r*1.56f,body,light*.85f,true,true);
   sleeve(head+side*.004f,head+side*.042f,r*1.32f,r*1.05f,body,light,true,true);};
  objectLighting=true;objectLight=1;
  if(lead.socketed()){const auto out=unit(lead.socket);const bool positive=lead.socketPort>=0?leadPorts()[size_t(lead.socketPort)].name=="+":lead.material==8;
   const float shade=illumination(lead.anchor+out*.01f,{0,0,1});sleeve(lead.anchor-out*.002f,lead.anchor+out*.006f,.0196f,.0186f,collar[positive?1:0],shade,false,true);
   sleeve(lead.anchor+out*.006f,lead.anchor+out*.0075f,.0128f,.0122f,m_paleSteel,shade*1.15f,false,true);straight(lead.anchor+out*.0055f,out);}
  if(lead.plugged()&&n>=3){const auto&e=rope.points[n-1];const auto plug=leadPlug(lead,rope,seated?e.z:w.supportBelow(e.x,e.y,e.z+.02f));angled(plug.tip,plug.up,plug.side);}
  objectLighting=false;
  if(!lead.socketed()&&!lead.bareEnds)cube(lead.anchor,lead.radius*2.2f,iron,.9f);
  if(!lead.plugged()&&!lead.bareEnds){if(!rope.torn&&lead.prop>=0)cube(rope.points[n-1],lead.radius*1.8f,iron,.9f);else cube(rope.points[n-1],lead.radius*1.15f,m_paleSteel,1.1f);}
  movingGeometry=false;objectNormalLighting=nullptr;
 };
 // A cable that has stopped swinging is the same cable next frame, so stop rebuilding it sixty times a second.
 // Ones that are swinging or torn still get the full treatment every frame.
 std::vector<size_t> hanging;auto hangKey=geometryKey;auto mixKey=[&](std::uint64_t value){hangKey^=value;hangKey*=1099511628211ull;};
 for(size_t index=0;index<w.leadRopes().size()&&index<w.leads().size();++index){const auto&lead=w.leads()[index];const auto&rope=w.leadRopes()[index];
  if(!(m_gpuFrame&&rope.sleeping&&!rope.torn)){drawLead(index,false);continue;}
  hanging.push_back(index);mixKey(index);mixKey(std::uint64_t(lead.material)*2+lead.chain);
  for(float v:{rope.plugUp.x,rope.plugUp.y,rope.plugUp.z})mixKey(std::bit_cast<std::uint32_t>(v));
  for(const auto&p:rope.points)for(float v:{p.x,p.y,p.z})mixKey(std::bit_cast<std::uint32_t>(v));}
 if(m_gpuFrame){const int slot=41*Game::MaxChunks+level;
  if(hanging.empty())m_gpu->dropStaticCache(slot);
  else if(m_gpu->beginStaticCache(slot,hangKey)){const int before=shadowBudget;m_staticGeometryBuild=true;shadowBudget=400000;
   for(size_t index:hanging)drawLead(index,true);
   m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=before;objectAir=SoftwareRenderer::NoBounceAir;}}
 // A signal cable (LEAD lit=) while its state is on: a thread of light along it, with something running down it the way it
 // was drawn. Every frame, over the cable that is already there, so a sleeping cable stays asleep.
 for(size_t index=0;index<w.leads().size()&&index<w.leadRopes().size();++index){const auto&lead=w.leads()[index];if(!lead.lit)continue;const auto&rope=w.leadRopes()[index];const size_t n=rope.points.size();
  const float power=signalStrength(game.state(lead.lit));if(power<=0||rope.torn||n<2)continue;
  Point3 lo=rope.points[0],hi=lo;for(const auto&p:rope.points){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
  const auto span=hi-lo;if(!sphereVisible((lo+hi)*.5f,std::sqrt(span.x*span.x+span.y*span.y+span.z*span.z)*.5f+.05f)||hidden(lo-Point3{.05f,.05f,.05f},hi+Point3{.05f,.05f,.05f}))continue;
  static const Texture thread{1,1,{0xffffb35cu}};movingGeometry=true;objectLighting=true;objectLight=1;objectNormalLighting=nullptr;
  auto unit=[](Point3 v){const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-6f?v*(1/l):Point3{0,0,1};};auto crossed=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
  float run=0;constexpr int parts=3;Point3 from=rope.points[0];
  for(size_t k=0;k+1<n;++k)for(int t=1;t<=parts;++t){const Point3 to=t==parts?rope.points[k+1]:leadCurve(rope.points,k,float(t)/parts);const auto along=to-from;const float piece=std::sqrt(along.x*along.x+along.y*along.y+along.z*along.z);
   const auto way=unit(along),side=unit(crossed(way,std::fabs(way.z)>.9f?Point3{1,0,0}:Point3{0,0,1})),up=crossed(way,side);
   const float beat=std::fmod(run/1.1f-game.elapsed()*1.6f+4096.f,1.f),spark=std::max(0.f,1-std::min(beat,1-beat)*5.f);const float r=lead.radius*(1.12f+.25f*spark),glow=(.55f+1.5f*power)*(.75f+1.3f*spark);
   for(int e=0;e<4;++e){auto at=[&](Point3 c,int q){const float a=float(q%4)*kPi*.5f;return MeshVertex{c+side*(std::cos(a)*r)+up*(std::sin(a)*r),0,0,1};};
    tri(at(from,e),at(from,e+1),at(to,e+1),thread,glow);tri(at(from,e),at(to,e+1),at(to,e),thread,glow);}
   run+=piece;from=to;}
  objectLighting=false;movingGeometry=false;}
 // The lamps on the signal boxes (SIGNAL; Signals.cpp): one that is lit while the box says yes, or five up the side of
 // anything that has a how much. You can stand across the room and see which one is not doing its job.
 if(!m_staticGeometryBuild)for(const auto& s:w.signals()){const auto look=signalLook(s);if(look.model<0)continue;
  const Point3 face{std::sin(s.yaw),std::cos(s.yaw),0},side{face.y,-face.x,0};const float base=w.floorHeight(s.position.x,s.position.y)+s.z;
  const Point3 middle{s.position.x+face.x*(look.depth*.5f+.004f),s.position.y+face.y*(look.depth*.5f+.004f),base+look.height*.5f};if(!sphereVisible(middle,.4f))continue;
  static const Texture amber{1,1,{0xffffa63cu}},green{1,1,{0xff6fff9au}},dead{1,1,{0xff2a211au}};movingGeometry=true;objectLighting=true;objectLight=1;objectNormalLighting=nullptr;
  const auto lens=[&](Point3 at,float r,const Texture& t,float on){constexpr int edges=8;const float glow=on>0?1.3f+1.9f*on:.8f*illumination(at,face);
   for(int e=0;e<edges;++e){auto rim=[&](int q,float k,float out){const float a=float(q%edges)*kTwoPi/edges;return at+side*(std::cos(a)*r*k)+Point3{0,0,std::sin(a)*r*k}+face*out;};const auto& skin=on>0?t:dead;
    tri({rim(e,1,0),0,0,1},{rim(e+1,1,0),1,0,1},{rim(e+1,.6f,r*.5f),1,1,1},skin,glow);tri({rim(e,1,0),0,0,1},{rim(e+1,.6f,r*.5f),1,1,1},{rim(e,.6f,r*.5f),0,1,1},skin,glow);tri({rim(e,.6f,r*.5f),0,0,1},{rim(e+1,.6f,r*.5f),1,0,1},{at+face*(r*.62f),.5f,.5f,1},skin,glow);}};
  const float power=signalStrength(s.out?game.state(s.out):0);
  if(s.graded())for(int k=0;k<5;++k)lens(middle+side*(look.width*.5f+.035f)+Point3{0,0,look.height*(.18f*float(k)-.36f)}-face*(look.depth*.4f),.013f,amber,power*5>float(k)+.02f?1.f:0.f);
  else lens(middle+side*(look.width*.5f+.04f)+Point3{0,0,look.height*.34f}-face*(look.depth*.4f),.02f,s.kind==SignalPart::Kind::Sound||s.kind==SignalPart::Kind::Light?green:amber,power);
  objectLighting=false;movingGeometry=false;}
 // A test set's pilot: a jewel lens over the lamp its leads share, glowing with the lamp's power
 // (lampPower: lit while the circuit holds, stuttering out with the arc).
 for(size_t index=0;index<w.leads().size();++index){const int pilot=w.leads()[index].lamp;if(pilot<0||pilot>=int(w.lights().size()))continue;
  bool first=true;for(size_t j=0;j<index;++j)first&=w.leads()[j].lamp!=pilot;const auto&light=w.lights()[size_t(pilot)];const auto&owner=w.leads()[index];
  Point3 face=owner.socketed()?owner.socket:Point3{0,0,1};{const float f=std::sqrt(face.x*face.x+face.y*face.y+face.z*face.z);face=face*(1/f);}
  const Point3 lens=Point3{light.position.x,light.position.y,light.z}-face*.008f;Point3 side{-face.y,face.x,0};if(side.x*side.x+side.y*side.y<1e-6f)side={1,0,0};{const float f=std::sqrt(side.x*side.x+side.y*side.y);side=side*(1/f);}
  const Point3 rise{face.y*side.z-face.z*side.y,face.z*side.x-face.x*side.z,face.x*side.y-face.y*side.x};
  if(!first||!sphereVisible(lens,.02f))continue;const float power=game.lampPower(light);static const Texture jewel{1,1,{0xffff7a3au}},dark{1,1,{0xff4a1a12u}};
  movingGeometry=true;objectLighting=true;objectLight=1;constexpr int sides=10;const float r=.0066f,dome=.005f,bezel=illumination(lens,face);
  for(int edge=0;edge<sides;++edge){const float a=float(edge)*kTwoPi/sides,b=float(edge+1)*kTwoPi/sides;auto rim=[&](float q,float scale,float z){return lens+side*(std::cos(q)*r*scale)+rise*(std::sin(q)*r*scale)+face*z;};
   const auto&t=power>.05f?jewel:dark;const float glow=power>.05f?1.6f+1.6f*power:.85f;
   tri({rim(a,1,0),0,0,1},{rim(b,1,0),1,0,1},{rim(b,.62f,dome*.7f),1,1,1},t,glow);tri({rim(a,1,0),0,0,1},{rim(b,.62f,dome*.7f),1,1,1},{rim(a,.62f,dome*.7f),0,1,1},t,glow);
   tri({rim(a,.62f,dome*.7f),0,0,1},{rim(b,.62f,dome*.7f),1,0,1},{lens+face*dome,.5f,.5f,1},t,glow);
   tri({rim(a,1.34f,.0012f),0,0,bezel},{rim(b,1.34f,.0012f),1,0,bezel},{rim(b,1,0),1,1,bezel},m_paleSteel,1.f);tri({rim(a,1.34f,.0012f),0,0,bezel},{rim(b,1,0),1,1,bezel},{rim(a,1,0),0,1,bezel},m_paleSteel,1.f);}
  objectLighting=false;movingGeometry=false;}
 // Joints' ropes and chains (PropJoints.cpp jointLine): from the fixing to the prop, sagging by their slack; a
 // chain in beads of links, a rope a plain hemp tube; a pulley's two runs over its wheels; a snapped one's stub.
 tracePhase("ropes");
 if(!w.joints().empty()){static const Texture hemp{1,1,{0xff8c7552u}};
  auto unitOf=[](Point3 v){const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-6f?v*(1/l):Point3{};};
  auto crossOf=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
  for(int index=0;index<int(w.joints().size());++index){std::array<Point3,4> pts{};int count=0;if(!game.jointLine(level,index,pts,count)||count<2)continue;
   const auto&spec=w.joints()[size_t(index)];const bool broken=size_t(index)<w.jointStates().size()&&w.jointStates()[size_t(index)].broken;
   const bool chain=spec.kind==PropJointKind::Chain||spec.kind==PropJointKind::Winch;const float radius=spec.radius>0?spec.radius:chain?.011f:.012f;
   Point3 lo=pts[0],hi=pts[0];for(int k=1;k<count;++k){lo={std::min(lo.x,pts[size_t(k)].x),std::min(lo.y,pts[size_t(k)].y),std::min(lo.z,pts[size_t(k)].z)};hi={std::max(hi.x,pts[size_t(k)].x),std::max(hi.y,pts[size_t(k)].y),std::max(hi.z,pts[size_t(k)].z)};}
   {const auto span=hi-lo;if(!sphereVisible((lo+hi)*.5f,std::sqrt(span.x*span.x+span.y*span.y+span.z*span.z)*.5f+.4f))continue;}
   float length=spec.length>0?spec.length:std::sqrt((spec.to.x-spec.at.x)*(spec.to.x-spec.at.x)+(spec.to.y-spec.at.y)*(spec.to.y-spec.at.y)+(spec.to.z-spec.at.z)*(spec.to.z-spec.at.z));if(spec.kind==PropJointKind::Winch&&size_t(index)<w.jointStates().size()&&w.jointStates()[size_t(index)].length>0)length=w.jointStates()[size_t(index)].length;
   movingGeometry=true;objectLighting=true;objectLight=1;objectNormalLighting=nullptr;
   for(int seg=0;seg+1<count;++seg){const Point3 a=pts[size_t(seg)],b=pts[size_t(seg+1)];const auto ab=b-a;const float span=std::sqrt(ab.x*ab.x+ab.y*ab.y+ab.z*ab.z);if(span<1e-3f)continue;
    // Slack hangs as a parabola as deep as its spare length asks (length = span + 8 d^2 / 3 span).
    const float sag=count==2&&!broken&&length>span?std::sqrt(3*span*(length-span)/8):0.f;
    const int pieces=std::clamp(int(span/(chain?.022f:.08f)),2,chain?160:40);std::vector<Point3> c(size_t(pieces+1));std::vector<float> lit(c.size());
    for(int k=0;k<=pieces;++k){const float t=float(k)/float(pieces);c[size_t(k)]=a+ab*t-Point3{0,0,4*sag*t*(1-t)};lit[size_t(k)]=illumination(c[size_t(k)],{0,0,1});}
    std::vector<Point3> across(c.size()),up(c.size());
    for(size_t k=0;k<c.size();++k){const auto t=unitOf(c[std::min(k+1,c.size()-1)]-c[k?k-1:0]);auto u=k?across[k-1]-t*(across[k-1].x*t.x+across[k-1].y*t.y+across[k-1].z*t.z):crossOf(t,std::fabs(t.z)>.9f?Point3{0,1,0}:Point3{0,0,1});
     u=unitOf(u);if(u.x==0&&u.y==0&&u.z==0)u=unitOf(crossOf(t,std::fabs(t.z)>.9f?Point3{0,1,0}:Point3{0,0,1}));across[k]=u;up[k]=crossOf(t,u);}
    constexpr int sides=6;const Texture&finish=chain?m_paleSteel:hemp;
    auto ring=[&](size_t k,int side,float r){const float q=float(side%sides)*kTwoPi/sides;const auto o=across[k]*std::cos(q)+up[k]*std::sin(q);return MeshVertex{c[k]+o*r,float(side)/sides*.05f,float(k)*.06f,lit[k]*(.68f+.32f*(.5f+.5f*o.z))};};
    for(size_t k=0;k+1<c.size();++k){const float r0=chain?(k%2?radius*.55f:radius*1.5f):radius,r1=chain?((k+1)%2?radius*.55f:radius*1.5f):radius;
     for(int side=0;side<sides;++side){auto p=ring(k,side,r0),q=ring(k,side+1,r0),s=ring(k+1,side+1,r1),u=ring(k+1,side,r1);tri(p,q,s,finish,1.f);tri(p,s,u,finish,1.f);}}}
   objectLighting=false;
   // The fixing in the ceiling or wall, and a pulley's wheels.
   if(spec.propB<0||spec.kind==PropJointKind::Pulley){const float h=radius*2.4f;box(pts[0]-Point3{h,h,h},pts[0]+Point3{h,h,h},m_paleSteel,.95f);}
   if(spec.kind==PropJointKind::Pulley)for(int k:{1,2}){const float h=.05f;box(pts[size_t(k)]-Point3{h,.02f,h},pts[size_t(k)]+Point3{h,.02f,h},m_paleSteel,1.f);}
   movingGeometry=false;}}
 // Curtains, straps and cables (Cloth.cpp) as they hang now: a curtain's beads as a sheet of the ward curtain fabric, lit
 // on both faces; a strap as a leather ribbon turned across as the map hung it; a cable as a rubber tube through its beads.
 if(!m_staticGeometryBuild&&!w.cloths().empty()){std::vector<Point3> pts;const auto& hung=game.clothsSeen(level);const bool here=level==game.level();
  auto unitOf=[](Point3 v){const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-6f?v*(1/l):Point3{};};
  auto crossOf=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
  for(int index=0;index<int(hung.size());++index){const ClothRun& run=*hung[size_t(index)];const int cols=run.cols,rows=run.rows;pts.resize(size_t(run.beads));if(pts.size()<2)continue;
   for(int i=0;i<run.beads;++i){const auto x=run.space.bodies[size_t(i)].x;pts[size_t(i)]={x.x,x.y,x.z};}
   const auto& spec=run.spec;Point3 lo=pts[0],hi=pts[0];
   for(const auto& p:pts){lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};}
   {const auto span=hi-lo;if(!sphereVisible((lo+hi)*.5f,std::sqrt(span.x*span.x+span.y*span.y+span.z*span.z)*.5f+.3f))continue;}
   movingGeometry=true;objectLighting=false;objectNormalLighting=nullptr;
   auto quad=[&](MeshVertex a,MeshVertex b,MeshVertex c,MeshVertex d,const Texture& t){tri(a,b,c,t,1.f);tri(a,c,d,t,1.f);tri(a,c,b,t,1.f);tri(a,d,c,t,1.f);};   // both faces
   // Where fire has been (Heat.cpp): browned, then black, then not there, with a live edge round the hole while it eats.
   const std::vector<float>* burnt=here?game.clothBurnt(index):nullptr;if(burnt&&(int(burnt->size())!=cols*rows||std::none_of(burnt->begin(),burnt->end(),[](float b){return b>0;})))burnt=nullptr;
   static const EntityTraits glowing=[]{EntityTraits k;k.tinted=true;k.tint={1.1f,.32f,.08f};k.emissive=.55f;return k;}();
   auto weave=[](float u,float v){return .5f+.22f*std::sin(u*31.f+v*17.f)+.17f*std::sin(v*43.f-u*23.f)+.11f*std::sin(u*97.f+v*71.f);};
   constexpr float Through=.62f;   // how burnt it is where it comes apart
   // One cell of cloth cut fine: a corner each of place, sheet and how burnt.
   auto burntCell=[&](const std::array<MeshVertex,4>& c,const std::array<float,4>& b,const Texture& t){constexpr int cut=8;std::array<MeshVertex,(cut+1)*(cut+1)> v;std::array<float,(cut+1)*(cut+1)> k;
    for(int j=0;j<=cut;++j)for(int i=0;i<=cut;++i){const float x=float(i)/cut,y=float(j)/cut,w0=(1-x)*(1-y),w1=x*(1-y),w2=x*y,w3=(1-x)*y;auto& o=v[size_t(j*(cut+1)+i)];
     o.p=c[0].p*w0+c[1].p*w1+c[2].p*w2+c[3].p*w3;o.u=c[0].u*w0+c[1].u*w1+c[2].u*w2+c[3].u*w3;o.v=c[0].v*w0+c[1].v*w1+c[2].v*w2+c[3].v*w3;
     const float raw=b[0]*w0+b[1]*w1+b[2]*w2+b[3]*w3;k[size_t(j*(cut+1)+i)]=raw<=0?0.f:raw+(weave(o.u*1.2f,o.v*.8f)-.5f)*.5f*std::min(1.f,raw*4);
     o.light=1-.93f*std::clamp(k[size_t(j*(cut+1)+i)]*2.2f,0.f,1.f);}
    for(int j=0;j<cut;++j)for(int i=0;i<cut;++i){const size_t q[4]={size_t(j*(cut+1)+i),size_t(j*(cut+1)+i+1),size_t((j+1)*(cut+1)+i+1),size_t((j+1)*(cut+1)+i)};
     const float most=std::max({k[q[0]],k[q[1]],k[q[2]],k[q[3]]});if(most>Through)continue;
     const bool live=most>Through-.045f&&std::max({b[0],b[1],b[2],b[3]})<1.f;
     auto a=v[q[0]],bb=v[q[1]],cc=v[q[2]],d=v[q[3]];if(live)for(auto* e:{&a,&bb,&cc,&d})e->light=1;quad(a,bb,cc,d,live?lookFace(t,glowing):t);}};
   auto cellBurnt=[&](int col,int row,int right,int down){return burnt&&((*burnt)[size_t(row*cols+col)]>0||(*burnt)[size_t(row*cols+col+right)]>0||(*burnt)[size_t((row+down)*cols+col)]>0||(*burnt)[size_t((row+down)*cols+col+right)]>0);};
   if(spec.kind==ClothKind::Curtain){const Texture* fabric=finishMaterial(39);const Texture& t=fabric?*fabric:m_idFabricTexture;
    const Point3 rail=spec.to-spec.at;const float width=std::sqrt(rail.x*rail.x+rail.y*rail.y+rail.z*rail.z),drop=spec.drop>0?spec.drop:1.6f;
    auto at=[&](int col,int row){const float u=float(col)/float(cols-1)*width/1.2f,v=float(row)/float(rows-1)*drop/.8f;return MeshVertex{pts[size_t(row*cols+col)],u,v,1};};
    // It hangs in folds. The beads are 20 cm apart and know nothing about folds, so these are only drawn: a wave along the
    // rail, deeper toward the hem. A curtain hanging plumb and asleep needs three rows of them, not twelve.
    const float folds=spec.folds<0?.03f:spec.folds;
    if(folds>0&&!burnt){const float period=folds>.045f?.085f:.17f,cell=width/float(cols-1);const float away=length(Vec2{(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f}-player.pos);
     const int cut=std::clamp(int(std::ceil(cell/period*(away>12?3.f:6.f))),1,18);bool plumb=true;
     for(int col=0;col<cols&&plumb;++col){const auto &a=pts[size_t(col)],&b=pts[size_t((rows-1)*cols+col)];for(int row=1;row<rows;++row){const auto& p=pts[size_t(row*cols+col)];const float k=float(row)/float(rows-1);if(std::fabs(a.x+(b.x-a.x)*k-p.x)+std::fabs(a.y+(b.y-a.y)*k-p.y)>.03f){plumb=false;break;}}}
     std::vector<int> downs;if(plumb)downs={0,(rows-1)/2,rows-1};else for(int row=0;row<rows;++row)downs.push_back(row);
     const int across=(cols-1)*cut+1;auto fold=[&](int k,int row){const int col=std::min(k/cut,cols-2);const float t=float(k-col*cut)/float(cut);const auto &a=pts[size_t(row*cols+col)],&b=pts[size_t(row*cols+col+1)];Point3 p=a+(b-a)*t;
      const float along=(float(col)+t)*cell,down=float(row)/float(rows-1),wave=std::sin(along*kTwoPi/period+.6f*std::sin(along*3.1f+float(index)));Vec2 face{-(b.y-a.y),b.x-a.x};const float fl=length(face);if(fl>1e-4f)face=face*(1/fl);
      const float deep=folds*(.55f+.45f*down)*wave;p.x+=face.x*deep;p.y+=face.y*deep;return MeshVertex{p,along*1.35f/1.2f,down*drop/.8f,.86f+.14f*wave};};
     for(size_t j=0;j+1<downs.size();++j)for(int k=0;k+1<across;++k)quad(fold(k,downs[j]),fold(k+1,downs[j]),fold(k+1,downs[j+1]),fold(k,downs[j+1]),t);
     movingGeometry=false;continue;}
    for(int row=0;row+1<rows;++row)for(int col=0;col+1<cols;++col){if(!cellBurnt(col,row,1,1)){quad(at(col,row),at(col+1,row),at(col+1,row+1),at(col,row+1),t);continue;}
     const auto B=[&](int c,int l){return (*burnt)[size_t(l*cols+c)];};burntCell({at(col,row),at(col+1,row),at(col+1,row+1),at(col,row+1)},{B(col,row),B(col+1,row),B(col+1,row+1),B(col,row+1)},t);}}
   else if(spec.kind==ClothKind::Strap){const Point3 a0=spec.to-spec.at;Point3 across=unitOf({a0.x,a0.y,0});if(across.x==0&&across.y==0)across={1,0,0};const float half=(spec.width>0?spec.width:.05f)*.5f;
    std::vector<Point3> side(pts.size());float along=0;
    for(size_t k=0;k<pts.size();++k){const Point3 tng=unitOf(pts[std::min(k+1,pts.size()-1)]-pts[k?k-1:0]);side[k]=unitOf(across-tng*(across.x*tng.x+across.y*tng.y+across.z*tng.z))*half;}
    for(size_t k=0;k+1<pts.size();++k){const auto d=pts[k+1]-pts[k];const float step=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z),v0=along/.3f,v1=(along+step)/.3f;along+=step;
     const std::array<MeshVertex,4> c{MeshVertex{pts[k]-side[k],0,v0,1},{pts[k]+side[k],1,v0,1},{pts[k+1]+side[k+1],1,v1,1},{pts[k+1]-side[k+1],0,v1,1}};
     if(burnt&&((*burnt)[k]>0||(*burnt)[k+1]>0))burntCell(c,{(*burnt)[k],(*burnt)[k],(*burnt)[k+1],(*burnt)[k+1]},m_leatherTexture);else quad(c[0],c[1],c[2],c[3],m_leatherTexture);}}
   else{const float radius=spec.radius>0?spec.radius:.012f;std::vector<Point3> across(pts.size()),up(pts.size());
    for(size_t k=0;k<pts.size();++k){const auto t=unitOf(pts[std::min(k+1,pts.size()-1)]-pts[k?k-1:0]);auto u=k?across[k-1]-t*(across[k-1].x*t.x+across[k-1].y*t.y+across[k-1].z*t.z):crossOf(t,std::fabs(t.z)>.9f?Point3{0,1,0}:Point3{0,0,1});
     u=unitOf(u);if(u.x==0&&u.y==0&&u.z==0)u=unitOf(crossOf(t,std::fabs(t.z)>.9f?Point3{0,1,0}:Point3{0,0,1}));across[k]=u;up[k]=crossOf(t,u);}
    constexpr int sides=6;auto ring=[&](size_t k,int s){const float q=float(s%sides)*kTwoPi/sides;const auto o=across[k]*std::cos(q)+up[k]*std::sin(q);return MeshVertex{pts[k]+o*radius,float(s)/sides,float(k)*.08f,1};};
    for(size_t k=0;k+1<pts.size();++k)for(int s=0;s<sides;++s){const auto p=ring(k,s),q=ring(k,s+1),r=ring(k+1,s+1),u=ring(k+1,s);tri(p,q,r,m_rubberTexture,1.f);tri(p,r,u,m_rubberTexture,1.f);}
    // Where it is fixed: a small steel clamp at each held end.
    const float h=radius*2.2f;box(pts.front()-Point3{h,h,h},pts.front()+Point3{h,h,h},m_paleSteel,.95f);if(!spec.loose)box(pts.back()-Point3{h,h,h},pts.back()+Point3{h,h,h},m_paleSteel,.95f);}
   movingGeometry=false;}}

 // Services belong to the map; custom worlds never inherit campaign pipework.
 fixedPipes();
  for(const auto& press:w.compactors()){
   float z=game.compactorHeight(press);
   box({press.x1,press.y1,z},{press.x2,press.y2,z+.32f},m_metal,.9f);
   // The old press read as a floating sheet in wide map views. Give its
   // moving platen a legible, walk-around gantry: four legs, paired head
   // beams, ram guides and a telescoping hydraulic pair that follows the
   // actual cycle height. Keep the complete frame inside the existing press
   // footprint so the player route and crusher collision remain unchanged.
   float frameTop=std::min(w.ceilingHeight((press.x1+press.x2)*.5f,(press.y1+press.y2)*.5f)-.32f,press.raised+.62f);
   float frameBottom=press.bed+.08f;
   for(float x:{press.x1+.16f,press.x2-.16f})for(float y:{press.y1+.12f,press.y2-.12f}){
    box({x-.105f,y-.105f,frameBottom},{x+.105f,y+.105f,frameTop},iron,1.f);
    box({x-.16f,y-.16f,frameBottom+.02f},{x+.16f,y+.16f,frameBottom+.17f},m_hazard,.95f);
    box({x-.15f,y-.15f,frameTop-.2f},{x+.15f,y+.15f,frameTop},m_panelMetal,1.f);
   }
   box({press.x1+.08f,press.y1+.12f,frameTop-.28f},{press.x2-.08f,press.y1+.38f,frameTop-.08f},m_panelMetal,1.f);
   box({press.x1+.08f,press.y2-.38f,frameTop-.28f},{press.x2-.08f,press.y2-.12f,frameTop-.08f},m_panelMetal,1.f);
   for(float x:{(press.x1+press.x2)*.5f-.56f,(press.x1+press.x2)*.5f+.56f}){
    cylinder({x,press.y1+.25f,frameTop-.25f},{x,press.y1+.25f,z+.42f},.12f,m_pipeTexture);
    cylinder({x,press.y1+.25f,frameTop-.25f},{x,press.y1+.25f,frameTop-.06f},.205f,m_panelMetal);
   }
   // A segmented amber warning bar is visible from both the catwalk and the
   // lower press aisle, making the active machinery state readable at range.
   for(int segment=0;segment<5;++segment){float x=press.x1+.45f+segment*(press.x2-press.x1-.9f)/5.f;
    box({x,press.y1+.025f,frameTop-.34f},{x+.32f,press.y1+.055f,frameTop-.29f},game.state(press.stopState)?lamp:amber,1.6f);
   }
   for(float x:{press.x1+.4f,press.x2-.4f})
    cylinder({x,(press.y1+press.y2)*.5f,z+.32f},{x,(press.y1+press.y2)*.5f,w.ceilingHeight(x,press.y1)-.6f},.15f,m_pipeTexture);
  bool isolated=game.state(press.stopState)!=0;
  box({press.x1+.10f,press.y1-.005f,press.bed+1.80f},{press.x1+.22f,press.y1+.016f,press.bed+1.845f},isolated?lamp:amber,1.8f);
  quad({press.x1,press.y1-2,press.bed+.035f},{press.x2,press.y1-2,press.bed+.035f},{press.x2,press.y2,press.bed+.035f},{press.x1,press.y2,press.bed+.035f},m_floor,.8f,{2,4},{0,isolated?0.f:-game.elapsed()*.12f});
  quad({press.x1,press.y1-.06f,z},{press.x2,press.y1-.06f,z},{press.x2,press.y1-.06f,z+.25f},{press.x1,press.y1-.06f,z+.25f},m_hazard,.95f,{2,1});
 }
 // Electricity -- live leads' torn ends, Electricity hazards, rounds striking solids and
 // anything else that throws sparks or strikes an arc -- is drawn by one path (ElectricFx.cpp).
 // Sparks and bolts are self-lit, so straight to triangles; the smoke is lit as moving geometry (never
 // cached). Out of view or behind an occluder is asked once a shower or bolt.
 {const bool moving=movingGeometry;movingGeometry=true;
  ElectricFx::draw(game,level,eye,1.f/projection.focal(float(m_width)),[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light){tri({a,0,1},{b,1,1},{c,1,0},t,light);tri({a,0,1},{c,1,0},{d,0,0},t,light);},
   [&](Point3 lo,Point3 hi){const Point3 half=(hi-lo)*.5f;return !sphereVisible(lo+half,std::sqrt(half.x*half.x+half.y*half.y+half.z*half.z))||hidden(lo,hi);});
  movingGeometry=moving;}
 tracePhase("cloth");
 for(const auto& terminal:w.terminals())if(terminal.activateState){
  float z=w.floorHeight(terminal.position.x,terminal.position.y)+terminal.z;
  {
   // Keep the status lamp on the desk/bezel edge. A fixed -Y offset lands on
   // the CRT phosphor for pedestal terminals that face -Y / authored yaw.
   float yaw=terminal.yaw;if(std::fabs(yaw)<1e-4f)yaw=kPi;
   Vec2 front{std::sin(yaw),std::cos(yaw)},side{front.y,-front.x};
   Vec2 p=terminal.position+front*.29f+side*.20f;
   float lampZ=z+(terminal.desk?.832f:.70f);
   box({p.x-.025f,p.y-.025f,lampZ},{p.x+.025f,p.y+.025f,lampZ+.023f},game.state(terminal.activateState)?lamp:amber,1.8f);
  }
 }
 // Anomalies show as a slow vortex of pale motes in their hazard box, so players can read and avoid
 // them. Fire, steam, gas and the rest are the air's own (Particles.cpp, at the end of the scene).
 for(const auto& hazard:w.hazards())if(hazard.kind==Hazard::Kind::Anomaly&&game.hazardActive(hazard)){
  static Texture mote=[](){Texture t{16,16,std::vector<uint32_t>(256)};t.clampEdges=true;
   for(int y=0;y<16;++y)for(int x=0;x<16;++x){float dx=(x-7.5f)/8,dy=(y-7.5f)/8,d=dx*dx+dy*dy;t.pixels[y*16+x]=d<.55f?0xffd8f4ffu:d<1?0xff7fc8e8u:0;}return t;}();
  Point3 side{-std::sin(player.angle),std::cos(player.angle),0},c{(hazard.x1+hazard.x2)*.5f,(hazard.y1+hazard.y2)*.5f,hazard.bottom};
  float r=std::min(hazard.x2-hazard.x1,hazard.y2-hazard.y1)*.5f,t=game.elapsed();
  {
   // Pinpoint glints that crawl over the surface and now and then lift off it,
   // shrinking as they rise and twinkling out of step: the tingle before the bite.
   for(int i=0;i<18;++i){float k=std::fmod(i*.618f,1.f),a=t*(.5f+k*.6f)+i*2.4f,d=r*(.2f+.75f*k),rise=std::fmod(t*.22f+k*1.7f,1.f),h=.1f+rise*rise*1.1f,sz=(.022f+.028f*k)*(1.f-.6f*rise);
    float glint=1.3f+1.1f*std::max(0.f,std::sin(t*(17.f+k*9.f)+i*3.1f));
    Point3 p{c.x+std::cos(a)*d,c.y+std::sin(a)*d,c.z+h};
    // Wading through it, the glints at the player's own face would fill the view: they shrink away.
    const float fade=std::clamp((length(Vec2{p.x,p.y}-player.pos)-.3f)/.9f,0.f,1.f);if(fade<=0)continue;sz*=fade;
    Point3 up{0,0,sz};quad(p-side*sz-up,p+side*sz-up,p+side*sz+up,p-side*sz+up,mote,std::max(1.5f,glint));}   // under 1.5 it is a surface, and we were asking every lamp in the room how well it lit a spark
  }
 }
 // Falling ash (Game::ashFall): flakes in a box that moves with the camera,
 // each on its own slow tumble down the wind; a storm fills the air with them.
 if(const float ash=game.ashFall();ash>0&&level==game.level()){
  static const Texture flake=[](){Texture t{8,8,std::vector<uint32_t>(64)};t.clampEdges=true;t.transparent=true;
   for(int y=0;y<8;++y)for(int x=0;x<8;++x){float dx=(x-3.5f)/4,dy=(y-3.5f)/4,a=std::clamp(1-std::sqrt(dx*dx+dy*dy),0.f,1.f);t.pixels[y*8+x]=(std::uint32_t(a*210.f)<<24)|0xc9c4bdu;}return t;}();
  constexpr float Box=14.f;const float t=game.elapsed(),storm=game.stormIntensity();
  const Point3 eye{player.pos.x,player.pos.y,player.z+player.eye},side{-std::sin(player.angle),std::cos(player.angle),0};
  const int count=int(ash*ash*1600.f);
  for(int i=0;i<count;++i){unsigned h=unsigned(i)*2654435761u;auto rnd=[&](int k){h^=h>>15;h*=2246822519u;h^=h>>13;h+=unsigned(k)*3266489917u;return float(h&65535u)/65535.f;};
   const float fall=.35f+rnd(1)*.4f+storm*1.2f,windX=.5f+storm*3.5f,windY=.2f+storm*1.2f;
   auto wrap=[&](float v,float c){return c-Box*.5f+std::fmod(std::fmod(v-(c-Box*.5f),Box)+Box,Box);};
   Point3 p{wrap(rnd(2)*Box+t*windX+std::sin(t*.9f+i)*.3f,eye.x),wrap(rnd(3)*Box+t*windY,eye.y),wrap(rnd(4)*Box-t*fall,eye.z)};
   const float size=.025f+rnd(5)*.035f;const Point3 up{0,0,size};
   quad(p-side*size-up,p+side*size-up,p+side*size+up,p-side*size+up,flake,1.1f);}
 }
 // Empty suits hung on hooks: the hazmat ragdoll, thinned so it reads empty, lit as one object.
 tracePhase("effects");
 // An empty suit on a hook does nothing at all until somebody walks into it. Until then it's furniture.
 auto drawSuit=[&](const Ragdoll& suit){if(!sphereVisible({suit.p[0].x,suit.p[0].y,suit.p[0].z},1.3f))return;
  suit.skin(m_suitPose);const auto&vertices=Ragdoll::asset().vertices;
  bool coveredSuit=false;
  if(otherRoom&&!m_staticGeometryBuild&&!vertices.empty()){
   auto lo=m_suitPose[0],hi=lo;
   for(size_t i=1;i<vertices.size();++i){const auto& v=m_suitPose[i];
    lo.x=std::min(lo.x,v.x);lo.y=std::min(lo.y,v.y);lo.z=std::min(lo.z,v.z);
    hi.x=std::max(hi.x,v.x);hi.y=std::max(hi.y,v.y);hi.z=std::max(hi.z,v.z);
   }
   Point3 a{lo.x,lo.y,lo.z},b{hi.x,hi.y,hi.z};coveredSuit=behindRoomWall(a,b,a,b);
  }
  objectLighting=true;objectLight=illumination({suit.p[1].x,suit.p[1].y,suit.p[1].z},{0,0,1});
  if(!coveredSuit)for(size_t i=0;i+2<vertices.size();i+=3){MeshVertex face[3];for(int j=0;j<3;++j){auto p=m_suitPose[i+j];face[j]={{p.x,p.y,p.z},vertices[i+j].u,vertices[i+j].v};}
   tri(face[0],face[1],face[2],m_hazmatTextures[vertices[i].material],.95f);}
  objectLighting=false;
  // its wire hanger: the hook down from the rail, the two arms out to the shoulders, the bar between them
  if(suit.pin>=0&&suit.pin2>=0){const Point3 hook{suit.hook.x,suit.hook.y,suit.hook.z},l{suit.pinAt.x,suit.pinAt.y,suit.pinAt.z+.03f},r{suit.pinAt2.x,suit.pinAt2.y,suit.pinAt2.z+.03f};
   const Point3 neck{(l.x+r.x)*.5f,(l.y+r.y)*.5f,std::max(l.z,r.z)+.07f};
   cylinder(hook,neck,.006f,m_paleSteel);cylinder(neck,l,.006f,m_paleSteel);cylinder(neck,r,.006f,m_paleSteel);cylinder(l,r,.005f,m_paleSteel);}
 };
 {std::uint64_t key=geometryKey;auto mix=[&](std::uint64_t v){key^=v;key*=1099511628211ull;};bool any=false;
  const auto& suits=game.hungSuits(w.level());const int slot=43*Game::MaxChunks+level;
  auto still=[&](const Ragdoll& suit){return m_gpuFrame&&m_pixelLighting&&suit.initialized&&suit.sleeping;};
  for(size_t i=0;i<suits.size();++i){if(!still(suits[i])){if(suits[i].initialized)drawSuit(suits[i]);continue;}
   any=true;mix(i+1);for(const auto&q:suits[i].p)for(float v:{q.x,q.y,q.z})mix(std::bit_cast<std::uint32_t>(v));}
  if(m_gpuFrame&&!any)m_gpu->dropStaticCache(slot);
  if(any&&m_gpu->beginStaticCache(slot,key)){const int before=shadowBudget;m_staticGeometryBuild=true;shadowBudget=400000;
   for(const auto&suit:suits)if(still(suit))drawSuit(suit);
   m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=before;objectAir=SoftwareRenderer::NoBounceAir;}}
 tracePhase("suits");
 if(w.campaign()&&w.hasLift()){
  // The shaft, cab and the hazmat casualty belong to every lift map.
  const auto& corpse=game.hazmat();
  if(corpse.initialized&&sphereVisible({corpse.p[0].x,corpse.p[0].y,corpse.p[0].z},2.1f)){
   quad({8.25f,6.7f,.009f},{9.55f,6.7f,.009f},{9.55f,7.9f,.009f},{8.25f,7.9f,.009f},m_blood,1.1f);
   quad({8.05f,7.7f,.010f},{8.43f,7.7f,.010f},{8.43f,8.13f,.010f},{8.05f,8.13f,.010f},m_blood,.9f);
   // Narrow contact smears lead into the final collapse, not an even halo.
   quad({9.00f,7.58f,.011f},{9.20f,7.49f,.011f},{9.72f,8.28f,.011f},{9.55f,8.39f,.011f},m_blood,.82f);
   quad({9.49f,8.21f,.012f},{9.62f,8.15f,.012f},{9.94f,8.62f,.012f},{9.83f,8.69f,.012f},m_blood,.72f);
   bool poseChanged=!m_hazmatPoseValid;
   for(int joint=0;joint<Ragdoll::Count&&!poseChanged;++joint){auto a=corpse.p[joint],b=m_hazmatPoseJoints[joint];poseChanged=a.x!=b.x||a.y!=b.y||a.z!=b.z;}
   if(poseChanged){corpse.skin(m_hazmatPose);m_hazmatPoseJoints=corpse.p;m_hazmatPoseValid=true;}
   const auto&posed=m_hazmatPose;auto&vertices=Ragdoll::asset().vertices;objectLighting=true;objectLight=illumination({corpse.p[1].x,corpse.p[1].y,corpse.p[1].z},{0,0,1});
   for(size_t i=0;i<vertices.size();i+=3){MeshVertex face[3];for(int j=0;j<3;++j){auto p=posed[i+j];face[j]={{p.x,p.y,p.z},vertices[i+j].u,vertices[i+j].v};}
    tri(face[0],face[1],face[2],m_hazmatTextures[vertices[i].material],.95f);
    // The blood follows the skinned chest surface, not a floating world card.
    bool patch=vertices[i].material==0;float front=0;for(int j=0;j<3;++j){auto p=vertices[i+j].p;patch&=p.x>-.40f&&p.x<.40f&&p.z>.72f&&p.z<1.42f;front+=p.y;}
    if(patch&&std::fabs(front)>.02f){auto n=cross3(face[1].p-face[0].p,face[2].p-face[0].p);auto a=vertices[i+1].p-vertices[i].p,b=vertices[i+2].p-vertices[i].p;float restY=a.z*b.x-a.x*b.z;float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);n=n*((restY*front<0?-1.f:1.f)*.004f/std::max(.00001f,len));
     for(int j=0;j<3;++j){face[j].p=face[j].p+n;auto p=vertices[i+j].p;face[j].u=p.x/.8f+.5f;face[j].v=1-(p.z-.72f)/.7f;}tri(face[0],face[1],face[2],m_blood,.95f);
    }
   }
   objectLighting=false;
  }
  // Theatre-like shaft bays: readable machinery silhouettes within the window
  // sightline, backed by opaque walls instead of distant explorable rooms.
  for(float z:{-3.f,3.f,6.f,9.f}){
   for(float x:{8.16f,15.84f}){
    if(z==3)facility(6,x<12?8.5f:15.5f,11.65f,z+.12f,2.38f,.70f,1.26f,kPi*.5f);
    else if(z==6){for(float y:{10.7f,12.2f,13.7f})facility(8,x,y,z+.55f,.7856f,.136f,1.0656f,kPi*.5f);}
    else if(z==-3){for(float y:{10.8f,12.f,13.2f}){cylinder({x,y,z+.12f},{x,y,z+2.45f},.12f,m_pressureMetal);for(float h:{.4f,1.9f})cylinder({x,y,z+h},{x,y,z+h+.09f},.18f,m_metal);}}
    else {box({x-.06f,10.2f,z},{x+.06f,13.8f,z+2.35f},m_bulkhead,1.f);}
   }
   // Different color accents and heavy cross-members identify a passing level.
   auto&accent=z==-3?blue:z==6?red:amber;
   for(float x:{8.95f,14.95f}){box({x,9.2f,z+2.28f},{x+.10f,14.8f,z+2.42f},m_metal,.9f);box({x+.025f,10.3f,z+2.24f},{x+.075f,13.7f,z+2.27f},accent,1.65f);}
  }
  // Close guide rails and repeated height markers supply real parallax during
  // ascent and much faster upward optical flow during the scripted fall.
  for(float x:{9.45f,14.45f}){
   box({x,10.5f,-8.9f},{x+.10f,10.64f,12.f},m_metal,.9f);
   box({x,13.35f,-8.9f},{x+.10f,13.49f,12.f},m_metal,.9f);
   for(int band=-7;band<10;++band){float z=band*1.2f;box({x-.025f,13.30f,z},{x+.125f,13.34f,z+.10f},band<0?red:amber,1.65f);}
  }
  auto phase=w.liftPhase();float phaseTime=w.liftPhaseTime(),cab=w.liftHeight();
  bool broken=phase==World::LiftPhase::Falling||phase==World::LiftPhase::Caught||phase==World::LiftPhase::Crashed;
  bool scrape=phase==World::LiftPhase::Falling||(phase==World::LiftPhase::Caught&&phaseTime<.35f)||(phase==World::LiftPhase::Crashed&&phaseTime<.45f);
  movingGeometry=true;
  if(broken&&phase!=World::LiftPhase::Crashed){float sway=.12f*std::sin(phaseTime*11.f);Point3 a{14.25f,11.5f,cab+2.9f},b{14.25f+sway,11.5f,cab+1.6f},c{14.3f+sway*1.8f,11.5f,cab+.85f};
   quad(a,b,b+Point3{0,.035f,0},a+Point3{0,.035f,0},m_metal,.8f,{1,3});quad(b,c,c+Point3{0,.035f,0},b+Point3{0,.035f,0},m_metal,.8f,{1,2});
  }
  if(scrape)for(float x:{9.65f,14.35f})for(int i=0;i<12;++i){float life=std::fmod(phaseTime*2.7f+i*.137f,1.f),y=12.1f+i*.055f,z=cab+.65f+life*1.7f;
   quad({x,y,z},{x,y+.012f,z},{x,y+.06f,z+.10f+life*.15f},{x,y+.048f,z+.10f+life*.15f},i%3?amber:lamp,1.8f);
  }
  movingGeometry=false;
  movingGeometry=true;
  float z=w.liftHeight();bool ready=w.liftPhase()==World::LiftPhase::Ready,crashed=w.liftPhase()==World::LiftPhase::Crashed;
  // Modular freight cab: structural frame, recessed kick panels, wide cage
  // windows and split doors. Detail is geometry using the purchased materials.
  box({10,10,z-.25f},{14,14,z},m_pressureMetal,1.05f);
  quad({10.3f,10.3f,z+.004f},{13.7f,10.3f,z+.004f},{13.7f,13.7f,z+.004f},{10.3f,13.7f,z+.004f},m_floor,1.f,{2,2});
  for(float y:{10.18f,13.62f})quad({10.2f,y,z+.01f},{13.8f,y,z+.01f},{13.8f,y+.16f,z+.01f},{10.2f,y+.16f,z+.01f},m_hazard,1.1f);
  box({10,10,z+2.6f},{14,14,z+2.8f},m_bulkhead,.9f);
  for(float y:{10.15f,13.65f})box({10.12f,y,z+2.42f},{13.88f,y+.2f,z+2.6f},m_metal,.85f);
  for(float x:{10.8f,12.85f})box({x,10.25f,z+2.50f},{x+.10f,13.75f,z+2.59f},m_metal,.85f);
  // Recessed utility panels and ventilation keep the cab from reading as a box.
  for(float y:{10.7f,12.6f}){box({10.125f,y,z+1.65f},{10.15f,y+.6f,z+2.08f},iron,.8f);for(int i=0;i<5;++i)box({10.15f,y+.04f,z+1.69f+i*.07f},{10.18f,y+.56f,z+1.71f+i*.07f},m_metal,.85f);}
  for(float x:{10.f,13.88f}){
   box({x,10,z},{x+.12f,14,z+.65f},m_pressureWall,.95f);
   box({x,10,z+2.12f},{x+.12f,14,z+2.6f},m_panelMetal,.9f);
   for(float y:{10.05f,11.95f,13.8f})box({x,y,z},{x+.12f,y+.15f,z+2.6f},m_metal,.8f);
   float rail=x<11?10.16f:13.78f;
   box({rail,10.2f,z+.82f},{rail+.06f,13.8f,z+.89f},m_metal,1.1f);
   for(float y:{10.6f,12.9f})box({x+.015f,y,z+.13f},{x+.1f,y+.45f,z+.47f},m_bulkhead,1.05f);
  }
  for(float y:{10.f,13.88f}){
   box({10,y,z},{11,y+.12f,z+2.6f},m_panelMetal,1.f);
   box({13,y,z},{14,y+.12f,z+2.6f},m_panelMetal,1.f);
   box({11,y,z+2.2f},{13,y+.12f,z+2.6f},m_panelMetal,1.f);
   float opening=y==10?(ready?1.f:w.liftPhase()==World::LiftPhase::Ascending?1-std::min(1.f,w.liftPhaseTime()/.65f):0.f):(crashed?std::clamp((w.liftPhaseTime()-3.f)/.65f,0.f,1.f):0.f);
   for(int leaf=0;leaf<2;++leaf){float left=11+leaf+(leaf?opening:-opening),right=left+1;
    box({left,y,z},{right,y+.12f,z+1.12f},m_bulkhead,1.f);
    box({left,y,z+1.82f},{right,y+.12f,z+2.2f},m_bulkhead,1.f);
    for(float post:{left,left+.47f,right-.06f})box({post,y,z+1.12f},{post+.06f,y+.12f,z+1.82f},m_metal,.8f);
    box({left,y,z+1.45f},{right,y+.12f,z+1.49f},m_metal,.8f);
   }
   // Load plate and threshold tracks stay on the fixed door frame.
   box({10.94f,y-.025f,z+.01f},{13.06f,y+.145f,z+.035f},m_metal,1.f);
  }
  quad({12.7f,13.865f,z+2.23f},{11.3f,13.865f,z+2.23f},{11.3f,13.865f,z+2.56f},{12.7f,13.865f,z+2.56f},m_liftSign,1.2f);
  // Header-mounted sign leaves the passing scenery window unobstructed.
  box({13.84f,10.88f,z+2.14f},{13.89f,12.12f,z+2.52f},m_panelMetal,.95f);
  quad({13.833f,10.95f,z+2.16f},{13.833f,12.05f,z+2.16f},{13.833f,12.05f,z+2.50f},{13.833f,10.95f,z+2.50f},m_liftDispatch,1.2f);
  bool alarm=w.liftPhase()==World::LiftPhase::Jammed||w.liftPhase()==World::LiftPhase::Falling||w.liftPhase()==World::LiftPhase::Caught;
  auto&signal=alarm&&int(game.elapsed()*2)%2?m_redPaint:amber;
  for(float x:{10.65f,13.25f})box({x,13.70f,z+2.27f},{x+.1f,13.82f,z+2.49f},signal,1.8f);
  for(float x:{10.15f,13.75f})box({x,10.3f,z+2.8f},{x+.045f,10.35f,crashed||w.liftPhase()==World::LiftPhase::Falling||w.liftPhase()==World::LiftPhase::Caught?z+3.2f:15.8f},m_metal,.7f);
  box({11.3f,11.6f,z+2.8f},{12.7f,12.4f,z+3.05f},m_pressureMetal,.8f);
  // The sealed surface gates stay in the shaft when the room plunges away.
  box({10,14.05f,9},{14,14.25f,12},m_bulkhead,1.f);
  quad({13.8f,14.04f,10.5f},{10.2f,14.04f,10.5f},{10.2f,14.04f,11.3f},{13.8f,14.04f,11.3f},m_surfaceSign,1.1f);
 }
 movingGeometry=false;
 tracePhase("special");
 // A desk with a letter on it does not move. Drawn fresh every frame it was never in a lamp's shadow map, so every desk in
 // the game has stood in the light for two years without a shadow. Where nothing about them changes they are baked.
 const int deskSlot=42*Game::MaxChunks+level;const int deskBudget=shadowBudget;
 const bool restingDesks=m_gpuFrame&&m_pixelLighting&&!w.terminals().empty()&&!w.hasLift()&&std::none_of(w.terminals().begin(),w.terminals().end(),[](const auto&t){return t.reactorAction!=0;});
 if(m_gpuFrame&&!restingDesks)m_gpu->dropStaticCache(deskSlot);
 const bool drawDesks=!restingDesks||m_gpu->beginStaticCache(deskSlot,geometryKey);
 if(restingDesks&&drawDesks){m_staticGeometryBuild=true;shadowBudget=400000;}
 if(drawDesks)for(auto&terminal:w.terminals()){movingGeometry=w.hasLift()&&terminal.control;float x=terminal.position.x,y=terminal.position.y,h=w.floorHeight(x,y)+terminal.z;
  if(terminal.paper()){
   // Paper is a sheet, not a screen: put down on its bench a little askew, or
   // taped flat to the wall it faces.
   const auto& sheet=m_paperProps[static_cast<size_t>(terminal.readable)-1];
   const bool letter=terminal.readable==Readable::Letter,sticky=terminal.readable==Readable::Sticky;
   const float hw=sticky?.038f:letter?.105f:.075f,hh=sticky?.038f:letter?.1485f:.105f;
   if(terminal.taped){
    const Vec2 side{std::cos(terminal.yaw),-std::sin(terminal.yaw)},l=terminal.position-side*hw,r=terminal.position+side*hw;
    quad({l.x,l.y,h-hh},{r.x,r.y,h-hh},{r.x,r.y,h+hh},{l.x,l.y,h+hh},sheet,1.f);
   }else{
    const float deskTop=h+.75f;
    if(terminal.surface<0){
     box({x-.48f,y-.36f,deskTop},{x+.42f,y+.36f,deskTop+.065f},m_metal,.95f);
     for(float legX:{x-.39f,x+.33f})for(float legY:{y-.27f,y+.27f})
      box({legX-.045f,legY-.045f,h},{legX+.045f,legY+.045f,deskTop},m_panelMetal,.9f);
    }
    const float a=terminal.yaw+.22f,z=terminal.surface<0?deskTop+.068f:h+terminal.surface+.004f;const Vec2 u{std::cos(a)*hw,std::sin(a)*hw},v{-std::sin(a)*hh,std::cos(a)*hh};
    quad({x-u.x-v.x,y-u.y-v.y,z},{x+u.x-v.x,y+u.y-v.y,z},{x+u.x+v.x,y+u.y+v.y,z},{x-u.x+v.x,y-u.y+v.y,z},sheet,1.f);
   }
   continue;
  }
  if(terminal.control){
   box({x-.27f,y-.18f,h},{x+.27f,y+.18f,h+.2f},m_panelMetal,.9f);
   facility(8,x,y,h+.2f,.36f,.54f,.75f,kPi*.5f);
  }else if(terminal.reactorAction>=2){
   // Mechanical gate valve: pipe, flanges, valve body, projecting stem and wheel.
   // No electrical switch housing is reused behind the handwheel.
   cylinder({x,y+.12f,h},{x,y+.12f,h+2.45f},.09f,m_pressureMetal);
   for(float z:{.12f,.78f,1.38f,2.32f})cylinder({x,y+.12f,h+z},{x,y+.12f,h+z+.08f},.15f,m_metal);
   cylinder({x,y+.12f,h+.92f},{x,y+.12f,h+1.23f},.17f,m_metal);
   cylinder({x,y+.12f,h+1.08f},{x,y-.19f,h+1.08f},.045f,m_metal);
   cylinder({x,y-.17f,h+1.08f},{x,y-.22f,h+1.08f},.07f,m_metal);
   for(int i=0;i<12;++i){float a=i*kPi/6,b=(i+1)*kPi/6;
    auto point=[&](float angle,float radius,float depth){return Point3{x+radius*std::cos(angle),y+depth,h+1.08f+radius*std::sin(angle)};};
    quad(point(a,.23f,-.23f),point(b,.23f,-.23f),point(b,.19f,-.23f),point(a,.19f,-.23f),m_metal,1.f);
    quad(point(a,.19f,-.19f),point(b,.19f,-.19f),point(b,.23f,-.19f),point(a,.23f,-.19f),m_metal,1.f);
    quad(point(a,.23f,-.19f),point(b,.23f,-.19f),point(b,.23f,-.23f),point(a,.23f,-.23f),m_metal,.9f);
    if(i%3==0)cylinder({x,y-.21f,h+1.08f},point(a,.20f,-.21f),.014f,m_metal);
   }
   // Small identification tag clamped to the pipe, below the mechanical assembly.
   box({x-.16f,y-.005f,h+.46f},{x+.16f,y+.02f,h+.60f},m_panelMetal,.9f);
   quad({x+.15f,y-.01f,h+.47f},{x-.15f,y-.01f,h+.47f},{x-.15f,y-.01f,h+.59f},{x+.15f,y-.01f,h+.59f},terminal.reactorAction==2?m_feedSign:m_returnSign,1.f);
  }else{
   // A terminal placed within a solid fixture's footprint (a desk) uses that
   // furniture's own computer models; only freestanding ones get a console.
   // A campaign records bench is skipped only on a desk, which carries its own CRT.
   bool onFurniture=false,onDesk=false;
   for(const auto&f:w.fixtures()){float dx=x-f.position.x,dy=y-f.position.y,c=std::cos(f.yaw),s=std::sin(f.yaw);
    bool inside=f.solid&&std::fabs(dx*c-dy*s)<f.width*.5f&&std::fabs(dx*s+dy*c)<f.depth*.5f;
    onFurniture|=inside;onDesk|=inside&&(f.model==model::desk||f.model==model::desk_corner||f.model==model::lab_exec_desk);}
   if(onDesk){
   }else if(terminal.desk&&terminal.reactorAction==0){
    // Personnel records belong on a computer, visually distinct from switchgear.
    // Floor terminals get a grounded service bench. Authored height means the CRT
    // already sits on a built island or console — do not stack another table on it.
    float terminalYaw=terminal.yaw;
    float deskTop=terminal.z>.2f?h:h+.75f;
    if(terminal.z<=.2f){
     box({x-.48f,y-.36f,deskTop},{x+.42f,y+.36f,deskTop+.065f},m_metal,.95f);
     for(float legX:{x-.39f,x+.33f})for(float legY:{y-.27f,y+.27f})
      box({legX-.045f,legY-.045f,h},{legX+.045f,legY+.045f,deskTop},m_panelMetal,.9f);
     box({x+.30f,y-.27f,h+.16f},{x+.36f,y+.27f,h+.21f},m_metal,.85f);
    }
    float keyboardX=x+std::sin(terminalYaw)*.22f,keyboardY=y+std::cos(terminalYaw)*.22f;
    float halfX=std::fabs(std::cos(terminalYaw))*.14f+std::fabs(std::sin(terminalYaw))*.105f;
    float halfY=std::fabs(std::sin(terminalYaw))*.14f+std::fabs(std::cos(terminalYaw))*.105f;
    box({keyboardX-halfX,keyboardY-halfY,deskTop+.07f},{keyboardX+halfX,keyboardY+halfY,deskTop+.10f},m_panelMetal,1.f);
    facility(11,x,y,deskTop+(terminal.z>.2f?0.f:.0675f),.386509f,.53235f,.50505f,terminalYaw);
   }else if(!onFurniture){
    box({x-.24f,y-.24f,h},{x+.24f,y+.24f,h+.405f},m_panelMetal,.9f);
    box({x-.27f,y-.27f,h+.405f},{x+.27f,y+.27f,h+.445f},m_panelMetal,1.f);
    // Honor authored yaw so Exclusion/custom CRTs face their controls; legacy
    // zero-yaw terminals keep the original -Y facing.
    float terminalYaw=std::fabs(terminal.yaw)<1e-4f?kPi:terminal.yaw;
    facility(11,x,y,h+.445f,.386509f,.53235f,.50505f,terminalYaw);
   }
   if(terminal.reactorAction==1){box({x-.2f,y-.295f,h+.28f},{x+.2f,y-.24f,h+.39f},m_metal,1.f);box({x-.15f,y-.30f,h+.33f},{x+.11f,y-.296f,h+.345f},iron,1.f);box({x+.15f,y-.302f,h+.32f},{x+.17f,y-.295f,h+.34f},w.reactorStage()>=World::ReactorStage::DiskLoaded?blue:amber,1.8f);}
  }
 }
 if(restingDesks&&drawDesks){m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=deskBudget;}
 movingGeometry=false;
 if(w.hasLift()&&w.reactorStage()==World::ReactorStage::NoDisk){auto p=World::reactorDiskPosition();prop(m_clutterMeshes[5],m_clutterTextures[5],p.x,p.y,.018f,0,.28f,World::ReactorDiskZ);}
 // Alpha-blend damage into the rendered wall so its grain and lighting remain visible.
 static const Texture impact=[](){Texture t{24,24,std::vector<std::uint32_t>(24*24)};
  for(int y=0;y<24;++y)for(int x=0;x<24;++x){float dx=(x-11.5f)/11.5f,dy=(y-11.5f)/11.5f;
   unsigned noise=(unsigned(x)*73856093u^unsigned(y)*19349663u^0x9e3779b9u);float jitter=float(noise%101u)/100.f;
   float distance=std::sqrt(dx*dx+dy*dy)*(1.08f+(jitter-.5f)*.3f);
   float soot=std::clamp((.9f-distance)*1.4f,0.f,1.f)*std::clamp((distance-.3f)*4.f,0.f,1.f);
   unsigned alpha=unsigned(std::clamp(soot*(.6f+jitter*.4f),0.f,1.f)*215.f);
   t.pixels[size_t(y*24+x)]=(alpha<<24)|0x00070808u;
  }
  t.clampEdges=true;t.transparent=true;return t;}();
 // The hole itself: an opaque, alpha-tested crater with its own relief and
 // normals. The parallax path displaces the bowl with the view, so the chip
 // reads as a chunk taken out of the surface rather than a dark sticker.
 static const Texture crater=[](){const int n=32;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;
  std::vector<float> height(size_t(n*n));
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){float dx=(x-15.5f)/15.5f,dy=(y-15.5f)/15.5f;
   unsigned noise=(unsigned(x)*73856093u^unsigned(y)*19349663u^0x4f1bbcdcu);noise=(noise^(noise>>13))*1274126177u;float jitter=float((noise>>24)&255u)/255.f;
   float r=std::sqrt(dx*dx+dy*dy)*(1.f+(jitter-.5f)*.22f);
   // A ragged outline: the edge wanders with angle, never a clean circle.
   float angle=std::atan2(dy,dx),edge=.78f+.1f*std::sin(angle*5.f+jitter)+.06f*std::sin(angle*11.f+1.7f);
   float bowl=std::clamp(1.f-r/edge,0.f,1.f),depth=std::sqrt(bowl)*(1.f-jitter*.2f);
   height[size_t(y*n+x)]=1.f-depth;
   // Dark core where the round went in; round it a band of chipped, freshly
   // exposed substrate, brighter and broken, fading into the surface.
   bool inside=r<edge;float core=std::clamp((edge*.42f-r)*12.f,0.f,1.f);
   float chips=r>edge*.45f?(.42f+.3f*jitter)*(jitter>.18f?1.f:.4f):0.f;
   float shade=core*.03f+(1.f-core)*chips;unsigned v=unsigned(std::clamp(shade,0.f,1.f)*255.f);
   t.pixels[size_t(y*n+x)]=((inside?0xffu:0u)<<24)|(v<<16)|(unsigned(v*.95f)<<8)|unsigned(v*.88f);
  }
  prepareDecal(t,true);
  t.relief.resize(size_t(n*n));for(size_t i=0;i<height.size();++i)t.relief[i]=std::uint8_t(std::round(height[i]*255.f));
  auto sample=[&](int x,int y){x=std::clamp(x,0,n-1);y=std::clamp(y,0,n-1);return height[size_t(y*n+x)];};
  std::vector<Point3> normals;normals.reserve(size_t(n*n));
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){float gx=(sample(x+1,y)-sample(x-1,y))*3.f,gy=(sample(x,y+1)-sample(x,y-1))*3.f;Point3 nn{-gx,gy,1.f};float l=std::sqrt(nn.x*nn.x+nn.y*nn.y+nn.z*nn.z);normals.push_back(nn*(1.f/l));}
  t.normalLevels.push_back(std::move(normals));
  int w=n,h=n;while(w>1||h>1){int nw=std::max(1,w/2),nh=std::max(1,h/2);std::vector<Point3> next(size_t(nw*nh));auto&previous=t.normalLevels.back();
   for(int y=0;y<nh;++y)for(int x=0;x<nw;++x){Point3 sum{};for(int j=0;j<2;++j)for(int i=0;i<2;++i)sum=sum+previous[size_t(std::min(h-1,y*2+j)*w+std::min(w-1,x*2+i))];float l=std::sqrt(sum.x*sum.x+sum.y*sum.y+sum.z*sum.z);next[size_t(y*nw+x)]=l>.00001f?sum*(1.f/l):Point3{0,0,1};}
   t.normalLevels.push_back(std::move(next));w=nw;h=nh;}
  t.parallaxScale=.12f;return t;}();
 // A blast leaves a broad scorch on the floor.
 // A scar for each material a round can strike: pale spall off concrete and rock, a bright ring round
 // a dark dent in metal, a split with splinters in wood, a soft dark pock in dirt, a chip with hairline
 // cracks in tile, a wide white blowout in plaster, a star in glass, a torn dark hole in cloth.
 static const std::array<Texture,size_t(ImpactMaterial::Count)> scars=[]{
  struct Layer {float r,g,b,a,radius,rag;};struct Rays {int count;float r,g,b,length,width;};struct Rim {float r,g,b,a,at,width;};
  struct Scar {Layer spall;Rays rays;Rim rim;Layer pit;};
  static const Scar table[size_t(ImpactMaterial::Count)]={
   {{.74f,.72f,.68f,.85f,.62f,.25f},{},{},{}},
   {{.08f,.08f,.09f,.5f,.7f,.1f},{},{.82f,.84f,.88f,.9f,.3f,.08f},{.03f,.03f,.04f,1,.2f,0}},
   {{.78f,.62f,.4f,.9f,.45f,.5f},{7,.82f,.68f,.46f,.95f,.09f},{},{.1f,.06f,.03f,1,.16f,0}},
   {{.14f,.1f,.06f,.6f,.8f,.3f},{},{},{.07f,.05f,.03f,.9f,.35f,0}},
   {{.5f,.48f,.45f,.8f,.55f,.4f},{},{},{}},
   {{.93f,.93f,.9f,.9f,.4f,.3f},{6,.1f,.1f,.1f,.98f,.05f},{},{}},
   {{.95f,.93f,.88f,.9f,.75f,.35f},{},{},{}},
   {{.85f,.9f,.92f,.5f,.3f,.2f},{8,.9f,.94f,.96f,.9f,.045f},{},{.05f,.06f,.07f,.9f,.1f,0}},
   {{.3f,.02f,.03f,.9f,.5f,.4f},{},{},{.1f,0,0,1,.2f,0}},
   {{.8f,.78f,.72f,.5f,.5f,.6f},{},{},{.04f,.04f,.04f,1,.28f,0}},
  };
  std::array<Texture,size_t(ImpactMaterial::Count)> made;
  for(size_t m=0;m<made.size();++m){const auto&s=table[m];constexpr int n=48;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;t.transparent=true;
   for(int y=2;y<n-2;++y)for(int x=2;x<n-2;++x){float dx=(x+.5f)/n*2-1,dy=(y+.5f)/n*2-1,r=std::sqrt(dx*dx+dy*dy),angle=std::atan2(dy,dx);
    unsigned h=unsigned(x)*73856093u^unsigned(y)*19349663u^unsigned(m+1)*83492791u;h=(h^(h>>13))*1274126177u;float noise=float((h>>16)&1023u)/1023.f;
    float wobble=std::sin(angle*5.f+float(m)*1.7f)*.6f+std::sin(angle*11.f+float(m)*.9f)*.4f;
    float A=0;Point3 C{};
    auto over=[&](float cr,float cg,float cb,float a){a=std::clamp(a,0.f,1.f);if(a<=0)return;float out=a+A*(1-a);C=(Point3{cr,cg,cb}*a+C*(A*(1-a)))*(1.f/out);A=out;};
    const float shade=.85f+.3f*noise;
    if(s.spall.a>0)over(s.spall.r*shade,s.spall.g*shade,s.spall.b*shade,s.spall.a*std::clamp((s.spall.radius*(1+s.spall.rag*wobble*.5f)-r)*6.f,0.f,1.f)*(.7f+.3f*noise));
    for(int k=0;k<s.rays.count;++k){unsigned q=unsigned(k+1)*2654435761u^unsigned(m+3)*40503u;q=(q^(q>>15))*2246822519u;float h1=float((q>>8)&255u)/255.f,h2=float((q>>16)&255u)/255.f;
     float at=(float(k)+h1)*kTwoPi/float(s.rays.count),reach=s.rays.length*(.6f+.4f*h2),da=angle-at;da=std::atan2(std::sin(da),std::cos(da));
     if(std::cos(da)<=0||r>=reach)continue;float width=s.rays.width*(1-r/reach);over(s.rays.r,s.rays.g,s.rays.b,.9f*std::clamp((width-r*std::fabs(std::sin(da)))/(s.rays.width*.5f),0.f,1.f));}
    if(s.rim.a>0)over(s.rim.r,s.rim.g,s.rim.b,s.rim.a*std::clamp(1-std::fabs(r-s.rim.at)/s.rim.width,0.f,1.f));
    if(s.pit.a>0)over(s.pit.r,s.pit.g,s.pit.b,s.pit.a*std::clamp((s.pit.radius*(1+.2f*wobble)-r)*10.f,0.f,1.f));
    A*=std::clamp((1-r)*8.f,0.f,1.f);auto q8=[](float v){return std::uint32_t(std::clamp(v,0.f,1.f)*255.f+.5f);};
    t.pixels[size_t(y*n+x)]=(q8(A)<<24)|(q8(C.x)<<16)|(q8(C.y)<<8)|q8(C.z);}
   made[m]=std::move(t);}
  return made;}();
 static const Texture scorch=[](){const int n=48;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.transparent=true;t.clampEdges=true;
  for(int y=0;y<n;++y)for(int x=0;x<n;++x){float dx=(x-23.5f)/23.5f,dy=(y-23.5f)/23.5f,r=std::sqrt(dx*dx+dy*dy);
   unsigned hash=(unsigned(x)*2654435761u^unsigned(y)*2246822519u^0x51f15e3bu);hash=(hash^(hash>>15))*3266489917u;float noise=float((hash>>24)&255u)/255.f;
   float angle=std::atan2(dy,dx),edge=.78f+.12f*std::sin(angle*4.f+.6f)+.08f*std::sin(angle*9.f-1.9f);
   float a=std::clamp((edge-r)*3.2f,0.f,1.f)*(.55f+.45f*std::clamp(1.f-r*1.1f,0.f,1.f))*(.75f+noise*.25f);
   t.pixels[size_t(y*n+x)]=(unsigned(a*200.f)<<24)|0x00060505u;
  }return t;}();
 // Blood the artist spilled on purpose (DECAL). Same pictures as the blood you make yourself, but this
 // lot never gets mopped up by newer mess. Pick your own colour and we paint one copy and keep it.
 // It is dry, so it is baked once with the room. What was spilled on a door goes where the door goes, every frame.
 auto spilled=[&](const auto&d,bool still){
  struct Moving{bool&flag;bool was;~Moving(){flag=was;}} moving{movingGeometry,movingGeometry};movingGeometry=!still;
  auto lay=[&](Point3 qa,Point3 qb,Point3 qc,Point3 qd,const Texture&t,Point3 facing){{const Point3 d=qc-qa;if(!sphereVisible((qa+qc)*.5f,std::sqrt(goreDot(d,d))*.5f))return;}objectLighting=true;objectNormalLighting=nullptr;
   objectLight=illumination((qa+qc)*.5f+facing*.02f,facing);if(still)objectAir=illuminationAir;tri({qa,0,1},{qb,1,1},{qc,1,0},t,1.f);tri({qa,0,1},{qc,1,0},{qd,0,0},t,1.f);objectLighting=false;if(still)objectAir=SoftwareRenderer::NoBounceAir;};
  unsigned seed=unsigned(std::fabs(d.x)*331.f)*2654435761u^unsigned(std::fabs(d.y)*613.f)*2246822519u^unsigned(std::fabs(d.z)*977.f);seed^=seed>>15;seed*=2654435761u;
  const Texture*sheet=&bloodDecal(Fluid(d.fluid),BloodJob(d.job),seed>>8);
  if(d.tinted||d.alpha<1.f){
   static std::map<std::pair<const Texture*,unsigned>,Texture> tinted;
   auto q8=[](float v){return unsigned(std::clamp(v,0.f,1.f)*255.f+.5f);};
   const unsigned key=q8(d.r)|q8(d.g)<<8|q8(d.b)<<16|q8(d.alpha)<<24;auto found=tinted.find({sheet,key});
   if(found==tinted.end()){Texture copy=*sheet;
    for(auto&p:copy.pixels){const unsigned a=unsigned(float(p>>24)*d.alpha+.5f);p=(a<<24)|(unsigned(float((p>>16)&255)*d.r)<<16)|(unsigned(float((p>>8)&255)*d.g)<<8)|unsigned(float(p&255)*d.b);}
   copy.transparent=true;prepareDecal(copy,true);found=tinted.emplace(std::make_pair(sheet,key),std::move(copy)).first;}
   sheet=&found->second;}
  const Door*leaf=d.door>=0&&size_t(d.door)<w.doors().size()?&w.doors()[size_t(d.door)]:nullptr;
  Point3 at{d.x,d.y,d.z};Vec2 face{std::cos(d.yaw),std::sin(d.yaw)};
  if(leaf){at=leaf->carry(at,0.f,leaf->open);face=leaf->carryDirection(face,0.f,leaf->open);}
  const bool drip=BloodJob(d.job)==BloodJob::Drip;const float wide=drip?d.size*.25f:d.size;
  if(d.plane==0){const float cs=std::cos(d.yaw),sn=std::sin(d.yaw);const Point3 c{at.x,at.y,w.supportBelow(at.x,at.y,at.z+.3f)+.03f};
   const Point3 u{cs*wide,sn*wide,0},v{-sn*d.size,cs*d.size,0};
   lay(c-u-v,c+u-v,c+u+v,c-u+v,*sheet,Point3{0,0,1});}
  else{const Point3 along{-face.y,face.x,0},up{0,0,1},p{at.x+face.x*.012f,at.y+face.y*.012f,at.z};const Point3 u=along*wide,v=up*d.size;
   lay(p-u-v,p+u-v,p+u+v,p-u+v,*sheet,Point3{face.x,face.y,0});}
 };
 if(const auto*data=w.mapData();level==w.level()){const int slot=47*Game::MaxChunks+level;const bool bakes=m_gpuFrame&&m_gpu;bool dry=false;
  if(data)for(const auto&d:data->decals){if(bakes&&d.door<0)dry=true;else spilled(d,false);}
  if(bakes&&!dry)m_gpu->dropStaticCache(slot);
  else if(dry&&m_gpu->beginStaticCache(slot,geometryKey)){const int before=shadowBudget;m_staticGeometryBuild=true;shadowBudget=400000;
   for(const auto&d:data->decals)if(d.door<0)spilled(d,true);
   m_gpu->endStaticCache();m_staticGeometryBuild=false;shadowBudget=before;}}
 for(const auto&raw:game.bulletImpacts())if(raw.level==level){
  // A mark pinned to a door rides its leaf (Game::pinToDoor), carried by the leaf's one transform (Door::carry):
  // up with a lifting slab, round the hinge with a swinging leaf, its facing turned with it. Its turn and its
  // spatter are rolled from where it was struck (raw), so a riding mark keeps its own look. Under a raised
  // slab its run stops at the leaf's foot, not in the air below it.
  BulletImpact mark=raw;const Door* leaf=raw.door>=0&&size_t(raw.door)<w.doors().size()?&w.doors()[size_t(raw.door)]:nullptr;float leafFoot=-1e9f;
  if(leaf){const Point3 p=leaf->carry({raw.pos.x,raw.pos.y,raw.z},raw.doorOpen,leaf->open);mark.pos={p.x,p.y};mark.z=p.z;mark.normal=leaf->carryDirection(raw.normal,raw.doorOpen,leaf->open);
   const Vec2 c=leaf->centre();leafFoot=w.floorHeight(c.x,c.y)+leaf->z+(leaf->swinging?0.f:leaf->open*leaf->liftHeight());}
  if(mark.tint==-3){
   // Each hit's own spider-web, its rays reaching further as the pane weakens.
   const int pane=w.breakableAt(mark.pos.x,mark.pos.y,mark.z,.04f);if(pane<0||w.paneGlass(pane))continue;const auto&b=w.breakables()[size_t(pane)];const auto f=paneFrame(b);
   const float limit=b.holds?180.f:b.health>0?b.health:20.f,strain=std::clamp(w.breakableDamage(pane)/limit,0.f,1.f);
   const auto&line=crackLines[size_t(int(w.breakableOpacity(pane)*16))];
   const Point3 d=Point3{mark.pos.x,mark.pos.y,mark.z}-f.origin;const Vec2 hit{d.x*f.along.x+d.y*f.along.y,d.z};
   const auto seed=std::uint32_t(int(mark.pos.x*331)*7+int(mark.pos.y*331)*131+int(mark.z*331)*1031);
   auto inside=[&](Vec2 q){return Vec2{std::clamp(q.x,0.f,f.width),std::clamp(q.y,0.f,f.height)};};
   for(const auto&c:glass::cracks(hit,strain,seed)){const Vec2 a=inside(c.a),e=inside(c.b),run=e-a;const float len=length(run);if(len<.002f)continue;const Vec2 n=Vec2{-run.y,run.x}*(c.width*.5f/len);
    for(float side:{-.014f,.014f})quad(planePoint(f,a-n,side),planePoint(f,e-n,side),planePoint(f,e+n,side),planePoint(f,a+n,side),line,1.3f);}
   continue;}
  if(mark.blood){
   // Blood comes after the map's static geometry is baked (a kill, a feed, a round), so it is drawn as
   // moving geometry, as the gore effects are; drawn static it never reached the baked frame.
   struct Moving{bool&flag;bool was;~Moving(){flag=was;}} moving{movingGeometry,movingGeometry};movingGeometry=true;
   // Drawn the way the gore effects draw their spots on the floor (lit once at the middle, as an object):
   // the architecture's quad path never put a mark laid after the map was built on screen.
   auto lay=[&](Point3 qa,Point3 qb,Point3 qc,Point3 qd,const Texture&t,float light,Point3 facing){objectLighting=true;objectNormalLighting=nullptr;
    objectLight=illumination((qa+qc)*.5f+facing*.02f,facing);tri({qa,0,1},{qb,1,1},{qc,1,0},t,light);tri({qa,0,1},{qc,1,0},{qd,0,0},t,light);objectLighting=false;};
   // The pack's spatters (m_bloodDecals), each mark its own: which cell and which way it lies come from
   // where it is, so no two marks are stamped from one die. Tinted by the creature's fluid.
   const int species=std::clamp(mark.tint,0,int(creatureVisuals.size())-1);const auto&visual=creatureVisuals[size_t(species)];const float tint=visual.bloodLight;
   unsigned seed=unsigned(std::fabs(raw.pos.x)*331.f)*2654435761u^unsigned(std::fabs(raw.pos.y)*613.f)*2246822519u^unsigned(std::fabs(raw.z)*977.f);seed^=seed>>15;seed*=2654435761u;
   const float spin=float(seed%628u)*.01f,cs=std::cos(spin),sn=std::sin(spin);
   if(std::fabs(mark.normal.x)+std::fabs(mark.normal.y)<.01f){
    // On the floor it lies on (a deck or a raised floor as much as the ground): a pool under a body, a splat where a gout lands.
    const float size=mark.size>0?mark.size:.28f,z=w.supportBelow(mark.pos.x,mark.pos.y,mark.z+.3f)+.03f;   // above a relief floor's drawn surface
    const Texture&t=bloodDecal(visual.fluid,size>=.34f?BloodJob::Pool:BloodJob::Splat,seed>>8);
    const Point3 c{mark.pos.x,mark.pos.y,z},u{cs*size,sn*size,0},v{-sn*size,cs*size,0};
    lay(c-u-v,c+u-v,c+u+v,c-u+v,t,tint,Point3{0,0,1});continue;}
   // On a wall: a round's burst, turned in the wall's plane, and on two hits in three a run that creeps
   // down from it over the first seconds and stops at the floor.
   const Point3 along{-mark.normal.y,mark.normal.x,0},up{0,0,1};const float size=mark.size>0?mark.size:.045f;
   const Point3 p{mark.pos.x+mark.normal.x*.012f,mark.pos.y+mark.normal.y*.012f,mark.z};
   {const float half=size*2.6f;const Point3 u=(along*cs+up*sn)*half,v=(up*cs-along*sn)*half;lay(p-u-v,p+u-v,p+u+v,p-u+v,bloodDecal(visual.fluid,BloodJob::Burst,seed>>8),tint,Point3{mark.normal.x,mark.normal.y,0});}
   if(seed%3u){const float age=std::max(0.f,game.elapsed()-mark.time),run=std::pow(std::clamp(age/2.5f,0.f,1.f),.6f),floorZ=std::max(w.floorHeight(mark.pos.x,mark.pos.y),leafFoot)+.03f;
    const float top=p.z-size*.2f,length=std::min(size*(4.f+float((seed>>4)%5u)),top-floorZ)*run,width=size*.55f;
    if(length>.01f){const Point3 q{p.x+mark.normal.x*.002f,p.y+mark.normal.y*.002f,top};const Point3 side=along*width;
     lay(q-side-up*length,q+side-up*length,q+side,q-side,bloodDecal(visual.fluid,BloodJob::Drip,seed>>12),tint,Point3{mark.normal.x,mark.normal.y,0});}}
   continue;
  }
  if(mark.tint==-2){float size=.7f,z=mark.z;quad({mark.pos.x-size,mark.pos.y-size,z},{mark.pos.x+size,mark.pos.y-size,z},{mark.pos.x+size,mark.pos.y+size,z},{mark.pos.x-size,mark.pos.y+size,z},scorch,.9f);continue;}
  float tangentX=-mark.normal.y,tangentY=mark.normal.x;
  Point3 p{mark.pos.x,mark.pos.y,mark.z};
  Point3 impactNormal{mark.normal.x,mark.normal.y,mark.normalZ};
  // Each hole turns by its own angle so no two look stamped from one die.
  unsigned seed=unsigned(std::fabs(raw.pos.x)*331.f)^unsigned(std::fabs(raw.pos.y)*613.f)^unsigned(std::fabs(raw.z)*977.f);float spin=float(seed%360u)*kPi/180.f;
  Point3 a,b;if(std::fabs(mark.normalZ)>.5f){p.z+=mark.normalZ*.012f;a={1,0,0};b={0,mark.normalZ>0?1.f:-1.f,0};}else{a={tangentX,tangentY,0};b={0,0,1};}
  auto hole=[&](Point3 c,float size,const Texture&t,float light){float cs=std::cos(spin),sn=std::sin(spin);Point3 u=(a*cs+b*sn)*size,v=(a*-sn+b*cs)*size;quad(c-u-v,c+u-v,c+u+v,c-u+v,t,light);};
  // What it was fired into decides the mark: how wide the scar is, and whether there is a pit in it.
  static constexpr float ringSize[]={.11f,.05f,.1f,.085f,.08f,.13f,.14f,.08f,.05f,.035f},pitSize[]={.042f,0,0,0,.036f,.034f,.05f,0,0,0};
  const float fit=mark.size>0?std::min(1.f,mark.size):1.f;   // how much of its usual size the surface under it allows (Game::resolveShot)
  if(mark.material<0||mark.material>=int(ImpactMaterial::Count)){hole(p+impactNormal*.003f,.1f*fit,impact,.9f);hole(p+impactNormal*.005f,.042f*fit,crater,.9f);}
  else{const size_t m=size_t(mark.material);hole(p+impactNormal*.003f,ringSize[m]*fit,scars[m],.9f);if(pitSize[m]>0)hole(p+impactNormal*.005f,pitSize[m]*fit,crater,.9f);}
  // Its sparks are drawn with all the electricity (ElectricFx).
 }
 // The flash: an additive core that the bloom pass spreads across the hall.
 static const Texture flash=[](){Texture t{32,32,std::vector<std::uint32_t>(32*32)};t.additive=true;t.clampEdges=true;
  for(int y=0;y<32;++y)for(int x=0;x<32;++x){float dx=(x-15.5f)/15.5f,dy=(y-15.5f)/15.5f,r=std::sqrt(dx*dx+dy*dy);
   float core=std::clamp(1.f-r,0.f,1.f);core=core*core;unsigned v=unsigned(core*255.f);
   t.pixels[size_t(y*32+x)]=(v<<24)|(255u<<16)|(unsigned(205.f+50.f*core)<<8)|unsigned(90.f+140.f*core);
  }return t;}();
 Point3 effectSide{-std::sin(player.angle),std::cos(player.angle),0};
 // Cards face the camera and keep upright; a spin turns each one so the
 // same mask never reads as a stamp.
 auto effectCard=[&](Point3 center,float radius,const Texture&texture,float light,float turn=0.f){Point3 across=effectSide*radius,up{0,0,radius};float cs=std::cos(turn),sn=std::sin(turn);Point3 u=across*cs+up*sn,v=across*-sn+up*cs;quad(center-u-v,center+u-v,center+u+v,center-u+v,texture,light);};
 // The flash; the fireball, the smoke, the dust sheet along the floor, the debris and embers it throws
 // are the air's (Particles.cpp). A test's or an inspection's own blasts flash too.
 std::vector<BarrelExplosion> blasts=game.barrelExplosions();if(m_particleMemory){const auto&extra=particleExtraBlasts(*m_particleMemory);blasts.insert(blasts.end(),extra.begin(),extra.end());}
 for(const auto&blast:blasts)if(blast.level==level){
  float age=game.elapsed()-blast.time;if(age<0.f||age>.14f)continue;
  Point3 center{blast.pos.x,blast.pos.y,blast.z};
  if(age<.14f){float flare=1.f-age/.14f;effectCard(center+Point3{0,0,.25f},1.4f*(.6f+.4f*flare)+age*4.f,flash,2.2f*flare);}
 }
 movingGeometry=true;
 auto drawTacticalGrenade=[&](Point3 p,float fuse){
  if(!sphereVisible(p,.15f))return;
  cylinder(p+Point3{0,0,-.065f},p+Point3{0,0,.055f},.065f,m_pressureMetal);
  cylinder(p+Point3{0,0,.055f},p+Point3{0,0,.083f},.028f,m_panelMetal);
  box(p+Point3{-.02f,-.035f,.079f},p+Point3{.02f,.075f,.091f},m_panelMetal,1.f);
  bool blink=int(fuse*8.f)%2==0;box(p+Point3{-.018f,-.066f,-.012f},p+Point3{.018f,-.062f,.012f},blink?red:m_panelMetal,blink?2.f:1.f);
 };
 const auto engineerDrones=game.engineerDrones();
 tracePhase("terminals");
 auto drawActor=[&](const ActorTrack&track,ActorPose pose,const NpcWeaponPose* weapon,int actor,std::uint64_t emitSlot){
 perf::Scope actorProfile(perf::Actor);
    float radius=humanActorVisual(track.visual)?track.scale:track.scale*.8f;
    if(track.platform)radius=std::max(radius,std::hypot(track.footprint.x,track.footprint.y)*.5f);
  // One dragged from where his pose says he lies is culled by where his body is (below), not by that place.
  const auto dragged=m_corpses.find(emitSlot);
  if(!(dragged!=m_corpses.end()&&dragged->second.moved&&pose.clip==4)&&!sphereVisible({pose.position.x,pose.position.y,pose.z+radius*.5f},radius))return;
  if(track.suspensionTop>pose.z){float top=pose.z+(track.platform?0.f:track.scale);if(top<track.suspensionTop)cylinder({pose.position.x,pose.position.y,top},{pose.position.x,pose.position.y,track.suspensionTop},.035f,m_pressureMetal);}
  if(track.platform){float x=pose.position.x,y=pose.position.y,halfWidth=track.footprint.x*.5f,d=track.footprint.y*.5f;box({x-halfWidth,y-d,pose.z-track.thickness},{x+halfWidth,y+d,pose.z},m_pressureMetal,1.f);quad({x-halfWidth,y-d,pose.z+.004f},{x+halfWidth,y-d,pose.z+.004f},{x+halfWidth,y-d+.12f,pose.z+.004f},{x-halfWidth,y-d+.12f,pose.z+.004f},m_hazard,1.f);return;}
  if(track.visual==ActorVisual::Cargo){prop(m_crateMesh,m_crateTexture,pose.position.x,pose.position.y,track.scale,pose.yaw,track.scale,pose.z);return;}
  bool human=humanActorVisual(track.visual),cleanup=cleanupActorVisual(track.visual),wasp=track.visual==ActorVisual::Wasp;
  // His feet (game/Stride.h). A gun is carried by the man and not by the hull he walks about in: it rides where he does.
  const stride::Legs* legs=human&&(actor>=0||emitSlot>>60==0xB)&&m_cleanupInspectionStage==0?game.npcLegs(emitSlot):nullptr;NpcWeaponPose carried;
  if(legs&&weapon&&weapon->armed&&!weapon->maintenance&&weapon->engineering<=0){carried=*weapon;const Vec2 sway=legs->pose.stretch&&!game.npcBalance(size_t(std::max(0,actor)))?legs->lean:Vec2{};for(Point3* p:{&carried.grip,&carried.muzzle}){const float up=p->z-pose.z;p->x+=sway.x*up;p->y+=sway.y*up;p->z-=legs->pose.drop*(actor>=0&&game.npcBalance(size_t(actor))?0.f:1.f);}weapon=&carried;}
  // A man a creature's bite took the head from: nothing above the neck, a
  // stump that pumps for its first seconds and a pool spreading under it.
  const bool headless=human&&actor>=0&&game.npcHeadless(size_t(actor));
  // A dead man is drawn from his body (humanCorpse), not from the death clip's last frame.
  // Play shares the approach budget. A cold body that cannot be built yet uses the death clip;
  // inspection can still request the fully settled pose.
  Corpse* corpse=human&&pose.clip==4&&m_cleanupInspectionStage==0?humanCorpse(game,w,level,track,pose,actor,emitSlot,true):nullptr;
  // One the map laid down is settled a little a frame under the time limit: until it is at rest he is drawn as the
  // map laid him. Drawn from the settling body he fell there again, in slow motion, as the room came into view.
  if(corpse&&m_corpseBudgetActive&&!corpse->live&&!corpse->carcass.asleep()&&!corpse->carcass.shoved())corpse=nullptr;
  if(corpse&&!sphereVisible(corpse->carcass.centre(),corpse->carcass.radius()+.1f))return;
  // Civilians share the Worker path; civilianBody picks the Worker or a staff model.
  const int civilianBody=std::max(0,civilianActorBody(track.visual));const auto&rig=kCivilianRigs[size_t(civilianBody)];
  int cleanupRole=cleanup?cleanupActorBody(track.visual):0;auto& mesh=cleanup?*cleanupMeshes()[size_t(cleanupRole)]:human?civilianMesh(civilianBody):wasp?m_waspMesh:m_enemyMesh;
  bool treating=human&&weapon&&weapon->treatment>0&&pose.clip!=4;
  bool directTreatment=treating&&cleanup&&mesh.hasDirectCreatureMotion();
  bool engineer=human&&weapon&&weapon->armed&&track.ai.role==GuardSquadRole::Engineer&&pose.clip!=4;
  bool directSupport=engineer&&mesh.hasDirectCreatureMotion()&&weapon->supportAnimation;
  bool engineering=engineer&&(weapon->engineering>0||weapon->maintenance||directSupport);
  auto terminal=fieldTerminalFrame(pose,track.scale,engineering);
  float terminalTouch=engineering?std::sin((weapon->maintenance?game.elapsed()*5.f:weapon->engineering*3.f)*kPi):0;
  // Getting up: out of the ragdoll's last pose at one end, into standing with a gun at the other.
  const bool rising=cleanup&&actor>=0&&!corpse&&getup::rising(track.visual,pose.clip);static thread_local std::vector<MeshTriangle> standingBy;standingBy.clear();
  if(human&&!corpse){
   if(directSupport)mesh.poseCreature(weapon->supportClip,weapon->supportPhase);
   else if(treating&&track.visual==ActorVisual::CleanupMedic)mesh.poseCreature(6,weapon->treatment);
   else if(cleanup&&pose.clip!=4&&m_cleanupInspectionStage!=1){
    // Tank layering: walk/crouch legs maneuver while the aim-idle upper holds
    // the gun; restricted mid/head twist looks toward the combat aim.
    float aimYaw=0,aimPitch=0;
    // Only twist the Mixamo upper when actively raising — do not overwrite the
    // baked carry pose with a fake low-ready pitch.
    if(weapon&&weapon->armed&&weapon->raise>.05f){
     float raise=std::clamp(weapon->raise,0.f,1.f);
     float dirYaw=std::atan2(weapon->direction.x,weapon->direction.y);
     aimYaw=std::remainder(dirYaw-pose.yaw,2.f*kPi)*raise;
     aimPitch=std::asin(std::clamp(weapon->direction.z,-1.f,1.f))*raise;
    }
    float aimPhase=pose.phase;
    int upperClip=0;
    if(weapon&&weapon->action==GuardAction::Fire&&(!weapon->handgun||mesh.hasDirectCreatureMotion())&&!engineering){upperClip=2;aimPhase=std::clamp(weapon->actionProgress,0.f,1.f);}
    if(weapon&&weapon->burst>=0&&mesh.hasDirectCreatureMotion()&&!engineering){upperClip=2;aimPhase=std::clamp(weapon->burst,0.f,1.f);}
    // The riot guard goes into a shove from the soles up, so standing he is all clip 2; on the move his legs are his own business.
    const bool plate=weapon&&weapon->shield&&weapon->burst>=0;const int stands=plate?2:0,walksIn=legs?legs->clip:1;const float standsAt=plate?aimPhase:pose.phase;
    if(plate&&!weapon->crouched&&(pose.clip==0||(pose.clip==1&&!legs)))mesh.poseCreatureTank(pose.clip?1:2,pose.clip?pose.phase:aimPhase,2,aimPhase,0,0,walksIn,legs?legs->phase:0,legs?legs->walk*legs->walk*(3-2*legs->walk):0);
    else if(legs&&pose.clip<=1&&!(pose.clip==1&&legs->walk>=1)&&!(weapon&&weapon->crouched)){const float walks=legs->walk*legs->walk*(3-2*legs->walk);mesh.poseCreatureTank(stands,plate?standsAt:aimPhase,upperClip,aimPhase,aimYaw,aimPitch,walksIn,legs->phase,walks);}
    else if(pose.clip==5||(weapon&&weapon->crouched&&pose.clip<=1))mesh.poseCreatureTank(5,pose.phase,5,pose.phase,aimYaw,aimPitch);
    else if(pose.clip==1)mesh.poseCreatureTank(walksIn,pose.phase,upperClip,aimPhase,aimYaw,aimPitch);
    else if(pose.clip==0)mesh.poseCreatureTank(0,pose.phase,upperClip,aimPhase,aimYaw,aimPitch);
    else{if(rising&&pose.phase>.86f){mesh.poseCreature(0,0);standingBy=mesh.triangles;}mesh.poseCreature(pose.clip,pose.phase);}
   }else if(legs&&pose.clip<=1)mesh.poseCreatureBlend(0,pose.phase,1,legs->phase,std::max(1e-4f,legs->walk*legs->walk*(3-2*legs->walk)));
   else mesh.poseCreature(pose.clip,pose.phase);
   if(cleanup&&m_cleanupInspectionStage==3)mesh.triangles=mesh.bindTriangles();
  }
  float scale=track.scale/std::max(.01f,human?mesh.maximum.y-mesh.minimum.y:std::max({mesh.maximum.x-mesh.minimum.x,mesh.maximum.y-mesh.minimum.y,mesh.maximum.z-mesh.minimum.z}));
  float c=std::cos(pose.yaw),s=std::sin(pose.yaw);
  // A man a prop knocked back leans with the shove from his feet while he reels, and straightens as he
  // finds them (Game::npcStumbleLean): everything on him (gun, hands, kit) leans with him.
  Vec2 lean=human&&actor>=0&&!corpse?game.npcStumbleLean(size_t(actor)):Vec2{};if(legs&&!corpse&&lengthSq(lean)<1e-8f)lean=legs->lean;const float leanDrop=.5f*(lean.x*lean.x+lean.y*lean.y);
  auto transform=[&](Point3 p){const float up=p.y*scale;return Point3{pose.position.x+(p.x*c+p.z*s)*scale+lean.x*up,pose.position.y+(-p.x*s+p.z*c)*scale+lean.y*up,pose.z+up*(1-leanDrop)};};
  // Keeping his feet (game/Balance.h): feet where they stand, hands where they reach, folded at the waist. A man posed for
  // some job of his own (a kit, a panel) is left to it; one drawn from the plain rig keeps his gun arms as they were.
  const balance::Pose* unsteady=human&&actor>=0&&!corpse&&pose.clip!=4&&!treating&&!engineering&&!headless&&m_cleanupInspectionStage==0?game.npcBalance(size_t(actor)):nullptr;
  // Walking or standing about, the same with nothing the matter: only his legs.
  balance::Pose afoot;Sag* sag=nullptr;
  if(legs&&!corpse&&pose.clip!=4&&!treating&&!engineering&&!headless&&m_cleanupInspectionStage==0){
   if(m_sags.size()>256)m_sags.clear();sag=&m_sags[emitSlot];const float now=game.elapsed(),since=now-sag->at;afoot=legs->pose;if(since<0||since>.5f||sag->at<0)*sag={};else{afoot.sank=sag->down;afoot.give=1.8f*since;}sag->at=now;
   // Just walking: his legs are the clip's and nobody bends anything.
   if(afoot.footHold[0]+afoot.footHold[1]>.001f||std::fabs(afoot.drop)>.001f||lengthSq(afoot.hips)>1e-6f||sag->down>.001f)unsteady=&afoot;}
  if(unsteady&&weapon&&weapon->armed&&!(cleanup&&mesh.hasCreatureLayerPose()))unsteady=nullptr;
  static thread_local std::vector<MeshTriangle> limbered;limber::Bend bent;const limber::Skin* supple=nullptr;
  if(unsteady){const int body=cleanup?-1-cleanupRole:civilianBody;supple=&limber::skinOf(body,humanParts(mesh,body),mesh.bindTriangles());
   if(supple->ok&&supple->corner.size()==mesh.triangles.size()*3){
    bent=limber::bendAt(*supple,mesh.triangles,*unsteady,{pose.position.x,pose.position.y,pose.z},pose.yaw,scale,lean,weapon&&weapon->armed);
    limber::bendIn(*supple,bent,mesh.triangles);if(sag)sag->down=bent.sag*scale;}
   else unsteady=nullptr;}
  bool blended=false;
  if(m_heldPose&&human&&!corpse&&actor<0){const int body=cleanup?-1-cleanupRole:civilianBody;const auto& skin=limber::skinOf(body,humanParts(mesh,body),mesh.bindTriangles());
   if(skin.ok&&skin.corner.size()==mesh.triangles.size()*3){limber::apply(skin,limber::posed(skin,mesh.triangles,m_heldPose->head,m_heldPose->joint,1),mesh.triangles,limbered);blended=true;}}
  if(rising){unsteady=nullptr;const float age=pose.phase*getup::seconds(track.visual,pose.clip==getup::clip(track.visual,true));auto ease=[](float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);};
   const auto was=m_risings.find(emitSlot);const bool laid=was!=m_risings.end()&&was->second.from.size()==mesh.triangles.size()&&age<1.2f;const float up=standingBy.size()==mesh.triangles.size()?ease((pose.phase-.86f)/.14f):0;
   // On his side as often as not: he rolls over as one man (his trunk's turn), and only what is left of the difference is faded.
   auto local=[&](Point3 w0){const float dx=(w0.x-pose.position.x)/scale,dy=(w0.y-pose.position.y)/scale;return Point3{dx*c-dy*s,(w0.z-pose.z)/scale,dx*s+dy*c};};
   float lying=0;BestTurn turn;std::array<float,4> back{1,0,0,0},part{1,0,0,0};
   if(laid){const auto& labels=humanParts(mesh,-1-cleanupRole).part;const auto& from=was->second.from;std::vector<size_t> trunk;for(size_t i=0;i<labels.size()&&i<from.size();++i)if(labels[i]==humanoid::Chest||labels[i]==humanoid::Pelvis||labels[i]==humanoid::Belly)trunk.push_back(i);
    const float n=1.f/float(std::max<size_t>(1,trunk.size()));for(size_t i:trunk){turn.from=turn.from+mesh.triangles[i].v[0].p*n;turn.to=turn.to+local(from[i][0])*n;}for(size_t i:trunk)turn.add(mesh.triangles[i].v[0].p,local(from[i][0]));
    const auto q=turn.solve();const float half=std::acos(std::clamp(q[0],-1.f,1.f));lying=1-ease(age/(.5f+.3f*std::min(2*half/1.57f,2.f)));
    back={q[0],-q[1],-q[2],-q[3]};if(half>1e-3f){const float k=std::sin(half*lying)/std::sin(half);part={std::cos(half*lying),q[1]*k,q[2]*k,q[3]*k};}}
   const Point3 pivot=turn.from+(turn.to-turn.from)*lying;
   if(lying>0||up>0){blended=true;limbered=mesh.triangles;for(size_t i=0;i<limbered.size();++i)for(int k=0;k<3;++k){auto& p=limbered[i].v[k].p;
     if(up>0)p=p+(standingBy[i].v[k].p-p)*up;
     if(lying>0){const Point3 mine=p-turn.from,his=rolled(back,local(was->second.from[i][size_t(k)])-turn.to);p=pivot+rolled(part,mine+(his-mine)*lying);p.y=std::max(p.y,0.f);}}}}
  if(directSupport){const auto&hand=mesh.creatureLayerPose().arms[1];auto wrist=transform(hand[2]);terminal=heldFieldTerminalFrame(wrist,transform(hand[2]+hand[3])-wrist,pose.yaw,track.scale);}
  auto medicalKit=medicalCaseFrame({pose.position.x,pose.position.y,pose.z},pose.yaw,track.scale/1.6f);
  if(directTreatment){
   // The authored Opening A Lid take bends to this reference case, then lifts
   // its lid. Keep that complete skin pose; fit the prop to the hands that
   // actually grasp it rather than dragging them onto a standing-height kit.
   auto reference=mesh.creatureLayerPoseAt(6,.25f);
   auto rightWrist=transform(reference.arms[0][2]),leftWrist=transform(reference.arms[1][2]);
   auto span=leftWrist-rightWrist;float width=std::sqrt(span.x*span.x+span.y*span.y+span.z*span.z);
   float bodyScale=track.scale/1.6f;
   medicalKit.center=(rightWrist+leftWrist)*.5f+medicalKit.forward*(.06f*bodyScale)-medicalKit.up*(.035f*bodyScale);
   medicalKit.size=width/.36f;
  }else if(treating&&cleanup){
   // Chest_Open bends the chest forward over the abdomen. Clear the actual
   // posed torso, including the raised lid, rather than a standing hull.
   float front=.22f*medicalKit.size;const auto&rest=mesh.bindTriangles();
   for(size_t face=0;face<mesh.triangles.size();++face)for(int vertex=0;vertex<3;++vertex){auto bind=rest[face].v[vertex].p;const auto&weight=m_cleanupWeights[cleanupRole][face*3+vertex];if(weight[0]>32||bind.y<.75f||bind.y>1.32f)continue;auto point=transform(mesh.triangles[face].v[vertex].p);auto delta=point-Point3{pose.position.x,pose.position.y,pose.z};front=std::max(front,delta.x*medicalKit.forward.x+delta.y*medicalKit.forward.y);}
   const auto&shoulders=mesh.creatureLayerPose().arms;float height=(shoulders[0][0].y+shoulders[1][0].y)*.5f*scale-.26f*medicalKit.size;
   auto base=Point3{pose.position.x,pose.position.y,pose.z};medicalKit.center=base+medicalKit.forward*(front+.155f*medicalKit.size)+medicalKit.up*height;
  }
  const bool armed=human&&weapon&&weapon->armed&&pose.clip!=4&&!treating&&!directSupport;
  // Final attachment starts from the composed bake and keeps the physical
  // gameplay grip/barrel authoritative. It never resets cleanup arms to bind.
  const bool posedArms=cleanup&&mesh.hasCreatureLayerPose();
  Point3 gunForward{},gunRight{},gunUp{},gunGrip{},gunMuzzle{};float gunScale=0;
  struct ArmAttachment {Point3 shoulder{},elbow{},hand{},targetShoulder{},targetElbow{},targetHand{};std::array<Point3,3> upper{},lower{},palm{};};
  std::array<ArmAttachment,2> arms{};
  // The full-body Worker uses baked vertex animation rather than a live rig.
  // Use its imported standing upper body, with complete jacket sleeves and
  // gauntlets attached to the gun. The distressed Worker's hunched idle puts
  // its visor inside the weapon. Walking still uses the authored legs.
  struct ArmedVertex {Point3 position{};int side=0;float influence=0,lower=0,palm=0;uint32_t group=0;};
  const std::vector<std::array<ArmedVertex,3>>* armedVertices=nullptr;uint32_t attachmentGroups=0;
  if(armed||(treating&&cleanup&&!directTreatment)){
   auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
   auto unit=[&](Point3 p){return p*(1.f/std::sqrt(std::max(.000001f,dot(p,p))));};
   gunForward=unit(weapon->direction);gunRight=unit({gunForward.y,-gunForward.x,0});gunUp=unit(cross3(gunRight,gunForward));
   float bodyScale=track.scale/1.6f;gunScale=weapon->handgun||weapon->flamer?bodyScale:.75f/(m_weaponMesh.maximum.z-m_weaponMesh.minimum.z)*bodyScale;
   auto recoil=gunForward*(-.022f*weapon->recoil*bodyScale);
   gunGrip=weapon->grip+recoil;gunMuzzle=weapon->muzzle+recoil;
   if(cleanup&&!weapon->flamer){auto barrel=gunGrip+gunForward*((weapon->handgun?.172f:.500522f)*bodyScale)+gunUp*((weapon->handgun?.035f:.058961f)*bodyScale)+gunRight*((weapon->handgun?0.f:-.007496f)*bodyScale);m_cleanupBarrelError=std::max(m_cleanupBarrelError,std::sqrt(dot(barrel-gunMuzzle,barrel-gunMuzzle)));}
   // Civilian joints come from each FBX (kCivilianRigs); cleanup calibration
   // comes from each retained Blender mesh. All imports face +Z, matching the
   // shared NPC yaw.
   std::array<Point3,2> shoulders=cleanup?std::array<Point3,2>{m_cleanupArms[cleanupRole][0][0],m_cleanupArms[cleanupRole][1][0]}:rig.shoulders;
   std::array<Point3,2> elbows=cleanup?std::array<Point3,2>{m_cleanupArms[cleanupRole][0][1],m_cleanupArms[cleanupRole][1][1]}:rig.elbows;
   std::array<Point3,2> hands=cleanup?std::array<Point3,2>{m_cleanupArms[cleanupRole][0][2],m_cleanupArms[cleanupRole][1][2]}:rig.hands;
   if(posedArms)for(int side=0;side<2;++side){const auto&j=mesh.creatureLayerPose().arms[side];shoulders[side]=j[0];elbows[side]=j[1];hands[side]=j[2];if(unsteady){shoulders[side]=bent.chest(j[0]);elbows[side]=bent.chest(j[1]);hands[side]=bent.chest(j[2]);}}
   // One binding per body: 0 the Worker, 1-7 the cleanup bodies, 8-12 the staff.
   const size_t bindingSlot=cleanup?size_t(cleanupRole+1):civilianBody?size_t(kCleanupBodies+civilianBody):0;
   constexpr size_t bodies=1+kCleanupBodies+5;
   static std::array<std::vector<std::array<ArmedVertex,3>>,bodies> bindings;static std::once_flag bindOnce[bodies];static std::array<uint32_t,bodies> groupCounts{};
   auto&bind=bindings[bindingSlot];std::call_once(bindOnce[bindingSlot],[&](){bind=[&](){
    const auto&rest=mesh.bindTriangles();std::vector<std::array<ArmedVertex,3>> result(rest.size());
    auto segmentDistance=[&](Point3 p,Point3 a,Point3 b){auto line=b-a;auto delta=p-a;float t=std::clamp(dot(delta,line)/dot(line,line),0.f,1.f);auto d=delta-line*t;return std::sqrt(dot(d,d));};
    const float u=rig.unit;
    for(size_t face=0;face<rest.size();++face){const auto&t=rest[face];bool glove=t.part>=0&&t.part<int(mesh.materialNames.size())&&mesh.materialNames[t.part].find("mano")!=std::string::npos;
     for(int vertex=0;vertex<3;++vertex){auto p=t.v[vertex].p;auto&v=result[face][vertex];v.position=p;v.side=p.x<(cleanup?0.f:rig.sideSplit)?0:1;
      if(cleanup){const auto&weight=m_cleanupWeights[cleanupRole][face*3+vertex];v.influence=weight[0]/255.f;v.lower=weight[1]/255.f;v.palm=weight[2]/255.f;v.side=weight[3];continue;}
      if(glove){v.influence=1;v.palm=1;continue;}
      if(p.y<rig.bandLow||p.y>rig.bandHigh)continue;
      auto S=shoulders[v.side],E=elbows[v.side],H=hands[v.side];float armDistance=std::min(segmentDistance(p,S,E),segmentDistance(p,E,H));
      if(rig.fingers>0)armDistance=std::min(armDistance,segmentDistance(p,H,H+rig.palms[size_t(v.side)]*rig.fingers));
      float torsoDistance=std::hypot(p.x-rig.torsoX,p.z-rig.torsoZ);
      v.influence=std::clamp((torsoDistance-armDistance-.04f*u)/(.10f*u),0.f,1.f)*std::clamp((S.y+.13f*u-p.y)/(.16f*u),0.f,1.f)*std::clamp((.18f*u-armDistance)/(.06f*u),0.f,1.f);
      v.lower=std::clamp((E.y+.09f*u-p.y)/(.18f*u),0.f,1.f);v.palm=std::clamp((H.y+.06f*u-p.y)/(.12f*u),0.f,1.f);
     }
    }
    // A corner can share its final position only when both the animated
    // source index and every attachment input match exactly.
    std::map<std::array<uint32_t,8>,uint32_t> groups;const auto&indices=mesh.creatureVertexIndices();
    for(size_t face=0;face<result.size();++face)for(size_t vertex=0;vertex<3;++vertex){auto&v=result[face][vertex];size_t corner=face*3+vertex;
     std::array<uint32_t,8> key{indices.empty()?uint32_t(corner):uint32_t(indices[corner]),uint32_t(v.side),std::bit_cast<uint32_t>(v.influence),std::bit_cast<uint32_t>(v.lower),std::bit_cast<uint32_t>(v.palm),std::bit_cast<uint32_t>(v.position.x),std::bit_cast<uint32_t>(v.position.y),std::bit_cast<uint32_t>(v.position.z)};
     auto entry=groups.emplace(key,uint32_t(groups.size()));v.group=entry.first->second;
    }
    groupCounts[bindingSlot]=uint32_t(groups.size());return result;
   }();});armedVertices=&bind;attachmentGroups=groupCounts[bindingSlot];
   auto rotation=[&](Point3 from,Point3 to){
    from=unit(from);to=unit(to);float cosine=std::clamp(dot(from,to),-1.f,1.f);auto axis=cross3(from,to);float sine=std::sqrt(dot(axis,axis));
    if(sine<.00001f){if(cosine>0)return std::array<Point3,3>{Point3{1,0,0},Point3{0,1,0},Point3{0,0,1}};axis=unit(cross3(from,std::fabs(from.z)<.9f?Point3{0,0,1}:Point3{0,1,0}));}
    else axis=axis*(1.f/sine);
    auto rotate=[&](Point3 p){return p*cosine+cross3(axis,p)*sine+axis*(dot(axis,p)*(1-cosine));};
    return std::array<Point3,3>{rotate({1,0,0}),rotate({0,1,0}),rotate({0,0,1})};
   };
   auto gunPoint=[&](Point3 source){auto p=(source-Point3{.02f,.70f,1.10f})*gunScale;return gunGrip+gunRight*p.x+gunUp*p.y-gunForward*p.z;};
   for(int side=0;side<2;++side){auto&arm=arms[side];arm.shoulder=transform(shoulders[side]);arm.elbow=transform(elbows[side]);arm.hand=transform(hands[side]);
    // Wrist offsets keep the curled gauntlets wrapped around the trigger and
    // fore-end; the shotgun's barrel remains the common gameplay muzzle.
    arm.targetHand=side?gunPoint({.02f,1.10f,-1.15f})+(gunRight*.085f-gunUp*.040f)*bodyScale:gunGrip+(gunRight*.008f-gunUp*.090f+gunForward*.010f)*bodyScale;
    if(weapon->handgun)arm.targetHand=gunGrip+(gunRight*(side?.055f:.008f)-gunUp*.065f+gunForward*(side?.025f:0.f))*bodyScale;
    // Under the barrel. It is a length of pipe with a handle on it, there is not much to get wrong.
    if(side&&weapon->flamer)arm.targetHand=gunGrip+(gunForward*.285f-gunUp*.035f+gunRight*.01f)*bodyScale;
    if(side&&weapon->reload>0){float feed=std::sin(weapon->reload*3.f*kPi);arm.targetHand=gunGrip+(gunForward*(.10f+.06f*feed)-gunUp*(.10f+.05f*std::fabs(feed))+gunRight*.09f)*bodyScale;}
    if(!side&&weapon->grenadeThrow>0){float wind=std::sin(weapon->grenadeThrow*kPi);arm.targetHand=gunGrip+(gunRight*.12f-gunForward*(.12f*wind)+gunUp*(.08f+.12f*wind))*bodyScale;}
    if(engineering)arm.targetHand=fieldTerminalHand(terminal,side,terminalTouch);
    if(treating)arm.targetHand=side?medicalKit.point(.055f,.005f,.045f+.035f*std::sin(weapon->treatment*4*kPi)):medicalKit.point(-.235f,0,.035f);
    // A locker's handle: the support hand leaves the gun for the doors.
    if(side&&weapon->haul>0)arm.targetHand=arm.targetHand+(weapon->handle-arm.targetHand)*weapon->haul;
    // Off balance or hit, it leaves the gun to look after him.
    if(side&&unsteady&&weapon->reload<=0){const float let=unsteady->handHold[1]*(1-std::clamp(weapon->raise,0.f,1.f)*.6f);const Point3 out=unsteady->hand[1],to=out+(transform(bent.hole)-out)*unsteady->onHole[1];arm.targetHand=arm.targetHand+(to-arm.targetHand)*let;}
    auto upper=arm.elbow-arm.shoulder,lower=arm.hand-arm.elbow;float l1=std::sqrt(dot(upper,upper)),l2=std::sqrt(dot(lower,lower));
    if(posedArms&&side&&!weapon->handgun&&weapon->reload<=0&&!engineering&&!treating&&weapon->haul<=0&&!(unsteady&&unsteady->handHold[1]>.05f)){
     // The receiver/linkage and pump form a continuous support surface from
     // 0-.363 m ahead of the grip. Extreme aim can move a short arm back
     // from the bulky pump onto the receiver without stretching its cuff.
     const float preferred=weapon->flamer?.285f*bodyScale:2.25f*gunScale;auto base=arm.targetHand-gunForward*preferred;auto delta=base-arm.shoulder;float axial=dot(delta,gunForward),perpendicular=dot(delta,delta)-axial*axial;
     float reachLimit=l1+l2-.005f,furthest=-axial+std::sqrt(std::max(0.f,reachLimit*reachLimit-perpendicular));
     arm.targetHand=base+gunForward*std::clamp(furthest,0.f,(weapon->flamer?.285f:.363f)*bodyScale);
    }
    float supportRelease=0;
    if(posedArms&&side&&weapon->handgun&&weapon->reload<=0&&!engineering&&!treating&&weapon->haul<=0){auto delta=arm.targetHand-arm.shoulder;float limit=l1+l2-.005f;
     supportRelease=std::clamp((std::sqrt(dot(delta,delta))-(limit-.06f))/.06f,0.f,1.f);supportRelease*=supportRelease*(3-2*supportRelease);
     if(supportRelease>0){auto rest=transform(mesh.creatureLayerPose().pelvis+Point3{.22f,.15f,.10f});arm.targetHand=arm.targetHand+(rest-arm.targetHand)*supportRelease;}
    }
    arm.targetShoulder=arm.shoulder;
    auto reach=arm.targetHand-arm.shoulder;
    // A small clavicle reach accompanies extreme crouched aim. Keep the arm
    // bones at their imported lengths and the trigger hand on the real grip;
    // silently clamping the wrist left short characters off their trigger.
    float reachLength=std::sqrt(dot(reach,reach));
    if(posedArms&&reachLength>l1+l2-.005f){arm.targetShoulder=arm.shoulder+unit(reach)*std::min(.045f*bodyScale,reachLength-(l1+l2-.005f));reach=arm.targetHand-arm.targetShoulder;}
    float distance=std::clamp(std::sqrt(dot(reach,reach)),std::fabs(l1-l2)+.001f,l1+l2-.001f);auto axis=unit(reach);
    auto reachable=arm.targetShoulder+axis*distance;if(posedArms){auto error=arm.targetHand-reachable;m_cleanupReachError=std::max(m_cleanupReachError,std::sqrt(dot(error,error)));arm.targetHand=reachable;}
    float along=(l1*l1-l2*l2+distance*distance)/(2*distance),height=std::sqrt(std::max(0.f,l1*l1-along*along));
    auto bend=gunRight*(side?.35f:-.35f)-gunUp*.30f-gunForward*.10f;bend=unit(bend-axis*dot(bend,axis));arm.targetElbow=arm.targetShoulder+axis*along+bend*height;
    arm.upper=rotation(upper,arm.targetElbow-arm.targetShoulder);arm.lower=rotation(lower,arm.targetHand-arm.targetElbow);
    Point3 sourcePalm=posedArms?mesh.creatureLayerPose().arms[side][3]:cleanup?m_cleanupPalms[cleanupRole][side]:rig.palms[size_t(side)];
    auto sourceDirection=transform(hands[side]+sourcePalm)-arm.hand;
    auto palmDirection=side?gunRight*-.060f+gunUp*.025f:gunUp*.075f+gunForward*.025f;
    if(supportRelease>0)palmDirection=palmDirection+(Point3{0,0,-.08f}-palmDirection)*supportRelease;
    if(engineering)palmDirection=side?terminal.normal*-.055f+terminal.up*.012f:terminal.up*.05f-terminal.normal*.04f;
    if(treating)palmDirection=side?medicalKit.up*-.055f+medicalKit.forward*.025f:medicalKit.right*.065f+medicalKit.up*-.045f;
    arm.palm=rotation(sourceDirection,palmDirection);
   }
  }
  objectLighting=true;objectNormalLighting=nullptr;
  ExteriorLight actorLights;
  // A body is lit as the low heap it is, where it came to rest.
  const Point3 actorCenter=corpse?corpse->carcass.centre()+Point3{0,0,.12f}:Point3{pose.position.x,pose.position.y,pose.z+track.scale*.5f};
  {perf::ActorScope profile(0);if(corpse){const float heap=std::clamp(corpse->carcass.radius(),.3f,1.2f);actorLights=exteriorLight(actorCenter,heap,heap,.4f,pose.yaw,true);}
   else actorLights=exteriorLight(actorCenter,track.scale*.5f,track.scale*.5f,track.scale,pose.yaw,true);}
  // Preserve the existing per-triangle distance rejection near a chunk's
  // far limit; ordinary nearby actors use hardware projection and clipping.
  const bool nearFarLimit=cameraPoint({pose.position.x,pose.position.y,pose.z+radius*.5f},game).z+radius*4.f>=farPlane;
  const int gpuActor=m_gpuFrame&&m_gpuActorPreparation&&!nearFarLimit?m_gpu->beginActor(actorLights.normals,actorLights.brightness,actorLights.gloss,game.chunkOffset(level),player.pos,actorCenter,false,m_filmPortrait):-1;
  std::array<GpuRenderer::ActorMaterial,4> gpuMaterials{};
  std::array<bool,4> gpuMaterialReady{};
  auto actorTriangle=[&](const MeshTriangle&face,const Texture&texture,GpuRenderer::ActorMaterial&material,bool&ready){
   perf::ActorTriangleScope submissionProfile(gpuActor>=0);
   if(gpuActor>=0){
    if(std::max({face.v[0].p.z,face.v[1].p.z,face.v[2].p.z})>=dormantFloor){
     // Resolve on the first submitted face, retaining material creation order.
     if(!ready){material=m_gpu->prepareActorMaterial(texture,m_emissionScale);ready=true;}
     m_gpu->submitActor(face.v[0],face.v[1],face.v[2],gpuActor,material);
    }
   }else{
    auto center=(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f);
    auto outward=center-actorCenter;
    selectFaceLight(actorLights,cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p),outward);
    tri(face.v[0],face.v[1],face.v[2],texture,1.f);
   }
  };
  // A rooted actor still animates. Every clip phase participates in retained
  // geometry identity, including idle, crouch and a progressing death fall.
  auto mixBits=[&](std::uint64_t&h,std::uint32_t v){h^=std::uint64_t(v)+0x9e3779b97f4a7c15ull+(h<<6)+(h>>2);};
  auto mixFloat=[&](std::uint64_t&h,float v){mixBits(h,std::bit_cast<std::uint32_t>(v));};
  std::uint64_t emitIdentity=0xC6A4A7935BD1E995ull;
  mixFloat(emitIdentity,dormantFloor);mixFloat(emitIdentity,m_emissionScale);
  mixBits(emitIdentity,std::uint32_t(track.visual));mixFloat(emitIdentity,track.scale);mixFloat(emitIdentity,pose.position.x);mixFloat(emitIdentity,pose.position.y);
  mixFloat(emitIdentity,pose.z);mixFloat(emitIdentity,pose.yaw);mixBits(emitIdentity,std::uint32_t(pose.clip));mixBits(emitIdentity,std::uint32_t(m_cleanupInspectionStage));
  const float burnt=actor>=0?game.fleshBurnt(heat::Flesh::Person,level,actor):(emitSlot>>56)==0xB0?game.fleshBurnt(heat::Flesh::Figure,int((emitSlot>>32)&0xffffffu),int(emitSlot&0xffffffffu)):0.f;
  if(burnt>0)mixBits(emitIdentity,std::uint32_t(burnt*200.f)+1u);
  mixFloat(emitIdentity,pose.phase);if(unsteady)mixFloat(emitIdentity,game.elapsed());else if(legs)mixFloat(emitIdentity,legs->phase+legs->walk);if(m_heldPose){for(const float a:m_heldPose->head)mixFloat(emitIdentity,a);for(const auto& j:m_heldPose->joint)for(const float a:j)mixFloat(emitIdentity,a);}if(wasp)mixFloat(emitIdentity,game.elapsed());mixBits(emitIdentity,headless?1u:0u);
  // A body moves until it comes to rest; at rest it is the same body every frame.
  if(corpse){mixBits(emitIdentity,std::uint32_t(corpse->signature));mixBits(emitIdentity,std::uint32_t(corpse->signature>>32));mixFloat(emitIdentity,corpse->carcass.asleep()?-1.f:corpse->carcass.age());}
  if(weapon){mixFloat(emitIdentity,weapon->burst);mixBits(emitIdentity,weapon->armed);mixBits(emitIdentity,weapon->handgun);mixBits(emitIdentity,weapon->crouched);mixBits(emitIdentity,weapon->maintenance);
   mixBits(emitIdentity,weapon->supportAnimation);mixBits(emitIdentity,weapon->padVisible);mixBits(emitIdentity,weapon->pistolVisible);mixBits(emitIdentity,std::uint32_t(weapon->supportClip));
   mixBits(emitIdentity,std::uint32_t(weapon->action));mixFloat(emitIdentity,weapon->supportPhase);mixFloat(emitIdentity,weapon->treatment);mixFloat(emitIdentity,weapon->engineering);
   mixFloat(emitIdentity,weapon->grip.x);mixFloat(emitIdentity,weapon->grip.y);mixFloat(emitIdentity,weapon->grip.z);mixFloat(emitIdentity,weapon->muzzle.x);mixFloat(emitIdentity,weapon->muzzle.y);mixFloat(emitIdentity,weapon->muzzle.z);
   mixFloat(emitIdentity,weapon->direction.x);mixFloat(emitIdentity,weapon->direction.y);mixFloat(emitIdentity,weapon->direction.z);mixFloat(emitIdentity,weapon->raise);mixFloat(emitIdentity,weapon->flash);
   mixFloat(emitIdentity,weapon->recoil);mixFloat(emitIdentity,weapon->actionProgress);mixFloat(emitIdentity,weapon->reload);mixFloat(emitIdentity,weapon->grenadeThrow);
   mixFloat(emitIdentity,weapon->haul);mixFloat(emitIdentity,weapon->handle.x);mixFloat(emitIdentity,weapon->handle.y);mixFloat(emitIdentity,weapon->handle.z);}
  const std::uint32_t emitStart=gpuActor>=0?m_gpu->actorEmitPosition():0;
  const bool replayedEmit=m_actorEmitCaching&&gpuActor>=0&&m_gpu->replayActorEmit(emitSlot,emitIdentity,gpuActor);
  if(!replayedEmit){
  // Material ownership is immutable during this draw. Resolve each name
  // once instead of copying/searching strings for every animated triangle.
  std::vector<int> actorMaterials(mesh.materialNames.size());
  for(size_t part=0;part<mesh.materialNames.size();++part){const auto&name=mesh.materialNames[part];
   if(cleanup)actorMaterials[part]=name.find("head")!=std::string::npos?1:0;
   // Civilian parts: 0 body, 1 gloves (mano), 2 boots (pies), 3 respirator (mask).
   else if(human)actorMaterials[part]=name.find("pies")!=std::string::npos?2:name.find("mano")!=std::string::npos?1:name.find("mask")!=std::string::npos?3:0;
  }
  // Scratch is reset for every actor/pose; no position survives into another
  // pose. UVs, material ownership and per-face lighting remain per corner.
  const bool reuseAttachment=posedArms&&armedVertices&&m_cleanupInspectionStage==0;
  static thread_local std::vector<Point3> attachmentPositions;
  static thread_local std::vector<unsigned char> attachmentReady;
  if(reuseAttachment){attachmentPositions.resize(attachmentGroups);attachmentReady.assign(attachmentGroups,0);}
  size_t actorFace=0;
  // The neck in the bind pose: the head is everything above it.
  const float bindHeight=mesh.maximum.y-mesh.minimum.y,neckY=mesh.minimum.y+bindHeight*.855f;
  Point3 ring{},chest{};int ringCount=0,chestCount=0;
  const bool streamBody=gpuActor>=0&&m_actorStreamWriting;
  // A body's faces are already where it lies, in the posed mesh's order less any it lost.
  const auto&faces=corpse?corpse->carcass.triangles():blended?limbered:mesh.triangles;
  GpuRenderer::ActorStream stream;if(streamBody)stream=m_gpu->beginActorStream(faces.size());
  uint32_t emitted=0,runStart=0;int runMaterial=-1;
  auto flushRun=[&]{if(runMaterial>=0)m_gpu->actorStreamRun(stream.start+runStart,emitted-runStart,gpuMaterials[runMaterial]);runStart=emitted;};
  // A person standing under a lamp throws one shadow on the floor, as Claire and the creatures do:
  // each face turned to the lamp that lights him most, projected from it onto the floor and made one shape.
  const bool shadowLamp=!corpse&&pose.clip!=4&&filmSource(pose.position,pose.z,pose.z+track.scale);
  filmFaces.clear();if(shadowLamp)filmBegin(filmFrom,pose.position,pose.z,filmReach);
  {perf::ActorScope profile(1);
  for(size_t faceIndex=0;faceIndex<faces.size();++faceIndex){auto face=faces[faceIndex];
   if(corpse)actorFace=size_t(corpse->faces[faceIndex]);
   float bindCentre=0;if(headless){const auto&rest=mesh.bindTriangles()[actorFace];bindCentre=(rest.v[0].p.y+rest.v[1].p.y+rest.v[2].p.y)/3.f;if(bindCentre>neckY){++actorFace;continue;}}
   if(!corpse){int vertex=0;for(auto& v:face.v){
    uint32_t group=reuseAttachment?(*armedVertices)[actorFace][vertex].group:0;
    if(reuseAttachment&&attachmentReady[group]){v.p=attachmentPositions[group];++vertex;continue;}
    auto p=v.p;if(!human){p=p-(mesh.minimum+mesh.maximum)*.5f;p.y+=(mesh.maximum.y-mesh.minimum.y)*.5f;if(pose.clip==4)p.y*=.14f;else if(wasp)p.y+=std::sin(game.elapsed()*19+p.x*7)*.025f;}
    v.p=transform(p);
    if(armedVertices&&m_cleanupInspectionStage==0){const auto&bind=(*armedVertices)[actorFace][vertex];auto source=posedArms?v.p:transform(bind.position);
     // Worker hunched idle used to bury the visor in the gun, so the jacket is
     // pulled toward bind. Cleanup UAL / Worker walk already clear the weapon —
     // keep most of the posed body so idle and legs read as motion.
     float bindPull=std::clamp((bind.position.y-rig.pullStart)/(.28f*rig.unit),0.f,1.f);
     if(posedArms)bindPull=0;
     else if(cleanup)bindPull*=.18f;
     else if(pose.clip==1||pose.clip==5)bindPull*=.4f;
     else if(pose.clip==0)bindPull*=.55f;
     if(bindPull>.001f)v.p=v.p+(source-v.p)*bindPull;
     if(bind.influence>.001f){const auto&arm=arms[bind.side];
     auto rotate=[](const std::array<Point3,3>&basis,Point3 p){return basis[0]*p.x+basis[1]*p.y+basis[2]*p.z;};
     auto upper=arm.targetShoulder+rotate(arm.upper,source-arm.shoulder),lower=arm.targetElbow+rotate(arm.lower,source-arm.elbow),hand=arm.targetHand+rotate(arm.palm,source-arm.hand);
     // Move the currently skinned hand as a unit for final grip alignment.
     // Its source finger bends are already in 'source'; this rotation must
     // preserve them rather than reapplying a rigid bind hand.
     bool rigidHand=cleanup&&bind.influence*bind.palm>.15f;
     auto sleeve=upper+(lower-upper)*bind.lower;auto attached=rigidHand?hand:sleeve+(hand-sleeve)*bind.palm;v.p=v.p+(attached-v.p)*(rigidHand?1.f:bind.influence);
    }}
    if(reuseAttachment){attachmentPositions[group]=v.p;attachmentReady[group]=1;}
    ++vertex;}}
   if(m_environmentInspection&&posedArms&&armedVertices&&!corpse)for(int edgeVertex=0;edgeVertex<3;++edgeVertex){int next=(edgeVertex+1)%3;const auto&a=(*armedVertices)[actorFace][edgeVertex];const auto&b=(*armedVertices)[actorFace][next];if(a.side==b.side&&a.influence*a.palm>.15f&&b.influence*b.palm>.15f){auto before=(mesh.triangles[actorFace].v[edgeVertex].p-mesh.triangles[actorFace].v[next].p)*scale,after=face.v[edgeVertex].p-face.v[next].p;auto length=[](Point3 p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};m_cleanupFingerError=std::max(m_cleanupFingerError,std::fabs(length(before)-length(after)));}}
   if(m_environmentInspection&&cleanup&&!corpse){const auto&rest=mesh.bindTriangles()[actorFace];for(int a=0;a<3;++a){int b=(a+1)%3;auto before=(rest.v[a].p-rest.v[b].p)*scale,after=face.v[a].p-face.v[b].p;auto length=[](Point3 p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};m_cleanupEdgeStretch=std::max(m_cleanupEdgeStretch,length(after)/std::max(.01f*scale,length(before)));}}
   if(headless){const Point3 centre=(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f);
    if(bindCentre>neckY-.045f*bindHeight){ring=ring+centre;++ringCount;}else if(bindCentre>neckY-.24f*bindHeight&&bindCentre<neckY-.14f*bindHeight){chest=chest+centre;++chestCount;}}
   if(shadowLamp)filmFace(face);
   if(burnt>0)charSkin(face,burnt);
   int material=face.part>=0&&size_t(face.part)<actorMaterials.size()?actorMaterials[size_t(face.part)]:0;
   if(streamBody){
    if(std::max({face.v[0].p.z,face.v[1].p.z,face.v[2].p.z})>=dormantFloor){
     if(!gpuMaterialReady[material]){const auto&texture=cleanup?m_cleanupTextures[cleanupRole][material]:human?civilianTexture(civilianBody,material):wasp?m_waspTexture:m_enemyTexture;
      gpuMaterials[material]=m_gpu->prepareActorMaterial(texture,m_emissionScale);gpuMaterialReady[material]=true;}
     if(runMaterial!=material){flushRun();runMaterial=material;}
     GpuRenderer::writeActorTriangle(stream.triangles[emitted++],face,gpuActor,gpuMaterials[material]);
    }
   }else actorTriangle(face,cleanup?m_cleanupTextures[cleanupRole][material]:human?civilianTexture(civilianBody,material):wasp?m_waspTexture:m_enemyTexture,gpuMaterials[material],gpuMaterialReady[material]);
   ++actorFace;
  }
  if(streamBody){flushRun();m_gpu->endActorStream(stream,emitted);}
  filmEnd();
  if(headless&&ringCount&&chestCount){const Point3 neck=ring*(1.f/float(ringCount)),down=chest*(1.f/float(chestCount));m_neckStumps[emitSlot]={neck,neck-down};}
  }
  if(armed){
   auto gunPoint=[&](Point3 source){auto p=(source-Point3{.02f,.70f,1.10f})*gunScale;return gunGrip+gunRight*p.x+gunUp*p.y-gunForward*p.z;};
   const bool metres=weapon->handgun||weapon->flamer;   // the Remington came in somebody else's units
   const auto&gunMesh=weapon->flamer?m_flamerMesh:weapon->handgun?m_handgunMesh:m_weaponMesh;
   const auto&gunTexture=weapon->flamer?m_flamerTexture:weapon->handgun?m_handgunTexture:m_weaponTexture;
   GpuRenderer::ActorMaterial gunMaterial{};bool gunMaterialReady=false;
   Point3 holsterGrip=Point3{pose.position.x,pose.position.y,pose.z}+Point3{c,-s,0}*(.27f*track.scale/1.6f)+Point3{s,c,0}*(.025f*track.scale/1.6f)+Point3{0,0,.87f*track.scale/1.6f};
   // The pistol's magazine part is the player's reload; an actor's gun draws as it always has.
   for(auto face:gunMesh.bindTriangles()){if(!metres&&face.part==3)continue;if(weapon->handgun&&face.part==5)continue;for(auto&v:face.v){auto p=v.p;
    if(engineering&&weapon->handgun)v.p=holsterGrip+(Point3{c,-s,0}*p.x+Point3{s,c,0}*p.y-Point3{0,0,1}*p.z)*gunScale;
    else v.p=metres?gunGrip+(gunRight*p.x+gunUp*p.y+gunForward*p.z)*gunScale:gunPoint(p);}
    actorTriangle(face,gunTexture,gunMaterial,gunMaterialReady);
   }
  }
  if(m_actorEmitCaching&&gpuActor>=0)m_gpu->commitActorEmit(emitSlot,emitIdentity,emitStart);
  }
  if(armed&&weapon->grenadeThrow>0)drawTacticalGrenade(arms[0].targetHand+Point3{0,0,.025f},2.4f);
  objectLighting=false;objectNormalLighting=nullptr;
  if(headless)if(auto found=m_neckStumps.find(emitSlot);found!=m_neckStumps.end()){
   const Point3 neck=found->second[0];Point3 axis=found->second[1];const float along=std::sqrt(axis.x*axis.x+axis.y*axis.y+axis.z*axis.z);axis=along>.001f?axis*(1.f/along):Point3{0,0,1};
   const float age=game.npcHeadlessAge(size_t(actor)),body=track.scale/1.7f;
   // The cut: a dark wet disc across the neck.
   const Point3 side=std::fabs(axis.z)<.9f?cross3(axis,Point3{0,0,1}):cross3(axis,Point3{1,0,0});const float sl=std::sqrt(side.x*side.x+side.y*side.y+side.z*side.z);const Point3 u=side*(.07f*body/std::max(sl,.001f)),v=cross3(axis,u);
   const Point3 cap=neck+axis*(.012f*body);quad(cap-u-v,cap+u-v,cap+u+v,cap-u+v,m_stump[0],.95f);quad(cap-u+v,cap+u+v,cap+u-v,cap-u-v,m_stump[0],.95f);
   // What ran out of him: a pool spreading from the neck along the way it points, on the floor under it.
   {const Point3 lies=corpse?corpse->carcass.centre():Point3{pose.position.x,pose.position.y,pose.z};
    Point3 flat{neck.x-lies.x,neck.y-lies.y,0};if(flat.x*flat.x+flat.y*flat.y<.01f)flat={axis.x,axis.y,0};   // from where he lies out through the neck
    {const float fl=std::sqrt(flat.x*flat.x+flat.y*flat.y);flat=fl>.05f?flat*(1.f/fl):Point3{1,0,0};}
    const float grow=std::sqrt(std::clamp(age/6.f,0.f,1.f)),half=std::max(.14f,.8f*body*grow);
    // centred on the cut: it runs under his shoulders and out past where his head was
    const Point3 c{neck.x+flat.x*half*.5f,neck.y+flat.y*half*.5f,w.supportBelow(neck.x,neck.y,neck.z+.05f)+.03f};   // 3 cm: clear of a relief floor's drawn surface
    const float turn=float((unsigned(actor)*2654435761u>>9)%628u)*.01f,cs=std::cos(turn)*half,sn=std::sin(turn)*half;
    const Point3 a{c.x-cs+sn,c.y-sn-cs,c.z},bb{c.x+cs+sn,c.y+sn-cs,c.z},cc{c.x+cs-sn,c.y+sn+cs,c.z},d{c.x-cs-sn,c.y-sn+cs,c.z};
    static constexpr unsigned heavy[]={0,2,3,4};const Texture&pool=bloodDecal(Fluid::Blood,BloodJob::Pool,heavy[unsigned(actor)%4u]);
    objectLighting=true;objectNormalLighting=nullptr;objectLight=illumination(c+Point3{0,0,.02f},Point3{0,0,1});
    tri({a,0,1},{bb,1,1},{cc,1,0},pool,.9f);tri({a,0,1},{cc,1,0},{d,0,0},pool,.9f);objectLighting=false;}
   // The stump pumps a few times while the heart still goes.
   constexpr float pumps[]={.25f,.85f,1.6f,2.5f};int&thrown=m_neckPulses[emitSlot];
   while(thrown<4&&age>=pumps[thrown]&&age<pumps[thrown]+3.f){HitBurst burst{neck,axis*.8f+Point3{0,0,.35f},game.elapsed(),level,ImpactMaterial::Flesh,-1,1.4f-.25f*float(thrown),false};burst.stump=true;burst.floor=w.supportBelow(neck.x,neck.y,neck.z+.05f);burst.reach=9;
    if(m_goreBursts.size()>=32)m_goreBursts.erase(m_goreBursts.begin());m_goreBursts.push_back(burst);++thrown;}
   if(age>=pumps[3]+3.f)thrown=4;
  }
  if(engineer&&(!mesh.hasDirectCreatureMotion()||(directSupport&&weapon->padVisible))){
   const Texture&terminalCase=m_rubberTexture,&terminalRubber=m_leatherTexture,&terminalStrap=m_leatherTexture;
   static const Texture terminalGlass{1,1,{0xff071b1cu}};
   static const Texture terminalSignal=[](){Texture t{1,1,{0xff56d4b7u}};t.emission={0xff23705cu};return t;}();
   static const Texture terminalRepair=[](){Texture t{1,1,{0xffe2b452u}};t.emission={0xff725423u};return t;}();
   auto solid=[&](const FieldTerminalFrame&frame,Point3 low,Point3 high,const Texture&texture){
    auto p=[&](float x,float y,float z){return frame.point(x,y,z);};
    quad(p(low.x,low.y,low.z),p(high.x,low.y,low.z),p(high.x,high.y,low.z),p(low.x,high.y,low.z),texture,.85f);
    quad(p(low.x,high.y,high.z),p(high.x,high.y,high.z),p(high.x,low.y,high.z),p(low.x,low.y,high.z),texture,1.f);
    quad(p(low.x,low.y,high.z),p(high.x,low.y,high.z),p(high.x,low.y,low.z),p(low.x,low.y,low.z),texture,.9f);
    quad(p(high.x,high.y,high.z),p(low.x,high.y,high.z),p(low.x,high.y,low.z),p(high.x,high.y,low.z),texture,.9f);
    quad(p(low.x,high.y,high.z),p(low.x,low.y,high.z),p(low.x,low.y,low.z),p(low.x,high.y,low.z),texture,.9f);
    quad(p(high.x,low.y,high.z),p(high.x,high.y,high.z),p(high.x,high.y,low.z),p(high.x,low.y,low.z),texture,.9f);
   };
   solid(terminal,{-.19f,-.14f,-.022f},{.19f,.14f,.022f},terminalCase);
   for(float x:{-.173f,.173f})for(float y:{-.121f,.121f})solid(terminal,{x-.019f,y-.019f,-.025f},{x+.019f,y+.019f,.027f},terminalRubber);
   auto panel=[&](float x1,float y1,float x2,float y2,const Texture&texture,float depth=.024f,float light=1.f){quad(terminal.point(x1,y1,depth),terminal.point(x2,y1,depth),terminal.point(x2,y2,depth),terminal.point(x1,y2,depth),texture,light);};
   panel(-.155f,-.099f,.155f,.099f,terminalGlass);
   if(engineering){
    const auto&signal=weapon->maintenance?terminalRepair:terminalSignal;
    // Five radio channels show the real owned drone count. The separate bar
    // indicates assembly or maintenance activity, never a fabricated spawn.
    int owned=0;for(const auto&drone:engineerDrones)owned+=actor>=0&&drone.owner==actor;
    for(int channel=0;channel<5;++channel){float x=-.125f+channel*.0625f;const auto&status=channel<owned?terminalSignal:terminalCase;
     panel(x-.017f,.038f,x+.017f,.056f,status,.025f,channel<owned?1.65f:1.f);
     panel(x-.023f,.029f,x-.011f,.066f,status,.025f,channel<owned?1.65f:1.f);
     panel(x+.011f,.029f,x+.023f,.066f,status,.025f,channel<owned?1.65f:1.f);
    }
    for(int row=0;row<3;++row){float y=.008f-row*.022f;panel(-.126f,y,.072f-row*.027f,y+.004f,signal,.025f,1.6f);}
    float progress=weapon->maintenance?.5f+.45f*std::sin(game.elapsed()*4.f):std::clamp(weapon->engineering,0.f,1.f);
    panel(-.127f,-.083f,.127f,-.069f,terminalCase,.025f);
    panel(-.125f,-.081f,-.125f+.25f*progress,-.071f,signal,.026f,1.7f);
    panel(.105f,-.039f,.123f,-.020f,signal,.026f,1.7f);
    // Legacy actors keep their existing holster assembly. Direct actors use
    // their authored pad sequence and show the pistol after it is stowed.
    if(!directSupport){FieldTerminalFrame holster{Point3{pose.position.x,pose.position.y,pose.z}+(Point3{c,-s,0}*.27f+Point3{s,c,0}*.025f+Point3{0,0,.75f})*(track.scale/1.6f),{c,-s,0},{0,0,1},{s,c,0},track.scale/1.6f};
     solid(holster,{-.041f,-.115f,-.037f},{.041f,.07f,.026f},terminalStrap);}
   }else{
    // The terminal stays visible on the Engineer's left hip while his pistol
    // and combat hands use the existing firearm attachment and action pose.
    panel(-.035f,-.14f,.035f,.14f,terminalStrap,.027f);
    panel(-.046f,.076f,.046f,.090f,terminalCase,.029f);
   }
  }
  if(treating&&m_cleanupInspectionStage==0){
   const Texture&kitWhite=m_medkitCaseTexture,&kitInside=m_rubberTexture,&kitLabel=m_medkitLabelTexture;
   const Texture&kitStand=m_darkMetalTexture,&kitFeet=m_rubberTexture;
   Point3 forward{s,c,0},up{0,0,1};float size=track.scale/1.6f;
   auto kit=medicalKit;
   auto casePoint=[&](float x,float y,float z){return kit.point(x,y,z);};
   auto A=casePoint(-.18f,-.13f,-.13f),B=casePoint(.18f,-.13f,-.13f),C=casePoint(.18f,.13f,-.13f),D=casePoint(-.18f,.13f,-.13f);
   auto a=casePoint(-.18f,-.13f,-.02f),b=casePoint(.18f,-.13f,-.02f),d=casePoint(-.18f,.13f,-.02f),e=casePoint(.18f,.13f,-.02f);
   if(directTreatment){
    // Opening A Lid was authored over an elevated case. Its folding field
    // stand carries that weight after the operator lifts both hands away.
    for(float x:{-.155f,.155f})for(float y:{-.105f,.105f}){
     auto top=casePoint(x,y,-.135f);
     auto foot=top+kit.right*((x<0?-.025f:.025f)*kit.size)+kit.forward*((y<0?-.025f:.025f)*kit.size);foot.z=pose.z+.02f;
     if(top.z>foot.z){cylinder(top,foot,.010f*kit.size,kitStand);cylinder(foot-Point3{0,0,.01f},foot+Point3{0,0,.006f},.020f*kit.size,kitFeet);}
    }
    for(float y:{-.105f,.105f})cylinder(casePoint(-.155f,y,-.135f),casePoint(.155f,y,-.135f),.010f*kit.size,kitStand);
   }
   quad(A,B,C,D,kitWhite,1.f);quad(A,a,b,B,kitWhite,1.f);quad(B,b,e,C,kitWhite,1.f);quad(C,e,d,D,kitWhite,1.f);quad(D,d,a,A,kitWhite,1.f);quad(a,d,e,b,kitInside,1.f);
   // Medical markings on the case remain readable while its lid is open.
   quad(casePoint(.181f,-.075f,-.12f),casePoint(.181f,.075f,-.12f),casePoint(.181f,.075f,-.03f),casePoint(.181f,-.075f,-.03f),kitLabel,1.f);
   float open=directTreatment?std::clamp((weapon->treatment-.4f)/.3f,0.f,1.f):std::clamp(std::min(weapon->treatment/.25f,(1-weapon->treatment)/.16f),0.f,1.f),angle=open*(directTreatment?1.8f:1.5f);
   // The far hinge opens toward the patient, clearing the operator's leaning
   // chest and mask while leaving the near rim accessible to both hands.
   auto lid=[&](float x,float y){return casePoint(x,.13f-y*std::cos(angle),-.018f+y*std::sin(angle));};
   auto marking=[&](float x,float y){return lid(x,y)+(up*std::cos(angle)+forward*std::sin(angle))*.0015f;};
   quad(lid(-.18f,0),lid(.18f,0),lid(.18f,.26f),lid(-.18f,.26f),kitWhite,1.f);
   quad(marking(-.075f,.055f),marking(.075f,.055f),marking(.075f,.205f),marking(-.075f,.205f),kitLabel,1.f);
   // Dressing and disinfectant remain visible inside the open case.
   cylinder(casePoint(-.07f,-.02f,-.09f),casePoint(-.07f,-.02f,-.025f),.026f*size,kitWhite);
   quad(casePoint(.015f,-.06f,-.025f),casePoint(.12f,-.06f,-.025f),casePoint(.12f,.07f,-.025f),casePoint(.015f,.07f,-.025f),kitWhite,1.f);
  }
  if(armed&&!engineering&&weapon->flash>0){float size=(.075f+.09f*weapon->flash)*track.scale/1.6f;Point3 across=effectSide*size,up{0,0,size};quad(gunMuzzle-across-up,gunMuzzle+across-up,gunMuzzle+across+up,gunMuzzle-across+up,m_muzzleFlash,2.4f*weapon->flash);}
  if(human&&track.tool&&!armed&&pose.clip!=4){auto hand=transform(mesh.poseAnchor(0)),elbow=transform(mesh.poseAnchor(1));auto direction=hand-elbow;float length=std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);if(length>.01f)cylinder(hand-direction*(.12f/length),hand+direction*(.65f/length),.023f,m_pressureMetal);}
 };
 for(size_t i=0;i<w.actorTracks().size();++i)if(!game.autonomousActor(w.actorTracks()[i]))drawActor(w.actorTracks()[i],w.actorPose(i),nullptr,-1,0xB000000000000000ull|(std::uint64_t(std::uint32_t(level))<<32)|i);
 // Authored animations' people: drawn as any actor is, from the clip and phase their keys name.
 {std::uint64_t n=0;for(const auto&puppet:game.animPuppets(level))if(puppet.rig==AnimRig::Person){
  ActorTrack track;track.visual=ActorVisual(puppet.index);track.scale=1.7f*puppet.scale;
  ActorPose pose{puppet.pos,puppet.z,kPi*.5f-puppet.yaw,std::min(puppet.pose.clip,lastActorClip(track.visual)),std::clamp(puppet.pose.phase,0.f,1.f)};
  m_heldPose=puppet.pose.jointed?&puppet.pose:nullptr;
  drawActor(track,pose,nullptr,-1,0xA900000000000000ull|(std::uint64_t(std::uint32_t(level))<<32)|n++);m_heldPose=nullptr;}}
 for(size_t i=0;i<game.npcActors().size();++i){const auto&npc=game.npcActors()[i];if(npc.level==level&&game.autonomousActor(npc.track())&&!game.npcStowed(i)){auto weapon=game.npcWeaponPose(i);drawActor(npc.track(),npc.pose,&weapon,int(i),0xA000000000000000ull|i);}}
 // What each guard makes of the player, over his head: a "?" that fills from
 // its foot, yellow turning orange, as he works out what he is looking at (dim
 // while he checks a spot), a red "!" that pops once he has them, a red "?"
 // while he hunts the player he had or is on his way to open a locker's doors,
 // and a pulsing handset while he radios.
 for(size_t i=0;i<game.npcActors().size();++i){const auto&npc=game.npcActors()[i];if(npc.level!=level)continue;
  const auto card=game.guardLockerCard(i);if(card.kind==Game::GuardCardKind::None)continue;
  // 7x11 glyphs, scaled into 16x24 cards; black is clear. Rows below `from` take `low`.
  static const auto glyph=[](const char* rows[11],std::uint32_t colour,int from=24,std::uint32_t low=0){Texture t{16,24,std::vector<uint32_t>(16*24)};t.clampEdges=true;
   for(int y=0;y<24;++y)for(int x=0;x<16;++x){int gx=(x-1)*7/14,gy=(y-1)*11/22;if(x<1||x>14||y<1||y>22)continue;if(rows[gy][gx]=='#')t.pixels[y*16+x]=y>=from?low:colour;}
   t.emission=t.pixels;return t;};
  static const char* question[11]={".#####.","##...##","##...##","....##.","...##..","...##..","...##..",".......","...##..","...##..","......."};
  static const char* bang[11]={"..###..","..###..","..###..","..###..","..###..","..###..","..###..",".......","..###..","..###..","......."};
  static const char* handset[11]={"...#...",".#.#.#.","#..#..#","...#...","..###..","..#.#..","..###..","..#.#..","..###..","..###..","......."};
  // One '?' per filled row (0..22): the empty top dim amber, the filled foot yellow, orange near full.
  static const auto filling=[]{std::array<Texture,23> cards;for(int rows=0;rows<23;++rows){float f=rows/22.f,o=std::clamp((f-.55f)/.45f,0.f,1.f);
   std::uint32_t g=std::uint32_t(208-104*o),b=std::uint32_t(64-40*o);cards[size_t(rows)]=glyph(question,0xff4a3a14u,23-rows,0xff000000u|(255u<<16)|(g<<8)|b);}return cards;}();
  static const Texture alerted=glyph(bang,0xffff3020u),hunting=glyph(question,0xffff4a26u),radio=glyph(handset,0xff78e6ffu);
  static const Texture bar=[]{Texture t{4,4,std::vector<uint32_t>(16,0xff78e6ffu)};t.clampEdges=true;t.emission=t.pixels;return t;}();
  const bool alert=card.kind==Game::GuardCardKind::Alert;const float bob=std::sin(game.elapsed()*6.f+float(i))*.03f;
  Point3 head{npc.pose.position.x,npc.pose.position.y,npc.pose.z+npc.track().scale*1.08f+.18f+bob};
  // Past 9 m the card grows with distance so it still reads at 15 m and beyond;
  // the '!' starts half as large again and settles over its first ~100 ms.
  Point3 eyeAt{player.pos.x,player.pos.y,player.z+player.eye},toCard=head-eyeAt;
  float reach=std::clamp(std::sqrt(toCard.x*toCard.x+toCard.y*toCard.y+toCard.z*toCard.z)/14.f,1.f,2.f),pop=alert?std::clamp(1.f-card.bangMs/100.f,0.f,1.f):0.f,scale=reach*(1+.55f*pop*pop);
  const Point3 across=effectSide*((alert?.07f:.065f)*scale),up{0,0,(alert?.11f:.10f)*scale};
  const Texture* face=&alerted;float glow=1.25f+.8f*pop;
  if(card.kind==Game::GuardCardKind::Hunting){face=&hunting;glow=2.f;}
  else if(card.kind==Game::GuardCardKind::Making){face=&filling[size_t(std::lround(card.fill*22))];glow=.9f+.6f*card.fill;}
  else if(card.kind==Game::GuardCardKind::Checking){face=&filling[size_t(std::lround(card.fill*22))];glow=.8f;}
  quad(head-across-up,head+across-up,head+across+up,head-across+up,*face,glow);
  if(card.call>0){
   // On the radio: a handset beside the card, pulsing, over a bar that fills as the call goes out.
   const Point3 side=effectSide*(.065f*reach),tall{0,0,.10f*reach},at=head+effectSide*(.17f*reach);const float pulse=.9f+.35f*std::sin(game.elapsed()*16.f);
   quad(at-side-tall,at+side-tall,at+side+tall,at-side+tall,radio,pulse);
   const Point3 foot=at-tall-Point3{0,0,.03f*reach},left=foot-side,thin{0,0,.015f*reach};const Point3 right=left+side*(2.f*card.call);
   quad(left-thin,right-thin,right+thin,left+thin,bar,1.f);
  }
 }
 for(const auto&drone:engineerDrones)if(drone.level==level){
  if(!sphereVisible(drone.position+Point3{0,0,EngineerDroneHeight*.5f},1.2f))continue;
  m_engineerDrone.poseCreature(drone.walking?1:0,drone.phase);
  prop(m_engineerDrone,m_droneTexture,drone.position.x,drone.position.y,EngineerDroneHeight,drone.yaw,.90f,drone.position.z);
  if(drone.flash>0){Point3 muzzle=drone.position+Point3{std::sin(drone.yaw)*.48f,std::cos(drone.yaw)*.48f,EngineerDroneHeight*.60f};Point3 side{std::cos(drone.yaw)*.12f,-std::sin(drone.yaw)*.12f,0},up{0,0,.12f};quad(muzzle-side-up,muzzle+side-up,muzzle+side+up,muzzle-side+up,m_muzzleFlash,2.4f*drone.flash);}
  if(drone.repair>0)cylinder(drone.position+Point3{0,0,.4f},drone.position+Point3{0,0,.65f},.03f,m_panelMetal);
 }
 tracePhase("actors");
 for(const auto&grenade:game.tacticalGrenades())if(grenade.level==level)drawTacticalGrenade(grenade.position,grenade.fuse);
 movingGeometry=false;
 // Creatures, living and dead. A living one is its mesh posed as it stands. A dead one is a body
 // (Carcass): the pose it died in, let go, thrown by what killed it, lying where it falls, coming apart
 // by section under fire or a blast, each cut closed with a cap. Rounds that struck it leave their
 // wounds in its skin, alive or dead. At the end of its time it dissolves and is gone.
 // One wound per fluid (Fluid): its dark core and its wet ring.
 static const std::array<Texture,size_t(Fluid::Count)> woundTextures=[]{std::array<Texture,size_t(Fluid::Count)> made;
  static constexpr Point3 cores[]={{40,4,6},{30,45,8},{6,22,26},{14,11,8}},rings[]={{120,10,14},{110,160,40},{24,74,84},{52,44,34}};
  static_assert(std::size(cores)==size_t(Fluid::Count)&&std::size(rings)==size_t(Fluid::Count));
  for(int tone=0;tone<int(Fluid::Count);++tone){constexpr int n=32;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.clampEdges=true;t.transparent=true;
   for(int y=0;y<n;++y)for(int x=0;x<n;++x){float dx=(x+.5f)/n*2-1,dy=(y+.5f)/n*2-1,angle=std::atan2(dy,dx),r=std::sqrt(dx*dx+dy*dy)/(.82f+.12f*std::sin(angle*5.f+1.3f)+.07f*std::sin(angle*11.f+.4f));
    if(x<2||y<2||x>=n-2||y>=n-2||r>=.88f)continue;
    float alpha=r<.28f?235.f:r<.6f?220.f-100.f*(r-.28f)/.32f:120.f*(1-(r-.6f)/.28f);
    float mix=std::clamp((r-.12f)/.3f,0.f,1.f),dry=std::clamp((r-.5f)/.38f,0.f,1.f);
    Point3 core=cores[tone],ring=rings[tone];Point3 c=(core+(ring-core)*mix)*(1-.45f*dry);
    t.pixels[size_t(y*n+x)]=(std::uint32_t(alpha)<<24)|(std::uint32_t(c.x)<<16)|(std::uint32_t(c.y)<<8)|std::uint32_t(c.z);}
   made[size_t(tone)]=std::move(t);}
  return made;}();
 const float goreNow=game.elapsed();
 // The clock ran back (a load, a new game): nothing kept is true any more.
 if(goreNow+.001f<m_remainsClock){m_remains.clear();m_goreBursts.clear();}m_remainsClock=goreNow;
 std::erase_if(m_goreBursts,[&](const HitBurst&b){return b.time>goreNow+.01f||goreNow-b.time>7.f;});
 auto unit3=[](Point3 v){float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-6f?v*(1.f/l):Point3{0,0,1};};
 auto faceNormal=[](const MeshTriangle&f){return cross3(f.v[1].p-f.v[0].p,f.v[2].p-f.v[0].p);};
 auto centroid=[](const MeshTriangle&f){return (f.v[0].p+f.v[1].p+f.v[2].p)*(1.f/3.f);};
 // A wound is kept by the face it is on, so it rides the skin however the body moves after.
 auto markWound=[&](Remains&slot,const std::vector<MeshTriangle>&faces,int face,Point3 at,float side,float size){
  for(auto&wound:slot.wounds)if(wound.face==face){wound.size=std::max(wound.size,size);return;}
  const auto&f=faces[size_t(face)];Remains::Wound wound;wound.face=face;wound.side=side;wound.size=size;
  Point3 n=unit3(faceNormal(f))*side,e1=f.v[1].p-f.v[0].p,e2=f.v[2].p-f.v[0].p,d=at-f.v[0].p;
  float a=goreDot(e1,e1),b=goreDot(e1,e2),c=goreDot(e2,e2),p=goreDot(d,e1),q=goreDot(d,e2),det=a*c-b*b;
  if(std::fabs(det)>1e-12f){wound.b1=std::clamp((p*c-q*b)/det,0.f,1.f);wound.b2=std::clamp((q*a-p*b)/det,0.f,1.f-wound.b1);}
  Point3 anchor=f.v[0].p+e1*wound.b1+e2*wound.b2;
  for(size_t i=0;i<faces.size()&&wound.patch.size()<48;++i){const auto&g=faces[i];Point3 gap=closestOnTriangle(g,anchor)-anchor;if(goreDot(gap,gap)>size*size*2.1f)continue;
   Point3 m=faceNormal(g);float ml=std::sqrt(goreDot(m,m));if(ml<1e-9f)continue;float facing=goreDot(m,n)/ml;if(std::fabs(facing)<.15f)continue;
   if(goreDot(centroid(g)-anchor,n)<-size*.6f)continue;
   wound.patch.push_back(int(i)*2+(facing<0?1:0));}
  if(wound.patch.empty())wound.patch.push_back(face*2+(side<0?1:0));
  if(slot.wounds.size()>=12)slot.wounds.erase(slot.wounds.begin());
  slot.wounds.push_back(std::move(wound));
 };
 // Where a round went into a body, and where it came out the far side.
 auto pierce=[&](Remains&slot,const std::vector<MeshTriangle>&faces,Point3 origin,Point3 direction,float range,float size){
  int first=-1,last=-1;float nearest=1e9f,farthest=-1;
  for(size_t i=0;i<faces.size();++i){float t;if(!rayTriangle(faces[i],origin,direction,t)||t>range)continue;if(t<nearest){nearest=t;first=int(i);}if(t>farthest){farthest=t;last=int(i);}}
  if(first<0){float best=.09f;
   // The round's line passes it by (the game's hit volume is fuller than the mesh): the face nearest the line.
   for(size_t i=0;i<faces.size();++i){Point3 c=centroid(faces[i])-origin;float t=goreDot(c,direction);if(t<0||t>range)continue;Point3 off=c-direction*t;float d2=goreDot(off,off);if(d2<best){best=d2;first=int(i);}}
   if(first<0)return false;
   Point3 n=faceNormal(faces[size_t(first)]);markWound(slot,faces,first,centroid(faces[size_t(first)]),goreDot(n,direction)<0?1.f:-1.f,size);return true;}
  Point3 n=faceNormal(faces[size_t(first)]);markWound(slot,faces,first,origin+direction*nearest,goreDot(n,direction)<0?1.f:-1.f,size);
  if(last!=first&&farthest>nearest+.03f){Point3 m=faceNormal(faces[size_t(last)]);markWound(slot,faces,last,origin+direction*farthest,goreDot(m,direction)>0?1.f:-1.f,size*1.5f);}
  return true;};
 // Blood a body throws of itself: from a stump when a section comes off, from a round into a corpse.
 auto emitGore=[&](const std::vector<Carcass::Event>&events,float time,const Enemy&e,bool stumpsOnly){
  for(const auto&event:events){if(stumpsOnly&&!event.stump)continue;
   bool repeat=false;for(const auto&b:m_goreBursts){Point3 gap=b.point-event.point;if(std::fabs(b.time-time)<1e-4f&&goreDot(gap,gap)<1e-4f){repeat=true;break;}}if(repeat)continue;
   Point3 dir=unit3(event.direction),normal{};
   HitBurst burst{event.point,dir,time,level,ImpactMaterial::Flesh,int(e.kind),event.power,false};burst.stump=event.stump;
   burst.floor=w.supportBelow(event.point.x,event.point.y,event.point.z+.05f);
   burst.reach=std::clamp(w.shotFraction(event.point+dir*.04f,event.point+dir*2.6f,normal),0.f,1.f)*2.6f;
   if(m_goreBursts.size()>=32)m_goreBursts.erase(m_goreBursts.begin());
   m_goreBursts.push_back(burst);}};
 // Authored animations' creatures stand among the live ones for the drawing only (no mind, nothing to hit).
 std::vector<Enemy> withPuppets;std::vector<AnimPose> heldPoses;size_t living=0;
 for(const auto&puppet:game.animPuppets(level))if(puppet.rig==AnimRig::Creature){
  if(withPuppets.empty()){withPuppets=game.chunkEnemies(level);living=withPuppets.size();}
  Enemy e;e.kind=CreatureKind(puppet.index);e.pos=puppet.pos;e.home=puppet.pos;e.z=puppet.z;e.heading=puppet.yaw;e.scale=puppet.scale;e.alive=true;e.traits=puppet.look;
  const auto&pose=puppet.pose;e.moving=pose.clip==1;e.gait=pose.phase*2*kPi;e.strike=pose.clip==2?std::max(.001f,1-pose.phase):0;e.painFlash=pose.clip==3?std::max(.001f,1-pose.phase):0;
  if(pose.clip>3){e.heldClip=pose.clip;e.heldPhase=pose.phase;}e.heldPitch=pose.pitch;e.heldRoll=pose.roll;
  withPuppets.push_back(e);heldPoses.push_back(pose);}
 // Eyes in the torch. An animal's throw the beam back where it came from, so they show long before the animal does.
 // The glint sits on the posed face the eye is on, turned to the camera; the depth test hides the ones behind a wall.
 auto shineEyes=[&](const Enemy& e,const Mesh& mesh,const std::vector<MeshTriangle>& faces,float scale){
  const auto* set=eyes::of(e.kind,e.model());if(!set)return;
  const int rgb=e.traits&&e.traits->eyeshine!=-1?e.traits->eyeshine:int(set->colour);if(rgb<0)return;
  // scene.frag tints every additive thing like gunfire. Undo it here, or every beast in the building has amber eyes.
  const float c[3]={float(rgb>>16&255)/255.f,float(rgb>>8&255)/255.f/.72f,float(rgb&255)/255.f/.35f},top=std::max({c[0],c[1],c[2],.01f});
  Texture& glint=m_eyeShine[unsigned(rgb)];
  if(glint.pixels.empty()){constexpr int N=16;glint.width=glint.height=N;glint.pixels.resize(N*N);glint.additive=true;glint.clampEdges=true;
   for(int y=0;y<N;++y)for(int x=0;x<N;++x){const float dx=(x-7.5f)/7.5f,dy=(y-7.5f)/7.5f,core=std::clamp((1-std::sqrt(dx*dx+dy*dy))/.55f,0.f,1.f);
    glint.pixels[size_t(y*N+x)]=(unsigned(core*255)<<24)|(unsigned(c[0]/top*255)<<16)|(unsigned(c[1]/top*255)<<8)|unsigned(c[2]/top*255);}}
  const bool lit=objectLighting;const float was=objectLight;objectLighting=true;objectLight=1;objectNormalLighting=nullptr;
  for(const auto& spot:eyes::anchors(*set,mesh)){if(spot.face<0||size_t(spot.face)>=faces.size())continue;const auto& f=faces[size_t(spot.face)];
   const Point3 n=unit3(faceNormal(f)),on=f.v[0].p*(1-spot.b1-spot.b2)+f.v[1].p*spot.b1+f.v[2].p*spot.b2,to=eye-on;
   const float d=std::sqrt(goreDot(to,to));if(d<.5f||d>eyes::Reach)continue;const Point3 dir=to*(1/d);
   const float beam=std::clamp((-goreDot(dir,flashForward)-.80f)/.16f,0.f,1.f),facing=std::clamp((goreDot(n,dir)+.05f)/.45f,0.f,1.f);
   if(beam<=0||facing<=0)continue;
   // Up close it is only an eye again. Far off it is all there is.
   const float close=std::clamp((d-.8f)/3.f,.25f,1.f),shine=retro::tune("eye_shine",1.9f)*top*beam*beam*(3-2*beam)*facing*close/(1+d*d/900.f)*std::clamp((eyes::Reach-d)/6.f,0.f,1.f);
   const float radius=std::max(set->radius*spot.size*scale,d*.0017f*spot.size);const Point3 p=on+n*(.01f*scale)+dir*.03f;
   const Point3 u=unit3(cross3(dir,Point3{0,0,1}))*radius,v=unit3(cross3(u,dir))*radius;
   tri({p-u-v,0,1},{p+u-v,1,1},{p+u+v,1,0},glint,shine);tri({p-u-v,0,1},{p+u+v,1,0},{p-u+v,0,0},glint,shine);}
  objectLighting=lit;objectLight=was;};
 const auto&creatures=withPuppets.empty()?game.chunkEnemies(level):withPuppets;
 const bool creatureStream=m_gpuFrame&&m_gpuActorPreparation&&m_creatureStream&&!m_staticGeometryBuild&&retro::tune("creature_stream",1.f)>.5f;
 for(size_t slotIndex=0;slotIndex<creatures.size();++slotIndex){const auto&e=creatures[slotIndex];
  const std::uint64_t key=(std::uint64_t(std::uint32_t(level))<<32)|std::uint64_t(slotIndex);
  if(!e.visible()){m_remains.erase(key);continue;}
  if(level==game.level()&&game.animStandsIn(level,int(slotIndex)))continue;
  Remains*slot=nullptr;
  if(!e.alive||e.woundCount>0){slot=&m_remains[key];
   const std::uint64_t signature=(std::uint64_t(std::uint32_t(int(e.kind)+1))<<56)^(std::uint64_t(std::uint32_t(std::lround(e.home.x*64.f)))<<36)^(std::uint64_t(std::uint32_t(std::lround(e.home.y*64.f)))<<16)^std::uint64_t(std::uint32_t(std::lround(e.scale*256.f)))^(std::uint64_t(std::uint32_t(e.model()+1))<<12);
   if(slot->signature!=signature||e.woundCount<slot->woundsSeen||(e.alive&&slot->carcass.built())){*slot=Remains{};slot->signature=signature;}
   slot->seen=goreNow;}
  if(e.bodyTop()<dormantFloor)continue;
  const float woundSize=std::clamp(.05f*e.scale,.04f,.08f);
  auto resolveWounds=[&](const std::vector<MeshTriangle>&faces){if(!slot)return;
   for(int i=std::max(slot->woundsSeen,e.woundCount-int(e.wounds.size()));i<e.woundCount;++i){const auto&wound=e.wounds[size_t(i)%e.wounds.size()];pierce(*slot,faces,Point3{e.pos.x,e.pos.y,e.z}+wound.origin,unit3(wound.direction),80.f,woundSize);}
   slot->woundsSeen=e.woundCount;};
  const auto&visual=creatureVisuals[size_t(e.kind)];const bool wasp=e.kind==Enemy::Kind::Wasp;
  auto&mesh=creatureMesh(e);const auto&texture=creatureSheet(e);
  const std::vector<MeshTriangle>*faces=nullptr;Point3 receiver{e.pos.x,e.pos.y,e.z+.85f};float top=e.bodyTop();CreatureStance stance{};bool deferredCarcass=false;
  if(e.alive){
   const bool fresh=slot&&slot->woundsSeen<e.woundCount,seen=sphereVisible(receiver,1.8f);
   if(!fresh&&!seen)continue;
   m_heldPose=!heldPoses.empty()&&slotIndex>=living&&heldPoses[slotIndex-living].jointed?&heldPoses[slotIndex-living]:nullptr;
   m_poseWorld=&w;stance=poseCreatureMesh(e,goreNow,false,m_creaturePose);m_poseWorld=nullptr;m_heldPose=nullptr;resolveWounds(m_creaturePose);
   if(!seen)continue;faces=&m_creaturePose;
  }else{
   auto&carcass=slot->carcass;const float deathMoment=goreNow-e.deathTime;std::vector<Carcass::Event> events;
   const bool rebuild=!carcass.built()||slot->serial!=e.deathSerial||e.deathTime<carcass.age()-.05f||lengthSq(e.pos-slot->at)>.0004f;
   if(rebuild&&!corpseBuildAllowed()){
    // Preserve a visible corpse while its construction is queued. No solver or stale gore pose.
    if(!sphereVisible(receiver,1.8f*std::max(1.f,e.scale)))continue;
    poseCreatureMesh(e,goreNow,true,m_creaturePose);if(m_creaturePose.empty())continue;
    faces=&m_creaturePose;deferredCarcass=true;
   }else{
   if(rebuild){
    perf::Scope buildCost(perf::CorpseBuild);
    const auto buildStart=std::chrono::steady_clock::now();
    struct BuildCharge{bool active;int& count;double& ms;std::chrono::steady_clock::time_point start;
     ~BuildCharge(){if(active){++count;ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}}}
     charge{m_corpseBudgetActive,m_corpseBuilds,m_corpseWorkMs,buildStart};
    poseCreatureMesh(e,goreNow,true,m_creaturePose);if(m_creaturePose.empty())continue;
    resolveWounds(m_creaturePose);
    carcass=Carcass{};corpseLands(game,level,{e.pos.x,e.pos.y,e.z},2,carcass);carcass.build(m_creaturePose,w,e.deathPush,e.scale,unsigned(key*2654435761ull)+unsigned(e.deathSerial)*977u);
    slot->serial=e.deathSerial;slot->at=e.pos;slot->rayClock=deathMoment-.25f;slot->pooled=false;slot->published=-1;
    // After a load: the pose the save kept (its blast and the rounds in it already in it).
    if(restoreSaved(game,true,level,key,slot->signature^(std::uint64_t(std::uint32_t(e.deathSerial))<<8),carcass)){slot->rayClock=goreNow;slot->pooled=carcass.age()>=.9f;if(slot->pooled){const Point3 c=carcass.centre();slot->pool={c.x,c.y,w.supportBelow(c.x,c.y,c.z+.2f)};}}
    else if(e.deathBlast){carcass.blast(e.blastOrigin,1.f,events);emitGore(events,deathMoment,e,false);events.clear();}
   }
   // Rounds fired since it was last looked at: the one that killed it, and any put into it after.
   float newest=slot->rayClock;const Vec2 here=game.chunkOffset(level);
   for(const auto&ray:game.shotRays()){if(ray.time<=slot->rayClock)continue;newest=std::max(newest,ray.time);
    const Vec2 shift=game.chunkOffset(ray.level)-here;const Point3 origin{ray.origin.x+shift.x,ray.origin.y+shift.y,ray.origin.z};
    Point3 to=carcass.centre()-origin;float along=std::clamp(goreDot(to,ray.direction),0.f,ray.range+.5f);Point3 off=to-ray.direction*along;float reach=carcass.radius()+.3f;
    if(goreDot(off,off)>reach*reach)continue;
    events.clear();int struck=-1;
    if(carcass.strike(Carcass::Ray{origin,ray.direction,ray.range+.5f,ray.damage,ray.impulse},events,&struck)){
     pierce(*slot,carcass.triangles(),origin,ray.direction,ray.range+.5f,woundSize);
     // The killing round has thrown its own blood already (the game's hit): only what it severed bleeds here.
     emitGore(events,ray.time,e,ray.time<=deathMoment+.05f);}
   }
   slot->rayClock=newest;
   {std::vector<Carcass::Solid> solids;corpseSolids(game,level,carcass.centre(),carcass.radius(),-1,solids);carcass.solids(std::move(solids));corpseLands(game,level,carcass.centre(),carcass.radius(),carcass);}
   advanceCorpse(carcass,w,e.deathTime,e.deathTime<6.f);publishPose(game,true,level,key,slot->signature^(std::uint64_t(std::uint32_t(e.deathSerial))<<8),carcass,slot->published,slot->publishedAsleep);
   game.publishBody(level,(1ull<<63)^key,e.deathTime<6.f||carcass.asleep()||carcass.shoved()||carcass.holding(),carcass.guest());
   if(!slot->pooled&&carcass.age()>=.9f){Point3 c=carcass.centre();slot->pool={c.x,c.y,w.supportBelow(c.x,c.y,c.z+.2f)};slot->pooled=true;}
   if(!sphereVisible(carcass.centre(),carcass.radius()+.25f))continue;
   receiver=carcass.centre();top=receiver.z+.3f;faces=&carcass.triangles();
   }
  }
  const bool keyLight=filmSource({receiver.x,receiver.y},receiver.z-(e.alive?.85f:.15f),top);
  movingGeometry=true;objectLighting=true;objectNormalLighting=nullptr;
  // The transformed wears the Worker's body, gloves (mano) and boots (pies).
  std::array<const Texture*,8> parts{};parts.fill(&texture);
  // A kind with a lamp (its *_glow material) lights it from its glow sheet while it is awake and alive;
  // asleep the lamp is dark, starting up it catches and drops out, and the dead one's is out.
  std::array<float,8> partLight{};partLight.fill(1.f);
  if(visual.glow){const bool starting=e.alive&&e.stalkMode==Enemy::StalkMode::Recover&&creatureTraits(e.kind).dormant;
   const bool lit=e.alive&&!e.sleeping()&&!(starting&&std::fmod(goreNow*6.3f+e.home.x*.37f,1.f)<.4f);
   for(size_t part=0;part<mesh.materialNames.size()&&part<parts.size();++part)if(mesh.materialNames[part].ends_with("_glow")){if(lit)parts[part]=&(this->*visual.glow);else partLight[part]=.35f;}}
  if(e.kind==Enemy::Kind::Transformed&&e.model()<0)for(size_t part=0;part<mesh.materialNames.size()&&part<parts.size();++part){const auto&name=mesh.materialNames[part];
   parts[part]=name.find("pies")!=std::string::npos?&m_transformedBoots:name.find("mano")!=std::string::npos?&m_transformedGloves:&m_transformedTexture;}
  // The map's own paint (CREATURE texture= and tint=), and the pieces it is missing or has had put back (parts=).
  std::array<bool,8> pieceOff{};
  if(e.traits){const auto&look=*e.traits;
   for(size_t part=0;part<mesh.materialNames.size()&&part<parts.size();++part){const auto&name=mesh.materialNames[part];if(name.ends_with("_glow")){if(look.eyeshine>=0&&!parts[part]->emission.empty())parts[part]=&glowFace(*parts[part],look.eyeshine);continue;}
    if(look.texture>=0&&look.texture<int(m_facilityMeshes.size()))parts[part]=&facilityTexture(look.texture,0);
    if(look.tinted){EntityTraits paint;paint.tint=look.tint;paint.tinted=true;parts[part]=&lookFace(*parts[part],paint);}
    const auto at=name.find("_piece_");if(at==std::string::npos)continue;
    for(const auto&piece:look.parts)if(name.compare(at+7,std::string::npos,piece.name)==0){
     if(!game.state(piece.state))pieceOff[part]=true;else if(piece.tinted){EntityTraits paint;paint.tint=piece.tint;paint.tinted=true;parts[part]=&lookFace(*parts[part],paint);}}}}
  // Mesh X is actor right; exteriorLight X points at yaw=(pi/2-heading). A body is lit as the low heap it is.
  const float heap=e.alive?0.f:deferredCarcass?.8f:std::clamp(slot->carcass.radius(),.3f,1.2f);
  auto enemyLights=e.alive?exteriorLight(receiver,std::max(.2f,stance.range.x*stance.scale),std::max(.2f,stance.range.z*stance.scale),std::max(.2f,stance.range.y*stance.scale),kPi*.5f-e.heading,true)
                          :exteriorLight(receiver+Point3{0,0,.1f},heap,heap,.4f,kPi*.5f-e.heading,true);
  if(!e.alive)m_dissolve=e.dissolve();
  // The actor stream (as people are drawn): the posed faces go up as they stand, one light record
  // for the body, and the GPU picks each face's side and lights it as selectFaceLight and tri() do
  // here; the face's own scalar rides in ActorTriangle::light. Not while it dissolves (the stream has
  // no dissolve) and not near the far limit, where tri() drops the faces wholly past it.
  const float creatureReach=e.alive||deferredCarcass?1.8f:slot->carcass.radius()+.25f;
  const int gpuCreature=creatureStream&&m_dissolve<=0.f&&cameraPoint(receiver,game).z+creatureReach*4.f<farPlane?m_gpu->beginActor(enemyLights.normals,enemyLights.brightness,enemyLights.gloss,game.chunkOffset(level),player.pos,receiver,false,m_filmPortrait):-1;
  GpuRenderer::ActorStream creatureFaces;if(gpuCreature>=0)creatureFaces=m_gpu->beginActorStream(faces->size());
  std::uint32_t creatureEmitted=0,creatureRun=0;const Texture* runSheet=nullptr;GpuRenderer::ActorMaterial runMaterial{};
  std::array<std::pair<const Texture*,GpuRenderer::ActorMaterial>,10> creatureMaterials{};size_t creatureMaterialCount=0;
  auto flushCreatureRun=[&]{if(runSheet)m_gpu->actorStreamRun(creatureFaces.start+creatureRun,creatureEmitted-creatureRun,runMaterial);creatureRun=creatureEmitted;};
  filmFaces.clear();if(keyLight)filmBegin(filmFrom,{receiver.x,receiver.y},receiver.z-(e.alive?.85f:.15f),filmReach);
  const float hideBurnt=game.fleshBurnt(heat::Flesh::Creature,level,int(slotIndex));MeshTriangle singed;
  for(const auto&whole:*faces){
   if(hideBurnt>0){singed=whole;charSkin(singed,hideBurnt);}const auto&face=hideBurnt>0?singed:whole;
   Point3 n=faceNormal(face);float len=std::sqrt(goreDot(n,n));
   if(gpuCreature<0)selectFaceLight(enemyLights,n,centroid(face)-receiver);
   float light=.72f+.35f*std::fabs(n.z)/std::max(.001f,len)+(e.alive?e.painFlash*.22f:0.f);
   // Thin wasp wings transmit light from the far side of the membrane.
   if(wasp&&face.part==1&&keyLight&&len>.00001f){auto toLamp=filmFrom-receiver;float inv=1.f/std::sqrt(std::max(.00001f,toLamp.x*toLamp.x+toLamp.y*toLamp.y+toLamp.z*toLamp.z));light+=.3f*std::max(0.f,-(n.x*toLamp.x+n.y*toLamp.y+n.z*toLamp.z)*inv/len);}
   const size_t part=size_t(std::clamp(face.part,0,int(parts.size())-1));
   if(pieceOff[part])continue;
   const Texture&sheet=wasp&&face.part==1?m_wingTexture:*parts[part];
   if(gpuCreature<0)tri(face.v[0],face.v[1],face.v[2],sheet,light*partLight[part]);
   else if(std::max({face.v[0].p.z,face.v[1].p.z,face.v[2].p.z})>=dormantFloor){
    if(&sheet!=runSheet){flushCreatureRun();runSheet=&sheet;size_t k=0;while(k<creatureMaterialCount&&creatureMaterials[k].first!=&sheet)++k;
     if(k==creatureMaterialCount){runMaterial=m_gpu->prepareActorMaterial(sheet,m_emissionScale);if(k<creatureMaterials.size()){creatureMaterials[k]={&sheet,runMaterial};++creatureMaterialCount;}}else runMaterial=creatureMaterials[k].second;}
    GpuRenderer::writeActorTriangle(creatureFaces.triangles[creatureEmitted++],face,gpuCreature,runMaterial,light*partLight[part]);}
   if(keyLight)filmFace(face);
  }
  if(gpuCreature>=0){flushCreatureRun();m_gpu->endActorStream(creatureFaces,creatureEmitted);}
  filmEnd();
  if(e.alive&&!e.sleeping()&&flashlightEnabled&&m_gpuFrame)shineEyes(e,mesh,*faces,stance.scale);
  const size_t tone=size_t(visual.fluid);
  if(!e.alive&&!deferredCarcass){auto&carcass=slot->carcass;
   // What runs out of it: a pool that spreads under where it came to rest.
   if(slot->pooled){float grow=std::clamp((carcass.age()-1.f)/5.f,0.f,1.f),half=.34f*e.scale*(.25f+.75f*grow*(2.f-grow));Point3 p=slot->pool;p.z+=.03f;
    objectLight=illumination(Point3{p.x,p.y,p.z+.02f},Point3{0,0,1});objectNormalLighting=nullptr;const Texture&blood=bloodDecal(visual.fluid,BloodJob::Pool,(unsigned(e.deathSerial)*2654435761u)>>7);const float tint=visual.bloodLight;
    const float turn=float((unsigned(e.deathSerial)*40503u+unsigned(e.kind)*977u)%628u)*.01f,cs=std::cos(turn)*half,sn=std::sin(turn)*half;const Point3 a{p.x-cs+sn,p.y-sn-cs,p.z},bb{p.x+cs+sn,p.y+sn-cs,p.z},c{p.x+cs-sn,p.y+sn+cs,p.z},d{p.x-cs-sn,p.y-sn+cs,p.z};
    tri({a,0,1},{bb,1,1},{c,1,0},blood,tint);tri({a,0,1},{c,1,0},{d,0,0},blood,tint);}
   // The cuts: each gap where a section came away is closed with meat and bone.
   for(const auto&cap:carcass.caps()){Point3 n=faceNormal(cap);selectFaceLight(enemyLights,n,n);tri(cap.v[0],cap.v[1],cap.v[2],m_stump[tone],.95f);}
  }
  // The wounds: each a torn mark laid over the faces round where the round went in or came out.
  if(slot&&!deferredCarcass)for(const auto&wound:slot->wounds){if(wound.face<0||size_t(wound.face)>=faces->size())continue;const auto&f=(*faces)[size_t(wound.face)];
   Point3 c=f.v[0].p+(f.v[1].p-f.v[0].p)*wound.b1+(f.v[2].p-f.v[0].p)*wound.b2,n=unit3(faceNormal(f))*wound.side;
   Point3 u=unit3(std::fabs(n.z)<.9f?cross3(n,Point3{0,0,1}):cross3(n,Point3{1,0,0})),v=cross3(n,u);const float k=.5f/wound.size;
   selectFaceLight(enemyLights,n,n);
   for(int packed:wound.patch){const size_t i=size_t(packed>>1);if(i>=faces->size())continue;const auto&g=(*faces)[i];Point3 out=unit3(faceNormal(g))*((packed&1)?-.008f:.008f);MeshVertex q[3];
    for(int j=0;j<3;++j){Point3 p=g.v[j].p;q[j]={p+out,.5f+goreDot(p-c,u)*k,.5f+goreDot(p-c,v)*k};}
    tri(q[0],q[1],q[2],woundTextures[tone],.95f);}}
  m_dissolve=0;objectLighting=false;objectNormalLighting=nullptr;movingGeometry=false;
 }
 std::erase_if(m_remains,[&](const auto&entry){const bool here=int(entry.first>>32)==level;return here?(entry.first&0xffffffffull)>=creatures.size()||entry.second.seen<goreNow-.5f:entry.second.seen<goreNow-20.f;});
 // What hits throw: blood, chips, dust (GoreFx.cpp). The game's bursts, and the bodies' own.
 {Point3 goreLit{1e9f,0,0};float goreLight=1;
  auto goreHidden=[&](Point3 lo,Point3 hi){const Point3 half=(hi-lo)*.5f;return !sphereVisible(lo+half,std::sqrt(half.x*half.x+half.y*half.y+half.z*half.z))||hidden(lo,hi);};
  auto goreQuad=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&t,float light){objectLighting=true;objectNormalLighting=nullptr;
   Point3 mid=(a+c)*.5f,gap=mid-goreLit;if(goreDot(gap,gap)>.16f){goreLit=mid;goreLight=illumination(mid+Point3{0,0,.02f},Point3{0,0,1});}
   objectLight=goreLight;tri({a,0,1},{b,1,1},{c,1,0},t,light);tri({a,0,1},{c,1,0},{d,0,0},t,light);objectLighting=false;};
  const bool moving=movingGeometry;movingGeometry=true;
  GoreFx::draw(*this,game.hitBursts(),level,goreNow,eye,goreQuad,goreHidden);
  GoreFx::draw(*this,m_goreBursts,level,goreNow,eye,goreQuad,goreHidden);
  movingGeometry=moving;}
 // The player's body: Claire, posed from how the player moves. In first person
 // her head, hair and arms are left out (the viewmodel's arms stand in for
 // hers) and she stands a hand's width behind the eye, so looking down shows
 // her chest, belt, legs and boots in step with the footsteps. Her whole
 // silhouette throws the floor shadow under the nearest lamp. A replay or film
 // camera outside her draws her in clean captures too.
 tracePhase("bodies");
 if(level==game.level()&&!m_staticGeometryBuild&&!game.inspectionCamera()&&(!game.photo().on||game.photo().her)&&(!m_vrRendering||m_vrPoseReady)&&(!m_environmentInspection||m_bodyOutside)&&!game.titleScreen()&&!game.crewWatching()&&(!game.dead()||m_bodyOutside)&&(m_bodyOutside||(game.hiddenLocker()<0&&!game.lockerViewLocked()))){
  // The body Settings::character chooses (playerBody: Claire, or the Limitator
  // when his files load). A change of body starts its poser, turn measures and
  // blends afresh: they hold the other mesh's vertices.
  const PlayerBody& body=playerBody(game.settings().character);
  if(body.character!=m_localCharacter){m_localCharacter=body.character;m_claireOutside=ClaireOutside{};m_bodyFeet.clear();m_turnYawReady=false;m_outsideKey=-1;m_bodyClip=-1;m_bodyBlendStart=-1;m_bodyFrom.clear();m_bodyTransitionClip=-1;}
  auto&mesh=*body.mesh;const auto&state=game.player();
  // Which clip: 0 idle, 1-4 run forward/back/left/right, 5 sprint, 6 crouched
  // idle, 7-10 crouched walk forward/back/left/right, 11 falling, 13 walk.
  const Vec2 velocity=game.legVelocity(),forward{std::cos(state.angle),std::sin(state.angle)},right{-forward.y,forward.x};
  const float speed=length(velocity),ahead=dot(velocity,forward),across=dot(velocity,right),gait=std::fmod(game.bodyGait()/(2*kPi),1.f);
  const int direction=std::fabs(ahead)>=std::fabs(across)?(ahead>=0?0:1):(across>=0?3:2);
  int clip=0;float phase=std::fmod(game.elapsed()/2.13f,1.f);
  if(game.dead()){if(m_bodyDeathStart<0)m_bodyDeathStart=game.elapsed();clip=12;phase=std::min(1.f,(game.elapsed()-m_bodyDeathStart)/3.4f);}
  else if(!state.grounded&&!game.climbing()&&!game.swimming()){clip=11;phase=std::fmod(game.elapsed(),1.f);}
  else if(state.prone){if(speed<.2f)clip=14;else{clip=direction==1?19:15;phase=gait;}}
  else if(state.crouched){if(speed<.25f)clip=6;else{clip=7+direction;phase=gait;}}
  else if(speed>=.25f){phase=gait;clip=direction==0&&game.bodySprinting()&&speed>4.2f?5:speed<2.f?(direction==0?13:15+direction):1+direction;}
  // A change of stance standing still plays its transition once (16-19 are
  // walk back/left/right and crawl back; 20 stand-crouch, 21 crouch-stand,
  // 22 crouch-prone, 23 prone-crouch), at a pace the eye's own move matches.
  {const int stance=state.prone?2:state.crouched?1:0;const float now=game.elapsed();
   if(m_bodyStance>=0&&stance!=m_bodyStance&&state.grounded&&!game.dead()&&speed<.25f){
    m_bodyTransitionClip=stance>m_bodyStance?(m_bodyStance==0&&stance==1?20:22):(stance==0?21:23);
    m_bodyTransitionStart=now;m_bodyTransitionLength=m_bodyTransitionClip==20?.45f:m_bodyTransitionClip==21?.9f:.95f;
    m_bodyTransitionRange=m_bodyTransitionClip==21?.55f:1.f;}
   m_bodyStance=stance;
   if(m_bodyTransitionClip>=0){const float t=(now-m_bodyTransitionStart)/m_bodyTransitionLength;
    if(t>=1||t<0||speed>=.25f||!state.grounded||game.dead())m_bodyTransitionClip=-1;else{clip=m_bodyTransitionClip;phase=t*m_bodyTransitionRange;}}}
  // Off the floor. Only from outside: looking down a ladder at your own knees is no help to anybody.
  const bool offFloor=m_bodyOutside&&!game.dead()&&(game.climbing()||game.swimming());
  if(offFloor){m_bodyTransitionClip=-1;
   if(game.vaulting()){clip=ClaireOutside::Vault;phase=std::clamp(game.haulProgress(),0.f,1.f);}
   else if(game.climbing()){clip=ClaireOutside::Climb;phase=gait;}
   else if(speed<.25f){clip=ClaireOutside::Tread;phase=std::fmod(game.elapsed()/2.4f,1.f);}
   else{clip=ClaireOutside::Swim;phase=gait;}}
  // From outside, the legs keep this locomotion clip under any hold.
  const float feetDt=m_bodyLastElapsed<0||game.elapsed()<m_bodyLastElapsed?0.f:std::min(.1f,game.elapsed()-m_bodyLastElapsed);
  if(!((m_vrRendering||m_vrScripted)&&m_vrPoseReady))m_bodyFeet.pace(body.character,false,state.crouched,state.angle,1.7f,state.crouched?1.7f:game.bodySprinting()?2.9f:2.44f,feetDt,clip,phase);   // (Movement.cpp's strides)
  const int legsClip=clip;const float legsPhase=phase;
  // Aiming, firing and reloading where she stands (24-27: aim idle, crouched
  // aim idle, the rifle shot, the reload stretched over the shell reload).
  if(!game.dead()&&state.grounded&&!state.prone&&!offFloor&&speed<.25f&&m_bodyTransitionClip<0){
   if(game.reloading()&&game.activeFirearm()==WeaponId::Shotgun){clip=27;phase=game.reloadProgress();}
   else if(game.shotAge()<.3f&&!game.unarmed()){clip=26;phase=game.shotAge()/.3f;}
   else if(game.aimBlend()>.5f){clip=state.crouched?25:24;phase=std::fmod(game.elapsed()/(state.crouched?1.9f:2.03f),1.f);}}
  // (The map's angle grows clockwise, so a growing look is a right turn.)
  // From outside (third person, replays): the body trails the look while she
  // stands still (28-31: turn left/right, crouched turn left/right), stepping
  // round when it falls too far behind. In first person it is the look.
  float bodyAngle=state.angle;
  if(m_bodyOutside&&!game.dead()&&!m_turnYawReady){
   // Measure each turn clip's turn as drawn (the mirror included): her facing is
   // her eyes against her head, at the clip's first and last frame.
   auto facing=[&](int c,float ph){mesh.poseCreature(c,ph);Point3 eyes{},head{};int ne=0,nh=0;
    for(size_t f=0;f<mesh.triangles.size()&&f<body.eyeFace.size();++f){bool e=body.eyeFace[f],h=body.headFace[f];if(!e&&!h)continue;
     for(const auto&v:mesh.triangles[f].v){if(e){eyes=eyes+v.p;++ne;}if(h){head=head+v.p;++nh;}}}
    if(!ne||!nh)return 0.f;const Point3 d=eyes*(1.f/ne)-head*(1.f/nh);return std::atan2(-d.x,d.z);};
   for(int i=0;i<4;++i){float a=facing(28+i,0),b=facing(28+i,1),d=b-a;while(d>kPi)d-=2*kPi;while(d<-kPi)d+=2*kPi;m_turnYaw[size_t(i)]=d;}
   m_turnYawReady=true;}
  if(m_bodyOutside&&!game.dead()){const float t=game.elapsed();
   auto wrap=[](float a){while(a>kPi)a-=2*kPi;while(a<-kPi)a+=2*kPi;return a;};
   const float dt=m_tpYawTime<0||t<m_tpYawTime?0.f:std::min(.1f,t-m_tpYawTime);m_tpYawTime=t;
   if(m_tpBodyYaw<-1e8f||dt==0)m_tpBodyYaw=state.angle;
   // A gun brought up (the shotgun aimed, the pistol just fired) cuts a turn
   // short where it has got to; the body then swings onto the look.
   const bool raised=game.aimBlend()>.5f||(sidearm(game.equippedWeapon())&&!game.unarmed()&&game.shotAge()<1.5f);
   if(m_tpTurnClip>=0){const float u=(t-m_tpTurnStart)/m_tpTurnLength;
    if(u>=1||speed>=.25f||!state.grounded||raised){m_tpBodyYaw=wrap(m_tpBodyYaw+m_turnYaw[size_t(m_tpTurnClip-28)]*std::min(1.f,u));m_tpTurnClip=-1;}else{clip=m_tpTurnClip;phase=u;}}
   if(m_tpTurnClip<0){const float d=wrap(state.angle-m_tpBodyYaw);
    if(speed>=.25f||!state.grounded||state.prone||raised)m_tpBodyYaw=wrap(m_tpBodyYaw+d*std::min(1.f,dt*12.f));
    else if(std::fabs(d)>1.1f){m_tpTurnSign=d>0?1:-1;{const int base=state.crouched?30:28;m_tpTurnClip=(m_turnYaw[size_t(base-28)]>0)==(d>0)?base:base+1;}m_tpTurnStart=t;m_tpTurnLength=state.crouched?1.27f:1.f;clip=m_tpTurnClip;phase=0;}}
   bodyAngle=m_tpBodyYaw;}
  else m_tpBodyYaw=-1e9f;
  // VR (the avatar, game/Avatar.h): the legs and the hips' facing come from the solve; her torso is leaned and
  // turned toward the head below, and her arms are the IK arms (drawTrackedHands).
  const bool vrBody=(m_vrRendering||m_vrScripted)&&m_vrPoseReady;
  if(vrBody){clip=m_vrSolve.legsClip;phase=m_vrSolve.legsPhase;bodyAngle=m_vrPose.bodyYaw;}
  if(vrBody)m_bodyFeet.pace(body.character,true,state.crouched,bodyAngle,1.7f,state.crouched?1.7f:game.bodySprinting()?2.9f:2.44f,feetDt,clip,phase);   // (Movement.cpp's strides)
  // A change of clip blends over .2 s from the pose it left.
  const float now=game.elapsed();if(!game.dead())m_bodyDeathStart=-1;
  if(m_bodyLastElapsed<0||now<m_bodyLastElapsed||now-m_bodyLastElapsed>1.f){m_bodyClip=-1;m_bodyBlendStart=-1;m_outsideKey=-1;m_outsideAir=0;}
  const float frameDt=m_bodyLastElapsed<0?0.f:std::clamp(now-m_bodyLastElapsed,0.f,.1f);
  m_bodyLastElapsed=now;
  // From outside (ClaireOutside.h) she is posed in layers: the legs' clip, the
  // hold of the gun in her hands over it from the waist up, and her upper body
  // turned about the chest so that gun points where the player aims. Standing
  // still with the shotgun the aim, shot and reload clips are whole-body (her
  // feet set for them); walking, they ride on the walk. The pistol always rides.
  using ClaireClip=ClaireOutside::Clip;
  const auto& bodyClip=outside;
  const bool outside=m_bodyOutside&&m_claireOutside.prepare(mesh)&&m_claireOutside.hasClip(ClaireClip::Land);
  // 1 the shotgun, 2 the handgun, 3 the MAC-11 (held as the pistol: the same clips and fit, its own mesh).
  const int held=!outside||offFloor||game.dead()||game.unarmed()?0:game.equippedWeapon()==WeaponId::Handgun?2:game.equippedWeapon()==WeaponId::MachinePistol?3:(game.equippedWeapon()==WeaponId::Shotgun||game.equippedWeapon()==WeaponId::Sniper)?1:0;
  Point3 outsideAim{0,0,1};float outsideAimed=0;int layerClip=-1;ClaireOutside::Gun heldGun{};Point3 heldSocket{};
  if(outside){
   int lower=clip;float lowerPhase=phase;
   if(held>=2&&lower>=ClaireClip::AimIdle&&lower<=ClaireClip::RifleReload){lower=legsClip;lowerPhase=legsPhase;}
   if(held!=1&&lower>=ClaireClip::AimIdle&&lower<=ClaireClip::RifleReload){lower=legsClip;lowerPhase=legsPhase;}
   // The rifle clips' reload swaps a magazine with the muzzle up past her face:
   // the shotgun is loaded shell by shell from the hip instead (below).
   if(lower==ClaireClip::RifleReload){lower=legsClip;lowerPhase=legsPhase;}
   // A hit staggers her for under half a second; a fall of more than a third
   // of a second lands with bent knees.
   if(game.damageFlash()>m_outsideDamage+.15f)m_outsideHitStart=now;m_outsideDamage=game.damageFlash();
   if(!state.grounded&&!offFloor)m_outsideAir+=frameDt;else{if(m_outsideAir>.35f)m_outsideLandStart=now;m_outsideAir=0;}
   const bool transition=lower>=20&&lower<=23;
   if(!game.dead()&&state.grounded&&!state.prone&&!transition&&speed<.25f&&now-m_outsideLandStart<.5f){lower=ClaireClip::Land;lowerPhase=.25f+.75f*(now-m_outsideLandStart)/.5f;}
   const bool upright=!game.dead()&&state.grounded&&!state.prone&&!transition&&lower!=ClaireClip::Land;
   const bool stillWhole=lower>=ClaireClip::AimIdle&&lower<=ClaireClip::RifleReload;
   ClaireOutside::Layer layer;const float shot=game.shotAge(),look=state.pitch/140.f;
   if(!game.dead()&&!state.prone&&now-m_outsideHitStart<.45f){layer={ClaireClip::HitReaction,(now-m_outsideHitStart)/.45f,1};}
   else if(held==1&&upright){
    if(stillWhole)outsideAimed=lower==ClaireClip::RifleReload?0.f:lower==ClaireClip::AimIdle||lower==ClaireClip::CrouchAim||lower==ClaireClip::RifleShot?1.f:0.f;
    else if(game.reloading()){}
    else if(shot<.3f){layer={ClaireClip::RifleShot,shot/.3f,1};outsideAimed=1;}
    else if(game.aimBlend()>.5f){layer={ClaireClip::AimIdle,std::fmod(now/2.03f,1.f),1};outsideAimed=1;}}
   else if(held>=2&&upright){
    if(game.reloading())layer={ClaireClip::PistolReload,game.reloadProgress(),1};
    else if(shot<.45f){layer={ClaireClip::PistolShoot,shot/.45f,1};outsideAimed=1;}
    // The pistol has no sights to raise: she holds it up a moment after each shot.
    else if(shot<1.5f||game.aimBlend()>.5f){layer={ClaireClip::PistolAim,0,1,look>0?ClaireClip::PistolAimUp:ClaireClip::PistolAimDown,0,std::clamp(std::fabs(look)/.9f,0.f,1.f)};outsideAimed=1;}
    else layer={ClaireClip::PistolIdle,std::fmod(now/1.67f,1.f),1};}
   // Where the player aims, in her mesh's frame (+X her left, +Z ahead).
   {const Point3 aimWorld{std::cos(state.angle)*std::cos(look),std::sin(state.angle)*std::cos(look),std::sin(look)};
    outsideAim={aimWorld.x*std::sin(bodyAngle)-aimWorld.y*std::cos(bodyAngle),aimWorld.z,aimWorld.x*std::cos(bodyAngle)+aimWorld.y*std::sin(bodyAngle)};}
   float pitch=0,yaw=0;
   if(held&&upright){pitch=outsideAimed>0?look:look*(game.reloading()?.2f:.35f);if(outsideAimed>0)yaw=std::atan2(outsideAim.x,outsideAim.z);}
   else if(!game.dead()&&!state.prone&&state.grounded)pitch=look*.25f;
   pitch=std::clamp(pitch,-1.f,1.f);yaw=std::clamp(yaw,-.9f,.9f);
   m_claireOutside.compose(mesh,lower,lowerPhase,layer,pitch,yaw);
   // Aimed, the gun itself is brought onto the line: measure where the fitted
   // gun points and turn the upper body by what is left (twice converges).
   if(outsideAimed>0&&held){const float gunScale=m_claireOutside.perMetre()*(held==1?1.f/std::max(.01f,m_weaponMesh.maximum.z-m_weaponMesh.minimum.z):1.f);
    for(int pass=0;pass<2;++pass){const auto r=m_claireOutside.hand(0,false),l=m_claireOutside.hand(1,false);
     const auto gun=held==1?ClaireOutside::fitLongGun(r,l,shotgunSocket(false),shotgunSocket(true),{0,0,-1},gunScale):ClaireOutside::fitPistol(r,{},1);
     float dp=std::asin(std::clamp(outsideAim.y,-1.f,1.f))-std::asin(std::clamp(gun.bore.y,-1.f,1.f)),dy=std::atan2(outsideAim.x,outsideAim.z)-std::atan2(gun.bore.x,gun.bore.z);
     while(dy>kPi)dy-=2*kPi;while(dy<-kPi)dy+=2*kPi;
     pitch=std::clamp(pitch+dp,-1.2f,1.2f);yaw=std::clamp(yaw+dy,-1.f,1.f);m_claireOutside.compose(mesh,lower,lowerPhase,layer,pitch,yaw);}}
   const int key=lower*4096+(layer.clip+1)*64+(layer.mixClip+1)*2+(outsideAimed>0);
   // A pose being blended from stays where it stood while her facing turns.
   if(key!=m_outsideKey){if(m_outsideKey>=0){m_claireOutside.blendFromLast();m_outsideBlendStart=now;}else m_outsideYaw=bodyAngle;m_outsideKey=key;}
   {float turned=bodyAngle-m_outsideYaw;while(turned>kPi)turned-=2*kPi;while(turned<-kPi)turned+=2*kPi;m_claireOutside.turnBlendStart(turned,(mesh.minimum+mesh.maximum)*.5f);m_outsideYaw=bodyAngle;}
   m_claireOutside.publish(mesh,m_outsideBlendStart<0?1.f:std::clamp((now-m_outsideBlendStart)/.2f,0.f,1.f));
   m_outsideReport=ClaireOutside::Report{};m_outsideReport.drawn=true;m_outsideReport.blending=m_claireOutside.blending();m_outsideReport.weapon=held;m_outsideReport.lower=lower;m_outsideReport.layer=layer.clip;layerClip=layer.clip;
   if(held){
    const bool pistol=held>=2;const Point3 socket=pistol?Point3{0,-.022f,-.012f}:shotgunSocket(false);
    const auto r=m_claireOutside.hand(0);auto l=m_claireOutside.hand(1);
    const float metre=m_claireOutside.perMetre();
    // Prone, the long gun lies nearly flat along the line between her hands
    // (the crawl's hands rise and fall, the gun does not dig into the floor).
    auto lay=l;if(state.prone){Point3 d=l.grip-r.grip;d.y*=.15f;lay.grip=r.grip+d;}
    auto gun=pistol?ClaireOutside::fitPistol(r,socket,metre):ClaireOutside::fitLongGun(r,lay,socket,shotgunSocket(true),{0,0,-1},metre/std::max(.01f,m_weaponMesh.maximum.z-m_weaponMesh.minimum.z));
    // A reload or a stagger takes the left hand away: the shotgun then stays as
    // it last sat in the right.
    const bool bothHands=!game.reloading()&&layerClip!=ClaireClip::HitReaction&&!state.prone;
    if(!pistol&&!state.prone){if(bothHands)m_claireOutside.rememberInRightHand(r,gun);else m_claireOutside.gunFromRightHand(r,gun);}
    // The rifle clips space her hands for a longer gun: her left hand is drawn
    // back along the gun onto the pump's wood (z -2.85 to -1.65 of the model),
    // the arm bending to reach it. Both hands on the pistol, the left closes
    // round the grip's left side. Reloading, the left hand is the clip's own.
    {const Point3 d=l.grip-gun.origin;const float z=(d.x*gun.z.x+d.y*gun.z.y+d.z*gun.z.z)/gun.scale+socket.z;
     const bool support=bothHands&&(pistol?layerClip==ClaireClip::PistolAim||layerClip==ClaireClip::PistolShoot:true);
     if(support){const Point3 aim=pistol?socket+Point3{.034f,-.004f,.004f}:Point3{shotgunSocket(true).x,shotgunSocket(true).y,std::clamp(z,-2.85f,-1.65f)};
      m_claireOutside.reachLeft(mesh,ClaireOutside::place(gun,socket,aim));}
     // The shotgun's reload: her left hand goes down to the shells at her left
     // hip and up into the loading port under the receiver, once a shell.
     else if(!pistol&&game.reloading()&&layerClip!=ClaireClip::HitReaction){
      const float cycle=std::fmod(game.reloadProgress()*3.f,1.f),up=cycle<.35f?0.f:cycle<.75f?(cycle-.35f)/.4f:1.f,ease=up*up*(3-2*up);
      const Point3 hip=m_claireOutside.centroid(ClaireOutside::Pelvis,true)+Point3{.17f,-.02f,.08f}*metre,port=ClaireOutside::place(gun,socket,{0,.55f,.35f});
      m_claireOutside.reachLeft(mesh,hip+(port-hip)*ease);}}
    heldGun=gun;heldSocket=socket;
   }
   m_bodyClip=-1;m_bodyBlendStart=-1;
  }else{m_outsideKey=-1;
  if(clip!=m_bodyClip){if(m_bodyClip>=0){m_bodyFrom=mesh.triangles;m_bodyBlendStart=now;}m_bodyClip=clip;}
  if(vrBody&&m_claireOutside.prepare(mesh)){m_claireOutside.compose(mesh,clip,phase,ClaireOutside::Layer{},-m_vrSolve.lean,-m_vrSolve.twist);m_claireOutside.publish(mesh,1.f);}
  else mesh.poseCreature(clip,phase);
  const float blend=m_bodyBlendStart<0?1.f:std::clamp((now-m_bodyBlendStart)/.2f,0.f,1.f);
  if(blend<1&&m_bodyFrom.size()==mesh.triangles.size())for(size_t f=0;f<mesh.triangles.size();++f)for(int v=0;v<3;++v){auto&p=mesh.triangles[f].v[v].p;const auto&q=m_bodyFrom[f].v[v].p;p=q+(p-q)*blend;}
  else m_bodyBlendStart=-1;
  }
  // Stand her on the player's feet as tall as the game's other people (1.7 m,
  // an actor's authored size), a hand's width behind the eye.
  Point3 center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;
  // First person scales her so her eyes are the camera's (her head's centre
  // sits about 4 cm above the eye line): at 1.7 m they would be 16 cm above it.
  const float headFraction=body.headHeight;
  const float scale=(m_bodyOutside?1.7f:(Player::StandingEye+.04f)/headFraction)/std::max(.01f,range.y),angle=bodyAngle;
  // In first person her animated head sits just behind the eye, wherever the
  // clip carries it (the rifle stance leans, a kneel sits back on the heel),
  // so her legs fall under and behind the view instead of out in front of it.
  // From outside she stands on the player's position itself.
  Vec2 at=outside?state.pos:state.pos-forward*.14f;const float feet=state.z;
  if(!m_bodyOutside){Point3 head{};int count=0;for(size_t f=0;f<mesh.triangles.size()&&f<body.headFace.size();++f)if(body.headFace[f])for(const auto&v:mesh.triangles[f].v){head=head+v.p;++count;}
   if(count){head=(head*(1.f/count)-center)*scale;const Vec2 side{std::sin(angle),-std::cos(angle)};const Vec2 ahead=vrBody?Vec2{std::cos(angle),std::sin(angle)}:forward;at=(vrBody?Vec2{m_vrPose.head.x,m_vrPose.head.y}:state.pos)-ahead*(.10f+head.z)-side*head.x;}}
  // Her feet, on the floor, where they were a moment ago (Feet.h). In a headset she also bends her knees when the player does.
  float sunk=0;
  if(m_heldPose==nullptr&&!game.dead()&&state.grounded&&!state.prone&&!game.climbing()&&!game.swimming()){
   const Vec2 facing{std::cos(angle),std::sin(angle)};const Vec2 under=outside||m_bodyOutside?state.pos:(vrBody?Vec2{m_vrPose.head.x,m_vrPose.head.y}:state.pos)-facing*.12f;
   m_bodyFeet.step(game,body.character,under,feet,angle,range.y*scale,outside?m_outsideReport.lower:clip,phase,feetDt);
   const float duck=vrBody&&!state.crouched?std::clamp(Player::StandingEye-m_vrPose.eye-.75f*(1-std::cos(m_vrSolve.lean)),0.f,.45f):0.f;
   sunk=m_bodyFeet.apply(mesh,body.character,at,feet,angle,scale,center,range.y*.5f,duck);
  }else m_bodyFeet.clear();
  // Hung by the hips when there is no floor to hang from.
  float hang=0;if(offFloor&&outside&&ClaireOutside::offFloor(clip))hang=ClaireOutside::hipsAt(clip)-(m_claireOutside.centroid(ClaireOutside::Pelvis,true).y-mesh.minimum.y)*scale;
  Point3 receiver{at.x,at.y,feet+.85f};
  const bool keyLight=filmSource({at.x,at.y},feet,feet+1.6f);
  movingGeometry=true;objectLighting=true;objectNormalLighting=nullptr;
  auto bodyLights=exteriorLight(receiver,std::max(.2f,range.x*scale),std::max(.2f,range.z*scale),std::max(.2f,range.y*scale),kPi*.5f-angle,true);
  // Her FBX puts her left side on +X, so +X is her left (the creatures'
  // convention mirrors that; she must not be: her armband is on her right).
  // Mirroring back reverses the winding, so each face swaps two corners.
  // First person also leaves out anything within reach of the eye (a crouch
  // puts the eye inside her torso).
  const Point3 eye=vrBody?m_vrPose.head:Point3{m_view.pos.x,m_view.pos.y,m_view.z+m_view.eye};
  // What this frame of the body measured (ClaireOutside::Report; first person
  // fills only the body's own numbers): its lowest point, faces drawn, and the
  // way its head faces (the eyes, or the mask's front, from the head's middle).
  if(!outside){m_outsideReport=ClaireOutside::Report{};m_outsideReport.lower=clip;}
  m_drawnBodyFaces.clear();const bool castsHere=m_gpuFrame&&m_gpu->shadowsNear({at.x+roomShift.x,at.y+roomShift.y,feet+.8f},1);
  m_outsideReport.character=body.character;m_outsideReport.lowest=1e9f;Point3 eyeSum{},headSum{};int eyeCount=0,headCount=0;
  filmFaces.clear();if(keyLight)filmBegin(filmFrom,{at.x,at.y},feet,filmReach);
  for(size_t f=0;f<mesh.triangles.size();++f){auto face=mesh.triangles[f];
   for(auto&v:face.v){Point3 p=(v.p-center)*scale;float localY=p.z,height=p.y+range.y*scale*.5f+hang;
    v.p={at.x+localY*std::cos(angle)+p.x*std::sin(angle),at.y+localY*std::sin(angle)-p.x*std::cos(angle),feet+height+.01f};
    m_outsideReport.lowest=std::min(m_outsideReport.lowest,v.p.z);
    if(f<body.eyeFace.size()&&body.eyeFace[f]){eyeSum=eyeSum+v.p;++eyeCount;}
    if(f<body.headFace.size()&&body.headFace[f]){headSum=headSum+v.p;++headCount;}}
   std::swap(face.v[1],face.v[2]);
   bool nearEye=false;if(!m_bodyOutside)for(const auto&v:face.v){Point3 d=v.p-eye;nearEye=nearEye||(d.z>-.18f&&d.x*d.x+d.y*d.y<.25f*.25f)||(state.crouched&&d.z>-.12f);}
   // Third person pulled in against a wall: what is within reach of the lens is
   // left out, so the view sees past her shoulder instead of into her coat.
   if(m_bodyOutside&&!nearEye)for(const auto&v:face.v){Point3 d=v.p-eye;nearEye=nearEye||d.x*d.x+d.y*d.y+d.z*d.z<.42f*.42f;}
   // Crouched or prone, anything of hers up at the eye is left out; her whole
   // body, head included, still throws the one shadow.
   const bool hiddenHere=((body.faceHidden[f]||nearEye)&&!m_bodyOutside)||(m_bodyOutside&&nearEye);
   if(keyLight)filmFace(face);
   if(castsHere)m_gpu->castShadow(face,roomShift);
   if(hiddenHere)continue;
   if(m_collectBodyFaces)m_drawnBodyFaces.push_back({f,{face.v[0].p,face.v[1].p,face.v[2].p}});
   if(outside&&f<body.headFace.size()&&body.headFace[f])++m_outsideReport.headFaces;
   ++m_outsideReport.faces;
   // First-person legs are usually below the view. Keep their full pose,
   // shadow and diagnostics, but skip material lighting for triangles
   // the existing camera-space clip test will discard.
   if(!m_bodyOutside&&!m_vrRendering&&m_gpuFrame&&
      (bodyClip(cameraPoint(face.v[0].p,game))&bodyClip(cameraPoint(face.v[1].p,game))&
       bodyClip(cameraPoint(face.v[2].p,game))))continue;
   Point3 n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
   selectFaceLight(bodyLights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);
   tri(face.v[0],face.v[1],face.v[2],*body.faceTexture[f],.72f+.35f*std::fabs(n.z)/std::max(.001f,len));
  }
  filmEnd();
  if(eyeCount&&headCount){const Point3 d=eyeSum*(1.f/float(eyeCount))-headSum*(1.f/float(headCount));const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(l>1e-5f)m_outsideReport.headAhead=d*(1.f/l);}
  // From outside, the world gun is fitted to her hands as the skin has them
  // (ClaireOutside::fitLongGun, fitPistol): the shotgun's trigger socket in her
  // right fist and its pump in her left, the pistol in her right fist along
  // the forearm. The shotgun is a real 870's length (0.95 m), the pistol the
  // carriers' own. A torch, when she has one, rides the gun's right side.
  if(outside){
   auto world=[&](Point3 p){p=(p-center)*scale;return Point3{at.x+p.z*std::cos(angle)+p.x*std::sin(angle),at.y+p.z*std::sin(angle)-p.x*std::cos(angle),feet-sunk+p.y+range.y*scale*.5f+.01f};};
   auto&report=m_outsideReport;report.scale=scale;report.floorGap=(m_claireOutside.lowestPublished()-mesh.minimum.y)*scale+.01f;
   report.feet[0]=world(m_claireOutside.centroid(ClaireOutside::FootLeft));report.feet[1]=world(m_claireOutside.centroid(ClaireOutside::FootRight));
   const auto r=m_claireOutside.hand(0),l=m_claireOutside.hand(1);
   if(held){
    const bool pistol=held>=2;const Point3 socket=heldSocket;const auto&gun=heldGun;
    report.gripRight=world(r.grip);report.gripLeft=world(l.grip);
    // The support hand against the gun: the shotgun's pump (its wood spans
    // z -3.0 to -1.5 of the model, on the support socket's line) or, both hands
    // on the pistol, its grip.
    {const Point3 d=l.grip-gun.origin;const Point3 local{(d.x*gun.x.x+d.y*gun.x.y+d.z*gun.x.z)/gun.scale,(d.x*gun.y.x+d.y*gun.y.y+d.z*gun.y.z)/gun.scale,(d.x*gun.z.x+d.y*gun.z.y+d.z*gun.z.z)/gun.scale};
     const Point3 model=local+socket;
     if(pistol){const Point3 g=model-socket;report.handGap=std::sqrt(g.x*g.x+g.y*g.y+g.z*g.z)*gun.scale*scale;}
     else{const Point3 support=shotgunSocket(true);report.supportGap=std::hypot(model.x-support.x,model.y-support.y)*gun.scale*scale;report.supportAlong=model.z;}}
    if(outsideAimed>0){const float c=gun.bore.x*outsideAim.x+gun.bore.y*outsideAim.y+gun.bore.z*outsideAim.z;report.aimError=std::acos(std::clamp(c,-1.f,1.f))*180.f/kPi;}
    const bool rifleHeld=held==1&&game.equippedWeapon()==WeaponId::Sniper;   // the sniper rifle rides the shotgun hold, in the Remington's frame
    const auto&gunMesh=held==3?m_macMesh:pistol?m_handgunMesh:rifleHeld?m_sniperMesh:m_weaponMesh;const auto&gunTexture=held==3?m_macTexture:pistol?m_handgunTexture:rifleHeld?m_sniperTexture:m_weaponTexture;
    for(auto face:gunMesh.bindTriangles()){if(!pistol&&!rifleHeld&&face.part==3)continue;
     for(auto&v:face.v)v.p=world(ClaireOutside::place(gun,socket,v.p));
     std::swap(face.v[1],face.v[2]);
     {bool near=false;for(const auto&v:face.v){Point3 d=v.p-eye;near=near||d.x*d.x+d.y*d.y+d.z*d.z<.42f*.42f;}if(near)continue;}   // as her body, past the lens
     Point3 n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
     selectFaceLight(bodyLights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);
     tri(face.v[0],face.v[1],face.v[2],gunTexture,.75f+.3f*std::fabs(n.z)/std::max(.001f,len));}
    if(held==2&&game.suppressed()){const auto& can=m_facilityMeshes[model::item_suppressor];const auto middle=(can.minimum+can.maximum)*.5f;
     for(auto face:can.triangles){for(auto& v:face.v){const Point3 q=v.p-middle;v.p=world(ClaireOutside::place(gun,socket,kPistolMuzzle+Point3{-q.z,q.y,q.x+.068f}));}
      std::swap(face.v[1],face.v[2]);tri(face.v[0],face.v[1],face.v[2],facilityTexture(model::item_suppressor,face.part),.85f);}}
    if(game.hasFlashlight()){
     // The torch: a short dark tube on the gun's right, its lens toward the muzzle.
     const Point3 bore=gun.bore,side=gun.x*(pistol?-1.f:1.f),top=gun.y;const float radius=pistol?.014f:.018f,length=pistol?.09f:.13f;
     const Point3 base=pistol?ClaireOutside::place(gun,socket,{0,.006f,.06f})+top*(-.012f/std::max(.001f,scale)):ClaireOutside::place(gun,socket,shotgunSocket(true))+side*(.035f/std::max(.001f,scale))+top*(.01f/std::max(.001f,scale));
     const float r=radius/std::max(.001f,scale),len=length/std::max(.001f,scale);
     for(int k=0;k<8;++k){const float a0=k*kPi/4,a1=(k+1)*kPi/4;
      const Point3 o0=side*std::cos(a0)*r+top*std::sin(a0)*r,o1=side*std::cos(a1)*r+top*std::sin(a1)*r;
      MeshVertex q[4]={{world(base+o0),0,0},{world(base+o1),1,0},{world(base+o1+bore*len),1,1},{world(base+o0+bore*len),0,1}};
      tri(q[0],q[2],q[1],m_panelMetal,.6f);tri(q[0],q[3],q[2],m_panelMetal,.6f);
      MeshVertex lens[3]={{world(base+bore*len),.5f,.5f},{world(base+o0+bore*len),0,0},{world(base+o1+bore*len),1,0}};tri(lens[0],lens[1],lens[2],m_panelMetal,game.flashlightOn()?2.2f:.5f);}}
   }
  }
  else if(m_bodyOutside&&!game.dead()&&game.equippedWeapon()!=WeaponId::Fists){
   auto world=[&](Point3 p){p=(p-center)*scale;return Point3{at.x+p.z*std::cos(angle)+p.x*std::sin(angle),at.y+p.z*std::sin(angle)-p.x*std::cos(angle),feet+p.y+range.y*scale*.5f+.01f};};
   const Point3 grip=world(mesh.poseAnchor(0)),support=world(mesh.poseAnchor(1));
   auto unit=[](Point3 v){float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-5f?v*(1/l):Point3{1,0,0};};
   Point3 gunForward=unit(support-grip);if(std::sqrt((support-grip).x*(support-grip).x+(support-grip).y*(support-grip).y)<.08f)gunForward={std::cos(angle),std::sin(angle),0};
   const Point3 gunRight=unit({gunForward.y,-gunForward.x,0}),gunUp=unit(cross3(gunRight,gunForward));
   const bool handgun=sidearm(game.equippedWeapon()),mac=game.equippedWeapon()==WeaponId::MachinePistol,rifle=game.equippedWeapon()==WeaponId::Sniper;const auto&gunMesh=mac?m_macMesh:handgun?m_handgunMesh:rifle?m_sniperMesh:m_weaponMesh;const auto&gunTexture=mac?m_macTexture:handgun?m_handgunTexture:rifle?m_sniperTexture:m_weaponTexture;
   const float gunScale=handgun?1.f:.75f/(m_weaponMesh.maximum.z-m_weaponMesh.minimum.z);
   for(auto face:gunMesh.bindTriangles()){if(!handgun&&face.part==3)continue;
    for(auto&v:face.v){auto p=v.p;if(handgun)v.p=grip+(gunRight*p.x+gunUp*p.y+gunForward*p.z)*gunScale;else{p=(p-Point3{.02f,.70f,1.10f})*gunScale;v.p=grip+gunRight*p.x+gunUp*p.y-gunForward*p.z;}}
    {bool near=false;for(const auto&v:face.v){Point3 d=v.p-eye;near=near||d.x*d.x+d.y*d.y+d.z*d.z<.42f*.42f;}if(near)continue;}   // as her body, past the lens
    Point3 n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
    selectFaceLight(bodyLights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);
    tri(face.v[0],face.v[1],face.v[2],gunTexture,.75f+.3f*std::fabs(n.z)/std::max(.001f,len));}
   if(game.suppressed()){const auto& can=m_facilityMeshes[model::item_suppressor];const auto middle=(can.minimum+can.maximum)*.5f;
    for(auto face:can.triangles){for(auto& v:face.v){const Point3 q=v.p-middle,p=kPistolMuzzle+Point3{-q.z,q.y,q.x+.068f};v.p=grip+(gunRight*p.x+gunUp*p.y+gunForward*p.z)*gunScale;}
     tri(face.v[0],face.v[1],face.v[2],facilityTexture(model::item_suppressor,face.part),.85f);}}
  }
  objectLighting=false;objectNormalLighting=nullptr;movingGeometry=false;
 }
 tracePhase("fx");
 // The other players in a match (RemotePlayers.cpp), lit by the world's light as her body is.
 if(level==game.level()&&!m_staticGeometryBuild&&!game.titleScreen()&&!game.remotePlayers().empty()){
  ExteriorLight remoteLights{};movingGeometry=true;objectLighting=true;objectNormalLighting=nullptr;
  const RemoteDrawHooks hooks{[&](MeshVertex a,MeshVertex b,MeshVertex c,const Texture& t,float light){tri(a,b,c,t,light);},
   [&](Point3 centre,float width,float depth,float height,float yaw){remoteLights=exteriorLight(centre,width,depth,height,yaw,true);},
   [&](Point3 normal,Point3 outward){selectFaceLight(remoteLights,normal,outward);}};
  drawRemotePlayers(game,hooks);
  objectLighting=false;objectNormalLighting=nullptr;movingGeometry=false;}
 // Recognizable authored supplies, with their original UVs and world depth.
 tracePhase("creatures");
 // One of the goods set down somewhere. A full bottle is drawn as the bottles are, full: it was an empty with a price on it.
 auto good=[&](int look,Point3 at,float yaw){const auto& mesh=m_facilityMeshes[size_t(look)];const auto size=mesh.maximum-mesh.minimum;
  if(!liquid::vessel(look)){movingGeometry=true;facility(look,at.x,at.y,at.z,size.x,size.z,size.y,yaw);movingGeometry=false;return;}
  Clutter bottle;bottle.kind=7;bottle.model=look;bottle.dims={size.x,size.z,size.y};bottle.pos={at.x,at.y};bottle.z=at.z;bottle.yaw=yaw;bottle.sleeping=true;Game::fillLiquid(bottle,liquid::Kind::Oil,.9f);drawClutter(bottle);};
 // What the company store has out (Store.cpp), one of each, the right way round for whoever is buying.
 if(const auto* map=w.mapData();map&&!m_staticGeometryBuild)for(const auto& s:map->stations)if(s.kind==Station::Kind::Store&&s.look==-2&&(!s.when||game.state(s.when)))if(const auto* item=game.itemText(s.sells);item&&item->look>=0)
  good(item->look,{s.position.x,s.position.y,w.floorHeight(s.position.x,s.position.y)+s.z},s.yaw);
 for(auto&p:game.chunkPickups(level))if(p.active){
  const float base=p.z>-999?p.z:w.floorHeight(p.pos.x,p.pos.y);
  if(p.kind==Pickup::Kind::Health)prop(m_medkitMesh,m_medkitTexture,p.pos.x,p.pos.y,.4f,-.3f,.65f,base);
  else if(p.kind==Pickup::Kind::Good){if(const auto* item=game.itemText(p.item);item&&item->look>=0)good(item->look,{p.pos.x,p.pos.y,base},p.pos.x*7+p.pos.y*3);}   // stood down any old way, by whoever had it last
  else if(p.kind==Pickup::Kind::HandgunAmmo)prop(m_nineMesh,m_nineTexture,p.pos.x,p.pos.y,.12f,-.3f,.34f,base);
  else if(p.kind==Pickup::Kind::MacAmmo)prop(m_macAmmoMesh,m_macAmmoTexture,p.pos.x,p.pos.y,.11f,-.3f,.24f,base);
  else if(p.kind==Pickup::Kind::Medkit)prop(m_facilityMeshes[size_t(model::med_first_aid_kit)],facilityTexture(model::med_first_aid_kit,0),p.pos.x,p.pos.y,.09f,-.3f,.42f,base);
  else if(p.kind==Pickup::Kind::SniperAmmo)prop(m_rifleAmmoMesh,m_rifleAmmoTexture,p.pos.x,p.pos.y,.09f,.5f,.3f,base);
  else if(p.kind==Pickup::Kind::MachinePistol){
   // The MAC-11 itself lying on its left side (its +x, the left, down), the muzzle along a fixed turn, magazine in.
   perf::Scope propProfile(perf::Prop);const float yaw=-.6f+.37f*float(int(p.pos.x*7+p.pos.y*13)%5);Point3 receiver{p.pos.x,p.pos.y,base+.03f};
   if(!sphereVisible(receiver,.3f)||hidden({p.pos.x-.2f,p.pos.y-.2f,base},{p.pos.x+.2f,p.pos.y+.2f,base+.06f}))continue;
   const Point3 forward{std::cos(yaw),std::sin(yaw),0},across{-std::sin(yaw),std::cos(yaw),0};
   objectLighting=true;auto lights=exteriorLight(receiver,.25f,.25f,.06f,yaw,m_macTexture.glossStrength>0);
   for(auto face:m_macMesh.triangles){for(auto&v:face.v){auto q=v.p;v.p=Point3{p.pos.x,p.pos.y,base}+forward*q.z+across*q.y+Point3{0,0,m_macMesh.maximum.x-q.x+.003f};}
    auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);float light=.72f+.3f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z));tri(face.v[0],face.v[1],face.v[2],m_macTexture,light);}
   objectLighting=false;objectNormalLighting=nullptr;}
  else if(p.kind==Pickup::Kind::Handgun||p.kind==Pickup::Kind::Shotgun||p.kind==Pickup::Kind::Sniper){
   // The pistol or the shotgun lying on its left side (its +x, the left, down), the barrel along a fixed turn, scaled to its own length.
   const bool rifle=p.kind==Pickup::Kind::Sniper,shotgun=p.kind==Pickup::Kind::Shotgun||rifle;Mesh& gun=rifle?m_sniperMesh:shotgun?m_weaponMesh:m_handgunMesh;const Texture& skin=rifle?m_sniperTexture:shotgun?m_weaponTexture:m_handgunTexture;
   const Point3 span=gun.maximum-gun.minimum,centre=(gun.minimum+gun.maximum)*.5f;const float scale=(shotgun?.95f:.2f)/std::max({span.x,span.y,span.z,.001f});
   perf::Scope propProfile(perf::Prop);const float yaw=-.6f+.37f*float(int(p.pos.x*7+p.pos.y*13)%5);Point3 receiver{p.pos.x,p.pos.y,base+.03f};
   if(!sphereVisible(receiver,shotgun?.7f:.3f)||hidden({p.pos.x-.5f,p.pos.y-.5f,base},{p.pos.x+.5f,p.pos.y+.5f,base+.1f}))continue;
   const Point3 forward{std::cos(yaw),std::sin(yaw),0},across{-std::sin(yaw),std::cos(yaw),0};
   objectLighting=true;auto lights=exteriorLight(receiver,shotgun?.9f:.25f,.25f,.06f,yaw,skin.glossStrength>0);
   for(auto face:gun.triangles){if(shotgun&&!rifle&&face.part==3)continue;   // (the Remington's spent shell is part 3)
    for(auto&v:face.v){auto q=v.p;v.p=Point3{p.pos.x,p.pos.y,base}+forward*((q.z-centre.z)*scale)+across*((q.y-centre.y)*scale)+Point3{0,0,(gun.maximum.x-q.x)*scale+.003f};}
    auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);float light=.72f+.3f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z));tri(face.v[0],face.v[1],face.v[2],skin,light);}
   objectLighting=false;objectNormalLighting=nullptr;}
  else prop(m_shellsMesh,m_shellsTexture,p.pos.x,p.pos.y,.36f,-.3f,.48f,base);
 }
 // Spent cases (Game::casings, the active chunk's): the shotgun's shell is the
 // Remington's own (part 3), the pistols' brass the pack's 9 mm case, the sniper's a .308 (the pack's 5.56 drawn out), each turned
 // by its tumble; drawn each frame, never into the static cache.
 if(level==game.level()&&!m_staticGeometryBuild&&!game.casings().empty()){
  // The shell part's middle, its longest extent as its axis, and the scale to 65 mm; once.
  static struct {Point3 centre{};int axis=2;float scale=1;bool ready=false;} shell;
  if(!shell.ready){Point3 lo{1e9f,1e9f,1e9f},hi{-1e9f,-1e9f,-1e9f};for(const auto&t:m_weaponMesh.triangles)if(t.part==3)for(const auto&v:t.v){lo={std::min(lo.x,v.p.x),std::min(lo.y,v.p.y),std::min(lo.z,v.p.z)};hi={std::max(hi.x,v.p.x),std::max(hi.y,v.p.y),std::max(hi.z,v.p.z)};}
   const Point3 r=hi-lo;shell.centre=(lo+hi)*.5f;shell.axis=r.x>r.y&&r.x>r.z?0:r.y>r.z?1:2;shell.scale=.065f/std::max(1e-4f,std::max({r.x,r.y,r.z}));shell.ready=true;}
  movingGeometry=true;objectLighting=true;
  for(const auto&c:game.casings()){
   if(!sphereVisible(c.position,.06f))continue;
   perf::Scope propProfile(perf::Prop);
   // The case's axis (yaw round, pitch from upright) and its roll about it.
   const float sy=std::sin(c.yaw),cy=std::cos(c.yaw),sp=std::sin(c.pitch),cp=std::cos(c.pitch);
   const Point3 axis{cy*sp,sy*sp,cp},b0{-sy,cy,0},c0=cross3(axis,b0);const float cr=std::cos(c.roll),sr=std::sin(c.roll);
   const Point3 b=b0*cr+c0*sr,d=c0*cr-b0*sr;
   auto lights=exteriorLight(c.position,.05f,.05f,.03f,c.yaw,true);
   auto place=[&](Point3 q){return c.position+b*q.x+d*q.y+axis*q.z;};
   if(c.kind==0){for(auto face:m_weaponMesh.triangles){if(face.part!=3)continue;
     for(auto&v:face.v){Point3 q=(v.p-shell.centre)*shell.scale;q=shell.axis==0?Point3{q.y,q.z,q.x}:shell.axis==1?Point3{q.z,q.x,q.y}:q;v.p=place(q);}
     auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-c.position);tri(face.v[0],face.v[1],face.v[2],m_weaponTexture,.8f);}}
   else{const bool rifle=c.kind==3;const float k=c.kind==2?.9f:1.f;for(auto face:(rifle?m_rifleCaseMesh:m_brassMesh).triangles){for(auto&v:face.v)v.p=place(v.p*k);
     auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-c.position);tri(face.v[0],face.v[1],face.v[2],m_brassTexture,.95f);}}
  }
  objectLighting=false;objectNormalLighting=nullptr;movingGeometry=false;
 }
 // A downed carrier's pistol where it fell: the actor's own m_handgunMesh,
 // in metres, lying on its left side (the model's +x is the gun's left, so
 // it points down) with the barrel along its yaw, magazine in.
 for(const auto&gun:game.droppedSidearms())if(gun.level==level){
  perf::Scope propProfile(perf::Prop);Point3 receiver{gun.position.x,gun.position.y,gun.position.z+.03f};
  if(!sphereVisible(receiver,.25f)||hidden({gun.position.x-.2f,gun.position.y-.2f,gun.position.z},{gun.position.x+.2f,gun.position.y+.2f,gun.position.z+.05f}))continue;
  const Point3 forward{std::cos(gun.yaw),std::sin(gun.yaw),0},across{-std::sin(gun.yaw),std::cos(gun.yaw),0};
  objectLighting=true;auto lights=exteriorLight(receiver,.2f,.2f,.05f,gun.yaw,m_handgunTexture.glossStrength>0);
  for(auto face:m_handgunMesh.triangles){for(auto&v:face.v){auto p=v.p;v.p=receiver+forward*p.z+across*p.y+Point3{0,0,m_handgunMesh.maximum.x-p.x-.03f+.004f};}
   auto n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);selectFaceLight(lights,n,(face.v[0].p+face.v[1].p+face.v[2].p)*(1.f/3.f)-receiver);float light=.72f+.3f*std::fabs(n.z)/std::max(.001f,std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z));tri(face.v[0],face.v[1],face.v[2],m_handgunTexture,light);}
  objectLighting=false;objectNormalLighting=nullptr;
 }
 // Water mesh uses the same authored basins as floor collision and buoyancy.
 tracePhase("pickups");
 if(!w.waterVolumes().empty()){
  // Films of water on the floor: the water's own surface, cut to the one outline they share (Wetness.h shapeFilms).
  // Rows of whole cells are drawn as one strip each; a cell the waterline crosses is cut along it.
  {static std::map<std::uint64_t,std::vector<FilmShape>> shaped;
   std::uint64_t key=1469598103934665603ull;auto mix=[&](float v){key=(key^std::uint64_t(std::uint32_t(std::lround(v*1000.f))))*1099511628211ull;};
   mix(float(w.level()));mix(float(w.structures().size()));for(const auto& v:w.waterVolumes()){mix(v.x1);mix(v.y1);mix(v.x2);mix(v.y2);mix(v.bed);mix(v.surface);}
   for(const auto& b:w.structures()){mix(b.x1);mix(b.y1);mix(b.x2);mix(b.y2);mix(b.top);}
   auto found=shaped.find(key);if(found==shaped.end()){if(shaped.size()>=64)shaped.clear();found=shaped.emplace(key,shapeFilms(w)).first;}
   const float now=game.elapsed(),floorZ=w.layers().front().elevation;const Point3 up{0,0,1};
   for(const auto& film:found->second){
    constexpr float C=FilmShape::Cell;const float z=film.surface+.004f;
    // The map's murk darkens and greys it, as it does a pool.
    const auto&sheet=film.murk>0?m_murkWater:m_water;const float shade=1.05f*(1-.55f*film.murk);
    auto pooled=[&](float x,float y){for(const auto& o:w.waterVolumes())if(!waterFilm(o,floorZ)&&std::fabs(o.surface-film.surface)<.03f&&x>o.x1&&x<o.x2&&y>o.y1&&y<o.y2)return true;return false;};
    auto piece=[&](const Point3* p,int n){
     if(n<3)return;Point3 mid{};for(int k=0;k<n;++k)mid=mid+p[k]*(1.f/float(n));
     std::array<MeshVertex,8> v;for(int k=0;k<n;++k)v[size_t(k)]={cameraPoint(p[k],game),p[k].x*.45f+now*.014f,-p[k].y*.45f-now*.008f,illumination(p[k],up)+probeSheen(p[k],up,sheet)};
     NormalLighting cell=normalLightingAt(mid);cell.surfaceNormal=cameraPoint(mid+up,game)-cameraPoint(mid,game);
     for(int k=1;k+1<n;++k)triangle3D(v[0],v[size_t(k)],v[size_t(k+1)],sheet,shade,&cell);};
    auto value=[&](int i,int j){return film.inside[size_t(j*film.width+i)];};
    auto place=[&](float i,float j){return Point3{film.x0+(i+.5f)*C,film.y0+(j+.5f)*C,z};};
    for(int j=0;j+1<film.height;++j){
     int run=-1;auto flush=[&](int end){if(run<0)return;const Point3 q[4]={place(float(run),float(j)),place(float(end),float(j)),place(float(end),float(j+1)),place(float(run),float(j+1))};piece(q,4);run=-1;};
     for(int i=0;i+1<film.width;++i){
      const float s[4]={value(i,j),value(i+1,j),value(i+1,j+1),value(i,j+1)};const int wetCorners=int(s[0]>0)+int(s[1]>0)+int(s[2]>0)+int(s[3]>0);
      if(!wetCorners){flush(i);continue;}
      const Point3 centre=place(i+.5f,j+.5f);
      if(pooled(centre.x,centre.y)||hidden({centre.x-C,centre.y-C,z-.01f},{centre.x+C,centre.y+C,z+.01f})){flush(i);continue;}
      if(wetCorners==4){if(run<0)run=i;if(i+1-run>=6)flush(i+1);continue;}   // short strips keep the vertex light even
      flush(i);
      const Point3 corner[4]={place(float(i),float(j)),place(float(i+1),float(j)),place(float(i+1),float(j+1)),place(float(i),float(j+1))};
      Point3 cut[8];int n=0;
      for(int k=0;k<4;++k){const int m=(k+1)&3;if(s[k]>0)cut[n++]=corner[k];if((s[k]>0)!=(s[m]>0)){const float t=s[k]/(s[k]-s[m]);cut[n++]=corner[k]+(corner[m]-corner[k])*t;}}
      piece(cut,n);}
     flush(film.width-1);}}}
  if(!w.hasTerrain())drawBasins();
 }
 // Light shafts (STRUCT material 53): god rays, drawn every frame after the room as soft light cards laid
 // over lightShaftShape (from the opening's outline to where the floor or a surface catches the light).
 // Two families: layers across the opening's width at six heights, and sheets down its height at five
 // places across, so one family is broadside to the eye when the other turns edge-on and fades. Added to
 // what lies behind them, hidden by what stands in front (the depth test), melting into the floor and the
 // walls they meet (the soft fade, over ShaftSoft metres), never casting a shadow; and where they land, a
 // soft warm patch on the floor: the opening's shape cast on it.
 if(!m_staticGeometryBuild){
  // Live knobs (lab/tune.txt): each layer's and sheet's strength, the floor patch's, and the soft fade's depth.
  const float ShaftSoft=tune("shaft.soft",.35f),layerOpacity=tune("shaft.layer",.3f),sheetOpacity=tune("shaft.sheet",.28f),poolOpacity=tune("shaft.pool",.35f);
  static const Texture ray=[]{const int n=32,m=64;Texture t{n,m,std::vector<std::uint32_t>(size_t(n*m))};t.additive=true;t.soft=true;
   for(int y=0;y<m;++y)for(int x=0;x<n;++x){const float u=(float(x)+.5f)/float(n),v=(float(y)+.5f)/float(m);
    // Along the ray (v: 0 at the opening, 1 where it lands): in out of nothing just past the opening,
    // strongest near it, dimming as it goes and softening into the floor (the soft fade does the rest).
    auto smooth=[](float a,float b,float x){x=std::clamp((x-a)/(b-a),0.f,1.f);return x*x*(3-2*x);};
    const float along=smooth(0.f,.07f,v)*(1.f-.35f*v)*(1.f-.5f*smooth(.72f,1.f,v));
    // Faint streaks across it (u wraps: a metre is about eleven texels' worth of repeats).
    const float streak=.72f+.28f*std::sin(u*2*kPi*3+std::sin(v*7.f)*1.3f);
    const float a=std::clamp(along*streak,0.f,1.f);
    t.pixels[size_t(y*n+x)]=(unsigned(a*255.f+.5f)<<24)|tuneColour("shaft.colour",0xffb464);}
   return t;}();
  static const Texture pool=[]{const int n=16;Texture t{n,n,std::vector<std::uint32_t>(size_t(n*n))};t.additive=true;t.soft=true;
   for(int y=0;y<n;++y)for(int x=0;x<n;++x){const float k=.85f+.15f*std::sin(float(x)*1.7f+std::sin(float(y)*1.3f)*2.f);
    t.pixels[size_t(y*n+x)]=(unsigned(k*255.f+.5f)<<24)|tuneColour("shaft.pool.colour",0xffbc78);}
   return t;}();
  const bool wasObjectLighting=objectLighting;const float wasObjectLight=objectLight;const auto* wasObjectNormal=objectNormalLighting;
  objectLighting=true;objectLight=1;objectNormalLighting=nullptr;
  // A card from four corners (their light: each corner's fade). The CPU fades it edge-on here, card by card;
  // scene.frag does it pixel by pixel.
  auto card=[&](MeshVertex a,MeshVertex b,MeshVertex c,MeshVertex d,const Texture& t,CardLook look){
   if(a.light+b.light+c.light+d.light<.004f)return;
   if(!m_gpuFrame&&look.grazing>0){const Point3 n=cross3(b.p-a.p,d.p-a.p),to=eye-(a.p+b.p+c.p+d.p)*.25f;const float nl=std::sqrt(goreDot(n,n)),tl=std::sqrt(goreDot(to,to));
    if(nl>1e-9f&&tl>1e-6f){const float x=std::clamp((std::fabs(goreDot(n,to))/(nl*tl)-.08f)/.42f,0.f,1.f);look.opacity*=x*x*(3-2*x);}}
   if(look.opacity<.002f)return;
   m_card=look;tri(a,b,c,t,1.f);tri(a,c,d,t,1.f);m_card={};};
  for(size_t index=0;index<w.structures().size();++index){const auto& s=w.structures()[index];
   if(s.material!=LightShaftMaterial||s.x2<=s.x1||s.y2<=s.y1||s.top<=s.bottom)continue;
   const Point3 lo{s.x1,s.y1,s.bottom},hi{s.x2,s.y2,s.top},half=(hi-lo)*.5f;
   if(!sphereVisible(lo+half,std::sqrt(goreDot(half,half)))||hidden(lo,hi))continue;
   const auto& shape=lightShaftShape(w,index);const int C=shape.columns,R=shape.rows;
   auto at=[&](int i,int j){return size_t(j*C+i);};
   auto corner=[&](size_t k,bool landing,float u){return MeshVertex{landing?shape.to[k]:shape.from[k],u,landing?1.f:0.f,shape.fade[k]};};
   for(int layer=0;layer<6;++layer){const int j=std::clamp(int(std::lround((float(layer)+.5f)/6.f*float(R-1))),1,R-1);
    for(int i=0;i+1<C;++i)card(corner(at(i,j),false,float(i)*.09f),corner(at(i+1,j),false,float(i+1)*.09f),corner(at(i+1,j),true,float(i+1)*.09f),corner(at(i,j),true,float(i)*.09f),ray,{layerOpacity,ShaftSoft,0,0,1});}
   for(int sheet=0;sheet<5;++sheet){const int i=std::clamp(int(std::lround((float(sheet)+.5f)/5.f*float(C-1))),0,C-1);
    for(int j=0;j+1<R;++j)card(corner(at(i,j),false,float(j)*.09f),corner(at(i,j+1),false,float(j+1)*.09f),corner(at(i,j+1),true,float(j+1)*.09f),corner(at(i,j),true,float(j)*.09f),ray,{sheetOpacity,ShaftSoft,0,0,1});}
   for(int j=0;j+1<R;++j)for(int i=0;i+1<C;++i){const size_t k[4]={at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1)};
    bool lands=true;float low=1e9f,high=-1e9f;for(size_t q:k){lands&=shape.lands[q]!=0;low=std::min(low,shape.to[q].z);high=std::max(high,shape.to[q].z);}
    if(!lands||high-low>.05f)continue;
    auto spot=[&](size_t q){Point3 p=shape.to[q];p.z+=.015f;return MeshVertex{p,p.x*.5f,p.y*.5f,shape.fade[q]};};
    card(spot(k[0]),spot(k[1]),spot(k[2]),spot(k[3]),pool,{poolOpacity,0,0,0,0});}
  }
  objectLighting=wasObjectLighting;objectLight=wasObjectLight;objectNormalLighting=wasObjectNormal;
 }
 // The air's own stuff: smoke, steam, dust, debris, drips, fire and gas (Particles.cpp). Last, so on the
 // CPU path every blended card lies over the room it hangs in. Lit at its corners as moving geometry
 // (from in front and from behind, so it glows in a lamp's shaft); out of view or behind an occluder
 // is asked once a source.
 if(!m_staticGeometryBuild){
  Particles::View airView;airView.eye=eye;airView.forward=flashForward;airView.pixel=1.f/projection.focal(float(m_width));airView.level=level;airView.now=game.elapsed();
  const bool moving=movingGeometry;movingGeometry=true;
  Particles::draw(particleMemory(),game,airView,
   [&](const MeshVertex*q,const Texture&t,float light,const CardLook&look){objectLighting=true;objectLight=1;objectNormalLighting=nullptr;m_card=look;tri(q[0],q[1],q[2],t,light);tri(q[0],q[2],q[3],t,light);m_card={};objectLighting=false;},
   // Asked as a fixed surface would be (the chunk's lighting cache keeps it, lamps' switching and flicker
   // and the flashlight and muzzle flash still added fresh), facing the nearest axis toward the eye, so a
   // patch of air is worked out once rather than every frame.
   [&](Point3 p,Point3 n){const float ax=std::fabs(n.x),ay=std::fabs(n.y),az=std::fabs(n.z);const Point3 axis=ax>=ay&&ax>=az?Point3{n.x<0?-1.f:1.f,0,0}:ay>=az?Point3{0,n.y<0?-1.f:1.f,0}:Point3{0,0,n.z<0?-1.f:1.f};
    const bool was=movingGeometry;movingGeometry=false;const float l=illumination(p,axis);movingGeometry=was;return l;},
   [&](Point3 lo,Point3 hi){const Point3 half=(hi-lo)*.5f;return sphereVisible(lo+half,std::sqrt(half.x*half.x+half.y*half.y+half.z*half.z))&&!hidden(lo,hi);});
  movingGeometry=moving;}
 // A single camera-facing tapered sheet gives each lamp a readable shaft.
 // Multiple crossed sheets overlap into distracting round bright patches.
 if(!m_gpuFrame&&!w.outdoors()){
  static const Texture dust=[](){Texture t{32,32,std::vector<std::uint32_t>(32*32)};t.additive=true;t.clampEdges=true;
   for(int y=0;y<32;++y)for(int x=0;x<32;++x){float u=(x+.5f)/32.f,v=(y+.5f)/32.f,r=std::fabs(u-.5f)*2.f;float feather=std::pow(std::max(0.f,1.f-r),2.f),end=std::min(1.f,std::min(v,1.f-v)*12.f);unsigned a=unsigned(std::clamp(feather*end*.06f,0.f,1.f)*255.f);t.pixels[size_t(y*32+x)]=(a<<24)|0x00d6b884u;}return t;}();
  int beams=0;for(const auto&beamLight:w.lights()){
   if(beamLight.mount==WorldLightMount::Wall||beamLight.intensity<=0||lampPower(size_t(&beamLight-w.lights().data()))<=.05f)continue;
   float dx=beamLight.position.x-player.pos.x,dy=beamLight.position.y-player.pos.y;if(dx*dx+dy*dy>144.f)continue;
   float x=beamLight.position.x,y=beamLight.position.y,bottom=w.floorHeight(x,y)+.08f,top=std::min(beamLight.z,w.clearanceAbove(x,y,bottom)-.04f);
   if(top-bottom<1.f||top-bottom>10.f||!sphereVisible({x,y,(bottom+top)*.5f},top-bottom))continue;
   float inv=1.f/std::sqrt(std::max(.0001f,dx*dx+dy*dy)),ux=-dy*inv,uy=dx*inv,wide=.72f,fixtureHalfWidth=.42f;
   quad({x-ux*wide,y-uy*wide,bottom},{x+ux*wide,y+uy*wide,bottom},{x+ux*fixtureHalfWidth,y+uy*fixtureHalfWidth,top},{x-ux*fixtureHalfWidth,y-uy*fixtureHalfWidth,top},dust,1.6f*lampPower(size_t(&beamLight-w.lights().data())));
   if(++beams==6)break;
  }
 }
}
Point3 SoftwareRenderer::vrPistolPoint(Point3 p,bool handFrame){
 // The model is in metres with its grip at the origin, +z the muzzle and +x
 // the gun's left: turned about up, the barrel runs down the frame's -z and
 // the grip sits through the fist (the controller frame keeps older offsets).
 return handFrame?Point3{-p.x,p.y,-p.z}:Point3{-p.x,p.y-.04f,-p.z+.06f};
}
// The arm rig (resource 111: x her left, y up, z ahead, right-handed like SteamVR's tracking space) laid on the
// avatar: its shoulders' middle on the solve's, scaled so its arm (shoulder to wrist) is AvatarArmReach. The
// solve's game-space hand frames go into the rig through AvatarSolve::rig (game space is a mirror of the
// rig's, so the map is a reflection and the frames arrive as proper rotations: testAvatar checks the chain).
SoftwareRenderer::VrRig SoftwareRenderer::poseVrArms(Mesh& arms,const AvatarSolve& s){
 VrRig rig;
 auto at=[&](const char* bone){return arms.bonePosition(bone);};
 auto len=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
 // The shoulders do not move with the arms' IK: read them (and the bones' lengths) from any pose of the rig.
 Point3 sr=at("upper_arm.R"),sl=at("upper_arm.L");
 if(len(sr-sl)<1e-4f){Mesh::ArmHold hold;arms.poseTracked({-.2f,1.2f,.3f},{.2f,1.2f,.3f},hold,{});sr=at("upper_arm.R");sl=at("upper_arm.L");}
 const float arm=len(at("forearm.R")-sr)+len(at("hand.R")-at("forearm.R"));
 rig.mid=(sr+sl)*.5f;rig.scale=arm>1e-4f?AvatarArmReach/arm:1.f;
 auto toRig=[&](Point3 w){return rig.mid+s.rig(w-s.shoulders)*(1.f/rig.scale);};
 Mesh::ArmHold hold;hold.forward={s.rig(s.forward[1]),s.rig(s.forward[0])};hold.palm={s.rig(s.palm[1]),s.rig(s.palm[0])};
 // Elbows out to her sides, down and a little back, as arms hang and reach; the forearm takes half the
 // wrist's roll, as the radius does, so a turned hand does not wring the wrist.
 hold.elbow={Point3{-1,-1.2f,-.4f},Point3{1,-1.2f,-.4f}};hold.forearmRoll=.5f;
 arms.poseTracked(toRig(s.wrist[1]),toRig(s.wrist[0]),hold,{s.curls[1],s.curls[0]});
 return rig;
}
void SoftwareRenderer::drawTrackedHands(const Game&game){
 const auto*armTextures=playerBody(game.settings().character).armTextures;   // her arms, or the Limitator's sleeves and gloves on them
 auto*runtime=VrRuntime::active();const auto origin=game.chunkOffset(game.level());const auto&hands=runtime->hands();
 auto local=[&](Point3 w){w.x-=origin.x;w.y-=origin.y;return w;};
 auto unit=[](Point3 v){const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-6f?v*(1/l):Point3{};};
 auto draw=[&](const MeshTriangle&face,const Texture&texture,const VrHand&hand){
  MeshVertex vertices[3];for(int i=0;i<3;++i){vertices[i]=face.v[i];auto p=face.v[i].p;auto world=hand.position+hand.basis[0]*p.x+hand.basis[1]*p.y+hand.basis[2]*p.z;vertices[i].p=cameraPoint(world,game);}
  triangle3D(vertices[0],vertices[1],vertices[2],texture,.85f);
 };
 const AvatarPose&pose=m_vrPose;const AvatarSolve&solve=m_vrSolve;
 // Her arms: the viewmodel's arms on the avatar's shoulders, wrists on the hands (VRChat's upper-body IK), the
 // fingers as tracked; nothing of hers floats free of her.
 Point3 gunShift{},supportShift{};
 if(m_vrPoseReady){
  const VrRig rig=poseVrArms(armsMesh(),solve);
  for(const auto&face:armsMesh().triangles){MeshVertex v[3];for(int i=0;i<3;++i){v[i]=face.v[i];v[i].p=cameraPoint(rigToWorld(rig,solve,face.v[i].p),game);}
   const int claire=claireMaterial(armsMesh(),face.part);triangle3D(v[0],v[1],v[2],claire>=0?(*armTextures)[size_t(claire)]:m_arms,.85f);}
  // The gun rides her drawn hand: where the arm put the wrist, against where the tracked wrist is.
  const int g=pose.gunSide&1;gunShift=rigToWorld(rig,solve,armsMesh().bonePosition(g?"hand.R":"hand.L"))-pose.hands[size_t(g)].wrist;
  if(!std::isfinite(gunShift.x)||!std::isfinite(gunShift.y)||!std::isfinite(gunShift.z)||std::sqrt(gunShift.x*gunShift.x+gunShift.y*gunShift.y+gunShift.z*gunShift.z)>.6f)gunShift={};
  // A magazine or shell rides the other hand the same way.
  supportShift=rigToWorld(rig,solve,armsMesh().bonePosition(g?"hand.L":"hand.R"))-pose.hands[size_t(1-g)].wrist;
  if(!std::isfinite(supportShift.x)||!std::isfinite(supportShift.y)||!std::isfinite(supportShift.z)||std::sqrt(supportShift.x*supportShift.x+supportShift.y*supportShift.y+supportShift.z*supportShift.z)>.6f)supportShift={};
  // The holsters: the shotgun across her back, the sidearm not in hand (the pistol or the MAC-11: AvatarPose::hip) at
  // the gun hand's hip, while they are not in her hand.
  auto holster=[&](const Mesh& mesh,const Texture& texture,Point3 at,Point3 back,Point3 up,bool pistol,bool mac=false){
   back=unit(back);up=unit(up-back*(back.x*up.x+back.y*up.y+back.z*up.z));const Point3 right{back.y*up.z-back.z*up.y,back.z*up.x-back.x*up.z,back.x*up.y-back.y*up.x};   // right = back x up: the mirrored frame gunBasis has
   VrHand frame;frame.position=at;frame.basis={right,up,back};
   if(pistol)for(auto face:mesh.triangles){for(auto&v:face.v)v.p=mac?vrMacPoint(v.p,true):vrPistolPoint(v.p,true);draw(face,texture,frame);}
   else{const auto center=(mesh.minimum+mesh.maximum)*.5f,range=mesh.maximum-mesh.minimum;const float scale=.85f/std::max({range.x,range.y,range.z});
    for(auto face:mesh.triangles){if(face.part==3&&&mesh==&m_weaponMesh)continue;for(auto&v:face.v){const auto p=(v.p-center)*scale;v.p={-p.x,p.y,p.z};}draw(face,texture,frame);}}};
  if(pose.back)holster(pose.back==int(WeaponId::Sniper)+1?m_sniperMesh:m_weaponMesh,pose.back==int(WeaponId::Sniper)+1?m_sniperTexture:m_weaponTexture,solve.backSlot,solve.torsoUp*-.75f+solve.torsoLeft*(pose.gunSide?-.65f:.65f),solve.torsoForward*-1.f,false);
  if(pose.hip==int(WeaponId::MachinePistol)+1)holster(m_macMesh,m_macTexture,solve.hipSlot,Point3{0,0,1},solve.bodyForward,true,true);
  else if(pose.hip)holster(m_handgunMesh,m_handgunTexture,solve.hipSlot,Point3{0,0,1},solve.bodyForward,true);
 }
 // Cards: the area title, the subtitles and a short status line (health, and the load while it changes or a
 // reload runs) hang ahead of the head on a direction that lags it (VrRuntime::lazyFollow) and face the eye.
 // Nothing is fixed to her hands or wrists.
 auto card=[&](Point3 c,float width,float height,const Texture&texture){if(texture.pixels.empty())return;
  MeshVertex a{{c.x-width*.5f,c.y-height*.5f,c.z},0,1},b{{c.x+width*.5f,c.y-height*.5f,c.z},1,1},d{{c.x+width*.5f,c.y+height*.5f,c.z},1,0},e{{c.x-width*.5f,c.y+height*.5f,c.z},0,0};
  triangle3D(a,b,d,texture,1.f);triangle3D(a,d,e,texture,1.f);triangle3D(a,d,b,texture,1.f);triangle3D(a,e,d,texture,1.f);};
 // The picture frame (photo mode): four thin bars. Gone for the one frame that is the photograph, or it glows into it.
 if(game.photo().on&&game.photo().hand&&!game.photo().shoot){if(m_vrFrameTexture.pixels.empty()){m_vrFrameTexture={8,8,std::vector<std::uint32_t>(64,0xffb8772cu)};}
  const auto& f=game.photo().frame;const Point3 across=unit(f[1]-f[0]),down=unit(f[3]-f[0]);constexpr float Bar=.0022f;
  auto bar=[&](Point3 a,Point3 b,Point3 side){MeshVertex v[4]={{cameraPoint(a-side*Bar,game),0,0},{cameraPoint(b-side*Bar,game),1,0},{cameraPoint(b+side*Bar,game),1,1},{cameraPoint(a+side*Bar,game),0,1}};
   for(const auto& t:{std::array<int,3>{0,1,2},{0,2,3},{0,2,1},{0,3,2}})triangle3D(v[t[0]],v[t[1]],v[t[2]],m_vrFrameTexture,.8f);};
  bar(f[0],f[1],down);bar(f[3],f[2],down);bar(f[0],f[3],across);bar(f[1],f[2],across);}
 {Point3 headAt,look;if(!game.photo().shoot&&runtime->head(game,headAt,look)){
   const double clock=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
   const float dt=m_vrCardClock<0?0.f:float(std::clamp(clock-m_vrCardClock,0.,.1));m_vrCardClock=clock;
   const Point3 target=unit({look.x,look.y,std::clamp(look.z,-.45f,.45f)});
   if(m_vrCardAnchor.x*m_vrCardAnchor.x+m_vrCardAnchor.y*m_vrCardAnchor.y+m_vrCardAnchor.z*m_vrCardAnchor.z<.5f)m_vrCardAnchor=target;
   m_vrCardAnchor=VrRuntime::lazyFollow(m_vrCardAnchor,target,dt);
   auto place=[&](float distance,float lift){return cameraPoint(headAt+m_vrCardAnchor*distance+Point3{0,0,lift},game);};
   card(place(1.8f,.24f),1.2f,.15f,m_vrTitleTexture);card(place(1.5f,-.42f),.9f,.127f,m_vrCaptionTexture);
   const int health=int(std::clamp(game.player().health,0.f,100.f)),statusKey=health*4096+game.firearmPool().loaded*64+int(game.activeFirearm());
   if(statusKey!=m_vrStatusKey){m_vrStatusKey=statusKey;m_vrStatusTime=4.f;}m_vrStatusTime=std::max(0.f,m_vrStatusTime-dt);
   if(m_vrStatusTime>0||health<30||game.reloading()){const Point3 c=place(1.5f,-.55f);card(c+Point3{-.07f,0,0},.10f,.019f,m_vrHealthTexture);if(!game.unarmed())card(c+Point3{.07f,0,0},.08f,.04f,m_vrAmmoTexture);}
   if(game.settings().vrFrameRate)card(place(1.5f,-.66f),.6f,.0375f,m_vrRateTexture);}}
 // The comfort vignette: a dark ring closing in from the edges of the view as the sticks move or turn it
 // (VrRuntime::vignette), feathered at its inner edge. In the view's own space, so it rides the head.
 if(const float v=runtime->vignette();v>.01f){
  static const Texture black{1,1,{0xff000000u}};static const Texture feather=[]{Texture t{1,1,{0x90000000u}};t.transparent=true;return t;}();
  const float depth=.35f,inner=1.25f-.7f*std::clamp(v,0.f,1.f),soft=inner*1.3f,outer=4.f;
  auto ring=[&](float r0,float r1,const Texture&t){for(int k=0;k<32;++k){const float a0=float(k)*kPi/16,a1=float(k+1)*kPi/16;
   const MeshVertex p0{{std::cos(a0)*r0*depth,std::sin(a0)*r0*depth,depth},0,0},p1{{std::cos(a1)*r0*depth,std::sin(a1)*r0*depth,depth},0,0},q0{{std::cos(a0)*r1*depth,std::sin(a0)*r1*depth,depth},0,0},q1{{std::cos(a1)*r1*depth,std::sin(a1)*r1*depth,depth},0,0};
   triangle3D(p0,q0,q1,t,1.f);triangle3D(p0,q1,q0,t,1.f);triangle3D(p0,q1,p1,t,1.f);triangle3D(p0,p1,q1,t,1.f);}};
  ring(inner,soft,feather);ring(soft,outer,black);}

 // The guns' working points from the meshes as they are drawn here (Game::VrGunGeometry), handed to the game once.
 if(!m_vrGunMeasured){Game::setVrGunGeometry(WeaponId::Handgun,measureVrGun(m_handgunMesh,true));Game::setVrGunGeometry(WeaponId::Shotgun,measureVrGun(m_weaponMesh,false));Game::setVrGunGeometry(WeaponId::MachinePistol,measureVrMac(m_macMesh));m_vrGunMeasured=true;}
 const auto view=game.vrGunView();
 const auto pistolGeometry=Game::vrGunGeometry(WeaponId::Handgun),macGeometry=Game::vrGunGeometry(WeaponId::MachinePistol);
 // A magazine (the pistol's part 5, the MAC-11's part 8) in a frame, its point at `offset` from the gun frame's.
 auto drawMagazine=[&](bool mac,Point3 offset,Point3 at,const std::array<Point3,3>& basis){VrHand frame;frame.position=at;frame.basis=basis;
  for(auto face:(mac?m_macMesh:m_handgunMesh).triangles){if(face.part!=(mac?8:5))continue;for(auto&v:face.v)v.p=(mac?vrMacPoint(v.p,true):vrPistolPoint(v.p,true))+offset;draw(face,mac?m_macTexture:m_handgunTexture,frame);}};
 // One part of a mesh in a frame (its points already moved into the frame's own coordinates by point()).
 auto drawPart=[&](const Mesh& mesh,const Texture& texture,int part,auto point,Point3 at,const std::array<Point3,3>& basis){VrHand frame;frame.position=at;frame.basis=basis;
  for(auto face:mesh.triangles){if(face.part!=part)continue;for(auto&v:face.v)v.p=point(v.p);draw(face,texture,frame);}};
 // A magazine let fall: where it fell, or on the floor.
 if(view.dropped){const bool mac=view.dropGun==WeaponId::MachinePistol;const auto&g=mac?macGeometry:pistolGeometry;const Point3 middle=g.magwell+g.magAxis*(g.magLength*.5f);
  drawMagazine(mac,middle*-1.f,view.dropAt,{view.dropRight,view.dropUp,view.dropBack});}
 // The support hand's fist as drawn, and a frame in it (up the fist toward the index, back from the knuckles: the
 // frame a gun would have in that hand), for a magazine or shell it holds.
 const VrHand&off=hands[0];const bool offFrame=off.tracked&&off.handFrame&&!off.snapped;const Point3 fist=local(off.gunOrigin)+supportShift;
 Point3 shellMiddle{};{int n=0;for(const auto&face:m_weaponMesh.triangles)if(face.part==3)for(const auto&v:face.v){shellMiddle=shellMiddle+vrShotgunPoint(m_weaponMesh,v.p);++n;}if(n)shellMiddle=shellMiddle*(1.f/float(n));}
 const bool macOut=game.activeFirearm()==WeaponId::MachinePistol;
 if(offFrame&&view.held==1&&view.seat<0)drawMagazine(macOut,(macOut?macGeometry:pistolGeometry).magwell*-1.f,fist,off.gunBasis);
 const bool vrRifle=game.activeFirearm()==WeaponId::Sniper;   // its round (3397) in the fingers instead of a shell
 auto drawRound=[&](Point3 middle,Point3 at,const std::array<Point3,3>& basis){VrHand frame;frame.position=at;frame.basis=basis;
  for(auto face:m_rifleRoundMesh.triangles){for(auto&v:face.v)v.p=v.p+middle;draw(face,m_brassTexture,frame);}};
 if(vrRifle&&offFrame&&view.held==2&&view.seat<0)drawRound({0,.015f,0},fist,off.gunBasis);
 if(!vrRifle&&offFrame&&view.held==2&&view.seat<0)drawPart(m_weaponMesh,m_weaponTexture,3,[&](Point3 p){return vrShotgunPoint(m_weaponMesh,p)-shellMiddle+Point3{0,.015f,0};},fist,off.gunBasis);
 if(hands[1].tracked&&!game.unarmed()&&(!game.holdingClutter()||game.vrCarryHand()!=1)){
  VrHand gun=hands[1];if(gun.handFrame){gun.position=gun.gunOrigin;gun.basis=gun.gunBasis;}
  gun.position=local(gun.position)+gunShift;
  const bool pistol=game.activeFirearm()==WeaponId::Handgun,mac=game.activeFirearm()==WeaponId::MachinePistol;
  // Without skeletal input there is no tracking-space frame to aim through the support hand: the old game-space
  // aim along the hands' line stands in (the controller frame's offsets).
  if(game.vrSupportGrip()&&hands[0].tracked&&!pistol&&!mac&&!hands[0].snapped){
   auto delta=local(hands[0].handFrame?hands[0].gunOrigin:hands[0].position)-gun.position;float length=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
   if(length>.0001f){Point3 back={-delta.x/length,-delta.y/length,-delta.z/length},upHint=gun.basis[1];
    Point3 side={back.y*upHint.z-back.z*upHint.y,back.z*upHint.x-back.x*upHint.z,back.x*upHint.y-back.y*upHint.x};float sideLength=std::sqrt(side.x*side.x+side.y*side.y+side.z*side.z);
    if(sideLength>.0001f){side=side*(1.f/sideLength);Point3 up={side.y*back.z-side.z*back.y,side.z*back.x-side.x*back.z,side.x*back.y-side.y*back.x};gun.basis={side,up,back};}
   }
  }
  // A reload tips the muzzle up (the support hand goes to the hip and the port: solveAvatar).
  if(pose.reload>0){const float t=std::sin(std::clamp(pose.reload,0.f,1.f)*kPi)*.45f;const Point3 r=unit(gun.basis[0]);
   auto turn=[&](Point3 v){const float c=std::cos(t),s=std::sin(t),d=r.x*v.x+r.y*v.y+r.z*v.z;const Point3 x{r.y*v.z-r.z*v.y,r.z*v.x-r.x*v.z,r.x*v.y-r.y*v.x};return v*c+x*s+r*(d*(1-c));};
   gun.basis={gun.basis[0],turn(gun.basis[1]),turn(gun.basis[2])};}
  auto center=(m_weaponMesh.minimum+m_weaponMesh.maximum)*.5f,range=m_weaponMesh.maximum-m_weaponMesh.minimum;float scale=.85f/std::max({range.x,range.y,range.z});
  // In the grip frame the pistol grip sits in the palm (13 cm behind the model's
  // centre) with the bore about 6 cm above the fist; the controller frame keeps
  // its older offsets.
  const float gripLift=hands[1].handFrame?0.f:.055f,gripBack=hands[1].handFrame?.13f:.25f;
  // The fore-end (the pump, part 2) in the gun frame, measured once for the support hand's snap (supportPose).
  if(!m_vrForeEndMeasured){Point3 low{1e9f,1e9f,1e9f},high{-1e9f,-1e9f,-1e9f};int n=0;
   for(const auto&face:m_weaponMesh.triangles)if(face.part==2)for(const auto&v:face.v){const auto p=(v.p-center)*scale;const Point3 q{-p.x,p.y,p.z-.13f};low={std::min(low.x,q.x),std::min(low.y,q.y),std::min(low.z,q.z)};high={std::max(high.x,q.x),std::max(high.y,q.y),std::max(high.z,q.z)};++n;}
   if(n)VrRuntime::setForeEnd((low+high)*.5f,(high.z-low.z)*.5f);m_vrForeEndMeasured=true;}
  // The pistol (vrPistolPoint): its slide home, locked back on an empty magazine or pulled by the support hand; its
  // magazine (part 5) in, out (drawn in the hand or on the floor) or part way up the well on its line.
  if(pistol){const float slide=view.slide;
   for(auto face:m_handgunMesh.triangles){if(face.part==5&&view.magOut)continue;for(auto&v:face.v){auto p=v.p;if(face.part==4)p.z-=slide;v.p=vrPistolPoint(p,hands[1].handFrame);}draw(face,m_handgunTexture,gun);}
   if(game.suppressed()){const auto& can=m_facilityMeshes[model::item_suppressor];const auto middle=(can.minimum+can.maximum)*.5f;
    for(auto face:can.triangles){for(auto& v:face.v){const Point3 q=v.p-middle;v.p=vrPistolPoint(kPistolMuzzle+Point3{-q.z,q.y,q.x+.068f},hands[1].handFrame);}draw(face,facilityTexture(model::item_suppressor,face.part),gun);}}
   if(view.held==1&&view.seat>=0&&view.magOut)drawMagazine(false,pistolGeometry.magAxis*-view.depth,gun.position,gun.basis);}
  // The MAC-11 (vrMacPoint): its cocking knob (part 9) back when locked or pulled by the support hand; its long
  // magazine (part 8) in, out, or part way up the grip on its line.
  else if(mac){const float knob=view.slide;
   for(auto face:m_macMesh.triangles){if(face.part==8&&view.magOut)continue;for(auto&v:face.v){auto p=v.p;if(face.part==9)p.z-=knob;v.p=vrMacPoint(p,hands[1].handFrame);}draw(face,m_macTexture,gun);}
   if(view.held==1&&view.seat>=0&&view.magOut)drawMagazine(true,macGeometry.magAxis*-view.depth,gun.position,gun.basis);}
  // The shotgun: its pump (part 2) slides back with the physical pump stroke. Its shell (part 3) is never drawn on
  // it: a spent case leaves through Game::ejectCasing from the pump; a fresh one is drawn in the support hand, or
  // part way into the loading port on its line.
  else{const bool rifle=game.activeFirearm()==WeaponId::Sniper;const float pump=rifle?0.f:pose.pump;   // the rifle is modelled in the Remington's frame, so it sits in the same hands
   for(auto face:(rifle?m_sniperMesh:m_weaponMesh).triangles){if(!rifle&&face.part==3)continue;
    for(auto&v:face.v){auto p=(v.p-center)*scale;v.p={-p.x,p.y-gripLift,p.z-gripBack+(!rifle&&face.part==2?pump:0.f)};}
    draw(face,rifle?m_sniperTexture:m_weaponTexture,gun);}
   if(view.held==2&&view.seat>=0&&hands[1].handFrame){const Point3 port=Game::vrGunGeometry(WeaponId::Shotgun).loadingPort;
    const Point3 d=fist-gun.position;const Point3 inGun{d.x*gun.basis[0].x+d.y*gun.basis[0].y+d.z*gun.basis[0].z,d.x*gun.basis[1].x+d.y*gun.basis[1].y+d.z*gun.basis[1].z,d.x*gun.basis[2].x+d.y*gun.basis[2].y+d.z*gun.basis[2].z};
    const Point3 middle=inGun+(port-inGun)*view.seat+Point3{0,0,-.03f*view.seat};
    if(vrRifle)drawRound(middle,gun.position,gun.basis);
    else drawPart(m_weaponMesh,m_weaponTexture,3,[&](Point3 p){return vrShotgunPoint(m_weaponMesh,p)-shellMiddle+middle;},gun.position,gun.basis);}}
 }
}
// --vr-test: the avatar's arms on scripted poses (no headset), numerically, and an OBJ of them.
bool SoftwareRenderer::testVrAvatar(std::ostream& report){
 bool ok=true;auto check=[&](bool pass,const std::string& what){report<<(pass?"PASS: ":"FAIL: ")<<what<<'\n';ok&=pass;};
 auto len=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
 auto unitv=[&](Point3 v){const float l=len(v);return l>1e-6f?v*(1/l):Point3{};};
 auto dotv=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
 auto crossv=[](Point3 a,Point3 b){return Point3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
 Mesh arms(111);if(arms.triangles.size()<100){check(false,"the arm rig (resource 111) loads");return false;}
 check(arms.bonePosition("upper_arm.L").x>arms.bonePosition("upper_arm.R").x,"the rig's +x is her left");
 // Scripted poses, as VrRuntime would give them: a hand frame made in tracking space (right-handed: x right,
 // y up, -z ahead) and mapped to game space by the same mirror (rotateTracking).
 const float yaw=.6f,c=std::cos(yaw),sn=std::sin(yaw);auto toGame=[&](Point3 v){return Point3{-v.z*c-v.x*sn,-v.z*sn+v.x*c,v.y};};
 struct Case{const char* name;Point3 right,left;Point3 rightForward,rightPalm,leftForward,leftPalm;};
 // Wrists relative to the eye in tracking space; frames: fingers ahead, palms in (a natural reach) and others.
 const Case cases[]={
  {"reach ahead, palms in",{.2f,-.35f,-.35f},{-.2f,-.35f,-.35f},{0,0,-1},{-1,0,0},{0,0,-1},{1,0,0}},
  {"hands low at the sides, palms back",{.25f,-.75f,0},{-.25f,-.75f,0},{0,-1,0},{0,0,1},{0,-1,0},{0,0,1}},
  {"right high, left across the chest, palms down",{.25f,.05f,-.3f},{.1f,-.35f,-.25f},{0,0,-1},{0,-1,0},{1,0,0},{0,-1,0}},
  {"pistol held out, left cupping",{.05f,-.2f,-.45f},{0,-.25f,-.4f},{0,.3f,-1},{-1,0,0},{.3f,0,-1},{0,1,0}}};
 Point3 head{5,5,1.42f};std::ofstream obj("vr-avatar-arms.obj");int vertexBase=0,caseIndex=0;
 for(const auto&cs:cases){
  AvatarPose pose;pose.active=true;pose.head=head;pose.headYaw=pose.bodyYaw=std::atan2(toGame({0,0,-1}).y,toGame({0,0,-1}).x);pose.root={head.x,head.y,0};pose.eye=1.42f;
  auto hand=[&](Point3 w,Point3 f,Point3 p){AvatarHand h;h.tracked=true;h.wrist=head+toGame(w);f=unitv(f);p=unitv(p-f*dotv(p,f));h.forward=toGame(f);h.palm=toGame(p);h.curls={.2f,.3f,.5f,.7f,.9f};return h;};
  pose.hands[1]=hand(cs.right,cs.rightForward,cs.rightPalm);pose.hands[0]=hand(cs.left,cs.leftForward,cs.leftPalm);
  const AvatarSolve s=solveAvatar(pose,0);const VrRig rig=poseVrArms(arms,s);
  for(int side=0;side<2;++side){const char* suffix=side?".R":".L";const int physical=side;   // [0] left, [1] right
   const Point3 wrist=rigToWorld(rig,s,arms.bonePosition((std::string("hand")+suffix).c_str()));
   const Point3 middle=rigToWorld(rig,s,arms.bonePosition((std::string("f_middle.01")+suffix).c_str()));
   const Point3 index=rigToWorld(rig,s,arms.bonePosition((std::string("f_index.01")+suffix).c_str())),pinky=rigToWorld(rig,s,arms.bonePosition((std::string("f_pinky.01")+suffix).c_str()));
   const Point3 elbow=rigToWorld(rig,s,arms.bonePosition((std::string("forearm")+suffix).c_str())),shoulder=rigToWorld(rig,s,arms.bonePosition((std::string("upper_arm")+suffix).c_str()));
   const float gap=len(wrist-s.wrist[size_t(physical)]);const float aim=std::acos(std::clamp(dotv(unitv(middle-wrist),s.forward[size_t(physical)]),-1.f,1.f))*57.3f;
   // The palm as the mesh has it, made the way VrRuntime's handFrame makes it from the same joints. The cross
   // product is taken in the rig (right-handed, as tracking space is): taken in game space, a mirror, it would
   // come out reversed.
   const Point3 rigAcross=s.rig(index-pinky),rigForward=unitv(s.rig(middle-wrist));Point3 palm=unitv(crossv(rigAcross,rigForward)*(physical==0?-1.f:1.f));
   const float palmError=std::acos(std::clamp(dotv(palm,unitv(s.rig(s.palm[size_t(physical)]))),-1.f,1.f))*57.3f;
   const auto r=arms.gripReport(physical==1?0:1);
   const Point3 mid=(shoulder+wrist)*.5f;const float outward=dotv(elbow-mid,s.torsoLeft)*(physical==0?1.f:-1.f),below=dotv(elbow-mid,s.torsoUp);
   char line[200];std::snprintf(line,sizeof line,"%s, %s hand: wrist %.1f cm off, fingers %.0f deg, palm %.0f deg, elbow out %.1f cm down %.1f cm, palm curl %.2f",cs.name,physical?"right":"left",gap*100,aim,palmError,outward*100,-below*100,r.palmCurl);
   check(gap<.02f&&aim<8&&palmError<12&&r.palmCurl>0&&outward>-.02f,line);}
  // Her shoulders under her head, the arm the solve's length.
  check(len(rigToWorld(rig,s,arms.bonePosition("upper_arm.R"))-s.shoulder[1])<.06f,std::string(cs.name)+": the rig's right shoulder on the solve's");
  obj<<"o case"<<caseIndex++<<'\n';for(const auto&face:arms.triangles){for(const auto&v:face.v){const Point3 w=rigToWorld(rig,s,v.p);obj<<"v "<<w.x<<' '<<w.z<<' '<<-w.y<<'\n';}obj<<"f "<<vertexBase+1<<' '<<vertexBase+2<<' '<<vertexBase+3<<'\n';vertexBase+=3;}
  head.x+=1.2f;
 }
 // Tracked fingers close the mesh's fingers: an open hand and a fist differ.
 {AvatarPose pose;pose.active=true;pose.head={0,0,1.42f};pose.root={0,0,0};for(auto&h:pose.hands){h.tracked=true;h.wrist={.35f,0,1.1f};h.forward={1,0,0};h.palm={0,0,-1};}
  pose.hands[0].wrist.y=.2f;pose.hands[1].wrist.y=-.2f;
  auto skin=[&](float curl){for(auto&h:pose.hands)h.curls.fill(curl);const AvatarSolve s=solveAvatar(pose,0);poseVrArms(arms,s);return arms.triangles;};
  const auto open=skin(0),fist=skin(1);float moved=0;for(size_t i=0;i<std::min(open.size(),fist.size());++i)for(int j=0;j<3;++j)moved=std::max(moved,len(open[i].v[j].p-fist[i].v[j].p));
  check(moved>.02f,"a tracked fist closes her fingers (the skin moves up to "+std::to_string(int(moved*1000))+" rig mm)");}
 return ok;
}
namespace {
// The player's pistol (medic-handgun.obj): model metres, the grip at the
// origin, +z to the muzzle and +x the gun's LEFT (the pack's slide stop and
// safety are there), so the view map turns x round. The magazine leaves down
// the well, 16 degrees back from straight down.
constexpr Point3 kPistolWell{0,-.961f,-.276f},kPistolHammerPivot{0,.0345f,-.0224f};
// The arms sit centred for the pistol and far enough forward that the elbows
// are nearly straight with the gun out at arm's length.
Point3 pistolArmOffset(){return {.1f,-.31f,.39f};}
}
SoftwareRenderer::PistolHold SoftwareRenderer::pistolHold(const Game& game)const{
 PistolHold h;const auto&motion=game.weaponMotion();const auto&cycle=playerWeaponDef(WeaponId::Handgun).cycle;const float s=kViewModelScale;
 auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
 auto unit=[&](Point3 p){return p*(1.f/std::sqrt(std::max(1e-12f,dot(p,p))));};
 auto smooth=[](float a,float b,float x){x=std::clamp((x-a)/(b-a),0.f,1.f);return x*x*(3-2*x);};
 // The gun's frame in view space: grip origin O, right R, up U and the bore F,
 // converging on the crosshair a few metres out, held out at arm's length and
 // toed in a few degrees so its right flank, not only the glove backs, faces the eye.
 Point3 O{.13f,-.13f,.56f};
 Point3 F=unit(Point3{-O.x,-O.y,4.f-O.z}),U=unit(Point3{0,1,0}-F*F.y),R=cross3(U,F);
 auto turn=[&](Point3 v,Point3 k,float a){return v*std::cos(a)+cross3(k,v)*std::sin(a)+k*(dot(k,v)*(1-std::cos(a)));};
 // A turn about R by a positive angle tips the muzzle down; about U, right; about F, rolls the top left.
 auto rotate=[&](Point3 k,float a,Point3 pivot){k=unit(k);O=pivot+turn(O-pivot,k,a);R=turn(R,k,a);U=turn(U,k,a);F=turn(F,k,a);};
 // Reload: the top cants right and the muzzle turns in and up a little, so the
 // well faces down-left, away from the right forearm: the magazine coming up
 // from the left hand shows below the grip instead of behind the glove.
 const bool reloading=game.reloading()&&game.activeFirearm()==WeaponId::Handgun;
 const float p=reloading?game.reloadProgress():0.f,duration=std::max(.1f,game.reloadDuration());const bool empty=reloading&&game.emptyReload();
 const float tilt=reloading?smooth(0,.12f,p)*(1-smooth(empty?.90f:.80f,1,p)):0.f;
 rotate(U,-.07f,O);rotate(F,-.80f*tilt,O);rotate(R,-.10f*tilt,O);rotate(U,-.35f*tilt,O);O=O+Point3{-.08f,.03f,0}*tilt;
 // Sprinting: low ready, muzzle down and in.
 const float run=motion.sprint*(1-tilt);
 rotate(R,.60f*run,O);rotate(U,-.12f*run,O);rotate(F,.08f*run,O);O=O+Point3{-.030f,-.025f,-.03f}*run;
 // Lowered (holstered, empty, or a switch): the muzzle tips down as assembly()
 // drops the arms; a gun coming up from a switch rises canted the other way.
 const float lowered=game.holster();
 rotate(R,.90f*lowered,O);rotate(F,(game.weaponSwitchPhase()==2?.35f:-.20f)*lowered,O);
 // An empty reload ends with the hands back on the grip and the right thumb
 // on the slide stop: the slide slams home with a small jolt.
 const float rack=cycle.rackAt,in=cycle.magInAt,out=cycle.magOutAt;
 if(empty){const float jolt=std::sin(std::clamp((p-rack)/.06f,0.f,1.f)*kPi);rotate(R,.035f*jolt,O);O=O+F*(.006f*jolt);}
 // A shot: sharp muzzle rise about the wrists, fast return, a short shove back.
 const float age=game.shotAge(),kick=game.weaponKick();const bool shot=kick>0&&kick+3.f*age>.97f&&!reloading;
 float rise=0;if(shot)rise=age<.028f?age/.028f:std::exp(-(age-.028f)/.075f);
 rotate(R,-.16f*rise,O-F*(.07f*s)-U*(.04f*s));O=O-F*(.030f*rise)+U*(.006f*rise);
 // Sway, bob and drift as the shotgun's, about the grip, less the game's own
 // kick terms (Game::updateWeaponMotion), which the rise above replaces.
 {const float pitch=motion.pitch-kick*.065f,back=motion.back-kick*.095f,cp=std::cos(pitch),sp=std::sin(pitch),cy=std::cos(motion.yaw),sy=std::sin(motion.yaw);
  auto sway=[&](Point3 v){float y=v.y*cp+v.z*sp,z=-v.y*sp+v.z*cp;return Point3{v.x*cy+z*sy,y,-v.x*sy+z*cy};};
  R=sway(R);U=sway(U);F=sway(F);O=O+Point3{0,motion.bob,-back};}
 h.origin=O;h.axis={R*-s,U*s,F*s};
 auto dir=[&](Point3 d){return unit(R*-d.x+U*d.y+F*d.z);};
 // The slide runs back and home with each shot, stays back on an empty
 // magazine, and goes home when the empty reload releases it.
 float back=0;if(shot)back=age<.022f?age/.022f:std::max(0.f,1-(age-.022f)/.05f);
 if(game.activeFirearm()==WeaponId::Handgun&&game.slideLocked())back=1;
 h.slide=.026f*back;
 h.hammer=.30f*std::min(1.f,h.slide/.026f);h.trigger=shot&&age<.06f?.003f:0.f;
 // The trigger hand: palm on the right panel, the backstrap in its heel, the
 // middle knuckle under the guard and the index on the trigger.
 h.wrist[0]=h.point({-.002f,-.03f,-.095f});h.forward[0]=dir({-.25f,.10f,.96f});h.palm[0]=dir({.96f,0.f,.25f});
 // The support hand: its heel on the left panel, fingers round the firing fingers.
 struct Pose{Point3 wrist,forward,palm;};
 const Pose grip{h.point({.06f,-.034f,-.075f}),dir({-.30f,.05f,.95f}),dir({-.95f,0.f,-.30f})};
 Pose left=grip;
 if(reloading){
  // The support hand drops to the belt as the old magazine falls, comes back
  // with a fresh one under the well, pushes it home and returns to the grip.
  auto blend=[&](const Pose&a,const Pose&b,float t){t=std::clamp(t,0.f,1.f);t=t*t*(3-2*t);return Pose{a.wrist+(b.wrist-a.wrist)*t,unit(a.forward+(b.forward-a.forward)*t),unit(a.palm+(b.palm-a.palm)*t)};};
  const Pose belt{Point3{-.30f,-.55f,.30f},unit(Point3{.2f,-1.f,.3f}),unit(Point3{1.f,0.f,0.f})};
  auto magazineHand=[&](float drop){Point3 base=h.point(Point3{0,-.078f,-.02f}+kPistolWell*drop);return Pose{base+(R*-.06f+U*-.085f+F*-.020f)*s,dir({-.35f,.55f,.75f}),dir({-.70f,.60f,-.20f})};};
  const float leave=out-.07f,atBelt=.34f,ready=in-.10f,seated=in+.05f,home=empty?rack-.04f:.82f,lift=.1f;
  const Pose readyHand=magazineHand(lift);
  if(p<leave)left=grip;
  else if(p<atBelt)left=blend(grip,belt,(p-leave)/(atBelt-leave));
  else if(p<atBelt+.03f)left=belt;
  else if(p<ready)left=blend(belt,readyHand,(p-atBelt-.03f)/(ready-atBelt-.03f));
  else if(p<in)left=magazineHand(lift*(1-smooth(ready,in,p)));
  else if(p<seated)left=magazineHand(0);
  else left=blend(magazineHand(0),grip,(p-seated)/(home-seated));
  h.support=p<leave||p>=home;
  // The old magazine slides out and falls clear; the fresh one rides in the hand.
  const float fall=(p-out-.02f)*duration;
  if(p<out-.03f)h.magazine=0;
  else if(p<out+.02f){h.magazine=1;h.magazineDrop=.06f*smooth(out-.03f,out+.02f,p);}
  else if(fall<.25f){h.magazine=2;h.magazineDrop=.06f;h.magazineShift={0,-4.9f*fall*fall,-.3f*fall};}
  else if(p<atBelt+.03f)h.magazine=3;
  else if(p<ready){h.magazine=2;h.magazineDrop=lift;h.magazineShift=left.wrist-readyHand.wrist;}
  else if(p<in){h.magazine=1;h.magazineDrop=lift*(1-smooth(ready,in,p));}
 }
 h.wrist[1]=left.wrist;h.forward[1]=left.forward;h.palm[1]=left.palm;
 return h;
}
// The shotgun clip for this moment, from game state; the pack's clips run at 24 fps.
SoftwareRenderer::FpClip SoftwareRenderer::fpShotgunClip(const Game& game)const{
 auto loop=[&](const char*name,float frames){return FpClip{name,std::fmod(game.elapsed()*24.f/frames,1.f)};};
 const bool aimed=game.aimBlend()>.5f;const float speed=length(game.playerVelocity());
 if(game.holster()>.01f)return FpClip{"draw",std::clamp(1-game.holster(),0.f,1.f)};
// The rifle loads its five rounds one by one over the shotgun clips: the start, five steps, the end, by the share of the reload.
 if(game.reloading()&&game.activeFirearm()==WeaponId::Sniper){const float p=std::clamp(game.reloadProgress(),0.f,1.f);
  if(p<.12f)return FpClip{"reload_start",p/.12f};
  if(p>.74f)return FpClip{"reload_end",std::clamp((p-.74f)/.26f,0.f,1.f)};
  return FpClip{"reload_step",std::fmod((p-.12f)/.62f*5.f,1.f)};}
 if(game.reloading()){const float t=game.reloadElapsed(),inserts=game.reloadShells()*Game::ShellInsert;   // each clip at its own pace
  if(t<Game::ShellStart)return FpClip{"reload_start",t/Game::ShellStart};
  if(t<Game::ShellStart+inserts)return FpClip{"reload_step",std::fmod((t-Game::ShellStart)/Game::ShellInsert,1.f)};
  return FpClip{"reload_end",std::clamp((t-Game::ShellStart-inserts)/Game::ShellFinish,0.f,1.f)};}
 const float fire=aimed?25/24.f:1.f;if(game.shotAge()<fire)return FpClip{aimed?"fire_aim":"fire",game.shotAge()/fire};
 if(aimed)return speed>.3f?loop("walk_aim",40):loop("aim",160);
 if(game.bodySprinting()&&speed>4.f)return loop("run",20);
 if(speed>.3f)return loop("walk",40);
 if(game.player().crouched)return loop("crouch",160);
 return loop("idle",160);
}
namespace {
struct WeaponAttachment {
 Point3 origin,x,y,z;

 Point3 viewPoint(Point3 local,float drop,float push)const{
  const Point3 point=origin+x*local.x+y*local.y+z*local.z;
  return {point.x,point.y-drop,-point.z+push};
 }
};

WeaponAttachment weaponAttachment(const Mesh& rig,const char* const (&bones)[4]){
 const auto origin=rig.bonePosition(bones[0]);
 return {origin,rig.bonePosition(bones[1])-origin,rig.bonePosition(bones[2])-origin,rig.bonePosition(bones[3])-origin};
}

constexpr const char* shotgunAttachments[][4]={
 {"gun_o","gun_x","gun_y","gun_z"},{"pump_o","pump_x","pump_y","pump_z"}
};
constexpr const char* sidearmAttachments[][4]={
 {"gun_o","gun_x","gun_y","gun_z"},{"mag_o","mag_x","mag_y","mag_z"},{"knob_o","knob_x","knob_y","knob_z"}
};
}

// A point on the Remington (its model coordinates) where this frame's pose
// carries it, in view space (x right, y up, z forward). The baked gun and pump
// points are its origin and unit axes in the rig's camera space (z back).
Point3 SoftwareRenderer::fpShotgunPoint(Point3 e,bool pump)const{
 return weaponAttachment(shotgunRig(),shotgunAttachments[pump]).viewPoint(e,m_fpDrop,m_fpPush);
}
// The MAC-11 on the pack's pistol clips (24 fps). The reload clip (37 frames) is
// one empty-magazine change: the magazine out at frame 11 and seated at 26-27, the
// pistol's slide (here the MAC-11's knob, held back on an empty magazine) slamming
// home at 29 as the gun comes back up. Both reloads seat the magazine at the same
// share of their length (MacSeated, so the cycle's magOutAt/magInAt fit both): the
// tactical one plays it at the clip's pace and comes back up with the knob home;
// from empty it is slower and the knob is the clip's own.
namespace {constexpr float MacSeated=.78f;float dist3(Point3 a,Point3 b){const Point3 d=a-b;return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}}
SoftwareRenderer::FpClip SoftwareRenderer::fpMacClip(const Game& game)const{
 auto loop=[&](const char*name,float frames){return FpClip{name,std::fmod(game.elapsed()*24.f/frames,1.f)};};
 const bool aimed=game.aimBlend()>.5f;const float speed=length(game.playerVelocity());
 if(game.reloading()){const float p=game.reloadProgress();const float frame=p<MacSeated?1+26.f*p/MacSeated:27+10.f*(p-MacSeated)/(1-MacSeated);return FpClip{"reload",(frame-1)/36.f};}
 if(game.holster()>.01f)return FpClip{"draw",std::clamp(1-game.holster(),0.f,1.f)};
 if(aimed)return speed>.3f?loop("walk_aim",30):loop("aim",200);
 if(game.bodySprinting()&&speed>4.f)return loop("run",20);
 if(speed>.3f)return loop("walk",30);
 return loop("idle",200);
}
// The sniper rifle on the pack's rifle clips (24 fps): the aim is the pack's own start and end (the sights rise to the eye),
// a shot its fire clip, the reload the pack's 83-frame magazine change laid over the game's reload.
SoftwareRenderer::FpClip SoftwareRenderer::fpRifleClip(const Game& game)const{
 auto loop=[&](const char*name,float frames){return FpClip{name,std::fmod(game.elapsed()*24.f/frames,1.f)};};
 const float blend=game.aimBlend();const bool rising=blend>=m_fpAimPrev;m_fpAimPrev=blend;const float speed=length(game.playerVelocity());
 if(game.holster()>.01f)return FpClip{"draw",std::clamp(1-game.holster(),0.f,1.f)};
 // The reload and the bolt are worked at the shoulder (Game raises the rifle for them): up first, then the clip.
 if(game.reloading()){if(blend<.999f)return FpClip{"aim_start",blend};const float p=std::clamp(game.reloadProgress(),0.f,1.f);return FpClip{"reload",std::clamp((p-.06f)/.94f,0.f,1.f)};}
 const bool aimed=blend>.5f||game.shotAge()<1.7f;
 // A shot: the recoil clip, then the bolt worked (the hand to the handle, up, back, forward, down; tools/player/build_claire_fp_remington.py).
 const float fireLength=aimed?14/24.f:12/24.f;if(game.shotAge()<fireLength)return FpClip{aimed?"fire_aim":"fire",game.shotAge()/fireLength};
 constexpr float boltStart=.5f,boltLength=28/24.f;if(game.shotAge()>=boltStart&&game.shotAge()<boltStart+boltLength&&game.shotAge()<5.f)return FpClip{"bolt",(game.shotAge()-boltStart)/boltLength};
 if(blend>.002f&&blend<.998f)return rising?FpClip{"aim_start",blend}:FpClip{"aim_end",1-blend};
 if(aimed)return speed>.3f?loop("walk_aim",30):loop("aim",120);
 if(game.bodySprinting()&&speed>4.f)return loop("run",20);
 if(speed>.3f)return loop("walk",30);
 return loop("idle",120);
}
Point3 SoftwareRenderer::fpMacPoint(Point3 e,int part)const{
 return weaponAttachment(fpRig(),sidearmAttachments[std::clamp(part,0,2)]).viewPoint(e,m_fpDrop,m_fpPush);
}
void SoftwareRenderer::prepareViewModel(const Game& game){
 m_kitView=playerBody(game.settings().character).character==3;
 const auto&motion=game.weaponMotion();std::array<Point3,2> lockerGrips{};const bool locker=game.lockerHands(&lockerGrips);
 if(game.heldNpc()>=0||game.takedownActive()||locker){
  auto center=kArmsRigCenter;auto grips=locker?lockerGrips:game.takedownActive()?game.takedownGrips():game.heldNpcGrips();
  auto toRig=[&](Point3 world){auto p=(cameraPoint(world,game)-Point3{0,-.22f,.30f})*(1.f/kViewModelScale);p.x=-p.x;return p+center;};
  armsMesh().poseAttached(toRig(grips[0]),toRig(grips[1]),0,0,0,0,0);return;
 }
 if(game.unarmed()){const auto&melee=game.unarmedMelee();bool jab=game.punchAge()<melee.animLen&&!game.guarding();if(!armsMesh().poseAction(jab?(game.punchLeft()?"jab.L":"jab.R"):"guard_idle",jab?game.punchAge()/melee.animLen:std::fmod(game.elapsed()*.5f,1.f)))throw std::runtime_error("Missing authored unarmed animation");return;}
 // The MAC-11: the pack's pistol clips on her arms (fpMacClip).
 if(game.activeFirearm()==WeaponId::MachinePistol||game.activeFirearm()==WeaponId::Sniper){m_fpShotgunPosed=false;m_fpMacPosed=false;
  const bool rifle=game.activeFirearm()==WeaponId::Sniper;m_fpRifleActive=rifle;Mesh& rig=rifle?rifleRigMesh():macRig();
  if(rig.bones){const auto clip=rifle?fpRifleClip(game):fpMacClip(game);m_fpMacPosed=rig.poseAction(clip.name,clip.phase);}return;}
 if(game.activeFirearm()==WeaponId::Handgun){
  // The pistol: both hands on the grip from pistolHold, frames and all (the
  // rig is the view mirrored in x), with the pistol's finger set.
  const auto hold=pistolHold(game);auto armCenter=kArmsRigCenter;
  auto toRig=[&](Point3 view){auto p=(view-pistolArmOffset())*(1.f/kViewModelScale);p.x=-p.x;return p+armCenter;};
  Mesh::ArmHold arms{};arms.curls=1;for(size_t side=0;side<2;++side){arms.forward[side]={-hold.forward[side].x,hold.forward[side].y,hold.forward[side].z};arms.palm[side]={-hold.palm[side].x,hold.palm[side].y,hold.palm[side].z};}
  armsMesh().poseAttached(toRig(hold.wrist[0]),toRig(hold.wrist[1]),motion.elbow,0,0,game.elapsed()*2.f,game.weaponKick(),&arms);return;
 }
 // The shotgun: the pack's authored clips (the procedural hold below remains
 // only if the baked rig is missing).
 m_fpShotgunPosed=false;
 if(shotgunRig().bones){const auto clip=fpShotgunClip(game);if(shotgunRig().poseAction(clip.name,clip.phase)){m_fpShotgunPosed=true;return;}}
 auto center=(m_weaponMesh.minimum+m_weaponMesh.maximum)*.5f,range=m_weaponMesh.maximum-m_weaponMesh.minimum;float scale=kViewModelScale/std::max({range.x,range.y,range.z});
 const auto view=shotgunView(game.aimBlend());scale*=view.scale;auto local=[&](Point3 source){return shotgunPlace(view,(source-center)*scale);};
 const Point3 pivot{view.gun.x,view.gun.y,view.gun.z-.30f};
 auto animated=[&](Point3 p){p=p-pivot;float y=p.y*std::cos(motion.pitch)+p.z*std::sin(motion.pitch),z=-p.y*std::sin(motion.pitch)+p.z*std::cos(motion.pitch);return Point3{p.x*std::cos(motion.yaw)+z*std::sin(motion.yaw),y+motion.bob,-p.x*std::sin(motion.yaw)+z*std::cos(motion.yaw)-motion.back}+pivot;};
 auto armCenter=kArmsRigCenter;
 auto toRig=[&](Point3 at){auto p=(at-view.arms)*(1.f/(kViewModelScale*view.scale));p.x=-p.x;return p+armCenter;};
 auto right=animated(local(shotgunSocket(false))+view.trigger),left=animated(local(shotgunSocket(true)+Point3{0,0,motion.bolt/scale})+view.support);   // the left hand rides the pump
 const auto hands=shotgunHold();
 auto pose=[&]{armsMesh().poseAttached(toRig(right),toRig(left),motion.elbow,-motion.pitch,-motion.yaw,game.elapsed()*2.f,game.weaponKick(),&hands);};
 // Fit the hands to the gun: pose, see where the curled fingers landed, move
 // each wrist by the miss, pose again. The left fingertips close on the pump's
 // wood, the right on the stock's narrow wrist with the index level with the
 // trigger along it. Two passes converge (the fingers move with the wrist).
 {const float unit=kViewModelScale*view.scale;
  auto fromRig=[&](Point3 rig){auto p=(rig-armCenter)*unit;p.x=-p.x;return p+view.arms;};
  auto at=[&](Point3 source,bool pump){return animated(local(pump?source+Point3{0,0,motion.bolt/scale}:source));};
  auto bone=[&](const char*name){return fromRig(armsMesh().bonePosition(name));};
  auto closest=[](Point3 p,Point3 a,Point3 b){Point3 ab=b-a,d=p-a;float t=std::clamp((d.x*ab.x+d.y*ab.y+d.z*ab.z)/std::max(1e-9f,ab.x*ab.x+ab.y*ab.y+ab.z*ab.z),0.f,1.f);return a+ab*t;};
  auto len=[](Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);};
  const Point3 pumpA=at({-.064f,1.22f,-3.0f},true),pumpB=at({-.064f,1.22f,-1.5f},true),wristA=at({-.064f,1.25f,1.0f},false),wristB=at({-.064f,1.15f,1.5f},false),blade=at({-.064f,1.0f,.45f},false);
  auto wrap=[&](std::initializer_list<const char*> fingers,const char*side,Point3 a,Point3 b,float radius){Point3 shift{};int n=0;
   for(const char*f:fingers){Point3 c=bone((std::string(f)+side).c_str()),q=closest(c,a,b),out=c-q;float d=len(out);if(d<1e-5f)continue;shift=shift+(q+out*(radius*unit/d)-c);++n;}
   if(!n)return Point3{};shift=shift*(1.f/n);const float l=len(shift),cap=.05f*view.scale;return l>cap?shift*(cap/l):shift;};   // a capped step: the arm must still reach
  for(int pass=0;pass<2;++pass){pose();
   left=left+wrap({"f_index.03","f_middle.03","f_ring.03","f_pinky.03"},".L",pumpA,pumpB,.030f);
   Point3 along=wristB-wristA;along=along*(1.f/std::max(1e-6f,len(along)));const Point3 toBlade=blade-bone("f_index.03.R");const float slide=std::clamp(toBlade.x*along.x+toBlade.y*along.y+toBlade.z*along.z,-.08f*view.scale,.08f*view.scale);
   right=right+wrap({"f_middle.03","f_ring.03","f_pinky.03"},".R",wristA,wristB,.032f)+along*slide;}}
 m_shotgunTarget={right,left};pose();
}
void SoftwareRenderer::drawViewModel(const Game& game){
 perf::Scope viewProfile(perf::ViewModel);
 if(game.scopeBlend()>.2f)return;   // looking through the scope: the rifle and arms are out of the picture
 const auto*armTextures=playerBody(game.settings().character).armTextures;   // her arms, or the Limitator's sleeves and gloves on them
 // The hands on a locker's leaves (Game::lockerHands) draw however the gun is.
 std::array<Point3,2> lockerGrips{};const bool locker=game.lockerHands(&lockerGrips);
 if(game.handsLowered()&&!game.holdingClutter()&&game.heldNpc()<0&&!locker)return; // Off duty: nothing in hand.
 if(m_gpuFrame)m_gpu->clearDepth();
 if(game.holdingClutter()&&!m_inspectRig)return;
 if(!m_gpuFrame)std::fill(m_zbuffer.begin(),m_zbuffer.end(),std::numeric_limits<float>::infinity());
 const int heldActor=game.heldNpc();
 const auto&motion=game.weaponMotion();
 Point3 gunCenter=(m_weaponMesh.minimum+m_weaponMesh.maximum)*.5f;
 Point3 gunRange=m_weaponMesh.maximum-m_weaponMesh.minimum;
 float gunScale=kViewModelScale/std::max({gunRange.x,gunRange.y,gunRange.z});
 const auto shotgun=shotgunView(game.aimBlend());gunScale*=shotgun.scale;auto gunLocal=[&](Point3 source){return shotgunPlace(shotgun,(source-gunCenter)*gunScale);};
 const Point3 pivot{shotgun.gun.x,shotgun.gun.y,shotgun.gun.z-.30f};
 auto animated=[&](Point3 p){
  p=p-pivot;
  float y=p.y*std::cos(motion.pitch)+p.z*std::sin(motion.pitch),z=-p.y*std::sin(motion.pitch)+p.z*std::cos(motion.pitch);
  return Point3{p.x*std::cos(motion.yaw)+z*std::sin(motion.yaw),y+motion.bob,-p.x*std::sin(motion.yaw)+z*std::cos(motion.yaw)-motion.back}+pivot;
 };
 // Sockets are authored in the imported gun's coordinates. Palm offsets put the
 // curled fingers around the grip while keeping the wrists outside the stock.
 const Point3 triggerSocket=shotgunSocket(false),supportSocket=shotgunSocket(true);
  auto rightWrist=m_shotgunTarget[0];   // the fitted targets prepareViewModel posed to
  auto leftWrist=m_shotgunTarget[1];
 bool fists=game.unarmed()||locker;
 // The pistol has its own frame, parts and wrist targets (pistolHold).
 const bool pistol=!fists&&heldActor<0&&!game.takedownActive()&&game.activeFirearm()==WeaponId::Handgun;
 // The MAC-11: its own rig (macRig()); none of the shotgun's or the pistol's hold applies to it.
 const bool rifleRig=game.activeFirearm()==WeaponId::Sniper;m_fpRifleActive=rifleRig;
 const bool macGun=!fists&&heldActor<0&&!game.takedownActive()&&!locker&&(game.activeFirearm()==WeaponId::MachinePistol||rifleRig);
 PistolHold hold;if(pistol){hold=pistolHold(game);rightWrist=hold.wrist[0];leftWrist=hold.wrist[1];}
 Point3 armCenter=kArmsRigCenter,armOffset=fists?Point3{0,-.22f,.30f}:pistol?pistolArmOffset():shotgun.arms;
 const float armScale=kViewModelScale*(fists||pistol?1.f:shotgun.scale);auto fromRig=[&](Point3 rig){auto p=(rig-armCenter)*armScale;p.x=-p.x;return p+armOffset;};
 if(!m_poseReady)prepareViewModel(game);
 // The shotgun on the pack's authored rig: its clips carry the arms and the gun.
 const bool fpShotgun=!fists&&!pistol&&!macGun&&heldActor<0&&!game.takedownActive()&&!locker&&m_fpShotgunPosed;
 const bool fpMac=macGun&&m_fpMacPosed;
 // The pack framed its clips for a 90-degree lens; ours is 75, so the aimed
 // clips sit too close. Push the whole assembly back along the view while
 // aiming (the sights stay on the crosshair line). RAWMETAL_FP_PUSH "hip aim".
 {static const float hipPush=[]{float h=0,a=0;if(const char*e=std::getenv("RAWMETAL_FP_PUSH"))std::sscanf(e,"%f",&h);return h;}();
  static const float aimPush=[]{float h=0,a=0;if(const char*e=std::getenv("RAWMETAL_FP_PUSH"))std::sscanf(e,"%f %f",&h,&a);return a;}();
  static const float aimDrop=[]{float h,a,d=.02f;if(const char*e=std::getenv("RAWMETAL_FP_PUSH"))std::sscanf(e,"%f %f %f",&h,&a,&d);return d;}();
  const float t=game.aimBlend(),k=t*t*(3-2*t);m_fpPush=hipPush+(aimPush-hipPush)*k;m_fpDrop=aimDrop*k;
  // The MAC-11's aimed clip holds its front sight 12 mm over the line of sight (the bake's AIM line): lower it onto it.
  // Its receiver and folded stock reach 11 cm behind the grip, where the pack's pistol ends at 3: the whole
  // assembly goes out along the view so the gun sits at the pistol's distance (mac11.hip_push, mac11.aim_push).
  if(macGun){const float hip=rifleRig?tune("sniper.hip_push",0.f):tune("mac11.hip_push",.07f),aim=rifleRig?tune("sniper.aim_push",0.f):tune("mac11.aim_push",.09f);m_fpPush=hip+(aim-hip)*k;m_fpDrop=(rifleRig?tune("sniper.aim_drop",-.0016f):tune("mac11.aim_drop",.012f))*k;}}
 if(!fists&&!pistol&&!fpShotgun&&!macGun){rightWrist=m_shotgunTarget[0];leftWrist=m_shotgunTarget[1];}   // fitted this frame
 // The MAC-11 in the hands: the clip's pose, and over it each round's kick (a
 // sharp muzzle rise about the grip, a short shove back), the burst's creep up as
 // the spread blooms, and the mouse's sway (Game::updateWeaponMotion), all about
 // the grip. The clips carry the bob, the run and the aim.
 Point3 macPivot{};float macPitch=0,macYaw=0,macRoll=0,macBack=0,macRise=0,macLeft=0;
 if(fpMac){macPivot=rifleRig?fpMacPoint({0,-.08f,-.06f},0):fpMacPoint({0,-.04f,0},0);
  const float age=game.shotAge(),kick=game.weaponKick();const bool shot=kick>0&&kick+3.f*age>.97f&&!game.reloading();
  float rise=0;if(shot)rise=age<.018f?age/.018f:std::exp(-(age-.018f)/.045f);
  const float aimK=1-.45f*game.aimBlend(),bloom=rifleRig?0.f:game.spreadBloom();   // a bolt-action does not bloom: its recoil is the clip's
  const float heavy=rifleRig?.55f:1.f;macPitch=-(.075f*rise+bloom*1.4f)*aimK*heavy;macBack=(.022f*rise+bloom*.25f)*aimK*heavy;macRise=bloom*.35f*aimK;
  macRoll=(std::fmod(std::floor(age<1?game.elapsed()*18.f:0.f),2.f)<1?.012f:-.012f)*rise;
  const float swayK=1-.6f*game.aimBlend();macYaw=motion.yaw*swayK;macPitch+=(motion.pitch-kick*.065f)*swayK;
  // A reload is worked higher and nearer the middle than the pack's pistol: the MAC-11's long magazine
  // otherwise leaves and comes back below the bottom of the frame (mac11.reload_lift).
  if(game.reloading()&&!rifleRig){const float p=game.reloadProgress(),in=std::clamp(p/.12f,0.f,1.f),out=std::clamp((1-p)/.12f,0.f,1.f),e=in*in*(3-2*in)*out*out*(3-2*out);
   macRise+=tune("mac11.reload_lift",.025f)*e;macLeft=tune("mac11.reload_in",.04f)*e;}
  }
 auto macMotion=[&](Point3 p){p=p-macPivot;
  float y=p.y*std::cos(macPitch)+p.z*std::sin(macPitch),z=-p.y*std::sin(macPitch)+p.z*std::cos(macPitch);p={p.x,y,z};
  const float x=p.x*std::cos(macYaw)+p.z*std::sin(macYaw);z=-p.x*std::sin(macYaw)+p.z*std::cos(macYaw);p={x,p.y,z};
  const float rx=p.x*std::cos(macRoll)-p.y*std::sin(macRoll),ry=p.x*std::sin(macRoll)+p.y*std::cos(macRoll);
  return Point3{rx-macLeft,ry+macRise,p.z-macBack}+macPivot;};
 const bool authoredAssembly=heldActor>=0||locker||fpShotgun;
 const float rollCos=std::cos(motion.roll),rollSin=std::sin(motion.roll);
 // The pistol tips down first (pistolHold) and drops late, so a switch shows it.
 const float drop=pistol?game.holster()*game.holster():game.holster();
 const float verticalOffset=fists?(game.guarding()?.08f:-.04f)+motion.bob:-drop*.85f;
 auto assembly=[&](Point3 p){
  if(authoredAssembly)return p;
  if(fpMac)return macMotion(p);
  return Point3{p.x*rollCos-p.y*rollSin,p.x*rollSin+p.y*rollCos+verticalOffset,p.z};};
 m_gripError=0;
 if(heldActor>=0||game.takedownActive()||locker){auto grips=locker?lockerGrips:game.takedownActive()?game.takedownGrips():game.heldNpcGrips();for(int side=0;side<2;++side){auto delta=fromRig(armsMesh().bonePosition(side?"hand.L":"hand.R"))-cameraPoint(grips[side],game);m_gripError=std::max(m_gripError,std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z));}}
 // A pistol's support hand off the gun (at the belt in a reload) is free.
 for(int side=0;side<2&&!fists&&!fpShotgun&&!macGun;++side){if(side&&pistol&&!hold.support)continue;auto p=fromRig(armsMesh().bonePosition(side?"hand.L":"hand.R"));
  auto d=p-(side?leftWrist:rightWrist);m_gripError=std::max(m_gripError,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z));
 }
 // A wrist on its target is not yet a hand on the pistol, so measure the
 // fingers too (metres): the trigger finger's tip joint at the trigger, and
 // each gripping hand's middle finger from the grip's axis, butt to tang.
 m_pistolContact=0;
 if(pistol){auto metres=[](Point3 d){return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z)/kViewModelScale;};
  const Point3 butt=hold.point({0,-.072f,-.024f}),tang=hold.point({0,-.005f,-.004f}),along=tang-butt;
  auto fromAxis=[&](Point3 p){Point3 d=p-butt;float t=std::clamp((d.x*along.x+d.y*along.y+d.z*along.z)/std::max(1e-9f,along.x*along.x+along.y*along.y+along.z*along.z),0.f,1.f);return metres(d-along*t);};
  auto bone=[&](const char*name){return fromRig(armsMesh().bonePosition(name));};
  m_pistolContact=std::max(metres(bone("f_index.03.R")-hold.point({0,.002f,.034f})),fromAxis(bone("f_middle.02.R")));
  if(hold.support)m_pistolContact=std::max(m_pistolContact,fromAxis(bone("f_middle.02.L")));}
 m_shotgunContact={};
 if(fpShotgun){
  // Measured on the authored pose (metres): left fingertips from the pump's
  // axis, right from the stock wrist's, the right index from the trigger blade.
  auto view=[&](const char*n){auto p=shotgunRig().bonePosition(n);return Point3{p.x,p.y-m_fpDrop,-p.z+m_fpPush};};
  auto fromLine=[&](Point3 p,Point3 a,Point3 b){Point3 ab=b-a,d=p-a;float t=std::clamp((d.x*ab.x+d.y*ab.y+d.z*ab.z)/std::max(1e-9f,ab.x*ab.x+ab.y*ab.y+ab.z*ab.z),0.f,1.f);Point3 q=d-ab*t;return std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z);};
  const Point3 pumpA=fpShotgunPoint({-.064f,1.22f,-3.0f},true),pumpB=fpShotgunPoint({-.064f,1.22f,-1.5f},true),wristA=fpShotgunPoint({-.064f,1.25f,1.0f},false),wristB=fpShotgunPoint({-.064f,1.15f,1.5f},false),blade=fpShotgunPoint({-.064f,1.0f,.45f},false);
  float left=0,right=0;for(const char*f:{"index_03_l","middle_03_l","ring_03_l","pinky_03_l"})left+=fromLine(view(f),pumpA,pumpB);
  for(const char*f:{"middle_03_r","ring_03_r","pinky_03_r"})right+=fromLine(view(f),wristA,wristB);
  Point3 d=view("index_03_r")-blade;m_shotgunContact={left/4,right/3,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z)};
 }else if(!fists&&!pistol&&!macGun&&heldActor<0&&!game.takedownActive()&&!locker){
  // Parts measured from the Remington (its own coordinates): the pump's wood
  // on its axis, the stock's narrow wrist on its axis, the trigger blade.
  auto at=[&](Point3 source,bool pump){return animated(gunLocal(pump?source+Point3{0,0,motion.bolt/gunScale}:source));};
  const float unit=kViewModelScale*shotgun.scale;
  auto fromLine=[&](Point3 p,Point3 a,Point3 b){Point3 ab=b-a,d=p-a;float t=std::clamp((d.x*ab.x+d.y*ab.y+d.z*ab.z)/std::max(1e-9f,ab.x*ab.x+ab.y*ab.y+ab.z*ab.z),0.f,1.f);Point3 q=d-ab*t;return std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z)/unit;};
  auto bone=[&](const char*name){return fromRig(armsMesh().bonePosition(name));};
  const Point3 pumpA=at({-.064f,1.22f,-3.0f},true),pumpB=at({-.064f,1.22f,-1.5f},true),wristA=at({-.064f,1.25f,1.0f},false),wristB=at({-.064f,1.15f,1.5f},false),blade=at({-.064f,1.0f,.45f},false);
  float left=0,right=0;for(const char*f:{"f_index.03","f_middle.03","f_ring.03","f_pinky.03"}){left+=fromLine(bone((std::string(f)+".L").c_str()),pumpA,pumpB);}
  for(const char*f:{"f_middle.03","f_ring.03","f_pinky.03"}){right+=fromLine(bone((std::string(f)+".R").c_str()),wristA,wristB);}
  Point3 d=bone("f_index.03.R")-blade;m_shotgunContact={left/4,right/3,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z)/unit};}
 // In true darkness the hands lose the room fill and floor too: only lamps,
 // the torch lens and the shot (longer and brighter there) show them.
 const float darkness=ownDarkness(game),handFloor=1.f-darkness;
 NormalLighting roomLights;float roomAmbient=std::max(.10f*lookAmbient(),game.world().definition().ambient*.55f*lookAmbient())*handFloor;
 const auto&player=m_view;Point3 receiver{player.pos.x,player.pos.y,player.z+player.eye};
 for(const auto&source:game.world().lights()){
  auto delta=game.lampAt(source)-receiver;float d2=delta.x*delta.x+delta.y*delta.y+delta.z*delta.z;float weight=source.reach(delta,d2/(lookLampReach()*lookLampReach()))*lookLampPunch()*(source.switchable()?game.lampPower(source):1.f);if(d2<.001f||weight<=0)continue;
  // A lamp that cannot enter the existing top two cannot affect the result.
  // Reject it before tracing its shadow; retain source order and exact ties.
  int slot=weight>roomLights.weights[0]?0:1;if(weight<=roomLights.weights[slot])continue;
  auto target=source.shadowTarget();if(!game.world().lightRayClear(player.pos,receiver.z,{target.x,target.y},target.z))continue;
  if(slot==0){roomLights.weights[1]=roomLights.weights[0];roomLights.directions[1]=roomLights.directions[0];}
  roomLights.weights[slot]=weight;roomLights.directions[slot]=cameraPoint(receiver+delta*(1.f/std::sqrt(d2)),game);
 }
 // The torch's frame, fixed before anything draws so the faces that carry it
 // (the gun; empty-handed, the left forearm) can measure its bracket. It rides
 // whatever places the gun this frame: the pack's baked clips (fpShotgunPoint),
 // the pistol's hold, or the procedural shotgun, along that gun's own axes.
 const bool torch=game.hasFlashlight();
 auto unit=[](Point3 p){return p*(1.f/std::sqrt(std::max(.000001f,p.x*p.x+p.y*p.y+p.z*p.z)));};
 Point3 torchAxis{0,0,1},torchSide{1,0,0},torchUp{0,1,0},torchMount{},torchForearm{},torchAnchor{};
 float torchScale=fists?.60f:pistol?.45f:.68f,torchSize=1.f,torchReach=.016f,torchSeat=.010f,torchWidth=.007f;
 if(torch){
  if(pistol){
   // The pistol carries it under the barrel ahead of the guard, its clamp up
   // into the dust cover: side points away from the gun, down.
   torchAxis=unit(hold.axis[2]);torchSide=unit(hold.axis[1])*-1.f;torchUp=unit(cross3(torchAxis,torchSide));torchMount=hold.point({0.f,0.f,.125f});}
  else if(macGun){
   // The MAC-11 the same: under the barrel's shroud ahead of the trigger guard.
   const Point3 o=fpMacPoint({0,0,0},0);torchAxis=unit(fpMacPoint({0,0,1},0)-o);torchSide=unit(fpMacPoint({0,-1,0},0)-o);torchUp=unit(cross3(torchAxis,torchSide));
   torchMount=rifleRig?fpMacPoint({0.f,-.085f,.42f},0):fpMacPoint({0.f,-.004f,.118f},0);torchScale=.42f;}
  else if(fists){
   auto wrist=fromRig(armsMesh().bonePosition("hand.L")),elbow=fromRig(armsMesh().bonePosition("forearm.L"));
   torchAxis=unit(wrist-elbow);torchSide=unit(cross3(std::fabs(torchAxis.y)>.95f?Point3{0,0,1}:Point3{0,1,0},torchAxis));torchUp=unit(cross3(torchAxis,torchSide));
   // Anchor beside the visible wrist, not the elbow that leaves the desktop
   // frustum in the guard pose. The inboard saddle keeps the fist clear.
   torchForearm=wrist-torchAxis*.025f;torchMount=wrist+torchAxis*.035f+torchSide*.105f+torchUp*.025f;}
  else{
   // The shotgun: on the receiver's right face at bore height, its lens just
   // short of the pump (the model's muzzle is -z; the pump's wood runs -3.0 to
   // -1.5), in the imported gun's coordinates carried by the map that draws the
   // gun this frame. The face is read from the gun's own receiver and stock
   // vertices there. The baked clips hold the Remington at their own size: the
   // torch scales with it.
   float face=-1e9f;for(const auto&t:m_weaponMesh.triangles){if(t.part==2||t.part==3)continue;for(const auto&v:t.v)if(v.p.z>-1.4f&&v.p.z<-.6f&&v.p.y>.95f&&v.p.y<1.5f)face=std::max(face,v.p.x);}
   const Point3 rail{face>-1e8f?face:.25f,1.22f,-1.f};
   auto carry=[&](Point3 source){return fpShotgun?fpShotgunPoint(source,false):gunLocal(source);};
   const Point3 seat=carry(rail),bore=carry(rail+Point3{0,0,-1})-seat,right=carry(rail+Point3{1,0,0})-seat;
   torchSize=std::sqrt(bore.x*bore.x+bore.y*bore.y+bore.z*bore.z)/gunScale;
   torchAxis=unit(bore);torchSide=unit(right-torchAxis*(right.x*torchAxis.x+right.y*torchAxis.y+right.z*torchAxis.z));torchUp=unit(cross3(torchAxis,torchSide));
   // The housing stands a centimetre off the face; its brackets run from inside
   // the housing to just into the receiver.
   const float housing=.033f*torchScale*torchSize,standoff=.010f*torchSize;
   torchMount=seat+torchSide*(housing+standoff);torchReach=housing+standoff+.004f*torchSize;torchSeat=housing*.7f;torchWidth=.015f*torchSize;}
  torchScale*=torchSize;}
 // Into the view as the carrier's own faces go: the clips, the hold and the
 // fists are placed already; the procedural shotgun still turns with its motion.
 auto torchView=[&](Point3 p){return assembly(fists||pistol||fpShotgun||macGun?p:animated(p));};
 // What must touch the carrier: the rear bracket's inner end, or the saddle's back.
 if(torch)torchAnchor=torchView(fists?torchForearm+torchUp*.025f:torchMount+torchAxis*(-.055f*torchScale)-torchSide*torchReach);
 float torchGap=torch?1e9f:-1.f;bool carrier=false;   // carrier: the faces drawing now hold the torch
 auto noteCarrier=[&](const MeshTriangle&face){
  // The anchor's distance from this face (closest point on a triangle).
  auto dot=[](Point3 u,Point3 v){return u.x*v.x+u.y*v.y+u.z*v.z;};
  const Point3 a=face.v[0].p,b=face.v[1].p,c=face.v[2].p,p=torchAnchor,ab=b-a,ac=c-a,ap=p-a;Point3 q;
  const float d1=dot(ab,ap),d2=dot(ac,ap),d3=dot(ab,p-b),d4=dot(ac,p-b),d5=dot(ab,p-c),d6=dot(ac,p-c),vc=d1*d4-d3*d2,vb=d5*d2-d1*d6,va=d3*d6-d5*d4;
  if(d1<=0&&d2<=0)q=a;else if(d3>=0&&d4<=d3)q=b;else if(d6>=0&&d5<=d6)q=c;
  else if(vc<=0&&d1>=0&&d3<=0)q=a+ab*(d1/(d1-d3));else if(vb<=0&&d2>=0&&d6<=0)q=a+ac*(d2/(d2-d6));
  else if(va<=0&&d4-d3>=0&&d5-d6>=0)q=b+(c-b)*((d4-d3)/((d4-d3)+(d5-d6)));
  else{const float s=1.f/std::max(1e-12f,va+vb+vc);q=a+ab*(vb*s)+ac*(vc*s);}
  const Point3 d=p-q;torchGap=std::min(torchGap,std::sqrt(dot(d,d)));};
 const float cy=std::cos(m_view.angle),sy=std::sin(m_view.angle);
 const float cp=std::cos(m_view.pitch/140.f),sp=std::sin(m_view.pitch/140.f);
 const float flashLight=game.muzzleFlash()*.65f;
 const float minHandLight=.10f*lookAmbient()*handFloor;
 const bool handsInside=game.world().inHollow(receiver);
 auto shade=[&](MeshTriangle face,const Texture&texture){
   for(auto&v:face.v)v.p=assembly(v.p);
   if(carrier&&torch)noteCarrier(face);
   if(m_inspectRig)for(auto&v:face.v)v.p=inspectionPoint(v.p);
   Point3 n=cross3(face.v[1].p-face.v[0].p,face.v[2].p-face.v[0].p);float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
   if(len>.00001f)n=n*(1.f/len);if(n.x*face.v[0].p.x+n.y*face.v[0].p.y+n.z*face.v[0].p.z>0)n=n*-1.f;
   float light=roomAmbient;for(int i=0;i<2;++i){auto l=roomLights.directions[i];light+=roomLights.weights[i]*std::max(0.f,n.x*l.x+n.y*l.y+n.z*l.z);}
   if(m_handLightReady&&!m_inspectRig){
    // Lit as the world lights her body: the face's normal turned into the world
    // and given the brightness of the probe side it faces.
    const Point3 out=n;const float forward=out.z*cp-out.y*sp;const Point3 world{-out.x*sy+forward*cy,out.x*cy+forward*sy,out.y*cp+out.z*sp};
    const auto weights=exteriorLightingWeights(m_handNormals,world);light=0;
    for(size_t i=0;i<6;++i)light+=m_handLight[i]*weights[i]*handFloor;}
   const float faceLight=std::clamp(light+flashLight,minHandLight,2.5f);
   for(auto&v:face.v)v.light=faceLight;
   if(handsInside)m_triangleAir.fill(receiver.z+4096.f);   // (or the gun glows the colour of the room outside)
   triangle3D(face.v[0],face.v[1],face.v[2],texture,1.f,&roomLights);
 };
 auto draw=[&](Mesh&mesh,const Texture&texture,bool arms){
  for(auto face:mesh.triangles){
   // The spent shell (part 3) is never drawn on the gun: the pump throws a real one (Game::ejectCasing, Casings.cpp).
   if(!arms&&&mesh==&m_weaponMesh&&face.part==3)continue;
   if(&mesh==&m_handgunMesh&&face.part==5&&hold.magazine==3)continue;
   for(auto&v:face.v){
    if(arms)v.p=fromRig(v.p);
    // The pistol's parts: slide (4), magazine (5), hammer (6) and trigger (7).
    else if(&mesh==&m_handgunMesh){auto p=v.p;
     if(face.part==4)p.z-=hold.slide;
     else if(face.part==5)p=p+kPistolWell*hold.magazineDrop;
     else if(face.part==6){auto q=p-kPistolHammerPivot;const float c=std::cos(hold.hammer),sn=std::sin(hold.hammer);p=Point3{q.x,q.y*c+q.z*sn,-q.y*sn+q.z*c}+kPistolHammerPivot;}
     else if(face.part==7)p.z-=hold.trigger;
     v.p=hold.point(p);if(face.part==5&&hold.magazine==2)v.p=v.p+hold.magazineShift;}
    else{
     auto local=gunLocal(face.part==2?v.p+Point3{0,0,motion.bolt/gunScale}:v.p);   // the pump slides along the bore
     v.p=animated(local);
    }
   }
   const int claire=arms?claireMaterial(armsMesh(),face.part):-1;
   carrier=arms?fists:&mesh==&m_handgunMesh||(face.part!=2&&face.part!=3);   // the shotgun's receiver and stock, not its pump
   shade(face,claire>=0?(*armTextures)[size_t(claire)]:texture);
  }
 };
 if(fpShotgun){
  for(auto face:shotgunRig().triangles){for(auto&v:face.v)v.p=Point3{v.p.x,v.p.y-m_fpDrop,-v.p.z+m_fpPush};
   const int claire=claireMaterial(shotgunRig(),face.part);shade(face,claire>=0?(*armTextures)[size_t(claire)]:m_arms);}
  // The sniper rifle rides the same baked points as the Remington (its model is fitted into the Remington's frame).
  const bool rifle=game.activeFirearm()==WeaponId::Sniper;const Mesh& longGun=rifle?m_sniperMesh:m_weaponMesh;
  const auto receiverAttachment=weaponAttachment(shotgunRig(),shotgunAttachments[0]);
  const auto pump=rifle?receiverAttachment:weaponAttachment(shotgunRig(),shotgunAttachments[1]);
  for(auto face:longGun.triangles){
   if(!rifle&&face.part==3)continue;   // the spent shell flies as a real case (Casings.cpp)
   const auto& attachment=!rifle&&face.part==2?pump:receiverAttachment;
   for(auto&v:face.v)v.p=attachment.viewPoint(v.p,m_fpDrop,m_fpPush);
   carrier=rifle||face.part!=2;
   shade(face,rifle?m_sniperTexture:m_weaponTexture);
  }
 }else if(macGun){
  // The MAC-11: her arms on the clip, the gun on its baked frame. The magazine
  // rides the pack's magazine in a reload; the knob (part 9) is the pack's slide
  // in a reload from empty, otherwise on the frame, run back by each round's bolt
  // and held back on an empty magazine.
  m_macReport={};
  if(fpMac){
   const Mesh& gunMesh=rifleRig?m_sniperFpMesh:m_macMesh;const Texture& gunSkin=rifleRig?m_sniperTexture:m_macTexture;
   // The scope's lens: a coated disc, dark blue-violet, nearly opaque and mirror-finished (Material::Glass at full gloss), so the GPU's probes
   // reflect the room in it as the crossbow's lens in Half-Life 2 does. A thin dark rim, a little brighter at the centre. No reticle here: the
   // reticle is the tube view's (SoftwareRenderer, shouldered).
   static const Texture scopeLens=[]{constexpr int N=64;Texture t{N,N,std::vector<std::uint32_t>(N*N)};
    for(int y=0;y<N;++y)for(int x=0;x<N;++x){const float fx=(x+.5f)/N*2-1,fy=(y+.5f)/N*2-1,r=std::sqrt(fx*fx+fy*fy);
     const float centre=std::clamp(1.f-r,0.f,1.f);   // a little lighter toward the middle
     const unsigned cr=unsigned(26+22*centre),cg=unsigned(34+28*centre),cb=unsigned(64+46*centre);
     unsigned a=240;if(r>.86f){const float k=std::clamp((r-.86f)/.12f,0.f,1.f);a=unsigned(240+15*k);}   // the rim, near black
     const unsigned rr=r>.9f?10u:cr,gg=r>.9f?10u:cg,bb=r>.9f?14u:cb;
     t.pixels[size_t(y)*N+size_t(x)]=(a<<24)|(rr<<16)|(gg<<8)|bb;}
    t.transparent=true;SoftwareRenderer::applyMaterial(t,int(Material::Glass),"scope lens");t.glossStrength=.3f;return t;}();
   const bool reloading=game.reloading(),empty=reloading&&game.emptyReload(),boltOnClip=reloading&&(empty||rifleRig);
   const float age=game.shotAge(),kick=game.weaponKick();const bool shot=kick>0&&kick+3.f*age>.97f&&!reloading;
   float knob=0;if(shot&&age<.05f)knob=age<.018f?age/.018f:1-(age-.018f)/.032f;
   if(game.slideLocked()&&!reloading)knob=1;
   const float knobTravel=.04f*std::clamp(knob,0.f,1.f);   // (the rifle's bolt is the clip's own: its knob points carry the lift and the pull)
   // The pack's hand cups its pistol magazine's base; the MAC-11's is 10 cm longer below the grip. Out of the
   // well it slides up through the hand so the hand holds its base, and back as it goes home.
   const float magOut=reloading?dist3(fpMacPoint({0,0,0},1),fpMacPoint({0,0,0},0)):0.f,magSlide=rifleRig?0.f:.10f*std::clamp((magOut-.02f)/.12f,0.f,1.f);
   const auto receiverAttachment=weaponAttachment(fpRig(),sidearmAttachments[0]);
   const auto magazine=reloading?weaponAttachment(fpRig(),sidearmAttachments[1]):receiverAttachment;
   const auto bolt=boltOnClip||rifleRig?weaponAttachment(fpRig(),sidearmAttachments[2]):receiverAttachment;
   auto magPoint=[&](Point3 q){return magazine.viewPoint({q.x,q.y+magSlide,q.z},m_fpDrop,m_fpPush);};
   for(auto face:fpRig().triangles){for(auto&v:face.v)v.p=Point3{v.p.x,v.p.y-m_fpDrop,-v.p.z+m_fpPush};
    const int claire=claireMaterial(fpRig(),face.part);shade(face,claire>=0?(*armTextures)[size_t(claire)]:m_arms);}
   for(auto face:gunMesh.triangles){
    // The scope's flat lens caps (eyepiece and objective: faces square to the bore, in the scope's tube) are glass in every pose: a faint
    // tint over a fine, faint reticle, so the view reads through the scope and the disc is never a black plate.
    const bool lens=rifleRig&&face.part==0&&std::fabs(face.v[0].p.z-face.v[1].p.z)<1e-4f&&std::fabs(face.v[1].p.z-face.v[2].p.z)<1e-4f&&face.v[0].p.z>-.02f&&face.v[0].p.z<.30f&&face.v[0].p.y>-.03f&&face.v[1].p.y>-.03f&&face.v[2].p.y>-.03f;
    if(lens){const float R=(face.v[0].p.z<.15f?.0165f:.0215f)*2.f/.96f;for(auto&v:face.v){v.u=.5f+v.p.x/R;v.v=.5f+v.p.y/R;}}   // the cap's own mapping: the lens (eyepiece 16.5 mm, objective 21.5 mm) fills the texture's disc
    for(auto&v:face.v){auto q=v.p;
     if(face.part==9){
      if(!boltOnClip&&!rifleRig)q.z-=knobTravel;
      v.p=bolt.viewPoint(q,m_fpDrop,m_fpPush);
     }else v.p=face.part==8?magPoint(q):receiverAttachment.viewPoint(q,m_fpDrop,m_fpPush);
    }
    carrier=face.part!=8;shade(face,lens?scopeLens:gunSkin);}
   // The rifle's reload: the round the right hand brings to the open action, pinched between thumb and finger, from the pouch up to the port
   // (the clip's frames 17-61, five trips). It lies along the bore: the .308 round (3397), at the length the view model's frame gives it.
   if(rifleRig&&reloading){const auto clip=fpRifleClip(game);
    if(!std::strcmp(clip.name,"reload")){const float k=clip.phase*85.f;
     if(k>=17.f&&k<61.f&&std::fmod(k-17.f,11.f)<5.8f){
      auto rig=[&](const char*n){auto q=fpRig().bonePosition(n);return Point3{q.x,q.y-m_fpDrop,-q.z+m_fpPush};};
      const Point3 centre=(rig("thumb_03_r")+rig("index_03_r"))*.5f,o=fpMacPoint({0,0,0},0);
      const Point3 ax=unit(fpMacPoint({1,0,0},0)-o),ay=unit(fpMacPoint({0,1,0},0)-o),az=unit(fpMacPoint({0,0,1},0)-o);
      for(auto face:m_rifleRoundMesh.triangles){for(auto&v:face.v){const Point3 q=v.p*1.336f;v.p=centre+ax*q.x+ay*q.y+az*q.z;}carrier=true;shade(face,m_brassTexture);}}}}
   // What it drew, for the lab: the magazine's middle and the grip's, the knob, the hands.
   auto view=[&](const char*n){auto q=fpRig().bonePosition(n);return macMotion(Point3{q.x,q.y-m_fpDrop,-q.z+m_fpPush});};
   auto len=[](Point3 d){return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);};
   auto fromLine=[&](Point3 q,Point3 a,Point3 b){Point3 ab=b-a,d=q-a;float t=std::clamp((d.x*ab.x+d.y*ab.y+d.z*ab.z)/std::max(1e-9f,ab.x*ab.x+ab.y*ab.y+ab.z*ab.z),0.f,1.f);return len(d-ab*t);};
   const Point3 magTop=macMotion(magPoint({0,.0196f,0})),magBottom=macMotion(magPoint({0,-.189f,0}));
   const Point3 gripTop=macMotion(fpMacPoint({0,0,0},0)),gripBottom=macMotion(fpMacPoint({0,-.085f,0},0));
   const auto clip=fpMacClip(game);
   m_macReport={true,(magTop+magBottom)*.5f,(gripTop+gripBottom)*.5f,macMotion(fpMacPoint({0,.031f,.165f},0)),empty?len(fpMacPoint({0,.057f,.072f},2)-fpMacPoint({0,.057f,.072f},0)):knobTravel,
    (fromLine(view("middle_01_r"),gripTop,gripBottom)+fromLine(view("ring_01_r"),gripTop,gripBottom))*.5f,fromLine(view("middle_01_l"),magTop,magBottom),clip.name,clip.phase};
  }
 }else{draw(armsMesh(),m_arms,true);if(pistol){draw(m_handgunMesh,m_handgunTexture,false);
   if(game.suppressed()){const auto& can=m_facilityMeshes[model::item_suppressor];const auto middle=(can.minimum+can.maximum)*.5f;carrier=true;
    for(auto face:can.triangles){for(auto& v:face.v){const Point3 q=v.p-middle;v.p=hold.point(kPistolMuzzle+Point3{-q.z,q.y,q.x+.068f});}shade(face,facilityTexture(model::item_suppressor,face.part));}}}
  else if(!fists)draw(m_weaponMesh,m_weaponTexture,false);}
 carrier=false;
 // The pack's slide is an open shell notched for the hammer: run back, its
 // rear shows the hollow inside. A breech face, slide steel, closes it.
 if(pistol&&hold.slide>.001f){const MeshTriangle*steel=nullptr;for(const auto&t:m_handgunMesh.triangles)if(t.part==4){steel=&t;break;}
  if(steel){const float u=steel->v[0].u,v=steel->v[0].v,z=.006f-hold.slide,x=.0125f,y0=.024f,y1=.061f;
   auto corner=[&](float cx,float cy){return MeshVertex{hold.point({cx,cy,z}),u,v};};
   shade({{corner(-x,y0),corner(x,y0),corner(x,y1)},4},m_handgunTexture);shade({{corner(-x,y0),corner(x,y1),corner(-x,y1)},4},m_handgunTexture);}}
 if(torch){
  // A small rail torch on the gun's rail, along the gun's own axes; empty hands
  // keep it strapped to the animated left forearm so neither fist loses its action.
  const Point3 axis=torchAxis,side=torchSide,up=torchUp,mount=torchMount,forearm=torchForearm;
  auto point=[&](Point3 p){p=torchView(p);return m_inspectRig?inspectionPoint(p):p;};
  auto tri=[&](Point3 a,Point3 b,Point3 c,const Texture&texture,float emission=0.f){
   a=point(a);b=point(b);c=point(c);auto normal=unit(cross3(b-a,c-a));
   float light=roomAmbient+.18f*handFloor;for(int i=0;i<2;++i){auto l=roomLights.directions[i];light+=roomLights.weights[i]*std::fabs(normal.x*l.x+normal.y*l.y+normal.z*l.z);}
   light=std::clamp(std::max(light,emission),.25f*handFloor,2.5f);
   triangle3D({a,0,0,light},{b,1,0,light},{c,1,1,light},texture,1.f,&roomLights);
  };
  auto quad=[&](Point3 a,Point3 b,Point3 c,Point3 d,const Texture&texture,float emission=0.f){tri(a,b,c,texture,emission);tri(a,c,d,texture,emission);};
  constexpr int segments=10;
  auto tube=[&](Point3 center,float start,float end,float radiusA,float radiusB,const Texture&texture,float size=1.f){
   for(int i=0;i<segments;++i){float a=float(i)*kPi*2/segments,b=float(i+1)*kPi*2/segments;
    auto radialA=side*std::cos(a)+up*std::sin(a),radialB=side*std::cos(b)+up*std::sin(b);
    quad(center+(axis*start+radialA*radiusA)*size,center+(axis*start+radialB*radiusA)*size,center+(axis*end+radialB*radiusB)*size,center+(axis*end+radialA*radiusB)*size,texture);
   }
  };
  const Texture&rubber=m_rubberTexture,&housing=m_darkMetalTexture,&strap=m_leatherTexture,&identification=m_idFabricTexture,&reflector=m_darkMetalTexture;
  static const Texture lensOff{1,1,{0xff263834u}},lensOn{1,1,{0xffc8dec1u}};
  if(fists){
   for(float z:{-.025f,.025f})tube(forearm,z-.009f,z+.009f,.049f,.049f,strap);
   // A short saddle connects the offset torch to its wrist straps.
   auto back=forearm+up*.025f,edge=mount-up*.016f;
   quad(back-axis*.022f,edge-axis*.022f,edge+axis*.022f,back+axis*.022f,m_panelMetal);
  }
  else{
   // Closed side brackets join the receiver to the outboard housing.
   const float reach=torchReach,seat=torchSeat,width=torchWidth,thick=.009f*torchSize;
   for(float z:{-.055f,.045f}){auto p=mount+axis*(z*torchScale);
    auto a=p-side*reach-up*width,b=p-side*seat-up*width,c=p-side*seat+up*width,d=p-side*reach+up*width;
    quad(a-axis*thick,b-axis*thick,c-axis*thick,d-axis*thick,m_panelMetal);
    quad(d+axis*thick,c+axis*thick,b+axis*thick,a+axis*thick,m_panelMetal);
    quad(a-axis*thick,a+axis*thick,b+axis*thick,b-axis*thick,m_metal);
    quad(d-axis*thick,c-axis*thick,c+axis*thick,d+axis*thick,m_metal);
    tube(mount,z-.009f,z+.009f,.038f,.038f,reflector,torchScale);
   }
  }
  tube(mount,-.096f,-.074f,.028f,.032f,reflector,torchScale);
  tube(mount,-.074f,.071f,.032f,.032f,housing,torchScale);
  tube(mount,-.071f,-.061f,.033f,.033f,identification,torchScale);
  for(float z:{-.034f,-.006f,.022f})tube(mount,z,z+.005f,.034f,.034f,m_panelMetal,torchScale);
  tube(mount,.071f,.096f,.033f,.044f,reflector,torchScale);
  tube(mount,.096f,.118f,.044f,.044f,housing,torchScale);
  tube(mount,.118f,.122f,.044f,.038f,reflector,torchScale);
  for(int i=0;i<segments;++i){float a=float(i)*kPi*2/segments,b=float(i+1)*kPi*2/segments;
   auto radialA=side*std::cos(a)+up*std::sin(a),radialB=side*std::cos(b)+up*std::sin(b);
   tri(mount-axis*(.097f*torchScale),mount+(axis*-.097f+radialB*.028f)*torchScale,mount+(axis*-.097f+radialA*.028f)*torchScale,rubber);
   auto front=mount+axis*(.121f*torchScale);
   quad(front+radialA*(.038f*torchScale),front+radialB*(.038f*torchScale),front+(axis*-.006f+radialB*.029f)*torchScale,front+(axis*-.006f+radialA*.029f)*torchScale,reflector);
   tri(front-axis*(.005f*torchScale),front+(axis*-.005f+radialA*.029f)*torchScale,front+(axis*-.005f+radialB*.029f)*torchScale,game.flashlightOn()?lensOn:lensOff,game.flashlightOn()?1.8f:0.f);
  }
  // The small top switch remains visible from behind the forward-facing bezel.
  auto toggle=mount+(axis*-.045f+up*.035f)*torchScale;
  quad(toggle+(side*-.009f-axis*.012f)*torchScale,toggle+(side*.009f-axis*.012f)*torchScale,toggle+(side*.009f+axis*.012f)*torchScale,toggle+(side*-.009f+axis*.012f)*torchScale,game.flashlightOn()?lensOn:strap,game.flashlightOn()?1.4f:0.f);
 }
 m_torchGap=torch?torchGap/kViewModelScale:-1.f;
 // The source arms end in open shoulder rings. Continue those rings into dark
 // sleeves behind the camera, closing the model rather than exposing its interior.
 const Texture& sleeve=m_leatherTexture;
 for(const auto&ring:fpShotgun?std::vector<std::vector<MeshVertex>>{}:armsMesh().openRings){
  Point3 center{};for(auto v:ring)center=center+fromRig(v.p);center=center*(1.f/float(ring.size()));
  // Only upper-arm openings are extended; small mesh boundaries are left intact.
  float radius=0;for(auto v:ring){auto d=fromRig(v.p)-center;radius=std::max(radius,std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z));}if(radius<.045f)continue;
  auto sleeveEnd=[&](Point3 p){return p+Point3{(p.x<armOffset.x?-.08f:.08f),-.14f,-.7f};};
  auto drawSleeve=[&](Point3 a,Point3 b,Point3 c){a=assembly(a);b=assembly(b);c=assembly(c);if(m_inspectRig){a=inspectionPoint(a);b=inspectionPoint(b);c=inspectionPoint(c);}triangle3D({a,0,0},{b,0,0},{c,0,0},sleeve,.8f);};
  for(size_t i=0;i<ring.size();++i){auto a=fromRig(ring[i].p),b=fromRig(ring[(i+1)%ring.size()].p),A=sleeveEnd(a),B=sleeveEnd(b);
   if(fists)drawSleeve(center,a,b);
   else{drawSleeve(a,b,B);drawSleeve(a,B,A);drawSleeve(sleeveEnd(center),A,B);}
  }
 }
 // Only a real shot (Game::muzzleFlash): a finished reload restarts the shot clock.
 if(game.shotAge()<.10f&&game.muzzleFlash()>0&&!fists&&!m_inspectRig){
  Point3 tip{};int count=0;float flashScale=1;
  if(pistol){tip=hold.point(kPistolMuzzle+Point3{0,0,game.suppressed()?.16f:.012f});count=1;flashScale=game.suppressed()?.14f:.35f;}
  else if(macGun){if(fpMac){tip=rifleRig?fpMacPoint({0,-.03f,.71f},0):fpMacPoint({0,.031f,.178f},0);count=1;flashScale=rifleRig?.5f:.30f;}}
  else for(auto&t:m_weaponMesh.triangles)for(auto&v:t.v)if(v.p.z<m_weaponMesh.minimum.z+gunRange.z*.015f){tip=tip+v.p;++count;}
  if(count){auto center=assembly(pistol||macGun?tip:fpShotgun?fpShotgunPoint(tip*(1.f/count),false):animated(gunLocal(tip*(1.f/count))));float age=game.shotAge(),size=(.13f+std::sin(std::min(1.f,age/.07f)*kPi)*.15f)*flashScale;
   float rotation=std::floor(age*60)*1.7f;Point3 right{std::cos(rotation)*size,std::sin(rotation)*size,0},up{-std::sin(rotation)*size,std::cos(rotation)*size,0};
   float intensity=2.4f*std::max(0.f,1-age/.10f);auto a=center-right-up,b=center+right-up,c=center+right+up,d=center-right+up;
   triangle3D({a,0,1},{b,1,1},{c,1,0},m_muzzleFlash,intensity);triangle3D({a,0,1},{c,1,0},{d,0,0},m_muzzleFlash,intensity);
  }
 }
}
Point3 SoftwareRenderer::inspectionPoint(Point3 p)const{
 p=p-m_inspectCenter;float x=p.x*std::cos(m_inspectYaw)+p.z*std::sin(m_inspectYaw),z=-p.x*std::sin(m_inspectYaw)+p.z*std::cos(m_inspectYaw);
 return {x,p.y*std::cos(m_inspectPitch)-z*std::sin(m_inspectPitch),m_inspectDistance+z*std::cos(m_inspectPitch)+p.y*std::sin(m_inspectPitch)};
}
void SoftwareRenderer::inspectRig(const Game&game,float yaw,float pitch,Point3 center,float distance){
 clear(0xff242529);m_inspectRig=true;m_inspectYaw=yaw;m_inspectPitch=pitch;m_inspectCenter=center;m_inspectDistance=distance;
 drawViewModel(game);
 text(10,10,"RAWMETAL / RIG INSPECTION",0xffeadcbb);
 text(10,m_height-12,game.weaponKick()>.1f?"RECOIL POSE":"IDLE POSE",0xffbdad8d);
 m_inspectRig=false;
}
SoftwareRenderer::ShardLook SoftwareRenderer::shardLook(const Clutter& c)const{
 if(c.kind!=6)return {};
 switch(c.shardOf){
  case ShardOf::Barrel:return {&m_barrelMesh,&m_barrelTexture,true};
  case ShardOf::Ceiling:return {nullptr,&m_dropCeiling,false};
  case ShardOf::Model:if(c.shardModel>=0&&c.shardModel<FacilityModelCount)return {&m_facilityMeshes[size_t(c.shardModel)],&facilityTexture(c.shardModel,0),false};break;
  default:break;}
 return {nullptr,&m_crateTexture,false};
}
}
namespace retro {
bool SoftwareRenderer::benchVrEye(std::ostream& report){
 const bool post=SoftwareRenderer::postProcessing();SoftwareRenderer::setPostProcessing(false);   // VR has no post stage
 struct Place{const char* name;Vec2 at;float angle;int level;};
 const Place places[]={{"Security Office corridor (the VR smoke test's view)",{11.3f,3.5f},1.570796f,0},{"map 0, across the room",{7.5f,12.5f},0.f,0}};
 bool ok=true;report.setf(std::ios::fixed);report.precision(2);
 report<<"One Quest eye (1596 x 1708 at scale 1), headless Vulkan, post-processing off, 4x MSAA (VR uses 2x), mean of 20 frames\n";
 for(const auto&place:places){report<<place.name<<":\n";double full=0;
  for(float scale:{1.f,.9f,.8f,.7f}){const int w=int(1596*scale+.5f),h=int(1708*scale+.5f);
   auto renderer=std::make_unique<SoftwareRenderer>(w,h);if(!renderer->enableHardware()){report<<"  no Vulkan device: "<<renderer->hardwareName()<<'\n';ok=false;break;}
   auto game=Game::mapInspection(place.at,place.angle,0,place.level);game.equipWeapon(WeaponId::Shotgun);
   for(int i=0;i<6;++i)renderer->render(game);
   // The wait for the GPU after the commands are recorded is the GPU's frame (the headless path waits on its
   // fence); recording and the readback's conversion to pixels are CPU work the headset path does not do.
   double gpu=0,record=0;const auto start=std::chrono::steady_clock::now();for(int i=0;i<20;++i){renderer->render(game);if(renderer->m_gpu){const auto t=renderer->m_gpu->finishTimes();record+=t[0];gpu+=t[1];}}
   const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/20;gpu/=20;record/=20;if(scale==1.f)full=gpu;
   report<<"  scale "<<scale<<" ("<<w<<" x "<<h<<"): GPU "<<gpu<<" ms"<<(full>0&&scale<1?" ("+std::to_string(int((1-gpu/full)*100+.5))+" % less than full size)":"")<<", command recording "<<record<<" ms, whole headless frame "<<ms<<" ms\n";}}
 SoftwareRenderer::setPostProcessing(post);return ok;
}
}
