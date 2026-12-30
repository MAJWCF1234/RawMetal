// A man keeping his feet (Balance.h). The knock itself, how far he is slid by it and when it lays him out, is still
// RigidClutter.cpp's; this is what he does about it.
#include "Game.h"
#include "Balance.h"
#include "Stride.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr float Step=1.f/120,High=.95f;   // his weight's height
const float W=std::sqrt(9.81f/High);      // how fast an upside-down pendulum that tall goes over
struct Foot {Vec2 at{},from{},to{};float swing=-1,lift=0;   // swing: 0..1 through the air, below 0 on the floor
 // He balances as if his feet were side by side under him, which is what all of this was tuned on. Nobody stands like
 // that. `off` is from there to where the foot really is: gone when he steps to save himself, back when he steps home.
 Vec2 off{},offFrom{};};
struct Man {
 size_t actor=0;int level=0;Vec2 x{},v{},root{},rootV{};std::array<Foot,2> foot{};int last=1,steps=0;
 float hurt=0,hurtAge=0,hurtFor=0,age=0,still=0,feet=0,walking=0;Point3 wound{};int clutch=1;   // wound: his own frame (right, ahead, up)
 std::array<float,2> out{0,0};std::array<Point3,2> reach{};float wall=0;std::array<Point3,2> onWall{};bool down=false,forced=false,free=false,caught=false;int shift=-1;Vec2 pushed{};float pushAge=9;   // free: a guard, whose place is his own; shift: the foot he is taking his weight off
 balance::Pose pose;
};
struct Down {size_t actor=0;balance::Fall fall;};
struct Unsteady {std::vector<Man> men;std::vector<Down> down;float clock=0;};
float eased(float a,float b,float t){t=std::clamp((t-a)/std::max(b-a,1e-4f),0.f,1.f);return t*t*(3-2*t);}
Vec2 held(Vec2 v,float most){const float l=length(v);return l>most?v*(most/l):v;}
// Nearest point to p on the segment a-b.
Vec2 onto(Vec2 p,Vec2 a,Vec2 b){const Vec2 d=b-a;const float l=lengthSq(d);return l<1e-8f?a:a+d*std::clamp(dot(p-a,d)/l,0.f,1.f);}
}
struct BalanceWork {
 Game& g;Unsteady& u;
 explicit BalanceWork(Game& game):g(game),u(game.m_balance.get<Unsteady>()){}
 static const balance::Fall* fall(const Game& g,size_t actor){const auto* u=g.m_balance.peek<Unsteady>();if(u)for(const auto& d:u->down)if(d.actor==actor)return &d.fall;return nullptr;}
 static Vec2 right(float yaw){return {std::cos(yaw),-std::sin(yaw)};}   // the mesh's +x (Scene3D transform)
 static Vec2 ahead(float yaw){return {std::sin(yaw),std::cos(yaw)};}
 Vec2 home(const Man& m,const ActorPose& p,float scale,int side)const{return m.root+right(p.yaw)*((side?.11f:-.11f)*scale);}
 // How he stands when nobody is shoving him.
 Vec2 own(const Man& m,const ActorPose& p,const ActorTrack& t,int side)const{const auto* st=stride::Enabled?biped::standOf(stride::body(t.visual),p.clip==1?0:p.clip):nullptr;if(!st)return {};
  const Vec2 r=right(p.yaw);return r*(st->x[size_t(side)]*t.scale)+ahead(p.yaw)*(st->z[size_t(side)]*t.scale)-(home(m,p,t.scale/1.75f,side)-m.root);}
 bool standing(size_t i)const{const auto& n=g.m_friendlyActors[i];const auto& t=n.track();return humanActorVisual(t.visual)&&n.pose.clip!=4&&!(t.deadState&&g.state(t.deadState))&&!g.npcIncapacitated(i)&&!g.npcHeld(i)&&!g.npcRising(i);}
 Man& man(size_t i){for(auto& m:u.men)if(m.actor==i)return m;Man m;const auto& n=g.m_friendlyActors[i];m.actor=i;m.level=n.level;m.x=m.root=n.pose.position;const float s=n.track().scale/1.75f;for(int k=0;k<2;++k)m.foot[size_t(k)].at=home(m,n.pose,s,k);
  if(std::array<Vec2,2> at;g.npcFeet(i,at))for(int k=0;k<2;++k)m.foot[size_t(k)].off=held(at[size_t(k)]-m.foot[size_t(k)].at,.5f*s);   // where he had them
  u.men.push_back(m);return u.men.back();}
 // Something to fall over: at his ankle or his shin, where the foot wants to go.
 bool snag(const Man& m,float z,Vec2 from,Vec2 to)const{const World& w=g.chunkWorld(m.level);
  for(const auto& c:g.chunkClutter(m.level)){if(c.broken||c.model<0||c.mass()<2||c.z>z+.25f||c.z+c.height()<z+.1f)continue;for(float t:{.5f,1.f})if(c.footprintContains(from+(to-from)*t))return true;}
  const float floor=w.supportBelow(to.x,to.y,z+.6f);return floor>z+.22f||floor<z-.35f;}
 void floor(size_t actor,Vec2 push,const balance::Pose& pose){auto& n=g.m_friendlyActors[actor];if(g.m_netPropsHost)g.m_netUpsets.push_back({actor,{n.pose.position.x,n.pose.position.y,n.pose.z+1},push,0,true});
  // The lying clip is over before it began: the fall is the ragdoll's, and everything that asks how far down he is hears "down".
  // Unless what knocked him down killed him first. A crate did both in one frame, and no save with him in it would load again.
  if(const StateId dead=n.track().deadState;!dead||!g.state(dead)){
  const float clip=cleanupAnimationDuration(n.track().visual,4);g.setState(g.friendlyKey(actor,"restraint"),1);g.setState(g.friendlyKey(actor,"restraint_ms"),clip>0?std::max(1,int(std::round(clip*1000))):1000);g.setState(g.friendlyKey(actor,"restraint_fraction"),0);
  n.pose.clip=4;n.pose.phase=1;g.saveRestrainedPose(actor);g.windNpc(actor,length(push));}
  std::erase_if(u.down,[&](const Down& d){return d.actor==actor;});u.down.push_back({actor,{g.m_elapsed,push,pose}});
  if(!g.npcLimp(actor))g.m_limpNpcs.push_back(int(actor));
  // Where the game thinks he lies goes the way he does, more or less: a third of a second of it.
  if(const float l=length(push);l>.2f){Game::BodyKnock k;k.level=n.level;k.index=actor;k.velocity=push*(std::sqrt(8*.35f*l)/l);k.time=1;std::erase_if(g.m_bodyKnocks,[&](const auto& o){return !o.enemy&&o.index==actor&&o.level==n.level;});g.m_bodyKnocks.push_back(k);}}
 void lay(Man& m){auto& n=g.m_friendlyActors[m.actor];m.down=true;if(n.track().ai.mode!=ActorAiMode::Guard||g.m_netCreaturesRemote)return;   // (the staff and the scripted get up again: they have lines)
  // Nor by whatever is eating him. Creatures leave a man who is out cold alone, so one bite that tripped him saved his life.
  if(m.hurtFor>0&&m.hurtAge<2.5f&&g.state(g.friendlyKey(m.actor,"hit_kind"))==int(ShotKind::Enemy))return;
  floor(m.actor,m.v,m.pose);}
 void step(Man& m,float dt){auto& n=g.m_friendlyActors[m.actor];const float s=n.track().scale/1.75f,z=n.pose.z;const World& w=g.chunkWorld(m.level);
  m.age+=dt;m.hurtAge+=dt;m.pushAge+=dt;
  // Weak from what he has taken: shorter, slower steps.
  const float health=float(std::max(1,n.track().health)),taken=n.track().damageState?std::clamp(float(g.state(n.track().damageState))/health,0.f,1.f):0.f;
  const float longest=(.78f-.25f*taken)*s,swingTime=.23f+.09f*taken;
  const Vec2 xi=m.x+m.v*(1/W);auto& A=m.foot[0];auto& B=m.foot[1];
  const bool aDown=A.swing<0,bDown=B.swing<0;const Vec2 middle=aDown&&bDown?(A.at+B.at)*.5f:aDown?A.at:B.at;
  // Where he presses on the floor: past where his weight is going, to send it back, as far as his feet reach. Back to the
  // middle of his feet; or, when one of them wants moving, over the other one first (try it: you can't lift the one you're on).
  const Vec2 settle=!(aDown&&bDown)?middle:m.shift>=0?m.foot[size_t(1-m.shift)].at:middle;
  Vec2 press=xi+(xi-settle)*.55f;{const Vec2 on=aDown&&bDown?onto(press,A.at,B.at):middle;press=on+held(press-on,.09f*s);}
  // Walking, it's the walk that puts his feet down, and every stride catches him: he sways, and comes back over them.
  // (Leave him to the pendulum there and nothing catches him: his weight went fourteen metres one way and he the other.)
  const float strides=m.walking;m.v=m.v+(m.x-press)*(W*W*dt*(1-strides))-((m.x-m.root)*30.f+m.v*9.f)*(dt*strides);
  // A wall in reach takes it: hands on it, and the weight stops there.
  const Vec2 off=xi-m.root;const float lean=length(off);float wall=0;
  if(lean>.12f){const Vec2 d=off*(1/lean),side{-d.y,d.x};const float up=z+1.22f*s;int hands=0;
   for(int k=0;k<2;++k){const Vec2 r=right(n.pose.yaw);const float turn=dot(side,r)>=0?1.f:-1.f;const Vec2 q=m.x+side*(turn*(k?.17f:-.17f)*s);Point3 normal;const Point3 a{q.x,q.y,up},b{q.x+d.x*.85f*s,q.y+d.y*.85f*s,up};const float f=w.shotFraction(a,b,normal);
    if(f<1&&std::fabs(normal.z)<.5f){m.onWall[size_t(k)]=a+(b-a)*f+normal*.03f;++hands;}}
   if(hands==2){wall=1;const float gap=length(Vec2{m.onWall[0].x,m.onWall[0].y}-m.x),into=dot(m.v,d);
    // Arms give as they take him, and then push him off it, a little harder than he leans.
    if(gap<.62f*s){const Vec2 on=aDown&&bDown?onto(m.x,A.at,B.at):middle;m.v=m.v-d*((std::max(60*(.62f*s-gap),1.25f*W*W*std::max(0.f,dot(m.x-on,d)))+(into>0?14*into:4*into))*dt);}}}
  m.wall+=(wall-m.wall)*std::min(1.f,dt*14);
  m.x=m.x+m.v*dt;
  // His feet, one at a time.
  const float walk=m.walking;const Vec2 r=right(n.pose.yaw);const Vec2 now=m.x+m.v*(1/W);
  const auto landing=[&](Vec2 stance,float rest){return stance+(now-stance)*std::exp(W*rest);};   // where his weight will be going by the time the foot is down
  const auto place=[&](int k,Vec2 stance,float rest){const Vec2 at=landing(stance,rest),d=at-stance;const float l=length(d);
   return stance+held(at+(l>1e-3f?d*(.04f*s/l):Vec2{})+r*((k?.07f:-.07f)*s)-stance,longest);};
  // Short of a wall; and if it is something low instead, he finds out with his shin.
  const auto clear=[&](Vec2 stance,Vec2 to){for(float t:{1.f,.8f,.6f,.4f}){const Vec2 q=stance+(to-stance)*t;if(w.fits(q.x,q.y,z+.7f,.08f,false))return q;}return stance+(to-stance)*.3f;};
  if(aDown&&bDown){const Vec2 on=onto(now,A.at,B.at);const float past=length(now-on),strayA=length(A.at-home(m,n.pose,s,0)),strayB=length(B.at-home(m,n.pose,s,1));m.shift=-1;
   const bool must=past>.11f*s&&!(wall>0&&m.wall>.6f&&past<.45f*s);
   if(must&&walk<.5f){const float sideways=dot(now-on,r)/past;
    // Going over to one side it is that side's foot, or he would have to cross them; otherwise the one behind.
    const Vec2 d=(now-on)*(1/past);const float ahead0=dot(A.at-B.at,d);const int k=std::fabs(sideways)>.6f?(sideways>0?1:0):std::fabs(ahead0)>.06f*s?(ahead0>0?1:0):1-m.last;
    auto& f=m.foot[size_t(k)];const Vec2 stance=m.foot[size_t(1-k)].at;f.from=f.at;f.offFrom=f.off;f.to=clear(stance,place(k,stance,swingTime));f.swing=0;m.last=k;m.forced=true;m.caught=false;++m.steps;
    if(n.track().ai.mode==ActorAiMode::Guard){const StateId busy=g.friendlyKey(m.actor,"weapon_recovery");g.setState(busy,std::max(g.state(busy),300));}   // nobody shoots straight on one leg
    }
   else if(walk<.5f&&std::max(strayA,strayB)>.07f*s){const int k=strayA>strayB?0:1;m.shift=k;const Vec2 stance=m.foot[size_t(1-k)].at;
    if(length(now-stance)<.05f*s&&length(m.v)<.25f){auto& f=m.foot[size_t(k)];f.from=f.at;f.offFrom=f.off;f.to=stance+held(home(m,n.pose,s,k)-stance,longest);f.swing=0;m.last=k;m.forced=false;m.shift=-1;}}}
  for(int k=0;k<2;++k){auto& f=m.foot[size_t(k)];if(f.swing<0)continue;f.swing+=dt/swingTime;const Vec2 stance=m.foot[size_t(1-k)].at;
    // He keeps correcting while it is in the air; and a foot on its way home becomes one that saves him, if it has to.
    if(length(now-stance)>.16f*s)m.forced=true;
    if(m.forced&&f.swing<.75f)f.to=f.to+(clear(stance,place(k,stance,std::max(0.f,1-f.swing)*swingTime))-f.to)*std::min(1.f,dt*14);
    // His toe, or his heel, finds the crate he forgot about.
    if(m.forced&&!m.caught&&length(m.v)>.25f){const Vec2 way=f.to-f.from;const float l=length(way);if(l>.08f&&snag(m,z,f.at,f.at+way*(.13f*s/l))){m.caught=true;lay(m);if(n.pose.clip==4)return;m.down=false;}}
    const float t=eased(0,1,f.swing);f.at=f.from+(f.to-f.from)*t;f.off=f.offFrom+((m.forced?Vec2{}:own(m,n.pose,n.track(),k))-f.offFrom)*t;f.lift=std::sin(std::min(1.f,f.swing)*kPi)*std::min(.12f,.03f+.16f*length(f.to-f.from))*s;if(f.swing>=1){f.swing=-1;f.at=f.to;f.lift=0;}}
  // Where he is goes with his feet: a guard who was shoved a metre is a metre over, and walks back when he feels like it.
  if(m.steps&&m.free&&walk<.5f){const Vec2 way=held((m.x-m.root)*5,1.4f)*dt;if(g.friendlyBodyFits(m.level,m.root+way,z,g.friendlyHullHeight(m.actor,n.track()))){m.root=m.root+way;n.pose.position=m.root;}}
  // Past saving: his weight is further from his foot than a leg is long.
  if(length(xi-middle)>1.15f*s&&walk<.5f){lay(m);if(n.pose.clip==4)return;m.v=m.v*.4f;m.x=m.root+held(m.x-m.root,.3f);m.down=false;}
  // ---- What it looks like ----
  auto& P=m.pose;const float ease=std::min(1.f,dt*16);
  const float upset=eased(.05f,.34f,lean);const float sore=m.hurtFor>0?m.hurt*eased(0,.09f,m.hurtAge)*(1-eased(m.hurtFor*.6f,m.hurtFor,m.hurtAge)):0.f;
  const Vec2 over=held((m.x-m.root)*(1/High),.34f);P.lean=P.lean+(over-P.lean)*std::min(1.f,dt*24);
  // His middle goes the other way from his feet; a hit folds him round it.
  const Vec2 fold=held(over*-.75f+ahead(n.pose.yaw)*(.42f*sore+.12f*upset),.6f);P.fold=P.fold+(fold-P.fold)*ease;
  float apart=0;for(const auto& f:m.foot)apart=std::max(apart,length(f.at-m.root-over*.9f));const float leg=.88f*s,drop=std::min(.22f*s,leg-std::sqrt(std::max(.01f,leg*leg-std::min(apart*apart,.6f*leg*leg)))+.035f*upset+.05f*sore);P.drop+=(drop-P.drop)*ease;
  const float feet=1-walk;for(int k=0;k<2;++k){auto& f=m.foot[size_t(k)];P.foot[size_t(k)]={f.at.x+f.off.x,f.at.y+f.off.y,z+f.lift};P.footHold[size_t(k)]+=(feet-P.footHold[size_t(k)])*std::min(1.f,dt*18);}
  const Vec2 toward=lean>.02f?off*(1/lean):Vec2{};
  for(int k=0;k<2;++k){const Vec2 r=right(n.pose.yaw)*(k?1.f:-1.f),q=m.x+r*(.46f*s)+toward*(.24f*s)+P.fold*(.42f*s);   // (his shoulders go where he is folded to)
   // Out to the sides, the one on the high side higher.
   Point3 want{q.x,q.y,z+(1.16f-.22f*dot(r,toward)*upset)*s};float hold=upset*(1-.25f*sore),sorest=0;
   if(m.wall>.02f){want=want+(m.onWall[size_t(k)]-want)*m.wall;hold=std::max(hold,m.wall);}
   if(k==m.clutch&&sore>.02f&&m.wall<.5f){const Vec2 a=ahead(n.pose.yaw),b=right(n.pose.yaw),c=m.root+over*m.wound.z+b*m.wound.x+a*m.wound.y;const float c01=std::min(1.f,sore*1.8f);sorest=c01;P.hole={m.wound.x,.09f*s+m.wound.y*.5f,std::clamp(1.42f*s-m.wound.z,.04f*s,.45f*s)};want=want+(Point3{c.x,c.y,z+m.wound.z-P.drop}-want)*c01;hold=std::max(hold*(1-c01),c01);}
   auto& h=P.hand[size_t(k)];if(P.handHold[size_t(k)]<.02f)h=want;h=h+(want-h)*std::min(1.f,dt*13);P.handHold[size_t(k)]+=(hold-P.handHold[size_t(k)])*std::min(1.f,dt*(hold>P.handHold[size_t(k)]?15.f:5.f));P.onHole[size_t(k)]+=(sorest-P.onHole[size_t(k)])*std::min(1.f,dt*13);}
  const bool quiet=length(m.x-m.root)<.02f&&length(m.v)<.05f&&A.swing<0&&B.swing<0&&sore<.02f&&(walk>.5f||(length(A.at-home(m,n.pose,s,0))<.08f&&length(B.at-home(m,n.pose,s,1))<.08f));
  m.still=quiet?m.still+dt:0;if(m.still>.12f){m.feet+=dt;for(int k=0;k<2;++k){P.footHold[size_t(k)]*=1-std::min(1.f,dt*12);P.handHold[size_t(k)]*=1-std::min(1.f,dt*8);}P.fold=P.fold*(1-std::min(1.f,dt*8));P.drop*=1-std::min(1.f,dt*8);}}
};
namespace balance {
const Fall* fallOf(const Game& game,size_t actor){return BalanceWork::fall(game,actor);}
void floor(Game& game,size_t actor,Vec2 push){BalanceWork b(game);if(actor>=game.npcActors().size())return;const Pose* p=game.npcBalance(actor);const Pose pose=p?*p:Pose{};b.floor(actor,push,pose);}
}
const balance::Pose* Game::npcBalance(size_t actor)const{const auto* u=m_balance.peek<Unsteady>();if(u)for(const auto& m:u->men)if(m.actor==actor)return &m.pose;return nullptr;}
void Game::upset(size_t actor,Point3 at,Vec2 push,float hurt){
 if(actor>=m_friendlyActors.size())return;BalanceWork b(*this);if(!b.standing(actor))return;if(m_netPropsHost)m_netUpsets.push_back({actor,at,push,hurt,false});auto& m=b.man(actor);const auto& n=m_friendlyActors[actor];
 // The same blow is told twice (what it did to him, and what it hurt): the bigger telling counts, not the sum.
 {const float l=length(push);Vec2 fresh=push;if(l>1e-4f&&m.pushAge<.12f){const Vec2 d=push*(1/l);fresh=d*std::max(0.f,l-std::max(0.f,dot(m.pushed,d)));}
  m.pushed=m.pushAge<.12f?m.pushed+fresh:push;m.pushAge=0;m.v=held(m.v+fresh,2.4f);}
 m.still=0;m.feet=0;
 if(hurt>0){const float s=n.track().scale/1.75f;const Vec2 d=Vec2{at.x,at.y}-n.pose.position;
  // Where on him: the side it came from, a hand's breadth off his middle, somewhere a hand can get to.
  const Vec2 r=BalanceWork::right(n.pose.yaw),a=BalanceWork::ahead(n.pose.yaw);m.wound={std::clamp(dot(d,r),-.17f,.17f)*s,std::clamp(dot(d,a),.02f,.15f)*s,std::clamp(at.z-n.pose.z,.85f*s,1.42f*s)};
  // A gun stays in the right hand; the other one does the holding. A free man uses the hand from the far side.
  const auto weapon=npcWeaponPose(actor);m.clutch=weapon.armed?1:m.wound.x>0?0:1;
  if(m.hurtFor<=0||m.hurtAge>.25f)m.hurtAge=0;m.hurt=std::clamp(std::max(hurt,m.hurtFor>m.hurtAge?m.hurt*.7f:0.f),0.f,1.f);m.hurtFor=1.1f+1.6f*m.hurt;}
}
void Game::updateBalance(float dt){
 const auto* any=m_balance.peek<Unsteady>();if(!any||(any->men.empty()&&any->down.empty())||dt<=0)return;
 BalanceWork b(*this);auto& u=b.u;
 // On his feet again (or somebody else's business): forget the fall, and the limp body with it.
 std::erase_if(u.down,[&](const Down& d){const bool gone=d.actor>=m_friendlyActors.size()||(!npcIncapacitated(d.actor)&&!npcDeath(d.actor).dead)||d.fall.at>m_elapsed+.01f;if(gone&&!(m_bodyGrab.active&&m_bodyGrab.npc==int(d.actor)))std::erase(m_limpNpcs,int(d.actor));return gone;});
 std::erase_if(u.men,[&](const Man& m){return m.actor>=m_friendlyActors.size()||m_friendlyActors[m.actor].level!=m.level||!chunkResident(m.level)||!b.standing(m.actor)||m.feet>.45f||m.age>30;});
 const float span=std::min(dt,.1f);
 for(auto& m:u.men){const auto& n=m_friendlyActors[m.actor];const Vec2 moved=n.pose.position-m.root;
  // Put somewhere else altogether (a script, a load): start again from there.
  if(length(moved)>.7f){for(auto& f:m.foot){f.at=f.at+moved;f.from=f.from+moved;f.to=f.to+moved;}m.x=m.x+moved;m.rootV={};}
  else m.rootV=moved*(1/dt);
  // Walking on his own legs (his mind's doing, not a knock's): the walk has the feet, and carries his weight along.
  const bool knocked=std::any_of(m_bodyKnocks.begin(),m_bodyKnocks.end(),[&](const BodyKnock& k){return !k.enemy&&k.index==m.actor&&k.level==m.level&&k.age<k.stumble;});
  const bool walks=!knocked&&length(m.rootV)>.25f&&length(moved)<=.7f;m.walking=std::clamp(m.walking+(walks?dt*8:-dt*5),0.f,1.f);
  if(walks){m.x=m.x+moved;for(int k=0;k<2;++k){auto& f=m.foot[size_t(k)];f.at=f.at+moved;f.from=f.from+moved;f.to=f.to+moved;const Vec2 h=b.home(m,n.pose,n.track().scale/1.75f,k)+moved;f.at=f.at+(h-f.at)*std::min(1.f,dt*6);if(m.walking>.9f)f.swing=-1,f.lift=0;}}
  m.root=n.pose.position;m.free=n.track().ai.mode==ActorAiMode::Guard&&!m_netCreaturesRemote;}   // (a guest's guards stand where the host's do)
 u.clock+=span;while(u.clock>=Step-1e-6f){u.clock-=Step;for(auto& m:u.men)if(m_friendlyActors[m.actor].pose.clip!=4)b.step(m,Step);}
}
}
