// Authored animations in play (world/Animation.h): when each ANIM_SPAWN starts, its clock, its sounds, and the
// bodies the renderer draws this frame. A puppet is only drawn: no mind, no hull, nothing to shoot.
#include "Game.h"
#include <algorithm>
#include <cmath>

namespace retro {
namespace {
StateId doneState(int level,const AnimSpawn& s){return stateId("anim_done/"+std::to_string(level)+"/"+s.name);}
}
void Game::updateAnimations(float dt){
 const auto& places=m_world.animSpawns();
 // A load or a new game winds the clock back: every run starts over (what played once is remembered in its state).
 if(m_elapsed+.001f<m_animClock)m_animRuns.clear();
 m_animClock=m_elapsed;
 for(size_t i=0;i<places.size();++i){
  const auto& at=places[i];
  auto found=std::find_if(m_animRuns.begin(),m_animRuns.end(),[&](const AnimRun& r){return r.level==m_level&&r.spawn==int(i);});
  if(found==m_animRuns.end()){m_animRuns.push_back({m_level,int(i)});found=m_animRuns.end()-1;}
  AnimRun& run=*found;
  const AnimClip* clip=findAnim(m_world.animClips(),at.clip);if(!clip)continue;
  const bool stated=!at.state.empty(),open=!stated||state(stateId(at.state))==at.value;
  const bool near=at.radius<=0||(length(m_player.pos-at.pos)<=at.radius&&std::fabs(m_player.z-at.z)<3.f);
  if(run.phase==AnimRun::Waiting){
   // It starts on the conditions turning true: one that repeats has to see them false first.
   const bool met=open&&near;
   if(!met){run.armed=true;continue;}
   if(!run.armed||(at.once&&state(doneState(m_level,at))))continue;
   run.phase=AnimRun::Counting;run.age=0;run.armed=false;
   if(at.once)setState(doneState(m_level,at),1);
  }
  if(run.phase==AnimRun::Counting){
   if(run.age<at.delay){run.age+=dt;continue;}
   run.phase=AnimRun::Playing;run.age=0;run.heard=-1;
   const Vec2 to=m_player.pos-at.pos;run.yaw=at.face&&lengthSq(to)>.0001f?std::atan2(to.y,to.x):at.yaw;
  }
  else run.age+=dt;
  const float span=std::max(.01f,clip->seconds),life=at.life>0?at.life:(clip->loop?0.f:span);
  // What happens as the clock passes a key, once a pass of the clip: sounds, states set, jolts.
  const float t=clip->loop?std::fmod(run.age,span):std::min(run.age,span);
  if(t<run.heard)run.heard=-1;
  std::vector<std::pair<std::string,int>> sets;
  for(const auto& k:clip->keys){if(!(k.time>run.heard&&k.time<=t))continue;
   if(k.channel==AnimChannel::Sound){const int id=int(k.v[0]+.5f);if(id<0||id>=int(Sound::Count))continue;
    SoundEvent e{Sound(id),at.pos,k.v[1]>0?k.v[1]:.8f,1.f,true,24.f,at.z+1.2f};e.aiRadius=-1;m_sounds.push_back(e);}
   else if(k.channel==AnimChannel::State)sets.push_back({k.text,int(k.v[0])});
   else if(k.channel==AnimChannel::Shake){m_verticalSpringVelocity-=k.v[0];m_damageFlash=std::max(m_damageFlash,std::min(1.f,k.v[0]*.2f));}}
  run.heard=t;
  // The pull on the view, toward the body at its chest. Never in VR: turning a head for its wearer is sickening.
  const AnimPose now=sampleAnim(*clip,run.age);
  if(now.view>0&&!m_vrInputActive){const Vec2 forward{std::cos(run.yaw),std::sin(run.yaw)},right{-std::sin(run.yaw),std::cos(run.yaw)};
   const Vec2 to=at.pos+right*now.offset[0]+forward*now.offset[1]-m_player.pos;
   if(lengthSq(to)>.01f)m_player.angle+=std::remainder(std::atan2(to.y,to.x)-m_player.angle,6.2831853f)*std::min(1.f,dt*12.f*now.view);}
  for(const auto& [name,value]:sets)setState(stateId(name),value);
  if(life>0&&run.age>=life){run.phase=AnimRun::Waiting;run.age=0;run.armed=false;}
 }
}
std::vector<AnimPuppet> Game::animPuppets(int level)const{
 std::vector<AnimPuppet> out;
 auto add=[&](const AnimClip& clip,float t,Vec2 at,float z,float yaw,float scale){
  AnimPuppet p;p.rig=clip.rig;p.index=clip.index;p.pose=sampleAnim(clip,t);
  const Vec2 forward{std::cos(yaw),std::sin(yaw)},right{-std::sin(yaw),std::cos(yaw)};
  p.pos=at+right*p.pose.offset[0]+forward*p.pose.offset[1];p.z=z+p.pose.offset[2];p.base=z;p.yaw=yaw+p.pose.yaw;p.scale=scale;out.push_back(p);};
 if(level!=m_level)return out;
 for(const auto& run:m_animRuns){
  if(run.level!=level||run.phase!=AnimRun::Playing||size_t(run.spawn)>=m_world.animSpawns().size())continue;
  const auto& at=m_world.animSpawns()[size_t(run.spawn)];
  if(const AnimClip* clip=findAnim(m_world.animClips(),at.clip))add(*clip,run.age,at.pos,at.z,run.yaw,at.scale);
 }
 if(m_animPreview.level==level)if(const AnimClip* clip=findAnim(m_world.animClips(),m_animPreview.clip))
  add(*clip,m_animPreview.time,m_animPreview.pos,m_animPreview.z,m_animPreview.yaw,1.f);
 return out;
}
}
