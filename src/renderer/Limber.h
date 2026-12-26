#pragma once
#include "Humanoid.h"
#include "../game/Balance.h"
// Bends a posed man where people bend, after his clip has had its say: feet put where they are standing, hands where they
// are reaching, folded at the waist (game/Balance.h). The baked banks carry no bones, so the joints are found the way the
// ragdoll finds them (Humanoid.h) and the skin near each is shared between the two sides of it.
namespace retro::limber {
struct Skin {
 // Per welded point of the rest mesh: up to three parts it goes with, and how much with each.
 struct Point {std::array<unsigned char,3> part{0,0,0};std::array<float,3> weight{1,0,0};};
 std::vector<Point> points;std::vector<int> corner;       // corner: triangle*3+k -> point
 std::array<std::vector<int>,16> seam;                    // corners round the joint each part hangs by
 std::array<std::vector<int>,2> tip,sole;                 // corners at the end of each hand; of each foot (side 0: -x)
 std::array<std::vector<int>,2> ball,heel;                // the front and the back of each sole
 std::array<Point3,2> ballRest{},heelRest{};              // where they are when he stands in his rest pose
 std::array<int,2> arm{},leg{};                           // which of the labels' two is the -x one (0 L, 1 R)
 std::vector<int> first;                                  // one corner for each point: the rest are the same place
 std::array<float,2> toe{};                               // from the ball to the tip
 float tall=1;bool ok=false;
};
// The flat shadow under a foot (world/BipedWalker.h): under its ball, wherever it is rolled to; y the lowest of it.
Point3 footbase(const Skin& skin,const std::vector<MeshTriangle>& posed,int side);
// How far his heel is up, against how he stands at rest (radians; below 0 the toe is).
float pitch(const Skin& skin,const std::vector<MeshTriangle>& posed,int side);
const Skin& skinOf(int key,const humanoid::Labels& labels,const std::vector<MeshTriangle>& bind);
const Skin& skinOfPlayer(int character,const std::vector<MeshTriangle>& bind);   // Settings::character
// Where it all goes this frame, in the mesh's own space.
struct Bend {
 std::array<Point3,16> from{},to{};std::array<std::array<Point3,3>,16> turn{};   // a part's point p: to + turn*(p-from)
 std::array<float,2> lacking{};                           // how far short of its foot each leg still was
 float sag=0;                                             // how far his hips came down because a leg was too short
 float sunk=0;                                            // how far his hips came down, a foot out of reach included
 Point3 hole{};                                           // where a hand goes to hold the hole in him
 Point3 carry(int part,Point3 p)const;
 Point3 chest(Point3 p)const;
};
// toMesh: a world point (his map's) into the mesh's space, before he leans. guns: his hands are the gun's, leave them.
Bend bend(const Skin& skin,const std::vector<MeshTriangle>& posed,const balance::Pose& pose,const std::array<Point3,2>& foot,const std::array<Point3,2>& hand,Point3 foldAxis,float fold,float drop,Point3 hole,bool guns);
// The same from where he stands: at is his feet, lean how far over he goes per metre up.
Bend bendAt(const Skin& skin,const std::vector<MeshTriangle>& posed,const balance::Pose& pose,Point3 at,float yaw,float scale,Vec2 lean,bool guns);
// Every joint by hand, over the clip (an authored animation, world/Animation.h): head, then AnimJoints in their order, each
// turn, lift, lean in radians. left: +1 where +x is the body's left (people), -1 where it is its right (creatures).
Bend posed(const Skin& skin,const std::vector<MeshTriangle>& faces,const std::array<float,3>& head,const std::array<std::array<float,3>,12>& joint,float left);
// Only the legs, on whatever pose is there already: the players' bodies. world(footbase) is given in the mesh's own space.
Bend plant(const Skin& skin,std::vector<MeshTriangle>& posed,const balance::Pose& pose,const std::array<Point3,2>& foot,float drop);
// The faces, bent.
void bendIn(const Skin& skin,const Bend& bend,std::vector<MeshTriangle>& posed);   // where they are
void apply(const Skin& skin,const Bend& bend,const std::vector<MeshTriangle>& posed,std::vector<MeshTriangle>& out);
}
