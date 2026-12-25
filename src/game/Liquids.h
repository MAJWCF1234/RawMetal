#pragma once
// Liquid in bottles and jars (Liquids.cpp): a fill level, a kind (its colour, density and how freely it runs), and a
// surface that sloshes, pours, leaks from a hole and spills when the bottle breaks. Held in the prop (Clutter::liquid).
//  - The surface is a plane in the bottle's own frame: its normal is a damped spring toward the way the effective
//    gravity (gravity less the bottle's acceleration) points, the bottle's turn carrying the old surface with it by
//    the liquid's viscosity; where it cuts the bottle is found from the volume (the fill times the inner volume).
//  - The inner volume is the vessel's own turned shape (profileOf): body, shoulder, neck. scene.frag traces the same
//    rings (VesselRings), so what is drawn is what is held. Change one, change the other.
//  - Knocked about it gets choppy (stir), froths (froth) and leaves a film on the glass that runs back down (coat).
//    All three are for looks, settle in seconds and are not saved.
//  - Past the mouth, it pours: out at sqrt(2 g h) through the mouth by the head over it, times the kind's run.
//    A hole (a round through it) leaks the same way while the surface is over it.
//  - Drops fly and land: on standing water they splash into it (WaterFx), on a floor they pool (Game::m_puddles).
//  - Its mass is the bottle's (Clutter::mass), so a full bottle is heavier, sinks deeper and throws shorter.
// An extinguisher's charge is kept here too (Kind::Powder): it sloshes nowhere and is full unless p.fill says less.
// Authored with a CLUTTER record's custom properties: p.liquid=water|oil|chemical and p.fill=0..1.
#include "../core/Math.h"
#include <algorithm>
#include <array>
#include <cstdint>
namespace retro::liquid {
// (Powder is not a liquid. It is a number that goes down, in an extinguisher (Smoke.cpp), and this was already saved and
// already sent, so.)
enum class Kind:int {None=-1,Water=0,Oil=1,Chemical=2,Count=3,Powder=3};
struct Traits {const char* name;float r,g,b,density,run,hertz,damping,follow;float glow;float froths,clings;};
// run: how freely it pours (water 1); hertz, damping: the slosh spring; follow: how much of the bottle's turn the
// surface takes at once (a thick oil turns with its bottle, water stays level and sways). froths: seconds its froth
// lasts; clings: seconds its film takes to run off the glass.
inline constexpr Traits traits[]={{"water",.46f,.66f,.80f,1000,1.f,2.4f,.07f,.25f,0,.7f,2.2f},{"oil",.36f,.22f,.05f,900,.32f,1.5f,.35f,.6f,0,1.5f,16.f},{"chemical",.32f,.92f,.22f,1100,.85f,2.2f,.12f,.3f,.6f,5.f,4.f}};
inline const Traits& of(Kind k){return traits[std::clamp(int(k),0,2)];}
struct State {
 Kind kind=Kind::None;float level=0;                 // fill, 0..1 of the inner volume
 Point3 normal{0,0,1},rate{};float plane=0;          // the surface in the bottle frame: dot(normal, p) = plane; the normal's turning rate
 Point3 hole{};bool holed=false;                     // a round's hole (bottle frame, box metres from its middle)
 Point3 planeN{};float planeLevel=-1;bool settled=false;   // what `plane` was found for
 Point3 lastX{},lastV{};std::array<float,4> lastQ{1,0,0,0};bool primed=false;
 float stir=0,froth=0,coat=0,glug=0;                  // 0..1 choppy, frothy, film on the glass; where in its glug it is
 float pouring=0;                                    // litres a second running out now (mouth and hole)
 bool holds()const{return kind!=Kind::None&&kind!=Kind::Powder;}bool charged()const{return kind==Kind::Powder;}
};
// Can a model hold liquid (bottles, jars)? Its inner volume (m^3) at a size.
bool vessel(int model);
// The inside, turned on a lathe: rings up it, each a height (of the vessel's, from its base) and a radius (of its own).
// Measured off the models, less the glass.
struct Ring {float z,r;};
struct Profile {int shape=0,count=0;Ring ring[5]{};};
inline constexpr Profile profiles[3]={
 {0,5,{{.03f,.90f},{.52f,.90f},{.60f,.53f},{.92f,.31f},{.985f,.31f}}},   // glass_bottle
 {1,4,{{.04f,.90f},{.70f,.92f},{.90f,.70f},{.97f,.72f},{}}},            // med_specimen_jar
 {2,4,{{.04f,.85f},{.80f,.85f},{.84f,.60f},{.97f,.60f},{}}}};           // med_pill_bottle
const Profile& profileOf(int model);
// The same in the bottle's frame (box metres about its middle).
struct Inner {std::array<Ring,5> ring{};int count=0;float r=0,neck=0,bottom=0,top=0;
 float radius(float z)const{for(int i=1;i<count;++i)if(z<=ring[size_t(i)].z||i==count-1){const auto&a=ring[size_t(i-1)],&b=ring[size_t(i)];return a.r+(b.r-a.r)*std::clamp((z-a.z)/std::max(b.z-a.z,1e-6f),0.f,1.f);}return r;}};
Inner innerOf(int model,std::array<float,3> dims);
float capacity(int model,std::array<float,3> dims);
Kind kindNamed(const char* name);
}
