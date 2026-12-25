#include "Handholds.h"
#include "Mesh.h"
#include <algorithm>
#include <cmath>

namespace retro::handholds {
namespace {
float wrapped(float v){return v-std::floor(v);}
float sampled(const std::array<float,Stride::Samples>& a,float phase){const float f=wrapped(phase)*Stride::Samples;const int i=int(f)%Stride::Samples;const float t=f-std::floor(f);return a[size_t(i)]*(1-t)+a[size_t((i+1)%Stride::Samples)]*t;}
}
Stride learn(const Mesh& mesh,const limber::Skin& skin,int clip){
 Stride s;if(!skin.ok||clip>=int(mesh.creatureClipCount()))return s;
 const Point3 middle=(mesh.minimum+mesh.maximum)*.5f;std::vector<Point3> at;const auto& index=mesh.creatureVertexIndices();
 for(int k=0;k<Stride::Samples;++k){mesh.sampleCreatureVertices(clip,float(k)/Stride::Samples,at);
  for(size_t i=0;i<4;++i){const auto& corners=i<2?skin.tip[i]:skin.sole[i-2];Point3 m{};for(int c:corners)m=m+at[index[size_t(c)]];m=m*(1.f/float(corners.size()))-middle;
   auto& l=s.limb[i];l.ahead[size_t(k)]=m.z;l.height[size_t(k)]=m.y;l.side+=m.x/Stride::Samples;}}
 float hands=0;
 for(size_t i=0;i<4;++i){auto& l=s.limb[i];const int far=int(std::max_element(l.ahead.begin(),l.ahead.end())-l.ahead.begin()),near=int(std::min_element(l.ahead.begin(),l.ahead.end())-l.ahead.begin());
  l.down=float(far)/Stride::Samples;l.up=float(near)/Stride::Samples;l.reach=l.ahead[size_t(far)];l.leave=l.ahead[size_t(near)];
  const float stands=std::max(.05f,wrapped(l.up-l.down));float low=0;int n=0;for(int k=0;k<Stride::Samples;++k)if(wrapped(float(k)/Stride::Samples-l.down)<stands){low+=l.height[size_t(k)];++n;}l.rest=low/float(std::max(1,n));
  if(i<2)hands+=(l.reach-l.leave)/stands*.5f;}
 s.length=hands;s.ok=hands>.05f;return s;}
std::array<Hold,4> holds(const Stride& stride,const Chase& line,const World& w,float along,float cycle,float scale){
 std::array<Hold,4> out{};const float gait=along/cycle;
 for(size_t i=0;i<4;++i){const auto& l=stride.limb[i];
  // A place to put it, worked out the way the skinbot does: where it would like, then on whatever is there, and if what is
  // there is a wall or a step up to its chin, nearer in and nearer in again.
  const auto place=[&](float body){
   const float to=body+l.reach*scale;const Point3 mid=line.at(to),way=line.heading(to);const float flat=std::hypot(way.x,way.y);
   const Point3 side=flat>.2f?Point3{-way.y/flat,way.x/flat,0}:Point3{0,0,0};Point3 best=mid;
   for(int in=0;in<4;++in){Point3 p=mid+side*(l.side*scale*(1-.25f*float(in)));
    if(!w.rayClear({mid.x,mid.y},mid.z+.25f,{p.x+side.x*(l.side<0?-.07f:.07f),p.y+side.y*(l.side<0?-.07f:.07f)},mid.z+.25f,false,false))continue;
    if(flat>.5f){const float ground=w.supportBelow(p.x,p.y,mid.z+.4f);if(ground>mid.z+.38f)continue;if(ground>mid.z-.5f)p.z=ground;}
    best=p;break;}
   return best;};
  const float since=wrapped(gait-l.down),stands=std::max(.05f,wrapped(l.up-l.down));const float landed=along-since*cycle;
  if(since<stands){out[i]={place(landed),true};out[i].at.z+=0;continue;}
  // Off the ground: from the place it left to the place it is going, at whatever pace the clip moves it.
  const Point3 from=place(landed),to=place(landed+cycle);const float t=std::clamp((sampled(l.ahead,gait)-l.leave)/std::max(1e-4f,l.reach-l.leave),0.f,1.f);
  Point3 p=from+(to-from)*t;p.z+=std::max(0.f,sampled(l.height,gait)-l.rest)*scale;
  // Over anything in the way between the two.
  for(int k=1;k<4;++k){const Point3 q=from+(to-from)*(float(k)*.25f);const float ground=w.supportBelow(q.x,q.y,std::max(from.z,to.z)+.4f);if(ground<std::max(from.z,to.z)+.38f&&ground>p.z)p.z+=(ground-p.z)*std::sin(t*3.14159265f);}
  out[i]={p,false};}
 return out;}
}
