// A living man keeping his feet (game/Balance.cpp): shoved, shot, tripped, thrown at a wall.
//
// balance: the numbers. Small shove, no step; bigger, some steps; too big, the floor. A wall saves him, a crate behind his
// heels does the opposite. The same twice, and alike at 60 and 144 frames a second.
// get-up: over he goes, and up again: how long, which way up, from where he lay, and everything that ought to stop him.
// get-up-film: the same (getup-*.png).
// balance-film: the same as strips, for eyes (balance-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/Balance.h"
#include "game/EngineRegressionScene.h"
#include "world/ModelIds.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
// The middle of a frame: the health bar is not what is being judged.
Image middle(const Image& i){const int w=i.width*13/20,h=i.height*13/20,x0=(i.width-w)/2,y0=(i.height-h)*3/5;Image o(w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)o.at(x,y)=i.pixels[size_t(y0+y)*size_t(i.width)+size_t(x0+x)];return o;}
float riseTold=-1;Vec2 shelf{};   // ACTOR_RISE for the next Ring's men, and a shelf over a spot they might fall under
struct Ring {
 std::unique_ptr<Game> g;SoftwareRenderer& r;float dt;bool film,plain=false;int frame=0,every=6;std::vector<Image> strip;Vec2 lookAt{12,12},from{2.6f,-1.6f};
 // What was seen of man 0.
 float lean=0,leanNow=0,reach=0,walked=0;Vec2 began{-1,-1};float step=0,spread=0,hands=0,low=9,high=0;int steps=0;bool fell=false;float fellAt=-1;std::array<bool,2> up{false,false};
 Ring(SoftwareRenderer& renderer,std::vector<Vec2> men,float hz=60,bool pictures=false,bool armed=false,float wallY=-1):r(renderer),dt(1/hz),film(pictures){
  auto m=regression::room();m->definition.playerStart={3,3};if(film)for(Vec2 at:{Vec2{10,9},Vec2{15,11},Vec2{11,15}})m->lights.push_back({at,3.1f,WorldLightMount::Ceiling,0,1.3f,11});if(wallY>0)m->structures.push_back({6,wallY,18,wallY+.3f,0,4});
  for(size_t i=0;i<men.size();++i){auto a=regression::guard(men[i],men[i]);a.visual=ActorVisual(int(ActorVisual::Cleanup)+int(i)%3);a.scale=1.75f;a.ai.armed=armed;a.ai.riseSeconds=riseTold;a.damageState=stateId("bal_damage_"+std::to_string(i));a.deadState=stateId("bal_dead_"+std::to_string(i));m->actorTracks.push_back(a);}
  if(shelf.x>0)m->structures.push_back({shelf.x-1.6f,shelf.y-1.6f,shelf.x+1.6f,shelf.y+1.6f,.95f,1.05f});
  LabAccess::resetRenderer(r);g=std::make_unique<Game>(regression::campaign(m));LabAccess::player(*g).pos={3,3};LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::clutter(*g).clear();every=int(std::lround(hz/10));}
 void tick(){
  LabAccess::player(*g).pos={3,3};g->update({},dt);if(plain)LabAccess::steady(*g);const auto& n=g->npcActors()[0];if(began.x<0)began=n.pose.position;walked=length(n.pose.position-began);
  if(const auto* b=g->npcBalance(0)){leanNow=length(b->lean);lean=std::max(lean,length(b->lean));for(int k=0;k<2;++k)if(b->handHold[size_t(k)]>.3f)reach=std::max(reach,length(Vec2{b->hand[size_t(k)].x,b->hand[size_t(k)].y}-n.pose.position));spread=std::max(spread,length(Vec2{b->foot[0].x-b->foot[1].x,b->foot[0].y-b->foot[1].y}));hands=std::max({hands,b->handHold[0],b->handHold[1]});
   for(int k=0;k<2;++k){const bool air=b->foot[size_t(k)].z>n.pose.z+.012f&&b->footHold[size_t(k)]>.3f;if(air&&!up[size_t(k)])++steps;up[size_t(k)]=air;}}
  if(g->npcIncapacitated(0)&&!fell){fell=true;fellAt=float(frame)*dt;}
  if(fell)if(auto* c=LabAccess::humanCorpse(r,*g,0)){low=9;high=-9;for(const auto& f:c->carcass.triangles())for(const auto& v:f.v){low=std::min(low,v.p.z);high=std::max(high,v.p.z);}}
  if(film&&frame%every==0){auto& cam=LabAccess::player(*g);const Player was=cam;const Vec2 at=lookAt+from;const float eye=1.35f;
   LabAccess::setCamera(*g,at,eye-cam.eye,std::atan2(lookAt.y-at.y,lookAt.x-at.x),-std::atan2(eye-.85f,length(from))*140.f);r.render(*g);strip.push_back(scaled(middle(Image::of(r.pixels(),r.width(),r.height())),320,180));cam=was;}
  ++frame;}
 void run(float s){for(int i=0,n=int(std::lround(s/dt));i<n;++i)tick();}
 void shove(Vec2 v,size_t i=0){LabAccess::upset(*g,i,{},v,0);}
 void save(const std::string& name,int columns=6){if(strip.empty())return;const int w=320,h=180,rows=int((strip.size()+size_t(columns)-1)/size_t(columns));Image out(w*columns,h*rows,0x101010);
  for(size_t i=0;i<strip.size();++i){const int x0=int(i%size_t(columns))*w,y0=int(i/size_t(columns))*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=strip[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,n2(double(i)*every*dt,1)+" S",0xffff60);}
  savePng("balance-"+name+".png",out);}
};
Clutter crateAt(Vec2 at,float kg,float scale){Clutter c;c.kind=7;c.model=model::wooden_crate;c.dims=Game::propTraits(c.model).size;for(auto& d:c.dims)d*=scale;c.pos=c.home=at;c.sleeping=true;auto t=std::make_shared<EntityTraits>();t->mass=kg;t->health=-1;t->breakable=0;c.traits=t;return c;}
// Shin high and wide enough that a step to the side does not miss it.
Clutter lowBox(Vec2 at){auto c=crateAt(at,40,.5f);c.dims={.9f,.35f,.3f};return c;}
bool numbers(){
 std::ofstream o("balance.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 auto storage=std::make_unique<SoftwareRenderer>(160,90);auto& r=*storage;
 // 1. Harder and harder: how many steps it costs him, and where it stops being steps.
 {o<<"SHOVED FORWARD AND BACK (m/s: steps, furthest lean, on the floor)\n";int before=0;bool rising=true,little=false,some=false;float falls=99,backFalls=99;
  for(int way:{1,-1})for(float v:{.15f,.3f,.5f,.8f,1.1f,1.4f,1.7f,2.f,2.4f}){Ring s(r,{{12,12}});s.run(.3f);s.shove({0,v*float(way)});s.run(4);o<<"  "<<n2(v*float(way))<<": "<<s.steps<<", "<<n2(s.lean)<<(s.fell?", down after "+n2(s.fellAt-.3f)+" s":std::string{})<<(s.g->npcBalance(0)?", still at it":"")<<"\n";
    if(way>0){if(!s.fell)rising&=s.steps+1>=before;before=s.steps;if(v<.2f)little=s.steps==0&&!s.fell&&s.lean>.01f;if(v==.8f)some=s.steps>=1&&!s.fell;}if(s.fell){auto& f=way>0?falls:backFalls;f=std::min(f,v);}}
  check(little,"a nudge sways him and costs no step");check(some,"a shove at 0.8 m/s costs him a step or more, and he keeps his feet");check(rising,"the harder the shove the more steps");check(falls>1.2f&&backFalls>1.2f,"he does not go over for less than 1.4 m/s ("+n2(falls)+", back "+n2(backFalls)+")");}
 // 2. Down: from standing, into the ragdoll, and he stays the living, knocked-out man he always was.
 {Ring s(r,{{12,12}});s.run(.3f);balance::floor(*s.g,0,{0,1.6f});s.tick();const float first=s.high;float half=-1;for(int i=0;i<240;++i){s.tick();if(half<0&&s.high<.8f)half=float(i)*s.dt;}
  o<<"DOWN: "<<n2(first)<<" m tall on the first frame, under 0.8 m after "<<n2(half)<<" s, "<<n2(s.high)<<" m at the end\n";check(first>1.45f,"he falls from standing, not from flat");check(half>.25f&&half<1.6f&&s.high<.6f,"and goes down like a man, in under 1.6 s");check(s.g->npcIncapacitated(0)&&!s.g->npcDeath(0).dead,"knocked out, not dead");
  const auto* c=LabAccess::humanCorpse(r,*s.g,0);const Point3 was=c?c->carcass.centre():Point3{};LabAccess::killNpc(*s.g,0,{12,9});s.run(1);c=LabAccess::humanCorpse(r,*s.g,0);const Point3 is=c?c->carcass.centre():Point3{99,0,0};check(s.g->npcDeath(0).dead&&std::hypot(is.x-was.x,is.y-was.y,is.z-was.z)<.3f&&s.high<.7f,"finished off on the floor he stays there ("+n2(std::hypot(is.x-was.x,is.y-was.y,is.z-was.z))+" m)");}
 // 3. A wall to put his hands on; a crate behind his heels.
 {float v=1.7f;Ring open(r,{{12,12}});open.run(.3f);open.shove({0,v});open.run(3);Ring wall(r,{{12,12}},60,false,false,12.75f);wall.run(.3f);wall.shove({0,v});wall.run(3);
  o<<"AT "<<n2(v)<<" m/s: in the open "<<open.steps<<" steps"<<(open.fell?", down":"")<<"; with a wall 0.75 m off "<<wall.steps<<(wall.fell?", down":"")<<", hands on it "<<n2(wall.hands)<<"\n";check(!wall.fell&&wall.hands>.6f&&wall.steps<=open.steps+1,"a wall in reach takes his weight");
  Ring trip(r,{{12,12}});trip.g->update({},trip.dt);LabAccess::clutter(*trip.g)={lowBox({12,11.42f})};trip.run(.3f);trip.shove({0,-1.1f});trip.run(3);Ring clear(r,{{12,12}});clear.run(.3f);clear.shove({0,-1.1f});clear.run(3);
  o<<"TRIP: "<<trip.steps<<" steps, lean "<<n2(trip.lean)<<", ends "<<n2(trip.g->npcActors()[0].pose.position.y)<<"; crate at "<<n2(LabAccess::clutter(*trip.g)[0].pos.y)<<" half "<<n2(LabAccess::clutter(*trip.g)[0].dims[1]*.5f)<<" mass "<<n2(LabAccess::clutter(*trip.g)[0].mass())<<"\n";check(trip.fell&&!clear.fell,"a crate behind his heels puts him on the floor where bare floor would not");}
 // 4. Shot: his hand goes to it.
 {Ring s(r,{{12,12}});s.run(.3f);LabAccess::hurtNpc(*s.g,0,20,{12.2f,16});float best=9,when=-1;for(int i=0;i<90;++i){s.tick();if(const auto* b=s.g->npcBalance(0))for(int k=0;k<2;++k)if(b->handHold[size_t(k)]>.7f){const auto& p=s.g->npcActors()[0].pose;const auto h=b->hand[size_t(k)];const float d=std::hypot(h.x-p.position.x,h.y-p.position.y);if(d<best){best=d;when=float(i)*s.dt;}}}
  o<<"SHOT: a hand "<<n2(best)<<" m off his middle at "<<n2(when)<<" s\n";check(best<.3f&&!s.fell,"shot, he puts a hand to it and stays up");s.run(5);check(!s.g->npcBalance(0),"and is done with it inside 6.5 s");}
 // Shot, and off after whoever did it: the walk catches him, and his hands go with him.
 for(bool armed:{false,true}){Ring s(r,{{12,12}},60,false,armed);s.run(.5f);s.tick();LabAccess::hurtNpc(*s.g,0,25,{12.3f,16});s.run(2.3f);o<<"WALKING"<<(armed?", armed":"")<<": "<<n2(s.walked)<<" m on, leaning "<<n2(s.leanNow)<<" (at most "<<n2(s.lean)<<"), his hands never past "<<n2(s.reach)<<" m from him\n";check(s.walked>1&&s.reach<1.f&&s.leanNow<.12f&&!s.fell,"walking on with a hole in him, he comes back upright");}
 // 5. The same twice; 60 against 144.
 {auto once=[&](float hz){Ring s(r,{{12,12}},hz);s.run(.5f);s.shove({.5f,.9f});s.run(.7f);const auto* b=s.g->npcBalance(0);return std::pair{b?*b:balance::Pose{},s.steps};};const auto a=once(60),b=once(60),c=once(144);
  const bool same=a.first.lean.x==b.first.lean.x&&a.first.foot[0].x==b.first.foot[0].x&&a.first.hand[1].z==b.first.hand[1].z;check(same,"the same twice, to the bit");float off=0;for(int k=0;k<2;++k)off=std::max(off,std::hypot(a.first.foot[size_t(k)].x-c.first.foot[size_t(k)].x,a.first.foot[size_t(k)].y-c.first.foot[size_t(k)].y));check(off<.08f,"60 and 144 frames a second put his feet in the same places ("+n2(off*100,1)+" cm)");}
 // 6. Cost.
 {using Clock=std::chrono::steady_clock;std::vector<Vec2> men;for(int i=0;i<20;++i)men.push_back({4.f+3.f*float(i%6),7.f+3.f*float(i/6)});Ring s(r,men);s.run(.5f);auto cost=[&](bool on){double ms=0;for(int i=0;i<120;++i){if(on&&i%30==0)for(size_t m=0;m<men.size();++m)s.shove({.4f,.6f},m);const auto t=Clock::now();LabAccess::balanceStep(*s.g,1.f/60);ms+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();}return ms/120;};
  const double off=cost(false),on=cost(true);o<<"COST: 20 men steady "<<n2(off,4)<<" ms a frame, all reeling "<<n2(on,4)<<" ms\n";check(off<.002,"steady men cost nothing");}
 return ok;}
bool film(){
 auto storage=std::make_unique<SoftwareRenderer>(640,360);auto& r=*storage;if(!r.enableHardware())return false;r.setEnvironmentInspection(false);
 auto scene=[&](const char* name,float seconds,bool armed,float wall,auto&& go){Ring s(r,{{12,12}},60,true,armed,wall);s.film=false;s.run(.5f);s.film=true;s.frame=0;s.tick();go(s);s.run(seconds);s.save(name);};
 scene("shove",2.3f,false,-1,[](Ring& s){s.shove({0,1.1f});});
 scene("side",2.3f,true,-1,[](Ring& s){s.shove({1.1f,0});});
 scene("fall",2.3f,false,-1,[](Ring& s){s.shove({0,-1.1f});LabAccess::clutter(*s.g)={lowBox({12,11.42f})};});
 scene("wall",2.3f,false,12.8f,[](Ring& s){s.from={2.6f,-1.2f};s.shove({0,1.7f});});
 scene("shot",2.3f,false,-1,[](Ring& s){s.from={1.4f,2.4f};LabAccess::hurtNpc(*s.g,0,25,{12.3f,16});});
 scene("shot-plain",2.3f,false,-1,[](Ring& s){s.plain=true;s.from={1.4f,2.4f};LabAccess::hurtNpc(*s.g,0,25,{12.3f,16});});
 scene("shot-armed",2.3f,true,-1,[](Ring& s){s.from={1.4f,2.4f};LabAccess::hurtNpc(*s.g,0,25,{12.3f,16});});
 scene("shot-armed-plain",2.3f,true,-1,[](Ring& s){s.plain=true;s.from={1.4f,2.4f};LabAccess::hurtNpc(*s.g,0,25,{12.3f,16});});
 scene("crate",2.3f,false,-1,[](Ring& s){auto c=crateAt({12,14.2f},14,.55f);c.z=1.f;c.velocity={0,-6};c.vz=1.5f;c.sleeping=false;LabAccess::clutter(*s.g)={c};});
 return true;}
const bool balanceTube=add({.name="balance",.summary="a living man keeping his feet: shoved, shot, tripped, against a wall, over; 60 and 144 frames a second, cost",.standalone=numbers});
// Over, then up. Down for `lay` seconds, up for `rise`.
struct Rise {float lay=-1,rise=-1;bool down=false;Point3 lay0{},face{};Vec2 up{};};
Rise upAgain(Ring& s,Vec2 push,float limit=16){Rise o;s.run(.3f);balance::floor(*s.g,0,push);float t=0;bool rising=false;
 while(t<limit){s.tick();t+=s.dt;const auto& n=s.g->npcActors()[0];
  if(!rising&&s.g->npcRising(0)){rising=true;o.lay=t;o.down=LabAccess::actorField(*s.g,0,"rise_down")!=0;}
  if(!rising)if(auto* c=LabAccess::humanCorpse(s.r,*s.g,0)){o.lay0=c->carcass.centre();if(const auto* l=s.g->npcLying(0))o.face=l->front*(1/std::max(.001f,std::sqrt(l->front.x*l->front.x+l->front.y*l->front.y+l->front.z*l->front.z)));}
  if(rising&&!s.g->npcRising(0)&&o.rise<0){o.rise=t-o.lay;o.up=n.pose.position;return o;}}
 return o;}
bool getUps(){
 std::ofstream o("getup.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 auto storage=std::make_unique<SoftwareRenderer>(160,90);auto& r=*storage;
 // 1. Shoved about, every way: he lies, gets up from where he lay and goes to see who that was.
 {int faceDown=0,onBack=0,up=0,close=0,wary=0;float least=99,most=0;
  for(int k=0;k<8;++k){const float a=float(k)*.7854f;Ring s(r,{{12,12}});const auto x=upAgain(s,Vec2{std::cos(a),std::sin(a)}*(1.2f+.2f*float(k%4)));(x.down?faceDown:onBack)++;const float off=length(x.up-Vec2{x.lay0.x,x.lay0.y});
   o<<"  "<<k<<": lay "<<n2(x.lay)<<" s, "<<(x.down?"face down":"on his back")<<" (chest to "<<n2(x.face.x)<<" "<<n2(x.face.y)<<" "<<n2(x.face.z)<<"), up in "<<n2(x.rise)<<" s, "<<n2(off)<<" m from his middle\n";up+=x.rise>1.5f&&x.rise<6&&s.g->npcActors()[0].pose.clip!=4;close+=off<1.1f;least=std::min(least,x.lay);most=std::max(most,x.lay);wary+=s.g->guardState(0)==GuardState::Investigate;}
  check(up==8,"all eight get up again");check(close==8,"from where they lay, near enough");check(faceDown&&onBack,"some off their backs, some off their faces");check(least>2.5f&&most<9&&most-least>.3f,"after a few seconds, no two alike");check(wary==8,"and go looking for who did it");}
 // 2. The map's word: this long; not at all.
 {riseTold=1.5f;Ring s(r,{{12,12}});const auto x=upAgain(s,{0,1.4f});check(std::fabs(x.lay-1.5f)<.1f,"ACTOR_RISE 1.5 has him lie there a second and a half ("+n2(x.lay)+")");riseTold=0;Ring never(r,{{12,12}});const auto y=upAgain(never,{0,1.4f},12);check(y.lay<0&&never.g->npcIncapacitated(0),"ACTOR_RISE 0 leaves him down");riseTold=-1;}
 // 3. No room: he waits for it.
 {shelf={12,12};Ring s(r,{{12,12}});const auto x=upAgain(s,{0,.4f},12);shelf={};check(x.lay<0&&s.g->npcWinded(0),"under a shelf he stays put");}
 // 4. Killed half way up, he is dead, and a body.
 {Ring s(r,{{12,12}});s.run(.3f);balance::floor(*s.g,0,{0,1.4f});for(int i=0;i<900&&!s.g->npcRising(0);++i)s.tick();s.run(1.4f);const bool was=s.g->npcRising(0);LabAccess::killNpc(*s.g,0,{12,9});s.run(1.5f);const auto* c=LabAccess::humanCorpse(r,*s.g,0);
  check(was&&s.g->npcDeath(0).dead&&!s.g->npcRising(0)&&s.g->npcActors()[0].pose.clip==4&&c&&c->carcass.built(),"killed half way up he goes down for good");}
 // 5. A save while he lies there, and one while he is on his way up.
 for(bool half:{false,true}){Ring s(r,{{12,12}});s.run(.3f);balance::floor(*s.g,0,{0,1.4f});for(int i=0;i<900&&!s.g->npcRising(0);++i){s.tick();if(!half&&i>90)break;}if(half)s.run(1);
  Ring t(r,{{12,12}});const bool read=LabAccess::decodeSave(*t.g,LabAccess::encodeSave(*s.g));const int a=LabAccess::actorField(*s.g,0,half?"rise_ms":"winded_ms"),b=LabAccess::actorField(*t.g,0,half?"rise_ms":"winded_ms");t.run(half?5.f:14.f);
  check(read&&a>0&&a==b&&!t.g->npcIncapacitated(0)&&!t.g->npcRising(0),half?"saved half way up, he finishes it":"saved winded, he gets up after the load");}
 // 6. Knocked over twice: the second time from where he is, not from where he was.
 {Ring s(r,{{12,12}});upAgain(s,{0,1.6f});s.run(2.5f);const Vec2 at=s.g->npcActors()[0].pose.position;balance::floor(*s.g,0,{0,.6f});s.tick();const auto* c=LabAccess::humanCorpse(r,*s.g,0);const Point3 m=c?c->carcass.centre():Point3{};check(c&&length(Vec2{m.x,m.y}-at)<.6f&&m.z>.5f,"and he can be knocked over again, from where he is standing by then");}
 o<<(ok?"ok\n":"FAILED\n");return ok;}
bool getUpFilm(){auto r=std::make_unique<SoftwareRenderer>(800,450);
 auto scene=[&](const char* name,Vec2 push,bool armed,Vec2 from){riseTold=1.4f;Ring s(*r,{{12,12}},60,true,armed);riseTold=-1;s.from=from;s.film=false;s.run(.3f);balance::floor(*s.g,0,push);s.film=true;s.run(1.1f);s.strip.clear();s.every=6;s.lookAt=s.g->npcActors()[0].pose.position;
  s.frame=0;s.run(4.2f);s.save(name,6);};
 scene("getup-back",{0,-1.5f},false,{2.6f,-1.6f});scene("getup-front",{0,1.5f},false,{2.6f,-1.6f});scene("getup-armed",{1.f,.9f},true,{-2.4f,1.9f});return true;}
const bool getUpTube=add({.name="get-up",.summary="knocked over and up again: how long, which way up, no room, killed, saved, told (getup.txt)",.needsGpu=true,.standalone=getUps});
const bool getUpFilmTube=add({.name="get-up-film",.summary="getting up as strips for judging (balance-getup-*.png)",.needsGpu=true,.standalone=getUpFilm});
const bool balanceFilm=add({.name="balance-film",.summary="the balance scenes as strips for judging (balance-*.png)",.needsGpu=true,.standalone=film});
}
}
