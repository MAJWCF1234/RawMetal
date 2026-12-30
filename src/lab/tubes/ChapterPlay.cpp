// Chapter 2, played. One game, from the Research Intake's door to the last line of the ending, using a
// player's keys for movement and interaction, with a selectable combat profile: every lock is a lock, every switch gets a hand on it, D4's parts are picked up and carried. Whoever plays it
// goes to whatever can be reached next, nearest first, or in an order drawn from a seed, and some runs save and load on the way.
// The room walk says each room can be crossed. It never noticed that you could be shut out of the ending. This does.
#include "lab/ChapterRoutes.h"
#include "game/ai/Navigation.h"
#include <chrono>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <filesystem>
namespace retro::lab {
namespace {
struct RoomPlan {struct Edge {int to=0;float cost=1;bool low=false;};struct Node {Key key{};Step here{};std::vector<Edge> edges;};std::vector<Way> ways;std::vector<Door> doors;std::vector<Node> nodes;std::map<Key,int> index;float floor=0;};
// Which half-metre squares of a room lead to which, every door open. Working it out is three seconds a room, so it is kept
// on disk for as long as the map file is the same one. Bump the number when the walking rules change.
constexpr int PlanVersion=28;
std::filesystem::path mapFile(int room){char head[8];std::snprintf(head,sizeof head,"%03d ",room);for(const auto& f:std::filesystem::directory_iterator(std::filesystem::path(__FILE__).parent_path()/"../../assets/campaigns/maps"))if(f.path().filename().string().rfind(head,0)==0)return f.path();return {};}
RoomPlan roomPlan(int room,const std::vector<int>& rooms){
 RoomPlan r;std::ifstream map(mapFile(room),std::ios::binary);const std::string text((std::istreambuf_iterator<char>(map)),{});unsigned long long hash=1469598103934665603ull+PlanVersion;for(unsigned char c:text)hash=(hash^c)*1099511628211ull;
 const auto file=std::filesystem::path(__FILE__).parent_path()/"../../../.build/routes"/(std::to_string(room)+"-"+std::to_string(hash)+".txt");
 auto world=[&](Game& s){s.setDeveloperMode(true);LabAccess::loadLevel(s,room);};
 {std::ifstream in(file);size_t ways=0,nodes=0,doors=0;if(in>>r.floor>>ways>>doors>>nodes){
   for(size_t i=0;i<ways;++i){Way w;in>>w.other>>w.side>>w.in.x>>w.in.y>>w.out.x>>w.out.y>>w.z>>w.width;r.ways.push_back(w);}
   for(size_t i=0;i<doors;++i){Door d;in>>d.left>>d.right>>d.y>>d.z>>d.alongY>>d.maxOpen>>d.requireState>>d.requireValue>>d.requireControl>>d.requireEnemiesClear;r.doors.push_back(d);}
   for(size_t i=0;i<nodes;++i){RoomPlan::Node n;int a,b,c;size_t edges;in>>a>>b>>c>>n.here.at.x>>n.here.at.y>>n.here.z>>edges;n.key={a,b,c};for(size_t e=0;e<edges;++e){RoomPlan::Edge x;in>>x.to>>x.cost>>x.low;n.edges.push_back(x);}r.index[n.key]=int(i);r.nodes.push_back(std::move(n));}
   if(in&&r.nodes.size()==nodes)return r;r={};}}
 Game s;world(s);r.floor=0;r.doors=s.world().doors();World& w=LabAccess::world(s);
 for(auto& d:r.doors){const Vec2 c=d.centre();d.z+=w.floorHeight(c.x,c.y);}   // a door says how far over its floor it stands
 swingOpen(w);r.ways=waysOut(s,room,rooms,true);
 std::vector<int> open;auto node=[&](Step at){const Key k=keyOf(at);const auto [it,fresh]=r.index.try_emplace(k,int(r.nodes.size()));if(fresh){r.nodes.push_back({k,at,{}});open.push_back(it->second);}return it->second;};
 std::vector<std::pair<int,int>> starts;for(size_t i=0;i<r.ways.size();++i){Step in{r.ways[i].in,r.ways[i].z,false};in.at={(std::floor(in.at.x/Cell)+.5f)*Cell,(std::floor(in.at.y/Cell)+.5f)*Cell};starts.push_back({node(in),0});}
 if(starts.empty())node({w.definition().playerStart,w.supportBelow(w.definition().playerStart.x,w.definition().playerStart.y,w.definition().spawnHeight+.5f),false});   // every way in is shut from this side: begin where the map does
 while(!open.empty()){const int at=open.back();open.pop_back();const Step here=r.nodes[size_t(at)].here;
  bool byDoor=false;for(const auto& x:r.doors)byDoor|=std::fabs(x.z-here.z)<2&&length(x.nearestOnLine(here.at)-here.at)<1.1f;
  // A doorway need not line up with half-metre squares. Beside one, a square may stand a hand to the side of its middle.
  const Vec2 mid{(std::floor(here.at.x/Cell)+.5f)*Cell,(std::floor(here.at.y/Cell)+.5f)*Cell};
  for(int d=0;d<4;++d){const Vec2 dir{float((d==0)-(d==1)),float((d==2)-(d==3))};bool made=false;for(const float off:{0.f,.12f,-.12f,.22f,-.22f}){if(made||(off!=0&&!byDoor))break;const Vec2 to=mid+dir*Cell+Vec2{dir.y,dir.x}*off;if(to.x<0||to.y<0||to.x>24||to.y>24)continue;bool burns=false;for(const auto& h:w.hazards())burns|=to.x>h.x1&&to.x<h.x2&&to.y>h.y1&&to.y<h.y2&&here.z>h.bottom-.5f&&here.z<h.top;
   for(const float height:{Player::StandingHeight,Player::CrouchedHeight,Player::ProneHeight}){const bool low=height<Player::StandingHeight;float end=here.z,lift=.21f;   // lift: how far up the treads already underfoot reach
    if(!aiWalkSegment(w,here.at,here.z,to,height,&end)){const float up=w.supportBelow(to.x,to.y,here.z+.62f);float back=0;if(up<here.z+.05f||up>here.z+.55f||!aiWalkSegment(w,to,up,here.at,height,&back)||std::fabs(back-here.z)>.26f)continue;end=up;lift=.4f;}
    if(!LabAccess::propsClear(s,to,end+lift,height-lift+.02f))continue;bool brink=false;for(const Vec2 o:{Vec2{.3f,0},Vec2{-.3f,0},Vec2{0,.3f},Vec2{0,-.3f}})brink|=std::fabs(w.supportBelow(to.x+o.x,to.y+o.y,end+.5f)-end)>.45f;
    const int n=node({to,end,false});r.nodes[size_t(at)].edges.push_back({n,burns?60.f:brink?10.f:low?3.f:1.f,low});made=true;break;}}
   // Up onto something chest high: jump at it and the arms do the rest. Nobody does that if there is a stair.
   if(const auto* pool=made?nullptr:w.waterAt(here.at.x,here.at.y);pool&&here.z<pool->surface)for(int out=1;out<3&&!made;++out){   // (two squares: a kerb is narrower than the gap between them)
    const Vec2 to=mid+dir*(Cell*float(out));const float up=w.supportBelow(to.x,to.y,here.z+1.9f);if(up<=here.z+.55f)continue;
    bool open=LabAccess::hullFits(s,to,up+.02f,1.3f);for(float z=here.z+.3f;open&&z<up;z+=.12f)open=LabAccess::hullFits(s,here.at,z,.4f);   // not up through a deck
    for(int k=0;open&&k<2*out;++k)open=LabAccess::hullFits(s,here.at+(to-here.at)*(float(k)/float(2*out)),up+.05f,1.3f);
    if(open){const int n=node({to,up,false});r.nodes[size_t(at)].edges.push_back({n,40.f,false});made=true;}}
   // Off the edge and down, if it is a drop anybody would take. There is no way back up it, which is the point.
   if(!made){const Vec2 to=mid+dir*Cell;const float down=w.supportBelow(to.x,to.y,here.z+.1f);if(down<here.z-.45f&&down>here.z-3.3f&&[&]{for(float t=.2f;t<=1.01f;t+=.2f){const Vec2 q=here.at+(to-here.at)*t;const float tall=w.clearanceAbove(here.at.x,here.at.y,here.z+.1f)-here.z<1.4f?Player::ProneHeight:1.3f;if(!w.fits(q.x,q.y,here.z+.05f,tall)||!LabAccess::hullFits(s,q,here.z+.05f,tall))return false;}return true;}()&&LabAccess::hullFits(s,to,down+.02f,Player::ProneHeight)){const int n=node({to,down,false});r.nodes[size_t(at)].edges.push_back({n,40.f,false});}}}}
 // A roof and the dirt under a floor both look like somewhere to stand. Nobody gets far on either.
 {std::vector<Way> good;for(size_t i=0;i<r.ways.size();++i){std::vector<int> todo{starts[i].first};std::set<int> had{starts[i].first};while(!todo.empty()&&had.size()<40){const int n=todo.back();todo.pop_back();for(const auto& e:r.nodes[size_t(n)].edges)if(had.insert(e.to).second)todo.push_back(e.to);}if(had.size()>=40)good.push_back(r.ways[i]);}r.ways=good;}
 std::filesystem::create_directories(file.parent_path());std::ofstream o(file);o.precision(7);o<<r.floor<<' '<<r.ways.size()<<' '<<r.doors.size()<<' '<<r.nodes.size()<<'\n';
 for(const auto& x:r.ways)o<<x.other<<' '<<x.side<<' '<<x.in.x<<' '<<x.in.y<<' '<<x.out.x<<' '<<x.out.y<<' '<<x.z<<' '<<x.width<<'\n';
 for(const auto& d:r.doors)o<<d.left<<' '<<d.right<<' '<<d.y<<' '<<d.z<<' '<<d.alongY<<' '<<d.maxOpen<<' '<<d.requireState<<' '<<d.requireValue<<' '<<d.requireControl<<' '<<d.requireEnemiesClear<<'\n';
 for(const auto& n:r.nodes){o<<std::get<0>(n.key)<<' '<<std::get<1>(n.key)<<' '<<std::get<2>(n.key)<<' '<<n.here.at.x<<' '<<n.here.at.y<<' '<<n.here.z<<' '<<n.edges.size();for(const auto& e:n.edges)o<<' '<<e.to<<' '<<e.cost<<' '<<e.low;o<<'\n';}
 return r;
}
struct Errand {enum Kind {Use,Talk,Stand,Carry} kind=Use;int room=0,index=0;Vec2 at{};float z=0;std::string name;StateId id=0;Vec2 lo{},hi{};float bottom=0,top=0;bool taped=false;};
struct Spot {int room=0;Step step;};
std::map<StateId,std::string> names;
std::string named(StateId id){auto it=names.find(id);return it==names.end()?std::to_string(id):it->second;}
void learnNames(){if(!names.empty())return;
 for(const auto& f:std::filesystem::directory_iterator(std::filesystem::path(__FILE__).parent_path()/"../../assets/campaigns/maps")){std::ifstream in(f.path());std::string line,word;while(std::getline(in,line)){line+='|';for(char c:line){if(std::isalnum(static_cast<unsigned char>(c))||c=='_'||c=='.'){word+=c;continue;}if(word.size()>3&&!std::isdigit(static_cast<unsigned char>(word[0])))names.try_emplace(stateId(word),word);word.clear();}}}}
struct Watch {double& to;std::chrono::steady_clock::time_point from=std::chrono::steady_clock::now();~Watch(){to+=std::chrono::duration<double>(std::chrono::steady_clock::now()-from).count();}};
constexpr float Tick=.05f; // Maximum step accepted by Game::update.
std::vector<int> roomsOf(int chapter){std::vector<int> all;if(chapter==1){for(int i=4;i<=67;++i)all.push_back(i);}else{for(int i=68;i<=109;++i)all.push_back(i);for(int i=180;i<=204;++i)all.push_back(i);}return all;}
enum class Skill { Noob, Pro, God, Flow };
class Player2 {   // the one at the keys
public:
 std::unique_ptr<Game> g=std::make_unique<Game>();std::ofstream& o;std::mt19937 dice;bool shuffle=false,saves=false;
 std::vector<int> rooms;float seconds=0,metres=0;unsigned ticks=0;int fights=0,assists=0,done=0,loads=0,deaths=0,jumps=0,drops=0;std::set<std::string> gaveUp,outOfReach;std::set<StateId> stoodIn;std::set<size_t> tiedDead;std::map<int,std::vector<Door>> doorsSeen;struct Known {std::vector<Terminal> ts;std::vector<std::string> titles;std::vector<float> floors;std::vector<TimedSequence> clocks;};std::map<int,Known> known;   // a room out of earshot is unloaded: go by memory
 std::map<StateId,std::pair<int,int>> worked;std::set<std::pair<StateId,int>> said;std::set<int> been;
 std::string ending;double onScouts=0,onTicks=0,onReach=0;
 int chapter=2;Player2(std::ofstream& out,unsigned seed,bool save,int which):o(out),dice(seed),shuffle(seed!=0),saves(save),chapter(which){rooms=roomsOf(which);}
 // A door that waits for the room to be cleared wants the ones who are asleep as well.
 bool clearing(){for(const auto& d:g->world().doors())if(d.requireEnemiesClear)return true;return false;}
 int st(const char* s)const{return LabAccess::scriptState(*g,stateId(s));}
 Player& me(){return LabAccess::player(*g);}
 Skill skill=Skill::Flow;
 bool expert()const{return skill==Skill::Pro||skill==Skill::God;}
 struct EndEncounter{};
 bool intake=false;
 int heals=0,guardHeals=0;
 float strafePhase=0;
 float lowHealth=100;
 unsigned shots=0,punches=0;
 std::map<size_t,int> orders;
 std::set<size_t> reached,fullDamage;
 std::map<size_t,int> treatments,patients;
 void logOrders(){
  const auto& people=LabAccess::friendlies(*g);
  for(size_t i=0;i<people.size();++i){
   if(people[i].level!=g->level()||people[i].track().ai.mode!=ActorAiMode::Guard)continue;
   const auto& t=people[i].track();
   const bool down=t.health>0&&t.damageState&&g->state(t.damageState)>=t.health;
   if(down&&fullDamage.insert(i).second)
    o<<"  full damage "<<n1(seconds,2)<<" s room "<<g->level()<<" guard "<<i<<'\n';
   auto field=[&](const char* key){return LabAccess::actorField(*g,i,key);};
   if(t.ai.role==GuardSquadRole::Medic){
    const int used=field("support_used"),patient=field("support_target");
    if(used>treatments[i])++guardHeals;
    if(used>treatments[i])o<<"  treated "<<n1(seconds,2)<<" s room "<<g->level()<<" medic "<<i<<" patient "<<patients[i]-1<<'\n';
    if(patient&&patient!=patients[i])o<<"  responding "<<n1(seconds,2)<<" s room "<<g->level()<<" medic "<<i<<" patient "<<patient-1<<'\n';
    treatments[i]=used;patients[i]=patient;
   }
   const int remaining=field("cut_ms");
   if(remaining>orders[i])reached.erase(i);
   if(remaining>orders[i])o<<"  cutoff "<<n1(seconds,2)<<" s room "<<g->level()<<" guard "<<field("cut_from")-1<<" sends "<<i
     <<" to "<<n1(field("cut_x")*.001f,2)<<","<<n1(field("cut_y")*.001f,2)<<" from "<<n1(people[i].pose.position.x,2)<<","<<n1(people[i].pose.position.y,2)<<'\n';
   if(remaining>0&&!down&&field("cut_room")==g->level()+1&&
      lengthSq(people[i].pose.position-Vec2{field("cut_x")*.001f,field("cut_y")*.001f})<=.35f*.35f&&reached.insert(i).second)
    o<<"  reached cutoff "<<n1(seconds,2)<<" s room "<<g->level()<<" guard "<<i<<'\n';
   orders[i]=remaining;
  }
 }
 std::mt19937 aimDice{12345}; // misses should never redraw the route
 struct Target {Vec2 d{};float height=0,range=1e6f;ShotKind kind=ShotKind::None;int index=-1;};
 Target acquire(ShotKind lockKind=ShotKind::None,int lockId=-1){
  Target best;
  auto consider=[&](Vec2 at,float z,ShotKind kind,int index){
   const Vec2 d=at-me().pos;const float r=length(d);
   const bool lock=kind==lockKind&&index==lockId;
   if(best.kind==lockKind&&best.index==lockId&&lockId>=0&&!lock)return;
   if((!lock&&r>=best.range)||r>(skill==Skill::Noob?10.f:18.f))return;
   // The bot must turn its camera to find a flanker. A hit prompts a
   // physical scan, never a reference to the attacker's coordinates.
   if(r>1.f&&dot(d,Vec2{std::cos(me().angle),std::sin(me().angle)})<r*.5f)return;
   if(!g->soundRayClear(at,z,me().pos,me().z+me().eye))return;
   const float height=z-me().z-me().eye;
   if(expert()){
    const float inv=1.f/std::max(.01f,std::hypot(r,height));
    auto hit=LabAccess::trace(*g,{me().pos.x,me().pos.y,me().z+me().eye},{d.x*inv,d.y*inv,height*inv},r+2);
    if(hit.kind!=kind||hit.index!=index)return;
   }
   best={d,height,r,kind,index};
  };
  const auto& enemies=LabAccess::enemies(*g);
  for(size_t i=0;i<enemies.size();++i){
   const auto& e=enemies[i];if(!e.alive||e.companion()||e.sleeping()||e.chase>=0)continue;
   if(expert())consider(e.pos,e.bodyBottom()+.89f*(e.bodyTop()-e.bodyBottom()),ShotKind::Enemy,int(i));
   consider(e.pos,(e.bodyBottom()+e.bodyTop())*.5f,ShotKind::Enemy,int(i));
  }
  const auto& people=LabAccess::friendlies(*g);
  for(size_t i=0;i<people.size();++i)if(!LabAccess::npcDown(*g,i)&&LabAccess::npcHostile(*g,i)){
   const auto& npc=people[i];
   if(intake&&npc.level!=68)continue;
   const Vec2 at=npc.pose.position+g->chunkOffset(LabAccess::npcMapNumber(*g,i))-g->chunkOffset(g->level());
   if(expert())consider(at,npc.pose.z+npc.track().scale*.89f,ShotKind::Npc,int(i));
   consider(at,npc.pose.z+npc.track().scale*.65f,ShotKind::Npc,int(i));
  }
  return best;
 }
 float nextFight=0,lastHit=-10,lastScan=-10,lastShot=-10;
 bool seekingHealth=false;
 int pickupsUsed=0;
 void fight(){
  if(skill==Skill::Flow||seconds<nextFight||g->holdingClutter()||g->dialogueView()||g->captured())return;
  const bool novice=skill==Skill::Noob;
  const bool elite=skill==Skill::God;
  nextFight=seconds+(novice?.5f:.15f);
  auto target=acquire();
  if(target.range>20&&lastHit>lastScan&&seconds-lastHit<2.f){
   lastScan=seconds;
   const float turn=Tick*(elite?6.f:novice?2.8f:4.5f);
   for(float yaw=0;yaw<5.3f&&target.range>20&&!g->dead();yaw+=turn){
    me().angle+=turn;tick({});target=acquire();
   }
  }
  if(target.range>20)return;
  idle(novice?.65f:elite?.1f:.25f);
  const float until=seconds+5;
  float trigger=seconds;
  int aimedAt=target.index;
  ShotKind aimedKind=target.kind;
  std::uniform_real_distribution<float> error(-1,1);
  while(seconds<until&&!g->dead()&&!g->dialogueView()&&!g->captured()){
   target=elite?acquire(aimedKind,aimedAt):acquire();if(target.range>20)break;
   InputState input{};
   WeaponId pick=WeaponId::Fists;
   const auto current=g->activeFirearm();
   // At close range, hold the shotgun through short strafes instead of
   // restarting a weapon switch each time a target crosses three metres.
   const float closeRange=elite?(current==WeaponId::Shotgun?5.f:4.f):3.f;
   const auto first=!novice&&target.range<closeRange?WeaponId::Shotgun:WeaponId::Handgun;
   const WeaponId choices[]={first,current,WeaponId::Handgun,WeaponId::Shotgun,WeaponId::MachinePistol};
   if(!novice)for(auto id:choices)if(g->ownsWeapon(id)&&me().pool(id).loaded>0){pick=id;break;}
   if(pick==WeaponId::Fists)for(auto id:choices)
    if(g->ownsWeapon(id)&&me().pool(id).total>0){pick=id;break;}
   if(pick==WeaponId::Fists&&target.range>1.6f)break;
   // Crosshair travel and target recognition cost time even with a clear trace.
   if(target.kind!=aimedKind||target.index!=aimedAt){
    trigger=std::max(trigger,seconds+(elite?.12f:novice?.45f:.25f));
    aimedKind=target.kind;aimedAt=target.index;
   }
   const float side=std::fmod(until-seconds+strafePhase,1.6f);
   const bool strafing=!novice&&target.range>2.f&&(side<.38f||(side>.8f&&side<1.18f));
   const float miss=novice?.055f:elite?.004f:strafing?.043f:.029f;
   const float turn=std::remainder(std::atan2(target.d.y,target.d.x)-me().angle,6.2831853f);
   const float limit=Tick*(elite?6.f:novice?2.8f:4.5f);
   me().angle+=std::clamp(turn,-limit,limit)+miss*error(aimDice);
   if(std::fabs(turn)>limit)trigger=std::max(trigger,seconds+Tick);
   me().pitch=140.f*(std::atan2(target.height,target.range)+miss*error(aimDice));
   const bool pressured=elite&&(me().health<70||seconds-lastHit<2.f);
   if(!novice&&target.range<(target.kind==ShotKind::Enemy||pressured?3.5f:1.6f)&&pick!=WeaponId::Fists){
    const Vec2 back=me().pos-normalized(target.d)*.65f;
    if(std::fabs(g->world().floorHeight(back.x,back.y)-me().z)<.4f)input.back=true;
   }
   if(strafing){
    input.left=side<.38f;input.right=side>.8f&&side<1.18f;
   }
   if(!g->weaponSwitchPhase()&&!g->reloadDuration()){
    if(g->equippedWeapon()!=pick)input.weaponSlot=int(pick)+1;
    else if(pick!=WeaponId::Fists&&!me().pool(pick).loaded)input.reload=true;
    else if(seconds>=trigger){input.fire=true;trigger=seconds+(novice?.55f:elite?.2f:.3f);}
   }
   if(elite&&!seekingHealth&&me().health<=70&&!g->medkits()&&target.range>3.f&&resupply(true))break;
   const unsigned fired=shots;
   tick(input);
   if(shots!=fired){
    lastShot=seconds;
    o<<"  shot "<<shots<<" at "<<n1(seconds,2)<<" s, weapon "<<int(pick)<<" target "<<int(target.kind)<<"/"<<target.index<<" at "<<n1(target.range)<<" m";
    if(target.kind==ShotKind::Npc&&size_t(target.index)<LabAccess::friendlies(*g).size()){
     const auto& t=LabAccess::friendlies(*g)[size_t(target.index)].track();
     o<<" damage "<<g->state(t.damageState)<<"/"<<t.health;
    }
    o<<'\n';
   }
  }
  nextFight=seconds+.5f;
 }
 void assist(){
  // A clear ray is required even for guards behind an unopened door.
  auto visible=[&](Vec2 at,float z){return lengthSq(at-me().pos)<=18.f*18.f&&g->soundRayClear(at,z,me().pos,me().z+me().eye);};
  for(auto& e:LabAccess::enemies(*g))if(e.alive&&!e.companion()&&(!e.sleeping()||clearing())&&e.chase<0&&visible(e.pos,e.z+.55f)){
   LabAccess::damageEnemy(*g,e,1e6f);++assists;}
  if((ticks&3)==0){const auto& people=LabAccess::friendlies(*g);for(size_t i=0;i<people.size();++i)
   if(!LabAccess::npcDown(*g,i)&&LabAccess::npcHostile(*g,i)
      &&visible(people[i].pose.position+g->chunkOffset(LabAccess::npcMapNumber(*g,i))-g->chunkOffset(g->level()),
                people[i].pose.z+people[i].track().scale*.85f)){
    ++fights;LabAccess::killNpc(*g,i,me().pos);}}
 }
 void tick(const InputState& keys){
  if(g->dead())return;
  if(me().health<=(skill==Skill::Noob?35:65)&&g->medkits()>0&&!g->dialogueView()&&!g->captured()){
   for(const auto& item:g->inventoryItems())if(item.key==2){const int kits=g->medkits();g->useItem(item);heals+=kits-g->medkits();o<<"  first aid in "<<g->level()<<", health "<<me().health<<'\n';break;}
  }
  if(skill==Skill::Flow)assist();
  ++ticks;
  InputState k=keys;if(g->captured())k.use=int(seconds*8)%2==0;
  const auto weapon=g->activeFirearm();const int rounds=g->firearmPool().total;
  const auto punch=g->punchAge();
  const float beforeHP=me().health;
  {Watch w_{onTicks};g->update(k,Tick);}seconds+=Tick;been.insert(g->level());
  if(me().health<beforeHP)lastHit=seconds;
  // Who did that? Everybody within reach, and anything flying.
  if(skill==Skill::Flow&&beforeHP-me().health>=5){o<<"  hit "<<n1(beforeHP-me().health,1)<<" in "<<g->level()<<" at "<<n1(seconds,2)<<" s, stood "<<n1(me().pos.x,2)<<','<<n1(me().pos.y,2)<<','<<n1(me().z,2)<<" vz "<<n1(me().verticalVelocity,1);
   for(const auto& e:LabAccess::enemies(*g))if(e.alive&&length(e.pos-me().pos)<3.5f)o<<" | creature "<<int(e.kind)<<(e.companion()?" ours":"")<<" at "<<n1(e.pos.x,2)<<','<<n1(e.pos.y,2)<<','<<n1(e.z,2)<<" hp "<<n1(e.hp)<<" windup "<<n1(e.windup,2)<<" strike "<<n1(e.strike,2)<<" chase "<<n1(float(e.chase),1);
   for(const auto& c:LabAccess::propsIn(*g,g->level()))if(!c.broken&&length(c.pos-me().pos)<1.6f&&(length(c.velocity)>1||std::fabs(c.vz)>1))o<<" | prop "<<c.model<<" at "<<n1(c.pos.x,2)<<','<<n1(c.pos.y,2)<<','<<n1(c.z,2)<<" v "<<n1(length(c.velocity),1)<<'/'<<n1(c.vz,1)<<" "<<n1(c.mass(),1)<<"kg";o<<'\n';}
  if(me().health>beforeHP){++pickupsUsed;o<<"  recovered "<<n1(seconds,2)<<" s health "<<me().health<<'\n';}
  if(skill!=Skill::Flow)logOrders();
  if(k.fire&&me().pool(weapon).total<rounds)++shots;
  if(k.fire&&g->punchAge()<punch)++punches;
  if(me().health<lowHealth){const float prev=lowHealth;lowHealth=me().health;if(int(prev/5)!=int(lowHealth/5))o<<"  health "<<lowHealth<<" in "<<g->level()<<" at "<<seconds<<" s\n";}
  // Dead men don't need tying up. The loader used to throw the whole save out over one.
  {const auto& people=LabAccess::friendlies(*g);for(size_t i=0;i<people.size();++i){const auto& t=people[i].track();if(!t.deadState||!g->state(t.deadState)||!LabAccess::actorField(*g,i,"restraint")||!tiedDead.insert(i).second)continue;
   o<<"  FAIL  tied up and dead: NPC "<<i<<" ("<<people[i].definition->name<<") map "<<people[i].level<<" clip "<<people[i].pose.clip;for(const char* f:{"restraint","restraint_ms","winded_ms","rise_ms","death_ms","guard_burst_ms","guard_stowed","killed_by_player","hit_kind"})o<<' '<<f<<' '<<LabAccess::actorField(*g,i,f);o<<" at "<<seconds<<" s\n";}}
  if(g->dead()){++deaths;o<<"  FAIL died in room "<<g->level()<<" at "<<seconds<<" s\n";}
  if(intake&&(g->dead()||fullDamage.size()>=4||g->level()!=68||ticks>=2400))throw EndEncounter{};
 }
 void idle(float t){for(int i=0;i<int(std::ceil(t/Tick-.0001f))&&!g->dead();++i)tick({});}
 Vec2 globalOf(int room,Vec2 at)const{return at+g->chunkOffset(room);}
 // ---- the floor plan ----
 static inline std::map<int,RoomPlan> plans;std::map<int,std::set<Key>> bad;   // squares that turned out not to be a good idea
 const RoomPlan& plan(int room){auto it=plans.find(room);if(it!=plans.end())return it->second;Watch w_{onScouts};return plans.emplace(room,roomPlan(room,rooms)).first->second;}
 // A shut door on the border hides the way from its own side. The other side has it, so take it from there.
 void link(){for(int room:rooms)plan(room);for(int room:rooms){const auto ways=plan(room).ways;for(const Way& w:ways){const auto it=plans.find(w.other);if(it==plans.end())continue;Way back=w;back.other=room;back.in=globalOf(room,w.out)-g->chunkOffset(w.other);back.out=globalOf(room,w.in)-g->chunkOffset(w.other);back.side=w.side=='N'?'S':w.side=='S'?'N':w.side=='E'?'W':'E';
   bool have=false;for(const Way& x:it->second.ways)have|=x.other==room&&length(x.in-back.in)<1.2f&&std::fabs(x.z-w.z)<1;if(!have)it->second.ways.push_back(back);}}}
 std::vector<bool> locks(int room){std::vector<bool> l;const auto& ds=plan(room).doors;{const auto& seen=LabAccess::chunkWorld(*g,room).doors();if(!seen.empty())doorsSeen[room]=seen;}const auto& now=doorsSeen[room];for(size_t i=0;i<ds.size();++i)l.push_back(((LabAccess::scriptDoorLocked(*g,ds[i])&&!(i<now.size()&&now[i].opening&&now[i].open>.75f))||ds[i].maxOpen<(room<68?.3f:.5f)));return l;   // locked and standing open is open
 }
 bool barred(int room,const Way& way){   // a locked door standing right on the border, on either side of it
  auto on=[&](int r){const auto shut=locks(r);const auto& ds=plan(r).doors;for(size_t i=0;i<ds.size();++i){if(!shut[i]||std::fabs(ds[i].z+floorOf(r)-way.z)>2.2f)continue;const Vec2 c=globalOf(r,ds[i].centre()),a=globalOf(room,way.in),b=globalOf(room,way.out),d=b-a;const float t=std::clamp(dot(c-a,d)/std::max(.01f,lengthSq(d)),0.f,1.f);
    if(length(a+d*t-c)<(ds[i].right-ds[i].left)*.5f+.25f)return true;}return false;};
  return on(room)||on(way.other);}
 float floorOf(int room){return plan(room).floor;}
 // Everywhere the legs can get to from here, a room at a time, with what is locked shut.
 Flood ground(int room,int start){const RoomPlan& r=plan(room);const auto shut=locks(room);std::vector<char> no(r.nodes.size(),0);
  for(size_t d=0;d<shut.size();++d)if(shut[d]){const Door& door=r.doors[d];for(size_t i=0;i<r.nodes.size();++i){const Step& s=r.nodes[i].here;const float across=door.alongY?s.at.x-door.y:s.at.y-door.y,along=door.alongY?s.at.y:s.at.x;if(std::fabs(across)<.36f&&along>door.left-.2f&&along<door.right+.2f&&std::fabs(s.z-door.z-r.floor)<2.2f)no[i]=1;}}
  // A powered hazard can become passable after operating its controls.
  std::vector<float> risk;
  if(skill!=Skill::Noob)for(const auto& h:LabAccess::chunkWorld(*g,room).hazards()){
   if(h.damagePerSecond<20||h.period>0||!g->hazardActive(h)||!h.enabledFlag)continue;
   if(risk.empty())risk.resize(r.nodes.size());
   for(size_t i=0;i<r.nodes.size();++i){const Step& s=r.nodes[i].here;
    if(s.z<h.top&&s.z+1.5f>h.bottom&&s.at.x>h.x1-.2f&&s.at.x<h.x2+.2f&&s.at.y>h.y1-.2f&&s.at.y<h.y2+.2f)risk[i]=std::max(risk[i],h.damagePerSecond);}
  }
  // Prefer a detour, but a moving press may be the only path to its isolator.
  for(const auto& c:LabAccess::chunkWorld(*g,room).compactors()){
   if(c.stopState&&LabAccess::scriptState(*g,c.stopState))continue;
   if(risk.empty())risk.resize(r.nodes.size());
   for(size_t i=0;i<r.nodes.size();++i){const Step& s=r.nodes[i].here;
    if(s.z>=c.bed-.4f&&s.z<c.raised&&s.at.x>c.x1-.35f&&s.at.x<c.x2+.35f&&s.at.y>c.y1-.35f&&s.at.y<c.y2+.35f)risk[i]+=80;}
  }
  if(const auto it=bad.find(room);it!=bad.end())for(const Key& k:it->second)if(const auto n=r.index.find(k);n!=r.index.end())no[size_t(n->second)]=1;
  Flood f;std::vector<float> cost(r.nodes.size(),1e9f);using Next=std::tuple<float,int,int,Step>;const auto later=[](const Next& a,const Next& b){return std::get<0>(a)>std::get<0>(b);};std::priority_queue<Next,std::vector<Next>,decltype(later)> next(later);
  cost[size_t(start)]=0;next.push({0.f,start,start,r.nodes[size_t(start)].here});std::vector<char> seen(r.nodes.size(),0);
  while(!next.empty()){const auto [spent,at,parent,step]=next.top();next.pop();if(seen[size_t(at)])continue;seen[size_t(at)]=1;f.seen.try_emplace(r.nodes[size_t(at)].key,r.nodes[size_t(parent)].key,step);
   for(const auto& e:r.nodes[size_t(at)].edges){if(no[size_t(e.to)]||seen[size_t(e.to)])continue;const float all=spent+e.cost+(risk.empty()?0.f:risk[size_t(e.to)]);if(all>=cost[size_t(e.to)])continue;cost[size_t(e.to)]=all;Step s=r.nodes[size_t(e.to)].here;s.low=e.low;next.push({all,e.to,at,s});}}
  return f;}
 int nodeAt(int room,Vec2 at,float z){const RoomPlan& r=plan(room);int best=-1;float near_=1.3f;for(size_t i=0;i<r.nodes.size();++i){const Step& s=r.nodes[i].here;const float d=length(s.at-at)+std::fabs(s.z-z)*.7f;if(d<near_&&std::fabs(s.z-z)<1.1f)near_=d,best=int(i);}return best;}
 struct Reach {std::map<int,std::map<Key,std::pair<Key,Step>>> at;std::map<std::pair<int,Key>,std::tuple<int,Key,Way>> from;};
 Reach reach(){Watch w_{onReach};Reach r;std::queue<int> next;
  auto enter=[&](int room,Vec2 at,float z,Key& k){const int n=nodeAt(room,at,z);if(n<0)return false;k=plan(room).nodes[size_t(n)].key;auto& have=r.at[room];if(have.count(k))return false;auto f=ground(room,n);for(const auto& [kk,v]:f.seen)have.try_emplace(kk,v);next.push(room);return true;};
  Key k{};enter(g->level(),me().pos,me().z,k);
  while(!next.empty()){const int room=next.front();next.pop();
   for(const auto& way:plan(room).ways){const Key* best=nullptr;float near_=1.1f;for(const auto& [kk,v]:r.at[room]){const float d=length(v.second.at-way.in);if(d<near_&&std::fabs(v.second.z-way.z)<.6f)near_=d,best=&kk;}
    if(!best||barred(room,way))continue;const Key last=*best;Key in{};if(enter(way.other,globalOf(room,way.out)-g->chunkOffset(way.other),way.z,in))r.from.try_emplace({way.other,in},std::tuple{room,last,way});}}
  return r;}
 std::vector<Spot> path(const Reach& r,int room,Key to){std::vector<Spot> all;std::set<std::pair<int,Key>> seen;
  for(;;){const auto& have=r.at.at(room);const auto it=have.find(to);if(it==have.end()||!seen.insert({room,to}).second)break;all.push_back({room,it->second.second});
   if(it->second.first!=to){to=it->second.first;continue;}
   const auto f=r.from.find({room,to});if(f==r.from.end())break;const auto& [prev,last,way]=f->second;all.push_back({prev,{way.in,way.z,false}});room=prev;to=last;}
  std::reverse(all.begin(),all.end());return all;}
 // ---- legs ----
 bool walk(std::vector<Spot> steps,std::string* where=nullptr){
  size_t clearUntil=0;
  size_t at=0;float stuck=0,press=0;int pushes=0;Vec2 before=globalOf(g->level(),me().pos);float most=seconds+float(steps.size())*.45f+20;
  while(at<steps.size()){if(g->dead())return false;
   const float beforeFight=seconds;fight();if(g->dead())return false;
   most+=seconds-beforeFight;
   if(seconds>beforeFight&&length(globalOf(g->level(),me().pos)-before)>2.f){
    if(where)*where="replan after moving in combat";
    return false;
   }
   const Vec2 here=globalOf(g->level(),me().pos),d=globalOf(steps[at].room,steps[at].step.at)-here;if(length(d)<(at+1<steps.size()?.26f:.22f)){++at;continue;}
   if(at+1<steps.size()){const Vec2 now=globalOf(steps[at].room,steps[at].step.at),then=globalOf(steps[at+1].room,steps[at+1].step.at);if(length(d)<.55f&&length(here-then)<length(now-then)){++at;continue;}}
   if(seekingHealth&&seconds-lastHit<1.f&&stuck>.35f)return false;
   if(seconds>most||stuck>2.6f){const int block=LabAccess::moveBlock(*g,me().pos+normalized(d)*.05f);const int by=g->world().nearbyDoor(me().pos,normalized(d),me().z);if((by<0||length(g->world().doors()[size_t(by)].centre()-me().pos)>1.3f)&&at+2<steps.size()&&steps[at].room==g->level())bad[g->level()].insert(keyOf(steps[at].step));if(where){std::ostringstream s;s<<(seconds>most?"too slow, ":"stuck, ")<<std::array<const char*,4>{"nothing in the way","a step","the world","a prop"}[size_t(block)]<<", now "<<g->level()<<" at "<<n1(me().pos.x,2)<<','<<n1(me().pos.y,2)<<','<<n1(me().z,2)<<", next "<<steps[at].room<<" "<<n1(steps[at].step.at.x,2)<<','<<n1(steps[at].step.at.y,2)<<','<<n1(steps[at].step.z,2); if(g->captured())s<<" (grabbed)";s<<(g->holdingClutter()?" hands full":"")<<(g->dialogueView()?" talking":"")<<(g->logTime()>0?" reading "+std::to_string(LabAccess::openLog(*g)):"")<<(me().grounded?"":" in the air")<<" pushes "<<pushes<<" door "<<g->world().nearbyDoor(me().pos,normalized(d),me().z);{const Vec2 n=me().pos+normalized(d)*.05f;s<<" world "<<g->world().fits(n.x,n.y,me().z+.02f,me().hullHeight())<<(me().crouched?" crouched":"");for(float off=-.3f;off<.31f;off+=.06f){const Vec2 q=me().pos+normalized(d)*.08f+Vec2{-normalized(d).y,normalized(d).x}*off;s<<(LabAccess::hullFits(*g,q,me().z+.01f,me().hullHeight())?"o":LabAccess::hullFits(*g,q,me().z+.01f,me().hullHeight(),false,false)?"p":"x");}const auto& ds=g->world().doors();for(size_t i=0;i<ds.size();++i)if(length(ds[i].centre()-me().pos)<2.6f)s<<", door "<<i<<" at "<<n1(ds[i].centre().x)<<','<<n1(ds[i].centre().y)<<" open "<<n1(ds[i].open,2)<<(ds[i].opening?" opening":" shutting")<<" rest "<<n1(ds[i].rest,2);
     const auto& people=LabAccess::friendlies(*g);for(size_t i=0;i<people.size();++i){const int home=LabAccess::npcMapNumber(*g,i);const Vec2 p=people[i].pose.position+g->chunkOffset(home)-g->chunkOffset(g->level());if(length(p-me().pos)<1.3f&&std::fabs(people[i].pose.z-me().z)<1.5f)s<<", somebody (map "<<home<<" person "<<i<<", clip "<<people[i].pose.clip<<", ai "<<int(people[i].track().ai.mode)<<", talk "<<named(people[i].track().talk)<<") at "<<n1(p.x,2)<<','<<n1(p.y,2);}
     for(const auto& c:LabAccess::propsIn(*g,g->level()))if(length(c.pos-me().pos)<1.1f&&std::fabs(c.z-me().z)<1.5f)s<<", prop "<<c.model<<" at "<<n1(c.pos.x,2)<<','<<n1(c.pos.y,2)<<','<<n1(c.z,2);for(const auto& b:LabAccess::bodiesIn(*g,g->level()))if(length(b.pos-me().pos)<1.6f)s<<", creature "<<(b.alive?"alive ":"dead ")<<b.chase<<" at "<<n1(b.pos.x,2)<<','<<n1(b.pos.y,2)<<','<<n1(b.z,2);}*where=s.str();}
    {const size_t back=at>=2?at-2:0;for(int i=0;i<50;++i){const Vec2 b=globalOf(steps[back].room,steps[back].step.at)-globalOf(g->level(),me().pos);if(length(b)<.2f)break;me().angle=std::atan2(b.y,b.x);InputState k{};k.forward=true;k.crouch=steps[back].step.low;tick(k);}}return false;}
   // Watch a full upstroke before entering a live press. Keep walking once inside.
   if(steps[at].room==g->level()&&at>=clearUntil){
    for(const auto c:g->world().compactors()){
     if(c.period<=0||LabAccess::scriptState(*g,c.stopState)||me().z>=c.raised)continue;
     auto inside=[&](Vec2 p){return p.x>c.x1+.1f&&p.x<c.x2-.1f&&p.y>c.y1&&p.y<c.y2;};
     if(inside(me().pos))continue;
     // Leave braking room before the conveyor. One wait per crossing.
     size_t enter=at;
     while(enter<steps.size()&&enter<at+4&&steps[enter].room==g->level()&&!inside(steps[enter].step.at))++enter;
     if(enter>=steps.size()||enter>=at+4||steps[enter].room!=g->level())continue;
     clearUntil=enter;
     while(clearUntil<steps.size()&&steps[clearUntil].room==g->level()&&inside(steps[clearUntil].step.at))++clearUntil;
     const float start=seconds;
     while(!g->dead()&&seconds-start<c.period&&g->compactorHeight(c)>=c.raised-.01f)tick({});
     while(!g->dead()&&seconds-start<c.period*1.1f&&g->compactorHeight(c)<c.raised-.01f)tick({});
     most+=seconds-start;o<<"  waited "<<n1(seconds-start)<<" s outside press in "<<g->level()<<" at "<<me().pos.x<<","<<me().pos.y<<'\n';break;
    }
   }
   InputState keys{};me().angle=std::atan2(d.y,d.x);me().pitch=0;if(g->dialogueView()){keys.escape=true;tick(keys);tick({});continue;}
   // Keep the weapon ready while clearing a room. Sprint for supplies
   // or after contact has gone quiet.
   const bool careful=skill==Skill::God&&!seekingHealth&&(seconds-lastHit<5.f||seconds-lastShot<5.f);
   keys.forward=true;keys.sprint=!careful&&skill!=Skill::Noob&&stuck<.15f&&at+3<steps.size()&&!g->holdingClutter();keys.crouch=(careful&&stuck<.2f)||steps[at].step.low||(at+1<steps.size()&&steps[at+1].step.low)||(at&&steps[at-1].step.low);
   // A shutter somebody jammed at knee height. The plan calls it a door.
   for(const auto& leaf:g->world().doors())if(leaf.maxOpen<.75f&&leaf.open>.1f&&length(leaf.nearestOnLine(me().pos,.2f)-me().pos)<.8f)keys.crouch=true;
   metres+=length(here-before);if(length(here-before)<.006f)stuck+=Tick;else stuck=std::max(0.f,stuck-Tick*2);before=here;press-=Tick;
   const int door=g->world().nearbyDoor(me().pos,normalized(d),me().z);
   if(press<=0){if(door>=0){const auto& leaf=g->world().doors()[size_t(door)];if(!leaf.opening&&leaf.open<leaf.maxOpen-.08f){
      if(g->holdingClutter()){// Hands full. Put it down, open the door, take it back: E does all three, one at a time.
       const Vec2 thing=globalOf(g->level(),LabAccess::inHand(*g)->pos);const std::string part=LabAccess::inHand(*g)->traits?LabAccess::inHand(*g)->traits->part:"";InputState use{};use.use=true;tick(use);idle(.4f);me().angle=std::atan2(d.y,d.x);tick(use);idle(1.4f);(void)thing;grab(part);press=.7f;continue;}
      // Doors here swing at you. Press, stand clear, then go.
      ++pushes;InputState use{};use.use=true;tick(use);idle(1.1f);press=1.5f;continue;}}else if(stuck>.5f&&!g->holdingClutter())keys.use=true,press=.7f;}
   // A step the legs will not take by themselves gets a hop, and a mark in the book.
   static const bool feet=[]{char v[8]{};size_t n=0;getenv_s(&n,v,sizeof v,"RM_LAB_NOHOP");return n>0;}();
   if(!feet&&stuck>.35f&&me().grounded&&!keys.crouch&&[&]{const int b=LabAccess::moveBlock(*g,me().pos+normalized(d)*.05f);return b==1||(b==2&&stuck>.7f&&door<0);}()){keys.jump=std::fmod(stuck,.3f)<.15f;if(keys.jump&&++jumps<40)o<<"  NOTE  hopped up at "<<g->level()<<" "<<n1(me().pos.x,1)<<','<<n1(me().pos.y,1)<<'\n';}
   if(stuck>.8f&&door<0){keys.right=std::fmod(seconds,3.2f)<1.6f;keys.left=!keys.right;}
   tick(keys);if(g->dead())return false;}
  return true;}
 bool go(int room,const std::function<bool(const Step&)>& fits,Vec2 toward,std::string& why){
  for(int attempt=0;attempt<6;++attempt){if(attempt==5)bad.clear();const Reach r=reach();const auto it=r.at.find(room);if(it==r.at.end()&&!bad.empty()){bad.clear();continue;}if(it==r.at.end()){why="no way there, from "+std::to_string(g->level())+" "+n1(me().pos.x,2)+","+n1(me().pos.y,2)+","+n1(me().z,2)+" with "+std::to_string(r.at.count(g->level())?r.at.at(g->level()).size():0)+" squares";return false;}
   const Key* best=nullptr;float near_=1e9f;for(const auto& [k,v]:it->second)if(fits(v.second)){const float d=length(v.second.at-toward);if(d<near_)near_=d,best=&k;}
   if(!best&&!bad.empty()){bad.clear();continue;}if(!best){why="nowhere to stand, from "+std::to_string(g->level())+" "+n1(me().pos.x,2)+","+n1(me().pos.y,2)+","+n1(me().z,2)+" with "+std::to_string(it->second.size())+" squares";return false;}const Key to=*best;auto steps=path(r,room,to);if(steps.size()>1)steps.erase(steps.begin());if(walk(steps,&why))return true;o<<"        try "<<attempt+1<<" of "<<steps.size()<<" steps ("<<it->second.size()<<" squares): "<<why<<'\n';if(g->dead())return false;}
  o<<"  BLOCKED  no walking route to "<<room<<": "<<why<<"\n";return false;}
 bool grab(const std::string& part){for(int i=0;i<24&&!g->holdingClutter();++i){const Clutter* c=nullptr;for(const auto& x:LabAccess::propsIn(*g,g->level()))if(!x.broken&&x.traits&&x.traits->part==part)c=&x;if(!c)return false;
   const Vec2 d=c->pos-me().pos;me().angle=std::atan2(d.y,d.x)+(i%3-1)*.15f;me().pitch=std::atan2(c->z+c->height()*.5f-me().z-me().eye,std::max(.2f,length(d)))*140;InputState use{};use.use=true;tick(use);tick({});idle(.15f);}
  return g->holdingClutter();}
 // ---- what there is to do ----
 const char* const* parts()const{static const char* const p[]{"head","arm","leg","drive"};return p;}
 std::vector<Errand> errands(const Reach& r,bool everything){std::vector<Errand> all;outOfReach.clear();
  for(const auto& [room,ground_]:r.at){if(ground_.empty())continue;const World& w=LabAccess::chunkWorld(*g,room);
   if(!known.count(room)&&!w.structures().empty()){Known k;k.ts.assign(w.terminals().begin(),w.terminals().end());for(const auto& t:k.ts)k.titles.push_back(t.title),k.floors.push_back(w.floorHeight(t.position.x,t.position.y));k.clocks.assign(w.timedSequences().begin(),w.timedSequences().end());known[room]=std::move(k);}
   
   auto add=[&](Errand e){e.room=room;const std::string tag=std::to_string(room)+" "+e.name;if(gaveUp.count(tag))return;bool any=false;for(const auto& [k,v]:ground_)if(stands(e,v.second)){any=true;break;}if(any)all.push_back(std::move(e));else outOfReach.insert(tag+" at "+n1(e.at.x,2)+","+n1(e.at.y,2)+","+n1(e.z,2));};
   const Known none;const auto& mem=known.count(room)?known.at(room):none;const auto& ts=mem.ts;for(size_t i=0;i<ts.size();++i){const auto& t=ts[i];if(!t.activateState||LabAccess::scriptState(*g,t.activateState)||(t.requireState&&!LabAccess::scriptState(*g,t.requireState))||(worked.count(t.activateState)&&(worked.at(t.activateState).second>3||done<worked.at(t.activateState).first+4)))continue;
    Errand e;e.kind=Errand::Use;e.index=int(i);e.at=t.position;e.z=t.z+mem.floors[i];if(t.paper()&&t.taped)e.z-=1.5f,e.taped=true;e.id=t.activateState;e.name="use "+mem.titles[i]+" ["+named(t.activateState)+"]";add(e);}
   for(const auto& s:mem.clocks){if(s.x2<=s.x1||s.x1<0||s.loop||!s.timerState||LabAccess::scriptState(*g,s.timerState)||(s.finishState&&LabAccess::scriptState(*g,s.finishState)))continue;
    Errand e;e.kind=Errand::Stand;e.lo={s.x1,s.y1};e.hi={s.x2,s.y2};e.at=(e.lo+e.hi)*.5f;e.bottom=s.bottom;e.top=s.top;e.id=s.timerState;e.name="walk into ["+named(s.timerState)+"]";add(e);}
   for(const auto& ev:LabAccess::events(*g)){if(ev.level!=room||ev.scope!=ScriptEvent::Scope::Box||(ev.once?LabAccess::eventFired(*g,ev.id):stoodIn.count(ev.id)>0)||!LabAccess::eventWants(*g,ev))continue;
    bool matters=everything;for(const auto& a:ev.actions)matters|=a.type==ScriptAction::Type::SetState||a.type==ScriptAction::Type::Later;if(!matters)continue;
    Errand e;e.kind=Errand::Stand;e.lo={ev.x1,ev.y1};e.hi={ev.x2,ev.y2};e.at=(e.lo+e.hi)*.5f;e.bottom=ev.bottom;e.top=ev.top;e.id=ev.id;e.index=1;e.name="walk into ["+named(ev.id)+"]";add(e);}
   // Something that is ready and only wants you in the room at all: a desk that arms when the card comes back, say.
   for(const auto& ev:LabAccess::events(*g)){if(room==g->level()||ev.level!=room||ev.scope!=ScriptEvent::Scope::Map||(ev.once?LabAccess::eventFired(*g,ev.id):stoodIn.count(ev.id)>0)||!LabAccess::eventWants(*g,ev))continue;bool matters=false;for(const auto& a:ev.actions)matters|=a.type==ScriptAction::Type::SetState;if(!matters)continue;
    Errand e;e.kind=Errand::Stand;e.lo={1,1};e.hi={23,23};e.at={12,12};e.bottom=-100;e.top=100;e.id=ev.id;e.index=1;e.name="go back in for ["+named(ev.id)+"]";add(e);break;}
   // And a room nobody has set foot in yet is a reason to walk through a door.
   if(!been.count(room)){Errand e;e.kind=Errand::Stand;e.lo={0,0};e.hi={24,24};e.at={12,12};e.bottom=-100;e.top=100;e.index=2;e.name="look inside";add(e);}
   // D4's pieces, and the last one only when he has the rest.
   if(!g->holdingClutter())for(const auto& c:LabAccess::propsIn(*g,room))if(!c.broken&&c.traits&&!c.traits->part.empty()){const std::string p=c.traits->part;if(st(("eng_d4_"+p).c_str())||(p=="drive"&&!(st("eng_d4_head")&&st("eng_d4_arm")&&st("eng_d4_leg"))))continue;
     Errand e;e.kind=Errand::Carry;e.at=c.pos;e.z=c.z;e.name="carry D4's "+p;add(e);}}
  const auto& people=LabAccess::friendlies(*g);
  for(size_t i=0;i<people.size();++i){const auto& n=people[i];const int room=LabAccess::npcMapNumber(*g,i);const auto it=r.at.find(room);if(!LabAccess::npcWouldTalk(*g,i)||it==r.at.end()||said.count({n.track().talk,-1}))continue;
   Errand e;e.kind=Errand::Talk;e.room=room;e.index=int(i);e.at=n.pose.position;e.z=n.pose.z;e.name="talk to ["+named(n.track().talk)+"]";if(gaveUp.count(std::to_string(room)+" "+e.name))continue;bool any=false;for(const auto& [k,v]:it->second)if(stands(e,v.second)){all.push_back(e);any=true;break;}if(!any)outOfReach.insert(std::to_string(room)+" "+e.name+" at "+n1(e.at.x,2)+","+n1(e.at.y,2)+","+n1(e.z,2));}
  return all;}
 static bool stands(const Errand& e,const Step& s){
  if(e.kind==Errand::Stand)return s.at.x>e.lo.x+.1f&&s.at.x<e.hi.x-.1f&&s.at.y>e.lo.y+.1f&&s.at.y<e.hi.y-.1f&&s.z>e.bottom&&s.z<e.top;
  const float d=length(s.at-e.at);if(e.kind==Errand::Carry)return d<1.25f&&d>.35f&&std::fabs(s.z-e.z)<1.5f;
  return d<(e.kind==Errand::Talk?1.9f:1.72f)&&d>.5f&&std::fabs(s.z-e.z)<(e.kind==Errand::Talk||e.taped?.95f:.62f);}
 bool carry(const Errand& e,std::string& why){const std::string p=e.name.substr(e.name.rfind(' ')+1);const StateId want=stateId("eng_d4_"+p);
  // Things get knocked out of your hands in doorways. Go back for it, like anybody would.
  std::vector<Vec2> stood;for(int attempt=0;attempt<18&&!LabAccess::scriptState(*g,want);++attempt){
   if(!g->holdingClutter()&&attempt){bool found=false;for(int r:rooms){for(const auto& c:LabAccess::propsIn(*g,r))if(!c.broken&&c.traits&&c.traits->part==p){const Vec2 at=c.pos;const float z=c.z;found=true;++drops;o<<"        dropped "<<p<<" in "<<r<<" at "<<n1(at.x,1)<<','<<n1(at.y,1)<<" z "<<n1(z,2)<<'\n';if(!go(r,[&](const Step& s){const float d=length(s.at-at);for(Vec2 t:stood)if(length(t-s.at)<.3f)return false;return d<1.4f&&d>.35f&&std::fabs(s.z-z)<1.6f;},at,why)){why+=" ("+std::to_string(stood.size())+" places round it tried)";return false;}stood.push_back(me().pos);break;}if(found)break;}if(!found){why="it is nowhere to be found";return false;}}
   if(!g->holdingClutter()&&!grab(p)){why="the hand never closed on it";continue;}
   stood.clear();Vec2 he{16.7f,7};int room=192;for(int r:rooms)for(const auto& b:LabAccess::bodiesIn(*g,r))if(b.companion())he=b.pos,room=r;
   if(!go(room,[&](const Step& s){return length(s.at-he)<1.95f&&std::fabs(s.z+15)<1;},he,why))return false;
   if(!g->holdingClutter()){why="it was dropped on the way";continue;}
   why="he would not take it";const Vec2 d=he-me().pos;me().angle=std::atan2(d.y,d.x);me().pitch=0;idle(.3f);InputState use{};use.use=true;tick(use);idle(.5f);}
  return LabAccess::scriptState(*g,want)!=0;}
 bool talk(const Errand& e,std::string& why){bool opened=false;
  for(int round=0;round<7;++round){const auto& n=LabAccess::friendlies(*g)[size_t(e.index)];const StateId start=n.track().talk;
   for(int i=0;i<8&&!g->dialogueView();++i){const Vec2 at=n.pose.position+g->chunkOffset(LabAccess::npcMapNumber(*g,size_t(e.index)))-g->chunkOffset(g->level()),d=at-me().pos;me().angle=std::atan2(d.y,d.x);me().pitch=0;InputState use{};use.use=true;tick(use);tick({});if(!g->dialogueView())idle(.4f);}
   if(!g->dialogueView()){if(!opened){why="they would not talk";return false;}break;}opened=true;bool fresh=false;
   for(int line=0;line<12&&g->dialogueView();++line){idle(.5f);const auto* node=LabAccess::talkNode(*g);if(!node)break;const auto shown=LabAccess::repliesShown(*g);int pick=0;for(size_t k=0;k<shown.size();++k)if(!said.count({node->id,shown[k]})){pick=int(k);fresh=true;break;}
    if(size_t(pick)<shown.size())said.insert({node->id,shown[size_t(pick)]});InputState k{};k.choice=pick+1;tick(k);tick({});}
   if(g->dialogueView()){InputState out{};out.escape=true;tick(out);tick({});}
   if(!fresh)break;said.insert({start,-1});idle(.4f);}
  return opened;}
 bool perform(const Errand& e,std::string& why){bad.clear();std::string ahead;
  if(e.kind==Errand::Use){// Several places to stand at a desk. The first that has it under the hand will do.
   std::vector<Vec2> tried;for(int attempt=0;attempt<24;++attempt){if(!go(e.room,[&](const Step& s){if(!stands(e,s))return false;for(Vec2 t:tried)if(length(t-s.at)<.3f)return false;return true;},e.at,why)){why+="; tried"+ahead;return false;}
    const Vec2 d=e.at-me().pos;me().angle=std::atan2(d.y,d.x);me().pitch=0;tick({});tried.push_back(me().pos);if(LabAccess::terminalAhead(*g)!=e.index){ahead+=" "+n1(me().pos.x,2)+","+n1(me().pos.y,2)+","+n1(me().z,2)+">"+std::to_string(LabAccess::terminalAhead(*g));continue;}
    // It says no until somebody else has done their half. A person hears the click, waits for them and tries again.
    if(const auto& t=g->world().terminals()[size_t(e.index)];t.requireState)for(int wait=0;wait<50&&!LabAccess::scriptState(*g,t.requireState);++wait)idle(.5f);
    InputState use{};use.use=true;for(int put=0;put<3&&g->logTime()>0;++put){tick(use);tick({});idle(.3f);}
    tick(use);const bool open=g->logTime()>0&&(LabAccess::openLog(*g)==e.index||LabAccess::scriptState(*g,e.id));tick({});if(open&&!LabAccess::scriptState(*g,e.id))o<<"        "<<e.name<<" read and not switched, "<<g->level()<<" at "<<n1(me().pos.x,2)<<','<<n1(me().pos.y,2)<<" log "<<LabAccess::openLog(*g)<<" of "<<e.index<<'\n';if(open){worked[e.id].first=done;++worked[e.id].second;idle(.3f);tick(use);tick({});}if(open||LabAccess::scriptState(*g,e.id))return true;ahead+=" "+n1(me().pos.x,2)+","+n1(me().pos.y,2)+" pressed, door "+std::to_string(LabAccess::doorAhead(*g))+" log "+n1(g->logTime(),1);}
   why="no square in front of it has it under the hand (it is "+std::to_string(e.index)+" at "+n1(e.at.x,2)+","+n1(e.at.y,2)+","+n1(e.z,2)+"; tried"+ahead+")";return false;}
  if(e.kind==Errand::Talk){// Not from behind the shelves. Walk round until they see you.
   std::vector<Vec2> tried;for(int attempt=0;attempt<7;++attempt){const auto now=[&]{return LabAccess::friendlies(*g)[size_t(e.index)].pose.position;};Errand to=e;to.at=now();
    if(!go(e.room,[&](const Step& s){if(!stands(to,s)||length(s.at-to.at)<=.8f)return false;for(Vec2 t:tried)if(length(t-s.at)<.3f)return false;return true;},to.at,why))break;
    tried.push_back(me().pos);const Vec2 d=now()+g->chunkOffset(e.room)-g->chunkOffset(g->level())-me().pos;me().angle=std::atan2(d.y,d.x);me().pitch=0;tick({});if(!LabAccess::npcWouldTalk(*g,size_t(e.index)))return true;if(LabAccess::talkerReady(*g,e.index)&&talk(e,why))return true;}
   why+=", or they would not talk";return !LabAccess::npcWouldTalk(*g,size_t(e.index));}
  if(!go(e.room,[&](const Step& s){return stands(e,s);},e.kind==Errand::Carry||e.room!=g->level()?e.at:me().pos,why))return false;
  if(e.kind==Errand::Carry)return carry(e,why);
  // Some scenes wait until you look at them. Have a look round, then: level, and a bit down.
  if(!e.index)for(int look=0;look<48&&!LabAccess::scriptState(*g,e.id);++look){me().angle=float(look%16)*.3927f;me().pitch=look<16?0.f:look<32?-25.f:-75.f;idle(.1f);}
  idle(.4f);if(e.index==2)return been.count(e.room)>0;if(e.index)stoodIn.insert(e.id);if(e.index&&stoodIn.size()&&[&]{for(const auto& ev:LabAccess::events(*g))if(ev.id==e.id)return !ev.once;return false;}())return true;if(e.index?LabAccess::eventFired(*g,e.id)||!LabAccess::eventWants(*g,[&]{for(const auto& ev:LabAccess::events(*g))if(ev.id==e.id)return ev;return ScriptEvent{};}()):LabAccess::scriptState(*g,e.id)!=0)return true;why="stood in it and nothing happened";return false;}
 // Walk over supplies between objectives. The usual pickup checks still apply.
 std::set<std::pair<int,size_t>> triedPickup;
 bool resupply(bool healing=false){
  if(!expert()||g->holdingClutter()||g->dialogueView()||g->captured())return false;
  const int room=g->level();size_t best=g->pickups().size();float distance=healing?10.f:7.f;
  for(size_t i=0;i<g->pickups().size();++i){
   const auto& item=g->pickups()[i];if(!item.active||triedPickup.count({room,i}))continue;
   using K=Pickup::Kind;
   if(healing&&item.kind!=K::Health&&item.kind!=K::Medkit)continue;
   bool need=(item.kind==K::Health||item.kind==K::Medkit)?me().health<85||(!g->medkits()&&me().health<100):
      item.kind==K::Ammo?me().pool(WeaponId::Shotgun).total<8:
      item.kind==K::HandgunAmmo&&me().pool(WeaponId::Handgun).total<20;
   float d=length(item.pos-me().pos);
   const float height=item.z< -900?g->world().floorHeight(item.pos.x,item.pos.y):item.z;
   if(need&&d<distance&&(healing||g->world().rayClear(me().pos,me().z+me().eye,item.pos,height+.15f))){
    distance=d;best=i;
   }
  }
  if(best==g->pickups().size())return false;
  const Pickup item=g->pickups()[best];triedPickup.insert({room,best});
  const float z=item.z< -900?g->world().floorHeight(item.pos.x,item.pos.y):item.z;
  std::string why;
  seekingHealth=healing;
  if(go(room,[&](const Step& s){return length(s.at-item.pos)<.44f&&std::fabs(s.z-z)<1.3f;},item.pos,why)&&g->level()==room){
   Vec2 d=item.pos-me().pos;me().angle=std::atan2(d.y,d.x);tick({});
   if(best<g->pickups().size()&&!g->pickups()[best].active)o<<"  picked up supplies in "<<room<<'\n';
  }
  seekingHealth=false;
  bad.clear(); // A detour must not blacklist the only exit for the next objective.
  return true;
 }
 // A room-clear trigger can leave the last guard out of sight behind cover.
 // Approach a reachable point near them instead of marking the encounter over.
 std::map<std::pair<int,size_t>,int> searches;
 bool sweep(){
  const int room=g->level();
  bool needed=clearing();
  for(const auto& ev:LabAccess::events(*g))if(ev.level==room&&ev.requireEnemiesClear&&!LabAccess::eventFired(*g,ev.id))needed=true;
  if(!needed||g->holdingClutter()||g->dialogueView())return false;
  const auto& people=LabAccess::friendlies(*g);
  for(size_t i=0;i<people.size();++i){
   if(LabAccess::npcMapNumber(*g,i)!=room||LabAccess::npcDown(*g,i)||!LabAccess::npcHostile(*g,i))continue;
   auto& tries=searches[{room,i}];if(tries>=3)continue;
   const Vec2 at=people[i].pose.position;const float z=people[i].pose.z;
   ++tries;std::string why;
   const bool walked=go(room,[&](const Step& s){const float d=length(s.at-at);return d>.8f&&d<3.5f&&std::fabs(s.z-z)<1.6f;},at,why);
   o<<"  sweep "<<room<<" guard "<<i<<" attempt "<<tries<<(walked?" reached":" blocked ")<<why<<'\n';
   if(walked){idle(.25f);fight();}
   return true;
  }
  return false;
 }
 bool play(){learnNames();link();LabAccess::loadLevel(*g,chapter==1?4:68);LabAccess::playerCamera(*g);LabAccess::bareHands(*g);if(chapter==2){
   g->setState(stateId("chapter2_open"),1);
   if(!g->hasFlashlight())g->giveQuestItem(Game::Flashlight);
   if(!g->hasHandgun())g->grantHandgun(45);
  }else g->setState(stateId("office_prologue_done"),1);   // (the office upstairs has its own tests)

  // In at the door the great blast door leads to.
  if(chapter==2)for(const auto& w:plan(68).ways)if(w.side=='N')me().pos=w.in,me().z=w.z+.02f;if(chapter==2&&me().pos.y>6)me().pos={12,2.2f};tick({});
  o<<"20 Hz, "<<(skill==Skill::God?"God, normal health":skill==Skill::Noob?"Noob, normal health":skill==Skill::Flow?"Flow, normal health with combat assists":"Pro, normal health")<<", walking only\nstarts in "<<g->level()<<" at "<<n1(me().pos.x)<<','<<n1(me().pos.y)<<','<<n1(me().z)<<'\n';
  int patrolStep=0;bool reversePatrol=false;
  std::map<std::string,float> later;float waited=0;int lately=0,ducts=0,rides=0;
  while(seconds<3*3600&&!g->dead()){
   ending=over();if(!ending.empty())break;
   // In the duct there is one errand, and it is right behind you.
   if(g->level()==204&&!been.count(202)&&me().z>-18&&!ducts++){std::string why;const bool out=go(202,[](const Step&){return true;},{1.5f,11.4f},why);o<<(out?"  did   ":"  FAIL  ")<<n1(seconds/60)<<" min  204 get out of the duct"<<(out?"":": "+why)<<'\n';if(out)++done;else gaveUp.insert("204 the duct");continue;}
   // A freight lift with its cage open is an errand too: walk on, stand still, get off where it stops.
   if(const auto& cage=g->world().cargoLift();cage.upper>cage.lower&&cage.releaseState&&LabAccess::scriptState(*g,cage.releaseState)&&!LabAccess::scriptState(*g,cage.descendedState)&&rides<4){++rides;
    const int room=g->level();const Vec2 mid{(cage.x1+cage.x2)*.5f,(cage.y1+cage.y2)*.5f};std::string why;const float deck=g->world().cargoLiftHeight();const bool there=go(room,[&](const Step& q){return std::fabs(q.z-deck)<.6f&&std::max({cage.x1-q.at.x,q.at.x-cage.x2,cage.y1-q.at.y,q.at.y-cage.y2})<1.3f;},mid,why);
    for(int i=0;there&&i<150&&length(mid-me().pos)>.3f;++i){const Vec2 d=mid-me().pos;me().angle=std::atan2(d.y,d.x);InputState k{};k.forward=true;tick(k);}
    for(float t=0;there&&t<60&&!LabAccess::scriptState(*g,cage.descendedState);t+=.5f)idle(.5f);
    const bool down=LabAccess::scriptState(*g,cage.descendedState)!=0;o<<(down?"  did   ":"  FAIL  ")<<n1(seconds/60)<<" min  "<<room<<" ride the freight lift, now at "<<n1(me().pos.x,1)<<','<<n1(me().pos.y,1)<<','<<n1(me().z,1)<<(down?"":": "+why)<<'\n';if(down)++done;continue;}
   if(intake&&(done||seconds>15||!gaveUp.empty())){
    // Search the public corridors and side booths. Never address an unseen
    // actor or use its live coordinates to plan a path in the benchmark.
    static constexpr Vec2 posts[]={{8,8.2f},{5.6f,9.2f},{8.2f,16.6f},{12,15},{18.3f,19.2f},
      {20,16.3f},{19.4f,12.4f},{18.9f,9},{17.2f,4},{12,5}};
    if(expert()&&resupply())continue;
    if(!patrolStep&&dice()%2)reversePatrol=true;
    const int next=patrolStep++%10;
    const Vec2 at=posts[reversePatrol?9-next:next];
    std::string why;
    if(!go(68,[&](const Step& s){return length(s.at-at)<.65f;},at,why))bad.clear();
    // Check the blind side at each search post.
    const int arcs=skill==Skill::God?8:4;
    for(int arc=0;arc<arcs&&!g->dead();++arc){
     fight();
     for(int frame=0;frame<7&&!g->dead();++frame){me().angle+=6.2831853f/(arcs*7);tick({});}
    }
    continue;
   }
   if(sweep()||resupply())continue;
   for(auto& [tag,when]:later)if(when>0&&seconds>=when){gaveUp.erase(tag);when=0;}
   const Reach r=reach();auto list=errands(r,!shuffle);
   if(intake)list.erase(std::remove_if(list.begin(),list.end(),[](const Errand& e){return e.room!=68;}),list.end());
   if(list.empty()){if(!bad.empty()){bad.clear();continue;}for(auto& [id,w]:worked)w.first=-100;if(waited>=130)break;idle(5);waited+=5;continue;}waited=0;
   size_t pick=0;
   if(shuffle){std::vector<size_t> here;for(size_t i=0;i<list.size();++i)if(list[i].room==g->level())here.push_back(i);pick=!here.empty()&&dice()%10<6?here[dice()%here.size()]:dice()%list.size();}
   else{// Nearest first, counted in rooms and then in metres; what opens doors before what only happens.
    float best=1e9f;const Vec2 at=globalOf(g->level(),me().pos);for(size_t i=0;i<list.size();++i){const float d=length(globalOf(list[i].room,list[i].at)-at)+std::fabs(list[i].z-me().z)*(list[i].kind==Errand::Stand?0:2);if(d<best)best=d,pick=i;}}
   const Errand e=list[pick];std::string why;const bool ok=perform(e,why);const std::string tag=std::to_string(e.room)+" "+e.name;
   o<<(ok?"  did   ":"  FAIL  ")<<n1(seconds/60)<<" min  "<<tag<<(ok?"":": "+why)<<'\n';o.flush();if(ok)++done;else{gaveUp.insert(tag);if(e.kind==Errand::Use&&later.emplace(tag,seconds+240).second)o<<"        one more go at that later: it may be behind a door that is not open yet\n";}
   if(const auto& cage=g->world().cargoLift();ok&&cage.callState&&e.id==cage.callState)for(int i=0;i<60&&!LabAccess::scriptState(*g,cage.arrivedState);++i)idle(.5f);   // called it: wait for it
   if(g->dead()){o<<"  died\n";break;}
   if(saves&&++lately>=9){lately=0;const std::string save=LabAccess::encodeSave(*g);auto again=std::make_unique<Game>();if(!LabAccess::decodeSave(*again,save)){o<<"  FAIL  the save would not load: "<<Game::lastLoadFailure()<<"\n";std::ofstream("refused.rms",std::ios::binary)<<save;return false;}   // keep the body, or nobody will believe you
     const auto was=g->level();const Vec2 at=me().pos;g=std::move(again);LabAccess::playerCamera(*g);tick({});++loads;if(g->level()!=was||length(me().pos-at)>.6f)o<<"  NOTE  loaded in "<<g->level()<<" and not "<<was<<'\n';}}
  report();return !ending.empty()&&deaths==0;}
 std::string over(){if(chapter==1)return st("ere_great_door")?"the great door":"";return st("dr_fin_sealed")&&st("eng_chapter_end")?"both endings seen: the gate, and the passage":"";}
 void report(){o<<"wall clock: "<<n1(onScouts)<<" s on plans, "<<n1(onReach)<<" on reach with those in it, "<<n1(onTicks)<<" playing\n";const Reach r=reach();o<<"rooms that can be reached from here:";for(const auto& [room,f]:r.at)if(!f.empty())o<<' '<<room;o<<"\nnever stood in:";for(int room:rooms)if(!been.count(room))o<<' '<<room;o<<'\n';
  o<<"doors still locked:";for(int room:rooms){const auto l=locks(room);const auto& ds=plan(room).doors;for(size_t i=0;i<ds.size();++i)if(l[i])o<<' '<<room<<":"<<(ds[i].requireState?named(ds[i].requireState):std::string("a door"));}o<<'\n';
  if(chapter==2){o<<"the gate:";for(const char* k:{"dr_fin","dr_fin_order","dr_fin_drop","dr_fin_sealed","dr_fin_radio","dr_fin_done","dr_inv_exit","dr_inv_shut","dr_inv_down","dr_inv_gone"})o<<' '<<k<<'='<<LabAccess::scriptState(*g,stateId(k));o<<'\n';}
  o<<"still to do from "<<g->level()<<" "<<n1(me().pos.x,2)<<","<<n1(me().pos.y,2)<<","<<n1(me().z,2)<<":";for(const auto& e:errands(r,true))o<<"\n   "<<e.room<<" "<<e.name;o<<"\nwanted, with nowhere to stand for it:";for(const auto& s:outOfReach)o<<"\n   "<<s;o<<"";{const auto& people=LabAccess::friendlies(*g);o<<"\n"<<people.size()<<" people:";for(size_t i=0;i<people.size();++i)if(people[i].track().talk)o<<" "<<LabAccess::npcMapNumber(*g,i)<<":"<<named(people[i].track().talk)<<(LabAccess::npcDown(*g,i)?" down":"")<<" at "<<n1(people[i].pose.position.x,2)<<','<<n1(people[i].pose.position.y,2)<<','<<n1(people[i].pose.z,2);}{char v[512]{};size_t n=0;getenv_s(&n,v,sizeof v,"RM_LAB_STATES");std::istringstream in(v);std::string s;while(in>>s)o<<"\nstate "<<s<<" "<<st(s.c_str());}for(int room:rooms)for(const auto& b:LabAccess::bodiesIn(*g,room))if(b.companion())o<<"\ncompanion in "<<room<<" at "<<n1(b.pos.x,1)<<","<<n1(b.pos.y,1)<<","<<n1(b.z,1)<<(b.alive?" up":" dead")<<(b.sleeping()?" asleep":"")<<" order "<<int(b.order)<<" arrive "<<n1(b.arrive,1)<<", crank "<<st("eng_d4_crank")<<" order state "<<st("d4_order")<<" power "<<st("eng_power_restored");o<<"\ngave up on:";for(const auto& s:gaveUp)o<<"\n   "<<s;o<<"\nthe gate scene "<<(st("dr_fin_done")?"seen":"NOT SEEN")<<", power "<<(st("eng_power_restored")?"back":"off")<<", the vent "<<(st("eng_vent_over")?"done":"NOT DONE")<<", the passage "<<(st("eng_chapter_end")?"seen":"NOT SEEN")<<'\n';}
};
bool playOnce(unsigned seed,bool saves,const char* name,int chapter=2,Skill skill=Skill::Flow){
 std::ofstream o(std::string(name)+".txt");Player2 p(o,seed,saves,chapter);p.skill=skill;
 double elapsed=0;bool ok=false;{Watch timer{elapsed};ok=p.play();}
 o<<"elapsed "<<n1(elapsed,2)<<" s, "<<n1(p.ticks*double(Tick)/std::max(.001,elapsed),2)<<"x real time, "<<p.ticks<<" updates, "<<p.shots<<" shots, "<<p.punches<<" punches, minimum health "<<p.lowHealth<<'\n';
 o<<(ok?"PASS ":"FAIL ")<<(ok?p.ending:"Chapter "+std::to_string(chapter)+" did not end")<<": "<<p.done<<" things done, "<<p.been.size()<<" of "<<p.rooms.size()<<" rooms, "<<n1(p.metres,0)<<" m, "<<n1(p.seconds/60)<<" min of play, "<<p.loads<<" loads, "<<p.fights<<" guard assists, "<<p.assists<<" creature assists, "<<p.deaths<<" deaths, "<<p.jumps<<" hops up, "<<p.drops<<" things dropped, "<<p.gaveUp.size()<<" given up\n";return ok;
}
// Repeat the live encounter with independent route and aiming seeds. A
// retreat into another room is neither a kill nor a death.
bool intakeSeries(const char* name,Skill skill){
 std::ofstream o(std::string(name)+".txt");
 char value[32]{};size_t len=0;getenv_s(&len,value,sizeof value,"RM_INTAKE_TRIALS");
 const int count=len?std::clamp(std::atoi(value),1,100):10;
 getenv_s(&len,value,sizeof value,"RM_INTAKE_START");
 const int first=len?std::clamp(std::atoi(value),1,100000):1;
 int dead=0,clears=0,exits=0,timed=0;
 std::vector<float> times;
 for(int n=first;n<first+count;++n){
  Player2 p(o,n,false,2);p.skill=skill;p.intake=true;
  p.aimDice.seed(12345u+unsigned(n-1));p.strafePhase=float((n-1)*7%32)*Tick;
  try{p.play();}catch(const Player2::EndEncounter&){}
  if(p.assists||p.fights||!p.ticks)return false;
  const char* outcome;
  if(p.g->dead()){++dead;outcome="dead";}
  else if(p.fullDamage.size()>=4){++clears;times.push_back(p.seconds);outcome="clear";}
  else if(p.g->level()!=68){++exits;outcome="exit";}
  else{++timed;outcome="unresolved";}
  o<<"trial "<<n<<" "<<outcome<<" "<<n1(p.seconds,2)<<" down "<<p.fullDamage.size()<<" health "<<p.me().health<<" pickups "<<p.pickupsUsed<<" kits "<<p.heals<<" medic "<<p.guardHeals<<" shots "<<p.shots<<'\n'<<std::flush;
 }
 std::sort(times.begin(),times.end());
 o<<"summary trials "<<count<<" deaths "<<dead<<" clears "<<clears<<" exits "<<exits<<" unresolved "<<timed;
 if(!times.empty())o<<" median-clear "<<n1((times[(times.size()-1)/2]+times[times.size()/2])*.5f,2);
 o<<'\n';return true;
}
#define INTAKE(id,label) const bool intake##id=add({.name="intake-" label,.summary="Research Intake combat trials, " label,.standalone=[]{return intakeSeries("intake-" label,Skill::id);}})
INTAKE(Noob,"noob");INTAKE(Pro,"pro");INTAKE(God,"god");
#undef INTAKE
// Same seed, objectives and reload cadence for the three comparisons.
#define PROFILE(id,label) \
 const bool second##id=add({.name="chapter-play-" label,.summary="Chapter 2, " label " profile, route 1 with reloads",.standalone=[]{return playOnce(1,true,"chapter-play-" label,2,Skill::id);}}); \
 const bool first##id=add({.name="first-play-" label,.summary="Chapter 1, " label " profile, route 1 with reloads",.standalone=[]{return playOnce(1,true,"first-play-" label,1,Skill::id);}})
PROFILE(Noob,"noob");PROFILE(Pro,"pro");PROFILE(God,"god");
#undef PROFILE
#define PLAY(id,seed,save,text) const bool id=add({.name="chapter-play-" text,.summary="Chapter 2 played from its first door to its last line, order " #seed,.standalone=[]{return playOnce(seed,save,"chapter-play-" text);}})
PLAY(p0,0,false,"near");PLAY(p1,1,true,"1");PLAY(p2,2,true,"2");PLAY(p3,3,false,"3");PLAY(p4,4,true,"4");PLAY(p5,5,false,"5");
#undef PLAY
#define PLAY(id,seed,save,text) const bool id=add({.name="first-play-" text,.summary="Chapter 1 played from the service gallery to the great door, order " #seed,.standalone=[]{return playOnce(seed,save,"first-play-" text,1);}})
PLAY(f0,0,false,"near");PLAY(f1,1,true,"1");PLAY(f2,2,true,"2");PLAY(f3,3,false,"3");PLAY(f4,4,true,"4");PLAY(f5,5,false,"5");
#undef PLAY
bool chart(int part,int chapter=2){const auto rooms=roomsOf(chapter);std::ofstream o((chapter==1?"first-plan-":"chapter-plan-")+std::to_string(part)+".txt");for(size_t i=0;i<rooms.size();++i)if(int(i%8)==part-1){const auto r=roomPlan(rooms[i],rooms);o<<rooms[i]<<": "<<r.nodes.size()<<" squares, "<<r.ways.size()<<" ways\n";}o<<"PASS\n";return true;}
// RM_LAB_PROBE="room x1 y1 z1 x2 y2 [1 to jump at it]": can that one step be taken, by the plan and by the legs?
bool probe(){std::ofstream o("chapter-probe.txt");char v[256]{};size_t n=0;getenv_s(&n,v,sizeof v,"RM_LAB_PROBE");std::istringstream in(v);int room=0;Vec2 a,b;float z=0;in>>room>>a.x>>a.y>>z>>b.x>>b.y;int hop=0;in>>hop;Game g;g.setDeveloperMode(true);LabAccess::loadLevel(g,room);LabAccess::playerCamera(g);World& w=LabAccess::world(g);
 for(const auto& y:waysOut(g,room,roomsOf(room<68?1:2),true)){const auto f=flood(g,w,y.in,y.z,{},true);o<<"way "<<y.other<<y.side<<" in "<<n1(y.in.x,2)<<','<<n1(y.in.y,2)<<','<<n1(y.z,2)<<" wide "<<n1(y.width,2)<<" reaches "<<f.seen.size()<<"\n";}
 const Vec2 d=b-a;const float all=length(d);float h=z;for(float t=0;t<all;t+=.5f){const Vec2 p=a+d*(t/all),q=a+d*(std::min(all,t+.5f)/all);const float s=w.supportBelow(p.x,p.y,h+.62f),up=w.supportBelow(q.x,q.y,s+.62f);float e=0,back=0;const bool f=aiWalkSegment(w,p,s,q,Player::StandingHeight,&e),r=aiWalkSegment(w,q,up,p,Player::StandingHeight,&back);
  o<<n1(p.x,2)<<','<<n1(p.y,2)<<" on "<<n1(s,2)<<" next "<<n1(up,2)<<": up "<<f<<' '<<n1(e,2)<<", back "<<r<<' '<<n1(back,2)<<", fits "<<LabAccess::hullFits(g,p,s+.02f,Player::StandingHeight)<<", clear above "<<n1(w.clearanceAbove(p.x,p.y,s+.1f)-s,2)<<", prop "<<LabAccess::propsClear(g,q,up+.02f,Player::StandingHeight)<<"\n";h=s;}
 auto& p=LabAccess::player(g);p.pos=a;p.z=z+.02f;p.grounded=true;p.pitch=0;for(int i=0;i<360;++i){LabAccess::enemies(g).clear();const Vec2 to=b-p.pos;if(length(to)<.2f)break;p.angle=std::atan2(to.y,to.x);InputState k{};k.forward=true;k.jump=hop&&i%20<4;LabAccess::setGod(g,true);g.update(k,1/30.f);if(i%15==0)o<<"  legs "<<n1(p.pos.x,2)<<','<<n1(p.pos.y,2)<<','<<n1(p.z,2)<<'\n';}
 o<<"PASS\n";return true;}
const bool pr=add({.name="chapter-probe",.summary="One walk, step by step",.standalone=[]{return probe();}});
#define PLAN(n) const bool plan##n=add({.name="chapter-plan-" #n,.summary="Floor plans for chapter-play, kept on disk",.standalone=[]{return chart(n);}})
PLAN(1);PLAN(2);PLAN(3);PLAN(4);PLAN(5);PLAN(6);PLAN(7);PLAN(8);
#undef PLAN
#define PLAN(n) const bool first##n=add({.name="first-plan-" #n,.summary="Floor plans for first-play, kept on disk",.standalone=[]{return chart(n,1);}})
PLAN(1);PLAN(2);PLAN(3);PLAN(4);PLAN(5);PLAN(6);PLAN(7);PLAN(8);
#undef PLAN
}
}
