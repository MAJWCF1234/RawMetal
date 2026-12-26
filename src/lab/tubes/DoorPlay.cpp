// Doors people get in the way of, a gun nobody hears, and an AI that watches how you take it. All of it in one room a time.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "game/EngineRegressionScene.h"
#include "world/CampaignExport.h"
#include "world/CampaignKit.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
namespace retro::lab { namespace {
struct Told {
 std::ofstream o;bool ok=true;explicit Told(const char* file):o(file){}
 void operator()(bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<std::endl;ok&=pass;}
};
std::string two(float v){return std::to_string(v).substr(0,5);}
void run(Game& g,float s,const InputState& in={}){for(int i=0;i<int(s*60);++i)g.update(in,1/60.f);}
// A room cut in two at y 8, one door 7.9..9.1 in the cut.
std::shared_ptr<AuthoredMapData> cut(int leaf,int boards=0,bool latched=false){
 auto m=regression::room();m->definition.playerStart={8.5f,10};
 m->structures.push_back({0,7.9f,7.9f,8.1f,0,8});m->structures.push_back({9.1f,7.9f,24,8.1f,0,8});m->structures.push_back({7.9f,7.9f,9.1f,8.1f,2.4f,8});
 Door d;d.left=7.9f;d.right=9.1f;d.y=8;d.swinging=true;d.leaf=leaf;d.boards=boards;if(latched)d.requireState=stateId("lab_latch");m->doors.push_back(d);return m;}
std::unique_ptr<Game> play(std::shared_ptr<AuthoredMapData> m){auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::bareHands(*g);auto& p=LabAccess::player(*g);p.angle=-kPi*.5f;run(*g,.1f);return g;}
const Door& door(Game& g){return LabAccess::world(g).doors().at(0);}
void use(Game& g){if(!LabAccess::doorLocked(g,0))LabAccess::useDoor(g,0);}   // as a hand does it
size_t heard(Game& g,Sound s){size_t n=0;for(const auto& e:LabAccess::sounds(g))n+=e.sound==s;return n;}

bool doors(){
 Told check("door-play.txt");
 const Point3 chest{8.5f,8,1.5f},shin{8.5f,8,.4f},in{0,-1,0};
 {auto g=play(cut(4));auto& w=LabAccess::world(*g);
  check(!w.doorBlocks(8.5f,8,1.5f,.02f,true)&&w.doorBlocks(8.5f,8,.4f,.02f,true)&&w.doorBlocks(8.5f,8,1.5f,.02f),"a pane is seen through at head height, not at the shin, and stops a body");
  check(LabAccess::strikeDoor(*g,shin,in,40)==0&&!door(*g).glassOut,"a blow on the steel leaves the pane alone");
  LabAccess::sounds(*g).clear();check(LabAccess::strikeDoor(*g,chest,in,10)==2&&door(*g).glassOut&&heard(*g,Sound::GlassShatter)==1,"one on the pane puts it out, and it is heard");
  run(*g,2);int shards=0;for(const auto& c:LabAccess::clutter(*g))shards+=c.kind==6&&c.shardOf==ShardOf::Glass;check(shards>6,"and it is on the floor ("+std::to_string(shards)+" pieces)");
  check(!w.doorBlocks(8.5f,8,1.5f,.02f)&&w.doorBlocks(8.5f,8,0,1.7f),"a hand goes through the hole. A person does not");}
 {auto g=play(cut(4));LabAccess::own(*g,WeaponId::Handgun,12);LabAccess::equip(*g,WeaponId::Handgun);run(*g,1);const auto hit=LabAccess::shootAt(*g,{8.5f,10,1.5f},{8.5f,4,1.5f});LabAccess::player(*g).pitch=0;LabAccess::fire(*g);run(*g,.2f);
  check(door(*g).glassOut,"a round breaks it (the trace: "+std::to_string(int(hit.kind))+")");}
 {auto g=play(cut(4,0,true));check(LabAccess::doorLocked(*g,0),"a latched one is locked with its pane in");LabAccess::strikeDoor(*g,chest,in,10);check(!LabAccess::doorLocked(*g,0),"and not with the pane out: a hand goes in to the latch");use(*g);run(*g,2);check(door(*g).open>.9f,"it opens");}
 {auto m=cut(4,0,true);m->doors[0].requireControl=true;auto g=play(m);LabAccess::strikeDoor(*g,chest,in,10);check(LabAccess::doorLocked(*g,0),"a dead power release is not a latch");}
 {auto g=play(cut(0,3));use(*g);run(*g,1);check(LabAccess::doorLocked(*g,0)&&door(*g).open<.02f,"three boards keep it shut");
  int blows=0;while(door(*g).boards&&blows<40){LabAccess::strikeDoor(*g,{8.5f,8,Door::boardHeight(door(*g).boards-1)},in,20,true);++blows;}
  check(blows>=5&&blows<=8,"twenty at a time, they are off in "+std::to_string(blows)+" blows");use(*g);run(*g,2);check(door(*g).open>.9f,"and then it opens");}
 {auto g=play(cut(0));use(*g);run(*g,2);check(door(*g).open>.95f&&!door(*g).jammed(),"with nothing in the way a door opens all the way");}
 // Two heavy crates, one each side, so it does not matter which way it was hung.
 {auto m=cut(0);auto t=std::make_shared<EntityTraits>();t->mass=60;for(float y:{7.35f,8.65f}){ClutterSpawn c{ClutterModelKind,{8.7f,y},0,0,model::wooden_crate,.7f,.7f,.7f};c.traits=t;m->clutterSpawns.push_back(c);}
  auto g=play(m);LabAccess::player(*g).pos={8.5f,12};run(*g,1);use(*g);run(*g,2);const float was=door(*g).open;check(door(*g).jammed()&&was<.8f,"a sixty-kilo crate stops it (at "+two(was)+", "+[&]{std::string t;for(const auto& c:LabAccess::clutter(*g))t+=two(c.pos.x)+" "+two(c.pos.y)+" "+two(c.mass())+" kg "+std::to_string(c.model)+(c.broken?"broken ":" ");return t;}()+")");
  int gave=0;for(int k=0;k<12;++k){gave+=LabAccess::shoulder(*g,0);run(*g,.35f);}check(gave>0&&door(*g).open>was+.1f,"a shoulder moves it, a little at a time ("+two(was)+" to "+two(door(*g).open)+" in "+std::to_string(gave)+")");}
 {auto m=cut(0);auto t=std::make_shared<EntityTraits>();t->mass=4;for(float y:{7.35f,8.65f}){ClutterSpawn c{ClutterModelKind,{8.7f,y},0,0,model::prop_cardboard_box,.4f,.4f,.4f};c.traits=t;m->clutterSpawns.push_back(c);}
  auto g=play(m);LabAccess::player(*g).pos={8.5f,12};run(*g,1);use(*g);run(*g,3);check(!door(*g).jammed()&&door(*g).open>.9f,"a cardboard box does not ("+two(door(*g).open)+")");}
 // A guard who knows somebody is in there.
 for(bool gives:{true,false}){auto m=cut(0,1,true);if(gives)m->doors[0].strength=90;m->actorTracks.push_back(regression::guard({8.5f,8.7f},{8.5f,8.7f}));auto g=play(m);LabAccess::player(*g).pos={3,3};LabAccess::setGod(*g,true);
  int kicks=0;for(;kicks<20&&!door(*g).broken;++kicks){LabAccess::guardMode(*g,0,GuardState::Alert);LabAccess::guardKick(*g,0,{8.5f,8.7f},{8.5f,5});for(int i=0;i<2;++i)LabAccess::guardKick(*g,0,{8.5f,8.7f},{8.5f,5},1.f);}
  check(door(*g).broken==gives&&(!gives||kicks>=3),gives?"a guard on the Alert takes the board and then the door ("+std::to_string(kicks)+" kicks, state "+std::to_string(int(LabAccess::guardIs(*g,0)))+", boards "+std::to_string(door(*g).boards)+", open "+two(door(*g).open)+")":std::string("one with no strength= he leaves alone"));
  if(gives){auto h=play(m);LabAccess::guardMode(*h,0,GuardState::Patrol);for(int i=0;i<10;++i)LabAccess::guardKick(*h,0,{8.5f,8.7f},{8.5f,5},1.f);check(door(*h).boards==1,"on his round he does not kick anything");}}
 {auto m=cut(4,1,true);m->doors[0].strength=200;m->actorTracks.push_back(regression::guard({8.5f,8.7f},{8.5f,8.7f}));auto g=play(m);LabAccess::player(*g).pos={3,3};LabAccess::setGod(*g,true);
  for(int i=0;i<12;++i){LabAccess::guardMode(*g,0,GuardState::Alert);LabAccess::guardKick(*g,0,{8.5f,8.7f},{8.5f,5},1.f);}const auto& d=door(*g);check(!d.boards&&d.glassOut&&!d.broken&&!LabAccess::doorLocked(*g,0),"a latched one with a pane: once the pane is out he has no need to kick it, he can reach the latch");}
 {auto g=play(cut(4,3));LabAccess::strikeDoor(*g,chest,in,5);auto& w=LabAccess::world(*g);w.setBoards(0,2);w.doorGlass(0,true);const auto save=LabAccess::encodeSave(*g);auto h=play(cut(4,3));const bool read=LabAccess::decodeSave(*h,save);run(*h,.2f);
  check(read&&door(*h).boards==2&&door(*h).glassOut,"two boards left and no pane: a save remembers");}
 // The record.
 {std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Doors|0\nMAP|0|Doors|0|0|11|11.2|0|0|3.5|0.7|industrial_night|0|0|0|0|0|-1|0|0|1.571\nLAYER|0|0|Floor|0|0\n";
  for(int y=0;y<24;++y){std::string row=y==0||y==23?std::string(24,'#'):"#"+std::string(22,'.')+"#";t+="ROW|0|0|"+std::to_string(y)+"|"+row+'\n';}
  const std::string end="\n--- CUSTOM_CAMPAIGN_DATA_END ---\n",glazed="DOOR|0|10|11|12.5|0|0|0|1|0|-1||1||1||||4|OFFICE|",tube="\nITEM_TEXT|0|lab_can|A can|It is quiet.|0.2|quiet=12|price=5";
  auto a=loadCustomCampaignText(t+glazed+"|boards=3"+tube+end,"doors.rmc");const auto text=exportRmc("Doors",{{a->maps.at(0)}}).text;auto b=loadCustomCampaignText(text,"doors-again.rmc");
  for(const auto& c:{a,b}){const auto& d=c->maps.at(0)->doors.at(0);const auto& items=c->maps.at(0)->itemTexts;int quiet=0;for(const auto& i:items)quiet+=i.id==stateId("lab_can")?i.quiet:0;check(d.glazed()&&d.boards==3&&quiet==12,std::string(c==a?"read":"written and read again")+": leaf 4, boards=3, quiet=12 ("+std::to_string(d.boards)+", "+std::to_string(quiet)+")");}
  for(const char* bad:{"|boards=9","|boards=-1"}){bool refused=false;try{loadCustomCampaignText(t+glazed+bad+end,"bad.rmc");}catch(const std::exception&){refused=true;}check(refused,std::string(bad+1)+" is refused");}}
 return check.ok;}

bool quiet(){
 Told check("suppressor.txt");const StateId can=stateId("suppressor");
 auto armed=[&](int difficulty=1){auto g=play(regression::room());LabAccess::settings(*g).difficulty=difficulty;LabAccess::equip(*g,WeaponId::Handgun);run(*g,1);return g;};
 auto shot=[](Game& g){LabAccess::sounds(g).clear();LabAccess::fire(g);float reach=0;bool quietOne=false;for(const auto& e:LabAccess::sounds(g)){if(e.sound==Sound::PistolQuiet)quietOne=true;if(e.gain==.95f&&length(e.position-LabAccess::player(g).pos)<1.f)reach=std::max(reach,e.aiRadius>0?e.aiRadius:e.radius);}return std::pair{quietOne,reach};};
 {auto g=play(regression::room());check(LabAccess::goodRefused(*g,can)!=nullptr,"without a handgun it goes on nothing");}
 {auto g=armed();const auto loud=shot(*g);check(!loud.first&&!g->suppressed(),"bare, it is a gun");LabAccess::takeGood(*g,can);check(g->suppressed()&&LabAccess::suppressorLeft(*g,0)==30,"fitted: thirty rounds");
  check(LabAccess::goodRefused(*g,can)!=nullptr,"and one is enough");const auto soft=shot(*g);check(soft.first&&soft.second<loud.second*.5f,"it is heard at "+two(soft.second)+" m, not "+two(loud.second));
  check(LabAccess::suppressorLeft(*g,0)==29,"a round off it");auto h=armed();const bool read=LabAccess::decodeSave(*h,LabAccess::encodeSave(*g));check(read&&LabAccess::suppressorLeft(*h,0)==29,"saved with it on");
  for(int i=0;i<29;++i){LabAccess::own(*g,WeaponId::Handgun,5);LabAccess::player(*g).pool(WeaponId::Handgun).total=20;shot(*g);}const int left=LabAccess::suppressorLeft(*g,0);const auto last=shot(*g);check(!left&&!last.first&&last.second>12,"worn out, it is a gun again ("+std::to_string(left)+" left, heard at "+two(last.second)+")");}
 int by[3]{};for(int d=0;d<3;++d){auto g=armed(d);LabAccess::takeGood(*g,can);by[d]=LabAccess::suppressorLeft(*g,0);}check(by[0]==45&&by[1]==30&&by[2]==20,"Easy, Normal, Hard: "+std::to_string(by[0])+", "+std::to_string(by[1])+", "+std::to_string(by[2])+" rounds");
 // How hard.
 float lost[3]{};for(int d=0;d<3;++d){auto g=play(regression::room());LabAccess::settings(*g).difficulty=d;auto& p=LabAccess::player(*g);p.health=100;LabAccess::hurtPlayer(*g,20);lost[d]=100-p.health;}
 check(lost[0]<lost[1]&&std::fabs(lost[1]-20)<.01f&&lost[1]<lost[2],"twenty hurts "+two(lost[0])+", "+two(lost[1])+", "+two(lost[2]));
 // Where a new game may start.
 {Game g;LabAccess::startChapter(g,1,false);run(g,.1f);check(g.level()==0&&!g.titleScreen(),"Chapter 1 without its introduction starts in the Foundry (map "+std::to_string(g.level())+")");}
 {Game g;LabAccess::settings(g).difficulty=2;LabAccess::startChapter(g,2,false);run(g,.1f);check(g.level()==68&&g.hasFlashlight()&&g.hasHandgun()&&LabAccess::hardness(g)==2,"Chapter 2 starts on 68 with a torch, a gun, and as hard as it was asked for (map "+std::to_string(g.level())+")");}
 {Game g;LabAccess::startChapter(g,1,true);run(g,.1f);check(g.level()==PrologueChunk,"the introduction is still the first thing there is");}
 return check.ok;}

bool nerves(){
 Told check("nerves.txt");
 auto zone=[](float learns){auto m=regression::room();m->definition.playerStart={12,12};AiAgent a;a.name="lab_dir";a.id=stateId(a.name);a.x1=a.y1=1;a.x2=a.y2=23;a.learns=learns;m->aiAgents.push_back(a);return m;};
 auto word=[](const Game& g,const char* w){return LabAccess::scriptState(g,stateId(std::string("lab_dir")+w));};
 {auto g=play(zone(1));LabAccess::setGod(*g,true);run(*g,30);const float still=LabAccess::beatWait(*g,0),calm=LabAccess::nerves(*g)[0].calm;check(calm>40&&word(*g,"_fear")<5&&still<.95f,"standing about, calm "+two(calm)+": the next thing comes sooner (x"+two(still)+")");
  auto& p=LabAccess::player(*g);for(int i=0;i<60*12;++i){p.angle+=std::sin(i*.12f)*.16f;p.pos={12,12};g->update({},1/60.f);}const float jumpy=LabAccess::nerves(*g)[0].fear;check(jumpy>25&&LabAccess::beatWait(*g,0)>still,"looking over a shoulder for twelve seconds, fear "+two(jumpy)+" (x"+two(LabAccess::beatWait(*g,0))+")");
  run(*g,40);check(LabAccess::nerves(*g)[0].fear<jumpy*.3f,"it passes");}
 {auto g=play(zone(0));run(*g,3);check(LabAccess::nerves(*g).empty(),"an AI with learns=0 watches nobody");}
 {auto g=play(zone(1));LabAccess::setGod(*g,true);for(int i=0;i<60*6;++i){LabAccess::guestAt(*g,1,{13,12},0);LabAccess::nervesStep(*g,1/60.f);}check(word(*g,"_strayed")==0,"two together: nobody has strayed");
  for(int i=0;i<60*6;++i){LabAccess::guestAt(*g,1,{22,22},0);LabAccess::nervesStep(*g,1/60.f);}check(word(*g,"_strayed")!=0,"fourteen metres off for six seconds: somebody has");}
 // Four of them after one of you.
 for(float learns:{1.f,0.f}){auto g=play(zone(learns));LabAccess::setGod(*g,true);for(Vec2 at:{Vec2{4,4},Vec2{20,4},Vec2{4,20},Vec2{20,20}})LabAccess::spawnCreature(*g,{CreatureKind::Mutant,at},8);
  std::array<int,5> seen{};int most=0;for(int i=0;i<60*3;++i){g->update({},1/60.f);std::array<int,5> now{};for(const auto& e:LabAccess::enemies(*g))if(e.alive)++now[size_t(e.role)];most=std::max(most,now[size_t(Enemy::Role::Press)]);for(size_t k=0;k<5;++k)seen[k]=std::max(seen[k],now[k]);}
  if(learns>0)check(most==1&&seen[2]&&seen[3]&&seen[4],"one presses, one goes round, one has the way out, one waits (round "+std::to_string(seen[2])+", exit "+std::to_string(seen[3])+", hang "+std::to_string(seen[4])+")");
  else check(!most&&!seen[2]&&!seen[3]&&!seen[4],"with learns=0 they just come");}
 return check.ok;}
// Heads round corners.
bool peek(){
 Told check("peek.txt");
 // A wall across the room, its end at x 12, him on the north side of it looking south, you on the other.
 auto corner=[](bool guard){auto m=regression::room();m->structures.push_back({0,11.9f,12,12.1f,0,8});
  if(guard){auto who=regression::guard({12.5f,8.5f},{12.5f,8.5f});who.visual=ActorVisual::Cleanup;who.ai.sightRange=14;who.ai.patrol[0].look=0;who.keys[0].yaw=who.keys[1].yaw=0;m->actorTracks.push_back(who);}return m;};
 auto stand=[&](bool guard){auto g=play(corner(guard));auto& p=LabAccess::player(*g);p.pos={11.6f,13.6f};p.angle=-kPi*.5f;return g;};
 auto hold=[](Game& g,bool q,bool e,float seconds,bool run=false){InputState in;in.subdue=q;in.use=e;in.sprint=run;for(int i=0;i<int(seconds*60);++i)g.update(in,1/60.f);};
 {auto g=stand(false);hold(*g,false,true,.6f);const float right=g->player().lean;const Vec2 body=g->player().pos,head=g->view().pos;hold(*g,false,false,.6f);const float back=g->player().lean;hold(*g,true,false,.6f);const float left=g->player().lean;
  check(right>.38f&&left<-.38f&&back==0,"E held leans right, Q left, let go and the head comes back ("+two(right)+", "+two(back)+", "+two(left)+")");
  check(length(body-Vec2{11.6f,13.6f})<.01f&&length(head-body)>.38f,"the eyes move, the feet do not");}
 {auto g=stand(false);auto& p=LabAccess::player(*g);p.pos={23.f-.35f,18.f};hold(*g,false,true,.6f);check(g->player().lean<.25f&&g->player().lean>=0,"a wall in the way stops it short ("+two(g->player().lean)+")");}
 {auto g=stand(false);hold(*g,false,true,.6f,true);check(g->player().lean==0,"nobody leans at a run");}
 {auto g=stand(false);hold(*g,false,true,.6f);const auto& w=g->world();const Vec2 mark{12.6f,8.5f};const float z=g->player().z+g->player().eye;
  check(!w.rayClear(g->player().pos,z,mark,z)&&w.rayClear(g->player().head(),z,mark,z),"a head round the corner sees what the body cannot");}
 // And is seen: the same guard, the same wall, with and without the head out.
 {auto g=stand(true);const bool behind=LabAccess::guardSees(*g,0,{12.5f,8.5f},0);hold(*g,false,true,.6f);const float out=g->player().lean;const bool peeking=LabAccess::guardSees(*g,0,{12.5f,8.5f},0);
  LabAccess::player(*g).pos={12.6f,13.6f};LabAccess::player(*g).lean=0;const bool open=LabAccess::guardSees(*g,0,{12.5f,8.5f},0);
  check(open&&!behind&&peeking,"a guard does not see the body behind the wall, and does see the head round it (in the open "+std::to_string(open)+", behind "+std::to_string(behind)+", leaning "+two(out)+" "+std::to_string(peeking)+")");}
 return check.ok;}
// What it all looks like.
void show(Scene& s,Game& g,const std::string& label,Vec2 at,float z,Vec2 to,float pitch=0){LabAccess::setCamera(g,at,g.world().supportBelow(at.x,at.y,z,true)+.01f,std::atan2(to.y-at.y,to.x-at.x),pitch);s.renderer->render(g);s.renderer->render(g);s.shoot(label);}
void pictures(Scene& s,const Frame&){if(!s.last())return;
 {const auto c=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/"Starter Map.rmc");auto held=std::make_unique<Game>(c);Game& g=*held;LabAccess::setGod(g,true);
  for(size_t i=0;i<c->maps.size();++i)if(c->maps[i]->name=="Starter Map / Waterworks Yard")LabAccess::loadLevel(g,int(i));LabAccess::playerCamera(g);run(g,1);
  show(s,g,"yard two doors",{9.4f,5.4f},1,{9.4f,7.5f},-4);show(s,g,"yard from behind",{9.4f,9.7f},1,{9.4f,7.5f},-4);show(s,g,"yard pane close",{8.f,6.4f},1,{8.f,7.5f});
  LabAccess::strikeDoor(g,{8.f,7.55f,1.6f},{0,1,0},10);LabAccess::strikeDoor(g,{10.8f,7.55f,Door::boardHeight(2)},{0,1,0},45,true);run(g,1.5f);show(s,g,"yard broken",{9.4f,5.4f},1,{9.4f,7.5f},-8);show(s,g,"yard pane out close",{8.f,6.4f},1,{8.f,7.5f},-6);}
 for(int level:{71,72}){auto held=std::make_unique<Game>();Game& g=*held;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);LabAccess::playerCamera(g);run(g,.5f);int n=0;for(const auto& d:g.world().doors())if(d.glazed()&&n<2){const Vec2 c=d.centre();for(float side:{-1.8f,1.8f})for(float along:{0.f,.7f,-.7f}){const Vec2 at=c+d.normal()*side+d.tangent()*along;if(!LabAccess::hullFits(g,at,g.world().floorHeight(at.x,at.y)+.05f,1.72f))continue;show(s,g,std::to_string(level)+" clinic door "+std::to_string(n),at,g.world().floorHeight(at.x,at.y)+1,c);side=9;break;}++n;}}
 {auto g=play(regression::room());LabAccess::setGod(*g,true);LabAccess::equip(*g,WeaponId::Handgun);run(*g,1.5f);LabAccess::playerCamera(*g);auto shot=[&](const char* n){s.renderer->render(*g);s.renderer->render(*g);s.shoot(n);};shot("gun bare");LabAccess::takeGood(*g,stateId("suppressor"));run(*g,.2f);shot("gun fitted");InputState aim{};aim.guard=true;run(*g,1,aim);shot("gun fitted, aimed");}
 {auto held=std::make_unique<Game>();Game& g=*held;g.showTitleScreen();g.openTitlePage(Game::TitlePage::NewGame);g.update({},1/60.f);s.renderer->render(g);s.shoot("new game page");}
}
const bool pics=add({.name="door-look",.summary="Pictures: glazed and boarded doors whole and broken, the suppressor on the gun, the New Game page",.fixtures={"door-look"},.capture=pictures,
 .metrics=[](Scene& s,Report& r){r.check("pictures taken",s.shots.size()>9,std::to_string(s.shots.size()));}});
const bool a=add({.name="door-play",.summary="glazed doors, boards, doors blocked by what stands behind them, guards who kick them in; the records and the save",.needsGpu=false,.standalone=doors});
const bool b=add({.name="suppressor",.summary="the handgun's suppressor, the three difficulties and where a new game may start",.needsGpu=false,.standalone=quiet});
const bool e=add({.name="peek",.summary="holding Q or E with nothing else to do leans: the eyes go, the feet stay, and a guard can see the head",.needsGpu=false,.standalone=peek});
const bool c=add({.name="nerves",.summary="the director reading the players: fear, calm, who has strayed, and a role for each of a pack",.needsGpu=false,.standalone=nerves});
}}
