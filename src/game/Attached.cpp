// Attached things: a clock on its nail, an extinguisher on its bracket, a box somebody sank into the floor. They hold still
// for nothing, cost nothing, and are ordinary props the moment a hand or a decent blow says so. The extinguishers did this
// first, by model number, and shrugged off grenades while they were at it.
#include "Game.h"
#include <algorithm>
#include <cmath>
namespace retro {
// The speed a blow would give it, had it been loose, that takes it off (m/s).
static float holdOf(const Clutter& c){const int a=c.traits&&c.traits->attached>0?c.traits->attached:2;return a==1?.4f:a==2?1.4f:5.f;}
bool Game::jarAttached(int level,Clutter& c,float speed){
 if(!c.hung||c.inRock()||!std::isfinite(speed))return false;   // (the rock has its own ideas: digAt)
 const float hold=holdOf(c);
 // A guest's own solver has no say in what falls off the host's wall. It may rattle.
 const bool off=speed>=hold&&!(m_netPropsRemote&&!m_netPropApply);
 c.roll-=c.rattleRoll;c.rattleRoll=0;
 if(!off){if(speed<hold*.15f)return false;const bool quiet=c.rattle>.01f;c.rattle=std::clamp(.09f*speed/hold,.015f,.09f);c.rattleAt=0;if(quiet)return false;}
 else{c.hung=c.pinned=false;c.sleeping=false;c.restTime=0;c.rattle=0;}
 if(speed<1e5f){SoundEvent e{Sound::JunkMetal,c.pos+chunkOffset(level)-chunkOffset(m_level),off?.5f:.22f,off?.9f:1.5f,true,14,c.z+c.height()*.5f};e.aiRadius=off?7.f:3.f;m_sounds.push_back(e);}
 return off;}
void Game::rockAttached(float dt){
 for(int level=0;level<chunkCount();++level)if(level==m_level||chunkResident(level))for(auto& c:level==m_level?m_clutter:m_chunks[level].clutter)if(c.hung&&c.rattle>0){
  c.rattleAt+=dt;const float far=c.rattle*std::exp(-5*c.rattleAt),now=far<.002f?0:far*std::sin(c.rattleAt*27);c.roll+=now-c.rattleRoll;c.rattleRoll=now;if(far<.002f)c.rattle=0;}}
}
