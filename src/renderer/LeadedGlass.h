#pragma once
// Glass with something in it: quarries, bullseyes, hexagons and a church window, held together with lead, and glass block.
// The block is a photograph out of a pack. The rest are drawn here, because the pictures of them we had turned out to be
// somebody else's block game, and because a diamond has been a diamond since about 1400.
// Every sheet repeats at its edges and covers repeat() metres each way.
#include "../world/World.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace retro::leaded {
inline constexpr int Side=256;
inline bool patterned(Glaze g){return g>=Glaze::Block&&g<Glaze::Count;}
inline float repeat(Glaze g){return g==Glaze::Block?.8f:g==Glaze::Stained?1.f:.6f;}
// How many times a sheet goes into a pane this long: a whole number, so no diamond is cut in half by the frame unless the glazier meant it.
inline float across(Glaze g,float metres){return patterned(g)?std::max(1.f,std::round(metres/repeat(g))):1.f;}

struct Rgb {float r=0,g=0,b=0;};
inline Rgb rgbOf(int c){return {float((c>>16)&255)/255.f,float((c>>8)&255)/255.f,float(c&255)/255.f};}
inline Rgb mix(Rgb a,Rgb b,float t){return {a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t};}
inline Rgb times(Rgb a,float k){return {a.r*k,a.g*k,a.b*k};}
inline std::uint32_t pack(Rgb c,float a){auto q=[](float v){return std::uint32_t(std::clamp(v,0.f,1.f)*255.f+.5f);};return q(a)<<24|q(c.r)<<16|q(c.g)<<8|q(c.b);}
inline float chance(int a,int b,unsigned k){unsigned v=unsigned(a)*73856093u^unsigned(b)*19349663u^k*83492791u;v=(v^(v>>13))*1274126177u;v^=v>>16;return float(v&0xffffu)/65535.f;}
inline int wrap(int v,int n){return (v%n+n)%n;}
// Seeds and ream: old glass is not flat, and it repeats at the sheet's edge like everything else here.
inline float ream(float u,float v,int cells,unsigned k){const float x=u*float(cells),y=v*float(cells);const int i=int(std::floor(x)),j=int(std::floor(y));float fx=x-float(i),fy=y-float(j);fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
 auto h=[&](int a,int b){return chance(wrap(a,cells),wrap(b,cells),k);};return (h(i,j)*(1-fx)+h(i+1,j)*fx)*(1-fy)+(h(i,j+1)*(1-fx)+h(i+1,j+1)*fx)*fy;}

// One spot of a sheet: how far to the nearest lead (in sheets), which piece it is, how far out from that piece's middle, and what it is for.
struct Piece {float lead=1;int a=0,b=0;float out=0;int part=0;};

inline Piece diamond(float u,float v){ // four across and three up
 const float X=u*4,Y=v*3,s=X+Y,t=X-Y;const float fs=s-std::floor(s),ft=t-std::floor(t);const int i=int(std::floor(s)),j=int(std::floor(t));
 return {std::min({fs,1-fs,ft,1-ft})/5.f,wrap(i+j+1,8),wrap(i-j,6),std::max(std::fabs(fs-.5f),std::fabs(ft-.5f))*2,0};}
// The staggered rows that bullseyes and hexagons both sit in: the nearest middle and the next.
struct Near {float d=9,next=9,edge=9;int a=0,b=0;};
inline Near staggered(float u,float v,int n){Near best;float bx=0,by=0;const float p=1.f/float(n);const int row=int(std::floor(v/p));
 for(int pass=0;pass<2;++pass)for(int j=row-2;j<=row+2;++j){const float shift=(wrap(j,2)?.5f:0.f)*p;const int col=int(std::floor((u-shift)/p));for(int i=col-1;i<=col+2;++i){
  const float cx=float(i)*p+shift,cy=(float(j)+.5f)*p,d=std::hypot(u-cx,v-cy);
  if(!pass){if(d<best.d){best.d=d;best.a=wrap(i,n);best.b=wrap(j,n);bx=cx;by=cy;}}
  else{const float gap=std::hypot(cx-bx,cy-by);if(gap>1e-5f){best.next=std::min(best.next,d);best.edge=std::min(best.edge,(d*d-best.d*best.d)/(2*gap));}}}}
 return best;}
inline Piece roundel(float u,float v){const auto n=staggered(u,v,4);const float R=.47f/4;if(n.d<R)return {R-n.d,n.a,n.b,n.d/R,1};
 return {std::min(n.d-R,n.edge+.004f),n.a+7,n.b+3,1,2};} // what is left between them is made up with scraps
inline Piece honeycomb(float u,float v){const auto n=staggered(u,v,4);return {n.edge,n.a,n.b,n.d*8,0};}
// The church window, a metre square: a boss, eight petals, eight lights round them, a ring, four corners of small quarries and a border.
inline Piece church(float u,float v){
 const float x=u-.5f,y=v-.5f,r=std::hypot(x,y),turn=std::atan2(y,x)/6.2831853f+.5f;const float side=std::max(std::fabs(x),std::fabs(y));
 auto wedge=[&](int n,float shift,float& gap){const float t=turn*float(n)+shift,f=t-std::floor(t);gap=std::min(f,1-f)/float(n)*6.2831853f*r;return wrap(int(std::floor(t)),n);};
 float gap=0;
 if(side>.44f){const bool upright=std::fabs(x)>std::fabs(y);const float along=(upright?y:x)+.5f;const float t=along*8,f=t-std::floor(t);const int k=wrap(int(std::floor(t)),8);
  return {std::min({side-.44f,.5f-side+.002f,std::min(f,1-f)/8,std::fabs(std::fabs(x)-std::fabs(y))*.7f}),k+(upright?20:40),x+y>0?1:0,.5f,3+(k&1)};}
 if(r<.085f)return {.085f-r,1,1,r/.085f,5};
 if(r<.2f){const int k=wedge(8,.5f,gap);return {std::min({r-.085f,.2f-r,gap}),k,2,(r-.085f)/.115f,6+(k&1)};}
 if(r<.375f){for(int k=0;k<8;++k){const float a=(float(k)/8.f-.5f)*6.2831853f,d=std::hypot(x-std::cos(a)*.288f,y-std::sin(a)*.288f);if(d<.078f)return {std::min(.078f-d,1.f),k,3,d/.078f,8};
   }
  float nearest=1;for(int k=0;k<8;++k){const float a=(float(k)/8.f-.5f)*6.2831853f;nearest=std::min(nearest,std::fabs(std::hypot(x-std::cos(a)*.288f,y-std::sin(a)*.288f)-.078f));}
  const int k=wedge(8,0,gap);const bool inner=r<.288f;return {std::min({r-.2f,.375f-r,nearest,gap,std::fabs(r-.288f)}),k+(inner?0:8),4,.6f,inner?9:10};}
 if(r<.42f){const int k=wedge(24,0,gap);return {std::min({r-.375f,.42f-r,gap}),k,5,.5f,k%3?11:12};}
 const auto d=diamond(u*2,v*2);return {std::min({d.lead*.5f,r-.42f,.44f-side}),d.a+int(u*2)*9,d.b+int(v*2)*9,d.out,0};}

// `colour` is 0xRRGGBB, or -1 for the glass's own: clear with a little of everything in it, or the church's five.
// `metal`: only the lead, over nothing. It is drawn as a solid thing just in front of the glass, because it is one: glass writes
// no depth, and with the lead painted on it the lens looked straight through the window and focused on the wall.
inline std::vector<std::uint32_t> sheet(Glaze kind,int colour,bool metal=false){
 constexpr int n=Side;std::vector<std::uint32_t> out(size_t(n*n));const bool dyed=colour>=0;const Rgb own=dyed?rgbOf(colour):Rgb{.62f,.70f,.66f};
 const Rgb ruby{.62f,.06f,.07f},cobalt{.08f,.17f,.58f},amber{.86f,.55f,.10f},green{.08f,.40f,.20f},pale{.78f,.80f,.70f},violet{.36f,.14f,.46f};
 const float came=.0052f/repeat(kind),pixel=1.f/float(n);
 for(int y=0;y<n;++y)for(int x=0;x<n;++x){
  const float u=(float(x)+.5f)*pixel,v=(float(y)+.5f)*pixel;const Piece p=kind==Glaze::Diamond?diamond(u,v):kind==Glaze::Roundel?roundel(u,v):kind==Glaze::Honeycomb?honeycomb(u,v):church(u,v);
  const float luck=chance(p.a,p.b,11),other=chance(p.a,p.b,29),wave=ream(u,v,16,3)*.65f+ream(u,v,40,5)*.35f;
  // ---- The glass ----
  Rgb c=own;float body=dyed?.80f:.44f;
  if(kind==Glaze::Stained){body=.74f;
   switch(p.part){case 3:c=dyed?own:ruby;break;case 4:c=dyed?times(own,.55f):cobalt;break;case 5:c=amber;break;case 6:c=dyed?own:ruby;break;case 7:c=pale;break;case 8:c=dyed?times(own,.8f):cobalt;break;
    case 9:c=dyed?mix(own,pale,.5f):green;break;case 10:c=dyed?times(own,.45f):violet;break;case 11:c=amber;break;case 12:c=dyed?own:ruby;break;default:c=dyed?mix(own,pale,.6f):mix(pale,Rgb{.45f,.62f,.70f},.6f);body=.60f;}}
  else if(dyed)c=other<.16f?mix(own,Rgb{.85f,.85f,.8f},.35f):other>.88f?times(own,.6f):own;
  else c=other<.12f?mix(own,Rgb{.75f,.52f,.16f},.55f):other<.24f?mix(own,Rgb{.35f,.55f,.50f},.6f):own;
  if(kind==Glaze::Roundel&&p.part==1){ // spun: rings from the rod, and the rod's own scar in the middle
   const float rings=.5f+.5f*std::sin(p.out*p.out*30.f+luck*6.f);c=times(c,.84f+.22f*rings*(1-p.out*.5f)+(p.out<.17f?.34f:0.f));body+=p.out<.17f?.18f:.06f*rings;}
  if(kind==Glaze::Roundel&&p.part==2)c=times(c,.6f),body+=.12f;
  c=times(c,(.78f+.36f*luck)*(.84f+.32f*wave)*(1.f-.22f*std::clamp(p.out,0.f,1.4f)*std::clamp(p.out,0.f,1.4f)));body+=.10f*(1-luck)+.06f*wave;
  // Dirt gets in beside the lead and nobody has ever got it out again.
  const float grime=std::clamp(1.f-(p.lead-came)/(came*2.6f),0.f,1.f);c=mix(c,{.09f,.085f,.07f},grime*.55f);body+=grime*.22f;
  // ---- The lead: round-backed, so it has a light side down the middle ----
  const float solid=std::clamp((came-p.lead)/pixel+.5f,0.f,1.f),round=std::clamp(1.f-p.lead/came,0.f,1.f);
  const Rgb lead=times({.30f,.31f,.32f},.36f+.7f*round*round+.16f*ream(u,v,32,9));
  if(metal){out[size_t(y*n+x)]=pack(lead,solid);continue;}
  out[size_t(y*n+x)]=pack(mix(c,lead,solid),std::min(.985f,std::max(body,solid*.985f)));}
 return out;}

// Glass block, from the pack's picture of a wall of it: the mortar stays shut, and the blocks let light through and not much else.
inline void block(std::vector<std::uint32_t>& texels,int width,int height,int colour,bool metal=false){
 const Rgb dye=colour>=0?rgbOf(colour):Rgb{};
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){auto& t=texels[size_t(y*width+x)];Rgb c=rgbOf(int(t&0xffffffu));const float light=c.r*.2126f+c.g*.7152f+c.b*.0722f;
  auto edge=[](int at,int size){const float p=float(at)*4.f/float(size),f=p-std::floor(p);return std::min(f,1-f);};
  const float in=std::clamp((std::min(edge(x,width),edge(y,height))-.035f)/.045f,0.f,1.f);
  if(metal){t=pack(times(c,1.25f),1-in);continue;} // (mortar, but it does the same job)
  Rgb glass=colour>=0?times(dye,.45f+1.9f*light):Rgb{c.r*1.55f+.02f,c.g*1.72f+.03f,c.b*1.74f+.03f};
  t=pack(mix(times(c,1.25f),glass,in),.985f-in*(.23f+.12f*(1-std::clamp(light*2.2f,0.f,1.f))));}}
}
