// The Incinerator (game/Flame.cpp): the day job, the overtime, and what is on his back.
//
// incinerator: the numbers (incinerator.txt). incinerator-film: the same as strips (incin-*.png), for eyes.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "game/ai/guard/Config.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string num(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
retro::Fixture grows(int model,Vec2 at,float scale=1,int burns=-1){const auto s=Game::propTraits(model).size;retro::Fixture f{};f.model=model;f.position=at;f.width=s[0]*scale;f.depth=s[1]*scale;f.height=s[2]*scale;f.base=0;f.solid=false;f.visible=true;
 if(burns>=0){auto t=std::make_shared<EntityTraits>();t->burns=burns;f.traits=t;}return f;}
struct Room {
 std::unique_ptr<Game> g;SoftwareRenderer* r=nullptr;float dt=1/60.f;int frame=0,every=30;std::vector<Image> strip;Vec2 lookAt{12,12},from{0,-4};float eye=1.6f;
 // Him first; then whoever else.
 explicit Room(std::vector<retro::Fixture> growing,Vec2 him={12,12},AiFaction side=AiFaction::Raider,std::vector<Vec2> others={},bool dark=false){auto m=regression::room();m->definition.playerStart={3,3};
  if(dark){m->definition.ambient=.12f;m->lights.clear();m->lights.push_back({{12,9},3.1f,WorldLightMount::Ceiling,0,.6f,8});}
  auto add=[&](Vec2 at,bool burner,int n){auto a=regression::guard(at,at,side);a.visual=burner?ActorVisual::CleanupIncinerator:ActorVisual::Cleanup;a.ai.armed=true;a.ai.role=burner?GuardSquadRole::Incinerator:GuardSquadRole::Assault;a.ai.weapon=burner?3:1;a.ai.squad=stateId("incin_squad");a.health=180;
   a.damageState=stateId("incin_damage_"+std::to_string(n));a.deadState=stateId("incin_dead_"+std::to_string(n));m->actorTracks.push_back(a);};
  add(him,true,0);for(size_t i=0;i<others.size();++i)add(others[i],false,int(i)+1);
  for(auto& f:growing)m->fixtures.push_back(f);
  g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);stand({3,3});}
 void stand(Vec2 at,Vec2 face={12,12}){auto& p=LabAccess::player(*g);p.pos=at;p.angle=std::atan2(face.y-at.y,face.x-at.x);p.pitch=0;}
 std::vector<Clutter>& props(){return LabAccess::clutter(*g);}
 int his(const char* f){return LabAccess::actorField(*g,0,f);}
 const ActorPose& pose(){return g->npcActors()[0].pose;}
 bool dead(){return LabAccess::scriptState(*g,stateId("incin_dead_0"))!=0||pose().clip==4;}
 int hurt(){return LabAccess::scriptState(*g,stateId("incin_damage_0"));}
 void film(SoftwareRenderer& renderer,int n){r=&renderer;every=n;frame=0;LabAccess::resetRenderer(renderer);}
 void tick(){g->update({},dt);
  if(r&&frame%every==0){auto& cam=LabAccess::player(*g);const Player was=cam;const Vec2 at=lookAt+from;LabAccess::setCamera(*g,at,eye-cam.eye,std::atan2(-from.y,-from.x),-std::atan2(eye-.95f,length(from))*140.f);r->render(*g);strip.push_back(scaled(Image::of(r->pixels(),r->width(),r->height()),480,270));cam=was;LabAccess::playerCamera(*g);}++frame;}
 void run(float s){for(int i=0,n=int(std::lround(s/dt));i<n;++i)tick();}
 void save(const std::string& name,int columns=4){if(strip.empty())return;const int w=480,h=270,rows=int((strip.size()+size_t(columns)-1)/size_t(columns));Image out(w*columns,h*rows,0x101010);
  for(size_t i=0;i<strip.size();++i){const int x0=int(i%size_t(columns))*w,y0=int(i/size_t(columns))*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=strip[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,num(double(i)*every*dt,1)+" S",0xffff60);}savePng("incin-"+name+".png",out);strip.clear();}
};
// The player, or a place he keeps moving to, for so long: what it cost him.
float cost(Room& s,float seconds,bool strafe,float off){LabAccess::setGod(*s.g,false);auto& p=LabAccess::player(*s.g);float lost=0;
 for(int i=0,n=int(seconds/s.dt);i<n;++i){const Vec2 him=s.pose().position;const float a=strafe?float(i)*s.dt*3.6f/off:0;const Vec2 at=Vec2{12,12}+Vec2{std::sin(a),std::cos(a)}*off;s.stand(at,him);p.health=100;s.tick();lost+=float(100-p.health);}
 p.health=100;LabAccess::setGod(*s.g,true);return lost;}
bool numbers(){
 std::ofstream o("incinerator.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';o.flush();ok&=pass;};
 // 1. What a growth is.
 {Room s({grows(model::cave_fungus_bulbs,{16,14},.6f),grows(model::cave_nest_pod,{8,14},.6f),grows(model::cave_nest_pod,{6,18},.6f,0),grows(model::cave_crystal_bed_blue,{18,18},.5f)},{12,4});
  int rooted=0;for(const auto& c:s.props())rooted+=c.model==model::cave_fungus_bulbs||c.model==model::cave_nest_pod;check(rooted==2,"a fungus and a pod are growths; one with burns=0 and a crystal bed stay scenery ("+std::to_string(rooted)+")");
  s.stand({16,12.6f},{16,14});s.run(.3f);check(LabAccess::inReach(*s.g)<0,"nobody can pick one up");const Vec2 was=s.props().empty()?Vec2{}:s.props()[0].pos;LabAccess::blast(*s.g,{16.6f,14,.4f});s.run(1);check(!s.props().empty()&&(s.props()[0].broken||length(s.props()[0].pos-was)<.01f),"and a blast does not send it across the room");}
 // 2. The day job: three of them, and a friend who does not mind.
 {Room s({grows(model::cave_fungus_bulbs,{15,13},.6f),grows(model::cave_nest_pod,{9,14},.6f),grows(model::cave_fungus_shelf,{12,16},.35f)},{12,9},AiFaction::Neutral,{{7,8}});float first=-1,all=-1;int alarmed=0,lit=0,most=0;bool burnt=false;
  for(int i=0;i<60*75&&all<0;++i){s.tick();int left=0;for(const auto& c:s.props())if(c.model>=0&&c.traits&&c.traits->anchored>0)left+=!c.broken&&c.heat.burnt<1;for(const auto& c:s.props())if(first<0&&c.heat.alight)first=i/60.f;if(!left)all=i/60.f;lit+=s.his("flame_lit");alarmed+=LabAccess::guardIs(*s.g,1)!=GuardState::Patrol;burnt|=s.hurt()>0;most=std::max(most,int(s.g->flameJets().size()));}
  o<<"THE JOB: first alight at "<<num(first,1)<<" s, all three gone at "<<num(all,1)<<" s, valve open for "<<num(lit/60.f,1)<<" s\n";
  check(first>0&&first<20,"with nobody about he goes and burns the nearest");check(all>0,"and then the rest of them");check(!burnt,"without burning himself");check(alarmed==0,"and the man beside him does not raise the alarm about it ("+std::to_string(alarmed)+" ticks)");check(LabAccess::scriptState(*s.g,stateId("incin_damage_1"))==0,"or get burnt");
  s.run(12);check(length(s.pose().position-Vec2{12,9})<.6f,"done, he goes back to his post");}
 // 3. The overtime.
 {Room a({},{12,12});const float still=cost(a,12,false,4);Room b({},{12,12});const float moving=cost(b,12,true,4);Room c({},{12,12});int away=0;{LabAccess::setGod(*c.g,false);auto& p=LabAccess::player(*c.g);for(int i=0;i<60*3;++i){p.pos=c.pose().position+Vec2{0,9};p.angle=-kPi*.5f;p.health=100;c.tick();away+=p.health<100;}}
  o<<"THE OVERTIME: twelve seconds at 4 m costs "<<num(still,0)<<" standing still, "<<num(moving,0)<<" going round him\n";
  check(still>40,"stand in front of him and you burn");check(moving<still*.75f,"keep moving and you burn less");check(away==0,"and at nine metres not at all");}
 // 4. The tank.
 {Room s({},{12,12});s.stand({12,3},{12,12});s.run(.2f);const auto look=s.pose().yaw;const Vec2 front{std::sin(look),std::cos(look)};const Vec2 at=s.pose().position;
  auto shoot=[&](float side,float up){const Vec2 p=s.pose().position;const Point3 a{p.x+front.x*side*2.5f,p.y+front.y*side*2.5f,up},b{p.x,p.y,up};for(int k=0;k<3;++k)LabAccess::strikeTank(*s.g,0,{p.x+front.x*side*.2f,p.y+front.y*side*.2f,up},{(b.x-a.x)/2.5f,(b.y-a.y)/2.5f,0},12);};
  shoot(1,1.1f);check(s.his("tank_fuse")==0,"three rounds in the chest do nothing to his tank");shoot(-1,.3f);check(s.his("tank_fuse")==0,"nor in the back of the knees");shoot(-1,1.1f);check(s.his("tank_fuse")>0,"in the back they do");
  float bang=-1;for(int i=0;i<60*4&&bang<0;++i){s.tick();if(s.dead())bang=i/60.f;}check(bang>1&&bang<2.2f,"a second and a half later it is over ("+num(bang,1)+" s)");s.run(1);check(s.his("tank_fuse")==0&&s.g->flameJets().empty(),"and the fire at his nozzle is out");(void)at;}
 // 5. Saved in the middle of it.
 {Room s({grows(model::cave_fungus_bulbs,{15,13},.6f)},{12,10},AiFaction::Neutral);for(int i=0;i<60*20&&!s.his("flame_lit");++i)s.tick();s.run(.3f);const bool lit=s.his("flame_lit")!=0;const auto text=LabAccess::encodeSave(*s.g);
  Room t({grows(model::cave_fungus_bulbs,{15,13},.6f)},{12,10},AiFaction::Neutral);const bool in=LabAccess::decodeSave(*t.g,text);check(lit&&in&&t.his("flame_lit")&&t.his("flame_ms")==s.his("flame_ms"),"a save in the middle of a burst comes back in the middle of it");
  t.run(20);bool left=false;for(const auto& c:t.props())left|=c.model==model::cave_fungus_bulbs&&!c.broken&&c.heat.burnt<1;check(!left,"and the job gets finished");
  const auto after=LabAccess::encodeSave(*t.g);Room u({grows(model::cave_fungus_bulbs,{15,13},.6f)},{12,10},AiFaction::Neutral);check(LabAccess::decodeSave(*u.g,after),"what is burnt loads");left=false;for(const auto& c:u.props())left|=c.model==model::cave_fungus_bulbs&&!c.broken&&c.heat.burnt<1;check(!left,"and stays burnt");}
 return ok;}
bool film(){auto r=std::make_unique<SoftwareRenderer>(640,360);if(!r->enableHardware())return false;
 {Room s({grows(model::cave_fungus_bulbs,{14.5f,13},.7f),grows(model::cave_nest_pod,{13.6f,13.8f},.7f)},{12,11},AiFaction::Neutral,{},true);s.lookAt={13.2f,12};s.from={-1.4f,-3.6f};s.film(*r,40);s.run(16);s.save("job",6);}
 {Room s({},{12,12},AiFaction::Raider,{},true);s.lookAt={12,13.4f};s.from={-4.2f,-.6f};s.film(*r,18);for(int i=0;i<60*7;++i){s.stand({12,16},s.pose().position);s.tick();}s.save("fight",6);}
 // What the other end of it looks like.
 {Room s({},{12,12},AiFaction::Raider,{},true);s.film(*r,1<<30);for(int i=0;i<60*7;++i){s.stand({12,16},s.pose().position);s.tick();if(i%28==0){r->render(*s.g);s.strip.push_back(scaled(Image::of(r->pixels(),r->width(),r->height()),480,270));}}s.every=28;s.save("eyes",5);}
 {Room s({},{12,12},AiFaction::Raider,{},true);s.lookAt={12,12};s.from={-2.6f,2.4f};s.stand({12,3},{12,12});s.run(.3f);const Vec2 f{std::sin(s.pose().yaw),std::cos(s.pose().yaw)},p=s.pose().position;for(int k=0;k<3;++k)LabAccess::strikeTank(*s.g,0,{p.x-f.x*.2f,p.y-f.y*.2f,1.1f},{f.x,f.y,0},12);s.film(*r,10);s.run(3.6f);s.save("tank",6);}
 return true;}
const bool numbersTube=add({.name="incinerator",.summary="the Incinerator: what a growth is, burning them, fighting with it, the tank on his back, saves; incinerator.txt",.standalone=numbers});
const bool filmTube=add({.name="incinerator-film",.summary="him at work, at war, from the wrong end, and blowing up (incin-*.png)",.needsGpu=true,.standalone=film});
}
}
