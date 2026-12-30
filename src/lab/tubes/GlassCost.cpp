// glass-cost: what coloured light through coloured glass costs, on the worst floor we could think of: standing at the big window
// in The Works with every pane of it, the lab partition and both leaded walls in the lamps' way. The same picture with it on and
// off, turn about, so a card that is warming up cannot take sides.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "core/FrameProfile.h"
#include "renderer/SoftwareRenderer.h"
#include "world/CustomCampaign.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <vector>
namespace retro::lab {
namespace {
const bool a=add({.name="glass-cost",.summary="the frame at a wall of coloured glass, with and without the coloured light (RM_MAP)",.fixtures={"fathom-look"},
 .setup=[](Scene& s){auto& g=s.g();LabAccess::playerCamera(g);LabAccess::bareHands(g);LabAccess::setGod(g,true);s.frames=2;},
 .capture=[](Scene& s,const Frame&){if(s.frame!=1)return;const char* map=std::getenv("RM_MAP");if(!map)return;
  Game g(loadCustomCampaignFile(map));LabAccess::playerCamera(g);LabAccess::bareHands(g);LabAccess::setGod(g,true);
  auto stand=[&]{auto& p=LabAccess::player(g);p.pos={13.8f,15.4f};p.z=0;p.angle=1.5708f;p.pitch=-10;LabAccess::velocity(g)={};};
  for(int i=0;i<20;++i){stand();g.update({},1/60.f);}for(int i=0;i<30;++i)s.renderer->render(g);
  // The card's own clock: this program also reads the picture back and squeezes it, which is most of a frame here and none of one in play.
  constexpr int parts[]={perf::GpuScene,perf::GpuShafts,perf::GpuShadows,perf::GpuCompose};const char* names[]={"scene","shafts","shadows","compose"};
  const bool was=perf::enabled;perf::enabled=true;std::vector<double> ms[2][4];
  for(int round=0;round<8;++round)for(int on=0;on<2;++on){SoftwareRenderer::setGlassLight(on!=0);for(int i=0;i<3;++i)s.renderer->render(g);
   for(int i=0;i<6;++i){perf::costs.fill(0);s.renderer->render(g);for(int k=0;k<4;++k)ms[on][k].push_back(perf::costs[size_t(parts[k])]);}}
  perf::enabled=was;SoftwareRenderer::setGlassLight(true);
  for(int on=0;on<2;++on)for(int k=0;k<4;++k){auto& v=ms[on][k];std::sort(v.begin(),v.end());s.board[std::string(names[k])+(on?"_on":"_off")]=v[v.size()/2];}},
 .metrics=[](Scene& s,Report& r){double more=0;for(const char* n:{"scene","shafts","shadows","compose"}){const double off=s.board[std::string(n)+"_off"],on=s.board[std::string(n)+"_on"];r.metric(std::string("glass.")+n+"_off_ms",off,"ms");r.metric(std::string("glass.")+n+"_on_ms",on,"ms");more+=on-off;}
  r.metric("glass.more_ms",more,"ms");r.check("coloured light costs under two milliseconds at the worst window",s.board["scene_on"]>0&&more<2);}});
}
}
