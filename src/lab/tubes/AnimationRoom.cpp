// Authored animations (world/Animation.h): the room's ambush waits for the player, counts its delay, plays the
// skinbot limb by limb, is gone after its life, and (once) never comes back. Fixture anim-room.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

namespace retro::lab { namespace {
struct Seen {bool struck=false,person=false,creature=false,crate=false,tipped=false,chained=false,pulled=false;bool early=false,counted=false,appeared=false,reared=false,lunged=false,gone=false,back=false,sound=false,roundTrip=false;float began=-1,ended=-1;std::string note;};
Seen seen;
const bool registered=add({
 .name="animation",.summary="an authored animation clip and its spawn: waits, plays the posed skinbot, sounds, despawns, once; its records export and load back",
 .fixtures={"animation"},
 .setup=[](Scene& s){seen={};Game& g=s.g();LabAccess::setGod(g,true);
  // The records survive the exporter.
  const auto campaign=loadCustomCampaignFile("lab/fixtures/anim-room.rmc");
  const auto out=exportRmc(campaign->name,{{campaign->maps[0],-1}});
  const auto copy=std::filesystem::temp_directory_path()/"rm-anim-roundtrip.rmc";{std::ofstream f(copy,std::ios::binary);f<<out.text;}
  const auto again=loadCustomCampaignFile(copy);const auto& a=*campaign->maps[0];const auto& b=*again->maps[0];
  seen.roundTrip=b.animClips.size()==a.animClips.size()&&b.animClips.size()==5&&b.animSpawns.size()==a.animSpawns.size()&&b.animSpawns.back().once&&std::fabs(b.animSpawns.back().yaw-a.animSpawns.back().yaw)<.001f;
  for(size_t i=0;seen.roundTrip&&i<a.animClips.size();++i)seen.roundTrip=a.animClips[i].rig==b.animClips[i].rig&&a.animClips[i].index==b.animClips[i].index&&a.animClips[i].keys.size()==b.animClips[i].keys.size();
  for(size_t i=0;seen.roundTrip&&i<a.animClips[0].keys.size();++i)seen.roundTrip=a.animClips[0].keys[i].v==b.animClips[0].keys[i].v&&a.animClips[0].keys[i].time==b.animClips[0].keys[i].time&&a.animClips[0].keys[i].text==b.animClips[0].keys[i].text;},
 // One tick of play a frame. The player stands off for a second, walks into the radius, and watches.
 .step=[](Scene& s,float){Game& g=s.g();const bool close=s.frame>=60&&s.frame<330;
  const bool away=s.frame>=330&&s.frame<390;
  LabAccess::setCamera(g,{12.f,close||s.frame>=390?13.6f:19.5f},0.f,-kPi*.5f,2.f);
  (void)away;
  std::vector<AnimPuppet> puppets;
  for(const auto& p:g.animPuppets(g.level())){if(p.rig==AnimRig::Skinbot)puppets.push_back(p);if(p.rig==AnimRig::Person)seen.person=true;if(p.rig==AnimRig::Creature)seen.creature=true;if(p.rig==AnimRig::Model){seen.crate=true;if(std::fabs(p.pose.pitch)>.2f&&p.pose.size[0]>1.05f)seen.tipped=true;}}
  if(g.state("ambush_struck")==1)seen.struck=true;if(g.state("chain_done")==7)seen.chained=true;
  if(s.frame<60&&!puppets.empty())seen.early=true;
  if(s.frame>=60&&s.frame<85&&puppets.empty())seen.counted=true;
  if(!puppets.empty()){const auto& p=puppets[0];if(seen.began<0)seen.began=float(s.frame);seen.appeared=true;
   if(p.z>.15f&&p.pose.limb[0][2]>1.f)seen.reared=true;
   if(p.pos.y>10.8f)seen.lunged=true;
   if(s.frame>=390)seen.back=true;}
  else if(seen.appeared&&seen.ended<0)seen.ended=float(s.frame);
  for(const auto& e:g.sounds())if(e.sound==Sound::SkinbotSurge)seen.sound=true;},
 .capture=[](Scene& s,const Frame&){for(int at:{92,114,135,150,165,185})if(s.frame==at)s.shoot("anim-"+std::to_string(at));},
 .metrics=[](Scene&,Report& r){
  r.check("nothing before the player comes near",!seen.early,"");
  r.check("its delay runs before it appears",seen.counted&&seen.appeared,"first seen at frame "+std::to_string(seen.began));
  r.check("it rears with both blades up",seen.reared,"");
  r.check("it lunges toward the player",seen.lunged,"");
  r.check("its sound key is heard",seen.sound,"");
  r.check("it is gone when its life ends",seen.ended>0&&std::fabs((seen.ended-seen.began)-180.f)<6.f,"lived "+std::to_string(seen.ended-seen.began)+" frames of 180");
  r.check("a state key sets a state, which starts other spawns",seen.struck&&seen.chained,"");
  r.check("the same records play a person, a creature and a library model",seen.person&&seen.creature&&seen.crate,"");
  r.check("a model is tipped and grown by its keys",seen.tipped,"");
  r.check("once: coming back does not play it again",!seen.back,"");
  r.check("its records export and load back",seen.roundTrip,"");}
});
}}
