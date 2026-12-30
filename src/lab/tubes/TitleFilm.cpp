// The film before the title: every picture of it comes off the reel in order, it keeps time on a window, and holding a key
// (holding, not brushing) is what stops it. title-film.txt, title-*.png. Nothing is shown to anybody: the window is off the
// edge of the desk and the volume is a rounding error.
#include "lab/Lab.h"
#include "lab/LabImage.h"
#include "platform/TitleFilm.h"
#include <cmath>
#include <fstream>
namespace retro::lab {
namespace {
bool title(){
 std::ofstream o("title-film.txt");bool ok=true;auto check=[&](bool good,const std::string& what){o<<(good?"PASS ":"FAIL ")<<what<<'\n';ok&=good;o.flush();};
 {HoldToSkip s;bool out=false;for(int i=0;i<200;++i)out|=s.step(true,.016f);check(!out,"the key that started the game does not end the film");s.step(false,.016f);
  for(int k=0;k<10;++k){for(int i=0;i<20;++i)out|=s.step(true,.016f);out|=s.step(false,.016f);}check(!out,"ten quick presses do nothing but show how");check(s.shown>0,"and the line is up");
  float t=0;while(!out&&t<3){out=s.step(true,.016f);t+=.016f;}check(out&&t>.6f&&t<.85f,"holding it down does, in "+std::to_string(t)+" s");}
 auto still=[&](const std::string& name,const TitleFilm::Frame& f,int fw,int fh,int w,int h,const HoldToSkip& s){
  const HDC screen=GetDC(nullptr),mem=CreateCompatibleDC(screen);BITMAPINFO info{};info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};void* bits=nullptr;const HBITMAP page=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);const HGDIOBJ old=SelectObject(mem,page);
  TitleFilm::paint(mem,w,h,f,fw,fh,s,1);GdiFlush();savePng("title-"+name+".png",Image::of(static_cast<const std::uint32_t*>(bits),w,h));SelectObject(mem,old);DeleteObject(page);DeleteDC(mem);ReleaseDC(nullptr,screen);};
 {TitleFilm film(nullptr,1);TitleFilm::Frame f;int n=0;double last=-1,gap=0;bool order=true;HoldToSkip s;s.shown=2;s.held=.3f;
  while(film.next(f)){order&=f.at>last;if(n)gap=std::max(gap,f.at-last);last=f.at;
   if(n==60||n==180||n==300||n==420||n==500||n==600)still(std::to_string(n/24)+"s",f,film.width(),film.height(),n==600?2560:1920,1080,s);++n;}
  check(film.width()==640&&film.height()==480,"the reel is 640 by 480");check(n>=620&&n<=626&&order,"every picture in order: "+std::to_string(n));check(std::fabs(last-26)<.1&&gap<.06,"the last at "+std::to_string(last)+" s, the longest wait "+std::to_string(gap)+" s");
  check(std::fabs(film.seconds()-26)<.15,"and sound for all of it: "+std::to_string(film.seconds())+" s");}
 {const HWND desk=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,-9000,-9000,1280,720,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
  const ULONGLONG began=GetTickCount64();double worst=0;{TitleFilm film(desk,.00001f);ULONGLONG t=began;while(film.tick()&&GetTickCount64()-began<40000){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE))DispatchMessageW(&m);Sleep(8);const ULONGLONG now=GetTickCount64();worst=std::max(worst,double(now-t)*.001);t=now;}}
  const double took=double(GetTickCount64()-began)*.001;check(took>25.8&&took<29,"played to the end by itself in "+std::to_string(took)+" s, longest turn "+std::to_string(worst)+" s");
  {TitleFilm film(desk,0);for(int i=0;i<60;++i){film.tick();Sleep(8);}}check(true,"and can be put away in the middle");DestroyWindow(desk);}
 return ok;}
const bool added=add({.name="title-film",.summary="the film before the title: the reel, the clock, hold to skip (title-film.txt, title-*.png)",.needsGpu=false,.standalone=title});
}}
