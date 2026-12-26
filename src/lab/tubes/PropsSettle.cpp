// Where a loose thing really ends up. Somebody put a cone half into a barrier when they were both scenery and nobody could
// tell; now one of them can. Wake the whole map, wait, write down where everything lies (tools/campaign/refresh.py --settled).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
namespace retro::lab { namespace {
bool settle(){std::ofstream o("props-settle.txt");int part=0,parts=1;if(const char* e=std::getenv("RM_WARD"))std::sscanf(e,"%d/%d",&part,&parts);
 for(int level=part;level<CampaignChunkCount;level+=parts){Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);auto& all=LabAccess::clutter(g);
  struct Pose{Vec2 at;float z;};std::vector<Pose> was;for(const auto& c:all)was.push_back({c.pos,c.z});std::vector<float> flew(all.size(),0);
  for(auto& c:all)if(!c.pinned&&!c.hung&&!c.broken){c.sleeping=false;c.restTime=0;}
  for(int f=0;f<60*5;++f){LabAccess::stepProps(g,1/60.f);for(size_t i=0;i<all.size()&&i<flew.size();++i)flew[i]=std::max(flew[i],length(all[i].pos-was[i].at));}
  o<<"MAP "<<level<<' '<<was.size()<<'\n';
  for(size_t i=0;i<was.size();++i){const auto& c=all[i];char line[200];std::snprintf(line,sizeof line,"%zu %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.3f\n",i,int(c.model),double(was[i].at.x),double(was[i].at.y),double(was[i].z),double(c.pos.x),double(c.pos.y),double(c.z),double(c.yaw),double(c.pitch),double(c.roll),double(flew[i]));o<<line;}
  }
 o<<"PASS"<<std::endl;return true;}
const bool registered=add({.name="props-settle",.summary="Every loose prop woken and left five seconds: where it lies, for tools/campaign/refresh.py --settled",.needsGpu=false,.standalone=settle});
}}
