#pragma once
// Whose legs these are (Stride.cpp): the walkers of world/BipedWalker.h, one for everybody near enough to look at.
#include "../world/BipedWalker.h"
#include "Balance.h"
#include <cstdint>
namespace retro {
enum class ActorVisual;
namespace stride {
// Most of the time his legs are the clip's, and hold and the feet in the pose come to nothing.
// phase: where in the walk clip his legs are; walk: how much of him is walking and not standing (0..1); hold: how much of
// his feet is the walker's business and not the clip's.
struct Legs {int clip=1;float phase=0,walk=0,hold=0;balance::Pose pose;Vec2 lean{};std::array<bool,2> down{};};
// Off: everybody walks the way they used to (the lab's before-and-after films).
inline bool Enabled=true;
constexpr float Near=26;        // metres; further than this nobody can tell, and nobody is asked
int body(ActorVisual visual);   // GaitTable's; -1: not a man
// Cycles a second for a man going that way with his nose over there; below 0 he is backing.
float rate(ActorVisual visual,Vec2 velocity,float yaw);int paces(ActorVisual visual,Vec2 velocity,float yaw);   // (and the clip he does it in)
// The renderer's names for people (Scene3D's emit slots): one with a mind, and one on a map's rails.
inline std::uint64_t minded(size_t actor){return 0xA000000000000000ull|actor;}
inline std::uint64_t railed(int level,size_t track){return 0xB000000000000000ull|(std::uint64_t(std::uint32_t(level))<<32)|track;}
}
}
