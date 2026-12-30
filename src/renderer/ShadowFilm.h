#pragma once
// The painted shadow under a body the lamps are not casting for. It used to be every lit face of him laid flat at 24% black,
// one on top of another, on the theory that a closed body covers each bit of floor about once. Arms, straps and a pack say
// otherwise, and what lay on the floor was an x-ray of a man. Now the faces are only asked where they are: one shape, soft at
// the edge, fading the further it falls, and laid down once.
#include "Mesh.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace retro::shadowfilm {
// How dark a corner is, carried as a place along a one-line ramp: up to black in the first half and back down in the second,
// so that nothing blends round the end of it from clear to black.
inline constexpr int Ramp=128;
inline float rampU(float dark){return (.5f+std::clamp(dark,0.f,1.f)*63.f)/float(Ramp);}
inline int rampAt(int texel){return texel<64?texel:127-texel;}   // of 63
// `flat`: the faces where they fall (only x and y are read). `at`: his feet. `reach`: where it has faded away, 0 for never.
// `height(x,y)`: the floor, or -1e9 where there is none. Fills `out` with faces that cover every spot once.
template<class Height> void merge(const std::vector<MeshTriangle>& flat,Vec2 at,float reach,Height height,std::vector<MeshTriangle>& out,float strength=1){
 out.clear();if(flat.empty())return;
 float x0=1e9f,y0=1e9f,x1=-1e9f,y1=-1e9f;for(const auto& f:flat)for(const auto& v:f.v){x0=std::min(x0,v.p.x);y0=std::min(y0,v.p.y);x1=std::max(x1,v.p.x);y1=std::max(y1,v.p.y);}
 const float extent=std::max(x1-x0,y1-y0);if(!(extent<40))return;
 // Pinned to the world, not to him, or the edge crawls as he walks. Two samples to a cell each way.
 const float cell=extent<4.8f?.05f:extent<9.6f?.1f:extent<19.2f?.2f:.4f,half=cell*.5f;constexpr int Soft=2;
 const int left=int(std::floor(x0/cell))-2,low=int(std::floor(y0/cell))-2,wide=int(std::ceil(x1/cell))+2-left,tall=int(std::ceil(y1/cell))+2-low,w=wide*2+1,h=tall*2+1;
 static thread_local std::vector<unsigned char> hit,across;static thread_local std::vector<float> dark,ground;hit.assign(size_t(w)*size_t(h),0);
 for(const auto& f:flat){float x[3],y[3];for(int k=0;k<3;++k){x[k]=f.v[k].p.x/half-float(left*2);y[k]=f.v[k].p.y/half-float(low*2);}
  float area=(x[1]-x[0])*(y[2]-y[0])-(y[1]-y[0])*(x[2]-x[0]);if(std::fabs(area)<1e-6f)continue;if(area<0){std::swap(x[1],x[2]);std::swap(y[1],y[2]);}
  const int top=std::min(h-1,int(std::floor(std::max({y[0],y[1],y[2]}))));
  for(int j=std::max(0,int(std::ceil(std::min({y[0],y[1],y[2]}))));j<=top;++j){float from=-1e9f,to=1e9f;
   for(int k=0;k<3;++k){const int n=(k+1)%3;const float ex=x[n]-x[k],ey=y[n]-y[k],c=ex*(float(j)-y[k])+ey*x[k];   // inside: c - ey*i >= 0
    if(std::fabs(ey)<1e-7f){if(c<0)to=-1e9f;}else if(ey>0)to=std::min(to,c/ey);else from=std::max(from,c/ey);}
   const int a=std::max(0,int(std::ceil(from-1e-3f))),b=std::min(w-1,int(std::floor(to+1e-3f)));if(a<=b)std::fill(hit.begin()+ptrdiff_t(j)*w+a,hit.begin()+ptrdiff_t(j)*w+b+1,static_cast<unsigned char>(1));}}
 // Softened over five samples each way, and kept only at the corners of the cells.
 across.assign(size_t(wide+1)*size_t(h),0);for(int j=0;j<h;++j)for(int i=0;i<=wide;++i){int n=0;for(int k=-Soft;k<=Soft;++k){const int s=i*2+k;if(s>=0&&s<w)n+=hit[size_t(j)*size_t(w)+size_t(s)];}across[size_t(j)*size_t(wide+1)+size_t(i)]=static_cast<unsigned char>(n);}
 const auto spot=[&](int i,int j){return size_t(j)*size_t(wide+1)+size_t(i);};
 dark.assign(size_t(wide+1)*size_t(tall+1),0);ground.assign(dark.size(),2e8f);constexpr float Full=1.f/float((Soft*2+1)*(Soft*2+1));
 for(int j=0;j<=tall;++j)for(int i=0;i<=wide;++i){int n=0;for(int k=-Soft;k<=Soft;++k){const int s=j*2+k;if(s>=0&&s<h)n+=across[spot(i,s)];}if(!n)continue;
  float d=float(n)*Full*strength;if(reach>0){const float t=std::clamp((length(Vec2{float(left+i)*cell,float(low+j)*cell}-at)/reach-.3f)/.7f,0.f,1.f);d*=1-t*t*(3-2*t);}dark[spot(i,j)]=d;}
 const auto corner=[&](int i,int j){MeshVertex v{};v.p.x=float(left+i)*cell;v.p.y=float(low+j)*cell;auto& z=ground[spot(i,j)];if(z>1e8f)z=height(v.p.x,v.p.y);v.p.z=z;v.u=rampU(dark[spot(i,j)]);v.v=.5f;return v;};
 for(int j=0;j<tall;++j)for(int i=0;i<wide;++i){
  const auto shade=[&](int k){return std::max(dark[spot(k,j)],dark[spot(k,j+1)]);};if(std::max(shade(i),shade(i+1))<.01f)continue;
  MeshVertex q[4]={corner(i,j),corner(i+1,j),corner(i+1,j+1),corner(i,j+1)};
  // Off the edge of the deck there is nothing to lie on.
  int gone=0;for(const auto& v:q)gone+=v.p.z<-1e8f;if(gone)continue;const auto &a=q[0],&b=q[1],&c=q[2],&d=q[3];out.push_back({{a,b,c}});out.push_back({{a,c,d}});}
}
}
