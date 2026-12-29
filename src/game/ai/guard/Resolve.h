#pragma once
#include "Config.h"

namespace retro {
// These are decisions about movement only. Sensing, aim, damage, and permission
// to fire stay with the guard's existing controller.
struct GuardResolve {
 bool supported=false, covering=false, wounded=false;
 float holdDistance(GuardSquadRole role,float range,float normal)const{
  if(role==GuardSquadRole::Rusher||range<=0)return normal;
  // The rear guard keeps the lane. A wounded mover without support
  // hesitates at the edge of effective range instead of crowding the point.
  if(covering)return std::max(normal,range*.9f);
  if(wounded&&!supported)return std::max(normal,range*.94f);
  if(role==GuardSquadRole::Assault&&supported&&!wounded)
   return std::clamp(normal,range*.48f,range*.68f);
  return std::max(normal,range*(role==GuardSquadRole::Sharpshooter?.88f:.65f));
 }
 int regroupMs()const{
  // Stay inside the existing 1500 ms save format. A guard completing
  // a retreat still finishes it after the timer expires.
  return !supported||wounded?1500:covering?1250:950;
 }
};
}
