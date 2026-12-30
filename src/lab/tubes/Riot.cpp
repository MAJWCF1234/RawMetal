// The riot guard (game/Shield.cpp): getting to you, going through you, and what a bullet makes of the plate.
//
// riot: the numbers (riot.txt). riot-film: the same as strips (riot-*.png), for eyes.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "game/ai/guard/Config.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string num(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Room {
 std::unique_ptr<Game> g;SoftwareRenderer* r=nullptr;float dt=1/60.f;int frame=0,every=30;std::vector<Image> strip;Vec2 lookAt{12,12},from{0,-4};float eye=1.6f;
 // Him first; then whoever else.
 explicit Room(Vec2 him={12,12},AiFaction side=AiFaction::Raider,std::vector<Vec2> others={},bool lit=false){auto m=regression::room();m->definition.playerStart={3,3};
  if(lit){m->definition.ambient=.9f;m->lights.clear();for(int k=0;k<9;++k)m->lights.push_back({{5.f+7*(k%3),5.f+7*(k/3)},3.1f,WorldLightMount::Ceiling,0,1.6f,11});}
  auto add=[&](Vec2 at,bool plated,int n){auto a=regression::guard(at,at,plated?side:AiFaction::Facility);a.visual=plated?ActorVisual::CleanupRiot:ActorVisual::Cleanup;a.ai.armed=true;a.ai.role=plated?GuardSquadRole::Rusher:GuardSquadRole::Assault;a.ai.weapon=1;a.ai.sightRange=16;a.ai.squad=stateId(plated?"riot_squad":"riot_other");a.health=180;
   a.damageState=stateId("riot_damage_"+std::to_string(n));a.deadState=stateId("riot_dead_"+std::to_string(n));m->actorTracks.push_back(a);};
  add(him,true,0);for(size_t i=0;i<others.size();++i)add(others[i],false,int(i)+1);
  g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);stand({3,3});}
 void stand(Vec2 at,Vec2 face={12,12}){auto& p=LabAccess::player(*g);p.pos=at;p.angle=std::atan2(face.y-at.y,face.x-at.x);p.pitch=0;}
 std::vector<Clutter>& props(){return LabAccess::clutter(*g);}
 int his(const char* f){return LabAccess::actorField(*g,0,f);}
 const ActorPose& pose(){return g->npcActors()[0].pose;}
 bool dead(){return LabAccess::scriptState(*g,stateId("riot_dead_0"))!=0||pose().clip==4;}
 int hurt(){return LabAccess::scriptState(*g,stateId("riot_damage_0"));}
 void film(SoftwareRenderer& renderer,int n){r=&renderer;every=n;frame=0;LabAccess::resetRenderer(renderer);}
 void tick(){g->update({},dt);
  if(r&&frame%every==0){auto& cam=LabAccess::player(*g);const Player was=cam;const Vec2 at=lookAt+from;LabAccess::setCamera(*g,at,eye-cam.eye,std::atan2(-from.y,-from.x),-std::atan2(eye-.95f,length(from))*140.f);r->render(*g);strip.push_back(scaled(Image::of(r->pixels(),r->width(),r->height()),480,270));cam=was;LabAccess::playerCamera(*g);}++frame;}
 void run(float s){for(int i=0,n=int(std::lround(s/dt));i<n;++i)tick();}
 void save(const std::string& name,int columns=4){if(strip.empty())return;const int w=480,h=270,rows=int((strip.size()+size_t(columns)-1)/size_t(columns));Image out(w*columns,h*rows,0x101010);
  for(size_t i=0;i<strip.size();++i){const int x0=int(i%size_t(columns))*w,y0=int(i/size_t(columns))*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=strip[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,num(double(i)*every*dt,1)+" S",0xffff60);}savePng("riot-"+name+".png",out);strip.clear();}
};
// One round at him from `side` of his front (1 ahead, -1 behind), that thrown up him.
void shoot(Room& s,float side,float up,float amount=12){const auto& p=s.pose();const Vec2 f{std::sin(p.yaw)*side,std::cos(p.yaw)*side};LabAccess::shootNpc(*s.g,0,{p.position.x+f.x*.25f,p.position.y+f.y*.25f,p.z+1.6f*up},{-f.x,-f.y,0},amount);}
// Stood that thrown off with the brace up and nothing else going on.
void brace(Room& s,float off=6){for(int i=0;i<60*8&&(s.his("shield_up")<1000||s.his("shove_ms")||s.his("shield_open"));++i){s.stand(s.pose().position+Vec2{0,off},s.pose().position);s.tick();}}
bool numbers(){
 std::ofstream o("riot.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';o.flush();ok&=pass;};
 // 1. Getting there, and the hit.
 {Room s({12,4});s.stand({12,14},{12,4});LabAccess::setGod(*s.g,false);LabAccess::player(*s.g).health=100;float began=-1,landed=-1,quickest=0,thrown=0;Vec2 was=s.pose().position;const Vec2 stood{12,14};
  for(int i=0;i<60*20&&landed<0;++i){s.tick();const Vec2 at=s.pose().position;quickest=std::max(quickest,length(at-was)/s.dt);was=at;if(began<0&&s.his("shove_ms"))began=i/60.f;if(LabAccess::player(*s.g).health<100)landed=i/60.f;}
  const float left=LabAccess::player(*s.g).health;for(int i=0;i<40;++i){s.tick();thrown=std::max(thrown,length(LabAccess::player(*s.g).pos-stood));}
  o<<"TEN METRES: shove starts at "<<num(began,1)<<" s, lands at "<<num(landed,1)<<" s, top speed "<<num(quickest,1)<<" m/s, costs "<<num(100-left,0)<<", throws "<<num(thrown,1)<<" m\n";
  check(began>0&&landed>0,"he comes straight at you and hits you with it");check(quickest>2.6f&&quickest<3.6f,"the last of it at a run, slower than yours");check(landed-began>.75f&&landed-began<1.1f,"with most of a second to see it coming");
  check(left<90&&left>60,"it hurts and does not kill");check(thrown>.7f&&thrown<3,"and you are not where you were");}
 // 2. Not being there.
 {Room s({12,12});brace(s,5);for(int i=0;i<60*12&&!s.his("shove_ms");++i){s.stand({12,17},s.pose().position);s.tick();}
  check(s.his("shove_ms")>0,"close enough, he swings");LabAccess::setGod(*s.g,false);auto& p=LabAccess::player(*s.g);p.health=100;
  for(int i=0;i<70;++i){const Vec2 at=s.pose().position;Vec2 d=p.pos-at;if(i==0)d=normalized(d)*1.45f;const float t=3.6f*s.dt;const Vec2 way=normalized(d);const Vec2 side{way.y,-way.x};s.stand(at+normalized(way+side*(t/1.45f))*1.45f,at);s.tick();}
  check(p.health>=100,"walk round him while he winds up and he hits the air ("+num(p.health,0)+")");}
 // 3. The plate.
 {Room s({12,12});shoot(s,1,.6f);check(s.hurt()>0,"on his rounds the plate hangs at his side, and he is a man like any other");}
 {Room s({12,12});brace(s);const int was=s.hurt();for(int k=0;k<4;++k)shoot(s,1,.6f);check(s.hurt()==was&&!s.his("shield_open"),"braced, four rounds in the front do nothing to him");
  shoot(s,1,.12f);check(s.hurt()>was,"his shins are his own problem");const int shins=s.hurt();shoot(s,1,.93f);check(s.hurt()>shins,"so is the top of his head");const int head=s.hurt();shoot(s,-1,.6f);check(s.hurt()>head,"and his back");}
 {Room s({12,12});brace(s);const int was=s.hurt();int n=0;while(n<20&&!s.his("shield_open")){shoot(s,1,.6f);++n;}check(n>=5&&n<=7,"keep at it and his arm goes ("+std::to_string(n)+" rounds of 12)");check(s.hurt()==was,"without having touched him");
  s.stand({12,20},s.pose().position);s.run(.5f);shoot(s,1,.6f);check(s.hurt()>was,"then he is open");s.run(2.6f);brace(s);const int again=s.hurt();shoot(s,1,.6f);check(s.hurt()==again,"for a bit");}
 {Room s({12,12});brace(s);for(int k=0;k<4;++k)shoot(s,1,.6f);s.run(3);for(int k=0;k<4;++k)shoot(s,1,.6f);check(!s.his("shield_open"),"give him a rest and he has his arm back");}
 // 4. Him against somebody else's guard, who has a gun and thinks that settles it.
 {Room s({12,8},AiFaction::Raider,{{12,15}});s.stand({2,2});bool shoved=false;for(int i=0;i<60*25;++i){s.tick();shoved|=s.his("shove_ms")>ShoveLandsMs;}
  o<<"A GUARD WITH A GUN: "<<LabAccess::scriptState(*s.g,stateId("riot_damage_1"))<<" taken, "<<s.hurt()<<" given\n";check(shoved&&LabAccess::scriptState(*s.g,stateId("riot_damage_1"))>=40,"a man with a gun gets it as well");}
 // 5. Saved in the middle of it.
 {Room s({12,12});brace(s,5);for(int i=0;i<60*12&&s.his("shove_ms")<400;++i){s.stand({12,17},s.pose().position);s.tick();}const auto text=LabAccess::encodeSave(*s.g);Room t({12,12});const bool in=LabAccess::decodeSave(*t.g,text);
  check(in&&t.his("shove_ms")>=400&&t.his("shove_ms")==s.his("shove_ms")&&t.his("shield_up")==s.his("shield_up"),"a save in the middle of a shove comes back in the middle of it");LabAccess::setGod(*t.g,true);t.run(3);check(t.his("shove_ms")<ShoveMs,"and it ends");}
 // 6. Dead, he is not holding anything up.
 {Room s({12,12});brace(s);for(int k=0;k<40&&!s.dead();++k)shoot(s,-1,.6f,30);s.run(.2f);check(s.dead()&&!s.his("shield_up")&&!s.his("shove_ms"),"a dead one puts it down");}
 return ok;}
bool film(){auto r=std::make_unique<SoftwareRenderer>(640,360);if(!r->enableHardware())return false;
 {Room s({12,7},AiFaction::Raider,{},true);s.lookAt={12,11};s.from={-6.2f,.4f};s.film(*r,12);for(int i=0;i<60*7;++i){s.stand({12,15},s.pose().position);s.tick();}s.save("comes",7);}
 // The shove, ten a second, from the side.
 {Room s({12,12},AiFaction::Raider,{},true);brace(s,5);for(int i=0;i<60*12&&!s.his("shove_ms");++i){s.stand({12,17},s.pose().position);s.tick();}s.lookAt=s.pose().position;s.from={-2.6f,.9f};s.eye=1.3f;s.film(*r,6);s.run(2.2f);s.save("shove",6);}
 {Room s({12,12},AiFaction::Raider,{},true);s.film(*r,1<<30);for(int i=0;i<60*9;++i){s.stand({12,17},s.pose().position);s.tick();if(i%18==0){r->render(*s.g);s.strip.push_back(scaled(Image::of(r->pixels(),r->width(),r->height()),480,270));}}s.every=18;s.save("eyes",6);}
 {Room s({12,12},AiFaction::Raider,{},true);brace(s,5);const Vec2 at=s.pose().position;s.lookAt=at;s.from={-1.6f,2.4f};s.eye=1.3f;s.film(*r,8);for(int i=0;i<80;++i){if(i%8==0&&i<56)shoot(s,1,.6f);s.stand({12,22},at);s.tick();}s.save("plate",5);}
 return true;}
const bool numbersTube=add({.name="riot",.summary="the riot guard: the charge, the shove, dodging it, what the plate stops, saves; riot.txt",.standalone=numbers});
const bool filmTube=add({.name="riot-film",.summary="him coming, shoving, from the wrong end, and being shot at (riot-*.png)",.needsGpu=true,.standalone=film});
}
}
