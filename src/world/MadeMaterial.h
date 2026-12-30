#pragma once
// A MATERIAL record and what it does to one texel. The engine paints real textures with this and the Campaign
// Builder paints its preview ball with it, so the two cannot drift apart. They did once, for about an hour.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

namespace retro {

struct SignPicture;
struct MadeMaterial {
 int slot=200;std::string name;int base=15;
 int red=255,green=255,blue=255;
 float tint=0,brightness=1,contrast=1,shine=0,metal=0,glow=0,bumps=1,size=1;
 // The artist's second list: age it, soak it, give the dark parts their own colour, and make it lie properly.
 float weather=0,dirt=0,wet=0;
 int red2=60,green2=60,blue2=60;float two=0;
 int world=0,seamless=0,stretch=0;
 // art=: somebody's own picture (a SIGN_ART) laid over the base's shine and wear, in place of its colours.
 std::string art;std::shared_ptr<const SignPicture> picture;std::uint64_t pictureKey=0;
 bool plain()const{return weather==0&&dirt==0&&wet==0&&red2==60&&green2==60&&blue2==60&&two==0&&world==0&&seamless==0&&stretch==0;}
};

// Noise that wraps with the tile, so grime does not draw its own seams.
inline float madeNoise(float u,float v,int cells,std::uint32_t salt){
 auto hash=[&](int x,int y){std::uint32_t h=std::uint32_t(((x%cells)+cells)%cells)*374761393u+std::uint32_t(((y%cells)+cells)%cells)*668265263u+salt*2246822519u;h=(h^(h>>13))*1274126177u;return float(h>>16)/65535.f;};
 const float x=u*float(cells),y=v*float(cells);const int ix=int(std::floor(x)),iy=int(std::floor(y));float fx=x-float(ix),fy=y-float(iy);
 fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy);
 const float a=hash(ix,iy),b=hash(ix+1,iy),c=hash(ix,iy+1),d=hash(ix+1,iy+1);
 return a+(b-a)*fx+(c-a)*fy+(a-b-c+d)*fx*fy;
}
inline float madeCloud(float u,float v,int cells,std::uint32_t salt){return madeNoise(u,v,cells,salt)*.55f+madeNoise(u,v,cells*3,salt+1)*.3f+madeNoise(u,v,cells*9,salt+2)*.15f;}

// How much of the half-way-round copy to take near an edge. 0 in the middle, 1 on the seam.
inline float madeSeamShare(float u,float v){
 const float edge=std::min({u,1-u,v,1-v}),wander=(madeNoise(u,v,12,97)-.5f)*.09f; // a ragged border hides the join of the join
 const float share=edge<=0?1.f:std::clamp(1.f-(edge+wander*std::min(1.f,edge*12.f))/.16f,0.f,1.f);
 return share*share*(3-2*share);}

struct MadeTexel {float r,g,b,rough;}; // colours 0-255, roughness 0-1

inline MadeTexel madeTexel(const MadeMaterial& m,float r,float g,float b,float rough,float mean,float u,float v){
 const float light=r*.2126f+g*.7152f+b*.0722f,grain=std::clamp(light/mean,.4f,1.8f);
 const float dark=std::clamp((mean-light)/(mean*.5f)+.5f,0.f,1.f); // 1 in the grooves, 0 on the faces
 float c[3]={r,g,b};const float one[3]={float(m.red),float(m.green),float(m.blue)},two[3]={float(m.red2),float(m.green2),float(m.blue2)};
 for(int i=0;i<3;++i){float x=(c[i]-mean)*m.contrast+mean;
  x+=(one[i]*grain-x)*m.tint;
  x+=(two[i]*grain-x)*m.two*dark;
  c[i]=x*m.brightness;}
 if(m.weather>0){ // sun and water: pale patches, chalky colour, streaks running down, pits
  const float fade=std::clamp((madeCloud(u,v,3,11)-.38f)*3.f,0.f,1.f)*m.weather,grey=c[0]*.3f+c[1]*.59f+c[2]*.11f;
  const float streak=std::clamp((madeNoise(u,v*.0f+v*.12f,24,23)-.55f)*3.2f,0.f,1.f)*m.weather,pit=std::clamp((madeNoise(u,v,48,31)-.74f)*6.f,0.f,1.f)*m.weather;
  for(int i=0;i<3;++i){c[i]+=(grey*1.15f+14.f-c[i])*fade*.7f;c[i]*=1.f-.35f*streak-.5f*pit;}
  rough+=(1.f-rough)*std::max(fade,pit)*.8f;}
 if(m.dirt>0){ // grime settles in the low places first
  const float grime=std::clamp((madeCloud(u,v,4,47)+dark*.45f-(1.15f-m.dirt))*2.4f,0.f,1.f)*std::min(1.f,m.dirt*1.4f);
  const float soil[3]={52,40,28};
  for(int i=0;i<3;++i)c[i]+=(soil[i]*grain-c[i])*grime*.85f;
  rough+=(1.f-rough)*grime*.9f;}
 if(m.wet>0){ // darker, and far shinier; water pools in patches and grooves
  const float pool=std::clamp((madeCloud(u,v,3,71)+dark*.35f-(1.1f-m.wet))*2.2f,0.f,1.f),soak=std::clamp(m.wet*.65f+pool*.35f,0.f,1.f);
  for(int i=0;i<3;++i)c[i]*=1.f-.56f*soak;
  rough+=(.04f-rough)*std::clamp(m.wet*.55f+pool*.6f,0.f,1.f);}
 return {std::clamp(c[0],0.f,255.f),std::clamp(c[1],0.f,255.f),std::clamp(c[2],0.f,255.f),std::clamp(rough,0.f,1.f)};
}

}
