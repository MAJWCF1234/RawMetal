// The Pointer (CreatureTraits::lightSight): it goes to light that moves and has no idea about anything else. The rules in
// an empty room first, then the two maps that were built around it and waited five weeks for it to turn up.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/EngineRegressionScene.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
namespace retro::lab { namespace {
using Mode=Enemy::StalkMode;
struct Room {
 Game g;
 Room(std::shared_ptr<AuthoredMapData> m,Vec2 dog,Vec2 man,float angle,bool torch):g(regression::campaign(m)){
  LabAccess::setGod(g,false);auto& p=LabAccess::player(g);p.pos=man;p.angle=angle;p.pitch=0;if(torch)LabAccess::engineeringTorch(g);
  LabAccess::spawnCreature(g,{CreatureKind::Pointer,dog,0});it().heading=std::atan2(man.y-dog.y,man.x-dog.x);
 }
 Enemy& it(){return LabAccess::enemies(g)[0];}
 Vec2 man(){return LabAccess::player(g).pos;}
 void run(float seconds,const std::function<void(float)>& each={}){for(float t=0;t<seconds;t+=1/60.f){if(each)each(t);g.update({},1/60.f);}}
};
// Where it was every so often, and what it thought it was doing. A failed check without this is a guess.
std::string track(const Enemy& e){char t[96];std::snprintf(t,sizeof t," (%.1f,%.1f s%d m%d a%.0f>%.1f,%.1f)",e.pos.x,e.pos.y,int(e.state),int(e.stalkMode),e.awareness,e.lastKnown.x,e.lastKnown.y);return t;}
std::string at(Vec2 p){char t[48];std::snprintf(t,sizeof t,"%.1f,%.1f",p.x,p.y);return t;}
WorldLight lamp(Vec2 p,StateId on,bool lure){WorldLight l;l.position=p;l.z=1.6f;l.mount=WorldLightMount::Bare;l.range=5;l.intensity=1;l.enabledState=on;l.lure=lure?1.f:0.f;return l;}
const bool rules=add({
 .name="pointer-rules",.summary="the Pointer goes to light that moves, and to nothing else it could be expected to notice",
 .fixtures={"pointer-rules"},
 .step=[](Scene&,float){},
 .metrics=[](Scene&,Report& r){
  {Room s(regression::room(),{14,12},{8,12},0,true);s.run(5);
   r.check("a torch held still on it means nothing to it",s.it().awareness==0&&length(s.it().pos-Vec2{14,12})<.1f,at(s.it().pos));}
  {Room s(regression::room(),{14,12},{8,12},0,true);s.run(1);bool roar=false,rush=false,grab=false;float roarAt=9,rushAt=0;const float hp=s.g.player().health;
   s.run(7,[&](float t){if(s.g.player().health>0)LabAccess::player(s.g).angle=.25f*std::sin(t*7);const auto& e=s.it();if(e.stalkMode==Mode::Watch&&e.stalkTimer>0&&!roar){roar=true;roarAt=t;}if(e.stalkMode==Mode::Rush&&!rush){rush=true;rushAt=t;}grab|=e.stalkMode==Mode::Grab;});
   r.check("a torch waved over it: it roars, comes, and takes hold",roar&&rush&&grab&&rushAt-roarAt>1.f&&s.g.player().health<hp,"roar "+std::to_string(roarAt)+" s, lunge "+std::to_string(rushAt)+" s, health "+std::to_string(s.g.player().health));}
  {Room s(regression::room(),{15,12},{6,12},0,true);s.run(1);s.run(.5f,[&](float t){LabAccess::player(s.g).angle=.06f*std::sin(t*9);});   // never quite off it
   const bool heard=s.it().awareness>0;s.g.setState(stateId("flashlight_on"),0);LabAccess::player(s.g).pos={6,20};std::string went=track(s.it());for(int i=0;i<9;++i){s.run(1);went+=track(s.it());}
   r.check("put the light out and go: it comes to where the light was, not to you",heard&&length(s.it().pos-Vec2{6,12})<1.6f,went);}
  {Room s(regression::room(),{10,12},{7,12},0,false);s.run(5);
   r.check("in the dark, three metres off and silent, you are not there",s.it().awareness==0);
   s.run(5,[&](float t){LabAccess::player(s.g).pos={8.2f,9.5f+t};});
   r.check("nor passing it a man's length away",s.it().awareness==0,at(s.it().pos));
   const float hp=s.g.player().health;LabAccess::player(s.g).pos=s.it().pos+Vec2{-.95f,0};s.run(2.5f);
   r.check("walk into it and it knows",s.g.player().health<hp,std::to_string(s.g.player().health));}
  {auto m=regression::room();const StateId on=stateId("test_lure");m->lights.push_back(lamp({17,6},on,true));m->lights.push_back(lamp({5,18},0,false));
   Room s(m,{12,12},{3,3},0,false);s.run(4);const bool still=length(s.it().pos-Vec2{12,12})<.1f;
   s.g.setState(on,1);s.run(8);const Vec2 went=s.it().pos;s.g.setState(on,0);s.run(12);
   r.check("the plant's own lamps are furniture",still);
   r.check("a lamp that counts as moving fetches it, and it waits where the lamp went out",length(went-Vec2{17,6})<1.2f&&length(s.it().pos-went)<.2f,at(went)+" then "+at(s.it().pos));}
  {Room s(regression::room(),{14,12},{8,12},kPi,false);s.run(1);SoundEvent boots{Sound::Land,{14,18},1,1,true,16,.1f};
   LabAccess::queueSound(s.g,boots);s.run(6);
   r.check("it hears boots, and goes to them upright",s.it().pos.y>15&&!s.it().lure,at(s.it().pos));}
 }});

thread_local float west,glass,fromBody,fetched,stood;thread_local std::string path;thread_local bool slept,woke,rose,held;
const bool scenes=add({
 .name="pointer-maps",.summary="R-46 does what Dunne's tape says it did (84); R-47 stands over Hale until the desk lamp gutters (83)",
 .fixtures={"pointer"},
 .setup=[](Scene& s){west=glass=fromBody=fetched=stood=99;slept=woke=rose=held=false;path.clear();Game& g=s.g();LabAccess::setGod(g,true);LabAccess::playerCamera(g);
  auto& p=LabAccess::player(g);p.pos={10.6f,8.2f};p.angle=kPi*.62f;p.pitch=-6;},
 .step=[](Scene& s,float){Game& g=s.g();auto& p=LabAccess::player(g);const int f=s.frame;
  // 84: press PLAY at frame 4 and stand at the glass.
  if(f==4)g.setState(stateId("anl_fm_tape"),1);
  if(f<40){p.pos={10.6f,8.2f};}
  if(f==40){LabAccess::engineeringTorch(g);p.pos={13.4f,10.5f};p.z=-11.38f;p.angle=kPi;}     // up on the walk with it, torch in hand
  if(f==50){LabAccess::loadLevel(g,83);g.setState(stateId("flashlight_on"),0);}
  if(f>=50){p.pos=f<62?Vec2{16.6f,9.6f}:Vec2{22.3f,14.f};p.angle=f<62?1.05f:-1.95f;p.pitch=-8;}
  if(f==62)g.setState(stateId("anl_l4_gutter"),1);
  for(int i=0;i<20;++i){if(f>=40&&f<50)p.angle=kPi+.3f*std::sin(f+i*.3f);g.update({},.05f);}
  auto& list=LabAccess::enemies(g);const Enemy* dog=nullptr;for(const auto& e:list)if(e.kind==CreatureKind::Pointer)dog=&e;if(!dog)return;
  if(f%2==0)path+=" "+std::to_string(f)+track(*dog);
  if(f==3)slept=dog->wakeState!=0&&dog->visualClip==8;
  if(f==11)woke=dog->wakeState==0;
  if(f>=12&&f<=17)west=std::min(west,std::fabs(dog->pos.x-3.2f));
  if(f==18)rose=length(dog->pos-Vec2{4.5f,20.2f})>2.f;
  if(f>=24&&f<=34)glass=std::min(glass,length(dog->pos-Vec2{10,10.4f}));
  if(f>=40&&f<50)held|=dog->stalkMode==Mode::Grab;
  if(f==60)fromBody=length(dog->pos-Vec2{20.1f,14.1f});
  if(f>62)fetched=std::min(fetched,length(dog->pos-Vec2{22.4f,6.f}));
  if(s.last())stood=length(dog->pos-Vec2{22.3f,14.3f});},
 .capture=[](Scene& s,const Frame&){for(int f:{3,12,15,18,24,28,32,41,42,43,44,46,52,60,64,67,72})if(s.frame==f){char n[24];std::snprintf(n,sizeof n,"pointer-%02d",f);s.shoot(n);}},
 .metrics=[](Scene&,Report& r){
  std::printf("pointer-maps track:%s\n",path.c_str());
  r.check("84: it is down on Dunne, eating, until the tape runs",slept&&woke,path);
  r.check("84: it gets up and goes with the west lamps",rose&&west<1.4f,std::to_string(west)+" m off the stakes");
  r.check("84: his hand lamp brings it to the glass",glass<1.f,std::to_string(glass)+" m");
  r.check("84: take a torch in there and it has you",held);
  r.check("83: it stands over Hale",fromBody<3.f,std::to_string(fromBody)+" m");
  r.check("83: the desk lamp fetches it from Hale to her door, and off the disk (the hall guard may open fire on it there; it goes for him)",fetched<4.f&&stood>4.f,std::to_string(fetched)+" m from the desk, then "+std::to_string(stood)+" m from the reader");
 }});
}}
