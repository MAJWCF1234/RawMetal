#include "../../src/renderer/CacheFrustum.h"
#include <algorithm>
#include <cstdio>
#include <random>
int main(){
 std::mt19937 rng(20261211);
 std::uniform_real_distribution<float> u(-1,1);
 int rejected=0,loose=0;
 retro::CacheFrustum frustum;
 for(int n=0;n<200000;++n){
  float yaw=u(rng)*3.142f,pitch=u(rng)*1.571f,aspect=1.9f+u(rng)*1.5f;
  float v[]={u(rng)*2000,u(rng)*2000,u(rng)*120,std::cos(yaw),std::sin(yaw),std::cos(pitch),std::sin(pitch),aspect};
  float h=1.3f+u(rng)*1.1f,jx=u(rng)/80,jy=u(rng)/45;
  std::array<float,6> box;
  for(int k=0;k<3;++k){box[k]=v[k]+u(rng)*75;box[k+3]=box[k]+(u(rng)+1)*(n%3==k?32.f:2.f);}
  frustum.set(v,h,jx,jy,false);
  // Independent oracle: transform eight corners using the vertex shader's
  // equations. A rejection requires a common separating clip plane.
  unsigned common=31;
  for(int corner=0;corner<8;++corner){
   float x=box[(corner&1)?3:0]-v[0],y=box[(corner&2)?4:1]-v[1],z=box[(corner&4)?5:2]-v[2];
   float forward=x*v[3]+y*v[4],depth=forward*v[5]+z*v[6];
   float sx=(-x*v[4]+y*v[3])*h+jx*depth,sy=-(z*v[5]-forward*v[6])*h*aspect+jy*depth;
   common&=unsigned(depth<0)|unsigned(sx<-depth)<<1|unsigned(sx>depth)<<2|unsigned(sy<-depth)<<3|unsigned(sy>depth)<<4;
  }
  if(frustum.outside(box)){if(!common)return 1;++rejected;}
  else if(common)++loose;
  frustum.set(v,h,jx,jy,true);if(frustum.outside(box))return 2;
  frustum.set(v,h,jx,jy,false);if(frustum.outside({2,2,2,1,1,1}))return 3;
 }
 std::printf("200000 boxes, %d culled, %d conservative keeps, zero false rejections\n",rejected,loose);
 return rejected>10000?0:4;
}
