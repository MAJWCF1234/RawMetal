// Two surfaces in one place. A duct drawn as a model and boxed in with blocks had both its walls on the same plane, and the two
// took turns: stripes, everywhere, and everybody who looked at it called it a texture. So: everything the card is given that
// stands still, every pair of faces that lie on each other and look the same way, and whether a person can stand where it shows.
// flush-*.txt has a line a place, the biggest first.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/ChapterRoutes.h"
#include "renderer/GpuRenderer.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <vector>
namespace retro::lab {
namespace {
using Face=GpuRenderer::StillFace;using P2=std::array<float,2>;
constexpr float Apart=.0015f;
float cross2(P2 a,P2 b,P2 c){return (b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]);}
// What two triangles share, and the middle of it.
float shared(std::array<P2,3> a,std::array<P2,3> b,P2& mid){
 if(cross2(b[0],b[1],b[2])<0)std::swap(b[1],b[2]);std::vector<P2> in(a.begin(),a.end()),out;
 for(int e=0;e<3&&in.size()>=3;++e){const P2 u=b[size_t(e)],v=b[size_t((e+1)%3)];out.clear();
  for(size_t i=0;i<in.size();++i){const P2 p=in[i],q=in[(i+1)%in.size()];const float dp=cross2(u,v,p),dq=cross2(u,v,q);if(dp>=0)out.push_back(p);if((dp>0&&dq<0)||(dp<0&&dq>0)){const float t=dp/(dp-dq);out.push_back({p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t});}}in=out;}
 if(in.size()<3)return 0;float area=0,x=0,y=0;for(size_t i=1;i+1<in.size();++i)area+=std::fabs(cross2(in[0],in[i],in[i+1]))*.5f;for(const auto& p:in)x+=p[0],y+=p[1];mid={x/float(in.size()),y/float(in.size())};return area;}
struct Spot {float area=0,gap=0;Point3 at{},n{};bool seen=false;std::array<int,2> kinds{};std::string who;};
bool flush(int first,int last,const char* name){
 std::ofstream o(std::string(name)+".txt");std::vector<int> rooms;for(int i=0;i<=109;++i)rooms.push_back(i);for(int i=180;i<=204;++i)rooms.push_back(i);
 auto r=std::make_unique<SoftwareRenderer>(320,180);if(!r->enableHardware()){o<<"FAIL no card\n";return false;}int total=0;double metres=0;
 for(int level:rooms){if(level<first||level>last)continue;
  std::mutex lock;std::map<int,std::vector<Face>> slots;
  GpuRenderer::onStillFaces=[&](int slot,const std::vector<Face>& f){std::lock_guard hold(lock);slots[slot]=f;};
  Game g;g.setDeveloperMode(true);LabAccess::loadLevel(g,level);World& w=LabAccess::world(g);const auto ways=waysOut(g,level,rooms);
  std::map<Key,Step> stand;for(const auto& way:ways){auto f=flood(g,w,way.in,way.z);if(f.seen.size()<40)continue;for(const auto& [k,v]:f.seen)stand.try_emplace(k,v.second);}
  std::vector<Step> eyes;for(const auto& [_,s]:stand){bool near_=false;for(const auto& e:eyes)near_|=length(e.at-s.at)<1.6f&&std::fabs(e.z-s.z)<1.2f;if(!near_)eyes.push_back(s);}
  if(eyes.empty())eyes.push_back({LabAccess::player(g).pos,LabAccess::player(g).z,false});
  LabAccess::resetRenderer(*r);for(int i=0;i<16;++i){LabAccess::setCamera(g,eyes[size_t(i)%eyes.size()].at,eyes[size_t(i)%eyes.size()].z,float(i)*.8f,0);r->render(g);}
  GpuRenderer::onStillFaces=nullptr;
  // By which way it looks and how far along that it is, then by the metre.
  const Vec2 zero=g.chunkOffset(level);struct Flat {std::array<P2,3> p;float d;const Face* f;int kind;};std::map<std::array<int,7>,std::vector<Flat>> cells;std::vector<Flat> all;size_t count=0;
  std::map<std::array<int,6>,Spot> spots;
  const auto axes=[](Point3 n,Point3& u,Point3& v){u=std::fabs(n.z)>.7f?Point3{1,0,0}:Point3{-n.y,n.x,0};const float l=std::sqrt(u.x*u.x+u.y*u.y+u.z*u.z);u=u*(1/l);v={n.y*u.z-n.z*u.y,n.z*u.x-n.x*u.z,n.x*u.y-n.y*u.x};};
  const auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
  for(const auto& [slot,list]:slots)for(const auto& f:list){Point3 p[3];for(int k=0;k<3;++k)p[k]={f.p[k][0]-zero.x,f.p[k][1]-zero.y,f.p[k][2]};
   const Point3 mid=(p[0]+p[1]+p[2])*(1/3.f);if(mid.x<-.5f||mid.y<-.5f||mid.x>24.5f||mid.y>24.5f)continue;
   const Point3 a=p[1]-p[0],b=p[2]-p[0];Point3 n{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};const float l=std::sqrt(dot(n,n));if(l<.0004f)continue;n=n*(1/l);if(dot(n,{f.normal[0],f.normal[1],f.normal[2]})<0)n=n*-1;++count;
   // The nearest of a few hundred ways to look, so that two walls that agree agree exactly.
   const Point3 q{std::round(n.x*200)/200,std::round(n.y*200)/200,std::round(n.z*200)/200};const float ql=std::sqrt(dot(q,q));const Point3 m=q*(1/ql);if(dot(m,n)<.99999f&&std::fabs(n.x)<.999f&&std::fabs(n.y)<.999f&&std::fabs(n.z)<.999f&&l<.02f)continue;
   Point3 u,v;axes(m,u,v);Flat flat;flat.d=dot(m,mid);flat.f=&f;flat.kind=slot/WorldChunkCapacity;float x0=1e9f,x1=-1e9f,y0=1e9f,y1=-1e9f;for(int k=0;k<3;++k){flat.p[size_t(k)]={dot(p[k],u),dot(p[k],v)};x0=std::min(x0,flat.p[size_t(k)][0]);x1=std::max(x1,flat.p[size_t(k)][0]);y0=std::min(y0,flat.p[size_t(k)][1]);y1=std::max(y1,flat.p[size_t(k)][1]);}
   const int deep=int(std::floor(flat.d/.01f));
   for(int cx=int(std::floor(x0));cx<=int(std::floor(x1));++cx)for(int cy=int(std::floor(y0));cy<=int(std::floor(y1));++cy)for(int e=-1;e<=1;++e){const std::array<int,7> key{int(std::lround(m.x*200)),int(std::lround(m.y*200)),int(std::lround(m.z*200)),deep+e,cx,cy,0};
     auto& cell=cells[key];{for(const auto& other:cell){if(other.f==&f||std::fabs(other.d-flat.d)>Apart)continue;
       if(other.f->model!=flat.f->model)continue;   // the building and a model: settled, the building stands back (GpuRenderer ModelsAhead)
       P2 at;const float area=shared(flat.p,other.p,at);if(area<.0004f||int(std::floor(at[0]))!=cx||int(std::floor(at[1]))!=cy)continue;
       if(other.f->material==f.material){   // The same paint in the same place, laid the same way, cannot be told apart from itself.
        const auto uv=[&](const Flat& t){const float whole=cross2(t.p[0],t.p[1],t.p[2]),b1=cross2(t.p[0],at,t.p[2])/whole,b2=cross2(t.p[0],t.p[1],at)/whole;return P2{t.f->uv[0][0]+(t.f->uv[1][0]-t.f->uv[0][0])*b1+(t.f->uv[2][0]-t.f->uv[0][0])*b2,t.f->uv[0][1]+(t.f->uv[1][1]-t.f->uv[0][1])*b1+(t.f->uv[2][1]-t.f->uv[0][1])*b2};};
        const P2 s=uv(flat),z=uv(other);const auto off=[](float d){d-=std::round(d);return std::fabs(d);};if(off(s[0]-z[0])<.01f&&off(s[1]-z[1])<.01f)continue;}
       auto& spot=spots[{key[0],key[1],key[2],int(std::floor(flat.d/.02f)),cx,cy}];const Point3 here=u*at[0]+v*at[1]+m*flat.d;if(area>.0004f&&spot.area<area)spot.at=here;spot.area+=area;spot.n=m;spot.kinds={std::min(flat.kind,other.kind),std::max(flat.kind,other.kind)};spot.gap=std::max(spot.gap,std::fabs(other.d-flat.d));}}
     if(e==0)cell.push_back(flat);}
  }
  std::vector<Spot> bad;for(auto& [_,s]:spots){if(s.area<.02f)continue;const Point3 from=s.at+s.n*.05f;
   for(const auto& e:eyes){const float tall=e.low?.42f:1.42f;const Point3 eye{e.at.x,e.at.y,e.z+tall};if(dot(eye-s.at,s.n)<.05f||std::hypot(eye.x-from.x,eye.y-from.y)>14)continue;if(w.rayClear({eye.x,eye.y},eye.z,{from.x,from.y},from.z,false,false)){s.seen=true;break;}}
   if(!s.seen)continue;
   const auto& list=w.structures();for(size_t i=0;i<list.size();++i){const auto& b=list[i];if(s.at.x<b.x1-.01f||s.at.x>b.x2+.01f||s.at.y<b.y1-.01f||s.at.y>b.y2+.01f||s.at.z<b.bottom-.01f||s.at.z>b.top+.01f)continue;s.who+=" block "+std::to_string(i)+" ("+std::to_string(b.material)+")";}
   for(const auto& f:w.fixtures())if(std::fabs(f.position.x-s.at.x)<std::max(f.width,f.depth)*.52f&&std::fabs(f.position.y-s.at.y)<std::max(f.width,f.depth)*.52f){const float z=w.floorHeight(f.position.x,f.position.y)+f.base;if(s.at.z>z-.03f&&s.at.z<z+f.height+.03f)s.who+=" model "+std::to_string(f.model)+"@"+n1(f.position.x,2)+","+n1(f.position.y,2);}
   bad.push_back(s);}
  std::sort(bad.begin(),bad.end(),[](const Spot& a,const Spot& b){return a.area>b.area;});double sum=0;for(const auto& s:bad)sum+=s.area;metres+=sum;total+=int(bad.size());
  o<<level<<": "<<count<<" faces, "<<eyes.size()<<" places stood in, "<<bad.size()<<" places where two of them fight, "<<n1(float(sum),2)<<" m2\n";
  for(const auto& s:bad){char b[160];std::snprintf(b,sizeof b,"  %.2f m2 at %.2f %.2f %.2f facing %.0f %.0f %.0f, %.1f mm apart, %d and %d:",s.area,s.at.x,s.at.y,s.at.z,s.n.x,s.n.y,s.n.z,s.gap*1000,s.kinds[0],s.kinds[1]);o<<b<<s.who<<'\n';}o.flush();}
 o<<(total?"FAIL ":"PASS ")<<total<<" places, "<<n1(float(metres),2)<<" m2\n";return !total;
}
#define FLUSH(id,a,b,text) const bool id=add({.name="flush-" text,.summary="Rooms " #a "-" #b ": two surfaces in one place, where a person can see it",.needsGpu=true,.standalone=[]{return flush(a,b,"flush-" text);}})
FLUSH(f1,0,22,"1");FLUSH(f2,23,45,"2");FLUSH(f3,46,67,"3");FLUSH(f4,68,81,"4");FLUSH(f5,82,95,"5");FLUSH(f6,96,109,"6");FLUSH(f7,180,192,"7");FLUSH(f8,193,204,"8");
#undef FLUSH
}
}
