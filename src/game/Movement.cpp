#include "Game.h"
#include "ai/Navigation.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <queue>
#include "../world/CampaignExport.h"
#include "../world/CustomCampaign.h"
namespace retro {
Sound Game::stepSoundAt(const World& world,Vec2 position){
 const auto origin=world.definition().origin;
 switch(world.groundKind(position.x+origin.x,position.y+origin.y)){
  case GroundGravel:return Sound::StepGravel1;
  case GroundDry:case GroundLitter:case GroundMud:return Sound::StepDirt1;
  case GroundShortGrass:case GroundLeafyGrass:case GroundClover:case GroundWild:return Sound::StepGrass1;
  default:return world.metalFloor(int(position.x),int(position.y))?Sound::Metal1:Sound::Concrete1;
 }
}
float Game::stepNoise(Sound step){return step==Sound::Metal1?1.6f:step==Sound::StepGravel1?1.35f:step==Sound::StepDirt1?.85f:step==Sound::StepGrass1?.7f:1.f;}
float Game::stepHeard(Sound step,bool crouched,bool sprint){return crouched?std::min(1.1f,.95f*stepNoise(step)):(sprint?7.5f:3.12f)*stepNoise(step);}
float Game::playerNoise()const{return m_stepNoiseAge<.7f?m_stepNoise/12.f:m_stepNoiseAge<1.f?m_stepNoise/12.f*(1.f-(m_stepNoiseAge-.7f)/.3f):0.f;}
// Where a new game puts her feet. On the land this was the highest solid thing over the spot, so nobody could start in a
// cellar, a cave or under a roof, whatever their file said. The file is obeyed if there is a floor at or under the height it
// asks for and room to stand on it. A height that is inside a hill is an old map that never had to get it right: on top, as ever.
float Game::startHeight()const{
 const float asked=m_world.definition().spawnHeight;if(!m_world.hasTerrain())return asked;
 const Vec2 at=m_player.pos;const float top=groundHeight(at,float(World::TerrainMaxZ+1));
 if(!(asked>World::TerrainMinZ)||m_world.terrainDensity(at.x,at.y,asked+.35f)>0)return top;
 const float under=groundHeight(at,asked+.35f);
 return under<top-.05f&&asked-under<4.f&&hullFits(at,under,Player::StandingHeight)?under:top;
}
float Game::groundHeight(Vec2 p)const{
 return groundHeight(p,m_player.z+(m_player.grounded?.215f:0.f));
}
float Game::groundHeight(Vec2 p,float feet,float radius)const{
 auto center=p;const auto&world=worldAt(center);float height=std::max(world.supportBelow(center.x,center.y,feet),world.structureSupportBelow(center.x,center.y,radius,feet));
 height=std::max(height,jointedPropTop(p,feet,radius));   // a lift's platform, a seesaw, a bridge's planks (PropJoints.cpp)
 const World* checked=&world;
 for(float x:{-radius,radius})for(float y:{-radius,radius}){auto corner=p+Vec2{x,y};const auto&w=worldAt(corner);height=std::max(height,w.supportBelow(corner.x,corner.y,feet));
  if(checked!=&w){auto local=corner-Vec2{x,y};height=std::max(height,w.structureSupportBelow(local.x,local.y,radius,feet));checked=&w;}}
 return softGround(p,feet,height,radius);   // soft padding underfoot gives (SoftBodies)
}
bool Game::hullFits(Vec2 p,float feet,float height,float radius,bool creatures,bool props,const Player* moving)const{
 const Player& body=moving?*moving:m_player;
 const World* checkedStructureWorld=nullptr;
 for(float x:{-radius,0.f,radius})for(float y:{-radius,0.f,radius}){
  auto corner=p+Vec2{x,y};const auto&w=worldAt(corner);float px=corner.x,py=corner.y;
   auto localCenter=corner-Vec2{x,y};
   if(!w.fits(px,py,feet,height)||w.doorBlocks(px,py,feet,height))return false;
   if(checkedStructureWorld!=&w){if(!w.elevators().empty()&&w.elevatorBlocks(localCenter.x,localCenter.y,radius,feet,height))return false;
    if(w.structureBlocksHull(localCenter.x,localCenter.y,radius,feet,height))return false;checkedStructureWorld=&w;}
 }
 // Heavy dressing blocks an approaching hull, but always permits retreat. (Not what hangs on a wall: eleven kilos of
 // extinguisher at shoulder height stopped the test player dead in a corridor he had walked for a year.)
 if(props)for(int level=0;level<chunkCount();++level)if(chunkResident(level)){auto shift=chunkOffset(level)-chunkOffset(m_level);const auto&items=chunkClutter(level);
  for(int i=0;i<int(items.size());++i){const auto&c=items[i];if(c.model<0||c.broken||c.hung||c.mass()<8||c.blockedTime>=.5f||(&body==&m_player&&level==m_level&&i==m_heldClutter)||feet>=c.z+c.height()-softGive(c)||underfoot(c,feet)||onJointedTop(level,i,p,feet)||feet+height<=c.z)continue;auto e=c.extent();auto at=c.pos+shift;auto penetration=[&](Vec2 q){return std::min(e[0]+radius-std::fabs(q.x-at.x),e[1]+radius-std::fabs(q.y-at.y));};if(penetration(p)>0&&penetration(p)>penetration(body.pos)+.00001f)return false;}
 }
  // Full footprint overlap also catches thin walls between the point samples.
 auto center=p;const auto&w=worldAt(center);
 for(const auto&drone:engineerDrones()){auto off=chunkOffset(drone.level)-chunkOffset(w.level());float clearance=EngineerDroneRadius+radius;
  if(feet<drone.position.z+EngineerDroneHeight&&feet+height>drone.position.z&&std::fabs(center.x-drone.position.x-off.x)<clearance&&std::fabs(center.y-drone.position.y-off.y)<clearance)return false;
 }
 for(size_t i=0;i<m_friendlyActors.size();++i){const auto&npc=m_friendlyActors[i];const auto&track=npc.track();auto actor=npc.pose;actor.position+=chunkOffset(npc.level)-chunkOffset(w.level());
  if(track.ai.mode==ActorAiMode::Scripted||npcHeld(i)||actor.clip==4||(track.ai.enableState&&!state(track.ai.enableState)))continue;
  const float tall=friendlyHullHeight(i,track);
   // Somebody who walked up into you does not get to nail you to the spot: away from them is always open.
   const auto off=[&](Vec2 q){return std::max(std::fabs(q.x-actor.position.x),std::fabs(q.y-actor.position.y));};
   const Vec2 from=body.pos+(center-p);
   if(feet<actor.z+tall&&feet+height>actor.z&&off(center)<radius+.2f&&off(center)+.000001f<off(from))return false;
 }
  if(creatures)for(int level=0;level<chunkCount();++level)if(chunkResident(level)){
   auto shift=chunkOffset(level)-chunkOffset(m_level);
   for(const auto&e:chunkEnemies(level))if(e.alive&&feet<e.bodyTop()&&feet+height>e.bodyBottom()){
    auto at=e.pos+shift;float clearance=e.contactRadius()+radius;
    // Permit escape from an old save/contact, while preventing deeper overlap.
    if(lengthSq(p-at)<clearance*clearance&&lengthSq(p-at)+.000001f<lengthSq(body.pos-at))return false;
   }
  }
 return true;
}
const Game::PlayerView* Game::leanedOnBy(int level,Vec2 at,float z,float tall,float reach,Vec2 (&ways)[3])const{
 for(const auto& p:players()){if(!p.alive())continue;const Player& b=*p.body;const Vec2 away=at-(b.pos+chunkOffset(m_level)-chunkOffset(level));
  bool leaning=p.local&&m_propPushAttempt;if(!p.local)for(const auto& r:m_remoteBodies)leaning|=r.id==p.id&&r.pushing;
  if(!leaning||b.z>z+tall||b.z+b.hullHeight()<z||std::max(std::fabs(away.x),std::fabs(away.y))>reach)continue;
  const Vec2 ahead{std::cos(b.angle),std::sin(b.angle)};if(dot(ahead,away)<0)continue;   // backing into somebody is your own problem
  const Vec2 side=Vec2{-ahead.y,ahead.x}*(ahead.x*away.y-ahead.y*away.x<0?-1.f:1.f),out=normalized(away);
  ways[0]=normalized(side+out*.1f);ways[1]=out;ways[2]=normalized(out-side*.8f);return &p;}
 return nullptr;
}
// A shoulder caught on the edge of something by a hand's width: slip round it, as anybody does without thinking.
// An open door's leaf covers the last few centimetres of its own doorway, so walking straight through the middle of a
// ninety-centimetre door used to stop you dead. Only when heading at it: along a wall is along a wall.
bool Game::easeRound(Player& body,int axis,Vec2 delta,float feet)const{
 const float ahead=axis==0?delta.x:delta.y,beside=axis==0?delta.y:delta.x;
 if(std::fabs(ahead)<.0004f||std::fabs(beside)>std::fabs(ahead)*.5f)return false;
 for(float off:{.04f,.08f,.12f,.16f})for(float side:{1.f,-1.f}){
  const Vec2 out=axis==0?Vec2{0,side}:Vec2{side,0},past=axis==0?Vec2{ahead,0}:Vec2{0,ahead};
  if(!hullFits(body.pos+out*off+past,feet,body.hullHeight(),.20f,true,true,&body))continue;
  const Vec2 to=body.pos+out*std::min(off,std::fabs(ahead)*.8f);
  if(groundHeight(to,feet+.215f)<feet-.215f||!hullFits(to,body.z,body.hullHeight(),.20f,true,true,&body))continue;   // not off a ledge for it
  body.pos=to;return true;}
 return false;
}
bool Game::tryMove(Vec2 delta,Player* moving){
 Player& body=moving?*moving:m_player;
 auto old=body.pos;
  int steps=std::max(1,int(std::ceil(length(delta)/.08f)));delta=delta*(1.f/steps);
  for(int step=0;step<steps;++step)for(int axis=0;axis<2;++axis){auto next=body.pos;if(axis==0)next.x+=delta.x;else next.y+=delta.y;
  float feet=body.z,ground=moving?groundHeight(next,feet+.215f):groundHeight(next);
  if(body.grounded&&ground>feet&&ground-feet<=.215f)feet=ground;
  if(hullFits(next,feet,body.hullHeight(),.20f,true,true,&body)){body.pos=next;body.z=feet;}
  else{
   // Resolve contact, preserving motion along the unobstructed wall axis.
   auto start=body.pos;float lo=0,hi=1;
   for(int i=0;i<8;++i){float t=(lo+hi)*.5f;auto p=start+(next-start)*t;
    if(hullFits(p,body.z,body.hullHeight(),.20f,true,true,&body))lo=t;else hi=t;}
   body.pos=start+(next-start)*lo;
   if(easeRound(body,axis,delta,feet))continue;
   if(&body==&m_player){if(axis==0)m_velocity.x=0;else m_velocity.y=0;}
  }
 }return lengthSq(body.pos-old)>0;
}
// Never leave the player boxed inside geometry. When the body does not fit
// where it stands and walking has gone nowhere for a while (a gap the hull
// samples slipped through, a prop that moved onto it), step out to the
// nearest clear spot rather than softlock. Scenes that place the player in a
// tight spot on purpose (lift cabs, camera fixtures) never trigger it.
bool Game::unstickPlayer(){
 const float height=m_player.hullHeight();
 if(m_stuckTime<.75f||hullFits(m_player.pos,m_player.z,height))return false;
 m_stuckTime=0;
 for(float r=.05f;r<=1.5f;r+=.05f)for(int k=0;k<16;++k){
  Vec2 probe=m_player.pos+Vec2{std::cos(k*.3926991f),std::sin(k*.3926991f)}*r;
  for(float feet:{m_player.z,groundHeight(probe)}){
   if(std::fabs(feet-m_player.z)>.6f||!hullFits(probe,feet,height))continue;
   m_player.pos=probe;m_player.z=feet;m_velocity={};return true;
  }
 }
 return false;
}
void Game::updateMovement(const InputState& given,float dt){
 InputState input=given;if(!spendStamina(given.sprint&&!given.crouch&&!m_noclip,dt))input.sprint=false;
 if(m_noclip){updateNoclip(input,dt);return;}
 unstickPlayer();
 const Vec2 startPosition=m_player.pos;
 if(input.jump&&!m_previousJump)m_jumpBuffer=.12f;m_previousJump=input.jump;
 // Stances: stand; crouch (held) kneels; prone where a kneel cannot fit, when
 // toggled (Z), or tucked in flight, which keeps the old crouch-jump over
 // 1.1 m cover. A prone that was not toggled rises to a kneel when it can.
 if(input.prone&&!m_previousProne)m_proneToggle=!m_proneToggle;m_previousProne=input.prone; if(input.jump||input.sprint)m_proneToggle=false;   // getting up
 const bool low=input.crouch||m_proneToggle,adrift=m_climbing||m_swimming||m_haul.on;   // no floor, no stances (Climb.cpp)
 if(adrift);
 else if(low&&!m_player.crouched){
  // Ducking in flight raises the feet while preserving the top of the hull.
  if(!m_player.grounded){m_player.z+=Player::StandingHeight-Player::ProneHeight;m_player.prone=true;}
  else m_player.prone=m_proneToggle||!hullFits(m_player.pos,m_player.z,Player::CrouchedHeight);
  m_player.crouched=true;
 }else if(!low&&m_player.crouched){
  float heightDelta=Player::StandingHeight-m_player.hullHeight();
  float feet=m_player.grounded?m_player.z:std::max(groundHeight(m_player.pos),m_player.z-heightDelta);
  if(hullFits(m_player.pos,feet,Player::StandingHeight)){m_player.crouched=false;m_player.prone=false;m_player.z=feet;}
  else if(m_player.prone&&m_player.grounded&&hullFits(m_player.pos,m_player.z,Player::CrouchedHeight))m_player.prone=false;
 }else if(m_player.crouched){
  if(m_proneToggle&&m_player.grounded)m_player.prone=true;
  else if(m_player.prone&&!m_proneToggle&&m_player.grounded&&hullFits(m_player.pos,m_player.z,Player::CrouchedHeight))m_player.prone=false;
 }
 // VR: lying down for real (the head under 0.65 m) lays her prone. In a crawlspace the view stays under the lid
 // (0.1 m under the hull's top) however high the head is in the room, so it never looks out through a duct.
 if(input.vrTracked&&m_player.crouched&&m_player.grounded&&input.vrEye<.65f)m_player.prone=true;
 if(input.vrTracked)m_player.eye=m_player.crouched?std::min(input.vrEye,m_player.hullHeight()-.1f):input.vrEye;else m_player.eye+=(m_player.stanceEye()-m_player.eye)*std::min(1.f,dt*16.f);
 Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)},right{-forward.y,forward.x},wish{};
 const float moveForward=input.controllerMove.y+float(int(input.forward)-int(input.back));
 const float moveRight=input.controllerMove.x+float(int(input.right)-int(input.left));
 wish=input.vrTracked?forward*input.vrMoveForward+right*input.vrMoveRight:forward*moveForward+right*moveRight;
 if(lengthSq(wish)>1)wish=normalized(wish);
 m_propPushAttempt=false;
 const float along=input.vrTracked?input.vrMoveForward:moveForward;
 if(updateHaul(dt)||updateClimb(input,wish,along,dt)||updateSwim(input,wish,along,dt)||updateLedge(input,wish,dt))return;
 // A kneel walking into a passage it cannot fit goes down onto its belly.
 if(m_player.crouched&&!m_player.prone&&m_player.grounded&&lengthSq(wish)>.01f){const Vec2 ahead=m_player.pos+normalized(wish)*.3f;const float ground=groundHeight(ahead);
  if(std::fabs(ground-m_player.z)<.25f&&!hullFits(ahead,ground,Player::CrouchedHeight)&&hullFits(ahead,ground,Player::ProneHeight))m_player.prone=true;}
 int count=std::max(1,int(std::ceil(dt*120)));float step=dt/count;
 for(int tick=0;tick<count;++tick){
  bool grounded=m_player.grounded;auto old=m_player.pos;
  m_jumpBuffer=std::max(0.f,m_jumpBuffer-step);m_coyote=grounded?.075f:std::max(0.f,m_coyote-step);
  if(m_jumpBuffer>0&&m_coyote>0){m_player.verticalVelocity=5.4f;m_player.grounded=false;m_jumpBuffer=0;m_coyote=0;m_verticalSpringVelocity-=.45f;sound(Sound::Jump,.38f,.97f+(m_stepVariant%3)*.025f);}
  float speed=length(m_velocity),wishSpeed=handlingBody()||crewDragging()>=0?1.1f:crewState(m_netSlot)==CrewState::Hurt?2.1f:heldNpc()>=0?1.4f:m_player.prone?.9f:m_player.crouched?1.65f:input.sprint&&m_grabbed<=0?5.4f:3.6f;
  if(wishSpeed>3)wishSpeed*=effectBy(m_netSlot,Effect::Fast);
  // In a Snatcher's hands the player can only struggle.
  if(m_grabbed>0){wishSpeed*=.35f;m_grabbed=std::max(0.f,m_grabbed-step);}
  if(m_player.grounded&&speed>0){float remaining=std::max(0.f,speed-std::max(1.5f,speed)*6.f*step);m_velocity=m_velocity*(remaining/speed);}
  if(lengthSq(wish)>0){
   float acceleration=m_player.grounded?12.f:3.f;
   // Air control accelerates only the requested component, retaining launch momentum.
   // A part-pushed stick walks slower: speed follows the deflection (keys are
   // always full). Acceleration runs along the wish direction.
   const float amount=std::min(1.f,length(wish));const Vec2 direction=wish*(1.f/length(wish));
   float target=(m_player.grounded?wishSpeed:std::min(wishSpeed,1.25f))*amount;
   float add=target-dot(m_velocity,direction);
   if(add>0)m_velocity+=direction*std::min(add,acceleration*wishSpeed*step);
  }
  // A current has her by the legs before it has all of her.
  Vec2 carried{};if(const Vec2 flow=currentAt(m_player.pos,m_player.z);lengthSq(flow)>0){Vec2 c=m_player.pos;const World& w=worldAt(c);carried=flow*(.7f*std::clamp((w.waterSurface(c.x,c.y,m_player.z)-m_player.z-.12f)/1.f,0.f,1.f));}
  // A handrail is for a hand. Her boots go off whichever side of it she was heading for, or is nearest to.
  if(m_player.grounded){Vec2 at=m_player.pos,across{};float side=0;const World& w=worldAt(at);
   if(w.railPerch(at.x,at.y,.20f,m_player.z,across,side)){const float going=dot(m_velocity,across);float way=std::fabs(going)>.3f?std::copysign(1.f,going):side<0?-1.f:1.f;
    if(!hullFits(m_player.pos+across*(way*.32f),m_player.z,m_player.hullHeight()))way=-way;
    carried+=across*(way*1.7f);}}
  if(m_player.grounded){Vec2 at=m_player.pos;const World& w=worldAt(at);if(!w.conveyors().empty())carried+=w.beltAt(at.x,at.y,m_player.z);}
  tryMove((m_velocity+carried)*step);
  float ground=groundHeight(m_player.pos);
  if(m_player.grounded&&m_player.z>ground+.03f){
   if(m_player.z-ground<=.215f&&hullFits(m_player.pos,ground,m_player.hullHeight()))m_player.z=ground;
   else m_player.grounded=false;
  }
  float previousZ=m_player.z;
  if(!m_player.grounded)m_player.verticalVelocity-=14.f*step;
  m_player.z+=m_player.verticalVelocity*step;
  float ceiling=100;
  for(float x:{-.20f,.20f})for(float y:{-.20f,.20f}){auto corner=m_player.pos+Vec2{x,y};const auto&w=worldAt(corner);ceiling=std::min(ceiling,w.clearanceAbove(corner.x,corner.y,previousZ));}
  if(m_player.z+m_player.hullHeight()>ceiling){m_player.z=ceiling-m_player.hullHeight();m_player.verticalVelocity=std::min(0.f,m_player.verticalVelocity);}
  float impact=-m_player.verticalVelocity;
  if(m_player.verticalVelocity<=0&&m_player.z<=ground+.005f&&previousZ>=ground-.025f){m_player.z=ground;m_player.verticalVelocity=0;m_player.grounded=true;}
  if(!grounded&&m_player.grounded){sound(Sound::Land,std::clamp(impact*.105f,.2f,.85f),.94f);m_verticalSpringVelocity-=std::min(impact,9.f)*.105f;m_stepDistance=0;}
  if(grounded&&m_player.grounded){const float stride=m_player.prone?.6f:m_player.crouched?.85f:input.sprint?1.45f:1.22f;m_stepDistance+=length(m_player.pos-old);
   // Claire's legs: one gait cycle is two footsteps, so her feet land on the step sounds.
   m_bodyGait=std::fmod(m_bodyGait+kPi*length(m_player.pos-old)/stride,2*kPi);m_bodySprint=input.sprint&&!m_player.crouched;
   if(m_stepDistance>stride){
    m_stepDistance=0;unsigned variation=(m_stepVariant++*3)%4;auto base=stepSoundAt(m_world,m_player.pos);
    // A deliberate crouched step is audible only inside roughly one metre;
    // the former two-metre cue turned an investigating guard before a rear
    // melee approach could enter its 1.25 m physical reach. How far the AI
    // hears it (stepHeard) goes with the floor and the gait.
    sound(Sound(int(base)+variation),m_player.crouched?.045f:input.sprint?.65f:.48f,.95f+variation*.035f);
    m_sounds.back().aiRadius=m_stepNoise=stepHeard(base,m_player.crouched,input.sprint);m_stepNoiseAge=0;
   }
  }
 }
 // Stuck: trying to walk, not moving, and the body does not fit where it is.
 const bool desktopMove=input.forward||input.back||input.left||input.right||lengthSq(input.controllerMove)>0;
 const bool vrMove=input.vrMoveForward!=0||input.vrMoveRight!=0;
 m_propPushAttempt=desktopMove||vrMove;
 const bool trying=desktopMove||(input.vrTracked&&vrMove);
 if(trying&&lengthSq(m_player.pos-startPosition)<1e-6f&&!hullFits(m_player.pos,m_player.z,m_player.hullHeight()))m_stuckTime+=dt;else m_stuckTime=0;
}
// The console's noclip: fly where the camera looks, through walls, floors and
// props, with no gravity. Jump rises, crouch sinks, sprint triples the speed.
// The flight stays inside the stitched maps; the flag is never saved.
void Game::updateNoclip(const InputState& input,float dt){
 const float pitch=m_player.pitch/140.f,speed=input.sprint?18.f:6.f;
 const Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)},right{-forward.y,forward.x};
 Vec2 flat{};float up=0;
 const float moveForward=float(int(input.forward)-int(input.back));
 const float moveRight=float(int(input.right)-int(input.left));
 if(input.vrTracked){
  flat=forward*input.vrMoveForward+right*input.vrMoveRight;
  up=moveForward*std::sin(pitch);
 }else{
  const float travel=moveForward+input.controllerMove.y;
  flat=forward*(travel*std::cos(pitch))+right*(moveRight+input.controllerMove.x);
  up=travel*std::sin(pitch);
 }
 if(input.jump)up+=1;if(input.crouch||input.prone)up-=1;
 const float n=std::sqrt(lengthSq(flat)+up*up);
 if(n>1e-4f){const float k=speed*dt/std::max(1.f,n);const Vec2 next=m_player.pos+flat*k;
  // Only into a map that exists: off every chunk, the X/Y step is dropped.
  const Vec2 global=next+chunkOffset(m_level);bool inside=false;
  for(int level=0;level<chunkCount()&&!inside;++level){const Vec2 o=chunkOffset(level);inside=global.x>=o.x&&global.x<o.x+World::Width&&global.y>=o.y&&global.y<o.y+World::Height;}
  if(inside)m_player.pos=next;m_player.z=std::clamp(m_player.z+up*k,-95.f,95.f);}
 m_player.crouched=m_player.prone=false;m_player.grounded=false;m_player.verticalVelocity=0;m_velocity={};m_jumpBuffer=0;m_coyote=0;m_stuckTime=0;m_previousJump=input.jump;
 if(input.vrTracked)m_player.eye=input.vrEye;else m_player.eye+=(m_player.stanceEye()-m_player.eye)*std::min(1.f,dt*16.f);
}
// Turns noclip on or off. Off, the body lands wherever it is (gravity takes over).
void Game::setNoclip(bool on){m_noclip=on;if(!on){m_player.grounded=false;m_player.verticalVelocity=0;}}
float Game::vrInteractionDistance(Point3 target,float housingRadius)const{
 int hand=m_vrInteractionHand;if(!m_vrHandValid[hand])return 999.f;
 auto origin=m_vrHandPosition[hand],delta=target-origin;
 float distance=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
 auto head=Point3{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye};
 auto headDelta=target-head;float headDistance=std::sqrt(headDelta.x*headDelta.x+headDelta.y*headDelta.y+headDelta.z*headDelta.z);
 if(distance>1.8f||headDistance>2.4f)return 999.f;
 // Touch nearby controls directly; distant controls require the gripping
 // controller to point at them. Head direction never substitutes for a hand.
 auto direction=m_vrHandDirection[hand];float directionLength=std::sqrt(direction.x*direction.x+direction.y*direction.y+direction.z*direction.z);
 if(distance>.65f&&(directionLength<.001f||(delta.x*direction.x+delta.y*direction.y+delta.z*direction.z)<distance*directionLength*.94f))return 999.f;
 auto face=target-delta*(std::min(housingRadius,distance*.8f)/std::max(.001f,distance));
 auto headFace=target-headDelta*(std::min(housingRadius,headDistance*.8f)/std::max(.001f,headDistance));
 if(!m_world.rayClear({origin.x,origin.y},origin.z,{face.x,face.y},face.z)||!m_world.rayClear(m_player.pos,head.z,{headFace.x,headFace.y},headFace.z))return 999.f;
 return distance;
}
int Game::nearbyInteractionDoor()const{
 if(!m_vrInputActive){const Vec2 look{std::cos(m_player.angle),std::sin(m_player.angle)};const int near=m_world.nearbyDoor(m_player.pos,look,m_player.z);if(near<0||m_world.doors()[size_t(near)].heldOpen())return -1;
  // A door is a big thing and used to take the key from whatever hung beside it. Look past the door at a board or a person
  // squared up in front of you, and that is what you meant.
  const auto& d=m_world.doors()[size_t(near)];for(float t=0;t<2.f;t+=.1f){const Vec2 p=m_player.pos+look*t;if(length(d.nearestOnLine(p)-p)<.3f)return near;}
  return nearbyTerminal()>=0||nearbyTalker()>=0?-1:near;}
 if(!m_vrHandValid[m_vrInteractionHand])return -1;
 int best=-1;float nearest=1.8f;auto hand=m_vrHandPosition[m_vrInteractionHand];
 for(int i=0;i<int(m_world.doors().size());++i){const auto&d=m_world.doors()[i];const Vec2 centre=d.centre();float base=m_world.floorHeight(centre.x,centre.y)+d.z;
  if(std::fabs(m_player.z-base)>1.25f||d.heldOpen())continue;
  const Vec2 on=d.nearestOnLine({hand.x,hand.y},.2f);Point3 target{on.x,on.y,std::clamp(hand.z,base+.45f,base+2.f)};
  float distance=vrInteractionDistance(target,.15f);if(distance<nearest){best=i;nearest=distance;}
 }return best;
}
int Game::nearbyTerminal()const{
 Vec2 forward{std::cos(m_player.angle),std::sin(m_player.angle)};int nearest=-1;float closest=1.8f;
 for(size_t i=0;i<m_world.terminals().size();++i){auto&t=m_world.terminals()[i];auto delta=t.position-m_player.pos;float distance=length(delta),along=dot(delta,forward),base=t.z+m_world.floorHeight(t.position.x,t.position.y);
  // Paper is read where it lies: off its bench top, or off the wall it is
  // taped to at about eye height, from whatever floor is under the reader.
  const bool bench=t.paper()?t.paperOnBench():t.desk&&!t.control&&t.reactorAction==0;
  const float aim=t.paper()?(t.taped?0.f:t.surface>=0?t.surface+.3f:1.1f):(bench?1.1f:.75f),inset=t.paper()&&t.taped?.12f:bench?.6f:.4f;
  const float stand=t.paper()&&t.taped?base-1.5f:base,tolerance=t.paper()&&t.taped?1.f:.65f;
  if(m_vrInputActive){
   float reach=vrInteractionDistance({t.position.x,t.position.y,base+aim},t.paper()?.35f:inset);
   if(reach<closest){closest=reach;nearest=int(i);}continue;
  }
  if(distance>=closest||along<=0||std::fabs(delta.x*forward.y-delta.y*forward.x)>.4f||std::fabs(m_player.z-stand)>=tolerance)continue;
  // Stop the sight ray before the computer's own collision housing.
  auto face=t.position-normalized(delta)*std::min(inset,distance*.8f);
  if(!m_world.rayClear(m_player.pos,m_player.z+m_player.eye,face,base+aim))continue;
  closest=distance;nearest=int(i);
 }return nearest;
}
bool Game::doorLocked(const Door& door)const{
 if(m_unlockAll)return false;
 if(door.boards&&!door.broken)return true;
 if(door.reachThrough())return false;   // the bolt was only ever on the other side of the glass
 return (door.requireEnemiesClear&&enemiesRemaining()>0)||
        (door.requireControl&&!m_world.controlReleased())||
        (door.measured?door.open<.6f:door.requireState&&state(door.requireState)!=door.requireValue);
}
const char* Game::interactionHint()const{
 if(crewWatching())return nullptr;   // flat on your back. The gantry can wait
 if(m_haul.on)return nullptr;   // and hands full
 if(m_logTime>0){const bool paper=m_activeLog>=0&&size_t(m_activeLog)<m_world.terminals().size()&&m_world.terminals()[size_t(m_activeLog)].paper();
  return paper?(m_vrInputActive?"WRIST / PUT IT DOWN":"E / PUT IT DOWN"):(m_vrInputActive?"WRIST / CLOSE TERMINAL":"E / CLOSE TERMINAL");}
 // Held at a locker's doors or by a guard: the struggle is all there is to do.
 if(captured())return captureHint();
 // Someone in the leaves' swing who is not on to the player: the doors go into him.
 if(hiddenLocker()>=0)return lockerViewLocked()?nullptr:lockerBurstTarget()>=0?"E / BURST OUT   LMB / KNOCK":"E / STEP OUT   LMB / KNOCK";
 if(lockerViewLocked())return nullptr; // nothing to do mid-step: no hint for the frame that cannot take it
 if(heldNpc()>=0)return "E / RELEASE    Q / KNOCK OUT    FIRE / KILL";
 if(m_bodyGrab.active&&!draggingBody())return "E / LET GO OF THE BODY";
 if(draggingBody())return stowLockerAhead()>=0?"E / STOW THE BODY":"E / DROP THE BODY";
 if(crewDragging()>=0)return m_vrInputActive?"RELEASE GRIP / LET GO":"E / LET GO";
 if(const int who=nearbyCrew();who>=0&&!holdingClutter())return crewState(who)==CrewState::Down?(m_vrInputActive?"GRIP / DRAG THEM":"E / DRAG THEM TO A MED BAY"):m_medkits>0?(m_vrInputActive?"GRIP / USE THE MEDKIT":"E / USE THE MEDKIT ON THEM"):dressing()?(m_vrInputActive?"GRIP / PATCH THEM UP":"E / PATCH THEM UP"):"BLEEDING / YOU HAVE NO MEDKIT";
 if(const char* sale=storeHint())return sale;
 if(!holdingClutter())if(const char* knob=signalHint())return knob;
 if(const char* box=machineryHint())return box;
 if(holdingClutter()&&m_heldClutter>=0&&sprays(m_clutter[size_t(m_heldClutter)])){static thread_local std::string left;const int most=std::max(1,int(std::lround(m_clutter[size_t(m_heldClutter)].liquid.level*100)));left=std::string(m_vrInputActive?"RELEASE GRIP / DROP     TRIGGER / SPRAY   ":"E / DROP     HOLD FIRE / SPRAY   ")+std::to_string(most)+"%";return left.c_str();}
 if(holdingClutter())return m_vrInputActive?"RELEASE GRIP / DROP":holdingPick()?"E / DROP     FIRE / SWING":"E / DROP     FIRE / PUNT";
 if(holdingSkinbotBlade())return m_vrInputActive?"RELEASE GRIP / LET GO":"E / LET GO";
 if(!m_vrInputActive&&nearbyTakedown()>=0)return "Q / REAR KNOCKOUT    E / GRAB    FISTS / KILL";
 if(nearReactorDisk())return m_vrInputActive?"GRIP / TAKE AUTH FLOPPY":"E / TAKE AUTH FLOPPY";
 const auto lift=[&](int item)->const char*{if(m_clutter[item].mass()>25)return "TOO HEAVY TO LIFT";if(const auto* good=goodOf(m_clutter[item]);good&&goodsCarried(m_netSlot,good->id)+questItemCount(good->id)<9){static thread_local std::string take;take=(m_vrInputActive?"GRIP / TAKE ":"E / TAKE ")+good->name;return take.c_str();}if(sprays(m_clutter[item]))return m_vrInputActive?"GRIP / TAKE THE EXTINGUISHER":"E / TAKE THE EXTINGUISHER";return m_vrInputActive?"GRIP / LIFT":"E / LIFT";};
 if(clutterComesFirst())return lift(lookedAtClutter());
 int door=nearbyInteractionDoor();
 if(door>=0){auto&d=m_world.doors()[door];
  // A named door (a GATE, a DOOR) says so: E / OPEN GATE, DOOR / LOCKED.
  // (Held here: the hint is read once a frame, before the next call writes it.)
  static thread_local std::string named;
  if(d.boards&&doorLocked(d))return "BOARDED UP";
  if(d.reachThrough()&&!d.opening&&((d.requireState&&state(d.requireState)!=d.requireValue)||(d.requireEnemiesClear&&enemiesRemaining()>0)))return m_vrInputActive?"GRIP / REACH THROUGH AND OPEN":"E / REACH THROUGH AND OPEN";
  if(doorLocked(d)){if(!d.locked.empty())return d.locked.c_str();
   if(!d.label.empty()&&!d.transfer){named=d.label+" / LOCKED";return named.c_str();}
   return d.transfer?"TRANSFER INTERLOCK / LOCKED":"BULKHEAD / LOCKED";}
  if(!d.label.empty()){named=std::string(m_vrInputActive?"GRIP / ":"E / ")+(d.opening?"CLOSE ":d.transfer?"TRANSFER ":"OPEN ")+d.label;return named.c_str();}
  if(m_vrInputActive)return d.swinging?(d.opening?"GRIP / CLOSE SERVICE DOOR":"GRIP / OPEN SERVICE DOOR"):d.opening?"GRIP / CLOSE BULKHEAD":d.transfer?"GRIP / TRANSFER BULKHEAD":"GRIP / OPEN BULKHEAD";
  return d.swinging?(d.opening?"E / CLOSE SERVICE DOOR":"E / OPEN SERVICE DOOR"):d.opening?"E / CLOSE BULKHEAD":d.transfer?"E / TRANSFER BULKHEAD":"E / OPEN BULKHEAD";}
 if(int terminal=nearbyTerminal();terminal>=0){auto&t=m_world.terminals()[terminal];
  if(t.paper())return m_vrInputActive?"GRIP / READ":"E / READ";
  if(t.activateState){
   if(t.requireState&&!state(t.requireState)&&!*t.info)return m_vrInputActive?"GRIP / READ WHY LOCKED":"E / READ WHY LOCKED";
   // A terminal that says what it does (TERMINAL prompt=).
   if(*t.prompt&&!state(t.activateState)){static thread_local std::string own;own=std::string(m_vrInputActive?"GRIP / ":"E / ")+t.prompt;return own.c_str();}
   return state(t.activateState)?(t.toggleState?(m_vrInputActive?"GRIP / RESUME MACHINERY":"E / RESUME MACHINERY"):(m_vrInputActive?"GRIP / READ COMPLETED CONTROL":"E / READ COMPLETED CONTROL")):(m_vrInputActive?"GRIP / OPERATE LOCAL CONTROL":"E / OPERATE LOCAL CONTROL");
  }
  if(t.reactorAction){auto stage=m_world.reactorStage();
   if(t.reactorAction==1){
    switch(stage){
     case World::ReactorStage::NoDisk:return m_vrInputActive?"GRIP / READ FLOPPY REQUIREMENT":"E / READ FLOPPY REQUIREMENT";
     case World::ReactorStage::DiskHeld:return m_vrInputActive?"GRIP / INSERT AUTH FLOPPY":"E / INSERT AUTH FLOPPY";
     case World::ReactorStage::DiskLoaded:return m_vrInputActive?"GRIP / CHECK COOLANT FEED":"E / CHECK COOLANT FEED";
     case World::ReactorStage::FeedPrimed:return m_vrInputActive?"GRIP / CHECK COOLANT RETURN":"E / CHECK COOLANT RETURN";
     case World::ReactorStage::ReturnPrimed:return m_vrInputActive?"GRIP / RESET REACTOR INTERLOCK":"E / RESET REACTOR INTERLOCK";
     case World::ReactorStage::Released:return m_vrInputActive?"GRIP / READ REACTOR STATUS":"E / READ REACTOR STATUS";
    }
   }
   if(stage<World::ReactorStage::DiskLoaded)return m_vrInputActive?"GRIP / READ VALVE AUTH LOCK":"E / READ VALVE AUTH LOCK";
   if(stage==World::ReactorStage::Released)return m_vrInputActive?"GRIP / READ VALVE STATUS":"E / READ VALVE STATUS";
   if(t.reactorAction==2)return stage==World::ReactorStage::ReturnPrimed?(m_vrInputActive?"GRIP / REPRIME FEED / RESETS RETURN":"E / REPRIME FEED / RESETS RETURN"):(m_vrInputActive?"GRIP / PRIME COOLANT FEED":"E / PRIME COOLANT FEED");
   if(stage==World::ReactorStage::DiskLoaded)return m_vrInputActive?"GRIP / RETURN LOCKED / PRIME FEED FIRST":"E / RETURN LOCKED / PRIME FEED FIRST";
   return m_vrInputActive?"GRIP / PRIME COOLANT RETURN":"E / PRIME COOLANT RETURN";
  }
  if(m_vrInputActive)return t.control?(m_world.hasLift()?"GRIP / LIFT DISPATCH":"GRIP / GANTRY CONTROL"):"GRIP / READ SHIFT LOG";
  return t.control?(m_world.hasLift()?"E / LIFT DISPATCH":"E / GANTRY CONTROL"):"E / READ SHIFT LOG";}
 if(const auto lift=nearbyElevator();lift.lift>=0)return elevatorHint(lift);
 if(lockerAhead()>=0)return "E / HIDE";
 if(!m_vrInputActive&&nearbyBody()>=0)return "E / DRAG BODY"; // E's own test: a body in reach that the player faces, never one out of view
 // Someone who will talk is named as that, and comes before anything loose at their feet.
 if(nearbyTalker()>=0)return m_vrInputActive?"GRIP / TALK":"E / TALK";
 if(nearbySkinbotBlade(-1)>=0)return m_vrInputActive?"GRIP / MOVE BLADE":"E / MOVE BLADE";
 if(const int item=nearbyClutter();item>=0)return lift(item);
 if(nearbyFriendly()>=0)return m_vrInputActive?"GRIP / FOLLOW OR WAIT":"E / FOLLOW OR WAIT";
 if(World::Ladder l;m_climbing)return "FORWARD / CLIMB    JUMP / LET GO";else if(m_player.grounded&&ladderAt(m_player.pos,m_player.z,l)&&dot(Vec2{std::cos(m_player.angle),std::sin(m_player.angle)},l.out)*(m_player.z>l.top-1.35f?-1.f:1.f)<-.5f)return "FORWARD / CLIMB";
 return ledgeHint();
}
void Game::updateInteraction(const InputState& input,float dt){
 // E belongs to the conversation while one is open (updateDialogue).
 if(talking()){m_previousUse=input.use;m_world.updateDoors(dt);return;}
 // Held: E is the struggle's (updateCapture).
 if(captured()){m_previousUse=input.use;m_world.updateDoors(dt);return;}
 m_logTime=std::max(0.f,m_logTime-dt);
 // A computer stays up while its conversation is still arriving, and closes
 // when the player walks away from the desk.
 if(m_logTime>0&&m_activeLog>=0&&m_activeLog<int(m_world.terminals().size())){
  if(length(m_world.terminals()[size_t(m_activeLog)].position-m_player.pos)>2.4f)m_logTime=0;
  else if(terminalConversationActive(m_activeLog))m_logTime=std::max(m_logTime,1.f);
 }
 bool usePressed=input.use&&!m_previousUse;
 if(input.vrTracked){
  auto previous=m_previousVrGrip;m_previousVrGrip=input.vrGrip;
  if(holdingClutter()){
   // Two hands (TwoHand.cpp): the free hand closing on a large held prop takes it too; letting go with either
   // leaves it in the other (if it can hold it alone), with both it is thrown at the two hands' speed.
   const int other=1-m_vrCarryHand;
   if(m_vrSecondHand<0&&input.vrGrip[size_t(other)]&&!previous[size_t(other)])grabSecondHand(other);
   if(m_vrSecondHand>=0){switch(twoHandRelease(input.vrGrip[size_t(m_vrCarryHand)],input.vrGrip[size_t(m_vrSecondHand)],m_vrReleaseGrace,dt)){
    case 1:m_vrSecondHand=-1;break;
    case 2:m_vrCarryHand=m_vrSecondHand;m_vrSecondHand=-1;if(m_clutter[size_t(m_heldClutter)].mass()>25)interactClutter();break;
    case 3:interactClutter();m_vrSecondHand=-1;break;
    default:break;}}
   else{m_vrReleaseGrace=0;if(!input.vrGrip[m_vrCarryHand])interactClutter();}
   m_previousUse=input.use;m_world.updateDoors(dt);return;
  }
  if(m_logTime==0)for(int hand=0;hand<2;++hand)if(input.vrGrip[hand]&&!previous[hand]&&interactClutter(hand)){m_previousUse=input.use;m_world.updateDoors(dt);return;}
  // Somebody held by the collar is held by a hand: open it and they are down. The guest has to ask the host, so ask
  // once and wait. HACK: the grace timer is free here, nobody is carrying a prop.
  if(crewDragging()>=0){m_vrReleaseGrace=std::max(0.f,m_vrReleaseGrace-dt);
   if(!input.vrGrip[0]&&!input.vrGrip[1]&&m_vrReleaseGrace<=0){m_vrReleaseGrace=.5f;crewInteract();m_previousUse=input.use;m_world.updateDoors(dt);return;}}
  for(int hand=0;hand<2;++hand)if(input.use&&input.vrGrip[hand]&&!previous[hand]){m_vrInteractionHand=hand;usePressed=true;break;}
 }
 if(usePressed&&m_logTime>0){m_logTime=0;m_activeLog=-1;m_previousUse=true;return;}
 // Mid-choreography E waits for the camera to land; it is not queued.
 if(usePressed&&lockerViewLocked()){m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&hiddenLocker()>=0){leaveLocker();m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&heldNpc()>=0){releaseNpc(false);m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&!input.vrTracked&&holdingSkinbotBlade()){interactSkinbotBlade();m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&!holdingClutter()&&(crewInteract()||storeInteract()||signalInteract()||machineryInteract())){m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&handlingBody()){if(draggingBody()){if(!stowBody())dropBody();}releaseBodyGrab();m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&!input.vrTracked&&nearbyTakedown()>=0){restrainNpc(size_t(nearbyTakedown()),true);m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&!input.vrTracked&&!nearReactorDisk()&&clutterComesFirst()&&interactClutter()){m_previousUse=true;m_world.updateDoors(dt);return;}
 // E on a knocked-out guard: take him by the collar and drag him. A door, a
 // terminal or a locker the player is squared up to comes first, as the hint
 // says: a man dropped at his post must not stand between the player and the
 // desk, nor one dropped by the lockers between the player and hiding.
 if(usePressed&&!input.vrTracked&&!holdingClutter()&&nearbyInteractionDoor()<0&&nearbyTerminal()<0&&lockerAhead()<0&&nearbyBody()>=0){m_draggedNpc=nearbyBody();equipWeapon(WeaponId::Fists);startBodyGrab(m_draggedNpc);m_pickupNotice="DRAGGING THE BODY";m_pickupNoticeTime=1.5f;m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&holdingClutter()){interactClutter();m_previousUse=true;m_world.updateDoors(dt);return;}
 if(usePressed&&nearReactorDisk()&&m_world.takeReactorDisk()){giveQuestItem(ReactorAuthDisk);setObjective(stateId("restore_reactor_circulation"),ObjectiveStatus::Active);m_pickupNotice="REACTOR AUTH DISK ACQUIRED";m_pickupNoticeTime=4;sound(Sound::Pickup,.65f);m_previousUse=true;return;}
 if(usePressed){int door=nearbyInteractionDoor();
  if(holdingClutter()){interactClutter();}
  else if(door>=0){if(!doorLocked(m_world.doors()[door])){useDoor(door);m_doorHand=input.vrTracked?-1:door;m_doorHandTime=0;}
   // A locked door's handle gives a turn and stops: heard, not a hint alone.
   else if(m_doorRattle<=0){const auto&d=m_world.doors()[door];const Vec2 c=d.centre();m_sounds.push_back({d.swinging?Sound::LockerLatch:Sound::Door,c,d.swinging?.4f:.3f,d.swinging?.72f:.6f,true,7,m_world.floorHeight(c.x,c.y)+d.z+1.f});m_doorRattle=.6f;}}
  // A control that is dead (TERMINAL info=): the switch clunks, and what you make of it is an info line. No page to read.
  else if(int terminal=nearbyTerminal();terminal>=0&&*m_world.terminals()[size_t(terminal)].info&&m_world.terminals()[size_t(terminal)].requireState&&!state(m_world.terminals()[size_t(terminal)].requireState)){
   showInfo(m_world.terminals()[size_t(terminal)].info);sound(Sound::LockerLatch,.5f,.7f);
   m_previousUse=true;m_world.updateDoors(dt);return;}   // (that was what the hand did; it does not also pick up the toolbox next to it)
  else if(int terminal=nearbyTerminal();terminal>=0){m_activeLog=terminal;m_logTime=9.f;
   const int done=operateTerminal(terminal,players().front().id);
   if(done&1){m_logTime=0;m_activeLog=-1;sound(Sound::Door,.8f,.7f);}
   if(done&2)sound(Sound::Door,.6f,.8f);sound(Sound::Exit,.4f);}
  else if(const auto lift=nearbyElevator();lift.lift>=0){operateElevator(lift.lift,lift.stop);m_previousUse=true;m_world.updateDoors(dt);return;}
  if(!holdingClutter()&&door<0&&m_logTime==0&&!(!input.vrTracked&&enterLocker())&&!openDialogue()&&!(!input.vrTracked&&interactClutter())&&!commandFriendly()){
   // Last of all: a body within reach is taken by whatever part is under the aim.
   if(!handlingBody()&&bodyInReach())startBodyGrab(-1);else knockOnWall();}   // (VR: a prop is taken only by the hand that closes on it, above)
 }
 m_previousUse=input.use;m_world.updateDoors(dt);
}
__declspec(noinline) bool Game::testVrInteraction(){
 auto g=std::make_unique<Game>();g->loadLevel(20,false);g->m_enemies.clear();g->m_clutter.clear();
 g->m_player.pos={6,14.5f};g->m_player.z=-7;g->m_player.angle=-kPi*.5f;
 g->setVrHand(0,{6,15,-5.9f},{0,1,0},true);g->m_vrInteractionHand=0;
 if(g->nearbyTerminal()<0)return false;
 InputState input{};input.vrTracked=true;input.vrGrip[0]=true;input.use=true;g->updateInteraction(input,.01f);
 if(g->m_logTime<=0||g->m_activeLog<0)return false;
 input.use=false;input.vrGrip[0]=false;g->updateInteraction(input,.01f);g->m_logTime=0;
 g->setVrHand(0,{6,15,-5.9f},{0,-1,0},true);if(g->nearbyTerminal()>=0)return false;
 g->setVrHand(0,{6,15,-5.9f},{0,1,0},false);if(g->nearbyTerminal()>=0)return false;
 g->setVrHand(0,{6,15,-2.9f},{0,1,0},true);if(g->nearbyTerminal()>=0)return false;
 // Touch a real campaign bulkhead with the left controller while looking
 // away. Door lookup uses the same controller and visibility rules.
 const auto&door=g->m_world.doors().front();float center=(door.left+door.right)*.5f;
 float base=g->m_world.floorHeight(center,door.y)+door.z;
 g->m_player.pos={center,door.y+1.f};g->m_player.z=base;g->m_player.angle=kPi*.5f;
 g->setVrHand(0,{center,door.y+.4f,base+.95f},{0,-1,0},true);
 int selected=g->nearbyInteractionDoor();if(selected<0)return false;
 input.use=true;input.vrGrip[0]=true;g->updateInteraction(input,.01f);
 if(!g->m_world.doors()[selected].opening)return false;
 g->setVrHand(1,{center,door.y+.4f,base+.95f},{0,-1,0},true);input.vrGrip[1]=true;g->updateInteraction(input,.01f);
 if(g->m_world.doors()[selected].opening||g->m_vrInteractionHand!=1)return false;
 g->setVrHand(1,{center,door.y+.4f,base+.95f},{0,-1,0},false);if(g->nearbyInteractionDoor()>=0)return false;
 // A hand pose beyond a wall must not grant access through it.
 g->loadLevel(0,false);g->m_player.pos={4.5f,7.95f};g->m_player.z=0;
 g->m_vrInteractionHand=0;g->setVrHand(0,{4.5f,8.6f,.7f},{0,1,0},true);
 if(g->vrInteractionDistance({4.5f,9.1f,.7f},.1f)<999.f)return false;
 std::ofstream("vr-interaction-test.txt")<<"PASS: controller terminal and door activation while looking away, aim rejection, lost pose, wrong elevation and wall occlusion\n";
 return true;
}
bool Game::testMovement(){
 std::ofstream debug("movement-diagnostic.txt");
 auto clean=[](){auto game=validationScene(Enemy::Kind::Huntsman,3);game.m_enemies.clear();return game;};
 {auto size=clean();if(size.player().hullHeight()!=Player::StandingHeight||std::fabs(size.player().eye-Player::StandingEye)>.001f)return false;
  InputState duck{};duck.crouch=true;size.update(duck,.1f);
  if(size.player().hullHeight()!=Player::CrouchedHeight||size.player().prone||size.player().eye>=Player::StandingEye)return false;
  // Z toggles prone in the open; a jump gets her up again.
  InputState down{};down.prone=true;size.update(down,.1f);down.prone=false;for(int i=0;i<120;++i)size.update(down,1.f/120.f);
  debug<<"prone "<<size.player().prone<<' '<<size.player().crouched<<' '<<size.player().hullHeight()<<' '<<size.player().eye<<' '<<size.player().grounded<<"\n";
  if(!size.player().prone||size.player().hullHeight()!=Player::ProneHeight||std::fabs(size.player().eye-Player::ProneEye)>.02f)return false;
  InputState up{};up.jump=true;size.update(up,.02f);up.jump=false;for(int i=0;i<120;++i)size.update(up,1.f/120.f);
  debug<<"up "<<size.player().crouched<<' '<<size.player().prone<<"\n";
  if(size.player().crouched||size.player().prone)return false;}
 // A partially tilted stick moves more slowly, while full tilt matches W.
 auto travel=[&](float tilt){
  auto game=clean();const Vec2 start=game.player().pos;
  InputState move{};
  if(tilt<0)move.forward=true;else move.controllerMove.y=tilt;
  for(int tick=0;tick<24;++tick)game.update(move,1.f/120.f);
  return length(game.player().pos-start);
 };
 const float keyboard=travel(-1),fullStick=travel(1),halfStick=travel(.5f);
 debug<<"controller travel "<<keyboard<<' '<<fullStick<<' '<<halfStick<<'\n';
 if(std::fabs(fullStick-keyboard)>.001f||halfStick<=.02f||halfStick>=fullStick*.85f)return false;
 // Wall slide along the Foundry's bare west wall.
 {auto slide=clean();slide.m_player.pos={1.3f,9.5f};slide.m_velocity={-4,2};slide.tryMove({-.6f,.1f});
  if(slide.player().pos.x<1.199f||slide.player().pos.x>1.21f||std::fabs(slide.player().pos.y-9.6f)>.001f||slide.m_velocity.x!=0||slide.m_velocity.y!=2)return false;
 }
 {auto rails=clean();rails.loadLevel(2,false);const Structure* rail=nullptr;
  for(const auto&s:rails.m_world.structures())if(s.rail&&s.bottom>2.9f){rail=&s;break;}
  if(!rail)return false;float width=rail->x2-rail->x1,depth=rail->y2-rail->y1;Vec2 a,b;
  if(width<depth){float y=(rail->y1+rail->y2)*.5f;a={rail->x1-.12f,y};b={rail->x2+.12f,y};}
  else {float x=(rail->x1+rail->x2)*.5f;a={x,rail->y1-.12f};b={x,rail->y2+.12f};}
  bool sideA=rails.hullFits(a,rail->bottom,rails.m_player.hullHeight()),sideB=rails.hullFits(b,rail->bottom,rails.m_player.hullHeight());
  debug<<"rail hull sides "<<sideA<<' '<<sideB<<'\n';if(sideA||sideB)return false;
 }
 auto game=clean();InputState input{};input.crouch=true;input.jump=true;float peak=0;
 for(int i=0;i<150;++i){game.update(input,1.f/120.f);peak=std::max(peak,game.player().z);}debug<<"jump "<<peak<<" grounded "<<game.player().grounded<<'\n';if(peak<.8f||!game.player().grounded)return false;
 auto run=[&](int rate){auto g=clean();InputState move{};move.forward=true;move.sprint=true;
  for(int i=0;i<rate;++i){move.jump=i==rate/4;move.crouch=i>rate/3&&i<rate*3/4;g.update(move,1.f/rate);}return g;};
 auto a=run(60),b=run(120),c=run(30);debug<<"rate "<<length(a.player().pos-b.player().pos)<<' '<<a.player().z<<' '<<b.player().z<<'\n';if(length(a.player().pos-b.player().pos)>.15f||std::fabs(a.player().z-b.player().z)>.15f||length(c.player().pos-b.player().pos)>.25f)return false;
 // The mezzanine stair: at least five treads climbed, standing on a tread.
 game=clean();game.m_player.pos={21.f,15.75f};game.m_player.angle=-kPi*.5f;game.m_player.z=game.groundHeight(game.m_player.pos);input={};input.forward=true;
 for(int i=0;i<170;++i)game.update(input,1.f/120.f);debug<<"stairs "<<game.player().pos.y<<' '<<game.player().z<<'\n';
 if(game.player().z<1.f-.01f||std::fabs(game.player().z-game.groundHeight(game.player().pos))>.01f||game.player().pos.y>=13)return false;
 // The fallen duct across the west passage: stand blocked, crawl under, and
 // stay down while still beneath it.
 game=clean();game.m_player.pos={2.f,11.f};game.m_player.angle=kPi*.5f;input={};input.forward=true;
 for(int i=0;i<60;++i)game.update(input,1.f/120.f);debug<<"standing "<<game.player().pos.y<<'\n';if(game.player().pos.y>11.81f)return false;
 input.crouch=true;bool flat=false;for(int i=0;i<200;++i){game.update(input,1.f/120.f);flat|=game.player().prone;}debug<<"duck "<<game.player().pos.y<<" prone "<<flat<<'\n';if(game.player().pos.y<12.6f||!flat)return false;
 input={};game.update(input,.01f);if(game.player().pos.y<13.75f&&!game.player().crouched)return false;
 // VR under the duct: a head held 1.5 m up in the room keeps the view under the duct (crawl tubes: crawl-kits).
 {InputState vr{};vr.vrTracked=true;vr.vrEye=1.5f;vr.vrYaw=game.player().angle;game.update(vr,.01f);debug<<"vr under duct "<<game.player().eye<<' '<<game.player().hullHeight()<<'\n';
  if(game.player().pos.y<13.75f&&game.player().eye>game.player().hullHeight()-.09f)return false;}
 // VR in the open: lying down for real (the head at 0.5 m) lays her prone.
 {auto lying=clean();InputState vr{};vr.vrTracked=true;vr.vrEye=.5f;vr.vrYaw=lying.player().angle;vr.crouch=true;for(int i=0;i<10;++i)lying.update(vr,1.f/60.f);
  debug<<"vr lying "<<lying.player().prone<<' '<<lying.player().eye<<'\n';if(!lying.player().prone||lying.player().eye>Player::ProneHeight-.09f)return false;}
 // The Intake's 1.1 m dock bumper, cleared with a crouch-jump.
 game=clean();game.m_player.pos={11.3f,4.6f};game.m_player.angle=-kPi*.5f;game.m_velocity={0,-3.6f};bool clearedCover=false;
 for(int i=0;i<130;++i){input={};input.jump=i==0;input.crouch=i>=18;input.forward=game.player().pos.y>2.6f;game.update(input,1.f/120.f);
  if(game.player().pos.y<2.6f&&game.player().grounded&&std::fabs(game.player().z)<.01f){clearedCover=true;break;}
 }debug<<"duck-jump clear 1.1m cover "<<game.player().pos.y<<' '<<game.player().z<<' '<<clearedCover<<'\n';if(!clearedCover)return false;
 std::ofstream("movement-test.txt")<<"1.6 m standing hull, 1.05 m kneel, prone toggle and getting up, a crouch going prone under the low duct, VR view kept under the duct and VR lying down prone, crouched jump, airborne duck clearing 1.1 m cover, momentum, 60/120 Hz consistency, six-step climb and blocked standing: PASS\n";return true;
}
bool Game::testProgression(){
 // The Intake's freight gate (y 7.5) holds the player until E opens it.
 auto game=validationScene(Enemy::Kind::Huntsman,3);game.m_enemies.clear();game.m_player.pos={11.f,6.9f};game.m_player.angle=kPi*.5f;
 InputState input{};input.forward=true;for(int i=0;i<60;++i)game.update(input,1.f/120.f);if(game.player().pos.y>7.18f)return false;
 input.use=true;game.update(input,.01f);input.use=false;for(int i=0;i<240;++i)game.update(input,1.f/120.f);if(game.player().pos.y<8.5f)return false;
 // The shift log on the records desk in the Intake booth.
 game=validationScene(Enemy::Kind::Huntsman,3);game.m_player.pos={21.3f,3.2f};game.m_player.angle=-kPi*.5f;input={};input.use=true;game.update(input,.02f);
 if(game.activeLog()!=0||game.logTime()<=0)return false;
 input.use=false;game.update(input,.01f);input.use=true;game.update(input,.01f);
 if(game.activeLog()!=-1||game.logTime()!=0)return false;
 game.m_player.angle=kPi*.75f;input.use=false;game.update(input,.01f);input.use=true;game.update(input,.01f);
 if(game.activeLog()!=-1||game.nearbyTerminal()!=-1)return false;
 // Both chunks exist before crossing; a locked transfer must not open under combat.
 game=Game{};game.m_player.pos={21.5f,20.5f};game.m_player.angle=kPi*.5f;input={};input.use=true;game.update(input,.01f);
 if(game.world().doors().back().opening||game.chunkView(1).enemies().size()!=9)return false;
 game=Game{};game.m_player.health=67;game.m_player.pool(WeaponId::Shotgun).total=23;game.m_player.pool(WeaponId::Handgun)={19,7};game.m_pickups.clear();
 std::ofstream diagnostic("route-diagnostic.txt");
 for(int level=0;level<2;++level){auto spawns=game.m_enemies;game.m_enemies.clear();World planning=game.m_world;
  for(int i=0;i<int(planning.doors().size());++i)planning.openDoor(i);planning.updateDoors(2);
   // The bridges have real handrails between metre-centre samples. Plan the
   // full player hull at half-metre spacing rather than routing through a rail
   // that the old point-only collision happened to let this test walk through.
   constexpr int Grid=48;int parent[Grid*Grid];std::fill(std::begin(parent),std::end(parent),-1);
   auto cellAt=[](Vec2 p){return int(p.y*2)*Grid+int(p.x*2);};
   auto point=[](int x,int y){return Vec2{(x+.5f)*.5f,(y+.5f)*.5f};};
   int start=cellAt(game.player().pos),goal=47*Grid+43;
  std::queue<int> pending;pending.push(start);parent[start]=start;
   while(!pending.empty()){int cell=pending.front();pending.pop();int x=cell%Grid,y=cell/Grid;const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    for(int d=0;d<4;++d){int nx=x+dx[d],ny=y+dy[d];if(nx<0||ny<0||nx>=Grid||ny>=Grid)continue;int next=ny*Grid+nx;
    // A player walks round hazards (the Foundry's pour, steam, live gear).
    auto from=point(x,y),to=point(nx,ny);bool hazardous=false;for(const auto& h:planning.hazards())hazardous|=to.x>h.x1&&to.x<h.x2&&to.y>h.y1&&to.y<h.y2;
    float feet=planning.supportBelow(from.x,from.y,planning.floorHeight(from.x,from.y)+.215f);
    if(parent[next]<0&&!hazardous&&aiWalkSegment(planning,from,feet,to,Player::StandingHeight)){parent[next]=cell;pending.push(next);}
   }
  }
  if(parent[goal]<0){diagnostic<<"No route in chunk "<<level<<'\n';
    for(int y=0;y<Grid;++y){for(int x=0;x<Grid;++x)diagnostic<<(parent[y*Grid+x]>=0?'.':planning.tile(x/2,y/2)=='#'?'#':'x');diagnostic<<'\n';}
   return false;}
   for(auto&e:spawns)if(parent[cellAt(e.pos)]<0){diagnostic<<"Unreachable enemy "<<level<<" at "<<e.pos.x<<","<<e.pos.y<<" z "<<e.z;return false;}
   // (A drink stands on a desk. Nobody walks on the desk; they walk up to it.)
   auto beside=[&](Vec2 at){for(int c=0;c<Grid*Grid;++c)if(parent[c]>=0&&length(point(c%Grid,c/Grid)-at)<1.1f)return true;return false;};
   for(auto&p:game.pickups())if(parent[cellAt(p.pos)]<0&&!(p.kind==Pickup::Kind::Good&&beside(p.pos))){diagnostic<<"Unreachable pickup "<<level<<" at "<<p.pos.x<<","<<p.pos.y;return false;}
   std::vector<Vec2> route;for(int cell=goal;cell!=start;cell=parent[cell])route.push_back(point(cell%Grid,cell/Grid));std::reverse(route.begin(),route.end());
  route.push_back({21.5f,24.25f});size_t waypoint=0;int ticks=0;
  for(;ticks<14000&&!game.won()&&game.level()==level&&waypoint<route.size();++ticks){auto delta=route[waypoint]-game.player().pos;
    if(length(delta)<.08f){++waypoint;continue;}input={};input.forward=true;
   int door=game.world().nearbyDoor(game.player().pos,normalized(delta));input.use=door>=0&&!game.world().doors()[door].opening;
   input.mouseDx=wrapAngle(std::atan2(delta.y,delta.x)-game.player().angle)/(.0022f*game.settings().sensitivity);game.update(input,1.f/120.f);
  }
  diagnostic<<"Chunk "<<level<<" ticks "<<ticks<<" waypoint "<<waypoint<<"/"<<route.size()<<" position "<<game.player().pos.x<<", "<<game.player().pos.y<<" active "<<game.level()<<" health "<<game.player().health<<" ammo "<<game.player().pool(WeaponId::Shotgun).total<<" enemies "<<game.m_enemies.size()<<'\n';
  if(level==0){if(game.level()!=1||game.player().health!=67||game.player().pool(WeaponId::Shotgun).total!=23||game.player().pool(WeaponId::Handgun)!=AmmoPool{19,7}||game.m_enemies.size()!=9)return false;
   // Walk back across the same seam: old doors, kills and pickups must remain changed.
   game.m_player.angle=-kPi*.5f;input={};input.forward=true;for(int i=0;i<70&&game.level()==1;++i)game.update(input,1.f/120.f);
   if(game.level()!=0||!game.m_enemies.empty()||!game.m_pickups.empty()||!game.world().doors().back().opening)return false;
   game.m_player.angle=kPi*.5f;for(int i=0;i<90&&game.level()==0;++i)game.update(input,1.f/120.f);if(game.level()!=1)return false;
  }else if(game.level()!=2)return false;
 }
 std::ofstream("progression-test.txt")<<"Three connected chunks; locked transfer; continuous boundary crossing and return; health/ammo/door/pickup persistence; first two maps traversed with player controls; arrival in Turbine Gantry: PASS\n";return true;
}
// Door leaves (--each-test=door-leaf): a GATE with a grille leaf, a name and a
// locked caption reads from the file, writes back the same, stops the body but
// not the eye or the ear, and says its caption, then its name, in the prompt.
bool testDoorLeaves(){
 std::ofstream report("door-leaf-test.txt");int failed=0;
 auto check=[&](bool ok,const std::string&text){failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<text<<'\n';report.flush();};
 auto campaign=[](const std::string& door){
  std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Door leaves|0\nMAP|0|Cage|0|0|11|11.2|0|0|3.5|0.7|industrial_night|0|0|0|0|0|-1|0|0|1.571\nLAYER|0|0|Floor|0|0\n";
  for(int y=0;y<24;++y){std::string row=y<8||y>16?std::string(24,'#'):"#"+std::string(22,'.')+"#";if(y==12){row=std::string(24,'#');row[10]=row[11]='.';}t+="ROW|0|0|"+std::to_string(y)+"|"+row+'\n';}
  return loadCustomCampaignText(t+door+"\n--- CUSTOM_CAMPAIGN_DATA_END ---\n","door-leaf.rmc");};
 const std::string locked="DOOR|0|10|12|12.5|0|0|0|0|0|-1|gate_lock|1||||||1|GATE|TIME LOCK / 20 S\nWATER|0|2|9|5|11|-0.2|-0.03|0.8";
 try{
  auto parsed=campaign(locked);const auto& door=parsed->maps.at(0)->doors.at(0);
  check(door.leaf==1&&door.seeThrough()&&door.label=="GATE"&&door.locked=="TIME LOCK / 20 S","The record's leaf, name and locked caption are read");
  auto written=exportRmc("Door leaves",{{parsed->maps.at(0)}}).text;
  check(written.find("|1|GATE|TIME LOCK / 20 S")!=std::string::npos,"The exporter writes them back");
  // (The same fixture carries standing water: WATER's murk reads, writes back, and is refused past 1.)
  check(parsed->maps.at(0)->waterVolumes.size()==1&&std::fabs(parsed->maps.at(0)->waterVolumes[0].murk-.8f)<.001f&&written.find("|-0.03|0.8\n")!=std::string::npos,"Standing water keeps its murk through a write");
  {bool refused=false;try{campaign("WATER|0|2|9|5|11|-0.2|-0.03|1.5");}catch(const std::exception&){refused=true;}check(refused,"Murk past 1 is refused");}
  auto again=loadCustomCampaignText(written,"door-leaf-again.rmc");const auto& back=again->maps.at(0)->doors.at(0);
  check(back.leaf==1&&back.label=="GATE"&&back.locked=="TIME LOCK / 20 S","A written door reads back the same");
  Game game(parsed);game.update({},1.f/60);const auto& w=game.world();
  check(w.doorBlocks(11,12.5f,0,1.7f)&&!w.doorBlocks(11,12.5f,0,1.7f,true),"The grille stops a body, not a line of sight");
  check(!w.rayClear({11,10},1.5f,{11,15},1.5f)&&w.rayClear({11,10},1.5f,{11,15},1.5f,true,true,false,true),"Sight passes between the bars; a plain ray does not");
  check(game.soundRayClear({11,10},1.5f,{11,15},1.5f,.25f,.25f),"Sound passes between the bars");
  const char* hint=game.interactionHint();
  check(hint&&std::string(hint)=="TIME LOCK / 20 S","Locked, the prompt is the authored caption ("+std::string(hint?hint:"none")+")");
  Game open(campaign("DOOR|0|10|12|12.5|0|0|0|0|0|-1||||||||0|GATE"));open.update({},1.f/60);
  hint=open.interactionHint();
  check(hint&&std::string(hint)=="E / OPEN GATE","Unlocked, the prompt names it ("+std::string(hint?hint:"none")+")");
  check(!open.world().doors().at(0).seeThrough()&&open.world().doorBlocks(11,12.5f,0,1.7f,true),"A standard leaf still stops a line of sight");
  Game shut(campaign("DOOR|0|10|12|12.5|0|0|0|1|0|-1|gate_lock|1||||||2|DOOR"));shut.update({},1.f/60);
  hint=shut.interactionHint();
  check(hint&&std::string(hint)=="DOOR / LOCKED","A named door with no caption says it is locked by its name ("+std::string(hint?hint:"none")+")");
  bool rejected=false;try{campaign("DOOR|0|10|12|12.5|0|0|0|0|0|-1||||||||3");}catch(const std::exception&){rejected=true;}
  check(rejected,"An unknown leaf is refused");
 }catch(const std::exception&e){check(false,std::string("fixture: ")+e.what());}
 report<<(failed?"FAILED\n":"PASSED\n");return failed==0;
}
}
