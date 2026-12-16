// The Transformed's other bodies (CREATURE body=): the suit that is only a suit until you are standing over it, and the
// man with the radio who sounds like somebody you could still help. The distilled has no rules, so it only gets its picture taken.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "audio/NpcVoiceCatalog.h"
#include "game/EngineRegressionScene.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
namespace retro::lab { namespace {
CreatureSpawn one(int body,Vec2 at,StateId wake=0){CreatureSpawn s{CreatureKind::Transformed,at,0};s.wakeState=wake;auto t=std::make_shared<EntityTraits>();t->model=body;s.traits=t;return s;}
struct Room {
 Game g;int voices=0,squelch=0;
 Room(Vec2 man):g(regression::campaign(regression::room())){LabAccess::setGod(g,true);LabAccess::enemies(g).clear();auto& p=LabAccess::player(g);p.pos=man;p.angle=0;p.pitch=0;}
 Enemy& put(const CreatureSpawn& s){LabAccess::spawnCreature(g,s);return LabAccess::enemies(g).back();}
 Enemy& it(size_t i=0){return LabAccess::enemies(g)[i];}
 void run(float seconds,const std::function<void(float)>& each={}){for(float t=0;t<seconds;t+=1/60.f){if(each)each(t);g.update({},1/60.f);
  for(const auto& s:LabAccess::sounds(g)){voices+=s.speech>=0&&s.speaker>=100100;squelch+=s.sound==Sound::RadioSquelch;}}}
};
std::string num(float v){char t[32];std::snprintf(t,sizeof t,"%.2f",v);return t;}
const bool rules=add({
 .name="transformed-rules",.summary="the Hollowed lies flat until somebody is close, and the Receiver calls for help and then calls the others",
 .fixtures={"transformed-rules"},
 .step=[](Scene&,float){},
 .metrics=[](Scene&,Report& r){
  {Room s({6,12});s.put(one(TransformedHollowed,{14,12}));s.run(4);const auto& e=s.it();
   r.check("the suit lies still and low while nobody is near",e.sleeping()&&e.rise>=HollowedRise&&e.bodyTop()-e.z<.45f&&length(e.pos-Vec2{14,12})<.01f,"height "+num(e.bodyTop()-e.z));
   LabAccess::player(s.g).pos={12.2f,12};float still=0;bool up=false;s.run(1.1f,[&](float){still=std::max(still,length(s.it().pos-Vec2{14,12}));up|=s.it().rise>0&&s.it().rise<HollowedRise;});
   const bool rising=s.it().rise>0;s.run(1.5f);
   r.check("come within two metres and it gets up, on the spot, then comes",up&&rising&&still<.01f&&s.it().rise==0&&!s.it().sleeping()&&s.it().awareness>0&&s.it().bodyTop()-s.it().z>1.6f,"moved "+num(still)+" while rising");}
  {Room s({6,12});s.put(one(TransformedHollowed,{14,12}));LabAccess::player(s.g).crouched=true;LabAccess::player(s.g).pos={12.2f,12};s.run(1,[&](float){LabAccess::player(s.g).crouched=true;});
   std::printf("past it on your knees at 1.8 m: %s\n",s.it().sleeping()?"it sleeps on":"it wakes");}
  {const StateId on=stateId("test_suit");Room s({6,12});s.put(one(TransformedHollowed,{14,12},on));LabAccess::player(s.g).pos={12.5f,12};s.run(2);const bool waited=s.it().sleeping();
   s.g.setState(on,1);s.run(2);r.check("given a state by the map it waits for that, whoever is standing there",waited&&!s.it().sleeping()&&s.it().rise==0);}
  {Room s({6,12});s.put(one(TransformedHollowed,{14,12}));s.it().hp-=5;s.run(.3f);r.check("shot where it lies, it gets up",!s.it().sleeping()&&s.it().rise<HollowedRise);}
  {Room s({4,12});s.put(one(TransformedReceiver,{15,12})).heading=0;s.run(40);
   r.check("the Receiver plays somebody calling for help, a radio key before each, and has not seen you",s.voices>=2&&s.voices<=4&&s.squelch==s.voices&&s.it().awareness==0,std::to_string(s.voices)+" calls in 40 s");}
  {Room s({6,12});s.put(one(TransformedReceiver,{11,12}));s.put(one(TransformedHollowed,{18,18}));s.put(one(TransformedDistilled,{19,6})).heading=0;s.put(one(TransformedDistilled,{20,18},stateId("never_set")));
   s.it().heading=kPi;s.run(3);
   r.check("it sees you and the others in earshot come, the empty suit too",s.it(0).tellClock>0&&s.it(1).rise==0&&s.it(1).awareness>0&&s.it(2).awareness>0,"suit "+num(s.it(1).awareness)+", distilled "+num(s.it(2).awareness));
   r.check("but not one the map is keeping for later",s.it(3).wakeState!=0&&s.it(3).awareness==0);}
 }});

const bool look=add({
 .name="transformed-look",.summary="the three bodies standing, walking, rising and dead",
 .fixtures={"transformed-look"},
 .setup=[](Scene& s){Game& g=s.g();LabAccess::setGod(g,true);LabAccess::playerCamera(g);LabAccess::enemies(g).clear();
  for(int i=0;i<3;++i){LabAccess::spawnCreature(g,one(i,{10.4f+1.6f*float(i),8.2f}));auto& e=LabAccess::enemies(g).back();e.heading=kPi*.5f;e.frozen=true;}
  auto& suit=LabAccess::enemies(g)[1];suit.rise=0;suit.wakeState=0;
  LabAccess::spawnCreature(g,one(TransformedHollowed,{15.6f,8.6f}));LabAccess::enemies(g).back().heading=kPi*.5f;},
 .step=[](Scene& s,float){Game& g=s.g();auto& p=LabAccess::player(g);auto& list=LabAccess::enemies(g);const int f=s.frame;
  p.pos=f<10?Vec2{12,11.8f}:f<40?Vec2{15.6f,11.3f}:Vec2{12,12.f};p.angle=-kPi*.5f;p.pitch=f<10?-6.f:-14.f;
  if(f==5)for(int i=0;i<3;++i)list[size_t(i)].frozen=false;                          // the walk, and whoever gets there first
  if(f==10)for(int i=0;i<3;++i){list[size_t(i)].pos={3.f+float(i),3.f};list[size_t(i)].frozen=true;}
  if(f==14){list[3].hp-=1;}
  if(f==40){list[3].frozen=true;list[3].pos={3,6};for(int i=0;i<3;++i){auto& e=list[size_t(i)];e.pos={10.4f+1.6f*float(i),8.6f};e.heading=kPi*.5f;e.frozen=false;LabAccess::damageEnemy(g,e,1e4f);}}
  if(!(f>=14&&f<40&&list[3].rise<=0&&f>30))g.update({},f>=10&&f<40?.1f:1/20.f);},
 .capture=[](Scene& s,const Frame&){for(int f:{3,8,12,16,18,20,22,24,27,44,58})if(s.frame==f){char n[24];std::snprintf(n,sizeof n,"bodies-%02d",f);s.shoot(n);}},
 .metrics=[](Scene&,Report& r){r.check("drawn",true);}});
// Where the campaign put them: a look at each, from as far back as the room allows.
struct Placed {int map;Vec2 at;const char* what;};
constexpr Placed places[]={{72,{12.55f,15},"hollowed"},{81,{5,20},"distilled"},{89,{11,19.5f},"hollowed"},{97,{21,16},"hollowed"},{98,{5.6f,6.2f},"hollowed"},{99,{13.9f,16.8f},"hollowed"},{107,{6.4f,16.4f},"hollowed"},
 {82,{13,9},"receiver"},{105,{13,17.3f},"receiver"},{106,{7.6f,14.8f},"receiver"},{109,{13.6f,18.9f},"receiver"},{73,{2.6f,21},"distilled"},{85,{19.2f,15.7f},"distilled"},{101,{5,20},"distilled"}};
constexpr int Places=int(std::size(places));
thread_local int found;
const bool maps=add({
 .name="transformed-maps",.summary="the new bodies where Chapter 2 has them",
 .fixtures={"transformed-maps"},
 .setup=[](Scene& s){LabAccess::setGod(s.g(),true);LabAccess::playerCamera(s.g());found=0;},
 .step=[](Scene& s,float){Game& g=s.g();const int n=s.frame/4;if(n>=Places)return;const Placed& at=places[n];auto& p=LabAccess::player(g);
  if(s.frame%4==0){LabAccess::loadLevel(g,at.map);LabAccess::engineeringTorch(g);}
  Enemy* e=nullptr;for(auto& o:LabAccess::enemies(g))if(o.kind==CreatureKind::Transformed&&length(o.pos-at.at)<.6f)e=&o;if(!e)return;
  if(s.frame%4==0)found+=std::string_view(e->name())==(at.what[0]=='h'?"HOLLOWED":at.what[0]=='r'?"RECEIVER":"DISTILLED");
  e->frozen=true;const bool low=at.what[0]=='h';Vec2 best=e->pos;float best_lit=0;
  for(int k=0;k<24;++k){const Vec2 d{std::cos(k*kTwoPi/24),std::sin(k*kTwoPi/24)};float r=.6f;
   while(r<3.2f&&g.world().rayClear(e->pos,e->z+.8f,e->pos+d*(r+.3f),e->z+1.5f)&&LabAccess::hullFits(g,e->pos+d*r,e->z,1.7f))r+=.1f;
   const float lit=r+.2f*std::cos(std::atan2(d.y,d.x)-e->heading);if(lit>best_lit){best_lit=lit;best=e->pos+d*(r-.1f);}}
  p.pos=best;p.z=e->z;const Vec2 to=e->pos-best;p.angle=std::atan2(to.y,to.x);p.pitch=low?-26.f:-6.f;g.update({},1/60.f);},
 .capture=[](Scene& s,const Frame&){if(s.frame%4==3&&s.frame/4<Places){char n[40];std::snprintf(n,sizeof n,"at-%02d-%03d-%s",s.frame/4,places[s.frame/4].map,places[s.frame/4].what);s.shoot(n);}},
 .metrics=[](Scene&,Report& r){r.check("every one of them is there with the body the map gives it",found==Places,std::to_string(found)+" of "+std::to_string(Places));}});
}}
