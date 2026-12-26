// A save from last week, on this week's maps. Two runs: RM_SAVE_WRITE=1 with the old maps (RM_ASSET_ROOT) writes a save in
// every campaign room into RM_LOAD_SAVES; without it they are loaded and every room is held up against a fresh one.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/CampaignExport.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
namespace retro::lab {
namespace {
bool across(){
 std::ofstream o("saves-across.txt");const char* dir=std::getenv("RM_LOAD_SAVES");if(!dir){o<<"FAIL RM_LOAD_SAVES not set\n";return false;}
 const bool write=std::getenv("RM_SAVE_WRITE")!=nullptr;int part=0,parts=1,bad=0,rooms=0,missing=0,twice=0;if(const char* e=std::getenv("RM_WARD"))std::sscanf(e,"%d/%d",&part,&parts);
 std::filesystem::create_directories(dir);
 for(int level=part;level<CampaignChunkCount;level+=parts){if(level>109&&level<179)continue;const auto file=std::filesystem::path(dir)/(std::to_string(level)+".rms");
  Game fresh;LabAccess::setGod(fresh,true);LabAccess::loadLevel(fresh,level);for(int i=0;i<30;++i)fresh.update({},1/60.f);
  if(write){const auto data=LabAccess::encodeSave(fresh);std::ofstream(file,std::ios::binary)<<data;++rooms;continue;}
  std::ifstream in(file,std::ios::binary);if(!in)continue;std::string data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());++rooms;
  Game g;if(!LabAccess::decodeSave(g,data)){++bad;o<<"FAIL "<<level<<" refused: "<<Game::lastLoadFailure()<<'\n';continue;}
  LabAccess::setGod(g,true);for(int i=0;i<30;++i)g.update({},1/60.f);
  const auto& a=LabAccess::clutter(fresh);const auto& b=LabAccess::clutter(g);std::vector<char> used(b.size(),0);int lost=0,extra=0;std::string first;
  for(const auto& c:a){if(c.model<0||c.broken)continue;int hit=-1;float best=.6f;for(size_t k=0;k<b.size();++k){if(used[k]||b[k].model!=c.model||b[k].broken)continue;const float d=length(b[k].pos-c.pos)+std::fabs(b[k].z-c.z);if(d<best){best=d;hit=int(k);}}
   if(hit<0){++lost;if(first.empty())first="no "+std::to_string(c.model)+" at "+std::to_string(c.pos.x)+","+std::to_string(c.pos.y);}else used[size_t(hit)]=1;}
  for(size_t k=0;k<b.size();++k)if(!used[k]&&b[k].model>=0&&!b[k].broken){++extra;if(first.empty())first="extra "+std::to_string(b[k].model)+" at "+std::to_string(b[k].pos.x)+","+std::to_string(b[k].pos.y);}
  missing+=lost;twice+=extra;if(lost||extra){++bad;o<<"FAIL "<<level<<": "<<lost<<" missing, "<<extra<<" too many of "<<a.size()<<"; "<<first<<'\n';}o.flush();}
 o<<(bad?"FAIL ":"PASS ")<<rooms<<" rooms, "<<bad<<" wrong, "<<missing<<" props missing, "<<twice<<" too many\n";return !bad&&rooms>0;}
const bool added=add({.name="saves-across",.summary="Saves written on older maps, loaded on these: every prop once and where it belongs (RM_LOAD_SAVES, RM_SAVE_WRITE)",.needsGpu=false,.standalone=across});
}}
