// Authored animations in play (world/Animation.h): when each ANIM_SPAWN starts, its clock, its sounds, and the
// bodies the renderer draws this frame. A puppet is only drawn: no mind, no hull, nothing to shoot.
#include "Game.h"
#include <algorithm>
#include <cmath>

namespace retro {
namespace {
StateId doneState(int level,const AnimSpawn& s){return stateId("anim_done/"+std::to_string(level)+"/"+s.name);}
}
// A looping clip with no state, radius, life or turn-to-face to wait on is scenery: it is always playing. It runs off
// the game's clock (delay is its head start), so every resident map shows it and crossing a seam changes nothing.
static bool sceneryAnim(const AnimSpawn& at,const AnimClip& clip){return clip.loop&&at.state.empty()&&at.radius<=0&&at.life<=0&&!at.face;}
// An ANIM_SPAWN's height, as a fixture's is read: from the ground where the land is shaped (its flat is not at 0,
// so anything animated outdoors sat a hand's depth under the road), from the map's own zero indoors.
static float animHeight(const World& world,const AnimSpawn& at){
 return world.outdoors()&&world.hasTerrain()?world.floorHeight(at.pos.x,at.pos.y)+at.z:at.z;}
// Somebody the map calls by name plays it himself: he is moved, not copied, so what he has lost by then is lost in it too.
int Game::animActor(const std::string& by)const{
 for(size_t i=0;i<m_enemies.size();++i){const auto& e=m_enemies[i];if(e.alive&&e.traits&&(e.traits->display==by||e.traits->name==by))return int(i);}
 return -1;}
AnimPose Game::animBody(const AnimRun& run,const AnimSpawn& at,const AnimClip& clip,Vec2& pos,float& z,float& yaw)const{
 const AnimPose now=sampleAnim(clip,run.age);const Vec2 forward{std::cos(run.yaw),std::sin(run.yaw)},right{-std::sin(run.yaw),std::cos(run.yaw)};
 pos=at.pos+right*now.offset[0]+forward*now.offset[1];z=animHeight(m_world,at)+now.offset[2];yaw=run.yaw+now.yaw;
 // He was standing somewhere already. Get him there in two steps, not one frame.
 if(!at.by.empty()&&run.age<run.blend){const float t=run.age/run.blend,u=t*t*(3-2*t);pos=run.from+(pos-run.from)*u;z=run.fromZ+(z-run.fromZ)*u;yaw=run.fromYaw+std::remainder(yaw-run.fromYaw,kTwoPi)*u;}
 return now;}
void Game::updateAnimations(float dt){
 const auto& places=m_world.animSpawns();
 // A load or a new game winds the clock back: every run starts over (what played once is remembered in its state).
 if(m_elapsed+.001f<m_animClock){m_animRuns.clear();m_animMoves.clear();m_creatureSeenLevel=m_skinbotSeenLevel=-1;}
 m_animClock=m_elapsed;
 updateCreatureMoves(dt);
 for(size_t i=0;i<places.size();++i){
  const auto& at=places[i];
  auto found=std::find_if(m_animRuns.begin(),m_animRuns.end(),[&](const AnimRun& r){return r.level==m_level&&r.spawn==int(i);});
  if(found==m_animRuns.end()){m_animRuns.push_back({m_level,int(i)});found=m_animRuns.end()-1;}
  AnimRun& run=*found;
  const AnimClip* clip=findAnim(m_world.animClips(),at.clip);if(!clip)continue;
  if(sceneryAnim(at,*clip)){ // only its sounds and states happen here, and only in the player's map
   const float age=m_elapsed+at.delay;if(run.phase!=AnimRun::Playing){run.phase=AnimRun::Playing;run.yaw=at.yaw;run.heard=std::fmod(age,std::max(.01f,clip->seconds));}
   run.age=age;const AnimPose now=sampleAnim(*clip,age);const Vec2 forward{std::cos(run.yaw),std::sin(run.yaw)},right{-std::sin(run.yaw),std::cos(run.yaw)};
   stepAnimKeys(*clip,at.pos+right*now.offset[0]+forward*now.offset[1],animHeight(m_world,at),run.yaw,age,run.heard,dt);continue;}
  const int who=at.by.empty()?-1:animActor(at.by);
  const bool ready=at.by.empty()||(who>=0&&!m_enemies[size_t(who)].sleeping()&&m_enemies[size_t(who)].arrive<=0);
  const bool stated=!at.state.empty(),open=!stated||state(stateId(at.state))==at.value;
  const bool near=at.radius<=0||[&]{for(const auto& p:players())if(p.alive()&&length(p.body->pos-at.pos)<=at.radius&&std::fabs(p.body->z-at.z)<3.f)return true;return false;}();
  if(run.phase==AnimRun::Waiting){
   // It starts on the conditions turning true: one that repeats has to see them false first.
   const bool met=open&&near&&ready;
   if(!met){run.armed=true;run.age=0;continue;}
   // On his mark, please (SEND puts him there). Six seconds, because the likeliest thing in his way is you.
   if(who>=0){const float off=length(m_enemies[size_t(who)].pos-at.pos);run.blend=std::max(.45f,off/6);if(off>1.2f){run.age+=dt;if(run.age<6||off>9)continue;}}
   if(!run.armed||(at.once&&state(doneState(m_level,at))))continue;
   run.phase=AnimRun::Counting;run.age=0;run.armed=false;
   if(at.once)setState(doneState(m_level,at),1);
  }
  if(run.phase==AnimRun::Counting){
   if(run.age<at.delay){run.age+=dt;continue;}
   run.phase=AnimRun::Playing;run.age=0;run.heard=-1;
   const Vec2 to=nearestPlayer(at.pos,at.z).body->pos-at.pos;run.yaw=at.face&&lengthSq(to)>.0001f?std::atan2(to.y,to.x):at.yaw;
   if(who>=0){const auto& e=m_enemies[size_t(who)];run.from=e.pos;run.fromZ=e.z;run.fromYaw=e.heading;}
  }
  else if(at.held&&!open){run.phase=AnimRun::Waiting;run.age=0;run.armed=true;continue;}
  else run.age+=dt;
  const float span=std::max(.01f,clip->seconds),life=at.life>0?at.life:(clip->loop?0.f:span);
  Vec2 body;float z=0,yaw=0;animBody(run,at,*clip,body,z,yaw);
  if(who>=0&&!m_netCreaturesRemote){auto& e=m_enemies[size_t(who)];   // (a guest's copy goes where the host says)
   e.pos={std::clamp(body.x,.3f,float(World::Width)-.3f),std::clamp(body.y,.3f,float(World::Height)-.3f)};e.z=std::max(z,animHeight(m_world,at));e.heading=yaw;
   e.home=e.waypoint=e.anchor=e.pos;e.homeZ=e.anchorZ=e.z;e.staged=.2f;e.moving=false;e.windup=e.strike=0;}
  stepAnimKeys(*clip,body,animHeight(m_world,at),run.yaw,run.age,run.heard,dt);
  if(life>0&&run.age>=life){run.phase=AnimRun::Waiting;run.age=0;run.armed=false;}
 }
}
// What happens as the clock passes a key, once a pass of the clip (sounds, states, jolts), and the pull on the view
// toward the body while the clip asks for it. `at` is where the body is.
void Game::stepAnimKeys(const AnimClip& clip,Vec2 at,float z,float yaw,float age,float& heard,float dt){
 (void)yaw;
 const float span=std::max(.01f,clip.seconds),t=clip.loop?std::fmod(age,span):std::min(age,span);
 if(t<heard)heard=-1;
 std::vector<std::pair<std::string,int>> sets;
 for(const auto& k:clip.keys){if(!(k.time>heard&&k.time<=t))continue;
  if(k.channel==AnimChannel::Sound){const int id=int(k.v[0]+.5f);if(id<0||id>=int(Sound::Count))continue;
   SoundEvent e{Sound(id),at,k.v[1]>0?k.v[1]:.8f,1.f,true,24.f,z+1.2f};e.aiRadius=-1;m_sounds.push_back(e);}
  else if(k.channel==AnimChannel::State)sets.push_back({k.text,int(k.v[0])});
  else if(k.channel==AnimChannel::Shake){m_verticalSpringVelocity-=k.v[0];m_damageFlash=std::max(m_damageFlash,std::min(1.f,k.v[0]*.2f));}}
 heard=t;
 // Never in VR: turning a head for its wearer is sickening.
 const float pull=sampleAnim(clip,age).view;
 if(pull>0&&!m_vrInputActive){const Vec2 to=at-m_player.pos;
  if(lengthSq(to)>.01f)m_player.angle+=std::remainder(std::atan2(to.y,to.x)-m_player.angle,6.2831853f)*std::min(1.f,dt*12.f*pull);}
 for(const auto& [name,value]:sets)setState(stateId(name),value);
}
void Game::startMove(int target,const std::string& kindWho,const std::string& name,int moment){
 for(const auto& m:m_world.creatureMoves()){
  if(m.moment!=moment||(m.who!=kindWho&&(name.empty()||m.who!=name)))continue;
  if(!m.state.empty()&&state(stateId(m.state))!=m.value)continue;
  if(!findAnim(m_world.animClips(),m.clip))continue;
  std::erase_if(m_animMoves,[&](const AnimMoveRun& r){return r.level==m_level&&r.target==target;});
  m_animMoves.push_back({m_level,target,m.clip});return;
 }
}
void Game::updateCreatureMoves(float dt){
 if(m_world.creatureMoves().empty()){m_animMoves.clear();m_creatureSeenLevel=m_skinbotSeenLevel=-1;return;}
 // The moves in play: their clocks and keys, where their creature is now.
 for(size_t i=0;i<m_animMoves.size();){
  auto& run=m_animMoves[i];const AnimClip* clip=run.level==m_level?findAnim(m_world.animClips(),run.clip):nullptr;
  Vec2 at{};float z=0,yaw=0;bool there=false;
  if(clip&&run.target<0){if(const auto* w=skinbotWalker()){at={w->x,w->y};z=w->z;yaw=kPi*.5f-w->yaw;there=true;}}
  else if(clip&&size_t(run.target)<m_enemies.size()){const auto& e=m_enemies[size_t(run.target)];at=e.pos;z=e.z;yaw=e.heading;there=true;}
  if(there){run.age+=dt;stepAnimKeys(*clip,at,z,yaw,run.age,run.heard,dt);}
  if(!there||run.age>=std::max(.01f,clip->seconds))m_animMoves.erase(m_animMoves.begin()+std::ptrdiff_t(i));else ++i;
 }
 // Creatures reaching their moments.
 const bool fresh=m_creatureSeenLevel!=m_level;if(fresh){m_creatureSeen.clear();m_creatureSeenLevel=m_level;}
 m_creatureSeen.resize(m_enemies.size());
 for(size_t i=0;i<m_enemies.size();++i){const auto& e=m_enemies[i];auto& was=m_creatureSeen[i];
  CreatureSeen now;now.alive=e.alive;now.awake=!e.wakeState||state(e.wakeState)!=0;now.noticed=e.awareness>0;now.winding=e.windup>0;now.striking=e.strike>0;now.hurt=e.painFlash>0;
  if(!fresh){
   const std::string kind="kind:"+std::to_string(int(e.kind)),name=e.traits?e.traits->name:std::string();
   auto reached=[&](const char* moment){startMove(int(i),kind,name,animMoment(moment));};
   if(was.alive&&!now.alive)reached("death");
   else if(now.alive){if(now.awake&&!was.awake)reached("wake");if(now.noticed&&!was.noticed)reached("notice");if(now.winding&&!was.winding)reached("windup");
    if(now.striking&&!was.striking)reached("strike");if(now.hurt&&!was.hurt)reached("hurt");}
  }
  was=now;
 }
 // The skinbot, by what its mind has turned to.
 const auto found=m_skinbots.find(m_level);if(found==m_skinbots.end()){m_skinbotSeenLevel=-1;return;}
 using Mode=SkinbotState::Mode;const int mode=int(found->second.mode);
 // Met for the first time, it is taken to have been on its beat: what it is already doing is a moment too.
 if(m_skinbotSeenLevel!=m_level){m_skinbotSeenLevel=m_level;m_skinbotSeenMode=int(Mode::Patrol);}
 if(mode!=m_skinbotSeenMode){m_skinbotSeenMode=mode;
  const char* moment=mode==int(Mode::Watch)?"notice":mode==int(Mode::WindUp)?"windup":mode==int(Mode::Lunge)?"strike":mode==int(Mode::Hook)?"hold":nullptr;
  if(moment)startMove(-1,"skinbot",{},animMoment(moment));}
}
bool Game::animStandsIn(int level,int target)const{
 if(level==m_level&&target>=0)for(const auto& run:m_animRuns)if(run.level==level&&run.phase==AnimRun::Playing&&size_t(run.spawn)<m_world.animSpawns().size()){
  const auto& by=m_world.animSpawns()[size_t(run.spawn)].by;if(!by.empty()&&animActor(by)==target)return true;}
 for(const auto& r:m_animMoves)if(r.level==level&&r.target==target)if(const AnimClip* c=findAnim(m_world.animClips(),r.clip))return c->rig!=AnimRig::None;
 return false;
}
std::vector<AnimPuppet> Game::animPuppets(int level)const{
 std::vector<AnimPuppet> out;
 auto add=[&](const AnimClip& clip,float t,Vec2 at,float z,float yaw,float scale){
  AnimPuppet p;p.rig=clip.rig;p.index=clip.index;p.pose=sampleAnim(clip,t);
  const Vec2 forward{std::cos(yaw),std::sin(yaw)},right{-std::sin(yaw),std::cos(yaw)};
  p.pos=at+right*p.pose.offset[0]+forward*p.pose.offset[1];p.z=z+p.pose.offset[2];p.base=z;p.yaw=yaw+p.pose.yaw;p.scale=scale;out.push_back(p);};
 if(level<0||level>=chunkCount()||(level!=m_level&&!chunkResident(level)))return out;
 const World& world=level==m_level?m_world:m_chunks[level].world;
 for(const auto& at:world.animSpawns())if(const AnimClip* clip=findAnim(world.animClips(),at.clip))
  if(sceneryAnim(at,*clip))add(*clip,m_elapsed+at.delay,at.pos,animHeight(world,at),at.yaw,at.scale),out.back().look=at.look;
 if(level!=m_level)return out;
 for(const auto& run:m_animRuns){
  if(run.level!=level||run.phase!=AnimRun::Playing||size_t(run.spawn)>=m_world.animSpawns().size())continue;
  const auto& at=m_world.animSpawns()[size_t(run.spawn)];
  if(!at.by.empty()){const int who=animActor(at.by);const AnimClip* clip=findAnim(m_world.animClips(),at.clip);if(who<0||!clip||clip->rig!=AnimRig::Creature)continue;
   const auto& e=m_enemies[size_t(who)];AnimPuppet p;p.rig=clip->rig;p.index=int(e.kind);p.pose=animBody(run,at,*clip,p.pos,p.z,p.yaw);p.base=p.z;p.scale=at.scale*e.scale;p.look=e.traits;out.push_back(p);continue;}
  if(const AnimClip* clip=findAnim(m_world.animClips(),at.clip))if(!sceneryAnim(at,*clip))add(*clip,run.age,at.pos,animHeight(m_world,at),run.yaw,at.scale),out.back().look=at.look;
 }
 for(const auto& run:m_animMoves){
  if(run.level!=level)continue;const AnimClip* clip=findAnim(m_world.animClips(),run.clip);if(!clip)continue;
  if(run.target<0){if(const auto* w=skinbotWalker())add(*clip,run.age,{w->x,w->y},w->z,kPi*.5f-w->yaw,1.f);}
  else if(size_t(run.target)<m_enemies.size()){const auto& e=m_enemies[size_t(run.target)];add(*clip,run.age,e.pos,e.z,e.heading,e.scale);}
 }
 if(m_animPreview.level==level)if(const AnimClip* clip=findAnim(m_world.animClips(),m_animPreview.clip))
  add(*clip,m_animPreview.time,m_animPreview.pos,m_animPreview.z,m_animPreview.yaw,1.f);
 return out;
}
}
