// Live painting (the Builder's own picture): cracks run, dirt gathers and plants come up while you watch, and the map keeps
// only how it ends. Wetness.h growToward, GpuRenderer::useProbes, Foliage.h sprout, scene.vert bendPlant.
//
// live-paint: a room is edited twice, the way the brush does it (the whole map drawn again under the same renderer):
//  - nothing sprouts the first time a map is looked at, nor when live painting is switched on over a map that is up;
//  - a dab starts from what was on the screen and gets to the painted map, closer every time, and then is still;
//  - how it ends is what a renderer that never heard of live painting draws;
//  - one more plant is one plant coming up. Pull it and plant it again, and it comes up again;
//  - switching it off in the middle (Play) is the painted map at once;
//  - and what a frame of it costs.
// Pictures: the strip, from bare to grown.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "game/EngineRegressionScene.h"
#include "world/ModelIds.h"
#include "renderer/Wetness.h"
#include <chrono>
#include <cstdio>
#include <thread>
namespace retro::lab {
namespace {
std::string fixed(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
constexpr int Plants=9;
Vec2 spot(int i){return {9.2f+.7f*float(i),8.3f+.45f*float(i%3)};}
void author(AuthoredMapData& m,bool painted,int plants){
 m.definition.ceiling=3.4f;m.definition.playerStart={12,5};m.layers[0].rows[10]=std::string(24,'#');
 for(float x:{8.f,12.f,16.f}){WorldLight lamp;lamp.position={x,6.5f};lamp.z=3.3f;lamp.intensity=1.3f;lamp.range=9;m.lights.push_back(lamp);}
 const auto mark=[&](int kind,float x1,float y1,float x2,float y2,float width,float amount,float z1=-1,float z2=-1){WearMark w;w.kind=kind;w.x1=x1;w.y1=y1;w.x2=x2;w.y2=y2;w.width=width;w.amount=amount;if(z1>=0)w.z1=z1,w.z2=z2;m.wearMarks.push_back(w);};
 if(painted){mark(WearMark::Crack,9,9.85f,11,9.85f,1.8f,.9f,1.8f,1.8f);mark(WearMark::Dirt,13,9.85f,15,9.85f,1.8f,.9f,1.6f,1.6f);mark(WearMark::Dirt,8,7,10,7,1.8f,.9f);mark(WearMark::Crack,14,7,16,7,1.8f,.9f);mark(WearMark::Decay,9,8.6f,15,8.6f,2.2f,.8f);}
 for(int i=0;i<plants;++i){const auto& s=model::size[size_t(model::grass_l)];const Vec2 at=spot(i);m.fixtures.push_back({model::grass_l,at,0,s[0]*.9f,s[1]*.9f,s[2]*.9f,1.3f*float(i),false});}}
std::shared_ptr<CustomCampaign> room(bool painted,int plants){auto m=regression::room();author(*m,painted,plants);return regression::campaign(m);}
using Picture=std::vector<std::uint32_t>;
Picture picture(Scene& s){const auto& r=*s.renderer;return Picture(r.pixels(),r.pixels()+size_t(r.width())*r.height());}
double apart(const Picture& a,const Picture& b){if(a.size()!=b.size())return 1e9;double sum=0;for(size_t i=0;i<a.size();++i)for(int k=0;k<24;k+=8)sum+=std::abs(int(a[i]>>k&255)-int(b[i]>>k&255));return sum/double(std::max<size_t>(1,a.size()))/3;}
void show(Scene& s,std::shared_ptr<CustomCampaign> map){s.game=std::make_unique<Game>(std::move(map));LabAccess::setCamera(s.g(),{12.f,4.2f},0,kPi*.5f,-14.f);}
const bool tube=add({
 .name="live-paint",.summary="the Builder's live painting: a dab of the brush starts from what was on the screen and grows into the painted map; plants sprout once, and the end is what the game draws",
 .friends={"weathering","growth"},.fixtures={"weathering"},
 .metrics=[](Scene& s,Report& rep){
  auto& R=*s.renderer;auto& plants=LabAccess::plants(R);double& clock=livePaintTime();const double was=clock;
  struct Restore{SoftwareRenderer& r;double was;~Restore(){r.setLivePainting(false);livePaintTime()=was;}} restore{R,was};
  const auto draw=[&]{R.render(s.g());};
  // The masks are baked on another thread in live painting. Hold the clock and wait for them, or for the last of the light.
  const auto wait=[&](auto done){const auto from=std::chrono::steady_clock::now();while(!done()&&std::chrono::steady_clock::now()-from<std::chrono::seconds(8)){std::this_thread::sleep_for(std::chrono::milliseconds(10));draw();}};
  const auto slotAt=[&](int plant){const Vec2 at=spot(plant);for(size_t i=0;i<s.g().world().fixtures().size();++i){const auto& f=s.g().world().fixtures()[i];if(length(f.position-at)<.01f)return plants.slotOf(s.g().level(),int(i));}return -1;};
  // How it ends, by a renderer that waits for everything.
  R.setLivePainting(false);R.forgetScene();clock=100;show(s,room(true,Plants));draw();draw();const Picture end=picture(s);s.shoot("the painted map");
  R.forgetScene();show(s,room(false,0));draw();draw();const Picture bare=picture(s);
  // A map with things in it, looked at for the first time.
  R.forgetScene();R.setLivePainting(true);show(s,room(true,Plants));draw();rep.check("nothing sprouts at first sight",!plants.sprouting(),"");
  R.setLivePainting(false);R.setLivePainting(true);show(s,room(true,Plants));draw();rep.check("nor when it is switched on over a map that is up",!plants.sprouting()&&plants.grown(slotAt(0))==1.f,"");
  // The dab.
  R.forgetScene();show(s,room(false,0));wait([&]{return apart(picture(s),bare)<.05;});rep.check("still before anybody paints",!R.livePaintingMoving(),"");
  show(s,room(true,Plants));draw();
  rep.check("plants wait in the ground",plants.sprouting()&&plants.grown(slotAt(0))<.01f&&plants.grown(slotAt(Plants-1))<.01f,fixed(plants.grown(slotAt(0)),3));
  wait([&]{return LabAccess::gpu(R)&&LabAccess::gpu(R)->livePaintMoving();});rep.check("the painted masks are on their way",LabAccess::gpu(R)&&LabAccess::gpu(R)->livePaintMoving(),"");
  const Picture first=picture(s);s.shoot("the brush comes down");const double whole=apart(bare,end),start=apart(first,bare);
  rep.check("it starts from what was on the screen",start<whole*.35,fixed(start)+" from the bare room, "+fixed(apart(first,end))+" from the end, "+fixed(whole)+" between them");
  double last=apart(first,end);bool closer=true;std::string steps=fixed(last);double worst=0,total=0;int frames=0;
  for(int step=0;step<6;++step){for(int i=0;i<30;++i){clock+=1/60.;const auto t=std::chrono::steady_clock::now();draw();const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();worst=std::max(worst,ms);total+=ms;++frames;}
   const double now=apart(picture(s),end);steps+=", "+fixed(now);closer&=now<=last+.15;last=now;if(step<4)s.shoot(fixed(.5*(step+1),1)+" s");}
  rep.check("every half second is nearer the end",closer,steps);rep.metric("live_frame_ms",total/std::max(1,frames),"ms");rep.metric("live_frame_worst_ms",worst,"ms");
  for(int i=0;i<600&&R.livePaintingMoving();++i){clock+=1/30.;draw();}rep.check("and then it is still",!R.livePaintingMoving()&&plants.grown(slotAt(3))==1.f,"");
  // The light is baked behind the paint. Give it its time and it is the same picture.
  {double off=apart(picture(s),end);wait([&]{off=apart(picture(s),end);return off<.05;});s.shoot("how it ends");rep.check("the end is what the game draws",off<.05,fixed(off,3)+" levels a pixel");}
  double quiet=0;for(int i=0;i<60;++i){const auto t=std::chrono::steady_clock::now();draw();quiet+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count()/60;}rep.metric("still_frame_ms",quiet,"ms");
  // One more plant among the rest.
  show(s,room(true,Plants-1));draw();rep.check("weeding is not planting",!plants.sprouting(),"");
  show(s,room(true,Plants));draw();{int up=0;for(int i=0;i<Plants;++i)up+=plants.grown(slotAt(i))==1.f;rep.check("planted again, it alone comes up again",plants.sprouting()&&up==Plants-1&&plants.grown(slotAt(Plants-1))<.01f,std::to_string(up)+" of "+std::to_string(Plants)+" are up");}
  // Drawn again halfway: it goes on from where it was.
  for(int i=0;i<30;++i){clock+=1/60.;draw();}const float half=plants.grown(slotAt(Plants-1));show(s,room(true,Plants));draw();const float on=plants.grown(slotAt(Plants-1));rep.check("another dab does not start it over",half>.02f&&std::fabs(on-half)<.02f,fixed(half,3)+" then "+fixed(on,3));
  // Play.
  R.forgetScene();show(s,room(false,0));wait([&]{return apart(picture(s),bare)<.05;});show(s,room(true,Plants));draw();wait([&]{return LabAccess::gpu(R)->livePaintMoving();});
  R.setLivePainting(false);draw();draw();{const double off=apart(picture(s),end);rep.check("Play in the middle of it is the painted map",off<.05&&!R.livePaintingMoving(),fixed(off,3));}
 }});
}
}
