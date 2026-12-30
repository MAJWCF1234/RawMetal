#include "../../core/FrameProfile.h"
#include "../Game.h"
#include "../../world/CustomCampaign.h"
#include <fstream>
#include "../../core/Ray.h"
namespace retro {
std::vector<AiStimulus> Game::aiStimuli()const{
 std::vector<AiStimulus> out;
 for(const auto&event:m_sounds){
  if(event.speech>=0)continue; // Radio dialogue is not a new perception stimulus.
  if(event.aiRadius<0)continue; // Written for the player's ears alone (a creature's feet and breath).
  bool shot=gunshotSound(event.sound),step=footstepSound(event.sound);
  // A swing or a throw is a whoosh, not a report: what it hits is the noise.
  bool weapon=shot||event.sound==Sound::Pump||event.sound==Sound::Empty||(event.sound>=Sound::PistolDry&&event.sound<=Sound::PistolRack);
  bool impact=event.sound==Sound::WaterSplash||event.sound==Sound::WoodBreak||event.sound==Sound::WoodImpact||event.sound==Sound::PlasterBreak||event.sound==Sound::GlassShatter||event.sound==Sound::BottleBreak||event.sound==Sound::JunkMetal||event.sound==Sound::JunkGlass||event.sound==Sound::JunkSoft||event.sound==Sound::PunchHit||event.sound==Sound::Land||event.sound==Sound::LockerKnock||event.sound==Sound::LeadArc;
  bool danger=event.sound==Sound::LiftCrash||event.sound==Sound::LiftSnap;
  // A locker's latch, shut and bang carry like any door; its sting is score.
  bool locker=event.sound==Sound::LockerLatch||event.sound==Sound::LockerShut||event.sound==Sound::LockerBang;
  bool mechanism=event.sound==Sound::Door||locker||event.sound==Sound::Machine||event.sound==Sound::LiftMotor||event.sound==Sound::LiftCreak;
  // Continuous ambience has no discrete emitting position. Spatial machinery
  // and authored/mechanism events still provide genuine world stimuli.
  if(mechanism&&event.sound!=Sound::Door&&!locker&&!event.spatial)continue;
  if((!weapon&&!step&&!impact&&!danger&&!mechanism)||!std::isfinite(event.gain)||event.gain<=0||!std::isfinite(event.radius)||event.radius<=0||!std::isfinite(event.position.x)||!std::isfinite(event.position.y)||std::isinf(event.z))continue;
  auto source=event.spatial||std::isfinite(event.z)?event.position:m_player.pos;auto local=source;const auto&world=worldAt(local);
  float z=std::isfinite(event.z)?event.z:event.spatial?world.floorHeight(local.x,local.y)+.7f:m_player.z+m_player.eye;
  // Choke/takedown PunchHits carry farther than tossed junk — still under gunshot range.
  float impactCap=event.sound==Sound::PunchHit?10.f:6.f;
  float radius=event.aiRadius>0?event.aiRadius:std::min(event.radius,danger?20.f:weapon?14.f:step?4.5f:mechanism?8.f:impactCap)*std::sqrt(std::clamp(event.gain,0.f,1.f));
  int owner=event.owner;
  // NPC firearm sounds also appear in the general mixer. Attribute their
  // captured source so the duplicate cannot bypass own/friendly-shot filters.
  if(shot){auto global=source+chunkOffset(m_level);for(const auto&guardShot:m_guardShots)if(lengthSq(guardShot.source-global)<.0025f&&std::fabs(guardShot.z-z)<.05f){owner=guardShot.npc;break;}}
  unsigned category=danger?ai::SoundDanger:weapon?ai::SoundWeapon:impact?ai::SoundImpact:ai::SoundWorld;
  out.push_back({source,z,radius,event.gain,weapon||danger,owner,category,step});
 }return out;
}
bool Game::soundRayClear(Vec2 from,float fromZ,Vec2 to,float toZ,float nearTrim,float farTrim)const{
 perf::count(perf::SoundRay);
 auto delta=to-from;float dz=toZ-fromZ,distance=std::sqrt(lengthSq(delta)+dz*dz);if(distance<.001f)return true;
 float begin=std::max(0.f,nearTrim)/distance,finish=1-std::max(0.f,farTrim)/distance;
 while(begin<finish){
  float probe=begin+std::min(.00001f,(finish-begin)*.5f);auto point=from+delta*probe,local=point;const auto&world=worldAt(local);auto shift=local-point;
  if(!chunkResident(world.level())||local.x<0||local.x>=World::Width||local.y<0||local.y>=World::Height)return false;
  float next=finish;
  if(delta.x>.000001f)next=std::min(next,probe+(World::Width-local.x)/delta.x);else if(delta.x<-.000001f)next=std::min(next,probe-local.x/delta.x);
  if(delta.y>.000001f)next=std::min(next,probe+(World::Height-local.y)/delta.y);else if(delta.y<-.000001f)next=std::min(next,probe-local.y/delta.y);
  if(next<=begin)return false;
  if(!world.lightRayClear(from+delta*begin+shift,fromZ+dz*begin,from+delta*next+shift,fromZ+dz*next))return false;
  bool dynamic=world.hasLift()||!world.elevators().empty()||!world.placedMoving().empty()||world.cargoLift().x2>world.cargoLift().x1||std::any_of(world.actorTracks().begin(),world.actorTracks().end(),[](const auto&t){return t.platform;});
  if(dynamic||!world.doors().empty()){
   int steps=std::max(1,int(std::ceil((next-begin)*distance/.2f)));
   for(int i=0;i<=steps;++i){float t=begin+(next-begin)*float(i)/steps;auto p=from+delta*t+shift;float z=fromZ+dz*t;
    if(world.doorSeals(p.x,p.y,z,.015f)||(dynamic&&!world.fits(p.x,p.y,z,.015f,true,true)))return false;
   }
  }begin=next;
 }return true;
}
bool Game::testHearing(){
 std::ofstream report("hearing-test.txt");bool passed=true;auto check=[&](bool ok,const char*label){report<<label<<": "<<(ok?"PASS":"FAIL")<<'\n';report.flush();passed&=ok;};
 auto scene=[](bool stacked=false,bool wall=false){
  auto campaign=std::make_shared<CustomCampaign>();campaign->name="3D hearing validation";campaign->key=891237;
  auto map=std::make_shared<AuthoredMapData>();map->name="Hearing fixture";map->definition={{0,0},{18.5f,18.5f},0,Environment::Interior,false,8,.3f,42};
  AuthoredLayerData floor;for(auto&row:floor.rows)row=std::string(24,'.');if(wall)for(auto&row:floor.rows)row[10]='#';map->layers.push_back(floor);
  if(stacked){floor.elevation=3;floor.thickness=.2f;for(auto&row:floor.rows)row=std::string(24,'=');map->layers.push_back(floor);}
  campaign->maps.push_back(map);Game g(campaign);Enemy e{};e.pos=e.home=e.lastKnown={6.5f,6.5f};e.heading=0;g.m_enemies={e};g.m_sounds.clear();return g;
 };
 for(bool upper:{false,true}){auto g=scene(true);g.m_enemies[0].z=upper?3.f:0.f;Vec2 source{8.5f,6.5f};
  g.m_sounds.push_back({Sound::JunkMetal,source,1,1,true,17,3.04f});g.updateEnemies(.01f);const auto&e=g.m_enemies[0];
  report<<"floor observer="<<upper<<" state="<<int(e.state)<<" awareness="<<e.awareness<<" feet="<<e.z<<" goal="<<e.lastKnown.x<<','<<e.lastKnown.y<<','<<e.lastKnownZ<<'\n';
  check(upper?(e.state==Enemy::State::Investigate&&lengthSq(e.lastKnown-source)<.001f&&std::fabs(e.lastKnownZ-3)<.001f):e.awareness==0,"Identical XY sound selects its actual floor and is muffled by the separating slab");
 }
 {auto g=scene(true);Vec2 source{8.5f,6.5f};g.m_sounds.push_back({Sound::Shot,source,1,1,true,17,3.04f});g.updateEnemies(.01f);
  report<<"loud floor state="<<int(g.m_enemies[0].state)<<" awareness="<<g.m_enemies[0].awareness<<" goalZ="<<g.m_enemies[0].lastKnownZ<<'\n';
  check(g.m_enemies[0].state==Enemy::State::Investigate&&std::fabs(g.m_enemies[0].lastKnownZ-3)<.001f,"Loud sound heard through a floor retains upper-floor investigation height");
 }
 {auto original=scene();auto campaign=std::make_shared<CustomCampaign>(*original.m_customCampaign);auto map=std::make_shared<AuthoredMapData>(*campaign->maps[0]);map->structures.push_back({0,0,24,24,3,3.04f});campaign->maps[0]=map;Game g(campaign);g.m_enemies=original.m_enemies;
  g.m_sounds.push_back({Sound::JunkMetal,{8.5f,6.5f},1,1,true,17,4.2f});g.updateEnemies(.01f);check(g.m_enemies[0].awareness==0,"Exact acoustic trace blocks a four-centimetre slab that point samples can miss");
 }
 for(bool blocked:{false,true}){auto g=scene();auto campaign=std::make_shared<CustomCampaign>(*g.m_customCampaign);auto map=std::make_shared<AuthoredMapData>(*campaign->maps[0]);
  if(blocked)map->structures.push_back({7.4f,0,7.6f,24,0,8,false,3});campaign->maps[0]=map;Game test(campaign);test.m_enemies=g.m_enemies;
  test.m_sounds.push_back({Sound::JunkMetal,{9.5f,6.5f},1,1,true,17,.1f});test.updateEnemies(.01f);
  check(blocked?test.m_enemies[0].awareness==0:test.m_enemies[0].state==Enemy::State::Investigate,"Wall occlusion limits quiet-impact detection");
 }
 for(int rate:{60,120})for(bool crouch:{false,true}){auto g=scene();g.m_player.pos={3.7f,6.5f};g.m_player.angle=0;g.m_stepDistance=2;
  InputState input{};input.forward=true;input.crouch=crouch;g.updateMovement(input,1.f/rate);
  auto step=std::find_if(g.m_sounds.begin(),g.m_sounds.end(),[](const SoundEvent&e){return footstepSound(e.sound);});
  check(step!=g.m_sounds.end()&&std::isfinite(step->z)&&std::fabs(step->z-g.player().z-.04f)<.001f,"Real standing/crouched movement emits captured foot-contact height at 60/120 Hz");
  if(step==g.m_sounds.end())continue;auto source=step->position;g.m_player.pos={18.5f,18.5f};g.updateEnemies(.01f);
  check(crouch?g.m_enemies[0].awareness==0:(g.m_enemies[0].state==Enemy::State::Investigate&&lengthSq(g.m_enemies[0].lastKnown-source)<.001f),"Walking is heard where emitted while equivalent crouching remains undetected");
 }
 // Footsteps carry with the floor and the gait (stepHeard): steel furthest and
 // grass least, a sprint well over twice a walk, a crouch inside 1.1 m on any
 // floor (under the 1.25 m takedown reach). A creature hears a sprint six metres
 // off where a walk goes unheard, and the HUD's noise pips read the last step.
 {const Sound floors[]={Sound::Metal1,Sound::StepGravel1,Sound::Concrete1,Sound::StepDirt1,Sound::StepGrass1};bool ordered=true,quiet=true;float last=1e9f;
  for(auto f:floors){const float walk=stepHeard(f,false,false),sprint=stepHeard(f,false,true);report<<"step radius "<<int(f)<<": crouch "<<stepHeard(f,true,false)<<" walk "<<walk<<" sprint "<<sprint<<'\n';
   ordered&=walk<last&&sprint>walk*2;last=walk;quiet&=stepHeard(f,true,false)<=1.1f&&stepHeard(f,true,true)<=1.1f;}
  check(ordered&&quiet&&std::fabs(stepHeard(Sound::Concrete1,true,false)-.95f)<.01f&&std::fabs(stepHeard(Sound::Concrete1,false,false)-4.5f*std::sqrt(.48f))<.01f&&std::fabs(stepHeard(Sound::Concrete1,false,true)-7.5f)<.01f&&std::fabs(stepHeard(Sound::Metal1,false,true)-12)<.01f&&std::fabs(stepHeard(Sound::StepGrass1,false,false)-2.184f)<.01f,"A step carries by floor (steel 1.6, gravel 1.35, concrete 1, dirt .85, grass .7) and gait; on concrete a crouch and a walk carry as far as before, and a crouch stays inside 1.1 m on any floor");
 }
 {int pips[3]={};float noise[3]={};
  for(int gait=0;gait<3;++gait){auto g=scene();g.m_player.pos={6.5f,12.4f};g.m_player.angle=kPi*.5f;g.m_stepDistance=2;InputState input{};input.forward=true;input.crouch=gait==0;input.sprint=gait==2;g.updateMovement(input,1.f/60);
   auto step=std::find_if(g.m_sounds.begin(),g.m_sounds.end(),[](const SoundEvent&e){return footstepSound(e.sound);});noise[gait]=g.playerNoise();pips[gait]=int(std::ceil(noise[gait]*5.f-.01f));
   check(step!=g.m_sounds.end()&&std::fabs(step->aiRadius-(gait==0?.95f:gait==1?3.12f:7.5f))<.01f,"The player's step is written with its floor-and-gait hearing radius (crouch .95, walk 3.12, sprint 7.5 m on concrete)");
   if(step==g.m_sounds.end())continue;auto source=step->position;g.m_player.pos={18.5f,18.5f};g.updateEnemies(.01f);
   report<<"gait "<<gait<<" step at "<<source.x<<','<<source.y<<" radius "<<step->aiRadius<<" enemy state="<<int(g.m_enemies[0].state)<<" awareness="<<g.m_enemies[0].awareness<<" noise "<<noise[gait]<<" pips "<<pips[gait]<<'\n';
   if(gait)check(gait==2?(g.m_enemies[0].state==Enemy::State::Investigate&&lengthSq(g.m_enemies[0].lastKnown-source)<.001f):g.m_enemies[0].awareness==0,"A creature hears a sprint six metres off, where a walk goes unheard");
   if(gait==2){g.m_stepNoiseAge=.6f;const float held=g.playerNoise();g.m_stepNoiseAge=.85f;const float fading=g.playerNoise();g.m_stepNoiseAge=0;g.update({},.05f);const bool ages=g.m_stepNoiseAge>=.05f;g.m_stepNoiseAge=1.f;
    check(held==noise[2]&&fading>0&&fading<held&&g.playerNoise()==0&&ages,"The noise meter holds through a stride, then fades out by a second after the step");}
  }
  check(pips[0]==1&&pips[1]==2&&pips[2]==4,"The noise pips read one for a crouch, two for a walk and four for a sprint on concrete");
 }
 {auto g=scene(false,true);Clutter object;object.kind=3;object.pos={8.5f,6.5f};object.z=1.2f;object.vz=-4;g.m_clutter={object};
  for(int i=0;i<120&&g.m_sounds.empty();++i)g.updateClutter({},1.f/120);
  auto impact=std::find_if(g.m_sounds.begin(),g.m_sounds.end(),[](const SoundEvent&e){return e.sound==Sound::JunkMetal;});
  check(impact!=g.m_sounds.end()&&std::isfinite(impact->z)&&std::fabs(impact->z-g.m_clutter[0].height()*.5f)<.01f,"Falling-object sound is emitted at corrected floor contact");
  g.updateEnemies(.01f);check(g.m_enemies[0].state==Enemy::State::Investigate&&lengthSq(g.m_enemies[0].lastKnown-object.pos)<.001f&&lengthSq(g.m_enemies[0].lastKnown-g.player().pos)>1,"Wall-hidden object impact attracts the enemy without revealing the thrower");
 }
 {auto g=scene(false,true);Clutter object;object.kind=3;object.pos={6.7f,6.5f};object.z=.3f;object.velocity={-3,0};object.projectile=true;g.m_clutter={object};g.updateClutter({},.01f);
  auto hit=std::find_if(g.m_sounds.begin(),g.m_sounds.end(),[](const SoundEvent&e){return e.sound==Sound::PunchHit;});
  check(hit!=g.m_sounds.end()&&g.m_enemies[0].hp==105&&lengthSq(g.m_enemies[0].lastKnown-hit->position)<.001f&&lengthSq(g.m_enemies[0].lastKnown-g.player().pos)>1,"Direct thrown-object hit records the impact instead of the hidden player's position");
 }
 {auto g=scene();auto before=g.player();Point3 origin{8.5f,6.5f,4.2f};g.setVrAim(origin,{1,0,0},true);g.shoot();
  auto shot=std::find_if(g.m_sounds.begin(),g.m_sounds.end(),[](const SoundEvent&e){return e.sound==Sound::Shot;});
  check(shot!=g.m_sounds.end()&&lengthSq(shot->position-Vec2{origin.x,origin.y})<.001f&&std::fabs(shot->z-origin.z)<.001f&&g.player().pos.x==before.pos.x&&g.player().z==before.z,"VR gunshot retains tracked weapon origin after view pose restoration");
 }
 {auto original=scene(true);auto campaign=std::make_shared<CustomCampaign>(*original.m_customCampaign);auto map=std::make_shared<AuthoredMapData>(*campaign->maps[0]);
  TimedSequence timer;timer.timerState=stateId("hearing_clock");timer.finishState=stateId("hearing_done");timer.soundIntervalMs=1;map->timedSequences.push_back(timer);
  ActorTrack actor;actor.timerState=timer.timerState;actor.keys={{0,{8.5f,6.5f},3,0},{30000,{8.5f,6.5f},3,0}};map->actorTracks.push_back(actor);
  map->sequenceCues.push_back({timer.timerState,1,Sound::Shot,{10.5f,6.5f},1,1,"",3.04f});campaign->maps[0]=map;Game g(campaign);g.m_enemies=original.m_enemies;g.m_enemies[0].z=3;g.setState(timer.timerState,1);g.updateMechanisms(.01f);
  auto tick=std::find_if(g.m_sounds.begin(),g.m_sounds.end(),[](const SoundEvent&e){return e.sound==Sound::Metal1;});
  check(tick!=g.m_sounds.end()&&lengthSq(tick->position-Vec2{8.5f,6.5f})<.001f&&std::fabs(tick->z-3.04f)<.001f,"Sequence footsteps originate at their actor instead of the player");
  g.updateEnemies(.01f);check(g.m_enemies[0].state==Enemy::State::Investigate&&lengthSq(g.m_enemies[0].lastKnown-Vec2{10.5f,6.5f})<.001f&&std::fabs(g.m_enemies[0].lastKnownZ-3)<.001f,"Authored elevated cue uses exact source height and strongest audible stimulus");
  report<<"cue state="<<int(g.m_enemies[0].state)<<" goal="<<g.m_enemies[0].lastKnown.x<<','<<g.m_enemies[0].lastKnown.y<<','<<g.m_enemies[0].lastKnownZ<<'\n';
 }
 {auto g=scene();g.m_player.pos={8.5f,6.5f};g.updateEnemies(.01f);auto remembered=g.m_enemies[0].lastKnown;g.m_player.pos={18.5f,18.5f};g.m_sounds.clear();g.updateEnemies(.01f);
  check(lengthSq(remembered-Vec2{8.5f,6.5f})<.001f&&lengthSq(g.m_enemies[0].lastKnown-remembered)<.001f,"Losing sight preserves the last visible position instead of following the hidden player");
 }
 for(bool blocked:{false,true}){auto original=scene();auto campaign=std::make_shared<CustomCampaign>(*original.m_customCampaign);campaign->maps.clear();
  for(int level=0;level<2;++level){auto map=std::make_shared<AuthoredMapData>(*original.m_customCampaign->maps[0]);map->definition.origin={float(level*24),0};map->openEast=level==0;map->openWest=level==1;
   if(level){map->layers[0].elevation=2;if(blocked)map->structures.push_back({1,0,1.1f,24,2,8});}else map->structures.push_back({20,6,24,7,1.8f,2});campaign->maps.push_back(map);
  }
  Game g(campaign);Enemy e{};e.pos=e.home=e.lastKnown={22.5f,6.5f};e.z=2;e.heading=0;g.m_enemies={e};g.m_sounds={{Sound::JunkMetal,{27.5f,6.5f},1,1,true,17,2.04f}};g.updateEnemies(.01f);
  check(blocked?g.m_enemies[0].awareness==0:(g.m_enemies[0].state==Enemy::State::Investigate&&std::fabs(g.m_enemies[0].lastKnownZ-2)<.001f),"Cross-chunk hearing uses the neighbor's geometry and source-floor elevation");
  if(!blocked){g.m_enemies.clear();g.m_player.pos={24.1f,6.5f};g.crossChunkBoundary();check(g.level()==1&&std::fabs(g.m_sounds[0].position.x-3.5f)<.001f&&std::fabs(g.m_sounds[0].z-2.04f)<.001f,"Sound chunk handoff changes XY and preserves absolute height");}
 }
 for(int invalid=0;invalid<4;++invalid){auto g=scene();SoundEvent noise{Sound::JunkMetal,{8.5f,6.5f},1,1,true,17,.04f};
  if(invalid==0)noise.gain=std::numeric_limits<float>::quiet_NaN();if(invalid==1)noise.radius=-1;if(invalid==2)noise.z=std::numeric_limits<float>::infinity();if(invalid==3)noise.position.x=std::numeric_limits<float>::quiet_NaN();
  g.m_sounds.push_back(noise);g.updateEnemies(.01f);check(g.m_enemies[0].awareness==0,"Invalid acoustic inputs cannot alert or relocate an enemy");
 }
 for(const char*height:{"","|3.04","|nan"}){std::ofstream file("hearing-cue-fixture.txt");
  file<<"--- CUSTOM_CAMPAIGN_DATA_START ---\nCAMPAIGN|Hearing|0\nMAP|0|Room|0|0|18.5|18.5|0|0|8|0.3||0|0|0|0|0\nLAYER|0|0|Ground|0|0.2\n";
  for(int row=0;row<24;++row)file<<"ROW|0|0|"<<row<<"|"<<std::string(24,'.')<<'\n';
  file<<"TIMED_SEQUENCE|0|clock|done|0|0|24|24|-100|100|30000|16000|0|16000|2|1|1\nSEQUENCE_CUE|0|clock|1|0|8.5|6.5|1|1|Caption"<<height<<"\n--- CUSTOM_CAMPAIGN_DATA_END ---\n";file.close();bool accepted=false;float z=0;
  try{auto loaded=loadCustomCampaignFile("hearing-cue-fixture.txt");z=loaded->maps[0]->sequenceCues[0].z;accepted=true;}catch(const std::exception&){}
  check(*height==0?(accepted&&std::isnan(z)):std::string_view(height)=="|nan"?!accepted:(accepted&&std::fabs(z-3.04f)<.001f),"Custom cue parser preserves legacy records, accepts elevation and rejects nonfinite height");
 }
 return passed;
}
}

namespace retro {
bool Game::hearingRayClear(Vec2 from,float fromZ,Vec2 to,float toZ)const{
 if(!soundRayClear(from,fromZ,to,toZ))return false;Point3 a{from.x,from.y,fromZ},delta{to.x-from.x,to.y-from.y,toZ-fromZ};auto origin=chunkOffset(m_level);
 for(int level=0;level<chunkCount();++level)if(chunkResident(level)){auto shift=origin-chunkOffset(level);auto local=a+Point3{shift.x,shift.y,0};const auto&w=chunkWorld(level);for(const auto&s:w.structures())if(s.material==17&&rayBoxFraction(local,delta,{s.x1,s.y1,s.bottom},{s.x2,s.y2,s.top})<1)return false;}
 return true;
}
}
