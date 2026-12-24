#pragma once
// Getting up after a knockdown (GetUp.cpp): which clip, how long. The renderer lays the ragdoll's last pose into the clip's
// first (Scene3D drawActor), because no two men fall over alike and there are only two ways here of getting up.
#include "../world/World.h"
namespace retro::getup {
int clip(ActorVisual visual,bool faceDown);   // -1: a body with no such clip stays where it is
bool rising(ActorVisual visual,int clip);
float seconds(ActorVisual visual,bool faceDown);
}
