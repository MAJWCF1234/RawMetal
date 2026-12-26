// What a door puts up with: its glass, the boards nailed over it, whatever somebody leaned on the other side, and a
// guard's boot. The leaf's own motion is World::updateDoors, the hand on it is DoorPlay.cpp; this is the violence.
// The host (or single player) decides; a guest is told what is gone (MatchPlay.cpp Doors) and only makes the noise.
#include "Game.h"
#include "../core/FrameProfile.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr float LeanEvery=.35f,LeanStep=.10f;
constexpr float KickEvery=1.3f,KickBlow=35;
constexpr float BodyAcross=.34f;     // somebody lying there
float quarter(float a){return a/(kPi*.5f);}
}
// Every heavy thing that could be in the way of a leaf: where it stands from the hinge, along the shut leaf (x) and the
// way it opens (y), and how far round its middle it reaches.
template<class F> void Game::eachDoorBlocker(int level,const Door& d,F&& fn){
 auto& w=friendlyWorld(level);const Vec2 c=d.centre(),h=d.hinge(),shut=d.leafAxis(0),wide=d.leafAxis(1);const float base=w.floorHeight(c.x,c.y)+d.z;
 auto offer=[&](Vec2 at,float z,float tall,float reach,int kind,int index){
  if(z>base+2.2f||z+tall<base+.06f)return;const Vec2 v=at-h;const Vec2 q{dot(v,shut),dot(v,wide)};const float far=length(q);
  if(far-reach>d.width()||q.y+reach<.10f||q.x+reach<.08f)return;   // out of its swing, or on the side it does not come to
  fn(q,reach,kind,index);};
 auto& list=level==m_level?m_clutter:m_chunks[size_t(level)].clutter;
 for(size_t i=0;i<list.size();++i){const auto& p=list[i];if(p.broken||p.model<0||int(i)==(level==m_level?m_heldClutter:-1)||p.mass()<Door::StopsAt)continue;
  const auto e=p.extent();offer(p.pos,p.z,p.height(),std::max(e[0],e[1])+.08f,0,int(i));}
 auto& dead=level==m_level?m_enemies:m_chunks[size_t(level)].enemies;
 for(size_t i=0;i<dead.size();++i){const auto& e=dead[i];if(e.alive||e.deathTime<1||e.radius()<.25f)continue;offer(e.pos,e.z,.4f,e.radius()+.08f,1,int(i));}
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto& npc=m_friendlyActors[i];if(npc.level!=level||npc.pose.clip!=4||int(i)==m_draggedNpc)continue;offer(npc.pose.position,npc.pose.z,.4f,BodyAcross,2,int(i));}
}
// Before the leaves move: how far each one can go this frame. Everybody works this out, guests too, or a guest's door
// would swing wide on its own and be snatched back by the host twice a second.
void Game::jamDoors(){
 perf::Scope profile(perf::Interaction);
 for(int level=0;level<chunkCount();++level){if(level!=m_level&&!chunkResident(level))continue;auto& w=friendlyWorld(level);
  for(int i=0;i<int(w.doors().size());++i){const Door& d=w.doors()[size_t(i)];if(!d.swinging||d.entry||d.transfer)continue;
   const float target=d.rest>=0?d.rest:d.opening?d.maxOpen:0.f;
   if(d.broken||(d.velocity==0&&std::fabs(target-d.open)<.005f)){w.jamDoor(i,0,1);continue;}
   float lo=0,hi=1;
   eachDoorBlocker(level,d,[&](Vec2 q,float reach,int,int){const float far=std::max(.05f,length(q)),at=quarter(std::atan2(q.y,q.x)),half=quarter(std::asin(std::min(1.f,(reach+Door::SwingFace)/std::max(far,reach+Door::SwingFace))));
    if(at>=d.open)hi=std::min(hi,std::max(d.open,at-half));else lo=std::max(lo,std::min(d.open,at+half));});
   w.jamDoor(i,lo,std::max(hi,std::min(1.f,d.forced)));}}
}
// A shoulder to it: what is behind gives a hand's width. A cupboard against a wall gives nothing, and then the leaf goes
// in past it by as much, because a door that can never open again is a bug report and not a barricade.
bool Game::shoulderDoor(int level,int index,int owner){
 if(level<0||level>=chunkCount()||(level!=m_level&&!chunkResident(level)))return false;auto& w=friendlyWorld(level);if(index<0||size_t(index)>=w.doors().size())return false;
 const Door d=w.doors()[size_t(index)];if(!d.jammed())return false;
 const Vec2 axis=d.leafAxis(d.open),way=normalized(d.leafAxis(std::min(1.f,d.open+.05f))-axis);bool gave=false;
 eachDoorBlocker(level,d,[&](Vec2 q,float reach,int kind,int i){const float far=std::max(.05f,length(q)),at=quarter(std::atan2(q.y,q.x));if(at<d.open||quarter(std::asin(std::min(1.f,reach/std::max(far,reach))))+d.open+.12f<at)return;
  auto fits=[&](Vec2 p,float z,float tall,float r){for(float x:{-r,0.f,r})for(float y:{-r,0.f,r})if(!w.fits(p.x+x,p.y+y,z+.03f,std::max(.05f,tall-.05f),true,true))return false;return true;};
  if(kind==0){auto& p=(level==m_level?m_clutter:m_chunks[size_t(level)].clutter)[size_t(i)];const Vec2 to=p.pos+way*LeanStep;if(!fits(to,p.z,p.height(),reach*.8f))return;
   if(p.hung)return;p.pos=to;p.velocity+=way*.35f;p.sleeping=false;p.restTime=0;gave=true;}
  else if(kind==1){auto& e=(level==m_level?m_enemies:m_chunks[size_t(level)].enemies)[size_t(i)];const Vec2 to=e.pos+way*LeanStep;if(fits(to,e.z,.3f,.12f)){e.pos=to;gave=true;}}
  else{auto& pose=m_friendlyActors[size_t(i)].pose;const Vec2 to=pose.position+way*LeanStep;if(fits(to,pose.z,.3f,.12f)){pose.position=to;gave=true;
    if(const auto& t=m_friendlyActors[size_t(i)].track();t.deadState){setState(actorPositionState(t.deadState,0),int(std::lround(to.x*1000)));setState(actorPositionState(t.deadState,1),int(std::lround(to.y*1000)));}}}});
 w.forceDoor(index,d.open+(gave?.05f:.035f));
 const Vec2 c=d.hinge()+axis*(d.width()*.6f)+chunkOffset(level)-chunkOffset(m_level);const float z=w.floorHeight(d.centre().x,d.centre().y)+d.z+1.2f;
 for(auto [s,gain,pitch,heard]:{std::tuple{Sound::LockerBang,.55f,.62f,10.f},std::tuple{Sound::JunkMetal,.35f,.55f,6.f}}){SoundEvent e{s,c,gain,pitch,true,14.f,z};e.aiRadius=heard;e.owner=owner;m_sounds.push_back(e);}
 return true;}
// E kept down on it, or run at: once every third of a second is as often as anybody can put a shoulder to anything.
void Game::leanOnDoors(const InputState& input,float dt){
 m_leanClock=std::max(0.f,m_leanClock-dt);if(m_leanClock>0||input.vrTracked||draggingBody()||dead())return;
 const Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(int i=0;i<int(m_world.doors().size());++i){const auto& d=m_world.doors()[size_t(i)];if(!d.jammed())continue;
  const Vec2 c=d.centre();if(std::fabs(m_player.z-(m_world.floorHeight(c.x,c.y)+d.z))>.5f)continue;
  const Vec2 axis=d.leafAxis(d.open),h=d.hinge(),near=h+axis*std::clamp(dot(m_player.pos-h,axis),0.f,d.width());if(length(near-m_player.pos)>1.f)continue;
  const Vec2 way=normalized(d.leafAxis(std::min(1.f,d.open+.05f))-axis);
  const bool hand=m_doorHand==i&&input.use&&m_doorHandTime>.28f,run=input.sprint&&input.forward&&dot(forward,way)>.35f&&dot(near-m_player.pos,way)>-.1f;
  if(!hand&&!run)continue;
  m_leanClock=LeanEvery;
  if(m_netPropsRemote){net::NetHand h2;h2.kind=net::NetHand::Kind::Shoulder;h2.level=m_level;h2.actor=i;m_netHands.push_back(h2);m_world.forceDoor(i,d.open+.05f);}
  else shoulderDoor(m_level,i,-1);
  m_verticalSpringVelocity-=.18f;return;}
}
// ----- Glass and boards -----
// A blow at a point on a map (its own metres). 0: it is the leaf's own business. 1: a board took it. 2: that was the pane.
int Game::strikeDoor(int level,Point3 at,Point3 way,float damage,bool blunt){
 if(damage<=0||m_netPropsRemote||level<0||level>=chunkCount()||(level!=m_level&&!chunkResident(level)))return 0;auto& w=friendlyWorld(level);
 for(int i=0;i<int(w.doors().size());++i){const auto& d=w.doors()[size_t(i)];if(!d.swinging||d.broken||(!d.glazed()&&!d.boards))continue;
  const Vec2 mid=d.centre();const float base=w.floorHeight(mid.x,mid.y)+d.z;if(!d.onLeaf(at,base,d.open,.11f))continue;
  if(d.boardAt(at.z-base,blunt?.16f:.01f)>=0){splinterDoor(level,i,damage,way);return 1;}
  if(!d.glassOut&&d.paneAt(at.z-base)){shatterDoor(level,i,way);return 2;}
  return 0;}
 return 0;}
void Game::shatterDoor(int level,int index,Point3 way,int owner){
 auto& w=friendlyWorld(level);const Door d=w.doors().at(size_t(index));if(!d.glazed()||d.glassOut)return;w.doorGlass(index,true);
 const Vec2 axis=d.leafAxis(d.open),normal{-axis.y,axis.x},hinge=d.hinge(),c=hinge+axis*(d.width()*.5f);const float base=w.floorHeight(d.centre().x,d.centre().y)+d.z,mid=base+(Door::GlassFoot+Door::GlassHead)*.5f;
 const float side=way.x*normal.x+way.y*normal.y>=0?1.f:-1.f;const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
 m_breakEvents.push_back({c,mid,{normal.x*side,normal.y*side,.1f},m_elapsed,level,PropMaterial::Glass,.6f,.8f});if(m_breakEvents.size()>24)m_breakEvents.erase(m_breakEvents.begin());
 if(m_netPropsRemote)return;   // the noise and the pieces are the host's, and he sends both
 SoundEvent crash{Sound::GlassShatter,c+shift,.9f,1.08f,true,20,mid};crash.aiRadius=14;crash.owner=owner;m_sounds.push_back(crash);
 int lying=0;for(const auto& p:level==m_level?m_clutter:m_chunks[size_t(level)].clutter)lying+=p.kind==6&&p.shardOf==ShardOf::Glass&&!p.broken;
 const float span=d.width()-Door::GlassStile*2;
 for(int k=0;k<14&&lying+k<60;++k){auto roll=[&](int n){const unsigned v=(unsigned(k*131+n*7919)+unsigned(index)*977u+unsigned(level)*31u)*2654435761u;return float(v>>16&0xffff)/65535.f;};
  Clutter p;p.kind=6;p.shardOf=ShardOf::Glass;p.piece=k&7;p.dims={.07f+.17f*roll(0),.06f+.14f*roll(1),.006f};p.yaw=std::atan2(axis.y,axis.x);p.roll=kPi*.5f+(roll(2)-.5f)*.4f;
  p.pos=hinge+axis*(Door::GlassStile+span*roll(3))+normal*(side*.07f);p.z=base+Door::GlassFoot+(Door::GlassHead-Door::GlassFoot)*roll(4);
  p.velocity=normal*(side*(.5f+1.7f*roll(5)))+axis*((roll(6)-.5f)*1.2f);p.vz=.2f+.6f*roll(7);p.spin=(roll(1)-.5f)*7;p.pitchSpeed=(roll(5)-.5f)*9;p.rollSpeed=(roll(3)-.5f)*7;p.sleeping=false;p.restTime=0;
  m_pendingShards.push_back({level,p});}
}
void Game::splinterDoor(int level,int index,float damage,Point3 way,int owner){
 auto& w=friendlyWorld(level);const Door d=w.doors().at(size_t(index));if(!d.boards||damage<=0)return;
 doorBoardsGone(level,index,w.hitBoards(index,damage),way,owner);}
// So many boards off just now (none: it only took the blow). The guest's half of it too.
void Game::doorBoardsGone(int level,int index,int gone,Point3 way,int owner){
 auto& w=friendlyWorld(level);const Door& d=w.doors().at(size_t(index));const Vec2 c=d.centre(),shift=chunkOffset(level)-chunkOffset(m_level);const float base=w.floorHeight(c.x,c.y)+d.z;
 for(int k=0;k<gone;++k){m_breakEvents.push_back({c,base+Door::boardHeight(d.boards+k),way,m_elapsed,level,PropMaterial::Wood,d.width()*.7f,.16f});if(m_breakEvents.size()>24)m_breakEvents.erase(m_breakEvents.begin());}
 if(m_netPropsRemote)return;
 SoundEvent e{gone?Sound::WoodBreak:Sound::WoodImpact,c+shift,gone?.85f:.6f,gone?.9f:.8f,true,17,base+1.2f};e.aiRadius=gone?13.f:9.f;e.owner=owner;m_sounds.push_back(e);}
void Game::blastDoorPlay(Point3 origin){
 if(m_netPropsRemote)return;
 for(int level=0;level<chunkCount();++level){if(level!=m_level&&!chunkResident(level))continue;const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);auto& w=friendlyWorld(level);const Point3 from{origin.x-shift.x,origin.y-shift.y,origin.z};
  for(int i=0;i<int(w.doors().size());++i){const Door d=w.doors()[size_t(i)];if(!d.swinging||d.broken||(!d.boards&&(!d.glazed()||d.glassOut)))continue;
   const Vec2 mid=d.hinge()+d.leafAxis(d.open)*(d.width()*.5f);const float base=w.floorHeight(d.centre().x,d.centre().y)+d.z;const Point3 way{mid.x-from.x,mid.y-from.y,base+1.5f-from.z};const float away=std::sqrt(way.x*way.x+way.y*way.y+way.z*way.z);
   if(away>5.f)continue;const Vec2 back=normalized(Vec2{from.x-mid.x,from.y-mid.y});if(!w.rayClear({from.x,from.y},from.z,mid+back*.25f,base+1.5f,true,false))continue;
   if(d.boards&&away<3.5f)splinterDoor(level,i,200*(1-away/3.5f),way);
   if(d.glazed()&&!d.glassOut)shatterDoor(level,i,way);}}
}
// ----- A guard who is not going round -----
// He knows somebody is in there, and the door gives (Door::strength): boards first, then the pane, then the leaf. One
// that never gives he leaves alone, as the creatures do.
bool Game::guardWantsIn(size_t actor)const{const auto s=guardState(actor);return s==GuardState::Alert||s==GuardState::Search;}
void Game::guardKicksDoor(World& world,int level,size_t actor,const ActorPose& pose,Vec2 goal,float dt){
 const StateId clock=friendlyKey(actor,"door_kick_ms");const int left=state(clock);if(left>0){setState(clock,std::max(0,left-int(std::lround(dt*1000))));return;}
 if(!guardWantsIn(actor))return;
 for(int i=0;i<int(world.doors().size());++i){const Door& d=world.doors()[size_t(i)];
  if(!d.breakable()||d.broken||d.open>.3f||(!aiDoorLocked(world,level,d)&&!d.boards))continue;
  const float off=d.across(pose.position)-d.y,toward=d.across(goal)-d.y;if(!d.spans(pose.position,-.1f)||std::fabs(off)>1.25f||off*toward>=0)continue;
  const Vec2 c=d.centre();const float base=world.floorHeight(c.x,c.y)+d.z;if(std::fabs(pose.z-base)>.5f)continue;
  const Vec2 at=d.nearestOnLine(pose.position,.2f);const Point3 way{at.x-pose.position.x,at.y-pose.position.y,0};
  setState(clock,int(KickEvery*1000));setState(friendlyKey(actor,"weapon_bash_pose"),220);
  const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);const int owner=int(actor);
  if(d.boards){splinterDoor(level,i,KickBlow,way,owner);return;}
  if(d.glazed()&&!d.glassOut)shatterDoor(level,i,way,owner);
  dentDoor(level,{at.x,at.y,base+.95f},way,650,.24f);const bool broke=world.batterDoor(i,KickBlow,off*d.swing<0);
  SoundEvent bang{Sound::LockerBang,c+shift,.95f,broke?.62f:.78f,true,18,base+1.f};bang.aiRadius=16;bang.owner=owner;m_sounds.push_back(bang);
  if(broke){SoundEvent tear{Sound::OneMetalBang,c+shift,.9f,.86f,true,20,base+1.f};tear.aiRadius=18;tear.owner=owner;m_sounds.push_back(tear);}
  return;}
}
// ----- Kept -----
void Game::registerDoorPlaySave(){
 registerSaveSection({.name="doors.play",.version=1,
  .write=[](Game& g,SaveOut& out){struct Row{int level,door;const Door* d;};std::vector<Row> rows;
   for(int l=0;l<g.chunkCount();++l){const auto& w=l==g.m_level?g.m_world:g.m_chunks[size_t(l)].world;for(int i=0;i<int(w.doors().size());++i){const auto& d=w.doors()[size_t(i)];if(d.glassOut||d.boarded||d.boards)rows.push_back({l,i,&d});}}
   if(rows.empty())return;int n=int(rows.size());out(n);for(const auto& r:rows){int l=r.level,i=r.door,glass=r.d->glassOut,boards=r.d->boards;float hurt=r.d->boardHurt;out(l,i,glass,boards,hurt);}},
  .read=[](Game& g,SaveIn& in,int){int n=0;in(n);if(n<0||n>20000)throw std::runtime_error("invalid door count");
   for(int k=0;k<n;++k){int l=0,i=0,glass=0,boards=0;float hurt=0;in(l,i,glass,boards,hurt);if(l<0||l>=g.chunkCount()||i<0||i>4096||boards<0||boards>Door::BoardsMost||!(hurt>=0&&hurt<1000))throw std::runtime_error("invalid door state");
    for(World* w:{l==g.m_level?&g.m_world:nullptr,&g.m_chunks[size_t(l)].world})if(w&&size_t(i)<w->doors().size()){w->doorGlass(i,glass!=0);w->setBoards(i,boards,hurt);}}},
  .absent=[](Game&){}});
}
namespace {const bool doorPlaySave=[]{Game::registerDoorPlaySave();return true;}();}
}
