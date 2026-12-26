#pragma once
// The players' own legs: the walker the guards have (world/BipedWalker.h), under a body somebody else is steering. In a
// headset nobody tells us anything below the neck, so where the feet are is worked out from where the head has been going.
#include "../world/BipedWalker.h"
#include "Mesh.h"
namespace retro {
class Game;
class PlayerFeet {
public:
 biped::Walker w;
 float hold=0;                   // how much of the feet is ours
 void clear(){*this=PlayerFeet{};}
 // What his legs are in, as the game counts it (`stride`: metres a cycle), put right for the legs he has: not everybody's
 // are as long as the footsteps think. And somebody walking about his own room in a headset, with the stick alone, walks.
 void pace(int character,bool tracked,bool crouched,float mapAngle,float height,float stride,float dt,int& clip,float& phase);
 // root: under his body; mapAngle: the hips; height: of the whole body, metres. clip and phase: what the legs are in.
 void step(const Game& game,int character,Vec2 root,float z,float mapAngle,float height,int clip,float phase,float dt);
 // The posed body's legs, to where the feet are; `at`: where it is drawn, `centre` the middle of its mesh, `half` half its
 // height in mesh units. sink: knees bent this far (metres). Gives how far his middle came down (metres).
 float apply(Mesh& mesh,int character,Vec2 at,float z,float mapAngle,float scale,Point3 centre,float half,float sink);
private:
 float sag=0,dt=0,last=-1,cadence=0,own=0,given=-1;int lastClip=-1,level=-1;bool walking=false;
};
}
