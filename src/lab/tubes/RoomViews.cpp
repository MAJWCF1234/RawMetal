// A walk round rooms of the Starter Map with a camera, for a person to look at. The list of places is a file, RM_VIEWS (or
// lab/room-views.txt): name|room|x|y|degrees|pitch, a line each. It says what it could not find and judges nothing else.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "world/CustomCampaign.h"
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
namespace retro::lab {
namespace {
struct View {std::string name,room;float x=12,y=12,yaw=0,pitch=0;};
std::vector<View> views(){std::vector<View> out;const char* at=std::getenv("RM_VIEWS");std::ifstream in(at?std::string(at):labRoot()+"/lab/room-views.txt");std::string l;
 while(std::getline(in,l)){if(l.empty()||l[0]=='#')continue;std::stringstream s(l);View v;std::string f;std::getline(s,v.name,'|');std::getline(s,v.room,'|');float* n[]={&v.x,&v.y,&v.yaw,&v.pitch};for(float* p:n)if(std::getline(s,f,'|'))*p=float(std::atof(f.c_str()));out.push_back(v);}return out;}
int missing=0;
const bool registered=add({.name="room-views",.summary="rooms of the Starter Map from a list of places (RM_VIEWS), in pictures",.fixtures={"work-look"},
 .setup=[](Scene& s){auto& g=s.g();LabAccess::playerCamera(g);LabAccess::bareHands(g);LabAccess::setGod(g,true);s.frames=6;},
 .capture=[](Scene& s,const Frame&){if(s.frame!=4)return;auto& g=s.g();missing=0;const auto map=LabAccess::campaignOf(g);
  for(const auto& v:views()){int level=-1;for(size_t i=0;i<map->maps.size();++i)if(map->maps[i]->name=="Starter Map / "+v.room)level=int(i);if(level<0){++missing;continue;}
   if(g.level()!=level)LabAccess::loadLevel(g,level);auto& p=LabAccess::player(g);p.pos={v.x,v.y};p.z=.02f;p.angle=v.yaw*kPi/180;p.pitch=v.pitch;for(int i=0;i<20;++i){g.update({},1/60.f);p.pos={v.x,v.y};p.angle=v.yaw*kPi/180;p.pitch=v.pitch;}
   for(int i=0;i<3;++i)s.renderer->render(g);s.shoot(v.name);}},
 .metrics=[](Scene&,Report& r){r.check("every room on the list is there",missing==0,std::to_string(missing));}});
}
}
