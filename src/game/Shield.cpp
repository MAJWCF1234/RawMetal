// The riot guard. No gun, a plate the size of a door, and one idea.
//
// He walks at you, then he runs at you, then he hits you with the plate. The shove takes most of a second to wind up and he can
// hardly turn in the middle of it, which is the whole fight: be somewhere else, and there is a man with his side to you.
// The plate is a fact worked out from where he is looking (shieldStops), not a thing in the world with a hull. We tried hulls.
//
// It is all numbers on the man (shield_up, shove_ms, shield_open), so it saves, and a guest gets the same three.
#include "Game.h"
#include "ai/guard/Config.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace retro {
namespace {
constexpr float Reach=1.8f,Start=1.5f,Hurts=22,HurtsTheRest=40,Throws=7.5f;
constexpr float PlateTakes=70;      // in one go, near enough. Then his arm gives, not the plate
constexpr int Forgets=2500,RestMs=800,WindsUp=250,Recovered=1500;
constexpr int OpenMs=2400;
Vec2 ahead(float yaw){return {std::sin(yaw),std::cos(yaw)};}
}
bool Game::shieldStops(size_t actor,Point3 at,Point3 direction)const{
 if(actor>=m_friendlyActors.size())return false;const auto& npc=m_friendlyActors[actor];const auto& track=npc.track();if(!guardRiot(track)||npc.pose.clip==4||npcIncapacitated(actor))return false;
 auto get=[&](const char* f){return state(friendlyKey(actor,f));};
 if(get("shield_up")<500||get("shield_open"))return false;
 // Wound up, he has it back past his hip. After, he is standing behind where it went.
 if(const int shove=get("shove_ms");shove>WindsUp&&shove<Recovered&&std::abs(shove-ShoveLandsMs)>140)return false;
 const Vec2 way=normalized(Vec2{direction.x,direction.y});if(dot(way,ahead(npc.pose.yaw))>-.4f)return false;
 // He looks over the top of it. So can you.
 const float up=(at.z-npc.pose.z)/std::max(.5f,friendlyHullHeight(actor,track));return up>.42f&&up<.88f;}
void Game::strikeShield(size_t actor,Point3 at,Point3 direction,float amount,AiTargetRef by){
 const auto& npc=m_friendlyActors.at(actor);const auto o=chunkOffset(npc.level)-chunkOffset(m_level);
 sparkBurst(npc.level,at-Point3{o.x,o.y,0},direction*(-1.f),.8f,7);
 const Vec2 here{at.x,at.y};if(std::none_of(m_sounds.begin(),m_sounds.end(),[&](const SoundEvent& e){return e.sound==Sound::OneMetalBang&&length(e.position-here)<1;}))m_sounds.push_back({Sound::OneMetalBang,here,.75f,1.5f+.1f*float(state(friendlyKey(actor,"shield_hurt"))%4),true,16,at.z});
 if(m_netPropsRemote)return;
 auto get=[&](const char* f){return state(friendlyKey(actor,f));};auto put=[&](const char* f,int v){setState(friendlyKey(actor,f),v);};
 stanceStruck(actor,by);   // hitting his shield is hitting him, as far as he is concerned
 const int hurt=std::min(1000,get("shield_hurt")+int(std::ceil(std::max(0.f,amount))));put("shield_hurt",hurt);put("shield_calm",Forgets);
 if(float(hurt)<PlateTakes)return;
 put("shield_hurt",0);put("shield_calm",0);put("shield_open",OpenMs);put("shove_ms",0);put("shield_run",0);npcVoice(actor,NpcVoiceCue::Hurt);
 const Vec2 way=normalized(Vec2{direction.x,direction.y});upset(actor,at,way*1.7f,0);}
// Thrown back. The one on this machine is moved; somebody else's is told (MatchCoop.cpp).
void Game::pushPlayer(const PlayerView& p,Vec2 velocity){
 if(!p.local){m_netPushes.push_back({p.id,velocity});return;}
 if(!std::isfinite(velocity.x)||!std::isfinite(velocity.y))return;const float l=length(velocity);if(l>12)velocity=velocity*(12/l);
 m_velocity=velocity;m_verticalSpringVelocity-=.9f;}
void Game::shoveLands(size_t i){
 const auto& npc=m_friendlyActors[i];const int level=npc.level;const float yaw=npc.pose.yaw,feet=npc.pose.z;const Vec2 at=npc.pose.position,way=ahead(yaw),o=chunkOffset(level)-chunkOffset(m_level);const World& w=friendlyWorld(level);
 auto reached=[&](Vec2 q,float z,float spare){const Vec2 d=q-at;const float far=length(d);return far<Reach+spare&&std::fabs(z-feet)<1.1f&&(far<.3f||dot(d*(1/far),way)>.5f)&&w.rayClear(at,feet+1.f,q,feet+1.f);};
 auto out=[&](Vec2 q){return normalized(way+normalized(q-at)*.6f);};bool any=false;
 if(guardHostileToPlayer(i))for(const auto& p:players())if(p.alive()&&reached(p.body->pos-o,p.body->z,0)){any=true;if(hurtPlayer(p,Hurts,at+o,true))pushPlayer(p,out(p.body->pos-o)*Throws);}
 if(const auto t=guardTarget(i);t.valid()&&t.kind!=ShotKind::Player&&reached(t.position,t.feet,.3f)){any=true;damageGuardTarget(i,HurtsTheRest);
  if(t.kind==ShotKind::Npc&&t.index>=0)upset(size_t(t.index),{t.position.x+o.x,t.position.y+o.y,t.feet+1.1f},out(t.position)*2.3f,.4f);}
 // And whatever was standing about between you.
 auto& props=level==m_level?m_clutter:m_chunks[size_t(level)].clutter;
 for(size_t k=0,n=props.size();k<n&&k<props.size();++k){const auto& c=props[k];if(c.broken||c.pinned||!reached(c.pos,c.z,0))continue;any=true;const Vec2 go=out(c.pos)*(std::min(c.mass(),30.f)*4);knockClutter(level,k,{c.pos.x,c.pos.y,c.z+c.height()*.5f},{go.x,go.y,std::min(c.mass(),30.f)*.8f});}
 if(any)m_sounds.push_back({Sound::OneMetalBang,at+o+way*.8f,1,.8f,true,17,feet+1.1f});}
void Game::updateRiotGuard(size_t i,int ms){
 auto get=[&](const char* f){return state(friendlyKey(i,f));};auto put=[&](const char* f,int v){setState(friendlyKey(i,f),v);};
 const auto& npc=m_friendlyActors[i];const auto mode=guardState(i);
 if(const int calm=get("shield_calm")){put("shield_calm",std::max(0,calm-ms));if(calm<=ms)put("shield_hurt",0);}
 if(const int hold=get("guard_hold_ms"))put("guard_hold_ms",std::max(0,hold-ms));
 put("shield_rest",std::max(0,get("shield_rest")-ms));
 const int up=get("shield_up");
 if(const int open=get("shield_open")){put("shield_open",std::max(0,open-ms));put("shield_up",std::max(0,up-ms*5));put("shove_ms",0);put("shield_rest",RestMs/2);return;}
 const bool wants=mode==GuardState::Alert||(mode==GuardState::Investigate&&get("guard_confirmed"))||get("shove_ms")>0;
 put("shield_up",std::clamp(up+(wants?ms*4:-ms*2),0,1000));
 if(const int was=get("shove_ms")){const int now=was+ms;
  if(was<ShoveLandsMs-150&&now>=ShoveLandsMs-150){const auto o=chunkOffset(npc.level)-chunkOffset(m_level);m_sounds.push_back({Sound::PunchSwing,npc.pose.position+o,.9f,.7f,true,17,npc.pose.z+1.2f});}
  if(was<ShoveLandsMs&&now>=ShoveLandsMs)shoveLands(i);
  put("shove_ms",now>=ShoveMs?0:now);if(now>=ShoveMs)put("shield_rest",RestMs);return;}
 if(up<1000||mode!=GuardState::Alert||get("shield_rest")||get("guard_hold_ms")||get("guard_danger_ms")||!get("guard_seen"))return;
 const auto t=guardTarget(i);if(!t.valid()||std::fabs(t.feet-npc.pose.z)>1)return;
 const Vec2 d=t.position-npc.pose.position;const float far=length(d);if(far>Start||(far>.1f&&dot(d*(1/far),ahead(npc.pose.yaw))<.8f))return;
 put("shove_ms",1);put("shield_run",0);}
// Where he goes. Straight there. The rest of them have a whole chapter on this.
void Game::riotIntent(size_t i,ActorPose& pose,int ms,Vec2 remembered,float floor,Vec2& goal,float& goalZ,bool& wantsMove){
 auto get=[&](const char* f){return state(friendlyKey(i,f));};auto put=[&](const char* f,int v){setState(friendlyKey(i,f),v);};
 const Vec2 to=remembered-pose.position;const float far=length(to);const int shove=get("shove_ms");
 const float most=4*float(ms)*.001f;if(far>.05f)pose.yaw+=std::clamp(std::remainder(std::atan2(to.x,to.y)-pose.yaw,2*kPi),-most,most);
 goal=remembered;goalZ=floor;wantsMove=!shove&&!get("shield_open")&&!get("shield_rest")&&(far>(guardState(i)==GuardState::Alert?1.2f:.35f)||std::fabs(floor-pose.z)>.3f);
 if(!wantsMove){goal=pose.position;goalZ=pose.z;}
 const bool running=get("shield_run")!=0;put("shield_run",wantsMove&&get("guard_seen")&&get("shield_up")>=1000&&far>1.4f&&far<(running?10.f:7.f)?1:0);}
// Four different people in the guard code would like to turn him round. They can all have their say, and then this has the last of it:
// once the plate is coming he goes where it goes.
float Game::riotTurn(size_t i,float was,float now,float dt)const{
 const int shove=state(friendlyKey(i,"shove_ms"));const float most=(shove>=ShoveLandsMs-200?0.f:shove?.9f:state(friendlyKey(i,"shield_open"))?1.2f:6.f)*dt;
 return was+std::clamp(std::remainder(now-was,2*kPi),-most,most);}
void Game::validateGuardShield(size_t actor)const{
 struct Bound {const char* name;int high;};
 static constexpr Bound bounds[]={{"shield_up",1000},{"shove_ms",ShoveMs},{"shield_open",OpenMs},{"shield_hurt",1000},{"shield_calm",Forgets},{"shield_rest",RestMs},{"shield_run",1}};
 for(const auto& b:bounds)if(const int v=state(friendlyKey(actor,b.name));v<0||v>b.high)throw std::runtime_error(std::string("Invalid saved shield state: ")+b.name);}
}
