#pragma once

#include "MadeMaterial.h"
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <span>
#include <vector>
#include <cstdint>
#include "../core/Math.h"
#include "WorldDefinition.h"
#include "GlassFracture.h"
#include "Animation.h"
#include "Dents.h"
#include "ScriptDefinition.h"
#include "Horizon.h"
#include "Footing.h"
#include "EntityTraits.h"
#include "Machinery.h"
#include <map>
#include <functional>

namespace retro::net { class Match; }
namespace retro {
struct Door {
 float left=0,right=0,y=0,open=0;bool opening=false,transfer=false,entry=false;float z=0;
 // Authored requirements are independent of whether a door connects chunks.
 bool requireEnemiesClear=false,requireControl=false;
 StateId requireState=0;int requireValue=1;
 bool swinging=false;
 // A swinging leaf opens toward +y (1) or -y (-1) from its hinge at `left`.
 float swing=1.f;
 // A notice plate on the header: CampaignChunkCount+n is notice n (a door that
 // says why it is shut); -1, none. Doors carry no area names.
 int sign=-1;
 float maxOpen=1.f;
 // The leaf: 0 the engine's own (the bulkhead slab, or the enamel leaf of a
 // swinging door), 1 a steel grille that sight and sound pass through (a cage
 // gate; drawn on sliding doors), 2 a clean painted panel, 3 (swinging) a panelled wooden one, 4 (swinging) the enamel
 // leaf with a pane in its upper half: seen through, heard through once it is broken. label names the door
 // in its prompt ("GATE": E / OPEN GATE); locked is the prompt while it is locked.
 int leaf=0;
 std::string label,locked;
 bool measured=false;   // opens=STATE: as far open as that signal is strong, and nobody opens it by hand
 float called=1;        // (how far that is just now)
 bool seeThrough()const{return leaf==1;}
 // The pane (leaf 4), in metres from the sill and in from each edge, and what has become of it. glassOut is play state.
 static constexpr float GlassFoot=.98f,GlassHead=2.16f,GlassStile=.13f;
 bool glassOut=false;
 bool glazed()const{return leaf==4&&swinging;}
 // Boards nailed across a swinging leaf (boards=1..4, DoorBreak.cpp): it does not open until they are off. boarded: it was
 // built with some. boardHurt: what the next one to go has already taken.
 static constexpr int BoardsMost=4;static constexpr float BoardHealth=40,BoardHalf=.085f;
 int boards=0;bool boarded=false;float boardHurt=0;
 static float boardHeight(int i){constexpr float at[BoardsMost]={1.22f,1.78f,.62f,2.10f};return at[i<0?0:i>=BoardsMost?BoardsMost-1:i];}
 int boardAt(float z,float slack=0)const{for(int i=0;i<boards;++i)if(std::fabs(z-boardHeight(i))<BoardHalf+slack)return i;return -1;}
 bool paneAt(float z)const{return glazed()&&z>GlassFoot&&z<glassHead();}
 // With the pane out a hand goes through to the bolt or the key. A reader or a dead power release is another matter.
 bool reachThrough()const{return glassOut&&glazed()&&(lock==0||lock==2)&&!requireControl&&!follow;}
 // Whether something between two heights over the sill has only the pane to deal with.
 bool paneClear(float z0,float z1)const{if(!paneAt(z0)||!paneAt(z1))return false;for(int i=0;i<boards;++i)if(z1>boardHeight(i)-BoardHalf&&z0<boardHeight(i)+BoardHalf)return false;return true;}
 // Something heavy in the way of a swinging leaf (Game::jamDoors, every frame): it goes no further than jamHi and shuts no
 // further than jamLo. forced: how far a shoulder has put it regardless. knock: seconds until it may be shouldered again by a mind.
 float jamLo=0,jamHi=1,forced=0,knock=0;
 static constexpr float StopsAt=25;   // kilograms. Less than this the leaf just shoves (Clutter.cpp)
 bool jammed()const{return swinging&&opening&&!broken&&jamHi<maxOpen-.03f&&open>=jamHi-.03f;}
 // The door's axis. Along X (the default) the leaf spans x from left to right
 // in a wall at y; along Y (alongY) it spans y from left to right in a wall at
 // x = this->y. hingeRight hangs a swinging leaf from `right` instead of `left`.
 // Seam doors (entry, transfer) stand on a north or south edge: along X only.
 bool alongY=false,hingeRight=false;
 // A swinging leaf's state in play (not authored). velocity: open per second.
 // rest: where a hand left it (0..maxOpen), or -1 while it follows `opening`.
 // hit: what it struck this step (Hit bits), taken by Game for the sound.
 float velocity=0,rest=-1;int hit=0;
 // coasting: shoved, the leaf swings free on its own way and friction (no hand on it).
 bool coasting=false;
 enum Hit{HitStart=1,HitStop=2,HitLatch=4,HitSlam=8};
 // strength: how much battering a swinging leaf takes before it gives (0, it
 // never does: Brute, Chimera and Machine plan only through doors that give).
 // damage taken and broken are play state (saved since version 24).
 float strength=0,damage=0;bool broken=false;
 // Fire (game/Heat.cpp). leaf 3 is wood, and burns; burns 1 or 0 (named field) says otherwise for any swinging leaf.
 // alight: burning when the map opens. burntOut is play state: the leaf is ash ("heat" saves it, this only remembers).
 signed char burns=-1;bool alight=false,burntOut=false;
 bool flammable()const{return swinging&&!entry&&!transfer&&(burns>=0?burns>0:leaf==3);}
 // The lock it shows: 0 none drawn, 1 a keycard reader, 2 a key cylinder,
 // 3 a powered release; a reader's lamp is red while the door is locked.
 int lock=0;
 // follow (DOOR field 25): the door is open exactly while its state holds its value, opening once every other
 // follower on that state has shut (an airlock's two hatches on one cycle state: never both open). Game::followDoors.
 bool follow=false;
 // Something else is holding it open, so there is nothing for a hand to do. It used to say E / CLOSE GRILLE under a grille
 // hanging off the wall by one screw.
 bool heldOpen()const{return measured||(follow&&opening);}
 std::vector<Dent> dents;   // battered= (Dents.h): how it hangs before anyone touches it. What play adds is Game::doorDents
 int battered=0;   // as the record said it, for writing it back
 bool dentable()const{return leaf==0||leaf==2;}
 bool breakable()const{return swinging&&strength>0&&!entry&&!transfer;}
 // The door's own frame, the one place its orientation is read: `along` runs
 // the span (left..right), `across` through the wall (the wall line is y;
 // swing 1 opens toward +across: +y along X, +x along Y). The frame swaps x and
 // y, a mirror, so a face wound in it must be wound back (mirrored()).
 bool mirrored()const{return alongY;}
 Vec2 local(Vec2 p)const{return alongY?Vec2{p.y,p.x}:p;}
 Vec2 world(float along,float across)const{return alongY?Vec2{across,along}:Vec2{along,across};}
 Point3 world(float along,float across,float height)const{Vec2 p=world(along,across);return {p.x,p.y,height};}
 float along(Vec2 p)const{return alongY?p.y:p.x;}
 float across(Vec2 p)const{return alongY?p.x:p.y;}
 float width()const{return right-left;}
 Vec2 centre()const{return world((left+right)*.5f,y);}
 Vec2 tangent()const{return world(1,0);}
 Vec2 normal()const{return world(0,1);}
 // Within the span, `inset` in from each jamb (negative reaches past them).
 bool spans(Vec2 p,float inset=0)const{float a=along(p);return a>left+inset&&a<right-inset;}
 // The point of the door line nearest p, kept `inset` in from the jambs.
 Vec2 nearestOnLine(Vec2 p,float inset=0)const{return world(std::clamp(along(p),left+inset,std::max(left+inset,right-inset)),y);}
 // A swinging leaf: its hinge, and the unit direction from hinge to latch
 // when `open` (0 shut, 1 a quarter turn toward the swing side).
 Vec2 hinge()const{return world(hingeRight?right:left,y);}
 Vec2 leafAxis(float opened)const{float a=opened*kPi*.5f*swing;return world((hingeRight?-1.f:1.f)*std::cos(a),std::sin(a));}
 // The leaf as it is built, one size for all that touches it (drawn, struck, carrying marks): a
 // swinging leaf stands SwingHeight from its sill, its faces SwingFace off its middle; a lifting
 // slab stands SlabHeight, its outer faces (the hazard band) SlabFace off the wall line, and it
 // rises LiftHeight fully open.
 static constexpr float SwingHeight=2.35f,SwingFace=.046f,SlabHeight=2.48f,SlabFace=.116f,LiftHeight=2.65f;
 // height=: a leaf of another size (0: the two above). Everything that used to say 2.35 asks one of these.
 float tall=0;static constexpr float LeastTall=1.f,MostTall=12.f;
 float swingHeight()const{return tall>0?tall:SwingHeight;}
 float slabHeight()const{return tall>0?tall:SlabHeight;}
 float leafHeight()const{return swinging?swingHeight():slabHeight();}
 float liftHeight()const{return slabHeight()+(LiftHeight-SlabHeight);}
 float headFoot()const{return tall>0?leafHeight()+(swinging?.15f:.02f):2.5f;}   // the underside of what is over it
 float glassHead()const{return swingHeight()-(SwingHeight-GlassHead);}
 // The one transform of the leaf: a point on it at `from` open, carried to where it is at `to`
 // open (a swinging leaf turns about its hinge, a lifting one rises). Whatever rides the leaf (a
 // bullet hole, blood, their facing) is carried by this and nothing else.
 Point3 carry(Point3 p,float from,float to)const{
  if(!swinging)return {p.x,p.y,p.z+(to-from)*liftHeight()};
  const Vec2 h=hinge(),d=carryDirection(Vec2{p.x-h.x,p.y-h.y},from,to);return {h.x+d.x,h.y+d.y,p.z};}
 Vec2 carryDirection(Vec2 v,float from,float to)const{
  if(!swinging)return v;
  const Vec2 a=leafAxis(from),b=leafAxis(to);const float c=a.x*b.x+a.y*b.y,s=a.x*b.y-a.y*b.x;
  return {v.x*c-v.y*s,v.x*s+v.y*c};}
 // Whether p lies on the leaf at `opened` (base: the sill's height), within `slack` of its faces,
 // edges, foot and head.
 bool onLeaf(Point3 p,float base,float opened,float slack=.02f)const{
  if(swinging){const Vec2 h=hinge(),axis=leafAxis(opened),d{p.x-h.x,p.y-h.y};const float a=d.x*axis.x+d.y*axis.y,off=d.y*axis.x-d.x*axis.y;
   return a>-slack&&a<width()+slack&&std::fabs(off)<SwingFace+slack&&p.z>base-slack&&p.z<base+swingHeight()+slack;}
  const float bottom=base+opened*liftHeight(),a=along({p.x,p.y});
  return a>left-slack&&a<right+slack&&std::fabs(across({p.x,p.y})-y)<SlabFace+slack&&p.z>bottom-slack&&p.z<bottom+slabHeight()+slack;}
 // The world box spanning along [a0,a1] and across [c0,c1] (either order).
 void box(float a0,float a1,float c0,float c1,Vec2& lo,Vec2& hi)const{Vec2 p=world(a0,c0),q=world(a1,c1);lo={std::min(p.x,q.x),std::min(p.y,q.y)};hi={std::max(p.x,q.x),std::max(p.y,q.y)};}
};
struct WorldProp {int kind;Vec2 position;float height,footprint,yaw;Vec2 halfSize;float base=0;};
// core: the fraction of the footprint that collides when solid (a tree blocks
// at its trunk, not across its canopy); 1 for ordinary furniture and plant.
// visible=false: a collision-only copy, standing in a neighbouring map for the
// part of a large fixture that crosses the map border.
struct Fixture {int model;Vec2 position;float base,width,depth,height,yaw;bool solid=false;float core=1;bool visible=true;
 // Solid as its mesh's own shape (WalkShapes.h), placed as collision structures: solid is then false.
 bool shaped=false;
 // A chair authored fixed in place (FIXTURE field 14): not turned loose with the others.
 bool anchored=false;
 // FIXTURE fields 15 and 16: the ground's rise per metre east and south under it. The
 // model is sheared to lie along that slope (plants and rocks hug a hillside; trunks stay upright).
 float slopeX=0,slopeY=0;
 // Map format 2 overrides (EntityTraits.h): tint, size, texture, glow, anchoring.
 EntityTraitsRef traits;};
// Bare: a light with no housing (a fire, a lamp head that already has its model).
enum class WorldLightMount { Ceiling, Wall, Bare };
struct WorldLight {
 Vec2 position;float z;
 // Ceiling records retain the original source and fixture placement. For a
 // wall lamp, position/z is the backing centre and yaw points into the room.
 WorldLightMount mount=WorldLightMount::Ceiling;
 float yaw=0,intensity=1,range=12;
 // Colour temperature (K, Planck blackbody) and a green(+)/magenta(-) tint
 // for discharge tubes. 3400 K, 0 is a neutral warm incandescent.
 float kelvin=3400,tint=0;
 // A colour gel (linear RGB filter, each 0..1): red emergency light, green
 // resonance glow, monitor blue. White leaves the blackbody untouched.
 Point3 gel{1,1,1};
 // Linear RGB at unit luminance: Planck's blackbody sampled at 610, 550 and
 // 465 nm, the tint, then the gel. A gel keeps the lamp's brightness (CPU
 // bakes stay scalar) but no channel climbs past 2 (or the bare lamp's own
 // peak), so a saturated blue or red cannot blow out under the shoulder.
 static Point3 tone(float kelvin,float tint,Point3 gel){
  const double lambda[3]={610e-9,550e-9,465e-9},filter[3]={gel.x,gel.y,gel.z};double c[3],bare=0,luma=0,peak=0;
  for(int i=0;i<3;++i){c[i]=1./(std::pow(lambda[i],5.)*(std::exp(1.4388e-2/(lambda[i]*std::max(double(kelvin),800.)))-1.));}
  c[1]*=1.+tint*.35;c[2]*=1.-tint*.1;double y=c[0]*.2126+c[1]*.7152+c[2]*.0722;for(double&v:c)v/=std::max(y,1e-300);
  for(int i=0;i<3;++i){bare=std::max(bare,c[i]);c[i]*=std::clamp(filter[i],0.,1.);luma+=c[i]*(i==0?.2126:i==1?.7152:.0722);peak=std::max(peak,c[i]);}
  double scale=luma>1e-9?std::min(1./luma,std::max(2.,bare)/peak):0.;return {float(c[0]*scale),float(c[1]*scale),float(c[2]*scale)};
 }
 Point3 tone()const{return tone(kelvin,tint,gel);}
 // Switching, mirroring Hazard: lit while (enabledState==0 or its state equals
 // enabledValue) xor invert, and, with a period, inside the on-window. flicker
 // (0..1) adds irregular dropouts: a failing tube or a browned-out circuit.
 StateId enabledState=0;int enabledValue=1;bool invert=false;
 StateId dims=0;   // dims=: burns as bright as this signal is strong (signalStrength), on top of all that
 float period=0,onTime=0,phase=0,flicker=0;
 // A ceiling lamp's housing: -1 is the original square facility lamp; any
 // other fixture model is drawn flush under its mounting surface at this
 // size, turned by yaw (a clinic's recessed fluorescent, say).
 int fitting=-1;float fittingWidth=0,fittingDepth=0,fittingHeight=0;
  bool shadows=true;int prop=-1,propLevel=-1;bool cargoLift=false;int cab=-1; // cab: the LIFT it rides in (-1 the CARGO_LIFT)
 // LIGHT shun=metres: a skin stealer will not set foot this near the lamp while it burns (0: it does not care).
 float shun=0;
 // LIGHT casts=1: whatever moves in front of it throws a real shadow, drawn again every frame. Not cheap: one or two a room.
 // LIGHT rides=name: the lamp of the creature with that name. It goes where the head goes, and out with the creature.
 bool casts=false;std::string rides;
 // A lamp that moves, as far as a Pointer can tell: it goes to it while it burns (LIGHT lure=1).
 float lure=0;
 // The AI on this map whose zone holds the lamp and drives it (AiAgent::lights, the Lights block); -1, none.
 int directed=-1,directedLevel=-1;
 // Power can change while the map runs (Game::lampPower), so renderers keep
 // this lamp out of their baked caches and apply its power every frame.
  bool switchable()const{return enabledState||dims||invert||period>0||flicker>0||prop>=0||cargoLift||directed>=0||!rides.empty();}
 Point3 emitter()const{
  if(mount==WorldLightMount::Wall)return {position.x+std::cos(yaw)*.16f,position.y+std::sin(yaw)*.16f,z};
  return {position.x,position.y,z};
 }
 Point3 shadowTarget()const{auto p=emitter();if(mount==WorldLightMount::Ceiling)p.z-=.04f;return p;}
 float falloff(float squaredDistance)const{
  float radiusSquared=range*range;if(squaredDistance>=radiusSquared)return 0.f;
  float t=1.f-squaredDistance/radiusSquared;
  return intensity*3.2f*t*t/(1.f+squaredDistance*.12f);
 }
 // Beam profile toward `out` (unit, lamp to receiver). A ceiling fitting
 // throws its light down: pools on the floor, scallops on the walls under
 // it, the ceiling only the spill round the housing. A wall lamp lights the
 // room in front of it; a bare light shines every way. scene.frag and
 // shadow.frag mirror this (lampBeam), keyed by beamCode().
 static float smooth01(float x){x=std::clamp(x,0.f,1.f);return x*x*(3.f-2.f*x);}
 float beam(Point3 out)const{
  if(mount==WorldLightMount::Ceiling)return .2f+.8f*smooth01((-out.z-.42f)/.45f);
  if(mount==WorldLightMount::Wall)return .12f+.88f*smooth01((out.x*std::cos(yaw)+out.y*std::sin(yaw)+.25f)/.75f);
  return 1.f;
 }
 // Bounce: the share of this lamp's light its room returns to every face in
 // it, whichever way the face turns. Softer than falloff (the whole lit room
 // is the source) and without the beam. scene.frag mirrors it (lampBounce).
 static constexpr float BounceShare=.2f;
 float bounce(float squaredDistance)const{
  float radiusSquared=range*range;if(squaredDistance>=radiusSquared)return 0.f;
  float t=1.f-squaredDistance/radiusSquared;return intensity*BounceShare*t*t;
 }
 // falloff and beam together; toLamp runs from the receiver to emitter().
 float reach(Point3 toLamp,float squaredDistance)const{
  float f=falloff(squaredDistance);if(f<=0||squaredDistance<1e-6f)return f;
  return f*beam(toLamp*(-1.f/std::sqrt(squaredDistance)));
 }
 // The beam for the GPU lamp record: 1 every way, 2 a ceiling fitting,
 // 4 + yaw (wrapped to 0..2 pi) a wall lamp facing yaw.
 float beamCode()const{
  if(mount==WorldLightMount::Ceiling)return 2.f;
  if(mount==WorldLightMount::Wall){float a=std::fmod(yaw,6.2831853f);return 4.f+(a<0?a+6.2831853f:a);}
  return 1.f;
 }
};
// Outdoor worlds carry one directional light. Direction points toward the
// sun (z up); intensity 0 means no sun. Colour is linear.
struct SunLight {Point3 direction{};float intensity=0,r=1,g=1,b=1;};
// Authored overhead services, with absolute elevations. Kept above standing clearance.
// Materials: 0 service pipe, 1 rusted metal, 2 panel steel, 3 yellow steel,
// 4 red steel, 5 pale steel, 6 dark finish. An explicit endZ
// supplies equipment/bracing geometry without automatic ceiling hangers.
struct PipeRun {Vec2 start,end;float z,radius,endZ=-999;int material=0;};
// An electrical lead (LEAD record, kit::lead): a cable plugged in at `anchor`
// (a cabinet's terminals, a machine's posts) whose far end is clipped to the
// carryable prop this map's clutter spawn `prop` becomes, at `offset` in the
// prop's own frame (x across its width, y its depth, z up from its base); or
// tied to the fixed point `end` (prop<0); or already torn (`loose`: it hangs
// from its anchor, its tail toward `end`). `length` is the cable's own, so the
// slack is what it has over the span. The clip tears when the prop pulls past
// length+TearMargin, leaves the map or breaks: a `live` lead arcs as it goes,
// and tearing sets `state`. Absolute heights; material is a PipeRun finish
// (0-6) or a cable's insulation: 7 black, 8 red.
// A test lead (kit::testLead, LEAD's panel|socket|terminal) has a plug at each end. Its
// `anchor` is a socket on the instrument fixture `panel` (socketPort, from leadPorts()) and
// `socket` the way the plug and its boot hold the cable out of it; `lamp` is the panel's
// pilot, a light that dies when any lead on the panel tears. Its `offset` is the terminal
// post terminalPort on its prop, and `terminal` the post's axis (the prop's frame). The plug
// there is a right-angle banana plug: its pin down the post, its head PlugHead above the post's
// top and its boot leaving level, swivelled round the post toward where the cable runs, so it
// turns with the prop; torn, it stays on the cable's end and swings with its weight. Zero
// socket or terminal: a bare post or clip, as before.
// A free physics chain (CHAIN record, kit::chain) is the same Verlet cable with
// `chain` set: no plugs or circuit. It hangs from `anchor`, or when `creature`
// is a CREATURE spawn index (>=0) from that creature's live body at `offset` in
// its facing frame (x right, y forward, z up from its feet) — the same axes the
// enemy mesh uses. `loose` is always true for a chain.
struct Lead {Point3 anchor{},end{},offset{};int prop=-1;bool loose=false;float length=1,radius=.006f;int material=7;bool live=false;StateId state=0,lit=0;   // lit=: it glows along its length while this is on
 Point3 socket{},terminal{};int panel=-1,socketPort=-1,terminalPort=-1,lamp=-1;int creature=-1;bool chain=false,bareEnds=false; // bareEnds (ends=bare): no clamp block is drawn where it is tied off
 bool socketed()const{return socket.x!=0||socket.y!=0||socket.z!=0;}bool plugged()const{return terminal.x!=0||terminal.y!=0||terminal.z!=0;}
 static constexpr float TearMargin=.3f,PlugHead=.018f;};
// A joint between props, or a prop and the room (JOINT record; Vectra's Joint, docs/Systems/physics.md):
// `kind` is what it is, `propA` the CLUTTER record (from 0) it holds, `propB` another or -1 for the room
// (a wall, a ceiling, a floor). `at` is where they join (absolute), `to` the far end of a rope, chain,
// spring or rod (on propB, or the point in the room it hangs from); a pulley's ropes run from `at` up over
// `over` and from `to` up over `over2`. `axis` is a hinge's pin or a slider's rail. The rest are its
// options (named fields): limits (degrees for a hinge, metres for a slider, a winch's shortest and
// longest), a ball's cone and twist (degrees), a spring's stiffness (Hz) and damping, a motor (speed or
// servo: speed, force, target), what snaps it (newtons; 0 never), and how it is drawn (`radius`).
// The pose its props stand in when the map is laid out is its rest.
enum class PropJointKind:std::uint8_t {Hinge,Ball,Slider,Weld,Rope,Chain,Spring,Distance,Pulley,Winch};
struct PropJoint {
 PropJointKind kind=PropJointKind::Rope;int propA=-1,propB=-1;
 Point3 at{},to{},axis{0,0,1},over{},over2{};
 float length=0;                     // rope, chain, spring, rod, winch: its length (0: as laid out); pulley: both ropes'
 bool limited=false;float lower=0,upper=0;
 float cone=-1,cone2=-1,twist=-1;    // ball: the cone either way and the twist either way (degrees; < 0 free)
 float hertz=0,damping=.5f;          // spring: stiffness (Hz) and damping ratio; a hinge or slider: a spring to its rest
 int motor=0;float speed=0,force=0,target=0;   // 0 none, 1 speed, 2 servo
StateId drive=0;   // drive=: it turns as fast as this signal is strong
 StateId motorState=0;               // switch=: the motor runs only while this state is set (0: always)
 StateId snapState=0;                // state=: set to 1 when it snaps (or is shot through)
 float breakForce=0,ratio=1,radius=0;
 // friction=: a hinge's (N m about its pin), a slider's (N along its rail) or a ball's (N m): a door nudged stops where it
 // is left. detent=: where a hinge or slider catches (degrees or metres from its rest, up to four), within catch= of it
 // (degrees or metres; < 0: 8 degrees, 2.5 cm), held with at most latch= (N m or N; 0: the detent's spring alone).
 float friction=0;std::array<float,4> detents{};int detentCount=0;float catchRange=-1,latch=0;
 bool rope()const{return kind==PropJointKind::Rope||kind==PropJointKind::Chain||kind==PropJointKind::Spring||kind==PropJointKind::Distance||kind==PropJointKind::Pulley||kind==PropJointKind::Winch;}
};
const char* propJointWord(PropJointKind kind);
bool parsePropJointWord(std::string_view word,PropJointKind& out);
// A joint as it plays (World::jointStates, saved in the physics section): snapped, the length a winch
// has reeled to, what its motor is set to, and what it pulled with last (N, for sounds and the Builder).
struct PropJointState {bool broken=false;float length=-1,target=0,speed=0;bool motorOn=true;float force=0;int hintA=-1,hintB=-1;float brokenAt=-1e9f;};
// A curtain, a strap or a cable (CLOTH; game/Cloth.cpp): beads joined by soft ropes in Vectra, hanging from where the map
// fixes them, pushed by the player, props and shots, and by the wind out under the sky. Absolute heights.
//  curtain: hung from a rail from `at` to `to`, `drop` metres down (0: 1.6 m);
//  strap: hung from `at`, `length` long (0: 1 m), `width` wide (0: 5 cm), turned across `to - at` (or along x);
//  cable: from `at` to `to`, `length` long (0: 1.15 times the span between them); `loose`: its `to` end lies free.
enum class ClothKind:std::uint8_t {Curtain,Strap,Cable};
struct ClothSpec {
 ClothKind kind=ClothKind::Curtain;Point3 at{},to{};
 float drop=0,length=0,width=0,radius=0;   // metres; 0: the kind's own
 float mass=0;                             // kg in all (0: a curtain 0.35 kg a square metre, a strap 0.25 kg, a cable 0.4 kg a metre)
 float stiffness=0;                        // how firmly its links hold (Hz; 0: 30)
 bool loose=false;
 signed char attached=2;                   // what its fixed ends take before they let go (EntityTraits.h attached; 0 never lets go)
 float folds=-1;                            // a curtain's: how deep it hangs in folds, metres (-1: 3 cm; 0: flat as a board)
 signed char burns=-1;                    // 1 or 0; -1: a curtain and a strap do, a cable does not
 bool alight=false;                        // burning from the bottom when the map opens
 bool flammable()const{return burns<0?kind!=ClothKind::Cable:burns>0;}
};
const char* clothWord(ClothKind kind);
bool parseClothWord(std::string_view word,ClothKind& out);
// An empty suit hung by its hood from a hook (absolute), its front toward `facing`. Game
// hangs the hazmat ragdoll from it (Ragdoll::hang): limp, swaying when brushed or shot.
struct HungSuit {Point3 hook{};float facing=0;};
// Where test leads connect, by model: an instrument's sockets, a cell's terminal posts, a
// panel's pilot lens ("lamp"). In the model's own frame at its catalog size (x across its
// width, y its depth, z up from its base); `out` is the way a seated plug leaves the port.
struct LeadPort {int model;std::string_view name;Point3 at,out;};
std::span<const LeadPort> leadPorts();
int leadPort(int model,std::string_view name);
// A port on fixture `f` in the world, the fixture's base standing on `floor`; `out` gets its way out.
Point3 fixturePort(const Fixture& f,const LeadPort& port,float floor,Point3* out=nullptr);
// A port on a prop spawned at `width` x `depth` x `height`, in the prop's frame (a lead's offset).
Point3 propPort(int model,float width,float depth,float height,const LeadPort& port);
// A lead's cable as simulated: verlet points from the anchor out (transient,
// re-hung on load) and whether its clip has torn (saved). tornAt is the game
// time it tore (its sparks), clutter the prop's last index in its chunk list,
// plugUp the axis of the post a seated plug stands on (zero off its post).
// `anchorOverride` / `liveAnchor`: a creature-hung chain's moving mount; when set,
// Verlet pins to `liveAnchor` instead of the authored Lead::anchor.
struct LeadRope {std::vector<Point3> points,previous;bool torn=false,sleeping=false;float rest=0,tornAt=-1e9f;int clutter=-1;Point3 plugUp{};bool anchorOverride=false;Point3 liveAnchor{};};
// A test lead's right-angle plug at its cable's far end, as drawn: the tip its pin stands out of,
// the axis up its body (the pin down it) and the way its boot leaves toward the cable. Seated, on
// its post; torn, on the cable's end, hanging pin down, and laid on its side as the end comes to
// rest on `support` (the height under it), lifted so no part of it sinks into what it lies on.
struct LeadPlug {Point3 tip{},up{},side{};};
LeadPlug leadPlug(const Lead& l,const LeadRope& r,float support);
// The lowest point of that plug: its pin, moulded body and boot about the lead's `radius`.
float leadPlugLowest(const LeadPlug& p,float radius);
// The prop a lead is clipped to, as its cable meets it: the prop's box (centre,
// unit axes, half sizes). The cable stays out of it and leaves the clip outward
// through the face the clip is on, held off it as a plug's boot holds a lead.
struct LeadBody {Point3 centre{},axis[3]{};float half[3]{};};
// A lead's cable as it is drawn: the Catmull-Rom curve through its points, `t` (0-1) of the
// way along the piece from point k to point k+1.
inline Point3 leadCurve(const std::vector<Point3>& p,size_t k,float t){const size_t n=p.size();const auto&p0=p[k?k-1:0];const auto&p1=p[k];const auto&p2=p[std::min(k+1,n-1)];const auto&p3=p[std::min(k+2,n-1)];const float t2=t*t,t3=t2*t;
 return p0*(-.5f*t3+t2-.5f*t)+p1*(1.5f*t3-2.5f*t2+1)+p2*(-1.5f*t3+2*t2+.5f*t)+p3*(.5f*t3-.5f*t2);}
// How deep `p` lies inside the body's box (0 or less: outside it).
inline float leadBodyDepth(const LeadBody& b,Point3 p){const auto d=p-b.centre;float least=1e9f;for(int j=0;j<3;++j)least=std::min(least,b.half[j]-std::fabs(d.x*b.axis[j].x+d.y*b.axis[j].y+d.z*b.axis[j].z));return least;}
// The body as its cable meets it at `clip`: the face the clip is on (the one it lies nearest,
// as a share of the box; `face` gets its axis, `side` -1 or 1 which end) is brought down to
// the clip's own level, as for a plug on a lid below the top of the prop's box. The cable may
// lie at the level it is plugged in at, never below it.
inline LeadBody leadBodyAtClip(LeadBody b,Point3 clip,int* face=nullptr,float* side=nullptr){
 const auto d=clip-b.centre;int f=2;float most=-1,s=1,q=0;
 for(int j=0;j<3;++j){const float v=d.x*b.axis[j].x+d.y*b.axis[j].y+d.z*b.axis[j].z,share=std::fabs(v)/std::max(b.half[j],1e-3f);if(share>most){most=share;f=j;s=v<0?-1.f:1.f;q=std::fabs(v);}}
 if(q<b.half[f]){const float cut=(b.half[f]-q)*.5f;b.half[f]-=cut;b.centre=b.centre-b.axis[f]*(s*cut);}
 if(face)*face=f;if(side)*side=s;return b;}
// A torn live lead's arcing, by seconds since it tore: the zap, then the
// crackles of the lead_arc clip it plays (measured from its envelope), then it
// is dead. The sparks and the sound keep time together. 1 the zap, .6 a spit.
// `since` gets the seconds into the burst under way.
inline float leadArc(float age,float* since=nullptr){constexpr float bursts[][2]={{0,.26f},{.40f,.52f},{.60f,1.12f},{1.30f,1.52f},{1.60f,1.68f},{1.90f,1.98f},{2.15f,2.28f},{2.45f,2.52f}};
 for(const auto& b:bursts)if(age>=b[0]&&age<b[1]){if(since)*since=age-b[0];return b[0]==0?1.f:.6f;}return 0.f;}
// scale and health (0 = the kind's default) make variants and bosses. A
// non-zero wakeState keeps the creature dormant and deaf until that state is
// set: patients on their beds, a nest that wakes when the lights fail.
// A non-zero hunter makes it a recurring animal under that name: it cannot be
// killed, below its retreat threshold it runs, and once out of sight and away
// it is gone and the hunter state counts one more escape. Every spawn sharing
// the name is the same animal: when one wakes, any other still about leaves.
// prey: an actor on its own map (track index) it comes out for and takes first.
struct CreatureSpawn {CreatureKind kind;Vec2 position;float z=-999;float scale=1,health=0;StateId wakeState=0;StateId hunter=0;int prey=-1;EntityTraitsRef traits;};
// respawn: seconds until it lies there again once taken; 0 never.
struct PickupSpawn {Vec2 position;PickupKind kind;float z=-999;float respawn=0;StateId item=0;};   // item: which one, for a Good (Goods.h)
// glaze: how a glass pane looks; cracks: star cracks it already carries when the map loads (a
// pre-cracked pane, World::loadAuthoredMap). BREAKABLE named fields glaze= and cracked=.
enum class Glaze:std::uint8_t {Clear,Dirty,Tinted,Frosted,Wired,Block,Diamond,Roundel,Honeycomb,Stained,Count};
struct Breakable {float x1=0,y1=0,x2=0,y2=0,bottom=0,top=0;int material=17;float health=0;bool holds=false;StateId state=0,trigger=0;int fixture=-1;unsigned part=0;Glaze glaze=Glaze::Clear;std::uint8_t cracks=0;int glass=-1;};
struct ShotTrace {int blocking=-1;std::array<int,2> passed{-1,-1};std::array<float,2> passedAt{1,1};std::array<Point3,2> passedNormal{};};
inline constexpr int ClutterModelKind=7;
struct ClutterSpawn {int kind;Vec2 position;float z=-999,yaw=0;int model=-1;float width=0,depth=0,height=0,pitch=0,roll=0;StateId breakState=0;EntityTraitsRef traits;bool stock=false;};   // stock: a MACHINE's, and not out of it yet
// One authored liquid basin controls the bed, physics surface and drawn mesh.
// murk: 0 the plant's clear coolant, up to 1 for standing water in the dark (a
// pool in a cold store reads as still and black, not as a lit swimming bath).
// The rest is taste. clarity: metres you can see through it, 0 for whatever the murk says. colour: 0xRRGGBB it goes with
// depth, -1 for coolant teal (or ditch, if murky). waves: how much it moves when nobody touches it. foam: scum at the edges.
// current, heading: metres a second it runs at and which way (radians, 0 east, a quarter turn south). It takes you with it.
struct WaterVolume {float x1,y1,x2,y2,bed,surface;float murk=0;float clarity=0;int colour=-1;float waves=1,foam=1;float current=0,heading=0;
 // tank=yes: it has a floor of its own, at `bed`, and what is under that is somebody else's room. No banks, no slope down
 // to it, and nothing holding it up but what the map builds there.
 bool tank=false;
 bool over(float x,float y)const{return x>=x1&&x<x2&&y>=y1&&y<y2;}
 bool reaches(float z)const{return !tank||z>=bed-.05f;}   // does the water at height z have anything to do with this one
 float sight()const{return clarity>0?clarity:9.f*std::pow(.039f,murk);}};   // 9 m clear, 35 cm at murk 1
// A room with air in it, down where there should be none (ZONE dry=yes). Everything about the water asks where it is, and in
// here the answer is nowhere, until somebody lets it in: `fill` 0 dry, 1 gone, driven by the state `flood` (Game::updateDry).
// Straight under an open one the air holds the water down: a hole in the floor is a moon pool, and you climb out of it.
struct DryRoom {
 static constexpr float Lip=.15f;   // the pool stands this far under the floor
 float x1,y1,x2,y2,bottom,top;StateId flood=0;float seconds=20;float fill=0;bool moving=false;StateId full=0;float ripples=1;
 bool over(float x,float y)const{return x>=x1&&x<x2&&y>=y1&&y<y2;}
 bool holds(float x,float y,float z)const{return over(x,y)&&z>=bottom-.05f&&z<top;}
 bool gone()const{return fill>=1;}
 float level()const{return fill<=0?bottom-Lip:bottom-Lip+(top-bottom+Lip)*std::min(fill,1.f);}};
// A film of water lying on the floor (5 cm deep or less, its surface at or above `ground`, the map's ground floor): no
// basin to give it an edge, so the renderers draw it as a puddle in the floor's wetness, never as a flat sheet.
inline bool waterFilm(const WaterVolume& v,float ground){return v.surface>ground-.02f&&v.surface-v.bed<=.05f;}
// An authored wet patch (WET record, kit::wet): the floor in it is wet by `amount` (0-1), with
// puddles in its low spots when `puddle`; `round` takes the circle inside the box. The renderers'
// wetness mask (renderer/Wetness.h) adds it to the wet the map's water and leaks leave.
struct WetPatch {float x1,y1,x2,y2,amount=1;bool puddle=false,round=false;};
// What a floor remembers (WEAR record): a stroke `width` metres wide from one end to the other, or a round patch when
// both ends are one point. Dust is pale and dull, Polish is where feet go every day, Oil is dark and slick. Floors
// already gather dust along their walls and a polish at their doors; this is for what only the author knows.
// A mark with heights is on a wall (or a ceiling, or a crate): a stroke through the air a hand's width off the face.
struct WearMark {enum Kind {Dust,Polish,Oil,Decay,Crack,Dirt,Rust,Damp,Kinds};static constexpr int Limit=512;static constexpr float NoHeight=-1e4f;
 int kind=Dust;float x1=0,y1=0,x2=0,y2=0,width=1,amount=1,z1=NoHeight,z2=NoHeight;bool raised()const{return z1>-1e3f;}
 bool roots=false;};   // made by a plant (FIXTURE rooted=1), not by a record: it goes where the plant goes
// Content specifies emitters; rendering does not decide their positions from chunk IDs.
// What an emitter gives off (EMITTER record; renderer/Particles.cpp). Plume is the old record's puff:
// steam indoors, smoke under the open sky. Sparks are thrown as showers by the electric system
// (Game::electricScene), so they bounce off the room and light it.
enum class ParticleKind:std::uint8_t {Plume,Smoke,Steam,Sparks,Dust,Debris,Drips,Spray,Fire,Toxic,ArcGlow,Wind,Count};
// `count` puffs in the air at once, each living 1/rate seconds, leaving at `radius` and swelling by
// `growth`, carried drift x, drift y and rise metres over its life. Sparks: a shower every 1/rate s of
// `count` sparks thrown along the drift. Dust and Toxic fill a box (drift its half sizes, rise its
// height); Fire's radius is its half width and growth its flames' height. strength: how thick or bright.
// Wind is air on the move (game/Smoke.cpp): the drift and rise are which way and how far it reaches, radius its half
// width at the mouth, growth how much wider by the end (under 0: an extractor, whose drift points INTO it and which
// swallows what gets there), strength its speed (1 is 2.5 m/s). It pushes smoke, leans flames and stirs cloth.
// Switched like a HAZARD: a state gate and a timed window.
struct ParticleEmitter {Vec2 position;float z;Vec2 drift;float rise=1.05f,rate=.55f,radius=.07f,growth=.2f;int count=7;
 ParticleKind kind=ParticleKind::Plume;float strength=1;StateId enabledFlag=0;int enabledValue=1;bool invertFlag=false;float period=0,onTime=0,phase=0;
 // Open at game time t by its timed window alone (the state gate is the game's to read).
 bool window(float t)const{return period<=0||std::fmod(std::fmod(t+phase,period)+period,period)<onTime;}};
inline bool validParticleEmitter(const ParticleEmitter& e){
 const bool old=e.kind==ParticleKind::Plume;
 return e.kind<ParticleKind::Count&&e.rate>0&&e.rate<=5&&e.radius>0&&e.radius<=3&&e.growth>=(old?0.f:-3.f)&&e.growth<=5&&e.count>=1&&e.count<=(old?32:64)&&
        e.rise>=(old?0.f:-20.f)&&e.rise<=20&&std::fabs(e.drift.x)<=20&&std::fabs(e.drift.y)<=20&&e.strength>0&&e.strength<=4&&e.period>=0&&e.onTime>=0&&(e.period<=0||e.onTime<=e.period);}
struct Hazard {
 enum class Kind {Electricity,Steam,Crusher,Toxic,Fire,FallingDebris,Pressure,Anomaly};
 Kind kind=Kind::Electricity;float x1=0,y1=0,x2=0,y2=0,bottom=-100,top=100,damagePerSecond=0;
 std::uint32_t enabledFlag=0;int enabledValue=1;bool invertFlag=false;
 float period=0,onTime=0,phase=0;
};
// What a readable thing is read on. A screen is one of the plant's computers;
// the rest is paper, read in the hand: a typed letter or printout, a note or
// log book in pen, a sticky note in marker.
enum class Readable { Screen, Letter, Note, Sticky };
struct Terminal {Vec2 position;const char* title;const char* line1;const char* line2;float z=0;bool control=false;int reactorAction=0;StateId activateState=0;bool toggleState=false;float yaw=kPi;StateId requireState=0;
 // Paper lies on its bench, or is taped to the wall it faces.
 Readable readable=Readable::Screen;bool taped=false;float surface=-1;
 bool paper()const{return readable!=Readable::Screen;}
 // Paper that brings its own bench (not taped up, not lying on a desk).
 bool paperOnBench()const{return paper()&&!taped&&surface<0;}
 const char* prompt="";bool desk=false;const char* info="";};   // info: what it tells you when it will not work yet. prompt: what using it does, after the key ("PATCH CAMERAS TO HANDSET"); empty for the usual words
struct CargoLift {
 float x1=0,y1=0,x2=0,y2=0,lower=0,upper=0,speed=1.f;
 StateId callState=0,releaseState=0,positionState=0,downState=0,arrivedState=0,descendedState=0;
};
// A LIFT (Elevator.cpp): a car between the floors beside it. The record is a footprint and, if the author cares, a look,
// stops, sides and words; the rest is found when the map is built. Any number to a map.
struct ElevatorBox {float x1=0,y1=0,x2=0,y2=0,bottom=0,top=0;bool mesh=false;};
struct Elevator {
 // The first five are one square car in different clothes. The rest share nothing but the buttons: each has its own frame,
 // its own gate and its own way up the building (renderer/SceneLiftLooks.inc).
 enum Look {Cage,Mine,Freight,Passenger,Platform,Scissor,Slab,Birdcage,Lantern,Screw,Grown,LookCount};
 bool fine()const{return look>=Scissor;}
 bool roofless()const{return look==Platform||look==Scissor||look==Slab;}
 bool round()const{return look==Birdcage||look==Lantern;}      // the car's corners are cut off, and nobody stands in them
 bool openwork()const{return look!=Passenger&&look!=Lantern&&look!=Grown;}   // you can see, and shoot, out of it
 float x1=0,y1=0,x2=0,y2=0;
 std::string name,locked;            // its states are <name>_go (set it to a stop, 1 up, to send the car), <name>_at, <name>_mm
 int look=Cage,shaft=-1,wall=-1;     // shaft: 0 posts, 1 mesh, 2 walls; -1 the look's own. wall: the finish of a walled one
 int sides=0,start=1;                // sides: which may open (1 north, 2 east, 4 south, 8 west); 0 works it out
 int weight=-1;                      // the side its counterweight hangs on (Slab), found with the doors
 float speed=0,wait=0,tall=2.4f;     // speed: 0 is what the look does by itself. wait: above 0 it runs by itself, standing this many seconds at each floor
 bool gates=true,lamp=true;
 StateId need=0;                     // dead until this state is set
 std::vector<float> stops;std::vector<std::string> floors;
 // Found by World::raiseElevators, and where it is now.
 std::vector<std::uint8_t> open;StateId position=0,going=0,arrived=0;
 float z=0,doors=1,moving=0,stood=0;int heading=1;
 bool over(float x,float y)const{return x>=x1&&x<x2&&y>=y1&&y<y2;}
 float jamb(int side)const;float gateHeight()const;
 ElevatorBox sideBox(int side,float from,float to,float inset,float bottom,float top)const;
 Vec2 landing(int side,float out)const;Vec2 outward(int side)const;
 int stopAt(float height,float slack)const;bool gateOpen(size_t stop)const;std::uint8_t usedSides()const;
 void boxes(std::vector<ElevatorBox>& out)const;
};
struct Compactor {float x1,y1,x2,y2,bed,raised,period=9;StateId stopState=0;};
// Shapes other than a box are drawn as their true geometry inside x1..top,
// non-solid; PRIM records give them collision-proxy boxes (Primitives.h).
// `facing` is the quarter turn they rise or open toward: 0 +y, 1 +x, 2 -y, 3 -x.
// Past ShapeRoundel the shapes are the engine's own (a STRUCT record cannot name them): a breach's broken
// lip and foot (a box whose lower, or upper, edge slopes by `skew` from u -half to u +half), a broken
// chunk (the box's corners pulled in at random), and a rod on the slant across its box (rebar).
// From ShapeWedge on they are PRIM kinds again (a STRUCT may name them): a gable wedge, a cone, a
// pyramid, a spiral stair (skew: -1 winds it clockwise), a culvert, a buttress, a bevelled block,
// an octagonal prism and a curved wall (skew: the culvert's shell or the wall's thickness, 0 the default).
enum StructureShape:std::uint8_t {ShapeBox,ShapeRamp,ShapeColumn,ShapeArch,ShapeVault,ShapeDome,ShapeStrut,ShapeRoundel,ShapeLip,ShapeFoot,ShapeShard,ShapeRod,
 ShapeWedge,ShapeCone,ShapePyramid,ShapeSpiral,ShapeCulvert,ShapeButtress,ShapeChamfer,ShapeOctagon,ShapeArcWall,
 ShapeOverhang,ShapeTilt,ShapeTower,ShapeCorner};
inline constexpr int LastShape=ShapeCorner;
// The shapes a STRUCT record may name: the box, the PRIM shapes, not a breach's broken pieces.
inline bool authoredShape(int shape){return (shape>=ShapeBox&&shape<=ShapeRoundel)||(shape>=ShapeWedge&&shape<=LastShape);}
// topFinish: a named walking face (STAIR tread=, LAYER deck=) split off the top 4 cm once the map
// is built and grounded (World::splitFinishes). trim, trimWidth: a flooring's edge band (STRUCT
// trim=, trimwidth=), split off its sides the same way, so on terrain every piece keeps one height.
struct Structure {float x1,y1,x2,y2,bottom,top;bool rail=false;int material=0;bool solid=true;std::uint8_t shape=ShapeBox,facing=0,layerSurface=0;bool finishedRail=false;int topFinish=-1,trim=-1;float trimWidth=0;bool fixedHeight=false;
 // drape: a flooring laid on the land that follows it (STRUCT drape=1): drawn over the ground, walked on as the ground.
 bool drape=false;
 float skew=0;
 // turn: degrees the material's texture is turned on every face (STRUCT and PRIM turn=, a stair's
 // treadturn=, a deck's deckturn=); topTurn: the turn of the walking face split off as topFinish.
 float turn=0,topTurn=0;
 // placed: part of something at an angle or on a mover (Machinery.h): its own box is where it was drawn, not where it is.
 bool placed=false;
 // glass= on a STRUCT of glass, and a pane's own: 0xRRGGBB it is coloured, -1 clear.
 int glass=-1;
 // glaze= on a STRUCT or PRIM of glass: leaded, or block (LeadedGlass.h). The plain kinds are a pane's business.
 Glaze glaze=Glaze::Clear;
 // What the newest shapes know about themselves, besides skew. ShapeTilt: skew is the rise along its facing and shapeB
 // the rise across it, metres. ShapeTower: skew its thickness, then its top, waist and foot as shares of its width, and
 // how many degrees of it there are. Nought is always "as it comes".
 float shapeB=0,shapeC=0,shapeD=0,shapeE=0;};
// The true surface of what collides as steps: a ramp's, or a tilted slab's top. Loose things rest on this and not on the steps.
struct TrueSlope {float height=0,east=0,south=0,thick=1e9f;};   // metres up a metre along; how much slab is under it
inline bool slopedShape(const Structure& s){return s.shape==ShapeRamp||s.shape==ShapeTilt;}
inline bool trueSlope(const Structure& s,float x,float y,TrueSlope& out){
 if(x<s.x1||x>s.x2||y<s.y1||y>s.y2)return false;
 const int f=s.facing&3;const bool ns=f==0||f==2;const float run=ns?s.y2-s.y1:s.x2-s.x1,wide=ns?s.x2-s.x1:s.y2-s.y1;if(run<=1e-3f||wide<=1e-3f)return false;
 const Vec2 up=f==0?Vec2{0,1}:f==1?Vec2{1,0}:f==2?Vec2{0,-1}:Vec2{-1,0},side{up.y,-up.x};
 const bool tilt=s.shape==ShapeTilt;const float a=tilt?s.skew:s.top-s.bottom,b=tilt?s.shapeB:0.f;
 const float dx=x-(s.x1+s.x2)*.5f,dy=y-(s.y1+s.y2)*.5f,v=(dx*up.x+dy*up.y)/run,u=(dx*side.x+dy*side.y)/wide;
 out.height=(tilt?s.top-(std::fabs(a)+std::fabs(b))*.5f:(s.top+s.bottom)*.5f)+a*v+b*u;
 out.east=up.x*a/run+side.x*b/wide;out.south=up.y*a/run+side.y*b/wide;out.thick=tilt?s.top-s.bottom-std::fabs(a)-std::fabs(b):1e9f;return true;
}
// The PRIM options only the newest shapes read (FORMAT|2 named fields): tilt= and lean= in degrees, top= waist= foot= as
// shares of the width, arc= in degrees. fixed=: at the height it says, whatever the land does under it.
struct PrimMore {float tilt=0,lean=0,top=1,waist=0,foot=1,arc=360;bool fixed=false;bool operator==(const PrimMore&)const=default;};
// A structure that only collides: the solid core of something drawn in finer
// pieces (a steel column's flanges and web), never rendered.
inline constexpr int CollisionProxyMaterial=30;
// A finish a STAIR or balcony may name (tread=, deck=...): a structure material the renderer draws as a plain box.
// Debug (prototype) materials 54-80: flat grid colours, checkers, water and the trigger, invisible-wall, no-entry and
// death-volume symbols, for blocking out a room before its art (tools/library/debug_materials.py). They draw as finishes.
inline constexpr int FirstDebugMaterial=54,DebugMaterials=27;
inline bool debugMaterial(int m){return m>=FirstDebugMaterial&&m<FirstDebugMaterial+DebugMaterials;}
// MATERIAL records: a built-in finish someone has repainted. Slots 200-247 are theirs to use wherever a structure
// material number goes.
inline constexpr int FirstMadeMaterial=200,MadeMaterials=48;
inline bool madeMaterialSlot(int m){return m>=FirstMadeMaterial&&m<FirstMadeMaterial+MadeMaterials;}
inline bool plainFinishAllowed(int m){return (m>=0&&m<=51&&m!=1&&m!=4&&m!=6&&m!=9&&m!=17&&m!=CollisionProxyMaterial)||debugMaterial(m);}
inline bool finishMaterialAllowed(int m){return plainFinishAllowed(m)||madeMaterialSlot(m);}
// Chain-link mesh (STRUCT material 52): it stops a body, but light, sight, sound and rounds pass
// through it, as they pass glass.
inline constexpr int ChainLinkMaterial=52;
// Structures that light, sight and rounds pass through: glass (17) and chain-link mesh.
// A light shaft (STRUCT material 53): a god ray, drawn as soft glowing cards slanting through its box; it
// stops nothing and casts no shadow (the Block tool places it: pick material 53 and drag its box).
inline constexpr int LightShaftMaterial=53;
inline bool seeThroughMaterial(int material){return material==17||material==ChainLinkMaterial||material==LightShaftMaterial;}
// Terrain source points are one-metre solid/air voxels, Minecraft-style.
// Surface Nets removes the cube faces and emits the engine-native low-poly skin;
// collision queries the same voxel density field.
// Blood, soot and paint laid on a surface. It is a skin, not a slab: it hides nothing and stops nothing. Splashes on
// walls were counted as solid once, so the wall behind them was thrown away and you looked out through the stain.
inline bool paintSkin(const Structure& s){return (s.material==16||s.material==14||s.material==13)&&(s.x2-s.x1<.04f||s.y2-s.y1<.04f||s.top-s.bottom<.04f);}
struct TerrainVertex {float x=0,y=0,z=0,u=0,v=0;};
// Shared terrain material IDs, independent of campaign/custom world identity.
enum TerrainMaterial : std::uint8_t { TerrainSoil, TerrainRock, TerrainCave }; // TerrainCave: a sample a CAVE record changed (CaveField.h)
struct TerrainTriangle {TerrainVertex a,b,c;std::uint8_t material=TerrainSoil;};
struct Span {float floor,ceiling;uint16_t flags=0;};
using MapRows = std::array<std::string_view,24>;
struct MapLayer {
    std::string_view name;
    float elevation,thickness;
    MapRows rows;
    // Balcony finishes (LAYER deck=, edge=, railing=; structure materials, -1 the default look).
    int deck=-1,edge=-1,railing=-1;
    float deckTurn=0; // LAYER deckturn=: degrees the deck's walking face is turned
};
struct Staircase {
    float x1,y1,x2,y2,bottom,top;
    int steps;
    bool alongY,ascending;
    bool openUnderside=false;
    float treadThickness=.12f;
    bool sideRails=false;
    // Finishes (STAIR tread=, riser=, stringer=; structure materials, -1 the default look).
    int tread=-1,riser=-1,stringer=-1;
    // STAIR treadturn=: degrees the tread's material is turned (planks across or along the flight).
    float treadTurn=0;
};

// Shared geometry records for built-in and runtime-authored maps. Loading these
// records never changes the world's campaign identity. CustomCampaign parses
// the editor's .txt payload into the same representation.
struct AuthoredLayerData {
    std::string name;
    float elevation=0,thickness=0;
    std::array<std::string,24> rows{};
    int deck=-1,edge=-1,railing=-1; // LAYER deck=, edge=, railing= (MapLayer)
    float deckTurn=0; // LAYER deckturn=
};
struct AuthoredTerminalData {
    Vec2 position{};
    std::string title,line1,line2;
    float z=0;
    bool control=false;
    int reactorAction=0;
    StateId activateState=0;
    bool toggleState=false;
    StateId requireState=0;
    float yaw=kPi;
    Readable readable=Readable::Screen;
    // Paper only: taped to the wall it faces at an absolute height, instead of
    // lying on its bench.
    bool taped=false;
    // Paper only: lying on furniture already there (a desk) whose top is this
    // far above the floor; -1 gives the sheet a bench of its own.
    float surface=-1;
    std::string prompt; // what using it does (TERMINAL prompt=); empty for the usual words
    std::string info;   // TERMINAL info=: said as an info line when it is tried before it can work
    bool desk=false;    // TERMINAL desk=1: a records computer on its own steel desk (a bare screen when z says it sits on something)
};
// A picture a sign carries (SIGN_ART record): ARGB, at most 256 on a side.
struct SignPicture {
    int width=0,height=0;
    std::vector<std::uint32_t> pixels;
};
// z is the bottom edge; the sign faces (sin yaw, cos yaw). style, icon and ink
// pick the plate, its symbol and its lettering (renderer/SignArt.h); art names
// a SIGN_ART picture, resolved into picture when the campaign loads.
struct AuthoredSign {
    Vec2 position{};
    float z=0,width=3,height=.9f,yaw=kPi;
    std::string title,subtitle;
    std::uint32_t accent=0xffca994du;
    int style=0,icon=0;
    std::uint32_t ink=0;
    std::string art;
    std::shared_ptr<const SignPicture> picture;
};
// A named region of a map (HUD location label). The first zone containing
// the player wins; maps without zones show the map name. A zone with a title
// announces a major area: the first time the player enters it the title
// card fades in across the top. A title-only zone has no name. A zone that
// sets a haze gives its box its own air (World::haze); a haze-only zone has
// neither name nor title.
struct AuthoredZone {
    std::string name;
    float x1=0,y1=0,x2=24,y2=24,bottom=-1000,top=1000;
    std::string title;
    Haze haze=EnvironmentHaze;
    // Nothing to breathe in here (ZONE air=none), unless airState is set by then (airwhen=: the pumps are on).
    bool airless=false;StateId airState=0;
    // Kept dry inside a WATER (dry=yes), until the state `flood` is set; then it takes floodSeconds to fill, and as long to pump out.
    bool dry=false;StateId flood=0;float floodSeconds=20;float ripples=1;   // ripples=: how much of the sea's light plays on the walls
   
    StateId full=0;   // full=STATE: how full it is, 0 to 100, kept there for doors and events to read
};
struct AuthoredNavHint {
    Vec2 position{};
    float z=0;
    int hint=0; // 0 Path, 1 Cover — matches ai::NodeHint
};
// Campaign-authored outdoor terrain (TERRAIN, TERRAIN_FLAT, TERRAIN_SCULPT,
// GROUND, HORIZON): TerrainShape and its sampling live in TerrainField.h.
// Surface sets for a map's layer walls, floor and ceiling (-1 keeps the
// legacy choice by chunk index). Structure materials 26-29 and 31-35 are the
// matching box finishes: 26 rock, 27 clinic tile, 28 lab panel, 29 corrugated
// sheet, 31 brick, 32 mine timber, 33 ancient stone, 34 resonance growth,
// 35 crystal (self-lit), 36-38 painted clinic walls with a teal, green or
// maroon dado band at the floor, 39 ward curtain fabric. Material 3, the wall
// finish, follows wallSurface.
enum Surface:int {SurfaceDefault=-1,SurfaceConcrete,SurfacePressure,SurfaceBrick,SurfaceClinicTile,SurfaceLabPanel,SurfaceRock,SurfaceCorrugated,SurfaceOfficePlaster,SurfaceMineTimber,SurfaceStone,SurfacePaintedTeal,SurfacePaintedGreen,SurfacePaintedMaroon,
 // The first chapter's own floors and walls, which used to be looked up by map number.
 SurfaceFoundry,SurfaceWorks,SurfaceGantry,SurfaceService,SurfaceCount};
// Where the lights are truly out: inside an active zone the light floor, haze
// and exposure lift go to black, the flashlight dies (jamFlashlight) and the
// muzzle flash is the only light. Active while (state==0 or its state equals
// value) xor invert.
struct DarkZone {float x1=0,y1=0,x2=24,y2=24,bottom=-1000,top=1000;StateId state=0;int value=1;bool invert=false;bool jamFlashlight=true;
 float darkVision=-1; /* DARK dark_vision=: the map's own below zero */};
// A heavy crate the player can shove: it slides along the axis it was pushed
// until something stops it, and comes to rest on a floor cell's centre. z is
// the floor it stands on; it is a solid box of side `size` you can climb onto.
struct PushCrate {Vec2 position{};float z=0,size=1.f;Vec2 home{},slide{},target{};};
// A floor plate a crate can be slid onto: its state is 1 while a crate rests there.
struct CratePlate {Vec2 position{};StateId state=0;};
// An ash storm cycle for a whole campaign (STORM record): calm, a warning, the
// storm itself, then calm again. Out in the open during the storm the player
// takes `damage` a second; `ambientAsh` (0-1) is the ash that falls when calm.
struct StormCycle {int calmMs=0,warningMs=0,stormMs=0;float damage=0,ambientAsh=0;bool active()const{return calmMs>0&&stormMs>0;}};
// A roof the storm cannot reach (SHELTER record), in map metres; on terrain its
// bottom and top are heights above the ground at its centre.
struct Shelter {float x1=0,y1=0,x2=0,y2=0,bottom=-1000,top=1000;};
// A sound placed in the map from the bank (AMBIENT record; audio/SoundBank.h,
// game/Ambience.cpp). A loop is a bed heard within its radius; Random plays the
// sound every..every+spread seconds; OnState plays it once each time the state
// takes the value. A loop or a Random emitter with a state runs only while the
// state has the value. z -999 is a metre and a half over the floor there.
struct AmbientEmitter {
    enum Mode {Loop,Random,OnState};
    Sound sound=Sound::Count;Vec2 position{};float z=-999,gain=1,radius=10;int mode=Loop;float every=8,spread=8;StateId state=0;int value=1;
};
// A shot the player is shown (the Builder's film camera with when= set; Photo.cpp): from one place to another over some
// seconds, when a state turns on. Turns are radians from east toward south, tilts up; zoomTo 0 keeps zoom.
// Something a crew uses (STATION|map|kind|x|y|z|yaw and named fields; Operations.cpp). A med bay puts a downed player back on
// their feet. A socket runs its state off the cell standing in it; a charger fills one. A drop-off takes in what is worth
// something and adds it to its state. A teammate is somebody to practise on when you play alone.
struct Station {
 enum class Kind {MedBay,Socket,Charger,DropOff,Teammate,Store};
 Kind kind=Kind::MedBay;Vec2 position{};float z=0,yaw=0;   // z: metres off the floor, as a FIXTURE's
 std::string name;
 StateId sets=0,takes=0,when=0;   // the state it runs; the only group it takes (0 any); the state it needs before it works
 float seconds=0,radius=0;        // how long it takes; how near is near enough
 int look=-2;                     // its model: -2 its kind's own, -1 none (you built one)
 StateId sells=0;int price=-1;    // Store: the one item that stands here (Goods.h, ITEM_TEXT), and what this shelf asks for it (-1 the usual)
 int character=0,begins=0,again=0;std::string display;   // Teammate: who, 0 fit 1 bleeding 2 down, seconds until it happens again
};
inline constexpr std::array<const char*,6> stationWords{"medbay","socket","charger","dropoff","teammate","store"};
// What a kind looks like when nobody says otherwise: model, width, depth, height.
struct StationLook{int model;float width,depth,height;};
StationLook stationLook(const Station& station);
// Where a cell stands in a socket or a charger, map space.
Point3 stationSeat(const Station& station);
// How strong a signal is, 0 to 1. A state that is plain on (1) is all the way on; anything over that is a percentage. That way
// a switch can work a dimmer and a dial can work a switch, and nobody has to know which one they were given.
inline float signalStrength(int v){return v<=0?0.f:v==1?1.f:v>=100?1.f:float(v)*.01f;}
// A part of a signal (SIGNAL|map|kind|x|y|z|yaw and named fields; Signals.cpp): a small box on a wall that reads some states
// and writes another. The ones with a handle are worked by hand; the two with ears and eyes work themselves.
struct SignalPart {
 enum class Kind {And,Or,Not,Delay,Latch,Counter,Clock,Fade,Level,Button,Switch,Dial,Sound,Light};
 static constexpr int Limit=64,Inputs=4;
 Kind kind=Kind::And;Vec2 position{};float z=1.3f,yaw=0;std::string name;
 std::vector<StateId> in;StateId reset=0,out=0,reads=0;   // reads: the number behind it (a count, how light it is), for whoever wants that
 float seconds=1,rest=1,radius=8;   // rest: a clock's time off. radius: how far a sound sensor listens
 int count=3,level=50,steps=5,start=0;
 int look=-2;                       // its model: -2 its kind's own, -1 none
 std::string prompt;                // what the hand is told, for the ones worked by hand
 bool byHand()const{return kind==Kind::Button||kind==Kind::Switch||kind==Kind::Dial;}
 bool graded()const{return kind==Kind::Dial||kind==Kind::Fade;}
};
inline constexpr std::array<const char*,14> signalWords{"and","or","not","delay","latch","counter","clock","fade","level","button","switch","dial","sound","light"};
struct SignalLook{int model;float width,depth,height;};
SignalLook signalLook(const SignalPart& part);
// The campaign's working day (SHIFT and named fields): a state starts it, a clock runs, and what was brought in is held
// against the quota. Miss it too often and the lost state is set, which is when whatever sleeps on that state wakes up.
struct ShiftRules {
 bool on=false;float seconds=600,chase=150;int quota=100,warnings=3,jobs=2;StateId start=0,counts=0,lost=0,credit=0;std::string called="ORE";   // credit: a shift that makes its quota pays what it brought in, here
};
// What whoever runs the place has to say about it (SHIFT_SAY|when=met|words=...|voice=LINE). Several for one moment take turns.
struct ShiftSay {
 enum class When:unsigned char{Start,Quota,Minute,Met,Missed,Down,Fetch,Lost,Outlast,Over,Spend,Store,Bought,Short,Closed,Done,Late};   // Spend to Closed: the company store. Done, Late: a job
 When when=When::Start;std::string words,voice,sells;   // voice: a recorded take (NpcVoiceClip::line), or nothing and it is only written up. sells: Bought, and only for this item
 static constexpr size_t Limit=64;
};
inline constexpr std::array<const char*,17> shiftSayWords{"start","quota","minute","met","missed","down","fetch","lost","outlast","over","spend","store","bought","short","closed","done","late"};
// Something the supervisor asks for in the middle of a shift (TASK|goal=...|words=...|does=STATE|count=1|pays=15|seconds=75|when=STATE|again=1|voice=LINE).
// It is done when the state reaches count. again: the state is put back to 0 first, for a thing that can be done twice.
struct ShiftJob {std::string goal,words,voice;StateId does=0,when=0;int count=1,pays=10;float seconds=75;bool again=false;static constexpr size_t Limit=32;};
// Somewhere a computer player, a guard or a creature makes up its mind (DECISION|map|id|x|y|z), and the things it can do
// from there (CHOICE|map|id|do|x|y|z|yaw), joined by the id. Decisions.cpp picks; whoever picked does the walking.
struct Decision {
 enum Who:int{Players=1,Guards=2,Creatures=4,Everybody=7};
 std::string id,name;Vec2 position{};float z=0,radius=1.5f,again=20;int who=Everybody;   // again: seconds before the same one stops here to think again
};
struct Choice {
 enum class Do:unsigned char{Walk,Run,Wait,Hide,Look,Leave};   // Wait and Hide go there first. Look stays put. Leave: carries on with whatever it was doing
 enum class Only:unsigned char{Always,Hurt,Fit,Hunting,Calm};
 std::string id;Do what=Do::Walk;Only only=Only::Always;Vec2 position{};float z=0,yaw=0,chance=1,seconds=0;StateId when=0,sets=0;int of=-1;
};
inline constexpr std::array<const char*,6> choiceWords{"walk","run","wait","hide","look","leave"};
inline constexpr std::array<const char*,5> onlyWords{"always","hurt","fit","hunting","calm"};
inline constexpr std::array<const char*,4> whoWords{"everybody","players","guards","creatures"};inline constexpr std::array<int,4> whoBits{7,1,2,4};
void linkChoices(std::vector<Decision>& decisions,std::vector<Choice>& choices);
// Something that comes after you down a duct, a drain, any place with one way to go (CHASE|map|name|creature|state and a
// CHASE_POINT for every bend; game/ai/enemy/Chase.cpp). It cannot lose you and it cannot be lost: it goes along the line
// behind whoever is last on it. slow is its pace once it is `near` behind (under yours, so keep moving), fast from `far` on.
struct Chase {
 std::string name,creature;StateId state=0,done=0;float slow=1.42f,fast=3.4f,close=2.4f,wide=8,hurts=45;bool breaks=false;std::vector<Point3> path;
 float length()const;
 // The place `along` metres in, and which way the line runs there, the corners rounded over a body's length.
 Point3 at(float along)const,heading(float along)const;
 float nearest(Point3 p,float* off=nullptr)const;   // how far along the closest place to p is, and how far p is off it
};
struct ShotCamera {std::string name;Point3 from{},to{};float fromTurn=0,fromTilt=0,toTurn=0,toTilt=0,seconds=3,zoom=1,zoomTo=0;StateId when=0;bool bars=true,claire=false;};
// A window wall (GLAZING|map|x1|y1|x2|y2|bottom|top, then named fields; Openings.cpp): the box of
// wall it opens, running along its longer side; `bottom` is its floor and `top` how high the wall
// it fills goes. It cuts that wall (wall tiles and wall boxes) from the sill to the head, builds the
// wall back below the sill and above the head where it cut tiles (infill), and stands a frame in
// the middle of the wall's thickness: a mullion between bays, a transom between rows, a door bay
// open to the floor if one is asked for, and a pane in every gap. Pane kinds, one letter each:
// c clear, d dirty, t tinted, f frosted, w wired (holds), m chain-link mesh, e empty, x pre-cracked;
// in order bay by bay along the wall, each bay bottom to top.
struct Glazing {
    float x1=0,y1=0,x2=0,y2=0,bottom=0,top=0;
    int columns=0;float spacing=1.2f;int rows=1;
    float sill=.45f,head=2.6f,frame=.06f,depth=.12f;
    int look=20;                 // the frame's STRUCT material: 20 aluminium, 12 painted metal, 51 wood
    int door=-1;float doorHead=2.1f;
    char pane='c';std::string panes;
    bool infill=true,cut=true;int wall=3;float health=0;
    int glass=-1;std::vector<int> glasses;   // 0xRRGGBB in every pane, and each pane's own in the order of panes (-1: glass's)
};
// A hole broken through a wall (BREACH|map|x1|y1|x2|y2|bottom|top, then named fields; Openings.cpp):
// the box of wall it goes through, along its longer side, from the floor at `bottom`; `top` is how high
// the wall it fills back goes. shape 0 a square hole, 1 an arch, 2 ragged; edge 0 concrete core with
// rebar, 1 brick, 2 clean; the hole from sill to head above the floor; rubble pieces on the floor.
struct Breach {
    float x1=0,y1=0,x2=0,y2=0,bottom=0,top=0;
    int shape=2,edge=0;float sill=0,head=2.3f;bool rebar=true;int rubble=10;std::uint32_t seed=1;int direction=1;
    bool infill=true;int wall=3;
};
// A number unique in the process to one map definition object, for caches keyed on which definition a
// world was built from: a later map allocated at a freed one's address gets a new one, so a cache never
// takes the old map's results (a light probe bake, a particle's air) for it. A copy is a new definition and
// takes a new number; it plays no part in comparing two definitions' content.
struct MapSerial {
    std::uint64_t value=next();
    MapSerial()=default;
    MapSerial(const MapSerial&):value(next()){}
    MapSerial& operator=(const MapSerial&){value=next();return *this;}
    bool operator==(const MapSerial&)const{return true;}
    static std::uint64_t next();
};
struct AuthoredMapData {
    MapSerial serial;
    std::string name;
    std::string skybox="industrial_night";
    std::shared_ptr<const TerrainShape> terrain;
    // Every HORIZON in the file, shared by its maps, and which one is past this map's edge (-1 none).
    std::shared_ptr<const std::vector<Horizon>> horizons;int horizon=-1;
    const Horizon* pastTheEdge()const{return horizons&&horizon>=0&&size_t(horizon)<horizons->size()?&(*horizons)[size_t(horizon)]:nullptr;}
    std::vector<ParticleEmitter> emitters;
    ChunkDefinition definition{};
    // Adjacent views can retain another hall without joining its traversal group.
    std::vector<int> visibleResidencyGroups;
    bool openNorth=false,openSouth=false,openWest=false,openEast=false;
    std::vector<AuthoredLayerData> layers;
    std::vector<Door> doors;
    std::vector<WorldProp> props;
    std::vector<Fixture> fixtures;
    std::vector<PipeRun> pipes;
    std::vector<Lead> leads;
    std::vector<HungSuit> hungSuits;
    std::vector<PropJoint> joints;
    std::vector<ClothSpec> cloths;
    std::vector<WorldLight> lights;
    std::vector<CreatureSpawn> creatureSpawns;
    std::vector<PickupSpawn> pickupSpawns;
    std::vector<ClutterSpawn> clutterSpawns;
    std::vector<Breakable> breakables;
    std::vector<WaterVolume> waterVolumes;
    std::vector<WetPatch> wetPatches;
    std::vector<WearMark> wearMarks;
    std::vector<Hazard> hazards;
    std::vector<Compactor> compactors;
    std::vector<Structure> structures;
    std::vector<MadeMaterial> madeMaterials;
    // STRUCT footing= (Footing.h): the structure it dresses, how, and its planned pieces
    // (the ground under them measured once the campaign's land is known).
    struct FootingData {size_t structure=0;FootingSpec spec;int base=-1,cap=-1;float capWidth=.1f;bool steps=true;std::vector<FootingPart> parts;bool land=false;};
    std::vector<FootingData> footings;
    std::vector<Staircase> stairs;
    std::vector<AuthoredTerminalData> terminals;
    std::vector<AuthoredSign> signs;
    std::vector<AmbientEmitter> ambients;
    std::vector<ShotCamera> shotCameras;
    std::vector<Station> stations;
    std::vector<SignalPart> signals;
    // Machinery.h: what is not square to the map, what moves, and what keeps things in it.
    std::vector<AngledPart> angledParts;std::vector<Mover> movers;std::vector<Conveyor> conveyors;std::vector<TrackPiece> tracks;std::vector<MineCart> carts;
    std::vector<ItemChute> chutes;std::vector<ItemMachine> machines;std::vector<Storage> storages;
    // The room's reverb (REVERB record): how much of it and how long it rings; below 0 the game measures the space.
    float reverbWet=-1,reverbSeconds=-1;
    CargoLift cargoLift;
    std::vector<Elevator> elevators;
    std::vector<TimedSequence> timedSequences;
    std::vector<ActorTrack> actorTracks;
    std::vector<SequenceCue> sequenceCues;
    // Conversations the actors here open with E (ActorTrack::talk).
    std::vector<DialogueNode> dialogue;
    std::vector<ScriptEvent> scriptEvents;
    // The AIs placed over zones of this map (AI records; ScriptDefinition.h AiAgent).
    std::vector<AiAgent> aiAgents;
    // Authored animations and where they play (ANIM, ANIM_KEY, ANIM_SPAWN; Animation.h).
    std::vector<AnimClip> animClips;
    std::vector<AnimSpawn> animSpawns;
    std::vector<CreatureMove> creatureMoves;
    std::vector<ObjectiveText> objectiveTexts;
    std::vector<ItemText> itemTexts;
    // Blood, goo, ichor and oil an artist laid in the map (DECAL records), drawn from the same sheets as a creature's.
    std::vector<AuthoredDecal> decals;
    std::vector<AuthoredNavHint> navHints;
    std::vector<Decision> decisions;std::vector<Choice> choices;std::vector<Chase> chases;
    std::vector<AuthoredZone> zones;
    std::vector<PushCrate> pushCrates;
    std::vector<CratePlate> cratePlates;
    // Set by a lever or terminal: every crate on the map goes back home.
    StateId crateReset=0;
    std::vector<DarkZone> darkZones;
    std::vector<Shelter> shelters;
    int wallSurface=SurfaceDefault,floorSurface=SurfaceDefault,ceilingSurface=SurfaceDefault;
    // SURFACE wallturn= floorturn= ceilingturn=: degrees each surface set's texture is turned.
    float wallTurn=0,floorTurn=0,ceilingTurn=0;
    // SURFACE skirting= skirtheight=: the board along the foot of every wall (a finish; -1 none) and its height in metres.
    int skirting=-1;float skirtHeight=.12f;
    // ---- Map format 2 (EntityTraits.h, docs/Systems/map-format.md) ----
    // Every record's named fields as written, by recordFieldKey, so the exporter
    // writes them back (keys this build does not know among them).
    std::map<std::string,NamedFields> recordFields;
    // name= on any record: the record kind and its index among that kind's records here.
    struct EntityName {std::string name,tag;int index=-1;};
    std::vector<EntityName> entityNames;
    const EntityName* entity(std::string_view entityName)const{for(const auto& e:entityNames)if(e.name==entityName)return &e;return nullptr;}
    // Custom properties (p.key) and a named prop's `frozen`: script states seeded once a game.
    // seeded false: a property only a script names (no p.key on the record); it starts at 0.
    struct PropertySeed {StateId id=0;int value=0;std::string entity,key;bool seeded=true;};
    std::vector<PropertySeed> propertySeeds;
    // @entity.key spellings the parser resolved, so an export writes the name, not "#id".
    std::vector<std::pair<StateId,std::string>> stateSpellings;
    // Some record carries overrides the played map applies (playedMap).
    bool entityTraits=false;
    // Window walls (GLAZING records, Openings.cpp): each opens its wall and fills it with a framed
    // grid of breakable panes when the map is played; the authored data keeps the record itself.
    std::vector<Glazing> glazings;
    // Holes broken through walls (BREACH records, Openings.cpp), applied the same way.
    std::vector<Breach> breaches;
    // PRIM records (Primitives.h addPrimitive): each expands into structures[first, first+count)
    // when it is read, and the exporter writes it back as the PRIM it was, so its named fields
    // (name=, tint=, hand=...) ride on it. Options are its named fields: hand, rails, thick.
    struct PrimitiveRecord {std::string kind;float x=0,y=0,z=0,w=0,d=0,h=0;int facing=0,material=40;bool solid=true,solidWritten=false;int hand=1,rails=3;float thick=0;size_t first=0,count=0;float turn=0,gap=0;PrimMore more;};
    std::vector<PrimitiveRecord> primitives;
};
// The map as it plays: `map` itself, or a copy with its records' overrides
// applied (sizes, anchoring, a body's side, AI, health, weapon). World loads this.
std::shared_ptr<const AuthoredMapData> playedMap(std::shared_ptr<const AuthoredMapData> map);
// Openings (Openings.cpp). A GLAZING record from its positional fields (GLAZING|map|x1|y1|x2|y2|
// bottom|top) and named fields; throws on a bad value. applyOpenings cuts and fills the played
// copy's walls for its glazings (playedMap calls it).
Glazing parseGlazing(const std::vector<std::string>& f,const NamedFields& named);
Breach parseBreach(const std::vector<std::string>& f,const NamedFields& named);
void applyOpenings(AuthoredMapData& map);
// BREAKABLE's glaze= words: clear dirty tinted frosted wired.
bool parseGlazeWord(std::string_view word,Glaze& out);
const char* glazeWord(Glaze glaze);
bool testGlassLooks(std::ostream& report);
// Seat test lead `l` by name: its anchor in socket `socket` of fixture `panel` (or left as it
// is with no panel), its offset on terminal `terminal` of its prop (or left with none). The
// first lead on a panel adds the panel's pilot lamp, lit until any lead on it tears. Returns
// what is wrong (no such fixture, prop or port) or an empty string.
std::string seatTestLead(AuthoredMapData& m,Lead& l,int panel,std::string_view socket,std::string_view terminal);
// Multiplayer on a custom campaign (docs/Systems/multiplayer.md): the MULTIPLAYER record (which modes, the
// deathmatch map, limits) and SPAWN records (where players start in a match), set in the Campaign Builder.
// A campaign with neither still plays: every mode on, spawns found on open floor of the start map.
struct MultiplayerSpawn{int map=0;float x=0,y=0,z=0,yaw=0;int team=0;};  // team 0 any; map: index in maps
struct MultiplayerSettings{
    bool deathmatch=true,coop=true;
    int deathmatchMap=-1;            // the map a deathmatch plays on; -1 the start map
    int maxPlayers=8,fragLimit=20;   // fragLimit 0 none
    float timeLimitMinutes=10;       // 0 none
    bool friendlyFire=false;         // co-op: players' shots hurt each other
    int bots=0,botSkill=1;           // a deathmatch's computer players, and how good they are: 0 easy, 1 fair, 2 deadly
    float stamina=0;                 // seconds anybody can run flat out before they have to walk; 0 for ever
    bool bleeds=false;float bleed=60;  // downed=bleed: at no health you bleed for that long, then lie where you fell until a med bay (Operations.cpp)
    std::vector<MultiplayerSpawn> spawns;
};
struct CustomCampaign {
    std::string name;
    std::string sourceFile;
    std::uint64_t key=0;
    int startMap=0;
    StormCycle storm;
    std::vector<std::shared_ptr<const AuthoredMapData>> maps;
    // The FORMAT record's version (1 when the file has none).
    int format=1;
    MultiplayerSettings multiplayer;
    ShiftRules shift;
    std::vector<ShiftSay> shiftSays;
    std::vector<ShiftJob> jobs;
};

class World {
public:
    static constexpr int Width = 24;
    static constexpr int Height = 24;
    // The toy Ashfall world proves the same volumetric terrain representation
    // intended for the later Dark Below cavern chapter.
    static constexpr int TerrainMinZ = -30;   // TerrainColumn keeps a bit a layer in 64: there is room for one more, not two
    static constexpr int TerrainMaxZ = 30;

    explicit World(int level=0,WorldId id=WorldId::Campaign);
    World(int level,std::shared_ptr<const AuthoredMapData> customMap);
    const std::vector<MapLayer>& layers()const{return m_layers;}
    int level()const{return m_level;}
    WorldId worldId()const{return m_worldId;}
    bool campaign()const{return m_worldId==WorldId::Campaign;}
    bool custom()const{return m_worldId==WorldId::Custom;}
    // A legacy hard-coded campaign chunk. Authored maps (including rebuilt
    // campaign slots) carry their own content, so legacy special cases skip them.
    bool authored()const{return m_mapData!=nullptr;}
    const std::vector<MadeMaterial>& madeMaterials()const{static const std::vector<MadeMaterial> none;return m_mapData?m_mapData->madeMaterials:none;}
    // Which definition this World's geometry was built from, for memos keyed on
    // its collision (ai::collisionSnapshot): the authored map it was loaded from
    // (the same across a chunk re-made on streaming, even where terrain settles
    // a private copy of it), or none for a built-in chunk, with world and slot.
    // An address names its map only while that map lives, and a later map can
    // take a freed one's address: a memo kept longer than the World that keyed
    // it keys on `serial` (the map's MapSerial, never reused), not on `map`.
    struct DefinitionIdentity {const AuthoredMapData* map=nullptr;WorldId world=WorldId::Campaign;int level=0;std::uint64_t serial=0;bool operator==(const DefinitionIdentity&)const=default;};
    DefinitionIdentity definitionIdentity()const{return {m_definitionSource,m_worldId,m_level,m_definitionSerial};}
    const ChunkDefinition& definition()const{return m_mapData?m_mapData->definition:chunkDefinition(m_worldId,m_level);}
    std::span<const int> visibleResidencyGroups()const{return m_mapData?std::span<const int>(m_mapData->visibleResidencyGroups):std::span<const int>{};}
    bool outdoors()const{return definition().environment==Environment::Outdoor;}
    // The ground floor is the one height all over (floorHeight): no water to dip into, no raised footing, no country outside.
    bool oneFloor()const{return !outdoors()&&m_footingAreas.empty()&&m_waterVolumes.empty();}
    bool hasLift()const{return definition().lift;}
    // Authored location name at a point (HUD), or nullptr when no zone covers it.
    const char* zoneName(Vec2 p,float z)const{
     if(!m_mapData)return nullptr;
     for(const auto& zone:m_mapData->zones)if(!zone.name.empty()&&p.x>=zone.x1&&p.x<zone.x2&&p.y>=zone.y1&&p.y<zone.y2&&z>=zone.bottom&&z<zone.top)return zone.name.c_str();
     return nullptr;
    }
    // The major-area title at a point, or nullptr.
    const char* areaTitle(Vec2 p,float z)const{
     if(!m_mapData)return nullptr;
     for(const auto& zone:m_mapData->zones)if(!zone.title.empty()&&p.x>=zone.x1&&p.x<zone.x2&&p.y>=zone.y1&&p.y<zone.y2&&z>=zone.bottom&&z<zone.top)return zone.title.c_str();
     return nullptr;
    }
    // The air at a point: the first zone there that sets a haze, else the
    // map's own, else the environment's (interior, outdoor, or by sky).
    Haze haze(Vec2 p,float z)const;
    // The map's surface sets (Surface values); SurfaceDefault keeps the legacy finish.
    int wallSurface()const{return m_mapData?m_mapData->wallSurface:SurfaceDefault;}
    int floorSurface()const{return m_mapData?m_mapData->floorSurface:SurfaceDefault;}
    int ceilingSurface()const{return m_mapData?m_mapData->ceilingSurface:SurfaceDefault;}
    float wallTurn()const{return m_mapData?m_mapData->wallTurn:0.f;}
    float floorTurn()const{return m_mapData?m_mapData->floorTurn:0.f;}
    float ceilingTurn()const{return m_mapData?m_mapData->ceilingTurn:0.f;}
    int skirting()const{return m_mapData?m_mapData->skirting:-1;}
    float skirtHeight()const{return m_mapData?m_mapData->skirtHeight:.12f;}
    const std::vector<DarkZone>& darkZones()const{static const std::vector<DarkZone> empty;return m_mapData?m_mapData->darkZones:empty;}
    bool horrorMode()const{return m_worldId==WorldId::Ashfall;}
    bool coast()const{return horrorMode()&&m_level>=12;}
    // The open-zone sky: procedural broken overcast, a warm sun with shafts
    // and low steam over the ground, on the same authored terrain.
    // What the sky brings with it: the MAP's own word, else its row in SkyboxCatalog.h. This used to be one test
    // for Ashfall's sky by name, so a map got all of Ashfall or none of it.
    bool driftingClouds()const;
    bool wildlife()const;       // ponds have frogs, fires and anomalies are heard
    float musicLevel()const;    // 1 as mixed
    // The share of the board's grade this map gets: its MAP grade=, else 1 indoors and 0 outdoors. The board is
    // an interior look; over open land it read as a cold overcast day nobody had asked for.
    float displayGrade()const;
    float darkVision()const{return definition().darkVision>=0?definition().darkVision:outdoors()?0.f:1.f;} // a night sky has a look of its own
    float skyViewDistance()const; // metres, 0 the engine's own
    // Painted ground cover at a world position, or -1 for the default terrain look.
    int groundKind(float worldX,float worldY)const;
    // The authored terrain shape, or null; and what lies past this map's edge (Horizon.h), or null.
    const TerrainShape* terrainShape()const{return m_exclusionTerrain&&m_mapData?m_mapData->terrain.get():nullptr;}
    const Horizon* horizon()const{return m_mapData?m_mapData->pastTheEdge():nullptr;}
    const char* skyboxId()const{return m_mapData?m_mapData->skybox.c_str():horrorMode()?"brutal_wasteland":"industrial_night";}
    // Live MAP.skybox edits (tests, builder preview). Terrain settle may have
    // copied the authored map; this updates the world's owned copy only.
    void setSkybox(std::string id);
    const char* customMapName()const{return m_mapData?m_mapData->name.c_str():"";}
    bool openNorthBoundary()const{return m_openNorthBoundary;}
    bool openSouthBoundary()const{return m_openSouthBoundary;}
    bool openWestBoundary()const{return m_openWestBoundary;}
    bool openEastBoundary()const{return m_openEastBoundary;}
    // Where the way on lies: the transfer door, else the open seam onward.
    Vec2 exitPoint()const{
     for(const auto& door:m_doors)if(door.transfer)return {(door.left+door.right)*.5f,std::min(door.y+1.f,23.5f)};
     // An open seam: the opening nearest the middle of that edge (seams need
     // not be centred).
     auto open=[&](bool alongX,int fixed,Vec2 fallback){for(int d=0;d<12;++d)for(int k:{12+d,11-d}){int x=alongX?k:fixed,y=alongX?fixed:k;
      if(k>=0&&k<24&&tile(x,y)!='#')return alongX?Vec2{k+.5f,fixed==23?23.f:1.f}:Vec2{fixed==23?23.f:1.f,k+.5f};}return fallback;};
     if(m_openSouthBoundary)return open(true,23,{12.f,23.f});if(m_openEastBoundary)return open(false,23,{23.f,12.f});
     if(m_openNorthBoundary)return open(true,0,{12.f,1.f});if(m_openWestBoundary)return open(false,0,{1.f,12.f});
     return {21.5f,22.5f};}
    const std::vector<WorldProp>& props()const{return m_props;}
    const std::vector<Fixture>& fixtures()const{return m_fixtures;}
    const std::vector<Chase>& chases()const{static const std::vector<Chase> none;return m_mapData?m_mapData->chases:none;}
    const std::vector<Decision>& decisions()const{static const std::vector<Decision> none;return m_mapData?m_mapData->decisions:none;}
    const std::vector<Choice>& choices()const{static const std::vector<Choice> none;return m_mapData?m_mapData->choices:none;}
    int decisionNear(Vec2 at,float feet,int who)const;   // the point somebody standing here would think at, or -1
    int decide(int decision,bool hurt,bool hunting,float dice,const std::function<int(StateId)>& state)const;   // one of the choices, or -1: nothing here for them
    const std::vector<Station>& stations()const{static const std::vector<Station> none;return m_mapData?m_mapData->stations:none;}
    const std::vector<SignalPart>& signals()const{static const std::vector<SignalPart> none;return m_mapData?m_mapData->signals:none;}
    const std::vector<ShotCamera>& shotCameras()const{static const std::vector<ShotCamera> empty;return m_mapData?m_mapData->shotCameras:empty;}
    const std::vector<AmbientEmitter>& ambients()const{static const std::vector<AmbientEmitter> empty;return m_mapData?m_mapData->ambients:empty;}
    float reverbWet()const{return m_mapData?m_mapData->reverbWet:-1.f;}
    float reverbSeconds()const{return m_mapData?m_mapData->reverbSeconds:-1.f;}
    const std::vector<AuthoredSign>& signs()const{static const std::vector<AuthoredSign> empty;return m_mapData?m_mapData->signs:empty;}
    const std::vector<AuthoredZone>& zones()const{static const std::vector<AuthoredZone> empty;return m_mapData?m_mapData->zones:empty;}
    const std::vector<PipeRun>& pipes()const{return m_pipes;}
    bool wallSpaceFree(Vec2 center,Vec2 along,float width,float bottom,float top)const;
    const std::vector<WorldLight>& lights()const{return m_lights;}
    const std::vector<CreatureSpawn>& creatureSpawns()const{return m_creatureSpawns;}
    const std::vector<PickupSpawn>& pickupSpawns()const{return m_pickupSpawns;}
    const std::vector<ClutterSpawn>& clutterSpawns()const{return m_clutterSpawns;}
    const std::vector<WaterVolume>& waterVolumes()const{return m_waterVolumes;}
    float shoreOf(const WaterVolume& water,float x,float y)const;   // metres to the nearest bank, past any box this one runs into
    // MAP land=0: under the sky with nothing underneath. floorHeight is still what heights are measured from, and holds up nobody.
    // Far enough under everything somebody built that there is nothing left to land on.
    bool fellOut(float z)const{if(z>-25||!noLand())return false;float low=0;for(const auto& s:m_structures)low=std::min(low,s.bottom);return z<low-25;}
    bool noLand()const{return outdoors()&&!hasTerrain()&&m_mapData&&!m_mapData->definition.land;}
    const WaterVolume* waterAt(float x,float y)const{for(const auto& v:m_waterVolumes)if(v.over(x,y))return &v;return nullptr;}
    // The water something at height z is in, or would land in: a tank over a pool is two waters in one place.
    const WaterVolume* waterAt(float x,float y,float z)const{const WaterVolume* best=nullptr;
     for(const auto& v:m_waterVolumes){if(!v.over(x,y)||!v.reaches(z))continue;if(!best){best=&v;continue;}if(!v.tank&&!best->tank)continue;
      const bool in=z<v.surface,was=z<best->surface;if(in!=was?in:in?v.surface<best->surface:v.surface>best->surface)best=&v;}
     return best;}
    // A PRIM ladder as the climber sees it: `out` is the side you hang off, half its half width, depth how thick it is.
    struct Ladder {Vec2 at,out;float half=0,depth=0,bottom=0,top=0;};
    const std::vector<Ladder>& ladders()const{return m_ladders;}
    const AuthoredZone* airlessZone(float x,float y,float z)const;
    const std::vector<WearMark>& wearMarks()const{static const std::vector<WearMark> none;return m_mapData?m_mapData->wearMarks:none;}
    const std::vector<WetPatch>& wetPatches()const{static const std::vector<WetPatch> none;return m_mapData?m_mapData->wetPatches:none;}
    const std::vector<ParticleEmitter>& particleEmitters()const{return m_particleEmitters;}
    const std::vector<Shelter>& shelters()const{static const std::vector<Shelter> none;return m_mapData?m_mapData->shelters:none;}
    const std::vector<ScriptEvent>& scriptEvents()const{return m_scriptEvents;}
    const std::vector<AiAgent>& aiAgents()const{return m_aiAgents;}
    const std::vector<AnimClip>& animClips()const{static const std::vector<AnimClip> none;return m_mapData?m_mapData->animClips:none;}
    const std::vector<CreatureMove>& creatureMoves()const{static const std::vector<CreatureMove> none;return m_mapData?m_mapData->creatureMoves:none;}
    const std::vector<AnimSpawn>& animSpawns()const{static const std::vector<AnimSpawn> none;return m_mapData?m_mapData->animSpawns:none;}
    const std::vector<Hazard>& hazards()const{return m_hazards;}
    const std::vector<Compactor>& compactors()const{return m_compactors;}
    const std::vector<Breakable>& breakables()const{static const std::vector<Breakable> none;return m_mapData?m_mapData->breakables:none;}
    // Electrical leads and their cables as simulated. Game steps them with the
    // clutter physics and decides when a clip tears; the cable itself lives here.
    const std::vector<Lead>& leads()const{static const std::vector<Lead> none;return m_mapData?m_mapData->leads:none;}
    const std::vector<HungSuit>& hungSuits()const{static const std::vector<HungSuit> none;return m_mapData?m_mapData->hungSuits:none;}
    const std::vector<LeadRope>& leadRopes()const{return m_leadRopes;}
    const std::vector<PropJoint>& joints()const{static const std::vector<PropJoint> none;return m_mapData?m_mapData->joints:none;}
    const std::vector<PropJointState>& jointStates()const{return m_jointStates;}
    // Nobody sees through a curtain, though anybody can walk through one. (Sound and rounds never cared.)
    // One that has mostly burnt away is `down` and hides nothing: Cloth.cpp says which.
    bool curtainBetween(Vec2 a,float az,Vec2 b,float bz)const;void curtainDown(int index,bool down){if(index<0||index>=64)return;const auto bit=1ull<<index;m_curtainsDown=down?m_curtainsDown|bit:m_curtainsDown&~bit;}
    std::uint64_t m_curtainsDown=0;
    const std::vector<ClothSpec>& cloths()const{static const std::vector<ClothSpec> none;return m_mapData?m_mapData->cloths:none;}
    const AuthoredMapData* mapData()const{return m_mapData.get();}
    // Hang lead i's cable at rest from its anchor to `end` (its clip or fixed
    // end) and let it settle asleep; `body` is the prop it is clipped to (null:
    // none), which the cable hangs clear of. Limp (end null) it is only laid
    // over what is under it, awake: stepping settles it (Game::settleLeads).
    void hangLead(int i,const Point3* end,const LeadBody* body=nullptr);
    // One step of lead i's cable: gravity, its length, the floor and solids
    // under it and its clipped prop; `end` pins its far end (null: the end is free).
    void stepLead(int i,float dt,const Point3* end,const LeadBody* body=nullptr);
    // How far any point of lead i's cable moves in `seconds` of play from where it lies (a copy
    // is stepped, the world untouched): a cable at rest stays within millimetres, one left in mid-air falls.
    float leadUnrest(int i,float seconds,const Point3* end,const LeadBody* body=nullptr)const;
    bool fixtureHasParts(int i)const{for(const auto&b:breakables())if(b.fixture==i)return true;return false;}
    unsigned fixtureParts(int i)const{unsigned mask=~0u;for(int j=0;j<int(breakables().size());++j)if(breakables()[j].fixture==i&&!breakableIntact(j))mask&=~breakables()[j].part;return mask;}
    int breakableStructure(int i)const{return m_breakableFirst+i;}
    bool isBreakableStructure(int i)const{return i>=m_breakableFirst&&i<m_breakableFirst+int(breakables().size());}
    bool breakableIntact(int i)const;
    float breakableDamage(int i)const{return m_breakableDamage.at(i);}
    int breakableAt(float x,float y,float z,float margin=.03f)const;
    bool damageBreakable(int i,float amount);
    float breakableLimit(int i)const;
    void ageBreakables(float dt);
    float breakableOpacity(int i)const{return breakables()[i].holds?std::clamp(21.f-m_breakableAge.at(i),0.f,1.f):1.f;}
    const std::vector<std::uint16_t>& brokenBreakables()const{return m_brokenBreakables;}
    const std::vector<std::pair<int,int>>& destroyedTiles()const{return m_destroyedTiles;}
    // What stands just over the border, one cell deep: 24 north, 24 south, 24 west, 24 east. A map used to believe the
    // world ended at its edge, so two rooms of different heights met with a strip of nothing between them.
    struct BeyondCell {float floor=0,ceiling=0;bool there=false,solid=true;};
    using Beyond=std::array<BeyondCell,Width*2+Height*2>;
    void setBeyond(std::shared_ptr<const Beyond> cells){m_beyond=std::move(cells);}
    const BeyondCell* beyond(int x,int y)const{
     if(!m_beyond)return nullptr;const bool inX=x>=0&&x<Width,inY=y>=0&&y<Height;
     const int i=inX&&y==-1?x:inX&&y==Height?Width+x:inY&&x==-1?Width*2+y:inY&&x==Width?Width*2+Height+y:-1;
     return i>=0&&(*m_beyond)[size_t(i)].there?&(*m_beyond)[size_t(i)]:nullptr;}
    // A glass pane's own breakage while it stands (GlassFracture.h): its hits, and the lattice
    // triangles they have taken (gone), which bullets, props and floors honour where they are.
    struct PaneGlass {std::vector<glass::Hit> hits;std::vector<std::uint8_t> gone;int missing=0;std::uint32_t revision=0;};
    const PaneGlass* paneGlass(int i)const{return i>=0&&i<int(m_paneGlass.size())&&!m_paneGlass[size_t(i)].hits.empty()?&m_paneGlass[size_t(i)]:nullptr;}
    glass::Frame paneFrame(int i)const{const auto&b=breakables().at(size_t(i));return glass::frame(b.x1,b.y1,b.x2,b.y2,b.bottom,b.top);}
    glass::Lattice paneLattice(int i)const{const auto f=paneFrame(i);return glass::lattice(f.width,f.height,glass::paneSeed(level(),i));}
    // Adds a hit (kept as a save keeps it) and works out what is gone; returns what was gone before.
    std::vector<std::uint8_t> addPaneHit(int i,glass::Hit hit);
    // Holds glass healing: its cracks fade, its holes stay.
    void healPaneCracks(int i);
    // Whether p, on pane i, is where a piece is gone; whether the column (x, y, feet..+height)
    // through breakable structure `structure` meets only gone glass.
    bool paneOpenAt(int i,Point3 p)const;
    bool paneColumnOpen(int structure,float x,float y,float feet,float height)const;
    // The hits as a save writes them (pane, hits), and back.
    std::vector<std::pair<std::uint16_t,std::vector<glass::PackedHit>>> packedPaneHits()const;
    void restorePaneHits(const std::vector<std::pair<std::uint16_t,std::vector<glass::PackedHit>>>& hits);
    const std::vector<Structure>& structures()const{return m_structures;}
    const std::vector<TerrainTriangle>& terrain()const{return m_terrain;}
    bool hasTerrain()const{return !m_terrain.empty();}
    // How wet the map runs (0 dry .. 1 flooded): the scale on its wetness mask (renderer/Wetness.h:
    // bigger, wetter patches round its water, leaks and drains, more seeps), and outdoors how much
    // rain has fallen on what sees the sky. Carpet never puddles; the Foundry runs hot and dry.
    float skyWetness()const;
    float wetness()const{
     if(definition().wetness>=0)return definition().wetness;
     if(definition().floorMaterial==FloorMaterial::OfficeCarpet)return 0.f;
     if(const float sky=skyWetness();sky>=0)return sky;
     if(outdoors())return .55f;
     return .3f;
    }
    // Low overcast sun for the Ashfall exterior; indoor worlds have none. A catalog sky with its
    // own light (SkyboxCatalog.h: moon, dusk, eclipse...) sets the sun's place, strength and colour.
    SunLight sun()const;
    // The flat outdoor fill (the renderer's sky ambient): the sky's own, scaled by the MAP ambient
    // around 0.3 (0.3 keeps the sky as made); the old daylight fill under a sky without light.
    float outdoorAmbient()const;
    // The colour of that fill: the sky's ambient colour, white without one.
    Point3 skyAmbientTone()const;
    // How far auto exposure may open under the sky (1 by day; a night sky's own, lower).
    float skyExposure()const;
    std::vector<Span> spansAt(int x,int y)const;
    // Reuse result storage for repeated cell queries.
    void spansAt(int x,int y,std::vector<Span>& result)const;
    float supportBelow(float x,float y,float feet,bool cavities=false)const;
    float structureSupportBelow(float x,float y,float radius,float feet)const;
    float paintHeight(float x,float y,float feet)const;   // what a shadow lands on: the floor, a deck, or a rug nobody can trip over
    // The building's own floor under a point, furniture left out: what a floor plan is drawn from.
    float planFloor(float x,float y,float feet)const;
    float clearanceAbove(float x,float y,float feet,bool cavities=false)const;
    // Where a ceiling lamp's housing hangs from (the top of its fitting, or of its rods): the one rule the
    // renderer draws by and the map audit checks by (World.cpp).
    float lampMount(const WorldLight& light)const;
    float fixtureSurface(const Fixture& f,float x,float y,float feet,bool ceiling)const;
    bool fits(float x,float y,float feet,float height,bool dynamic=true,bool shelfCavities=false)const;
    // A heavy crate's box overlaps this column (skipping crate `except`).
    bool crateBlocks(float x,float y,float feet,float height,int except=-1)const;
    const std::vector<PushCrate>& pushCrates()const{return m_pushCrates;}
    const std::vector<CratePlate>& cratePlates()const{return m_cratePlates;}
    StateId crateReset()const{return m_mapData?m_mapData->crateReset:0;}
    const CargoLift& cargoLift()const{return m_cargoLift;}
    const std::vector<TimedSequence>& timedSequences()const{static const std::vector<TimedSequence> empty;return m_mapData?m_mapData->timedSequences:empty;}
    const std::vector<ActorTrack>& actorTracks()const{static const std::vector<ActorTrack> empty;return m_mapData?m_mapData->actorTracks:empty;}
    const ActorPose& actorPose(size_t index)const{return m_actorPoses.at(index);}
    void setActorPose(size_t index,ActorPose pose){m_actorPoses.at(index)=pose;}
    const std::vector<SequenceCue>& sequenceCues()const{static const std::vector<SequenceCue> empty;return m_mapData?m_mapData->sequenceCues:empty;}
    float cargoLiftHeight()const{return m_cargoLiftHeight;}
    void setCargoLiftHeight(float z);
    const std::vector<Elevator>& elevators()const{return m_elevators;}
    Elevator& elevator(size_t index){return m_elevators.at(index);}
    void setElevator(size_t index,float z,float doors);
    int elevatorAt(float x,float y)const;
    float elevatorSupport(float x,float y,float feet)const;
    float elevatorCeiling(float x,float y,float feet)const;
    bool elevatorBlocks(float x,float y,float radius,float feet,float height)const;
    // ---- Machinery.cpp ----
    const std::vector<Placement>& placements()const{return m_placements;}
    const std::vector<Mover>& movers()const{return m_movers;}
    const std::vector<Conveyor>& conveyors()const{return m_belts;}
    std::vector<Conveyor>& conveyors(){return m_belts;}
    const std::vector<TrackPiece>& tracks()const{return m_tracks;}
    const std::vector<MineCart>& carts()const{return m_carts;}
    std::vector<MineCart>& carts(){return m_carts;}
    const std::vector<ItemChute>& chutes()const{return m_chutes;}
    const std::vector<ItemMachine>& itemMachines()const{return m_machines;}
    const std::vector<Storage>& storages()const{return m_storages;}
    std::vector<Storage>& storages(){return m_storages;}
    float placedSupport(float x,float y,float radius,float feet)const;
    float placedCeiling(float x,float y,float feet)const;
    bool placedBlocks(float x,float y,float radius,float feet,float height,bool moving=true)const;
    bool placedOver(float x1,float y1,float z1,float x2,float y2,float z2)const;
    float placedRay(Point3 from,Point3 delta,float nearest,Point3& normal,int* which=nullptr)const;
    bool placedSegmentClear(Vec2 a,float feet,Vec2 b,float height,float radius)const;
    bool movingClear(Point3 from,Point3 delta)const;
    bool placedShut(const PlacedBox& box)const;
    bool anyPlacedMoves()const{return !m_placedMoving.empty()||!m_storages.empty();}
    const std::vector<size_t>& placedMoving()const{return m_placedMoving;}
    Vec2 beltAt(float x,float y,float z,int* which=nullptr)const;   // metres a second a belt carries what stands there
    int storageAt(Point3 p)const;
    void setMover(size_t index,float at);
    void setCart(size_t index);
    void placeCart(MineCart& cart,bool snap,float turnBy=0)const;
    // For the audits: every car stands at every floor at once, doors open.
    void elevatorsEverywhere(bool on){m_elevatorsEverywhere=on;}
    bool insideCargoLift(float x,float y)const{return m_cargoLift.x2>m_cargoLift.x1&&x>=m_cargoLift.x1&&x<m_cargoLift.x2&&y>=m_cargoLift.y1&&y<m_cargoLift.y2;}
    bool railBlocksHull(float x,float y,float radius,float feet,float height)const;
    // Stood on the edge of something no thicker than a rail, and on nothing else: across is the way off it (unit, east or
    // south), side how far along that the feet already are.
    bool railPerch(float x,float y,float radius,float feet,Vec2& across,float& side)const;
    bool structureBlocksHull(float x,float y,float radius,float feet,float height)const;
    bool thinFixtureSegmentClear(Vec2 start,float feet,Vec2 goal,float height,float radius=.20f)const;
    bool structureSegmentClear(Vec2 start,float feet,Vec2 goal,float height,bool indexed=true,float radius=.20f)const;
    float wallHeight(int x,int y)const;
    bool controlReleased()const{return m_controlReleased;}
    void releaseControl(){m_controlReleased=true;}
    enum class LiftPhase { Ready, Ascending, Jammed, Falling, Caught, Crashed };
    static constexpr float LiftRideComplete=48.f;
    LiftPhase liftPhase()const{return m_liftPhase;}
    float liftHeight()const{return m_liftHeight;}
    float waterSurface(float x,float y)const;            // of the water that belongs here, dry rooms or no
    float waterSurface(float x,float y,float z)const;    // for something at height z: what a dry room has left of it
    const std::vector<DryRoom>& dryRooms()const{return m_dryRooms;}
    std::vector<DryRoom>& dryRooms(){return m_dryRooms;}
    float liftPhaseTime()const{return m_liftTimer;}
    bool insideLift(float x,float y)const{return hasLift()&&x>=10&&x<14&&y>=10&&y<14;}
    bool liftMoving()const{return m_liftPhase!=LiftPhase::Ready&&m_liftPhase!=LiftPhase::Crashed;}
    bool startLift();
    void updateLift(float dt);
    void restoreLift(const World& saved);
    // A rebuilt chunk takes back what play changed: lift, reactor and broken crates.
    void restoreDynamic(const World& saved){restoreLift(saved);if(saved.m_jointStates.size()==m_jointStates.size())m_jointStates=saved.m_jointStates;if(saved.m_leadRopes.size()==m_leadRopes.size())m_leadRopes=saved.m_leadRopes;m_breakableDamage=saved.m_breakableDamage;m_breakableAge=saved.m_breakableAge;if(saved.m_paneGlass.size()==m_paneGlass.size())m_paneGlass=saved.m_paneGlass;for(auto i:saved.m_brokenBreakables)removeBreakable(i);if(saved.m_pushCrates.size()==m_pushCrates.size())m_pushCrates=saved.m_pushCrates;if(!saved.m_destroyedTiles.empty()){m_destroyedTiles=saved.m_destroyedTiles;m_lightSolids.clear();m_lightNodes.clear();}}
    const char* liftStatus()const;
    float liftLampPower()const;
    float liftMotorGain()const;
    enum class ReactorStage { NoDisk, DiskHeld, DiskLoaded, FeedPrimed, ReturnPrimed, Released };
    ReactorStage reactorStage()const{return m_reactorStage;}
    static Vec2 reactorDiskPosition(){return {6.f,21.f};}
    static constexpr float ReactorDiskZ=-5.215f; // On the upper workshop bench.
    bool takeReactorDisk();
    void useReactorTerminal(int action);
    // A stitched reactor chunk mirrors the lift chunk's puzzle state, so its
    // terminals read and its interlocks open from one source of truth.
    void syncReactor(const World& source);

    char tile(int x, int y) const;
    bool destroyTile(int x,int y);
    bool solid(float x, float y) const;
    bool isExit(float x, float y) const;
    // Legacy grating rule for the hard-coded chunks; authored maps lay their own floors.
    bool metalFloor(int x,int)const{return !outdoors()&&!m_mapData&&x>=7&&x<=16;}
    std::vector<Vec2> machines()const;
    float floorHeight(float x,float y)const;
    // The carved underground (CAVE records, CaveField.h): whether this map's land has any,
    // the floor of the first cave under the land's top at (x, y) (the top where none is),
    // and whether rock hangs over a point (a cave's roof: the sky does not reach under it).
    bool hasCaves()const;
    float caveFloor(float x,float y)const;
    bool underRock(float x,float y,float z)const;
    // The land over or under a point (its density field): the first rock above feet, 128 for open sky.
    float terrainCeilingAt(float x,float y,float feet)const{return terrainSurfaceAbove(x,y,feet);}
    // What a shot struck at a point on a solid surface (level-local) with that surface's normal.
    ImpactMaterial impactMaterial(Point3 point,Point3 normal)const;
    float supportHeight(float x,float y,bool dynamic=true,bool shelfCavities=false)const;
    float ceilingHeight(float x,float y)const;
    // Headroom over the tile floor. A door's header caps it only for someone
    // below that header (a deck or catwalk over the door line passes above it).
    float clearanceHeight(float x,float y,float feet=-1e9f)const;
    // sight: a see-through door (a grille, Door::seeThrough) does not stop the ray.
    bool rayClear(Vec2 a,float az,Vec2 b,float bz,bool doors=true,bool dynamic=true,bool shelfCavities=false,bool sight=false)const;
    struct LightSolid {Point3 center,half;float cosine=1,sine=0;};
    // A rebuild has a new serial even when the allocator reuses a previously
    // unloaded map's addresses. Never accelerate the volumetric trace here.
    std::uint64_t lightingGeometrySerial()const{
        return m_lightNodes.empty()||outdoors()||!m_waterVolumes.empty()?0:m_lightSerial;
    }
    const std::vector<LightSolid>& lightingSolids()const{return m_lightSolids;}
    // Static optical visibility: exact solid intersections, separate from player hull clearance.
    bool lightRayClear(Vec2 a,float az,Vec2 b,float bz)const;
    // The first optical solid on the segment a..b (the boxes lightRayClear tests, terrain and
    // water beds aside): the fraction along it (1 when clear) and the face's outward normal.
    float lightRayHit(Point3 a,Point3 b,Point3& normal)const;
    // A point inside one of those solids (a light probe in a wall, a deck or a cabinet).
    bool insideLightSolid(Point3 p)const;
    // Inside a FIXTURE hollow=1: the room's glow is something that happens to other people.
    bool inHollow(Point3 p)const;
    // Nearest physical shot obstruction on a finite 3D segment. Actor hulls
    // are resolved by Game; this includes static and moving world geometry.
    float shotFraction(Point3 from,Point3 to,Point3&normal,ShotTrace* trace=nullptr)const;
    static bool testCollisionCandidates();
    bool doorBlocks(float x,float y,float feet,float height,bool sight=false)const{return doorStops(x,y,feet,height,sight?1:0);}
    // The same for a sound or a wisp of smoke: a pane you can see through is still shut in its face.
    bool doorSeals(float x,float y,float feet,float height)const{return doorStops(x,y,feet,height,2);}
    bool doorStops(float x,float y,float feet,float height,int what)const;   // 0 a body, 1 the eye, 2 air
    // While a plan is alive, the doors it marks count as standing at maxOpen to
    // doorBlocks, so route planning for an actor that operates doors passes them.
    struct DoorPlan {
     const World& world;const std::vector<char>* previous;
     DoorPlan(const World& w,const std::vector<char>& open):world(w),previous(w.m_doorPlan.open){w.m_doorPlan.open=&open;}
     ~DoorPlan(){world.m_doorPlan.open=previous;}
     DoorPlan(const DoorPlan&)=delete;DoorPlan& operator=(const DoorPlan&)=delete;
    };
    bool doorPlanActive()const{return m_doorPlan.open!=nullptr;}
    // The live plan's door marks, or null: memos keyed on doorBlocks key on them.
    const std::vector<char>* doorPlanDoors()const{return m_doorPlan.open;}
    bool navigable(int x,int y,int nx,int ny,float height=1.f)const;
    void updateDoors(float dt,bool includeTransfers=true);
    bool openDoor(int index);
    bool toggleDoor(int index);
    void restoreDoors(const std::vector<Door>& doors){m_doors=doors;}
    void driveDoor(int index,bool opening){auto&d=m_doors.at(index);d.opening=opening;d.rest=-1;}   // a follower's hand (Game::followDoors)
    void setDoor(int index,float open,bool opening){auto&d=m_doors.at(index);d.open=open;d.opening=opening;d.rest=-1;d.velocity=0;d.coasting=false;}
    // Leave a swinging leaf where it stands (a hand let go of it mid-swing), or
    // (-1) let it follow `opening` again.
    void restDoor(int index,float rest){auto&d=m_doors.at(index);d.rest=rest<0?-1.f:std::clamp(rest,0.f,d.maxOpen);}
    // The Door::Hit bits a door struck since the last call, cleared.
    int takeDoorHit(int index){auto&d=m_doors.at(index);const int hit=d.hit;d.hit=0;return hit;}
    // A shove: the leaf swings open on its own way (speed, open per second).
    void shoveDoor(int index,float speed){auto&d=m_doors.at(index);d.opening=true;d.rest=-1;d.coasting=true;d.velocity=std::max(d.velocity,speed);d.hit|=Door::HitStart;}
    // A blow at a breakable leaf from the side it opens away from (push) or
    // toward. It jolts in its frame; past its strength it gives and is flung
    // open on torn hinges. True when this blow broke it.
    bool batterDoor(int index,float blow,bool push){auto&d=m_doors.at(index);if(!d.breakable()||d.broken)return false;d.damage+=blow;
     if(d.damage>=d.strength){d.broken=true;d.opening=true;d.rest=-1;d.coasting=true;d.velocity=3.2f;return true;}
     if(push&&d.open<.2f){d.coasting=true;d.velocity=std::max(d.velocity,.45f);}return false;}
    // The pane, the boards, and what is in the way (DoorBreak.cpp). hitBoards: how many came off.
    void doorGlass(int index,bool out){m_doors.at(index).glassOut=out;}
    void setBoards(int index,int boards,float hurt=0){auto&d=m_doors.at(index);d.boards=std::clamp(boards,0,Door::BoardsMost);d.boardHurt=hurt;}
    int hitBoards(int index,float damage){auto&d=m_doors.at(index);int off=0;d.boardHurt+=damage;while(d.boards>0&&d.boardHurt>=Door::BoardHealth){d.boardHurt-=Door::BoardHealth;--d.boards;++off;}if(!d.boards)d.boardHurt=0;return off;}
    void jamDoor(int index,float lo,float hi){auto&d=m_doors.at(index);d.jamLo=lo;d.jamHi=hi;if(d.open<=.001f&&!d.opening)d.forced=0;}
    void forceDoor(int index,float open){auto&d=m_doors.at(index);d.forced=std::max(d.forced,open);d.jamHi=std::max(d.jamHi,std::min(1.f,open));}
    void knockDoor(int index,float seconds){m_doors.at(index).knock=seconds;}
    // The host's word on a leaf (a match): off its hinges, or whole again on a map restarted.
    void breakDoor(int index,bool broken){auto&d=m_doors.at(index);d.broken=broken;if(!broken){d.damage=0;d.burntOut=false;}}
    // Burnt through: no leaf, so nothing swings, stops, blocks, or says CLOSE DOOR.
    void burnDoor(int index){auto&d=m_doors.at(index);d.broken=d.burntOut=d.opening=true;d.open=d.maxOpen;d.rest=-1;d.velocity=0;d.coasting=false;d.hit=0;}
    void unloadGeometry(){m_fixtureRotation.clear();m_thinFixtures.clear();m_collisionCells={};m_collisionAll={};std::vector<LightSolid>{}.swap(m_lightSolids);std::vector<LightNode>{}.swap(m_lightNodes);std::vector<MapLayer>{}.swap(m_layers);std::vector<Structure>{}.swap(m_structures);std::vector<TerrainTriangle>{}.swap(m_terrain);std::vector<std::int8_t>{}.swap(m_terrainDensity);std::vector<std::uint8_t>{}.swap(m_terrainTops);std::vector<std::uint8_t>{}.swap(m_terrainMaterial);std::vector<std::vector<uint16_t>>{}.swap(m_structureCells);std::vector<WorldProp>{}.swap(m_props);std::vector<Fixture>{}.swap(m_fixtures);std::vector<PipeRun>{}.swap(m_pipes);std::vector<WorldLight>{}.swap(m_lights);std::vector<Hazard>{}.swap(m_hazards);std::vector<Compactor>{}.swap(m_compactors);std::vector<Terminal>{}.swap(m_terminals);}
    int nearbyDoor(Vec2 position,Vec2 forward,float feet=0)const;
    const std::vector<Door>& doors()const{return m_doors;}
    // The bit of wall that carries on over a lifting door's frame. We used to hang two sheets from the ceiling and
    // hope there was a wall either side to hide the edges. There often wasn't. Now it is measured off the walls:
    // top<=bottom when there is nothing to carry on. front, back: its faces across the door's line.
    // structure: the STRUCT it carries on (its finish), -1 a tile wall. toRoof: it meets the ceiling. why: what there is instead.
    struct DoorHead {float bottom=0,top=0,front=0,back=0;int structure=-1;bool toRoof=false;enum Why:char{Open,NoWallLeft,NoWallRight,Askew,Built} why=Open;explicit operator bool()const{return top>bottom+.01f;}};
    DoorHead doorHead(const Door& door)const;
    float doorHeadTop(const Door& door)const;
    const std::vector<Terminal>& terminals()const{return m_terminals;}
    // True when the engine draws this terminal its own desk (a bench under the CRT).
    bool terminalBench(const Terminal& terminal)const;

private:
    CargoLift m_cargoLift{};
    std::vector<Elevator> m_elevators;bool m_elevatorsEverywhere=false;
    std::vector<Placement> m_placements;std::vector<std::vector<std::uint16_t>> m_placedCells;std::vector<size_t> m_placedMoving;
    struct MovedLight {int mover;size_t light;Point3 rest;};std::vector<MovedLight> m_movedLights;
    std::vector<Mover> m_movers;std::vector<Conveyor> m_belts;std::vector<TrackPiece> m_tracks;std::vector<MineCart> m_carts;
    std::vector<ItemChute> m_chutes;std::vector<ItemMachine> m_machines;std::vector<Storage> m_storages;
    void stockMachinery();void raiseMachinery();template<class F> void nearPlaced(float x,float y,float radius,F&& visit)const;
    void raiseElevators();bool elevatorEdge(float x,float y,float height)const;
    float m_cargoLiftHeight=0;
    friend class net::Match; // Puts a guest's crates and panes where the host has them.
    friend class Game; // Save codec persists dynamic state, never geometry or pointers.
    std::vector<MapLayer> m_layers;
    std::vector<std::pair<int,int>> m_destroyedTiles;
    std::shared_ptr<const Beyond> m_beyond;
    int m_breakableFirst=0;std::vector<std::uint16_t> m_brokenBreakables;std::vector<float> m_breakableDamage,m_breakableAge;
    std::vector<PaneGlass> m_paneGlass;
    void solvePane(int i);
    std::vector<LeadRope> m_leadRopes;
    std::vector<PropJointState> m_jointStates;
    void removeBreakable(int i);
    // Never copied: a plan belongs to the World it was made on.
    struct DoorPlanSlot {const std::vector<char>* open=nullptr;DoorPlanSlot()=default;DoorPlanSlot(const DoorPlanSlot&){}DoorPlanSlot& operator=(const DoorPlanSlot&){return *this;}};
    mutable DoorPlanSlot m_doorPlan;
    float m_internalWallHeight=0;
    int m_level=0;
    WorldId m_worldId=WorldId::Campaign;
    std::shared_ptr<const AuthoredMapData> m_mapData;
    const AuthoredMapData* m_definitionSource=nullptr;std::uint64_t m_definitionSerial=0; // an address to compare, never to follow
    std::vector<ActorPose> m_actorPoses;
    void loadAuthoredMap(std::shared_ptr<const AuthoredMapData> map);
    bool m_openNorthBoundary=false,m_openSouthBoundary=false,m_openWestBoundary=false,m_openEastBoundary=false;
    std::vector<WorldProp> m_props;
    std::vector<Fixture> m_fixtures;
    std::vector<Compactor> m_compactors;
    std::vector<PipeRun> m_pipes;
    std::vector<WorldLight> m_lights;
    std::vector<CreatureSpawn> m_creatureSpawns;
    std::vector<PickupSpawn> m_pickupSpawns;
    std::vector<ClutterSpawn> m_clutterSpawns;
    std::vector<WaterVolume> m_waterVolumes;std::vector<DryRoom> m_dryRooms;
    std::vector<Ladder> m_ladders;
    void buildPopulation();
    std::vector<ParticleEmitter> m_particleEmitters;
    std::vector<ScriptEvent> m_scriptEvents;
    std::vector<AiAgent> m_aiAgents;
    std::vector<Hazard> m_hazards;
    void buildLights(int startX=2,int startY=1);
    std::vector<Door> m_doors;
    std::vector<PushCrate> m_pushCrates;std::vector<CratePlate> m_cratePlates;
    std::vector<Terminal> m_terminals;
    std::vector<Structure> m_structures;
    std::vector<TerrainTriangle> m_terrain;
    // One ghost sample on each horizontal side lets Surface Nets build seam
    // faces from neighbouring voxel cells without storing duplicate world maps.
    static constexpr int TerrainBorder=1;
    static constexpr int TerrainSamplesX=Width+3;
    static constexpr int TerrainSamplesY=Height+3;
    static constexpr int TerrainSamplesZ=TerrainMaxZ-TerrainMinZ+3;
    std::vector<std::int8_t> m_terrainDensity;
    float supportBelowUncached(float x,float y,float feet,bool cavities=false)const;
    bool fitsUncached(float x,float y,float feet,float height,bool dynamic,bool shelfCavities)const;
    // Highest positive sample per XY column; conservative empty-air bounds.
    std::vector<std::uint8_t> m_terrainTops;
    uint64_t m_terrainRevision=0;
    std::vector<std::uint8_t> m_terrainMaterial;
    // Custom outdoor wasteland packs (Exclusion Zone) sample a local heightfield
    // instead of the stitched Ashfall world voxels.
    bool m_exclusionTerrain=false;
    void buildTerrain();
    void buildTerrainBounds();
    void settleExclusionFacilityOnTerrain();
    void adoptMapData(std::shared_ptr<const AuthoredMapData> data);
    std::size_t terrainSampleIndex(int sx,int sy,int sz)const;
    float terrainDensity(float x,float y,float z)const;
    std::vector<TerrainCut> m_terrainCuts;   // the TERRAIN_CUTs that reach this map, in its own metres
    float terrainSurfaceBelow(float x,float y,float feet)const;
    float terrainSurfaceAbove(float x,float y,float feet)const;
    mutable std::uint64_t m_lightSerial=0;
    struct LightNode {Point3 minimum,maximum;int begin=0,end=0,left=-1,right=-1;};
    mutable std::vector<LightSolid> m_hollows;   // the insides of FIXTURE hollow=1 (inHollow)
    mutable std::vector<LightSolid> m_lightSolids;
    mutable std::vector<LightNode> m_lightNodes;
    void buildLightOcclusion()const;
    mutable std::array<std::vector<std::vector<size_t>>,4> m_collisionCells;
    mutable std::array<std::vector<size_t>,4> m_collisionAll;
    bool m_collisionCandidatesEnabled=true;
    mutable std::vector<Vec2> m_fixtureRotation;
    mutable std::vector<size_t> m_thinFixtures;
    bool insideFixtureCandidate(size_t index,float x,float y,float margin=0)const;
    std::span<const size_t> wallCandidates(Vec2 center,Vec2 along,float width,std::vector<size_t>& scratch)const;
    bool solidReference(float x, float y) const;
    bool solidIndexed(float x, float y) const;
    bool wallSpaceFreeReference(Vec2 center,Vec2 along,float width,float bottom,float top)const;
    bool wallSpaceFreeIndexed(Vec2 center,Vec2 along,float width,float bottom,float top)const;
    float clearanceAboveReference(float x,float y,float feet)const;
    float clearanceAboveIndexed(float x,float y,float feet)const;
    std::vector<Span> spansAtReference(int x,int y)const;
    void spansAtIndexed(int x,int y,std::vector<Span>& result)const;
    void buildCollisionCandidates()const;
    std::span<const size_t> collisionCandidates(int kind,float x,float y)const;
    std::vector<std::vector<uint16_t>> m_structureCells;
    const std::vector<uint16_t>& structureIndices(float x,float y)const{static const std::vector<uint16_t> empty;int ix=int(std::floor(x)),iy=int(std::floor(y));return m_structureCells.empty()||ix<0||iy<0||ix>=Width||iy>=Height?empty:m_structureCells[iy*Width+ix];}
    bool m_controlReleased=false;
    LiftPhase m_liftPhase=LiftPhase::Ready;
    float m_liftHeight=0,m_liftTimer=0,m_liftVelocity=0;
    bool m_liftCaught=false,m_reactorFault=false;
    ReactorStage m_reactorStage=ReactorStage::NoDisk;
    void refreshReactorTerminals();
    void buildLayers(std::span<const Staircase> stairs);
    bool splitFinishes(); // the faces and trims Structure marks, after grounding
    void buildFootings(); // STRUCT footing=: slabs, plinths, posts, terrace and door steps (Footing.h)
    // Where a footing's floor is walked: floorHeight inside it, and what stands in it stands on.
    struct FootingArea {float x1,y1,x2,y2,surface;};
    std::vector<FootingArea> m_footingAreas;
    const FootingArea* footingAreaAt(float x,float y)const{for(const auto& a:m_footingAreas)if(x>=a.x1-.0005f&&x<=a.x2+.0005f&&y>=a.y1-.0005f&&y<=a.y2+.0005f)return &a;return nullptr;}
    void indexStructureCells();
};

}
