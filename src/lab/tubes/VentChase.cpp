// The way out of Engineering, crawled with the player's own keys: in at the hanging grille (203), down the ducts (204) and out in
// the passage (202), with the thing behind. Once by somebody who keeps moving, once by somebody who stops to look, once with the
// game saved and loaded in the middle. A chase that can't be lost is a cutscene and one that can't be won is a bug.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "renderer/Handholds.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace retro::lab { namespace {
constexpr float Dt=1/60.f;
struct Told {bool out=false,died=false,stuck=false;float seconds=0,chased=0,least=99,health=0;int hits=0,sounds=0;std::string where,trace;};
const Enemy* hunter(Game& g){for(const auto& e:LabAccess::enemies(g))if(e.traits&&e.traits->name=="vent_hunter")return &e;return nullptr;}
int st(Game& g,const char* name){return LabAccess::scriptState(g,stateId(name));}
struct Crawler {
 Game& g;Told t;float still=0;Vec2 last{};size_t mark=0;
 explicit Crawler(Game& game):g(game){}
 void begin(){LabAccess::loadLevel(g,203);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);p.pos={11.25f,3.4f};p.z=-15;p.angle=-kPi*.5f;p.pitch=0;g.setState(stateId("eng_power_restored"),1);g.setState(stateId("eng_blast_jam"),1);for(int i=0;i<90;++i)g.update({},1/30.f);   // the grille is bolted on until the door jams
 }
 float along(float* off=nullptr){const auto& all=LabAccess::world(g).chases();if(g.level()!=204||all.empty())return -1;auto& p=LabAccess::player(g);return all[0].nearest({p.pos.x,p.pos.y,p.z},off);}
 // Where to go next, as anybody would who can see the duct they are in.
 Vec2 next(bool& duck){
  auto& p=LabAccess::player(g);duck=true;
  if(g.level()==203)return p.pos.y>2.f?Vec2{11.25f,1.6f}:Vec2{11.25f,-2};
  if(g.level()==204){const auto& all=LabAccess::world(g).chases();if(all.empty())return p.pos;float off=0;const float at=all[0].nearest({p.pos.x,p.pos.y,p.z},&off);
   if(mark||p.z<-17.4f||at>all[0].length()-.05f){mark=std::max<size_t>(mark,p.z<-17.4f?1:0);duck=p.z>-17.6f;static const Vec2 way[]={{16.45f,6.6f},{16.45f,5.2f},{19.f,3.2f},{22.f,3.1f},{22.f,9.9f},{22.1f,11.45f},{26.f,11.45f}};
    while(mark+1<std::size(way)&&length(way[mark]-p.pos)<.6f)++mark;return way[mark];}
   const Point3 a=all[0].at(std::min(all[0].length(),at+.75f));return {a.x,a.y};}
  duck=false;return p.pos.x<9.4f?Vec2{10.8f,11.45f}:Vec2{12,11.6f};}
 bool step(bool move=true){
  auto& p=LabAccess::player(g);bool duck=true;const Vec2 to=next(duck)-p.pos;const float turn=std::remainder(std::atan2(to.y,to.x)-p.angle,kTwoPi);
  p.angle+=std::clamp(turn,-4.2f*Dt,4.2f*Dt);InputState in;in.crouch=duck;in.forward=move&&std::fabs(turn)<.7f;in.sprint=!duck;const float before=p.health;
  g.update(in,Dt);t.seconds+=Dt;t.hits+=p.health<before-8;t.health=p.health;t.sounds+=int(g.sounds().size());
  if(const auto* e=hunter(g);e&&e->chase>=0){t.chased+=Dt;float off=9;if(const float at=along(&off);at>=0&&off<.8f)t.least=std::min(t.least,at-e->along);}
  still=length(p.pos-last)<.004f&&move?still+Dt:0;last=p.pos;t.stuck=still>2.5f;t.died=!(p.health>0)||g.dead();t.out=g.level()==202&&p.pos.x>10.3f;
  return !t.out&&!t.died&&!t.stuck&&t.seconds<150;}
 void line(){auto& p=LabAccess::player(g);const auto* e=hunter(g);char b[200];std::snprintf(b,sizeof b,"  %5.1f s map %d  %.2f %.2f %.2f  hp %.0f  on the line %.1f  it %.1f (%d)\n",t.seconds,g.level(),p.pos.x,p.pos.y,p.z,p.health,along(),e?e->along:-1.f,e?e->chase:-9);t.trace+=b;t.where=b;}
};
bool crawl(){
 std::ofstream o("vent-chase.txt");bool all=true;auto check=[&](const char* what,bool ok,const std::string& d=""){all&=ok;o<<(ok?"  PASS ":"  FAIL ")<<what<<(d.empty()?"":"  ("+d+")")<<"\n";o.flush();};
 auto num=[](float v){char b[32];std::snprintf(b,sizeof b,"%.1f",v);return std::string(b);};
 std::string save;Told fast,again;
 {Game g;Crawler c(g);c.begin();float said=0;bool kept=false;while(c.step()){if(c.t.seconds>=said){c.line();said+=1.5f;}
   if(!kept&&c.t.chased>4){kept=true;save=LabAccess::encodeSave(g);}}
  c.line();fast=c.t;o<<fast.trace;check("somebody who keeps moving gets out",fast.out,fast.stuck?"stuck at"+fast.where:fast.died?"died at"+fast.where:num(fast.seconds)+" s, "+num(fast.chased)+" of them with it behind");
  check("it is close behind the whole way",fast.least<4.5f&&fast.least>.7f,"nearest "+num(fast.least)+" m");check("being quick is enough",fast.hits<=1,std::to_string(fast.hits)+" hits");
  check("the fan ends it",st(g,"eng_vent_over")==1||(c.t.out&&[&]{for(int i=0;i<900;++i)g.update({},Dt);return st(g,"eng_vent_over")==1;}()));}
 {Game g;Crawler c(g);c.begin();while(c.step());again=c.t;check("the same crawl twice is the same crawl",std::fabs(again.seconds-fast.seconds)<.02f&&std::fabs(again.least-fast.least)<.02f&&again.hits==fast.hits);}
 {Game g;Crawler c(g);c.begin();while(c.step(c.t.chased<6));check("stop to look at it and it has you",c.t.died,num(c.t.seconds)+" s, "+std::to_string(c.t.hits)+" hits");}
 {Game g;const bool ok=!save.empty()&&LabAccess::decodeSave(g,save);LabAccess::playerCamera(g);g.update({},Dt);const auto* e=hunter(g);Crawler c(g);const float gap=e?c.along()-e->along:0;const bool on=e&&e->chase>=0;
  if(e){Enemy seen=*e;seen.chase=-1;seen.along=seen.gait=0;seen.moving=false;LabAccess::chaseSeen(g,seen);check("a guest sees it on all fours in the same place",on&&seen.chase==e->chase&&seen.moving&&std::fabs(seen.along-e->along)<.08f,num(std::fabs(seen.along-e->along)*100)+" cm out");}
  while(c.step());
  check("saved and loaded halfway down, it is still behind you and you still get out",ok&&on&&gap>1&&c.t.out,"gap "+num(gap)+" m, "+(c.t.out?"out":c.t.where));}
 o<<(all?"PASS":"FAIL")<<"\n";return all;
}
// The same crawl as pictures: ahead every second and a half, and over the shoulder while it is there.
bool look(){
 constexpr int W=960,H=540;auto r=std::make_unique<SoftwareRenderer>(W,H);std::ofstream o("vent-look.txt");if(!r->enableHardware()){o<<"FAIL no card\n";return false;}
 Game g;Crawler c(g);c.begin();float next=.4f;int n=0,frame=0;auto& p=LabAccess::player(g);
 // What a frame costs with it behind you and without it (its own shadows are drawn every frame).
 double cost[2]={0,0};int drawn[2]={0,0};
 while(c.step()){
  ++frame;if(c.t.seconds>next-.35f){const auto t0=std::chrono::steady_clock::now();r->render(g);if(g.level()==204&&c.t.seconds>next-.2f){const auto* e=hunter(g);const int w=e&&e->chase>=0;cost[w]+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();++drawn[w];}}
  if(c.t.seconds<next)continue;next+=1.4f;char b[40];std::snprintf(b,sizeof b,"vent-%02d-a.png",n);savePng(b,Image::of(r->pixels(),W,H));c.line();
  if(const auto* e=hunter(g);e&&e->chase>=0&&g.level()==204){const float was=p.angle,tilt=p.pitch;const Vec2 to=e->pos-p.pos;p.angle=std::atan2(to.y,to.x);p.pitch=0;for(int k=0;k<6;++k)r->render(g);std::snprintf(b,sizeof b,"vent-%02d-b.png",n);savePng(b,Image::of(r->pixels(),W,H));p.angle=was;p.pitch=tilt;for(int k=0;k<3;++k)r->render(g);}
  ++n;}
 for(int w=0;w<2;++w)if(drawn[w])o<<(w?"hunted ":"alone ")<<cost[w]/drawn[w]<<" ms a frame over "<<drawn[w]<<"\n";
 o<<c.t.trace<<"PASS "<<n<<"\n";return true;
}
// Any view you like, without crawling there: RM_LAB_SPOTS names a file of lines `name level x y z yaw pitch [state=value]... [hunter=metres]`.
bool spots(){
 constexpr int W=960,H=540;const char* path=std::getenv("RM_LAB_SPOTS");std::ofstream o("vent-spots.txt");std::ifstream in(path?path:"");if(!in){o<<"PASS nothing asked for (RM_LAB_SPOTS)\n";return true;}
 auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware()){o<<"FAIL no card\n";return false;}r->setEnvironmentInspection(true);
 std::string text;int n=0;std::unique_ptr<Game> kept;while(std::getline(in,text)){std::istringstream s(text);std::string name,word;int level=0;float x=0,y=0,z=0,yaw=0,pitch=0;if(!(s>>name>>level>>x>>y>>z>>yaw>>pitch))continue;
  // One game for as long as the lines stay on one map: what an earlier line set stays set.
  const bool follow=kept&&name[0]=='+';if(follow&&kept->level()!=level)LabAccess::loadLevel(*kept,level);   // a name with a + in front walks there from the line above
  const bool fresh=!kept||kept->level()!=level;if(fresh){kept=std::make_unique<Game>();kept->setDeveloperMode(true);LabAccess::setGod(*kept,true);LabAccess::loadLevel(*kept,level);}Game& g=*kept;float at=-1,run=.1f;
  while(s>>word){const auto e=word.find('=');const float v=std::stof(word.substr(e+1));const auto k=word.substr(0,e);if(k=="hunter")at=v;else if(k=="play")r->setEnvironmentInspection(v==0);else if(k=="run")run=v;else if(k=="view")SoftwareRenderer::setDetailLayer(int(v));else g.setState(stateId(k),int(v));}
  // (z is where the eye is, not the feet. Half a day of looking at the outside of a duct went into this comment.)
  auto aim=[&]{LabAccess::setCamera(g,{x,y},z-LabAccess::player(g).eye,yaw*kPi/180,pitch*kPi/180*140);};aim();LabAccess::streaming(g);
  for(float t=0;t<run;t+=Dt)g.update({},Dt);
  aim();
  if(at>=0)for(auto& e:LabAccess::enemies(g))if(e.chase>=0){e.along=at-.02f;g.update({},Dt);}
  if(fresh)LabAccess::resetRenderer(*r);for(int k=0;k<(fresh?14:8);++k)r->render(g);const auto t0=std::chrono::steady_clock::now();for(int k=0;k<5;++k)r->render(g);
  const float ms=std::chrono::duration<float,std::milli>(std::chrono::steady_clock::now()-t0).count()/5;savePng("spot-"+name+".png",Image::of(r->pixels(),W,H));o<<name<<" "<<ms<<" ms a frame";for(const auto& e:LabAccess::enemies(g))if(e.chase!=-1)o<<", hunter "<<e.chase<<" at "<<e.pos.x<<','<<e.pos.y<<','<<e.z<<" ("<<e.along<<" m)";o<<"\n";o.flush();++n;}
 o<<"PASS "<<n<<"\n";return true;
}
// The whole thing as a film with the game's own sound: RM_LAB_FILM names the folder. The door jams, then one crawl to the end.
// The looks over the shoulder are the camera's; the hands on the keys are vent-chase's, and it was never slowed down for a good shot.
bool film(){
 constexpr int W=1920,H=1080;const char* dir=std::getenv("RM_LAB_FILM");std::ofstream o("vent-film.txt");if(!dir||!*dir){o<<"PASS nothing asked for (RM_LAB_FILM)\n";return true;}
 auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware()){o<<"FAIL no card\n";return false;}
 const std::string to=dir;FILE* out=_popen(("ffmpeg -v error -y -f rawvideo -pix_fmt bgr0 -s 1920x1080 -r 60 -i - -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p \""+to+"/picture.mp4\"").c_str(),"wb");
 if(!out){o<<"FAIL no ffmpeg\n";return false;}
 std::vector<int16_t> sound;int frames=0;
 double cost[3]{};auto shot=[&](Game& g,AudioEngine& a){auto t=std::chrono::steady_clock::now();auto lap=[&](int i){const auto n=std::chrono::steady_clock::now();cost[i]+=std::chrono::duration<double,std::milli>(n-t).count();t=n;};
  r->render(g);lap(0);std::fwrite(r->pixels(),4,size_t(W)*H,out);lap(1);a.update(g);LabAccess::mix(a,sound,735);lap(2);if(++frames%300==0){o<<frames<<": draw "<<cost[0]/300<<", film "<<cost[1]/300<<", sound "<<cost[2]/300<<" ms\n";o.flush();cost[0]=cost[1]=cost[2]=0;}};
 auto ease=[](float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);};
 {Game g;AudioEngine a(false);LabAccess::loadLevel(g,189);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);p.pos={12,9};p.z=-15;p.angle=-kPi*.5f;p.pitch=0;g.setState(stateId("eng_power_restored"),1);LabAccess::streaming(g);
  for(int i=0;i<30;++i)g.update({},Dt);LabAccess::resetRenderer(*r);for(int i=0;i<14;++i)r->render(g);
  for(int i=0;i<60*11;++i){const float t=i*Dt;if(i==60)g.setState(stateId("eng_blast_lift"),1);InputState in;in.forward=t>1.6f&&p.pos.y>3.4f;in.crouch=t>3.6f;p.pitch=-kPi/180*140*7*ease((t-3.4f)/1.2f);g.update(in,Dt);shot(g,a);}
  o<<"door "<<frames<<" frames, "<<p.pos.x<<" "<<p.pos.y<<" jam "<<st(g,"eng_blast_jam")<<"\n";}
 {Game g;AudioEngine a(false);Crawler c(g);c.begin();auto& p=LabAccess::player(g);LabAccess::streaming(g);LabAccess::resetRenderer(*r);for(int i=0;i<14;++i)r->render(g);
  float look=-1,rest=3,linger=0,face=0;bool lingered=false,more=true;int after=0;
  while(after<150){
   if(more){const bool wait=linger>0;more=c.step(!wait);if(wait)linger-=Dt;}else{g.update({},Dt);++after;}
   const auto* e=hunter(g);const Vec2 d=e?e->pos-p.pos:Vec2{};bool there=e&&e->chase>=0&&g.level()==204;
   // Only down a straight: the line's own middle has to be the middle of the two of us, or it is round a corner.
   if(const float at=c.along();there&&at>=0){const Point3 m=LabAccess::world(g).chases()[0].at((at+e->along)*.5f);there=length(Vec2{m.x,m.y}-(p.pos+e->pos)*.5f)<.4f;}
   if(!lingered&&c.mark>=2){lingered=true;linger=3.4f;look=0;rest=99;}
   rest-=Dt;if(look<0&&rest<0&&there&&!c.mark&&length(d)<11){look=0;rest=5;o<<"look at "<<c.t.seconds<<"\n";}
   const float hold=lingered?3.f:1.5f,was=p.angle;
   if(look>=0){if(e)face=std::atan2(d.y,d.x);const float w=ease(look/.4f)*(1-ease((look-.4f-hold)/.4f));float turn=std::remainder(face-was,kTwoPi);if(turn<0)turn+=kTwoPi;p.angle=was+turn*w;look+=Dt;if(look>hold+.8f)look=-1;}
   shot(g,a);p.angle=was;}
  o<<c.t.seconds<<" s, out "<<c.t.out<<", hits "<<c.t.hits<<"\n";}
 const bool closed=_pclose(out)==0;
 std::ofstream w(to+"/sound.pcm",std::ios::binary);w.write(reinterpret_cast<const char*>(sound.data()),std::streamsize(sound.size()*2));
 o<<(closed&&w?"PASS ":"FAIL ")<<frames<<" frames\n";return closed&&bool(w);
}
const bool c=add({.name="vent-spots",.summary="Pictures from the cameras in RM_LAB_SPOTS",.needsGpu=true,.standalone=[]{return spots();}});
const bool f=add({.name="vent-film",.summary="The chase filmed with its sound, into RM_LAB_FILM",.needsGpu=true,.standalone=[]{return film();}});
const bool a=add({.name="vent-chase",.summary="The duct out of Engineering: it can be got through, it kills you if you stop, it repeats and it saves",.standalone=[]{return crawl();}});
const bool b=add({.name="vent-look",.summary="Pictures of the crawl, ahead and behind, for a person to judge",.needsGpu=true,.standalone=[]{return look();}});
}}
