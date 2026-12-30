// A whole shift of Operations in the Claim (the Starter Map as shipped), four people over a bad line: 130 ms each way and
// one packet in seven lost. Nobody is moved by the test once the clock starts. Each one looks at their own screen, walks
// with the keys and presses E, like a person who has read the sign. shift-sim.txt says what every screen thought at the end.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "world/CustomCampaign.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>
namespace retro::lab {
namespace {
std::string n1(double v,int d=1){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Hand {
 std::unique_ptr<net::Session> line;std::unique_ptr<Game> g;std::string name;bool medic=false;
 int wants=-1,trips=0;float busy=0,stuck=0;bool pressed=false;Vec2 last{};std::vector<int> bad;
 int slot()const{return LabAccess::seat(*g);}
 Vec2 at()const{return g->player().pos;}
};
bool shift(){
 namespace fs=std::filesystem;std::ofstream o("shift-sim.txt");bool ok=true;constexpr float dt=1/60.f;
 const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();return pass;};
 const fs::path maps=fs::path(labRoot())/"custom maps",file=maps/"Starter Map.rmc",saves=fs::current_path()/"shift-saves";std::error_code ec;fs::remove_all(saves,ec);fs::create_directories(saves,ec);
 const auto map=loadCustomCampaignFile(file);int claim=-1;for(size_t i=0;i<map->maps.size();++i)if(map->maps[i]->name=="Starter Map / The Claim")claim=int(i);if(!check(claim>=0,"the Claim is on the map"))return false;
 net::LoopbackHub hub;hub.latencyTicks=8;hub.unreliableLossPercent=15;std::vector<Hand> all;InputState still;
 const auto join=[&](const char* name){Hand h;h.name=name;h.line=hub.connect(name);h.g=std::make_unique<Game>(map);LabAccess::customMaps(*h.g,maps.wstring(),map);h.g->setSaveDirectory(saves.wstring());h.g->setNetSession(h.line.get());all.push_back(std::move(h));};
 for(const char* n:{"Hana","Gus","Tam","Ros"})join(n);
 const auto tick=[&](int n){for(int i=0;i<n;++i)for(auto& h:all)if(h.g)h.g->update(still,dt);};
 const auto until=[&](float s,auto done){for(int i=0,n=int(s/dt);i<n&&!done();++i)tick(1);return done();};
 tick(1);{net::HostOptions h;h.mode=net::Mode::Coop;h.map="Starter Map.rmc";std::ifstream in(file,std::ios::binary);const std::string b((std::istreambuf_iterator<char>(in)),{});h.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(b.data()),b.size());h.maxPlayers=4;all[0].line->host(h);}
 tick(2);for(size_t i=1;i<all.size();++i){all[i].line->joinCode(all[0].line->lobby().joinCode);until(20,[&]{return all[i].g->match()&&all[i].g->match()->started();});}
 tick(90);Game& host=*all[0].g;const auto S=[](const char* s){return stateId(s);};const auto on=[&](const Game& g,const char* s){return LabAccess::scriptState(g,stateId(s));};
 bool in=true;for(auto& h:all)in&=h.g->match()&&h.g->match()->started()&&h.slot()>=0;if(!check(in&&host.crewRule(),"four people are in over the bad line"))return false;
 const Vec2 here=host.chunkOffset(claim);for(size_t i=0;i<all.size();++i)LabAccess::placeSeat(host,all[i].slot(),claim,{here.x+7+1.2f*float(i),here.y+8.6f,.05f});
 check(until(12,[&]{for(auto& h:all)if(h.g->level()!=claim)return false;return true;}),"all four walk into the Claim");tick(60);
 // Four lumps somebody has already carried out of the gallery; without them the face alone is eighty and nobody could win.
 int out=0;for(auto& c:LabAccess::clutter(host))if(c.traits&&c.traits->worth>=25){c.pos={12.6f+.9f*float(out),6.6f+.5f*float(out%2)};c.z=.05f;c.velocity={};c.vz=0;c.sleeping=false;++out;}
 LabAccess::medkits(*all[1].g)=3;all[1].medic=true;LabAccess::setState(host,S("claim_start"),1);tick(30);LabAccess::setState(host,S("shift_left"),100);
 check(on(host,"shift_on")==1,"the clock is running");
 // ---- everybody works -------------------------------------------------------------------------------------------------------
 const Vec2 cart{11,10.4f},bed{3.3f,20.4f};float worstMs=0,totalMs=0;int ticks=0,mended=0;bool gusDown=false,tamDown=false,fetched=false;double gap=0;int gaps=0;float widest=0;
 const auto steer=[&](Hand& h,Vec2 to,float close,InputState& in){const Vec2 d=to-h.at();Player& p=LabAccess::player(*h.g);p.angle=std::atan2(d.y,d.x);if(length(d)<=close)return true;in.forward=true;
  if(length(h.at()-h.last)<.004f)h.stuck+=dt;else h.stuck=std::max(0.f,h.stuck-dt);h.last=h.at();if(h.stuck>.4f){in.right=true;if(h.stuck>1.1f)h.stuck=0;}return false;};
 const auto toBed=[&](Hand& h,InputState& in){const Vec2 p=h.at();if(p.y<12.4f)return steer(h,{7.4f,12.8f},.3f,in)&&false;if(p.y<18.6f)return steer(h,{7.4f,19.2f},.3f,in)&&false;return steer(h,bed,.5f,in);};
 const auto think=[&](Hand& h)->InputState{InputState in{};Game& g=*h.g;auto& props=LabAccess::clutter(g);if(g.dead()||g.crewWatching()||g.level()!=claim){h.wants=-1;return in;}
  h.busy-=dt;const bool may=h.busy<=0;const auto press=[&]{if(may&&!h.pressed){in.use=true;h.pressed=true;h.busy=.55f;}else h.pressed=false;};if(h.busy>0)h.pressed=false;
  // Somebody is on the floor. The medic mends them, or takes hold and drags.
  if(h.medic){if(g.crewDragging()>=0){toBed(h,in);return in;}
   for(const auto& r:g.remotePlayers()){const auto how=g.crewState(r.slot);if(r.slot==all[3].slot())continue;   // Ros is for the units, and this one mends people faster than they can bleed
    if((how!=Game::CrewState::Hurt&&how!=Game::CrewState::Down)||(how==Game::CrewState::Hurt&&g.medkits()<1))continue;
    if(g.holdingClutter()){press();return in;}const Vec2 at{r.position.x,r.position.y};if(steer(h,at,1.0f,in)||g.nearbyCrew()==r.slot)in.forward=false,press();return in;}}
  if(g.holdingClutter()){if(steer(h,cart,1.45f,in)){press();if(in.use){++h.trips;h.wants=-1;}}return in;}
  if(h.wants>=0&&(h.wants>=int(props.size())||props[size_t(h.wants)].broken||props[size_t(h.wants)].pinned))h.wants=-1;
  if(h.wants<0){float best=1e9f;for(int i=0;i<int(props.size());++i){const auto& c=props[size_t(i)];if(c.broken||c.inRock()||!c.traits||c.traits->worth<=0||c.pos.y>9||std::count(h.bad.begin(),h.bad.end(),i)>1)continue;
    bool taken=false;for(const auto& other:all)taken|=&other!=&h&&other.g&&other.wants==i;if(taken)continue;if(const float d=length(c.pos-h.at());d<best)best=d,h.wants=i;}h.stuck=0;}
  if(h.wants<0){steer(h,{8.5f,9.f},.6f,in);return in;}
  if(steer(h,props[size_t(h.wants)].pos,.95f,in)){const int near_=LabAccess::inReach(g);if(near_>=0&&may&&!h.pressed){press();}else if(may)press();if(h.stuck>2)h.bad.push_back(h.wants),h.wants=-1;}
  return in;};
 while(on(host,"shift_on")==1&&ticks<int(120/dt)){const float t=float(ticks)*dt;
  if(ticks==int(12/dt))LabAccess::hurtSeat(host,all[2].slot(),500);
  if(ticks==int(22/dt))LabAccess::hurtSeat(host,all[3].slot(),500);
  if(ticks==int(22/dt)+4)LabAccess::setState(host,stateId("crew_t_"+std::to_string(all[3].slot())),1),LabAccess::crewClock(host,all[3].slot())=.02f;   // they bled for a minute; we have not got one
  tamDown|=host.crewState(all[2].slot())==Game::CrewState::Hurt;if(tamDown&&!mended&&host.crewState(all[2].slot())==Game::CrewState::Fit&&t>12.1f)mended=ticks;
  gusDown|=all[3].g->dead();fetched|=host.crewFetching();
  std::vector<InputState> keys;for(auto& h:all)keys.push_back(think(h));
  for(size_t i=0;i<all.size();++i){const auto a=std::chrono::steady_clock::now();all[i].g->update(keys[i],dt);const float ms=std::chrono::duration<float,std::milli>(std::chrono::steady_clock::now()-a).count();if(!i&&ticks>60)worstMs=std::max(worstMs,ms),totalMs+=ms;}
  if(ticks%30==0)for(size_t i=1;i<all.size();++i){const auto& me=*all[i].g;
   for(size_t k=0;k<all.size();++k){if(k==i)continue;for(const auto& r:all[k].g->remotePlayers())if(r.slot==all[i].slot()){const float d=length(Vec2{r.position.x,r.position.y}+all[k].g->chunkOffset(all[k].g->level())-me.player().pos-me.chunkOffset(me.level()));gap+=d;++gaps;widest=std::max(widest,d);}}}
  if(ticks%600==0){o<<"  "<<n1(t,0)<<" s:";for(auto& h:all)o<<' '<<h.name<<' '<<n1(h.at().x)<<','<<n1(h.at().y)<<" trips "<<h.trips<<(h.g->holdingClutter()?" carrying":"")<<" state "<<int(host.crewState(h.slot()))<<';';o<<" ore "<<on(host,"claim_ore")<<'\n';o.flush();}
  if(t>28&&on(host,"shift_left")>4)LabAccess::setState(host,S("shift_left"),3);   // the work is done; nobody has to watch the clock
  ++ticks;}
 for(int i=0;i<900;++i){tick(1);fetched|=host.crewFetching();}   // the whistle has gone; the units walk in and carry Ros to the bed
 int trips=0;for(auto& h:all)trips+=h.trips;const int ore=on(host,"claim_ore");
 check(tamDown&&mended>0,"Tam was hurt, and Gus got to them with a medkit"+(mended?" ("+n1(mended*dt-12)+" s)":std::string{}));
 check(gusDown&&!all[3].g->dead()&&host.crewState(all[3].slot())==Game::CrewState::Fit,"Ros went down and is on their feet again");
 check(fetched,"and it was the collection units who came for them");
 check(trips>=6&&ore>=100,std::to_string(trips)+" trips to the cart, "+std::to_string(ore)+" ore");
 check(on(host,"shift_on")==0&&on(host,"shift_made")==1,"the shift ended on a met quota");
 for(auto& h:all){if(&h==&all[0])continue;std::string differs;for(const char* s:{"claim_ore","shift_on","shift_made","shift_warned","shift_total","shift_number","company_credit"})if(on(*h.g,s)!=on(host,s))differs+=std::string(" ")+s+" "+std::to_string(on(*h.g,s))+"/"+std::to_string(on(host,s));
  int lumps=0;const auto& mine=LabAccess::clutter(*h.g);const auto& theirs=LabAccess::clutter(host);for(size_t i=0;i<std::min(mine.size(),theirs.size());++i)if(theirs[i].traits&&theirs[i].traits->worth>0){if(mine[i].broken!=theirs[i].broken||(!mine[i].broken&&length(mine[i].pos-theirs[i].pos)>.35f))++lumps;}
  check(differs.empty()&&lumps==0,h.name+"'s screen agrees with the host's"+(differs.empty()?"":":"+differs)+(lumps?", "+std::to_string(lumps)+" lumps are somewhere else":""));}
 check(gaps&&gap/gaps<.9&&widest<4,"where people look to be and where they are: "+n1(gap/std::max(1,gaps),2)+" m apart on average, "+n1(widest,2)+" at worst");
 o<<"  the host's frame: "<<n1(totalMs/std::max(1,ticks-60),2)<<" ms on average, "<<n1(worstMs)<<" at worst\n";
 // ---- and somebody pulls the plug with their hands full ----------------------------------------------------------------------
 LabAccess::setState(host,S("claim_start"),1);tick(40);check(on(host,"shift_on")==1&&on(host,"claim_ore")==0,"a second shift, with the ore back at the face");
 for(auto& h:all){int home=0;for(const auto& c:LabAccess::clutter(*h.g))home+=c.traits&&c.traits->worth>0&&!c.broken&&c.pos.x>1&&c.pos.x<23&&c.pos.y>1&&c.pos.y<23;check(home==14,h.name+" sees "+std::to_string(home)+" of the 14 lumps back in the mine");}
 int full=-1;for(auto& h:all)h.wants=-1;for(int i=0;i<int(30/dt)&&full<0;++i){std::vector<InputState> keys;for(auto& h:all)keys.push_back(&h==&all[3]?think(h):InputState{});for(size_t k=0;k<all.size();++k)all[k].g->update(keys[k],dt);if(all[3].g->holdingClutter()&&i%7==6)full=LabAccess::held(*all[3].g);}
 if(full<0){const auto& h=all[3];o<<"  Ros is at "<<n1(h.at().x)<<','<<n1(h.at().y)<<" wanting "<<h.wants<<" dead "<<h.g->dead()<<" bad "<<h.bad.size()<<';';for(const auto& c:LabAccess::clutter(*h.g))if(c.traits&&c.traits->worth>0)o<<' '<<n1(c.pos.x)<<','<<n1(c.pos.y)<<(c.broken?"x":"")<<(c.pinned?"p":"");o<<'\n';}
 if(check(full>=0,"Ros picks a lump up")){tick(20);all[3].g->setNetSession(nullptr);all[3].line->leave();all[3].g.reset();all[3].line.reset();tick(240);
  const auto& c=LabAccess::clutter(host)[size_t(full)];check(host.remotePlayers().size()>=2&&!c.broken&&c.z<1.1f&&length(c.velocity)<.3f,"and is gone: what they carried is on the floor ("+n1(c.z,2)+" m up)");
  all[2].wants=full;bool again=false;for(int i=0;i<int(25/dt)&&!again;++i){std::vector<InputState> keys;for(auto& h:all)keys.push_back(&h==&all[2]?think(h):InputState{});for(size_t k=0;k<3;++k)all[k].g->update(keys[k],dt);again=all[2].g->holdingClutter();}
  check(again,"and somebody else can pick it up");}
 for(auto& h:all)if(h.g)h.g->setNetSession(nullptr);fs::remove_all(saves,ec);return ok;
}
const bool registered=add({.name="shift-sim",.summary="a whole Operations shift in the Claim, four people over a bad line, played by hand (shift-sim.txt)",.needsGpu=false,.standalone=[]{return shift();}});
}
}
