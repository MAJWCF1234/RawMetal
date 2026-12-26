// The AIs placed over zones of a map (AI records, ScriptDefinition.h AiAgent) and the AI blocks (Lights, Noise,
// Later script actions). An AI reads the players and writes what it decides as states; script events (the blocks
// the Builder's AI and Entity Manager snaps together) read those states and act. Nothing here knows a map: the
// Director over Chapter 2's Engineering is a zone, its knobs and the blocks wired to it, like any other.
#include "Game.h"
#include "SkinbotImpact.h"
#include <charconv>
#include "ai/Perception.h"
#include "../net/Match.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <sstream>
namespace retro {
namespace {
StateId lightsMode(const AiAgent& ai){return stateId(ai.name+"_lights");}
StateId lightsLeft(const AiAgent& ai){return stateId(ai.name+"_lights_left");}
// What an AI remembers of where it heard people: its zone in patches this wide (m), so it knows an area, never a spot.
constexpr float Patch=4.f;
StateId heardIn(const AiAgent& ai,int patch){return stateId(ai.name+"_heard_"+std::to_string(patch));}
StateId lastHeard(const AiAgent& ai){return stateId(ai.name+"_lead");}       // patch + 1; 0 nothing yet
std::vector<Vec2> skinbotRoute(const World& world,Vec2 home){
 const auto* map=world.mapData();
 if(!map)return {};
 const auto& fixtures=world.fixtures();
 for(size_t i=0;i<fixtures.size();++i){
  const auto& fixture=fixtures[i];
  if(fixture.model!=skinbot::Model||!fixture.visible||lengthSq(fixture.position-home)>.001f)continue;
  const auto fields=map->recordFields.find(recordFieldKey("FIXTURE","",int(i)));
  if(fields==map->recordFields.end())return {};
  const auto* route=findNamedField(fields->second,"skinbot.route");
  if(!route)return {};
  auto text=route->value;
  for(char& c:text)if(c==','||c==';')c=' ';
  std::istringstream input(text);std::vector<Vec2> points;
  for(;;){
   input>>std::ws;
   if(input.eof())break;
   Vec2 point;
   if(!(input>>point.x>>point.y)||!std::isfinite(point.x)||!std::isfinite(point.y)||
      point.x<1||point.x>23||point.y<1||point.y>23||points.size()==16)return {};
   points.push_back(point);
  }
  return points.size()>=2?points:std::vector<Vec2>{};
 }
 return {};
}
enum class SkinbotContact {Push, Step, Block};
struct SkinbotProp {
 size_t index;
 Vec2 at,axis;
 float halfWidth,halfDepth,bottom,top;
 SkinbotContact contact;

 float penetration(Vec2 point,float radius)const{
  const Vec2 d=point-at;
  const float x=std::fabs(dot(d,axis))-halfWidth;
  const float y=std::fabs(dot(d,Vec2{-axis.y,axis.x}))-halfDepth;
  const float outside=std::hypot(std::max(x,0.f),std::max(y,0.f));
  return radius-outside-std::min(std::max(x,y),0.f);
 }
};

SkinbotProp skinbotProp(const Clutter& prop,size_t index,bool held){
 auto local=prop;local.yaw=0;const auto half=local.extent();
 const float mass=prop.mass(),height=2*half[2];
 SkinbotContact contact=SkinbotContact::Block;
 if(!held&&!prop.pinned&&mass<=4&&height<=.35f&&std::max(half[0],half[1])<=.25f)contact=SkinbotContact::Push;
 else if(!held&&mass<25&&height<=skinbot::Walker::Climb-.04f)contact=SkinbotContact::Step;
 return {index,prop.pos,{std::cos(prop.yaw),std::sin(prop.yaw)},half[0],half[1],prop.z,prop.z+height,contact};
}

constexpr float SkinbotBodyRadius=.82f,SkinbotRouteRadius=1.46f,SkinbotBodyHeight=2.3f;
skinbot::W skinbotBladeTarget(const skinbot::Walker& walker,int leg,skinbot::W at){
 const auto pose=skinbot::solveSkinbotLeg(leg,walker.unlean(walker.toModel(at)));
 return walker.toWorld(walker.lean(pose.at[3]));
}
void returnSkinbotBlade(skinbot::Walker& walker){
 const int leg=walker.bladeOverride;
 if(leg<0)return;
 auto& blade=walker.feet[size_t(leg)];
 const auto rest=blade.at;
 blade.at=blade.from=walker.bladeTip;
 blade.to=rest;
 blade.progress=0;blade.time=.22f;blade.lift=.07f;blade.hang=0;blade.hangAt=2;
 walker.bladeOverride=-1;
}
void reachSkinbotBlade(skinbot::Walker& walker,int leg,skinbot::W at,float blend){
 if(walker.bladeOverride!=leg)walker.bladeTip=walker.feet[size_t(leg)].at;
 walker.bladeOverride=leg;
 const auto tip=walker.bladeTip;
 walker.bladeTip=skinbotBladeTarget(walker,leg,
     {std::lerp(tip.x,at.x,blend),std::lerp(tip.y,at.y,blend),std::lerp(tip.z,at.z,blend)});
}
using SkinbotClearance=std::function<bool(Vec2)>;
bool skinbotSegmentClear(Vec2 from,Vec2 to,const SkinbotClearance& clear){
 const int samples=std::max(1,int(std::ceil(length(to-from)/.24f)));
 for(int i=1;i<=samples;++i)if(!clear(from+(to-from)*(float(i)/samples)))return false;
 return true;
}

std::vector<Vec2> skinbotBypass(Vec2 from,Vec2 goal,const SkinbotClearance& clear){
 // Search within the loaded room. Smooth the result to a few turns, then recheck it against live props while walking.
 // Every way found ends in a straight run to the goal, so a goal he cannot stand on has none: searching for one
 // would try the whole room, again each time the retry came round.
 if(!clear(goal))return {};
 constexpr float spacing=.5f;
 constexpr int width=World::Width*2+1,height=World::Height*2+1;
 const int start=std::clamp(int(std::lround(from.y/spacing)),0,height-1)*width
                 +std::clamp(int(std::lround(from.x/spacing)),0,width-1);
 const auto position=[&](int cell){return cell==start?from:Vec2{(cell%width)*spacing,(cell/width)*spacing};};
 std::array<float,width*height> cost;
 std::array<int,width*height> previous;
 std::array<signed char,width*height> walkable{};
 // The half-way places, by the quarter-metre grid between cells; each is tried once (not those from the start,
 // which need not be on the grid).
 std::array<signed char,(width*2)*(height*2)> between{};
 cost.fill(std::numeric_limits<float>::infinity());previous.fill(-1);cost[start]=0;
 using Candidate=std::pair<float,int>;
 std::priority_queue<Candidate,std::vector<Candidate>,std::greater<Candidate>> open;
 open.push({length(goal-from),start});
 while(!open.empty()){
  const auto [priority,cell]=open.top();open.pop();
  const Vec2 here=position(cell);
  if(priority>cost[cell]+length(goal-here)+.001f)continue;
  if(lengthSq(goal-here)<=2.25f&&skinbotSegmentClear(here,goal,clear)){
   std::vector<Vec2> route{goal};
   for(int i=cell;i!=start;i=previous[i])route.push_back(position(i));
   std::vector<Vec2> waypoints;
   Vec2 anchor=from;
   for(size_t i=route.size();i>0;){
    size_t next=0;
    while(next+1<i&&!skinbotSegmentClear(anchor,route[next],clear))++next;
    anchor=route[next];waypoints.push_back(anchor);i=next;
   }
   waypoints.pop_back(); // the patrol goal is already held by the walker
   return waypoints;
  }
  for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){
   if(dx==0&&dy==0)continue;
   const int x=cell%width+dx,y=cell/width+dy;
   if(x<0||x>=width||y<0||y>=height)continue;
   const int next=y*width+x;
   const Vec2 there=position(next);
   const float candidate=cost[cell]+length(there-here);
   if(candidate>=cost[next])continue;
   if(walkable[next]==0)walkable[next]=clear(there)?1:-1;
   if(walkable[next]<0)continue;
   if(cell==start){if(!clear((here+there)*.5f))continue;}
   else{signed char& half=between[size_t((cell/width+y)*(width*2)+(cell%width+x))];
    if(half==0)half=clear((here+there)*.5f)?1:-1;
    if(half<0)continue;}
   cost[next]=candidate;previous[next]=cell;
   open.push({candidate+length(goal-there),next});
  }
 }
 return {};
}
StateId mostHeard(const AiAgent& ai){return stateId(ai.name+"_haunt");}
int patchOf(Vec2 p){return std::clamp(int(p.y/Patch),0,5)*6+std::clamp(int(p.x/Patch),0,5);}
}
void Game::seedAiAgents(){
 m_aiAgents.clear();
 for(int chunk=0;chunk<chunkCount();++chunk)for(auto ai:m_chunks[chunk].world.aiAgents()){ai.level=chunk;m_aiAgents.push_back(std::move(ai));}
 m_aiMinds.assign(m_aiAgents.size(),{});m_aiTick=0;
}
void Game::updateAiAgents(float dt){
 if(m_aiMinds.size()!=m_aiAgents.size())m_aiMinds.assign(m_aiAgents.size(),{});
 learnHabits(dt);updateNerves(dt);
 for(size_t i=0;i<m_aiAgents.size();++i){const AiAgent& ai=m_aiAgents[i];AiMind& mind=m_aiMinds[i];
  // A beat's pulse lasts the one frame the blocks saw it.
  if(state(ai.pulse))setState(ai.pulse,0);
  // After a load (or the first frame) the fractions come back from the saved states.
  if(!mind.seeded){mind.tension=float(state(ai.tension));mind.quiet=float(state(ai.quiet));mind.seeded=true;}
  // Who is in the zone, in the zone's own map frame (a body is in the active chunk's).
  int inside=0;float noise=0;
  for(const auto& p:players()){if(!p.alive()||p.level!=ai.level)continue;Vec2 at=p.body->pos;if(p.level!=m_level)at=at+chunkOffset(m_level)-chunkOffset(p.level);
   if(!ai.contains(at.x,at.y,p.body->z))continue;++inside;if(p.local&&m_stepNoiseAge<1.f)noise=std::max(noise,m_stepNoise);
   // Heard: a footstep that carried, or a shot. A quiet walker leaves it nothing to remember.
   if(p.local&&((m_stepNoiseAge<dt+.001f&&m_stepNoise>=3.f)||(m_shotAge<dt+.001f&&!m_quietShot))){
    const int patch=patchOf(at);const StateId count=heardIn(ai,patch);setState(count,std::min(state(count)+1,100000));
    setState(lastHeard(ai),patch+1);const int best=state(mostHeard(ai));
    if(!best||state(count)>state(heardIn(ai,best-1)))setState(mostHeard(ai),patch+1);}}
  // The menace gauge: it climbs while someone is in the zone (by pressure, faster for a noisy one) and ebbs
  // when the zone is empty. Never a twitch: a footstep moves it a fraction of a point.
  // A crew with somebody bleeding has enough on.
  bool struggling=false;if(crewRule())for(const auto& p:players())struggling|=crewState(p.id)!=CrewState::Fit;
  if(inside>0)mind.tension+=dt*(.6f+2.4f*ai.pressure)*(1.f+std::min(noise,12.f)/12.f)*(struggling?.4f:1.f);
  else mind.tension-=dt*3.f;
  mind.tension=std::clamp(mind.tension,0.f,100.f);
  if(inside>0)mind.quiet+=dt;
  // Its rhythm starts quiet the first time someone comes in.
  if(inside>0&&!state(ai.mood))setState(ai.mood,2);
  // A beat: after the calm, once the menace is high enough for the pressure (or the peak wait is up). The
  // blocks decide what a beat is (a flicker, a noise behind, a monster sent); the beat lets the menace down a third.
  const float due=70.f-40.f*ai.pressure;
  if(inside>0&&mind.quiet>=ai.calm*beatWait(mind)&&(mind.tension>=due||mind.quiet>=ai.peak)){setState(ai.beat,state(ai.beat)+1);mind.quiet=0;mind.tension*=.66f;
   setState(ai.pulse,1);setState(ai.mood,state(ai.mood)==1?2:1);}
  setState(ai.tension,int(mind.tension));setState(ai.inside,inside);setState(ai.quiet,int(mind.quiet));
 }
 // Tenths of a second: the Lights block's hold and each Later block's count, both in saved states.
 m_aiTick+=dt;
 while(m_aiTick>=.1f){m_aiTick-=.1f;
  for(const auto& ai:m_aiAgents){const int left=state(lightsLeft(ai));if(left>1)setState(lightsLeft(ai),left-1);else if(left==1){setState(lightsLeft(ai),0);setState(lightsMode(ai),0);}}
  for(const auto& event:m_scriptEvents)for(size_t a=0;a<event.actions.size();++a){const auto& action=event.actions[a];if(action.type!=ScriptAction::Type::Later)continue;
   const StateId key=laterKey(event.id,a);const int left=state(key);if(left>1)setState(key,left-1);else if(left==1){setState(key,0);setState(action.id,action.value);if(m_scriptTrace)m_scriptTrace(event.id,int(a));}}
 }
}
// ---------------------------------------------------------------- the travelling skin stealer
// Can the skin stealer go in here? Empty list means anywhere.
bool Game::skinbotMayEnter(int level)const{return m_roam.rooms.empty()||std::find(m_roam.rooms.begin(),m_roam.rooms.end(),level)!=m_roam.rooms.end();}
// Which map does it go through next to get from A to B? Searched from the far end so every map
// knows the way home. Don't ask me why it's not A*, there are only 24 maps.
// Gives -1 if the doors don't connect (they should, but mappers).
int Game::skinbotStep(int from,int to,int* distance){
 if(distance)*distance=from==to?0:-1;
 if(from==to)return from;
 std::map<int,int> back{{to,to}};std::vector<int> queue{to};   // back[x] answers: I'm standing in x, which way now?
 for(size_t head=0;head<queue.size()&&head<64;++head){const int at=queue[head];const Vec2 origin=chunkOffset(at);
  for(int side=0;side<4;++side)for(int cell=1;cell<24;cell+=2){const float t=cell+.5f;
   const Vec2 edge=side==0?Vec2{t,-.2f}:side==1?Vec2{t,World::Height+.2f}:side==2?Vec2{-.2f,t}:Vec2{World::Width+.2f,t};
   const int next=friendlyChunkAt(origin+edge,at);
   if(next<0||next==at||back.count(next)||!(next==from||skinbotMayEnter(next))||!friendlyBoundaryOpen(at,next,origin+edge))continue;
   back[next]=at;queue.push_back(next);
   if(next==from){if(distance){int n=0;for(int x=from;x!=to;x=back[x])++n;*distance=n;}return at;}
  }
 }
 return -1;
}
// Drop it into the player's map somewhere they can't see it. If nothing is hidden we give up
// and it tries again next frame. It must never pop in where you can watch it happen.
bool Game::skinbotArrive(int from){
 const Vec2 toward=from>=0&&from!=m_level?chunkOffset(from)-chunkOffset(m_level):Vec2{};
 const float eye=m_player.z+m_player.eye;Vec2 at{};float z=0,best=-1e9f;
 for(int gy=2;gy<23;++gy)for(int gx=2;gx<23;++gx){const Vec2 p{gx+.5f,gy+.5f};
  const float floor=m_world.supportBelow(p.x,p.y,m_player.z+.6f);
  if(std::fabs(floor-m_player.z)>1.2f||length(p-m_player.pos)<7.f)continue;
  bool fits=true;for(Vec2 o:{Vec2{0,0},Vec2{.8f,0},Vec2{-.8f,0},Vec2{0,.8f},Vec2{0,-.8f}})
   fits&=m_world.fits(p.x+o.x,p.y+o.y,floor+.04f,2.3f,false)&&!m_world.doorBlocks(p.x+o.x,p.y+o.y,floor+.04f,2.3f);
  if(!fits||m_world.rayClear(m_player.pos,eye,p,floor+1.4f))continue;
  const float score=(lengthSq(toward)>0?dot(p-Vec2{12,12},normalized(toward)):0.f)-length(p-m_player.pos)*.1f;
  if(score>best){best=score;at=p;z=floor;}
 }
 if(best<-1e8f)return false;
 SkinbotState bot;bot.summoned=bot.roaming=true;bot.home=at;bot.huntSwitch=m_roam.on;
 // The placed one's own tuning travels with it.
 const World& home=friendlyWorld(m_roam.home);
 if(const auto* map=home.mapData()){const auto fields=map->recordFields.find(recordFieldKey("FIXTURE","",m_roam.fixture));
  if(fields!=map->recordFields.end()){
   auto tuned=[&](const char* key,float& value){if(const auto* field=findNamedField(fields->second,key)){float v=0;const auto& t=field->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);if(r.ec==std::errc{}&&r.ptr==t.data()+t.size()&&v>0)value=v;}};
   tuned("skinbot.sight",bot.tune.sight);tuned("skinbot.reach",bot.tune.reach);tuned("skinbot.stare",bot.tune.stare);tuned("skinbot.jump",bot.tune.jump);
   tuned("skinbot.windup",bot.tune.windup);tuned("skinbot.lunge",bot.tune.lunge);tuned("skinbot.hold",bot.tune.hold);tuned("skinbot.damage",bot.tune.damage);tuned("skinbot.speed",bot.tune.speed);}}
 const Vec2 face=m_player.pos-at;
 const skinbot::Ground ground=[&](float x,float y,float f){return m_world.supportBelow(x,y,f);};
 bot.walker.place(at.x,at.y,std::atan2(face.x,face.y),ground,z+.3f);
 if(m_playerNoise.time>=0){bot.clue=m_playerNoise.pos;bot.mode=SkinbotState::Mode::Investigate;bot.walker.pointAt(bot.clue.x,bot.clue.y);}
 m_skinbots.insert_or_assign(m_level,std::move(bot));
 soundAt(Sound::OneMetalDrag,{at.x,at.y,z+1.2f},.9f,.8f);
 return true;
}
// One skin stealer for the whole chapter. While you can't see it, it's just a map number and a
// clock in script states (so saves work). It chases the last loud thing you did, one map at a
// time. If it finds nothing it goes home and leaves you alone for a bit. You're welcome.
void Game::updateSkinbotRoam(float dt){
 if(!m_roam.scanned){m_roam.scanned=true;
  for(int level=0;level<chunkCount()&&m_roam.home<0;++level){const World& w=friendlyWorld(level);const auto* map=w.mapData();if(!map)continue;
   for(size_t i=0;i<w.fixtures().size();++i){if(w.fixtures()[i].model!=skinbot::Model)continue;
    const auto fields=map->recordFields.find(recordFieldKey("FIXTURE","",int(i)));if(fields==map->recordFields.end())continue;
    const auto* roam=findNamedField(fields->second,"skinbot.roam");if(!roam||roam->value.empty())continue;
    m_roam.home=level;m_roam.fixture=int(i);m_roam.on=stateId(roam->value);
    auto number=[&](const char* key,float& value){if(const auto* f=findNamedField(fields->second,key)){float v=0;const auto& t=f->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);if(r.ec==std::errc{}&&r.ptr==t.data()+t.size()&&v>=0)value=v;}};
    number("skinbot.travel",m_roam.travel);number("skinbot.grace",m_roam.grace);
    if(const auto* rooms=findNamedField(fields->second,"skinbot.rooms")){int n=-1;for(char c:rooms->value+","){if(c>='0'&&c<='9')n=std::max(n,0)*10+(c-'0');else if(n>=0){m_roam.rooms.push_back(n);n=-1;}}}
    break;}
  }
 }
 if(!skinbotRoaming())return;
 const StateId roomKey=stateId("skinroam_room"),timerKey=stateId("skinroam_ms"),graceKey=stateId("skinroam_grace"),heardKey=stateId("skinroam_heard");
 if(!state(roomKey))setState(roomKey,m_roam.home+1);
 int room=state(roomKey)-1;
 // What it heard last: it goes there, not to wherever the player is.
 if(m_playerNoise.time>=0&&m_playerNoise.time!=m_roam.noiseSeen){m_roam.noiseSeen=m_playerNoise.time;if(skinbotMayEnter(m_level))setState(heardKey,m_level+1);}
 // It stays with one map: a body left behind in another goes with it.
 for(auto it=m_skinbots.begin();it!=m_skinbots.end();){if(it->first!=m_level&&(it->second.roaming||it->second.summoned))it=m_skinbots.erase(it);else ++it;}
 auto here=m_skinbots.find(m_level);
 if(here!=m_skinbots.end()){   // it is in the player's map
  auto& bot=here->second;
  if(!bot.roaming){bot.roaming=bot.summoned=true;bot.huntSwitch=m_roam.on;}
  setState(roomKey,m_level+1);
  bot.idle=bot.mode==SkinbotState::Mode::Patrol?bot.idle+dt:0.f;
  // Nothing found for a while and not watched: it leaves, and gives the player room.
  if(bot.idle>40.f&&!m_world.rayClear(m_player.pos,m_player.z+m_player.eye,{bot.walker.x,bot.walker.y},bot.walker.z+1.4f)){
   m_skinbots.erase(here);int next=m_roam.home;if(next==m_level)next=state(heardKey)-1;
   const int step=next>=0&&next!=m_level?skinbotStep(m_level,next):-1;if(step>=0)setState(roomKey,step+1);else setState(roomKey,m_roam.home+1);
   setState(heardKey,0);setState(graceKey,int(m_roam.grace*1000));}
  return;
 }
 if(state(graceKey)>0){setState(graceKey,std::max(0,state(graceKey)-std::max(1,int(dt*1000))));return;}
 if(room==m_level){   // the player walked in on it (or it came in while no spot was hidden)
  if(skinbotMayEnter(m_level))skinbotArrive(-1);
  return;
 }
 const int target=state(heardKey)-1;
 setState(timerKey,state(timerKey)+std::max(1,int(dt*1000)));
 if(target>=0&&room!=target&&state(timerKey)>=int(m_roam.travel*1000)){
  const int next=skinbotStep(room,target);
  if(next>=0){const int from=room;if(next!=m_level){room=next;setState(roomKey,room+1);setState(timerKey,0);}
   else if(skinbotArrive(from)){setState(roomKey,m_level+1);setState(timerKey,0);}}
 }
 // Heard before it is seen: a drag at the doorway it will use, knocking when it is further off.
 m_roam.cue-=dt;
 if(m_roam.cue<=0){m_roam.cue=11.f;int away=-1;const int toward=skinbotStep(m_level,room,&away);
  if(toward>=0&&away>0&&away<=4){const Vec2 offset=chunkOffset(toward)-chunkOffset(m_level);
   const Vec2 edge{std::clamp(12.f+offset.x,0.f,24.f),std::clamp(12.f+offset.y,0.f,24.f)};
   soundAt(away==1?Sound::OneMetalDrag:Sound::OneMetalBang,{edge.x,edge.y,m_player.z+1.5f},away==1?.85f:.45f,away==1?.8f:.7f);}
 }
}
// skinbot.wake=state on the fixture: there is nobody there until the state is set, and when it is cleared it leaves the
// first moment you aren't looking. The state a placed one waits for, or 0. (Yes, it's looked up by name every frame. It's
// one string on one fixture on two maps. Go and optimise something that shows up in a profile.)
static StateId skinbotWake(const World& world){
 const auto* map=world.mapData();if(!map)return 0;
 const auto& fixtures=world.fixtures();
 for(size_t i=0;i<fixtures.size();++i){if(fixtures[i].model!=skinbot::Model||!fixtures[i].visible)continue;
  const auto fields=map->recordFields.find(recordFieldKey("FIXTURE","",int(i)));if(fields==map->recordFields.end())return 0;
  const auto* wake=findNamedField(fields->second,"skinbot.wake");return wake&&!wake->value.empty()?stateId(wake->value):0;}
 return 0;
}
bool Game::skinbotAway(int level)const{
 if(skinbotRoaming())return true;
 if(level<0||level>=chunkCount())return false;
 if(m_skinbots.count(level))return false;
 const StateId wake=skinbotWake(level==m_level?m_world:m_chunks[level].world);
 return wake&&!state(wake);
}
const skinbot::Walker* Game::skinbotWalker()const{
 const auto it=m_skinbots.find(m_level);
 return it==m_skinbots.end()?nullptr:&it->second.walker;
}

void Game::pointSkinbot(Vec2 at){
 const auto it=m_skinbots.find(m_level);
 if(it==m_skinbots.end()||it->second.remote)return;
 auto& bot=it->second;
 bot.pointed=true;
 bot.walker.pointAt(at.x,at.y);
 bot.detour.clear();
 bot.retry=0;
}

void Game::soundSkinbot(int level,SoundEvent event){
 if(m_match)m_match->sendSkinbotSound(level,event);
 if(!inPlayerFrame(level))return;
 event.position+=chunkOffset(level)-chunkOffset(m_level);event.told=true;
 m_sounds.push_back(event);
}

void Game::hitSkinbot(int level,SkinbotState& bot,float impact,Vec2 direction){
 if(bot.remote)return;
 std::vector<SoundEvent> sounds;
 if(!skinbot::reactToProp(bot.walker,impact,direction,sounds))return;
 if(bot.mode==SkinbotState::Mode::WindUp||bot.mode==SkinbotState::Mode::Lunge||bot.mode==SkinbotState::Mode::Hook){
  if(bot.walker.hooking){bot.walker.hooking=false;if(!m_foreignFrame&&bot.seenPlayer==0)m_grabbed=0;}
  returnSkinbotBlade(bot.walker);
  bot.mode=SkinbotState::Mode::Recover;
  bot.timer=.65f;
  bot.walker.pursuing=false;
 }
 bot.wait=0;
 for(const auto& sound:sounds)soundSkinbot(level,sound);
}

void Game::updateSkinbot(float dt){
 const Fixture* spawn=nullptr;
 auto found=m_skinbots.find(m_level);
 if(found==m_skinbots.end()||found->second.remote){
  if(skinbotRoaming())return;   // one mind, one body: while it travels, no other stands waiting
  for(const auto& fixture:m_world.fixtures())if(fixture.model==skinbot::Model&&fixture.visible){spawn=&fixture;break;}
  if(!spawn||skinbotAway(m_level))return;
  found=m_skinbots.insert_or_assign(m_level,SkinbotState{}).first;
 }
 auto& bot=found->second;
 auto& walker=bot.walker;
 std::vector<SkinbotProp> props;
 const Vec2 at=spawn?spawn->position:Vec2{walker.x,walker.y};
 for(size_t i=0;i<m_clutter.size();++i){
  const auto& prop=m_clutter[i];
  const float range=12.f+prop.footprint();
  if(prop.broken||lengthSq(prop.pos-at)>range*range)continue;
  props.push_back(skinbotProp(prop,i,int(i)==m_heldClutter||prop.netHolder>=0));
 }
 const skinbot::Ground ground=[&](float x,float y,float from){
  float floor=m_world.supportBelow(x,y,from);
  for(const auto& prop:props)if(prop.contact==SkinbotContact::Step&&prop.top<=from+.001f&&prop.top>floor
     &&prop.penetration({x,y},0)>=0)floor=prop.top;
  return floor;
 };
 if(spawn){
  bot.home=spawn->position;bot.wakeSwitch=skinbotWake(m_world);
  if(const auto* map=m_world.mapData()){
   const auto fields=map->recordFields.find(recordFieldKey("FIXTURE","",int(spawn-m_world.fixtures().data())));
   bot.tune={};
   if(fields!=map->recordFields.end()){
    auto tuned=[&](const char* key,float& value,float lo,float hi){if(const auto* field=findNamedField(fields->second,key)){float v=0;const auto& t=field->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);if(r.ec==std::errc{}&&r.ptr==t.data()+t.size())value=std::clamp(v,lo,hi);}};
    tuned("skinbot.sight",bot.tune.sight,1,40);tuned("skinbot.reach",bot.tune.reach,.8f,6);tuned("skinbot.stare",bot.tune.stare,0,10);tuned("skinbot.jump",bot.tune.jump,0,20);
    tuned("skinbot.windup",bot.tune.windup,.05f,5);tuned("skinbot.lunge",bot.tune.lunge,.2f,5);tuned("skinbot.hold",bot.tune.hold,.5f,8);tuned("skinbot.damage",bot.tune.damage,0,200);tuned("skinbot.speed",bot.tune.speed,.1f,4);
    if(const auto* hunt=findNamedField(fields->second,"skinbot.hunt");hunt&&!hunt->value.empty())
     bot.huntSwitch=stateId(hunt->value);
    if(const auto* service=findNamedField(fields->second,"skinbot.service");service&&!service->value.empty())
     bot.serviceSwitch=stateId(service->value);
   }
  }
  const float floor=m_world.floorHeight(at.x,at.y)+spawn->base;
  walker.place(at.x,at.y,spawn->yaw,ground,floor+.3f);
 }
 // Sent away: never in view, and never with somebody on its blade.
 if(!spawn&&bot.wakeSwitch&&!bot.summoned&&!state(bot.wakeSwitch)&&bot.mode!=SkinbotState::Mode::Hook&&
    !m_world.rayClear(m_player.pos,m_player.z+m_player.eye,{walker.x,walker.y},walker.z+1.4f)){m_skinbots.erase(found);return;}
 // The service switch parks the chassis so the joints can be moved by hand.
 const bool parked=bot.serviceSwitch&&state(bot.serviceSwitch);
 if(parked){
  walker.going=walker.pursuing=walker.backing=false;
  bot.wait=2.5f;
 }else if(bot.gripping){
  returnSkinbotBlade(walker);bot.gripping=false;
 }
 // Its beat, until pointed elsewhere: four places round where it was put, standing dead still at each.
 if(!parked&&!bot.pointed&&bot.mode==SkinbotState::Mode::Patrol&&walker.arrived()){
  bot.wait-=dt;
  if(bot.wait<=0){
   static const Vec2 beat[4]={{1.2f,3.f},{-3.f,3.f},{-3.f,-2.5f},{1.2f,-2.5f}};
   const auto route=skinbotRoute(m_world,bot.home);
   const size_t stop=size_t(bot.stop++);
   const Vec2 at=route.empty()?bot.home+beat[stop%4]:route[stop%route.size()];
   walker.pointAt(at.x,at.y);bot.wait=2.5f;bot.detour.clear();bot.retry=0;
  }
 }
 // A place on the beat it cannot get to (blocked, or a prop left on it) is given up after 8 s with no headway,
 // and the beat goes on to the next; before, it stood pushing at it for ever.
 if(!parked&&!bot.pointed&&bot.mode==SkinbotState::Mode::Patrol&&walker.going){
  const float left=length(Vec2{walker.goal.x-walker.x,walker.goal.y-walker.y});
  if(bot.stalled<=0||left<bot.nearest-.25f){bot.nearest=left;bot.stalled=dt;}
  else if((bot.stalled+=dt)>8.f){walker.going=false;bot.wait=0;bot.stalled=0;}
 }else bot.stalled=0;
 // Watch the closest visible player on this map, including a guest when the host is elsewhere.
 if(!bot.huntSwitch||!state(bot.huntSwitch)){
  walker.lookAway();
  float nearest=9.f;
  for(const auto& player:players()){
   if(player.level!=m_level||!player.alive())continue;
   const auto& body=*player.body;
   const Vec2 delta=body.pos-Vec2{walker.x,walker.y};
   const float distance=length(delta);
   if(distance>=nearest)continue;
   bool visible=true;
   for(int k=1;visible&&k<10;++k){
    const Vec2 point=Vec2{walker.x,walker.y}+delta*(float(k)/10);
    if(m_world.supportBelow(point.x,point.y,walker.z+3.f)>walker.z+1.5f)visible=false;
   }
   if(visible){nearest=distance;walker.watch({body.pos.x,body.pos.y,body.z+body.eye});}
  }
 }
 const Vec2 origin{walker.x,walker.y};
 const Vec2 goal{walker.goal.x,walker.goal.y};
 const float feet=walker.z;
 auto worldClear=[&](Vec2 point,float radius){
  for(const Vec2 offset:{Vec2{},Vec2{radius,0},Vec2{-radius,0},Vec2{0,radius},Vec2{0,-radius}}){
   const Vec2 p=point+offset;
   const float floor=m_world.supportBelow(p.x,p.y,feet+skinbot::Walker::Climb-.04f);
   if(floor<feet-1.f||!m_world.fits(p.x,p.y,floor+.04f,SkinbotBodyHeight,false)||
      m_world.doorBlocks(p.x,p.y,floor+.04f,SkinbotBodyHeight))return false;
  }
  return true;
 };
 auto blocks=[&](const SkinbotProp& prop){
  if(prop.top<=feet+.06f||prop.bottom>=feet+SkinbotBodyHeight||prop.contact==SkinbotContact::Push)return false;
  return prop.contact==SkinbotContact::Block||prop.top>feet+skinbot::Walker::Climb-.035f;
 };
 // A pool of light is one more thing in the way: never into it, always out of it. A strike already thrown does not stop for one.
 const auto pools=bot.huntSwitch&&state(bot.huntSwitch)&&bot.mode!=SkinbotState::Mode::Lunge&&bot.mode!=SkinbotState::Mode::Hook?shunnedPools(feet):std::vector<ShunnedPool>{};
 auto litClear=[&](Vec2 point,float spare){
  for(const auto& pool:pools)if(const float depth=pool.depth(point)+spare;depth>0&&depth>=pool.depth(origin)+spare)return false;
  return true;
 };
 auto routeClear=[&](Vec2 point){
  if(!litClear(point,.15f))return false;
  for(const auto& prop:props)if(blocks(prop)){
   const float depth=prop.penetration(point,SkinbotRouteRadius);
   if(depth>0&&depth>=prop.penetration(origin,SkinbotRouteRadius))return false;
  }
  return worldClear(point,SkinbotBodyRadius);
 };
 skinbot::W steering;
 const skinbot::W* waypoint=nullptr;
 if(walker.going){
  // The strike commits to a line; the regular body and blade collision still apply.
  if(bot.mode!=SkinbotState::Mode::Lunge){
   if(!bot.detour.empty()&&lengthSq(bot.detour.front()-origin)<.12f)bot.detour.erase(bot.detour.begin());
   bot.retry-=dt;
   if(bot.retry<=0){
    bot.retry=.25f;
    if(!bot.detour.empty()&&!skinbotSegmentClear(origin,bot.detour.front(),routeClear))bot.detour.clear();
    if(bot.detour.empty()){
     const Vec2 ahead=origin+normalized(goal-origin)*std::min(3.5f,length(goal-origin));
     if(!skinbotSegmentClear(origin,ahead,routeClear)){
      bot.detour=skinbotBypass(origin,goal,routeClear);
      if(bot.detour.empty())bot.retry=.65f;
     }
    }
   }
   if(!bot.detour.empty()){const Vec2 next=bot.detour.front();steering={next.x,next.y,0};waypoint=&steering;}
  }
  const Vec2 facing{std::sin(walker.yaw),std::cos(walker.yaw)};
  const Vec2 forward=facing*(walker.backing?-1.f:1.f);
  const Vec2 intent=normalized((waypoint?bot.detour.front():goal)-origin);
  if(dot(intent,forward)>.6f&&walker.curse.freeze<=0&&!walker.catching()){
   const Vec2 side{-forward.y,forward.x};
   for(const auto& prop:props){
    const Vec2 delta=prop.at-origin;
    if(prop.contact!=SkinbotContact::Push||prop.top<feet-.12f||prop.bottom>feet+.28f||dot(delta,forward)<0)continue;
    bool touches=prop.penetration(origin+forward*.65f,.58f)>0;
    for(const auto& foot:walker.feet)if(foot.at.z<prop.top+.06f&&foot.at.z>prop.bottom-.06f
        &&prop.penetration({foot.at.x,foot.at.y},.18f)>0)touches=true;
    if(!touches)continue;
    const auto& item=m_clutter[prop.index];
    const float flank=dot(delta,side)<0?-1.f:1.f;
    const Vec2 push=forward*.6f+side*(flank*.8f);
    const float speed=std::clamp(1.55f-dot(item.velocity,push),0.f,1.55f);
    if(speed<=.08f)continue;
    const float mass=item.mass();
    knockClutter(m_level,prop.index,{prop.at.x,prop.at.y,(prop.top+prop.bottom)*.5f},
                 {push.x*mass*speed,push.y*mass*speed,0});
   }
  }
 }
 const skinbot::BodyClear clear=[&](skinbot::W next){
  const Vec2 point{next.x,next.y};
  if(lengthSq(point-origin)<1e-9f)return true;
  if(!litClear(point,0))return false;
  for(const auto& prop:props)if(blocks(prop)){
   const float depth=prop.penetration(point,SkinbotBodyRadius);
   if(depth>0&&depth>=prop.penetration(origin,SkinbotBodyRadius))return false;
  }
  return worldClear(point,SkinbotBodyRadius);
 };
 const skinbot::FootClear footClear=[&](skinbot::W from,skinbot::W to){
  const Vec2 start{from.x,from.y},end{to.x,to.y};
  const int samples=std::max(1,int(std::ceil(length(end-start)/.12f)));
  if(walker.catching())for(int i=1;i<=samples;++i){
   const float t=float(i)/samples,z=from.z+(to.z-from.z)*t+.065f;
   const Vec2 p=start+(end-start)*t;
   if(!m_world.fits(p.x,p.y,z,.08f,false)||m_world.doorBlocks(p.x,p.y,z,.08f))return false;
  }
  for(const auto& prop:props)if(prop.contact==SkinbotContact::Block||blocks(prop)){
   constexpr float blade=.06f;
   const float depth=from.z>=prop.bottom-blade&&from.z<=prop.top+blade?prop.penetration(start,blade):0.f;
   for(int i=1;i<=samples;++i){
    const float t=float(i)/samples,z=from.z+(to.z-from.z)*t;
    if(z<prop.bottom-blade||z>prop.top+blade)continue;
    const float inside=prop.penetration(start+(end-start)*t,blade);
    if(inside>0&&inside>=depth)return false;
   }
  }
  return true;
 };
 // A hard hit queues a longer charge than the ordinary wind-up.
 const auto oldFeet=walker.feet;
 const bool wasBraced=walker.curse.freeze>0||walker.catching();
 const float oldRush=walker.curse.rush;
 walker.update(dt,ground,clear,waypoint,footClear);
 auto foley=[&](Sound sound,skinbot::W at,float gain,float pitch,float radius){
  SoundEvent event{sound,{at.x,at.y},gain,pitch,true,radius,at.z};event.aiRadius=-1;
  soundSkinbot(m_level,event);
 };
 const float pace=std::hypot(walker.velocityX,walker.velocityY);
 for(size_t leg=0;leg<oldFeet.size();++leg){
  const auto& was=oldFeet[leg];const auto& foot=walker.feet[leg];
  const float pitch=(leg<2?.91f:1.08f)+.035f*float(leg%2)+.05f*pace;
  if(was.planted()&&!foot.planted()&&foot.lift>0)
   foley(Sound::SkinbotJoint,foot.from,.23f+.05f*pace,pitch,10.f);
  if(!was.planted()&&foot.planted()&&was.lift>0){
   const float rise=std::max(0.f,foot.at.z-was.from.z);
   foley(Sound::SkinbotBlade,foot.at,std::clamp(.45f+.17f*pace+.21f*rise,0.f,.88f),pitch,18.f);
  }
  if(!was.planted()&&!foot.planted()&&was.lift>0&&foot.lift<=0){
   if(foot.at.z<=was.to.z+.035f)foley(Sound::SkinbotBlade,foot.at,.54f,pitch,17.f);
   foley(Sound::SkinbotScrape,foot.at,.37f,pitch,13.f);
  }
 }
 if(walker.curse.freeze<=0&&!walker.catching()&&walker.curse.rush>0&&(wasBraced||oldRush<=0))
  foley(Sound::SkinbotSurge,{walker.x,walker.y,walker.z+1.16f},.52f,1.f,20.f);
}
bool Game::holdingSkinbotBlade()const{
 const auto bot=m_skinbots.find(m_level);
 return bot!=m_skinbots.end()&&bot->second.gripping;
}

int Game::nearbySkinbotBlade(int hand,Point3* at,float* depth)const{
 const auto bot=m_skinbots.find(m_level);
 if(bot==m_skinbots.end()||bot->second.remote||!bot->second.serviceSwitch||!state(bot->second.serviceSwitch))return -1;
 if(m_vrInputActive&&hand<0){
  const int left=nearbySkinbotBlade(0,at,depth);
  return left>=0?left:nearbySkinbotBlade(1,at,depth);
 }
 const bool vr=m_vrInputActive;
 if(vr&&(hand>=2||!m_vrHandValid[size_t(hand)]))return -1;
 const auto& w=bot->second.walker;
 if(w.catching()||w.hooking)return -1;
 const float pitch=m_player.pitch/140.f;
 const Point3 eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye};
 const Point3 from=vr?m_vrHandPosition[size_t(hand)]:eye;
 const Point3 look{std::cos(m_player.angle)*std::cos(pitch),std::sin(m_player.angle)*std::cos(pitch),std::sin(pitch)};
 float best=vr?.30f*.30f:.22f*.22f;
 int selected=-1;
 for(int leg=0;leg<skinbot::LegCount;++leg){
  const auto pose=w.legPose(leg);
  const auto heel=w.toWorld(w.lean(pose.at[2])),tip=w.toWorld(w.lean(pose.at[3]));
  for(int part=0;part<=4;++part){
   const float t=float(part)*.25f;
   const Point3 point{std::lerp(heel.x,tip.x,t),std::lerp(heel.y,tip.y,t),std::lerp(heel.z,tip.z,t)+.025f};
   const Point3 delta=point-from;
   const float along=delta.x*look.x+delta.y*look.y+delta.z*look.z;
   if(!vr&&(along<.15f||along>1.7f))continue;
   const Point3 error=vr?delta:delta-look*along;
   const float d=error.x*error.x+error.y*error.y+error.z*error.z;
   if(d>=best)continue;
   Point3 normal{};
   if(clutterPathFraction(from,point,normal)<.99f)continue;
   best=d;selected=leg;
   if(at)*at=point;
   if(depth)*depth=along;
  }
 }
 return selected;
}

bool Game::interactSkinbotBlade(int hand){
 const auto found=m_skinbots.find(m_level);
 if(found==m_skinbots.end())return false;
 auto& bot=found->second;
 auto& w=bot.walker;
 if(bot.gripping){
  if(hand<0||hand==bot.gripHand){returnSkinbotBlade(w);bot.gripping=false;}
  return true;
 }
 Point3 at{};
 float span=0;
 const int leg=nearbySkinbotBlade(hand,&at,&span);
 if(leg<0)return false;
 if(m_vrInputActive&&hand<0)return false;
 bot.gripping=true;
 bot.gripHand=hand;
 bot.gripDepth=std::max(.15f,span);
 w.bladeTip=w.feet[size_t(leg)].at;
 w.bladeOverride=leg;
 const Point3 hold=m_vrInputActive?m_vrHandPosition[size_t(hand)]:at;
 bot.gripOffset={w.bladeTip.x-hold.x,w.bladeTip.y-hold.y,w.bladeTip.z-hold.z};
 sound(Sound::Pickup,.20f,.8f);
 return true;
}

void Game::updateSkinbotGrip(const InputState& input,float dt){
 for(auto& [level,bot]:m_skinbots){
  if(!bot.gripping)continue;
  auto& w=bot.walker;
  const int leg=w.bladeOverride;
  const bool handReleased=bot.gripHand>=0&&(!input.vrTracked||!input.vrGrip[size_t(bot.gripHand)]||!m_vrHandValid[size_t(bot.gripHand)]);
  if(level!=m_level||handReleased||w.catching()||!state(bot.serviceSwitch)||leg<0){
   returnSkinbotBlade(w);bot.gripping=false;continue;
  }
  const float pitch=m_player.pitch/140.f;
  const Point3 look{std::cos(m_player.angle)*std::cos(pitch),std::sin(m_player.angle)*std::cos(pitch),std::sin(pitch)};
  const Point3 eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye};
  const Point3 hold=(bot.gripHand>=0?m_vrHandPosition[size_t(bot.gripHand)]:eye+look*bot.gripDepth)+bot.gripOffset;
  const auto tip=w.bladeTip;
  const float ease=std::min(1.f,dt*16.f);
  const auto next=skinbotBladeTarget(w,leg,{std::lerp(tip.x,hold.x,ease),std::lerp(tip.y,hold.y,ease),std::lerp(tip.z,hold.z,ease)});
  Point3 normal{};
  if(clutterPathFraction({tip.x,tip.y,tip.z+.04f},{next.x,next.y,next.z+.04f},normal)>=.99f)w.bladeTip=next;
 }
}

// It has hated the torch since the day it was built. This is the same thing, for a lamp nobody has to hold:
// hang one on a rope and the safe place swings with it.
std::vector<Game::ShunnedPool> Game::shunnedPools(float floor)const{
 std::vector<ShunnedPool> pools;
 for(const auto& lamp:m_world.lights()){
  if(lamp.shun<=0||lampPower(lamp)<.2f)continue;
  Point3 at=lamp.emitter();
  if(Point3 hung;hungLampAt(lamp,hung))at=hung;
  if(at.z<floor||at.z>floor+6.f)continue;   // some other storey's lamp
  pools.push_back({{at.x,at.y},lamp.shun});
 }
 return pools;
}
void Game::updateSkinbotHunt(float dt,const std::vector<AiStimulus>& sounds){
 const auto found=m_skinbots.find(m_level);
 if(found==m_skinbots.end()||found->second.remote||found->second.pointed)return;
 auto& bot=found->second;
 auto& walker=bot.walker;
 using Mode=SkinbotState::Mode;
 auto stop=[&]{
  walker.going=false;
  bot.detour.clear();
  bot.retry=0;
 };
 auto go=[&](Vec2 at){
  if(!walker.going||lengthSq(at-Vec2{walker.goal.x,walker.goal.y})>.55f*.55f){
   walker.pointAt(at.x,at.y);
   bot.detour.clear();
   bot.retry=0;
  }
 };
 if(!bot.huntSwitch||!state(bot.huntSwitch)||(bot.serviceSwitch&&state(bot.serviceSwitch))){
  if(bot.mode!=Mode::Patrol){
   stop();
   if(!bot.gripping)returnSkinbotBlade(walker);
   bot.mode=Mode::Patrol;bot.wait=.8f;
  }
  if(walker.hooking){walker.hooking=false;if(bot.seenPlayer==0)m_grabbed=0;}
  walker.pursuing=walker.backing=false;
  return;
 }
 if(walker.catching())return;

 const float Sight=bot.tune.sight,WindUpRange=bot.tune.reach;walker.paceScale=bot.tune.speed;
 constexpr float BladeReach=1.6f,StrikeStandoff=1.3f;   // the body stops this far short of them and the blade reaches the rest
 const Vec2 here{walker.x,walker.y};
 const float eye=walker.z+1.7f,heading=walker.yaw+walker.curse.headYaw*.35f;
 const Vec2 facing{std::sin(heading),std::cos(heading)};
 auto squib=[&](Point3 at,float power){
  const Point3 direction{facing.x,facing.y,.12f};
  hitBurst(m_level,at,direction,ImpactMaterial::Flesh,-1,power,false);
  if(m_match)m_match->sendSkinbotSquib(m_level,at,direction,power);
 };

 const float priorTimer=bot.timer;
 bot.timer-=dt;
 if(bot.mode==Mode::Hook){
  const auto* target=playerById(bot.seenPlayer);
  if(target&&target->alive()&&target->level==m_level&&!playerHidden(*target)){
   RemoteBody* remote=nullptr;
   if(!target->local){
    const auto foundBody=std::find_if(m_remoteBodies.begin(),m_remoteBodies.end(),[&](const RemoteBody& body){return body.id==target->id;});
    if(foundBody!=m_remoteBodies.end())remote=&*foundBody;
   }
   Player& body=remote?remote->body:m_player;
   const auto mouth=walker.toWorld(walker.lean({0,1.26f,.48f}));
   const Vec2 near{mouth.x,mouth.y};
   const Vec2 move=near-body.pos;
   const float chest=body.eye*.68f;
   // Impaled: the whole machine shudders under the load, and the blade works in the wound.
   walker.curse.quiver=1.f;
   const bool mine=!remote&&target->local;
   // The wound opens again as it is lifted, three times, each a flinch of the player's view.
   const float held=bot.tune.hold/1.45f;   // the hold's beats keep their places in it, however long it is
   for(const float beat:{1.2f,.95f,.62f,.50f,.30f})if(const float at=beat*held;priorTimer>at&&bot.timer<=at){
    squib({body.pos.x,body.pos.y,body.z+body.eye*.66f},.26f);
    SoundEvent wet{Sound::SkinbotJoint,{here.x,here.y},.52f,.66f+beat*.3f,true,12.f,walker.z+1.05f};wet.aiRadius=-1;soundSkinbot(m_level,wet);
    if(mine&&!m_vrInputActive)m_verticalSpringVelocity-=.32f;
   }
   // A short latch, then the arm retracts under load and ratchets up.
   // Held on the blade, its face is all there is: a flat-screen view is dragged round to it (never in VR, where turning
   // the player's head for them is sickening; there the face is already in front of the blade).
   if(mine&&!m_vrInputActive){const Vec2 look=Vec2{mouth.x,mouth.y}-m_player.pos;
    if(lengthSq(look)>.0001f){float turn=std::atan2(look.y,look.x)-m_player.angle;turn=std::remainder(turn,6.2831853f);m_player.angle+=turn*std::min(1.f,dt*9.f);}}
   if(bot.timer<1.f*held){
    const Vec2 step=normalized(move)*std::min(length(move),2.85f*dt);
    if(lengthSq(step)>.000001f)tryMove(step,remote?&body:nullptr);
    if(lengthSq(near-body.pos)<.5f*.5f){
     const float rise=std::clamp(mouth.z-chest-body.z,0.f,2.5f*dt);
     if(rise>0&&hullFits(body.pos,body.z+rise,body.hullHeight(),.20f,true,true,&body)){
      body.z+=rise;
      body.grounded=false;
     }
    }
   }
   if((priorTimer>.42f*held&&bot.timer<=.42f*held)||(priorTimer>.9f*held&&bot.timer<=.9f*held)){
    const auto tip=walker.bladeAt(skinbot::ArmR);
    SoundEvent ratchet{Sound::SkinbotJoint,{tip.x,tip.y},.67f,.83f,true,14.f,tip.z};
    ratchet.aiRadius=-1;soundSkinbot(m_level,ratchet);
   }
   body.verticalVelocity=0;
   if(remote){remote->skinbotMoved=true;remote->velocity={};}
   else m_grabbed=std::max(m_grabbed,std::min(.24f,std::max(0.f,bot.timer)));
   // (The blade tip works a few millimetres back and forth in him.)
   const float work=walker.curse.clock*38.f;
   reachSkinbotBlade(walker,skinbot::ArmR,{body.pos.x+std::sin(work)*.022f,body.pos.y+std::cos(work*.8f)*.022f,body.z+chest+std::cos(work*1.3f)*.03f},std::min(1.f,dt*24.f));
   if(bot.timer>0)return;
   if(lengthSq(body.pos-near)<.30f*.30f&&std::fabs(body.z+chest-mouth.z)<.27f&&
      aiCanSee(m_world,here,eye,facing,body.pos,body.z+body.eye,2.f,-1.f)){
    hurtPlayer(*target,bot.tune.damage,here,false,false);
    squib({body.pos.x,body.pos.y,body.z+chest},.8f);
    squib({body.pos.x,body.pos.y,body.z+chest+.12f},.5f);
    SoundEvent tear{Sound::SkinbotHit,{here.x,here.y},.85f,.8f,true,16.f,walker.z+1.05f};tear.aiRadius=-1;soundSkinbot(m_level,tear);
    walker.curse.sagSpeed-=1.4f;walker.curse.quiver=1.f;
   }
  }
  returnSkinbotBlade(walker);
  walker.hooking=false;
  if(bot.seenPlayer==0)m_grabbed=0;
  bot.mode=Mode::Recover;
  bot.timer=1.25f;
  return;
 }
 if(bot.mode==Mode::WindUp){
  walker.watch({bot.clue.x,bot.clue.y,eye});
  // The blade rears back over its head, shaking, before the stab comes down (the fall is the lunge's own reach).
  walker.curse.quiver=std::min(1.f,walker.curse.quiver+dt*7.f);
  reachSkinbotBlade(walker,skinbot::ArmR,{here.x-facing.x*.3f,here.y-facing.y*.3f,walker.z+2.2f},std::min(1.f,dt*11.f));
  if(bot.timer>0)return;
  bot.mode=Mode::Lunge;
  bot.timer=bot.tune.lunge;
  walker.pursuing=true;
  walker.curse.sagSpeed+=1.1f;
  // It stops at arm's length and strikes outward: sent to their very place it ended with its body on top of them, the
  // blade reaching for a point inside its own belly (it could not, and the blow had nothing to read as a stab).
  {const Vec2 away=bot.clue-here;const float far=length(away);go(far>StrikeStandoff+.1f?here+away*((far-StrikeStandoff)/far):here);}
  SoundEvent surge{Sound::SkinbotSurge,here,.66f,.88f,true,20.f,walker.z+1.1f};
  surge.aiRadius=-1;soundSkinbot(m_level,surge);
  return;
 }
 if(bot.mode==Mode::Lunge){
  reachSkinbotBlade(walker,skinbot::ArmR,{bot.clue.x,bot.clue.y,bot.strikeZ},std::min(1.f,dt*19.f));
  bool hit=false;
  if(const auto* target=playerById(bot.seenPlayer);target&&target->alive()&&!playerHidden(*target)&&target->level==m_level){
   const auto& body=*target->body;
   // The blow lands when the blade is there (as it is drawn): a hit while it was still coming down from over the head,
   // with the player already lifted, did not read as a stab.
   const auto drawnTip=walker.toWorld(walker.lean(walker.legPose(skinbot::ArmR).at[3]));
   const float tipGap=std::hypot(std::hypot(drawnTip.x-body.pos.x,drawnTip.y-body.pos.y),drawnTip.z-(body.z+body.eye*.68f));
   if(lengthSq(body.pos-bot.clue)<.85f*.85f&&lengthSq(body.pos-here)<BladeReach*BladeReach&&tipGap<.4f&&
      std::fabs(body.z-walker.z)<1.1f&&aiCanSee(m_world,here,eye,facing,body.pos,body.z+body.eye,2.4f,.25f,.5f)){
    // The blade sometimes catches instead of knocking the player away.
    const bool hook=walker.curse.next()<.5f;
    if(hurtPlayer(*target,hook?24.f:42.f,here)&&hook&&target->alive()){
     stop();
     walker.pursuing=false;
     walker.velocityX=walker.velocityY=0;
     walker.hooking=true;
     bot.mode=Mode::Hook;
     bot.timer=bot.tune.hold;
     const Point3 contact{body.pos.x,body.pos.y,body.z+body.eye*.68f};
     squib(contact,.34f);
     squib(contact+Point3{-facing.y*.06f,facing.x*.06f,.035f},.24f);
     if(target->local){
      m_grabbed=std::max(m_grabbed,.24f);
      if(!m_vrInputActive)m_verticalSpringVelocity-=.55f;
     }
     SoundEvent impact{Sound::SkinbotJoint,here,.72f,.74f,true,14.f,walker.z+1.05f};
     impact.aiRadius=-1;soundSkinbot(m_level,impact);
     // The catch is the scare: the tear right in the ear, and the view snapped onto its face.
     SoundEvent tear{Sound::SkinbotHit,body.pos,.95f,.7f,true,18.f,body.z+body.eye};tear.aiRadius=-1;soundSkinbot(m_level,tear);
     if(target->local&&!m_vrInputActive){const Vec2 look=here-m_player.pos;if(lengthSq(look)>.0001f)m_player.angle=std::atan2(look.y,look.x);}
     return;
    }
    hit=true;
   }
  }
  // (Arriving ends the strike only once the blade has had its time to come down: it stops at arm's length, often a step away.)
  if(hit||(walker.arrived()&&bot.timer<.5f)||bot.timer<=0){
   returnSkinbotBlade(walker);
   stop();
   walker.pursuing=false;
   bot.mode=Mode::Recover;
   bot.timer=hit?.85f:1.15f;
  }
  return;
 }
 if(bot.mode==Mode::Recover&&bot.timer>0)return;

 // The light has come to it: out, by the shortest way, before anything else it had in mind.
 const auto pools=shunnedPools(walker.z);
 for(const auto& pool:pools)if(pool.depth(here)>.05f){
  const Vec2 out=lengthSq(here-pool.at)>.01f?normalized(here-pool.at):facing*-1.f;
  const Vec2 away=pool.at+out*(pool.radius+1.f);
  bot.mode=Mode::Retreat;walker.pursuing=false;walker.backing=dot(out,facing)<0;
  go({std::clamp(away.x,1.5f,22.5f),std::clamp(away.y,1.5f,22.5f)});
  return;
 }

 const PlayerView* seen=nullptr;
 float nearest=Sight;
 for(const auto& player:players()){
  if(player.level!=m_level||!player.alive()||playerHidden(player))continue;
  const auto& body=*player.body;
  if(std::fabs(body.z-walker.z)>1.35f)continue;
  const float distance=length(body.pos-here);
  if(distance<nearest&&aiCanSee(m_world,here,eye,facing,body.pos,body.z+body.eye,Sight,.52f,1.25f)&&smokeThrough(here,eye,body.pos,body.z+body.eye)>SmokeBlind){
   seen=&player;nearest=distance;
  }
 }
 if(seen){const auto& body=*seen->body;walker.watch({body.pos.x,body.pos.y,body.z+body.eye});}
 else walker.lookAway();

 walker.backing=walker.pursuing=false;
 if(seen){
  const auto& body=*seen->body;
  bot.clue=body.pos;
  const Vec2 beam{std::cos(body.angle),std::sin(body.angle)};
  if(body.health>=99.f&&playerTorch(*seen)&&nearest<5.5f&&dot(beam,normalized(here-body.pos))>.84f){
   bot.mode=Mode::Retreat;
   walker.backing=true;
   const Vec2 away=here+normalized(here-body.pos)*2.6f;
   go({std::clamp(away.x,1.5f,22.5f),std::clamp(away.y,1.5f,22.5f)});
   return;
  }
  if(bot.mode!=Mode::Watch&&bot.mode!=Mode::Pursue){
   bot.mode=Mode::Watch;bot.timer=.60f*bot.tune.stare;stop();
   // Close enough, it stands dead still with its head fixed on them a moment longer before it moves: the stillness is the
   // scare, and silent (the frozen stop the curse makes by itself ends in a surge of metal, a warning this must not give).
   // How long is its own, seeded, so that it cannot be timed: anticipation is the fear, and a rhythm is learned and loses it.
   if(nearest<6.5f)bot.timer=walker.curse.between(.7f,1.4f)*bot.tune.stare;
   // Round a corner and it is already there, within arm's reach: no stillness then. The surge goes off in their face and it
   // comes at once (the jump scare; the far sighting keeps its silent stare).
   if(nearest<bot.tune.jump){
    SoundEvent sting{Sound::SkinbotSurge,body.pos,.95f,.8f,true,20.f,body.z+body.eye};sting.aiRadius=-1;soundSkinbot(m_level,sting);
    if(seen->local&&!m_vrInputActive)m_verticalSpringVelocity-=.6f;
    walker.curse.quiver=1.f;walker.curse.sagSpeed-=1.6f;bot.timer=.18f;
   }
   return;
  }
  if(bot.mode==Mode::Watch&&bot.timer>0)return;
  // They are standing in the light and it has come as far as it will. It waits at the edge, and looks.
  for(const auto& pool:pools)if(pool.depth(body.pos)>0&&pool.depth(here)>-.7f&&nearest>WindUpRange*.8f){
   bot.mode=Mode::Watch;bot.timer=.35f;stop();return;
  }
  if(nearest<WindUpRange){
   stop();bot.mode=Mode::WindUp;bot.timer=bot.tune.windup;bot.seenPlayer=seen->id;
   // Their view flinches as it rears (silent: the metal is only heard once it moves, at the lunge).
   if(seen->local&&!m_vrInputActive)m_verticalSpringVelocity-=.4f;
   bot.strikeZ=body.z+body.eye*.68f;
   // The legs load up before the lunge. The motor is only heard once it moves.
   walker.curse.pitchSpeed-=3.f;
   walker.curse.sagSpeed-=1.3f;
   return;
  }
  bot.mode=Mode::Pursue;walker.pursuing=true;go(bot.clue);
  return;
 }

 const AiStimulus* heard=nullptr;
 float loudest=.15f;
 for(const auto& sound:sounds){
  if(std::fabs(sound.z-walker.z)>2.6f||lengthSq(sound.source-here)>=sound.radius*sound.radius)continue;
  if(sound.source.x<1||sound.source.x>23||sound.source.y<1||sound.source.y>23)continue;
  const float score=aiSoundStrength(here,eye,sound.source,sound.z,sound.radius,sound.gain,sound.loud,
                                   hearingRayClear(here,eye,sound.source,sound.z));
  if(score>loudest){loudest=score;heard=&sound;}
 }
 if(heard||bot.mode==Mode::Pursue||bot.mode==Mode::Watch||bot.mode==Mode::Retreat||bot.mode==Mode::Recover){
  if(heard)bot.clue=heard->source;
  // Keep the actual evidence, whether it was a noise or the place where sight broke.
  bot.mode=Mode::Investigate;bot.timer=7.f;go(bot.clue);
  return;
 }
 if(bot.mode==Mode::Investigate&&(walker.arrived()||bot.timer<=0)){
  bot.mode=Mode::Listen;
  bot.timer=walker.curse.between(1.35f,2.05f);
  stop();
 }
 if(bot.mode==Mode::Listen){
  if(bot.timer>0){
   const Vec2 side{-facing.y,facing.x};
   const Vec2 glance=here+facing*2.f+side*(bot.timer>.8f?-.8f:.8f);
   walker.watch({glance.x,glance.y,eye});
   return;
  }
  bot.mode=Mode::Search;bot.timer=4.f;bot.searchPoint=0;
 }
 if(bot.mode!=Mode::Search)return;
 if(walker.arrived()&&bot.timer>0){
  for(const Vec2 offsets[]={{1.8f,0},{0,1.8f},{-1.8f,0},{0,-1.8f}};bot.searchPoint<4;){
   const Vec2 point=bot.clue+offsets[bot.searchPoint++];
   const float floor=m_world.supportBelow(point.x,point.y,walker.z+.6f);
   if(!m_world.fits(point.x,point.y,floor+.04f,SkinbotBodyHeight,false)||
      !m_world.rayClear(here,eye,point,floor+1.7f))continue;
   go(point);return;
  }
 }
 if(bot.timer<=0||walker.arrived()){
  stop();bot.mode=Mode::Patrol;bot.wait=.8f;
 }
}

bool Game::aiRemembered(int which,Vec2& at,float& z)const{
 // The one who wandered off: whoever is furthest from the nearest of the others, if that is far enough to matter.
 if(which==5){float apart=8;int who=-1;Vec2 where{};for(const auto& p:players()){if(!p.alive()||p.level!=m_level)continue;float near_=1e9f;
   for(const auto& q:players())if(q.id!=p.id&&q.alive())near_=std::min(near_,q.level==m_level?length(q.body->pos-p.body->pos):30.f);
   if(near_<1e8f&&near_>apart){apart=near_;who=p.id;where=p.body->pos;}}
  if(who>=0){const int patch=patchOf(where);at={(float(patch%6)+.5f)*Patch,(float(patch/6)+.5f)*Patch};z=m_world.floorHeight(at.x,at.y);return true;}
  which=2;}
 // The AI over the map being played; its memory is in that map's frame.
 for(const auto& ai:m_aiAgents){if(ai.level!=m_level)continue;const int patch=state(which==3?mostHeard(ai):which==4?stateId(ai.name+"_nook"):lastHeard(ai))-1;if(patch<0)continue;
  at={(float(patch%6)+.5f)*Patch,(float(patch/6)+.5f)*Patch};z=m_world.floorHeight(at.x,at.y);return true;}
 return false;
}
// A lamp in a zone its AI drives: 1 as authored, 0 dark, a stutter when flickering; tint, when asked, is the gel
// the mode lays on it (emergency red).
float Game::aiLampScale(const WorldLight& lamp,int level,Point3* tint)const{
 if(lamp.directed<0)return 1;
 for(const auto& ai:m_aiAgents){if(ai.level!=level)continue;
  // The lamp's directed index is its AI's place in its own map's list.
  int index=0;for(const auto& other:m_aiAgents){if(&other==&ai)break;if(other.level==level)++index;}
  if(index!=lamp.directed)continue;
  const int mode=state(lightsMode(ai));
  if(mode==2)return 0;
  if(mode==3){if(tint)*tint={1.f,.12f,.08f};return .75f;}
  if(mode==1){
   // A failing circuit: irregular, a lamp its own rhythm (by where it hangs), mostly on with hard drops.
   const float t=float(m_elapsed)*9.f+lamp.position.x*3.7f+lamp.position.y*5.3f;
   const float n=std::sin(t)*std::sin(t*2.13f+1.7f)*std::sin(t*.61f+.4f);
   return n>.18f?.08f:n>.05f?.55f:1.f;}
  return 1;}
 return 1;
}
}
