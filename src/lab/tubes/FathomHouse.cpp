// Fathom House (tools/campaign/make_fathom_house.py): dry rooms under twenty metres of sea, played the way a person would.
//
// fathom-house: the start, the breath, the tall door, the well that lifts you, the stair out, the pane that should not have
// been leaned on, the lock that waits for its water, the bell, and a save made with the water half way up (fathom-house.txt).
// fathom-coop: the same with a host and two guests.
// fathom-limits: what a map file may ask for now: size, number of maps, no land at all, a start in the air, land from -29 to 28.
// fathom-look: pictures of it, from RM_VIEWS or lab/fathom-views.txt: name|x|y|z|degrees|pitch[|STATE=v], in the house's own metres.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <vector>
namespace retro::lab {
namespace {
const float Bed=std::getenv("RM_MAP")?0.f:-23.5f;constexpr float dt=1/60.f;
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
std::shared_ptr<const CustomCampaign> house(){return loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/"Fathom House.rmc");}
void put(Game& g,float x,float y,float z,float degrees,float pitch=0){const char* only=std::getenv("RM_LEVEL");const int level=only?std::atoi(only):int(x/24)+3*int(y/24);if(g.level()!=level)LabAccess::loadLevel(g,level);
 auto& p=LabAccess::player(g);p.pos={x-24*std::floor(x/24),y-24*std::floor(y/24)};p.z=z+Bed;p.angle=degrees*kPi/180;p.pitch=pitch;p.grounded=false;LabAccess::velocity(g)={};}
const DryRoom& well(Game& g){for(const auto& r:g.world().dryRooms())if(r.full)return r;return g.world().dryRooms().front();}
struct Visit {
 std::unique_ptr<Game> g;
 Visit(const std::shared_ptr<const CustomCampaign>& c){g=std::make_unique<Game>(c);LabAccess::bareHands(*g);}
 Player& p(){return LabAccess::player(*g);}
 Vec2 at(){return p().pos+g->world().definition().origin;}
 float z(){return p().z-Bed;}   // over the seabed, like the records
 std::string where(){return n2(at().x)+","+n2(at().y)+","+n2(z());}
 void set(const char* state,int v){LabAccess::setState(*g,stateId(state),v);}
 int get(const char* state){return LabAccess::scriptState(*g,stateId(state));}
 template<class F> float until(float most,const InputState& in,F done){for(float t=0;t<most;t+=dt){g->update(in,dt);if(done())return t;}return -1;}
 void run(float s){until(s,{},[]{return false;});}
 // Walks to a place, looking where it goes.
 bool walk(Vec2 to,float most=8,bool jump=false){InputState on{};on.forward=true;for(float t=0;t<most;t+=dt){const Vec2 d=to-at();if(length(d)<.25f)return true;p().angle=std::atan2(d.y,d.x);p().pitch=0;on.jump=jump&&std::fmod(t,.5f)<.25f;g->update(on,dt);}return false;}
};
bool play(){
 std::ofstream o("fathom-house.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 const auto c=house();InputState up{};up.jump=true;
 {Visit v(c);v.run(2);check(std::fabs(v.z()-4)<.05f&&v.p().grounded&&v.g->level()==4,"it starts on the floor of the hall, not on the roof or the seabed ("+v.where()+")");
  v.run(8);check(!v.g->swimming()&&v.g->air()>=1&&v.p().health>=100,"ten seconds in the hall: dry, breathing, unhurt");
  const auto& w=v.g->world();check(w.waterSurface(12,12,Bed+5)<-900&&w.waterSurface(12,12,Bed+2)>Bed+3&&w.waterSurface(12,12,Bed+20)>-.1f,"no water in it, water under it, water over it");
  LabAccess::setGod(*v.g,true);
  check(!v.walk({36,24},3),"the well is shut while there is no power");v.set("fathom_breaker",1);v.run(3);
  const bool through=v.walk({36,24.2f},8)&&v.walk({36,17},6);check(through,"with the breaker thrown its door is open, and she walks under it ("+v.where()+")");
  LabAccess::setGod(*v.g,false);v.p().health=100;const float before=v.p().health;v.set("fathom_well",1);v.run(4);check(v.g->world().waterSurface(12,16,Bed+4)>Bed+4,"the cock is open and it is over the floor");
  {const auto& d=v.g->world().doors();check(!d.empty()&&d[0].open<.05f,"the door shut behind her");}
  // A save in the middle of it: the water is where it was.
  {const float level=well(*v.g).level();std::string text=LabAccess::encodeSave(*v.g);Visit b(c);const bool loaded=LabAccess::decodeSave(*b.g,text);b.run(.1f);const float back=well(*b.g).level();
   check(loaded&&b.g->world().dryRooms().size()==v.g->world().dryRooms().size()&&b.get("fathom_well")==1&&std::fabs(back-level)<.3f,"saved and loaded with the well filling, and the water is where it was ("+n2(level-Bed)+", "+n2(back-Bed)+")");}
  float worst=1;const float top=v.until(40,up,[&]{worst=std::min(worst,v.g->air());return v.z()>11.6f;});
  check(top>0&&worst>.5f&&v.p().health>=before-40,"it lifts her to the gallery in "+n2(top)+" s (least air "+n2(worst)+", health "+n2(v.p().health,0)+", at "+v.where()+")");
  v.run(12);const float cap=v.g->world().waterSurface(12,16,Bed+5);check(std::fabs(cap-(Bed+12.85f))<.02f,"and stops under the gallery's floor, where the air is ("+n2(cap-Bed)+")");
  const bool out=v.walk({36,20.5f},10,true);check(out&&v.z()>12.9f&&v.p().grounded,"she climbs out onto it ("+v.where()+")");
  LabAccess::setGod(*v.g,true);v.walk({31.5f,20.5f});v.walk({31.5f,11.4f});v.walk({33.2f,11.2f});
  const bool stairs=v.walk({33.2f,8.2f})&&v.walk({33.2f,2.7f},12)&&v.walk({38.8f,2.7f},12)&&v.walk({38.8f,8.3f},12)&&v.walk({33.2f,8.3f},12);
  check(stairs&&v.z()>25.9f,"four flights up, over the sea ("+v.where()+")");
  const bool deck=v.walk({33.2f,12},6);v.run(.5f);check(deck&&v.z()>25.9f&&!v.g->swimming(),"and out onto the deck ("+v.where()+")");}
 {Visit v(c);LabAccess::setGod(*v.g,true);put(*v.g,14,31.8f,4.02f,180);v.run(1);
  LabAccess::shootAt(*v.g,{14,8,Bed+6},{8.7f,8,Bed+6});v.run(.5f);check(v.get("fathom_garden")==0,"a round into a laminated pane: it holds");
  for(int i=0;i<3;++i){LabAccess::shootAt(*v.g,{12,12.8f,Bed+6},{8.7f,12.8f,Bed+6});v.run(.1f);}
  check(v.get("fathom_garden")==1,"a round into the wrong one lets the sea in");
  LabAccess::setGod(*v.g,false);v.p().health=100;const float swam=v.until(16,{},[&]{return v.g->swimming();});check(swam>0,"she is swimming after "+n2(swam)+" s");v.run(18);
  check(v.g->world().dryRooms()[0].gone()&&v.g->air()<1,"the garden is the sea's, and there is no air in it");
  bool dryHall=true;put(*v.g,36,40,4.02f,90);v.run(1);dryHall=!v.g->swimming();check(dryHall&&v.g->world().doors().size()>0,"the hall next door is as dry as it was");}
 {Visit v(c);LabAccess::setGod(*v.g,true);put(*v.g,48.8f,36.1f,4.02f,0);v.run(1);v.set("fathom_lock",1);v.run(3);
  auto open=[&](float x){const int level=int(x/24)+3;for(const auto& d:(v.g->level()==level?v.g->world():LabAccess::chunkWorld(*v.g,level)).doors())if(d.alongY&&std::fabs(d.y-(x-24*std::floor(x/24)))<.2f)return d.open;return -1.f;};
  const float in=open(46.3f),outer=open(50.8f);check(in>=0&&in<.05f&&outer>=0&&outer<.05f&&v.get("fathom_lock_full")>10&&v.get("fathom_lock_full")<90,"half full, both hatches are shut (in "+n2(in)+", out "+n2(outer)+", "+std::to_string(v.get("fathom_lock_full"))+" %)");
  v.run(7);check(open(50.8f)>.9f&&open(46.3f)<.05f,"full, and the outer one opens");
  InputState on{};on.forward=true;put(*v.g,48.6f,36.1f,4.3f,0,-18);const float gone=v.until(8,on,[&]{return v.at().x>54;});check(gone>0&&v.g->swimming(),"out into it ("+v.where()+")");
  v.set("fathom_lock",0);v.run(3);check(open(50.8f)<.05f&&open(46.3f)<.05f,"pumping: both shut again");v.run(8);check(open(46.3f)>.9f&&v.get("fathom_lock_full")==0,"dry, and the inner one opens");}
 {Visit v(c);put(*v.g,61,36,1,0);v.run(1);const float a=v.g->air();const float in=v.until(6,up,[&]{return v.z()>3;});v.run(2.5f);check(in>0&&v.g->air()>a-.02f,"up through the floor of the bell and she can breathe ("+v.where()+", air "+n2(a)+" to "+n2(v.g->air())+")");
  const bool climbed=v.walk({61,34.2f},6,true);v.run(.4f);check(climbed&&v.z()>3.9f,"and climb in ("+v.where()+")");
  put(*v.g,36,63.7f,1,90);v.run(.5f);v.until(5,up,[&]{return v.z()>3;});const bool dried=v.walk({41,63.7f},8,true);v.run(.4f);check(dried&&v.z()>3.9f&&!v.g->swimming(),"and out of the pool, where the kerb is down ("+v.where()+")");}
 return ok;
}
// The same house with three people in it, over a line that drops one packet in seven. The water is not sent: everybody pumps
// their own, from the same switch and the same gauge, so what is asked here is whether they all stand in the same water.
struct Diver {
 std::unique_ptr<net::Session> line;std::unique_ptr<Game> g;InputState hands;
 int slot()const{return LabAccess::seat(*g);}
 bool in()const{return g->match()&&g->match()->started()&&slot()>=0;}
 Vec2 at()const{return g->player().pos+g->chunkOffset(g->level());}
 float z()const{return g->player().z-Bed;}
 std::string where()const{return n2(at().x)+","+n2(at().y)+","+n2(z());}
 const World& world(int level)const{return g->level()==level?g->world():LabAccess::chunkWorld(*g,level);}
};
bool together(){
 namespace fs=std::filesystem;std::ofstream o("fathom-coop.txt");bool ok=true;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();return pass;};
 const auto maps=fs::path(labRoot())/"custom maps",saves=fs::current_path()/"fathom-saves";std::error_code ec;fs::create_directories(saves,ec);const auto map=house();
 net::LoopbackHub hub;hub.latencyTicks=6;hub.unreliableLossPercent=15;std::vector<Diver> all;
 const auto join=[&](const char* name){Diver d;d.line=hub.connect(name);d.g=std::make_unique<Game>(map);LabAccess::customMaps(*d.g,maps.wstring(),map);d.g->setSaveDirectory(saves.wstring());d.g->setNetSession(d.line.get());all.push_back(std::move(d));};
 const auto tick=[&]{for(auto& d:all)d.g->update(d.hands,dt);};
 const auto run=[&](float s){for(int i=0,n=int(s/dt);i<n;++i)tick();};
 const auto until=[&](float s,auto done){for(int i=0,n=int(s/dt);i<n;++i){if(done())return i*dt;tick();}return done()?s:-1.f;};
 join("Hana");join("Gus");tick();
 {net::HostOptions h;h.mode=net::Mode::Coop;h.map="Fathom House.rmc";std::ifstream f(maps/"Fathom House.rmc",std::ios::binary);const std::string b((std::istreambuf_iterator<char>(f)),{});h.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(b.data()),b.size());h.maxPlayers=4;all[0].line->host(h);}
 run(.1f);all[1].line->joinCode(all[0].line->lobby().joinCode);until(20,[&]{return all[1].in();});run(2);
 if(!check(all[0].in()&&all[1].in(),"two people are in the house"))return false;
 check(std::fabs(all[1].z()-4)<.1f&&!all[1].g->swimming(),"the guest starts on the floor of the hall, dry ("+all[1].where()+")");
 const auto set=[&](const char* s,int v){LabAccess::setState(*all[0].g,stateId(s),v);};const auto get=[&](int who,const char* s){return LabAccess::scriptState(*all[size_t(who)].g,stateId(s));};
 const auto send=[&](int who,int level,Vec2 at,float z){LabAccess::placeSeat(*all[0].g,all[size_t(who)].slot(),level,{at.x,at.y,z+Bed});const bool there=until(6,[&]{return all[size_t(who)].g->level()==level&&length(all[size_t(who)].at()-at)<1.5f;})>=0;run(.5f);return there;};
 const auto room=[&](int who,int level,StateId flood)->const DryRoom*{for(const auto& r:all[size_t(who)].world(level).dryRooms())if(r.flood==flood)return &r;return nullptr;};
 const auto fill=[&](int who,int level,const char* s){const auto* r=room(who,level,stateId(s));return r?r->fill:-9.f;};
 // The well: the guest is in it, the host is not.
 set("fathom_breaker",1);run(1);check(get(1,"fathom_breaker")==1,"the breaker the host threw is thrown for the guest");
 bool sent=send(1,1,{36,17},4.02f);check(sent,"the guest is in the well ("+all[1].where()+")");set("fathom_well",1);all[1].hands.jump=true;
 float apart=0,air=1;const auto rise=[&](float s){for(int i=0,n=int(s/dt);i<n;++i){tick();if(i>30)apart=std::max(apart,std::fabs(fill(0,1,"fathom_well")-fill(1,1,"fathom_well")));air=std::min(air,all[1].g->air());}};
 rise(12);const float half=fill(0,1,"fathom_well");
 // Somebody walks in while it is filling.
 join("Tam");tick();all[2].line->joinCode(all[0].line->lobby().joinCode);const float took=until(20,[&]{return all[2].in();});run(1);
 check(took>=0&&half>.3f&&std::fabs(fill(0,1,"fathom_well")-fill(2,1,"fathom_well"))<.08f,"a third person comes in with the well at "+n2(half)+", and it is as full for them ("+n2(fill(0,1,"fathom_well"))+", "+n2(fill(2,1,"fathom_well"))+")");
 rise(18);all[1].hands.jump=false;
 check(apart<.08f,"the water stood at the same height for the host and the guest all the way up (worst "+n2(apart,3)+" of the room)");
 check(all[1].z()>11.4f&&air>.5f&&all[1].g->player().health>60,"it carried the guest to the gallery, breathing ("+all[1].where()+", least air "+n2(air)+", health "+n2(all[1].g->player().health,0)+")");
 check(get(1,"fathom_well_full")==100&&get(2,"fathom_well_full")==100,"and both guests' gauges say full ("+std::to_string(get(1,"fathom_well_full"))+", "+std::to_string(get(2,"fathom_well_full"))+")");
 {bool shut=true;for(auto& d:all){const auto& doors=d.world(1).doors();shut&=!doors.empty()&&doors[0].open<.05f;}check(shut,"its door is shut for everybody");}
 sent=send(1,4,{36,36},4.02f);check(sent&&!all[1].g->swimming(),"and the hall is dry");set("fathom_well",0);
 // The garden, and a guest with a gun and no sense.
 sent=send(1,3,{12,36.8f},4.02f);check(sent,"a guest is in the garden ("+all[1].where()+")");const auto panes=[&](int who){int n=0;const auto& w=all[size_t(who)].world(3);for(size_t i=0;i<w.breakables().size();++i)n+=w.breakableIntact(int(i));return n;};const int had=panes(0);
 LabAccess::equip(*all[1].g,WeaponId::Handgun);run(1);auto& gus=LabAccess::player(*all[1].g);
 for(int shot=0;shot<8&&get(0,"fathom_garden")==0;++shot){gus.angle=kPi;gus.pitch=0;all[1].hands.fire=true;run(.05f);all[1].hands.fire=false;run(.6f);}
 run(1);check(get(0,"fathom_garden")==1&&get(1,"fathom_garden")==1&&get(2,"fathom_garden")==1,"the guest's round lets the sea in, for all three");
 check(panes(0)<had&&panes(1)==panes(0)&&panes(2)==panes(0),"the same pane is out for everybody ("+std::to_string(had)+" to "+std::to_string(panes(0))+", "+std::to_string(panes(1))+", "+std::to_string(panes(2))+")");
 const float swam=until(16,[&]{return all[1].g->swimming();});check(swam>=0,"the guest is swimming "+n2(swam)+" s later");run(17);
 {bool gone=true,dry=true;for(auto& d:all){int lost=0;for(const auto& r:d.world(3).dryRooms())lost+=r.gone();gone&=lost>0;}for(int i:{0,2})dry&=!all[size_t(i)].g->swimming();check(gone&&dry,"the garden is the sea's in all three games, and the two in the hall are dry");}
 {bool seen=false;for(const auto& r:LabAccess::remotePlayers(*all[0].g))seen|=r.slot==all[1].slot();check(seen,"and the host still has the guest in the house");}
 // The lock, with the guest in it.
 LabAccess::setGod(*all[1].g,true);sent=send(1,5,{48.8f,36.1f},4.02f);check(sent,"the guest is in the lock ("+all[1].where()+")");set("fathom_lock",1);
 const auto open=[&](int who,float x){const int level=int(x/24)+3;for(const auto& d:all[size_t(who)].world(level).doors())if(d.alongY&&std::fabs(d.y-(x-24*std::floor(x/24)))<.2f)return d.open;return -1.f;};
 run(3.5f);bool both=true;for(int i:{0,1}){both&=open(i,46.3f)>=0&&open(i,46.3f)<.05f&&open(i,50.8f)>=0&&open(i,50.8f)<.05f;}check(both,"half full, both hatches are shut for host and guest");
 run(7);check(open(1,50.8f)>.9f&&open(1,46.3f)<.05f&&open(0,50.8f)>.9f,"full, and the outer one opens for both");
 gus.angle=0;gus.pitch=-18;all[1].hands.forward=true;const float out=until(9,[&]{return all[1].at().x>54;});all[1].hands.forward=false;check(out>=0&&all[1].g->swimming(),"the guest swims out ("+all[1].where()+")");
 // The bell.
 sent=send(1,5,{61,36},1);check(sent,"the guest is under the bell ("+all[1].where()+")");all[1].hands.jump=true;const float up=until(7,[&]{return all[1].z()>3;});run(2.5f);const float breath=all[1].g->air();run(1);
 check(up>=0&&all[1].g->air()>=breath-.01f,"up through its floor, and can breathe ("+all[1].where()+", air "+n2(all[1].g->air())+")");
 for(auto& d:all)d.g->setNetSession(nullptr);return ok;
}
bool limits(){
 std::ofstream o("fathom-limits.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 auto file=[](int maps,const std::string& extra,int outdoor,const std::string& tail="",const std::string& spawnZ="0",const std::string& named=""){std::ostringstream t;t<<"--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|LIMITS|0\n";
  for(int m=0;m<maps;++m){t<<"MAP|"<<m<<"|Map "<<m<<'|'<<m%20*24<<'|'<<m/20*24<<"|12|12|"<<spawnZ<<'|'<<outdoor<<"|6|0.3|"<<(outdoor?"zone_overcast":"industrial_night")<<"|0|0|0|0|0"<<named<<"\nLAYER|"<<m<<"|0|Floor|0|0\n";
   for(int r=0;r<24;++r)t<<"ROW|"<<m<<"|0|"<<r<<'|'<<(outdoor?std::string(24,'.'):r==0||r==23?std::string(24,'#'):"#"+std::string(22,'.')+"#")<<'\n';}
  t<<extra<<tail<<"--- CUSTOM_CAMPAIGN_DATA_END ---\n";return t.str();};
 auto load=[&](const std::string& text,std::string& why)->std::shared_ptr<const CustomCampaign>{try{return loadCustomCampaignText(text,"limits.rmc");}catch(const std::exception& e){why=e.what();return {};}};
 std::string why;
 {const auto c=load(file(300,"",0),why);check(bool(c)&&c->maps.size()==300,"300 maps load "+why);
  if(c){Game g(c);LabAccess::loadLevel(g,299);for(int i=0;i<30;++i)g.update({},dt);const std::string save=LabAccess::encodeSave(g);Game b(c);check(g.level()==299&&LabAccess::decodeSave(b,save)&&b.level()==299,"the last of them is played, saved and loaded");}}
 {std::string rows;while(rows.size()<5'600'000)rows+="# a comment nobody asked for, repeated until the file is about as large as a map file is allowed to be now\n";why.clear();check(bool(load(file(1,rows,0),why)),"a file of 5.6 MB loads "+why);
  rows+=rows;{std::ofstream big("limits-big.rmc",std::ios::binary);big<<file(1,rows,0);}
  bool refused=false;try{loadCustomCampaignFile("limits-big.rmc");}catch(const std::exception&){refused=true;}std::filesystem::remove("limits-big.rmc");check(refused,"one of 11 MB does not");}
 {why.clear();const auto c=load(file(1,"TERRAIN|7|0|0|20|0\nTERRAIN_FLAT|0|0|10|24|-28|1\nTERRAIN_FLAT|14|0|24|24|26|1\n",1),why);check(bool(c),"land from -28 to 26 loads "+why);
  if(c){Game g(c);const float low=g.world().floorHeight(3,12),high=g.world().floorHeight(21,12);check(std::fabs(low+28)<.6f&&std::fabs(high-26)<.6f,"and is that deep and that high ("+n2(low)+", "+n2(high)+")");}}
 {why.clear();const auto c=load(file(1,"STRUCT|0|8|8|16|16|9.5|10|0|5|1\n",1,"","10","|land=0"),why);check(bool(c),"MAP land=0 loads "+why);
  if(c){Game g(c);for(int i=0;i<60;++i)g.update({},dt);auto& p=LabAccess::player(g);check(!g.world().hasTerrain()&&std::fabs(p.z-10)<.05f&&p.grounded,"she starts on the slab, ten metres over nothing ("+n2(p.z)+")");
   p.pos={4,4};float t=0;for(;t<12&&p.health>0;t+=dt)g.update({},dt);check(p.health<=0&&p.z<-15,"and off the edge there is no floor, and an end to it ("+n2(p.z)+" after "+n2(t)+" s)");}}
 {why.clear();const auto c=load(file(1,"TERRAIN|7|0|0|20|0\nSTRUCT|0|8|8|16|16|5.5|6|0|5|1\nSTRUCT|0|8|8|16|16|12|12.5|0|5|1\n",1,"","6"),why);
  if(c){Game g(c);for(int i=0;i<40;++i)g.update({},dt);check(std::fabs(LabAccess::player(g).z-6-g.world().floorHeight(12,12))<.05f,"a start on an upper floor is a start on that floor ("+n2(LabAccess::player(g).z)+")");}else check(false,why);}
 return ok;
}
const bool a=add({.name="fathom-house",.summary="Fathom House played through: dry rooms, a flooding well, a broken window, an airlock, a bell, a save",.standalone=+[]{return play();}});
const bool e=add({.name="fathom-coop",.summary="Fathom House with a host and two guests over a bad line: the well, a late arrival, a guest's bullet, the lock, the bell (fathom-coop.txt)",.needsGpu=false,.standalone=+[]{return together();}});
const bool b=add({.name="fathom-limits",.summary="what a map file may ask for: 300 maps, 5.6 MB, land -28 to 26, no land, a start on an upper floor",.standalone=+[]{return limits();}});
const bool d=add({.name="fathom-look",.summary="pictures of Fathom House from a list of places",.fixtures={"fathom-look"},
 .setup=[](Scene& s){auto& g=s.g();LabAccess::playerCamera(g);LabAccess::bareHands(g);LabAccess::setGod(g,true);s.frames=6;},
 .capture=[](Scene& s,const Frame&){if(s.frame!=4)return;
  // RM_MAP=file.rmc: the same, of any other map (its own heights, from 0). For looking at something before it has a home.
  std::unique_ptr<Game> other;if(const char* map=std::getenv("RM_MAP")){other=std::make_unique<Game>(loadCustomCampaignFile(map));LabAccess::playerCamera(*other);LabAccess::bareHands(*other);LabAccess::setGod(*other,true);other->update({},dt);}
  auto& g=other?*other:s.g();const char* at=std::getenv("RM_VIEWS");std::ifstream in(at?std::string(at):labRoot()+"/lab/fathom-views.txt");std::string l;
  while(std::getline(in,l)){if(l.empty()||l[0]=='#')continue;std::stringstream t(l);std::string name,f;std::getline(t,name,'|');float v[5]{36,40,4,-90,0};for(float& n:v)if(std::getline(t,f,'|'))n=float(std::atof(f.c_str()));
   while(std::getline(t,f,'|')){const size_t e=f.find('=');if(e!=std::string::npos)LabAccess::setState(g,stateId(f.substr(0,e)),std::atoi(f.c_str()+e+1));if(f.starts_with("run="))for(int i=0;i<std::atoi(f.c_str()+4)*60;++i)g.update({},dt);}
   for(int i=0;i<24;++i){put(g,v[0],v[1],v[2],v[3],v[4]);g.update({},dt);}put(g,v[0],v[1],v[2],v[3],v[4]);for(int i=0;i<4;++i)s.renderer->render(g);s.shoot(name);}},
 .metrics=[](Scene& s,Report& r){r.check("the house is there",s.g().chunkCount()==9);}});
}
}
