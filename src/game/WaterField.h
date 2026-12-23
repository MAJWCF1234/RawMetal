#pragma once
// The top of the water, when somebody has been at it: a patch of heights 16 m across that waves run over, bounce off
// the walls of and die down in. There is one patch, it follows the trouble, and it goes to sleep when it is flat, which
// is nearly always. It belongs to the game and not the renderer because crates ride on it.
// Coordinates are the campaign's (chunk offset plus map-local), so walking into the next map moves nothing.
// Not saved. Nobody has ever reloaded a game to check on a ripple.
#include "../core/Math.h"
#include <cstdint>
#include <functional>
#include <vector>
namespace retro {
class WaterField {
public:
 static constexpr int N=320;static constexpr float Cell=.05f,Span=N*Cell,Step=1.f/60;
 // Is there open water at this point of the campaign, up to the walls and whatever stands in it?
 using Open=std::function<bool(float,float)>;
 bool awake()const{return m_awake;}
 // Counts every change: the renderer uploads when it moves on.
 std::uint64_t serial()const{return m_serial;}
 float x0()const{return m_x;}
 float y0()const{return m_y;}
 bool covers(Vec2 p,float margin=0)const{return m_awake&&p.x>=m_x+margin&&p.y>=m_y+margin&&p.x<=m_x+Span-margin&&p.y<=m_y+Span-margin;}
 // Put the patch's middle at p. What it already holds stays where it was in the world.
 void centre(Vec2 p);
 // Something struck here: a dent `depth` deep and `radius` wide with the water it threw up round it (none is lost), and
 // the froth it made (0-1).
 void strike(Vec2 p,float radius,float depth,float froth=0);
 // Something is shouldering through at `velocity`: up in front, down behind.
 void shoulder(Vec2 p,float radius,Vec2 velocity,float dt);
 void step(float dt,const Open& open);
 void still();
 // Metres over the flat surface, and the lean (dh/dx, dh/dy). Zero anywhere the patch is not.
 float height(Vec2 p)const;
 Vec2 slope(Vec2 p)const;
 float froth(Vec2 p)const;
 // Is any of this rectangle moving? The box round all of it; false when nothing is.
 bool stirred(float x1,float y1,float x2,float y2)const;
 bool bounds(float& x1,float& y1,float& x2,float& y2)const;
 // For the picture: height (1 = 25 cm), lean x and y (1 = 2), froth, all as 16-bit signed shares.
 void pack(std::int16_t* rgba,bool plain=false)const;
private:
 static constexpr int S=N+2;
 static constexpr float Flat=6e-5f,Trace=1e-7f;
 float sample(const std::vector<float>& f,Vec2 p)const;
 void wake(Vec2 p);
 void maskRows(const Open& open);
 std::vector<float> m_h,m_v,m_open,m_froth,m_next;
 float m_x=0,m_y=0,m_rest=0;bool m_awake=false,m_frothy=false;int m_row0=N,m_row1=0,m_maskRow=0;std::uint64_t m_serial=0;
};
}
