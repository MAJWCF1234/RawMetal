#pragma once
#include "../core/Math.h"
#include <algorithm>
#include <cmath>
#include <vector>
// Bent metal: a prop's and a door leaf's dents, in the thing's own frame. They are only looked at: what it collides with
// stays as it was made, which nobody has ever noticed on a drum.
namespace retro {
struct Dent {Point3 at{},in{};float depth=0,radius=0;};   // metres; in: which way it was pushed, a unit
namespace dents {
inline constexpr size_t Most=8;
inline constexpr float DoorDeepest=.075f;
inline float dot(Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float size(Point3 a){return std::sqrt(dot(a,a));}
// One more blow. On or beside an old dent it makes that one worse; the ninth goes into the nearest there is.
inline void strike(std::vector<Dent>& list,Dent d,float deepest){
 d.depth=std::min(d.depth,deepest);Dent* near1=nullptr;float best=1e9f;
 for(auto& o:list){const float away=size(o.at-d.at);if(away<best&&(away<.55f*std::max(o.radius,d.radius)&&dot(o.in,d.in)>.4f||list.size()>=Most)){best=away;near1=&o;}}
 if(!near1){list.push_back(d);return;}
 auto& o=*near1;const float k=d.depth/std::max(1e-4f,d.depth+o.depth);if(best<o.radius)o.at=o.at+(d.at-o.at)*(k*.5f);
 o.depth=std::min(deepest,std::sqrt(o.depth*o.depth+d.depth*d.depth));o.radius=std::min(std::max(o.radius,d.radius)*1.04f,o.radius+.25f);
}
// Where a point of it is now. dark: how far down in a hollow or a crease it sits, 0 to 1, for the light.
inline Point3 bend(const std::vector<Dent>& list,Point3 p,float* dark=nullptr){
 Point3 out=p;float low=0;
 for(const auto& d:list){const Point3 v=p-d.at;const float r=std::max(.02f,d.radius);
  // Creased, not a thumbprint in clay: the edge wanders with the way round.
  const float w=1+.16f*std::sin(v.x*23+v.z*17+d.at.z*9)+.12f*std::sin(v.y*29-v.z*13+d.at.x*7),u=size(v)/(r*w);if(u>=1.35f)continue;
  const float in=u<1?(1-u*u)*(1-u*u):0.f,lip=u>.8f?std::sin((u-.8f)/.55f*kPi)*.14f:0.f;out=out+d.in*(d.depth*(in-lip));low=std::max(low,in*std::min(1.f,d.depth/.035f));}
 if(dark)*dark=low;return out;
}
// Knocked about before anyone got here (battered=): the same dents every time for the same thing in the same place.
inline std::vector<Dent> worn(float x,float y,float z,int much,unsigned seed,bool leaf){
 std::vector<Dent> out;auto roll=[&]{seed=seed*1664525u+1013904223u;return float(seed>>9&0x7fff)/32767.f;};for(int i=0;i<5;++i)roll();
 const int count=much>=2?7:3;const float slim=std::min({x,y,z});
 for(int i=0;i<count;++i){Dent d;const float hard=(much>=2?.55f:.3f)+.45f*roll();
  if(leaf){d.at={x*(.12f+.76f*roll()),0,z*(.1f+.75f*roll())};d.in={0,roll()<.7f?1.f:-1.f,0};d.depth=DoorDeepest*.75f*hard;d.radius=.16f+.2f*roll();}
  else{const int face=int(roll()*4);const float side=face&1?.5f:-.5f,a=roll()-.5f,b=(roll()-.5f)*.9f;d.at=face<2?Point3{x*side,y*a*.7f,z*b}:Point3{x*a*.7f,y*side,z*b};d.in=face<2?Point3{side<0?1.f:-1.f,0,0}:Point3{0,side<0?1.f:-1.f,0};d.depth=slim*.16f*hard;d.radius=std::clamp(slim*(.3f+.3f*roll()),.1f,.4f);}
  strike(out,d,leaf?DoorDeepest:slim*.2f);}
 return out;
}
}
}
