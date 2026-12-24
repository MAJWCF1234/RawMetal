// A plant somebody put down by hand came up through the floor, and the floor has to look like it (FIXTURE rooted=1,
// CustomCampaign.cpp). The slab is broken by the same marks as the Growth brush's, but nobody wrote those down: they go
// where the plant goes, and they must not turn up in the file when the map is written out again.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <string>
namespace retro::lab {
namespace {
const bool registered=add({.name="rooted",.summary="plants placed by hand break the slab they stand in (rooted=1), and only those",.fixtures={"rooted"},
 .capture=[](Scene& s,const Frame&){if(!s.last())return;auto& g=s.g();LabAccess::setCamera(g,{10.5f,14.4f},.1f,-kPi*.5f,-14);s.renderer->render(g);s.shoot("rooted on the left, not on the right");
  LabAccess::setCamera(g,{8.2f,12.6f},.1f,-kPi*.5f,-30);s.renderer->render(g);s.shoot("the break, close");},
 .metrics=[](Scene& s,Report& r){const auto campaign=LabAccess::campaignOf(s.g());const auto& map=*campaign->maps[0];int made=0,at=0;
  for(const auto& w:map.wearMarks)if(w.roots){++made;for(const auto& f:map.fixtures)at+=f.traits&&f.traits->rooted&&std::hypot(f.position.x-w.x1,f.position.y-w.y1)<.01f;}
  r.check("three rooted plants, three breaks, each under its plant",made==3&&at==3&&map.wearMarks.size()==3,std::to_string(made)+" of "+std::to_string(map.wearMarks.size()));
  const auto text=exportRmc("Rooted",{{campaign->maps[0]}}).text;size_t kept=0,from=0;while((from=text.find("rooted=1",from))!=std::string::npos)++kept,++from;
  r.check("written out again: rooted=1 three times and no WEAR nobody wrote",kept==3&&text.find("\nWEAR|")==std::string::npos,std::to_string(kept));
  const auto again=loadCustomCampaignText(text,"again.rmc");r.check("and read back the same",again->maps[0]->wearMarks.size()==3);}});
}
}
