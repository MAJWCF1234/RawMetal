#include "Wetness.h"
#include "world/ModelIds.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <atomic>
#include <cmath>

namespace retro {
namespace {
std::uint32_t hashOf(std::uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;}
float smooth(float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}
bool wallGrowthFixture(int m){
 using namespace model;
 for(int g:{ivy_wall_a,ivy_wall_b,ivy_strand,growth_ivy_creeper,growth_ivy_curtain,growth_ivy_single,creeper,growth_vine_sheet,growth_moss_wall,growth_hanging_vine})
  if(m==g)return true;
 return false;
}
}

std::array<float,4> WetnessMask::at(float x,float y)const{
 if(texels.empty())return {0,0,0,-1e9f};
 const float fx=std::clamp(x/Texel-.5f,0.f,Size-1.f),fy=std::clamp(y/Texel-.5f,0.f,Size-1.f);
 const int x0=int(fx),y0=int(fy),x1=std::min(x0+1,Size-1),y1=std::min(y0+1,Size-1);const float tx=fx-x0,ty=fy-y0;
 std::array<float,4> out{};
 for(int c=0;c<4;++c){auto v=[&](int xx,int yy){return float((texels[size_t(yy*Size+xx)]>>(c*8))&255u)/255.f;};
  out[size_t(c)]=(v(x0,y0)*(1-tx)+v(x1,y0)*tx)*(1-ty)+(v(x0,y1)*(1-tx)+v(x1,y1)*tx)*ty;}
 out[3]=originZ+out[3]*25.5f;return out;}
float WetnessMask::floorWet(float x,float y,float z)const{
 if(texels.empty())return 0;const auto m=at(x,y);return m[0]*(1-smooth((std::fabs(z-m[3])-.35f)/.25f));}

float outdoorRain(const World& w){
 if(!w.outdoors())return 0;return rainOverride()>=0?std::clamp(rainOverride(),0.f,1.f):std::clamp(w.wetness(),0.f,1.f);}

float FilmShape::at(float x,float y)const{
 const float u=(x-x0)/Cell-.5f,v=(y-y0)/Cell-.5f;const int i=int(std::floor(u)),j=int(std::floor(v));if(i<0||j<0||i+1>=width||j+1>=height)return -1.f;
 const float fx=u-i,fy=v-j;auto s=[&](int a,int b){return inside[size_t(b*width+a)];};
 return (s(i,j)*(1-fx)+s(i+1,j)*fx)*(1-fy)+(s(i,j+1)*(1-fx)+s(i+1,j+1)*fx)*fy;}
std::vector<FilmShape> shapeFilms(const World& w){
 std::vector<FilmShape> out;if(w.waterVolumes().empty())return out;
 constexpr float C=FilmShape::Cell,Reach=.6f;const float ground=w.layers().front().elevation;
 // Smooth noise over the floor, the same on every bake: the waterline wanders by it.
 auto wander=[](float x,float y){const int xi=int(std::floor(x)),yi=int(std::floor(y));const float fx=smooth(x-xi),fy=smooth(y-yi);
  auto at=[](int a,int b){return float(hashOf(std::uint32_t(a)*2654435761u^std::uint32_t(b)*40503u)&1023u)/1023.f*2.f-1.f;};
  return (at(xi,yi)*(1-fx)+at(xi+1,yi)*fx)*(1-fy)+(at(xi,yi+1)*(1-fx)+at(xi+1,yi+1)*fx)*fy;};
 std::vector<float> levels;
 for(const auto& v:w.waterVolumes())if(waterFilm(v,ground)){bool known=false;for(float z:levels)known|=std::fabs(z-v.surface)<.03f;if(!known)levels.push_back(v.surface);}
 for(float level:levels){
  auto here=[&](const WaterVolume& v){return std::fabs(v.surface-level)<.03f;};
  float ax=1e9f,ay=1e9f,bx=-1e9f,by=-1e9f;
  for(const auto& v:w.waterVolumes())if(here(v)&&waterFilm(v,ground)){ax=std::min(ax,v.x1-Reach);ay=std::min(ay,v.y1-Reach);bx=std::max(bx,v.x2+Reach);by=std::max(by,v.y2+Reach);}
  float murk=0;for(const auto& v:w.waterVolumes())if(here(v)&&waterFilm(v,ground))murk=std::max(murk,v.murk);
  FilmShape film;film.murk=murk;film.surface=level;film.x0=std::floor(ax/C)*C;film.y0=std::floor(ay/C)*C;
  const int W=std::max(2,int(std::ceil((bx-film.x0)/C))),H=std::max(2,int(std::ceil((by-film.y0)/C)));film.width=W;film.height=H;
  std::vector<float> cover(size_t(W*H),0.f);
  auto fill=[&](float x1,float y1,float x2,float y2){
   for(int j=std::max(0,int((y1-film.y0)/C));j<H&&film.y0+(j+.5f)*C<y2;++j)for(int i=std::max(0,int((x1-film.x0)/C));i<W&&film.x0+(i+.5f)*C<x2;++i)
    if(film.x0+(i+.5f)*C>=x1&&film.y0+(j+.5f)*C>=y1)cover[size_t(j*W+i)]=1.f;};
  for(const auto& v:w.waterVolumes())if(here(v))fill(v.x1,v.y1,v.x2,v.y2);
  // What stands out of the water next to a film counts as water, so the waterline runs into it and not short of it.
  for(const auto& v:w.waterVolumes()){if(!here(v)||!waterFilm(v,ground))continue;
   for(const auto& b:w.structures())if(b.bottom<=level&&b.top>level+.05f){const float x1=std::max(b.x1,v.x1-.2f),y1=std::max(b.y1,v.y1-.2f),x2=std::min(b.x2,v.x2+.2f),y2=std::min(b.y2,v.y2+.2f);if(x1<x2&&y1<y2)fill(x1,y1,x2,y2);}
   for(int ty=int(std::floor(v.y1-.2f));ty<=int(std::floor(v.y2+.2f));++ty)for(int tx=int(std::floor(v.x1-.2f));tx<=int(std::floor(v.x2+.2f));++tx)
    if(tx>=0&&ty>=0&&tx<World::Width&&ty<World::Height&&w.tile(tx,ty)=='#')fill(std::max(float(tx),v.x1-.2f),std::max(float(ty),v.y1-.2f),std::min(tx+1.f,v.x2+.2f),std::min(ty+1.f,v.y2+.2f));}
  auto blur=[&](const std::vector<float>& in,int r){std::vector<float> mid(in.size()),res(in.size());
   for(int j=0;j<H;++j)for(int i=0;i<W;++i){float sum=0;for(int d=-r;d<=r;++d)sum+=in[size_t(j*W+std::clamp(i+d,0,W-1))];mid[size_t(j*W+i)]=sum/float(2*r+1);}
   for(int j=0;j<H;++j)for(int i=0;i<W;++i){float sum=0;for(int d=-r;d<=r;++d)sum+=mid[size_t(std::clamp(j+d,0,H-1)*W+i)];res[size_t(j*W+i)]=sum/float(2*r+1);}
   return res;};
  const auto shape=blur(blur(cover,2),2);   // corners round off, seams between patches vanish
  film.inside.resize(size_t(W*H));
  for(int j=0;j<H;++j)for(int i=0;i<W;++i){const float px=film.x0+(i+.5f)*C,py=film.y0+(j+.5f)*C,f=shape[size_t(j*W+i)];
   // The waterline wanders where the field is between wet and dry; well inside and well outside it cannot.
   const float ragged=(.7f*wander(px*3.3f,py*3.3f)+.3f*wander(px*8.7f+11.f,py*8.7f+5.f))*.5f*4.f*f*(1-f);
   film.inside[size_t(j*W+i)]=(i==0||j==0||i==W-1||j==H-1)?-1.f:f+ragged-.5f;}
  out.push_back(std::move(film));}
 return out;
}
namespace {
// Paint keeps to its own side of a wall. A wall here is a # tile, or boxes that fill 1.3 m or more of the column (so
// a sill and the head over it are one; a lintel, a deck and a crate are not). HACK: anything over 3 m both ways is a
// roof or a slab as far as this is concerned.
struct Walls {
 static constexpr int N=WetnessMask::Size;static constexpr float T=WetnessMask::Texel;std::vector<char> wall;
 Walls(const World& w,bool wanted){
  if(!wanted)return;wall.assign(size_t(N*N),0);std::vector<float> filled(size_t(N*N),0.f);
  for(const auto& b:w.structures()){if(!b.solid||b.rail||(b.x2-b.x1>3.f&&b.y2-b.y1>3.f))continue;
   const float cx=(b.x1+b.x2)*.5f,cy=(b.y1+b.y2)*.5f,hx=std::max((b.x2-b.x1)*.5f,T*.5f),hy=std::max((b.y2-b.y1)*.5f,T*.5f);
   for(int y=std::max(0,int((cy-hy)/T));y<=std::min(N-1,int((cy+hy)/T));++y)for(int x=std::max(0,int((cx-hx)/T));x<=std::min(N-1,int((cx+hx)/T));++x)
    if(std::abs((x+.5f)*T-cx)<=hx&&std::abs((y+.5f)*T-cy)<=hy)filled[size_t(y*N+x)]+=b.top-b.bottom;}
  for(int y=0;y<N;++y)for(int x=0;x<N;++x)wall[size_t(y*N+x)]=w.tile(int((x+.5f)*T),int((y+.5f)*T))=='#'||filled[size_t(y*N+x)]>=1.3f;}
 // A mark painted on a face may start in the wall's own square, and a wall's near square takes what is on its face.
 // Any other wall on the way is the end of it.
 bool between(float ax,float ay,float bx,float by)const{
  const float length=std::hypot(bx-ax,by-ay);const int steps=int(length/(T*.4f)),last=std::clamp(int(by/T),0,N-1)*N+std::clamp(int(bx/T),0,N-1);int inside=0;bool out=false;
  for(int i=0;i<steps;++i){const float t=float(i)/float(steps);const int x=std::clamp(int((ax+(bx-ax)*t)/T),0,N-1),y=std::clamp(int((ay+(by-ay)*t)/T),0,N-1);
   if(!wall[size_t(y*N+x)])out=true;else if((out&&y*N+x!=last)||++inside>4)return true;}
  return false;}
};
// Metres from each square to the nearest thing standing on the floor, looking no further than a metre and a bit; -1 in it.
std::vector<float> toNearest(const World& w){
 constexpr int N=WetnessMask::Size,R=4;constexpr float T=WetnessMask::Texel;std::vector<float> out(size_t(N*N),-1.f);std::vector<char> open(size_t(N*N),0);
 for(int y=0;y<N;++y)for(int x=0;x<N;++x){const float px=(x+.5f)*T,py=(y+.5f)*T;open[size_t(y*N+x)]=w.tile(int(px),int(py))!='#'&&w.fits(px,py,w.floorHeight(px,py)+.12f,.2f,false);}
 for(int y=0;y<N;++y)for(int x=0;x<N;++x){if(!open[size_t(y*N+x)])continue;float near=1e9f;
  for(int dy=-R;dy<=R;++dy)for(int dx=-R;dx<=R;++dx){const int a=x+dx,b=y+dy;if(a<0||b<0||a>=N||b>=N||open[size_t(b*N+a)])continue;near=std::min(near,std::hypot(float(dx),float(dy))*T);}
  out[size_t(y*N+x)]=near;}
 return out;}
}
// What the floor remembers, over the wetness mask's own squares: r dust, g polish, b oil, a decay/overgrowth.
std::vector<std::uint32_t> bakeWear(const World& w){
 constexpr int N=WetnessMask::Size;constexpr float T=WetnessMask::Texel;
 std::array<std::vector<float>,4> mark;for(auto& m:mark)m.assign(size_t(N*N),0.f);
 const Walls walls(w,std::any_of(w.wearMarks().begin(),w.wearMarks().end(),[](const WearMark& m){return m.kind==WearMark::Decay;}));
 auto stroke=[&](const WearMark& s){if(s.kind<0||s.kind>=4||s.raised())return;const float r=s.width*.5f,dx=s.x2-s.x1,dy=s.y2-s.y1,l2=dx*dx+dy*dy;auto& to=mark[size_t(s.kind)];
  const int x0=std::max(0,int((std::min(s.x1,s.x2)-r)/T)),x1=std::min(N-1,int((std::max(s.x1,s.x2)+r)/T)),y0=std::max(0,int((std::min(s.y1,s.y2)-r)/T)),y1=std::min(N-1,int((std::max(s.y1,s.y2)+r)/T));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float px=(x+.5f)*T-s.x1,py=(y+.5f)*T-s.y1,t=l2>0?std::clamp((px*dx+py*dy)/l2,0.f,1.f):0.f,d=std::hypot(px-dx*t,py-dy*t);
   if(d>=r)continue;auto& v=to[size_t(y*N+x)];
   if(s.amount<=0.f&&s.kind!=WearMark::Decay){v*=1.f-smooth((1-d/r)*1.6f);continue;} // the eraser
   if(s.kind!=WearMark::Decay){v=std::max(v,s.amount*smooth((1-d/r)*1.6f));continue;}
   if(walls.between(s.x1+dx*t,s.y1+dy*t,(x+.5f)*T,(y+.5f)*T))continue;
   // A broad shoulder, and the last pass wins, like paint: a sparse stroke over a dense one thins it out, and any
   // number of sparse strokes crossing stay sparse.
   const float hold=smooth((1-d/r)*1.10f);v=v>s.amount?v+(s.amount-v)*hold:std::max(v,s.amount*hold);}};
 // Nobody sweeps under the pipes: indoors, dust lies within a broom's width of whatever stands on the floor, and the
 // feet that come through a doorway keep it clean. Outdoors the wind does the sweeping.
 if(!w.outdoors()){
  const auto near=toNearest(w);auto& dust=mark[WearMark::Dust];
  for(size_t i=0;i<near.size();++i)if(near[i]>=0.f)dust[i]=.75f*smooth(1.15f-near[i]);
  for(const auto& d:w.doors()){const float c=(d.left+d.right)*.5f;stroke(d.alongY?WearMark{WearMark::Polish,d.y,c,d.y,c,3.2f,.6f}:WearMark{WearMark::Polish,c,d.y,c,d.y,3.2f,.6f});}}
 for(const auto& s:w.wearMarks())stroke(s);
 // Only explicit brush marks weather the floor. No automatic coat from
 // stacked foliage or hand-placed plants. Leave all three original channels intact.
 std::vector<std::uint32_t> out(size_t(N*N));auto byte=[](float v){return std::uint32_t(std::clamp(int(std::lround(v*255.f)),0,255));};
 for(size_t i=0;i<out.size();++i)out[i]=byte(mark[0][i]*(1-mark[1][i]))|(byte(mark[1][i])<<8)|(byte(mark[2][i])<<16)|(byte(mark[3][i])<<24);
 return out;}
// A wall stain follows the actual vertical extent of a plant, even on a lintel.
// Each channel is a separate height sample, so two patches with a gap cannot
// interpolate a column of grime between them. No plant count in the strength.
std::vector<std::uint32_t> bakeWallGrowth(const World& w,const std::vector<std::uint32_t>& wear,float originZ,float span){
 constexpr int N=WetnessMask::Size,levels=GrowthSlices*4;
 constexpr float T=WetnessMask::Texel;
 std::vector<std::uint32_t> out;
 if(wear.size()!=size_t(N*N)||span<=0.f)return out;
 const float step=span/float(levels-1);
 for(const auto& f:w.fixtures()){
  if(!f.visible||!wallGrowthFixture(f.model))continue;
  const float nx=std::sin(f.yaw),ny=std::cos(f.yaw),cx=f.position.x-nx*f.depth*.5f,cy=f.position.y-ny*f.depth*.5f;
  const float half=f.width*.5f,reach=half+.65f,z0=w.floorHeight(f.position.x,f.position.y)+f.base,z1=z0+f.height;
  const int x0=std::max(0,int((cx-reach)/T)),x1=std::min(N-1,int((cx+reach)/T));
  const int y0=std::max(0,int((cy-reach)/T)),y1=std::min(N-1,int((cy+reach)/T));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
   const size_t i=size_t(y*N+x);
   const float amount=float(wear[i]>>24);
   if(amount<=0.f)continue;
   const float dx=(x+.5f)*T-cx,dy=(y+.5f)*T-cy;
   const float along=std::abs(dx*ny-dy*nx),across=std::abs(dx*nx+dy*ny);
   const float weight=amount*smooth((half+.42f-along)/.60f)*smooth((.38f-across)/.28f);
   if(weight<.5f)continue;
   if(out.empty())out.resize(size_t(N*N*GrowthSlices));
   for(int k=0;k<levels;++k){
    const float z=originZ+k*step,gap=std::max(z0-z,z-z1);
    const auto value=std::uint32_t(std::lround(weight*smooth(1.f-gap/std::max(.48f,step))));
    auto& texel=out[size_t(k/4)*N*N+i];const int shift=(k%4)*8;
    if(value>((texel>>shift)&255u))texel=(texel&~(255u<<shift))|(value<<shift);
   }
  }
 }
 return out;
}
std::vector<std::uint32_t> bakeRoots(const World& w,const std::vector<std::uint32_t>& wear){
 constexpr int N=WetnessMask::Size;constexpr float T=WetnessMask::Texel;
 std::vector<std::uint32_t> out;if(wear.size()!=size_t(N*N))return out;
 using namespace model;const float ground=w.layers().front().elevation;
 static constexpr int tufts[]={grass_a,grass_b,grass_c,grass_l,tall_grass_l,tall_grass_m,goldenrod,aster,dogbane,clover_patch,grass_patch,grass_bush};
 std::vector<float> whole,paving; // what is left of the floor, and of anything on top of the soil
 for(const auto& f:w.fixtures()){
  if(!f.visible)continue;
  const bool fern=f.model==bracken||f.model==fern_a||f.model==fern_big||f.model==sumac;
  if(!fern&&std::none_of(std::begin(tufts),std::end(tufts),[&](int g){return g==f.model;}))continue;
  // On the floor, not in a planter on it.
  if(std::fabs(f.base)>.3f&&std::fabs(f.base-(w.floorHeight(f.position.x,f.position.y)-ground))>.3f)continue;
  const float r=.5f*std::max(f.width,f.depth)+.55f,hurt=fern?.85f:.68f;
  const int x0=std::max(0,int((f.position.x-r)/T)),x1=std::min(N-1,int((f.position.x+r)/T)),y0=std::max(0,int((f.position.y-r)/T)),y1=std::min(N-1,int((f.position.y+r)/T));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const size_t i=size_t(y*N+x);const float decay=float(wear[i]>>24)/255.f;if(decay<=0.f)continue;
   const float d=std::hypot((x+.5f)*T-f.position.x,(y+.5f)*T-f.position.y);if(d>=r)continue;
   if(whole.empty())whole.assign(size_t(N*N),1.f),paving.assign(size_t(N*N),1.f);
   const float in=std::min(1.f,decay*3.f)*hurt;
   whole[i]*=1.f-in*smooth(1.35f*(1.f-d/r));paving[i]*=1.f-.8f*in*smooth(1.f-d/(r*.8f));}
 }
 if(whole.empty())return out;
 out.resize(size_t(N*N));
 for(size_t i=0;i<out.size();++i)out[i]=std::uint32_t(std::lround((1.f-whole[i])*255.f))|(std::uint32_t(std::lround((1.f-paving[i])*255.f))<<8);
 return out;
}
WeatherMasks bakeWeather(const World& w,float originZ,float span){
 constexpr int N=WetnessMask::Size,L=WeatherLevels;constexpr float T=WetnessMask::Texel;WeatherMasks out;
 auto lies=[](const WearMark& s){return !s.raised()&&s.kind>=WearMark::Crack;};
 const auto& marks=w.wearMarks();const bool ground=std::any_of(marks.begin(),marks.end(),lies),raised=span>0&&std::any_of(marks.begin(),marks.end(),[](const WearMark& s){return s.raised();});
 if(!ground&&!raised)return out;
 const Walls walls(w,true);auto byte=[](float v){return std::uint32_t(std::clamp(int(std::lround(v*255.f)),0,255));};
 // The last pass wins, like paint (and like decay): none at all is the eraser.
 auto lay=[](float& v,float amount,float hold){v=v>amount?v+(amount-v)*hold:std::max(v,amount*hold);};
 if(ground){
  std::array<std::vector<float>,4> on;for(auto& c:on)c.assign(size_t(N*N),0.f);
  for(const auto& s:marks){if(!lies(s))continue;const float r=s.width*.5f,dx=s.x2-s.x1,dy=s.y2-s.y1,l2=dx*dx+dy*dy;auto& to=on[size_t(s.kind-WearMark::Crack)];
   const int x0=std::max(0,int((std::min(s.x1,s.x2)-r)/T)),x1=std::min(N-1,int((std::max(s.x1,s.x2)+r)/T)),y0=std::max(0,int((std::min(s.y1,s.y2)-r)/T)),y1=std::min(N-1,int((std::max(s.y1,s.y2)+r)/T));
   for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float px=(x+.5f)*T,py=(y+.5f)*T,t=l2>0?std::clamp(((px-s.x1)*dx+(py-s.y1)*dy)/l2,0.f,1.f):0.f,cx=s.x1+dx*t,cy=s.y1+dy*t,d=std::hypot(px-cx,py-cy);
    if(d<r&&!walls.between(cx,cy,px,py))lay(to[size_t(y*N+x)],s.amount,smooth((1-d/r)*1.1f));}}
  // The room has a say: the broom never got into the corners, and a slab goes first at its edges and where the doors are.
  const auto near=toNearest(w);out.floor.resize(size_t(N*N));
  for(int y=0;y<N;++y)for(int x=0;x<N;++x){const size_t i=size_t(y*N+x);if(on[0][i]+on[1][i]+on[2][i]+on[3][i]<=0.f)continue;
   float edge=near[i]<0.f?1.f:smooth(1.2f-near[i]),door=0.f;
   if(on[0][i]>0.f)for(const auto& d:w.doors()){const float c=(d.left+d.right)*.5f,px=(x+.5f)*T,py=(y+.5f)*T;door=std::max(door,smooth(1.6f-std::hypot(px-(d.alongY?d.y:c),py-(d.alongY?c:d.y))));}
   out.floor[i]=byte(on[0][i]*(.72f+.28f*std::max(edge,door)))|(byte(on[1][i]*(.62f+.38f*edge))<<8)|(byte(on[2][i])<<16)|(byte(on[3][i])<<24);}
  out.flags|=1;}
 if(raised){
  float low=1e9f,high=-1e9f;for(const auto& s:marks)if(s.raised()){const float r=s.width*.5f;low=std::min(low,std::min(s.z1,s.z2)-(s.kind==WearMark::Damp?r/.15f:s.kind==WearMark::Rust?std::max(r/.45f,r+2.f):s.kind==WearMark::Oil?r/.45f:r));high=std::max(high,std::max(s.z1,s.z2)+r);}
  // Damp and rust run to the floor under them: leave them somewhere to run.
  originZ=std::floor(std::clamp(low-.3f,originZ,originZ+span-1));span=std::max(1.f,std::ceil(std::clamp(high+.3f,originZ+1,originZ+1+span))-originZ);out.low=originZ;out.high=originZ+span;
  const float step=span/float(L-1);std::array<std::vector<float>,8> on;
  auto channel=[](int kind){return kind==WearMark::Polish?4:kind==WearMark::Oil?5:kind==WearMark::Dust?6:kind==WearMark::Decay?7:kind-WearMark::Crack;};
  for(const auto& s:marks){if(!s.raised())continue;const int c=channel(s.kind);if(c<0||c>7)continue;auto& to=on[size_t(c)];if(to.empty()){if(s.amount<=0)continue;to.assign(size_t(N*N*L),0.f);}
   const float r=s.width*.5f,dx=s.x2-s.x1,dy=s.y2-s.y1,dz=s.z2-s.z1,l2=dx*dx+dy*dy+dz*dz,tall=c>5?std::min(2.5f,r/(step*.8f)):std::min(1.f,r/(step*.8f));   // dust lies; it does not hang in the air a metre up
   const bool runs=s.amount>0&&(s.kind==WearMark::Rust||s.kind==WearMark::Damp||s.kind==WearMark::Oil);
   const int x0=std::max(0,int((std::min(s.x1,s.x2)-r)/T)),x1=std::min(N-1,int((std::max(s.x1,s.x2)+r)/T)),y0=std::max(0,int((std::min(s.y1,s.y2)-r)/T)),y1=std::min(N-1,int((std::max(s.y1,s.y2)+r)/T));
   for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float px=(x+.5f)*T,py=(y+.5f)*T,foot=w.floorHeight(px,py);int seen=-1;
    for(int k=0;k<L;++k){const float z=originZ+k*step,t=l2>0?std::clamp(((px-s.x1)*dx+(py-s.y1)*dy+(z-s.z1)*dz)/l2,0.f,1.f):0.f,cx=s.x1+dx*t,cy=s.y1+dy*t,cz=s.z1+dz*t;
     // What is wet runs down. Damp painted anywhere near the floor came up out of it, so it goes all the way.
     float up=(z-cz)*tall;if(runs&&up<0)up*=s.kind==WearMark::Damp&&cz-r<foot+.6f?.15f:.45f;
     const float d=std::sqrt((px-cx)*(px-cx)+(py-cy)*(py-cy)+up*up);if(d>=r)continue;
     if(seen<0)seen=walls.between(cx,cy,px,py);if(seen)break;
     lay(to[size_t((k*N+y)*N+x)],s.amount,smooth((1-d/r)*1.1f));}}
   // Rust comes from somewhere: anything bolted to the wall under the brush bleeds down it. Plants do not rust.
   if(s.kind!=WearMark::Rust||s.amount<=0)continue;
   for(const auto& f:w.fixtures()){if(!f.visible||f.width>3.f||f.depth>3.f||wallGrowthFixture(f.model))continue;
    const float foot=w.floorHeight(f.position.x,f.position.y),low=foot+f.base;if(f.base<.35f)continue;
    const float t=l2>0?std::clamp(((f.position.x-s.x1)*dx+(f.position.y-s.y1)*dy+(low-s.z1)*dz)/l2,0.f,1.f):0.f,ax=s.x1+dx*t,ay=s.y1+dy*t;
    const float away=std::sqrt((f.position.x-ax)*(f.position.x-ax)+(f.position.y-ay)*(f.position.y-ay)+(low-s.z1-dz*t)*(low-s.z1-dz*t));if(away>=r+.4f||walls.between(ax,ay,f.position.x,f.position.y))continue;
    const float half=.5f*std::max(f.width,f.depth)+.1f,drop=std::min(1.6f,low-foot);
    for(int y=std::max(0,int((f.position.y-half)/T));y<=std::min(N-1,int((f.position.y+half)/T));++y)for(int x=std::max(0,int((f.position.x-half)/T));x<=std::min(N-1,int((f.position.x+half)/T));++x)
     for(int k=0;k<L;++k){const float under=low-(originZ+k*step);if(under<-step||under>drop)continue;auto& v=to[size_t((k*N+y)*N+x)];v=std::max(v,std::min(1.f,s.amount*1.15f)*smooth(1.15f*(1.f-std::max(0.f,under)/std::max(.1f,drop))));}}
  }
  const bool more=!on[4].empty()||!on[5].empty()||!on[6].empty()||!on[7].empty(),any=more||!on[0].empty()||!on[1].empty()||!on[2].empty()||!on[3].empty();
  if(any){const size_t bank=size_t(N*N*L);out.walls.assign(bank*(more?2:1),0u);
   for(int c=0;c<8;++c)if(!on[size_t(c)].empty())for(size_t i=0;i<bank;++i)out.walls[(c>3?bank:0)+i]|=byte(on[size_t(c)][i])<<(c%4*8);
   out.flags|=more?6:2;}}
 return out;
}
void WeatherMasks::refit(float lo,float hi){
 if(walls.empty()||(lo==low&&hi==high)){low=lo;high=hi;return;}
 constexpr size_t Bank=size_t(WetnessMask::Size)*WetnessMask::Size;constexpr int L=WeatherLevels;std::vector<std::uint32_t> out(walls.size(),0u);
 for(size_t bank=0;bank<walls.size()/(Bank*L);++bank)for(int k=0;k<L;++k){const float z=lo+(hi-lo)*float(k)/(L-1),at=(z-low)/(high-low)*(L-1);if(at<-.5f||at>L-.5f)continue;
  const size_t from=(bank*L+size_t(std::clamp(int(at+.5f),0,L-1)))*Bank,to=(bank*L+size_t(k))*Bank;std::copy_n(walls.begin()+std::ptrdiff_t(from),Bank,out.begin()+std::ptrdiff_t(to));}
 walls=std::move(out);low=lo;high=hi;}
double& livePaintTime(){static double v=-1;return v;}
double livePaintClock(){if(livePaintTime()>=0)return livePaintTime();return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
bool growToward(std::vector<std::uint32_t>& shown,const std::vector<std::uint32_t>& target,float dt){
 if(shown.size()<target.size())shown.resize(target.size(),0u);if(dt<=0)return shown!=target;bool moved=false;
 // Eight paces are enough to look like no two spots agree. An exp() a texel is not.
 std::array<int,8> up{},down{};for(int i=0;i<8;++i){const float pace=.55f+.13f*float(i);up[size_t(i)]=int(65536*(1-std::exp(-2.1f*pace*dt)));down[size_t(i)]=int(65536*(1-std::exp(-7.f*pace*dt)));}
 for(size_t i=0;i<shown.size();++i){const std::uint32_t to=i<target.size()?target[i]:0u,from=shown[i];if(from==to)continue;moved=true;
  const size_t pace=size_t((std::uint32_t(i)*2654435761u)>>29);std::uint32_t out=0;
  for(int s=0;s<32;s+=8){const int a=int(from>>s&255u),b=int(to>>s&255u),d=b-a;
   const int k=d>0?std::min(d,std::max(1,(d*up[pace]+65535)>>16)):-std::min(-d,std::max(1,(-d*down[pace]+65535)>>16));out|=std::uint32_t(a+k)<<s;}
  shown[i]=out;}
 return moved;
}
GroundMasks bakeGround(const World& w,float originZ,float span){
 // The stamp is how the renderer knows these from the last ones.
 static std::atomic<std::uint64_t> stamps{0};
 GroundMasks g;g.wet=bakeWetness(w,originZ);g.wear=bakeWear(w);g.wallGrowth=bakeWallGrowth(w,g.wear,originZ,span);g.roots=bakeRoots(w,g.wear);g.weather=bakeWeather(w,originZ,span);g.stamp=++stamps;return g;
}
WetnessMask bakeWetness(const World& w,float originZ){
 constexpr int N=WetnessMask::Size;constexpr float T=WetnessMask::Texel;
 WetnessMask mask;mask.originZ=originZ;
 std::vector<float> wet(size_t(N*N),0.f),puddle(size_t(N*N),0.f),streak(size_t(N*N),0.f),floor(size_t(N*N),0.f);
 for(int y=0;y<N;++y)for(int x=0;x<N;++x)floor[size_t(y*N+x)]=w.floorHeight((x+.5f)*T,(y+.5f)*T);
 const float damp=std::clamp(w.wetness(),0.f,1.f);
 // A damp map's patches reach further and run wetter; a dry one keeps only its sources' own.
 const float reach=.7f+.8f*damp,gain=std::min(1.f,.6f+.6f*damp);
 auto solid=[&](float x,float y){const int tx=int(std::floor(x)),ty=int(std::floor(y));return tx<0||ty<0||tx>=World::Width||ty>=World::Height||w.tile(tx,ty)=='#';};
 // Within ~0.7 m of a wall: a source there runs down the wall too.
 auto nearWall=[&](float x,float y){for(float dx:{-.7f,0.f,.7f})for(float dy:{-.7f,0.f,.7f})if((dx!=0||dy!=0)&&solid(x+dx,y+dy))return true;return false;};
 // A round source: wet, puddle and streak falling off smoothly to its radius.
 auto spot=[&](float cx,float cy,float radius,float amount,float pud,float str){
  const int x0=std::max(0,int((cx-radius)/T)),x1=std::min(N-1,int((cx+radius)/T)),y0=std::max(0,int((cy-radius)/T)),y1=std::min(N-1,int((cy+radius)/T));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float d=std::hypot((x+.5f)*T-cx,(y+.5f)*T-cy);if(d>=radius)continue;const float f=smooth(1-d/radius);const size_t i=size_t(y*N+x);
   wet[i]=std::max(wet[i],amount*f);puddle[i]=std::max(puddle[i],pud*f*f);streak[i]=std::max(streak[i],str*f);}};
 // Water: the floor round a pool is splashed and tracked through; under it is the water itself.
 const float ground=w.layers().front().elevation;
 // A film of water: its own shape is wet and glossy, with a damp rim round it.
 for(const auto& film:shapeFilms(w))
  for(int y=0;y<N;++y)for(int x=0;x<N;++x){const float px=(x+.5f)*T,py=(y+.5f)*T;
   if(px<film.x0||py<film.y0||px>film.x0+film.width*FilmShape::Cell||py>film.y0+film.height*FilmShape::Cell)continue;
   float rim=0;for(float dx:{-.3f,0.f,.3f})for(float dy:{-.3f,0.f,.3f})rim+=film.at(px+dx,py+dy)>0?1.f/9.f:0.f;
   const bool water=film.at(px,py)>0;const size_t i=size_t(y*N+x);wet[i]=std::max(wet[i],water?1.f:.75f*smooth(rim*2.f));if(water)puddle[i]=1.f;}
 for(const auto& v:w.waterVolumes()){
  if(waterFilm(v,ground)||v.tank)continue;   // (what a tank wets is the floor above)
  const float r=.9f*reach;
  const int x0=std::max(0,int((v.x1-r)/T)),x1=std::min(N-1,int((v.x2+r)/T)),y0=std::max(0,int((v.y1-r)/T)),y1=std::min(N-1,int((v.y2+r)/T));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float px=(x+.5f)*T,py=(y+.5f)*T;const float dx=std::max({v.x1-px,0.f,px-v.x2}),dy=std::max({v.y1-py,0.f,py-v.y2}),d=std::hypot(dx,dy);
   if(d>=r)continue;const float f=smooth(1-d/r);const size_t i=size_t(y*N+x);wet[i]=std::max(wet[i],f);puddle[i]=std::max(puddle[i],.7f*f*f);}}
 // Leaks: drips wet the floor under them (a puddle at the middle), spray a wider fan along its
 // throw, steam and a plume indoors condense round them.
 for(const auto& e:w.particleEmitters()){
  const float x=e.position.x,y=e.position.y;const bool wall=nearWall(x,y);
  if(e.kind==ParticleKind::Drips)spot(x,y,(.6f+e.radius*2)*reach,1.f,.9f,wall?.8f:0.f);
  else if(e.kind==ParticleKind::Spray)spot(x+e.drift.x*.5f,y+e.drift.y*.5f,1.4f*reach,.9f,.6f,wall?.8f:0.f);
  else if(e.kind==ParticleKind::Steam||(e.kind==ParticleKind::Plume&&!w.outdoors()))spot(x,y,1.f*reach,.45f,.2f,wall?.5f:0.f);}
 for(const auto& h:w.hazards())if(h.kind==Hazard::Kind::Steam){const float cx=(h.x1+h.x2)*.5f,cy=(h.y1+h.y2)*.5f;
  spot(cx,cy,(std::hypot(h.x2-h.x1,h.y2-h.y1)*.5f+.5f)*reach,.45f,.2f,nearWall(cx,cy)?.5f:0.f);}
 // Floor drains.
 for(const auto& f:w.fixtures())if(f.model==model::med_floor_drain)spot(f.position.x,f.position.y,1.1f*reach,.7f,1.f,0.f);
 // Authored wet patches (WET records): their own amount, unscaled.
 for(const auto& p:w.wetPatches()){const float cx=(p.x1+p.x2)*.5f,cy=(p.y1+p.y2)*.5f;
  if(p.round){spot(cx,cy,std::max(.05f,(p.x2-p.x1)*.5f),p.amount/gain,p.puddle?1.f:0.f,0.f);continue;}
  const int x0=std::max(0,int(p.x1/T)),x1=std::min(N-1,int(p.x2/T)),y0=std::max(0,int(p.y1/T)),y1=std::min(N-1,int(p.y2/T));
  for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float px=(x+.5f)*T,py=(y+.5f)*T;const float edge=std::min({px-p.x1,p.x2-px,py-p.y1,p.y2-py});if(edge<0)continue;
   const float f=smooth(edge/.4f);const size_t i=size_t(y*N+x);wet[i]=std::max(wet[i],p.amount/gain*f);if(p.puddle)puddle[i]=std::max(puddle[i],f);}}
 // A damp map seeps: a few patches at the foot of its walls, picked by a fixed hash so every bake of
 // the map wets the same places, apart from each other.
 if(damp>=.25f&&!w.outdoors()){const int wanted=int(std::lround(damp*8));std::vector<std::pair<float,float>> picked;
  std::vector<std::pair<std::uint32_t,int>> order;for(int t=0;t<World::Width*World::Height;++t)order.push_back({hashOf(std::uint32_t(t)*2654435761u+std::uint32_t(w.level())*97u),t});
  std::sort(order.begin(),order.end());
  for(const auto& [h,t]:order){if(int(picked.size())>=wanted)break;const int tx=t%World::Width,ty=t/World::Width;if(w.tile(tx,ty)=='#')continue;
   const float x=tx+.5f,y=ty+.5f;if(!nearWall(x,y))continue;bool apart=true;for(auto [px,py]:picked)if(std::hypot(px-x,py-y)<4.f)apart=false;if(!apart)continue;
   picked.push_back({x,y});spot(x,y,(.8f+1.2f*float(h&255u)/255.f)*reach,.25f+.55f*damp,.5f,.35f);}}
 // Low spots hold water that is already there: puddles gather where the floor dips.
 for(int y=0;y<N;++y)for(int x=0;x<N;++x){double sum=0;int n=0;for(int dy=-6;dy<=6;dy+=3)for(int dx=-6;dx<=6;dx+=3){const int xx=x+dx,yy=y+dy;if(xx<0||yy<0||xx>=N||yy>=N||solid((xx+.5f)*T,(yy+.5f)*T))continue;sum+=floor[size_t(yy*N+xx)];++n;}
  const float dip=float(sum/std::max(1,n))-floor[size_t(y*N+x)];if(dip>.02f&&dip<.5f)puddle[size_t(y*N+x)]=std::max(puddle[size_t(y*N+x)],smooth(dip/.08f));}
 mask.texels.resize(size_t(N*N));
 for(size_t i=0;i<mask.texels.size();++i){
  auto byte=[](float v){return std::uint32_t(std::clamp(int(std::lround(v*255.f)),0,255));};
  const std::uint32_t z=std::uint32_t(std::clamp(int(std::lround((floor[i]-originZ)/.1f)),0,255));
  mask.texels[i]=byte(std::min(1.f,wet[i]*gain))|(byte(puddle[i])<<8)|(byte(std::min(1.f,streak[i]*gain))<<16)|(z<<24);}
 return mask;
}
}
