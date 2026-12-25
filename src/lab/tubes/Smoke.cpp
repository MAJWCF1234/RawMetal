// Fire you can see by, smoke you cannot see through, air that moves, the thing on the wall that puts it out, and what
// resonance does to all of it (game/Smoke.cpp, game/Heat.cpp).
//
// smoke: the numbers (smoke.txt). smoke-film: strips (smoke-*.png), for eyes.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "world/CampaignKit.h"
#include "world/ModelIds.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string num(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
Clutter crate(Vec2 at,float size=.5f,float z=0){Clutter c;c.kind=7;c.model=model::wooden_crate;c.dims={size,size,size};c.pos=c.home=at;c.z=c.homeZ=z;c.sleeping=true;auto t=std::make_shared<EntityTraits>();t->mass=9;t->material=int(PropMaterial::Wood);c.traits=t;return c;}
Clutter can(Vec2 at,float z=0,float left=1){Clutter c;c.kind=7;c.model=model::med_extinguisher;c.dims=Game::propTraits(c.model).size;c.pos=c.home=at;c.z=c.homeZ=z;c.sleeping=true;c.liquid.kind=liquid::Kind::Powder;c.liquid.level=left;return c;}
using Maker=std::function<void(AuthoredMapData&)>;
// A six metre room, three high, with a doorway in its east wall, standing in the big empty one.
void smallRoom(AuthoredMapData& m,bool ceiling=true){kit::wall(m,8,8,14.2f,8.2f,0,3);kit::wall(m,8,14,14.2f,14.2f,0,3);kit::wall(m,8,8,8.2f,14.2f,0,3);kit::wall(m,14,8,14.2f,10.4f,0,3);kit::wall(m,14,11.6f,14.2f,14.2f,0,3);kit::wall(m,14,10.4f,14.2f,11.6f,2.1f,3);if(ceiling)m.structures.push_back({8,8,14.2f,14.2f,3,3.2f});}
struct Room {
 std::unique_ptr<Game> g;SoftwareRenderer* r=nullptr;float dt=1.f/60;int frame=0,every=30;std::vector<Image> strip;Vec2 lookAt{11,11},from{0,-2.6f};float eye=1.5f;InputState input;
 explicit Room(const Maker& make={},std::vector<Vec2> men={},float ambient=0){auto m=regression::room();m->definition.playerStart={3,3};m->definition.ambient=ambient;m->lights.clear();
  for(size_t i=0;i<men.size();++i){auto a=regression::guard(men[i],men[i]);a.visual=ActorVisual::Cleanup;a.scale=1.75f;a.ai.armed=false;a.damageState=stateId("smoke_damage_"+std::to_string(i));a.deadState=stateId("smoke_dead_"+std::to_string(i));m->actorTracks.push_back(a);}
  if(make)make(*m);g=std::make_unique<Game>(regression::campaign(m));LabAccess::player(*g).pos={3,3};LabAccess::setGod(*g,true);LabAccess::bareHands(*g);}
 std::vector<Clutter>& props(){return LabAccess::clutter(*g);}
 void tick(){g->update(input,dt);
  if(r&&frame%every==0){auto& cam=LabAccess::player(*g);const Player was=cam;const Vec2 at=lookAt+from;LabAccess::setCamera(*g,at,eye-cam.eye,std::atan2(-from.y,-from.x),-std::atan2(eye-1.f,length(from))*140.f);r->render(*g);strip.push_back(scaled(Image::of(r->pixels(),r->width(),r->height()),384,216));cam=was;LabAccess::playerCamera(*g);}
  ++frame;}
 void run(float s){for(int i=0,n=int(std::lround(s/dt));i<n;++i)tick();}
 void film(SoftwareRenderer& to,int n){r=&to;every=n;frame=0;LabAccess::resetRenderer(to);}
 void save(const std::string& name,int columns=4){if(strip.empty())return;const int w=384,h=216,rows=int((strip.size()+size_t(columns)-1)/size_t(columns));Image out(w*columns,h*rows,0x101010);
  for(size_t i=0;i<strip.size();++i){const int x0=int(i%size_t(columns))*w,y0=int(i/size_t(columns))*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=strip[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,num(double(i)*every*dt,1)+" S",0xffff60);}savePng("smoke-"+name+".png",out);}
};
bool numbers(){
 std::ofstream o("smoke.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';o.flush();ok&=pass;};
 // 1. Firelight on somebody.
 {Room s([](AuthoredMapData& m){kit::wall(m,14,6,14.2f,18,0,3);});s.props()={crate({12,12})};const float dark=s.g->lightAt({12,10},1,false);s.g->igniteClutter(0,0);s.run(5);
  const float nigh=s.g->lightAt({12,10},1,false),mid=s.g->lightAt({12,8},1,false),behind=s.g->lightAt({15.5f,12},1,false);
  check(dark<.05f&&nigh>.3f&&mid<nigh&&behind<.05f,"a burning crate lights whoever is by it (dark "+num(dark)+", 2 m "+num(nigh)+", 4 m "+num(mid)+", behind a wall "+num(behind)+")");}
 // 2. A guard with his back to nothing in particular.
 auto watch=[&](bool authored,const char* what,GuardState want){Room s({},{{12,4}});auto c=crate({12,10.5f});if(authored){auto t=std::make_shared<EntityTraits>(*c.traits);t->alight=1;c.traits=t;c.authored=true;}s.props()={c};s.run(1);const auto calm=s.g->guardState(0);s.g->igniteClutter(0,0);bool looked=false;float closest=99;int took=0;
   for(int i=0;i<60*14;++i){s.tick();looked|=s.g->guardState(0)==GuardState::Investigate;closest=std::min(closest,length(s.g->npcActors()[0].pose.position-Vec2{12,10.5f}));}
   took=s.g->state(stateId("smoke_damage_0"));check(calm==GuardState::Patrol&&looked==(want==GuardState::Investigate)&&took==0,std::string(what)+" (closest "+num(closest)+" m, hurt "+std::to_string(took)+")");
   if(want==GuardState::Investigate)check(closest>1.2f&&closest<3.2f,"he goes to where he can see it and not into it");};
 watch(false,"a guard sees a fire start and goes to look, unhurt",GuardState::Investigate);watch(true,"one the map lit does not interest him",GuardState::Patrol);
 {Room s([](AuthoredMapData& m){kit::wall(m,6,7,18,7.2f,0,3);},{{12,4}});s.props()={crate({12,10.5f})};s.run(1);s.g->igniteClutter(0,0);bool looked=false;for(int i=0;i<60*8;++i){s.tick();looked|=s.g->guardState(0)!=GuardState::Patrol;}check(!looked,"nor one behind a wall");}
 // Sent through it.
 {Room s([](AuthoredMapData& m){m.actorTracks[0].ai.patrol={{{12,19},0,1000}};},{{12,5}});auto c=crate({12,12},.5f);auto t=std::make_shared<EntityTraits>(*c.traits);t->alight=1;c.traits=t;c.authored=true;s.props()={c};s.g->igniteClutter(0,0);float farthest=0;for(int i=0;i<60*20;++i){s.tick();farthest=std::max(farthest,s.g->npcActors()[0].pose.position.y);}
  check(s.g->state(stateId("smoke_damage_0"))==0&&farthest>15,"he walks round a fire in his way (got to y "+num(farthest)+", hurt "+std::to_string(s.g->state(stateId("smoke_damage_0")))+")");}
 // 3. A room fills from the top; what is behind the wall stays clear; nobody sees across it.
 {Room s([](AuthoredMapData& m){smallRoom(m);});s.props()={crate({10,11}),crate({10.6f,11}),crate({10.3f,11},.5f,.5f)};for(size_t i=0;i<3;++i)s.g->igniteClutter(0,i);const float before=s.g->smokeThrough({8.6f,11},1.5f,{13.6f,11},1.5f);
  double worst=0,sum=0;int n=0;for(int i=0;i<60*40;++i){const auto t=std::chrono::steady_clock::now();LabAccess::smoke(*s.g,1e-6f);s.tick();(void)t;const auto a=std::chrono::steady_clock::now();LabAccess::smoke(*s.g,1.f/60);const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count();worst=std::max(worst,ms);sum+=ms;++n;
   if(i%600==599)o<<"  "<<(i+1)/60<<" s: ceiling "<<num(s.g->smokeAt(0,{12.5f,11.5f,2.7f}))<<", eyes "<<num(s.g->smokeAt(0,{12.5f,11.5f,1.5f}))<<", floor "<<num(s.g->smokeAt(0,{12.5f,11.5f,.3f}))<<", outside the wall "<<num(s.g->smokeAt(0,{5.5f,11.5f,1.5f}))<<", past the doorway "<<num(s.g->smokeAt(0,{15.5f,11,1.9f}))<<", cells "<<s.g->smokeCells(0).size()<<'\n';}
  const float up=s.g->smokeAt(0,{12.5f,11.5f,2.7f}),low=s.g->smokeAt(0,{12.5f,11.5f,.3f}),out=s.g->smokeAt(0,{5.5f,11.5f,1.5f}),across=s.g->smokeThrough({8.6f,12.5f},1.5f,{13.6f,12.5f},1.5f),under=s.g->smokeThrough({8.6f,12.5f},.4f,{13.6f,12.5f},.4f);
  check(before>.99f&&up>.3f&&up>low,"three crates fill a room from the ceiling down");check(out<.05f,"and not through its wall ("+num(out)+")");float gone=0;for(const auto& c:s.g->smokeCells(0))if(c.at.x>14.2f)gone+=c.soot;check(gone>.3f,"but out of its doorway ("+num(gone)+" of it)");
  check(across<Game::SmokeBlind,"nobody sees across it standing ("+num(across)+"; lying down "+num(under)+")");check(under>across,"and lying down is better");
  o<<"  COST a frame: "<<num(sum/n,3)<<" ms, worst "<<num(worst,2)<<" ms\n";check(worst<4,"no frame of it costs 4 ms");
  // It is saved.
  const std::string saved=LabAccess::encodeSave(*s.g);auto again=std::make_unique<Game>(LabAccess::campaignOf(*s.g));const bool read=LabAccess::decodeSave(*again,saved);check(read&&std::fabs(again->smokeAt(0,{12.5f,11.5f,2.7f})-up)<.05f,"and a save remembers it");
  // And it clears.
  s.props().clear();s.run(100);const float left=s.g->smokeThrough({8.6f,12.5f},1.5f,{13.6f,12.5f},1.5f);check(left>.5f,"with the fire out it clears in a minute or two ("+num(left)+")");}
 // The guard's own eyes, with and without.
 {auto seesIn=[&](float powder){Room s([](AuthoredMapData& m){m.actorTracks[0].ai.faction=AiFaction::Raider;m.lights.push_back({{12,13},2.9f,WorldLightMount::Ceiling,0,2.5f,9});},{{12,6}},1);auto& p=LabAccess::player(*s.g);p.pos={12,13};if(powder>0){s.props()={can({12,10},.6f,powder)};s.g->burstExtinguisher(0,s.props()[0]);}bool saw=false;for(int i=0;i<150;++i){s.tick();saw|=LabAccess::actorField(*s.g,0,"guard_seen")!=0;}return saw;};
  check(seesIn(0),"a guard sees somebody 7 m off");check(!seesIn(1),"and not through a burst extinguisher");}
 // 4. Air. An extractor, a draught, a fan on the wall.
 {auto fill=[&](int how){Room s([&](AuthoredMapData& m){smallRoom(m);if(how==1){ParticleEmitter e;e.kind=ParticleKind::Wind;e.position={9,13};e.z=2.5f;e.drift={-2.5f,0};e.rise=0;e.radius=.5f;e.growth=-1.5f;e.count=8;e.rate=1;e.strength=2;m.emitters.push_back(e);}
    if(how==2){retro::Fixture f{model::extraction_fan,{8.35f,12.5f},1.8f,1,.3f,1,kPi*.5f,false};m.fixtures.push_back(f);}});s.props()={crate({12,10}),crate({12.6f,10})};s.g->igniteClutter(0,0);s.g->igniteClutter(0,1);s.run(35);float all=0;for(const auto& c:s.g->smokeCells(0))if(c.at.x>8&&c.at.x<14&&c.at.y>8&&c.at.y<14)all+=c.soot;return all;};
  const float still=fill(0),drawn=fill(1),fan=fill(2);check(drawn<still*.6f,"an extractor clears a room ("+num(still,0)+" of it without, "+num(drawn,0)+" with)");check(fan<still*.8f,"so does a fan somebody hung on a wall ("+num(fan,0)+")");}
 {Room s([](AuthoredMapData& m){ParticleEmitter e;e.kind=ParticleKind::Wind;e.position={8,12};e.z=.6f;e.drift={8,0};e.rise=0;e.radius=1;e.growth=1;e.count=8;e.rate=1;e.strength=1.4f;m.emitters.push_back(e);});s.props()={crate({12,12}),crate({12.9f,12}),crate({11.1f,12})};s.g->igniteClutter(0,0);float down=-1,up=-1;Vec2 lean{};
  for(int i=0;i<60*70;++i){s.tick();if(i==600)for(const auto& f:s.g->fires())if(f.kind==heat::Kind::Flame)lean=f.lean;if(down<0&&s.props()[1].heat.alight)down=i/60.f;if(up<0&&s.props()[2].heat.alight)up=i/60.f;}
  check(lean.x>.1f&&std::fabs(lean.y)<.1f,"a draught lays the flames over ("+num(lean.x)+" m)");check(down>0&&(up<0||up>down+4),"and what is downwind catches, not what is up (down "+num(down,1)+" s, up "+num(up,1)+")");}
 // 5. The extinguisher.
 {Room s([](AuthoredMapData& m){m.fixtures.push_back({model::med_extinguisher,{12,1.08f},1.1f,.24f,.16f,.66f,0,false});});check(s.props().size()==1&&s.props()[0].hung&&s.g->sprays(s.props()[0])&&std::fabs(s.props()[0].z-1.1f)<.01f,"an extinguisher somebody dressed a wall with is one you can take, full");s.run(3);
  check(s.props().size()==1&&s.props()[0].hung&&std::fabs(s.props()[0].z-1.1f)<.01f,"it hangs there until then");check(LabAccess::hullFits(*s.g,{12,1.25f},0,false,true),"and is in nobody's way");auto& p=LabAccess::player(*s.g);p.pos={12,2.1f};p.angle=-kPi*.5f;s.run(.1f);const int found=LabAccess::inReach(*s.g);check(found==0,"it can be reached for");
  LabAccess::hold(*s.g,0);s.run(.5f);check(LabAccess::held(*s.g)==0&&!s.props()[0].hung,"and comes away in the hand");}
 {Room s;auto& p=LabAccess::player(*s.g);p.pos={12,9};p.angle=kPi*.5f;p.pitch=-55;s.props()={crate({12,11.2f}),can({12,9.7f},1.f)};s.g->igniteClutter(0,0);s.run(5);LabAccess::hold(*s.g,1);s.run(.5f);const bool lit=s.props()[0].heat.alight;s.input.fire=true;float took=-1;for(int i=0;i<60*3;++i){s.tick();if(took<0&&!s.props()[0].heat.alight)took=i/60.f;}
  check(lit&&took>0&&took<2.5f&&LabAccess::held(*s.g)==1,"held on a burning crate it puts it out in "+num(took,1)+" s and stays in the hand");const float cloud=s.g->smokeThrough({12,10},.4f,{12,13},.4f);check(cloud<.6f,"and leaves a cloud ("+num(cloud)+")");
  float lasts=0;while(s.g->sprays(s.props()[1])&&lasts<30){s.tick();lasts+=s.dt;}o<<"  a full one lasts "<<num(lasts+3,1)<<" s\n";check(lasts+3>11&&lasts+3<17,"a full one lasts about a quarter of a minute");s.run(.3f);check(LabAccess::held(*s.g)==1,"running dry throws nothing");s.input.fire=false;s.run(.1f);s.input.fire=true;s.run(.1f);check(LabAccess::held(*s.g)!=1,"empty, it is something to throw");}
 {Room s;s.props()={can({12,10})};s.g->update({},s.dt);LabAccess::puddles(*s.g).push_back({{12,12,.002f},liquid::Kind::Oil,.004f,Game::puddleRadius(liquid::Kind::Oil,.004f),0});s.g->igniteOil(0,{12,12,0},.3f);s.run(1);auto burning=[&]{bool b=false;for(const auto& q:s.g->puddles())b|=q.alight>0;return b;};const bool lit=burning();
  auto& c=s.props()[0];for(int i=0;i<60;++i){c.spraying=.1f;c.sprayWay={0,.92f,-.39f};c.pos={12,10.6f};c.z=0;s.tick();}check(lit&&!burning(),"powder puts out burning oil");const bool re=s.g->igniteOil(0,{12,12,0},.3f);check(!re,"and it does not light again under it");}
 {Room s;s.props()={can({12,12},0),crate({12.9f,12})};s.g->igniteClutter(0,1);s.run(3);LabAccess::shootAt(*s.g,{12,9,.35f},{12,12,.35f});s.run(.3f);check(!s.g->sprays(s.props()[0])&&s.g->smokeThrough({12,10},1,{12,14},1)<Game::SmokeBlind,"shot, it goes up in a cloud nobody sees through");check(!s.props()[1].heat.alight,"which puts out what was beside it");}
 {Room s;s.props()={can({12,12},0,.4f)};s.run(.2f);const std::string saved=LabAccess::encodeSave(*s.g);auto again=std::make_unique<Game>(LabAccess::campaignOf(*s.g));const bool read=LabAccess::decodeSave(*again,saved);const auto& l=LabAccess::clutter(*again);bool found=false;for(const auto& c:l)found|=c.model==model::med_extinguisher&&std::fabs(c.liquid.level-.4f)<.01f;check(read&&found,"a save remembers how much was left");}
 // 6. Resonance.
 {Room s([](AuthoredMapData& m){m.fixtures.push_back({model::res_crystal_m,{12.9f,12},0,.7f,.7f,.9f,0,true});});s.props()={crate({12,12}),crate({6,6})};s.run(.1f);s.g->igniteClutter(0,0);s.g->igniteClutter(0,1);float out=-1,most=0;bool arc=false;auto& p=LabAccess::player(*s.g);p.pos={14.5f,13.2f};
  for(int i=0;i<60*10;++i){s.tick();for(const auto& f:s.g->fires())most=std::max(most,f.drained);for(const auto& a:s.g->electricNow(0).arcs)arc|=a.resonance;if(out<0&&!s.props()[0].heat.alight)out=i/60.f;}
  check(most>.8f&&out>1.5f&&out<6,"a crystal drinks the fire beside it ("+num(out,1)+" s)");check(s.props()[1].heat.alight,"and not one across the room");check(arc,"and gives it back");}
 return ok;}
bool film(){
 auto storage=std::make_unique<SoftwareRenderer>(640,360);auto& r=*storage;if(!r.enableHardware())return false;r.setEnvironmentInspection(false);
 auto lamp=[](AuthoredMapData& m){m.definition.ambient=.12f;m.lights.push_back({{11,11},2.7f,WorldLightMount::Ceiling,0,.7f,8});};
 {Room s([&](AuthoredMapData& m){smallRoom(m);lamp(m);},{},.12f);s.props()={crate({12.6f,12.6f}),crate({13.2f,12.6f}),crate({12.9f,12.6f},.5f,.5f)};s.film(r,60*6);s.lookAt={11.6f,11.6f};s.from={-2.6f,-2.6f};for(size_t i=0;i<3;++i)s.g->igniteClutter(0,i);s.run(47);s.save("room");}
 {Room s([&](AuthoredMapData& m){lamp(m);},{},.12f);auto& p=LabAccess::player(*s.g);p.pos={11,8.4f};p.angle=kPi*.5f;p.pitch=-50;s.props()={crate({11,11}),crate({11.55f,11}),can({11,9.1f},1.f)};s.g->igniteClutter(0,0);s.g->igniteClutter(0,1);s.run(5);LabAccess::hold(*s.g,2);s.run(.4f);s.film(r,30);s.lookAt={11,10};s.from={-3.6f,-.6f};s.input.fire=true;s.run(3);s.input.fire=false;s.run(3);s.save("spray");}
 {Room s([&](AuthoredMapData& m){lamp(m);ParticleEmitter e;e.kind=ParticleKind::Wind;e.position={7,11};e.z=.6f;e.drift={8,0};e.rise=0;e.radius=1;e.growth=1;e.count=12;e.rate=1;e.strength=1.4f;m.emitters.push_back(e);},{},.12f);s.props()={crate({11,11}),crate({12,11})};s.g->igniteClutter(0,0);s.run(4);s.film(r,240);s.lookAt={11.6f,11};s.from={0,-3};s.run(30);s.save("wind");}
 {Room s([&](AuthoredMapData& m){lamp(m);m.fixtures.push_back({model::res_crystal_m,{12.1f,11},0,.8f,.8f,1.f,0,true});},{},.12f);s.props()={crate({11.1f,11})};s.run(.1f);s.g->igniteClutter(0,0);s.film(r,30);s.lookAt={11.5f,11};s.from={0,-2.6f};s.run(5.9f);s.save("resonance");}
 {Room s([&](AuthoredMapData& m){lamp(m);},{},.12f);s.props()={can({11,11})};s.film(r,30);s.from={0,-4.2f};s.tick();s.g->burstExtinguisher(0,s.props()[0]);s.run(7.9f);s.save("burst");}
 return true;}
const bool smokeTube=add({.name="smoke",.summary="firelight on a body, guards and fires, smoke by the cell, extractors and draughts, the extinguisher, resonance drinking fire; smoke.txt",.standalone=numbers});
const bool smokeFilm=add({.name="smoke-film",.summary="a room filling, an extinguisher, a draught, a crystal: strips for judging (smoke-*.png)",.needsGpu=true,.standalone=film});
}
}
