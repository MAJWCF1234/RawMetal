// Feet (world/BipedWalker.h, game/Stride.cpp).
//
// gait-table: measures every stride in every body's clips and writes src/world/GaitData.inc and StandData.inc. Fails when
// what is checked in is not what the meshes say, with the new files beside it to copy over.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "renderer/ClaireOutside.h"
#include "renderer/Limber.h"
#include "world/BipedWalker.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
namespace retro::lab {
namespace {
std::string n4(double v){char b[32];std::snprintf(b,sizeof b,"%.4gf",std::round(v*10000)/10000);std::string s=b;if(s.find('.')==std::string::npos&&s.find('e')==std::string::npos)s.insert(s.size()-1,".");return s;}
constexpr int N=96;
struct Track {std::array<std::array<Point3,N>,2> at{};float tall=1;};
Track sample(Mesh& mesh,const limber::Skin& skin,int clip,bool centred){Track t;t.tall=mesh.maximum.y-mesh.minimum.y;const Point3 c=centred?(mesh.minimum+mesh.maximum)*.5f:Point3{};
 for(int n=0;n<N;++n){mesh.poseCreature(clip,float(n)/N);for(int k=0;k<2;++k){const auto p=limber::footbase(skin,mesh.triangles,k);t.at[size_t(k)][size_t(n)]={(p.x-c.x)/t.tall,(p.y-mesh.minimum.y)/t.tall,(p.z-c.z)/t.tall};}}
 return t;}
// The clip walks on the spot, so the floor runs backwards under it: whatever the low foot does is minus the walk.
bool measure(const Track& t,biped::Gait& g,std::string& why){
 // The speed most of the low frames agree on: a mean is dragged about by the heel coming down and the toe going up.
 std::vector<Vec2> all;for(int k=0;k<2;++k){const auto& a=t.at[size_t(k)];std::vector<float> h;for(const auto& p:a)h.push_back(p.y);std::nth_element(h.begin(),h.begin()+N*55/100,h.end());const float low=h[size_t(N*55/100)];
  for(int n=0;n<N;++n)if(a[size_t(n)].y<=low){const auto p=a[size_t((n+N-4)%N)],q=a[size_t((n+4)%N)];all.push_back({(q.x-p.x)/8,(q.z-p.z)/8});}}
 float fast=0;for(const Vec2 v:all)fast=std::max(fast,length(v));int most=0;Vec2 mode{};
 for(const Vec2 v:all){if(length(v)<.25f*fast)continue;int c=0;Vec2 m{};for(const Vec2 u:all)if(length(u-v)<.15f*length(v)){++c;m=m+u;}if(c>most){most=c;mode=m*(1.f/float(c));}}
 const float vx=-mode.x,vz=-mode.y,pace=std::hypot(vx,vz);g.travelX=vx*N;g.travelZ=vz*N;if(pace*N<.05f){why="goes nowhere";return false;}
 for(int k=0;k<2;++k){const auto& a=t.at[size_t(k)];auto& f=g.foot[size_t(k)];float low=9;for(const auto& p:a)low=std::min(low,p.y);
  const auto world=[&](int n){const auto p=a[size_t(((n%N)+N)%N)];return Point3{p.x+vx*float(n),p.y-low,p.z+vz*float(n)};};
  // In the air: the longest run in which it moves over the floor at a good share of the walk's own pace, or is simply not on
  // it. (A runner's foot is already going backwards when it lands. By speed alone Claire put hers down 20 cm up.)
  std::array<bool,N> air{};for(int n=0;n<N;++n){const auto p=world(n-1),q=world(n+1);air[size_t(n)]=std::hypot(q.x-p.x,q.z-p.z)*.5f>.45f*pace||a[size_t(n)].y-low>.03f;}
  int best=0,from=0;for(int s=0;s<N;++s){if(!air[size_t(s)]||air[size_t((s+N-1)%N)])continue;int l=0,hole=0;for(int n=s;n<s+N;++n){if(air[size_t(n%N)]){l=n-s+1;hole=0;}else if(++hole>2)break;}if(l>best){best=l;from=s;}}
  if(best<N/8||best>N*7/8){why="foot "+std::to_string(k)+" airborne "+std::to_string(best)+"/96";return false;}
  const int a0=from-1,a1=from+best;const Point3 A=world(a0),B=world(a1);const Vec2 d{B.x-A.x,B.z-A.z};const float l=std::max(1e-4f,length(d));f.off=biped::share(float(a0)/N);f.on=biped::share(float(a1)/N);
  const auto home=a[size_t(((a1%N)+N)%N)];f.homeX=home.x;f.homeZ=home.z;
  for(int i=0;i<biped::Knots;++i){const float at=float(a0)+float(a1-a0)*float(i)/float(biped::Knots-1);const int n=int(std::floor(at));const auto p=world(n)+(world(n+1)-world(n))*(at-float(n));const Vec2 e{p.x-A.x,p.z-A.z};
   f.along[size_t(i)]=dot(e,d)/(l*l);f.side[size_t(i)]=dot(e,Vec2{d.y,-d.x})/l;f.lift[size_t(i)]=std::max(0.f,p.y);}
  f.along.front()=0;f.along.back()=1;f.side.front()=f.side.back()=0;f.lift.front()=f.lift.back()=0;}
 why=std::to_string(most)+" of "+std::to_string(all.size())+" agree";return true;}
bool gaitTable(){
 std::ofstream o("gait-table.txt");auto r=std::make_unique<SoftwareRenderer>(160,90);std::ostringstream gaits,stands;bool ok=true;double worst=0;int checked=0;
 const auto off=[&](double a,double b){worst=std::max(worst,std::fabs(a-b));};
 const auto body=[&](int id,Mesh& mesh,const limber::Skin& skin,std::vector<int> moving,std::vector<int> still,bool centred){
  o<<"BODY "<<id<<" ok "<<skin.ok<<" faces "<<mesh.triangles.size()<<" tall "<<mesh.maximum.y-mesh.minimum.y<<'\n';if(!skin.ok||skin.corner.size()!=mesh.triangles.size()*3){o<<"  NO SKIN\n";ok=false;return;}
  for(int clip:still){const auto t=sample(mesh,skin,clip,centred);biped::Stand s{id,clip,{},{}};for(int k=0;k<2;++k){for(const auto& p:t.at[size_t(k)]){s.x[size_t(k)]+=p.x/N;s.z[size_t(k)]+=p.z/N;}}
   stands<<'{'<<id<<','<<clip<<",{"<<n4(s.x[0])<<','<<n4(s.x[1])<<"},{"<<n4(s.z[0])<<','<<n4(s.z[1])<<"}},\n";++checked;
   if(const auto* was=biped::standOf(id,clip))for(int k=0;k<2;++k){off(was->x[size_t(k)],s.x[size_t(k)]);off(was->z[size_t(k)],s.z[size_t(k)]);}else worst=9;}
  for(int clip:moving){biped::Gait g;g.body=id;g.clip=clip;std::string why;if(!measure(sample(mesh,skin,clip,centred),g,why)){o<<"  clip "<<clip<<" NO GAIT: "<<why<<'\n';ok=false;continue;}
   o<<"  clip "<<clip<<" ("<<why<<") travel "<<n4(g.travelX)<<' '<<n4(g.travelZ);for(const auto& f:g.foot)o<<" | off "<<n4(f.off)<<" on "<<n4(f.on)<<" home "<<n4(f.homeX)<<' '<<n4(f.homeZ)<<" high "<<n4(*std::max_element(f.lift.begin(),f.lift.end()));o<<'\n';
   gaits<<'{'<<id<<','<<clip<<','<<n4(g.travelX)<<','<<n4(g.travelZ)<<",{{";for(int k=0;k<2;++k){const auto& f=g.foot[size_t(k)];gaits<<(k?",\n {":"{")<<n4(f.off)<<','<<n4(f.on)<<','<<n4(f.homeX)<<','<<n4(f.homeZ);for(const auto* c:{&f.along,&f.side,&f.lift}){gaits<<",{";for(int i=0;i<biped::Knots;++i)gaits<<(i?",":"")<<n4((*c)[size_t(i)]);gaits<<'}';}gaits<<'}';}gaits<<"}}},\n";++checked;
   if(const auto* was=biped::gaitOf(id,clip)){off(was->travelX,g.travelX);off(was->travelZ,g.travelZ);for(int k=0;k<2;++k){off(was->foot[size_t(k)].homeX,g.foot[size_t(k)].homeX);off(was->foot[size_t(k)].homeZ,g.foot[size_t(k)].homeZ);off(was->foot[size_t(k)].off,g.foot[size_t(k)].off);}}else worst=9;}};
 for(int i=0;i<LabAccess::humanMeshes();++i){auto& mesh=LabAccess::humanMesh(*r,i);body(i,mesh,limber::skinOf(i<6?i:-1-(i-6),LabAccess::humanParts(*r,i),mesh.bindTriangles()),i==14?std::vector<int>{1,8}:std::vector<int>{1},i<6?std::vector<int>{0}:std::vector<int>{0,5},false);}
 using C=ClaireOutside;for(int c=0;c<4;++c){auto& b=r->playerBody(c);if(b.character!=c){o<<"PLAYER "<<c<<" did not load\n";ok=false;continue;}
  body(biped::PlayerFirst+c,*b.mesh,limber::skinOfPlayer(c,b.mesh->bindTriangles()),{1,2,3,4,5,7,8,9,10,13,16,17,18},{C::Idle,C::CrouchIdle,C::AimIdle,C::CrouchAim},true);}
 std::ofstream("GaitData.inc")<<gaits.str();std::ofstream("StandData.inc")<<stands.str();o<<checked<<" measured, furthest from what is checked in "<<worst<<'\n';return ok&&worst<.002;}
const bool gaitTube=add({.name="gait-table",.summary="the strides in every body's clips against world/GaitData.inc (writes a new one)",.needsGpu=true,.standalone=gaitTable});
}
}
