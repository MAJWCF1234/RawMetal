// tools/campaign/refresh.py turns fixed boxes into ones you can throw, and has to know how high each one is. Python has
// guessed at our floors before. Ask the engine.
#include "lab/Lab.h"
#include "world/World.h"
#include "world/CampaignMaps.h"
#include "world/WorldDefinition.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
namespace retro::lab { namespace {
bool heights(){std::ofstream o("fixture-heights.txt");int part=0,parts=1;if(const char* e=std::getenv("RM_WARD"))std::sscanf(e,"%d/%d",&part,&parts);
 for(int level=part;level<CampaignChunkCount;level+=parts){const World w(level);const auto m=w.mapData();if(!m)continue;
  o<<"MAP "<<level<<' '<<m->fixtures.size()<<'\n';
  for(size_t i=0;i<m->fixtures.size();++i){const auto& f=m->fixtures[i];char line[96];std::snprintf(line,sizeof line,"%zu %d %.4f\n",i,f.model,double(w.floorHeight(f.position.x,f.position.y)+f.base));o<<line;}
  // The ceiling over every quarter metre, for what hangs from it.
  o<<"CEIL "<<level;for(int y=0;y<96;++y)for(int x=0;x<96;++x){const Vec2 p{(x+.5f)*.25f,(y+.5f)*.25f};o<<' '<<int(w.floorHeight(p.x,p.y)*100)<<','<<int(w.ceilingHeight(p.x,p.y)*100);}o<<'\n';}
 o<<"PASS"<<std::endl;return true;}
const bool registered=add({.name="fixture-heights",.summary="Every campaign fixture's height, and the floor and ceiling, for tools/campaign/refresh.py",.needsGpu=false,.standalone=heights});
}}
