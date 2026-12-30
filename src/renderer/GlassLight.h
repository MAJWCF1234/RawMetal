#pragma once
// What coloured glass does to the light that comes through it. The lamps' shadow maps say yes or no and have no opinion
// about red, so the panes close you are kept in a list, and whatever asks how much of a lamp it can see also asks this what
// is in the way. The shaders do the same sums from the same table (scene.frag, shadow.frag: throughGlass).
#include "LeadedGlass.h"
#include <array>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace retro::glasslight {
// A block of glass in the map's own frame. `flat`: which way its picture lies: 0 along x, 1 along y, 2 on its back (a skylight).
struct Pane {Point3 at{},half{};float c=1,s=0;Glaze glaze=Glaze::Clear;int colour=-1;int flat=0;float ru=1,rv=1;float left=1;Point3 tone{1,1,1};};
inline bool colours(int material,Glaze g,int colour){return material==17&&(colour>=0||g==Glaze::Stained);}

inline float linear(float v){return v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);}
// Honest red glass passes a third of the red and nothing else, and a room lit through it is just a dark room. Lift it until
// it reads: the strongest channel goes most of the way to full, and a trace of white gets by.
inline Point3 passed(leaded::Rgb c){
 const float r=linear(c.r),g=linear(c.g),b=linear(c.b),most=std::max({r,g,b,.002f}),keep=std::pow(most,.28f);
 auto one=[&](float v){return (.035f+.965f*v/most)*keep;};return {one(r),one(g),one(b)};}

// A sheet of patterned glass as light sees it: Side x Side spots, each the mean of the glass round it with the lead left out.
inline constexpr int Side=32;
// (The light bake asks from its own thread.)
inline std::recursive_mutex& sheetLock(){static std::recursive_mutex m;return m;}
using Sheet=std::array<std::uint32_t,size_t(Side*Side)>;
inline const Sheet& sheetOf(Glaze g,int colour){
 std::scoped_lock hold(sheetLock());static std::map<std::pair<int,int>,Sheet> made;auto [it,fresh]=made.try_emplace({int(g),colour});if(!fresh)return it->second;
 const auto texels=leaded::sheet(g,colour),lead=leaded::sheet(g,colour,true);constexpr int step=leaded::Side/Side;auto& out=it->second;
 for(int y=0;y<Side;++y)for(int x=0;x<Side;++x){Point3 sum{};float n=0;
  // (A spot that is all lead asks its neighbours. The lead throws its own shadow.)
  for(int wide=1;wide<=4&&n<.5f;++wide){sum={};n=0;
   for(int j=-step*(wide-1);j<step*wide;++j)for(int i=-step*(wide-1);i<step*wide;++i){
    const size_t at=size_t(leaded::wrap(y*step+j,leaded::Side)*leaded::Side+leaded::wrap(x*step+i,leaded::Side));if((lead[at]>>24)>64u)continue;
    const Point3 t=passed(leaded::rgbOf(int(texels[at]&0xffffffu)));sum=sum+t;n+=1;}}
  const float k=n>0?1.f/n:0.f;out[size_t(y*Side+x)]=leaded::pack({sum.x*k,sum.y*k,sum.z*k},1);}
 return out;}
inline Point3 meanOf(Glaze g,int colour){
 if(!leaded::patterned(g)||g==Glaze::Block)return colour>=0?passed(leaded::rgbOf(colour)):Point3{1,1,1};
 std::scoped_lock hold(sheetLock());static std::map<std::pair<int,int>,Point3> made;auto [it,fresh]=made.try_emplace({int(g),colour});
 if(fresh){Point3 sum{};for(std::uint32_t c:sheetOf(g,colour)){const auto p=leaded::rgbOf(int(c&0xffffffu));sum=sum+Point3{p.r,p.g,p.b};}it->second=sum*(1.f/float(Side*Side));}
 return it->second;}

inline std::vector<Pane> panes(const World& w){
 std::vector<Pane> out;
 auto add=[&](Point3 lo,Point3 hi,Glaze g,int colour,float left,const Pose* turned){
  Pane p;p.at={(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f,(lo.z+hi.z)*.5f};p.half={(hi.x-lo.x)*.5f,(hi.y-lo.y)*.5f,(hi.z-lo.z)*.5f};if(p.half.x<=0||p.half.y<=0||p.half.z<=0)return;
  p.flat=p.half.z<p.half.x&&p.half.z<p.half.y?2:p.half.x>=p.half.y?0:1;p.glaze=g;p.colour=colour;p.left=left;p.tone=meanOf(g,colour);
  const float across=2*(p.flat==1?p.half.y:p.half.x),up=2*(p.flat==2?p.half.y:p.half.z);p.ru=leaded::across(g,across)/across;p.rv=leaded::across(g,up)/up;
  if(turned){const Vec2 to=turned->way({p.at.x,p.at.y});p.at={to.x+turned->x,to.y+turned->y,p.at.z+turned->z};p.c=turned->c;p.s=turned->s;}
  out.push_back(p);};
 const auto& s=w.structures();
 std::vector<std::pair<int,const Pose*>> moved;for(const auto& p:w.placements())for(int k=0;k<p.count;++k)moved.push_back({p.first+k,&p.now});
 for(size_t i=0;i<s.size();++i){const auto& one=s[i];if(!colours(one.material,one.glaze,one.glass)||w.isBreakableStructure(int(i)))continue;
  const Pose* turned=nullptr;for(const auto& m:moved)if(m.first==int(i))turned=m.second;
  add({one.x1,one.y1,one.bottom},{one.x2,one.y2,one.top},one.glaze,one.glass,1,turned);}
 const auto& b=w.breakables();
 for(size_t i=0;i<b.size();++i){const auto& one=b[i];if(!colours(one.material,one.glaze,one.glass)||!w.breakableIntact(int(i)))continue;
  // Half the pane on the floor is half the colour in the light. Which half is between the pane and its cracks.
  float left=1;if(const auto* p=w.paneGlass(int(i));p&&!p->gone.empty())left=1.f-float(p->missing)/float(p->gone.size());
  add({one.x1,one.y1,one.bottom},{one.x2,one.y2,one.top},one.glaze,one.glass,left,nullptr);}
 return out;}

// Where a line from a to b goes through it, 0 to 1, and false if it never does.
inline bool crosses(const Pane& p,Point3 a,Point3 b,Point3* where=nullptr){
 auto in=[&](Point3 v){const float x=v.x-p.at.x,y=v.y-p.at.y;return Point3{x*p.c+y*p.s,-x*p.s+y*p.c,v.z-p.at.z};};
 const Point3 f=in(a),t=in(b);const float from[3]={f.x,f.y,f.z},to[3]={t.x,t.y,t.z},half[3]={p.half.x,p.half.y,p.half.z};float lo=0,hi=1;
 for(int k=0;k<3;++k){const float d=to[k]-from[k];if(std::fabs(d)<1e-6f){if(std::fabs(from[k])>half[k])return false;continue;}
  float u=(-half[k]-from[k])/d,v=(half[k]-from[k])/d;if(u>v)std::swap(u,v);lo=std::max(lo,u);hi=std::min(hi,v);}
 if(lo>=hi)return false;if(where){const float m=(lo+hi)*.5f;*where={f.x+(t.x-f.x)*m,f.y+(t.y-f.y)*m,f.z+(t.z-f.z)*m};}return true;}
// The colour of what is left of white light between a and b. No picture: for the slow bounce light, which could not show you one.
inline Point3 through(const std::vector<Pane>& all,Point3 a,Point3 b){
 Point3 out{1,1,1};for(const auto& p:all)if(crosses(p,a,b)){const Point3 t=p.tone;const float k=p.left;out={out.x*(1-k+k*t.x),out.y*(1-k+k*t.y),out.z*(1-k+k*t.z)};}return out;}

// ---- The table the shaders read ----
// Straight after the plants in the lamp buffer. Keep in step with glass.glsl or everything goes a very pretty wrong colour.
inline constexpr int Lamps=256,MaxPanes=128,MaxSheets=16,ListSize=2044,PerLamp=24,ForSun=48;
struct Table {
 std::uint32_t head[4]{};                 // panes, whether the sun has any, two spare
 std::uint32_t of[Lamps+4]{};             // a lamp's run of the list: start<<8 | count. [Lamps] is the sun's.
 std::uint32_t list[ListSize]{};
 float box[(Lamps+1)*2][4]{};             // round everything in that run
 float cone[ListSize][4]{};               // for each of the list: the way from the pane to that lamp, and the cosine of how wide it looks from there
 float pane[MaxPanes*4][4]{};             // at, left | half, flat | c, s, ru, rv | tone, sheet (-1 none)
 std::uint32_t sheet[MaxSheets*Side*Side]{};
};
static_assert(sizeof(Table)==16+(Lamps+4+ListSize)*4+(Lamps+1)*32+ListSize*16+MaxPanes*64+MaxSheets*Side*Side*4&&sizeof(Table)%16==0);
// Most rays miss most panes, and this finds out in one line instead of six. The sun is too far off to have a cone: always ask.
inline void cone(float (&out)[4],const Pane& p,const float* lamp){
 out[3]=-2;if(!lamp)return;Point3 way{lamp[0]-p.at.x,lamp[1]-p.at.y,lamp[2]-p.at.z};const float far_=std::sqrt(way.x*way.x+way.y*way.y+way.z*way.z);if(far_<.05f)return;way=way*(1/far_);float widest=1;
 for(int k=0;k<8;++k){const float u=k&1?p.half.x:-p.half.x,v=k&2?p.half.y:-p.half.y,w=k&4?p.half.z:-p.half.z;
  const Point3 to{lamp[0]-p.at.x-(u*p.c-v*p.s),lamp[1]-p.at.y-(u*p.s+v*p.c),lamp[2]-p.at.z-w};const float d=std::sqrt(to.x*to.x+to.y*to.y+to.z*to.z);
  widest=std::min(widest,d<1e-4f?-1.f:(to.x*way.x+to.y*way.y+to.z*way.z)/d);}
 out[0]=way.x;out[1]=way.y;out[2]=way.z;out[3]=widest<=.05f?-2.f:widest-.002f;} // (up against it, it is half the world)
// `panes` in the world the lamps are in; lamps are x, y, z, range.
inline void fill(Table& t,const std::vector<Pane>& panes,const std::vector<std::array<float,16>>& lamps){
 t=Table{};const int count=int(std::min(panes.size(),size_t(MaxPanes)));t.head[0]=std::uint32_t(count);if(!count)return;
 std::map<std::pair<int,int>,int> sheets;std::vector<float> round;
 for(int i=0;i<count;++i){const auto& p=panes[size_t(i)];int sheet=-1;
  if(leaded::patterned(p.glaze)&&p.glaze!=Glaze::Block){const std::pair<int,int> key{int(p.glaze),p.colour};auto it=sheets.find(key);
   if(it==sheets.end()&&int(sheets.size())<MaxSheets){it=sheets.emplace(key,int(sheets.size())).first;const auto& s=sheetOf(p.glaze,p.colour);std::copy(s.begin(),s.end(),t.sheet+it->second*Side*Side);}
   if(it!=sheets.end())sheet=it->second;}
  const Point3 tone=p.tone;const float row[4][4]={{p.at.x,p.at.y,p.at.z,p.left},{p.half.x,p.half.y,p.half.z,float(p.flat)},{p.c,p.s,p.ru,p.rv},{tone.x,tone.y,tone.z,float(sheet)}};
  std::memcpy(t.pane[i*4],row,sizeof(row));round.push_back(std::sqrt(p.half.x*p.half.x+p.half.y*p.half.y+p.half.z*p.half.z));}
 int used=0;
 auto run=[&](int who,const std::vector<std::pair<float,int>>& close,int most,const float* lamp=nullptr){const int n=std::min({int(close.size()),most,ListSize-used});if(n<=0)return;t.of[who]=std::uint32_t(used)<<8|std::uint32_t(n);
  float* lo=t.box[who*2];float* hi=t.box[who*2+1];for(int k=0;k<3;++k){lo[k]=1e30f;hi[k]=-1e30f;}
  for(int i=0;i<n;++i){const int p=close[size_t(i)].second;const auto& one=panes[size_t(p)];cone(t.cone[used],one,lamp);t.list[used++]=std::uint32_t(p);const float ex=std::fabs(one.c)*one.half.x+std::fabs(one.s)*one.half.y,ey=std::fabs(one.s)*one.half.x+std::fabs(one.c)*one.half.y;
   const float at[3]={one.at.x,one.at.y,one.at.z},reach[3]={ex,ey,one.half.z};for(int k=0;k<3;++k){lo[k]=std::min(lo[k],at[k]-reach[k]-.002f);hi[k]=std::max(hi[k],at[k]+reach[k]+.002f);}}};
 std::vector<std::pair<float,int>> close;
 for(int i=0;i<count;++i)close.push_back({float(i),i});run(Lamps,close,ForSun);t.head[1]=t.of[Lamps]?1u:0u; // (they come nearest first)
 for(size_t l=0;l<lamps.size()&&l<size_t(Lamps);++l){close.clear();const auto& lamp=lamps[l];
  for(int i=0;i<count;++i){const auto& p=panes[size_t(i)];const float dx=p.at.x-lamp[0],dy=p.at.y-lamp[1],dz=p.at.z-lamp[2],d=std::sqrt(dx*dx+dy*dy+dz*dz)-round[size_t(i)];if(d<lamp[3])close.push_back({d,i});}
  std::sort(close.begin(),close.end());run(int(l),close,PerLamp,lamp.data());}}
}
