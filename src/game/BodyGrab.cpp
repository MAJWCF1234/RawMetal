// Taking a body by whatever part is aimed at and dragging it (the ragdoll itself is held by the renderer: Carcass::hold).
#include "Game.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr float GrabReach=2.2f;
constexpr std::uint64_t OwnManSlot=0xA000000000000000ull;
}
bool Game::bodyInReach()const{
 auto close=[&](Vec2 at,float z,float reach){return lengthSq(at-m_player.pos)<reach*reach&&std::fabs(z-m_player.z)<1.4f;};
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];
  if(npc.level==m_level&&npc.pose.clip==4&&humanActorVisual(npc.track().visual)&&npcDeath(i).dead&&!npcStowed(i)&&close(npc.pose.position,npc.pose.z,GrabReach))return true;}
 const auto&tracks=m_world.actorTracks();
 for(size_t i=0;i<tracks.size();++i){if(autonomousActor(tracks[i])||!humanActorVisual(tracks[i].visual))continue;const ActorPose pose=m_world.actorPose(i);
  if(pose.clip==4&&close(pose.position,pose.z,GrabReach))return true;}
 for(const auto&e:m_enemies)if(!e.alive&&e.visible()&&close(e.pos,e.z,GrabReach+.6f))return true;
 // One dragged away from where he fell lies where his pose in the book says.
 for(const auto&[key,pose]:m_corpsePoses)if(pose.level==m_level&&pose.shoved&&!pose.sections.empty()){const auto&s=pose.sections.front();
  if(close({s[0],s[1]},s[2]-.2f,GrabReach))return true;}
 return false;
}
void Game::startBodyGrab(int npc){
 const std::uint32_t serial=m_bodyGrab.serial+1;m_bodyGrab={};m_bodyGrab.serial=serial;m_bodyGrab.active=true;m_bodyGrab.level=m_level;m_bodyGrab.npc=npc;
 if(npc>=0&&std::find(m_limpNpcs.begin(),m_limpNpcs.end(),npc)==m_limpNpcs.end())m_limpNpcs.push_back(npc);
 if(m_vrInputActive&&m_vrInteractionHand>=0&&m_vrInteractionHand<2){const int hand=m_vrInteractionHand;m_bodyGrab.hand=hand;m_bodyGrab.along=m_vrHandDirection[hand];
  // A little behind the controller, so a part the hand is already inside is still met.
  m_bodyGrab.from=m_vrHandPosition[hand]-m_bodyGrab.along*.12f;}
 if(m_weaponEquipped&&m_bodyGrab.hand<0)equipWeapon(WeaponId::Fists);
}
void Game::releaseBodyGrab(){
 if(!m_bodyGrab.active)return;
 // One never actually taken (nothing under the aim, or no ragdolls) stays on his clip.
 if(!m_bodyGrab.held&&m_bodyGrab.npc>=0)std::erase(m_limpNpcs,m_bodyGrab.npc);
 m_bodyGrab.active=false;m_bodyGrab.held=false;
}
Point3 Game::bodyGrabTarget()const{
 // In VR he is held where the hand is, wherever the player puts it.
 if(m_bodyGrab.hand>=0)return m_vrHandPosition[m_bodyGrab.hand];
 // Before the eye along the look. No higher than about the chest, so a man is dragged and heaved, not flown about.
 const float pitch=m_player.pitch/140.f,reach=m_bodyGrab.reach;
 Point3 at{m_player.pos.x+std::cos(m_player.angle)*std::cos(pitch)*reach,m_player.pos.y+std::sin(m_player.angle)*std::cos(pitch)*reach,m_player.z+m_player.eye+std::sin(pitch)*reach};
 at.z=std::clamp(at.z,m_player.z+.08f,m_player.z+1.15f);return at;
}
void Game::moveBody(std::uint64_t slot,Point3 centre){
 if((slot&0xF000000000000000ull)!=OwnManSlot)return;const size_t actor=size_t(slot&0x0FFFFFFFFFFFFFFFull);
 if(actor>=m_friendlyActors.size())return;auto&npc=m_friendlyActors[actor];
 if(npc.pose.clip!=4||npc.level<0||npc.level>=chunkCount())return;
 if(centre.x<.25f||centre.y<.25f||centre.x>23.75f||centre.y>23.75f)return;
 const float floor=chunkWorld(npc.level).supportBelow(centre.x,centre.y,centre.z+.2f);if(floor<-50.f)return;
 if(lengthSq(npc.pose.position-Vec2{centre.x,centre.y})<.02f*.02f&&std::fabs(npc.pose.z-floor)<.02f)return;
 npc.pose.position={centre.x,centre.y};npc.pose.z=floor;
 // A dead man lies where the states of his death say; a knocked-out one where his saved pose does.
 const auto&track=npc.track();
 if(track.deadState&&state(track.deadState)){const float at[3]{centre.x,centre.y,floor};for(int axis=0;axis<3;++axis)setState(actorPositionState(track.deadState,axis),int(std::round(at[axis]*1000)));}
 else saveRestrainedPose(actor);
}
void Game::receiveBodyPose(BodyPoseNet pose){
 if(pose.level<0||pose.level>=chunkCount()||pose.sections.empty()||pose.sections.size()>64)return;
 // Not while this player has the same body in their own hand.
 if(m_bodyGrab.active&&m_bodyGrab.held&&m_bodyGrab.creature==pose.creature&&m_bodyGrab.slot==pose.slot)return;
 // A knocked-out man another player has taken hold of is limp here too (this machine took no hold of him itself).
 if(!pose.creature&&(pose.slot&0xF000000000000000ull)==OwnManSlot){const size_t actor=size_t(pose.slot&0x0FFFFFFFFFFFFFFFull);
  if(actor<m_friendlyActors.size()&&!m_netCreaturesRemote)keepDown(actor);
  if(actor<m_friendlyActors.size()&&!npcDeath(actor).dead&&!npcLimp(actor))m_limpNpcs.push_back(int(actor));}
 pose.serial=++m_bodyPoseSerial;if(!pose.creature)moveBody(pose.slot,pose.centre);
 const auto key=std::make_pair(pose.creature,pose.slot);m_bodyPosesIn[key]=std::move(pose);
}
void Game::updateBodyGrab(const InputState& input){
 if(!m_bodyGrab.active)return;
 const auto&r=m_bodyGrabReport;
 if(r.serial==m_bodyGrab.serial){
  if(r.status==GrabHeld){
   if(!m_bodyGrab.held){m_bodyGrab.held=true;m_bodyGrab.level=r.level;m_bodyGrab.creature=r.creature;m_bodyGrab.slot=r.slot;m_bodyGrab.section=r.section;m_bodyGrab.local=r.local;m_bodyGrab.reach=std::clamp(r.reach,.6f,1.6f);
    m_pickupNotice="DRAGGING THE BODY";m_pickupNoticeTime=1.5f;}
   if(!m_bodyGrab.creature)moveBody(m_bodyGrab.slot,r.centre);
  }else if(r.status==GrabNothing){
   // Nothing under the aim: a press at the air beside him. A collar already taken keeps him.
   releaseBodyGrab();return;
  }else if(r.status==GrabSnagged){releaseBodyGrab();if(draggingBody())dropBody();m_pickupNotice="LOST HOLD";m_pickupNoticeTime=1.2f;return;}
 }
 const bool let=dead()||m_level!=m_bodyGrab.level||m_grabbed>0||holdingClutter()||(m_bodyGrab.hand<0&&input.fire&&!m_previousFire)||(m_bodyGrab.npc>=0&&!draggingBody())
  ||(m_bodyGrab.hand>=0&&(!input.vrTracked||!input.vrGrip[size_t(m_bodyGrab.hand)]||!m_vrHandValid[m_bodyGrab.hand]));
 if(let){releaseBodyGrab();if(draggingBody())dropBody();if(input.fire)m_suppressFire=true;}
}
}
