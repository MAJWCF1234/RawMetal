#include "SoftwareRenderer.h"
#include "SignArt.h"
#include "../world/CampaignExport.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
// The interface kit: MJ's interface study (DepthWorks - Night Shift.html) drawn on the 640x360 UI canvas. The study is
// laid out at 1600x900, so its positions come over at 0.4 and its type is raised to what still reads once the canvas
// is stretched to a monitor. Amber paint for what is chosen, bone for what is said, fog for what is said quietly.
// The main menu is the one place the picture is a hologram; every other screen is a plate of painted steel.
namespace retro {
namespace {
constexpr std::uint32_t Bone=0xffece9deu,Fog=0xffa0aeacu,Paint=0xffffad39u,Ink=0xff0a1113u,Dark=0xff111510u,Mint=0xff9dd3c5u,
 Cyan=0xff19e6ffu,Fringe=0xffff2b2bu,Brown=0xff754715u,Rim=0xff6b5c46u,Black=0xff000000u;
constexpr int Mono=6,Sign=0,Light=1,Big=2;
constexpr std::uint32_t rgb(int r,int g,int b){return 0xff000000u|(std::uint32_t(r)<<16)|(std::uint32_t(g)<<8)|std::uint32_t(b);}
unsigned hash(unsigned h){h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return h;}
float noise01(unsigned h){return float(hash(h)&0xffffu)/65535.f;}
}

// The chevron from media/mark.svg (52x44): a V, a heavier V under it and a tab between the arms, sampled 2x2.
void SoftwareRenderer::uiMark(int x,int y,int h,float alpha){
 const float s=44.f/float(std::max(4,h));const int w=int(std::ceil(52.f/s));
 auto inside=[](float px,float py){const float dx=std::fabs(px-26);
  const bool top=py>=0&&py<=20&&dx<=26*(1-py/20)&&!(py<10&&dx<14*(1-py/10));
  const bool low=py>=32-20*dx/26&&py<=43-21*dx/26&&dx<=26;
  const bool tab=py>=0&&py<=4&&dx<=6*(1-py/4);return top||low||tab;};
 for(int yy=0;yy<h;++yy)for(int xx=0;xx<w;++xx){int hits=0;
  for(float oy:{.25f,.75f})for(float ox:{.25f,.75f})hits+=inside((xx+ox)*s,(yy+oy)*s);
  if(hits)blend(x+xx,y+yy,Paint,alpha*hits/4.f);}
}
void SoftwareRenderer::uiBrand(int x,int y,const char* sub){
 uiMark(x,y,16);uiText(x+24,y-2,"DEPTHWORKS",Bone,Sign,11,1,2);
 std::string s=sub?sub:"";for(auto& c:s)c=char(std::toupper(static_cast<unsigned char>(c)));
 uiText(x+24,y+10,s.c_str(),rgb(174,192,186),Mono,8,1,1);
}
// Where this page sits, at the top right: the trail in fog, its last step in paint.
void SoftwareRenderer::uiCrumbs(int right,int y,const char* a,const char* b,bool dot){
 const int wb=b?uiTextWidth(b,Mono,8,2):0,sep=b&&a?uiTextWidth("  /  ",Mono,8,2):0,wa=a?uiTextWidth(a,Mono,8,2):0;int x=right-wa-sep-wb;
 if(dot)fill(x-10,y+3,3,3,rgb(255,86,69),1);
 if(a)x+=uiText(x,y,a,rgb(198,206,202),Mono,8,1,2);if(a&&b)x+=uiText(x,y,"  /  ",Fog,Mono,8,.7f,2);if(b)uiText(x,y,b,Paint,Mono,8,1,2);
}
void SoftwareRenderer::uiHeadline(int x,int y,const char* s,int size,std::uint32_t c,float alpha){
 uiText(x+1,y+2,s,Black,Big,size,.55f*alpha,1);uiText(x,y,s,c,Big,size,alpha,1);
}
int SoftwareRenderer::uiEyebrow(int x,int y,const char* s,std::uint32_t c,bool rule,float alpha){
 std::string t=s?s:"";for(auto& ch:t)ch=char(std::toupper(static_cast<unsigned char>(ch)));
 int pen=x;if(rule){fill(pen,y+4,16,1,c,alpha);pen+=22;}
 return pen-x+uiText(pen,y,t.c_str(),c,Mono,8,alpha,2);
}
// The study's arrow: a stroke and a head, 9 wide.
void SoftwareRenderer::uiArrow(int x,int y,std::uint32_t c,float alpha){
 fill(x,y+3,8,1,c,alpha);fill(x,y+4,8,1,c,alpha*.5f);for(int i=0;i<4;++i){fill(x+5+i,y+i,1,2,c,alpha);fill(x+5+i,y+7-i,1,1,c,alpha);}
}
// A row of a menu. Chosen, it is a slab of amber paint with its last corner cut, a lighter lip on the left and a
// little hatching near the arrow, exactly as the study paints it; otherwise just its number and its name.
void SoftwareRenderer::uiChoice(int x,int y,int w,int h,const char* index,const char* label,bool selected,float alpha,const char* value,int size){
 const int ty=y+(h-size)/2-1;
 if(selected){
  for(int yy=0;yy<h;++yy){const float t=(yy-h*.72f)/(h*.28f);const int cut=t>0?int(t*w*.035f+.5f):0;fill(x,y+yy,w-cut,1,Paint,alpha);}
  fill(x,y,2,h,rgb(255,207,115),alpha);
  for(int yy=0;yy<h;++yy)for(int k=0;k<6;++k){const int hx=x+w-30-k*5+yy/2;if(hx>x+w-58)blend(hx,y+yy,rgb(80,55,24),.28f*alpha*(k+1)/6.f);}
  if(index)uiText(x+7,ty+(size-8)/2+1,index,Brown,Mono,8,alpha);
  uiText(x+(index?24:9),ty,label,Dark,Sign,size,alpha,1);
  if(value)uiText(x+w-10-uiTextWidth(value,Mono,8,1),ty+(size-8)/2+1,value,Dark,Mono,8,alpha,1);else uiArrow(x+w-17,y+h/2-4,Dark,alpha);
  return;
 }
 if(index)uiText(x+7,ty+(size-8)/2+1,index,rgb(135,148,148),Mono,8,alpha);
 uiText(x+(index?24:9)+1,ty+1,label,Black,Sign,size,.45f*alpha,1);uiText(x+(index?24:9),ty,label,rgb(209,213,207),Sign,size,alpha,1);
 if(value)uiText(x+w-10-uiTextWidth(value,Mono,8,1),ty+(size-8)/2+1,value,rgb(198,206,202),Mono,8,alpha,1);
}
void SoftwareRenderer::uiSolid(int x,int y,int w,int h,const char* label,bool selected,bool arrow){
 fill(x,y,w,h,selected?Paint:rgb(214,217,205),1);if(selected)fill(x,y,2,h,rgb(255,207,115),1);
 uiText(x+9,y+(h-11)/2-1,label,rgb(16,22,25),Sign,11,1,1);if(arrow)uiArrow(x+w-17,y+h/2-4,rgb(16,22,25));
}
// Painted case steel: a dark green-black ground with a little grain, a brown rim and a nick out of each corner.
void SoftwareRenderer::uiPlate(int x,int y,int w,int h,float alpha){
 fill(x,y,w,h,rgb(28,33,29),alpha);
 for(int i=0,n=w*h/90;i<n;++i){const unsigned r=hash(unsigned(i)*2654435761u^unsigned(x*31+y*17+w));blend(x+int(r%unsigned(std::max(1,w))),y+int((r>>12)%unsigned(std::max(1,h))),(r>>7)&1?rgb(70,76,68):Black,.18f*alpha);}
 frame(x,y,w,h,Rim,.75f*alpha);fill(x+1,y+1,w-2,1,rgb(120,104,80),.22f*alpha);
 for(auto [cx,cy]:{std::pair{x,y},{x+w-3,y},{x,y+h-3},{x+w-3,y+h-3}})fill(cx,cy,3,3,Black,.5f*alpha);
}
int SoftwareRenderer::uiKeycap(int x,int y,const char* key,const char* what,float alpha){
 const int kw=uiTextWidth(key,Mono,8,1)+8;fill(x,y,kw,12,rgb(10,17,19),.6f*alpha);frame(x,y,kw,12,rgb(198,206,202),.45f*alpha);
 uiText(x+4,y+1,key,Bone,Mono,8,alpha,1);int pen=x+kw+5;
 if(what&&*what){std::string t=what;for(auto& c:t)c=char(std::toupper(static_cast<unsigned char>(c)));pen+=uiText(pen,y+1,t.c_str(),rgb(199,206,202),Mono,8,alpha,1);}
 return pen-x+12;
}
void SoftwareRenderer::uiFooter(const std::vector<std::pair<std::string,std::string>>& keys,const char* build){
 const int y=m_height-21;int x=26;for(const auto& [key,what]:keys)x+=uiKeycap(x,y,key.c_str(),what.c_str());
 if(build)uiText(m_width-26-uiTextWidth(build,Mono,8,2),y+1,build,Fog,Mono,8,.85f,2);
}
// Every page but the main menu: the scene held well back, the brand and the trail, a plate, the page's name.
void SoftwareRenderer::uiShell(const char* sub,const char* crumbA,const char* crumbB,const char* title,const char* line){
 fill(0,0,m_width,m_height,rgb(4,7,8),.5f);gradient(0,0,m_width,60,Black,.6f,0.f,false);gradient(0,m_height-60,m_width,60,Black,0.f,.7f,false);
 uiBrand(26,18,sub);uiCrumbs(m_width-26,22,crumbA,crumbB);
 uiPlate(34,52,m_width-68,m_height-52-38);
 if(title)uiHeadline(48,58,title,34);
 if(line)uiText(48,100,line,Fog,Light,12);
}
// A heartbeat across w: flat, a small P, the spike and its dip, a T; faster the worse it gets. The trace fades
// behind the pen like a monitor's phosphor.
void SoftwareRenderer::uiEkg(int x,int y,int w,int h,std::uint32_t c,float alpha,float seconds,float health){
 const float bpm=health<=0?0.f:health<30?132.f:health<60?96.f:72.f,period=bpm>0?60.f/bpm:1e9f;
 const float pen=std::fmod(seconds*1.15f,1.f);int last=y+h/2;
 for(int i=0;i<w;++i){const float u=float(i)/w,t=std::fmod(seconds-(pen-u+(u>pen?1:0))*1.f+100.f*period,period)/std::min(period,1e8f);
  float v=0;if(bpm>0){if(t<.08f)v=.18f*std::sin(t/.08f*3.14159f);else if(t>.14f&&t<.17f)v=-.25f;else if(t>=.17f&&t<.21f)v=1.f-(t-.17f)/.04f*1.6f;else if(t>=.21f&&t<.24f)v=-.35f+(t-.21f)/.03f*.35f;else if(t>.34f&&t<.46f)v=.28f*std::sin((t-.34f)/.12f*3.14159f);}
  const int yy=y+h/2-int(v*h*.5f);const float behind=u<=pen?pen-u:pen+1-u,fade=std::max(.12f,1-behind*1.4f);
  const int a=std::min(last,yy),b=std::max(last,yy);fill(x+i,a,1,std::max(1,b-a+1),c,alpha*fade);last=yy;}
}
// Hologram type: the glyphs with a red and a cyan ghost either side and every third row dimmed, the way the study
// masks its amber with scanlines.
int SoftwareRenderer::uiHolo(int x,int y,const char* s,std::uint32_t c,int face,int size,float alpha,int tracking){
 auto& f=signart::face(face==Mono?Mono:std::clamp(face,0,3),size);int pen=x;
 for(;*s;++s){auto& g=f.glyphs[signart::glyphIndex(*s)];
  for(int yy=0;yy<f.height;++yy){const float row=((y+yy)%3==2)?.42f:1.f;
   for(int xx=0;xx<f.width;++xx)if(auto cover=g.alpha[size_t(yy)*f.width+xx]){const float a=alpha*cover/255.f;
    blend(pen-5+xx,y+yy,Fringe,a*.22f);blend(pen-3+xx,y+yy,Cyan,a*.16f);blend(pen-4+xx,y+yy,c,a*row);}}
  pen+=g.advance+tracking;}
 return pen-x;
}
}
