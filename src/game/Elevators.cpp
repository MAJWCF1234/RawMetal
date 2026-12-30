// LIFT records at work: who may call one, where it goes, what stops it. The geometry is World's (Elevator.cpp).
// Where a car is lives in one state (<name>_mm) and where it is wanted in another (<name>_go), so saves, co-op, scripts
// and the AI manager all get lifts for nothing.
#include "Game.h"
#include <algorithm>
#include <cmath>

namespace retro {
namespace {
constexpr float Arrived=.004f;
// How each kind of lift says it is leaving, that it is on its way, that it is there, and that its doors are at it.
struct LiftVoice {Sound start,run,stop,door;float startGain,startPitch,runGain,runPitch,stopGain,stopPitch,doorGain,doorPitch;};
LiftVoice voiceOf(const Elevator& e){
 switch(e.look){
  case Elevator::Passenger:return {Sound::LiftCreak,Sound::LiftMotor,Sound::JunkMetal,Sound::Door,.35f,1.4f,.18f,1.15f,.22f,.6f,.28f,1.1f};
  case Elevator::Scissor:return {Sound::OneMetalCreak,Sound::LiftMotor,Sound::JunkMetal,Sound::LockerLatch,.3f,1.5f,.34f,1.5f,.3f,.8f,.4f,.7f};
  case Elevator::Slab:return {Sound::OneMetalBang,Sound::OneMetalDrag,Sound::OneMetalFall,Sound::OneMetalDrag,.5f,.5f,.4f,.55f,.45f,.45f,.25f,1.3f};
  case Elevator::Birdcage:return {Sound::LockerCreak,Sound::LiftCreak,Sound::LockerLatch,Sound::LockerCreak,.35f,1.3f,.22f,1.35f,.5f,1.1f,.4f,1.5f};
  case Elevator::Lantern:return {Sound::UiMove1,Sound::LiftMotor,Sound::UiSelect,Sound::Door,.3f,.6f,.1f,1.9f,.3f,.7f,.2f,1.7f};
  case Elevator::Screw:return {Sound::LiftCreak,Sound::LiftMotor,Sound::JunkMetal,Sound::OneMetalDrag,.4f,1.1f,.5f,1.25f,.35f,.5f,.35f,1.7f};
  case Elevator::Grown:return {Sound::OneMonsterGroan,Sound::OneMonsterBreath,Sound::JunkSoft,Sound::JunkSoft,.35f,.7f,.4f,.65f,.6f,.6f,.5f,.8f};
  default:return {Sound::LiftCreak,Sound::LiftMotor,Sound::JunkMetal,Sound::Door,.35f,.9f,.4f,.8f,.22f,.6f,.28f,1.1f};}}
std::string floorName(const Elevator& e,int stop){
 if(stop>=0&&stop<int(e.floors.size())&&!e.floors[size_t(stop)].empty())return e.floors[size_t(stop)];
 return "FLOOR "+std::to_string(stop+1);}
}
Game::ElevatorHand Game::nearbyElevator()const{
 const Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};
 for(size_t i=0;i<m_world.elevators().size();++i){const auto& e=m_world.elevators()[i];const int count=int(e.stops.size());
  // Aboard: up or down from here. Two floors leave nothing to choose; with more, looking up or down chooses,
  // and looking straight ahead carries on the way it was going and turns round at the end.
  if(e.over(m_player.pos.x,m_player.pos.y)&&std::fabs(m_player.z-e.z)<.35f){
   const int here=e.stopAt(e.z,Arrived*2);if(here<0||e.doors<.5f)return {};
   if(e.wait>0)return {};
   if(nearbyClutter()>=0)return {};
   const int way=m_player.pitch>14.f?1:m_player.pitch<-14.f?-1:e.heading;
   int next=here+way;if(next<0||next>=count)next=here-way;
   return {int(i),next};}
  // On a landing: the button, or the gate itself, from a step away and facing it.
  for(int stop=0;stop<count;++stop)if(std::fabs(m_player.z-e.stops[size_t(stop)])<.5f)for(int side=0;side<4;++side)if(e.open[size_t(stop)]>>side&1){
   const auto out=e.outward(side);const auto to=e.landing(side,0)-m_player.pos;const float away=-dot(to,out),across=std::fabs(to.x*out.y-to.y*out.x),half=((side&1)?e.y2-e.y1:e.x2-e.x1)*.5f;
   if(away<.05f||away>1.5f||across>half+.35f||dot(forward,out)>-.45f)continue;
   if(e.stopAt(e.z,Arrived*2)==stop&&e.doors>.1f)return {};   // it is here: walk in
   return {int(i),stop};}
 }
 return {};
}
const char* Game::elevatorHint(ElevatorHand hand)const{
 // Held here: the hint is read once a frame, before the next call writes it.
 static thread_local std::string text;const auto& e=m_world.elevators()[size_t(hand.lift)];
 if(e.need&&!state(e.need)){text=e.locked.empty()?"LIFT / NO POWER":e.locked;return text.c_str();}
 const std::string key=m_vrInputActive?"GRIP / ":"E / ";
 const bool aboard=e.over(m_player.pos.x,m_player.pos.y);
 if(!aboard){text=state(e.going)==hand.stop+1?"THE LIFT IS COMING":key+"CALL THE LIFT";return text.c_str();}
 const int here=e.stopAt(e.z,Arrived*2);text=key+(hand.stop>here?"UP":"DOWN");
 if(e.stops.size()>2||hand.stop<int(e.floors.size()))text+=" TO "+floorName(e,hand.stop);
 return text.c_str();
}
void Game::operateElevator(int lift,int stop){
 if(lift<0||lift>=int(m_world.elevators().size()))return;const auto& e=m_world.elevators()[size_t(lift)];
 if(stop<0||stop>=int(e.stops.size()))return;
 if(m_netScriptsOff){m_netUses.push_back({m_level,ElevatorUse|lift<<4|stop});return;}
 const auto at=e.landing(e.usedSides()&1?0:e.usedSides()&2?1:e.usedSides()&4?2:3,0);
 m_sounds.push_back({Sound::LockerLatch,at,.35f,1.5f,true,8,e.stops[size_t(stop)]+1.1f});
 if(e.need&&!state(e.need))return;
 setState(e.going,stop+1);
}
void Game::updateElevators(float dt){
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;auto& world=level==m_level?m_world:m_chunks[size_t(level)].world;
  for(size_t index=0;index<world.elevators().size();++index){auto& e=world.elevator(index);const int count=int(e.stops.size());const float bottom=e.stops.front();
   const int mm=state(e.position);const float old=mm>0?bottom+float(mm-1)*.001f:e.stops[size_t(e.start-1)];
   const bool live=!e.need||state(e.need);
   const int wanted=std::clamp(state(e.going)>0?state(e.going):e.start,1,count)-1;
   int here=-1;for(int i=0;i<count;++i)if(std::fabs(e.stops[size_t(i)]-old)<Arrived)here=i;
   const auto offset=chunkOffset(level)-chunkOffset(m_level);const Vec2 middle=Vec2{(e.x1+e.x2)*.5f,(e.y1+e.y2)*.5f}+offset;
   const LiftVoice voice=voiceOf(e);
   auto noise=[&](Sound sound,float gain,float pitch,float z){m_sounds.push_back({sound,middle,gain,pitch,true,15,z});};
   // Standing in the doorway holds the doors, as it always has.
   bool doorway=false,under=false;
   for(const auto& p:players()){if(!p.body||!p.alive())continue;const Vec2 at=p.body->pos+chunkOffset(p.level)-chunkOffset(level);constexpr float R=.24f;
    if(at.x<e.x1-R||at.x>e.x2+R||at.y<e.y1-R||at.y>e.y2+R)continue;
    const bool inside=at.x>e.x1+R&&at.x<e.x2-R&&at.y>e.y1+R&&at.y<e.y2-R;
    doorway|=!inside&&std::fabs(p.body->z-old)<1.f;
    under|=p.body->z<old-.25f&&p.body->z+p.body->hullHeight()>old-.24f-e.speed*.1f;}
   float doors=e.doors,z=old;
   if(dt>0){
    if(here>=0&&here==wanted){
     if(doors<1&&doors+dt/.7f>=1)noise(voice.door,voice.doorGain*.9f,voice.doorPitch*1.12f,old+1.f);
     doors=std::min(1.f,doors+dt/.7f);e.moving=0;e.stood+=dt;
     // Left to itself it goes up and down its floors all day.
     if(e.wait>0&&live&&!m_netScriptsOff&&e.stood>=e.wait&&!doorway){int next=here+e.heading;if(next<0||next>=count){e.heading=-e.heading;next=here+e.heading;}if(next>=0&&next<count)setState(e.going,next+1);}
    }else if(live){
     e.stood=0;
     if(here>=0&&doors>.02f){if(!doorway){if(doors>=1)noise(voice.door,voice.doorGain,voice.doorPitch*.88f,old+1.f);doors=std::max(0.f,doors-dt/.7f);}}
     else{doors=0;const float target=e.stops[size_t(wanted)],left=target-old;e.heading=left>0?1:-1;
      if(e.moving==0)noise(voice.start,voice.startGain,voice.startPitch,old+1.f);
      // Pull away, run, and ease in: nobody's knees buckle.
      const float before=e.moving;e.moving=std::min({e.speed,e.moving+1.4f*dt,.12f+std::sqrt(2.f*.9f*std::fabs(left))});
      // The grown one does not run, it heaves: a pull, a rest, a pull.
      float heave=1;if(e.look==Elevator::Grown){const float p=std::sin(float(m_elapsed)*2.6f);heave=.35f+.9f*p*p;}
      if(under&&left<0)e.moving=0;                                              // somebody is under it: it waits
      z=old+std::clamp(left,-e.moving*heave*dt,e.moving*heave*dt);
      if(std::fabs(target-z)<Arrived){z=target;noise(voice.stop,voice.stopGain,voice.stopPitch,z);}
      // The motor, a breath at a time.
      const float clock=float(m_elapsed);if(e.moving>0&&(before==0||std::floor(clock/1.6f)!=std::floor((clock-dt)/1.6f)))noise(voice.run,voice.runGain,voice.runPitch,z+(e.look==Elevator::Scissor?0.f:e.tall));
     }}
   }
   const float roof=e.roofless()?1e6f:e.tall+.12f,delta=z-old;
   auto aboard=[&](Vec2 at,float feet){return e.over(at.x,at.y)&&(std::fabs(feet-old)<.1f||std::fabs(feet-old-roof)<.1f);};
   const bool rider=level==m_level&&aboard(m_player.pos,m_player.z);
   // On the roof of it, going up, with the ceiling coming down: it stops first.
   float move=delta;if(rider&&delta>0&&m_player.z>old+.5f&&world.clearanceAbove(m_player.pos.x,m_player.pos.y,m_player.z+.1f)<m_player.z+m_player.hullHeight()+delta+.05f){move=0;z=old;}
   world.setElevator(index,z,doors);
   if(move!=0&&dt>0){
    if(rider){m_player.z+=move;m_player.verticalVelocity=0;m_player.grounded=true;}
    if(level==m_level){
     for(auto& c:m_clutter)if(!c.broken&&aboard(c.pos,c.z)){c.z+=move;c.vz=0;c.sleeping=false;c.restTime=0;}
     for(auto& enemy:m_enemies)if(aboard(enemy.pos,enemy.z))enemy.z+=move;}
    for(auto& npc:m_friendlyActors)if(npc.level==level&&aboard(npc.pose.position,npc.pose.z))npc.pose.z+=move;
   }
   setState(e.position,int(std::lround((z-bottom)*1000))+1);
   int stood=0;if(doors>.5f)for(int i=0;i<count;++i)if(std::fabs(e.stops[size_t(i)]-z)<Arrived)stood=i+1;
   setState(e.arrived,stood);
  }}
}
}
