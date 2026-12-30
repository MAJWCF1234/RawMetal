#pragma once
// Things that grow where they should not, moving. Each of these models has a calm loop and an upset one, made up vertex by vertex by
// tools/library/bake_growths.py because nobody has motion capture of a mushroom. Whoever draws the prop asks here how far each corner is from
// where it was modelled. No state: it is all worked out from the clock and where the thing stands, so a guest and a loaded save see the same.
#include "Mesh.h"
#include <vector>
namespace retro::growths {
struct Stir;
constexpr float Near=10,Far=13.5f;   // metres: it slows down and stops between these, and past them it is scenery and costs what scenery costs
bool moves(int model);
// Null when it does not move (or the mesh is not the one the frames were made from, in which case it had better not try).
const Stir* of(int model,const Mesh& mesh);
// How far every vertex is from home, in the mesh's own metres. amount 0..1 fades the lot, upset 0..1 goes from breathing to thrashing.
void pose(const Stir& stir,double seconds,float seed,float amount,float upset,std::vector<Point3>& from);
size_t vertex(const Stir& stir,size_t face,int corner);
}
