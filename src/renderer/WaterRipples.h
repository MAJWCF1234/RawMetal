#pragma once
// Moving water for whoever has to draw it as triangles: the software renderer and the headset. (The window's own shader
// reads the patch of waves straight, scene.frag.) The waves are the game's (game/WaterField.h); this only decides where a
// pool's surface has to be cut fine to show them.
#include "../game/WaterField.h"
#include <vector>
namespace retro::ripples {
// The patch as one map sees it: `shift` is that map's place in the campaign.
struct Field {
 const WaterField* water=nullptr;Vec2 shift{};
 float height(float x,float y)const{return water?water->height(Vec2{x,y}+shift):0.f;}
 Vec2 slope(float x,float y)const{return water?water->slope(Vec2{x,y}+shift):Vec2{};}
 bool touches(float x1,float y1,float x2,float y2)const{return water&&water->stirred(x1+shift.x,y1+shift.y,x2+shift.x,y2+shift.y);}
 bool bounds(float& x1,float& y1,float& x2,float& y2)const{if(!water||!water->bounds(x1,y1,x2,y2))return false;x1-=shift.x;x2-=shift.x;y1-=shift.y;y2-=shift.y;return true;}
};
// A basin's surface (its rectangle) cut for drawing: still cells drawn as before, and cells a wave
// crosses cut into `fine` x `fine` (at most `budget` small cells in all; coarser beyond).
struct Cut {struct Cell {float x1,y1,x2,y2;};std::vector<Cell> still,moving;int fine=8;};
Cut cut(const Field& field,float left,float near,float right,float far,float coarse=.5f,int fine=10,int budget=14000);
}
