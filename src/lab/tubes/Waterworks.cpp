// The Waterworks (tools/campaign/waterworks.py): the two rooms both Starter Maps show v1.9.19 in, played as shipped.
//
// waterworks: up the tower, round the river, a breath held, the door burnt, the brute's arm, the man on the mat, and the map
// taking the camera (waterworks.txt). -yard is the second room, -old the other map. If an exhibit stops working, this says so before a player does.
#include <algorithm>
#include <sstream>
#include <chrono>
#include <thread>
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Visit {
 std::unique_ptr<Game> g;int level=-1;float dt=1/60.f;
 Visit(const std::shared_ptr<const CustomCampaign>& c,const char* room){g=std::make_unique<Game>(c);
  for(size_t i=0;i<c->maps.size();++i)if(c->maps[i]->name==std::string("Starter Map / ")+room)level=int(i);
  if(level<0)throw std::runtime_error(std::string("no ")+room);if(g->level()!=level)LabAccess::loadLevel(*g,level);LabAccess::bareHands(*g);}
 Player& p(){return LabAccess::player(*g);}
 void put(Vec2 at,float z,float degrees){p().pos=at;p().z=z;p().angle=degrees*kPi/180;p().pitch=0;p().grounded=false;LabAccess::velocity(*g)={};}
 template<class F> float until(float most,const InputState& in,F done){for(float t=0;t<most;t+=dt){g->update(in,dt);if(done())return t;}return -1;}
 void run(float s){until(s,{},[]{return false;});}
};
// Outdoors the land is walked half a metre above an indoor floor, so a hall without a doorstep is one you can fall into
// and never walk out of. Every edge between two maps, every half metre of it: if there is room to stand on both sides,
// there has to be a way up it as well as down.
bool doorsteps(const char* file){
 std::ofstream o("waterworks.txt");const auto c=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/file);Game g(c);
 InputState on{};on.forward=true;int walked=0,stuck=0;constexpr float dt=1/60.f;const int n=g.chunkCount();
 for(int a=0;a<n;++a)for(int b=0;b<n;++b){if(a==b||LabAccess::chunkWorld(g,a).hasTerrain()||!LabAccess::chunkWorld(g,b).hasTerrain())continue;
  const Vec2 way=g.chunkOffset(b)-g.chunkOffset(a);if(std::fabs(length(way)-24)>.01f)continue;const Vec2 out=way*(1/24.f);
  bool said=false;
  for(float t=.75f;t<23.5f;t+=.75f){const auto at=[&](float in){return Vec2{out.x>0?24-in:out.x<0?in:t,out.y>0?24-in:out.y<0?in:t};};
   if(g.level()!=a){LabAccess::loadLevel(g,a);LabAccess::bareHands(g);}
   const float in=LabAccess::groundHeight(g,at(1.6f),1.2f);if(in>.9f||!LabAccess::hullFits(g,at(1.6f),in+.02f,false,true)||!LabAccess::hullFits(g,at(.5f),std::max(in,.4f)+.02f,false,true)||!LabAccess::hullFits(g,at(-.6f),.56f,false,true)||!LabAccess::hullFits(g,at(-1.2f),.56f,false,true))continue;
   auto& p=LabAccess::player(g);p.pos=at(1.6f);p.z=in;p.grounded=true;p.angle=std::atan2(out.y,out.x);p.pitch=0;p.health=100;LabAccess::velocity(g)={};LabAccess::setGod(g,true);++walked;
   bool over=false;for(float s=0;s<2.2f&&!over;s+=dt){g.update(on,dt);over=g.level()!=a;}
   if(!over){++stuck;if(!said)o<<"FAIL "<<file<<": "<<c->maps[size_t(a)]->name<<" (map "<<a<<") has no way up to "<<c->maps[size_t(b)]->name<<" (map "<<b<<") at "<<at(0).x<<','<<at(0).y<<" (stopped at "<<p.pos.x<<','<<p.pos.y<<','<<p.z<<")\n";said=true;}
  }}
 o<<(stuck||!walked?"FAIL ":"PASS ")<<file<<": "<<walked<<" ways out of the halls walked, "<<stuck<<" of them stuck\n";return !stuck&&walked;
}
bool rooms(const char* file,bool wet){
 std::ofstream o("waterworks.txt");bool ok=true;
 InputState on{};on.forward=true;
 const auto c=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/file);
  auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<file<<": "<<what<<'\n';ok&=pass;o.flush();};
  if(wet){Visit v(c,"Waterworks");
   {const bool park=std::string(file)=="Starter Map.rmc";v.put(park?Vec2{2.5f,23}:Vec2{11.6f,2.2f},.1f,park?180.f:-90.f);const float out=v.until(4,on,[&]{return v.g->level()!=v.level;});v.run(.3f);v.p().angle+=kPi;
    const float back=v.until(5,on,[&]{return v.g->level()==v.level;});check(out>0&&back>=0&&v.p().z<.6f&&v.p().z>-.3f,std::string(park?"out to the park":"through to PHYSICS")+" and back in on foot ("+n2(out)+" s, "+n2(back)+" s, at "+n2(v.p().pos.x)+","+n2(v.p().pos.y)+","+n2(v.p().z)+" on "+std::to_string(v.g->level())+" of "+std::to_string(v.level)+")");}
   v.put({15.9f,14.6f},.1f,-90);const float up=v.until(9,on,[&]{return v.p().grounded&&v.p().z>3.5f;});check(up>0,"up the tower's ladder in "+n2(up)+" s");
   v.put({15,6},3.65f,0);const float health=v.p().health;const float in=v.until(4,on,[&]{return v.g->swimming();});v.run(1.5f);check(in>0&&v.p().health>=health,"off the end of the board and into the river, unhurt (in after "+n2(in)+" s, health "+n2(health,0)+" to "+n2(v.p().health,0)+", at "+n2(v.p().pos.x)+","+n2(v.p().pos.y)+","+n2(v.p().z)+")");
   v.put({11,13},-1,0);v.run(1.5f);const Vec2 a=v.p().pos;v.run(3);const Vec2 b=v.p().pos;check(a.y-b.y>2.5f,"it carries a swimmer north, "+n2((a.y-b.y)/3)+" m/s");
   v.put({5,21},.1f,0);auto& props=LabAccess::clutter(*v.g);int around=0,afloat=0;std::string worst;
   std::vector<int> legs(props.size());auto leg=[](Vec2 q){return q.x<12.5f&&q.y>7.5f?1:q.y<7.5f&&q.x<19.5f?2:q.x>19.5f&&q.y<15.5f?4:q.y>15.5f&&q.x>12.5f?8:0;};
   std::vector<int> river;for(size_t i=0;i<props.size();++i)if(props[i].pos.x>9.5f&&props[i].pos.y>4.5f&&props[i].pos.y<18.5f&&props[i].z<0)river.push_back(int(i));
   v.until(75,{},[&]{for(int i:river)legs[size_t(i)]|=leg(props[size_t(i)].pos);return false;});
   for(int i:river){++afloat;around+=legs[size_t(i)]==15;if(legs[size_t(i)]!=15)worst+=" ("+n2(props[size_t(i)].pos.x)+","+n2(props[size_t(i)].pos.y)+","+n2(props[size_t(i)].z)+" model "+std::to_string(props[size_t(i)].model)+")";}
   check(afloat==6&&around>=5,std::to_string(around)+" of "+std::to_string(afloat)+" floating things went all the way round in 75 s"+worst);
   v.put({4.2f,14},.1f,-90);v.run(12);const float air=v.g->air();LabAccess::setState(*v.g,stateId("ww_pumps"),1);v.run(3);check(air<.8f&&v.g->air()>=1,"the pump room takes your breath ("+n2(air)+" after 12 s) until the pumps are on");
   v.put({9.6f,21.6f},.1f,-90);v.run(.3f);LabAccess::setState(*v.g,stateId("ww_look"),1);v.run(.5f);const bool away=v.g->cameraAway();v.run(11);check(away&&!v.g->cameraAway(),"LOOK ROUND takes the camera, and gives it back");}
  else{{Visit v(c,"Waterworks Yard");auto& props=LabAccess::clutter(*v.g);LabAccess::setGod(*v.g,true);
   v.put({12,2},.1f,90);v.run(1);std::vector<size_t> bent;for(const auto& q:props)if(q.model==model::ind_barrel&&q.pos.y<6&&q.pos.x<7)bent.push_back(q.dents.size());
   check(bent.size()==3&&bent[0]==0&&bent[1]>0&&bent[2]>bent[1],"three drums on the step: as new, knocked about, a wreck");
   int steel=-1,wood=-1;const auto& doors=v.g->world().doors();for(size_t i=0;i<doors.size();++i){if(doors[i].leaf==3)wood=int(i);else if(doors[i].battered)steel=int(i);}
   check(steel>=0&&!v.g->doorDents(v.level,steel).empty(),"the steel door has had a hard life");
   v.put({18.5f,6},.1f,90);for(float x:{18.15f,18.5f}){LabAccess::shootAt(*v.g,{x,6,1.5f},{x,9.42f,.1f});v.run(.8f);}
   const size_t oil=LabAccess::puddles(*v.g).size();for(int k=0;k<6;++k){LabAccess::shootAt(*v.g,{18.6f,6,1.5f},{18.05f+.12f*float(k),9.32f,0});v.run(.2f);}
   const float gone=wood<0?-1:v.until(170,{},[&]{return v.g->world().doors()[size_t(wood)].burntOut;});check(oil>0&&gone>0,"oil shot out of its bottles ("+std::to_string(oil)+" puddles), lit by the next round, burns the door through in "+n2(gone,0)+" s");
   v.put({14.3f,18.6f},3.05f,180);v.run(.3f);LabAccess::setState(*v.g,stateId("ww_brute"),1);int lifts=0,held=-1;float high=0,fast=0;
   v.until(40,{},[&]{for(const auto& e:LabAccess::enemies(*v.g)){if(e.kind!=CreatureKind::Brute)continue;high=std::max(high,e.z);if(held>=0&&e.liftProp<0)fast=std::max(fast,length(props[size_t(held)].velocity));if(e.liftProp>=0&&held<0)++lifts;held=e.liftProp;}return false;});
   check(lifts>=2&&fast>5&&high<1,"the brute threw "+std::to_string(lifts)+" things up at the gantry in 40 s (fastest "+n2(fast,1)+" m/s) and never got up there");
   }{Visit v(c,"Waterworks Yard");auto& props=LabAccess::clutter(*v.g);LabAccess::setGod(*v.g,true);   // a tidy room: by now the brute has had every crate in that one
   v.put({17.2f,15.2f},.1f,60);v.run(.5f);int man=-1;auto& people=LabAccess::friendlies(*v.g);for(size_t i=0;i<people.size();++i)if(int(people[i].homeLevel)==v.level)man=int(i);
   if(man<0){check(false,"nobody on the mat");return false;}
   for(auto& q:props)if(q.model==model::wooden_crate&&!q.broken&&!q.hung&&q.mass()>20&&q.mass()<30){const Vec2 at=v.g->npcActors()[size_t(man)].pose.position;q.pos={at.x,at.y-1.1f};q.z=.9f;q.velocity={0,Game::puntSpeed(q)};q.vz=1.2f;q.sleeping=false;break;}
   const float down=v.until(3,{},[&]{return v.g->npcIncapacitated(size_t(man));}),rising=v.until(16,{},[&]{return v.g->npcRising(size_t(man));}),stood=v.until(6,{},[&]{return !v.g->npcRising(size_t(man));});
   check(down>=0&&rising>0&&stood>0,"a crate in the chest puts the guard down ("+n2(down)+" s), and he gets up "+n2(rising)+" s later");}}
 return ok;
}
// The Claim: the shift played the way a person would, except that this one never drops anything.
bool claim(const char* file){
 std::ofstream o("waterworks.txt");bool ok=true;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<file<<": "<<what<<'\n';ok&=pass;o.flush();};
 const auto c=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/file);Visit v(c,"The Claim");auto& g=*v.g;auto& props=LabAccess::clutter(g);
 const auto on=[&](const char* s){return LabAccess::scriptState(g,stateId(s));};InputState use{};use.use=true;const auto press=[&]{g.update(use,v.dt);v.run(.1f);};
 InputState walk{};walk.forward=true;
 // In from the Yard on foot, so nobody finds the way through walled up.
 {Visit y(c,"Waterworks Yard");y.put({21,5},.1f,0);LabAccess::setGod(*y.g,true);y.until(6,walk,[&]{return y.g->level()==v.level&&y.p().pos.x>1.5f;});check(y.g->level()==v.level&&y.p().pos.x>1.5f,"you can walk in from the Yard (at "+n2(y.p().pos.x)+","+n2(y.p().pos.y)+" on "+std::to_string(y.g->level())+")");}
 v.put({6.9f,19.6f},.1f,0);v.run(1);const int pat=Game::CrewPractice,sam=pat+1;
 check(g.remotePlayers().size()==2&&g.crewState(pat)==Game::CrewState::Hurt&&g.crewState(sam)==Game::CrewState::Down,"Pat is bleeding and Sam is down");
 v.put({5.6f,19.4f},.1f,0);v.run(.3f);check(g.medkits()==1,"a medkit off the floor by the bed");v.put({7.4f,19.6f},.1f,0);v.run(.2f);press();check(g.crewState(pat)==Game::CrewState::Fit&&g.medkits()==0,"it stops Pat's bleeding");
 v.put({10.4f,20.2f},.1f,75);v.run(.2f);press();check(g.crewDragging()==sam,"E takes hold of Sam");
 {const float t=v.until(20,{},[&]{const Vec2 d=Vec2{2.9f,20.3f}-v.p().pos;if(length(d)>.2f)v.p().pos+=normalized(d)*(1.2f*v.dt);return g.crewState(sam)==Game::CrewState::Fit;});check(t>0,"dragged to the bed, Sam is up after "+n2(t,1)+" s");}
 // The gallery: shut, dark and airless until there is a cell in the generator.
 v.put({18,14},.1f,90);v.run(.3f);press();v.run(1.5f);float open=0;for(const auto& d:g.world().doors())if(d.left>16&&d.right<20)open=std::max(open,d.open);check(open<.05f,"the gallery is shut without power");
 {const auto& all=c->maps[size_t(v.level)]->stations;const auto seat=stationSeat(*std::find_if(all.begin(),all.end(),[](const auto& s){return s.kind==Station::Kind::Socket;}));for(auto& q:props)if(q.traits&&q.traits->charge>0){q.pos={seat.x,seat.y+.1f};q.z=seat.z+.3f;q.sleeping=false;break;}}
 v.run(.6f);check(on("claim_power")==1,"a cell on the generator, and there is power");v.put({18,14},.1f,90);v.run(.2f);press();v.run(2);open=0;for(const auto& d:g.world().doors())if(d.left>16&&d.right<20)open=std::max(open,d.open);
 v.until(3,walk,[&]{return v.p().pos.y>17;});check(open>.5f&&v.p().pos.y>16.5f,"the gallery opens, and you can walk in");
 // The company store, on what is owed from last time.
 v.put({2.5f,7.55f},.1f,180);v.run(.3f);check(on("company_credit")==60,"sixty to spend, and it says "+std::to_string(on("company_credit")));int bought=0;
 for(int n=0;n<4;++n){v.put({2.5f,7.55f+.72f*float(n)},.1f,180);v.p().pitch=-105;v.run(.3f);const int had=on("company_credit");if(g.nearbyGood()<0){o<<"  nothing in reach at "<<n<<"\n";continue;}press();v.run(.2f);if(on("company_credit")<had)++bought;o<<"  thing "<<n<<": "<<had<<" to "<<on("company_credit")<<'\n';}
 check(bought>=2&&on("company_credit")>=0,std::to_string(bought)+" things bought off the shelf");
 // A shift, won with what is in there.
 v.put({8.2f,9.2f},.1f,-90);v.run(.3f);press();v.run(.3f);check(on("shift_on")==1&&g.opsView().shift,"the lever starts the shift");
 int thrown=0;for(auto& q:props)if(q.traits&&q.traits->worth>0){q.pos={11.f+.3f*float(thrown%3-1),10.4f};q.z=2.3f;q.velocity={};q.vz=0;q.sleeping=false;++thrown;v.run(.5f);}
 check(thrown==12&&on("claim_ore")==180,std::to_string(thrown)+" lumps dropped in the cart, "+std::to_string(on("claim_ore"))+" counted of 180");
 LabAccess::setState(g,stateId("shift_left"),2);v.run(2.4f);check(on("shift_made")==1&&on("shift_warned")==0,"the clock runs out on a met quota");
 // The pad.
 int put=0;for(auto& q:props)if(q.model==model::wooden_crate&&put<3){q.pos={4.8f+.7f*float(put),2.8f};q.z=.1f;q.velocity={};q.sleeping=false;if(++put==2){v.run(.5f);check(on("claim_pad")==0,"two on the pad is not three");}}
 v.run(.6f);check(on("claim_pad")==1,"three is");
 // Three misses.
 v.put({2,8},.1f,90);bool slept=true;for(int k=0;k<3;++k){for(const auto& e:LabAccess::enemies(g))slept&=length(e.pos-Vec2{21.6f,11.2f})<.6f;LabAccess::setState(g,stateId("claim_start"),1);v.run(.2f);LabAccess::setState(g,stateId("shift_left"),1);v.run(1.4f);}
 check(slept&&on("claim_lost")==1,"it slept through two warnings, and the third one was the last");
 LabAccess::setGod(g,true);float said=0;
 const float met=v.until(25,{},[&]{said-=v.dt;if(said<=0){said=2;for(const auto& e:LabAccess::enemies(g))o<<"  it is at "<<n2(e.pos.x)<<','<<n2(e.pos.y)<<" state "<<int(e.state)<<" aware "<<n2(e.awareness)<<" wake "<<e.wakeState<<" lost "<<e.lostPath<<" lost run "<<on("claim_lost")<<" level "<<g.level()<<" player "<<n2(v.p().pos.x)<<','<<n2(v.p().pos.y)<<'\n';}for(const auto& e:LabAccess::enemies(g))if(length(e.pos-v.p().pos)<3)return true;return false;});check(met>0,"and it comes for you: across the room in "+n2(met,1)+" s");
 return ok;
}
const bool museumClaim=add({.name="claim",.summary="the Claim in the Starter Map: bleeding, dragging, power, a shift and the hunt, played as shipped (waterworks.txt)",.needsGpu=false,.standalone=[]{return claim("Starter Map.rmc");}});
const bool oldClaim=add({.name="claim-old",.summary="the Claim in Starter Map (old) (waterworks.txt)",.needsGpu=false,.standalone=[]{return claim("Starter Map (old).rmc");}});
const bool stepsNew=add({.name="doorsteps",.summary="every way out of an indoor hall of the Starter Map onto the land, walked (waterworks.txt)",.needsGpu=false,.standalone=[]{return doorsteps("Starter Map.rmc");}});
const bool stepsOld=add({.name="doorsteps-old",.summary="the same for Starter Map (old) (waterworks.txt)",.needsGpu=false,.standalone=[]{return doorsteps("Starter Map (old).rmc");}});
const bool museum=add({.name="waterworks",.summary="the Waterworks in the Starter Map: ladder, board, river, a held breath, the map's camera, played as shipped (waterworks.txt)",.needsGpu=false,.standalone=[]{return rooms("Starter Map.rmc",true);}});
const bool museumYard=add({.name="waterworks-yard",.summary="the Waterworks Yard in the Starter Map: dents, fire, thrown crates, getting up, played as shipped (waterworks.txt)",.needsGpu=false,.standalone=[]{return rooms("Starter Map.rmc",false);}});
const bool old=add({.name="waterworks-old",.summary="the Waterworks in Starter Map (old): ladder, board, river, a held breath, the map's camera, played as shipped (waterworks.txt)",.needsGpu=false,.standalone=[]{return rooms("Starter Map (old).rmc",true);}});
const bool oldYard=add({.name="waterworks-old-yard",.summary="the Waterworks Yard in Starter Map (old): dents, fire, thrown crates, getting up, played as shipped (waterworks.txt)",.needsGpu=false,.standalone=[]{return rooms("Starter Map (old).rmc",false);}});
}
}
