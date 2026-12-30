#include "Growths.h"
#include "../core/PackedResource.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
namespace retro::growths {
struct Stir {std::vector<Point3> home;std::vector<std::int8_t> frames;int calm=0,upset=0;float calmSeconds=1,upsetSeconds=1,step=0;std::vector<std::uint16_t> corner;int fits=0;};   // fits: 0 not looked at yet, 1 yes, -1 no
namespace {
constexpr int Resource=7346;
std::map<int,Stir>& all(){
 static std::map<int,Stir> bank=[]{std::map<int,Stir> out;const char* off=std::getenv("RM_GROWTHS");if(off&&*off=='0')return out;
  const auto data=loadResource(Resource);size_t at=0;auto take=[&](void* to,size_t n){if(at+n>data.size())return false;std::memcpy(to,data.data()+at,n);at+=n;return true;};
  char magic[4]{};std::uint32_t count=0;if(!take(magic,4)||std::memcmp(magic,"STR1",4)||!take(&count,4)||count>1024)return out;
  while(count--){std::int32_t model=0;std::uint32_t n[3]{};float f[3]{};if(!take(&model,4)||!take(n,12)||!take(f,12)||!n[0]||n[0]>65535||!n[1]||!n[2]||n[1]>512||n[2]>512||!(f[0]>0)||!(f[1]>0))break;
   Stir s;s.calm=int(n[1]);s.upset=int(n[2]);s.calmSeconds=f[0];s.upsetSeconds=f[1];s.step=f[2];s.home.resize(n[0]);s.frames.resize(size_t(n[0])*3*(n[1]+n[2]));
   if(!take(s.home.data(),n[0]*sizeof(Point3))||!take(s.frames.data(),s.frames.size()))break;out.emplace(model,std::move(s));}
  return out;}();
 return bank;}
}
bool moves(int model){const auto& bank=all();return bank.find(model)!=bank.end();}
const Stir* of(int model,const Mesh& mesh){
 auto& bank=all();const auto it=bank.find(model);if(it==bank.end())return nullptr;Stir& s=it->second;static std::mutex lock;std::lock_guard<std::mutex> hold(lock);
 if(!s.fits){s.fits=1;s.corner.reserve(mesh.triangles.size()*3);
  for(const auto& t:mesh.triangles)for(const auto& v:t.v){size_t best=0;float least=1e9f;for(size_t i=0;i<s.home.size();++i){const Point3 d=s.home[i]-v.p;const float q=d.x*d.x+d.y*d.y+d.z*d.z;if(q<least){least=q;best=i;}}
   if(least>.01f*.01f)s.fits=-1;s.corner.push_back(std::uint16_t(best));}}
 return s.fits>0?&s:nullptr;}
void pose(const Stir& s,double seconds,float seed,float amount,float upset,std::vector<Point3>& from){
 const size_t n=s.home.size();from.assign(n,{});
 auto add=[&](int first,int count,float loop,float share){if(share<=0)return;double t=seconds/loop+seed;t=(t-std::floor(t))*count;const int a=std::min(int(t),count-1),b=(a+1)%count;const float u=float(t-a),k=share*s.step;
  const auto* p=s.frames.data()+size_t(first+a)*n*3;const auto* q=s.frames.data()+size_t(first+b)*n*3;
  for(size_t i=0;i<n;++i,p+=3,q+=3){from[i].x+=k*(p[0]+(q[0]-p[0])*u);from[i].y+=k*(p[1]+(q[1]-p[1])*u);from[i].z+=k*(p[2]+(q[2]-p[2])*u);}};
 add(0,s.calm,s.calmSeconds,amount*(1-upset));add(s.calm,s.upset,s.upsetSeconds,amount*upset);}
size_t vertex(const Stir& s,size_t face,int corner){return s.corner[face*3+size_t(corner)];}
}
