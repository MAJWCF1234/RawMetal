// What floors remember (renderer/Wetness.h bakeWear): the WEAR records, and the dust and polish every room has.
#include "lab/Lab.h"
#include "lab/LabFixture.h"
#include "renderer/Wetness.h"
#include <cmath>
#include <cstdio>
namespace retro::lab {
namespace {
const bool wear=add({
 .name="floor-wear",.summary="dust along the walls and not in the middle, polish on the path, oil where it was spilt, and nothing outside the room",
 .fixtures={"floor-wear"},
 .setup=[](Scene&){},
 .metrics=[](Scene& s,Report& r){
  const World& w=s.g().world();const auto mask=bakeWear(w);constexpr int N=WetnessMask::Size;
  auto at=[&](float x,float y,int channel){const size_t i=size_t(int(y/WetnessMask::Texel)*N+int(x/WetnessMask::Texel));return i<mask.size()?double((mask[i]>>(channel*8))&255u)/255.:-1.;};
  auto text=[](double v){char b[32];std::snprintf(b,sizeof b,"%.2f",v);return std::string(b);};
  enum{Dust,Polish,Oil};
  r.check("the three WEAR records load",w.wearMarks().size()==3,std::to_string(w.wearMarks().size()));
  r.check("dust gathers along a wall",at(1.2f,6.f,Dust)>.5,text(at(1.2f,6.f,Dust)));
  r.check("and not in the middle of the floor",at(4.f,6.f,Dust)<.02,text(at(4.f,6.f,Dust)));
  r.check("the path is polished",at(12.f,8.f,Polish)>.9,text(at(12.f,8.f,Polish)));
  r.check("and only the path",at(14.f,8.f,Polish)<.02,text(at(14.f,8.f,Polish)));
  r.check("feet keep it clean of dust",at(12.f,2.1f,Dust)<.1,text(at(12.f,2.1f,Dust)));
  r.check("oil lies where it was spilt",at(7.f,12.f,Oil)>.9&&at(9.f,12.f,Oil)<.02,text(at(7.f,12.f,Oil)));
  r.check("a dust patch lies where it was put",at(17.f,12.f,Dust)>.9,text(at(17.f,12.f,Dust)));
  r.check("two bakes agree",mask==bakeWear(w),"");},
 .needsGpu=true});
}
}
