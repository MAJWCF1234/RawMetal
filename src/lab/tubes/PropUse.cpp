// Creatures and the furniture (game/ai/enemy/PropUse.cpp): thrown, cleared out of the way, hidden behind.
//
// prop-use: the numbers (prop-use.txt). prop-use-film: a throw from the side, and one coming at you (prop-use-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
Clutter crate(Vec2 at,float kg,float scale=1,int what=model::wooden_crate){Clutter c;c.kind=7;c.model=what;c.dims=Game::propTraits(c.model).size;for(auto& d:c.dims)d*=scale;c.pos=c.home=at;c.sleeping=true;auto t=std::make_shared<EntityTraits>();t->mass=kg;c.traits=t;return c;}
struct Den {
 std::unique_ptr<Game> g;float dt=1/60.f,time=0,fastest=0,tell=0,longestTell=0;int throws=0;bool held=false;
 Den(CreatureKind kind,Vec2 at,Vec2 player,std::vector<Clutter> things,float ledge=0,int taste=-1){auto m=regression::room();m->definition.playerStart=player;if(ledge>0)m->structures.push_back({player.x-1.5f,player.y-1.5f,player.x+1.5f,player.y+1.5f,0,ledge,false,42});
  for(Vec2 l:{Vec2{6,6},Vec2{18,6},Vec2{6,18},Vec2{18,18}})m->lights.push_back({l,5,WorldLightMount::Ceiling,0,1.3f,16});g=std::make_unique<Game>(regression::campaign(m));LabAccess::bareHands(*g);
  auto& list=LabAccess::clutter(*g);list.clear();for(auto& c:things)list.push_back(c);LabAccess::player(*g).z=ledge;CreatureSpawn s{kind,at,0};if(taste>=0){auto t=std::make_shared<EntityTraits>();t->throws=taste;s.traits=t;}LabAccess::enemies(*g).clear();LabAccess::spawnCreature(*g,s,1);
  auto& e=beast();e.heading=std::atan2(player.y-at.y,player.x-at.x);e.recognition=1;e.awareness=6;e.lastKnown=player;e.state=Enemy::State::Chase;}
 Enemy& beast(){return LabAccess::enemies(*g)[0];}Player& p(){return LabAccess::player(*g);}Clutter& thing(size_t i=0){return LabAccess::clutter(*g)[i];}
 void tick(){g->update({},dt);time+=dt;auto& e=beast();const bool now=e.liftProp>=0;if(now)tell+=dt;if(held&&!now){longestTell=std::max(longestTell,tell);tell=0;for(auto& c:LabAccess::clutter(*g))if(length(c.velocity)>6){++throws;break;}}held=now;
  for(auto& c:LabAccess::clutter(*g))fastest=std::max(fastest,length(c.velocity));}
 template<class F> bool until(float most,F done){for(float t=0;t<most;t+=dt){tick();if(done())return true;}return false;}
 void run(float s){until(s,[]{return false;});}
};
bool numbers(){
 std::ofstream o("prop-use.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 {Den d(CreatureKind::Mutant,{12,14},{12,6.5f},{crate({12.8f,14},14,.6f)});const bool threw=d.until(6,[&]{return d.throws>0;});const float at=d.time;d.run(1.2f);const float lost=100-d.p().health;
  check(threw&&d.longestTell>.7f&&d.longestTell<1.3f,"a mutant beside a crate picks it up and throws it: "+n2(d.longestTell)+" s of warning, let go at "+n2(at)+" s");check(lost>0&&lost<=15.f,"stood still, it hits, for "+n2(lost,0)+" (its own fist does 16)");}
 {Den d(CreatureKind::Mutant,{12,14},{12,6.5f},{crate({12.8f,14},14,.6f)});d.until(6,[&]{return d.throws>0;});const float before=d.p().health;for(int i=0;i<54;++i){d.p().pos.x+=3.4f*d.dt;d.tick();}check(d.p().health>=before,"stepped aside when it lets go: it misses");}
 {Den d(CreatureKind::Mutant,{12,14},{12,6.5f},{crate({14.6f,12.5f},14,.6f),crate({9,14.5f},18,.6f),crate({15.5f,14},12,.6f),crate({9.5f,12},16,.6f),crate({12.5f,16},14,.6f)},3);d.run(16);check(d.throws>=3,"out of its reach on a 3 m ledge: it fetches things and throws "+std::to_string(d.throws)+" in 16 s (it stands at "+n2(d.beast().pos.x)+" "+n2(d.beast().pos.y)+", state "+std::to_string(int(d.beast().state))+", known "+n2(d.beast().recognition)+")");
  Den no(CreatureKind::Mutant,{12,14},{12,6.5f},{crate({14.6f,12.5f},14,.6f)},3,0);no.run(8);check(no.throws==0&&length(no.thing().velocity)<.1f,"throws=no: never");
  Den spider(CreatureKind::Huntsman,{12,14},{12,6.5f},{crate({12.8f,14},4,.4f)},3);spider.run(6);check(spider.throws==0,"a huntsman has nothing to throw with");}
 {Den d(CreatureKind::Mutant,{12,14},{12,6.5f},{crate({12.8f,14},14,.6f)});d.until(6,[&]{return d.beast().liftClock>.4f;});const float high=d.thing().z;LabAccess::damageEnemy(*d.g,d.beast(),40);d.run(.5f);check(high>.35f&&d.throws==0&&d.beast().liftProp<0,"shot with its arms full, it drops it (it was "+n2(high)+" m up)");}
 {Den d(CreatureKind::Mutant,{12,14},{12,6.5f},{crate({12.8f,14},70,1)});d.run(3);check(d.throws==0,"70 kg stays on the floor for a mutant");Den big(CreatureKind::Chimera,{12,16},{12,6.5f},{crate({13.3f,16},70,1)});const bool threw=big.until(6,[&]{return big.throws>0;});check(threw,"and not for a chimera");}
 {Den d(CreatureKind::Mutant,{12,15},{12,7.5f},{crate({12.05f,12},60,1.1f)},0,0);const Vec2 was=d.thing().pos;d.until(6,[&]{return length(d.beast().pos-d.p().pos)<2.4f;});const Vec2 went=d.thing().pos-was;check(std::fabs(went.x)>.5f,"60 kg in a mutant's way goes to the side of it ("+n2(went.x)+", "+n2(went.y)+" m)");}
 {// Hurt, it gets out of sight, and the only thing in the room to be out of sight behind is a locker.
  Den d(CreatureKind::Warden,{12,12},{12,6},{crate({14.5f,13},90,2.f)},0,0);d.p().angle=kPi*.5f;d.run(.3f);LabAccess::damageEnemy(*d.g,d.beast(),d.beast().hp-d.beast().maxHp*.3f);bool behind=false;const bool hid=d.until(4,[&]{d.p().health=100;const auto& e=d.beast();behind|=LabAccess::screened(*d.g,d.p().pos,1.42f,e.pos,e.z+.9f);return behind;});
  check(hid,"hurt in an open room, a stalker gets behind the one big crate in it ("+n2(d.time)+" s)");}
 {Den d(CreatureKind::Mutant,{12,14},{3,3},{crate({12.8f,14},14,.6f)});LabAccess::guestAt(*d.g,3,{12,7},0);auto& e=d.beast();e.lastKnown={12,7};e.heading=-kPi*.5f;d.until(8,[&]{return d.throws>0;});d.run(1.1f);const float hurt=LabAccess::guestHurt(*d.g);check(d.throws>0&&hurt>0&&hurt<=15,"thrown at a guest, the host's machine hits him with it ("+n2(hurt,0)+", "+std::to_string(d.throws)+" thrown, crate "+n2(d.thing().pos.x)+" "+n2(d.thing().pos.y)+", it "+n2(e.pos.x)+" "+n2(e.pos.y)+")");}
 return ok;}
bool film(){
 auto r=std::make_unique<SoftwareRenderer>(960,540);
 auto strip=[&](const char* name,bool side){Den d(CreatureKind::Mutant,{12,13},{12,6.5f},{crate({12.8f,13},14,.6f)});LabAccess::resetRenderer(*r);LabAccess::setGod(*d.g,true);d.until(6,[&]{return d.beast().liftProp>=0;});
  constexpr int columns=4,count=12,w=480,h=270;Image out(w*columns,h*3,0x101010);for(int k=0;k<count;++k){auto& cam=d.p();const Player was=cam;const Vec2 eye=side?Vec2{16.5f,10}:Vec2{12,6.5f};const Vec2 look=side?Vec2{12,11}:Vec2{12,13};LabAccess::setCamera(*d.g,eye,(side?1.4f:1.42f)-cam.eye,std::atan2(look.y-eye.y,look.x-eye.x),0);r->render(*d.g);cam=was;
   const auto i=scaled(Image::of(r->pixels(),r->width(),r->height()),w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(k%columns*w+x,k/columns*h+y)=i.pixels[size_t(y)*w+x];for(int n=0;n<8;++n)d.tick();}
  savePng(std::string("prop-use-")+name+".png",out);};
 strip("side",true);strip("at-you",false);return true;}
const bool propUse=add({.name="prop-use",.summary="creatures throw, clear and hide behind props (prop-use.txt)",.needsGpu=false,.standalone=numbers});
const bool propUseFilm=add({.name="prop-use-film",.summary="a throw, from the side and from in front (prop-use-*.png)",.needsGpu=true,.standalone=film});
}
}
