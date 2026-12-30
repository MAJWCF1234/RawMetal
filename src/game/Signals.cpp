#include "Game.h"
#include "../world/CustomCampaign.h"
#include <algorithm>
#include <cmath>

// Signals: small boxes on walls that read some states and write another (SIGNAL records, World.h SignalPart). Everything a
// SCRIPT_EVENT could already do, for people who would sooner hang a box on a wall and run a cable to it than write a script.
//
// They are states in, a state out, so everything that ever waited on a state already works with one, a save already keeps
// them and a guest already hears about them. Whoever runs the scripts runs these. The clocks live in m_signalRuns, with a
// copy in the states twice a second: often enough for a save, seldom enough that nobody has to send it to anybody.
namespace retro {
namespace {
constexpr float Reach=1.9f;
StateId keyOf(int level,int part,const char* what){return stateId("signal/"+std::to_string(level)+"/"+std::to_string(part)+"/"+what);}
int percent(int v){return v<=0?0:v==1?100:std::min(100,v);}
bool timed(SignalPart::Kind k){using K=SignalPart::Kind;return k==K::Delay||k==K::Clock||k==K::Button||k==K::Sound;}
}
void Game::updateSignals(float dt){
 using K=SignalPart::Kind;
 for(int level=0;level<chunkCount();++level){
  const auto* map=(level==m_level?m_world:m_chunks[size_t(level)].world).mapData();if(!map||map->signals.empty())continue;
  const bool here=level==m_level;if(m_foreignFrame&&!here)continue;
  for(int i=0;i<int(map->signals.size());++i){const auto& s=map->signals[size_t(i)];
   // Somebody else's map, run for them: the eyes there are theirs. The rest of it has had its turn already.
   if(m_foreignFrame&&s.kind!=K::Light)continue;
   auto& run=m_signalRuns[{level,i}];
   const auto put=[&](StateId id,int v){if(id&&state(id)!=v)setState(id,v);};
   const auto in=[&](size_t n){return n<s.in.size()?state(s.in[n]):0;};
   const bool reset=s.reset&&state(s.reset)>0;
   // Held: what the part remembers (a memory of one number). A timer that disagrees with its copy has been loaded over.
   const StateId heldKey=keyOf(level,i,"held"),timeKey=keyOf(level,i,"time");
   if(timed(s.kind)&&std::fabs(run.time*2-float(state(timeKey)))>1.6f)run.time=float(state(timeKey))*.5f;
   // How it starts, once a game. (The state the seed is kept in is saved with the rest.)
   if(s.start)if(const StateId begun=keyOf(level,i,"begun");!state(begun)){setState(begun,1);put(s.out,s.kind==K::Dial?s.start:1);}
   switch(s.kind){
    case K::And:case K::Or:{int best=0;bool any=false;for(size_t n=0;n<s.in.size();++n){const int v=in(n);if(!any||(s.kind==K::And?percent(v)<percent(best):percent(v)>percent(best)))best=v;any=true;}put(s.out,std::max(0,best));break;}
    case K::Not:put(s.out,!s.in.empty()&&in(0)<=0?1:0);break;
    case K::Delay:{int waiting=state(heldKey);const int now=std::max(0,in(0));
     // One change at a time. A blip shorter than the wait still comes out the far end, as long as the wait.
     if(!waiting&&now!=state(s.out)){waiting=now+1;run.time=s.seconds;}
     else if(waiting&&(run.time-=dt)<=0){put(s.out,waiting-1);waiting=0;run.time=0;}
     put(heldKey,waiting);break;}
    case K::Latch:{const bool now=in(0)>0,before=state(heldKey)!=0;if(now&&!before)put(s.out,s.reset||state(s.out)<=0?1:0);if(reset)put(s.out,0);put(heldKey,now);break;}
    case K::Counter:{const bool now=in(0)>0,before=state(heldKey)!=0;const StateId total=s.reads?s.reads:keyOf(level,i,"total");int n=state(total);
     if(reset)n=0;else if(now&&!before)n=!s.reset&&n>=s.count?1:std::min(n+1,100000);   // nothing to reset it: it starts over by itself
     put(total,n);put(s.out,n>=s.count);put(heldKey,now);break;}
    case K::Clock:{if(!s.in.empty()&&in(0)<=0){put(s.out,0);put(heldKey,0);run.time=0;break;}
     if((run.time-=dt)<=0){const bool on=!state(heldKey);put(heldKey,on);run.time+=on?s.seconds:s.rest;if(run.time<=0)run.time=.02f;}
     put(s.out,state(heldKey));break;}
    case K::Fade:{const int shown=state(s.out);if(std::fabs(run.time-float(shown))>4)run.time=float(shown);
     const float to=float(percent(in(0))),step=dt*100/std::max(.05f,s.seconds);run.time+=std::clamp(to-run.time,-step,step);
     // By twos, and never a 1: a 1 is a switch that is on, and the last of a fade would be a flash.
     const int v=run.time==to?int(to):int(run.time*.5f)*2;put(s.out,v==1?2:v);break;}
    case K::Level:put(s.out,!s.in.empty()&&in(0)>=s.level?1:0);break;
    case K::Button:case K::Sound:run.time=std::max(0.f,run.time-dt);put(s.out,run.time>0?1:0);break;
    case K::Switch:case K::Dial:break;   // wherever the last hand left it
    case K::Light:{if(!here)break;run.heard-=dt;if(run.heard>0)break;run.heard=.15f;   // (its next look)
     const auto look=signalLook(s);const Vec2 face{std::sin(s.yaw),std::cos(s.yaw)};
     const Vec2 at=s.position+face*(look.depth*.5f+.08f);const float z=m_world.floorHeight(s.position.x,s.position.y)+s.z+look.height*.5f;
     float lit=lightAt(at,z,false,true);
     // And anybody's torch. Shining a light at a thing that wants light ought to do something.
     for(const auto& p:players()){if(!p.alive()||p.level!=m_level||!playerTorch(p))continue;const auto& b=*p.body;const float eye=b.z+b.eye,pitch=b.pitch/140.f,flat=std::cos(pitch);
      const Point3 to{at.x-b.pos.x,at.y-b.pos.y,z-eye};const float d=std::sqrt(to.x*to.x+to.y*to.y+to.z*to.z);if(d>12||d<.05f)continue;
      if((to.x*std::cos(b.angle)*flat+to.y*std::sin(b.angle)*flat+to.z*std::sin(pitch))/d>.93f&&m_world.lightRayClear(b.pos,eye,at,z)&&m_world.movingClear({b.pos.x,b.pos.y,eye},{at.x-b.pos.x,at.y-b.pos.y,z-eye}))lit=std::max(lit,1.2f-d/12);}
     const int v=std::clamp(int(std::lround(lit*100)),0,100);
     put(s.reads,v);put(s.out,v>=s.level-(state(s.out)>0?6:0)?1:0);break;}   // a little slack, or a flickering tube would ring it like a bell
   }
   if(timed(s.kind))put(timeKey,int(std::lround(run.time*2)));
  }}
}
// The same ears everything else down here has: what a monster would have heard from there, no further off than it listens.
void Game::hearSignals(const std::vector<AiStimulus>& stimuli){
 if(!opsHost()||stimuli.empty()||m_world.signals().empty())return;const auto& all=m_world.signals();
 for(int i=0;i<int(all.size());++i){const auto& s=all[size_t(i)];if(s.kind!=SignalPart::Kind::Sound)continue;
  const Vec2 at=s.position+Vec2{std::sin(s.yaw),std::cos(s.yaw)}*.2f;const float z=m_world.floorHeight(s.position.x,s.position.y)+s.z+.2f;
  for(const auto& e:stimuli){const float d=std::hypot(length(e.source-at),e.z-z);float carries=std::min(s.radius,e.radius);
   if(d>carries||(d>carries*.5f&&!soundRayClear(e.source,e.z,at,z,.3f,.1f)))continue;   // through a wall you get half of it
   auto& run=m_signalRuns[{m_level,i}];run.time=std::max(run.time,s.seconds);setState(keyOf(m_level,i,"time"),int(std::lround(run.time*2)));if(s.out)setState(s.out,1);break;}}
}
// The knob you are looking at.
int Game::nearbySignal()const{
 const auto& all=m_world.signals();if(all.empty()||dead())return -1;
 const float pitch=m_player.pitch/140.f,flat=std::cos(pitch);const Point3 eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye},ahead{std::cos(m_player.angle)*flat,std::sin(m_player.angle)*flat,std::sin(pitch)};
 int best=-1;float aim=m_vrInputActive?.6f:.9f;
 for(int i=0;i<int(all.size());++i){const auto& s=all[size_t(i)];if(!s.byHand())continue;
  const Point3 d{s.position.x-eye.x,s.position.y-eye.y,m_world.floorHeight(s.position.x,s.position.y)+s.z+signalLook(s).height*.5f-eye.z};
  const float l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(l>Reach||l<.05f)continue;
  const float c=(d.x*ahead.x+d.y*ahead.y+d.z*ahead.z)/l;if(c>aim&&m_world.lightRayClear(m_player.pos,eye.z,s.position+Vec2{std::sin(s.yaw),std::cos(s.yaw)}*.2f,eye.z+d.z)){aim=c;best=i;}}
 return best;
}
const char* Game::signalHint()const{
 const int n=nearbySignal();if(n<0)return nullptr;const auto& s=m_world.signals()[size_t(n)];using K=SignalPart::Kind;
 static thread_local std::string line;line=m_vrInputActive?"GRIP / ":"E / ";const int now=s.out?state(s.out):0;
 if(!s.prompt.empty())line+=s.prompt;else line+=s.kind==K::Button?"PRESS":s.kind==K::Switch?(now>0?"SWITCH OFF":"SWITCH ON"):now>=100?"TURN IT DOWN":"TURN IT UP";
 if(s.kind==K::Dial)line+=" / "+std::to_string(now);
 return line.c_str();
}
bool Game::workSignal(int who,int level,int n){
 (void)who;if(!opsHost()||level<0||level>=chunkCount())return false;const World& w=level==m_level?m_world:m_chunks[size_t(level)].world;
 if(n<0||size_t(n)>=w.signals().size())return false;const auto& s=w.signals()[size_t(n)];if(!s.byHand()||!s.out)return false;using K=SignalPart::Kind;
 float pitch=1;
 if(s.kind==K::Button){auto& run=m_signalRuns[{level,n}];run.time=s.seconds;setState(keyOf(level,n,"time"),int(std::lround(run.time*2)));setState(s.out,1);}
 else if(s.kind==K::Switch){const bool on=state(s.out)<=0;setState(s.out,on);pitch=on?1.15f:.95f;}
 else{const int now=std::clamp(state(s.out),0,100),notch=now>=100?0:int(std::lround(float(now*s.steps)*.01f))+1;const int v=std::min(100,(notch*100+s.steps/2)/s.steps);setState(s.out,v);pitch=.9f+.5f*float(v)/100;}
 const Vec2 at=s.position+chunkOffset(level)-chunkOffset(m_level);soundAt(Sound::LockerLatch,{at.x,at.y,w.floorHeight(s.position.x,s.position.y)+s.z},.45f,pitch);
 return true;
}
bool Game::signalInteract(){
 const int n=nearbySignal();if(n<0)return false;
 if(opsHost())return workSignal(m_netSlot,m_level,n);
 net::NetHand h;h.kind=net::NetHand::Kind::Work;h.level=m_level;h.actor=n;m_netHands.push_back(h);sound(Sound::LockerLatch,.4f);return true;
}
}
