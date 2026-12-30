// Things meeting standing water: the splash, its sound and who hears it. A round's splash is
// raised where the round is resolved (Hitscan.cpp); a prop's fall in by its buoyancy (Clutter.cpp,
// Buoyancy.cpp); the player's fall, steps and wake, and creatures' and people's steps, falls and
// bodies here, once a frame (Game::update). Each is a WaterSplash: Particles throws its spray and
// crown, and updateWaves sends its waves off over the surface (WaterField.h).
#include "Game.h"
#include "Buoyancy.h"
#include "../core/Tune.h"
#include <cmath>
namespace retro {
namespace {
// The splash sample (resource 248) by size: a big thing lower, louder and farther; a step a small
// high slap; each a shade apart (from where and when it fell). Loud ones are a stimulus: a guard
// turns to a body or a crate going into the water as to any crash.
SoundEvent splashSound(const WaterSplash& s,Vec2 at){
 const float p=s.power,shade=.94f+.12f*std::fabs(std::sin(s.point.x*12.9898f+s.point.y*78.233f+s.time*3.7f));
 SoundEvent e{Sound::WaterSplash,at,1,1,true,17,s.point.z};
 switch(s.kind){
  case WaterSplashKind::Step:e.gain=std::clamp(.12f+.42f*p,.1f,.42f);e.pitch=(1.32f-.25f*p)*shade;e.radius=10;e.aiRadius=-1;break; // the step itself is heard (stepHeard)
  case WaterSplashKind::Wake:e.gain=.08f+.06f*std::min(p,1.f);e.pitch=1.5f*shade;e.radius=7;e.aiRadius=-1;break;
  default:e.gain=std::clamp(.26f+.25f*p,.25f,1.f);e.pitch=std::clamp(1.18f-.12f*p,.8f,1.2f)*shade;e.radius=15+6*p;e.aiRadius=std::clamp(2.f+2.9f*p,2.5f,12.f);break;}
 return e;}
}
void Game::raiseWaterSplash(int level,Point3 point,Point3 direction,float power,WaterSplashKind kind,float delay){
 if(level<0||level>=chunkCount()||!chunkResident(level)||!std::isfinite(point.x+point.y+point.z))return;
 WaterSplash s{point,direction,m_elapsed+std::max(0.f,delay),level,std::clamp(power,.1f,3.f),kind,delay<=0};
 if(m_netPropsHost&&delay<=0&&(kind==WaterSplashKind::Shot||kind==WaterSplashKind::Entry))m_netStirs.push_back({level,2,point,direction,float(int(kind)),s.power});
 m_waterSplashes.push_back(s);if(m_waterSplashes.size()>64)m_waterSplashes.erase(m_waterSplashes.begin());
 if(s.sounded&&kind!=WaterSplashKind::Wake){const auto shift=chunkOffset(level)-chunkOffset(m_level);m_sounds.push_back(splashSound(s,Vec2{point.x,point.y}+shift));}
}
void Game::updateWater(float dt,bool bodies){
 // A splash that was due later (a body's collapse) sounds when it lands.
 for(auto&s:m_waterSplashes)if(!s.sounded&&s.time<=m_elapsed){s.sounded=true;if(s.kind!=WaterSplashKind::Wake&&s.level>=0&&s.level<chunkCount()&&chunkResident(s.level)){const auto shift=chunkOffset(s.level)-chunkOffset(m_level);m_sounds.push_back(splashSound(s,Vec2{s.point.x,s.point.y}+shift));}}
 // Any step (the player's, a creature's, a man's) with water over its foot slaps it: spray and a ring.
 const size_t end=m_sounds.size();
 for(size_t i=bodies?m_waterSoundsSeen:0;i<end;++i){const auto e=m_sounds[i];if(!footstepSound(e.sound)||!std::isfinite(e.z))continue;
  Vec2 local=e.position;const World& w=worldAt(local);const float feet=e.z-.04f,surface=w.waterSurface(local.x,local.y,e.z);
  if(surface<-999.f||surface-feet<.02f||surface-feet>1.6f)continue;
  // Shallow, a slap thrown up; deep, a push of water (the wake carries it).
  const float depth=surface-feet,power=std::clamp(.12f+e.gain*.55f,.12f,.55f)*(depth>.5f?.7f:1.f);
  raiseWaterSplash(w.level(),{local.x,local.y,surface},{0,0,-1},power,WaterSplashKind::Step);}
 m_waterSoundsSeen=m_sounds.size();
 if(!bodies){
  // The player: a jump or a fall into the water, and the wake waded through it.
  const auto wades=[&](Vec2 local,float feet,Vec2 velocity,float falling,float& lastFeet,float& way){
   const World& w=worldAt(local);const float surface=w.waterSurface(local.x,local.y,feet),drop=lastFeet-feet;
   if(surface>-999.f){
    if(lastFeet>=surface&&feet<surface&&drop>.005f&&drop<.6f){const float speed=std::max(falling,drop/std::max(dt,1e-3f));
     if(speed>1.2f)raiseWaterSplash(w.level(),{local.x,local.y,surface},{velocity.x,velocity.y,-speed},buoyancy::splashPower(70.f,speed),WaterSplashKind::Entry);}
    const float depth=surface-feet,speed=std::sqrt(lengthSq(velocity));
    if(depth>.12f&&depth<1.6f&&speed>.45f){way+=speed*dt;
     if(way>.32f){way=0;const Vec2 ahead=velocity*(.24f/speed);raiseWaterSplash(w.level(),{local.x+ahead.x,local.y+ahead.y,surface},{velocity.x/speed,velocity.y/speed,0},std::clamp(speed/3.6f,.25f,1.4f),WaterSplashKind::Wake);}}
    else way=0;
   }
   lastFeet=feet;};
  if(m_noclip)m_waterFeet=m_player.z;else wades(m_player.pos,m_player.z,m_velocity,-m_player.verticalVelocity,m_waterFeet,m_wakeWay);
  // A match's others get just as wet.
  for(const auto& p:m_remotePlayers)if(p.alive&&p.slot<m_remoteWater.size()){auto& f=m_remoteWater[p.slot];wades({p.position.x,p.position.y},p.position.z,p.velocity,0,f.feet,f.way);}
  return;
 }
 // Creatures here: one falling in, and a body going down where it died in the water (its collapse
 // lands a moment later). Each death counts on the creature (deathSerial); a new count is a new body.
 if(m_waterDeaths.size()!=m_enemies.size()){m_waterDeaths.resize(m_enemies.size());for(size_t i=0;i<m_enemies.size();++i)m_waterDeaths[i]=m_enemies[i].deathSerial;}
 for(size_t i=0;i<m_enemies.size();++i){auto&e=m_enemies[i];const bool fell=m_waterDeaths[i]!=e.deathSerial;m_waterDeaths[i]=e.deathSerial;
  const float surface=m_world.waterSurface(e.pos.x,e.pos.y,e.z);if(surface<-999.f)continue;
  const float size=e.scale*e.scale*e.scale;
  if(fell&&!e.alive&&!e.gone()&&e.deathTime<.5f&&surface>e.z+.04f)raiseWaterSplash(m_level,{e.pos.x,e.pos.y,surface},{0,0,-1},std::clamp(1.5f*std::sqrt(size)+.4f,.8f,3.f),WaterSplashKind::Body,.35f);
  if(e.verticalVelocity<-1.5f&&e.z<surface&&e.z-e.verticalVelocity*dt>=surface)raiseWaterSplash(m_level,{e.pos.x,e.pos.y,surface},{0,0,e.verticalVelocity},buoyancy::splashPower(70.f*size,-e.verticalVelocity),WaterSplashKind::Entry);}
 // People: a man going down (his body's fall, pose clip 4) in water.
 if(m_waterNpcDown.size()!=m_friendlyActors.size()){m_waterNpcDown.assign(m_friendlyActors.size(),0);for(size_t a=0;a<m_friendlyActors.size();++a)m_waterNpcDown[a]=m_friendlyActors[a].pose.clip==4;}
 for(size_t a=0;a<m_friendlyActors.size();++a){const auto&npc=m_friendlyActors[a];const bool down=npc.pose.clip==4;
  if(down&&!m_waterNpcDown[a]&&chunkResident(npc.level)){const World& w=chunkWorld(npc.level);const float surface=w.waterSurface(npc.pose.position.x,npc.pose.position.y,npc.pose.z);
   if(surface>npc.pose.z+.04f)raiseWaterSplash(npc.level,{npc.pose.position.x,npc.pose.position.y,surface},{0,0,-1},2.f,WaterSplashKind::Body,.4f);}
  m_waterNpcDown[a]=down;}
}
float Game::waterLevel(const World& w,float x,float y,float z)const{
 const float surface=w.waterSurface(x,y,z);if(surface<-999.f||!m_waterField.awake())return surface;
 const float h=m_waterField.height(Vec2{x,y}+chunkOffset(w.level()));constexpr float Dead=.004f;
 return surface+(h>Dead?h-Dead:h<-Dead?h+Dead:0.f)*tune("water.ride",1.f);}
// Lets it in and pumps it out. Everybody works it out for himself from the state: the host sends that, and a second's
// difference in how deep it is by now is nobody's quarrel. A map just come in, or a save, is where it was going.
void Game::updateDry(float dt){
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;World& w=level==m_level?m_world:m_chunks[size_t(level)].world;auto& rooms=w.dryRooms();
  for(int i=0;i<int(rooms.size());++i){auto& r=rooms[size_t(i)];if(!r.flood)continue;const float want=state(r.flood)!=0?1.f:0.f;
   // (A loaded game: a room that says how full it is comes back that full. One that does not has had time to settle.)
   const int kept=r.full?std::clamp(state(r.full),0,100):0;const auto [it,fresh]=m_dryFill.try_emplace({level,i},kept?kept*.01f:want);float& now=it->second;
   // (A guest runs his own pump, and the host's gauge has the last word: a few percent apart is the wire, more is a different room.)
   if(m_netPropsRemote&&r.full&&!fresh&&std::fabs(kept*.01f-now)>.06f)now=kept*.01f;
   if(!fresh&&now!=want){const float step=r.seconds>0?dt/r.seconds:1.f,before=now;now=want>now?std::min(want,now+step):std::max(want,now-step);
    // The first of it is the loudest.
    if(before==0&&want>0)raiseWaterSplash(level,{(r.x1+r.x2)*.5f,(r.y1+r.y2)*.5f,r.bottom+.05f},{0,0,-1},2.4f,WaterSplashKind::Body);}
   r.fill=now;r.moving=now!=want;
   // Whole percent, and 100 means full: a door that waits for it is not going to be told 99.6.
   if(r.full&&!m_netPropsRemote)if(const int level=now>=1?100:now<=0?0:std::clamp(int(now*100),2,99);state(r.full)!=level)setState(r.full,level);}}
}
// Everything that disturbs the water, once a frame, then the water itself (WaterField.cpp). Nothing here makes a sound or
// wakes a guard: that is all done by the splash that started it.
void Game::updateWaves(float dt){
 if(dt<=0)return;const Vec2 origin=chunkOffset(m_level),me=m_player.pos+origin;
 auto ready=[&](Vec2 p){auto far=[&](float reach){return lengthSq(p-me)>reach*reach;};
  if(!m_waterField.awake()){if(far(24))return false;m_waterField.centre(far(5)?p:me);}
  else if(!m_waterField.covers(p,1.f)){if(far(6.5f))return false;m_waterField.centre(me);}
  return true;};
 for(auto&s:m_waterSplashes)if(!s.rung&&s.time<=m_elapsed){s.rung=true;if(s.kind==WaterSplashKind::Wake||s.level<0||s.level>=chunkCount())continue;   // a wader shoulders his own way through, below
  const Vec2 p=Vec2{s.point.x,s.point.y}+chunkOffset(s.level);if(!ready(p))continue;const float big=std::pow(std::min(s.power,3.f),.7f);
  switch(s.kind){
   case WaterSplashKind::Shot:m_waterField.strike(p,.11f,.075f*big,.55f);break;
   case WaterSplashKind::Step:m_waterField.strike(p,.14f,.026f*std::min(1.f,s.power/.4f),.12f);break;
   case WaterSplashKind::Body:m_waterField.strike(p,.42f,.06f*big,.8f);break;
   default:m_waterField.strike(p,.16f+.06f*std::min(s.power,3.f),.07f*big,.75f);}}
 // Whoever is wading. Height and width of the body do not matter much; that it is moving does.
 auto wade=[&](const World& w,Vec2 at,float feet,float tall,float radius,Vec2 velocity){const float surface=w.waterSurface(at.x,at.y,feet);
  if(surface<-999.f||surface-feet<.06f||surface-feet>tall||lengthSq(velocity)<.02f||lengthSq(velocity)>150.f)return;const Vec2 p=at+chunkOffset(w.level());if(ready(p))m_waterField.shoulder(p,radius,velocity,dt);};
 {Vec2 at=m_player.pos;const World& w=worldAt(at);if(!m_noclip)wade(w,at,m_player.z,1.9f,.27f,m_velocity);}
 for(const auto& p:m_remotePlayers)if(p.alive){Vec2 at{p.position.x,p.position.y};const World& w=worldAt(at);wade(w,at,p.position.z,1.9f,.27f,p.velocity);}
 const size_t bodies=m_enemies.size()+m_friendlyActors.size();const bool known=m_waveBodies.size()==bodies&&m_waveLevel==m_level;m_waveBodies.resize(bodies);m_waveLevel=m_level;size_t k=0;
 for(const auto&e:m_enemies){const Vec2 was=m_waveBodies[k];m_waveBodies[k++]=e.pos;if(known&&e.alive&&!m_world.waterVolumes().empty())wade(m_world,e.pos,e.z,2.2f*e.scale,.3f*e.scale,(e.pos-was)*(1/dt));}
 for(const auto&n:m_friendlyActors){const Vec2 at=n.pose.position,was=m_waveBodies[k];m_waveBodies[k++]=at;if(known&&n.pose.clip!=4&&n.level>=0&&n.level<chunkCount()&&chunkResident(n.level)&&!chunkWorld(n.level).waterVolumes().empty())wade(chunkWorld(n.level),at,n.pose.z,1.9f,.27f,(at-was)*(1/dt));}
 // Props in the water: the ones on this map, because that is where you are looking.
 if(!m_world.waterVolumes().empty())for(const auto&c:m_clutter){if(c.broken||c.sleeping||(lengthSq(c.velocity)<.02f&&std::fabs(c.vz)<.08f))continue;
  const float surface=m_world.waterSurface(c.pos.x,c.pos.y,c.z);if(surface<-999.f||c.z>=surface||c.z+c.height()<=surface)continue;const auto e=c.extent();const float radius=std::clamp(std::max(e[0],e[1]),.08f,.6f);const Vec2 p=c.pos+origin;if(!ready(p))continue;
  m_waterField.shoulder(p,radius,c.velocity,dt*.7f);if(std::fabs(c.vz)>.08f)m_waterField.strike(p,radius,std::clamp(-c.vz,-1.5f,1.5f)*dt*.22f);}
 if(!m_waterField.awake()){m_waterFieldTime=0;return;}
 const auto open=[&](float x,float y){Vec2 at=Vec2{x,y}-origin;const World& w=worldAt(at);if(w.waterVolumes().empty())return false;const float surface=w.waterSurface(at.x,at.y);
  return surface>-999.f&&w.floorHeight(at.x,at.y)<surface-.012f&&w.fits(at.x,at.y,surface-.05f,.08f,false);};
 m_waterFieldTime=std::min(m_waterFieldTime+dt,.1f);for(;m_waterFieldTime>=WaterField::Step*.999f;m_waterFieldTime-=WaterField::Step)m_waterField.step(WaterField::Step,open);
}
}
