#include "../../Game.h"
#include <algorithm>
#include <cmath>
// What a creature does with the furniture: picks it up and throws it at you, bats it out of its way, and gets behind it.
// The prop stays the physics' the whole time. It is carried by its velocity and let go of with one, so it can be blocked,
// shot out of the hands, dropped on a foot, or miss.
namespace retro {
namespace {
// The heaviest thing each kind gets off the floor, kg. 0 has claws, wings or no interest.
float liftOf(const Enemy& e){float kg=0;switch(e.kind){case CreatureKind::Brute:kg=45;break;case CreatureKind::Warden:kg=60;break;case CreatureKind::Mutant:case CreatureKind::Transformed:kg=26;break;case CreatureKind::Chimera:kg=90;break;case CreatureKind::Miner:kg=35;break;default:break;}return kg*e.scale*e.scale;}
constexpr float Gravity=14,Nearest=3.4f,Furthest=14;
float unit(float seed){const float s=std::sin(seed*127.1f)*43758.5453f;return s-std::floor(s);}
float turn(float a){while(a>kPi)a-=2*kPi;while(a<-kPi)a+=2*kPi;return a;}
}
// Does anything loose stand between these two points? A crate hides a thing from an eye as well as a wall does.
bool Game::propScreens(Vec2 a,float az,Vec2 b,float bz)const{
 for(const auto& c:m_clutter){if(c.model<0||c.broken||c.height()<.7f)continue;const auto e=c.extent();const float lo[3]={c.pos.x-e[0],c.pos.y-e[1],c.z},hi[3]={c.pos.x+e[0],c.pos.y+e[1],c.z+2*e[2]},from[3]={a.x,a.y,az},way[3]={b.x-a.x,b.y-a.y,bz-az};
  float in=0,out=1;bool hit=true;for(int k=0;k<3&&hit;++k){if(std::fabs(way[k])<1e-6f){hit=from[k]>lo[k]&&from[k]<hi[k];continue;}float t0=(lo[k]-from[k])/way[k],t1=(hi[k]-from[k])/way[k];if(t0>t1)std::swap(t0,t1);in=std::max(in,t0);out=std::min(out,t1);hit=in<out;}
  if(hit)return true;}
 return false;
}
// The far side of the big things about it, as places to stand: what a stalker offers itself when it wants to be out of view.
void Game::behindProps(const Enemy& e,Vec2 eye,float within,std::vector<Vec2>& out)const{
 for(const auto& c:m_clutter){if(c.model<0||c.broken||c.height()<.8f*e.hull()*.75f||c.footprint()<.4f||std::fabs(c.z-e.z)>.4f||lengthSq(c.pos-e.pos)>within*within)continue;
  const Vec2 away=normalized(c.pos-eye);out.push_back(c.pos+away*(c.footprint()*.5f+e.radius()+.12f));if(out.size()>=6)return;}
}
// Returns true while its hands are full: the tick is spent. Otherwise it may move `goal` to something worth fetching.
bool Game::creatureThrows(Enemy& e,Vec2 target,float feet,float hull,Vec2 running,bool visible,bool sameLevel,Vec2& goal,float& goalZ,float dt){
 const int taste=e.traits?e.traits->throws:-1;const float most=taste==0?0:std::max(liftOf(e),taste>0?20.f:0.f);
 e.propRest=std::max(0.f,e.propRest-dt);e.propGrace=std::max(0.f,e.propGrace-dt);e.propWish=std::max(0.f,e.propWish-dt);
 auto drop=[&](float rest){e.liftProp=-1;e.liftClock=0;e.windup=0;e.propRest=rest;return false;};
 const auto& traits=creatureTraits(e.kind);const Vec2 to=target-e.pos;const float dist=length(to);
 if(e.liftProp>=0){
  if(size_t(e.liftProp)>=m_clutter.size())return drop(2);auto& c=m_clutter[size_t(e.liftProp)];
  if(c.broken||c.pinned||c.model!=e.liftModel||e.liftProp==m_heldClutter||lengthSq(c.pos-e.pos)>9||(e.painFlash>.7f&&e.liftClock>.1f))return drop(3);   // shot off it, or shot at
  const float all=traits.windup*.8f+.45f,t=std::min(1.f,(e.liftClock+=dt)/all),up=std::min(1.f,t*1.6f);
  e.heading+=turn(std::atan2(to.y,to.x)-e.heading)*std::min(1.f,dt*7);e.moving=false;e.strike=0;e.windup=std::max(.01f,traits.windup*(1-t));   // the raise of its own blow, slower
  const Vec2 dir{std::cos(e.heading),std::sin(e.heading)};const auto box=c.extent();const Vec2 hold=e.pos+dir*(e.radius()+std::max(box[0],box[1])+.1f);const float high=e.z+e.hull()*.62f*up*(2-up);
  c.sleeping=false;c.restTime=0;c.soundOwner=-1;c.blowCap=traits.damage*.9f;
  Vec2 pull=(hold-c.pos)*9.f;if(const float l=length(pull);l>5)pull=pull*(5/l);c.velocity=pull;c.vz=std::clamp((std::max(high,e.z+.05f)-c.z)*9.f,-3.f,5.f)+Gravity*dt;c.pitchSpeed*=.9f;c.rollSpeed*=.9f;c.spin*=.9f;
  if(t<1)return true;
  // Where you will be, not where you are, and never quite.
  const float pace=std::clamp(12*std::sqrt(12/std::max(1.f,c.mass())),7.f,12.5f);float time=dist/pace;Vec2 aim=target+running*(time*.7f);time=std::max(.18f,length(aim-c.pos)/pace);
  const float wide=(unit(m_elapsed+e.home.x*3.1f)-.5f)*.11f;const Vec2 flat=aim-c.pos,off{flat.x-flat.y*wide,flat.y+flat.x*wide};
  c.velocity=off*(1/time);c.vz=std::clamp((feet+hull*.6f-(c.z+c.height()*.5f))/time+.5f*Gravity*time,-6.f,9.f);c.pitchSpeed=3+4*unit(m_elapsed);c.rollSpeed=2;c.impactCooldown=0;
  SoundEvent swing{Sound::PunchSwing,e.pos,.8f,.62f,true,16,e.z+e.hull()*.6f};swing.aiRadius=-1;m_sounds.push_back(swing);
  e.propGrace=.35f;const bool often=taste>1;e.strike=1;e.attackCooldown=std::max(e.attackCooldown,.7f);drop(often?2.f:sameLevel?7+6*unit(m_elapsed+1):3.2f);return true;
 }
 if(most<=0||e.state!=Enemy::State::Chase||e.windup>0||e.strike>0||e.surfaceMode||e.stalkMode==Enemy::StalkMode::Grab||e.stalkMode==Enemy::StalkMode::Rush||e.stalkMode==Enemy::StalkMode::Recover||e.painFlash>.7f)return false;
 // You on top of something, and it at the bottom: that is when it looks round for something to throw.
 // It remembers what it went for: the good crate may be round a corner from you.
 if(visible&&(!sameLevel||e.lostPath))e.propWish=3;const bool stuck=e.propWish>0;
 if((!visible&&!stuck)||(e.propRest>0&&!stuck)||dist>Furthest||(!stuck&&dist<Nearest)||dist<1.2f)return false;
 int pick=-1;float best=1e9f;const float arm=e.radius()+.75f*e.scale;
 for(int i=0;i<int(m_clutter.size());++i){const auto& c=m_clutter[size_t(i)];if(c.model<0||c.broken||c.pinned||i==m_heldClutter||c.mass()<2.5f||c.mass()>most||c.z>e.z+e.hull()*.7f||c.z<e.z-.5f||lengthSq(c.velocity)>1)continue;
  const float d=length(c.pos-e.pos)-c.footprint()*.5f;if(d>(stuck?6.f:arm))continue;
  // Nearer is better, and so is heavier. Not the thing you are standing on, unless it can lift you too.
  if(lengthSq(c.pos-target)<.6f)continue;const float score=d-c.mass()/most*.8f;if(score<best&&m_world.rayClear(e.pos,e.z+.5f,c.pos,c.z+c.height()*.6f)){best=score;pick=i;}}
 if(pick<0){e.propRest=std::max(e.propRest,.6f);return false;}
 const auto& c=m_clutter[size_t(pick)];
 if(length(c.pos-e.pos)-c.footprint()*.5f>arm){goal=c.pos;goalZ=c.z;return false;}
 if(e.propRest>0){goal=e.pos;e.heading+=turn(std::atan2(to.y,to.x)-e.heading)*std::min(1.f,dt*5);return false;}   // hands on the next one, waiting for you to show
 e.liftProp=pick;e.liftModel=c.model;e.liftClock=0;enemySound(e,1,.95f,.86f);return true;
}
// Something heavy in the way of something heavier. Light things its legs see to (Clutter.cpp kick).
void Game::creatureClears(Enemy& e,float dt){
 e.clearRest=std::max(0.f,e.clearRest-dt);if(e.clearRest>0||e.awareness<=0||e.windup>0||e.strike>0||e.liftProp>=0||lengthSq(e.lastKnown-e.pos)<1)return;const float lift=liftOf(e);if(lift<=0)return;
 const Vec2 dir{std::cos(e.heading),std::sin(e.heading)};
 for(size_t i=0;i<m_clutter.size();++i){auto& c=m_clutter[i];if(c.model<0||c.broken||c.pinned||int(i)==m_heldClutter||c.mass()<8||c.mass()>lift*4||c.z>e.z+e.hull()*.8f||c.z+c.height()<e.z+.25f)continue;
  const Vec2 d=c.pos-e.pos;const float away=length(d);if(away>e.radius()+c.footprint()*.5f+.28f||dot(d,dir)<away*.35f||lengthSq(c.velocity)>2.2f)continue;
  // Off to whichever side it already leans, more than along: straight ahead it would only be in the way again.
  Vec2 side{-dir.y,dir.x};if(dot(side,d)<0)side=side*-1.f;const Vec2 way=normalized(dir*.35f+side);const float speed=std::clamp(lift*6/c.mass(),1.2f,5.f);c.blowCap=creatureTraits(e.kind).damage*.6f;
  knockClutter(m_level,i,{c.pos.x-way.x*.1f,c.pos.y-way.y*.1f,c.z+c.height()*.7f},{way.x*speed*c.mass(),way.y*speed*c.mass(),std::min(1.4f,speed*.4f)*c.mass()});
  SoundEvent hit{c.impactSound(),c.pos,.75f,.8f,true,18,c.z+.4f};hit.aiRadius=-1;m_sounds.push_back(hit);e.clearRest=.8f;return;}
}
// A creature's throw: spent once it stops flying. The local player is struck by the prop itself (RigidClutter.cpp); a guest
// is only a place on this machine, so he is struck here.
void Game::updateThrownProps(){
 for(auto& c:m_clutter){if(c.blowCap<=0)continue;const float speed=std::sqrt(lengthSq(c.velocity)+c.vz*c.vz);if(c.sleeping||c.broken||speed<1.2f){c.blowCap=0;continue;}if(speed<3)continue;
  const auto e=c.extent();for(const auto& p:players()){if(p.local||!p.alive())continue;const auto& b=*p.body;
   if(std::fabs(b.pos.x-c.pos.x)>e[0]+.24f||std::fabs(b.pos.y-c.pos.y)>e[1]+.24f||c.z>b.z+b.hullHeight()||c.z+2*e[2]<b.z||dot(c.velocity,b.pos-c.pos)<=0)continue;
   hurtPlayer(p,std::min(c.blowCap,(.5f*c.mass()*speed*speed-2)*.2f),c.pos,false,false);c.velocity=c.velocity*-.15f;c.blowCap=0;break;}}
}
}
