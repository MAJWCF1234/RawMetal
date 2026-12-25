#pragma once
#include "Limber.h"
#include "../world/World.h"
#include <functional>
// Where the hands and feet of something crawling a CHASE go. The clip says when each one comes down and how far out in
// front, the line says where that will be, and the ground under it says how high. So a hand lands once, stays exactly
// where it landed while the body hauls itself past, and lets go. It is worked out from nothing but how far along it is:
// no state, so a guest, a loaded save and a photograph all have the same hand in the same place.
namespace retro::handholds {
struct Stride {
 static constexpr int Samples=48;
 struct Limb {float down=0,up=.5f,reach=0,leave=0,side=0,rest=0;std::array<float,Samples> ahead{},height{};};   // down, up: phases. The rest is the mesh's own units, ahead of its middle
 std::array<Limb,4> limb{};float length=0;bool ok=false;   // 0, 1 the hands and 2, 3 the feet, the -x one first. length: what the body covers in one cycle
};
Stride learn(const Mesh& mesh,const limber::Skin& skin,int clip);
struct Hold {Point3 at{};bool planted=false;};
// Every limb, in the map's own space. scale: metres to one of the mesh's units. cycle: metres the body covers in a cycle.
std::array<Hold,4> holds(const Stride& stride,const Chase& line,const World& world,float along,float cycle,float scale);
}
