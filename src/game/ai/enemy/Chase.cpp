#include "../../Game.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace retro {
// A CHASE: one way in, one way out, and something in there with you. None of the hunting code runs. It does not hear, it
// does not search and it cannot lose you, because in a duct there is nowhere to be lost. All it does is come on, and all
// the skill is in how fast: quick when you are far enough off to feel safe, and only just slower than you are once you
// can hear its hands. Stop to look back and it has you. That is the whole trick. Don't "fix" it with pathfinding.
namespace {
constexpr float Reach=1.12f,Grab=.95f,Contact=.4f,Rest=.45f;   // metres its arm gets ahead of it; seconds of a grab, when the hand closes, and before the next
constexpr float Snag=.55f;                                     // seconds a wound stops it for, the first time
}
// "1 CONTACTS REMAIN", in an empty duct, before anything has happened. Thanks. A map with a CHASE in it does not keep score.
// Nor does one where the only thing alive is the robot who is helping you. "PURGED 00 / 01", it said, about him.
bool Game::countsContacts()const{return m_world.chases().empty()&&contactsMet()>0;}
int Game::contactsMet()const{int n=0;for(const auto& e:m_enemies)n+=!e.companion()&&e.deathTime<Enemy::Scrapped;return n;}
int Game::chaseOf(int level,const Enemy& e)const{
 const auto& all=chunkWorld(level).chases();if(all.empty()||!e.traits||e.traits->name.empty())return -1;
 for(size_t i=0;i<all.size();++i)if(all[i].path.size()>1&&all[i].creature==e.traits->name&&state(all[i].state)&&!(all[i].done&&state(all[i].done)))return int(i);
 return -1;}
// Where the last of them is on the line, or -1 when nobody is on it.
float Game::chasedAt(const Chase& c,float from)const{
 float last=-1;
 for(const auto& p:players()){if(!p.alive()||p.level!=m_level)continue;float off=0;const float at=c.nearest({p.body->pos.x,p.body->pos.y,p.body->z+.3f},&off);
  if(off<1.7f&&at>from-.6f&&(last<0||at<last))last=at;}
 return last;}
bool Game::chaseUpdate(Enemy& e,float dt){
 if(!e.alive||e.chase==-2)return false;
 const int which=chaseOf(m_level,e);
 if(which<0){if(e.chase>=0){e.chase=-1;e.moving=false;e.surfaceMode=0;}return false;}
 const Chase& c=m_world.chases()[size_t(which)];const float length=c.length();
 if(e.chase!=which){   // it starts, or a save was loaded halfway down
  float off=0;const float at=c.nearest({e.pos.x,e.pos.y,e.z},&off);e.chase=which;e.along=off<.6f?at:0;e.snag=e.grabbing=e.grabRest=0;e.snags=0;
  e.wakeState=0;e.windup=e.strike=0;e.stalkMode=Enemy::StalkMode::Watch;e.stalkTimer=0;e.verticalVelocity=0;}
 e.hp=std::max(e.hp,e.maxHp*.3f);e.windup=0;e.awareness=6;e.state=Enemy::State::Chase;e.stalkMode=Enemy::StalkMode::Watch;
 // Buckshot in the face stops it. Less each time: it is learning that this does not kill it, and so are you.
 if(e.painFlash>=.999f&&e.snag<=0){e.snag=Snag/(1+.8f*float(e.snags++));e.grabbing=0;}
 e.painFlash=std::max(0.f,e.painFlash-dt*2.4f);e.snag=std::max(0.f,e.snag-dt);e.grabRest=std::max(0.f,e.grabRest-dt);
 const float last=chasedAt(c,e.along),gap=last<0?c.close:last-e.along;float step=0;
 if(e.grabbing>0){
  const float before=1-e.grabbing/Grab;e.grabbing=std::max(0.f,e.grabbing-dt);const float now=1-e.grabbing/Grab;
  if(before<Contact&&now>=Contact)for(const auto& p:players()){if(!p.alive()||p.level!=m_level)continue;float off=0;const float at=c.nearest({p.body->pos.x,p.body->pos.y,p.body->z+.3f},&off);
   if(off<1.2f&&at>e.along-.6f&&at<e.along+Reach+.45f){hurtPlayer(p,c.hurts,e.pos,false,false);if(p.local)m_grabbed=.4f;}}
  if(e.grabbing<=0)e.grabRest=Rest;
 }else if(e.snag<=0){
  if(last>=0&&gap<Reach&&e.grabRest<=0){e.grabbing=Grab;m_sounds.push_back({Sound::SkinbotScrape,e.pos,1.f,.8f,true,14,e.z+.4f});}
  else{
   const float t=std::clamp((gap-c.close)/(c.wide-c.close),0.f,1.f);
   // It goes in heaves, two to a cycle, one for each arm. The average is what the map asked for.
   step=std::min((c.slow+(c.fast-c.slow)*t*t*(3-2*t))*(1+.45f*std::sin(e.gait*2))*dt,std::max(0.f,last<0?1e9f:gap-.5f));}}
 e.strike=e.grabbing/Grab;   // (which goes to the guests by itself)
 const float slap=std::floor(e.gait/kPi);
 e.along=std::min(length,e.along+step);e.gait=e.along/Enemy::CrawlCycle*kTwoPi;e.moving=step>1e-5f;
 const Point3 at=c.at(e.along),way=c.heading(e.along);e.pos={at.x,at.y};e.z=at.z;
 if(std::fabs(way.x)+std::fabs(way.y)>.2f)e.heading=std::atan2(way.y,way.x);
 // Every hand on the metal is a bang you can place. It is how you know how far off it is without looking.
 if(std::floor(e.gait/kPi)!=slap){const unsigned n=unsigned(e.gait/kPi);
  m_sounds.push_back({n&1?Sound::OneMetalBang:Sound::Metal2,e.pos,.62f,.72f+.07f*float(n*7%5),true,16,e.z+.2f});
  if(n%5==0)m_sounds.push_back({Sound::SkinbotScrape,e.pos,.5f,.7f,true,14,e.z+.2f});}
 if(e.along>=length-.01f){
  if(c.done)setState(c.done,1);e.chase=-2;e.moving=false;e.gait=0;e.state=Enemy::State::Search;
  if(c.breaks){e.hp=0;applyEnemyDamage(e,1);}}
 return true;}
void Game::chaseSeen(int level,Enemy& e)const{
 e.chase=e.alive?chaseOf(level,e):-1;if(e.chase<0)return;
 e.along=chunkWorld(level).chases()[size_t(e.chase)].nearest({e.pos.x,e.pos.y,e.z});e.gait=e.along/Enemy::CrawlCycle*kTwoPi;e.moving=true;}
Point3 Game::headLamp(int level,const Enemy& e)const{
 if(e.chase<0||e.chase>=int(chunkWorld(level).chases().size()))return machineLamp(e);
 // Flat on its belly the lamp is out ahead of its shoulders, behind its hands: they are what it throws up the walls.
 const auto& c=chunkWorld(level).chases()[size_t(e.chase)];const float bob=std::sin(e.gait*2);
 const Point3 at=c.at(e.along+.325f*e.scale);return {at.x,at.y,at.z+(.41f+.02f*bob)*e.scale};}
}
