// Nothing that lies about should still be moving twenty seconds after you walk in. One that never sleeps costs two milliseconds a
// frame for as long as anybody is near it, and nobody sees a thing: it is only ever found by the frame rate.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
namespace retro::lab { namespace {
bool rest(int from,int to,const char* name){
 std::ofstream o(std::string(name)+".txt");int bad=0;
 for(int level=from;level<=to;++level){Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);
  auto& all=LabAccess::clutter(g);std::vector<Point3> was;double ms=0;std::vector<int> slept(all.size(),0);
  for(int i=0;i<60*20;++i){if(i==60*17){was.clear();for(const auto& c:all)was.push_back({c.pos.x,c.pos.y,c.z});}
   const auto t=std::chrono::steady_clock::now();LabAccess::stepProps(g,1/60.f);if(i>=60*17)ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
   for(size_t k=0;k<all.size()&&k<slept.size();++k)if(!all[k].sleeping)slept[k]=i;}
  for(size_t k=0;k<slept.size();++k)if(slept[k]>120&&slept[k]<60*20-1&&!all[k].pinned&&!all[k].hung)o<<"  slow: map "<<level<<" prop "<<k<<" model "<<int(all[k].model)<<" at "<<all[k].pos.x<<" "<<all[k].pos.y<<" "<<all[k].z<<" took "<<slept[k]/60.f<<" s\n";
  for(size_t i=0;i<all.size()&&i<was.size();++i){const auto& c=all[i];if(c.model<0||c.sleeping||c.broken||c.pinned||c.hung)continue;   // (no model: old paper and cans, another step's business)
   bool hangs=false;for(const auto& j:LabAccess::world(g).joints())hangs|=j.propA==int(i)||j.propB==int(i);if(hangs)continue;
   if(LabAccess::world(g).waterSurface(c.pos.x,c.pos.y)>c.z)continue; // afloat: that never stops, and should not
   ++bad;const float d=std::hypot(c.pos.x-was[i].x,c.pos.y-was[i].y,c.z-was[i].z);
   o<<"  map "<<level<<" prop "<<i<<" model "<<int(c.model)<<" at "<<c.pos.x<<" "<<c.pos.y<<" "<<c.z<<"  moved "<<d*1000<<" mm in 3 s, rest "<<c.restTime<<", "<<ms/180<<" ms a frame\n";o.flush();}}
 o<<(bad?"FAIL ":"PASS ")<<bad<<" still awake\n";return !bad;
}
// Which ones are up, second by second, in the running game with everybody in it: RM_LAB_WAKE names the map.
bool wake(){
 std::ofstream o("props-wake.txt");const char* at=std::getenv("RM_LAB_WAKE");if(!at){o<<"PASS nothing asked for (RM_LAB_WAKE)\n";return true;}
 Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,std::atoi(at));
 for(int i=0;i<60*14;++i){const auto t=std::chrono::steady_clock::now();g.update({},1/60.f);const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();if(i%30)continue;
  o<<i/60.f<<" s, "<<ms<<" ms:";for(int l=0;l<g.chunkCount();++l)if(g.chunkResident(l)){int k=0;o<<" ["<<l<<"]";for(const auto& c:g.chunkClutter(l)){if(!c.sleeping&&!c.broken&&!c.pinned)o<<" "<<k<<"/m"<<int(c.model)<<"@"<<c.pos.x<<","<<c.pos.y<<","<<c.z<<" v"<<std::hypot(c.velocity.x,c.velocity.y)<<" vz"<<c.vz<<" r"<<c.restTime;++k;}}
  o<<"\n";}
 o<<"PASS\n";return true;
}
const bool w=add({.name="props-wake",.summary="Which loose props are awake, second by second, on RM_LAB_WAKE",.standalone=[]{return wake();}});
// Nobody should have to wade through the furniture to get to work. Forty seconds of everybody's day with the player out of it.
bool wade(int from,int to,const char* name){
 std::ofstream o(std::string(name)+".txt");int bad=0;
 for(int level=from;level<=to;++level){Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);for(int i=0;i<90;++i)g.update({},1/60.f);
  const auto was=g.chunkClutter(level);const Vec2 me=LabAccess::player(g).pos;for(int i=0;i<60*40;++i)g.update({},1/60.f);
  const auto& now=g.chunkClutter(level);int moved=0;std::string who;   // (paper on the floor gets kicked about; that is what it is for)
  auto hung=[&](int i){for(const auto& j:g.world().joints())if(j.propA==i||j.propB==i)return true;return false;};
  for(size_t i=0;i<was.size()&&i<now.size();++i){const float d=length(now[i].pos-was[i].pos);if(d<.25f||now[i].broken||now[i].height()<.06f||hung(int(i))||length(was[i].pos-me)<1.2f||g.world().waterSurface(was[i].pos.x,was[i].pos.y)>was[i].z)continue;
   ++moved;char b[120];std::snprintf(b,sizeof b,"  %d@%.1f,%.1f->%.1f,%.1f",now[i].model,was[i].pos.x,was[i].pos.y,now[i].pos.x,now[i].pos.y);who+=b;}
  if(moved){++bad;o<<"  map "<<level<<": "<<moved<<" pushed"<<who<<"\n";o.flush();}}
 o<<(bad?"FAIL ":"PASS ")<<bad<<" maps\n";return !bad;
}
#define WADE(id,a,b,text) const bool id=add({.name="props-wade-" text,.summary="Nobody shoves the furniture on maps " #a "-" #b " about on the way to work",.standalone=[]{return wade(a,b,"props-wade-" text);}})
WADE(firstA,0,16,"c1-1");WADE(firstB,17,33,"c1-2");WADE(firstC,34,50,"c1-3");WADE(firstD,51,67,"c1-4");
WADE(d1,68,74,"1");WADE(d2,75,81,"2");WADE(d3,82,88,"3");WADE(d4,89,95,"4");WADE(d5,96,102,"5");WADE(d6,103,109,"6");WADE(d7,180,192,"7");WADE(d8,193,204,"8");
#define REST(id,a,b,text) const bool id=add({.name="props-rest-" text,.summary="Loose props on maps " #a "-" #b " go to sleep",.standalone=[]{return rest(a,b,"props-rest-" text);}})
REST(r1,0,33,"1");REST(r2,34,67,"2");REST(r3,68,90,"3");REST(r4,91,109,"4");REST(r5,110,145,"5");REST(r6,146,179,"6");REST(r7,180,192,"7");REST(r8,193,204,"8");
}}
