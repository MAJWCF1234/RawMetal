// Heat, fire and current (Heat.h). One list of props, one slow clock, three questions: what touches it, how hot is that,
// and is it live. Everything clever that comes out of this was somebody else's idea.
#include "Cloth.h"
#include "Game.h"
#include "Growth.h"
#include "SaveSections.h"
#include "../core/Tune.h"
#include "physics/PropBodies.h"
#include "ai/guard/Config.h"
#include "../world/ModelIds.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <stdexcept>
#include <tuple>
namespace retro {
namespace {
using vectra::V3;
constexpr float Tick=.1f;
// Real fires take ten minutes over what a player will watch for ten seconds. Heat moves this much faster than it should.
constexpr float Hurry=4;
constexpr float FlameHeat=240000;   // W per m2 into what stands in a flame, already hurried
constexpr float FlameTop=720;       // as hot as anything here gets, degrees over the room
constexpr float Press=4;              // two rough things pressed together pass more than the tables say of two leaning
constexpr float TouchGap=.02f;      // nearer than this is touching (props rest a few mm apart)
constexpr int MostHot=48;           // burning at once in a map: past it nothing new catches (it is a fire by then)
struct Victim {float burn=0,shock=0;};
constexpr float Catches=300;        // what clothes and hide have to reach, degrees over the room
constexpr float ManBurns=42;        // seconds a body lasts alight: a good deal less than it ought to
constexpr float Panic=9;            // and how long the living stay alight, if they last that long
// One body's fire. Whose it is: Flesh, his map (0 for a person: they change maps), his place in its list.
struct Skin {heat::State heat;float wander=0;bool dead=false;unsigned licked=0;};
using Whose=std::tuple<int,int,int>;
// One hanging cloth's, bead by bead: how near to catching (1: alight; under 0: wet), and how much of it is gone.
struct Rag {std::vector<float> warm,burnt;bool alight()const{for(size_t i=0;i<warm.size();++i)if(warm[i]>=1&&burnt[i]<1)return true;return false;}
 bool stirred()const{for(size_t i=0;i<warm.size();++i)if(burnt[i]<1&&warm[i]!=0)return true;return false;}};
struct Works {
 std::vector<heat::Fire> fires,smokes;   // what is drawn; steam and smoke in passing
 std::map<std::tuple<int,int,int>,float> barrels;   // explosive drums (map, x, y) sitting in a fire: how cooked they are
 std::map<int,Victim> victims;   // by who (-1 the player, actors from 0, creatures from 1<<16): when the next burn and the next shock may hurt
 std::map<Whose,Skin> flesh;                 // whoever is or has been on fire
 std::vector<std::tuple<int,int,Skin>> told;  // people a save says are on fire, until there are people (heatSettled)
 std::map<std::pair<int,int>,Rag> rags;      // by map and place in its CLOTH list
 std::map<std::pair<int,int>,heat::State> doors;   // and in its DOOR list
 struct Seen {heat::Fire fire;Point3 to{};float heard=0;};std::vector<Seen> seen;   // a match guest's: the host's fires, as last told
 std::map<std::uint64_t,float> drained;                          // by a fire's map and seed: how far gone it is to the stone beside it
 struct Drunk {float amount=0;Point3 at{};};std::map<std::pair<int,int>,Drunk> drunk;   // by map and stone (Game::oreNear)
 float clock=0,impacts=-1;bool busy=false;unsigned tick=0;
 // What the last tick measured, for the tubes.
 int hot=0,live=0;
};
bool person(int kind){return kind==int(heat::Flesh::Person)||kind==int(heat::Flesh::Player);}   // who is the same man on any map
unsigned mixed(unsigned h){h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;return h;}
float unitOf(unsigned h){return float(mixed(h)&0xffffu)/65535.f;}
const PropMaterialTraits& stuff(const Clutter& c){return propMaterialTraits(c.material());}
bool burns(const Clutter& c){if(c.traits&&c.traits->burns>=0)return c.traits->burns>0;return stuff(c).ignites>0;}
bool conducts(const Clutter& c){if(c.traits&&c.traits->conducts>=0)return c.traits->conducts>0;return stuff(c).current;}
// (Told to burn, a thing of a material that does not burns as wood does.)
// What grows out of the walls here (World.cpp): wet to look at, goes up like a curtain.
const PropMaterialTraits& fuel(const Clutter& c){if(growth::is(c))return propMaterialTraits(PropMaterial::Cloth);const auto& m=stuff(c);return m.ignites>0?m:propMaterialTraits(PropMaterial::Wood);}
bool real(const Clutter& c){return c.model>=0&&!c.broken;}
float skin(const Clutter& c){const auto s=c.size();return 2*(s[0]*s[1]+s[1]*s[2]+s[0]*s[2]);}
// Joules to a degree: of all of it, or of the skin that catches first.
float capacity(const Clutter& c){const auto& m=stuff(c);return std::max(25.f,c.mass()*m.soaks*m.skin*(growth::is(c)?.2f:1.f));}
// Seconds it lasts alight. Four times the wood burns twice as long: more of it is burning.
float lasts(const Clutter& c){if(growth::is(c))return std::clamp(5+2.2f*std::sqrt(c.mass()),5.f,13.f);return std::clamp(.6f*fuel(c).burns*std::sqrt(c.mass()),4.f,150.f);}
struct Box {V3 lo,hi;};
Box boxOf(const Clutter& c){const auto e=c.extent();return {{c.pos.x-e[0],c.pos.y-e[1],c.z},{c.pos.x+e[0],c.pos.y+e[1],c.z+2*e[2]}};}
bool meet(const Box& a,const Box& b,float grow){return a.lo.x-grow<b.hi.x&&b.lo.x-grow<a.hi.x&&a.lo.y-grow<b.hi.y&&b.lo.y-grow<a.hi.y&&a.lo.z-grow<b.hi.z&&b.lo.z-grow<a.hi.z;}
std::vector<Box> boxesOf(const std::vector<Clutter>& l){std::vector<Box> out;out.reserve(l.size());for(const auto& c:l)out.push_back(real(c)?boxOf(c):Box{{1e9f,1e9f,1e9f},{-1e9f,-1e9f,-1e9f}});return out;}
float over(float al,float ah,float bl,float bh){return std::min(ah,bh)-std::max(al,bl);}
// Of the ways two boxes face each other, how much face: the overlap square to the axis they are nearest along.
float facing(const Box& a,const Box& b){const float x=over(a.lo.x,a.hi.x,b.lo.x,b.hi.x),y=over(a.lo.y,a.hi.y,b.lo.y,b.hi.y),z=over(a.lo.z,a.hi.z,b.lo.z,b.hi.z);
 const float X=std::max(x,.02f),Y=std::max(y,.02f),Z=std::max(z,.02f);if(x<=y&&x<=z)return Y*Z;if(y<=z)return X*Z;return X*Y;}
// Do they touch: the solver's own shapes, whether or not either is awake.
bool touching(const Clutter& a,const Clutter& b,float gap){
vectra::Body A,B;vectra::toBody(a,A);vectra::toBody(b,B);
 if(!A.shape||!B.shape)return true;vectra::Manifold m;
 for(int i=0;i<int(A.shape->parts.size());++i)for(int j=0;j<int(B.shape->parts.size());++j)if(vectra::collideParts(A,i,B,j,gap,m)>0)return true;
 return false;}
// How far a point is from a prop's own box (not its world box: a plank on its end leans).
float away(const Clutter& c,Point3 p){const auto s=c.size();const V3 l=vectra::propOrientation(c).unrotate(p-vectra::propCentre(c));
 const V3 d{std::max(0.f,std::fabs(l.x)-s[0]*.5f),std::max(0.f,std::fabs(l.y)-s[1]*.5f),std::max(0.f,std::fabs(l.z)-s[2]*.5f)};return vectra::len(d);}
// How far a standing body (feet z, height, radius) is from a prop: its axis against the prop's box, near enough.
float awayFrom(const Clutter& c,Vec2 at,float feet,float height,float radius){float best=1e9f;for(int k=0;k<6;++k)best=std::min(best,away(c,{at.x,at.y,feet+height*(float(k)+.15f)/6}));return best-radius;}
// The flames standing on a burning prop: out past its sides a little, and up.
heat::Fire flamesOf(const Clutter& c,int level,unsigned seed){heat::Fire f;const auto e=c.extent();
 const float wide=std::sqrt(std::max(.0004f,e[0]*e[1])),grown=std::min(1.f,.25f+c.heat.age/4),dying=std::clamp((1-c.heat.burnt)*4,.25f,1.f);
 f.strength=grown*dying;f.half=std::max(.05f,wide*1.05f);f.tall=std::clamp((.25f+1.5f*wide+e[2])*fuel(c).flame,.15f,2.2f)*(.4f+.6f*f.strength);
 // Seated about its middle and licking up its sides (skirt): a crate burns all over.
 f.at={c.pos.x,c.pos.y,c.z+e[2]*1.1f};f.skirt=e[2];f.since=c.heat.age;f.seed=seed;f.level=level;return f;}
Box reach(const heat::Fire& f,float base){return {{f.at.x-f.half-.05f,f.at.y-f.half-.05f,base-.03f},{f.at.x+f.half+.05f,f.at.y+f.half+.05f,f.at.z+f.skirt+f.tall}};}
heat::Fire flamesOf(const Game::Puddle& p,unsigned seed){heat::Fire f;f.strength=std::min(1.f,.3f+p.alight*1.5f)*std::clamp(p.radius/.12f,.3f,1.f);f.half=std::max(.05f,p.radius*.85f);f.tall=std::clamp(.3f+p.radius*1.1f,.3f,1.4f)*f.strength;f.at={p.at.x,p.at.y,p.at.z+.01f};f.since=p.alight;f.seed=seed;f.level=p.level;return f;}
}
// The hands: Game's lists are private, and this is the one thing outside it that goes through all of them.
struct HeatWork {
 Game& g;Works& w;
 explicit HeatWork(Game& game):g(game),w(game.m_heat.get<Works>()){}
 std::vector<Clutter>& list(int level){return level==g.m_level?g.m_clutter:g.m_chunks[size_t(level)].clutter;}
 const World& world(int level)const{return g.chunkWorld(level);}
 Vec2 shift(int level)const{return g.chunkOffset(level)-g.chunkOffset(g.m_level);}
 void hear(int level,Sound s,Point3 at,float gain,float pitch){SoundEvent e{s,Vec2{at.x,at.y}+shift(level),gain,pitch,true,12,at.z};e.aiRadius=6;g.m_sounds.push_back(e);}
 void puff(int level,Point3 at,float half,heat::Kind kind,float seconds){heat::Fire f;f.at=at;f.half=half;f.tall=.5f;f.kind=kind;f.level=level;f.since=g.m_elapsed;f.until=g.m_elapsed+seconds;f.seed=mixed(unsigned(w.smokes.size()+1)*977u^w.tick);w.smokes.push_back(f);if(w.smokes.size()>16)w.smokes.erase(w.smokes.begin());}
 void scorch(int level,Point3 at){g.m_bulletImpacts.push_back({{at.x,at.y},world(level).supportBelow(at.x,at.y,at.z+.1f)+.012f,{0,0},g.m_elapsed,level,false,-2,1.f});if(g.m_bulletImpacts.size()>96)g.m_bulletImpacts.erase(g.m_bulletImpacts.begin());}
 // ---- Putting heat in, and water on ----
 // Joules into a prop. What is wet dries first, and that is most of what wet is for.
 void warm(Clutter& c,float joules){if(joules<=0||!real(c))return;w.busy=true;
  if(c.heat.wet>0){const float dry=150000*std::max(.02f,skin(c));const float used=std::min(joules,c.heat.wet*dry);c.heat.wet-=used/dry;joules-=used;if(c.heat.wet<.001f)c.heat.wet=0;}
  c.heat.over=std::min(FlameTop+80,c.heat.over+joules/capacity(c));}
 bool light(int level,Clutter& c){if(!real(c)||c.heat.alight||!burns(c)||c.heat.burnt>=1||c.heat.wet>.3f)return false;
  if(std::count_if(list(level).begin(),list(level).end(),[](const Clutter& o){return o.heat.alight;})>=MostHot)return false;
  c.heat.alight=true;c.heat.age=0;c.heat.wet=0;c.heat.over=std::max(c.heat.over,fuel(c).ignites);w.busy=true;hear(level,Sound::FireCrackle,{c.pos.x,c.pos.y,c.z},.35f,1.2f);if(growth::is(c))g.m_sounds.back().aiRadius=-1;return true;}
 // Water on it, as a share of what soaks it through.
 void wet(int level,Clutter& c,float share){if(share<=0)return;const bool hot=c.heat.over>90;c.heat.wet=std::min(1.f,c.heat.wet+share);
  c.heat.over*=std::max(0.f,1-1.6f*share);
  if(c.heat.alight&&c.heat.wet>=.5f){c.heat.alight=false;c.heat.over=std::min(c.heat.over,60.f);puff(level,{c.pos.x,c.pos.y,c.z+c.height()*.7f},std::max(.08f,c.footprint()*.7f),heat::Kind::Steam,2.2f);hear(level,Sound::AmbGasLeak,{c.pos.x,c.pos.y,c.z},.5f,1.3f);}
  else if(hot&&share>.05f)puff(level,{c.pos.x,c.pos.y,c.z+c.height()*.7f},std::max(.05f,c.footprint()*.4f),heat::Kind::Steam,1.f);}
 bool lightOil(Game::Puddle& p){if(p.kind!=liquid::Kind::Oil||p.alight>0||p.volume<=0||p.powder>.3f)return false;p.alight=1e-3f;w.busy=true;hear(p.level,Sound::FireCrackle,p.at,.5f,.9f);scorch(p.level,p.at);return true;}
 // ---- Who gets hurt ----
 // Every player there is: this one (0), and a match's others by their number. Places are this map's own.
 template<class F> void souls(int level,F f){
  if(g.m_player.health>0&&g.inPlayerFrame(level))f(0,g.m_player.pos-shift(level),g.m_player.z,g.m_player.hullHeight());
  if(!g.m_remoteBodies.empty()){for(const auto& r:g.m_remoteBodies)if(r.body.health>0&&(r.level==level||g.stitchedTo(level,r.level)))f(r.id,r.body.pos-shift(level),r.body.z,r.body.hullHeight());}
  else if(g.m_netPropsHost)for(const auto& r:g.m_remotePlayers)if(r.alive&&g.inPlayerFrame(level))f(int(r.slot),Vec2{r.position.x,r.position.y}-shift(level),r.position.z,r.prone?.6f:r.crouched?1.1f:1.8f);}
 // The map somebody stands on, or -1: dead, gone, or not subject to such things.
 int standsOn(int id)const{if(id==0)return g.m_player.health>0&&!g.m_noclip?g.m_level:-1;
  if(!g.m_remoteBodies.empty()){for(const auto& r:g.m_remoteBodies)if(r.id==id)return r.body.health>0?r.level:-1;return -1;}
  for(const auto& r:g.m_remotePlayers)if(int(r.slot)==id)return r.alive?g.m_level:-1;return -1;}
 int victimOf(const Whose& who,int level)const{const auto [kind,where,index]=who;(void)where;return kind==int(heat::Flesh::Player)?-1-index:kind==int(heat::Flesh::Person)?index:(1<<16)+(level<<10)+index;}
 void hurtSoul(int id,float amount,Vec2 from){if(id==0)g.receiveDamage(amount,from,false,false);else g.m_netHurts.push_back({id,amount});}
 void burnPlayer(int id,float amount,Vec2 from){auto& v=w.victims[-1-id];if(g.m_elapsed<v.burn)return;v.burn=g.m_elapsed+.45f;hurtSoul(id,amount,from);}
 void arc(int level,Point3 from,Point3 to,float seconds,float strength,bool burst=false,bool resonance=false){g.strikeArc(level,from,to,seconds,strength,resonance);if(burst)g.sparkBurst(level,from,to-from+Point3{0,0,.3f},.9f,10);
  if(g.m_netPropsHost)g.m_netArcs.push_back({level,from,to,seconds,strength,burst,resonance});}
 template<class F> void people(int level,F f){for(size_t i=0;i<g.m_friendlyActors.size();++i){const auto& n=g.m_friendlyActors[i];if(n.level!=level||!n.track().health||g.state(n.track().deadState))continue;f(i,n.pose.position,n.pose.z,g.friendlyHullHeight(i,n.track()));}}
 std::vector<Enemy>& enemies(int level){return level==g.m_level?g.m_enemies:g.m_chunks[size_t(level)].enemies;}
 void burnAll(int level,const heat::Fire& f,const Box& b,int holder,const Whose* own=nullptr){
  auto himself=[&](const Whose& who){return own&&*own==who;};
  const float hurt=3+4*f.strength;const Vec2 from{f.at.x,f.at.y};
  souls(level,[&](int id,Vec2 p,float z,float height){const Whose who{int(heat::Flesh::Player),0,id};if(id==holder||himself(who))return;constexpr float reach=.16f;if(!(p.x+reach>b.lo.x&&p.x-reach<b.hi.x&&p.y+reach>b.lo.y&&p.y-reach<b.hi.y&&z<b.hi.z-.04f&&z+height>b.lo.z+.04f))return;
   if(standsOn(id)>=0){scorchSkin(level,who,f.strength*tune("heat.playerCatch",.45f));if(const auto it=w.flesh.find(who);it!=w.flesh.end())it->second.licked=w.tick;}burnPlayer(id,hurt,from+shift(level));});
  people(level,[&](size_t i,Vec2 p,float z,float h){const Whose who{int(heat::Flesh::Person),0,int(i)};if(himself(who)||spared(int(i)))return;if(p.x<b.lo.x-.15f||p.x>b.hi.x+.15f||p.y<b.lo.y-.15f||p.y>b.hi.y+.15f||z>b.hi.z||z+h<b.lo.z)return;scorchSkin(level,who,f.strength);auto& v=w.victims[int(i)];if(g.m_elapsed<v.burn)return;v.burn=g.m_elapsed+.5f;g.damageFriendly(i,hurt,from);g.upset(i,{from.x,from.y,z+.5f},normalized(p-from)*.6f,.3f);});
  auto& foes=enemies(level);for(size_t i=0;i<foes.size();++i){auto& e=foes[i];const Whose who{int(heat::Flesh::Creature),level,int(i)};if(!e.alive||himself(who))continue;const float r=e.radius();if(e.pos.x+r<b.lo.x||e.pos.x-r>b.hi.x||e.pos.y+r<b.lo.y||e.pos.y-r>b.hi.y||e.bodyBottom()>b.hi.z||e.bodyTop()<b.lo.z)continue;
   scorchSkin(level,who,f.strength);
   auto& v=w.victims[(1<<16)+(level<<10)+int(i)];if(g.m_elapsed<v.burn)continue;v.burn=g.m_elapsed+.5f;g.applyEnemyDamage(e,hurt*1.5f,false,false,level);}
  fallen(level,[&](const Whose& who,const std::array<Point3,3>& at){if(himself(who))return;   // (one lying hurt is in both lists: he is where he lies)
  for(const auto& p:at)if(p.x>b.lo.x-.1f&&p.x<b.hi.x+.1f&&p.y>b.lo.y-.1f&&p.y<b.hi.y+.1f&&p.z>b.lo.z-.2f&&p.z<b.hi.z){scorchSkin(level,who,.6f*f.strength);return;}});}
 // ---- Skin ----
 static bool takesFire(const Enemy& e){if(e.traits&&e.traits->burns>=0)return e.traits->burns>0;return e.kind!=CreatureKind::Machine&&e.kind!=CreatureKind::Miner;}   // (iron and oil, mostly iron)
 bool takesFire(int level,const Whose& who){if(std::get<0>(who)==int(heat::Flesh::Person))return !suited(std::get<2>(who));if(std::get<0>(who)!=int(heat::Flesh::Creature))return true;auto& foes=enemies(level);const int i=std::get<2>(who);return i>=0&&size_t(i)<foes.size()&&takesFire(foes[size_t(i)]);}
 // The fire suit. It is good right up to the moment it has nobody alive in it.
 bool suited(int actor)const{if(actor<0||size_t(actor)>=g.m_friendlyActors.size())return false;const auto& t=g.m_friendlyActors[size_t(actor)].track();return t.visual==ActorVisual::CleanupIncinerator&&!(t.deadState&&g.state(t.deadState));}
 int spraying=-1;   // whose flamethrower these flames are out of
 bool spared(int actor)const{if(suited(actor))return true;if(spraying<0)return false;return !factionsHostile(g.npcFaction(g.m_friendlyActors[size_t(spraying)].track()),g.npcFaction(g.m_friendlyActors[size_t(actor)].track()));}
 // A tenth of a second in flames this strong.
 void scorchSkin(int level,const Whose& who,float strength){if(!takesFire(level,who))return;auto& s=w.flesh[who];auto& h=s.heat;w.busy=true;if(h.alight||h.burnt>=1)return;
  if(h.wet>0){h.wet=std::max(0.f,h.wet-Tick*strength*.5f);return;}
  h.over+=430*strength*Tick;if(h.over>=Catches)lightSkin(level,s);}
 void lightSkin(int level,Skin& s){(void)level;s.heat.alight=true;s.heat.age=0;s.heat.wet=0;s.heat.over=std::max(s.heat.over,Catches);w.busy=true;}
 // Whoever is lying in a map (the dead, and the living who have gone over), each as three places along him: where the
 // renderer last had him, or failing that where he fell.
 template<class F> void fallen(int level,F f){const auto& poses=g.m_corpsePoses;
  auto lies=[&](bool creature,std::uint64_t slot,Point3 where){std::array<Point3,3> at{where,where,where};const auto it=poses.find({creature,level,slot});if(it==poses.end()||it->second.sections.empty())return at;
   const auto& s=it->second.sections;auto mid=[&](size_t k){return Point3{s[k][0],s[k][1],s[k][2]};};Point3 c{};for(size_t k=0;k<s.size();++k)c=c+mid(k);c=c*(1.f/float(s.size()));
   auto farthest=[&](Point3 from){size_t best=0;float d=-1;for(size_t k=0;k<s.size();++k){const Point3 o=mid(k)-from;const float l=o.x*o.x+o.y*o.y+o.z*o.z;if(l>d){d=l;best=k;}}return mid(best);};
   // His two ends, brought in a hand's breadth, and his middle.
   const Point3 a=farthest(c),b=farthest(a);at={a+(c-a)*.3f,c,b+(c-b)*.3f};return at;};
  const World& W=world(level);
  for(size_t i=0;i<g.m_friendlyActors.size();++i){const auto& n=g.m_friendlyActors[i];if(n.level!=level||n.pose.clip!=4||!humanActorVisual(n.track().visual)||!g.autonomousActor(n.track()))continue;
   f(Whose{int(heat::Flesh::Person),0,int(i)},lies(false,0xA000000000000000ull|i,{n.pose.position.x,n.pose.position.y,n.pose.z+.12f}));}
  for(size_t i=0;i<W.actorTracks().size();++i){const auto& t=W.actorTracks()[i];if(!humanActorVisual(t.visual)||g.autonomousActor(t))continue;const auto pose=W.actorPose(i);if(pose.clip!=4)continue;
   f(Whose{int(heat::Flesh::Figure),level,int(i)},lies(false,0xB000000000000000ull|(std::uint64_t(std::uint32_t(level))<<32)|i,{pose.position.x,pose.position.y,pose.z+.12f}));}
  const auto& foes=enemies(level);for(size_t i=0;i<foes.size();++i){const auto& e=foes[i];if(e.alive||!e.visible()||e.dissolve()>0||e.deathTime<.2f)continue;f(Whose{int(heat::Flesh::Creature),level,int(i)},lies(true,(std::uint64_t(std::uint32_t(level))<<32)|i,{e.pos.x,e.pos.y,e.z+.12f}));}}
 void quench(int level,Skin& s,Point3 at){auto& h=s.heat;h.wet=1;h.over=0;if(!h.alight)return;h.alight=false;puff(level,at,.25f,heat::Kind::Steam,2);hear(level,Sound::AmbGasLeak,at,.45f,1.3f);}
 bool anySkin(int level)const{for(const auto& [who,s]:w.flesh)if((s.heat.alight||s.heat.over>0)&&(person(std::get<0>(who))||std::get<1>(who)==level))return true;return false;}
 static unsigned seedOf(const Whose& who){return mixed(unsigned(std::get<2>(who)+1)*2246822519u^unsigned(std::get<0>(who)));}
 // Everybody on fire in one map: what it does to them, where they take it, and the flames to draw.
 template<class L> void burnSkin(int level,std::vector<heat::Fire>& fires,L lick){if(w.flesh.empty())return;const World& W=world(level);
  struct Lit {Whose who;heat::Fire fire;float base;};std::vector<Lit> lit;
  auto cool=[&](Skin& s){auto& h=s.heat;h.over=std::max(0.f,h.over-h.over*.8f*Tick-4*Tick);if(h.wet>0&&h.over<=0)h.wet=std::max(0.f,h.wet-Tick/40);};
  auto living=[&](const Whose& who,Vec2 p,float z,float height,float wide,float health,bool down,float panic,const auto& hurt){const bool player=std::get<0>(who)==int(heat::Flesh::Player);const auto it=w.flesh.find(who);if(it==w.flesh.end())return;auto& s=it->second;auto& h=s.heat;
   if(s.dead){w.flesh.erase(it);return;}   // (on his feet again: a map restarted under him)
   if(g.waterLevel(W,p.x,p.y,z)>z+.3f*height)quench(level,s,{p.x,p.y,z+height*.5f});
   // (A player in the flames warms by less than a second would cool him: he cools once he is out of them.)
   if(!h.alight){if(!player||w.tick-s.licked>1)cool(s);return;}
   h.age+=Tick;if(!player)h.burnt=std::min(.55f,h.burnt+Tick/ManBurns);if(h.age>panic){h.alight=false;h.over=0;puff(level,{p.x,p.y,z+height*.6f},.2f,heat::Kind::Smoke,4);return;}
   if(!down){heat::Fire f;f.level=level;f.seed=seedOf(who);f.since=h.age;f.strength=std::min(1.f,.4f+h.age)*std::clamp((panic-h.age)*.8f,.2f,1.f);
   f.half=wide;f.skirt=height*.36f;f.at={p.x,p.y,z+height*.48f};f.tall=(.3f+.25f*height)*f.strength;
    // About his legs, where he can see them and see past them: he has to find the water.
    if(player){f.half=.34f;f.skirt=height*.25f;f.at.z=z+height*.28f;f.tall=height*.42f*f.strength;}lit.push_back({who,f,z});}
   auto& v=w.victims[victimOf(who,level)];if(g.m_elapsed>=v.burn){v.burn=g.m_elapsed+.5f;hurt(std::max(4.f,.075f*health));}};
  people(level,[&](size_t i,Vec2 p,float z,float height){const Whose who{int(heat::Flesh::Person),0,int(i)};const auto it=w.flesh.find(who);if(it==w.flesh.end())return;
   // Which way he runs from it: anywhere, and then somewhere else.
   auto& s=it->second;Vec2 way{0,1};if(s.heat.alight&&!s.dead){const float t=s.heat.age,turn=6.283f*unitOf(unsigned(i)*977u+13u)+1.9f*std::sin(t*1.7f+float(i))+1.1f*std::sin(t*2.9f+float(i)*2.f);way={std::cos(turn),std::sin(turn)};g.upset(i,{p.x-way.x*.2f,p.y-way.y*.2f,z+height*.6f},way*(.05f+.06f*unitOf(w.tick*7u+unsigned(i))),.5f);}
   living(who,p,z,height,.2f,float(g.m_friendlyActors[i].track().health),g.m_friendlyActors[i].pose.clip==4,Panic,[&](float amount){g.damageFriendly(i,amount,p-way*.3f);});});
  souls(level,[&](int id,Vec2 p,float z,float height){if(standsOn(id)!=level)return;
   living(Whose{int(heat::Flesh::Player),0,id},p,z,height,.2f,100,false,tune("heat.playerPanic",4.f),[&](float){hurtSoul(id,tune("heat.playerBurn",3.f),p+Vec2{.1f,0}+shift(level));});});
  {auto& foes=enemies(level);for(size_t i=0;i<foes.size();++i){auto& e=foes[i];if(!e.alive)continue;const float height=std::max(.3f,e.bodyTop()-e.bodyBottom());living(Whose{int(heat::Flesh::Creature),level,int(i)},e.pos,e.bodyBottom(),height,std::clamp(e.radius()*.8f,.12f,.45f),e.maxHp,false,Panic,[&](float amount){g.applyEnemyDamage(e,amount,false,false,level);});}}
  fallen(level,[&](const Whose& who,const std::array<Point3,3>& at){const auto it=w.flesh.find(who);if(it==w.flesh.end())return;auto& s=it->second;auto& h=s.heat;const bool gone=std::get<0>(who)!=int(heat::Flesh::Person)||!g.m_friendlyActors[size_t(std::get<2>(who))].track().health||g.state(g.m_friendlyActors[size_t(std::get<2>(who))].track().deadState);s.dead=gone;
   if(g.waterLevel(W,at[1].x,at[1].y,at[1].z)>at[1].z+.05f)quench(level,s,at[1]);
   if(!h.alight){cool(s);return;}
   if(gone){h.age+=Tick;h.burnt=std::min(1.f,h.burnt+Tick/ManBurns);}const float grown=std::min(1.f,.4f+h.age*.4f),dying=std::clamp((1-h.burnt)*4,.2f,1.f);
   if(h.burnt>=1){h.alight=false;h.over=0;puff(level,at[1],.25f,heat::Kind::Smoke,9);scorch(level,at[1]);return;}
   const Point3 along=at[2]-at[0];const float length_=std::sqrt(along.x*along.x+along.y*along.y+along.z*along.z),half=std::clamp(length_*.24f,.1f,.32f);
   for(int k=0;k<3;++k){// Not all of him at once: each end comes and goes on its own time.
    const float own=.7f+.3f*std::sin(h.age*.6f+float(k)*2.1f+float(std::get<2>(who)));heat::Fire f;f.level=level;f.seed=mixed(unsigned(std::get<2>(who)*3+k+1)*3266489917u^unsigned(std::get<0>(who)+1));f.since=h.age;f.strength=grown*dying*own;f.half=half;f.skirt=.05f;f.tall=(.28f+.9f*half)*(.5f+.5f*f.strength);
    f.at=at[size_t(k)];f.at.z=std::max(f.at.z-.04f,W.supportBelow(f.at.x,f.at.y,f.at.z+.1f)+.02f);lit.push_back({who,f,f.at.z-.05f});if(length_<.35f)break;}});
  for(const auto& l:lit){fires.push_back(l.fire);lick(l.fire,l.base,-1,&l.who);}
  std::erase_if(w.flesh,[](const auto& e){const auto& h=e.second.heat;return h.cold()&&h.wet<=0;});}
 // ---- Hanging cloth, in every map somebody stands on (Game::clothsOn) ----
 using Cloths=std::vector<std::shared_ptr<ClothRun>>;
 // Beads the fire has been through let go: also after a load, and when the map is come back to.
 void ragsAsBurnt(){for(auto& [where,rag]:w.rags){const Cloths* on=g.clothsOn(where.first);if(!on||where.second<0||size_t(where.second)>=on->size())continue;auto& r=*(*on)[size_t(where.second)];if(int(rag.burnt.size())!=r.beads)continue;
   for(int b=0;b<r.beads;++b)if(rag.burnt[size_t(b)]>=1&&!r.isGone(b))r.burnThrough(b);}}
 Rag* rag(int level,int index){const Cloths* on=g.clothsOn(level);if(!on||index<0||size_t(index)>=on->size())return nullptr;const auto& r=*(*on)[size_t(index)];if(!r.spec.flammable())return nullptr;auto& k=w.rags[{level,index}];if(int(k.warm.size())!=r.beads){k.warm.assign(size_t(r.beads),0.f);k.burnt.assign(size_t(r.beads),0.f);}return &k;}
 bool clothHere(int level)const{return g.clothsOn(level)!=nullptr;}
 bool anyRag(int level)const{if(!clothHere(level))return false;for(const auto& [where,r]:w.rags)if(where.first==level&&r.stirred())return true;return false;}
 // Flames over a cloth's beads.
 int singing=-1;   // the cloth whose own flames these are: how fire goes up it is burnRags' business
 void singe(int level,const heat::Fire& f,const Box& b,const Box& glow){const Cloths* on=g.clothsOn(level);if(!on)return;for(int i=0;i<int(on->size());++i){if(i==singing)continue;const auto& r=*(*on)[size_t(i)];if(!r.spec.flammable()||r.beads<1)continue;Rag* k=nullptr;
   for(int n=0;n<r.beads;++n){if(r.isGone(n))continue;const V3 x=r.space.bodies[size_t(n)].x;auto in=[&](const Box& q,float m){return x.x>q.lo.x-m&&x.x<q.hi.x+m&&x.y>q.lo.y-m&&x.y<q.hi.y+m&&x.z>q.lo.z-m&&x.z<q.hi.z+m;};if(!in(glow,.05f))continue;
    if(!k&&!(k=rag(level,i)))break;auto& t=k->warm[size_t(n)];if(t<1){t=std::min(1.f,t+Tick*f.strength*(in(b,.05f)?1.5f:.35f));w.busy=true;}}}}
 template<class L> void burnRags(int level,std::vector<heat::Fire>& fires,L lick){const Cloths* on=g.clothsOn(level);if(!on)return;struct Tongue {heat::Fire fire;float base;int cloth;};std::vector<Tongue> lit;
  for(auto& [where,rag]:w.rags){if(where.first!=level||where.second<0||size_t(where.second)>=on->size()||!rag.stirred())continue;auto& r=*(*on)[size_t(where.second)];if(int(rag.warm.size())!=r.beads)continue;
   const std::vector<float> was=rag.warm;const bool sheet=r.rows>1;const float lastsFor=sheet?2.6f:5.f;std::map<int,std::pair<heat::Fire,int>> tongues;
   for(int n=0;n<r.beads;++n){auto& t=rag.warm[size_t(n)];if(rag.burnt[size_t(n)]>=1)continue;const V3 x=r.space.bodies[size_t(n)].x;const float odd=.7f+.6f*unitOf(unsigned(n)*7919u+unsigned(where.second)*31u);
    if(was[size_t(n)]<1){// Not yet: it cools, or dries, unless the bead beside it is alight.
     if(t<0)t=std::min(0.f,t+Tick*.03f);else if(was[size_t(n)]==t)t=std::max(0.f,t-Tick*.15f);continue;}
    if(g.waterLevel(world(level),x.x,x.y,x.z)>x.z){t=-1;continue;}
    rag.burnt[size_t(n)]=std::min(1.f,rag.burnt[size_t(n)]+Tick/(lastsFor*odd));
    const int col=n%r.cols,row=n/r.cols;auto pass=[&](int c,int l){if(c<0||l<0||c>=r.cols||l>=r.rows)return;const int m=l*r.cols+c;if(r.isGone(m)||was[size_t(m)]>=1)return;const V3 d=r.space.bodies[size_t(m)].x-x;const float up=d.z/std::max(.01f,vectra::len(d));
      // Up it runs, across it walks, and down it has to be patient.
      const float speed=up>0?.11f+.36f*up:.11f+.07f*up;rag.warm[size_t(m)]=std::min(1.f,rag.warm[size_t(m)]+Tick*speed*odd/std::max(.03f,r.spacing));};
    pass(col-1,row);pass(col+1,row);pass(col,row-1);pass(col,row+1);
    auto& [f,count]=tongues[sheet?(row/2)*64+col/2:col/3];f.at=f.at+Point3{x.x,x.y,x.z};f.strength=count?std::max(f.strength,1-rag.burnt[size_t(n)]*.5f):1-rag.burnt[size_t(n)]*.5f;f.since=std::max(count?f.since:0.f,rag.burnt[size_t(n)]*lastsFor+.3f);++count;
    if(rag.burnt[size_t(n)]>=1)r.burnThrough(n);}
   for(auto& [cell,tongue]:tongues){auto& [f,count]=tongue;f.at=f.at*(1.f/float(count));f.level=level;f.seed=mixed(unsigned(cell+1)*668265263u^unsigned(where.second*131));f.half=std::max(.05f,r.spacing*(sheet?.55f:.8f));f.skirt=sheet?r.spacing*.5f:.05f;f.tall=(sheet?.6f:.26f)*(.5f+.5f*f.strength);lit.push_back({f,f.at.z-f.skirt-.05f,where.second});}}
  for(const auto& [f,base,cloth]:lit){fires.push_back(f);singing=cloth;lick(f,base,-1,nullptr);}singing=-1;}
 // ---- Doors: a wooden leaf that swings (World.h Door::flammable) ----
 struct Leaf {Vec2 a{},b{};float base=0,tall=Door::SwingHeight;Point3 mid(float up)const{return {(a.x+b.x)*.5f,(a.y+b.y)*.5f,base+up};}};
 World& ground(int level){return level==g.m_level?g.m_world:g.m_chunks[size_t(level)].world;}
 static Leaf leafOf(const World& W,const Door& d){const Vec2 c=d.centre(),h=d.hinge();return {h,h+d.leafAxis(d.open)*d.width(),W.floorHeight(c.x,c.y)+d.z,d.swingHeight()};}
 static float fromLeaf(const Leaf& l,Vec2 p){const Vec2 d=l.b-l.a;const float n=dot(d,d),t=n>0?std::clamp(dot(p-l.a,d)/n,0.f,1.f):0.f;return length(p-(l.a+d*t));}
 static bool hangs(const Door& d){return d.flammable()&&!d.broken;}
 static const PropMaterialTraits& timber(){return propMaterialTraits(PropMaterial::Wood);}
 // Only the patch the flames are on. Warm all fifty kilos of it and no door in the world would ever catch.
 static float patch(){return std::max(25.f,tune("heat.doorPiece",12.f)*timber().soaks*timber().skin);}
 bool lightDoor(int level,int i){const auto& all=world(level).doors();if(i<0||size_t(i)>=all.size()||!hangs(all[size_t(i)]))return false;auto& h=w.doors[{level,i}];w.busy=true;if(h.alight||h.burnt>=1||h.wet>.3f)return false;
  h.alight=true;h.age=0;h.wet=0;h.over=std::max(h.over,timber().ignites);hear(level,Sound::FireCrackle,leafOf(world(level),all[size_t(i)]).mid(1),.45f,.95f);return true;}
 void warmDoor(int level,int i,float joules){auto& h=w.doors[{level,i}];w.busy=true;if(h.wet>0){const float dry=150000*1.2f,used=std::min(joules,h.wet*dry);h.wet-=used/dry;joules-=used;if(h.wet<.001f)h.wet=0;}h.over=std::min(FlameTop+80,h.over+joules/patch());}
 void wetDoor(int level,const Leaf& l,heat::State& h,float share){h.wet=std::min(1.f,h.wet+share);h.over*=std::max(0.f,1-1.6f*share);if(!h.alight||h.wet<.5f)return;h.alight=false;h.over=std::min(h.over,60.f);puff(level,l.mid(1.1f),.35f,heat::Kind::Steam,2.4f);hear(level,Sound::AmbGasLeak,l.mid(1),.5f,1.2f);}
 bool anyDoor(int level)const{for(const auto& [where,h]:w.doors)if(where.first==level&&(h.alight||h.over>0||h.wet>0))return true;return false;}
 int charring=-1;   // the door whose own flames these are
 void singeDoors(int level,const heat::Fire& f,const Box& b,float base){const World& W=world(level);const float jump=.05f+.6f*f.half*f.strength;for(int i=0;i<int(W.doors().size());++i){const Door& d=W.doors()[size_t(i)];if(i==charring||!hangs(d))continue;
   const Leaf l=leafOf(W,d);const float tall=over(b.lo.z,b.hi.z,l.base,l.base+l.tall),gap=fromLeaf(l,{f.at.x,f.at.y})-f.half-.05f-Door::SwingFace;if(tall<=0||gap>=jump)continue;
   if(const auto it=w.doors.find({level,i});it!=w.doors.end()&&it->second.over>=FlameTop-120)continue;
   const float glare=gap>0?.55f*(1-gap/jump):1.f,up=std::clamp((l.base-base)/std::max(.1f,b.hi.z-base),0.f,1.f);warmDoor(level,i,FlameHeat*std::min(1.2f,std::min(2*f.half,d.width())*tall)*glare*f.strength*(1-.7f*up)*Tick);}}
 // Through: it comes down in splinters and there is a doorway. (loud: the host's; a guest is sent the noise.)
 void doorFalls(int level,int i,bool loud){World& W=ground(level);const Door d=W.doors()[size_t(i)];const Leaf l=leafOf(W,d);const Vec2 way=normalized(l.b-l.a);W.burnDoor(i);
  puff(level,l.mid(1),.4f,heat::Kind::Smoke,7);scorch(level,l.mid(.05f));
  g.m_breakEvents.push_back({{l.mid(0).x,l.mid(0).y},l.base,{0,0,0},g.m_elapsed,level,PropMaterial::Wood,d.width(),l.tall,true,way,-1});if(g.m_breakEvents.size()>24)g.m_breakEvents.erase(g.m_breakEvents.begin());
  for(int n=0;n<6;++n){Clutter c;c.kind=6;c.pos=l.a+(l.b-l.a)*((float(n)+.5f)/6);c.z=l.base+.4f+.3f*float(n%4);c.yaw=float(n);c.velocity=Vec2{-way.y,way.x}*(n%2?.8f:-.8f);c.vz=.4f;list(level).push_back(c);}
  g.rouseBodies(level,{std::min(l.a.x,l.b.x),std::min(l.a.y,l.b.y),l.base},{std::max(l.a.x,l.b.x),std::max(l.a.y,l.b.y),l.base+l.tall});
  if(loud){hear(level,Sound::WoodBreak,l.mid(1),1,.8f);g.m_sounds.back().aiRadius=14;}}
 // What a save, or a map streamed back in, forgot: the leaf that is not there.
 void doorsAsBurnt(){for(const auto& [where,h]:w.doors){if(h.burnt<1||where.first<0||where.first>=g.chunkCount())continue;const auto& all=world(where.first).doors();if(where.second>=0&&size_t(where.second)<all.size()&&all[size_t(where.second)].broken&&!all[size_t(where.second)].burntOut)ground(where.first).burnDoor(where.second);}}
 template<class L> void burnDoors(int level,std::vector<heat::Fire>& fires,L lick){if(w.doors.empty())return;const World& W=world(level);struct Tongue {heat::Fire fire;float base;int door;};std::vector<Tongue> lit;std::vector<int> through,catching;
  for(auto it=w.doors.begin();it!=w.doors.end();){const auto [map,i]=it->first;auto& h=it->second;if(map!=level){++it;continue;}
   // Whole again after it burnt: the map was begun again under it.
   if(i<0||size_t(i)>=W.doors().size()||!W.doors()[size_t(i)].flammable()||(h.burnt>=1&&!W.doors()[size_t(i)].broken)||(h.cold()&&h.wet<=0)){it=w.doors.erase(it);continue;}
   const Door& d=W.doors()[size_t(i)];++it;if(d.broken){h.alight=false;h.over=h.wet=0;continue;}   // ash, or battered down and trodden out
   const Leaf l=leafOf(W,d);if(g.waterLevel(W,l.mid(0).x,l.mid(0).y,l.base+.1f)>l.base+.5f)wetDoor(level,l,h,1);
   if(!h.alight){h.over=std::max(0.f,h.over-h.over*std::min(.5f,10*Hurry*2/patch()*Tick)-.04f);if(h.over<=0)h.wet=std::max(0.f,h.wet-Tick/90);if(h.over>=timber().ignites-20)catching.push_back(i);continue;}
   h.age+=Tick;h.burnt=std::min(1.f,h.burnt+Tick/std::max(1.f,tune("heat.doorLasts",75.f)));h.over+=(FlameTop-h.over)*.05f;if(h.burnt>=1){h.alight=false;h.over=0;through.push_back(i);continue;}
   // Up the leaf: at the foot, then the middle, then all of it.
   constexpr std::array<float,3> up{.1f,.8f,1.5f},after{0,4,9},aside{0,-.16f,.14f};const float dying=std::clamp((1-h.burnt)*5,.3f,1.f);
   for(int k=0;k<3;++k){const float since=h.age-after[size_t(k)];if(since<=0)break;heat::Fire f;f.level=level;f.seed=mixed(unsigned(i*3+k+1)*2654435761u^unsigned(level*131+7));f.since=since;f.strength=std::min(1.f,.25f+since/4)*dying;
    f.half=std::min(.34f,d.width()*.35f);f.skirt=.35f;f.at=l.mid(up[size_t(k)]);f.at.x+=(l.b.x-l.a.x)*aside[size_t(k)];f.at.y+=(l.b.y-l.a.y)*aside[size_t(k)];f.tall=.8f*(.4f+.6f*f.strength);lit.push_back({f,k?f.at.z-.35f:l.base,i});}}
  for(int i:catching)lightDoor(level,i);
  for(const auto& [f,base,i]:lit){fires.push_back(f);charring=i;lick(f,base,-1,nullptr);}charring=-1;
  for(int i:through)doorFalls(level,i,true);}
 // ---- Heat: a tenth of a second of it in one map ----
 void burn(int level,std::vector<heat::Fire>& fires){auto& props=list(level);const auto& W=world(level);
  std::vector<int> hot;for(int i=0;i<int(props.size());++i){auto& c=props[size_t(i)];if(c.broken&&!c.heat.cold())c.heat={};if(real(c)&&(c.heat.over>0||c.heat.alight||c.heat.wet>0))hot.push_back(i);}
  auto& puddles=g.m_puddles;for(auto& p:puddles)if(p.level==level&&p.powder>0)p.powder=std::max(0.f,p.powder-Tick/20);
  const bool oil=std::any_of(puddles.begin(),puddles.end(),[&](const auto& p){return p.level==level&&p.alight>0;});
  const auto jets=g.flameJets();const bool sprayed=std::any_of(jets.begin(),jets.end(),[&](const auto& j){return j.level==level&&j.kind==Game::FlameJet::Burning;});
  if(hot.empty()&&!oil&&!sprayed&&!anySkin(level)&&!anyRag(level)&&!anyDoor(level))return;w.busy=true;w.hot+=int(hot.size());const auto boxes=boxesOf(props);
  std::vector<std::pair<int,float>> gain;   // joules, applied at the end: nobody is warmed by his neighbour's this tick
  std::vector<int> crack;
  struct Spent {Point3 at;float reach;};std::vector<Spent> spent;
  auto lick=[&](const heat::Fire& given,float base,int self,const Whose* own=nullptr){
   // Everybody pushes his flame and then calls this, so the one to be drawn is the last in the list. (Yes. I know.)
   heat::Fire f=given;auto& shown=fires.back();
   const Point3 blow=g.windAt(level,f.at+Point3{0,0,f.tall*.5f});f.lean=Vec2{blow.x,blow.y}*(.3f*(f.tall+f.skirt));if(const float l=length(f.lean),most=.8f*(f.tall+f.skirt);l>most)f.lean=f.lean*(most/l);
   if(self>=0){const auto& c=props[size_t(self)];f.home=(c.authored&&c.traits&&c.traits->alight>0&&length(c.pos+g.chunkOffset(level)-c.home)<1)||growth::is(c);}   // (or it is a growth, and somebody was paid to)
   else if(singing>=0){const Cloths* on=g.clothsOn(level);f.home=on&&size_t(singing)<on->size()&&(*on)[size_t(singing)]->spec.alight;}
   else if(charring>=0)f.home=W.doors()[size_t(charring)].alight;
   if(Point3 ore;true){int which=-1;const auto key=std::uint64_t(unsigned(level))<<32|f.seed;if(g.oreNear(level,f.at,ore,which)){auto& d=w.drained[key];d=std::min(1.f,d+Tick/std::max(.1f,tune("resonance.drinks",3.f)));f.drained=d;
     auto& stone=w.drunk[{level,which}];stone.at=ore;stone.amount+=Tick*f.half*(f.tall+f.skirt)*f.strength;f.strength*=1-.7f*d;if(d>=1){spent.push_back({f.at,f.half+.12f});w.drained.erase(key);}}
    else if(!w.drained.empty())w.drained.erase(key);}
   shown.lean=f.lean;shown.home=f.home;shown.drained=f.drained;shown.strength=f.strength;
   Box b=reach(f,base);b.lo.x+=std::min(0.f,f.lean.x);b.lo.y+=std::min(0.f,f.lean.y);b.hi.x+=std::max(0.f,f.lean.x);b.hi.y+=std::max(0.f,f.lean.y);
   const float jump=.05f+.6f*f.half*f.strength;Box glow=b;glow.lo.x-=jump;glow.lo.y-=jump;glow.hi.x+=jump;glow.hi.y+=jump;
   for(int j=0;j<int(props.size());++j){if(j==self||!real(props[size_t(j)]))continue;const Box& o=boxes[size_t(j)];if(!meet(glow,o,0))continue;
    // Across a gap it is only the glare of it: half as hot at the flames' edge, nothing a little way on.
    const float gap=std::max({0.f,b.lo.x-o.hi.x,o.lo.x-b.hi.x,b.lo.y-o.hi.y,o.lo.y-b.hi.y});const float glare=gap>0?.55f*(1-gap/jump):1.f;if(glare<=0)continue;
    // As much of it as is in the flames, hotter the lower it stands in them.
    const float area=std::min(facing(b,o),.5f*skin(props[size_t(j)]));const float up=std::clamp((o.lo.z-base)/std::max(.1f,b.hi.z-base),0.f,1.f);
    if(props[size_t(j)].heat.over<FlameTop-120)gain.push_back({j,FlameHeat*area*glare*f.strength*(1-.7f*up)*Tick});}
   for(auto& p:puddles)if(p.level==level&&p.kind==liquid::Kind::Oil&&p.alight<=0&&p.at.z>base-.1f&&p.at.z<f.at.z+.1f&&length(Vec2{p.at.x-f.at.x,p.at.y-f.at.y})<p.radius+f.half+.05f)lightOil(p);
   // An explosive drum in a fire has about four seconds.
   for(int y=int(b.lo.y-.05f);y<=int(b.hi.y+.05f);++y)for(int x=int(b.lo.x-.05f);x<=int(b.hi.x+.05f);++x)if(x>=0&&y>=0&&x<24&&y<24&&W.tile(x,y)=='B'){auto& cooked=w.barrels[{level,x,y}];cooked+=Tick*f.strength;}
   singe(level,f,b,glow);singeDoors(level,f,b,base);
   // Whoever is carrying the torch does not get burnt by it.
   burnAll(level,f,b,self<0?-1:level==g.m_level&&self==g.m_heldClutter?0:props[size_t(self)].netHolder,own);};
  for(int i:hot){auto& c=props[size_t(i)];const auto& m=stuff(c);auto& h=c.heat;
   const float water=g.waterLevel(W,c.pos.x,c.pos.y,c.z);if(water>c.z+.35f*c.height())wet(level,c,1);
   if(h.alight){h.age+=Tick;h.burnt=std::min(1.f,h.burnt+Tick/lasts(c));h.over+=(FlameTop-h.over)*.05f;
    const auto f=flamesOf(c,level,mixed(unsigned(i)*2654435761u^unsigned(level)));fires.push_back(f);lick(f,c.z,i);
    if(h.burnt>=1){h.alight=false;puff(level,{c.pos.x,c.pos.y,c.z+c.height()*.5f},std::max(.06f,c.footprint()*.6f),heat::Kind::Smoke,7);if(c.z-W.supportBelow(c.pos.x,c.pos.y,c.z+.05f)<.05f)scorch(level,{c.pos.x,c.pos.y,c.z});
     // Dead. A web is gone; anything with a body to it stands there black until somebody touches it.
     if(growth::is(c)){if(growth::husk(c)){if(c.breakState)g.setState(c.breakState,1);}else crack.push_back(i);}
     // Char holds nothing up: the next knock finishes it.
     c.damage=std::max(c.damage,(c.traits&&c.traits->health>=0?c.traits->health:Game::propTraits(c.model).health)-1);}
   }else{
    // Off into the air, by how much of it there is for the air to touch.
    h.over-=h.over*std::min(.5f,10*Hurry*std::max(.01f,skin(c))/capacity(c)*Tick)+.04f;if(h.over<0)h.over=0;
    if(h.wet>0&&h.over<=0){h.wet-=Tick/90;if(h.wet<0)h.wet=0;}
    if(h.over>=fuel(c).ignites-20&&h.over>0&&burns(c))light(level,c);
    if(c.material()==PropMaterial::Glass&&h.over>190)crack.push_back(i);}
   // By touch: each pair once, from the hotter side.
   if(h.over>5)for(int j=0;j<int(props.size());++j){if(j==i||!real(props[size_t(j)]))continue;auto& o=props[size_t(j)];if(o.heat.over>h.over||(o.heat.over==h.over&&j<i)||h.over-o.heat.over<3)continue;if(!meet(boxes[size_t(i)],boxes[size_t(j)],TouchGap)||!touching(c,o,TouchGap))continue;
     const float ka=m.passes,kb=stuff(o).passes,k=2*ka*kb/std::max(1.f,ka+kb),area=std::min(facing(boxes[size_t(i)],boxes[size_t(j)]),.5f*std::min(skin(c),skin(o)));const float d=h.over-o.heat.over,ca=capacity(c),cb=capacity(o);
     const float q=std::min(k*area*d*Hurry*Press*Tick,.25f*d/(1/ca+1/cb));gain.push_back({j,q});if(!h.alight)gain.push_back({i,-q});}}
  for(size_t k=0;k<puddles.size();){auto& p=puddles[k];if(p.level!=level||p.alight<=0){++k;continue;}
   if(W.waterSurface(p.at.x,p.at.y,p.at.z)>p.at.z+.02f){p.alight=0;++k;continue;}
   const auto f=flamesOf(p,mixed(unsigned(int(p.at.x*64))*73856093u^unsigned(int(p.at.y*64))));fires.push_back(f);p.alight+=Tick;
   lick(f,p.at.z,-1);auto& q=puddles[k];const float area=kPi*q.radius*q.radius;q.volume-=area*.00016f*Tick+1.5e-7f;
   if(q.volume<=4e-6f){puff(level,q.at,.1f,heat::Kind::Smoke,4);puddles.erase(puddles.begin()+long(k));continue;}
   q.radius=Game::puddleRadius(q.kind,q.volume);++k;}
  // The flamethrowers (Flame.cpp): fat round flames along as much of the jet as there is. Not kept, or they would be drawn as bonfires.
  for(const auto& j:jets)if(j.level==level&&j.kind==Game::FlameJet::Burning){spraying=j.actor;const Whose his{int(heat::Flesh::Person),0,j.actor};int k=0;
   for(float t=.35f;t<=j.reach+.2f;t+=.6f,++k){const float at=std::min(t,j.reach),r=.13f+.055f*at;heat::Fire f;f.level=level;f.seed=mixed(unsigned(j.actor*41+k+1)*2246822519u^0xf1a3u);f.since=j.age;f.strength=tune("flamer.strength",1.5f);f.half=r;f.skirt=r;f.tall=r*1.4f;f.at=j.from+j.way*at;
    fires.push_back(f);lick(f,f.at.z-r,-1,&his);fires.pop_back();}spraying=-1;}
  burnSkin(level,fires,lick);burnRags(level,fires,lick);burnDoors(level,fires,lick);
  for(const auto& s:spent)smother(level,[&](Point3 p,float pad){return vectra::len(p-s.at)<s.reach+pad+.25f?1.f:0.f;});
  giveBack(level);
  for(auto [j,q]:gain){auto& c=props[size_t(j)];if(q<0)c.heat.over=std::max(0.f,c.heat.over+q/capacity(c));else warm(c,q);}
  for(int i:crack)if(real(props[size_t(i)])){const bool grew=growth::is(props[size_t(i)]);const size_t said=g.m_sounds.size();g.breakClutter(level,size_t(i),{0,0,1});if(grew)for(size_t k=said;k<g.m_sounds.size();++k)g.m_sounds[k].aiRadius=-1;}
  std::vector<std::pair<int,int>> blow;for(auto it=w.barrels.begin();it!=w.barrels.end();){auto [L,x,y]=it->first;if(L==level&&it->second>4){blow.push_back({x,y});it=w.barrels.erase(it);}else ++it;}
  for(auto [x,y]:blow)if(world(level).tile(x,y)=='B')g.detonateBarrel(level,x,y);}
 // ---- Smothered: an extinguisher's powder (Smoke.cpp), or resonance ----
 // share(p, pad): how much of it lands on something that size there, 1 being plenty. Unlike water it is good for oil.
 template<class S> void smother(int level,S share){
  for(auto& c:list(level)){if(!real(c)||(!c.heat.alight&&c.heat.over<60))continue;if(const float s=share(vectra::propCentre(c),c.footprint()*.5f);s>0)wet(level,c,s);}
  if(!w.flesh.empty()){auto put=[&](const Whose& who,Point3 at){const auto it=w.flesh.find(who);if(it==w.flesh.end()||!it->second.heat.alight)return;const float s=share(at,.3f);if(s<=0)return;auto& h=it->second.heat;h.wet+=2*s;if(h.wet>=1)quench(level,it->second,at);};
   souls(level,[&](int id,Vec2 p,float z,float height){if(standsOn(id)==level)put({int(heat::Flesh::Player),0,id},{p.x,p.y,z+height*.5f});});people(level,[&](size_t i,Vec2 p,float z,float height){put({int(heat::Flesh::Person),0,int(i)},{p.x,p.y,z+height*.5f});});
   fallen(level,[&](const Whose& who,const std::array<Point3,3>& at){put(who,at[1]);});
   auto& foes=enemies(level);for(size_t i=0;i<foes.size();++i)if(foes[i].alive)put({int(heat::Flesh::Creature),level,int(i)},{foes[i].pos.x,foes[i].pos.y,(foes[i].bodyBottom()+foes[i].bodyTop())*.5f});}
  if(const Cloths* on=g.clothsOn(level))for(auto& [where,rag]:w.rags){if(where.first!=level||where.second<0||size_t(where.second)>=on->size()||!rag.alight())continue;const auto& r=*(*on)[size_t(where.second)];if(int(rag.warm.size())!=r.beads)continue;
   for(int n=0;n<r.beads;++n)if(!r.isGone(n)&&rag.warm[size_t(n)]>0&&share(r.space.bodies[size_t(n)].x,.12f)>0)rag.warm[size_t(n)]=-1;}
  const World& W=world(level);for(auto& [where,h]:w.doors){if(where.first!=level||!h.alight||where.second<0||size_t(where.second)>=W.doors().size()||!hangs(W.doors()[size_t(where.second)]))continue;const Leaf l=leafOf(W,W.doors()[size_t(where.second)]);
   if(const float s=std::max({share(l.mid(.3f),.4f),share(l.mid(1),.4f),share(l.mid(1.7f),.4f)});s>0)wetDoor(level,l,h,s*.7f);}
  for(auto& p:g.m_puddles)if(p.level==level&&p.alight>0)if(const float s=share(p.at,p.radius);s>0){p.powder+=2*s;if(p.powder>=.5f){p.powder=1;p.alight=0;puff(level,p.at,p.radius*.5f,heat::Kind::Smoke,3);}}}
 // A stone that has had enough. It goes to whoever is nearest that it can see, and failing them to something metal.
 void giveBack(int level){for(auto it=w.drunk.begin();it!=w.drunk.end();){if(it->first.first!=level){++it;continue;}auto& stone=it->second;stone.amount=std::max(0.f,stone.amount-Tick*.02f);if(stone.amount<=0){it=w.drunk.erase(it);continue;}
   if(stone.amount<tune("resonance.full",.22f)){++it;continue;}stone.amount=0;const World& W=world(level);const Point3 from=stone.at+Point3{0,0,.15f};float best=4.5f;Point3 to{};std::function<void()> hurt;
   auto offer=[&](Point3 heart,std::function<void()> then){const float d=vectra::len(heart-from);if(d>=best||!W.rayClear({from.x,from.y},from.z,{heart.x,heart.y},heart.z,true,false))return;best=d;to=heart;hurt=std::move(then);};
   const Vec2 at{from.x,from.y};
   souls(level,[&](int id,Vec2 p,float z,float height){offer({p.x,p.y,z+height*.6f},[this,id,at,level]{hurtSoul(id,14,at+shift(level));});});
   people(level,[&](size_t i,Vec2 p,float z,float h){offer({p.x,p.y,z+h*.65f},[this,i,p,at,from]{g.damageFriendly(i,18,at);g.upset(i,from,normalized(p-at)*1.8f,.7f);});});
   {auto& foes=enemies(level);for(size_t i=0;i<foes.size();++i)if(foes[i].alive)offer({foes[i].pos.x,foes[i].pos.y,(foes[i].bodyBottom()+foes[i].bodyTop())*.5f},[this,i,level]{auto& e=enemies(level)[i];g.applyEnemyDamage(e,30,false,false,level);});}
   if(!hurt){for(const auto& c:list(level))if(real(c)&&conducts(c))offer(vectra::propCentre(c),[]{});}
   if(!hurt){const float a=unitOf(w.tick)*6.283f;to=from+Point3{std::cos(a)*1.2f,std::sin(a)*1.2f,0};to.z=W.supportBelow(to.x,to.y,from.z);hurt=[]{};}
   arc(level,from,to,.4f,1.4f,true,true);hear(level,Sound::LeadArc,from,1,.7f);hurt();++it;}}
 // Water thrown on a fire: every frame, since a drop is past a crate in two.
 void douse(){auto& drops=g.m_liquidDrops;if(drops.empty())return;
  for(size_t k=0;k<drops.size();){const auto& d=drops[k];if(d.kind!=liquid::Kind::Water){++k;continue;}bool gone=false;
   if(g.chunkResident(d.level))for(auto& c:list(d.level)){if(!real(c)||(!c.heat.alight&&c.heat.over<60))continue;if(away(c,d.p)>.06f)continue;
     // A fire this size wants a third of a millimetre over all of it. Generous, but so is anyone who throws a bottle at a fire.
     wet(d.level,c,d.volume/(std::max(.03f,skin(c))*.00022f));gone=true;break;}
   if(!gone&&g.chunkResident(d.level)){// A mouthful does nothing for a man on fire. A bottle does.
    auto splash=[&](const Whose& who,Point3 at){const auto it=w.flesh.find(who);if(gone||it==w.flesh.end()||!it->second.heat.alight)return;auto& h=it->second.heat;h.wet+=d.volume/.00022f;gone=true;if(h.wet>=1)quench(d.level,it->second,at);};
    auto near=[&](Vec2 p,float z,float height,float r){return length(Vec2{d.p.x,d.p.y}-p)<r&&d.p.z>z&&d.p.z<z+height;};
    if(!w.flesh.empty()){souls(d.level,[&](int id,Vec2 p,float z,float height){if(near(p,z,height,.32f))splash({int(heat::Flesh::Player),0,id},d.p);});people(d.level,[&](size_t i,Vec2 p,float z,float height){if(near(p,z,height,.32f))splash({int(heat::Flesh::Person),0,int(i)},d.p);});
     fallen(d.level,[&](const Whose& who,const std::array<Point3,3>& at){for(const auto& p:at)if(vectra::len(V3{p.x-d.p.x,p.y-d.p.y,p.z-d.p.z})<.4f){splash(who,d.p);return;}});
     auto& foes=enemies(d.level);for(size_t i=0;i<foes.size();++i)if(foes[i].alive&&near(foes[i].pos,foes[i].bodyBottom(),foes[i].bodyTop()-foes[i].bodyBottom(),foes[i].radius()+.1f))splash({int(heat::Flesh::Creature),d.level,int(i)},d.p);}
    if(const Cloths* on=gone?nullptr:g.clothsOn(d.level))for(auto& [where,rag]:w.rags){if(where.first!=d.level||size_t(where.second)>=on->size()||!rag.alight())continue;const auto& r=*(*on)[size_t(where.second)];if(int(rag.warm.size())!=r.beads)continue;
     for(int n=0;n<r.beads;++n)if(!r.isGone(n)&&rag.warm[size_t(n)]>0&&vectra::len(r.space.bodies[size_t(n)].x-V3{d.p.x,d.p.y,d.p.z})<r.spacing*.8f){if(rag.warm[size_t(n)]>=1&&w.tick%2==0)puff(d.level,d.p,.1f,heat::Kind::Steam,.8f);rag.warm[size_t(n)]=-1;gone=true;}}}
   if(!gone&&!w.doors.empty()&&g.chunkResident(d.level)){const World& W=world(d.level);for(auto& [where,h]:w.doors){if(where.first!=d.level||(!h.alight&&h.over<60)||where.second<0||size_t(where.second)>=W.doors().size()||!hangs(W.doors()[size_t(where.second)]))continue;
     const Leaf l=leafOf(W,W.doors()[size_t(where.second)]);if(d.p.z<l.base||d.p.z>l.base+l.tall||fromLeaf(l,{d.p.x,d.p.y})>Door::SwingFace+.06f)continue;wetDoor(d.level,l,h,d.volume/(1.2f*.00022f));gone=true;break;}}
   if(!gone)for(auto& p:g.m_puddles)if(p.level==d.level&&p.alight>0&&std::fabs(p.at.z-d.p.z)<.12f&&length(Vec2{p.at.x-d.p.x,p.at.y-d.p.y})<p.radius){
     // Water on burning oil. Nobody ever learns.
     p.radius=std::min(1.2f,p.radius*1.004f);puff(d.level,p.at,p.radius*.5f,heat::Kind::Steam,.6f);gone=true;break;}
   if(gone)drops.erase(drops.begin()+long(k));else ++k;}}
 // ---- Current ----
 struct Source {Point3 at{};bool lead=false;int hazard=-1;};
 void shock(int level,Point3 from,int who,Point3 heart,const std::function<void()>& hurt){auto& v=w.victims[who];if(g.m_elapsed<v.shock)return;v.shock=g.m_elapsed+.55f;arc(level,from,heart,.16f,.8f,true);hear(level,Sound::LeadArc,from,.6f,1.15f);hurt();}
 void current(int level){auto& props=list(level);const auto& W=world(level);
  std::vector<Source> sources;
  for(size_t i=0;i<W.leads().size()&&i<W.leadRopes().size();++i){const auto& l=W.leads()[i];const auto& r=W.leadRopes()[i];if(l.live&&r.torn&&r.points.size()>=2)sources.push_back({r.points.back(),true,-1});}
  // A live floor, only for what has been moved into it: what the map's author stood there was tried as it stands.
  for(int i=0;i<int(W.hazards().size());++i){const auto& h=W.hazards()[size_t(i)];if(h.kind==Hazard::Kind::Electricity&&g.hazardActive(h))sources.push_back({{(h.x1+h.x2)*.5f,(h.y1+h.y2)*.5f,h.bottom},false,i});}
  bool was=false;for(auto& c:props){was|=c.heat.live;c.heat.live=false;}
  if(sources.empty())return;w.busy|=was;std::vector<Box> boxes;
  const Vec2 home=g.chunkOffset(level);
  auto moved=[&](const Clutter& c){return !c.authored||(c.traits&&c.traits->conducts>0)||length(c.pos+home-c.home)>.08f||std::fabs(c.z-c.homeZ)>.08f;};
  // Through everything that carries it: props by touch, puddles by lying in them, a pool as far as four metres.
  struct Wet {Point3 at;float radius;};std::vector<Wet> wets;std::vector<int> queue;std::vector<char> puddled(g.m_puddles.size(),0);
    auto energise=[&](int i){auto& c=props[size_t(i)];if(c.heat.live)return;c.heat.live=true;queue.push_back(i);++w.live;};
  std::function<void(Point3)> flood;
  auto intoPuddle=[&](size_t k){if(puddled[k])return;puddled[k]=1;const auto p=g.m_puddles[k];wets.push_back({p.at,p.radius});};
  flood=[&](Point3 at){const float s=W.waterSurface(at.x,at.y,at.z);if(s>-900&&at.z<s+.02f&&s-W.supportBelow(at.x,at.y,at.z+.05f)>.01f){for(const auto& o:wets)if(o.radius>2&&length(Vec2{o.at.x-at.x,o.at.y-at.y})<1.5f)return;wets.push_back({{at.x,at.y,s},4.f});}
   for(size_t k=0;k<g.m_puddles.size();++k){const auto& p=g.m_puddles[k];if(p.level==level&&p.kind!=liquid::Kind::Oil&&std::fabs(p.at.z-at.z)<.06f&&length(Vec2{p.at.x-at.x,p.at.y-at.y})<p.radius+.02f)intoPuddle(k);}};
  for(const auto& s:sources){
   if(s.lead){flood(s.at);for(int i=0;i<int(props.size());++i){auto& c=props[size_t(i)];if(!real(c)||away(c,s.at)>.05f)continue;
     if(conducts(c)){if(!c.heat.live)energise(i);}
     // An arc is a very small, very hot fire.
     if(burns(c)&&!c.heat.alight)warm(c,1500);
     if((w.tick+unsigned(i))%4==0)g.sparkBurst(level,s.at,vectra::norm(s.at-vectra::propCentre(c)),.95f,12);}
    for(auto& p:g.m_puddles)if(p.level==level&&std::fabs(p.at.z-s.at.z)<.08f&&length(Vec2{p.at.x-s.at.x,p.at.y-s.at.y})<p.radius)lightOil(p);}
   else{const auto& h=W.hazards()[size_t(s.hazard)];for(int i=0;i<int(props.size());++i){const auto& c=props[size_t(i)];if(!real(c)||!conducts(c)||c.heat.live||c.pos.x<h.x1||c.pos.x>h.x2||c.pos.y<h.y1||c.pos.y>h.y2||c.z>h.top||!moved(c))continue;
     // (In it means standing on it, not flying over it.)
     if(c.z-W.supportBelow(c.pos.x,c.pos.y,c.z+.05f)<.04f||c.z<W.waterSurface(c.pos.x,c.pos.y,c.z))energise(i);}}}
  if(!queue.empty()||!wets.empty())boxes=boxesOf(props);
  for(size_t q=0,seen=0;q<queue.size()||seen<wets.size();){
   if(q<queue.size()){const int i=queue[q++];for(int j=0;j<int(props.size());++j){auto& o=props[size_t(j)];if(j==i||!real(o)||o.heat.live||!conducts(o)||!meet(boxes[size_t(i)],boxes[size_t(j)],TouchGap)||!touching(props[size_t(i)],o,TouchGap))continue;energise(j);}
    const auto& c=props[size_t(i)];flood({c.pos.x,c.pos.y,c.z});}
   else{const auto pool=wets[seen++];for(int j=0;j<int(props.size());++j){auto& o=props[size_t(j)];if(!real(o)||o.heat.live||!conducts(o)||length(Vec2{o.pos.x-pool.at.x,o.pos.y-pool.at.y})>pool.radius+o.footprint()*.5f||o.z>pool.at.z+.03f||o.z+o.height()<pool.at.z-1.5f)continue;energise(j);}}}
  if(queue.empty()&&wets.empty())return;w.busy=true;
  // What it does on the way through: heats, spits, and finds whoever is touching.
  for(int i:queue){auto& c=props[size_t(i)];if(c.material()==PropMaterial::Electronic)warm(c,capacity(c)*3.f);else warm(c,capacity(c)*.6f);
   if(unitOf(w.tick*31u+unsigned(i)*977u)<.09f){const auto s=c.size();auto spot=[&](unsigned k){const float x=unitOf(k*7u+w.tick)-.5f,y=unitOf(k*13u+w.tick*3u)-.5f;const auto r=c.rotate(x*s[0],y*s[1],s[2]*.5f);const V3 m=vectra::propCentre(c);return Point3{m.x+r[0],m.y+r[1],m.z+r[2]+.004f};};arc(level,spot(unsigned(i)+1),spot(unsigned(i)+2),.12f,.55f);}}

  auto reachOf=[&](Vec2 p,float feet,float height,float r,Point3& from){for(int i:queue){const auto& c=props[size_t(i)];if(awayFrom(c,p,feet,height,r)<.05f){const V3 m=vectra::propCentre(c);const Vec2 d=normalized(p-Vec2{m.x,m.y});from={m.x+d.x*c.footprint()*.5f,m.y+d.y*c.footprint()*.5f,std::clamp(feet+.8f,c.z,c.z+c.height())};return true;}}
   for(const auto& k:wets)if(length(p-Vec2{k.at.x,k.at.y})<k.radius+r*.5f&&feet<k.at.z+.03f){from={k.at.x+(p.x-k.at.x)*.7f,k.at.y+(p.y-k.at.y)*.7f,k.at.z};return true;}return false;};
  // By touch, by standing in it, or by carrying the thing.
  souls(level,[&](int id,Vec2 p,float z,float height){Point3 from;bool touched=reachOf(p,z,height,.2f,from);
   if(!touched)for(int i:queue)if(id==0?level==g.m_level&&i==g.m_heldClutter:props[size_t(i)].netHolder==id){from=vectra::propCentre(props[size_t(i)]);touched=true;break;}
   if(touched)shock(level,from,-1-id,{p.x,p.y,z+height*.6f},[&]{hurtSoul(id,8,Vec2{from.x,from.y}+shift(level));});});
  people(level,[&](size_t i,Vec2 p,float z,float h){Point3 f;if(reachOf(p,z,h,.2f,f))shock(level,f,int(i),{p.x,p.y,z+h*.65f},[&]{const Vec2 d=normalized(p-Vec2{f.x,f.y});g.damageFriendly(i,9,{f.x,f.y});g.upset(i,f,d*1.6f,.6f);});});
  auto& foes=enemies(level);for(size_t i=0;i<foes.size();++i){auto& e=foes[i];if(!e.alive)continue;Point3 f;if(reachOf(e.pos,e.bodyBottom(),e.bodyTop()-e.bodyBottom(),e.radius(),f))shock(level,f,(1<<16)+(level<<10)+int(i),{e.pos.x,e.pos.y,(e.bodyBottom()+e.bodyTop())*.5f},[&]{g.applyEnemyDamage(e,14,false,false,level);});}}
 // Rounds and sparks that landed since last we looked: oil and paper mind.
 void igniters(){const float since=w.impacts;w.impacts=g.m_elapsed;if(since<0||since>g.m_elapsed)return;
  for(size_t k=0;k<g.m_bulletImpacts.size();++k){const auto m=g.m_bulletImpacts[k];if(m.time<=since||m.blood||m.tint!=0)continue;oilNear(m.level,{m.pos.x,m.pos.y,m.z},.12f);}
  for(size_t k=0;k<g.m_sparkBursts.size();++k){const auto b=g.m_sparkBursts[k];if(b.time<=since||b.time>g.m_elapsed||b.count<8)continue;
   if(!g.chunkResident(b.level))continue;const float floor=world(b.level).supportBelow(b.at.x,b.at.y,b.at.z+.02f);if(b.at.z-floor<1.3f)oilNear(b.level,{b.at.x,b.at.y,floor},.35f);
   auto& props=list(b.level);for(auto& c:props)if(real(c)&&burns(c)&&!c.heat.alight&&c.mass()<2&&away(c,b.at)<.12f)warm(c,60.f*float(b.count)*b.heat);}}
 bool oilNear(int level,Point3 at,float reach){bool lit=false;for(auto& p:g.m_puddles)if(p.level==level&&std::fabs(p.at.z-at.z)<.15f&&length(Vec2{p.at.x-at.x,p.at.y-at.y})<p.radius+reach)lit|=lightOil(p);return lit;}
 // "heat": per map, each prop that is warm, wet, burning or burnt, by its place, after "props" (it indexes their lists).
 // Version 2: then who is or was on fire (a person by the map and place he was written in), and each cloth's beads.
 // Version 3: then each door that is or was. Puddles, lit or not, are their own section's (Liquids.cpp). A player on
 // fire is not written: loading a save puts him out, which is more than he deserves. A save from before fire was invented
 // lights what its map says is alight.
 static void save(){Game::registerSaveSection({.name="heat",.version=3,
  .write=[](Game& g,SaveOut& out){std::vector<std::pair<int,std::vector<int>>> maps;
   for(int level=0;level<g.chunkCount();++level){const auto& l=g.m_chunks[size_t(level)].clutter;std::vector<int> told;for(int i=0;i<int(l.size());++i)if(l[size_t(i)].model>=0&&!l[size_t(i)].broken&&!(l[size_t(i)].heat.cold()&&l[size_t(i)].heat.wet<=0))told.push_back(i);if(!told.empty())maps.push_back({level,told});}
   struct Told {int kind,level,index;heat::State h;bool dead;};std::vector<Told> skins;
   if(const auto* w=g.m_heat.peek<Works>())for(const auto& [who,s]:w->flesh){auto [kind,level,index]=who;if(kind==int(heat::Flesh::Player)||(s.heat.cold()&&s.heat.wet<=0))continue;
    if(kind==int(heat::Flesh::Person)){if(index<0||size_t(index)>=g.m_friendlyActors.size())continue;const auto& a=g.m_friendlyActors[size_t(index)];if(a.summon)continue;level=a.homeLevel;index=int(a.homeActor);}skins.push_back({kind,level,index,s.heat,s.dead});}
   std::vector<std::pair<std::pair<int,int>,const Rag*>> rags;if(const auto* w=g.m_heat.peek<Works>())for(const auto& [where,r]:w->rags)if(!r.burnt.empty())rags.push_back({where,&r});
   std::vector<std::pair<std::pair<int,int>,heat::State>> doors;if(const auto* w=g.m_heat.peek<Works>())for(const auto& [where,h]:w->doors)if((!h.cold()||h.wet>0)&&where.first<g.chunkCount())doors.push_back({where,h});
   if(maps.empty()&&skins.empty()&&rags.empty()&&doors.empty())return;int n=int(maps.size());out(n);
   for(auto& [level,told]:maps){int l=level,count=int(told.size());out(l,count);for(int i:told){auto h=g.m_chunks[size_t(level)].clutter[size_t(i)].heat;int index=i;out(index,h.over,h.burnt,h.age,h.wet,h.alight);}}
   int people=int(skins.size());out(people);for(auto& t:skins)out(t.kind,t.level,t.index,t.h.over,t.h.burnt,t.h.age,t.h.wet,t.h.alight,t.dead);
   int cloths=int(rags.size());out(cloths);for(auto& [where,r]:rags){int level=where.first,index=where.second,beads=int(r->burnt.size());out(level,index,beads);for(int b=0;b<beads;++b){float t=r->warm[size_t(b)],u=r->burnt[size_t(b)];out(t,u);}}
   int leaves=int(doors.size());out(leaves);for(auto& [where,h]:doors){int level=where.first,index=where.second;out(level,index,h.over,h.burnt,h.age,h.wet,h.alight);}},
  .read=[](Game& g,SaveIn& in,int version){for(int level=0;level<g.chunkCount();++level)for(auto& c:g.m_chunks[size_t(level)].clutter)c.heat={};
   int n=0;in(n);if(n<0||n>g.chunkCount())throw std::runtime_error("invalid heat chunk count");
   for(int k=0;k<n;++k){int level=0,count=0;in(level,count);if(level<0||level>=g.chunkCount())throw std::runtime_error("invalid heat chunk");auto& l=g.m_chunks[size_t(level)].clutter;if(count<1||size_t(count)>l.size())throw std::runtime_error("invalid heat count");
    for(int j=0;j<count;++j){int index=0;heat::State h;in(index,h.over,h.burnt,h.age,h.wet,h.alight);if(index<0||size_t(index)>=l.size()||!(h.over>=0&&h.over<=2000)||!(h.burnt>=0&&h.burnt<=1)||!(h.wet>=0&&h.wet<=1)||!(h.age>=0))throw std::runtime_error("invalid heat");l[size_t(index)].heat=h;}}
   auto& w=g.m_heat.get<Works>();w=Works{};w.busy=true;g.clothAgain();if(version<2)return;
   auto sane=[](const heat::State& h){return h.over>=0&&h.over<=2000&&h.burnt>=0&&h.burnt<=1&&h.wet>=0&&h.wet<=2&&h.age>=0;};
   int people=0;in(people);if(people<0||people>4096)throw std::runtime_error("invalid burning count");
   for(int k=0;k<people;++k){int kind=0,level=0,index=0;Skin s;in(kind,level,index,s.heat.over,s.heat.burnt,s.heat.age,s.heat.wet,s.heat.alight,s.dead);if(kind<0||kind>2||level<0||level>=g.chunkCount()||index<0||!sane(s.heat))throw std::runtime_error("invalid burning body");
    if(kind==int(heat::Flesh::Person))w.told.push_back({level,index,s});else w.flesh[{kind,level,index}]=s;}
   int cloths=0;in(cloths);if(cloths<0||cloths>4096)throw std::runtime_error("invalid burning cloth count");
   for(int k=0;k<cloths;++k){int level=0,index=0,beads=0;in(level,index,beads);if(level<0||level>=g.chunkCount()||index<0||beads<1||beads>256)throw std::runtime_error("invalid burning cloth");Rag r;for(int b=0;b<beads;++b){float t=0,u=0;in(t,u);if(!(t>=-1&&t<=1)||!(u>=0&&u<=1))throw std::runtime_error("invalid burning cloth bead");r.warm.push_back(t);r.burnt.push_back(u);}w.rags[{level,index}]=std::move(r);}
   if(version<3)return;int leaves=0;in(leaves);if(leaves<0||leaves>4096)throw std::runtime_error("invalid burning door count");
   for(int k=0;k<leaves;++k){int level=0,index=0;heat::State h;in(level,index,h.over,h.burnt,h.age,h.wet,h.alight);if(level<0||level>=g.chunkCount()||index<0||index>=4096||!sane(h))throw std::runtime_error("invalid burning door");w.doors[{level,index}]=h;}},
  .absent=[](Game& g){g.m_heat.get<Works>()=Works{};g.clothAgain();for(int level=0;level<g.chunkCount();++level)for(auto& c:g.m_chunks[size_t(level)].clutter)g.seedHeat(c);}});}
 // A door the map wants alight, not yet lit.
 bool doorsWait(int level)const{const auto& all=world(level).doors();for(int i=0;i<int(all.size());++i)if(all[size_t(i)].alight&&hangs(all[size_t(i)])&&!w.doors.contains({level,i}))return true;return false;}
 void step(){if(w.impacts>g.m_elapsed+.01f){w.victims.clear();w.barrels.clear();w.drained.clear();w.drunk.clear();w.smokes.clear();w.flesh.clear();w.rags.clear();w.doors.clear();g.clothAgain();}
  std::erase_if(w.flesh,[&](const auto& e){return std::get<0>(e.first)==int(heat::Flesh::Player)&&standsOn(std::get<2>(e.first))<0;});   // (the dead respawn unburnt)
  ++w.tick;w.busy=false;w.hot=w.live=0;igniters();
  for(int level=0;level<g.chunkCount();++level)if(const Cloths* on=g.clothsOn(level))for(int i=0;i<int(on->size());++i){const auto& r=*(*on)[size_t(i)];if(r.spec.alight&&!w.rags.contains({level,i}))if(Rag* k=rag(level,i)){k->warm[size_t((r.rows-1)*r.cols+(r.rows>1?r.cols/2:r.cols-1))]=1;w.busy=true;}}
  for(int level=0;level<g.chunkCount();++level)if(g.chunkResident(level)&&doorsWait(level)){const auto& all=world(level).doors();for(int i=0;i<int(all.size());++i)if(all[size_t(i)].alight&&hangs(all[size_t(i)])&&!w.doors.contains({level,i})&&lightDoor(level,i)){w.doors[{level,i}].age=4;w.doors[{level,i}].over=FlameTop*.8f;}}
  doorsAsBurnt();
  ragsAsBurnt();std::vector<heat::Fire> fires;
  for(int level=0;level<g.chunkCount();++level)if(g.chunkResident(level)){current(level);burn(level,fires);}
  std::erase_if(w.smokes,[&](const heat::Fire& f){return g.m_elapsed>f.until+6||f.since>g.m_elapsed+1;});
  w.fires=std::move(fires);w.fires.insert(w.fires.end(),w.smokes.begin(),w.smokes.end());w.busy|=!w.smokes.empty();
  if(w.victims.size()>64)w.victims.clear();}
};
const std::vector<heat::Fire>& Game::fires()const{static const std::vector<heat::Fire> none;const auto* w=m_heat.peek<Works>();return w?w->fires:none;}
void Game::warmClutter(int level,size_t index,float joules){if(m_netPropsRemote)return;HeatWork h(*this);auto& l=h.list(level);if(index<l.size())h.warm(l[index],joules);}
bool Game::igniteClutter(int level,size_t index){if(m_netPropsRemote)return false;HeatWork h(*this);auto& l=h.list(level);return index<l.size()&&h.light(level,l[index]);}
// A load makes its people after it has read the sections: now there is somebody to be on fire.
void Game::heatSettled(){auto& w=m_heat.get<Works>();for(const auto& [level,index,s]:w.told)for(size_t i=0;i<m_friendlyActors.size();++i){const auto& a=m_friendlyActors[i];if(!a.summon&&a.homeLevel==level&&int(a.homeActor)==index)w.flesh[{int(heat::Flesh::Person),0,int(i)}]=s;}w.told.clear();HeatWork(*this).doorsAsBurnt();}
bool Game::igniteDoor(int level,int index){if(m_netPropsRemote||level<0||level>=chunkCount())return false;return HeatWork(*this).lightDoor(level,index);}
const heat::State* Game::doorHeat(int level,int index)const{const auto* w=m_heat.peek<Works>();if(!w||w->doors.empty())return nullptr;const auto it=w->doors.find({level,index});return it==w->doors.end()?nullptr:&it->second;}
bool Game::igniteFlesh(heat::Flesh kind,int level,int index){if(m_netPropsRemote||index<0||level<0||level>=chunkCount())return false;HeatWork h(*this);const Whose who{int(kind),person(int(kind))?0:level,index};if(kind==heat::Flesh::Player&&h.standsOn(index)<0)return false;if(!h.takesFire(level,who))return false;auto& s=h.w.flesh[who];if(s.heat.burnt>=1)return false;h.lightSkin(level,s);return true;}
bool Game::fleshAlight(heat::Flesh kind,int level,int index)const{const auto* w=m_heat.peek<Works>();if(!w||w->flesh.empty())return false;const auto it=w->flesh.find({int(kind),person(int(kind))?0:level,index});return it!=w->flesh.end()&&it->second.heat.alight;}
float Game::fleshBurnt(heat::Flesh kind,int level,int index)const{const auto* w=m_heat.peek<Works>();if(!w||w->flesh.empty())return 0;const auto it=w->flesh.find({int(kind),kind==heat::Flesh::Person?0:level,index});return it==w->flesh.end()?0:it->second.heat.burnt;}
bool Game::igniteCloth(int index,int bead){if(m_netPropsRemote)return false;HeatWork h(*this);auto* k=h.rag(m_clothLevel,index);if(!k||bead<0||size_t(bead)>=k->warm.size()||k->burnt[size_t(bead)]>=1)return false;k->warm[size_t(bead)]=1;h.w.busy=true;return true;}
const std::vector<float>* Game::clothBurnt(int index)const{const auto* w=m_heat.peek<Works>();if(!w||w->rags.empty())return nullptr;const auto it=w->rags.find({m_clothLevel,index});return it==w->rags.end()||it->second.burnt.empty()?nullptr:&it->second.burnt;}
// Whether a map's cloth has anything to do with fire just now: flames on the map, a cloth that is hot, or authored alight
// and not yet lit, or one in pieces that are still coming down.
bool Game::clothStirs(int level){const auto& w=m_heat.get<Works>();
 for(const auto& f:w.fires)if(f.level==level&&f.kind==heat::Kind::Flame)return true;
 for(const auto& [where,r]:w.rags)if(where.first==level&&r.stirred())return true;
 const auto& specs=chunkWorld(level).cloths();for(int i=0;i<int(specs.size());++i)if(specs[size_t(i)].alight&&!w.rags.contains({level,i}))return true;
 if(const auto* on=clothsOn(level))for(const auto& r:*on)if(!r->gone.empty()&&!r->asleep())return true;
 return false;}
void Game::smotherFires(int level,Point3 from,Point3 d,float reach,float dt){if(m_netPropsRemote)return;const float much=dt*tune("extinguisher.puts",.45f);
 HeatWork(*this).smother(level,[&](Point3 p,float pad){const Point3 q=p-from;const float along=q.x*d.x+q.y*d.y+q.z*d.z;if(along<0||along>reach+pad+.2f)return 0.f;return vectra::len(q-d*along)<.18f+.25f*along+pad?much:0.f;});}
void Game::smotherRound(int level,Point3 at,float r){if(m_netPropsRemote)return;const World& W=chunkWorld(level);HeatWork(*this).smother(level,[&](Point3 p,float pad){return vectra::len(p-at)<r+pad&&W.rayClear({at.x,at.y},at.z,{p.x,p.y},p.z,true,false,false,true)?1.f:0.f;});}
bool Game::igniteOil(int level,Point3 at,float reach){if(m_netPropsRemote)return false;HeatWork h(*this);return h.oilNear(level,at,reach);}
void Game::updateHeat(float dt){
 // A match guest's props are the host's, and so are its fires: it draws them, and works out nothing (MatchWorld.cpp).
 if(dt<=0)return;if(m_netPropsRemote){guestHeat(dt);return;}
 // The glance. Anything torn, spilt or lit gets a clock; a quiet map gets this one line.
 auto& w=m_heat.get<Works>();
 if(!w.busy){bool stir=!m_puddles.empty();for(int level=0;level<chunkCount()&&!stir;++level)if(chunkResident(level)){const auto& W=chunkWorld(level);for(size_t i=0;i<W.leads().size()&&i<W.leadRopes().size()&&!stir;++i)stir=W.leads()[i].live&&W.leadRopes()[i].torn;for(const auto& h:W.hazards())if(h.kind==Hazard::Kind::Electricity){stir=true;break;}}
  // A cloth the map wants alight, seen for the first time.
  if(!stir)for(int level=0;level<chunkCount()&&!stir;++level)if(const auto* on=clothsOn(level))for(int i=0;i<int(on->size())&&!stir;++i)stir=(*on)[size_t(i)]->spec.alight&&!w.rags.contains({level,i});
  if(!stir){HeatWork h(*this);for(int level=0;level<chunkCount()&&!stir;++level)if(chunkResident(level))stir=h.doorsWait(level);}
  if(!stir)for(const auto& j:flameJets())stir|=j.kind==FlameJet::Burning;
  if(!stir){w.clock=0;w.impacts=m_elapsed;if(!w.fires.empty())w.fires.clear();return;}}
 HeatWork h(*this);h.douse();w.clock+=std::min(dt,.25f);while(w.clock>=Tick-1e-5f){w.clock-=Tick;h.step();}}
// ---- A match: what the host says of its fires, and a guest hearing it ----
heat::Told Game::heatTold(int level){HeatWork h(*this);heat::Told out;if(!chunkResident(level))return out;
 for(const auto& c:h.list(level))if(real(c)&&c.netId&&c.netId!=Clutter::NetDebris&&(!c.heat.cold()||c.heat.wet>0||c.heat.live))out.props.push_back({c.netId,c.heat.over,c.heat.burnt,c.heat.alight,c.heat.live,c.heat.wet>.2f});
 for(const auto& [who,s]:h.w.flesh){const auto [kind,where,index]=who;const bool person=kind==int(heat::Flesh::Person);if(kind==int(heat::Flesh::Player))continue;   // (his flames are in Fires; there is nothing else to him)
  if(person?size_t(index)>=m_friendlyActors.size()||m_friendlyActors[size_t(index)].level!=level:where!=level)continue;if(s.heat.burnt>0||s.heat.alight)out.skins.push_back({kind,index,s.heat.burnt,s.heat.alight});}
 for(const auto& [where,r]:h.w.rags)if(where.first==level&&std::any_of(r.burnt.begin(),r.burnt.end(),[](float b){return b>0;}))out.rags.push_back({where.second,r.burnt});
 for(const auto& [where,s]:h.w.doors)if(where.first==level&&(s.alight||s.burnt>0))out.doors.push_back({where.second,s.burnt,s.alight,s.burnt>=1});
 return out;}
void Game::hearHeat(int level,const heat::Told& told){HeatWork h(*this);auto& w=h.w;
 std::map<unsigned,const heat::Told::Prop*> props;for(const auto& p:told.props)props[p.id]=&p;
 for(auto& c:h.list(level)){const auto it=c.netId?props.find(c.netId):props.end();if(it==props.end()){if(!c.heat.cold()||c.heat.wet>0||c.heat.live)c.heat={};continue;}
  const auto& p=*it->second;c.heat.over=p.over;c.heat.burnt=p.burnt;c.heat.alight=p.alight;c.heat.live=p.live;c.heat.wet=p.wet?.8f:0;}
 std::erase_if(w.flesh,[&](const auto& e){const auto [kind,where,index]=e.first;return kind==int(heat::Flesh::Person)?size_t(index)>=m_friendlyActors.size()||m_friendlyActors[size_t(index)].level==level:where==level;});
 for(const auto& p:told.skins){auto& s=w.flesh[{p.kind,p.kind==int(heat::Flesh::Person)?0:level,p.index}].heat;s.burnt=p.burnt;s.alight=p.alight;}
 // Doors: one he watched burn comes down in front of him; one that went before he came is simply not there.
 {const auto& all=chunkWorld(level).doors();
  for(auto it=w.doors.begin();it!=w.doors.end();){const int i=it->first.second;if(it->first.first!=level||std::any_of(told.doors.begin(),told.doors.end(),[&](const auto& d){return d.index==i;})){++it;continue;}if(i>=0&&size_t(i)<all.size()&&all[size_t(i)].burntOut)h.ground(level).breakDoor(i,false);it=w.doors.erase(it);}
  for(const auto& d:told.doors){if(d.index<0||size_t(d.index)>=all.size())continue;const bool watched=w.doors.contains({level,d.index});auto& s=w.doors[{level,d.index}];s.burnt=d.burnt;s.alight=d.alight;if(d.gone&&!all[size_t(d.index)].burntOut){if(watched)h.doorFalls(level,d.index,false);else h.ground(level).burnDoor(d.index);}}}
 // Cloth: what has burnt through lets go here too. If some of it is whole again, the map was restarted: hang it afresh.
 bool again=false;for(auto it=w.rags.begin();it!=w.rags.end();){if(it->first.first==level&&std::none_of(told.rags.begin(),told.rags.end(),[&](const auto& r){return r.index==it->first.second;})){again|=std::any_of(it->second.burnt.begin(),it->second.burnt.end(),[](float b){return b>=1;});it=w.rags.erase(it);}else ++it;}
 for(const auto& r:told.rags){auto& k=w.rags[{level,r.index}];for(size_t b=0;b<r.burnt.size()&&b<k.burnt.size();++b)again|=k.burnt[b]>=1&&r.burnt[b]<.99f;k.burnt=r.burnt;k.warm.resize(r.burnt.size());for(size_t b=0;b<r.burnt.size();++b)k.warm[b]=r.burnt[b]>0?1.f:0.f;}
 if(again&&level==m_clothLevel)clothAgain();}
void Game::hearFires(int level,const std::vector<heat::Fire>& list){auto& w=m_heat.get<Works>();std::vector<Works::Seen> next;for(auto& s:w.seen)if(s.fire.level!=level)next.push_back(s);
 for(const auto& f:list){Works::Seen s{f,f.at,m_elapsed};
  for(const auto& o:w.seen)if(o.fire.level==level&&o.fire.seed==f.seed&&o.fire.kind==f.kind&&vectra::len(o.fire.at-f.at)<2){s.fire.at=o.fire.at;s.fire.since=o.fire.since;if(f.kind!=heat::Kind::Flame)s.fire.until=o.fire.until;break;}
  next.push_back(s);}
 w.seen=std::move(next);}
void Game::guestHeat(float dt){auto* w=m_heat.peek<Works>();if(!w||(w->seen.empty()&&w->fires.empty()&&w->rags.empty()))return;HeatWork h(*this);auto& W=h.w;
 std::erase_if(W.seen,[&](const Works::Seen& s){return m_elapsed-s.heard>1.5f&&(s.fire.kind==heat::Kind::Flame||m_elapsed>s.fire.until+6);});
 W.fires.clear();const float k=std::min(1.f,dt*10);
 // His own flames stand where he does, not where the host last heard he was.
 const unsigned own=HeatWork::seedOf({int(heat::Flesh::Player),0,m_netSlot}),mine=(own^(own>>16))&0xffffu;
 for(auto& s:W.seen){auto& f=s.fire;f.at=f.at+(s.to-f.at)*k;if((f.seed&0xffffu)==mine&&f.kind==heat::Kind::Flame&&f.skirt>0){f.at={m_player.pos.x,m_player.pos.y,m_player.z+.28f*m_player.hullHeight()};f.level=m_level;}if(f.kind==heat::Kind::Flame){f.since+=dt;const Point3 v=windAt(f.level,f.at);f.lean=Vec2{v.x,v.y}*(.3f*(f.tall+f.skirt));if(const float l=length(f.lean),most=.8f*(f.tall+f.skirt);l>most)f.lean=f.lean*(most/l);}W.fires.push_back(f);}
 // Oil under a flame goes, as it is going on the host.
 for(size_t i=0;i<m_puddles.size();){auto& p=m_puddles[i];bool lit=false;if(p.kind==liquid::Kind::Oil)for(const auto& f:W.fires)lit|=f.kind==heat::Kind::Flame&&f.level==p.level&&f.skirt<=0&&std::fabs(f.at.z-p.at.z)<.2f&&length(Vec2{f.at.x-p.at.x,f.at.y-p.at.y})<p.radius+.1f;
  if(!lit){p.alight=0;++i;continue;}p.alight+=dt;p.volume-=(kPi*p.radius*p.radius*.00016f+1.5e-6f)*dt;if(p.volume<=4e-6f){m_puddles.erase(m_puddles.begin()+long(i));continue;}p.radius=puddleRadius(p.kind,p.volume);++i;}
 if(!W.rags.empty()&&m_level==m_clothLevel)h.ragsAsBurnt();}
// A blast's flash: oil under it lights, and what is near and will burn may.
void Game::blastHeat(Point3 origin){if(m_netPropsRemote)return;HeatWork h(*this);
 for(int level=0;level<chunkCount();++level)if(chunkResident(level)){const Vec2 s=h.shift(level);const Point3 at{origin.x-s.x,origin.y-s.y,origin.z};
  for(auto& p:m_puddles)if(p.level==level&&vectra::len(p.at-at)<2.6f+p.radius)h.lightOil(p);
  // Whoever was nearly on top of it goes up with it.
  auto near=[&](const Whose& who,Point3 p){const float d=vectra::len(p-at);if(d<1.5f&&h.takesFire(level,who)){auto& skin=h.w.flesh[who];if(!skin.heat.alight&&skin.heat.burnt<1)h.lightSkin(level,skin);}};
  h.souls(level,[&](int id,Vec2 p,float z,float height){if(h.standsOn(id)==level)near({int(heat::Flesh::Player),0,id},{p.x,p.y,z+height*.4f});});
  {const World& W=chunkWorld(level);for(int i=0;i<int(W.doors().size());++i){const Door& d=W.doors()[size_t(i)];if(!HeatWork::hangs(d))continue;const auto l=HeatWork::leafOf(W,d);const Point3 q{0,0,at.z-std::clamp(at.z,l.base,l.base+l.tall)};const float gap=std::hypot(HeatWork::fromLeaf(l,{at.x,at.y}),q.z);if(gap<2.2f){const float k=1-gap/2.2f;h.warmDoor(level,i,HeatWork::patch()*HeatWork::timber().ignites*k*k*1.15f);}}}
  h.people(level,[&](size_t i,Vec2 p,float z,float height){near({int(heat::Flesh::Person),0,int(i)},{p.x,p.y,z+height*.4f});});h.fallen(level,[&](const Whose& who,const std::array<Point3,3>& lies){near(who,lies[1]);});
  {auto& foes=h.enemies(level);for(size_t i=0;i<foes.size();++i)if(foes[i].alive)near({int(heat::Flesh::Creature),level,int(i)},{foes[i].pos.x,foes[i].pos.y,(foes[i].bodyBottom()+foes[i].bodyTop())*.5f});}
  for(auto& c:h.list(level)){if(!real(c)||!burns(c))continue;
   // What grows: as far as the blast is felt it is cooked through, and has half its dying done before the flames start. Close to,
   // there is nothing left to cook (blastProps).
   if(growth::is(c)){if(c.heat.burnt>=1)continue;const Point3 mid{c.pos.x,c.pos.y,c.z+c.height()*.5f};const float r=vectra::len(mid-at);if(r>growth::Reach)continue;
    const Point3 there=mid+Point3{s.x,s.y,0},way=r>.01f?(mid-at)*(1/r):Point3{0,0,1};if(tacticalGrenadeTrace(origin,there-way*std::min(.12f,c.footprint()*.5f)).kind==ShotKind::Solid)continue;
    c.heat.wet=0;if(h.light(level,c)||c.heat.alight)c.heat.burnt=std::max(c.heat.burnt,.45f);else c.heat.burnt=1;h.w.busy=true;continue;}
   const float d=away(c,at);if(d>2.2f)continue;
   // Soft light things catch outright close in; a crate wants to be on top of it.
   const float k=1-d/2.2f;h.warm(c,capacity(c)*fuel(c).ignites*k*k*(c.mass()<3?1.6f:1.15f));}}}
void Game::seedHeat(Clutter& c){c.heat={};if(c.traits&&c.traits->alight>0&&burns(c)){c.heat.alight=true;c.heat.age=4;c.heat.over=FlameTop*.8f;m_heat.get<Works>().busy=true;}}
namespace {const bool heatSave=[]{HeatWork::save();return true;}();}
}
