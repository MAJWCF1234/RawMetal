#include "Game.h"
#include <algorithm>
#include <cmath>
// Over things, and up onto things. One button: jump at something waist high and she goes over it if it is thin enough
// to go over, and up onto it if it is not. Held in the air it is a hand out for the edge.
// It is the haul the ladders already had (Climb.cpp), told where the lip is. Her own machine does all of it, as with
// any other step she takes, so a guest needs nobody's permission; the host only checks it did not go through a wall.
//
// How high: two metres, and not because it is a nice round number. A tuck jump has always got her feet to 2.06, so
// this opens no shelf, roof or shortcut that was not open already. A map can say less, or none (MAP climb=).
namespace retro {
namespace {
constexpr float Reach=2.f,Lowest=.45f;            // over this it is a climb; under it, a jump does it better
constexpr float Dropped=2.2f;                     // further down than this on the far side and it is not a wall, it is an edge
float smooth(float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}
float hullOf(int fit){return fit==2?Player::StandingHeight:fit==1?Player::CrouchedHeight:Player::ProneHeight;}
float eyeOf(int fit){return fit==2?Player::StandingEye:fit==1?Player::CrouchedEye:Player::ProneEye;}
}
float Game::climbReach()const{const auto* map=m_world.mapData();return map&&map->definition.climb>=0?map->definition.climb:Reach;}
// The top of the heaviest-looking loose thing under a hull at p, no higher than `feet`. Nobody can stand on a loose
// crate (Movement never let them), but anybody can put a hand on one and swing their legs across.
float Game::looseTop(Vec2 p,float feet,float radius)const{
 float best=-1e9f;
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const Vec2 at=p-(chunkOffset(level)-chunkOffset(m_level));const auto& list=chunkClutter(level);
  for(int i=0;i<int(list.size());++i){const auto& c=list[size_t(i)];if(c.model<0||c.broken||c.hung||c.mass()<8||(level==m_level&&i==m_heldClutter))continue;
   const auto e=c.extent();if(std::fabs(at.x-c.pos.x)>e[0]+radius||std::fabs(at.y-c.pos.y)>e[1]+radius)continue;
   if(const float top=c.z+c.height();top<=feet)best=std::max(best,top);}}
 return best;
}
// What is in front of her along `dir`, no further off than `arm`, whose top is between low and high and has room for
// some part of her on it. `skip` is how deep a thing she will go over rather than onto.
bool Game::ledgeAt(Vec2 dir,float arm,float low,float high,float skip,Ledge& out)const{
 const Vec2 p=m_player.pos;const float feet=m_player.z,step=m_player.grounded?.22f:0.f,hull=m_player.hullHeight();
 float face=-1;for(float s=.04f;s<=arm;s+=.04f)if(!hullFits(p+dir*s,feet+step,hull-step)){face=s;break;}
 if(face<0)return false;
 const Vec2 q=p+dir*(face+.05f);
 auto topOf=[&](Vec2 at,float most,bool& loose){const float fixed=groundHeight(at,most),prop=looseTop(at,most,.2f);loose=prop>fixed+.02f;return std::max(fixed,prop);};
 // The highest top that has air over it. A shelf with another shelf over it is why this is a loop.
 float top=0;int fit=-1;bool loose=false;
 for(float most=high;most>=low&&fit<0;){top=topOf(q,most,loose);if(top<low||top>most+.04f)return false;   // (the next map's floor answers from over her head too, and used to be asked for ever)
  for(int f=2;f>=0&&fit<0;--f)if(hullFits(q,top+.005f,hullOf(f)))fit=f;
  most=std::min(top,most)-.05f;}
 if(fit<0)return false;
 // Room to go up in, this side of it. A wall with a coping on it is wider at the top than where she is leaning, so she may
 // have to hang back a hand's width to get past the lip; every wall anybody bothered to finish has one.
 const float tucked=hullOf(std::min(fit,1));float back=-1;
 for(float b:{0.f,.06f,.12f,.18f}){bool clear=true;for(int i=1;i<=6&&clear;++i)clear=hullFits(p-dir*b,feet+(top+.005f-feet)*float(i)/6,tucked);if(clear){back=b;break;}}
 if(back<0)return false;
 out.back=back;
 out.in=dir;out.top=top;out.lip={q.x,q.y,top};
 for(float s=0;s<=face+.45f;s+=.03f){bool any=false;if(topOf(p+dir*s,top+.03f,any)>top-.06f&&std::max(groundHeight(p+dir*s,top+.03f,.01f),looseTop(p+dir*s,top+.03f,.01f))>top-.06f){const Vec2 at=p+dir*(s+.05f);out.lip={at.x,at.y,top};break;}}
 // Over: along the top until there is floor again on the far side.
 for(float s=face+.05f;s<=face+std::max(skip,loose?1.9f:0.f);s+=.06f){const Vec2 r=p+dir*s;
  if(!hullFits(r,top+.005f,tucked))break;
  bool prop=false;const float ground=topOf(r,top+.03f,prop);if(prop||ground>top-.3f)continue;
  if(ground<feet-Dropped||topOf(r+dir*.3f,top+.03f,prop)<feet-Dropped)break;   // nor a ledge the width of a boot with nothing after it
  const Vec2 clear=p+dir*(s+.05f);const float down=std::max(ground,top-.25f);int lands=-1;
  for(int f=2;f>=0&&lands<0;--f)if(hullFits(clear,down+.005f,hullOf(f))&&hullFits(clear,ground+.005f,hullOf(f)))lands=f;
  if(lands<0)break;
  out.over=true;out.fit=std::min(fit,1);out.lands=lands;out.land={clear.x,clear.y,down};return true;}
 if(loose)return false;
 // Onto: something under the middle of her, and not a handrail.
 for(float s:{face+.26f,face+.36f,face+.18f,face+.44f}){const Vec2 r=p+dir*s;int lands=-1;
  if(groundHeight(r,top+.03f,.03f)<top-.06f)continue;
  Vec2 at=r,across{};float side=0;const World& w=worldAt(at);if(w.railPerch(at.x,at.y,.2f,top,across,side))continue;
  for(int f=2;f>=0&&lands<0;--f)if(hullFits(r,top+.005f,hullOf(f)))lands=f;
  if(lands<0)continue;
  out.over=false;out.fit=std::min(fit,lands);out.lands=lands;out.land={r.x,r.y,groundHeight(r,top+.03f)};return true;}
 return false;
}
void Game::startVault(const Ledge& l,float speed,bool quiet){
 const float rise=std::max(0.f,l.top-m_player.z),far2=length(Vec2{l.land.x,l.land.y}-m_player.pos),tired=m_winded?1.35f:1.f;
 const float up=(l.over?.12f+(speed>4.5f?.13f:.18f)*rise:.20f+.30f*rise)*tired,across=(l.over?far2/std::max(3.f,speed):.30f)*tired;
 startHaul(l.land,up+across);
 auto& h=m_haul;h.ledge=true;h.over=l.over;h.top=l.top;h.lip=l.lip;h.in=l.in;h.fit=l.fit;h.lands=l.lands;h.cross=up/(up+across);h.speed=speed;h.back=l.back;
 m_jumpBuffer=m_coyote=m_ledgeWant=0;m_ledgeHint=0;m_stuckTime=0;
 // A hand on it, and the breath it costs.
 const Vec2 at{l.lip.x,l.lip.y};sound(Sound(int(stepSoundAt(m_world,at))+int(m_stepVariant++%4)),quiet?.12f:.34f,1.12f);
 m_sounds.back().aiRadius=m_stepNoise=stepHeard(Sound::Concrete1,quiet,false);m_stepNoiseAge=0;
 sound(Sound::Jump,quiet?.14f:rise>1.3f?.4f:.26f,rise>1.3f?.9f:1.04f);
}
bool Game::updateVault(float dt){
 auto& h=m_haul;auto& p=m_player;const Vec2 shift=chunkOffset(h.level)-chunkOffset(m_level);
 if(m_grabbed>0||dead()){m_haul={};p.crouched=p.prone=false;return false;}
 h.t=std::min(1.f,h.t+dt/h.seconds);
 // Something shut, or stood, in the way since she looked: she lets go rather than arrive inside it.
 if(h.t>=h.cross&&!h.across){h.across=true;const Vec2 to{h.to.x+shift.x,h.to.y+shift.y};
  if(!hullFits(to,h.over?h.top+.005f:h.to.z+.005f,hullOf(h.over?h.fit:h.lands))){m_haul={};m_climbRest=.3f;p.crouched=p.prone=false;return false;}}
 const float up=smooth(h.t/h.cross),u=std::clamp((h.t-h.cross*.94f)/(1-h.cross*.94f),0.f,1.f),s=h.over?u*u*(2-u):smooth(u);
 p.pos=Vec2{h.from.x+(h.to.x-h.from.x)*s,h.from.y+(h.to.y-h.from.y)*s}+shift-h.in*(h.back*smooth(h.t/(h.cross*.3f))*(1-s));
 p.z=h.t<h.cross?h.from.z+(h.top-h.from.z)*up:h.top+(h.to.z-h.top)*(h.over?smooth((s-.8f)/.2f):s);
 const bool low=h.fit<1||(h.over?h.fit:h.lands)<2;   // a window, a duct: there is a lid on it
 if(m_vrInputActive&&!low);else{p.crouched=true;p.prone=h.fit<1;}
 if(!m_vrInputActive){const float under=h.fit<1?Player::ProneEye:h.over||low?Player::CrouchedEye+.02f:Player::StandingEye-.3f,after=eyeOf(h.lands)-(h.over?.16f:0.f);
  p.eye=h.t<h.cross?h.eye+(under-h.eye)*up:under+(after-under)*smooth(u);}
 p.verticalVelocity=0;p.grounded=false;m_velocity={};m_stuckTime=0;
 m_bodyGait=std::fmod(m_bodyGait+kPi*1.6f*dt,2*kPi);
 if(h.t<1)return true;
 const auto done=h;m_haul={};p.crouched=done.lands<2;p.prone=done.lands<1;m_climbRest=.12f;m_stepDistance=0;
 if(!m_vrInputActive&&m_weaponEquipped)m_holster=std::max(m_holster,.8f);   // and the gun comes back up
 const float ground=groundHeight(p.pos,p.z+.05f);
 if(done.over&&p.z>ground+.03f){m_velocity=done.in*std::max(2.3f,done.speed*.92f);p.verticalVelocity=-1.1f;return true;}   // gravity has the rest of it, and the landing
 p.z=std::max(ground,p.z-.3f);p.grounded=true;m_velocity=done.in*(done.over?std::max(2.f,done.speed*.92f):std::min(done.speed*.4f,1.2f));
 const Sound floor=stepSoundAt(m_world,p.pos);sound(Sound(int(floor)+int(m_stepVariant++%4)),.36f,.9f);m_sounds.back().aiRadius=m_stepNoise=stepHeard(floor,false,false);m_stepNoiseAge=0;m_verticalSpringVelocity-=.35f;
 return true;
}
// Once a frame, before gravity gets a say: is she asking for a ledge, and is there one.
bool Game::updateLedge(const InputState& input,Vec2 wish,float dt){
 auto& p=m_player;if(p.grounded)m_takeoff=p.z;
 m_ledgeWant=std::max(0.f,m_ledgeWant-dt);if(m_jumpBuffer>0)m_ledgeWant=.5f;
 const float reach=climbReach();
 if(reach<Lowest||m_climbRest>0||m_grabbed>0||input.crouch||p.prone||(p.grounded&&p.crouched)||handlingBody()||heldNpc()>=0||crewDragging()>=0||crewState(m_netSlot)!=CrewState::Fit||
    (m_heldClutter>=0&&m_clutter[size_t(m_heldClutter)].mass()>=8)){m_ledgeHint=0;std::fill(m_vrPull.begin(),m_vrPull.end(),VrPull{});return false;}
 if(vrPullUp(input,reach))return true;
 const float push=length(wish);const Vec2 look{std::cos(p.angle),std::sin(p.angle)};
 if(push<.3f||dot(wish,look)<.5f*push){m_ledgeHint=0;return false;}
 const Vec2 dir=wish*(1/push);const float speed=std::max(0.f,dot(m_velocity,dir));const bool fast=input.sprint&&speed>3.8f;const float skip=fast?1.75f:1.05f;
 Ledge l;
 if(p.grounded||m_coyote>0){
  if(m_jumpBuffer>0){if(!ledgeAt(dir,.42f+speed*.08f,p.z+Lowest,p.z+reach,skip,l))return false;startVault(l,std::max(speed,fast?5.f:0.f),false);return true;}
  // Leaning on it: say so, but only where a jump on its own would not have done.
  if(speed>.6f){m_ledgeHint=0;return false;}
  if((m_ledgeLook-=dt)<=0){m_ledgeLook=.12f;m_ledgeHint=ledgeAt(dir,.3f,p.z+1.0f,p.z+reach,skip,l)?l.over?2:1:0;}
  return false;}
 m_ledgeHint=0;
 // In the air: a hand out. Not if she is going to clear it anyway, which looks like tripping.
 if(!input.jump&&m_ledgeWant<=0)return false;
 const float rising=std::max(0.f,p.verticalVelocity),peak=p.z+rising*rising/28;
 const float high=std::min(p.z+(p.z<m_takeoff-.05f?.95f:1.3f),m_takeoff+reach);
 if(high<p.z+.1f||!ledgeAt(dir,.10f+speed*.03f,p.z+.1f,high,skip,l)||peak>l.top+.06f)return false;
 startVault(l,speed,false);return true;
}
// In a headset the button works too, but nobody presses a button to get up on a wall. Take hold of the edge, pull down.
bool Game::vrPullUp(const InputState& input,float reach){
 for(int hand=0;hand<2;++hand){auto& pull=m_vrPull[size_t(hand)];const bool grip=input.vrTracked&&input.vrGrip[size_t(hand)];
  if(!grip||!vrHandFree(hand)){pull={};pull.was=grip;continue;}
  const Point3 at=m_vrHandPosition[size_t(hand)];const float height=at.z-m_player.z;
  if(!pull.was){pull.was=true;const float top=groundHeight({at.x,at.y},at.z+.12f,.03f);   // closed on something flat at hand height, with a face to it
   pull.held=top>m_player.z+Lowest&&top<=m_player.z+reach&&std::fabs(at.z-top)<.12f;pull.height=height;continue;}
  if(!pull.held||pull.height-height<.2f)continue;
  Vec2 to{at.x-m_player.pos.x,at.y-m_player.pos.y};if(length(to)<.12f)to={std::cos(m_player.angle),std::sin(m_player.angle)};
  Ledge l;pull.held=false;if(!ledgeAt(normalized(to),.75f,m_player.z+Lowest,m_player.z+reach,1.05f,l))continue;
  startVault(l,0,false);for(int each=0;each<2;++each)vrHaptic(each,.05f,140,.4f,"ledge");return true;}
 return false;
}
// Where her hands are while she does it: on the lip until it is behind her, then down out of the way.
bool Game::vaultHands(std::array<Point3,2>* grips)const{
 const auto& h=m_haul;if(!h.on||!h.ledge||m_vrInputActive||dead())return false;
 if(!grips)return true;
 const Vec2 shift=chunkOffset(h.level)-chunkOffset(m_level),look{std::cos(m_player.angle),std::sin(m_player.angle)},right{-look.y,look.x},side{-h.in.y,h.in.x};
 const float eye=m_player.z+m_player.eye;const Vec2 lip=Vec2{h.lip.x,h.lip.y}+shift;
 const float on=smooth(h.t/(h.cross*.4f))*(1-smooth((h.t-h.cross*1.02f)/.26f)),pitch=view().pitch/140.f;
 for(int hand=0;hand<2;++hand){const float s=hand?-1.f:1.f;const Vec2 rest=m_player.pos+look*.3f+right*(.2f*s),hold=lip+h.in*.03f+side*(.19f*s);
  // A waist-high wall is under the bottom of the picture, and hands nobody sees might as well not be there: they are held up
  // into the last few degrees of it. Where they touch is out of frame either way.
  Vec2 at=hold;float ahead=dot(at-m_player.pos,look);if(ahead<.42f){at+=look*(.42f-ahead);ahead=.42f;}
  const Point3 a{rest.x,rest.y,eye-.66f},b{at.x,at.y,std::max(h.top+.035f,eye+ahead*std::tan(pitch-.29f))};(*grips)[size_t(hand)]=a+(b-a)*on;}
 return true;
}
// The head goes with the work: down over the hands, and up again on the way out. The view only; her aim is where she left it.
float Game::vaultNod()const{const auto& h=m_haul;if(!h.on||!h.ledge)return 0;const float t=h.t;return -(h.over?.21f:.17f)*smooth(t/(h.cross*.8f))*(1-smooth((t-h.cross*.9f)/(1-h.cross*.9f)));}
const char* Game::ledgeHint()const{return m_ledgeHint==1?"JUMP / PULL UP":m_ledgeHint==2?"JUMP / GO OVER":nullptr;}
}
