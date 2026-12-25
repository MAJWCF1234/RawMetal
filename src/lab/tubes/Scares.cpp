// Every scare in Engineering, walked into. Each must start by itself when somebody is standing where it wants them, make a
// noise, put back whatever it switched, and not come round a second time.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include <fstream>
#include <cmath>
#include <memory>

namespace retro::lab { namespace {
struct Beat {int level;const char* name;Vec2 lo,hi;Vec2 look;float shot;const char* flips;};
// where it wants you, where to look, when to take the picture, and what it switches on and off again
const Beat beats[]={
 {183,"outside",{1,1},{23,23},{12,1},2,nullptr},{184,"steps",{4,9.5f},{14,14.5f},{12,20},2,nullptr},{185,"hoist",{1,1},{9,9},{2.55f,3},2,"eng_scare_eye"},
 {186,"fans",{4,6.8f},{20,14.5f},{12,3},3,nullptr},{188,"line",{2,9.4f},{10,15.7f},{12,12},2,nullptr},{190,"voice",{9.6f,9},{14.4f,15},{12,4},13.5f,"eng_lamps_out1"},
 {191,"locker",{14,2},{23,11},{18,6},2,nullptr},{193,"thump",{1,9},{23,23},{12,3},2,nullptr},{194,"shelf",{6,9.8f},{18,13.9f},{22.5f,17},2,nullptr},
 {195,"square",{4,8.5f},{16,19},{10.5f,15.8f},3,"eng_square_lit"},{196,"wade",{3,5},{21,19},{12,12},2,nullptr},{197,"hooks",{4,9},{20,15},{12,8},3,nullptr},
 {198,"crying",{6,6},{20,17},{22.6f,17.5f},2,nullptr}};
bool run(){
 std::ofstream o("scares.txt");int bad=0;auto r=std::make_unique<SoftwareRenderer>(800,450);const bool card=r->enableHardware();
 for(const auto& b:beats){
  Game g;g.setDeveloperMode(true);LabAccess::setGod(g,true);LabAccess::loadLevel(g,b.level);LabAccess::playerCamera(g);
  const StateId go=stateId(std::string("eng_scare_")+b.name);const Vec2 mid=(b.lo+b.hi)*.5f;auto& p=LabAccess::player(g);
  const float floor=p.z;Vec2 at{-1,-1};float best=1e9f;
  for(float y=b.lo.y+.3f;y<b.hi.y-.2f;y+=.4f)for(float x=b.lo.x+.3f;x<b.hi.x-.2f;x+=.4f){const Vec2 q{x,y};const float d=length(q-mid);if(d<best&&std::fabs(LabAccess::groundHeight(g,q,floor+.3f)-floor)<.2f&&LabAccess::hullFits(g,q,floor,1.72f)){best=d;at=q;}}
  if(at.x<0){o<<"FAIL "<<b.level<<' '<<b.name<<": nowhere to stand in it\n";++bad;continue;}
  p.pos=at;p.angle=std::atan2(b.look.y-at.y,b.look.x-at.x);p.pitch=0;
  const bool before=LabAccess::scriptState(g,go)!=0;if(b.level==183)g.setState(stateId("eng_keycard"),1);
  int noises=0,after=0;float began=-1,on=-1,off=-1,last=-1;bool pictured=false;
  for(float t=0;t<40;t+=.05f){
   p.pos=at;g.update({},.05f);const int heard=int(LabAccess::sounds(g).size());LabAccess::sounds(g).clear();
   if(began<0&&LabAccess::scriptState(g,go))began=t;
   if(began>=0){if(t<began+26)noises+=heard;else after+=LabAccess::scriptState(g,go)==0;last=t;}
   if(b.flips){const bool lit=LabAccess::scriptState(g,stateId(b.flips))!=0;if(lit&&on<0)on=t;if(on>=0&&!lit)off=t;if(lit)off=-1;}
   if(card&&!pictured&&began>=0&&t>=began+b.shot){pictured=true;LabAccess::resetRenderer(*r);for(int i=0;i<10;++i)r->render(g);savePng("scare-"+std::to_string(b.level)+".png",Image::of(r->pixels(),800,450));}}
  const bool ok=!before&&began>=0&&noises>1&&!after&&(!b.flips||(on>=0&&off>on));bad+=!ok;
  o<<(ok?"PASS ":"FAIL ")<<b.level<<' '<<b.name<<": from "<<at.x<<','<<at.y<<(before?", already done on arrival":"")<<", began at "<<began<<" s, "<<noises<<" sounds";
  if(b.flips)o<<", "<<b.flips<<" on at "<<on<<" and off for good at "<<off;o<<'\n';o.flush();}
 o<<(bad?"FAIL ":"PASS ")<<(13-bad)<<" of 13 scares\n";return !bad;
}
const bool registered=add({.name="ch2-scares",.summary="Every scare in Engineering, walked into: it starts, it sounds, it puts things back",.needsGpu=true,.standalone=[]{return run();}});
}}
