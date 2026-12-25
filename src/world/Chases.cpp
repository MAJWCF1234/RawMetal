#include "World.h"
#include <algorithm>
#include <cmath>

namespace retro {
// The line a CHASE runs along. All of it is worked out from how far along you are and nothing else, which is why the
// thing on it can be drawn, saved, loaded and sent to four other people without any of them disagreeing about its hands.
namespace {
float span(Point3 a,Point3 b){const Point3 d=b-a;return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}
Point3 cornered(const std::vector<Point3>& path,float s){   // the line as drawn, corners and all; straight on past either end
 if(path.size()<2)return path.empty()?Point3{}:path.front();
 for(size_t i=1;i<path.size();++i){const float l=span(path[i-1],path[i]);if(l<1e-4f)continue;const bool last=i+1==path.size();
  if(s<=l||last){const Point3 d=(path[i]-path[i-1])*(1/l);return path[i-1]+d*s;}s-=l;}
 return path.back();}
}
float Chase::length()const{float l=0;for(size_t i=1;i<path.size();++i)l+=span(path[i-1],path[i]);return l;}
Point3 Chase::at(float along)const{Point3 p{};constexpr float Round=.42f;for(int k=-2;k<=2;++k)p=p+cornered(path,along+Round*.5f*float(k));return p*.2f;}
Point3 Chase::heading(float along)const{const Point3 d=at(along+.3f)-at(along-.3f);const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);return l>1e-4f?d*(1/l):Point3{1,0,0};}
float Chase::nearest(Point3 p,float* off)const{
 float best=0,nearest=1e30f,before=0;
 for(size_t i=1;i<path.size();++i){const Point3 a=path[i-1],d=path[i]-a,q=p-a;const float l=span(a,path[i]);if(l<1e-4f)continue;
  const float t=std::clamp((q.x*d.x+q.y*d.y+q.z*d.z)/(l*l),0.f,1.f),gap=span(a+d*t,p);if(gap<nearest){nearest=gap;best=before+t*l;}before+=l;}
 if(off)*off=nearest;return best;}
}
