#include "Game.h"
#include "../net/Match.h"
#include "../world/ModelIds.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
// What happens to a crew between shifts, and when there is nobody left to have one (the rest of the rules: Operations.cpp).
//
//   crew_fetch        seconds the collection units still need. They bring everybody back to a med bay.
//   crew_fetch_cost   and it was the whole crew, so somebody is writing a warning
//   shift_over        seconds the GAME OVER card stays up
//   shift_total       everything ever paid in on this run
//   shift_short       somebody left this shift lying down. Coming back in through the door does not cure that.
//   who/SEAT          the name in that seat, as a number, so pockets find their owner when a run is reopened
namespace retro {
namespace {
constexpr StateId FetchLeft=stateId("crew_fetch"),FetchCost=stateId("crew_fetch_cost"),OverLeft=stateId("shift_over"),Total=stateId("shift_total"),Short=stateId("shift_short");
constexpr StateId On=stateId("shift_on"),Left=stateId("shift_left"),Number=stateId("shift_number"),Warned=stateId("shift_warned"),Made=stateId("shift_made");
constexpr float FetchSeconds=9,DragFrom=5.5f,DragSpeed=1.5f,OverSeconds=9;
StateId whoState(int seat){return stateId("who/"+std::to_string(seat));}
StateId crewState_(int seat){return stateId("crew_c_"+std::to_string(seat));}
int nameNumber(const std::string& name){std::uint32_t h=2166136261u;for(unsigned char c:name){h^=c;h*=16777619u;}return int(h&0x7fffffffu)|1;}
std::string counted(int n,const char* one){return std::to_string(n)+" "+one+(n==1?"":"S");}
}

bool Game::crewMustWait()const{
 if(!crewRule()||!m_customCampaign->shift.on)return false;const auto& s=m_customCampaign->shift;
 if(s.lost&&state(s.lost))return true;if(!state(On))return false;if(state(Short))return true;
 for(int i=0;i<CrewPractice;++i)if(crewState(i)==CrewState::Down)return true;return false;
}
void Game::crewWait(int id){if(id<0||id>=CrewPractice||!opsHost())return;setState(crewState_(id),3);order({CrewOrder::Kind::Bench,id,m_level,{},0});}
bool Game::crewFetching()const{return state(FetchLeft)>0;}

// The nearest med bay to somebody, power or no power: the units bring their own. False without one on any map.
bool Game::bayFor(int level,Vec2 from,int& bayLevel,Point3& at)const{
 if(!m_customCampaign)return false;float best=1e30f;bool found=false;
 for(int l=0;l<chunkCount();++l){const auto& map=m_customCampaign->maps[size_t(l)];if(!map)continue;
  for(const auto& s:map->stations){if(s.kind!=Station::Kind::MedBay)continue;const Vec2 w=s.position+chunkOffset(l);const float d=length(w-from)+(l==level?0.f:12.f);
   if(d>=best)continue;best=d;found=true;bayLevel=l;at={w.x,w.y,(l==m_level?m_world:m_chunks[size_t(l)].world).floorHeight(s.position.x,s.position.y)};}}
 return found;
}
void Game::startFetch(bool cost){
 if(state(FetchLeft)>0)return;m_fetchClock=FetchSeconds;setState(FetchLeft,int(std::ceil(FetchSeconds)));setState(FetchCost,cost?1:0);
 tellAll(cost?"NOBODY IS LEFT STANDING. COLLECTION UNITS SENT.":"SHIFT OVER. COLLECTION UNITS ARE BRINGING BACK WHO IS LEFT.",5);
 if(cost)shiftSay(ShiftSay::When::Fetch,state(Number)-1,2);   // nobody is up to hear the first two seconds of it
}
void Game::endFetch(){
 const bool cost=state(FetchCost)!=0;setState(FetchLeft,0);setState(FetchCost,0);m_fetchClock=0;int placed=0;
 for(const auto& m:crew()){if(m.practice||(m.state!=CrewState::Down&&m.state!=CrewState::Waiting))continue;
  int level=m.level;Point3 to=m.at;
  if(bayFor(m.level,{m.at.x,m.at.y},level,to)){const World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const Vec2 o=chunkOffset(level),bed=Vec2{to.x,to.y}-o;
   for(int k=placed;k<placed+48;++k){const float a=float(k)*2.39996f,r=1.05f+.05f*float(k-placed)+.03f*float(placed);const Vec2 p=bed+Vec2{std::cos(a),std::sin(a)}*r;
    if(p.x<.4f||p.y<.4f||p.x>23.6f||p.y>23.6f)continue;const float z=w.floorHeight(p.x,p.y);
    if(std::fabs(z-to.z)>.4f||!w.fits(p.x,p.y,z,Player::StandingHeight,false)||!w.rayClear(bed,to.z+1.4f,p,z+1.4f))continue;to={p.x+o.x,p.y+o.y,z};break;}
   ++placed;}
  crewClear(m.id);order({CrewOrder::Kind::Move,m.id,level,to,0});order({CrewOrder::Kind::Raise,m.id,level,to,100});}
 if(cost&&m_customCampaign->shift.on)endShift(true);
}

// The clock ran out, or there is nobody left to watch it.
void Game::endShift(bool allDown){
 const auto& s=m_customCampaign->shift;const bool working=state(On)!=0;const int brought=working?state(s.counts):0;
 setState(On,0);setState(s.start,0);setState(Short,0);sound(Sound::Exit,.6f,.8f);
 if(working)setState(Total,std::clamp(state(Total)+brought,0,1000000000));
 const bool met=working&&brought>=s.quota;setState(Made,met?1:0);
 if(met)setState(s.credit,std::clamp(state(s.credit)+brought,0,100000));
 const std::string paid=met?"QUOTA MET. "+std::to_string(brought)+" "+s.called+" TO SPEND AT THE COMPANY STORE":"QUOTA MISSED";
 if(met&&!allDown){tellAll("SHIFT OVER / "+paid,6);shiftSay(ShiftSay::When::Met,state(Number)-1,3);}
 else{const int warned=state(Warned)+1;setState(Warned,warned);
  if(warned<s.warnings)tellAll(std::string(allDown?"PATCHED UP AND SENT BACK / ":"SHIFT OVER / ")+(allDown&&!working?std::string():paid+". ")+"WARNING "+std::to_string(warned)+" OF "+std::to_string(s.warnings),6),shiftSay(ShiftSay::When::Missed,warned-1,3);
  else{tellAll(allDown?"PATCHED UP / THAT WAS YOUR LAST WARNING":"SHIFT OVER / THAT WAS YOUR LAST WARNING",6);m_lostClock=0;if(s.lost){setState(s.lost,1);shiftSay(ShiftSay::When::Lost,0,1.6f);}else startOver();return;}}
 m_runDue=true;
 if(!allDown)for(const auto& m:crew())if(!m.practice&&(m.state==CrewState::Down||m.state==CrewState::Waiting)){startFetch(false);break;}
}
void Game::startOver(){if(state(OverLeft)<=0){m_overClock=OverSeconds;setState(OverLeft,int(OverSeconds));sound(Sound::Exit,.8f,.5f);shiftSay(ShiftSay::When::Over,0,1.8f);}}

// Once a frame, on whoever decides. True when the run was thrown away under us.
bool Game::updateRun(float dt,int up,int people){
 const auto& s=m_customCampaign->shift;const bool lost=s.on&&s.lost&&state(s.lost);
 if(const int left=state(OverLeft);left>0){if(int(std::ceil(m_overClock))!=left)m_overClock=float(left);m_overClock-=dt;setState(OverLeft,std::max(0,int(std::ceil(m_overClock))));
  if(m_overClock>0)return false;forgetRun();order({CrewOrder::Kind::Fresh});return true;}
 if(const int left=state(FetchLeft);left>0){
  if(int(std::ceil(m_fetchClock))!=left)m_fetchClock=float(left);m_fetchClock-=dt;
  // Down the floor behind whichever of them has you, as far as the furniture allows. The lights are out before the walls are.
  if(m_fetchClock<DragFrom)for(const auto& m:crew()){int bl=0;Point3 bay{};if(m.practice||m.state!=CrewState::Down||crewDragger(m.id)>=0||!bayFor(m.level,{m.at.x,m.at.y},bl,bay))continue;
   const Vec2 way=Vec2{bay.x-m.at.x,bay.y-m.at.y};if(length(way)<1.2f)continue;const Vec2 o=chunkOffset(m.level),p=Vec2{m.at.x,m.at.y}+normalized(way)*(DragSpeed*std::clamp(DragFrom-m_fetchClock,.1f,1.f)*dt)-o;const World& w=friendlyWorld(m.level);
   if(p.x<.4f||p.y<.4f||p.x>23.6f||p.y>23.6f)continue;const float z=w.supportBelow(p.x,p.y,m.at.z+.3f);
   if(!std::isfinite(z)||std::fabs(z-m.at.z)>.3f||!w.fits(p.x,p.y,z,.6f,false)||w.doorBlocks(p.x,p.y,z,.6f))continue;
   order({CrewOrder::Kind::Move,m.id,m.level,{p.x+o.x,p.y+o.y,z},0});}
  if(m_fetchClock<=0)endFetch();else setState(FetchLeft,int(std::ceil(m_fetchClock)));
  return false;}
 if(lost){
  // Nobody is coming with a stretcher this time. The last one standing wins, for what it is worth, and so does whoever outlasts him.
  m_lostClock+=dt;const bool time=s.chase>0&&m_lostClock>=s.chase;
  if(people>0&&(up==0||(m_match&&people>1&&up<=1)||time)){
   bool outlived=false;for(const auto& m:crew())if(!m.practice&&(m.state==CrewState::Fit||m.state==CrewState::Hurt))tellAll((m_match&&m.id>=0&&m.id<net::MaxSlots?m_match->m_slots[size_t(m.id)].name:m.name)+(m.name=="YOU"&&!m_match?" CLOCK OUT ALIVE.":" CLOCKS OUT ALIVE. TELL THE NEXT CREW."),7),outlived=true;
   startOver();if(outlived)shiftSay(ShiftSay::When::Outlast,0,2);}
  return false;}
 if(people>0&&up==0){
  int l=0;Point3 at{};const bool bay=bayFor(m_level,m_player.pos+chunkOffset(m_level),l,at);
  if(bay&&(m_match||(s.on&&state(On)))){startFetch(true);return false;}
  // No bed anywhere on these maps. Then it is a new crew, or the death screen for somebody on their own.
  if(m_match){if(m_huntOver<=0){m_huntOver=6;tellAll("NOBODY IS LEFT STANDING. A NEW CREW IS ON ITS WAY.",6);}else if((m_huntOver-=dt)<=0){m_huntOver=0;order({CrewOrder::Kind::Fresh});return true;}}
  return false;}
 m_huntOver=0;
 if(!s.on||!state(On))for(const auto& m:crew())if(!m.practice&&m.state==CrewState::Waiting){startFetch(false);break;}
 if(m_runDue&&s.on&&!state(On)){m_runDue=false;saveRun();}
 return false;
}

// The units themselves are only for looking at: every machine walks its own to the same places.
void Game::updateFetchers(float dt){
 const int left=state(FetchLeft);if(left<=0){m_fetchers.clear();m_fetchSeen=0;return;}
 if(int(std::ceil(m_fetchSeen))!=left)m_fetchSeen=float(left);m_fetchSeen=std::max(0.f,m_fetchSeen-dt);
 const Vec2 here=chunkOffset(m_level);const World& w=m_world;
 const skinbot::Ground ground=[&](float x,float y,float from){const float z=w.supportBelow(x,y,from);return std::isfinite(z)?z:from;};
 for(const auto& m:crew()){if(m.practice||m.state!=CrewState::Down||m.level!=m_level||m_fetchers.size()>4)continue;
  int bl=0;Point3 bay{};if(!bayFor(m.level,{m.at.x,m.at.y},bl,bay))continue;
  const Vec2 at=Vec2{m.at.x,m.at.y}-here;Vec2 way=Vec2{bay.x,bay.y}-here-at;way=length(way)>.3f?normalized(way):Vec2{1,0};
  auto f=std::find_if(m_fetchers.begin(),m_fetchers.end(),[&](const auto& q){return q.who==m.id;});
  if(f==m_fetchers.end()){
   // From the side the bed is on if there is room, from wherever there is if not.
   Vec2 best=at+way*1.3f;float far=0;for(int k=0;k<12;++k){const float a=float((k+1)/2)*(k&1?.52f:-.52f);const Vec2 d{way.x*std::cos(a)-way.y*std::sin(a),way.x*std::sin(a)+way.y*std::cos(a)};
    float r=1.2f;for(;r<5.f;r+=.2f){const Vec2 p=at+d*(r+.2f);if(p.x<.9f||p.y<.9f||p.x>23.1f||p.y>23.1f||!w.fits(p.x,p.y,ground(p.x,p.y,m.at.z+.4f),1.f,false)||!w.rayClear(at,m.at.z+.6f,p,m.at.z+.6f))break;}
    if(r>far+.6f){far=r;best=at+d*r;}}
   Fetcher made;made.who=m.id;made.walker.curse.on=false;const Vec2 face=at-best;made.walker.place(best.x,best.y,std::atan2(face.x,face.y),ground,m.at.z+.4f);m_fetchers.push_back(made);f=m_fetchers.end()-1;}
  auto& walker=f->walker;// It turns round before it pulls, and it hurries. At its own pace the crew overtook it, on their backs.
  walker.paceScale=1.8f;const Vec2 to=m_fetchSeen>DragFrom+1.2f?at+normalized(Vec2{walker.x,walker.y}-at+way*.01f)*.95f:at+way*1.9f;const auto feet=walker.feet;
  const skinbot::W goal{to.x,to.y,m.at.z};const bool there=length(to-Vec2{walker.x,walker.y})<.12f;walker.update(dt,ground,{},there?nullptr:&goal);
  for(size_t i=0;i<feet.size();++i)if(!feet[i].planted()&&walker.feet[i].planted())soundAt(Sound::SkinbotBlade,{walker.feet[i].at.x,walker.feet[i].at.y,walker.z},.5f,.9f+.05f*float(i));}
}

// ----- A run that outlives the evening -----
// The host's game, saved whole when a shift is over; read back for what is a state, and for the host's own pack. The maps
// themselves start as they always do. There is no lobby to hand over and no half a shift to argue about.
std::filesystem::path Game::runFile(const CustomCampaign& campaign)const{
 if(m_saveDirectory.empty())return {};return std::filesystem::path(m_saveDirectory)/(L"run-"+std::filesystem::path(campaign.sourceFile).stem().wstring()+L".rms");
}
std::string Game::runLabel(const CustomCampaign& campaign)const{
 std::error_code ec;const auto path=runFile(campaign);if(path.empty()||!std::filesystem::is_regular_file(path,ec))return {};auto label=path;label+=L".label";
 std::ifstream in(label);std::string text;std::getline(in,text);return text.empty()?std::string("A SAVED RUN"):text;
}
void Game::saveRun(){
 if(!m_match||!m_customCampaign||m_saveDirectory.empty())return;const auto path=runFile(*m_customCampaign);
 try{const auto put=[](const std::filesystem::path& to,const std::string& data){std::filesystem::create_directories(to.parent_path());auto part=to;part+=L".tmp";
   {std::ofstream out(part,std::ios::binary|std::ios::trunc);out.write(data.data(),std::streamsize(data.size()));out.flush();if(!out)throw std::runtime_error("write failed");}std::filesystem::rename(part,to);};
  put(path,encodeSave());auto label=path;label+=L".label";const int w=state(Warned);put(label,"SHIFT "+std::to_string(state(Number))+", "+(w?counted(w,"WARNING"):std::string("NO WARNINGS")));
  tellAll("THE RUN IS SAVED. THE HOST CAN OPEN IT AGAIN.",4);
 }catch(const std::exception&){tellAll("THE RUN COULD NOT BE SAVED ON THE HOST'S DISK",5);}
}
void Game::forgetRun(){
 if(!m_match||!m_customCampaign)return;std::error_code ec;const auto path=runFile(*m_customCampaign);if(path.empty())return;auto label=path;label+=L".label";std::filesystem::remove(path,ec);std::filesystem::remove(label,ec);
}
bool Game::resumeRun(){
 m_runPockets.clear();if(!m_customCampaign)return false;const auto path=runFile(*m_customCampaign);std::ifstream in(path,std::ios::binary);if(path.empty()||!in)return false;
 const std::string data((std::istreambuf_iterator<char>(in)),{});auto held=std::make_unique<Game>();Game& was=*held;
 if(!prepareLoad(data,was)||was.m_customCampaignKey!=m_customCampaignKey){tellAll("THE SAVED RUN DOES NOT FIT THIS MAP ANY MORE. A NEW ONE THEN.",6);return false;}
 // Each pocket is kept under its owner's name until they turn up, wherever they sit this time.
 for(int i=0;i<CrewPractice;++i){const int who=was.state(whoState(i));for(const auto* t:goods())if(const int n=was.goodsCarried(i,t->id)){if(who)m_runPockets[who].push_back({t->id,n});was.setState(stateId("bag/"+std::to_string(i)+"/"+std::to_string(t->id)),0);}
  was.setState(whoState(i),0);}
 for(const auto& v:was.m_states)setState(v.id,v.value);
 // The maps are as they were built, so nothing is sitting in a charger, whatever the numbers remember.
 for(int l=0;l<chunkCount();++l){const auto& map=m_customCampaign->maps[size_t(l)];if(!map)continue;
  for(size_t i=0;i<map->stations.size();++i){const auto& s=map->stations[i];setState(stateId("seat/"+std::to_string(l)+"/"+std::to_string(i)),0);if(s.kind==Station::Kind::Socket&&s.sets)setState(s.sets,0);}}
 for(int i=0;i<CrewSeats;++i)crewClear(i);for(StateId id:{FetchLeft,FetchCost,OverLeft,Short,On,Left})setState(id,0);
 m_player.pools=was.m_player.pools;m_medkits=was.m_medkits;m_questItems=was.m_questItems;m_shotgunOwned=was.m_shotgunOwned;m_player.health=100;m_runDue=false;
 return true;
}
void Game::seatPockets(){
 if(!m_match||!opsHost()||!crewRule())return;
 for(int i=0;i<CrewPractice&&i<net::MaxSlots;++i){const auto& s=m_match->m_slots[size_t(i)];if(!s.used||s.name.empty())continue;const int who=nameNumber(s.name);if(state(whoState(i))!=who)setState(whoState(i),who);
  const auto kept=m_runPockets.find(who);if(kept==m_runPockets.end())continue;
  for(const auto& [item,n]:kept->second){const StateId bag=stateId("bag/"+std::to_string(i)+"/"+std::to_string(item));setState(bag,std::min(9,state(bag)+n));}m_runPockets.erase(kept);}
}
void Game::runView(OpsView& v)const{
 if(!m_customCampaign)return;const int left=state(OverLeft);v.over=left>0;if(v.over){const auto& s=m_customCampaign->shift;v.overLines={"THE QUOTA WAS MISSED "+counted(s.warnings,"TIME"),counted(state(Number),"SHIFT")+" WORKED     "+std::to_string(state(Total))+" "+s.called+" BROUGHT IN","A NEW CREW STARTS IN "+std::to_string(left)};}
 if(state(FetchLeft)>0)v.dark=std::clamp((1.3f-m_fetchSeen)/1.f,0.f,1.f);
}
}
