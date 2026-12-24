// What a hunter learns about the people it hunts. An AI with learns= over a zone (AiAgents.cpp) keeps a slow note of how
// they get about in there: do they run, creep, sit in lockers, wave a torch about. A creature in that zone that has just
// lost somebody then looks where people like that go. It changes where it looks and nothing else: nobody who was not seen
// or heard is found by magic, and everything here is a state, so a map's blocks can read it and a save keeps it.
#include "../world/ModelIds.h"
#include "Game.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr std::array<const char*,4> HabitWords{"_runs","_creeps","_hides","_torch"};
constexpr float Patch=4.f;   // AiAgents.cpp's: it knows an area, never a spot
StateId note(const AiAgent& ai,const char* what){return stateId(ai.name+what);}
StateId hidIn(const AiAgent& ai,int patch){return stateId(ai.name+"_hid_"+std::to_string(patch));}
int patchAt(Vec2 p){return std::clamp(int(p.y/Patch),0,5)*6+std::clamp(int(p.x/Patch),0,5);}
bool hidingFixture(const Fixture& f){return f.model==model::psx_locker&&f.solid&&f.visible;}
Vec2 mouth(const Fixture& f,float ahead){return f.position+Vec2{std::cos(f.yaw),-std::sin(f.yaw)}*(f.width*.5f+ahead);}   // LockerCapture.cpp's
}
int Game::habit(const AiAgent& ai,Habit which)const{return state(note(ai,HabitWords[size_t(which)]));}
void Game::learnHabits(float dt){
 for(size_t i=0;i<m_aiAgents.size();++i){const AiAgent& ai=m_aiAgents[i];AiMind& mind=m_aiMinds[i];if(ai.learns<=0)continue;
  if(!mind.studied){for(size_t h=0;h<HabitWords.size();++h)mind.habits[h]=float(state(note(ai,HabitWords[h])));mind.studied=true;}
  for(const auto& p:players()){if(!p.alive()||p.level!=ai.level)continue;Vec2 at=p.body->pos;if(p.level!=m_level)at=at+chunkOffset(m_level)-chunkOffset(p.level);
   if(!ai.contains(at.x,at.y,p.body->z))continue;
   const float speed=length(playerVelocity(p)),rate=dt*ai.learns/45.f;const bool hid=playerHidden(p);
   auto lean=[&](Habit h,bool so,float weight){auto& v=mind.habits[size_t(h)];v+=((so?100.f:0.f)-v)*std::min(1.f,rate*weight);};
   // Standing still says nothing about how somebody walks.
   if(speed>.35f&&!hid){lean(Habit::Runs,speed>4.2f,1);lean(Habit::Creeps,p.body->crouched||speed<1.3f,1);lean(Habit::Torch,playerTorch(p),1);}
   // A locker is a few seconds out of every few minutes: learnt fast, forgotten slowly.
   lean(Habit::Hides,hid,hid?6.f:.12f);
   const std::uint64_t bit=1ull<<(unsigned(p.id)&63);
   if(hid&&!(mind.hidden&bit)){const int patch=patchAt(at);const StateId count=hidIn(ai,patch);setState(count,std::min(state(count)+1,100000));
    const int best=state(note(ai,"_nook"));if(!best||state(count)>=state(hidIn(ai,best-1)))setState(note(ai,"_nook"),patch+1);}
   mind.hidden=hid?mind.hidden|bit:mind.hidden&~bit;}
  for(size_t h=0;h<HabitWords.size();++h){const int v=int(std::lround(mind.habits[h]));if(state(note(ai,HabitWords[h]))!=v)setState(note(ai,HabitWords[h]),v);}}
}
// A run is lost, the crew comes back in, and the thing down there has not forgotten them.
std::vector<std::pair<StateId,int>> Game::rememberedHabits()const{
 std::vector<std::pair<StateId,int>> kept;auto keep=[&](StateId id){if(const int v=state(id))kept.push_back({id,v});};
 for(const auto& ai:m_aiAgents)if(ai.learns>0){for(const char* w:HabitWords)keep(note(ai,w));keep(note(ai,"_nook"));keep(note(ai,"_haunt"));
  for(int patch=0;patch<36;++patch){keep(hidIn(ai,patch));keep(stateId(ai.name+"_heard_"+std::to_string(patch)));}}
 return kept;
}
// Two of them after one of you. The near one comes straight on and is loud about it; the far one walks round and comes in
// from the side you are backing towards. Only where an AI has learnt hunting (learns=), and only to a place it has a way
// to: it plans over the floor it is on, round the middle, and gives up when that takes too long or you see it coming.
bool Game::goRound(Enemy& e,Vec2& goal,float& goalZ,bool caught,float dt){
 e.roundRest=std::max(0.f,e.roundRest-dt);
 auto drop=[&](float rest){e.round.clear();e.roundLeft=0;e.roundRest=rest;return false;};
 if(e.roundLeft>0){e.roundLeft-=dt;
  if(caught||e.roundLeft<=0||e.painFlash>.3f||length(e.lastKnown-e.roundFor)>4.5f)return drop(2.5f);
  while(!e.round.empty()&&length(e.round.front()-e.pos)<.45f)e.round.erase(e.round.begin());
  if(e.round.empty())return drop(6.f);
  goal=e.round.front();goalZ=e.z;e.awareness=std::max(e.awareness,1.f);e.repathTimer=0;return true;}
 const Vec2 quarry=e.lastKnown;const float far=length(quarry-e.pos);
 if(caught||e.roundRest>0||e.awareness<=0||far<4.f||std::fabs(e.lastKnownZ-e.z)>.6f)return false;
 e.roundRest=.5f;   // asking is not free
 const AiAgent* ai=nullptr;for(const auto& a:m_aiAgents)if(a.learns>0&&a.level==m_level&&a.contains(e.pos.x,e.pos.y,e.z)){ai=&a;break;}
 if(!ai)return false;
 const Enemy* partner=nullptr;for(const auto& o:m_enemies)if(&o!=&e&&o.alive&&!o.sleeping()&&!o.companion()&&o.awareness>0&&o.roundLeft<=0&&length(o.lastKnown-quarry)<3.5f&&length(o.pos-quarry)+.8f<far){partner=&o;break;}
 if(!partner)return false;
 // One flood over its own floor, with the middle left out. The way round is whatever is left.
 constexpr int N=World::Width;const Vec2 back=normalized(quarry-partner->pos);std::array<short,size_t(N*World::Height)> from;from.fill(-1);std::vector<int> open;open.reserve(size_t(N*World::Height));
 auto centre=[](int c){return Vec2{float(c%N)+.5f,float(c/N)+.5f};};
 const int start=std::clamp(int(e.pos.y),0,World::Height-1)*N+std::clamp(int(e.pos.x),0,N-1);from[size_t(start)]=short(start);open.push_back(start);
 int best=-1;float bestScore=.35f;std::vector<short> steps(size_t(N*World::Height),0);
 for(size_t head=0;head<open.size();++head){const int c=open[head];const Vec2 at=centre(c);const float d=length(at-quarry);
  if(d>2.6f&&d<6.5f&&steps[size_t(c)]>4){const float across=dot(normalized(at-quarry),back),score=across-float(steps[size_t(c)])*.012f-std::fabs(d-4.f)*.06f;
   if(score>bestScore&&m_world.rayClear(at,e.z+1.f,quarry,e.z+1.f)){bestScore=score;best=c;}}
  if(steps[size_t(c)]>=34)continue;
  for(int k=0;k<4;++k){const int x=c%N+(k==0)-(k==1),y=c/N+(k==2)-(k==3);if(x<1||y<1||x>N-2||y>World::Height-2)continue;const int n=y*N+x;if(from[size_t(n)]>=0)continue;
   const Vec2 to=centre(n);const float close=length(to-quarry);if(close<2.4f||(close<4.4f&&dot(to-quarry,back)<close*.2f))continue;   // not past their nose
   if(std::fabs(m_world.supportBelow(to.x,to.y,e.z+.3f)-e.z)>.3f||!m_world.fits(to.x,to.y,e.z+.03f,e.hull(),false))continue;
   const Vec2 half=(at+to)*.5f;if(!m_world.fits(half.x,half.y,e.z+.03f,e.hull(),false))continue;
   from[size_t(n)]=short(c);steps[size_t(n)]=short(steps[size_t(c)]+1);open.push_back(n);}}
 if(best<0){e.roundRest=2.f;return false;}
 for(int c=best;c!=start;c=from[size_t(c)])e.round.insert(e.round.begin(),centre(c));
 e.roundFor=quarry;e.roundLeft=3.f+float(e.round.size())/std::max(1.f,creatureTraits(e.kind).speed)*1.6f;
 goal=e.round.front();goalZ=e.z;e.repathTimer=0;return true;
}
// Called where the trail goes cold: it is standing where it last knew somebody to be, and they are not there. True: it
// has thought of somewhere else to look, and is off.
bool Game::creatureHunch(Enemy& e){
 const AiAgent* ai=nullptr;for(const auto& a:m_aiAgents)if(a.learns>0&&a.level==m_level&&a.contains(e.pos.x,e.pos.y,e.z)){ai=&a;break;}
 if(!ai)return false;
 // At the doors of a locker it came to try. Whether it bothers to open them is down to how often that has paid.
 if(e.hunchLocker>=0){const int index=e.hunchLocker;e.hunchLocker=-1;const auto& f=m_world.fixtures()[size_t(index)];
  const unsigned toss=unsigned(m_elapsed*37.f)+unsigned(index)*7919u;
  if(length(e.pos-mouth(f,.7f))<1.1f&&toss*2654435761u%100u<unsigned(habit(*ai,Habit::Hides))){
   if(hiddenLocker()==index&&!captured()&&!dead()){e.lockerHunt=index+1;enemySound(e,0,.9f);return true;}
   for(const auto& p:players())if(!p.local&&p.alive()&&p.level==m_level&&playerHidden(p)&&length(p.body->pos-f.position)<.9f){hurtPlayer(p,creatureTraits(e.kind).damage,e.pos,false);e.lastKnown=p.body->pos;e.awareness=std::max(e.awareness,8.f);}
   animateLockerDoor(m_level,index,LockerMotion::Knock);SoundEvent bang{Sound::LockerBang,mouth(f,0),.8f,.94f,true,14,e.z+1.2f};bang.aiRadius=-1;m_sounds.push_back(bang);}}
 const int runs=habit(*ai,Habit::Runs),creeps=habit(*ai,Habit::Creeps),hides=habit(*ai,Habit::Hides);
 if(e.hunches>=1+std::max({runs,creeps,hides})/35)return false;
 float best=24;Vec2 to{};float toZ=e.z;int locker=-1;
 auto offer=[&](float score,Vec2 at,int box){if(score<=best||at.x<.6f||at.y<.6f||at.x>World::Width-.6f||at.y>World::Height-.6f||length(at-e.pos)<1.2f)return;
  const float z=m_world.supportBelow(at.x,at.y,e.z+.6f);if(std::fabs(z-e.z)>2.6f||!m_world.fits(at.x,at.y,z+.03f,e.hull(),false))return;best=score;to=at;toZ=z;locker=box;};
 // They hide: the nearest box they could be in that it has not had a look at.
 if(lockerHunter(e.kind)&&hides>0)for(size_t i=0;i<m_world.fixtures().size();++i){const auto& f=m_world.fixtures()[i];if(!hidingFixture(f)||int(i)==e.hunchTried[0]||int(i)==e.hunchTried[1])continue;
  const float d=length(f.position-e.lastKnown);if(d<9)offer(float(hides)*1.2f-d*4.f,mouth(f,.7f),int(i));}
 // They run: they are further on by now, the way they were going.
 if(runs>30&&length(e.hunchTrail)>1.5f){const Vec2 way=normalized(e.hunchTrail);for(float d:{9.f,7.f,5.f,3.5f}){const Vec2 at=e.lastKnown+way*d;const float was=best;offer(float(runs)-(9-d)*2.f,at,-1);if(best>was)break;}}
 // They creep: they have not gone far. The corner they like, then the corner next to this one.
 if(creeps>30){for(const char* where:{"_nook","_haunt"})if(const int patch=state(note(*ai,where))-1;patch>=0){const Vec2 at{(float(patch%6)+.5f)*Patch,(float(patch/6)+.5f)*Patch};if(length(at-e.lastKnown)<11)offer(float(creeps)*.8f-length(at-e.lastKnown)*2.f,at,-1);}
  for(int k=0;k<6;++k){const float a=float((k*5+e.hunches*2)%6)*kPi/3+e.heading;const Vec2 at=e.lastKnown+Vec2{std::cos(a),std::sin(a)}*3.2f;offer(float(creeps)*.7f-float(k),at,-1);}}
 if(best<=24)return false;
 ++e.hunches;if(locker>=0){e.hunchTried[1]=e.hunchTried[0];e.hunchTried[0]=locker;}e.hunchLocker=locker;e.hunchTrail={};
 e.lastKnown=to;e.lastKnownZ=toZ;e.awareness=std::max(e.awareness,5.f+float(creeps)*.05f);e.state=Enemy::State::Investigate;e.repathTimer=0;return true;
}
}
