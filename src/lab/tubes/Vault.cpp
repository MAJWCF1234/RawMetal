// Over things and up onto them (game/Vault.cpp), played with the keys a person has.
//
// vault: every height and thickness, a window, a duct, a rail, a crate, the far side too far down, caught in the air,
//        the reach against what a tuck jump always did, a map that says no, a headset (vault.txt).
// vault-film: four of them as she sees them (vault-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string v2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
constexpr float South=kPi*.5f;
using Room=std::shared_ptr<AuthoredMapData>;
Room room(){auto m=regression::room();m->definition.playerStart={12,8};for(Vec2 at:{Vec2{12,7},Vec2{12,15}})m->lights.push_back({at,5.2f,WorldLightMount::Ceiling,0,5.f,18});return m;}
// A wall across her way, its near face at y 12.
Room wall(float height,float deep,float from=0){auto m=room();m->structures.push_back({6,12,18,12+deep,from,height,false,42});return m;}
InputState keys(const char* k){InputState in{};for(;*k;++k)switch(*k){case 'W':in.forward=true;break;case 'S':in.back=true;break;case 'J':in.jump=true;break;case 'C':in.crouch=true;break;case 'R':in.sprint=true;break;case 'F':in.fire=true;break;}return in;}
struct Play {
 std::unique_ptr<Game> g;float dt,eyeJump=0,time=0,high=0,took=0;bool vaulted=false,inside=false;std::string where;
 explicit Play(Room m,float hz=60):g(std::make_unique<Game>(regression::campaign(m))),dt(1/hz){LabAccess::clutter(*g).clear();LabAccess::bareHands(*g);p().angle=South;}
 float viewJump=0,lastView=0;Player& p(){return LabAccess::player(*g);}
 void tick(const InputState& in){const float eye=p().z+p().eye;g->update(in,dt);time+=dt;high=std::max(high,p().z);if(const float j=std::fabs(p().z+p().eye-eye);j>eyeJump){eyeJump=j;where="t "+v2(time)+" z "+v2(p().z)+" eye "+v2(p().eye);}
  if(g->vaulting()){vaulted=true;took+=dt;}
  Vec2 at=p().pos;const World& w=LabAccess::worldAt(*g,at);inside|=!w.fits(at.x,at.y,p().z+.03f,.3f);}   // the middle of her in something solid
 template<class F> bool until(float most,InputState in,F done){for(float t=0;t<most;t+=dt){tick(in);if(done())return true;}return false;}
 void run(float s,InputState in={}){until(s,in,[]{return false;});}
 // Walk (or run) at it and press jump a little before it, as one does.
 bool go(const char* how="W",float at=11.3f){until(4,keys(how),[&]{return p().pos.y>at;});std::string j=std::string(how)+"J";run(.05f,keys(j.c_str()));return until(2.5f,keys(how),[&]{return !g->vaulting()&&p().grounded&&(p().pos.y>12||p().z>.3f);});}
};
struct Report {std::ofstream o;bool ok=true;explicit Report(const char* name):o(name){}void operator()(bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();}};
void prop(Play& s,Vec2 at,int model,float w,float d,float h){Clutter c;c.kind=7;c.model=model;c.dims={w,d,h};c.pos=at;c.z=0;LabAccess::clutter(*s.g).push_back(c);}
bool vaults(){
 Report check("vault.txt");
 for(float hz:{30.f,60.f,144.f}){Play s(wall(1.f,.3f),hz);const bool over=s.go();
  check(over&&s.vaulted&&s.p().pos.y>12.5f&&std::fabs(s.p().z)<.02f&&!s.inside&&s.took>.25f&&s.took<.9f&&s.eyeJump<9.f/hz,"a 1 m wall at a walk, "+v2(hz,0)+" Hz: over it in "+v2(s.took)+" s, the view smooth ("+v2(s.eyeJump*hz,1)+" m/s at most, "+s.where+")");}
 {Play a(wall(1.f,.3f)),b(wall(1.f,.3f));a.go();b.go("WR",11.f);const float after=length(LabAccess::velocity(*b.g));check(b.vaulted&&b.took<a.took&&after>3.5f,"at a run: "+v2(b.took)+" s, and she comes off it still running ("+v2(after)+" m/s)");}
 for(float h:{.6f,1.2f,1.6f,2.f}){Play s(wall(h,3));const bool up=s.go();check(up&&s.vaulted&&std::fabs(s.p().z-h)<.02f&&!s.p().crouched&&!s.inside&&s.eyeJump<.2f,"up onto "+v2(h,1)+" m: "+v2(s.took)+" s, standing ("+v2(s.eyeJump)+" m a frame at most)");}
 for(float h:{1.f,1.7f,1.9f}){auto m=wall(h,h<1.5f?.3f:3.f);m->structures.push_back({5.92f,11.92f,18.08f,h<1.5f?12.38f:15.08f,h,h+.08f,false,42});Play s(m);s.until(4,keys("W"),[&]{return s.p().pos.y>11.7f;});s.run(.3f,keys("W"));s.run(.05f,keys("WJ"));s.run(1.4f,keys("W"));
  check(s.vaulted&&(h<1.5f?s.p().pos.y>12.5f:s.p().z>h)&&!s.inside,"a "+v2(h,1)+" m wall with a coping that juts 8 cm, from right up against it (z "+v2(s.p().z)+")");}
 {Play s(wall(2.15f,3));s.go();check(!s.vaulted&&s.p().z<.02f,"2.15 m is out of reach");}
 {Play s(wall(1.95f,3));s.until(4,keys("W"),[&]{return s.p().pos.y>11.3f;});s.run(.05f,keys("WJ"));s.run(.15f,keys("W"));   // the old way: jump, then tuck the legs
  Play t(wall(1.95f,3));t.until(4,keys("W"),[&]{return t.p().pos.y>11.3f;});t.run(.05f,keys("J"));t.run(.3f);t.run(1.2f,keys("WC"));check(!t.vaulted&&t.p().z>1.9f,"and the tuck jump, with no vault in it, still lands on 1.95 m, as it did before there was one (z "+v2(t.p().z)+")");}
 {Play s(wall(1.f,.3f));s.until(4,keys("W"),[&]{return s.p().pos.y>11.5f;});s.run(1,keys("W"));check(!s.vaulted&&s.p().pos.y<11.82f,"walked into without a jump, a wall is a wall");s.run(.05f,keys("J"));s.run(1.2f);check(!s.vaulted&&s.p().pos.y<11.9f,"jumping on the spot beside it is a jump on the spot");}
 {auto m=wall(1.f,.3f);m->structures.push_back({6,12,18,12.3f,2.1f,4,false,42});Play s(m);const bool in=s.go();check(in&&s.vaulted&&s.p().pos.y>12.5f&&!s.inside,"in at a window with 1.1 m of air in it");s.run(.5f);check(!s.p().crouched,"and she stands up on the other side");}
 {auto m=wall(1.f,6);m->structures.push_back({6,12,18,18,1.7f,4,false,42});Play s(m);const bool in=s.go("W",11.4f);check(in&&s.vaulted&&s.p().prone&&std::fabs(s.p().z-1)<.02f&&!s.inside,"into a 0.7 m duct a metre up: flat on her front");const float y=s.p().pos.y;s.run(1,keys("W"));check(s.p().pos.y>y+.4f,"and crawls on");}
 {auto m=room();Structure rail{6,12,18,12.05f,0,1.1f,true,42};m->structures.push_back(rail);Play s(m);check(s.go()&&s.vaulted&&s.p().pos.y>12.3f&&s.p().z<.02f,"over a handrail");}
 {auto m=room();m->structures.push_back({4,4,20,12,0,3.4f,false,42});m->structures.push_back({6,11.9f,18,11.95f,3.4f,4.5f,true,42});m->definition.playerStart={12,8};Play s(m);s.p().z=3.4f;s.p().grounded=true;s.run(.1f);
  s.until(4,keys("W"),[&]{return s.p().pos.y>11.2f;});s.run(.05f,keys("WJ"));s.run(.4f,keys("W"));check(!s.vaulted,"a rail with a 3.4 m drop behind it is not one she is helped over");}
 {auto m=room();m->structures.push_back({6,4,18,10,0,3,false,42});m->structures.push_back({6,14.9f,18,20,0,3,false,42});m->definition.playerStart={12,6};Play s(m);s.p().z=3;s.p().grounded=true;s.run(.1f);
  s.until(3,keys("WR"),[&]{return s.p().pos.y>9.95f;});s.run(1.3f,keys("WRJ"));check(s.vaulted&&s.p().z>2.95f,"a 4.9 m gap she cannot quite jump: the edge is caught with jump held (z "+v2(s.p().z)+")");}
 {Play s(room());prop(s,{12,12.4f},model::wooden_crate,.8f,.8f,.8f);s.run(.4f);const bool over=s.go();const auto& c=LabAccess::clutter(*s.g)[0];check(over&&s.vaulted&&s.p().pos.y>12.9f&&s.p().z<.05f&&length(c.pos-Vec2{12,12.4f})<.25f,"over a loose crate ("+v2(c.mass(),0)+" kg), which stays put");}
 {auto m=wall(1.f,.3f);m->definition.climb=0;Play s(m);s.until(4,keys("W"),[&]{return s.p().pos.y>11.3f;});s.run(.4f,keys("WJ"));check(!s.vaulted,"MAP climb=0: nobody pulls themselves up in here");}
 {auto m=wall(1.6f,3);m->definition.climb=1.2f;Play s(m);s.until(4,keys("W"),[&]{return s.p().pos.y>11.3f;});s.run(.4f,keys("WJ"));check(!s.vaulted,"climb=1.2: 1.6 m is too high");}
 {Play s(wall(1.6f,3));s.until(4,keys("W"),[&]{return s.p().pos.y>11.7f;});s.run(.5f,keys("W"));const char* said=s.g->interactionHint();check(said&&std::string(said)=="JUMP / PULL UP","leaning on 1.6 m says so ("+std::string(said?said:"nothing")+")");}
 {Play s(wall(1.6f,3));s.until(4,keys("W"),[&]{return s.p().pos.y>11.3f;});s.run(.05f,keys("WJ"));s.run(.4f,keys("W"));const auto save=LabAccess::encodeSave(*s.g);Play t(wall(1.6f,3));check(LabAccess::decodeSave(*t.g,save),"saved half way up, it loads");t.run(1);check(t.p().grounded&&!t.inside,"on her feet, and not in the wall");}
 // A headset: the hand on the edge, and pull.
 {Play s(wall(1.4f,3));s.p().pos={12,11.6f};InputState in{};in.vrTracked=true;in.vrEye=1.5f;in.vrYaw=South;auto hand=[&](float z){for(int h=0;h<2;++h)s.g->setVrHand(h,{12+(h?-.2f:.2f),12.08f,z},{0,1,0},true);};
  hand(1.42f);s.tick(in);in.vrGrip={true,true};hand(1.42f);s.tick(in);hand(1.38f);s.tick(in);check(!s.g->vaulting(),"in a headset, taking hold of an edge is only taking hold");
  for(int i=0;i<30&&!s.g->vaulting();++i){hand(1.4f-.02f*i);s.tick(in);}check(s.g->vaulting(),"pulling down on it is not");
  float least=9;for(int i=0;i<120&&s.g->vaulting();++i){s.tick(in);least=std::min(least,s.p().eye);}check(std::fabs(s.p().z-1.4f)<.02f&&least>1.45f,"she goes up, and her head is never moved for her (eye "+v2(least)+" over her feet throughout)");}
 return check.ok;
}
bool film(){
 auto r=std::make_unique<SoftwareRenderer>(960,540);
 auto strip=[&](const char* name,Room m,const char* how,float at,float every,int count,auto prepare){Play s(m);prepare(s);LabAccess::resetRenderer(*r);const int w=480,h=270,columns=4;Image out(w*columns,h*((count+columns-1)/columns),0x101010);
  s.until(4,keys(how),[&]{return s.p().pos.y>at;});s.time=0;int taken=0;const std::string jump=std::string(how)+"J";
  for(int f=0;taken<count&&f<600;++f){s.tick(keys(s.time<.05f?jump.c_str():how));if(s.time>=every*float(taken)){r->render(*s.g);const auto i=scaled(Image::of(r->pixels(),r->width(),r->height()),w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(taken%columns*w+x,taken/columns*h+y)=i.pixels[size_t(y)*w+x];++taken;}}
  savePng(std::string("vault-")+name+".png",out);};
 auto none=[](Play&){};
 strip("over",wall(1.f,.3f),"W",11.1f,.08f,12,none);
 strip("up",wall(2.f,3),"W",11.3f,.12f,12,none);
 {auto m=wall(1.f,.3f);m->structures.push_back({6,12,18,12.3f,2.1f,4,false,42});strip("window",m,"W",11.3f,.08f,8,none);}
 strip("crate",room(),"WR",10.9f,.07f,12,[](Play& s){prop(s,{12,12.4f},model::wooden_crate,.8f,.8f,.8f);LabAccess::equip(*s.g,WeaponId::Handgun);s.run(.8f);});
 return true;}
const bool vaultTube=add({.name="vault",.summary="over and up: heights, a window, a duct, a rail, a crate, caught in the air, a headset (vault.txt)",.needsGpu=false,.standalone=vaults});
const bool vaultFilmTube=add({.name="vault-film",.summary="going over and up as she sees it (vault-*.png)",.needsGpu=true,.standalone=film});
}
}
