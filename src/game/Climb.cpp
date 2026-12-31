#include "Game.h"
#include "SaveSections.h"
#include <stdexcept>
#include <algorithm>
#include <cmath>
// Ladders, deep water and air: the three ways to be somewhere with no floor under you.
// All of it is the player's own machine's business (movement always was), so a guest climbs and swims without asking anyone.
// The one thing that is not is dying of it: the host holds everybody's breath for them, see updateAir.
namespace retro {
namespace {
constexpr float Reach=.215f;          // how far off the rungs she hangs: a hull's half width and a hair
constexpr float SwimDepth=1.35f,WadeDepth=1.2f;   // over the chest she floats; the shipped 1.2 m sumps stay waded
constexpr float FloatLine=.28f;       // feet this far under when she floats, lying flat: eyes just clear of it
constexpr float AirSeconds=45,AirBack=2.5f,ChokeEvery=.9f,ChokeHurts=9;
}
// The ladder whose rungs are in reach of a body at p with its feet at z, in the player's own frame.
bool Game::ladderAt(Vec2 p,float z,World::Ladder& out)const{
 float best=1e9f;
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const auto& all=chunkWorld(level).ladders();if(all.empty())continue;
  const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
  for(auto l:all){l.at+=shift;if(z<l.bottom-1.2f||z>l.top+.65f)continue;
   const Vec2 d=p-l.at;const float v=dot(d,l.out),u=dot(d,{-l.out.y,l.out.x});if(v<-.62f||v>l.depth*.5f+Reach+.2f||std::fabs(u)>l.half+.2f)continue;
   const float far2=lengthSq(d);if(far2<best){best=far2;out=l;}}}
 return best<1e9f;
}
// Somewhere to stand within `reach` of p along `dir`, its floor between lo and hi.
bool Game::landingAt(Vec2 p,Vec2 dir,float lo,float hi,float tall,Point3& out)const{
 for(float reach:{.5f,.7f,.95f}){const Vec2 t=p+dir*reach;const float g=groundHeight(t,hi);if(g<lo||g>hi||!hullFits(t,g+.005f,tall))continue;out={t.x,t.y,g};return true;}
 return false;
}
void Game::startHaul(Point3 to,float seconds){m_haul={true,m_level,{m_player.pos.x,m_player.pos.y,m_player.z},to,0,seconds,m_player.eye};m_climbing=m_swimming=false;m_player.crouched=m_player.prone=false;m_velocity={};m_player.verticalVelocity=0;m_player.grounded=false;}
// Over the top: up first, then across, or she goes through the lip.
bool Game::updateHaul(float dt){
 if(!m_haul.on)return false;
 if(m_haul.ledge)return updateVault(dt);
 auto& h=m_haul;const Vec2 shift=chunkOffset(h.level)-chunkOffset(m_level);h.t=std::min(1.f,h.t+dt/h.seconds);
 const float up=std::min(1.f,h.t*1.7f),over=std::clamp((h.t-.35f)/.65f,0.f,1.f),s=over*over*(3-2*over);
 m_player.pos={h.from.x+(h.to.x-h.from.x)*s+shift.x,h.from.y+(h.to.y-h.from.y)*s+shift.y};m_player.z=std::max(m_player.z,h.from.z+(h.to.z-h.from.z)*up);
 m_player.verticalVelocity=0;m_player.grounded=false;m_velocity={};if(!m_vrInputActive)m_player.eye=h.eye+(Player::StandingEye-h.eye)*h.t;
 if(h.t>=1){h.on=false;m_player.z=h.to.z;m_player.grounded=true;const bool stands=hullFits(m_player.pos,m_player.z,Player::StandingHeight);m_player.prone=false;m_player.crouched=!stands;
  m_climbSpent=true;m_climbRest=.2f;m_stepDistance=0;sound(Sound(int(stepSoundAt(m_world,m_player.pos))+int(m_stepVariant++%4)),.3f,.9f);}
 return true;
}
// The rungs. She takes hold by walking into them (or falling past and pressing at them), and from the top by walking off
// the edge over them. Forward climbs, back goes down, and looking at your feet swaps the two as it always has.
bool Game::updateClimb(const InputState& input,Vec2 wish,float ahead,float dt){
 m_climbRest=std::max(0.f,m_climbRest-dt);
 if(m_grabbed>0||handlingBody()||heldNpc()>=0||m_climbRest>0){m_climbing=false;return false;}
 World::Ladder l;if(!ladderAt(m_player.pos,m_player.z,l)){m_climbing=false;m_climbSpent=false;return false;}
 const Vec2 side{-l.out.y,l.out.x},d=m_player.pos-l.at;const float v=dot(d,l.out),u=dot(d,side),into=-dot(wish,l.out),pushing=length(wish);
 const float hang=l.depth*.5f+Reach;
 if(!m_climbing){
  if(into<.2f&&into>-.2f)m_climbSpent=false;
  if((m_player.crouched&&!m_swimming)||m_climbSpent||pushing<.2f)return false;
  const float feet=m_swimming?m_player.z+m_player.eye-Player::StandingEye:m_player.z;
  const bool front=v>0&&v<hang+.17f&&std::fabs(u)<l.half+.12f&&feet<l.top-.25f&&into>.35f&&into>.6f*pushing;
  // From the top: facing out over it, with a real drop on the other side. Sprinting is a jump, and she gets one.
  const bool over=!front&&m_player.grounded&&!input.sprint&&m_player.z<l.top+.6f&&m_player.z>l.top-1.35f&&v<hang&&std::fabs(u)<l.half+.15f&&-into>.6f*pushing&&groundHeight(l.at+l.out*hang,m_player.z+.1f)<m_player.z-.9f;
  if(!front&&!over)return false;
  if(m_swimming){m_swimming=false;m_player.z=std::max(feet,groundHeight(m_player.pos,m_player.z+.1f));m_player.eye=Player::StandingEye;m_player.crouched=m_player.prone=false;}
  if(holdingClutter()&&!input.vrTracked)interactClutter();   // two hands
  // Stepped into a hatch: caught just under the lip, and going down is what she was doing.
  const bool dropped=front&&!m_player.grounded&&m_player.verticalVelocity<0&&m_player.z>l.top-1.3f&&m_player.z<l.top;
  m_climbing=true;m_climbLatch=over||dropped;m_climbSpeed=0;m_climbStep=.4f;
 }
 if(m_climbLatch&&std::fabs(ahead)<.1f&&pushing<.1f)m_climbLatch=false;
 if(m_jumpBuffer>0){m_jumpBuffer=0;m_coyote=0;m_climbing=false;m_climbRest=.45f;m_velocity=l.out*2.4f+wish*.8f;m_player.verticalVelocity=2.6f;m_player.grounded=false;sound(Sound::Jump,.38f,1);return false;}
 const float sense=m_climbLatch||m_player.pitch/140.f<-.75f?-1.f:1.f,want=m_climbLatch?-std::min(1.f,pushing):std::clamp(ahead*sense,-1.f,1.f);
 const float pace=want*(input.crouch?.8f:want>0?(input.sprint?2.4f:1.55f):(input.sprint?3.4f:1.9f));
 m_climbSpeed+=(pace-m_climbSpeed)*std::min(1.f,dt*14);
 // Onto the middle of the rungs before anything else.
 const Vec2 hold=l.at+l.out*hang+side*std::clamp(u,-std::max(0.f,l.half-.22f),std::max(0.f,l.half-.22f));const Vec2 off=hold-m_player.pos;const float gap=length(off);
 if(gap>1e-4f){const Vec2 next=m_player.pos+off*std::min(1.f,2.6f*dt/gap);
  if(m_climbLatch||hullFits(next,m_player.z,Player::StandingHeight)||!hullFits(m_player.pos,m_player.z,Player::StandingHeight))m_player.pos=next;else if(gap>.12f){m_climbing=false;m_climbRest=.3f;return false;}}
 m_player.verticalVelocity=0;m_velocity={};m_player.grounded=false;m_coyote=0;m_stuckTime=0;
 float z=m_player.z;if(gap<.09f||m_climbSpeed>0)z+=m_climbSpeed*dt;
 if(m_climbSpeed>0){
  float most=l.top-1.05f;Point3 step{};bool found=false;
  if(z>l.top-1.4f){const Vec2 look{std::cos(m_player.angle),std::sin(m_player.angle)};const float s=dot(look,side)<0?-1.f:1.f;
   for(Vec2 dir:{l.out*-1.f,side*s,side*-s,l.out})if((found=landingAt(m_player.pos,dir,std::max(l.bottom+.6f,l.top-1.35f),l.top+.6f,Player::StandingHeight,step)))break;}
  if(found)most=step.z;
  float ceiling=100;for(float x:{-.2f,.2f})for(float y:{-.2f,.2f}){auto c=m_player.pos+Vec2{x,y};const auto& w=worldAt(c);ceiling=std::min(ceiling,w.clearanceAbove(c.x,c.y,m_player.z));}
  most=std::min(most,ceiling-Player::StandingHeight);
  if(z>=most){z=std::max(m_player.z,most);m_climbSpeed=0;if(found&&z>=step.z-.02f){m_player.z=z;startHaul(step,.32f);return true;}}
 }else if(m_climbSpeed<0&&gap<.09f){const float ground=groundHeight(m_player.pos,m_player.z+.02f);
  if(z<=ground){m_player.z=ground;m_player.grounded=true;m_climbing=false;m_climbSpent=true;sound(Sound(int(stepSoundAt(m_world,m_player.pos))+int(m_stepVariant++%4)),.35f,.92f);return true;}
  if(z<l.bottom-1){m_climbing=false;m_climbRest=.4f;return false;}   // out of rungs
 }
 m_climbStep+=std::fabs(z-m_player.z);m_player.z=z;m_bodyGait=std::fmod(m_bodyGait+kPi*std::fabs(m_climbSpeed)*dt/.55f,2*kPi);
 if(m_climbStep>.55f){m_climbStep=0;const int take=int(m_stepVariant++*3)%4;sound(Sound(int(Sound::Metal1)+take),input.crouch?.05f:input.sprint?.5f:.3f,1.12f+take*.04f);
  m_sounds.back().aiRadius=m_stepNoise=stepHeard(Sound::Metal1,input.crouch,input.sprint);m_stepNoiseAge=0;m_verticalSpringVelocity-=.14f;}
 return true;
}
// Which way the water at p is going, for something standing in it to depth `under`.
Vec2 Game::currentAt(Vec2 p,float z)const{
 const World& w=worldAt(p);const auto* v=w.waterAt(p.x,p.y,z);if(!v||v->current<=0||w.waterSurface(p.x,p.y,z)<=z+.02f)return {};
 return Vec2{std::cos(v->heading),std::sin(v->heading)}*v->current;
}
bool Game::eyesUnder()const{Vec2 c=m_player.pos;const World& w=worldAt(c);const float eye=m_player.z+m_player.eye;return w.waterSurface(c.x,c.y,eye)>eye;}
// Over her head. She lies flat in it (the prone hull, so a duct she can crawl she can swim), floats if left alone, goes
// where she looks, up on jump and down on crouch.
bool Game::updateSwim(const InputState& input,Vec2 wish,float ahead,float dt){
 auto& p=m_player;auto surfaceAt=[&](Vec2 c){const World& w=worldAt(c);return w.waterSurface(c.x,c.y,p.z);};
 float surface=surfaceAt(p.pos);
 if(!m_swimming){
  if(surface<-999||surface-p.z<(p.prone?.45f:p.crouched?1.0f:SwimDepth)||surface-groundHeight(p.pos,p.z+.1f)<SwimDepth||m_grabbed>0)return false;
  if(handlingBody()){if(draggingBody())dropBody();releaseBodyGrab();}
  const float eye=input.vrTracked?std::min(input.vrEye,Player::ProneHeight-.1f):Player::ProneEye,raised=p.z+p.eye-eye;
  if(hullFits(p.pos,raised,Player::ProneHeight))p.z=raised;
  p.eye=eye;p.crouched=p.prone=true;p.grounded=false;m_proneToggle=false;p.verticalVelocity*=.7f;m_swimming=true;m_strokeWay=0;
 }
 p.crouched=p.prone=true;m_coyote=0;m_jumpBuffer=0;m_stuckTime=0;
 const float pitch=p.pitch/140.f;const Vec2 look{std::cos(p.angle),std::sin(p.angle)};
 const bool under=p.z+p.eye<surface,steer=under||pitch<-.35f;
 Vec2 flat=wish;float rise=0;if(steer){flat=wish+look*(ahead*(std::cos(pitch)-1));rise=ahead*std::sin(pitch);}
 if(input.jump)rise+=1;if(input.crouch||input.prone)rise-=1;rise=std::clamp(rise,-1.f,1.f);
 const float speed=input.sprint&&length(wish)>.1f?3.1f:2.2f;const bool idle=std::fabs(rise)<.05f;
 const int count=std::max(1,int(std::ceil(dt*120)));const float step=dt/count;const Vec2 was=p.pos;
 for(int tick=0;tick<count;++tick){
  surface=surfaceAt(p.pos);if(surface<-999||p.z>surface+.5f){m_swimming=false;return true;}   // over the weir: gravity has it from here
  const float rest=surface-FloatLine,k=1-std::exp(-4*step),over=p.z-rest;
  m_velocity+=(flat*speed-m_velocity)*k;
  const float drift=idle?std::clamp((rest-p.z)*3,0.f,.4f):rise*speed*.8f;
  if(over>.06f)p.verticalVelocity-=14*step;
  else if(drift>-.01f&&over>-.3f)p.verticalVelocity+=((rest-p.z)*22-p.verticalVelocity*6)*step;
  else p.verticalVelocity+=(drift-p.verticalVelocity)*k;
  p.grounded=true;tryMove((m_velocity+currentAt(p.pos,p.z))*step);p.grounded=false;   // grounded, for the step up a sloping bed
  const float ground=groundHeight(p.pos,p.z+.215f);float ceiling=100;
  for(float x:{-.2f,.2f})for(float y:{-.2f,.2f}){auto c=p.pos+Vec2{x,y};const auto& w=worldAt(c);ceiling=std::min(ceiling,w.clearanceAbove(c.x,c.y,p.z));}
  p.z+=p.verticalVelocity*step;
  if(p.z+Player::ProneHeight>ceiling){p.z=ceiling-Player::ProneHeight;p.verticalVelocity=std::min(0.f,p.verticalVelocity);}
  if(p.z<ground){p.z=ground;p.verticalVelocity=std::max(0.f,p.verticalVelocity);}
  // Shallow enough to put her feet down. The eyes stay where they are; the legs are what moves.
  if(surface-ground<WadeDepth&&p.z-ground<1.3f&&!input.crouch&&hullFits(p.pos,ground,Player::StandingHeight)){
   const float eyes=p.z+p.eye;p.z=ground;p.eye=std::clamp(eyes-ground,Player::ProneEye,Player::StandingEye);p.crouched=p.prone=false;p.grounded=true;p.verticalVelocity=0;m_swimming=false;return true;}
 }
 // Out over the edge: pressing at a side whose top is within an arm of the water.
 if(length(wish)>.5f&&p.z>surface-FloatLine-.3f&&!input.crouch){const Vec2 dir=normalized(wish);Point3 out;
  if(length(p.pos-was)<speed*dt*.45f&&landingAt(p.pos,dir,surface-FloatLine+.2f,surface+.95f,Player::CrouchedHeight,out)){raiseWaterSplash(m_level,{p.pos.x,p.pos.y,surface},{0,0,1},.35f,WaterSplashKind::Step);startHaul(out,.45f);return true;}}
 const float went=length(p.pos-was);m_bodyGait=std::fmod(m_bodyGait+kPi*went/.9f,2*kPi);m_stepDistance=0;
 if(!under)m_strokeWay+=length(m_velocity)*dt;
 if(m_strokeWay>1.35f){m_strokeWay=0;sound(Sound::WaterSplash,input.sprint?.3f:.16f,1.25f+(m_stepVariant++%3)*.08f);m_sounds.back().aiRadius=m_stepNoise=input.sprint?7.f:2.6f;m_stepNoiseAge=0;}
 return true;
}
// Is there anything to breathe where these eyes are? Water, or a zone the map says has no air (yet).
bool Game::breathable(int level,Vec2 p,float eye)const{
 // p is local to the named map. Two independent interiors can occupy the same grid.
 if(level<0||level>=chunkCount()||!chunkResident(level))return true;
 const World& w=chunkWorld(level);if(w.waterSurface(p.x,p.y,eye)>eye)return false;
 const auto* z=w.airlessZone(p.x,p.y,eye);return !z||(z->airState&&state(z->airState)!=0);
}
// One breath each. Everybody's own machine draws their meter; only the host's count of it hurts, and both run this.
void Game::updateAir(float dt){
 auto hold=[&](float& air,float& choke,bool breathes,float speed){
  if(breathes){air=std::min(1.f,air+dt/AirBack);choke=0;return false;}
  air=std::max(0.f,air-dt/AirSeconds*(speed>2.6f?1.5f:1.f));if(air>0){choke=0;return false;}
  if((choke+=dt)<ChokeEvery)return false;choke-=ChokeEvery;return true;};
 if(m_world.fellOut(m_player.z)&&m_player.health>0&&!m_noclip&&!m_netPropsRemote)receiveDamage(1000,m_player.pos,false,false);   // MAP land=0, and she missed
 if(m_player.health<=0||m_noclip||m_god){m_air=1;m_choke=0;}
 else{
  const bool wet=eyesUnder(),ok=breathable(m_level,m_player.pos,m_player.z+m_player.eye);const float before=m_air;
  if(hold(m_air,m_choke,ok,length(m_velocity))&&!m_netPropsRemote)receiveDamage(ChokeHurts,m_player.pos,false,false);
  if(ok&&before<.5f&&!m_gasped){m_gasped=true;sound(before<.2f?Sound::VoxGasp1:Sound::VoxGasp2,.75f,1);}
  if(ok&&m_air>=1)m_gasped=false;
  // No air and no water: she is awake to notice, so she is heard to.
  if(!ok&&!wet&&m_air<.45f&&(m_gaspTimer-=dt)<=0){m_gaspTimer=1.6f+m_air*4;sound(m_air<.2f?Sound::VoxGasp1:Sound::VoxGasp2,.5f,1);}
 }
 if(m_netPropsRemote||(m_remoteBodies.empty()&&m_remotePlayers.empty())){m_guestAir.clear();return;}
 auto guest=[&](int id,int level,Vec2 p,float eye,bool alive,Vec2 velocity){auto& a=m_guestAir[id];if(!alive){a={};return;}if(level>=0&&level<chunkCount()&&chunkResident(level)&&chunkWorld(level).fellOut(eye)){m_netHurts.push_back({id,1000});return;}
  if(hold(a.air,a.choke,breathable(level,p,eye),length(velocity)))m_netHurts.push_back({id,ChokeHurts});};
 if(!m_remoteBodies.empty())for(const auto& r:m_remoteBodies){
  if(r.level<0||r.level>=chunkCount())continue;
  // syncBodies keeps all bodies in the host's frame for collision.
  const Vec2 local=r.body.pos+(chunkOffset(m_level)-chunkOffset(r.level));
  guest(r.id,r.level,local,r.body.z+r.body.eye,r.body.health>0,r.velocity);
 }
 else for(const auto& r:m_remotePlayers)guest(int(r.slot),m_level,{r.position.x,r.position.y},r.position.z+(r.prone?Player::ProneEye:r.crouched?Player::CrouchedEye:Player::StandingEye),r.alive,r.velocity);
}
// How dark it is getting: nothing until the last quarter of a breath.
float Game::breathDim()const{return m_air>=.25f||m_player.health<=0?1.f:.3f+.7f*m_air/.25f;}
void Game::registerAirSave(){
 registerSaveSection({.name="air",.version=1,
  .write=[](Game& g,SaveOut& out){if(g.m_air>=1&&!g.m_swimming&&!g.m_climbing)return;out(g.m_air,g.m_swimming,g.m_climbing);},
  .read=[](Game& g,SaveIn& in,int){in(g.m_air,g.m_swimming,g.m_climbing);if(!(g.m_air>=0&&g.m_air<=1)||(g.m_swimming&&g.m_climbing))throw std::runtime_error("invalid air");
   g.m_haul={};g.m_climbLatch=g.m_climbSpent=false;g.m_climbRest=0;if(g.m_swimming){g.m_player.crouched=g.m_player.prone=true;g.m_player.grounded=false;g.m_player.eye=Player::ProneEye;}},
  .absent=[](Game& g){g.m_air=1;g.m_choke=0;g.m_swimming=g.m_climbing=false;g.m_haul={};}});
}
namespace {const bool airSave=[]{Game::registerAirSave();return true;}();}
}
