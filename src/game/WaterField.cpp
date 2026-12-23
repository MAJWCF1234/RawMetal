#include "WaterField.h"
#include "../core/Tune.h"
#include <algorithm>
#include <cmath>
#include <emmintrin.h>
namespace retro {
namespace {constexpr int MaskCells=2,MaskRowsAStep=80;}
void WaterField::still(){m_awake=m_frothy=false;m_row0=N;m_row1=0;m_rest=0;++m_serial;}
void WaterField::wake(Vec2 p){
 if(m_h.empty())for(auto* f:{&m_h,&m_v,&m_open,&m_froth,&m_next})f->assign(size_t(S*S),0.f);
 for(auto* f:{&m_h,&m_v,&m_open,&m_froth})std::fill(f->begin(),f->end(),0.f);
 m_x=std::floor((p.x-Span*.5f)/Cell)*Cell;m_y=std::floor((p.y-Span*.5f)/Cell)*Cell;
 m_awake=true;m_frothy=false;m_rest=0;m_row0=N;m_row1=0;m_maskRow=0;}
void WaterField::centre(Vec2 p){
 if(!m_awake){wake(p);return;}
 const int dx=int(std::lround((p.x-Span*.5f-m_x)/Cell)),dy=int(std::lround((p.y-Span*.5f-m_y)/Cell));if(!dx&&!dy)return;
 if(std::abs(dx)>=N||std::abs(dy)>=N){wake(p);return;}
 // Everything steps back by as much as the patch stepped forward. What comes in at the far side is flat, and shut until
 // the mask gets to it.
 for(auto* f:{&m_h,&m_v,&m_open,&m_froth}){std::fill(m_next.begin(),m_next.end(),0.f);
  for(int y=std::max(0,-dy);y<std::min(N,N-dy);++y){const int from=std::max(0,-dx),to=std::min(N,N-dx);
   std::copy_n(f->begin()+(y+dy+1)*S+from+dx+1,to-from,m_next.begin()+(y+1)*S+from+1);}
  f->swap(m_next);}
 m_x+=float(dx)*Cell;m_y+=float(dy)*Cell;m_row0=std::clamp(m_row0-dy,0,N);m_row1=std::clamp(m_row1-dy,0,N);m_maskRow=0;++m_serial;}
void WaterField::strike(Vec2 p,float radius,float depth,float froth){
 if(!m_awake)return;const float reach=radius*2.6f;
 const int x0=std::max(0,int((p.x-reach-m_x)/Cell)),x1=std::min(N-1,int((p.x+reach-m_x)/Cell)),y0=std::max(0,int((p.y-reach-m_y)/Cell)),y1=std::min(N-1,int((p.y+reach-m_y)/Cell));
 if(x0>x1||y0>y1)return;
 for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float dx=m_x+(x+.5f)*Cell-p.x,dy=m_y+(y+.5f)*Cell-p.y,q=(dx*dx+dy*dy)/(radius*radius),e=std::exp(-q);const size_t i=size_t((y+1)*S+x+1);
  m_h[i]-=depth*(1-q)*e;if(froth>0)m_froth[i]=std::min(1.f,m_froth[i]+froth*std::exp(-q*.6f));}
 m_frothy|=froth>0;m_row0=std::min(m_row0,y0);m_row1=std::max(m_row1,y1+1);m_rest=0;++m_serial;}
void WaterField::shoulder(Vec2 p,float radius,Vec2 velocity,float dt){
 const float speed=std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y);if(speed<.12f||!m_awake)return;
 const Vec2 way=velocity*(1/speed);const float push=tune("water.shoulder",.22f)*std::min(speed,3.f)*dt,froth=std::clamp((speed-1.2f)*.8f,0.f,1.6f)*dt;
 const float reach=radius*2.4f;
 const int x0=std::max(0,int((p.x-reach-m_x)/Cell)),x1=std::min(N-1,int((p.x+reach-m_x)/Cell)),y0=std::max(0,int((p.y-reach-m_y)/Cell)),y1=std::min(N-1,int((p.y+reach-m_y)/Cell));
 if(x0>x1||y0>y1)return;
 for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float dx=m_x+(x+.5f)*Cell-p.x,dy=m_y+(y+.5f)*Cell-p.y,q=(dx*dx+dy*dy)/(radius*radius),e=std::exp(-q);const size_t i=size_t((y+1)*S+x+1);
  m_h[i]+=push*(dx*way.x+dy*way.y)/radius*e;if(froth>0)m_froth[i]=std::min(1.f,m_froth[i]+froth*e);}
 m_frothy|=froth>0;m_row0=std::min(m_row0,y0);m_row1=std::max(m_row1,y1+1);m_rest=0;++m_serial;}
// Asking the world about every cell costs a couple of milliseconds, so it is asked in slices. A wave reaches a slice that
// has not been asked yet as if it were a wall, for a tenth of a second, in a fight. Nobody will write in.
void WaterField::maskRows(const Open& open){
 const int end=std::min(N,m_maskRow+MaskRowsAStep);
 for(int y=m_maskRow;y<end;y+=MaskCells)for(int x=0;x<N;x+=MaskCells){const float o=open(m_x+(x+MaskCells*.5f)*Cell,m_y+(y+MaskCells*.5f)*Cell)?1.f:0.f;
  for(int j=0;j<MaskCells;++j)for(int i=0;i<MaskCells;++i)m_open[size_t((y+j+1)*S+x+i+1)]=o;}
 m_maskRow=end;}
void WaterField::step(float dt,const Open& open){
 if(!m_awake)return;if(m_maskRow<N)maskRows(open);
 if(m_row0>=m_row1){if((m_rest+=dt)>2.f)still();return;}
 ++m_serial;
 // Ripples run at under a metre a second. This has to stay below half or the pool explodes, and it is a very long way
 // from half.
 const float speed=tune("water.wave_speed",.85f),K=std::min(.4f,(speed*Step/Cell)*(speed*Step/Cell)),keep=1-tune("water.wave_damp",.55f)*Step;
 m_row0=std::max(0,m_row0-1);m_row1=std::min(N,m_row1+1);
 for(int y=m_row0;y<m_row1;++y){const size_t row=size_t((y+1)*S+1);const float*h=m_h.data()+row,*o=m_open.data()+row;float*v=m_v.data()+row;
  for(int x=0;x<N;++x)v[x]=(v[x]+K*(o[x-1]*(h[x-1]-h[x])+o[x+1]*(h[x+1]-h[x])+o[x-S]*(h[x-S]-h[x])+o[x+S]*(h[x+S]-h[x])))*keep*o[x];}
 // A little of the speed bleeds into its neighbours, or the shortest waves chatter from cell to cell for ever.
 const float smooth=.035f;
 for(int y=m_row0;y<m_row1;++y){const size_t row=size_t((y+1)*S+1);const float*v=m_v.data()+row,*o=m_open.data()+row;float*n=m_next.data()+row;
  for(int x=0;x<N;++x)n[x]=v[x]+smooth*(o[x-1]*(v[x-1]-v[x])+o[x+1]*(v[x+1]-v[x])+o[x-S]*(v[x-S]-v[x])+o[x+S]*(v[x+S]-v[x]));}
 int first=N,last=0;float tallest=0;constexpr int Beach=16;
 for(int y=m_row0;y<m_row1;++y){const size_t row=size_t((y+1)*S+1);float*h=m_h.data()+row,*v=m_v.data()+row;const float*n=m_next.data()+row,*o=m_open.data()+row;
  // The patch's own edge is no wall: waves run up it and are not seen again.
  const int edge=std::min(y,N-1-y);const float shore=edge<Beach?1-.12f*float(Beach-edge)/Beach:1.f;
  for(int x=0;x<N;++x){v[x]=n[x]*shore;h[x]=(h[x]*.9992f+v[x])*shore*o[x];}
  for(int x=0;x<Beach;++x){const float s=1-.12f*float(Beach-x)/Beach;h[x]*=s;v[x]*=s;h[N-1-x]*=s;v[N-1-x]*=s;}
  float most=0;for(int x=0;x<N;++x)most=std::max(most,std::max(std::fabs(h[x]),std::fabs(v[x])));
  // Rows nobody can see still count: cut them off early and the ring goes square and the tank slowly drains.
  if(most>Trace){first=std::min(first,y);last=y+1;}
  tallest=std::max(tallest,most);}
 if(tallest<Flat){for(auto* f:{&m_h,&m_v})std::fill(f->begin(),f->end(),0.f);first=N;last=0;}
 if(m_frothy){float most=0;const float fade=std::exp(-Step/tune("water.froth_life",2.6f)),spread=.02f;
  for(int y=0;y<N;++y){const size_t row=size_t((y+1)*S+1);const float*f=m_froth.data()+row,*o=m_open.data()+row;float*n=m_next.data()+row;
   for(int x=0;x<N;++x)n[x]=(f[x]+spread*(o[x-1]*(f[x-1]-f[x])+o[x+1]*(f[x+1]-f[x])+o[x-S]*(f[x-S]-f[x])+o[x+S]*(f[x+S]-f[x])))*fade*o[x];}
  for(int y=0;y<N;++y){const size_t row=size_t((y+1)*S+1);std::copy_n(m_next.data()+row,N,m_froth.data()+row);for(int x=0;x<N;++x)most=std::max(most,m_froth[row+size_t(x)]);}
  if(most<.004f){m_frothy=false;std::fill(m_froth.begin(),m_froth.end(),0.f);}
  else if(first>=last){first=0;last=1;}}   // flat, but there is still scum to watch go
 m_row0=first;m_row1=last;}
float WaterField::sample(const std::vector<float>& f,Vec2 p)const{
 if(!covers(p,Cell))return 0;const float x=(p.x-m_x)/Cell-.5f,y=(p.y-m_y)/Cell-.5f;const int i=int(x),j=int(y);const float u=x-float(i),v=y-float(j);const size_t k=size_t((j+1)*S+i+1);
 return (f[k]*(1-u)+f[k+1]*u)*(1-v)+(f[k+S]*(1-u)+f[k+S+1]*u)*v;}
float WaterField::height(Vec2 p)const{return sample(m_h,p);}
float WaterField::froth(Vec2 p)const{return m_frothy?sample(m_froth,p):0.f;}
Vec2 WaterField::slope(Vec2 p)const{
 if(!covers(p,2*Cell))return {};const float i=.5f/Cell;
 return {(sample(m_h,{p.x+Cell,p.y})-sample(m_h,{p.x-Cell,p.y}))*i,(sample(m_h,{p.x,p.y+Cell})-sample(m_h,{p.x,p.y-Cell}))*i};}
bool WaterField::stirred(float x1,float y1,float x2,float y2)const{
 if(!m_awake)return false;const int i0=std::max(0,int((x1-m_x)/Cell)),i1=std::min(N-1,int((x2-m_x)/Cell)),j0=std::max(m_row0,int((y1-m_y)/Cell)),j1=std::min(m_row1-1,int((y2-m_y)/Cell));
 for(int j=j0;j<=j1;++j)for(int i=i0;i<=i1;++i)if(std::fabs(m_h[size_t((j+1)*S+i+1)])>2e-4f)return true;
 return false;}
bool WaterField::bounds(float& x1,float& y1,float& x2,float& y2)const{
 if(!m_awake)return false;int i0=N,i1=-1,j0=N,j1=-1;
 for(int j=m_row0;j<m_row1;++j)for(int i=0;i<N;++i)if(std::fabs(m_h[size_t((j+1)*S+i+1)])>2e-4f){i0=std::min(i0,i);i1=std::max(i1,i);j0=std::min(j0,j);j1=std::max(j1,j);}
 if(i1<i0)return false;x1=m_x+i0*Cell;y1=m_y+j0*Cell;x2=m_x+(i1+1)*Cell;y2=m_y+(j1+1)*Cell;return true;}
// Goes up to the card every step the waves run, the whole patch of it, so it is done four cells at a time. `plain` is the
// same thing written so it can be read; water-waves holds the one to the other, bit for bit.
void WaterField::pack(std::int16_t* out,bool plain)const{
 const float lean=.25f/Cell;
 if(plain){auto share=[](float v){return std::int16_t(std::clamp(v,-1.f,1.f)*32767.f);};
  for(int y=0;y<N;++y){const size_t row=size_t((y+1)*S+1);const float*h=m_h.data()+row,*o=m_open.data()+row,*f=m_froth.data()+row;std::int16_t* q=out+size_t(y)*N*4;
   for(int x=0;x<N;++x){auto at=[&](int d){return o[x+d]>0?h[x+d]:h[x];};
    q[x*4]=share(h[x]*4);q[x*4+1]=share((at(1)-at(-1))*lean);q[x*4+2]=share((at(S)-at(-S))*lean);q[x*4+3]=share(f[x]);}}
  return;}
 static_assert(N%4==0);const __m128 one=_mm_set1_ps(1.f),minus=_mm_set1_ps(-1.f),full=_mm_set1_ps(32767.f),four=_mm_set1_ps(4.f),slope=_mm_set1_ps(lean),none=_mm_setzero_ps();
 auto share=[&](__m128 v){return _mm_cvttps_epi32(_mm_mul_ps(_mm_min_ps(_mm_max_ps(v,minus),one),full));};
 for(int y=0;y<N;++y){const size_t row=size_t((y+1)*S+1);const float*h=m_h.data()+row,*o=m_open.data()+row,*f=m_froth.data()+row;auto* q=reinterpret_cast<__m128i*>(out+size_t(y)*N*4);
  for(int x=0;x<N;x+=4,q+=2){const __m128 here=_mm_loadu_ps(h+x);
   auto at=[&](int d){const __m128 open=_mm_cmpgt_ps(_mm_loadu_ps(o+x+d),none);return _mm_or_ps(_mm_and_ps(open,_mm_loadu_ps(h+x+d)),_mm_andnot_ps(open,here));};
   const __m128i a=_mm_packs_epi32(share(_mm_mul_ps(here,four)),share(_mm_mul_ps(_mm_sub_ps(at(S),at(-S)),slope)));   // h h h h y y y y
   const __m128i b=_mm_packs_epi32(share(_mm_mul_ps(_mm_sub_ps(at(1),at(-1)),slope)),share(_mm_loadu_ps(f+x)));        // x x x x f f f f
   const __m128i hx=_mm_unpacklo_epi16(a,b),yf=_mm_unpackhi_epi16(a,b);
   _mm_storeu_si128(q,_mm_unpacklo_epi32(hx,yf));_mm_storeu_si128(q+1,_mm_unpackhi_epi32(hx,yf));}}
}
}
