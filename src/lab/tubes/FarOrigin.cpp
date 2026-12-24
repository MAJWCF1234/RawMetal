// A map does not have to start at zero. Three rooms in a row, joined at open seams, are played and drawn at the origin and
// again 2.4 and 4.8 kilometres out, which is as far as anybody has asked an underground city to go.
//
// far-origin: the same walk, east across both seams through a stack of crates, at each distance:
//  - the player ends up in the same place, in the same room, and so does every crate they shouldered;
//  - the picture is as sharp and as bright, from the start, on a seam, and at the end. Not the same to the last stain: how a
//    floor is worn is noise laid over the whole world, so a room five kilometres off has had a different life.
// Maps are drawn and simulated in their own metres (Game::chunkOffset is only ever added to a difference), so the only way
// to fail this is to add an origin to something small. Which is an easy thing to write.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "game/EngineRegressionScene.h"
#include "world/ModelIds.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
namespace retro::lab {
namespace {
std::string fixed(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
std::shared_ptr<CustomCampaign> rooms(Vec2 from){std::shared_ptr<CustomCampaign> out;
 for(int i=0;i<3;++i){auto m=regression::room();m->definition.origin={from.x+24.f*float(i),from.y};m->definition.playerStart={6,12};m->definition.ceiling=4;
  for(int y:{10,11,12,13}){auto& row=m->layers[0].rows[size_t(y)];if(i<2)row[23]='.';if(i>0)row[0]='.';}
  m->openEast=i<2;m->openWest=i>0;
  for(float x:{6.f,18.f}){WorldLight l;l.position={x,8.f+2.f*float(i)};l.z=3.8f;l.intensity=1.2f;l.range=11;l.kelvin=2700.f+900.f*float(i);m->lights.push_back(l);}
  m->structures.push_back({4.f+3*float(i),4,5.f+3*float(i),9,0,2.4f,false,3});m->structures.push_back({15,15,19,16,0,1.1f,false,2});
  for(int k=0;k<4;++k){ClutterSpawn c{7,{13.f+.2f*float(k%2),11.f+.62f*float(k)},0,0};c.model=model::prop_cardboard_box;c.width=c.depth=c.height=.5f;m->clutterSpawns.push_back(c);}
  if(!out)out=regression::campaign(m);else out->maps.push_back(m);}
 return out;}
struct Trip {std::array<std::vector<std::uint32_t>,3> seen;Vec2 at{};int level=-1;std::vector<Point3> crates;};
Trip walk(Scene& s,Vec2 from){Trip t;s.renderer->forgetScene();s.game=std::make_unique<Game>(rooms(from));Game& g=s.g();LabAccess::setCamera(g,{6.f,12.f},0,0,0);
 const auto look=[&](int k,const char* what){for(int i=0;i<3;++i)s.renderer->render(g);const auto& r=*s.renderer;t.seen[size_t(k)].assign(r.pixels(),r.pixels()+size_t(r.width())*r.height());s.shoot(std::string(what)+(from.x?", "+fixed(from.x/1000,1)+" km out":", at the origin"));};
 for(int i=0;i<60;++i)g.update({},1/60.f);look(0,"the start");
 InputState east;east.forward=true;for(int i=0;i<600;++i){LabAccess::player(g).angle=0;g.update(east,1/60.f);if(i==299)look(1,"halfway");}
 for(int i=0;i<90;++i)g.update({},1/60.f);look(2,"the end");
 t.level=g.level();t.at=g.player().pos;for(const auto& c:g.clutter())t.crates.push_back({c.pos.x,c.pos.y,c.z});return t;}
double apart(const std::vector<std::uint32_t>& a,const std::vector<std::uint32_t>& b){if(a.size()!=b.size()||a.empty())return 1e9;double sum=0;for(size_t i=0;i<a.size();++i)for(int k=0;k<24;k+=8)sum+=std::abs(int(a[i]>>k&255)-int(b[i]>>k&255));return sum/double(a.size())/3;}
// How much happens between one pixel and the next. Numbers that ran out of digits crawl and go blocky, and this moves.
double detail(const std::vector<std::uint32_t>& a){double sum=0;for(size_t i=1;i<a.size();++i)sum+=std::abs(int(a[i]>>8&255)-int(a[i-1]>>8&255));return sum/double(std::max<size_t>(1,a.size()));}
const bool tube=add({
 .name="far-origin",.summary="three joined rooms walked and drawn at the origin and 2.4 and 4.8 km out: the same places, the same crates, pictures as sharp",
 .friends={"open-space"},.fixtures={"weathering"},
 .metrics=[](Scene& s,Report& rep){
  const Trip home=walk(s,{0,0});rep.check("the walk crosses a seam",home.level>0,"map "+std::to_string(home.level)+" at "+fixed(home.at.x)+", "+fixed(home.at.y));
  for(const Vec2& out:std::array<Vec2,2>{{{2400,-2400},{4800,4800}}}){const Trip t=walk(s,out);const std::string where=fixed(out.x/1000,1)+" km out";
   rep.check("the same place, "+where,t.level==home.level&&length(t.at-home.at)<.02f,fixed(length(t.at-home.at),4)+" m off");
   float worst=t.crates.size()==home.crates.size()?0.f:99.f;for(size_t i=0;i<std::min(t.crates.size(),home.crates.size());++i)worst=std::max(worst,length(Vec2{t.crates[i].x-home.crates[i].x,t.crates[i].y-home.crates[i].y}));rep.check("the same crates, "+where,worst<.05f,fixed(worst,4)+" m off");
   double off=0,sharp=0;for(int k=0;k<3;++k){off=std::max(off,apart(t.seen[size_t(k)],home.seen[size_t(k)]));const double a=detail(home.seen[size_t(k)]);sharp=std::max(sharp,std::fabs(detail(t.seen[size_t(k)])-a)/std::max(.01,a));}
   rep.check("the same picture but for the stains, "+where,off<2&&sharp<.06,fixed(off,3)+" levels a pixel, "+fixed(sharp*100,1)+"% off in detail");}}});
}
}
