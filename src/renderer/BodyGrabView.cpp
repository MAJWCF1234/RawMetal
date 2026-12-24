// The hand on a body (Game::BodyGrab): finding the part under the aim, holding it, keeping it simulating whether or
// not it is on screen, and passing it to and from the match.
#include "SoftwareRenderer.h"
#include "GpuRenderer.h"
#include "../game/EngineRegressionScene.h"
#include <fstream>
#include <memory>
#include <algorithm>
#include <cmath>
namespace retro {
Carcass* SoftwareRenderer::findBody(bool creature,std::uint64_t slot){
 if(creature){const auto it=m_remains.find(slot);return it!=m_remains.end()&&it->second.carcass.built()?&it->second.carcass:nullptr;}
 const auto it=m_corpses.find(slot);return it!=m_corpses.end()&&it->second.carcass.built()?&it->second.carcass:nullptr;
}
void SoftwareRenderer::updateBodyGrab(const Game& game){
 const auto&grab=game.bodyGrab();auto&view=m_grabView;const float now=game.elapsed();
 const float dt=view.clock>0&&now>view.clock?std::min(.1f,now-view.clock):0.f;view.clock=now;
 // Another player's drag, put on this machine's copy of the body.
 for(const auto&[key,pose]:game.bodyPosesIn()){auto&done=m_followed[key];if(done==pose.serial)continue;
  Carcass*body=findBody(key.first,key.second);if(!body)continue;done=pose.serial;
  if(body->follow(pose.sections,pose.asleep)&&!key.first)m_corpses[key.second].moved=true;}
 // Let go: it falls and settles, still watched (and still sent) until it sleeps.
 if(view.holding&&(!grab.active||grab.serial!=view.serial)){if(Carcass*body=findBody(view.creature,view.slot))body->letGo();view.holding=false;view.tail=4.f;}
 const Vec2 mine=game.chunkOffset(game.level());
 auto toLevel=[&](Point3 p,int level){const Vec2 shift=mine-game.chunkOffset(level);return Point3{p.x+shift.x,p.y+shift.y,p.z};};

 if(grab.active&&grab.serial!=view.serial){
  view={};view.serial=grab.serial;view.clock=now;
  const auto&player=game.player();const float pitch=player.pitch/140.f;
  // A VR hand reaches along itself and only as far as an arm's end; the flat game along the look.
  const bool hand=grab.hand>=0;const float reach=hand?.55f:2.4f;
  const Point3 eye=hand?grab.from:Point3{player.pos.x,player.pos.y,player.z+player.eye},look=hand?grab.along:Point3{std::cos(player.angle)*std::cos(pitch),std::sin(player.angle)*std::cos(pitch),std::sin(pitch)};
  struct Candidate {bool creature;std::uint64_t slot;int level;Carcass*body;};std::vector<Candidate> bodies;
  const bool collar=grab.npc>=0&&size_t(grab.npc)<game.npcActors().size();
  const std::uint64_t collarSlot=0xA000000000000000ull|std::uint64_t(std::max(0,grab.npc));
  if(collar){const auto&npc=game.npcActors()[size_t(grab.npc)];
   // The man taken by the collar has no body yet: made now, on the press.
   const bool budget=m_corpseBudgetActive;m_corpseBudgetActive=false;humanCorpse(game,game.chunkWorld(npc.level),npc.level,npc.track(),npc.pose,grab.npc,collarSlot,false);m_corpseBudgetActive=budget;}
  auto offer=[&](bool creature,std::uint64_t slot,int level,Carcass&body){
   if(level<0||level>=game.chunkCount()||!body.built()||(level!=game.level()&&!game.chunkResident(level)))return;
   if(collar&&(creature||slot!=collarSlot))return;bodies.push_back({creature,slot,level,&body});};
  for(auto&[slot,corpse]:m_corpses)if(corpse.seen>now-1.f)offer(false,slot,corpse.level,corpse.carcass);
  for(auto&[slot,remains]:m_remains)offer(true,slot,int(slot>>32),remains.carcass);
  const Candidate*taken=nullptr;int section=-1;Point3 local{};float along=reach;
  for(const auto&body:bodies){int s=-1;Point3 l{};float far=0;if(body.body->pick(toLevel(eye,body.level),look,along,s,l,far)&&far<along){along=far;taken=&body;section=s;local=l;}}
  // A near miss takes the part nearest the line of sight (a hand, a foot), within 28 cm of it.
  for(float d=hand?0.f:.5f;!taken&&d<=(hand?.4f:2.2f);d+=hand?.08f:.15f){float best=.28f;
   for(const auto&body:bodies){const Point3 at=toLevel(eye+look*d,body.level);int s=-1;Point3 l{};if(!body.body->nearest(at,s,l))continue;const Point3 gap=body.body->held(s,l)-at;
    const float far=std::sqrt(gap.x*gap.x+gap.y*gap.y+gap.z*gap.z);if(far<best){best=far;taken=&body;section=s;local=l;along=d;}}}
  // By the collar the man is already chosen: his part nearest where the hand reaches.
  if(!taken&&collar&&!bodies.empty()){const auto&body=bodies.front();if(body.body->nearest(toLevel(eye+look*1.1f,body.level),section,local)){taken=&body;along=1.1f;}}
  Game::BodyGrabReport report;report.serial=grab.serial;report.status=Game::GrabNothing;
  if(taken){view.holding=true;view.creature=taken->creature;view.slot=taken->slot;view.level=taken->level;view.section=section;view.local=local;view.owed=taken->body->age();
   if(!taken->creature)m_corpses[taken->slot].moved=true;
   report={grab.serial,Game::GrabHeld,taken->level,taken->creature,taken->slot,section,local,along,taken->body->centre()};
   taken->body->hold(section,local,toLevel(hand?game.bodyGrabTarget():eye+look*std::clamp(along,.6f,1.6f),taken->level));}
  game.reportBodyGrab(report);
  return;
 }
 if(!view.holding&&view.tail<=0)return;
 Carcass*body=findBody(view.creature,view.slot);
 if(!body){if(view.holding){Game::BodyGrabReport report;report.serial=view.serial;report.status=Game::GrabSnagged;game.reportBodyGrab(report);view.holding=false;}view.tail=0;return;}
 const World&w=game.chunkWorld(view.level);
 if(view.holding){
  const Point3 target=toLevel(game.bodyGrabTarget(),view.level);body->hold(view.section,view.local,target);
  Game::BodyGrabReport report{view.serial,Game::GrabHeld,view.level,view.creature,view.slot,view.section,view.local,grab.reach,body->centre()};
  // Caught on something the hand has gone well past: it slips from the fingers.
  const Point3 gap=body->held(view.section,view.local)-target;
  // (Not while it is still coming: a quick turn leaves it far behind for a moment, and it follows.)
  const Point3 at=body->held(view.section,view.local),step=at-view.was;view.was=at;
  const bool coming=step.x*step.x+step.y*step.y+step.z*step.z>(.5f*dt)*(.5f*dt);
  view.snagged=gap.x*gap.x+gap.y*gap.y+gap.z*gap.z>1.3f*1.3f&&!coming?view.snagged+dt:0.f;if(view.snagged>.6f)report.status=Game::GrabSnagged;
  game.reportBodyGrab(report);
 }else{view.tail-=dt;if(body->asleep())view.tail=0;}
 {std::vector<Carcass::Solid> solids;corpseSolids(game,view.level,body->centre(),body->radius(),-1,solids);body->solids(std::move(solids));corpseLands(game,view.level,body->centre(),body->radius(),*body);}
 view.owed=std::clamp(view.owed,body->age(),body->age()+.1f)+dt;advanceCorpse(*body,w,view.owed,true);
 // Seen or not, it stays this body: drawing it is what keeps it otherwise.
 if(!view.creature){const auto it=m_corpses.find(view.slot);if(it!=m_corpses.end())it->second.seen=now;}
 else{const auto it=m_remains.find(view.slot);if(it!=m_remains.end())it->second.seen=now;}
 // To the match, fifteen times a second, and once more as it comes to rest.
 const bool last=!view.holding&&view.tail<=0;
 if(game.matchView().active&&(last||now-view.sent>=1.f/15.f)){view.sent=now;
  Game::BodyPoseNet pose;pose.level=view.level;pose.creature=view.creature;pose.slot=view.slot;pose.asleep=body->asleep();pose.centre=body->centre();pose.sections=body->following();
  auto&out=game.bodyPosesOut();if(out.size()<16)out.push_back(std::move(pose));}

}

// A guard shot down, taken by what is under the aim, dragged three metres (looking away part of it), let go.
bool SoftwareRenderer::testBodyDrag(){
 std::ofstream report("body-drag-test.txt");bool passed=true;
 auto check=[&](bool ok,const std::string&text){report<<(ok?"PASS":"FAIL")<<": "<<text<<'\n';report.flush();passed&=ok;};
 auto number=[](float v){char text[32];std::snprintf(text,sizeof text,"%.2f",double(v));return std::string(text);};
 auto storage=std::make_unique<SoftwareRenderer>(320,180);auto&d=*storage;
 if(!d.enableHardware()){check(false,"Vulkan required");return false;}
 d.setEnvironmentInspection(false);
 auto map=regression::room();auto guard=regression::guard({13.f,11.f},{13.f,11.f});guard.visual=ActorVisual::Cleanup;guard.ai.armed=true;guard.ai.weapon=2;guard.ai.dropsSidearm=true;map->actorTracks.push_back(guard);
 Game g(regression::campaign(map));auto&player=const_cast<Player&>(g.player());
 player.pos={11.2f,11.f};player.angle=0;player.pitch=0;
 g.update({},1.f/60);d.render(g);g.downSidearmCarriers();
 const std::uint64_t slot=0xA000000000000000ull;
 auto frame=[&](InputState input=InputState{}){g.update(input,1.f/60);d.render(g);};
 for(int i=0;i<300;++i)frame();
 auto found=d.m_corpses.find(slot);check(found!=d.m_corpses.end()&&found->second.carcass.built(),"the guard is a ragdoll");
 if(!passed)return false;
 check(found->second.carcass.asleep(),"he has gone down and switched off (asleep after 5 s, at "+number(found->second.carcass.age())+" s of simulation)");
 const Point3 lay=found->second.carcass.centre();const float built=found->second.carcass.age();
 // Look at him and press use.
 auto aim=[&](Point3 at){const Vec2 to=Vec2{at.x,at.y}-player.pos;player.angle=std::atan2(to.y,to.x);player.pitch=std::atan2(at.z-(player.z+player.eye),std::max(.05f,length(to)))*140.f;};
 aim(lay);InputState use{};use.use=true;frame(use);frame();
 check(g.bodyGrab().active&&g.bodyGrab().held&&g.bodyGrab().slot==slot,"use takes the part under the aim (section "+std::to_string(g.bodyGrab().section)+")");
 if(!g.bodyGrab().held){report<<"FAIL\n";return false;}
 for(int i=0;i<30;++i)frame();
 // Back three metres, the hand low before him.
 const float yaw=player.angle;const Vec2 back{-std::cos(yaw),-std::sin(yaw)};player.pitch=-45.f;
 bool kept=true,monotone=true;float last=built,worst=0;
 for(int i=0;i<180;++i){player.pos=player.pos+back*(3.f/180.f);frame();kept=kept&&g.bodyGrab().held;
  auto it=d.m_corpses.find(slot);if(it==d.m_corpses.end()||!it->second.carcass.built()){kept=false;break;}
  monotone=monotone&&it->second.carcass.age()+.001f>=last;last=it->second.carcass.age();
  const Point3 gap=it->second.carcass.held(g.bodyGrab().section,g.bodyGrab().local)-g.bodyGrabTarget();worst=std::max(worst,std::sqrt(gap.x*gap.x+gap.y*gap.y+gap.z*gap.z));}
 check(kept,"it stays in the hand the whole way");
 check(monotone,"it is the same body all the way, never made again");
 const Point3 dragged=d.m_corpses[slot].carcass.centre();const float moved=std::hypot(dragged.x-lay.x,dragged.y-lay.y);
 check(moved>2.f,"he is dragged ("+number(moved)+" m)");
 check(worst<1.f,"the part held keeps with the hand (at most "+number(worst)+" m behind)");
 const Vec2 where=g.npcActors()[0].pose.position;
 check(length(where-Vec2{dragged.x,dragged.y})<.4f,"the man the guards know of lies where the body does ("+number(length(where-Vec2{dragged.x,dragged.y}))+" m apart)");
 // Looking away, he is still held and still moves.
 const float held=player.angle;player.angle=held+kPi;const Point3 unseen=d.m_corpses[slot].carcass.centre();
 for(int i=0;i<60;++i){player.pos=player.pos+Vec2{std::cos(held),std::sin(held)}*(-1.f/60.f);frame();}
 const Point3 after=d.m_corpses[slot].carcass.centre();
 check(g.bodyGrab().held&&std::hypot(after.x-unseen.x,after.y-unseen.y)>.4f,"out of sight he is still dragged ("+number(std::hypot(after.x-unseen.x,after.y-unseen.y))+" m)");
 frame(use);frame();
 check(!g.bodyGrab().active,"use again lets him go");
 for(int i=0;i<300;++i)frame();
 auto&rest=d.m_corpses[slot].carcass;const Point3 end=rest.centre();
 check(rest.asleep(),"let go, he folds and switches off");
 aim(end);for(int i=0;i<60;++i)frame();
 const Point3 later=d.m_corpses[slot].carcass.centre();
 check(std::hypot(later.x-end.x,later.y-end.y)<.02f&&std::fabs(later.z-end.z)<.02f,"and stays where he was left");
 float low=1e9f;for(const auto&t:d.m_corpses[slot].carcass.triangles())for(const auto&v:t.v)low=std::min(low,v.p.z);
 check(low>-.07f,"nothing of him is through the floor (lowest "+number(low)+" m)");
 // The same pose, put on the same body on another machine.
 {Carcass&body=d.m_corpses[slot].carcass;const auto pose=body.following();const Point3 here=body.centre();
  check(body.follow(pose,true),"another player's pose fits the body");
  const Point3 there=body.centre();check(std::hypot(there.x-here.x,there.y-here.y)<.02f,"and puts it where theirs is");}
 // VR: a controller put to him and its grip closed; the part follows the hand, and opening the grip lets go.
 {auto&body=d.m_corpses[slot].carcass;const Point3 at=body.centre();
  player.pos={at.x-.7f,at.y};player.angle=0;player.pitch=0;
  Point3 hand{at.x,at.y,at.z+.12f};const Point3 down{0,0,-1};
  InputState vr{};vr.vrTracked=true;
  auto step=[&](bool grip){InputState in=vr;in.vrGrip[1]=grip;g.setVrHand(1,hand,down,true);frame(in);};
  step(false);{InputState in=vr;in.vrGrip[1]=true;in.use=true;g.setVrHand(1,hand,down,true);frame(in);}step(true);
  check(g.bodyGrab().active&&g.bodyGrab().held&&g.bodyGrab().hand==1,"VR: the right grip closed on him takes him");
  const float from=hand.z;for(int i=0;i<60;++i){hand.z=from+.6f*float(i+1)/60.f;step(true);}for(int i=0;i<30;++i)step(true);
  const bool still=g.bodyGrab().held;const Point3 gap=body.held(g.bodyGrab().section,g.bodyGrab().local)-hand;
  const float off=std::sqrt(gap.x*gap.x+gap.y*gap.y+gap.z*gap.z);
  check(still&&off<.6f,"VR: the part held goes up with the hand ("+number(off)+" m from it)");
  step(false);step(false);
  check(!g.bodyGrab().active,"VR: opening the grip lets him go");}
 report<<(passed?"PASS":"FAIL")<<'\n';return passed;
}
}
