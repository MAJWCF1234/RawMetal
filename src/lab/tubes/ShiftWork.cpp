// Getting ore out of the rock, and the supervisor's extra jobs (game/ShiftWork.cpp), in the Claim as shipped. work: alone and
// then as a guest over a bad line, by the keys. work-look: the swing in pictures, for a person to say whether it is one.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
namespace retro::lab {
namespace {
constexpr float dt=1/60.f;
int pickIn(Game& g){auto& all=LabAccess::clutter(g);for(size_t i=0;i<all.size();++i)if(all[i].traits&&all[i].traits->digs>0)return int(i);return -1;}
std::vector<int> rockIn(Game& g){std::vector<int> out;auto& all=LabAccess::clutter(g);for(size_t i=0;i<all.size();++i)if(all[i].traits&&all[i].traits->dig>0)out.push_back(int(i));return out;}
// Stand where a person would and look at it.
void face(Game& g,const Clutter& c,float back){auto& p=LabAccess::player(g);p.pos={c.pos.x-.1f,c.pos.y+back};p.z=.02f;const Vec2 d=c.pos-p.pos;p.angle=std::atan2(d.y,d.x);p.pitch=140*std::atan2(c.z+c.height()*.5f-(p.z+p.eye),length(d));}
bool work(){
 namespace fs=std::filesystem;std::ofstream o("work.txt");bool ok=true;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<std::endl;ok&=pass;return pass;};
 const fs::path maps=fs::path(labRoot())/"custom maps",file=maps/"Starter Map.rmc";const auto map=loadCustomCampaignFile(file);int claim=-1;
 for(size_t i=0;i<map->maps.size();++i)if(map->maps[i]->name=="Starter Map / The Claim")claim=int(i);if(!check(claim>=0,"the Claim is on the map"))return false;
 const auto S=[](const char* s){return stateId(s);};
 {auto g=std::make_unique<Game>(map);LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::loadLevel(*g,claim);auto& props=LabAccess::clutter(*g);const auto on=[&](const char* s){return LabAccess::scriptState(*g,stateId(s));};
  const auto run=[&](float s,InputState in={}){for(int i=0;i<int(s/dt);++i)g->update(in,dt);};auto& p=LabAccess::player(*g);p.pos={12,8};p.z=.02f;run(1);
  const auto rock=rockIn(*g);const int pick=pickIn(*g);if(!check(rock.size()==6&&pick>=0,std::to_string(rock.size())+" lumps in the rock, and a pick"))return false;
  bool still=true;for(int i:rock)still&=props[size_t(i)].inRock();check(still,"they stay in it");
  // Every one can be got at: seen from in front, near enough to swing at.
  for(int i:rock){const auto& c=props[size_t(i)];face(*g,c,1.35f);run(.1f);const Point3 eye{p.pos.x,p.pos.y,p.z+p.eye},mid{c.pos.x,c.pos.y,c.z+c.height()*.5f};Point3 way=mid-eye;const float l=std::sqrt(way.x*way.x+way.y*way.y+way.z*way.z);way=way*(1/l);
   const auto hit=LabAccess::trace(*g,eye,way,2.1f);check(hit.kind==ShotKind::Prop&&hit.index==i,"the one at "+std::to_string(c.pos.x)+","+std::to_string(c.pos.y)+" can be hit (kind "+std::to_string(int(hit.kind))+")");}
  face(*g,props[size_t(rock[0])],1.2f);run(.1f);check(LabAccess::inReach(*g)!=rock[0],"a hand does not take one out");
  InputState fire{};fire.fire=true;
  // With the pick, by the key.
  const auto& first=props[size_t(rock[2])];face(*g,first,1.35f);LabAccess::hold(*g,pick);run(.3f);face(*g,first,1.35f);int swings=0;bool was=false;float t=0,low=0,high=0;
  while(first.inRock()&&t<8){g->update(fire,dt);face(*g,first,1.35f);t+=dt;const bool now=g->pickTilt()!=0;swings+=now&&!was;was=now;low=std::min(low,g->pickTilt());high=std::max(high,g->pickTilt());}
  check(!first.inRock()&&swings==3&&LabAccess::held(*g)==pick,"three swings of the pick and it is out, "+std::to_string(t)+" s, and the pick is still in your hands ("+std::to_string(swings)+")");
  check(high>.4f&&low<-.9f,"it goes back over the shoulder and comes down");run(1.5f);
  check(first.z<.3f&&first.pos.y>3.2f&&length(first.pos-p.pos)<3.5f,"it lands at your feet ("+std::to_string(first.pos.x)+","+std::to_string(first.pos.y)+","+std::to_string(first.z)+")");
  LabAccess::hold(*g,-1);run(.2f);face(*g,first,.8f);run(.1f);check(LabAccess::inReach(*g)==rock[2],"and now a hand takes it");
  // The next shift finds it back in the rock, once it has been paid for.
  {auto& c=props[size_t(rock[2])];LabAccess::setState(*g,S("claim_start"),1);run(.3f);c.pos={11,10.4f};c.z=2;c.sleeping=false;run(1);check(c.broken&&on("claim_ore")==15,"in the cart it is worth 15");}
  // ---- the jobs, in the same shift --------------------------------------------------------------------------------------
  float waited=0;while(g->jobNow()<0&&waited<30){run(.1f);waited+=.1f;}
  const auto& jobs=map->jobs;if(!check(jobs.size()==4&&g->jobNow()>=0&&waited>8&&waited<20,"he thinks of something after "+std::to_string(waited)+" s"))return false;
  const auto view=g->opsView();check(view.job==jobs[size_t(g->jobNow())].goal||view.job.find(jobs[size_t(g->jobNow())].goal)==0,"it is on the screen: "+view.job+" "+view.jobClock+" "+view.jobPays);
  check(!g->infoLines().empty(),"and by the blue i");
  const int asked=g->jobNow(),credit=on("company_credit");if(jobs[size_t(asked)].does==S("claim_pad")){int n=0;for(auto& c:props)if(c.model==model::wooden_crate&&n<3){c.pos={4.8f+.7f*float(n++),2.8f};c.z=.1f;c.velocity={};c.sleeping=false;}run(.6f);}   // the pad knows what is on it; nobody can just say so
  else{LabAccess::setState(*g,jobs[size_t(asked)].does,jobs[size_t(asked)].count);run(.2f);}
  check(g->jobNow()<0&&on("job_done")==1&&on("company_credit")==credit+jobs[size_t(asked)].pays,"done, it pays on the spot");
  waited=0;while(g->jobNow()<0&&waited<40){run(.1f);waited+=.1f;}const int next=g->jobNow();check(next>=0&&next!=asked,"the next one is a different one ("+std::to_string(waited)+" s)");
  try{const auto save=LabAccess::encodeSave(*g);auto h=std::make_unique<Game>(map);check(LabAccess::decodeSave(*h,save)&&h->jobNow()==next,"a save keeps it");}catch(const std::exception& e){check(false,std::string("a save keeps it: ")+e.what());for(int m=0;m<int(map->maps.size());++m)for(const auto& c:LabAccess::propsIn(*g,m))if(c.kind==7&&(c.dims[0]<=0||c.dims[1]<=0||c.dims[2]<=0||c.dims[0]>3||c.dims[1]>3||c.dims[2]>3||c.model<0||c.damage<0))o<<"  map "<<m<<" model "<<c.model<<" dims "<<c.dims[0]<<','<<c.dims[1]<<','<<c.dims[2]<<" damage "<<c.damage<<" worth "<<(c.traits?c.traits->worth:-1)<<std::endl;}
  LabAccess::setState(*g,S("job_left"),1);run(1.3f);check(g->jobNow()<0&&on("job_late")==1,"left too long, he takes it back");run(35);check(g->jobNow()<0,"two a shift is what this shift gets");
  LabAccess::setState(*g,S("shift_left"),1);run(2);LabAccess::setState(*g,S("claim_start"),1);run(1);
  check(props[size_t(rock[2])].inRock()&&!props[size_t(rock[2])].broken,"the next shift finds the ore back in the rock");}
 // ---- a guest ---------------------------------------------------------------------------------------------------------------
 {net::LoopbackHub hub;hub.latencyTicks=8;hub.unreliableLossPercent=10;auto a=hub.connect("Hana"),b=hub.connect("Gus");const auto make=[&](net::Session* s){auto g=std::make_unique<Game>(map);LabAccess::customMaps(*g,maps.wstring(),map);g->setNetSession(s);return g;};
  auto host=make(a.get()),gus=make(b.get());InputState none;const auto tick=[&](int n,InputState in={}){for(int i=0;i<n;++i){host->update(none,dt);gus->update(in,dt);}};
  tick(1);{net::HostOptions h;h.mode=net::Mode::Coop;h.map="Starter Map.rmc";std::ifstream in(file,std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(in)),{});h.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(bytes.data()),bytes.size());h.maxPlayers=4;a->host(h);}
  tick(2);b->joinCode(a->lobby().joinCode);for(int i=0;i<1200&&!(gus->match()&&gus->match()->started());++i)tick(1);tick(60);if(!check(gus->match()&&gus->match()->started(),"a guest is in"))return false;
  const Vec2 here=host->chunkOffset(claim);LabAccess::placeSeat(*host,LabAccess::seat(*host),claim,{here.x+7,here.y+8.6f,.05f});LabAccess::placeSeat(*host,LabAccess::seat(*gus),claim,{here.x+12.9f,here.y+7.1f,.05f});
  for(int i=0;i<700&&gus->level()!=claim;++i)tick(1);tick(60);auto& mine=LabAccess::clutter(*gus);auto& theirs=LabAccess::clutter(*host);const int pick=pickIn(*gus);const auto rock=rockIn(*gus);if(!check(gus->level()==claim&&pick>=0&&rock.size()==6,"both are in the Claim"))return false;
  {auto& p=LabAccess::player(*gus);const Vec2 d=mine[size_t(pick)].pos-p.pos;p.angle=std::atan2(d.y,d.x);p.pitch=-60;}InputState use;use.use=true;tick(1,use);tick(30);check(LabAccess::held(*gus)>=0&&mine[size_t(LabAccess::held(*gus))].traits->digs>0,"the guest picks up a pick with E");
  const int which=rock[0];InputState fire;fire.fire=true;int n=0;for(;n<700&&theirs[size_t(which)].inRock();++n){auto& p=LabAccess::player(*gus);const auto& c=mine[size_t(which)];const Vec2 to{c.pos.x-.05f,c.pos.y+1.3f};const Vec2 d=to-p.pos;InputState in;
   if(length(d)>.4f){p.angle=std::atan2(d.y,d.x);in.forward=true;}else{const Vec2 v=c.pos-p.pos;p.angle=std::atan2(v.y,v.x);p.pitch=140*std::atan2(c.z+c.height()*.5f-(p.z+p.eye),length(v));in=fire;}tick(1,in);}
  {const auto& p=LabAccess::player(*gus);o<<"  the guest stands at "<<p.pos.x<<','<<p.pos.y<<" ore at "<<mine[size_t(which)].pos.x<<','<<mine[size_t(which)].pos.y<<" dug here "<<mine[size_t(which)].dug<<" there "<<theirs[size_t(which)].dug<<" held "<<LabAccess::held(*gus)<<" id "<<mine[size_t(which)].netId<<" / "<<theirs[size_t(which)].netId<<std::endl;}
  check(!theirs[size_t(which)].inRock(),"and gets a lump out of the host's rock ("+std::to_string(float(n)*dt)+" s)");tick(150);
  check(!mine[size_t(which)].inRock()&&length(mine[size_t(which)].pos-theirs[size_t(which)].pos)<.25f&&std::fabs(mine[size_t(which)].z-theirs[size_t(which)].z)<.2f,"both see it lie in the same place");
  LabAccess::setState(*host,S("claim_start"),1);for(int i=0;i<1500&&host->jobNow()<0;++i)tick(1);tick(40);check(host->jobNow()>=0&&gus->jobNow()==host->jobNow()&&gus->opsView().job==host->opsView().job&&!gus->infoLines().empty(),"the guest is asked for the same job: "+gus->opsView().job);}
 return ok;
}
const bool rules=add({.name="work",.summary="ore out of the rock with a pick, and the supervisor's jobs: alone, saved, and as a guest (work.txt)",.needsGpu=false,.standalone=work});
const bool looks=add({.name="work-look",.summary="the pick, the swing and a job on the screen, in pictures",.fixtures={"work-look"},
 .setup=[](Scene& s){auto& g=s.g();LabAccess::playerCamera(g);LabAccess::bareHands(g);auto& p=LabAccess::player(g);p.pos={16.6f,6.4f};p.z=.02f;p.angle=-kPi*.5f;p.pitch=-12;},
 .step=[](Scene& s,float){auto& g=s.g();auto& all=LabAccess::clutter(g);const auto rock=rockIn(g);if(s.frame==30)LabAccess::setState(g,stateId("claim_start"),1);
  if(s.frame>=60&&s.frame<220&&rock.size()>2){face(g,all[size_t(rock[2])],1.35f);if(s.frame==60)LabAccess::hold(g,pickIn(g));}
  if(s.frame==100||s.frame==142||s.frame==184)g.swingPick();if(s.frame==230){LabAccess::setState(g,stateId("job_left"),70);LabAccess::setState(g,stateId("job_now"),2);}},
 .capture=[](Scene& s,const Frame&){for(const auto& [f,name]:std::map<int,const char*>{{50,"the face"},{95,"pick in hand"},{108,"back"},{114,"coming down"},{118,"on the rock"},{130,"coming up"},{215,"out"},{300,"a job"}})if(s.frame==f)s.shoot(name);},
 .metrics=[](Scene& s,Report& r){r.check("one lump is out",[&]{for(int i:rockIn(s.g()))if(!LabAccess::clutter(s.g())[size_t(i)].inRock())return true;return false;}());r.check("a job is on",s.g().jobNow()>=0);}});
}
}
