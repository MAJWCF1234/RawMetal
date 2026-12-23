#pragma once
#include "LookTuning.h"
#include <algorithm>
#include <cmath>
namespace retro {
// The player's eyes in the dark (docs/Systems/dark-vision.md). The picture is made by shaders/darkvision.glsl; this is
// the slow half: how dark it is, and how used to it they are. Seconds of play, never frames.
//
// The meter comes back from the exposure stage a frame or two late. Nobody's pupils have complained.
struct DarkMeter {float average=.1f,glare=.1f;bool valid=false;}; // log average and plain average of the scene's light
// In what light the dark picture starts, and where it is all there is (log average); the same for one pixel.
inline float darkGateLow(){static const float v=lookTune("darkLow",.003f);return v;}
inline float darkGateHigh(){static const float v=lookTune("darkHigh",.007f);return v;}
inline float darkPixelLow(){static const float v=lookTune("darkPixelLow",.003f);return v;}
inline float darkPixelHigh(){static const float v=lookTune("darkPixelHigh",.022f);return v;}
// The light left over in a place with none (starlight through a wall, call it): the share of a room's ambient that true
// darkness may not take. Unadapted it is far too little to see. Without it there is nothing out there to get used to.
inline float darkResidue(){static const float v=lookTune("darkResidue",.16f);return v;}
// A lit room gives a flat 0 here, not nearly 0: that is what keeps it the same picture, for free.
inline float sceneDark(float average){
 const float t=std::clamp((std::log(std::max(average,1e-5f))-std::log(darkGateLow()))/(std::log(darkGateHigh())-std::log(darkGateLow())),0.f,1.f);
 return 1-t*t*(3-2*t);}
struct DarkEyes {
 float dark=-1,adapted=1; // how dark the view is; how used to it. Below zero: just arrived
 // Rods take their time: AdaptSeconds from blind to all there is. Losing it is a second, less if it is a flash in the face.
 static float adaptSeconds(){static const float v=lookTune("darkAdapt",14.f);return v;}
 // What this much light lets them get used to: all of it in the dark, nothing in a lit room.
 static float allowed(float glare){const float t=std::clamp((std::log(std::max(glare,1e-5f))-std::log(.006f))/(std::log(.025f)-std::log(.006f)),0.f,1.f);return 1-t*t*(3-2*t);}
 // ceiling: the most they may reach whatever the meter says (a lit torch down a long hall meters as black).
 void step(float dt,const DarkMeter& m,float ceiling=1){
  const float want=sceneDark(m.average),may=std::min(allowed(m.glare),ceiling);
  if(dark<0){dark=want;return;} // a load, a jump: you have been in here a while
  if(!(dt>0))return;dt=std::min(dt,.5f);
  // Going dark is seen at once. Both ways end on the number itself: exp() alone never quite lets go of a lit room.
  dark+=(want-dark)*(1-std::exp(-dt/.18f));if(std::fabs(want-dark)<.004f)dark=want;
  if(may>adapted)adapted=std::min(may,adapted+dt/adaptSeconds());
  else{const float harsh=std::clamp((m.glare-.05f)/.5f,0.f,1.f);adapted=may+(adapted-may)*std::exp(-dt*(3+9*harsh));}
 }
};
}
