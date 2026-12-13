#pragma once
#include <array>
#include <cmath>

namespace retro {
// World-space planes for the desktop scene.vert projection. Build once
// per view. Keep a metre of slack and widen the four sides by the jitter
// in clip space. Never reject an unset box or either eye of a stereo view.
class CacheFrustum {
 struct Plane {
  std::array<float,3> n{};
  std::array<int,3> positive{};
  float margin=0;
 };
 std::array<Plane,5> planes{};
 std::array<float,3> eye{};
 bool enabled=false;
public:
 void set(const float* view,float focal,float jx,float jy,bool stereo){
  enabled=!stereo&&view[7]>0&&focal>0;
  if(!enabled)return;
  eye={view[0],view[1],view[2]};
  const auto cy=view[3],sy=view[4],cp=view[5],sp=view[6];
  auto plane=[&](int i,float side,float up){
   auto& p=planes[i];const float f=cp-up*sp;
   p.n={cy*f-sy*side,sy*f+cy*side,sp+cp*up};
   for(int j=0;j<3;++j)p.positive[j]=p.n[j]<0?j:j+3;
   p.margin=std::sqrt(1.f+side*side+up*up);
  };
  const float h=focal/(1.f+std::fabs(jx)),v=focal*view[7]/(1.f+std::fabs(jy));
  plane(0,0,0);plane(1,h,0);plane(2,-h,0);plane(3,0,v);plane(4,0,-v);
 }
 bool outside(const std::array<float,6>& b)const{
  if(!enabled||b[0]>b[3]||b[1]>b[4]||b[2]>b[5])return false;
  // The maximum signed distance over the whole box is the sum of the
  // three independent maxima. A straddling box is always retained.
  for(const auto& p:planes){
   const auto& k=p.positive;
   const float support=(b[k[0]]-eye[0])*p.n[0]+(b[k[1]]-eye[1])*p.n[1]+(b[k[2]]-eye[2])*p.n[2];
   if(support < -p.margin)return true;
  }
  return false;
 }
};
}
