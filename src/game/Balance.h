#pragma once
// How a man keeps his feet (Balance.cpp).
//
// Shove a man and he does not play "shoved". His weight goes over his feet; if it goes past them he puts a foot where it is
// going, and another, until it stops; his arms go out; a wall in reach is a wall to lean on; something behind his heels is
// how he ends up on the floor. A round in him folds him round it and his hand goes to the hole.
//
// He is an upside-down pendulum on two feet: 1 m of leg, a point of weight, and a rule for where the next foot goes (where
// the weight would come to rest if he stood on it: x + v/w). What the guard's mind does with its legs is its own business:
// all this is laid over it, and gives way as soon as he walks.
#include "../core/Math.h"
#include <array>
namespace retro { class Game; }
namespace retro::balance {
// What there is to draw (Game::npcBalance), in his map's own coordinates. Side 0 is the mesh's -x hand and foot.
struct Pose {
 Vec2 lean{};                              // how far his body goes over, per metre up (feet where they are)
 Vec2 fold{};                              // bent at the waist, radians, the way it points (world)
 float drop=0;                             // hips down (m): feet apart, knees giving
 std::array<Point3,2> foot{};std::array<float,2> footHold{0,0};   // where each sole is, and how much of that to believe
 // Walking (world/BipedWalker.h). base: how much of `foot` is a footbase, the flat shadow the lowest of the foot touches,
 // and not the middle of the sole; turned: the foot, from the way he faces; twist: his hips, from his shoulders.
 std::array<float,2> base{0,0},turned{0,0};float twist=0;bool stretch=false;
 // stretch: out of reach of a foot, he goes up on its toes (if it is `down`), and if that will not do his hips come down for it:
 // from `sank`, where they were last frame, by at most `give`.
 std::array<bool,2> down{true,true};std::array<float,2> level{};   // level: how much of the clip's heel up or toe up to take out
 float sank=0,give=1e9f;
 Vec2 hips{};                              // his hips, out from under his chest (m, his map's)
 std::array<Point3,2> hand{};std::array<float,2> handHold{0,0};
 // How much of each hand is on the hole in him, and where that is: right of his middle, proud of his chest, down from his
 // shoulders. hand has it too, on a man standing up straight; whoever draws him knows how he is really bent.
 std::array<float,2> onHole{0,0};Point3 hole{};
};
// He lost. From here he is the ragdoll's (Scene3D humanCorpse), from the pose and with the speed he went over at. Alive,
// mind you: out cold where he lands, as a man knocked down always was.
struct Fall {float at=0;Vec2 push{};Pose pose;};
const Fall* fallOf(const Game& game,size_t actor);
void floor(Game& game,size_t actor,Vec2 push);
}
