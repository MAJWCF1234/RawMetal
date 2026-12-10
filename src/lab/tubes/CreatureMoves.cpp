// Authored creature moves (CREATURE_MOVE) and the skinbot's authored numbers (skinbot.* on its fixture): a clip plays
// in a creature's place when it reaches a moment, the first move whose state holds is chosen, and the records export
// and load back. Fixture moves.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <filesystem>
#include <fstream>

namespace retro::lab { namespace {
bool stood=false,puppet=false,hopped=false,screamed=false,stared=false,bugPuppet=false,roundTrip=false;int firstScream=-1;std::string walkerNote;
const bool registered=add({
 .name="creature-moves",.summary="a creature plays an authored clip at its moments; states choose between moves; skinbot numbers come from its fixture",
 .fixtures={"moves"},
 .setup=[](Scene& s){stood=puppet=hopped=screamed=stared=bugPuppet=roundTrip=false;firstScream=-1;LabAccess::playerCamera(s.g());
  const auto campaign=loadCustomCampaignFile("lab/fixtures/moves-room.rmc");const auto out=exportRmc(campaign->name,{{campaign->maps[0],-1}});
  const auto copy=std::filesystem::temp_directory_path()/"rm-moves-roundtrip.rmc";{std::ofstream f(copy,std::ios::binary);f<<out.text;}
  const auto again=loadCustomCampaignFile(copy);roundTrip=again->maps[0]->creatureMoves.size()==3&&again->maps[0]->creatureMoves[0].state=="calm_night"&&out.text.find("skinbot.damage=0")!=std::string::npos;},
 .step=[](Scene& s,float){Game& g=s.g();LabAccess::setCamera(g,{12.f,16.f},0.f,-kPi*.5f,2.f);LabAccess::playerCamera(g);
  if(s.frame==30)g.setState(stateId("wake_bug"),1);
  if(s.frame==60)g.setState(stateId("sk_hunt"),1);
  if(const auto* w=g.skinbotWalker())walkerNote=std::to_string(w->x)+","+std::to_string(w->y)+" yaw "+std::to_string(w->yaw);else walkerNote="none";
  const bool standing=g.animStandsIn(g.level(),-1);stood|=standing;
  for(const auto& p:g.animPuppets(g.level())){if(p.rig==AnimRig::Skinbot)puppet=true;if(p.rig==AnimRig::Creature)bugPuppet=true;}
  if(g.state("hopped")==1)hopped=true;if(g.state("screamed")==1){screamed=true;if(firstScream<0)firstScream=s.frame;}if(g.state("stared")==1)stared=true;},
 .capture=[](Scene& s,const Frame&){if(firstScream>=0&&s.frame==firstScream+12)s.shoot("scream");},
 .metrics=[](Scene&,Report& r){
  r.check("a creature plays its wake move",hopped&&bugPuppet,"");
  r.check("the skinbot plays its notice move in its own place",screamed&&stood&&puppet,"screamed "+std::to_string(screamed)+" stood "+std::to_string(stood)+" puppet "+std::to_string(puppet)+" stared "+std::to_string(stared)+" walker "+walkerNote);
  r.check("a move behind a state that does not hold is passed over",!stared,"");
  r.check("moves and the skinbot's numbers export and load back",roundTrip,"");}
});
}}
