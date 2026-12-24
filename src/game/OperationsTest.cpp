#include "Game.h"
#include "../net/Loopback.h"
#include "../net/Match.h"
#include "../world/CampaignExport.h"
#include "../world/CustomCampaign.h"
#include "../world/ShiftSays.h"
#include "../audio/NpcVoiceCatalog.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
// The Operations rules (Operations.cpp), played: alone with a practice teammate, then a host and two guests over loopback.
// --each-test=operations, and engine.operations in the lab.
namespace retro {
namespace {
std::string operationsText(){
 std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Ops|0\nMULTIPLAYER|coop=1|downed=bleed|bleed=8\nSHIFT|start=go|seconds=10|quota=30|counts=ore|warnings=2|lost=hunt|chase=30|called=ORE\n"
  "SHIFT_SAY|when=start|words=ONE: GOOD MORNING|voice=shift_start_1\nSHIFT_SAY|when=start|words=TWO: YOU AGAIN\nSHIFT_SAY|when=quota|words=ENOUGH|voice=shift_quota_1\nSHIFT_SAY|when=met|words=WELL DONE|voice=shift_met_1\n"
  "SHIFT_SAY|when=missed|words=IN PEN|voice=shift_missed_1\nSHIFT_SAY|when=down|words=GET UP|voice=shift_down_1\nSHIFT_SAY|when=fetch|words=STAY THERE|voice=shift_fetch_1\nSHIFT_SAY|when=lost|words=RUN|voice=shift_lost_1\n"
  "SHIFT_SAY|when=outlast|words=STILL ALIVE|voice=shift_outlast_1\nSHIFT_SAY|when=over|words=DISMISSED|voice=shift_over_1\n";
 const char* names[]={"West","South"};std::string seam(24,'#');for(int x=4;x<20;++x)seam[size_t(x)]='.';
 for(int m=0;m<2;++m){const std::string M=std::to_string(m);
  t+="MAP|"+M+"|"+names[m]+"|0|"+std::to_string(m*24)+"|12|16|0|0|3.4|0.3|industrial_night|0|0|0|0|0\nLAYER|"+M+"|0|Floor|0|0\n";
  for(int row=0;row<24;++row){std::string r(24,'.');r.front()=r.back()='#';if(row==0)r=m==1?seam:std::string(24,'#');if(row==23)r=m==0?seam:std::string(24,'#');t+="ROW|"+M+"|0|"+std::to_string(row)+"|"+r+"\n";}}
 t+="STATION|0|medbay|4|4|0|0|seconds=2\nSTATION|0|socket|10|4|0|0|sets=pump\nSTATION|0|charger|14|2|0|0|seconds=2\nSTATION|0|dropoff|20|4|0|0|sets=ore|takes=ore\nSTATION|0|teammate|4|18|0|0|display=PAT|begins=hurt\nSTATION|0|store|16|5|1|1.5708|sells=detta_beer\n";
 t+="CLUTTER|0|7|10|8|-999|0|358|0.2|0.2|0.4|0|0|#0|charge=3|mass=6\n";
 t+="CLUTTER|0|7|18|9|-999|0|376|0.4|0.4|0.4|0|0|#0|group=ore|worth=20|mass=8\nCLUTTER|0|7|19|9|-999|0|376|0.4|0.4|0.4|0|0|#0|group=ore|worth=20|mass=8\n";
 t+="SCRIPT_EVENT|0|pile|17|8|20|10|-1|3||1|0\nSCRIPT_REQUIRE|0|pile|@props:ore|>=|2\nSCRIPT_REQUIRE|0|pile|@worth:ore|=|40\nSCRIPT_TRIGGER|0|pile|box|all|1\nSCRIPT_ACTION|0|pile|STATE|piled|1\n";
 t+="SCRIPT_EVENT|0|fell|0|0|24|24|-1|3||1|0\nSCRIPT_REQUIRE|0|fell|@crew_down|>=|1\nSCRIPT_TRIGGER|0|fell|campaign|all|1\nSCRIPT_ACTION|0|fell|STATE|fallen|1\n";
 return t+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";
}
}
bool Game::testOperations(std::ostream& report){
 const auto shiftSeconds=[](std::string_view line){for(const auto& c:NpcVoiceClips)if(line==c.line)return c.seconds;return 99.f;};
 bool ok=true;const float dt=1.f/60;auto check=[&](bool c,const std::string& what){report<<(c?"PASS ":"FAIL ")<<what<<'\n';report.flush();ok&=c;return c;};
 const auto one=[](float v){char b[32];std::snprintf(b,sizeof b,"%.1f",double(v));return std::string(b);};
 const auto campaign=loadCustomCampaignText(operationsText(),"Ops.rmc");
 const auto S=[](const char* n){return stateId(n);};
 check(std::fabs(campaign->maps[0]->stations[5].yaw-kPi*.5f)<.01f,"a station turned a quarter faces a quarter round");   // it read this as one and a half degrees
 const auto cell=[](Game& g)->Clutter&{for(auto& c:g.m_clutter)if(c.traits&&c.traits->charge>0)return c;throw std::runtime_error("no cell");};
 const auto oreIn=[](Game& g,int n)->Clutter&{for(auto& c:g.m_clutter)if(c.traits&&c.traits->worth>0&&n--==0)return c;throw std::runtime_error("no ore");};
 {  // ----- Alone -----
  auto g=std::make_unique<Game>(campaign);g->m_netSlot=0;auto run=[&](float s){for(int i=0,n=int(s/dt);i<n;++i)g->update(InputState{},dt);};
  auto press=[&]{InputState in;in.use=true;g->update(in,dt);g->update(InputState{},dt);};
  auto stand=[&](Vec2 at,float angle){g->m_player.pos=at;g->m_player.angle=angle;g->m_velocity={};};
  run(.3f);check(g->state(S("piled"))==1,"a script counts two lumps of ore, worth 40, lying in its box");
  check(g->crewState(CrewPractice)==CrewState::Hurt&&g->remotePlayers().size()==1&&g->remotePlayers()[0].name=="PAT","the practice teammate is there, bleeding");
  stand({4.8f,18},kPi);run(.1f);check(g->nearbyCrew()==CrewPractice&&g->interactionHint()&&std::string(g->interactionHint()).find("NO MEDKIT")!=std::string::npos,"with no medkit, the prompt says so");
  press();check(g->crewState(CrewPractice)==CrewState::Hurt,"and nothing happens");
  g->m_medkits=1;press();check(g->crewState(CrewPractice)==CrewState::Fit&&g->m_medkits==0,"a medkit stops it, and is used up");
  g->crewFall(CrewPractice);run(8.3f);check(g->crewState(CrewPractice)==CrewState::Down,"left alone they bleed out in the map's eight seconds");
  check(g->state(S("fallen"))==1,"a script knows somebody is down");
  press();check(g->crewDragging()==CrewPractice,"E takes hold of them");
  // Walked to the med bay, well inside its reach.
  for(int i=0;i<900&&g->crewState(CrewPractice)==CrewState::Down;++i){const Vec2 to=Vec2{4,5.2f}-g->m_player.pos;if(length(to)>.2f)g->m_player.pos+=normalized(to)*(1.1f*dt);g->update(InputState{},dt);}
  check(g->crewState(CrewPractice)==CrewState::Fit&&g->crewDragging()<0,"dragged to the med bay, they get up");
  // Your own turn.
  g->m_player.health=5;g->receiveDamage(50,g->m_player.pos,false,false);run(.1f);check(!g->dead()&&g->crewState(0)==CrewState::Hurt&&g->m_player.health==CrewHurtHealth,"out of health you are bleeding, not dead");
  g->m_medkits=2;g->m_pickups.push_back({g->m_player.pos,Pickup::Kind::Health,true});run(.1f);check(g->crewState(0)==CrewState::Fit&&g->m_player.health>50,"a health drop stops your own bleeding");
  g->m_medkits=0;g->m_pickups.push_back({g->m_player.pos,Pickup::Kind::Medkit,true});run(.1f);check(g->m_medkits==1,"a medkit is picked up");
  // Power.
  auto& c=cell(*g);c.pos={10,4.2f};c.z=.9f;c.sleeping=false;run(.3f);check(c.seated&&g->state(S("pump"))==1,"a cell set on the socket turns its state on");
  run(3.2f);check(g->state(S("pump"))==0&&c.model==359,"three seconds later it is flat, looks it, and the state is off");
  stand({10,5.3f},-kPi/2);g->m_player.pitch=0;run(.1f);press();check(g->holdingClutter()&&&c==&g->m_clutter[size_t(g->m_heldClutter)],"it can be taken out again");
  stand({14,7},0);run(.4f);press();{const auto seat=stationSeat(campaign->maps[0]->stations[2]);c.pos={seat.x,seat.y};c.z=seat.z;c.velocity={};}run(2.4f);check(c.model==358&&c.seated,"the charger fills it (model "+std::to_string(c.model)+", "+(c.seated?"seated":"loose")+(g->holdingClutter()?", held":"")+" at "+one(c.pos.x)+","+one(c.pos.y)+","+one(c.z)+", state "+std::to_string(g->state(stateId("cell/"+std::to_string(c.netId))))+")");
  auto saved=g->encodeSave();auto again=std::make_unique<Game>(campaign);check(again->decodeSave(saved)&&again->state(S("pump"))==0,"a save loads");
  again->update(InputState{},dt);{auto& kept=cell(*again);check(kept.seated,"and the cell is still in its charger (at "+one(kept.pos.x)+","+one(kept.pos.y)+","+one(kept.z)+", in "+std::to_string(again->state(stateId("seat/0/2")))+"/"+std::to_string(g->state(stateId("seat/0/2")))+" of "+std::to_string(kept.netId)+")");}
  // The shift.
  g->setState(S("go"),1);run(.1f);check(g->opsView().shift&&g->state(S("shift_left"))>8,"the lever starts the clock");
  // Somebody else has opinions. Every line he can say has to be one that was recorded, or it is a mime.
  for(const auto& s:stockSays()){bool take=false;for(const auto& c:NpcVoiceClips)take|=s.voice==c.line;if(!take||s.words.size()>112)check(false,"a stock line has no take, or too many words: "+s.voice);}
  check(campaign->shiftSays.size()==10&&exportRmc("Ops",{{campaign->maps[0],-1},{campaign->maps[1],-1}}).text.find("SHIFT_SAY|when=met|words=WELL DONE|voice=shift_met_1\n")!=std::string::npos,"what the supervisor says is read, and written back as it was");
  oreIn(*g,0).pos={20,4};oreIn(*g,0).z=1.6f;oreIn(*g,1).pos={20,4.3f};oreIn(*g,1).z=1.9f;run(.3f);check(g->state(S("ore"))==40&&oreIn(*g,0).broken,"two lumps in the cart are worth 40 and gone");
  run(.5f);check(g->m_lastSaid=="ENOUGH","the supervisor has noticed the quota (\""+g->m_lastSaid+"\"), and dropped what he was about to say");
  run(10.2f);check(g->state(S("shift_on"))==0&&g->state(S("shift_made"))==1&&g->state(S("shift_warned"))==0,"the clock runs out on a met quota: no warning");
  run(3);check(g->m_lastSaid=="WELL DONE"&&g->pickupNotice()=="WELL DONE","and says well done");
  g->setState(S("go"),1);run(.2f);check(!oreIn(*g,0).broken&&g->state(S("ore"))==0,"the next shift starts with the ore back where it was");
  run(3);check(g->m_lastSaid=="TWO: YOU AGAIN","two lines for one moment take turns");
  run(10.2f);check(g->state(S("shift_warned"))==1&&g->state(S("hunt"))==0,"a missed quota is one warning");
  run(3);check(g->m_lastSaid=="IN PEN","he has written it down");
  g->setState(S("go"),1);run(10.4f);check(g->state(S("hunt"))==1,"the last one sets the lost state");
  run(1.5f);check(g->m_lastSaid=="RUN","and he says so");
  g->m_player.health=1;g->receiveDamage(50,g->m_player.pos,false,false);run(.1f);check(g->dead(),"nobody bleeds politely once he is hunting");
  run(1);check(g->opsView().over&&g->opsView().overLines.size()==3&&g->crewWatching(),"three strikes and the card says GAME OVER");
  run(9);check(!g->dead()&&g->state(S("hunt"))==0&&g->state(S("shift_warned"))==0&&!g->opsView().over,"and the run starts over, clean");
  // Collected. On a shift, being the only one here and flat on your back costs the shift and a warning, and that is all.
  g->setState(S("go"),1);run(.1f);g->m_medkits=2;g->m_player.pos={12,12};g->m_player.health=1;g->crewDown(0);g->m_player.health=0;run(.2f);
  check(g->crewFetching()&&g->crewWatching()&&g->fetcherCount()==1,"down on a shift, the collection units come ("+std::to_string(g->fetcherCount())+")");
  const Vec2 lay=g->m_player.pos;run(6.5f);check(length(g->m_player.pos-Vec2{4,4})<length(lay-Vec2{4,4})-2,"and drag you toward the bed");
  {const auto& unit=g->fetcher(0);const float apart=length(Vec2{unit.x,unit.y}-g->m_player.pos);check(apart>.6f&&apart<3,"with a unit on the other end of it ("+one(apart)+" m)");}
  run(3);check(!g->dead()&&!g->crewFetching()&&g->m_player.health==100&&g->crewState(0)==CrewState::Fit&&length(g->m_player.pos-Vec2{4,4})<2.5f&&g->m_medkits==2,"awake by the med bay, whole, with your things");
  check(g->state(S("shift_on"))==0&&g->state(S("shift_warned"))==1&&g->fetcherCount()==0,"the shift is over and it is one warning");
  // He does not get all night.
  g->setState(S("hunt"),1);run(29);check(!g->opsView().over,"hunted for thirty seconds");run(2);check(g->opsView().over,"and then even he goes home");
 }
 {  // ----- What the company sells, alone -----
  auto text=operationsText();const auto at=text.find("bleed=8");text.replace(at,7,"bleed=8|stamina=2");
  text.insert(text.find("SHIFT_SAY|when=over"),"SHIFT_SAY|when=spend|words=SPEND IT\nSHIFT_SAY|when=store|words=WELCOME\nSHIFT_SAY|when=bought|words=NO REFUNDS\nSHIFT_SAY|when=bought|words=ONE BEER|sells=detta_beer\nSHIFT_SAY|when=short|words=DIG FASTER\nSHIFT_SAY|when=closed|words=GO TO WORK\n");
  const auto shop=loadCustomCampaignText(text,"Shop.rmc");auto g=std::make_unique<Game>(shop);g->m_netSlot=0;auto run=[&](float s){for(int i=0,n=int(s/dt);i<n;++i)g->update(InputState{},dt);};
  auto press=[&]{InputState in;in.use=true;g->update(in,dt);g->update(InputState{},dt);};auto hint=[&]{const char* h=g->interactionHint();return std::string(h?h:"");};
  g->m_player.pos={16,6.2f};g->m_player.angle=-kPi/2;run(.2f);check(hint().find("THE CREW HAS 0")!=std::string::npos,"no credit, no beer ("+hint()+")");
  press();check(g->goodsCarried(0,S("detta_beer"))==0,"and pressing E does not argue");run(1);check(g->m_lastSaid=="DIG FASTER","but the supervisor does (\""+g->m_lastSaid+"\")");
  // A shift that makes its quota is what pays.
  g->setState(S("go"),1);run(.1f);check(hint().find("WHEN THE SHIFT IS OVER")!=std::string::npos,"shut while a shift is on");
  g->setState(S("go"),0);run(5);press();run(1);check(g->m_lastSaid!="GO TO WORK","he does not talk about the store on top of his good morning");
  g->m_sayQuiet=0;press();run(1);check(g->m_lastSaid=="GO TO WORK","but he does mention it ("+g->m_lastSaid+")");
  g->setState(S("ore"),45);run(10.3f);check(g->state(S("company_credit"))==45&&g->opsView().count.find("CREDIT 45")==0,"a met quota is credit at the store");
  run(14);check(g->m_lastSaid=="WELCOME","and somebody standing at the counter with credit is made welcome");
  g->setState(S("go"),1);run(.1f);g->setState(S("ore"),5);run(10.3f);check(g->state(S("company_credit"))==45,"a missed one is not");
  run(5);press();check(g->goodsCarried(0,S("detta_beer"))==1&&g->state(S("company_credit"))==25,"bought, and paid for");
  run(16);check(g->m_lastSaid=="ONE BEER","and remarked on, by name (\""+g->m_lastSaid+"\")");
  // The same evening, had nobody gone near the place.
  {const auto was=g->m_player.pos;g->m_player.pos={4,20};g->m_storePart=-1;run(40);const bool early=g->m_lastSaid=="SPEND IT";run(8);check(!early&&g->m_lastSaid=="SPEND IT","credit nobody spends gets brought up after three quarters of a minute");g->m_player.pos=was;g->m_player.angle=-kPi/2;run(.1f);}
  // The beer. Alone there is no host to ask.
  g->useGood(S("detta_beer"));run(.1f);g->m_player.health=90;g->receiveDamage(40,g->m_player.pos,false,false);run(.1f);check(g->m_player.health==90&&g->opsView().crew.size()>=1,"hit for forty, and the number has not moved");
  g->giveQuestItem(S("detta_beer"));g->useGood(S("detta_beer"));check(g->questItemCount(S("detta_beer"))==1,"one at a time");
  {const auto saved=g->encodeSave();auto again=std::make_unique<Game>(shop);check(again->decodeSave(saved)&&again->effectLeft(0,Effect::Numb)>0&&again->state(S("owed_0"))==40,"a save remembers what they have coming");}
  g->setState(S("numb_0"),1);run(1.2f);check(g->m_player.health==50,"it wears off, and there it is ("+one(g->m_player.health)+")");
  check(sober(8,300)==8&&sober(100,1000)==10&&sober(100,20)==80,"nobody is killed by the bill, and nobody is healed by it");
  // Lunch, a drink that is not beer, and running for it.
  g->giveQuestItem(S("field_meal"));g->giveQuestItem(S("volt_mine"));
  const auto dash=[&](float s){float far=0;g->m_player.pos={12,12};g->m_velocity={};InputState in;in.forward=in.sprint=true;for(int i=0,n=int(s/dt);i<n;++i){const Vec2 was=g->m_player.pos;g->m_player.angle=std::atan2(12-was.y,12-was.x)+(length(was-Vec2{12,12})<3?kPi*.5f:0);g->update(in,dt);far+=length(g->m_player.pos-was);}return far;};
  g->m_stamina=1;g->m_winded=false;const float fresh=dash(1.5f);check(g->stamina()<.5f&&!g->winded(),"running costs something here");dash(1.2f);check(g->winded(),"after two seconds of it they are done");
  run(4);check(!g->winded()&&g->stamina()>.3f,"and a rest puts it back");run(4);
  g->useGood(S("volt_mine"));run(.1f);g->m_stamina=1;const float wired=dash(1.5f);check(wired>fresh*1.12f&&g->effectLeft(0,Effect::Fast)>50,"a Volt Mine is faster ("+one(fresh)+" m against "+one(wired)+")");
  g->m_player.health=50;g->useGood(S("field_meal"));run(.1f);check(g->m_player.health==75&&g->effectBy(0,Effect::Fed)==2,"a meal is 25 health");g->m_stamina=1;g->m_winded=false;dash(2.6f);check(!g->winded(),"and twice the running");
  // Found, not bought; and a bandage is for somebody else.
  g->m_pickups.push_back({g->m_player.pos,Pickup::Kind::Good,true});g->m_pickups.back().item=S("bandage");run(.1f);check(g->questItemCount(S("bandage"))==1,"a bandage is picked up off the floor");
  g->crewClear(CrewPractice);g->crewFall(CrewPractice);g->m_player.pos={4.8f,18};g->m_player.angle=kPi;run(.1f);check(hint().find("PATCH THEM UP")!=std::string::npos,"it will do for a teammate");press();check(g->crewState(CrewPractice)==CrewState::Fit&&g->questItemCount(S("bandage"))==0,"and does");
 }
 {  // ----- A host and two guests -----
  namespace fs=std::filesystem;const fs::path root=fs::temp_directory_path()/"rawmetal-ops-test";std::error_code ec;fs::remove_all(root,ec);fs::create_directories(root,ec);
  {std::ofstream(root/"Ops.rmc",std::ios::binary)<<[]{auto t=operationsText();t.insert(t.find("SHIFT_SAY|when=over"),"SHIFT_SAY|when=short|words=DIG FASTER\n");return t;}();}const auto shared=loadCustomCampaignFile(root/"Ops.rmc");
  net::LoopbackHub hub;auto sh=hub.connect("Hana"),sg=hub.connect("Gus"),st=hub.connect("Tam");std::vector<std::unique_ptr<Game>> all;
  for(int i=0;i<3;++i){all.push_back(std::make_unique<Game>(shared));all.back()->m_customMapDirectory=root.wstring();all.back()->m_customCampaigns.push_back(shared);}
  Game &host=*all[0],&gus=*all[1],&tam=*all[2];host.setNetSession(sh.get());gus.setNetSession(sg.get());tam.setNetSession(st.get());
  InputState still;auto frames=[&](int n){for(int i=0;i<n;++i)for(auto& g:all)g->update(still,dt);};auto until=[&](float s,auto done){for(int i=0,n=int(s/dt);i<n;++i){if(done())return true;frames(1);}return done();};
  frames(1);net::HostOptions o;o.mode=net::Mode::Coop;o.map="Ops.rmc";{std::ifstream in(root/"Ops.rmc",std::ios::binary);const std::string b((std::istreambuf_iterator<char>(in)),{});o.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(b.data()),b.size());}o.maxPlayers=4;sh->host(o);frames(2);
  sg->joinCode(sh->lobby().joinCode);until(10,[&]{return gus.m_match&&gus.m_match->started();});st->joinCode(sh->lobby().joinCode);until(10,[&]{return tam.m_match&&tam.m_match->started();});frames(90);
  const int gs=gus.m_match?gus.m_match->m_selfSlot:-1,ts=tam.m_match?tam.m_match->m_selfSlot:-1;
  host.setSaveDirectory((root/"saves").wstring());const auto bagKey=[&](int who){return stateId("bag/"+std::to_string(who)+"/"+std::to_string(S("detta_beer")));};
  if(!check(gs>0&&ts>0&&gus.crewRule(),"two guests are in, on the crew rule"))return false;
  auto put=[&](Game& g,Vec2 at,float angle){if(&g==&host){g.m_player.pos=at;}else host.m_match->placePlayer(g.m_match->m_selfSlot,g.m_level,{at.x,at.y,0});frames(20);g.m_player.angle=angle;frames(10);};
  auto press=[&](Game& who){InputState in;in.use=true;for(auto& g:all)g->update(g.get()==&who?in:still,dt);frames(12);};
  // A guest hurt, mended by the other guest.
  put(gus,{12,12},0);put(tam,{12.9f,12},kPi);put(host,{8,12},0);
  host.m_match->damage(gs,-1,500,0);frames(12);check(!gus.dead()&&host.crewState(gs)==CrewState::Hurt&&gus.crewState(gs)==CrewState::Hurt&&gus.m_player.health==CrewHurtHealth,"a guest out of health is bleeding on everyone's screen");
  tam.m_medkits=1;check(tam.nearbyCrew()==gs,"the other guest can reach them");press(tam);check(gus.crewState(gs)==CrewState::Fit&&tam.m_medkits==0&&gus.m_player.health>50,"and mends them with a medkit");
  // Bled out, dragged by a guest over a map seam and back, raised by the bay.
  host.m_match->damage(gs,-1,500,0);frames(12);check(until(9,[&]{return gus.dead()&&tam.crewState(gs)==CrewState::Down;}),"left alone they go down");
  frames(30);check(gus.crewWatching()&&!host.dead(),"down, they watch somebody who is not");
  gus.m_shotgunOwned=true;gus.m_player.pools[1]={31,4};
  press(tam);check(host.crewDragger(gs)==ts&&tam.crewDragging()==gs,"a guest takes hold of the body");
  auto walk=[&](Game& g,Vec2 world,float limit){for(int i=0,n=int(limit/dt);i<n;++i){const Vec2 at=g.m_player.pos+g.chunkOffset(g.m_level),d=world-at;if(length(d)<.15f)break;InputState in;g.m_player.angle=std::atan2(d.y,d.x);in.forward=true;for(auto& q:all)q->update(q.get()==&g?in:still,dt);}};
  walk(tam,{12,26},16);frames(10);{const auto& body=host.m_match->m_slots[size_t(gs)].latest;check(tam.m_level==1&&body.level==1&&body.world.y>24,"over the seam to the next map, body and all (y "+one(body.world.y)+")");}
  walk(tam,{5.2f,20},20);walk(tam,{4,5},24);check(until(4,[&]{return !gus.dead();}),"back to the med bay, they are up");
  frames(20);check(gus.m_player.health>40&&gus.m_player.pools[1].total==31&&gus.crewState(gs)==CrewState::Fit&&!gus.crewWatching()&&length(gus.m_player.pos-Vec2{4,4})<3,"on their own feet by the bed, with what they were carrying");
  // The host down: the world goes on without them.
  put(tam,{16,16},0);put(gus,{14,16},0);put(host,{12,16},0);const float clock=host.m_elapsed;host.m_match->damage(0,-1,500,0);frames(6);host.m_match->damage(0,-1,0,0);until(9,[&]{return host.dead();});frames(60);
  check(host.dead()&&host.crewWatching()&&host.m_elapsed>clock+8,"the host is down too, watching, and the world still runs");
  check(length(Vec2{host.m_match->m_slots[0].latest.world.x,host.m_match->m_slots[0].latest.world.y}-Vec2{12,16})<1.f,"their body stays where it fell");
  put(gus,{12.9f,16},kPi);press(gus);check(host.crewDragger(0)==gs,"a guest can take hold of the host");press(gus);check(host.crewDragger(0)<0,"and let go");
  // Power and the drop-off by a guest's own screen.
  {auto& c=cell(host);c.pos={10,4.2f};c.z=.9f;c.sleeping=false;}frames(40);check(gus.state(S("pump"))==1&&cell(gus).seated,"a guest sees the cell in its socket and the pump on");
  // The company store, by two people who are not the host, and what a drink does to one of them.
  put(tam,{4,8},0);put(host,{8,12},0);put(gus,{16,6.2f},-kPi/2);host.setState(S("company_credit"),30);frames(12);
  {const char* said=gus.interactionHint();check(gus.nearbyGood()>=0&&said&&std::string(said).find("BUY DETTA BEER / 20 ORE")!=std::string::npos,"a guest looks at the shelf and it says what it wants ("+std::string(said?said:"nothing")+")");}
  press(gus);check(host.goodsCarried(gs,S("detta_beer"))==1&&gus.goodsCarried(gs,S("detta_beer"))==1&&gus.state(S("company_credit"))==10,"they buy it out of everybody's credit");
  host.m_sayQuiet=0;press(gus);check(host.goodsCarried(gs,S("detta_beer"))==1&&host.state(S("company_credit"))==10,"and cannot buy another on ten");
  check(until(6,[&]{return gus.pickupNotice()=="DIG FASTER"&&tam.pickupNotice()=="DIG FASTER";}),"which the supervisor tells them, and everybody else");
  {const auto pack=gus.inventoryItems();const bool has=std::any_of(pack.begin(),pack.end(),[](const auto& i){return i.name=="DETTA BEER"&&i.verb=="DRINK"&&i.count==1;});check(has&&tam.goodsCarried(ts,S("detta_beer"))==0,"it is in their pack and nobody else's");}
  // Healed by the host while their own "sixty" is still on its way: the oldest packet in the world must not undo a meal.
  gus.m_player.health=60;frames(12);const float before=host.m_match->m_slots[size_t(gs)].health;host.order({Game::CrewOrder::Kind::Heal,gs,0,{},40});frames(20);
  check(before<=60&&host.m_match->m_slots[size_t(gs)].health==100&&gus.m_player.health==100,"a guest who is healed stays healed, on both machines ("+one(before)+" to "+one(host.m_match->m_slots[size_t(gs)].health)+" and "+one(gus.m_player.health)+")");
  gus.m_player.health=90;frames(12);check(host.m_match->m_slots[size_t(gs)].health==90,"and their next bruise still counts");
  host.order({Game::CrewOrder::Kind::Heal,gs,0,{},40});frames(20);gus.useGood(S("detta_beer"));frames(12);check(host.effectLeft(gs,Effect::Numb)>40&&gus.effectLeft(gs,Effect::Numb)>40&&gus.goodsCarried(gs,S("detta_beer"))==0,"a guest drinks it");
  host.m_match->damage(gs,-1,70,0);frames(12);gus.receiveDamage(50,gus.m_player.pos,false,false);frames(12);check(!gus.dead()&&gus.m_player.health==100&&host.m_match->m_slots[size_t(gs)].health==100&&gus.crewState(gs)==CrewState::Fit,"a hundred and twenty points of damage and they feel fine ("+one(gus.m_player.health)+", the host says "+one(host.m_match->m_slots[size_t(gs)].health)+", state "+std::to_string(int(gus.crewState(gs)))+", owed "+std::to_string(host.state(stateId("owed_"+std::to_string(gs))))+")");
  host.setState(stateId("numb_"+std::to_string(gs)),1);frames(80);check(!gus.dead()&&gus.m_player.health==10&&host.m_match->m_slots[size_t(gs)].health==10,"until it wears off, and there are ten left ("+one(gus.m_player.health)+")");
  // Everyone down.
  host.m_match->damage(gs,-1,500,0);host.m_match->damage(ts,-1,500,0);until(12,[&]{return gus.dead()&&tam.dead();});check(gus.dead()&&tam.dead(),"everyone is down");
  frames(60);check(gus.crewFetching()&&tam.crewFetching()&&gus.crewWatching()&&gus.fetcherCount()>0,"the units are out, and a guest sees them ("+std::to_string(gus.fetcherCount())+")");
  check(until(12,[&]{return !host.dead()&&!gus.dead()&&!tam.dead();}),"everybody is brought back");frames(90);
  {const auto bed=[&](Game& g){return length(g.m_player.pos+g.chunkOffset(g.m_level)-Vec2{4,4});};check(host.crewState(0)==CrewState::Fit&&gus.crewState(gs)==CrewState::Fit&&bed(host)<3&&bed(gus)<3&&bed(tam)<3&&gus.m_player.health==100,"all of them fit, by the med bay");}
  check(host.state(S("shift_warned"))==1&&gus.state(S("shift_warned"))==1&&gus.goodsCarried(gs,S("detta_beer"))==0,"for one warning between them");
  // Somebody walks in while somebody else is on the floor.
  host.setState(S("shift_warned"),0);host.setState(S("go"),1);frames(12);host.m_match->damage(gs,-1,500,0);until(9,[&]{return gus.dead();});host.setState(S("shift_left"),25);
  auto sl=hub.connect("Lou");all.push_back(std::make_unique<Game>(shared));Game& lou=*all.back();lou.m_customMapDirectory=root.wstring();lou.m_customCampaigns.push_back(shared);lou.setNetSession(sl.get());frames(1);
  sl->joinCode(sh->lobby().joinCode);until(10,[&]{return lou.m_match&&lou.m_match->started();});frames(60);const int ls=lou.m_match?lou.m_match->m_selfSlot:-1;
  check(ls>0&&lou.dead()&&lou.crewWatching()&&host.crewState(ls)==CrewState::Waiting&&tam.crewState(ls)==CrewState::Waiting&&lou.opsView().self.find("NEXT SHIFT")!=std::string::npos,"a late one waits, and watches ("+lou.opsView().self+")");
  check(tam.nearbyCrew()!=ls&&host.state(S("crew_fetch"))==0,"nobody has to carry them");
  host.setState(bagKey(gs),2);host.setState(S("ore"),45);host.setState(S("shift_left"),1);
  check(until(16,[&]{return !lou.dead()&&!gus.dead()&&host.state(S("shift_on"))==0;}),"the shift ends and both of them are in");frames(60);
  check(host.state(S("shift_warned"))==0&&lou.crewState(ls)==CrewState::Fit&&host.state(S("shift_total"))>=45,"at no charge");
  // The run is on the host's disk now.
  check(!host.runLabel(*shared).empty(),"the shift is saved: "+host.runLabel(*shared));const int credit=host.state(S("company_credit"));
  // Hunted: the last one standing clocks out.
  const auto run4=root/"keep.rms";fs::copy_file(host.runFile(*shared),run4,fs::copy_options::overwrite_existing,ec);
  host.setState(S("hunt"),1);frames(20);host.m_match->damage(gs,-1,500,0);host.m_match->damage(0,-1,500,0);host.m_match->damage(ls,-1,500,0);frames(12);check(gus.dead()&&host.dead()&&!tam.dead(),"while the lost state is on nobody gets to bleed");
  check(until(4,[&]{return gus.pickupNotice()=="STILL ALIVE";})&&gus.m_pickupNoticeTime>shiftSeconds("shift_outlast_1")-1,"a guest reads what the supervisor says, for as long as it takes to say ("+one(gus.m_pickupNoticeTime)+" s)");
  frames(20);check(tam.opsView().over&&gus.opsView().over,"one left standing ends it: GAME OVER on every screen");
  check(until(14,[&]{return !host.dead()&&!gus.dead();})&&host.state(S("hunt"))==0&&host.state(S("company_credit"))==0,"and the run starts fresh");
  check(host.runLabel(*shared).empty(),"with nothing left on the disk to go back to");
  // Another evening: the same run, and people sitting in other chairs.
  for(auto& g:all)g->setNetSession(nullptr);
  {net::LoopbackHub later;auto s1=later.connect("Hana"),s2=later.connect("Tam"),s3=later.connect("Gus");std::vector<std::unique_ptr<Game>> crew2;
   for(int i=0;i<3;++i){crew2.push_back(std::make_unique<Game>(shared));crew2.back()->m_customMapDirectory=root.wstring();crew2.back()->m_customCampaigns.push_back(shared);}
   Game &h=*crew2[0],&t=*crew2[1],&u=*crew2[2];h.setSaveDirectory(host.m_saveDirectory);fs::copy_file(run4,h.runFile(*shared),fs::copy_options::overwrite_existing,ec);h.setNetSession(s1.get());t.setNetSession(s2.get());u.setNetSession(s3.get());
   auto tick=[&](int n){for(int i=0;i<n;++i)for(auto& g:crew2)g->update(still,dt);};tick(1);s1->host(o);tick(2);s2->joinCode(s1->lobby().joinCode);tick(120);s3->joinCode(s1->lobby().joinCode);tick(180);
   const int us=u.m_match?u.m_match->m_selfSlot:-1;check(us>0&&us!=gs&&u.goodsCarried(us,S("detta_beer"))==2&&u.state(S("company_credit"))==credit&&credit>0&&u.state(S("shift_number"))>0,"the run is reopened: the same credit, and pockets find their owners (seat "+std::to_string(gs)+", now "+std::to_string(us)+")");
   check(!h.dead()&&!t.dead()&&!u.dead()&&h.state(S("shift_on"))==0,"everybody on their feet, before a shift");for(auto& g:crew2)g->setNetSession(nullptr);}
  for(auto& g:all)g->setNetSession(nullptr);fs::remove_all(root,ec);
 }
 report<<(ok?"OPERATIONS PASS\n":"OPERATIONS FAIL\n");return ok;
}
}
