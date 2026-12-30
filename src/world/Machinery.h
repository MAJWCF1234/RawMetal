#pragma once
// Things that are not square to the map, and things that will not stay where they were put: walls at an angle, parts on a
// MOVER, belts, track, carts, pipes for props, machines that hand things out and boxes that keep them (Machinery.cpp).
//
// One idea holds it all up. A Placement is a handful of plain boxes and one rigid Pose. Whoever wants to know what is in
// the way turns HIS question round into the placement's own frame, where the boxes are still square, and asks there. The
// rest of the engine goes on believing the world is made of upright boxes, and is right more often than it used to be.
#include "../core/Math.h"
#include "ScriptDefinition.h"
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace retro {
// Turn, then shift. Turns about the vertical only: `angle` radians, from east towards south, as a prefab's yaw does.
struct Pose {
 float c=1,s=0,x=0,y=0,z=0;
 static Pose turned(float angle,Vec2 about={},Point3 shift={}){Pose p;p.c=std::cos(angle);p.s=std::sin(angle);p.x=about.x-about.x*p.c+about.y*p.s+shift.x;p.y=about.y-about.x*p.s-about.y*p.c+shift.y;p.z=shift.z;return p;}
 // A thing set down at `at` whose own +y is its front, turned by a fixture's yaw (its front is then (sin yaw, cos yaw)).
 static Pose standing(Point3 at,float yaw){Pose p;p.c=std::cos(yaw);p.s=-std::sin(yaw);p.x=at.x;p.y=at.y;p.z=at.z;return p;}
 Vec2 way(Vec2 v)const{return {v.x*c-v.y*s,v.x*s+v.y*c};}
 Vec2 out(Vec2 v)const{return {v.x*c-v.y*s+x,v.x*s+v.y*c+y};}
 Point3 out(Point3 v)const{return {v.x*c-v.y*s+x,v.x*s+v.y*c+y,v.z+z};}
 Vec2 in(Vec2 v)const{const float dx=v.x-x,dy=v.y-y;return {dx*c+dy*s,-dx*s+dy*c};}
 Point3 in(Point3 v)const{const Vec2 p=in(Vec2{v.x,v.y});return {p.x,p.y,v.z-z};}
 Pose after(const Pose& first)const{Pose p;p.c=c*first.c-s*first.s;p.s=s*first.c+c*first.s;const Vec2 t=out(Vec2{first.x,first.y});p.x=t.x;p.y=t.y;p.z=z+first.z;return p;}
 float angle()const{return std::atan2(s,c);}
 bool still()const{return c==1&&s==0&&x==0&&y==0&&z==0;}
};
struct PlacedBox {float x1,y1,x2,y2,bottom,top;int lid=-1;bool mesh=false;int structure=-1;};   // lid: the STORAGE it shuts; gone while that one is open
struct Placement {
 std::vector<PlacedBox> boxes;   // in its own frame
 Pose rest,now;                  // where it was put, and where that has got to
 int mover=-1,cart=-1,belt=-1,machine=-1,store=-1,fixture=-1;
 int first=-1,count=0;           // the structures it is drawn as
 float x1=0,y1=0,x2=0,y2=0,bottom=0,top=0;   // round it all, in the world, for asking quickly
 bool moves()const{return mover>=0||cart>=0;}
};

// STRUCT and PRIM angle= and mover=, FIXTURE and LIGHT mover=.
struct AngledPart {enum What {Built,Fixture,Light} what=Built;size_t first=0,count=0;float angle=0;std::string mover;};

// MOVER|map|x|y|name=..: slides by dx,dy,dz, turns by `turn` degrees round (x,y), or spins there for ever.
struct Mover {
 std::string name;float x=0,y=0,dx=0,dy=0,dz=0,turn=0,spin=0,seconds=3,wait=1;bool loop=false,ease=true;
 StateId when=0,follows=0,place=0,going=0,arrived=0;   // _mm: how far along, in millionths, +1. _go: nobody named a state, so this one. _at: 1 at rest, 2 at the far end
 // Now.
 float at=0;Pose pose;bool fresh=true;   // fresh: read from a file and not yet told where it has got to
 Pose poseAt(float p)const{if(spin!=0)return Pose::turned(p*kTwoPi,{x,y});const float e=ease?p*p*(3-2*p):p;return Pose::turned(turn*kPi/180*e,{x,y},{dx*e,dy*e,dz*e});}
 static constexpr int Limit=64;
};
// CONVEYOR|map|x|y|z|length|width|yaw: a belt whose top is z over the floor. It runs the way it faces.
struct Conveyor {
 float x=0,y=0,z=.8f,length=3,width=.8f,yaw=0,speed=1;StateId when=0,follows=0;bool legs=true;
 // An item filter: what `takes` names is put off to one side (turn -1 left, 1 right) and counted in `sets`; the rest goes straight on.
 int takesModel=-1;StateId takesGroup=0,sets=0;int turn=0;
 float now=0,run=0;   // how fast this moment; how far it has run (for whoever draws it)
 bool sorts()const{return turn!=0;}
 static constexpr int Limit=96;
};
// TRACK|map|x1|y1|z1|x2|y2|z2|kind: straight rails. Ends within a hand's breadth of each other are joined.
inline constexpr const char* trackWords[]={"plain","powered","brake"},*machineWords[]={"dispenser","maker"},*storageWords[]={"crate","chest","locker","shelf"};
struct TrackPiece {enum class Kind:std::uint8_t {Plain,Powered,Brake,Count};Point3 a,b;Kind kind=Kind::Plain;float speed=4;StateId when=0,sets=0;
 int next[2]={-1,-1},nextEnd[2]={0,0};float length=0;static constexpr int Limit=256;
 Point3 at(float d)const{const float t=length>0?d/length:0;return a+(b-a)*t;}};
struct MineCart {
 float x=0,y=0;std::string name;StateId place=0,pace=0;   // section*100000+mm+1; mm a second, +100000
 int section=-1;float along=0,v=0,yaw=0,pitch=0,rolled=0;Point3 at{};bool braked=false,fresh=true;
 static constexpr float Long=1.72f,Wide=1.2f,Floor=.42f,Rim=1.16f;static constexpr int Limit=16;
};
// CHUTE|map|x1|y1|z1|x2|y2|z2|via=x,y,z;x,y,z: a tube that swallows loose things at one end and spits them out of the other.
struct ItemChute {std::vector<Point3> path;float speed=4,radius=.3f;bool glass=true;int takesModel=-1;StateId takesGroup=0,when=0,sets=0;static constexpr int Limit=32;
 float length()const{float l=0;for(size_t i=1;i<path.size();++i){const Point3 d=path[i]-path[i-1];l+=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}return l;}
 Point3 at(float d,Point3* way=nullptr)const{for(size_t i=1;i<path.size();++i){const Point3 v=path[i]-path[i-1];const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
   if(d<=l||i+1==path.size()){if(way)*way=v*(1/std::max(l,1e-4f));return path[i-1]+v*(std::min(d,l)/std::max(l,1e-4f));}d-=l;}return path.empty()?Point3{}:path.back();}};
// MACHINE|map|kind|x|y|z|yaw: hands things out, or takes some in and gives you something else.
struct ItemMachine {
 enum class Kind:std::uint8_t {Dispenser,Maker,Count} kind=Kind::Dispenser;Point3 at{};float yaw=0;std::string name;
 int gives=-1,stock=6;bool again=true;float every=0,speed=1.5f,seconds=3;StateId when=0,sets=0;
 struct Want {int model=-1;StateId group=0;int count=1;StateId have=0;};std::vector<Want> wants;
 StateId made=0,busy=0,seen=0,group=0;int worth=0;
 int firstSpawn=-1;   // where its stock starts in the map's props. Nothing is ever made: it was behind the wall the whole time.
 static constexpr int Limit=32,StockLimit=24;
 Point3 mouth()const{return kind==Kind::Dispenser?Point3{0,.52f,.92f}:Point3{.62f,.62f,.78f};}   // its own frame
};
// STORAGE|map|kind|x|y|z|yaw: a box with a lid, a locker, a chest, shelves. What is in it is really in it.
struct Storage {
 enum class Kind:std::uint8_t {Crate,Chest,Locker,Shelf,Count} kind=Kind::Crate;Point3 at{};float yaw=0,size=1;std::string name,locked;bool startOpen=false;int room=0;
 std::vector<std::pair<int,int>> holds;StateId open=0,need=0,count=0,full=0;
 float swing=0;       // the lid, now
 static constexpr int Limit=64;
 bool lidded()const{return kind!=Kind::Shelf;}
 Point3 outer()const{switch(kind){case Kind::Crate:return {1.4f*size,1.4f*size,.92f*size};case Kind::Chest:return {1.0f*size,.7f*size,.62f*size};case Kind::Locker:return {.9f*size,.64f*size,2.297f*size};default:return {1.6f*size,.55f*size,1.8f*size};}}
 int capacity()const{return room>0?room:kind==Kind::Crate?16:kind==Kind::Chest?6:kind==Kind::Locker?8:12;}
 // Where things stand in it: the boards, bottom up, in its own frame.
 std::vector<float> boards()const{switch(kind){case Kind::Crate:return {.12f*size};case Kind::Chest:return {.08f*size};case Kind::Locker:return {.12f*size,.74f*size,1.36f*size};default:return {.306f*size,.972f*size,1.656f*size};}}
};
}
