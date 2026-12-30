// Computer players for a deathmatch, for the evenings when nobody else turns up. A bot is a Slot with no machine at the
// other end of it: the host thinks for it, walks it, and fires its gun through the very same door every guest's shots come
// in by, so nothing downstream (hits, kills, the scoreboard, a guest's screen) can tell the difference. It plays by the
// rules too. It starts with nothing, has to find a gun, has eyes in the front of its head only, hears what is loud, and
// cannot turn faster than somebody with a mouse.
//
// The first ones ran at whoever they saw, stopped, and stood there shooting until one of them fell over. That is exactly
// what Durst et al. found gives a scripted bot away ("Learning to Move Like Professional Counter-Strike Players", 2024:
// it stops on sight, runs at people, dies early, always in the same places). So these look for somewhere to stand when
// they are hurt or empty, make up their minds eight times a second and no faster, and do not all want the same thing.
#include "Match.h"
#include "../game/Game.h"
#include "../game/Combat.h"
#include "../world/CustomCampaign.h"
#include <algorithm>
#include <cmath>
namespace retro::net {
namespace {
constexpr float Hull=Player::StandingHeight,Eye=1.62f,Chest=1.15f;
constexpr const char* BotNames[]={"Tin Opener","Mrs Doyle","Slack Bolt","Uncle Voltage","Pit Canary","Nine Fingers","Damp Match","Kettle","Lost Property","Sump","Old Reliable","Night Bus","Borrowed Drill","Third Shift","Wet Paint"};
float wrapped(float a){while(a>kPi)a-=2*kPi;while(a<-kPi)a+=2*kPi;return a;}
}
float Match::botDice(Bot& b){b.seed=b.seed*1664525u+1013904223u;return float((b.seed>>8)&0xffffu)/65535.f;}
// As many as were asked for, and never in the way of a person: one steps out for everybody who joins a full house.
void Match::keepBots(){
 int people=0,bots=0,last=-1;for(int i=0;i<MaxSlots;++i){const auto& s=m_slots[size_t(i)];if(!s.used)continue;if(s.bot)++bots,last=i;else ++people;}
 const int most=m_mode==Mode::Deathmatch?MaxSlots-1:m_game.crewRule()?0:MatesMost;   // (a crew is paid by the head)
 const int want=std::clamp(std::min(m_botsWanted,m_maxPlayers-people),0,most);
 if(bots>want&&last>=0){m_slots[size_t(last)]=Slot{};m_bots.erase(last);m_rosterDirty=true;return;}
 if(bots>=want)return;
 int i=-1;for(int k=MaxSlots-1;k>=0&&i<0;--k)if(!m_slots[size_t(k)].used)i=k;if(i<0)return;   // from the far end, out of the way of a guest's old number
 auto& s=m_slots[size_t(i)];s=Slot{};s.used=s.ready=s.bot=true;s.peer="bot:"+std::to_string(i);s.name=BotNames[size_t(i*7+m_round)%std::size(BotNames)];s.character=i%3;s.pingMs=0;
 Bot b;b.seed=unsigned(i)*7919u+unsigned(m_clock*1000)+17u;m_bots[i]=b;respawn(i);m_rosterDirty=true;
}
// A straight look from one place to another across whichever maps lie between.
bool Match::botSees(int level,Point3 from,Point3 to)const{
 const World* w=worldOf(level);if(!w)return false;const Vec2 o=origin(level);const float span=std::sqrt((to.x-from.x)*(to.x-from.x)+(to.y-from.y)*(to.y-from.y));
 const int steps=std::max(1,int(std::ceil(span/6)));Point3 a=from;int on=level;
 for(int i=1;i<=steps;++i){const Point3 b=from+(to-from)*(float(i)/float(steps));const Vec2 q=origin(on);const World* here=worldOf(on);if(!here)return false;
  const int next=levelAt({b.x,b.y},on);
  if(!here->rayClear({a.x-q.x,a.y-q.y},a.z,{b.x-q.x,b.y-q.y},b.z,true,true,false,true))return false;
  if(next>=0&&next!=on){const Vec2 r=origin(next);const World* there=worldOf(next);if(!there||!there->rayClear({a.x-r.x,a.y-r.y},a.z,{b.x-r.x,b.y-r.y},b.z,true,true,false,true))return false;on=next;}
  a=b;}
 (void)o;const Vec2 home=origin(m_game.level());return m_game.smokeThrough({from.x-home.x,from.y-home.y},from.z,{to.x-home.x,to.y-home.y},to.z)>Game::SmokeBlind;
}
// One step of the way there. Inside a map the guards' own graph knows it; between maps, the gap in the wall they share.
bool Match::botWay(int slot,Bot& b,int level,Point3 goal,Vec2& step){
 Game& g=m_game;const auto& me=m_slots[size_t(slot)].latest;const Vec2 o=origin(me.level),here{me.world.x-o.x,me.world.y-o.y};
 Vec2 aim{goal.x-o.x,goal.y-o.y};float aimZ=goal.z;Bot::Gate* through=nullptr;std::vector<Bot::Gate>* gates=nullptr;
 if(level!=me.level){   // breadth first over the arena's maps, then make for the nearest place the two of them are open to each other
  const int n=g.chunkCount();std::vector<int> from(size_t(n),-1);std::vector<int> queue{level};from[size_t(level)]=level;
  for(size_t h=0;h<queue.size()&&from[size_t(me.level)]<0;++h)for(int l=0;l<n;++l)if(from[size_t(l)]<0&&std::fabs(length(origin(l)-origin(queue[h]))-24)<.1f&&worldOf(l)){from[size_t(l)]=queue[h];queue.push_back(l);}
  const int next=from[size_t(me.level)];if(next<0)return false;const Vec2 way=(origin(next)-o)*(1/24.f);const World *a=worldOf(me.level),*c=worldOf(next);if(!a||!c)return false;
  auto& gate=b.gates[{me.level,next}];gates=&gate;
  // Every floor of it. (Worked out from wherever the first one through happened to be standing, this once sent the ground
  // floor to a gap nine feet over its head.)
  if(gate.empty()){gate.push_back({{-1,-1},0,1e9f});for(float t=.6f;t<23.5f;t+=.4f){const Vec2 in{way.x>0?23.6f:way.x<0?.4f:t,way.y>0?23.6f:way.y<0?.4f:t},out=in+way*.8f-way*24.f;
    float f=1e9f;for(float top=14;top>-4;top-=1.7f){const float at=a->supportBelow(in.x,in.y,top);if(at<-90||std::fabs(at-f)<.05f)continue;f=at;const float k=c->supportBelow(out.x,out.y,f+.5f);
     if(std::fabs(f-k)<.5f&&a->fits(in.x,in.y,f+.02f,Hull,false)&&c->fits(out.x,out.y,k+.02f,Hull,false))gate.push_back({in,f,0});}}}
  float best=1e9f;for(auto& p:gate)if(p.shut<m_clock)if(const float d=length(p.at-here)+4*std::fabs(p.z-me.world.z);d<best){best=d;through=&p;}
  if(!through)return false;aim=through->at;aimZ=through->z;if(best<.5f){step=way;return true;}
 }
 if(length(aim-here)<.15f){step={};return true;}
 if(!g.chunkResident(me.level)||!g.advanceNavGraph(me.level,Hull,768)){step=normalized(aim-here);return true;}
 // A shut door is a way through to anybody with hands. (Told the truth about it, the graph calls the room a box, and whoever
 // was born in there walks into the wall until the match is over.)
 const World& w=g.friendlyWorld(me.level);std::vector<char> hands(w.doors().size(),0);for(size_t i=0;i<hands.size();++i)hands[i]=!g.doorLocked(w.doors()[i]);
 const World::DoorPlan plan(w,hands);const Vec2 at=g.guardGraphWaypoint(me.level,here,me.world.z,aim,aimZ,Hull);step=length(at-here)>.05f?normalized(at-here):normalized(aim-here);
 // The graph says `aim` both when it can walk there and when it has no idea. No idea, for half a second: not that way.
 if(length(at-aim)<.01f&&!g.friendlyWalkSegment(me.level,here,me.world.z,aim,Hull,nullptr)){if(++b.noWay>6){b.noWay=0;if(!through)return false;
   const Bot::Gate no=*through;for(auto& p:*gates)if(length(p.at-no.at)<2.5f&&std::fabs(p.z-no.z)<1)p.shut=m_clock+25;through->shut=std::max(through->shut,m_clock+25);}}
 else b.noWay=0;
 return true;
}
void Match::botHands(Bot& b,int gun){
 if(gun==b.gun)return;
 if(b.gun)b.guns[size_t(b.gun)]={true,b.loaded,b.spare};
 b.gun=gun;const auto& in=b.guns[size_t(gun)];b.loaded=in.loaded;b.spare=in.spare;b.reload=-1;b.burst=0;b.swap=.5f;
}
// Somewhere near enough to run straight to that whoever is shooting cannot see.
bool Match::botCover(int slot,Bot& b,Point3 threat,Point3& spot){
 const auto& me=m_slots[size_t(slot)].latest;const World* w=worldOf(me.level);if(!w)return false;const Vec2 o=origin(me.level),here{me.world.x-o.x,me.world.y-o.y};
 const Vec2 at{threat.x-me.world.x,threat.y-me.world.y};const Vec2 to=normalized(at);float best=1e9f;
 for(int k=0;k<22;++k){const float r=1.6f+6.5f*botDice(b),turn=botDice(b)*2*kPi;const Vec2 d{std::cos(turn),std::sin(turn)},p=here+d*r;if(p.x<.6f||p.y<.6f||p.x>23.4f||p.y>23.4f)continue;
  const float mark=r+std::max(0.f,dot(d,to))*r*1.2f;if(mark>=best)continue;
  const float f=w->supportBelow(p.x,p.y,me.world.z+.4f);if(std::fabs(f-me.world.z)>.5f||!w->fits(p.x,p.y,f+.02f,Hull,true)||!w->rayClear(here,me.world.z+.45f,p,f+.45f))continue;
  if(botSees(me.level,{p.x+o.x,p.y+o.y,f+1.3f},{threat.x,threat.y,threat.z+Eye}))continue;
  best=mark;spot={p.x+o.x,p.y+o.y,f};}
 return best<1e8f;
}
// Somewhere that looks at the same place from another side. Nobody expects the other door.
bool Match::botAngle(int slot,Bot& b,Point3 on,int level,Point3& spot){
 const auto& me=m_slots[size_t(slot)].latest;const World* w=worldOf(level);if(!w)return false;const Vec2 o=origin(level),mid{on.x-o.x,on.y-o.y},from=normalized(Vec2{me.world.x-on.x,me.world.y-on.y});
 for(int k=0;k<14;++k){const float r=3.5f+6*botDice(b),turn=botDice(b)*2*kPi;const Vec2 d{std::cos(turn),std::sin(turn)},p=mid+d*r;if(dot(d,from)>.35f||p.x<.8f||p.y<.8f||p.x>23.2f||p.y>23.2f)continue;
  const float f=w->supportBelow(p.x,p.y,on.z+.5f);if(std::fabs(f-on.z)>1.2f||!w->fits(p.x,p.y,f+.02f,Hull,false)||!botSees(level,{p.x+o.x,p.y+o.y,f+Eye},{on.x,on.y,on.z+Chest}))continue;
  spot={p.x+o.x,p.y+o.y,f};return true;}
 return false;
}
// How good a gun is at that distance, to somebody holding it.
static float botGunWorth(int gun,float gap){
 switch(gun){case 1:return gap<5?1.f:gap<9?.62f:gap<13?.25f:.04f;case 2:return gap<6?.5f:gap<22?.62f:.4f;case 3:return gap<9?.92f:gap<15?.5f:.16f;case 4:return gap<5?.42f:gap<11?.68f:1.f;}
 return 0;
}
// One frame on its legs: what it can step on, round, or open. The same for the ones who want you dead and the ones who do not.
Vec2 Match::botStride(Bot& b,NetPlayerState& st,const World& w,Vec2 step,float speed,float dt){
 Game& g=m_game;const Vec2 o=origin(st.level),here{st.world.x-o.x,st.world.y-o.y};b.step=dt;
 {const Vec2 change=(length(step)>.1f?step*speed:Vec2{})-b.pace;const float most=26*dt,size=length(change);b.pace=size>most?b.pace+change*(most/size):b.pace+change;}   // people have weight
 const float tall=b.crouch?Player::CrouchedHeight:Hull;const bool air=b.fall>0||!st.grounded;
 const auto clear=[&](Vec2 p,float feet){return w.fits(p.x,p.y,feet+.02f,tall,true);};
 Vec2 moved{};const float going=length(b.pace);
 if(going>.15f){const float travel=going*dt;const Vec2 ahead=b.pace*(1/going);const bool edge=here.x+ahead.x*.3f<0||here.y+ahead.y*.3f<0||here.x+ahead.x*.3f>24||here.y+ahead.y*.3f>24;
  for(const float turn:{0.f,.6f,-.6f,1.2f,-1.2f}){const float c=std::cos(turn),q=std::sin(turn);const Vec2 way{ahead.x*c-ahead.y*q,ahead.x*q+ahead.y*c},to=here+way*travel;
   const float under=w.supportBelow(std::clamp(to.x,.01f,23.99f),std::clamp(to.y,.01f,23.99f),st.world.z+.23f);
   if(edge){const float at=g.friendlySupportAt(st.level,to,st.world.z+.24f);if(!g.friendlyBodyFits(st.level,to,std::max(at,st.world.z)+.02f,tall))continue;}   // where two maps meet, both of them get a say
   else if(under-st.world.z>.24f||st.world.z-under>2.4f||!clear(to,std::max(under,st.world.z)))continue;
   moved=way*travel;break;}
  if(moved.x==0&&moved.y==0){b.side=b.side==2?2:-b.side;b.strafe=std::max(b.strafe,.25f);
   for(size_t i=0;i<w.doors().size();++i){const auto& d=w.doors()[i];if(d.open<.9f&&!d.opening&&!d.broken&&length(d.centre()-here)<1.4f&&!g.doorLocked(d))g.friendlyWorld(st.level).setDoor(int(i),d.open,true);}
   const Vec2 over=here+ahead*.55f;if(!air&&b.stuck>.25f&&over.x>0&&over.y>0&&over.x<24&&over.y<24&&w.fits(over.x,over.y,st.world.z+.92f,Hull,true)&&w.fits(here.x,here.y,st.world.z+.92f,Hull,true))b.fall=5.4f;}}   // over it, then
 st.world.x+=moved.x;st.world.y+=moved.y;st.velocity=dt>0?moved*(1/dt):Vec2{};
 return moved;
}
void Match::botFeet(int slot,Bot& b,NetPlayerState& st,const World*& w){
 const float dt=b.step,tall=b.crouch?Player::CrouchedHeight:Hull;
 // ----- Feet on something. The map it is on is whichever one is under them -----
 if(const int on=levelAt({st.world.x,st.world.y},st.level);on>=0&&on!=st.level&&worldOf(on)){st.level=on;w=worldOf(on);b.route=0;}
 {const Vec2 q=origin(st.level);const float floor=w->supportBelow(st.world.x-q.x,st.world.y-q.y,st.world.z+.24f);
  if(b.fall>0&&w->fits(st.world.x-q.x,st.world.y-q.y,st.world.z+b.fall*dt+.02f,tall,true)){st.world.z+=b.fall*dt;b.fall-=14*dt;st.grounded=false;}
  else if(st.world.z<=floor+.02f){st.world.z=floor;b.fall=0;st.grounded=true;}
  else{b.fall=std::min(0.f,b.fall)-14*dt;st.world.z=std::max(floor,st.world.z+b.fall*dt);st.grounded=st.world.z<=floor+.02f;}
  if(st.world.z<-60)registerDeath(slot,-1,0);}
}
void Match::driveBot(int slot,float dt){
 using Plan=Bot::Plan;using K=Pickup::Kind;
 Game& g=m_game;auto& s=m_slots[size_t(slot)];Bot& b=m_bots[slot];
 if(!s.alive||!s.haveState||!s.spawned){   // dead people keep their temper and nothing else
  Bot fresh;fresh.seed=b.seed;fresh.gates=std::move(b.gates);fresh.shunUntil=std::move(b.shunUntil);fresh.missed=std::move(b.missed);fresh.visited=std::move(b.visited);b=std::move(fresh);
  return;}
 if(b.nerve<0){std::uint32_t h=2166136261u;for(const char c:s.name)h=(h^std::uint8_t(c))*16777619u;b.nerve=.15f+.8f*float(h>>8&255)/255.f;b.patience=float(h>>16&255)/255.f;}
 if(m_over)return;
 NetPlayerState st=s.latest;const World* w=worldOf(st.level);if(!w)return;const Vec2 o=origin(st.level);const Vec2 here{st.world.x-o.x,st.world.y-o.y};
 const Point3 eye{st.world.x,st.world.y,st.world.z+(st.crouched?1.02f:Eye)};const float skill=float(std::clamp(m_botSkill,0,2))*.5f;
 const auto flat=[&](Point3 p){return length(Vec2{p.x-st.world.x,p.y-st.world.y});};
 const auto lose=[&](Point3 at,int level,Vec2 going,float memory){b.lastSeen=at;b.lastLevel=level;b.lastVelocity=going;b.away=memory;};
 // ----- What it can see and hear. Ten times a second, each on its own beat. Seeing takes a moment: longer out of the
 // corner of the eye, longer far off, hardly any for the one it is already busy with -----
 if((b.look-=dt)<=0){const float beat=.1f;b.look=beat+.02f*botDice(b);int found=-1,crowd=0;float best=1e9f;
  for(int i=0;i<MaxSlots;++i){auto& sure=b.noticed[size_t(i)];const auto& q=m_slots[size_t(i)];if(i==slot||!q.used||!q.alive||!q.spawned||!q.haveState){sure=0;continue;}
   const auto& them=q.latest;const Point3 to{them.world.x,them.world.y,them.world.z+(them.prone?.3f:them.crouched?.8f:Chest)};const float far=length(Vec2{to.x-eye.x,to.y-eye.y}),going=length(them.velocity);
   const float off=std::fabs(wrapped(std::atan2(to.y-eye.y,to.x-eye.x)-st.angle));
   const bool bang=m_clock-q.lastShotAt<.25f&&far<30,steps=them.grounded&&!them.crouched&&far<(going>4.4f?10.f:going>2.5f?4.5f:0.f);
   if((bang||steps)&&b.target<0&&b.heardAt<m_clock-.8f&&b.seenAt<m_clock-1){   // knows about where it came from, not who, and not exactly
    b.heardAt=m_clock;const float vague=far*.16f;lose({them.world.x+(botDice(b)-.5f)*vague,them.world.y+(botDice(b)-.5f)*vague,them.world.z},them.level,{},bang?6.f:4.f);}
   const bool open=far<=48&&(off<.96f||far<1.4f)&&botSees(st.level,eye,to);
   if(!open){sure=std::max(0.f,sure-beat*(i==b.target?2.2f:1.2f));if(sure<=.55f||i!=b.target)continue;}   // (gone behind a post for an instant is not gone)
   else{const float moment=(.4f-.17f*skill)*(off>.5f?1.8f:1.f)*(far>25?1.7f:far>14?1.2f:1.f)*(going<.4f?1.35f:1.f)*(i==b.target||m_clock-b.seenAt<2?.45f:1.f);sure=std::min(1.f,sure+beat/std::max(.06f,moment));}
   if(sure<.99f&&i!=b.target)continue;if(open)++crowd;
   const float mark=far-(i==b.target?4.f:0.f)-(i==b.hitBy&&m_clock-b.hitAt<2?5.f:0.f);if(mark<best){best=mark;found=i;}}
  b.crowd=crowd;
  if(found>=0){const auto& them=m_slots[size_t(found)].latest;
   if(found!=b.target){b.target=found;   // a hand thrown at a new target lands near it, not on it, and nearer the shorter the throw
    const float thrown=std::fabs(wrapped(std::atan2(them.world.y-st.world.y,them.world.x-st.world.x)-st.angle));const float miss=(.22f-.12f*skill)*std::min(1.2f,thrown+.12f);b.offYaw=(botDice(b)*2-1)*miss;b.offPitch=(botDice(b)*2-1)*miss*.4f;}
   b.seenAt=m_clock;lose(them.world,them.level,them.velocity,5+4*b.patience);}
  else b.target=-1;
 }
 if(b.hitAt==m_clock||(b.hitAt>m_clock-.3f&&b.target<0&&b.hitBy>=0&&b.away<5)){const auto& q=m_slots[size_t(b.hitBy)];if(q.used&&q.haveState){const float vague=flat(q.latest.world)*.12f;lose({q.latest.world.x+(botDice(b)-.5f)*vague,q.latest.world.y+(botDice(b)-.5f)*vague,q.latest.world.z},q.latest.level,{},5);b.glanceFor=0;}}
 b.health=s.health;b.away-=dt;b.cool-=dt;b.swap-=dt;
 const bool sees=b.target>=0;
 const Vec2 enemy=sees?Vec2{m_slots[size_t(b.target)].latest.world.x-st.world.x,m_slots[size_t(b.target)].latest.world.y-st.world.y}:Vec2{};const float gap=length(enemy);
 const auto capacity=[&](int gun){return playerWeaponDef(WeaponId(std::max(1,gun))).cycle.tubeCapacity;};
 const auto rounds=[&](int gun){return gun==b.gun?b.loaded+b.spare:b.guns[size_t(gun)].have?b.guns[size_t(gun)].loaded+b.guns[size_t(gun)].spare:0;};
 const auto owns=[&](int gun){return gun==b.gun||b.guns[size_t(gun)].have;};
 bool dry=true;for(int k=1;k<=4;++k)dry&=rounds(k)<=0;
 // ----- What is lying about -----
 const auto gunOf=[](K k){return k==K::Shotgun?1:k==K::Handgun?2:k==K::MachinePistol?3:k==K::Sniper?4:0;};
 const auto ammoOf=[](K k){return k==K::Ammo?1:k==K::HandgunAmmo?2:k==K::MacAmmo?3:k==K::SniperAmmo?4:0;};
 const auto worth=[&](const Pickup& p){if(!p.active)return 0.f;if(p.kind==K::Health)return s.health<88?(100-s.health)*1.1f:0.f;
  if(const int gun=gunOf(p.kind)){if(dry)return gun==2?85.f:110.f;if(!owns(gun))return gun==2?14.f:34.f;return rounds(gun)<capacity(gun)?16.f:0.f;}
  if(const int gun=ammoOf(p.kind);gun&&owns(gun)&&gun!=0)return rounds(gun)<=0?60.f:rounds(gun)<capacity(gun)*2?22.f:rounds(gun)<capacity(gun)*4?5.f:0.f;return 0.f;};
 for(auto& p:g.chunkPickupsMutable(st.level)){if(length(p.pos-here)>.75f||worth(p)<=0)continue;const float pz=p.z>-999?p.z:w->floorHeight(p.pos.x,p.pos.y);if(std::fabs(pz-st.world.z)>1.4f)continue;
  if(p.kind==K::Health)s.health=std::min(100.f,s.health+35);
  else if(const int gun=gunOf(p.kind)){if(!owns(gun)){b.guns[size_t(gun)]={true,capacity(gun),capacity(gun)};if(!b.gun)botHands(b,gun);}else if(gun==b.gun)b.spare+=capacity(gun);else b.guns[size_t(gun)].spare+=capacity(gun);}
  else{const int kind=ammoOf(p.kind);const int amount=playerWeaponDef(WeaponId(kind)).cycle.pickupAmount;if(kind==b.gun)b.spare+=amount;else b.guns[size_t(kind)].spare+=amount;}
  p.active=false;b.goal=false;b.think=0;break;}
 // ----- Which one is in its hands. An empty gun in a fight is swapped, not reloaded, if there is another -----
 if(b.swap<=0&&b.gun){const float range=sees?gap:b.away>0?std::clamp(flat(b.lastSeen),4.f,16.f):7.f;int pick=b.gun;const auto value=[&](int k){const int in=k==b.gun?b.loaded:b.guns[size_t(k)].loaded;return rounds(k)<=0?0.f:botGunWorth(k,range)*(in>0?1.f:sees?.25f:.8f);};
  float top=value(b.gun)*(b.burst>0?3.f:1.45f)+.02f;for(int k=1;k<=4;++k)if(k!=b.gun&&b.guns[size_t(k)].have)if(const float v=value(k);v>top){top=v;pick=k;}
  if(pick!=b.gun)botHands(b,pick);}
 // ----- Making up its mind: eight times a second, which is as often as people do -----
 if((b.think-=dt)<=0){b.think=.125f;
  const bool empty=b.gun&&(b.reload>=0||b.loaded<=0),hurt=s.health<26+26*(1-b.nerve);
  const auto go=[&](Plan p,Point3 at,int level){b.plan=p;b.goal=true;b.fetching=false;b.goalSpot=-1;b.goalAt=at;b.goalLevel=level;b.route=0;};
  const auto shop=[&](float least){float best=least;int item=-1,on=0;Point3 at{};for(int l=0;l<g.chunkCount();++l){const World* q=worldOf(l);if(!q)continue;const Vec2 lo=origin(l);
    for(const auto& p:g.chunkPickups(l)){const float v=worth(p);if(v<=0)continue;const int id=int(&p-g.chunkPickups(l).data());if(const auto no=b.shunUntil.find({l,id});no!=b.shunUntil.end()&&no->second>m_clock)continue;
     const Point3 where{p.pos.x+lo.x,p.pos.y+lo.y,0};float mark=v/(3+flat(where)+(l==st.level?0.f:5.f));if(b.fetching&&b.goalItem==id&&b.goalLevel==l)mark*=1.5f;
     if(mark>best){best=mark;item=id;on=l;at={where.x,where.y,q->supportBelow(p.pos.x,p.pos.y,(p.z>-999?p.z:q->floorHeight(p.pos.x,p.pos.y))+.1f)};}}}
   if(item<0)return false;if(b.plan!=Plan::Shop||b.goalItem!=item||b.goalLevel!=on||!b.goal){go(Plan::Shop,at,on);b.goalItem=item;b.fetching=true;}return true;};
  const auto wander=[&]{
   if(b.plan!=Plan::Roam||!b.goal||flat(b.goalAt)<1.4f){   // a walk: of four places, the one it has not been to for longest
    if(b.goalSpot>=0)b.visited[b.goalSpot]=m_clock;if(m_spawns.empty())buildSpawns();
    if(!m_spawns.empty()){int pick=-1;float oldest=-1e9f;for(int k=0;k<4;++k){const int i=std::min(int(m_spawns.size())-1,int(botDice(b)*float(m_spawns.size())));const auto v=b.visited.find(i);
       const float mark=(v==b.visited.end()?90.f:std::min(90.f,m_clock-v->second))+std::min(25.f,flat(m_spawns[size_t(i)].world));if(mark>oldest&&flat(m_spawns[size_t(i)].world)>2){oldest=mark;pick=i;}}
     if(pick>=0){go(Plan::Roam,m_spawns[size_t(pick)].world,m_spawns[size_t(pick)].level);b.goalSpot=pick;}}
    // Now and then one of the mapmaker's own points instead. They are there because something is.
    if(botDice(b)<.4f){int seen=0;for(int l=0;l<g.chunkCount();++l)if(const World* q=worldOf(l))for(int i=0;i<int(q->decisions().size());++i){const auto& d=q->decisions()[size_t(i)];const auto no=b.pondered.find({l,i});if(!(d.who&Decision::Players)||(no!=b.pondered.end()&&no->second>m_clock))continue;
       if(botDice(b)*float(++seen)<=1){const Vec2 lo=origin(l);go(Plan::Roam,{d.position.x+lo.x,d.position.y+lo.y,d.z},l);}}}}};
  const bool hiding=b.plan==Plan::Hide&&m_clock<b.until;Point3 spot;
  // Somebody put a point down here and said what there is to do from it. It has had a look at the list.
  if(b.plan!=Plan::Told)b.choice=-1;
  const World* cw=b.choice>=0?worldOf(b.choiceLevel):nullptr;if(!cw||b.choice>=int(cw->choices().size()))b.choice=-1;
  const auto done=[&]{b.choice=-1;b.choiceThere=false;b.plan=Plan::Roam;b.goal=false;};
  if(b.choice>=0){const auto& c=cw->choices()[size_t(b.choice)];
   if(!b.choiceThere&&(c.what==Choice::Do::Look||(flat(b.goalAt)<.55f&&st.level==b.choiceLevel))){b.choiceThere=true;b.goal=false;b.until=m_clock+c.seconds;if(c.sets)g.setState(c.sets,1);}
   if((b.choiceThere&&m_clock>=b.until)||(!b.choiceThere&&!b.goal))done();}
  if(b.choice<0&&!sees&&!(dry&&b.fetching)&&!hiding&&!(b.plan==Plan::Shop&&s.health<35))if(const int at=w->decisionNear(here,st.world.z,Decision::Players);at>=0)if(auto& next=b.pondered[{st.level,at}];next<=m_clock){next=m_clock+w->decisions()[size_t(at)].again;
    if(const int pick=w->decide(at,s.health<45,b.away>0,botDice(b),[&](StateId id){return g.state(id);});pick>=0){const auto& c=w->choices()[size_t(pick)];
     if(c.what==Choice::Do::Leave){if(c.sets)g.setState(c.sets,1);}
     else{go(Plan::Told,{c.position.x+o.x,c.position.y+o.y,c.z},st.level);b.choice=pick;b.choiceLevel=st.level;b.choiceThere=false;}}}
  if(b.choice>=0&&!sees){}
  // Empty, and nothing to be had. It used to stop dead here and wait to be shot, which is honest but does not look like much.
  else if(dry){if(!hiding&&!shop(0)){if(sees&&gap>4&&m_clock>b.hideAgain&&botCover(slot,b,b.lastSeen,spot)){go(Plan::Hide,spot,st.level);b.until=m_clock+2;b.hideAgain=b.until+4;}else wander();}}
  else if(sees){
   if(!hiding){if((empty||(hurt&&gap>3.5f)||(b.crowd>1&&b.nerve<.7f))&&m_clock>b.hideAgain&&botCover(slot,b,b.lastSeen,spot)){go(Plan::Hide,spot,st.level);b.until=m_clock+1.6f+2.2f*b.patience;b.hideAgain=b.until+2.5f+3*b.nerve;}
    else go(Plan::Fight,b.lastSeen,b.lastLevel);}}
  else if(hiding){if(s.health<70&&b.reload<0&&b.loaded>0&&shop(2.2f)){}}
  else if(b.away>0){
   if(b.plan==Plan::Fight||b.plan==Plan::Roam||b.plan==Plan::Shop||b.plan==Plan::Hide){
    // Lost them. Go after them, wait for them, or come round the other way: it depends who you ask.
    const Point3 guess{b.lastSeen.x+b.lastVelocity.x*.7f,b.lastSeen.y+b.lastVelocity.y*.7f,b.lastSeen.z};const float r=botDice(b),wait=(b.gun==4?.55f:.12f)+.3f*b.patience+(hurt?.2f:0.f);
    if(s.health<55&&shop(1.6f)){}
    else if(r<wait&&flat(b.lastSeen)<22){go(Plan::Hold,st.world,st.level);b.until=m_clock+1.2f+2.6f*b.patience;}
    else if(r<wait+.28f&&botAngle(slot,b,b.lastSeen,b.lastLevel,spot))go(Plan::Flank,spot,b.lastLevel);
    else go(Plan::Hunt,b.nerve>.35f?guess:b.lastSeen,b.lastLevel);}
   else if(b.plan==Plan::Hold&&m_clock>b.until)go(Plan::Hunt,b.lastSeen,b.lastLevel);
   else if((b.plan==Plan::Hunt||b.plan==Plan::Flank)&&(!b.goal||flat(b.goalAt)<1.3f)){if(b.plan==Plan::Flank)go(Plan::Hunt,b.lastSeen,b.lastLevel);else{b.away=0;b.glanceFor=0;b.glance=0;}}}
  else if(!shop((b.fetching?.5f:1)*(b.gun==0||s.health<55?.9f:2.3f))){
   wander();}
 }
 // ----- Legs. A thing it cannot get to is left alone, for longer each time it tries. (Some of them are on a shelf. Some
 // of them are on the roof. The first version stood under the roof one all night, looking up.) -----
 const auto giveUp=[&]{if(b.fetching){int& times=b.missed[{b.goalLevel,b.goalItem}];b.shunUntil[{b.goalLevel,b.goalItem}]=m_clock+20*float(1<<std::min(4,times++));}
  if(b.goalSpot>=0)b.visited[b.goalSpot]=m_clock;b.stuck=0;b.goal=b.fetching=false;b.goalSpot=-1;b.way={};b.think=0;if(b.target<0){b.away=0;b.plan=Plan::Roam;}};
 if(b.fetching&&b.goal&&b.goalLevel==st.level&&flat(b.goalAt)<.4f)giveUp();   // it is right here, and it is not here
 if((b.route-=dt)<=0){b.route=.08f;b.way={};if(b.goal&&flat(b.goalAt)>.35f&&!botWay(slot,b,b.goalLevel,b.goalAt,b.way))giveUp();}
 Vec2 step=b.goal?b.way:Vec2{};bool run=true;b.crouch=false;
 if(b.goal&&flat(b.goalAt)<.35f)step={};
 if(b.plan==Plan::Fight&&sees&&!dry){
  const float likes=b.gun==1?3.2f:b.gun==3?6.f:b.gun==4?17.f:10.f;const Vec2 at=normalized(enemy),side{-at.y,at.x};run=false;
  if((b.strafe-=dt)<=0){b.strafe=.22f+.75f*botDice(b)*botDice(b)+.12f;const float r=botDice(b);b.side=r<.12f?0.f:r<.56f?-1.f:1.f;if(gap>9&&b.nerve<.6f&&botDice(b)<.22f)b.side=2;   // 2: goes down on a knee for this one
   if(gap<7&&b.gun!=4&&st.grounded&&botDice(b)<.05f+.12f*b.nerve)b.fall=5.4f;}
  if(b.side==2){b.crouch=true;step={};}
  else if(gap>likes+3)step=normalized(step+side*(b.side*.65f)),run=gap>likes+9&&b.gun==1;
  else step=normalized(side*b.side+at*(gap<likes-1.5f?-.75f:gap>likes+1?.45f:0.f));
  if(b.gun==4&&b.cool<.3f&&gap>7)step={};   // stands still for the shot: it only gets the one
 }else if(dry&&sees&&gap<3.5f){step=normalized(enemy);}
 else if(b.choice>=0&&worldOf(b.choiceLevel)){const auto what=worldOf(b.choiceLevel)->choices()[size_t(b.choice)].what;run=what==Choice::Do::Run||what==Choice::Do::Hide;if(b.choiceThere)step={},b.crouch=what==Choice::Do::Hide;}
 else if(b.plan==Plan::Hold)step={};
 else if(b.plan==Plan::Hunt||b.plan==Plan::Flank)run=flat(b.lastSeen)>7+5*(1-b.nerve);   // quietly, the last of it
 else if(b.plan==Plan::Hide&&length(step)<.1f)b.crouch=!sees&&b.patience>.4f;
 // Breath, where the map says people have one.
 {const auto* map=w->mapData();const float own=map?map->definition.stamina:-1,base=own>=0?own:m_campaign?m_campaign->multiplayer.stamina:0;if(base>0){if(run&&b.sprint&&length(b.pace)>3.8f)b.breath-=dt/base;else b.breath=std::min(1.f,b.breath+dt/6);if(b.breath<=0)b.sprint=false;else if(b.breath>.5f)b.sprint=true;}else b.sprint=true;}
 const float speed=b.crouch?1.65f:run&&b.sprint?5.4f:3.6f;
 const Vec2 moved=botStride(b,st,*w,step,speed,dt);const float going=length(b.pace);
 const bool wants=length(step)>.1f;
 b.stuck=wants&&length(moved)<speed*dt*.3f?b.stuck+dt:std::max(0.f,b.stuck-dt*2);
 b.track-=dt;if(b.track<=0){if(b.goal&&(wants||b.plan==Plan::Shop||b.plan==Plan::Roam||b.plan==Plan::Hunt)&&length(Vec2{st.world.x-b.was.x,st.world.y-b.was.y})<.8f)b.stuck+=2;b.was={st.world.x,st.world.y};b.track=2;}
 if(b.stuck>1.4f)giveUp();
 botFeet(slot,b,st,w);
 // ----- Eyes. At them; at where they went; or down the way it is going, with a look into whatever it passes -----
 const float travelYaw=going>.4f?std::atan2(b.pace.y,b.pace.x):st.angle;float yaw=travelYaw,pitch=0;bool aiming=false;float aimError=0,wide=1;
 const auto toward=[&](Point3 p,float up){yaw=std::atan2(p.y-st.world.y,p.x-st.world.x);pitch=std::atan2(p.z+up-(st.world.z+(b.crouch?1.02f:Eye)),std::max(.3f,flat(p)));};
 if(sees){aiming=true;NetPlayerState q=m_slots[size_t(b.target)].latest;const float late=.15f-.08f*skill;NetPlayerState then;if(sampleAt(m_slots[size_t(b.target)],m_clock-late,then)){const Vec2 lead=then.velocity*(late*(.55f+.4f*skill));q=then;q.world.x+=lead.x;q.world.y+=lead.y;}
  const float up=(q.prone?.2f:q.crouched?.7f:b.gun==4&&skill>.9f?1.6f:1.08f);toward(q.world,up);
  // The hand: the throw settles onto them, and never quite holds still. Worse on the move, worse the faster they cross.
  const float settle=std::exp(-dt/(.34f-.2f*skill));b.offYaw*=settle;b.offPitch*=settle;
  const Vec2 at=normalized(enemy);const float cross=std::fabs((q.velocity.x-st.velocity.x)*-at.y+(q.velocity.y-st.velocity.y)*at.x)/std::max(1.5f,gap);
  const float shake=(.0185f-.012f*skill)*(1+cross*1.1f+length(st.velocity)*.07f+(st.grounded?0.f:.9f))*(b.gun==4&&length(st.velocity)<.5f?.4f:1.f),keep=std::exp(-dt*5.5f),kick=shake*std::sqrt(1-keep*keep);
  const auto bell=[&]{return (botDice(b)+botDice(b)+botDice(b)-1.5f)*2;};b.shakeYaw=b.shakeYaw*keep+bell()*kick;b.shakePitch=b.shakePitch*keep+bell()*kick*.7f;
  wide=std::atan2(b.gun==1?.42f:.27f,std::max(.5f,gap));}
 else{b.shakeYaw*=.9f;b.shakePitch*=.9f;
  if(b.away>0&&(b.plan==Plan::Hold||b.plan==Plan::Hide||b.plan==Plan::Flank||flat(b.lastSeen)<14||m_clock-b.hitAt<1.2f))toward(b.lastSeen,1.25f);
  else if(b.choiceThere&&b.choice>=0&&worldOf(b.choiceLevel))yaw=worldOf(b.choiceLevel)->choices()[size_t(b.choice)].yaw+std::sin(m_clock*.9f+b.patience*6)*.35f;
  else if((b.glance-=dt)<=0){if(b.glanceFor<=0){   // the most open thing either side that is not the way it is already looking
     float deep=3;b.glanceFor=.3f+.35f*botDice(b);b.glanceYaw=travelYaw;for(const float off:{-2.5f,-1.35f,-.8f,.8f,1.35f,2.5f}){if(std::fabs(off)>2&&botDice(b)>.3f)continue;const float a=travelYaw+off+.3f*(botDice(b)-.5f);float d=1;while(d<15&&here.x+std::cos(a)*d>0&&here.y+std::sin(a)*d>0&&here.x+std::cos(a)*d<24&&here.y+std::sin(a)*d<24&&w->rayClear(here,st.world.z+1.4f,{here.x+std::cos(a)*d,here.y+std::sin(a)*d},st.world.z+1.4f))d+=2.5f;if(d*(.7f+.6f*botDice(b))>deep){deep=d;b.glanceYaw=a;}}}
   yaw=b.glanceYaw;if((b.glanceFor-=dt)<=0)b.glance=.5f+1.7f*botDice(b);}}
 // A wrist, not a turret: it speeds up, it slows down, and it has a fastest.
 {const float stiff=aiming?15+13*skill:8.5f,fastest=aiming?7+8*skill:5.f;const float wantYaw=wrapped(yaw+b.offYaw+b.shakeYaw-st.angle),wantPitch=pitch+b.offPitch+b.shakePitch-st.pitch;
  const auto wrist=[&](float want,float& rate){rate+=(want*stiff*stiff-rate*2*stiff)*std::min(dt,.02f);rate=std::clamp(rate,-fastest,fastest);return rate*dt;};
  st.angle=wrapped(st.angle+wrist(wantYaw,b.turnYaw));st.pitch=std::clamp(st.pitch+wrist(wantPitch,b.turnPitch),-1.45f,1.45f);
  aimError=std::hypot(wrapped(yaw-st.angle),pitch-st.pitch);}
 st.weapon=b.gun;st.crouched=b.crouch;st.prone=false;st.torch=false;st.reloadAge+=dt;
 // ----- Hands. A lull is for topping up; an empty gun is for swearing at -----
 const auto& c=playerWeaponDef(WeaponId(std::max(1,b.gun))).cycle;
 if(b.gun&&b.reload>=0){if((b.reload-=dt)<0){const int take=std::min(b.spare,c.tubeCapacity-b.loaded);b.loaded+=take;b.spare-=take;}}
 else if(b.gun&&b.spare>0&&(b.loaded<=0||(!sees&&m_clock-b.seenAt>1+b.patience&&b.loaded<c.tubeCapacity*.6f))){b.reload=std::max(1.2f,c.reloadTime*(b.gun==1?float(std::max(1,c.tubeCapacity-b.loaded))*.75f:1.f));st.reloadAge=0;b.burst=0;}
 const bool on=sees&&aiming&&b.noticed[size_t(b.target)]>=.99f&&b.swap<=0&&aimError<wide*(1.35f-.25f*skill);
 const Point3 dir{std::cos(st.angle)*std::cos(st.pitch),std::sin(st.angle)*std::cos(st.pitch),std::sin(st.pitch)};
 const float reach=b.gun==1?13.f:b.gun==3?24.f:b.gun==4?60.f:40.f;const bool shot=(on||b.burst>0)&&sees&&b.gun&&b.loaded>0&&b.reload<0&&b.cool<=0&&gap<reach,punch=on&&dry&&b.cool<=0&&gap<1.5f;
 if(shot||punch){
  if(shot){--b.loaded;++st.shots;
   if(c.fullAuto){if(b.burst<=0)b.burst=gap<6?10+int(8*botDice(b)):3+int(5*botDice(b));b.cool=c.fireCooldown;b.offPitch+=.0035f;b.offYaw+=(botDice(b)-.5f)*.012f;if(--b.burst<=0)b.cool=.14f+.24f*botDice(b)*(1.4f-skill*.6f);}
   else b.cool=c.fireCooldown*(1.2f-.12f*skill)+botDice(b)*botDice(b)*.35f*(1.25f-skill*.7f);}
  else b.cool=.62f;
  st.life=s.life;s.latest.world=st.world;s.latest.level=st.level;const Vec2 q=origin(st.level);
  if(shot)s.lastShotAt=m_clock;
  resolveShot(slot,shot?b.gun:0,st.level,{st.world.x-q.x,st.world.y-q.y,st.world.z+(b.crouch?1.02f:Eye)},dir,m_clock,b.seed);if(!s.alive)return;}
 else if(!sees)b.burst=0;
 // ----- And in it goes, like anybody's report -----
 s.lastShots=st.shots;st.life=s.life;st.alive=true;st.health=s.health;s.latest=st;s.acceptedAt=m_clock;
 if(s.history.empty()||s.history.back().t<m_clock)s.history.push_back({m_clock,st});
}
}
