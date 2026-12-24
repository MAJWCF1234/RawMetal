// A dead man and the things round him, both ways (physics/BodyGuest.h). Props used to be cardboard cutouts to a corpse:
// infinitely heavy and on rails, and he was air to them. Here a crate has to pay for shoving him, sits on him, holds him
// down; he takes a mug off the floor with his arm as he goes, and drags a chair behind him.
//
// body-push: the numbers, twice over where it matters (the same twice; 60 against 144 frames a second).
// body-push-film: the same scenes as strips, for eyes (body-push-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "game/physics/PropBodies.h"
#include "world/ModelIds.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
Clutter thing(int model,Vec2 at,float z=0,float kg=-1,float yaw=0,float scale=1){Clutter c;c.kind=7;c.model=model;c.dims=Game::propTraits(model).size;for(auto& d:c.dims)d*=scale;c.pos=c.home=at;c.z=c.homeZ=z;c.yaw=yaw;c.sleeping=true;
 if(kg>0){auto t=std::make_shared<EntityTraits>();t->mass=kg;t->health=-1;t->breakable=0;c.traits=t;}return c;}
// The middle of a frame: the health bar is not what is being judged.
Image middle(const Image& i){const int w=i.width*11/20,h=i.height*11/20,x0=(i.width-w)/2,y0=(i.height-h)*2/5;Image o(w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)o.at(x,y)=i.pixels[size_t(y0+y)*size_t(i.width)+size_t(x0+x)];return o;}
struct Stage {
 std::unique_ptr<Game> game;SoftwareRenderer& r;bool film=false;float dt=1.f/60;int frame=0;std::vector<Image> strip;Vec2 lookAt{12,12};Vec2 from{0,-3.2f};float eye=1.3f;int every=6;
 Stage(SoftwareRenderer& renderer,std::vector<Vec2> men,float hz=60,bool pictures=false,float yaw=0):r(renderer),film(pictures),dt(1/hz){
  auto m=regression::room();m->definition.playerStart={3,3};if(film)for(Vec2 at:{Vec2{10,9},Vec2{15,11},Vec2{11,15}})m->lights.push_back({at,3.1f,WorldLightMount::Ceiling,0,1.3f,11});
  for(size_t i=0;i<men.size();++i){auto g=regression::guard(men[i],men[i]);g.visual=ActorVisual(int(ActorVisual::Cleanup)+int(i)%3);g.scale=1.75f;g.ai.armed=false;
   for(auto&k:g.keys)k.yaw=yaw;g.damageState=stateId("push_damage_"+std::to_string(i));g.deadState=stateId("push_dead_"+std::to_string(i));m->actorTracks.push_back(g);}
  LabAccess::resetRenderer(r);game=std::make_unique<Game>(regression::campaign(m));LabAccess::player(*game).pos={3,3};LabAccess::setGod(*game,true);LabAccess::bareHands(*game);LabAccess::clutter(*game).clear();every=int(std::lround(hz/10));if(film)r.render(*game);}   // (the first picture of a new game throws the old one's bodies out)
 Carcass* body(int man=0){auto* c=LabAccess::humanCorpse(r,*game,man);return c?&c->carcass:nullptr;}
 std::vector<Clutter>& props(){return LabAccess::clutter(*game);}
 void tick(){
  if(film){auto&p=LabAccess::player(*game);p.pos={3,3};}
  game->update({},dt);
  for(size_t i=0;i<game->npcActors().size();++i)if(game->npcDeath(i).dead)body(int(i));
  if(film&&frame%every==0){auto& cam=LabAccess::player(*game);const Player was=cam;const Vec2 at=lookAt+from;const float drop=eye-.35f;
   LabAccess::setCamera(*game,at,eye-cam.eye,std::atan2(lookAt.y-at.y,lookAt.x-at.x),-std::atan2(drop,length(from))*140.f);r.render(*game);
   strip.push_back(scaled(middle(Image::of(r.pixels(),r.width(),r.height())),320,180));cam=was;}
  ++frame;}
 void run(float seconds){for(int i=0,n=int(std::lround(seconds/dt));i<n;++i)tick();}
 void kill(int man,Vec2 from){LabAccess::killNpc(*game,size_t(man),from);}
 void save(const std::string& name,int columns=6){if(!film||strip.empty())return;const int w=320,h=180,rows=int((strip.size()+size_t(columns)-1)/size_t(columns));Image out(w*columns,h*rows,0x101010);
  for(size_t i=0;i<strip.size();++i){const int x0=int(i%size_t(columns))*w,y0=int(i/size_t(columns))*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=strip[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,n2(double(i)*every*dt)+" S",0xffff60);}
  savePng("body-push-"+name+".png",out);}
};
// How deep the body's skin is in a prop's box, at worst (m), and how many corners.
int inside(Carcass& c,const Clutter& p,float slack=.015f){const auto sz=p.size();const float h=p.height(),cy=std::cos(p.yaw),sy=std::sin(p.yaw);if(std::fabs(p.pitch)+std::fabs(p.roll)>.05f)return 0;int n=0;
 for(const auto& f:c.triangles())for(const auto& v:f.v){const float dx=v.p.x-p.pos.x,dy=v.p.y-p.pos.y,lx=dx*cy+dy*sy,ly=-dx*sy+dy*cy;if(std::fabs(lx)<sz[0]*.5f-slack&&std::fabs(ly)<sz[1]*.5f-slack&&v.p.z>p.z+slack&&v.p.z<p.z+h-slack)++n;}return n;}
struct Slide {float prop=0,body=0,overlap=0;Point3 end{},man{};bool rest=false;int in=0;};
// A man down at (12,12); a crate of `kg` sent at his middle along +x at `speed`.
Slide slide(SoftwareRenderer& r,float kg,float speed,bool man,float hz=60,bool film=false,const char* name=nullptr){
 Stage s(r,{{12,12}},hz,film);Point3 c{12,12,.1f};if(man){s.kill(0,{12,12});const bool f=s.film;s.film=false;s.run(5);s.film=f;s.frame=0;if(auto* b=s.body())c=b->centre();}
 auto crate=thing(model::wooden_crate,{c.x-1.5f,c.y},0,kg,0,.6f);crate.velocity={speed,0};crate.sleeping=false;s.props()={crate};s.lookAt={c.x,c.y};
 Slide out;for(int i=0,n=int(3/s.dt);i<n;++i){s.tick();if(man)if(auto* b=s.body()){out.overlap=std::max(out.overlap,b->overlap());out.in=std::max(out.in,inside(*b,s.props()[0],.03f));}}
 out.prop=s.props()[0].pos.x-crate.pos.x;out.end={s.props()[0].pos.x,s.props()[0].pos.y,s.props()[0].z};if(man)if(auto* b=s.body()){out.man=b->centre();out.body=out.man.x-c.x;out.rest=b->asleep();}
 if(name)s.save(name);return out;}
bool numbers(){
 std::ofstream o("body-push.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 auto storage=std::make_unique<SoftwareRenderer>(160,90);auto& r=*storage;
 // 1. A crate slid into him: he costs it its way, by weight.
 {const auto light=slide(r,9,4,true),alone=slide(r,9,4,false),heavy=slide(r,90,4,true),heavyAlone=slide(r,90,4,false);
  o<<"SLID INTO HIM at 4 m/s: 9 kg goes "<<n2(light.prop)<<" m (alone "<<n2(alone.prop)<<"), he goes "<<n2(light.body)<<"; 90 kg goes "<<n2(heavy.prop)<<" m (alone "<<n2(heavyAlone.prop)<<"), he goes "<<n2(heavy.body)<<"\n";
  check(alone.prop>1&&light.prop<alone.prop-.2f,"a 9 kg crate slid into a body is stopped short by him");
  check(light.body>.003f&&heavy.body>light.body*2,"he gives a little to a light crate and a lot to a heavy one");
  check(heavy.prop>light.prop,"a heavy crate gets further through him than a light one");
  check(light.in==0&&heavy.in<=6,"neither goes into him (3 cm; "+std::to_string(light.in)+" and "+std::to_string(heavy.in)+" corners)");
  check(light.rest&&heavy.rest,"he comes to rest again after both");
  const auto again=slide(r,90,4,true);check(again.end.x==heavy.end.x&&again.man.x==heavy.man.x&&again.man.y==heavy.man.y,"the same twice, to the bit");
  const auto fast=slide(r,90,4,true,144);const float dp=std::hypot(fast.end.x-heavy.end.x,fast.end.y-heavy.end.y),db=std::hypot(fast.man.x-heavy.man.x,fast.man.y-heavy.man.y);
  check(dp<.05f&&db<.05f,"60 and 144 frames a second end alike (crate "+n2(dp*100,1)+" cm apart, him "+n2(db*100,1)+")");}
 // 2. Dropped on him: it lies on him, and both sleep.
 {Stage s(r,{{12,12}});s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();auto crate=thing(model::wooden_crate,{c.x,c.y},.7f,12,.3f,.6f);crate.dims={.9f,.9f,.3f};crate.sleeping=false;s.props()={crate};s.run(5);b=s.body();
  float floorGap=s.props()[0].z;const auto& p=s.props()[0];o<<"DROPPED ON HIM: the crate's lowest at "<<n2(p.z,3)<<" m, tilted "<<n2(std::hypot(p.pitch,p.roll)*57.3f,0)<<" deg, "<<(p.sleeping?"asleep":"awake")<<"; him "<<(b->asleep()?"asleep":"awake")<<"\n";
  check(p.z+p.height()*.5f>.2f&&length(p.pos-Vec2{c.x,c.y})<.6f,"a crate dropped on him rests on him, not through him");check(p.sleeping&&b->asleep(),"and the two of them come to rest");
  check(inside(*b,p,.03f)==0,"with nothing of him in it (3 cm)");
  // Saved and loaded as they lie.
  const auto lay=b->triangles();const Clutter was=p;const auto bytes=LabAccess::encodeSave(*s.game);const bool loaded=LabAccess::decodeSave(*s.game,bytes);LabAccess::corpses(r).clear();b=s.body();
  bool same=loaded&&b&&b->triangles().size()==lay.size();if(same)for(size_t i=0;i<lay.size()&&same;++i)for(int k=0;k<3;++k)same&=lay[i].v[k].p.x==b->triangles()[i].v[k].p.x&&lay[i].v[k].p.z==b->triangles()[i].v[k].p.z;
  check(same&&s.props()[0].pos.x==was.pos.x&&s.props()[0].z==was.z,"saved and loaded, he and the crate on him lie exactly as they lay");
  const float z=s.props()[0].z;s.run(1);check(std::fabs(s.props()[0].z-z)<.01f,"and stay there");}
 // 3. Pinned and dragged: by an ankle, with and without a load on him.
 {float went[2]{};for(int load=0;load<2;++load){Stage s(r,{{12,12}});s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();
   if(load){auto crate=thing(model::wooden_crate,{c.x,c.y},.5f,150,0,.9f);crate.dims={1.4f,1.4f,.15f};crate.sleeping=false;s.props()={crate};s.run(2);b=s.body();}
   int part=-1;Point3 local{};b->nearest({c.x,c.y+1.2f,.1f},part,local);const Point3 grip=b->held(part,local);const Point3 start=b->centre();
   for(int i=0;i<90;++i){const float t=std::min(1.f,i/60.f);b->hold(part,local,{grip.x,grip.y+1.2f*t,grip.z+.4f*std::min(1.f,t*3)});s.tick();b=s.body();b->advance(s.game->chunkWorld(0),b->age()+s.dt);}
   if(load){const auto& p=s.props()[0];o<<"  the 150 kg: at "<<n2(p.pos.x-c.x)<<","<<n2(p.pos.y-c.y)<<" from his middle, lowest "<<n2(p.z)<<", tilted "<<n2(std::hypot(p.pitch,p.roll)*57.3f,0)<<"\n";}
   {float top=0;for(const auto& f:b->triangles())top=std::max(top,f.v[0].p.z);o<<"  highest of him "<<n2(top)<<"\n";}
   went[load]=std::hypot(b->centre().x-start.x,b->centre().y-start.y);b->letGo();}
  o<<"DRAGGED 1.2 m: free he goes "<<n2(went[0])<<" m, under 150 kg "<<n2(went[1])<<"\n";check(went[0]>.5f,"dragged free he comes along");check(went[1]<went[0]*.7f,"under a 150 kg crate he is held down");}
 // 4. He goes down among things: what he falls on, and what he falls against, moves.
 {Stage s(r,{{12,12}});s.props()={thing(model::mug,{11.8f,11.25f}),thing(model::mug,{12.2f,11.1f}),thing(model::office_file_binder,{12,11.4f}),thing(model::prop_cardboard_box,{12.05f,10.7f},0,1.f)};std::vector<Clutter> was=s.props();s.run(.2f);
  s.kill(0,{12,14});s.run(4);auto* b=s.body();int moved=0;float most=0;for(size_t i=0;i<was.size();++i){const float d=length(s.props()[i].pos-was[i].pos);moved+=d>.02f||s.props()[i].broken;most=std::max(most,d);o<<"  FELL AMONG: prop "<<i<<" moved "<<n2(d,3)<<" m"<<(s.props()[i].broken?" (broken)":"")<<"\n";}
  check(moved>=2,"falling among small things he knocks them about ("+std::to_string(moved)+" of "+std::to_string(was.size())+" moved, "+n2(most)+" m at most)");check(b->asleep(),"and comes to rest with them");}
 // 5. Dragged through light things: they go with him.
 {Stage s(r,{{12,12}});s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();for(int i=0;i<4;++i)s.props().push_back(thing(model::prop_cardboard_box,{c.x-.6f+.4f*float(i),c.y+1.6f},0,1.f));const auto was=s.props();
  int part=-1;Point3 local{};b->nearest({c.x,c.y+1.2f,.1f},part,local);const Point3 grip=b->held(part,local);
  for(int i=0;i<150;++i){const float t=std::min(1.f,i/120.f);b->hold(part,local,{grip.x,grip.y+2.5f*t,grip.z+.15f});s.tick();b=s.body();b->advance(s.game->chunkWorld(0),b->age()+s.dt);}
  b->letGo();int moved=0;for(size_t i=0;i<was.size();++i)moved+=length(s.props()[i].pos-was[i].pos)>.05f;check(moved>=1,"dragged through a row of boxes he takes them along ("+std::to_string(moved)+" of 4)");}
 // What he lies on breaks: he comes down with it. (Asleep on a crate that was no longer there, he hung in the air.)
 {Stage s(r,{{12,12}});s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();int part=-1;Point3 local{};b->nearest({c.x,c.y,.3f},part,local);const Point3 grip=b->held(part,local);
  auto lift=[&](float up){b->hold(part,local,{grip.x,grip.y,grip.z+up});s.tick();b=s.body();b->advance(s.game->chunkWorld(0),b->age()+s.dt);};
  for(int i=0;i<120;++i)lift(1.7f*std::min(1.f,float(i)/80));auto box=thing(model::prop_cardboard_box,{c.x,c.y});box.dims={2.2f,2.2f,.6f};{auto t=std::make_shared<EntityTraits>();t->mass=60;t->health=90000;t->frozen=1;box.traits=t;}s.props()={box};for(int i=0;i<90;++i)lift(1.7f-.9f*std::min(1.f,float(i)/80));b->letGo();s.run(8);b=s.body();
  const float lay=b->centre().z;const bool slept=b->asleep()&&s.props()[0].sleeping;LabAccess::breakClutter(*s.game,0,{0,0,-1});const size_t boards=s.props().size();s.props().resize(1);s.run(10);b=s.body();
  o<<"WHAT HE LAY ON BREAKS: he lay at "<<n2(lay)<<" m"<<(slept?", asleep":", awake")<<"; now at "<<n2(b->centre().z)<<", "<<boards<<" props (its boards taken away, or they wake him), the box "<<(s.props()[0].broken?"broken":"whole")<<"\n";check(slept&&lay>.55f,"(he sleeps on the box)");check(b->centre().z<lay-.35f&&b->asleep(),"the box under him broken, he wakes, falls, and sleeps on the floor");}
 // Over a seam: he lies on this map, the crate comes at him from the next.
 {float went[2]{};for(int sent=0;sent<2;++sent){auto a=regression::room(),n=regression::room();a->definition.playerStart={3,3};a->openSouth=true;n->openNorth=true;n->definition.origin={0,24};for(auto* m:{a.get(),n.get()}){auto& rows=m->layers[0].rows;rows[m==a.get()?23:0]='#'+std::string(22,'.')+'#';}
   auto g=regression::guard({12,23.4f},{12,23.4f});g.visual=ActorVisual::Cleanup;g.scale=1.75f;g.ai.armed=false;g.damageState=stateId("push_damage_0");g.deadState=stateId("push_dead_0");a->actorTracks.push_back(g);
   Stage s(r,{});auto c=std::make_shared<CustomCampaign>();c->name="Two rooms";c->key=0x72656717;c->maps={a,n};LabAccess::resetRenderer(r);s.game=std::make_unique<Game>(c);LabAccess::player(*s.game).pos={3,3};LabAccess::setGod(*s.game,true);LabAccess::bareHands(*s.game);s.props().clear();s.run(.2f);s.kill(0,{12,21});s.run(5);
   auto* b=s.body();if(!b||!s.game->chunkResident(1)){check(false,"(two rooms, and a body by the seam)");break;}{int part=-1;Point3 local{};b->nearest(b->centre(),part,local);const Point3 grip=b->held(part,local);for(int i=0;i<150;++i){const float t=std::min(1.f,float(i)/100);b->hold(part,local,{grip.x,grip.y+(24.f-grip.y)*t,grip.z+.5f*std::min(t*4,(1-t)*4)*.6f+.05f});s.tick();b=s.body();b->advance(s.game->chunkWorld(0),b->age()+s.dt);}b->letGo();s.run(8);b=s.body();}   // dragged till he lies half on one map and half on the other
   const Point3 lies=b->centre();float edge=-9;for(const auto& f:b->triangles())for(const auto& v:f.v)edge=std::max(edge,v.p.y);
   auto& next=const_cast<std::vector<Clutter>&>(s.game->chunkClutter(1));next.clear();if(sent){auto crate=thing(model::wooden_crate,{lies.x,edge-24+.55f},0,60,0,1);crate.velocity={0,-4};crate.sleeping=false;next.push_back(crate);}
   if(sent){float over=-9,low=9;for(const auto& f:b->triangles())for(const auto& v:f.v){over=std::max(over,v.p.y);if(v.p.y>24.05f)low=std::min(low,v.p.z);}o<<"DRAGGED OVER THE LINE: to y "<<n2(over)<<", lowest there "<<n2(low)<<"\n";check(over>24.15f&&low>-.03f&&low<.12f&&b->asleep(),"dragged over the line between two maps he lies on the floor both sides of it");}
   for(int i=0;i<30;++i)s.tick();went[sent]=length(Vec2{s.body()->centre().x-lies.x,s.body()->centre().y-lies.y});if(sent)o<<"OVER A SEAM: he lies to y "<<n2(edge)<<" of 24, a crate slides at him from the next map: he goes "<<n2(went[1],3)<<" m (left alone "<<n2(went[0],3)<<"); the crate, sent from "<<n2(edge-24+.55f)<<", "<<(next.empty()?std::string("has come over"):"is at "+n2(next[0].pos.y)+(next[0].sleeping?" asleep":" awake"))<<", joined "<<s.game->mapsJoined(0,1)<<"\n";}
  check(went[0]<.005f&&went[1]>.02f,"a crate on the next map pushes a body lying by the seam");}
 // 6. What it costs.
 {using Clock=std::chrono::steady_clock;auto cost=[&](int props,int men,bool awake){std::vector<Vec2> at;for(int i=0;i<men;++i)at.push_back({5.f+3.f*float(i%5),7.f+3.f*float(i/5)});Stage s(r,at);for(int i=0;i<men;++i)s.kill(i,at[size_t(i)]);s.run(6);
   for(int i=0;i<props;++i)s.props().push_back(thing(model::wooden_crate,{4.5f+1.4f*float(i%10),6.f+1.4f*float(i/10)},0,-1,0,.4f));s.run(3);
   double ms=0,worst=0;const int frames=60;for(int i=0;i<frames;++i){if(awake)for(auto&c:s.props()){c.sleeping=false;c.velocity={(i/6)%2?.6f:-.6f,.2f};c.restTime=0;}const auto t=Clock::now();s.tick();const double d=std::chrono::duration<double,std::milli>(Clock::now()-t).count();ms+=d;worst=std::max(worst,d);}
   const auto& st=LabAccess::rigidStats(*s.game);o<<"COST: "<<props<<" props "<<(awake?"awake":"asleep")<<", "<<men<<" bodies: "<<n2(ms/frames)<<" ms a frame (worst "<<n2(worst)<<"); last solver step "<<n2(st.ms)<<" ms: build "<<n2(st.buildMs)<<", world "<<n2(st.worldMs)<<", pairs "<<n2(st.pairMs)<<", solve "<<n2(st.solveMs)<<", pre "<<n2(st.preMs)<<", post "<<n2(st.postMs)<<"\n";return ms/frames;};
  // Going down: five men at once, on their own and in the props' solver.
  for(int props:{0,40}){std::vector<Vec2> at;for(int i=0;i<5;++i)at.push_back({5.f+3.f*float(i),12});Stage s(r,at);for(int i=0;i<props;++i)s.props().push_back(thing(model::prop_cardboard_box,{4.f+.4f*float(i),i%2?11.1f:12.9f},0,1.f));s.run(.5f);for(int i=0;i<5;++i)s.kill(i,at[size_t(i)]+Vec2{0,2});s.tick();
   double ms=0,worst=0;for(int i=0;i<90;++i){const auto t=Clock::now();s.tick();const double d=std::chrono::duration<double,std::milli>(Clock::now()-t).count();ms+=d;worst=std::max(worst,d);}o<<"COST: five men falling, "<<props<<" props round them: "<<n2(ms/90)<<" ms a frame (worst "<<n2(worst)<<")\n";}
  cost(0,0,false);cost(100,0,false);cost(100,0,true);cost(0,5,false);cost(100,5,false);cost(100,1,true);cost(100,5,true);}
 return ok;}
// Where five falling men spend it: the solver's step against everything else. fall-cost.txt.
bool fallCost(){
 std::ofstream o("fall-cost.txt");auto storage=std::make_unique<SoftwareRenderer>(640,360);auto& r=*storage;using Clock=std::chrono::steady_clock;auto since=[](Clock::time_point t){return std::chrono::duration<double,std::milli>(Clock::now()-t).count();};double best=1e9,bestStep=1e9;float ends=0;
 for(int go=0;go<4;++go){std::vector<Vec2> at;for(int i=0;i<5;++i)at.push_back({5.f+3.f*float(i),12});Stage s(r,at);s.run(.5f);for(int i=0;i<5;++i)s.kill(i,at[size_t(i)]+Vec2{0,2});s.tick();
  double game=0,bodies=0,skins=0;const double was=Carcass::stepMilliseconds();const long long steps=Carcass::stepsTaken();ends=0;std::array<double,6> parts{};for(int k=0;k<6;++k)parts[size_t(k)]=Carcass::stepParts()[k];
  for(int i=0;i<90;++i){auto t=Clock::now();s.game->update({},s.dt);game+=since(t);t=Clock::now();for(int k=0;k<5;++k)s.body(k);bodies+=since(t);t=Clock::now();for(int k=0;k<5;++k)if(auto* b=s.body(k))b->triangles();skins+=since(t);}
  for(int k=0;k<5;++k)if(auto* b=s.body(k)){const Point3 c=b->centre();ends+=c.x*3+c.y*5+c.z*7;}
  const double step=Carcass::stepMilliseconds()-was;const long long n=Carcass::stepsTaken()-steps;best=std::min(best,(game+bodies+skins)/90);bestStep=std::min(bestStep,step/double(std::max(1ll,n)));
  o<<"five falling: game "<<n2(game/90)<<", bodies "<<n2(bodies/90)<<" (solver "<<n2(step/90)<<", "<<n<<" steps, "<<n2(step/double(std::max(1ll,n)),3)<<" ms each), skins "<<n2(skins/90)<<" ms a frame\n   a step:";const char* names[]{"ready","world","parts","solve","rest","stock"};for(int k=0;k<6;++k)o<<" "<<names[k]<<" "<<n2((Carcass::stepParts()[k]-parts[size_t(k)])/double(std::max(1ll,n)),3);o<<"\n";}
 o.precision(9);o<<"BEST "<<n2(best)<<" ms a frame, "<<n2(bestStep,3)<<" ms a step; where they ended "<<ends<<"\n";return true;}
bool film(){
 auto storage=std::make_unique<SoftwareRenderer>(640,360);auto& r=*storage;if(!r.enableHardware())return false;r.setEnvironmentInspection(false);
 slide(r,9,4,true,60,true,"light");slide(r,90,4,true,60,true,"heavy");
 {Stage s(r,{{12,12}},60,true);s.props()={thing(model::mug,{11.8f,11.25f}),thing(model::mug,{12.2f,11.1f}),thing(model::office_file_binder,{12,11.4f}),thing(model::prop_cardboard_box,{12.05f,10.7f},0,1.f)};s.lookAt={12,11.4f};s.from={3.2f,0};s.run(.2f);s.kill(0,{12,14});s.run(2.8f);s.save("among");}
 {Stage s(r,{{12,12}},60,true);s.film=false;s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();s.film=true;s.frame=0;s.lookAt={c.x,c.y};for(int i=0;i<3;++i){auto k=thing(model::wooden_crate,{c.x-.2f+.2f*float(i),c.y+.3f*float(i-1)},.9f+.8f*float(i),12,.4f*float(i),.6f);k.sleeping=false;s.props().push_back(k);}s.run(3);s.save("piled");}
 {Stage s(r,{{12,12}},60,true);s.film=false;s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();for(int i=0;i<4;++i)s.props().push_back(thing(model::prop_cardboard_box,{c.x-.6f+.4f*float(i),c.y+1.6f},0,1.f));s.film=true;s.frame=0;s.lookAt={c.x,c.y+1.3f};s.from={3.4f,-.6f};
  int part=-1;Point3 local{};b->nearest({c.x,c.y+1.2f,.1f},part,local);const Point3 grip=b->held(part,local);for(int i=0;i<180;++i){const float t=std::min(1.f,i/120.f);if(i<150)b->hold(part,local,{grip.x,grip.y+2.5f*t,grip.z+.5f*std::min(1.f,t*3)});else b->letGo();s.tick();b=s.body();if(i<150)b->advance(s.game->chunkWorld(0),b->age()+s.dt);}s.save("dragged");}
 {Stage s(r,{{12,12}},60,true);s.film=false;s.kill(0,{12,12});s.run(5);auto* b=s.body();const Point3 c=b->centre();auto crate=thing(model::wooden_crate,{c.x,c.y},.5f,150,0,.9f);crate.dims={1.4f,1.4f,.15f};crate.sleeping=false;s.props()={crate};s.film=true;s.frame=0;s.lookAt={c.x,c.y};s.from={2.8f,-.6f};s.run(1);b=s.body();
  int part=-1;Point3 local{};b->nearest({c.x,c.y+1.2f,.1f},part,local);const Point3 grip=b->held(part,local);for(int i=0;i<90;++i){const float t=std::min(1.f,i/60.f);b->hold(part,local,{grip.x,grip.y+1.2f*t,grip.z+.4f*std::min(1.f,t*3)});s.tick();b=s.body();b->advance(s.game->chunkWorld(0),b->age()+s.dt);}b->letGo();s.save("pinned");}
 return true;}
const bool pushTube=add({.name="body-push",.summary="a dead man and the props round him push each other: slid into, dropped on, pinned, dragged, fallen among; saves, 60 and 144 frames a second, cost",.standalone=numbers});
const bool fallTube=add({.name="body-fall-cost",.summary="five men falling at once: solver, game and skin milliseconds (fall-cost.txt)",.standalone=fallCost});
const bool filmTube=add({.name="body-push-film",.summary="the body-push scenes as strips for judging (body-push-*.png)",.needsGpu=true,.standalone=film});
}
}
