// Work: getting ore out of the wall, and the little jobs the supervisor thinks of while you are doing it.
//
// Mining is attached props (Attached.cpp) that do not come off for asking. dig= is how much hitting one takes; a fist does
// one, a pick (digs=, held in both hands, Fire) does what it says on the record. It is all knockClutter, which guests
// already send to the host, so there is no mining packet and there had better never be one.
//
// Jobs (TASK records) are states, like the rest of the shift:
//   job_now   which one is on, +1          job_left  seconds he will wait for it
//   job_done, job_late                     how many this shift, for scripts
//   job/N     the shift it last came up in, so nobody is asked twice in a day
#include "Game.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr StateId Now=stateId("job_now"),Left=stateId("job_left"),Done=stateId("job_done"),Late=stateId("job_late"),ShiftOn=stateId("shift_on"),Number=stateId("shift_number"),ShiftLeft=stateId("shift_left");
StateId asked(size_t job){return stateId("job/"+std::to_string(job));}
constexpr float FirstJob=14,NextJob=12,SwingTakes=.62f,SwingLands=.26f,PickReach=2.1f,NoiseOfWork=16;
float longOf(Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);}
}
// One blow. True: that was the last one it needed.
bool Game::digAt(int level,Clutter& c,Point3 at,Point3 impulse){
 const float push=longOf(impulse);if(!std::isfinite(push)||push<1.5f)return false;   // leaning on it is not mining
 c.dug+=push/kUnarmedMelee.propImpulse;const bool out=c.dug>=float(c.traits->dig);
 SoundEvent e{out?Sound::JunkGlass:Sound::OneMetalBang,Vec2{at.x,at.y},out?.8f:.42f,out?.7f:1.75f+.1f*float(int(c.dug)%3),true,18,at.z};
 // Rock carries. Whatever lives down here has been listening to people do this for thirty years.
 e.aiRadius=NoiseOfWork;m_sounds.push_back(e);
 if(!out){c.rattle=.03f;c.rattleAt=0;return false;}
 c.hung=c.pinned=false;c.sleeping=false;c.restTime=0;c.rattle=c.rattleRoll=0;c.dug=0;(void)level;return true;
}
bool Game::holdingPick()const{return holdingClutter()&&m_clutter[size_t(m_heldClutter)].traits&&m_clutter[size_t(m_heldClutter)].traits->digs>0;}
void Game::swingPick(){if(m_pickSwing>0||!holdingPick())return;m_pickPace=swingCost();m_pickSwing=SwingTakes;m_pickLanded=false;sound(Sound::PunchSwing,.5f,.7f);}
// Where in the swing it is: back over the shoulder, down hard, and up again slower. Radians, added to the pick's own pitch.
float Game::pickTilt()const{
 if(m_pickSwing<=0)return 0;const float t=SwingTakes-m_pickSwing;
 if(t<.15f)return .55f*std::sin(t/.15f*kPi*.5f);
 if(t<SwingLands)return .55f-1.6f*(t-.15f)/(SwingLands-.15f);
 const float k=(t-SwingLands)/(SwingTakes-SwingLands);return -1.05f*(1-k)*(1-k);
}
void Game::updatePick(float dt){
 m_pickRest=std::max(0.f,m_pickRest-dt);if(!holdingPick()){m_pickSwing=0;return;}
 const Clutter& pick=m_clutter[size_t(m_heldClutter)];const float bite=float(pick.traits->digs)*kUnarmedMelee.propImpulse;
 const auto strike=[&](Point3 from,Point3 way,float reach){
  const auto hit=traceShot(from,way,reach);const Vec2 shift=chunkOffset(m_level)-chunkOffset(hit.level);
  if(hit.kind==ShotKind::Prop){knockClutter(hit.level,size_t(hit.index),hit.point+Point3{shift.x,shift.y,0},way*bite);return true;}
  if(hit.kind==ShotKind::Solid){soundAt(Sound::OneMetalBang,hit.point,.3f,2.f);return true;}
  return false;};
 if(m_vrInputActive){
  // In VR nobody presses anything: swing it. The head has to be moving, and it has to be at something.
  if(m_pickRest>0||!m_vrHandValid[size_t(m_vrCarryHand)])return;const Point3 v=carryVelocity();const float speed=longOf(v);if(speed<1.7f)return;
  const Point3 head{pick.pos.x,pick.pos.y,pick.z+pick.height()*.5f},way=v*(1/speed);
  for(size_t i=0;i<m_clutter.size();++i){const auto& c=m_clutter[i];if(int(i)==m_heldClutter||!c.inRock())continue;const Point3 mid{c.pos.x,c.pos.y,c.z+c.height()*.5f};
   if(longOf(mid-head)<.5f*(c.footprint()+pick.height())+.12f){knockClutter(m_level,i,mid,way*bite);m_pickRest=.4f;return;}}
  return;}
 if(m_pickSwing<=0)return;m_pickSwing=std::max(0.f,m_pickSwing-dt*m_pickPace);
 if(m_pickLanded||m_pickSwing>SwingTakes-SwingLands)return;m_pickLanded=true;
 const float pitch=m_player.pitch/140.f;const Point3 eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye},way{std::cos(m_player.angle)*std::cos(pitch),std::sin(m_player.angle)*std::cos(pitch),std::sin(pitch)};
 // Somebody in the way of it gets it: the same blow as a fist, which is generous of the pick.
 const int held=m_heldClutter;m_heldClutter=-1;const auto near=traceShot(eye,way,PickReach);m_heldClutter=held;
 if(near.kind!=ShotKind::Prop&&near.kind!=ShotKind::Solid){punchImpact();return;}
 m_verticalSpringVelocity-=.25f;strike(eye,way,PickReach);
}

// ----- The jobs -----
int Game::jobNow()const{const int n=state(Now)-1;return m_customCampaign&&n>=0&&size_t(n)<m_customCampaign->jobs.size()?n:-1;}
void Game::endJob(bool done){
 const int n=jobNow();if(n<0)return;const auto& job=m_customCampaign->jobs[size_t(n)];const auto& s=m_customCampaign->shift;
 setState(Now,0);setState(Left,0);setState(done?Done:Late,state(done?Done:Late)+1);m_jobWait=NextJob;
 if(done){setState(s.credit,std::clamp(state(s.credit)+job.pays,0,100000));sound(Sound::Pickup,.6f,1.2f);tellAll("JOB DONE / "+std::to_string(job.pays)+" CREDIT",3);}
 shiftSay(done?ShiftSay::When::Done:ShiftSay::When::Late,state(done?Done:Late)-1,done?1.6f:.4f);
}
void Game::updateJobs(float dt){
 // Everybody gets the short version by the blue i, off the same state, whoever is hosting.
 if(const int n=jobNow();n!=m_jobSeen){m_jobSeen=n;if(n>=0)showInfo(m_customCampaign->jobs[size_t(n)].goal,8);}
 if(!m_customCampaign||m_customCampaign->jobs.empty()||!m_customCampaign->shift.on||!opsHost())return;
 const auto& jobs=m_customCampaign->jobs;const auto& s=m_customCampaign->shift;
 if(!state(ShiftOn)){if(jobNow()>=0){setState(Now,0);setState(Left,0);}m_jobShift=0;return;}
 if(m_jobShift!=state(Number)){   // a new day, or a run opened in the middle of one
  m_jobShift=state(Number);m_jobWait=FirstJob;if(float(state(ShiftLeft))>s.seconds-1.5f){setState(Done,0);setState(Late,0);setState(Now,0);}}
 if(const int n=jobNow();n>=0){
  const auto& job=jobs[size_t(n)];if(state(job.does)>=job.count){endJob(true);return;}
  if(int(std::ceil(m_jobClock))!=state(Left))m_jobClock=float(state(Left));
  m_jobClock=std::max(0.f,m_jobClock-dt);setState(Left,int(std::ceil(m_jobClock)));if(m_jobClock<=0)endJob(false);return;}
 if(state(Done)+state(Late)>=s.jobs||(m_jobWait-=dt)>0||m_sayNext>=0||m_sayQuiet>4)return;
 // Whichever is next in a row that starts somewhere else every day. Nothing already done, nothing asked today, nothing there is no time for.
 const size_t from=size_t(state(Number)*5+(state(Done)+state(Late))*3);
 for(size_t k=0;k<jobs.size();++k){const size_t i=(from+k)%jobs.size();const auto& job=jobs[i];
  if(state(asked(i))==state(Number)||(job.when&&!state(job.when))||(!job.again&&state(job.does)>=job.count)||float(state(ShiftLeft))<job.seconds*.6f)continue;
  if(job.again)setState(job.does,0);
  setState(asked(i),state(Number));m_jobClock=job.seconds;setState(Left,int(std::ceil(job.seconds)));setState(Now,int(i)+1);
  ScriptAction a;a.type=ScriptAction::Type::ShowMessage;a.text=job.words;a.voice=job.voice;a.amount=5;m_lastSaid=job.words;m_sayQuiet=9;executeScriptAction(a);return;}
 m_jobWait=5;
}
void Game::jobView(OpsView& v)const{
 const int n=jobNow();if(n<0||!v.shift)return;const auto& job=m_customCampaign->jobs[size_t(n)];const int left=state(Left);
 v.job=job.goal;if(job.count>1)v.job+="  "+std::to_string(std::min(job.count,state(job.does)))+" / "+std::to_string(job.count);
 v.jobClock=std::to_string(left/60)+":"+(left%60<10?"0":"")+std::to_string(left%60);v.jobPays="+"+std::to_string(job.pays);v.jobHurry=left<=15;
}
}
