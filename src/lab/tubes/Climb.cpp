// Ladders, deep water, currents and air (game/Climb.cpp), played with the keys a person has.
//
// climb: up, over, down, off, saved half way; a hatch; walking past one; sprinting off the top (climb.txt).
// swim: in, across, out; down and up; a current; a pool ladder; air spent and got back; a room with none (swim.txt).
// climb-film: both as she sees them (climb-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include "world/Primitives.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
constexpr float East=0,South=kPi*.5f,North=-kPi*.5f;
void ladder(AuthoredMapData& m,float x,float y,float z,float h,int facing,int rails=3){Primitive p{"ladder",x,y,z,0,0,h,facing,42};p.rails=rails;addPrimitive(m,p,false);}
// A 3 m block with a ladder up its north face.
std::shared_ptr<AuthoredMapData> tower(int rails=3){auto m=regression::room();m->definition.playerStart={12,10.4f};m->structures.push_back({9,12,15,17,0,3,false,42});ladder(*m,12,11.93f,0,3,2,rails);m->lights.push_back({{12,8},6,WorldLightMount::Ceiling,0,1.4f,16});return m;}
std::shared_ptr<AuthoredMapData> pool(float current=0,float heading=0){auto m=regression::room();m->definition.playerStart={2.4f,12};WaterVolume v{4,4,20,20,-4,-.4f};v.current=current;v.heading=heading;m->waterVolumes.push_back(v);
 for(Vec2 at:{Vec2{6,6},Vec2{18,6},Vec2{6,18},Vec2{18,18}})m->lights.push_back({at,6,WorldLightMount::Ceiling,0,1.5f,18});return m;}
struct Play {
 std::unique_ptr<Game> g;float dt=1/60.f,fastest=0,eyeJump=0,time=0;int rungs=0;std::string where;
 explicit Play(std::shared_ptr<AuthoredMapData> m,float hz=60):g(std::make_unique<Game>(regression::campaign(m))),dt(1/hz){LabAccess::clutter(*g).clear();LabAccess::bareHands(*g);}
 Player& p(){return LabAccess::player(*g);}
 void look(float yaw,float degrees=0){p().angle=yaw;p().pitch=degrees*kPi/180*140;}
 void tick(const InputState& in){const float eye=p().z+p().eye,z=p().z;g->update(in,dt);time+=dt;if(const float j=std::fabs(p().z+p().eye-eye);j>eyeJump){eyeJump=j;where="x "+n2(p().pos.x)+" z "+n2(z)+" to "+n2(p().z)+", eye "+n2(eye-z)+" to "+n2(p().eye)+(g->swimming()?", swimming":"");}fastest=std::max(fastest,std::fabs(p().z-z)/dt);
  for(const auto& s:g->sounds())if(s.sound>=Sound::Metal1&&s.sound<=Sound::Metal4)++rungs;}
 template<class F> bool until(float most,InputState in,F done){for(float t=0;t<most;t+=dt){tick(in);if(done())return true;}return false;}
 void run(float s,InputState in={}){until(s,in,[]{return false;});}
};
InputState keys(const char* k){InputState in{};for(;*k;++k)switch(*k){case 'W':in.forward=true;break;case 'S':in.back=true;break;case 'A':in.left=true;break;case 'D':in.right=true;break;case 'J':in.jump=true;break;case 'C':in.crouch=true;break;case 'R':in.sprint=true;break;case 'F':in.fire=true;break;}return in;}
struct Report {std::ofstream o;bool ok=true;explicit Report(const char* name):o(name){}void operator()(bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();}};
bool climbs(){
 Report check("climb.txt");
 for(float hz:{60.f,144.f}){Play s(tower(),hz);s.look(South);const bool up=s.until(8,keys("W"),[&]{return s.p().grounded&&s.p().z>2.9f;});
  check(up&&std::fabs(s.p().z-3)<.02f&&s.time>1.6f&&s.time<4&&s.rungs>=4&&s.eyeJump<.2f,"walked into it at "+n2(hz,0)+" Hz: on top in "+n2(s.time)+" s, "+std::to_string(s.rungs)+" rungs rung, the view never jumps ("+n2(s.eyeJump)+" m a frame)");
  s.run(.5f);s.look(North);s.fastest=0;s.time=0;const bool down=s.until(8,keys("W"),[&]{return s.p().grounded&&s.p().z<.05f;});
  check(down&&s.fastest<3.f,"walked off the edge over it, forward held all the way: down in "+n2(s.time)+" s, never faster than "+n2(s.fastest)+" m/s");}
 {Play s(tower(0));s.look(South);check(s.until(8,keys("W"),[&]{return s.p().grounded&&s.p().z>2.9f;}),"one with nothing drawn (laid over a model) climbs the same");}
 {Play s(tower());s.look(South);s.until(8,keys("W"),[&]{return s.p().z>1.5f;});const float at=s.p().z;s.run(2);check(s.g->climbing()&&std::fabs(s.p().z-at)<.15f,"keys let go: she hangs where she is");
  const auto save=LabAccess::encodeSave(*s.g);Play t(tower());const bool read=LabAccess::decodeSave(*t.g,save);const float z=t.p().z;t.run(1);check(read&&t.g->climbing()&&std::fabs(t.p().z-z)<.02f,"saved half way up and loaded: still on it");
  s.run(1.f,keys("S"));check(s.p().z<at-.8f,"back climbs down");s.until(5,keys("W"),[&]{return s.p().z>1.6f;});s.look(South,-70);const float b=s.p().z;s.run(.6f,keys("W"));check(s.p().z<b-.5f,"looking at her feet, forward goes down");
  s.look(South);s.run(.05f,keys("J"));check(!s.g->climbing(),"jump lets go");s.run(1.5f);check(s.p().grounded&&s.p().z<.02f&&s.p().pos.y<11.4f,"and lands clear of it");}
 {Play s(tower());s.p().pos={9.5f,11.66f};s.look(East);bool held=false;s.until(2,keys("W"),[&]{held|=s.g->climbing();return false;});check(!held&&s.p().pos.x>13,"walked along the wall past it: it does not take hold");}
 {Play s(tower());s.look(South);s.until(8,keys("W"),[&]{return s.p().grounded&&s.p().z>2.9f;});s.p().pos={12,15.5f};s.look(North);bool held=false;s.until(2.2f,keys("WR"),[&]{held|=s.g->climbing();return s.p().grounded&&s.p().z<.05f;});check(!held&&s.p().z<.05f,"sprinting off the top is a jump, not a climb");}
 {// A hatch: a floor 3 m up with a metre square hole in it, the ladder on the wall behind.
  auto m=regression::room();m->definition.playerStart={12,13};m->structures.push_back({8,11,16,11.5f,0,6,false,42});for(auto s:{Structure{8,11.5f,11.5f,16,2.8f,3},Structure{12.5f,11.5f,16,16,2.8f,3},Structure{11.5f,12.5f,12.5f,16,2.8f,3}}){s.material=42;m->structures.push_back(s);}ladder(*m,12,11.57f,0,3,0);
  Play s(m);s.look(North);check(s.until(8,keys("W"),[&]{return s.p().grounded&&s.p().z>2.9f;}),"up through a hatch and off to the side of it");s.run(.5f);
  s.p().pos={12,13.4f};s.look(North);s.fastest=0;const bool down=s.until(6,keys("W"),[&]{return s.p().z<.05f;});check(down&&s.fastest<4.5f,"and back down through the hole: caught before "+n2(s.fastest)+" m/s");}
 return check.ok;}
bool swims(){
 Report check("swim.txt");
 for(float hz:{60.f,144.f}){Play s(pool(),hz);s.look(East);bool swam=false,sank=false;const bool over=s.until(20,keys("W"),[&]{swam|=s.g->swimming();if(s.g->swimming()&&s.time>4)sank|=s.g->eyesUnder();return s.p().grounded&&s.p().pos.x>20&&std::fabs(s.p().z)<.02f;});
  check(over&&swam&&!sank&&s.g->air()>=1,"walked in, swam across, climbed out, forward held all the way at "+n2(hz,0)+" Hz: "+n2(s.time)+" s"+(over?"":" (stuck at x "+n2(s.p().pos.x)+", z "+n2(s.p().z)+")"));check(s.eyeJump<.35f,"the view never jumps more than it does stepping down that bank ("+n2(s.eyeJump)+" m a frame, "+s.where+")");}
 auto float12=[&](Play& s){s.p().pos={12,12};s.p().z=-.6f;s.p().grounded=false;s.run(3);};
 {Play s(pool());float12(s);check(s.g->swimming()&&std::fabs(s.p().z+.68f)<.05f&&!s.g->eyesUnder(),"left alone she floats, eyes out of it (feet at "+n2(s.p().z)+")");
  s.look(East,-60);s.time=0;const bool bed=s.until(8,keys("W"),[&]{return s.p().z<-3.9f;});check(bed&&s.time<4,"looked down and swam: on the bed, 3.6 m under, in "+n2(s.time)+" s");s.look(East);s.time=0;const bool up=s.until(20,{},[&]{return !s.g->eyesUnder();});check(up&&s.time>4,"let go: drifts up in "+n2(s.time)+" s");
  s.run(1.6f,keys("C"));const float low=s.p().z;s.time=0;s.until(8,keys("J"),[&]{return !s.g->eyesUnder();});check(low<-1.8f&&s.time<2.5f,"crouch goes down, jump comes up");
  s.run(1.f,keys("C"));const auto save=LabAccess::encodeSave(*s.g);const float z=s.p().z,air=s.g->air();Play t(pool());const bool read=LabAccess::decodeSave(*t.g,save);check(read&&t.g->swimming()&&std::fabs(t.p().z-z)<.02f&&std::fabs(t.g->air()-air)<.01f&&air<1,"saved under water and loaded: there still, with the breath she had ("+n2(air)+" and "+n2(t.g->air())+", z "+n2(z)+" and "+n2(t.p().z)+(read?"":", not read")+(t.g->swimming()?"":", not swimming")+")");}
 {Play s(pool());float12(s);s.until(2,keys("C"),[&]{return s.g->eyesUnder();});s.time=0;s.until(70,keys("C"),[&]{return s.g->air()<=0;});const float held=s.time,health=s.p().health;s.run(3.1f,keys("C"));check(held>43&&held<47&&health>=100&&s.p().health<80&&s.p().health>50,"a breath is "+n2(held,1)+" s; then it hurts ("+n2(s.p().health,0)+" left after 3 s more)");
  s.until(9,keys("J"),[&]{return !s.g->eyesUnder();});const float left=s.p().health;s.run(3);check(s.g->air()>=1&&s.p().health>=left-9.1f,"up again: breath back in under 3 s, no more hurt");}
 for(int way:{0,1}){const float heading=way?kPi*.5f:0;Play s(pool(1.2f,heading));s.p().pos={8,8};s.p().z=-.6f;s.p().grounded=false;s.run(2);const Vec2 a=s.p().pos;s.run(3);const Vec2 d=s.p().pos-a;const float along=way?d.y:d.x,across=way?d.x:d.y;
  check(std::fabs(along/3-1.2f)<.15f&&std::fabs(across)<.1f,std::string("a 1.2 m/s current ")+(way?"south":"east")+" carries her at "+n2(along/3)+" m/s");}
 {Play s(pool(1.2f,0));Clutter c;c.kind=7;c.model=model::wooden_crate;c.dims=Game::propTraits(c.model).size;c.pos=c.home={8,12};c.z=-.6f;LabAccess::clutter(*s.g).push_back(c);s.run(2);const float x=LabAccess::clutter(*s.g)[0].pos.x;s.run(3);const float v=(LabAccess::clutter(*s.g)[0].pos.x-x)/3;check(v>.8f&&v<1.35f,"and a crate at "+n2(v)+" m/s");}
 {// A pool with straight sides is a pool you leave by the ladder.
  auto m=pool();m->structures.push_back({20,4,22,20,-4,1.6f,false,42});ladder(*m,19.0f,12,-4,5.6f,3);m->structures.push_back({19.07f,4,20,20,-4,1.6f,false,42});Play s(m);s.p().pos={15,12};s.p().z=-.6f;s.p().grounded=false;s.run(1);s.look(East);
  const bool out=s.until(12,keys("W"),[&]{return s.p().grounded&&s.p().z>1.5f;});check(out&&s.eyeJump<.3f,"out of deep water by a ladder, 2 m up a wall");}
 {auto m=regression::room();m->definition.playerStart={12,12};AuthoredZone z;z.x1=8;z.y1=8;z.x2=16;z.y2=16;z.airless=true;z.airState=stateId("lab_pumps");m->zones.push_back(z);Play s(m);s.run(10);const float in=s.g->air();check(in<.8f&&in>.7f,"a room with no air: "+n2(in)+" of a breath left after 10 s");
  LabAccess::setState(*s.g,stateId("lab_pumps"),1);s.run(3);check(s.g->air()>=1,"the pumps come on, and there is air");LabAccess::setState(*s.g,stateId("lab_pumps"),0);s.p().pos={4,4};LabAccess::setAir(*s.g,.3f);s.run(3);check(s.g->air()>=1,"out of the room there always was");
  LabAccess::guestAt(*s.g,2,{12,12},0);s.run(44);const float early=LabAccess::guestHurt(*s.g);s.run(4);check(early<=0&&LabAccess::guestHurt(*s.g)>=9,"a guest in there is hurt by the host when his breath is gone, and not before");}
 return check.ok;}
bool film(){
 auto r=std::make_unique<SoftwareRenderer>(960,540);
 auto strip=[&](const char* name,std::shared_ptr<AuthoredMapData> m,float yaw,float from,float every,int count,auto step){Play s(m);s.look(yaw);LabAccess::resetRenderer(*r);const int w=480,h=270,columns=4;Image out(w*columns,h*((count+columns-1)/columns),0x101010);int taken=0;
  for(int f=0;taken<count&&f<6000;++f){step(s,s.time);if(s.time>=from+every*float(taken)){r->render(*s.g);const auto i=scaled(Image::of(r->pixels(),r->width(),r->height()),w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(taken%columns*w+x,taken/columns*h+y)=i.pixels[size_t(y)*w+x];++taken;}}
  savePng(std::string("climb-")+name+".png",out);};
 strip("ladder",tower(),South,.1f,.35f,12,[](Play& s,float t){if(t>3.f)s.look(North,-25);s.tick(t<2.6f||t>3.3f?keys("W"):InputState{});});
 strip("swim",pool(.8f,kPi*.5f),East,.5f,.7f,12,[](Play& s,float t){s.look(East,t>4&&t<6.5f?-45.f:t>7?20.f:0.f);if(t>6)LabAccess::setAir(*s.g,.2f);s.tick(keys("W"));});
 return true;}
const bool climbTube=add({.name="climb",.summary="ladders: up, over, down, off, saved, a hatch, walked past (climb.txt)",.needsGpu=false,.standalone=climbs});
const bool swimTube=add({.name="swim",.summary="deep water: across, down, up, air, currents, a pool ladder, a room without air (swim.txt)",.needsGpu=false,.standalone=swims});
const bool climbFilmTube=add({.name="climb-film",.summary="ladder and water as she sees them (climb-*.png)",.needsGpu=true,.standalone=film});
}
}
