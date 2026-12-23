#pragma once
#include "Mesh.h"
#include "../world/WorldDefinition.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <vector>
namespace retro::eyes {
// Which bodies have eyes that throw a torch back, where they sit and what colour (docs/Systems/dark-vision.md).
// Places are in the mesh as it was modelled, read off the heads by hand. The rest have none worth lighting: the scissor
// fiend's mask has them shut, the mutant and the snatcher have no face to speak of, the Pointer is blind, the machines
// have lamps, and the Transformed used to be people. People do not get this. People have a retina, not a mirror.
struct Set {CreatureKind kind;unsigned colour;float radius;struct Eye {Point3 at;float size=1;};std::vector<Eye> eyes;};
struct Anchor {int face=-1;float b1=0,b2=0,size=1;};
inline constexpr float Reach=38; // metres; the torch itself gives up at fourteen
inline const Set* of(CreatureKind kind,int model){
 static const std::vector<Set> sets{
  // Two headlamps and four little ones, as a hunting spider's.
  {CreatureKind::Huntsman,0xC4FFD0,.036f,{{{-.095f,.755f,.535f}},{{.095f,.755f,.535f}},{{-.070f,.801f,.505f},.5f},{{.070f,.801f,.505f},.5f},{{-.026f,.836f,.50f},.4f},{{.026f,.836f,.50f},.4f}}},
  {CreatureKind::Wasp,0xFF9A3C,.046f,{{{-.11f,1.285f,.80f}},{{.11f,1.285f,.80f}},{{-.147f,1.395f,.72f},.75f},{{.147f,1.395f,.72f},.75f},{{-.055f,1.475f,.68f},.55f},{{.055f,1.475f,.68f},.55f}}},
  {CreatureKind::Warden,0xFF3A28,.050f,{{{-.075f,4.73f,.36f}},{{.135f,4.73f,.36f}}}},
  {CreatureKind::Chimera,0xD6FF6A,.024f,{{{-.172f,1.645f,.755f}},{{.172f,1.645f,.755f}}}}};
 if(model>=0)return nullptr;for(const auto& s:sets)if(s.kind==kind)return &s;return nullptr;}
// The face of the unposed mesh each eye is on: the pose moves the face, the eye goes with it.
inline const std::vector<Anchor>& anchors(const Set& set,const Mesh& mesh){
 static std::mutex guard;static std::map<CreatureKind,std::vector<Anchor>> made;std::lock_guard lock(guard);
 auto found=made.find(set.kind);if(found!=made.end())return found->second;
 std::vector<Anchor> out;const auto& faces=mesh.bindTriangles();
 auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
 for(const auto& e:set.eyes){Anchor best;float nearest=1e9f;
  for(size_t i=0;i<faces.size();++i){const auto& f=faces[i];const Point3 a=f.v[0].p,u=f.v[1].p-a,v=f.v[2].p-a,w=e.at-a;
   const float uu=dot(u,u),uv=dot(u,v),vv=dot(v,v),wu=dot(w,u),wv=dot(w,v),den=uu*vv-uv*uv;if(den<1e-12f)continue;
   float s=std::clamp((wu*vv-wv*uv)/den,0.f,1.f),t=std::clamp((wv*uu-wu*uv)/den,0.f,1.f);if(s+t>1){const float k=1/(s+t);s*=k;t*=k;}
   const Point3 gap=w-u*s-v*t;const float d=dot(gap,gap);if(d<nearest){nearest=d;best={int(i),s,t,e.size};}}
  out.push_back(best);}
 return made.emplace(set.kind,std::move(out)).first->second;}
}
