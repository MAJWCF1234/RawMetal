// How the crew is taking it. An AI with learns= over a zone (AiAgents.cpp) already knows their habits (Habits.cpp); this is
// the other half, read from nothing but how they move and where they look: who is frightened, who is not, and who has
// wandered off. It changes when the next thing happens and who it happens to. It never tells a creature where anybody is.
#include "Game.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr float StrayAt=7,StrayFor=4;      // metres from the nearest friend, and for how long, before it counts
constexpr float RolesEvery=.5f,HangBack=6.5f;
StateId word(const AiAgent& ai,const char* what){return stateId(ai.name+what);}
bool stalkerLike(CreatureKind kind){return creatureTraits(kind).rushSpeed>0;}
}
void Game::updateNerves(float dt){
 bool any=false;for(const auto& ai:m_aiAgents)any|=ai.learns>0;if(!any){m_nerves.clear();return;}
 const Vec2 frame=chunkOffset(m_level);
 // Everybody, wherever they are: a friend two maps away is a friend you are not with.
 struct Body{int id;Vec2 at;float z;};std::vector<Body> all;if(!m_foreignFrame&&!dead())all.push_back({0,m_player.pos+frame,m_player.z});
 for(const auto& r:m_remoteBodies)if(r.body.health>0)all.push_back({r.id,(inPlayerFrame(r.level)?frame:chunkOffset(r.level))+r.body.pos,r.body.z+(inPlayerFrame(r.level)?0.f:100.f)});
 for(const auto& p:players()){auto& n=m_nerves[p.id];if(!p.alive()){n={};continue;}
  const Player& b=*p.body;const Vec2 v=playerVelocity(p);const float speed=length(v),ahead=dot(v,{std::cos(b.angle),std::sin(b.angle)});
  float turn=n.seen?std::fabs(wrapAngle(b.angle-n.angle)):0.f;if(turn>1.6f)turn=0;   // (that was a cutscene, or a teleport)
  const float hurt=n.seen?std::max(0.f,n.health-b.health):0.f;n.angle=b.angle;n.health=b.health;n.seen=true;
  float rise=0;
  if(speed>4.2f)rise+=7;
  if(speed>.8f&&ahead<-.6f*speed)rise+=8;                 // backing away from something
  if(playerHidden(p))rise+=9;
  n.turned=std::max(0.f,n.turned-n.turned*1.3f*dt)+turn;if(n.turned>2.5f){n.turned=.6f;n.fear+=11;}   // looking behind them
  const bool moving=speed>1.5f||(n.moving&&speed>.3f);n.since+=dt;if(moving!=n.moving){if(n.since<1.6f)n.fear+=4;n.since=0;n.moving=moving;}   // stop, listen, go, stop
  if(hurt>0)n.fear+=std::min(28.f,8+hurt*.6f);
  if(rise>0){n.fear+=rise*dt;n.calm-=20*dt;}else{n.fear-=(speed<3.2f?3.2f:1.5f)*dt;n.calm+=2*dt;}
  if(n.fear>45)n.calm-=6*dt;
  n.fear=std::clamp(n.fear,0.f,100.f);n.calm=std::clamp(n.calm,0.f,100.f);
  // Strayed: the nearest friend is a way off, and has been.
  float nearest=1e9f;Vec2 me=b.pos+frame;for(const auto& o:all)if(o.id!=p.id)nearest=std::min(nearest,std::hypot(length(o.at-me),o.z-b.z));
  n.alone=all.size()>1&&nearest>=StrayAt?n.alone+dt:0.f;}
 for(size_t i=0;i<m_aiAgents.size();++i){const AiAgent& ai=m_aiAgents[i];if(ai.learns<=0)continue;float fear=0,calm=100,lone=StrayFor;int who=0;bool someone=false;
  for(const auto& p:players()){if(!p.alive()||p.level!=ai.level)continue;Vec2 at=p.body->pos;if(p.level!=m_level)at=at+chunkOffset(m_level)-chunkOffset(p.level);if(!ai.contains(at.x,at.y,p.body->z))continue;
   const auto& n=m_nerves[p.id];someone=true;fear=std::max(fear,n.fear);calm=std::min(calm,n.calm);if(n.alone>=lone){lone=n.alone;who=p.id+1;}}
  auto& mind=m_aiMinds[i];mind.fear=someone?fear:0.f;mind.calm=someone?calm:0.f;
  if(const int v=int(std::lround(mind.fear));state(word(ai,"_fear"))!=v)setState(word(ai,"_fear"),v);
  if(state(word(ai,"_strayed"))!=who)setState(word(ai,"_strayed"),who);}
 if((m_rolesClock-=dt)<=0){m_rolesClock=RolesEvery;giveRoles();}
}
// How long the quiet lasts, from two thirds of what the map asked for to four thirds. Frightened people are left to stew;
// people strolling about are not.
float Game::beatWait(const AiMind& mind)const{return std::clamp(1.f+(mind.fear-mind.calm)/300.f,2/3.f,4/3.f);}
float Game::strayPull(const Enemy& e,int player)const{
 const auto n=m_nerves.find(player);if(n==m_nerves.end()||n->second.alone<StrayFor)return 0;
 for(const auto& ai:m_aiAgents)if(ai.learns>0&&ai.level==m_level&&ai.contains(e.pos.x,e.pos.y,e.z))return 5;
 return 0;}
// Several of them after one of you: not a queue. One presses, one walks round (goRound), one goes and stands where you
// would leave by, and whoever is left waits where the light is not.
void Game::giveRoles(){
 for(auto& e:m_enemies)e.role=Enemy::Role::None;
 for(const auto& ai:m_aiAgents)if(ai.learns>0&&ai.level==m_level){int most=0;
  for(const auto& p:players()){if(!p.alive()||p.level!=m_level)continue;std::vector<std::pair<float,Enemy*>> pack;
   for(auto& e:m_enemies)if(e.alive&&!e.sleeping()&&!e.companion()&&!stalkerLike(e.kind)&&e.awareness>0&&e.state!=Enemy::State::Idle&&e.target==p.id&&ai.contains(e.pos.x,e.pos.y,e.z))pack.push_back({length(e.pos-e.lastKnown)-(e.pressing?1.5f:0.f),&e});
   if(pack.size()<2)continue;std::sort(pack.begin(),pack.end(),[](const auto& a,const auto& b){return a.first<b.first;});
   for(size_t k=0;k<pack.size();++k){auto& e=*pack[k].second;e.pressing=k==0;e.role=k==0?Enemy::Role::Press:k==1?Enemy::Role::Round:k==2?Enemy::Role::Exit:Enemy::Role::Hang;}
   most=std::max(most,int(pack.size()));}
  if(state(word(ai,"_roles"))!=most)setState(word(ai,"_roles"),most);}
}
// Where a role puts it. False: nothing to change, it hunts as it always has. It works from what it last knew, as the rest do.
bool Game::playRole(Enemy& e,Vec2& goal,float& goalZ,float distance,float dt){
 e.roleClock=std::max(0.f,e.roleClock-dt);
 if((e.role!=Enemy::Role::Exit&&e.role!=Enemy::Role::Hang)||e.painFlash>.3f||distance<3.6f)return false;
 const auto n=m_nerves.find(e.target);const PlayerView* prey=playerById(e.target);
 // You ran. That is what they were waiting for.
 if(e.role==Enemy::Role::Hang&&prey&&length(playerVelocity(*prey))>4.2f&&distance<14)return false;
 if(n!=m_nerves.end()&&n->second.fear>80&&e.role==Enemy::Role::Hang&&distance<9)return false;
 const Vec2 quarry=e.lastKnown;if(std::fabs(e.lastKnownZ-e.z)>.6f)return false;
 auto stands=[&](Vec2 at){return at.x>1&&at.y>1&&at.x<World::Width-1&&at.y<World::Height-1&&std::fabs(m_world.supportBelow(at.x,at.y,e.z+.3f)-e.z)<.3f&&m_world.fits(at.x,at.y,e.z+.03f,e.hull(),false);};
 if(e.roleClock<=0||length(quarry-e.roleFor)>4){e.roleClock=2.5f;e.roleFor=quarry;e.roleSet=false;float best=-1e9f;
  auto offer=[&](Vec2 at,float score){if(score>best&&stands(at)){best=score;e.roleAt=at;e.roleSet=true;}};
  const Enemy* press=nullptr;for(const auto& o:m_enemies)if(o.alive&&o.role==Enemy::Role::Press&&o.target==e.target)press=&o;
  const Vec2 from=press?normalized(quarry-press->pos):normalized(quarry-e.pos);
  if(e.role==Enemy::Role::Exit)for(const auto& d:m_world.doors()){if(!d.broken&&aiDoorLocked(m_world,m_level,d)&&!d.entry&&!d.transfer)continue;
    const Vec2 c=d.centre();const float far=length(c-quarry);if(far<3.5f||far>15)continue;
    const Vec2 in=d.normal()*(d.across(quarry)>=d.y?1.1f:-1.1f);offer(c+in,dot(normalized(c-quarry),from)*4-far*.5f-length(c-e.pos)*.15f);}
  if(!e.roleSet){const Vec2 now=normalized(e.pos-quarry);const float base=std::atan2(now.y,now.x);
   for(int k=-3;k<=3;++k)for(float r:{HangBack,HangBack+1.8f}){const Vec2 at=quarry+Vec2{std::cos(base+k*.38f),std::sin(base+k*.38f)}*r;offer(at,-lightAt(at,e.z+1.f,false)*6-std::abs(k)*.4f-(r-HangBack)*.2f);}}}
 if(!e.roleSet)return false;
 goal=e.roleAt;goalZ=e.z;e.awareness=std::max(e.awareness,1.f);return true;
}
}
