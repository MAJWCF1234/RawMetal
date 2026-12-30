// Companions with a job to do: SCRIPT_ACTION SEND puts one on a spot and keeps it there. And companions in pieces: what
// comes off one (CREATURE parts=), what you keep of it (keeps=), and when there is no body left at all (scrapped=).
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace retro {
namespace {
constexpr int Posted=4; // from here up, an orders= value means "where the script put it"; 1 to 3 are the player's
}
// What orders= holds is Posted plus which of this map's SENDs to him it was, so a load can put him back on it. It used to
// say only that he was posted somewhere, and he came back from a save at your heels with nobody on the crank.
void Game::postFollower(Enemy& e,const ScriptAction& action){
 e.ordered=true;e.order=std::uint8_t(SummonOrder::Guard);e.anchor=e.home=action.position;e.anchorZ=e.homeZ=action.z>-900?action.z:e.z;e.orderClock=0;
}
void Game::sendFollower(const ScriptAction& action){
 int which=0;bool found=false;
 for(const auto& event:m_scriptEvents)if(event.level==m_level&&!found)for(const auto& other:event.actions)if(other.type==ScriptAction::Type::Send&&other.text==action.text&&!found){
  if(other.id==action.id&&lengthSq(other.position-action.position)<.0001f)found=true;else ++which;}
 if(!found)which=0;
 for(auto& e:m_enemies){
  if(!e.companion()||!e.alive||e.sleeping()||!e.traits||!e.traits->orders||e.traits->display!=action.text)continue;
  e.moveOut(m_level);setState(e.traits->orders,Posted+which);postFollower(e,action);setState(action.id,0);return;
 }
 // You left him somewhere and something here needs him. He heard. He comes in from wherever nobody is looking.
 for(int level=0;level<chunkCount();++level){if(level==m_level)continue;auto& away=m_chunks[size_t(level)].enemies;
  for(size_t i=0;i<away.size();++i){auto& e=away[i];
   if(!e.companion()||!e.alive||e.sleeping()||!e.traits||!e.traits->orders||e.traits->display!=action.text)continue;
   Vec2 at{};float z=0;if(!wayIn(e,action.position,action.z>-900?action.z:m_player.z,at,z))return;
   e.moveOut(level);Enemy come=e;come.pos=come.home=come.waypoint=at;come.z=come.homeZ=z;come.arrive=0;come.moving=false;come.partsOn=255;
   std::vector<AiTargetRef> moved(away.size());for(size_t k=0;k<moved.size();++k)moved[k]={ShotKind::Enemy,level,int(k<i?k:k-1)};moved[i]={ShotKind::Enemy,m_level,int(m_enemies.size())};
   away.erase(away.begin()+std::ptrdiff_t(i));m_enemies.push_back(come);remapEnemyRefs(level,moved);
   setState(come.traits->orders,Posted+which);postFollower(m_enemies.back(),action);setState(action.id,0);return;}}
}
// The nearest floor he could walk from that none of the players has eyes on. Flooded out from where he is wanted, so there is a way.
bool Game::wayIn(const Enemy& e,Vec2 to,float floor,Vec2& at,float& z)const{
 constexpr int W=World::Width,H=World::Height;std::vector<float> feet(size_t(W*H),-1e9f);std::vector<int> open;
 const auto stand=[&](int x,int y,float from){const float g=groundHeight({x+.5f,y+.5f},from+.6f,e.radius());return std::fabs(g-from)<.5f&&hullFits({x+.5f,y+.5f},g,e.hull(),e.radius(),false,false)?g:-1e9f;};
 const auto seen=[&](Vec2 p,float feetZ){for(const auto& v:players()){if(!v.alive()||v.level!=m_level)continue;const Vec2 d=p-v.body->pos;
   if(lengthSq(d)<25||m_world.rayClear(v.body->pos,v.body->z+v.body->eye,p,feetZ+1.1f))return true;}return false;};
 const int sx=std::clamp(int(to.x),0,W-1),sy=std::clamp(int(to.y),0,H-1);feet[size_t(sy*W+sx)]=floor;open.push_back(sy*W+sx);int last=-1;
 for(size_t n=0;n<open.size();++n){const int c=open[n],x=c%W,y=c/W;const float h=feet[size_t(c)];
  if(n){last=c;if(!seen({x+.5f,y+.5f},h)){at={x+.5f,y+.5f};z=h;return true;}}
  for(const auto& d:std::array<std::array<int,2>,4>{{{1,0},{-1,0},{0,1},{0,-1}}}){const int nx=x+d[0],ny=y+d[1];if(nx<0||ny<0||nx>=W||ny>=H||feet[size_t(ny*W+nx)]>-1e8f)continue;
   const float g=stand(nx,ny,h);if(g>-1e8f){feet[size_t(ny*W+nx)]=g;open.push_back(ny*W+nx);}}}
 if(last<0)return false;at={last%W+.5f,last/W+.5f};z=feet[size_t(last)];return true;}   // an empty room with one of you in it. The far end, then
void Game::updateSentFollowers(){
 std::map<std::string,int> counted;
 for(const auto& event:m_scriptEvents){if(event.level!=m_level)continue;
  for(const auto& action:event.actions){if(action.type!=ScriptAction::Type::Send)continue;
   bool there=false;const int which=counted[action.text]++;
   for(auto& e:m_enemies){
    if(!e.companion()||!e.alive||e.sleeping()||e.arrive>0||!e.traits||!e.traits->orders||e.traits->display!=action.text)continue;
    if(state(e.traits->orders)!=Posted+which)continue;
    if(e.order!=std::uint8_t(SummonOrder::Guard)||lengthSq(e.anchor-action.position)>.04f)postFollower(e,action);
    there=lengthSq(e.pos-action.position)<.75f*.75f;
    if(there){e.heading=action.amount;e.moving=false;}
   }
   if((state(action.id)!=0)!=there)setState(action.id,there?1:0);
  }}
}
// One piece comes off and lands on this floor. It is the very prop that was carried to him, wherever that happened: he may
// have been put together three rooms away, and an arm that is on the floor in two places is one arm too many.
void Game::dropPart(const Enemy& e,size_t part,int nth){
 const std::string& name=e.traits->parts[part].name;auto spare=[&](const Clutter& c){return c.broken&&c.traits&&c.traits->part==name;};
 Clutter* piece=nullptr;for(auto& c:m_clutter)if(spare(c)){piece=&c;break;}
 for(int level=0;!piece&&level<chunkCount();++level){if(level==m_level)continue;auto& away=m_chunks[size_t(level)].clutter;
  const auto it=std::find_if(away.begin(),away.end(),spare);if(it==away.end())continue;m_clutter.push_back(*it);away.erase(it);piece=&m_clutter.back();}
 if(!piece)return;
 auto& c=*piece;c.broken=false;c.sleeping=false;c.restTime=0;c.projectile=false;c.yaw=float(nth);c.pitch=c.roll=c.spin=c.pitchSpeed=c.rollSpeed=0;c.bodyImpactCooldown=1.5f;   // his own arm used to land on you for 40
 // Something is pulling him the other way: it comes off towards you.
 const Vec2 to=nearestPlayer(e.pos,e.z).body->pos-e.pos;const bool torn=e.staged>0&&lengthSq(to)>.01f;
 const float a=torn?std::atan2(to.y,to.x)+(nth%2?.45f:-.35f):float(nth)*2.1f+.4f,speed=torn?2.7f:1.4f;const Vec2 way{std::cos(a),std::sin(a)};
 c.pos=e.pos+way*(.55f+.12f*float(nth));c.z=e.z+.6f;c.velocity=way*speed;c.vz=torn?2.1f:1.6f;if(torn)c.rollSpeed=5,c.pitchSpeed=3;}
void Game::updateFittedParts(){
 for(auto& e:m_enemies){if(!e.traits||e.traits->parts.empty())continue;const auto& parts=e.traits->parts;
  std::uint8_t on=0;for(size_t i=0;i<parts.size()&&i<8;++i)if(state(parts[i].state))on|=std::uint8_t(1u<<i);
  const std::uint8_t was=e.partsOn==255?on:e.partsOn;e.partsOn=on;int nth=0;
  for(size_t i=0;i<parts.size()&&i<8;++i)if((was&~on)>>i&1&&parts[i].name!=e.traits->keeps)dropPart(e,i,nth++);}
 // Scrapped: the rest of him comes off where he is, and there is no him.
 auto gone=[&](std::vector<Enemy>& list,bool here){for(auto& e:list){if(!e.traits||!e.traits->scrapped||!state(e.traits->scrapped)||e.deathTime>=Enemy::Scrapped)continue;
   int nth=0;if(here&&e.alive)for(size_t i=0;i<e.traits->parts.size()&&i<8;++i)if(e.partsOn>>i&1&&e.traits->parts[i].name!=e.traits->keeps)dropPart(e,i,nth++);
   for(const auto& part:e.traits->parts)if(part.name!=e.traits->keeps)setState(part.state,0);
   e.partsOn=0;if(!e.traits->keeps.empty())setState(stateId("kept_"+e.traits->keeps),1);
   e.alive=false;e.hp=0;e.deathTime=Enemy::Scrapped;e.staged=0;e.moving=false;}};
 gone(m_enemies,true);for(int level=0;level<chunkCount();++level)if(level!=m_level)gone(m_chunks[size_t(level)].enemies,false);
}
void Game::updateKeptParts(){
 // It goes into whatever body takes one, once the rest of that body is there and you are standing at it.
 for(auto& e:m_enemies){
  if(!e.alive||!e.traits||e.traits->keeps.empty())continue;
  {const Player& near=*nearestPlayer(e.pos,e.z).body;if(length(near.pos-e.pos)>=2.1f||std::fabs(e.z-near.z)>=2.6f)continue;}   // whichever of you brought it
  const StateId kept=stateId("kept_"+e.traits->keeps);if(!state(kept))continue;
  bool rest=true;const CreaturePart* mine=nullptr;
  for(const auto& part:e.traits->parts){if(part.name==e.traits->keeps)mine=&part;else rest&=state(part.state)!=0;}
  if(mine&&rest&&!state(mine->state)){setState(mine->state,1);setState(kept,0);soundAt(Sound::OneMetalBang,{e.pos.x,e.pos.y,e.z+1.2f},.55f,1.5f);return;}
 }
}
}
