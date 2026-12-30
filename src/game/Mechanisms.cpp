#include "Game.h"
#include "Stride.h"
#include <algorithm>
#include <bit>
#include <climits>
#include <cmath>
#include <fstream>
#include <unordered_map>
namespace retro {
namespace {
constexpr float TerminalVoiceRadius=1.5f;
// Integer hash to [0,1): lamp flicker and torch sputter are pure functions of
// time, so every view, capture and replay of a moment agrees.
float lightNoise(std::uint32_t h){h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return float(h&0xffffffu)/16777216.f;}
std::uint32_t timeSlot(double t,double rate){double slot=std::fmod(std::floor(t*rate),4294967296.0);if(slot<0)slot+=4294967296.0;return std::uint32_t(slot);}
}
bool Game::lampSwitchedOn(const WorldLight& lamp)const{bool on=!lamp.enabledState||state(lamp.enabledState)==lamp.enabledValue;return lamp.invert?!on:on;}
// A lamp's power with what an AI in its zone does to it (the Lights block: flicker, dark, red) on top.
float Game::lampPower(const WorldLight& lamp)const{
 const float authored=lampPowerAuthored(lamp);
 return lamp.directed>=0?authored*aiLampScale(lamp,lamp.directedLevel):authored;
}
float Game::lampPowerAuthored(const WorldLight& lamp)const{
 // A lamp on a hung prop (a swinging lamp) moves with it and burns while it is whole (PropJoints.cpp).
 bool hungLit=true;Point3 hungAt;const bool hung=lamp.prop>=0&&hungLampAt(lamp,hungAt,&hungLit);if(hung&&!hungLit)return 0;
 if(!lamp.rides.empty()&&(!hungLampAt(lamp,hungAt,&hungLit)||!hungLit))return 0;
 if(lamp.prop>=0&&!hung){if(lamp.propLevel<0||lamp.propLevel>=chunkCount())return 0;const auto&spawns=chunkWorld(lamp.propLevel).clutterSpawns();if(lamp.prop>=int(spawns.size()))return 0;const auto&spawn=spawns[lamp.prop];auto home=spawn.position+chunkOffset(lamp.propLevel);bool present=false;
  for(const auto&c:chunkClutter(lamp.propLevel))if(c.authored&&c.model==spawn.model&&lengthSq(c.home-home)<.0004f&&std::fabs(c.homeZ-spawn.z)<.05f){present=!c.broken&&lengthSq(c.pos-spawn.position)<.0025f&&std::fabs(c.z-spawn.z)<.06f&&std::fabs(c.pitch)<.2f&&std::fabs(c.roll)<.2f;break;}if(!present)return 0;
 }

 if(!lampSwitchedOn(lamp)){
  // A test set's pilot dies with its circuit (Game::tearLead): while a live lead on it still
  // arcs, it stutters with the crackle, then stays dark.
  if(lamp.invert&&lamp.enabledState)for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const auto&w=chunkWorld(level);const auto&lights=w.lights();
   if(lights.empty()||std::less<const WorldLight*>()(&lamp,lights.data())||!std::less<const WorldLight*>()(&lamp,lights.data()+lights.size()))continue;const int index=int(&lamp-lights.data());
   for(size_t i=0;i<w.leads().size()&&i<w.leadRopes().size();++i){const auto&l=w.leads()[i];const auto&r=w.leadRopes()[i];if(l.lamp!=index||!l.live||!r.torn)continue;
    if(const float arc=leadArc(m_elapsed-r.tornAt);arc>0)return lightNoise(timeSlot(m_elapsed,24.0)*0x9e3779b9u^std::uint32_t(i))<.55f?arc:0.f;}}
  return 0.f;}
 const float full=lamp.dims?signalStrength(state(lamp.dims)):1.f;if(full<=0)return 0;
 if(lamp.period>0){double t=std::fmod(double(m_elapsed)+lamp.phase,double(lamp.period));if(t<0)t+=lamp.period;if(t>=lamp.onTime)return 0.f;}
 if(lamp.flicker<=0)return full;
 // A failing tube: mostly on, with stretches of rapid off-blinks between dark,
 // a buzzing dim and full, brownout holds, and at high flicker whole drop-outs.
 // The lamp's own position seeds it, so neighbours never fail in step.
 const float f=lamp.flicker;
 std::uint32_t seed=std::bit_cast<std::uint32_t>(lamp.position.x)*73856093u^std::bit_cast<std::uint32_t>(lamp.position.y)*19349663u^std::bit_cast<std::uint32_t>(lamp.z)*83492791u;
 double t=double(m_elapsed)+lamp.phase;
 std::uint32_t stretch=timeSlot(t,2.5);float chance=lightNoise(seed^stretch*0x9e3779b9u);
 if(chance<f*.45f){std::uint32_t blink=timeSlot(t,20.0);float b=lightNoise(seed*0x85ebca6bu^blink);
  return full*(b<.4f?0.f:b<.7f?.18f+.3f*lightNoise(blink^seed^0x27d4eb2fu):1.f);}
 if(chance<f*.6f)return full*(.4f+.25f*lightNoise(seed^stretch*0x165667b1u));
 if(chance>1.f-f*f*.12f)return 0.f;
 return full;
}
bool Game::darkZoneActive(const DarkZone& zone)const{bool active=!zone.state||state(zone.state)==zone.value;return zone.invert?!active:active;}
float Game::darknessTarget(bool* jamming)const{
 float eye=m_player.z+m_player.eye;bool dark=false,jam=false;
 for(const auto& zone:m_world.darkZones())
  if(m_player.pos.x>=zone.x1&&m_player.pos.x<zone.x2&&m_player.pos.y>=zone.y1&&m_player.pos.y<zone.y2&&eye>=zone.bottom&&eye<zone.top&&darkZoneActive(zone)){dark=true;jam|=zone.jamFlashlight;}
 // Underground (CAVE records): under a carved roof the sky's light does not reach; lamps, lanterns and the
 // torch still do.
 if(!dark&&m_world.underRock(m_player.pos.x,m_player.pos.y,eye))dark=true;
 if(jamming)*jamming=jam;return dark?1.f:0.f;
}
// How much of the dark the player's own eyes see here (MAP and DARK dark_vision=); of several boxes, the last wins. A box
// that says nothing goes by the map, and is dark enough for eyes if the map says nothing either.
float Game::darkVision()const{
 const float eye=m_player.z+m_player.eye;float strength=m_world.darkVision();
 for(const auto& zone:m_world.darkZones())
  if((zone.darkVision>=0||m_world.definition().darkVision<0)&&m_player.pos.x>=zone.x1&&m_player.pos.x<zone.x2&&m_player.pos.y>=zone.y1&&m_player.pos.y<zone.y2&&eye>=zone.bottom&&eye<zone.top&&darkZoneActive(zone))strength=zone.darkVision>=0?zone.darkVision:1.f;
 return strength;
}
// Before the first update after a load (inspection frames, a restored save)
// the target applies at once: a dark room never opens with a lit frame.
float Game::darkness()const{return m_darknessSettled?m_darkness:darknessTarget(nullptr);}
Haze Game::haze()const{
 if(!m_darknessSettled)return m_world.haze(m_player.pos,m_player.z+m_player.eye);if(m_hazeBlend>=1)return m_hazeTo;
 const float t=m_hazeBlend*m_hazeBlend*(3-2*m_hazeBlend);Haze h;for(size_t c=0;c<4;++c)h[c]=m_hazeFrom[c]+(m_hazeTo[c]-m_hazeFrom[c])*t;return h;
}
float Game::flashlightJam()const{if(m_darknessSettled)return m_flashlightJam;bool jam=false;darknessTarget(&jam);return jam?FlashlightJamTime:0.f;}
bool Game::flashlightJammed()const{
 float jam=flashlightJam();if(jam<=0)return false;if(jam>=FlashlightJamTime)return true;
 // The beam stutters, dropping out more often until it dies.
 float progress=jam/FlashlightJamTime;return lightNoise(timeSlot(m_elapsed,18.0)*0x9e3779b9u)<.2f+.7f*progress*progress;
}
void Game::updateDarkness(float dt){
 bool jamming=false;float target=darknessTarget(&jamming);const Haze air=m_world.haze(m_player.pos,m_player.z+m_player.eye);
 if(!m_darknessSettled){m_darkness=target;m_flashlightJam=jamming?FlashlightJamTime:0.f;m_hazeFrom=m_hazeTo=air;m_hazeBlend=1;m_darknessSettled=true;return;}
 // Walking into other air blends to it over a second, from wherever the last blend had got to.
 if(air!=m_hazeTo){m_hazeFrom=haze();m_hazeTo=air;m_hazeBlend=0;}m_hazeBlend=std::min(1.f,m_hazeBlend+dt);
 float jam=m_flashlightJam;m_darkness+=std::clamp(target-m_darkness,-dt/.3f,dt/.3f);
 m_flashlightJam=jamming?std::min(std::max(m_flashlightJam+dt,1e-3f),FlashlightJamTime):0.f;
 if(!hasFlashlight()||!state(stateId("flashlight_on")))return;
 const char* notice=jam<=0&&m_flashlightJam>0?"FLASHLIGHT / FAILING":jam<FlashlightJamTime&&m_flashlightJam>=FlashlightJamTime?"FLASHLIGHT / NO POWER":jam>0&&m_flashlightJam<=0?"FLASHLIGHT / ON":nullptr;
 if(notice){m_pickupNotice=notice;m_pickupNoticeTime=1.5f;}
}
float Game::muzzleFlash()const{
 // Only a real shot: the kick is set to 1 with it and falls 3/s as it ages
 // (a finished reload also restarts the shot clock, with a small kick).
 float age=m_shotAge,dark=darkness(),length=.05f+.07f*dark;
 if(unarmed()||age<0||m_weaponKick<=0||m_weaponKick+3.f*age<.97f)return 0.f;
 if(m_quietShot)return age<length?(1.f-age/length)*.4f:0.f;
 if(age<length)return (1.f-age/length)*(1.f+1.6f*dark);
 float tail=(age-length)/.2f;return tail<1?dark*.16f*(1-tail)*(1-tail):0.f;
}
std::array<electric::Flash,4> Game::weaponFlashes()const{
 // Asked by every chunk's draw and the GPU's light buffer: worked out once a frame (electricNow's key).
 electricNow(m_level);if(m_electricFrame.lit)return m_electricFrame.flashes;
 // Kept by how much each matters here: its strength, eased with distance from the player.
 std::array<electric::Flash,4> flashes{};std::array<float,4> score{};const float dark=darkness();const Vec2 here=m_player.pos+chunkOffset(m_level);
 auto offer=[&](const electric::Flash& f){if(f.strength<=0)return;const float dx=f.at.x-here.x,dy=f.at.y-here.y,value=f.strength/(1+(dx*dx+dy*dy)*.03f);
  size_t weakest=0;for(size_t i=1;i<flashes.size();++i)if(score[i]<score[weakest])weakest=i;if(value>score[weakest]){score[weakest]=value;flashes[weakest]=f;}};
 // NPC guns light the room only in darkness, warm as the player's own.
 static const Point3 gun=WorldLight::tone(3000,0,{1,1,1});
 if(dark>0)for(size_t i=0;i<m_friendlyActors.size();++i){const auto& npc=m_friendlyActors[i];
  if(!chunkResident(npc.level)||!state(friendlyKey(i,"weapon_flash")))continue;
  auto weapon=npcWeaponPose(i);if(weapon.flash<=0)continue;auto origin=chunkOffset(npc.level);
  offer({{weapon.muzzle.x+origin.x,weapon.muzzle.y+origin.y,weapon.muzzle.z},weapon.flash*1.6f*dark,gun,12,true});
 }
 // Sparks and arcs light the room lit or dark, and harder in the dark.
 if(electric::shown>1)for(int level=0;level<chunkCount();++level)if(chunkResident(level)){const auto origin=chunkOffset(level);
  for(auto f:electricNow(level).flashes){f.at=f.at+Point3{origin.x,origin.y,0};f.strength*=1+.6f*dark;offer(f);}}
 // And what burns (Heat.cpp): low, warm, and never still. Two waves that do not agree is all a flicker is.
 static const Point3 firelight=WorldLight::tone(1900,0,{1,1,1});
 for(const auto& f:fires())if(f.kind==heat::Kind::Flame&&f.strength>0){const auto origin=chunkOffset(f.level);const float p=float(f.seed&1023u)*.0061f,flick=.82f+.12f*std::sin(m_elapsed*11.3f+p)+.09f*std::sin(m_elapsed*17.9f+p*2.3f);
  offer({{f.at.x+origin.x+f.lean.x*.4f,f.at.y+origin.y+f.lean.y*.4f,f.at.z+f.tall*.45f},f.strength*std::clamp(.12f+.75f*f.half+.2f*f.tall,.12f,.85f)*flick*(1+.6f*dark)*(1+.8f*f.drained),firelight*(1-f.drained)+Point3{.62f,.36f,1.f}*f.drained,3.5f+4*std::min(1.f,f.tall)});}
 for(const auto& j:flameJets()){const auto origin=chunkOffset(j.level);const bool burning=j.kind==FlameJet::Burning;const float flick=.88f+.08f*std::sin(m_elapsed*23.f)+.06f*std::sin(m_elapsed*37.f),far=burning?j.reach*.55f:.1f;
  offer({{j.from.x+j.way.x*far+origin.x,j.from.y+j.way.y*far+origin.y,j.from.z+j.way.z*far+.05f},(burning?1.15f*std::min(1.f,.3f+j.reach*.3f):j.kind==FlameJet::Leak?.7f:.05f)*flick*(1+.6f*dark),firelight,burning?8.f:j.kind==FlameJet::Leak?4.f:1.2f});}
 m_electricFrame.flashes=flashes;m_electricFrame.lit=true;return flashes;
}
// A terminal worked by a player (E on it, or a co-op guest's hand the host runs for them): what it does to
// the world. The screen and its sounds are the hand's own (updateInteraction).
int Game::operateTerminal(int terminal,int player){
 if(terminal&ElevatorUse){operateElevator(terminal>>4&0x7FF,terminal&15);return 0;} // a co-op guest's hand on a lift
 if(terminal<0||terminal>=int(m_world.terminals().size()))return 0;
 const auto& t=m_world.terminals()[size_t(terminal)];
 const bool switches=t.activateState&&(!t.requireState||state(t.requireState));
 // A co-op guest: the host works it (the Match sends the hand on), the guest hears its own switch.
 if(m_netScriptsOff){m_netUses.push_back({m_level,terminal});return switches?2:0;}
 const PlayerView* who=playerById(player);if(!who)who=&players().front();
 Vec2 at=who->body->pos;if(who->level!=m_level)at=at+chunkOffset(m_level)-chunkOffset(who->level);
 int done=0;
 // A screen worked wakes the cursed equipment round about (Machine.cpp); paper does not.
 if(!t.paper())wakeMachinesNear(t.position,who->body->z,8.f);if(t.reactorAction)useReactorAction(t.reactorAction);if(t.control){
  if(m_world.hasLift()){if(m_world.insideLift(at.x,at.y)&&at.y>10.35f&&m_world.startLift())done|=1;}
  else m_world.releaseControl();
 }
 if(t.activateState&&(!t.requireState||state(t.requireState))){setState(t.activateState,t.toggleState?!state(t.activateState):1);done|=2;}
 return done;
}
std::vector<const SequenceCue*> Game::terminalMessages(int terminal)const{
 std::vector<const SequenceCue*> result;if(terminal<0||terminal>=int(m_world.terminals().size()))return result;
 const auto& at=m_world.terminals()[size_t(terminal)].position;const auto& sequences=m_world.timedSequences();
 auto order=[&](StateId timer){for(size_t i=0;i<sequences.size();++i)if(sequences[i].timerState==timer)return int(i);return int(sequences.size());};
 for(const auto& cue:m_world.sequenceCues())if(!cue.caption.empty()&&length(cue.position-at)<TerminalVoiceRadius&&state(cue.timerState)>cue.timeMs)result.push_back(&cue);
 std::stable_sort(result.begin(),result.end(),[&](const SequenceCue*a,const SequenceCue*b){int oa=order(a->timerState),ob=order(b->timerState);return oa!=ob?oa<ob:a->timeMs<b->timeMs;});
 return result;
}
// A timer's clock in ms. A finished one-shot rests at durationMs in its saved
// state; for captions and conversations its clock keeps counting from the end
// (after a load, a finished one counts as long over).
int Game::sequenceClock(const World& world,StateId timer)const{
 int clock=state(timer);
 for(const auto& s:world.timedSequences())if(s.timerState==timer){
  if(!s.loop&&clock>=s.durationMs){auto found=m_sequenceEnded.find(timer);clock=found==m_sequenceEnded.end()?1<<29:s.durationMs+int((m_elapsed-found->second)*1000);}
  break;}
 return clock;
}
bool Game::terminalConversationActive(int terminal)const{
 if(terminal<0||terminal>=int(m_world.terminals().size()))return false;
 const auto& at=m_world.terminals()[size_t(terminal)].position;
 for(const auto& cue:m_world.sequenceCues()){int age=sequenceClock(m_world,cue.timerState);
  if(!cue.caption.empty()&&length(cue.position-at)<TerminalVoiceRadius&&age>0&&age<=cue.timeMs+3000)return true;}
 return false;
}
// How long a cue's words stay up: 2.5 s, or for as long as the recording is still talking.
// (It was 2.5 s flat. The Investigator needs nine. Half of Chapter 2 was read by nobody.)
static int captionHoldMs(const std::string& voice){
 if(voice.empty())return 2500;
 static const auto lengths=[]{std::unordered_map<std::string_view,int> m;for(const auto& clip:NpcVoiceClips)if(*clip.line)m.try_emplace(clip.line,int(clip.seconds*1000)+400);return m;}();
 const auto it=lengths.find(voice);return it==lengths.end()?2500:std::max(2500,it->second);
}
std::string_view Game::actorCaption()const{
 // Held by a guard: what is being said over the prisoner (LockerCapture.cpp).
 if(captured()&&m_capture.caption&&m_capture.captionAge<m_capture.captionHold)return m_capture.caption;
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const auto& world=level==m_level?m_world:m_chunks[level].world;
  std::string_view said;int newest=INT_MAX;
  for(const auto& cue:world.sequenceCues()){int clock=sequenceClock(world,cue.timerState),age=clock-cue.timeMs;if(!cue.caption.empty()&&clock>0&&age>=0&&age<newest&&age<captionHoldMs(cue.voice)){newest=age;said=cue.caption;}} // A timer at 0 has not started.
  if(!said.empty())return said;   // the last thing said wins: a man who is interrupted stops being captioned
 }return {};
}
float Game::alarmPulse()const{
 if(m_titleScreen)return 0;float pulse=0;
 for(const auto& sequence:m_world.timedSequences()){
  if(sequence.tickSound!=Sound::Alarm||sequence.soundIntervalMs<=0)continue;
  int age=state(sequence.timerState);if(age<=0||age>=sequence.soundUntilMs)continue;
  float decay=1.f-float(age%sequence.soundIntervalMs)/float(sequence.soundIntervalMs);pulse=std::max(pulse,decay*decay);
 }
 return pulse;
}
void Game::updateMechanisms(float dt){
 if(dt>0)m_npcNavBudget=4;
 updateElevators(dt);updateMachinery(dt);
 const auto& lift=m_world.cargoLift();
 if(lift.upper>lift.lower){
  float old=m_world.cargoLiftHeight();
  float height=lift.lower+state(lift.positionState)*.001f;
  bool aboard=m_world.insideCargoLift(m_player.pos.x,m_player.pos.y)&&std::fabs(m_player.z-old)<.1f;
  if(state(lift.releaseState)&&aboard)setState(lift.downState,1);
  // The manual release is an actuator, not an invisible permission followed
  // by another E press at the gate. Open authored gates tied to that release.
  if(state(lift.releaseState)&&!state(lift.downState))for(int i=0;i<int(m_world.doors().size());++i)
   if(m_world.doors()[i].requireState==lift.releaseState)m_world.openDoor(i);
  float target=state(lift.downState)?lift.lower:state(lift.callState)?lift.upper:lift.lower;
  height=std::clamp(height+std::clamp(target-height,-lift.speed*dt,lift.speed*dt),lift.lower,lift.upper);
  m_world.setCargoLiftHeight(height);
  if(dt>0)for(auto&c:m_clutter)if(!c.broken&&m_world.insideCargoLift(c.pos.x,c.pos.y)&&std::fabs(c.z-old)<.04f){c.z+=height-old;c.vz=0;c.sleeping=false;c.restTime=0;}
  if(aboard&&dt>0){m_player.z+=height-old;m_player.verticalVelocity=0;m_player.grounded=true;}
  setState(lift.positionState,int(std::round((height-lift.lower)*1000)));
  if(height>=lift.upper-.01f)setState(lift.arrivedState,1);
  if(state(lift.downState)&&height<=lift.lower+.01f)setState(lift.descendedState,1);
 }
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;
 auto& world=level==m_level?m_world:m_chunks[level].world;
 for(const auto& sequence:world.timedSequences()){
  int age=state(sequence.timerState);
  // A sequence starts when a player stands in its box (and, if it asks, looks at its actor). On a co-op
  // guest the host starts it (the guest's own body is among the host's players) and its clock comes over.
  if(age==0&&!m_netScriptsOff)for(const auto& p:players()){if(p.level!=level)continue;
   const Player& body=*p.body;Vec2 at=body.pos;if(p.level!=m_level)at=at+chunkOffset(m_level)-chunkOffset(p.level);
   bool seen=true;
   if(sequence.sightActor>=0){const auto& actor=world.actorTracks()[sequence.sightActor];auto pose=world.actorPose(sequence.sightActor);Vec2 delta=pose.position-at;float height=pose.z+actor.scale*.65f-body.z-body.eye,range=std::sqrt(dot(delta,delta)+height*height),pitch=body.pitch/140.f;
    float alignment=range>0?(delta.x*std::cos(body.angle)*std::cos(pitch)+delta.y*std::sin(body.angle)*std::cos(pitch)+height*std::sin(pitch))/range:1;
    seen=range<=sequence.sightDistance&&alignment>.92f&&world.rayClear(at,body.z+body.eye,pose.position,pose.z+actor.scale*.65f);
   }
   if(seen&&at.x>=sequence.x1&&at.x<=sequence.x2&&at.y>=sequence.y1&&at.y<=sequence.y2&&body.z>=sequence.bottom&&body.z<=sequence.top){age=1;break;}
  }
  if(age<=0)continue;
  // A finished one-shot rests at its end: nothing more fires (a cue at the
  // very end would otherwise replay every frame).
  if(!sequence.loop&&age>=sequence.durationMs)continue;
  int advanced=age+int(std::round(dt*1000));bool wrapped=sequence.loop&&advanced>sequence.durationMs;
  int next=sequence.loop?1+(advanced-1)%sequence.durationMs:std::min(sequence.durationMs,advanced);setState(sequence.timerState,next);
  if(sequence.soundIntervalMs>0&&age/sequence.soundIntervalMs!=next/sequence.soundIntervalMs&&next<sequence.soundUntilMs){
   Vec2 position{(sequence.x1+sequence.x2)*.5f,(sequence.y1+sequence.y2)*.5f};float z=world.floorHeight(position.x,position.y)+.04f;
   for(size_t i=0;i<world.actorTracks().size();++i)if(world.actorTracks()[i].timerState==sequence.timerState){auto pose=world.actorPose(i);position=pose.position;z=pose.z+.04f;break;}
   if(sequence.soundAt.x>=0){position=sequence.soundAt;z=std::isfinite(sequence.soundZ)?sequence.soundZ:world.floorHeight(position.x,position.y)+.04f;}
   m_sounds.push_back({sequence.tickSound,position+chunkOffset(level)-chunkOffset(m_level),sequence.gain,sequence.pitch,true,17,z});
  }
  // The clock starts at 1 (0 means not started), so a cue or finish at 0 or 1
  // is due on the first frame; a one-shot's last frame fires a cue at its end.
  bool ended=!sequence.loop&&next>=sequence.durationMs;
  int finishAt=std::max(sequence.finishAtMs,2);
  if((age<finishAt&&advanced>=finishAt)||wrapped)setState(sequence.finishState,1);
  if(!sequence.loop&&age<sequence.durationMs&&next>=sequence.durationMs)m_sequenceEnded[sequence.timerState]=m_elapsed;
  for(const auto& cue:world.sequenceCues()){if(cue.timerState!=sequence.timerState)continue;int at=std::max(cue.timeMs,1);
   if(!((age<=at&&(advanced>at||(ended&&at==sequence.durationMs)))||(wrapped&&next>at)))continue;
   auto position=chunkOffset(level)+cue.position-chunkOffset(m_level);
   int voice=-1;if(!cue.voice.empty())for(size_t clip=0;clip<NpcVoiceClips.size();++clip)if(cue.voice==NpcVoiceClips[clip].line){voice=int(clip);break;}
   // A scream, a moan or a line in the room from a body that is dead (or a creature gone from
   // its bed) is not made again: the loop that breathed behind the curtain stops with him.
   // Radio, PA and the Investigator's handset keep talking.
   const int role=voice>=0?NpcVoiceClips[size_t(voice)].role:0;
   if((cue.sound==Sound::WorkerDying||cue.sound==Sound::Hurt||role==7||role==10||role==12||role==14||role==15)&&vocalCueSilenced(level,cue.position))continue;
   m_sounds.push_back({cue.sound,position,cue.gain,cue.pitch,true,35,cue.z});m_sounds.back().aiRadius=cue.aiRadius;
   if(voice>=0)m_sounds.push_back({Sound::WorkerDying,position,cue.gain,1,true,35,cue.z,voice,0,2});
  }
 }
 for(size_t i=0;i<world.actorTracks().size();++i){const auto& track=world.actorTracks()[i];auto old=world.actorPose(i),pose=sampleActor(track,state(track.timerState));world.setActorPose(i,pose);
  if(autonomousActor(track)||scriptedHandoffActive(level,i)){world.setActorPose(i,old);continue;}
  if(!track.idleKeys.empty()){
   auto idleState=actorTrackState(track.timerState,i,"idle_ms");int idle=state(idleState)+int(std::round(dt*1000));idle%=track.idleKeys.back().timeMs;setState(idleState,idle);
   int age=state(track.timerState);
   if(age<track.idleUntilMs)pose=sampleActorKeys(track.idleKeys,idle,true);
   else if(age<track.approachUntilMs){
    auto captured=actorTrackState(track.timerState,i,"approach_saved");
    if(!state(captured)){auto start=dt>0?old:sampleActorKeys(track.idleKeys,idle,true);setState(actorTrackState(track.timerState,i,"start_x"),int(std::round(start.position.x*1000)));setState(actorTrackState(track.timerState,i,"start_y"),int(std::round(start.position.y*1000)));setState(actorTrackState(track.timerState,i,"start_z"),int(std::round(start.z*1000)));setState(captured,1);}
    Vec2 start{state(actorTrackState(track.timerState,i,"start_x"))*.001f,state(actorTrackState(track.timerState,i,"start_y"))*.001f};float startZ=state(actorTrackState(track.timerState,i,"start_z"))*.001f;
    auto destination=sampleActor(track,track.approachUntilMs);float blend=float(age-track.idleUntilMs)/float(track.approachUntilMs-track.idleUntilMs);pose.position=start+(destination.position-start)*blend;pose.z=startZ+(destination.z-startZ)*blend;auto delta=destination.position-start;pose.yaw=std::atan2(delta.x,delta.y);pose.clip=1;pose.phase=std::fmod(float(age-track.idleUntilMs)/650.f,1.f);
   }
   world.setActorPose(i,pose);
  }
  if(pose.lookAtActor>=0&&dt>0){pose.yaw=old.yaw;world.setActorPose(i,pose);}
  // Shot at (startleScriptedActors): a living person flinches where the keys have them.
  if(StateId flinch=actorTrackState(track.timerState,i,"flinch_ms");humanActorVisual(track.visual)&&!(track.deadState&&state(track.deadState))&&state(flinch)>0){
   const int left=state(flinch);pose.clip=3;pose.phase=std::clamp(1.f-float(left)/ScriptedFlinchMs,0.f,1.f);
   if(dt>0)setState(flinch,std::max(0,left-int(std::round(dt*1000))));world.setActorPose(i,pose);}
  if(track.deadState&&state(track.deadState)){pose.position={state(actorPositionState(track.deadState,0))*.001f,state(actorPositionState(track.deadState,1))*.001f};pose.z=state(actorPositionState(track.deadState,2))*.001f;pose.clip=4;pose.phase=1;pose.lookAtActor=-1;world.setActorPose(i,pose);}
  pose=friendlyAwareness(world,level,track,level,i,old,pose,dt);world.setActorPose(i,pose);
  // A scripted person walking his keys is heard walking (for the player's ears; no creature
  // hunts by them): a step a metre on the floor under him, the floor's four takes in turn.
  if(dt>0&&!track.platform&&humanActorVisual(track.visual)&&pose.clip==1&&!(track.deadState&&state(track.deadState))){
   const float moved=length(pose.position-old.position);if(moved>0&&moved<.5f){const StateId walked=actorTrackState(track.timerState,i,"step_mm");int steps=state(walked)+int(std::round(moved*1000));
    if(steps>=1000&&npcLegs(stride::railed(level,i)))steps%=1000;
    if(steps>=1000){const StateId takeId=actorTrackState(track.timerState,i,"step_take");const int take=state(takeId);setState(takeId,(take+1)%4);
     SoundEvent step{Sound(int(stepSoundAt(world,pose.position))+take),pose.position+chunkOffset(level)-chunkOffset(m_level),.34f,.96f+.03f*float(take%2),true,17,pose.z+.04f};step.aiRadius=-1;m_sounds.push_back(step);steps%=1000;}
    setState(walked,steps);}}
  if(dt>0&&level==m_level&&track.platform&&std::fabs(m_player.z-old.z)<.04f&&std::fabs(m_player.pos.x-old.position.x)<track.footprint.x*.5f&&std::fabs(m_player.pos.y-old.position.y)<track.footprint.y*.5f){
   auto target=m_player.pos+pose.position-old.position;float z=m_player.z+pose.z-old.z;
   if(hullFits(target,z,m_player.hullHeight())){m_player.pos=target;m_player.z=z;m_player.verticalVelocity=0;m_player.grounded=true;}
  }
 }
 for(size_t i=0;i<world.actorTracks().size();++i){auto pose=world.actorPose(i);if(pose.lookAtActor>=0){auto target=world.actorPose(pose.lookAtActor);auto delta=target.position-pose.position;if(dot(delta,delta)>.0025f){float yaw=std::atan2(delta.x,delta.y);pose.yaw=dt>0?pose.yaw+std::clamp(std::remainder(yaw-pose.yaw,2*kPi),-8*dt,8*dt):yaw;world.setActorPose(i,pose);}}}
 }
 updateFriendlyActors(dt);
}
}
