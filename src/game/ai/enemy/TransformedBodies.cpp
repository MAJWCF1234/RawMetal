#include "../../Game.h"
#include "../../../audio/NpcVoiceCatalog.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace retro {
// The Transformed that are not a man in a work suit any more (CREATURE body=). Same legs, same teeth, same numbers: what
// changes is how you meet them.
//   distilled: no rules of its own. It is what the ore leaves when it is done, and it walks at you like the rest.
//   hollowed:  a suit with nobody in it. Flat on the floor until somebody is nearly standing on it.
//   receiver:  a man and his radio, one unit. Plays back people it has heard, and tells the others when it finds you.
namespace {
constexpr float HollowReach=2.4f,HollowCrouched=1.4f,HollowNoise=8.f;
constexpr float CallNear=4.f,CallFar=18.f,CallEvery=15.f,TellReach=16.f,TellEvery=12.f;
// People it has heard asking for help. None of them are asking any more.
const std::vector<int>& stolenVoices(){
 static const std::vector<int> clips=[]{std::vector<int> out;
  for(size_t i=0;i<NpcVoiceClips.size();++i){const auto& c=NpcVoiceClips[i];const std::string_view line=c.line;
   if((c.role==7&&line.empty()&&(c.cue==NpcVoiceCue::Danger||c.cue==NpcVoiceCue::Hurt))||line=="dr_lab_exec_600"||line=="md_triage_radio_1"||line=="cona_qw_q2_9600")out.push_back(int(i));}
  return out;}();
 return clips;}
}
// Which way it fell: feet where the map put it, the rest on the longest clear bit of floor behind. A suit through a wall
// is not frightening, it is a bug report.
float Game::hollowLies(const Enemy& e)const{
 float best=-1,heading=e.heading;
 for(int k=0;k<16;++k){const float a=e.heading+kTwoPi*float(k)/16;const Vec2 back{-std::cos(a),-std::sin(a)},side{-back.y,back.x};float clear=0;
  for(;clear<1.6f*e.scale;clear+=.2f){const Vec2 p=e.pos+back*(clear+.2f);bool ok=true;
   for(const float w:{-.35f,0.f,.35f}){const Vec2 q=p+side*w;ok=ok&&std::fabs(m_world.supportBelow(q.x,q.y,e.z+.25f)-e.z)<.06f&&m_world.rayClear(e.pos,e.z+.25f,q,e.z+.25f)&&hullFits(q,e.z,.4f,.08f,false,false);}
   if(!ok)break;}
  if(clear>best+.01f){best=clear;heading=a;}}
 return wrapAngle(heading);
}
// Has somebody come close enough to the suit on the floor, or made enough of a racket near it. A wound or the state the
// map gave it wakes it in any case (updateEnemies).
bool Game::hollowStirs(const Enemy& e,const std::vector<AiStimulus>& stimuli)const{
 if(e.model()!=TransformedHollowed||e.wakeState!=machineAsleepState())return false;   // the map has its own idea of when
 for(const auto& p:players()){if(!p.alive()||playerHidden(p))continue;const Player& b=*p.body;
  if(length(b.pos-e.pos)<(b.crouched?HollowCrouched:HollowReach)&&std::fabs(b.z-e.z)<1.6f&&m_world.rayClear(b.pos,b.z+b.eye,e.pos,e.z+.3f))return true;}
 for(const auto& s:stimuli){if(s.step||!(s.loud||(s.categories&(ai::SoundWeapon|ai::SoundDanger))))continue;
  const float d=length(s.source-e.pos);if(d>.5f&&d<std::min(HollowNoise,s.radius)&&std::fabs(s.z-e.z)<3.f)return true;}
 return false;
}
void Game::updateReceiver(Enemy& e,const PlayerView& prey,bool visible,float dt){
 const float mouth=e.z+1.5f*e.scale;e.callClock=std::max(0.f,e.callClock-dt);e.tellClock=std::max(0.f,e.tellClock-dt);
 const auto play=[&](Sound s,float gain,float pitch,float radius,int speech=-1){SoundEvent out{s,e.pos,gain,pitch,true,radius,mouth,speech};
  if(speech>=0){out.speaker=100100+size_t(&e-m_enemies.data());out.speechPriority=1;}
  out.aiRadius=-1;m_sounds.push_back(out);};   // a guard who went to look every time would be dead by lunch
 if(visible&&e.awareness>0){
  // Found you: every one of its own in earshot now knows where you are standing.
  if(e.tellClock>0)return;e.tellClock=TellEvery;e.callClock=CallEvery;
  play(Sound::RadioSquelch,1.f,.7f,26);play(Sound::AmbRadioStatic,.9f,1.15f,26);
  const Player& b=*prey.body;
  for(auto& o:m_enemies){if(&o==&e||!o.alive||o.frozen||o.companion()||o.faction!=e.faction||length(o.pos-e.pos)>TellReach||std::fabs(o.z-e.z)>4.f)continue;
   if(o.wakeState){if(o.rise>0&&o.wakeState==machineAsleepState())o.wakeState=0;else continue;}   // the suits get up for it; the map's own ambushes keep their cue
   o.awareness=std::max(o.awareness,6.f);o.lastKnown=b.pos;o.lastKnownZ=b.z;o.repathTimer=0;
   if(o.state==Enemy::State::Idle||o.state==Enemy::State::Search)o.state=Enemy::State::Investigate;}
  return;}
 if(e.awareness>0||e.callClock>0)return;
 const float far=length(prey.body->pos-e.pos);if(!prey.alive()||far<CallNear||far>CallFar||std::fabs(prey.body->z-e.z)>4.f){e.callClock=1;return;}
 const auto& voices=stolenVoices();if(voices.empty())return;
 // The same order every time for one of them, a different order for the next.
 const unsigned first=unsigned(std::lround(std::fabs(e.home.x*5+e.home.y*11)));const int clip=voices[size_t((first+unsigned(e.calls++))%voices.size())];
 e.callClock=CallEvery+float((first+unsigned(e.calls)*7u)%8u);
 play(Sound::RadioSquelch,.5f,1.f,20);                                                      // the one thing it cannot leave out
 play(Sound::WorkerDying,.85f,1.f,22,clip);
}
}
