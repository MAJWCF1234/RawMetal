#include "../Game.h"
#include <algorithm>
#include <cmath>

// What guards and creatures do about a DECISION (world/Decisions.cpp picks, MatchBots.cpp has the computer players). Both
// only bother while nothing is wrong. Somebody being shot at has no business admiring the choices.
namespace retro {
bool Game::guardPonders(size_t actor,int level,ActorPose& pose,int ms,Vec2& goal,float& goalZ,bool& wantsMove){
 const World& w=friendlyWorld(level);const auto get=[&](const char* f){return state(friendlyKey(actor,f));};const auto put=[&](const char* f,int v){setState(friendlyKey(actor,f),v);};
 if(w.decisions().empty()&&!get("choice"))return false;
 if(const int rest=get("choice_rest"))put("choice_rest",std::max(0,rest-ms));
 int held=get("choice");
 if(!held){
  if(get("guard_return"))return false;const int at=w.decisionNear(pose.position,pose.z,Decision::Guards);
  if(at<0||(at+1==get("choice_from")&&get("choice_rest")>0))return false;
  const auto& track=m_friendlyActors[actor].track();const std::uint32_t roll=(std::uint32_t(m_elapsed*997.f)+std::uint32_t(actor)*7919u+std::uint32_t(at)*104729u)*2654435761u;
  const int pick=w.decide(at,track.damageState&&track.health>0&&state(track.damageState)*2>track.health,false,float(roll>>16)/65536.f,[&](StateId s){return state(s);});
  put("choice_from",at+1);put("choice_rest",std::max(1000,int(w.decisions()[size_t(at)].again*1000)));if(pick<0)return false;
  const Choice& c=w.choices()[size_t(pick)];if(c.what==Choice::Do::Leave){if(c.sets)setState(c.sets,1);return false;}
  held=pick+1;put("choice",held);put("choice_level",level+1);put("choice_there",0);put("choice_ms",0);
 }
 if(held>int(w.choices().size())||get("choice_level")!=level+1){put("choice",0);return false;}   // followed somebody off the map: forget it
 const Choice& c=w.choices()[size_t(held-1)];const bool stays=c.what==Choice::Do::Look;goal=stays?pose.position:c.position;goalZ=stays?pose.z:c.z;
 const int spent=std::min(3600000,get("choice_ms")+ms);put("choice_ms",spent);
 if(!get("choice_there")){
  if(length(goal-pose.position)>.3f||std::fabs(goalZ-pose.z)>.5f){if(spent>25000){put("choice",0);return false;}wantsMove=true;return true;}
  put("choice_there",1);put("choice_ms",0);if(c.sets)setState(c.sets,1);wantsMove=false;return true;}
 wantsMove=false;goal=pose.position;goalZ=pose.z;const float dt=ms*.001f,want=kPi*.5f-c.yaw+(c.seconds>4?std::sin(spent*.0011f)*.5f:0.f);   // (an actor faces (sin, cos). Everybody else does not.)
 pose.yaw+=std::clamp(std::remainder(want-pose.yaw,2*kPi),-3.f*dt,3.f*dt);
 if(spent>=int(c.seconds*1000)){put("choice",0);put("guard_arrived",0);put("guard_pause",0);}
 return true;
}
void Game::creaturePonders(Enemy& e,float dt){
 const auto& points=m_world.decisions();const auto& things=m_world.choices();if(points.empty()||!e.alive)return;
 if(e.awareness>0){if(e.wentTo!=-1){e.wentTo=-1;e.ponder=2;}return;}   // it has found something better to do
 e.ponder=std::max(0.f,e.ponder-dt);const bool home=length(e.home-e.pos)<.5f;
 if(e.wentTo>=0){   // on its way
  if(e.wentTo>=int(things.size()))e.wentTo=-1;
  else if(home){const auto& c=things[size_t(e.wentTo)];if(c.sets)setState(c.sets,1);e.ponder=std::max(.3f,c.seconds);e.wentTo=-2-e.wentTo;}
  else if(e.ponder<=0){e.home=e.pos;e.homeZ=e.z;e.wentTo=-1;}   // cannot be got to. It decides that here was the idea all along
  return;}
 if(e.wentTo<=-2){const size_t at=size_t(-2-e.wentTo);if(at<things.size()&&e.ponder>0){e.heading+=std::remainder(things[at].yaw-e.heading,2*kPi)*std::min(1.f,dt*4.f);return;}e.wentTo=-1;}
 if(!home||e.ponder>0)return;
 const int at=m_world.decisionNear(e.pos,e.z,Decision::Creatures);
 // A save knows where it was going and not where from. The flag it is standing on does.
 if(at<0&&e.cameFrom<0)for(const auto& c:things)if(c.of>=0&&(points[size_t(c.of)].who&Decision::Creatures)&&length(c.position-e.pos)<.6f&&std::fabs(c.z-e.z)<1.6f){e.cameFrom=c.of;break;}
 if(at<0){if(e.cameFrom>=0&&e.cameFrom<int(points.size())){e.home=points[size_t(e.cameFrom)].position;e.homeZ=points[size_t(e.cameFrom)].z;clearCreatureSchedule(e);}return;}   // nothing to decide here: back to where there was
 const auto& d=points[size_t(at)];if(at==e.cameFrom&&!e.mulled){e.mulled=true;e.ponder=d.again;return;}
 e.cameFrom=at;e.mulled=false;const std::uint32_t roll=(std::uint32_t(m_elapsed*997.f)+std::uint32_t(e.pos.x*811.f)+std::uint32_t(e.pos.y*4099.f))*2654435761u;
 const int pick=m_world.decide(at,e.hp<e.maxHp*.5f,false,float(roll>>16)/65536.f,[&](StateId s){return state(s);});if(pick<0){e.ponder=std::max(1.f,d.again);return;}
 const auto& c=things[size_t(pick)];if(c.what==Choice::Do::Leave){if(c.sets)setState(c.sets,1);e.ponder=std::max(1.f,d.again);return;}
 if(c.what==Choice::Do::Look){if(c.sets)setState(c.sets,1);e.wentTo=-2-pick;e.ponder=std::max(.3f,c.seconds);return;}
 e.home=c.position;e.homeZ=c.z;e.wentTo=pick;e.ponder=30;clearCreatureSchedule(e);   // (an idle one that has arrived stays arrived until its schedule starts over)
}
}
