#pragma once
// Where the sea's light gets into a dry room (ZONE dry=): every pane with water on the other side of it, a pane in the roof,
// a hole in the floor with the sea standing in it, and the water in a room that is filling. scene.frag seaLight() throws
// the light through these, moving, because it came down through a surface that is.
#include "../world/World.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace retro {
struct SeaWindow {float x1,y1,z1,x2,y2,z2;int way=0,room=0;float depth=0;   // way: which way it faces into the room: 0 +x, 1 -x, 2 +y, 3 -y, 4 up, 5 down
 float cx()const{return (x1+x2)*.5f;}float cy()const{return (y1+y2)*.5f;}float cz()const{return (z1+z2)*.5f;}};
inline std::vector<SeaWindow> seaWindows(const World& w){
 std::vector<SeaWindow> out;const auto& rooms=w.dryRooms();if(rooms.empty())return out;
 auto roomAt=[&](float x,float y,float z){for(size_t i=0;i<rooms.size();++i)if(!rooms[i].gone()&&rooms[i].holds(x,y,z)&&z>rooms[i].level())return int(i);return -1;};
 auto sea=[&](float x,float y,float z){const float s=w.waterSurface(x,y,z);return s>z?s-z:-1.f;};
 // Panes in one frame are one window: a mullion is no reason to light the room twenty times.
 auto add=[&](SeaWindow s){for(auto& o:out){if(o.way!=s.way||o.room!=s.room)continue;const float gap=.35f;
   if(s.x1<o.x2+gap&&s.x2>o.x1-gap&&s.y1<o.y2+gap&&s.y2>o.y1-gap&&s.z1<o.z2+gap&&s.z2>o.z1-gap){o={std::min(o.x1,s.x1),std::min(o.y1,s.y1),std::min(o.z1,s.z1),std::max(o.x2,s.x2),std::max(o.y2,s.y2),std::max(o.z2,s.z2),o.way,o.room,std::max(o.depth,s.depth)};return;}}
  out.push_back(s);};
 auto pane=[&](float x1,float y1,float x2,float y2,float z1,float z2){const float dx=x2-x1,dy=y2-y1,dz=z2-z1,x=(x1+x2)*.5f,y=(y1+y2)*.5f,z=(z1+z2)*.5f,off=.3f;
  if(std::min({dx,dy,dz})>.2f||dx*dy+dy*dz+dx*dz<.06f)return;
  const bool flat=dz<=dx&&dz<=dy,alongY=dx<=dy;const float ox=!flat&&alongY?dx*.5f+off:0,oy=!flat&&!alongY?dy*.5f+off:0,oz=flat?dz*.5f+off:0;
  for(int side=1;side>=-1;side-=2){const int room=roomAt(x+ox*side,y+oy*side,z+oz*side);if(room<0)continue;const float deep=sea(x-ox*side,y-oy*side,z-oz*side);if(deep<0)continue;
   add({x1,y1,z1,x2,y2,z2,flat?(side>0?4:5):alongY?(side>0?0:1):(side>0?2:3),room,deep});return;}};
 for(int i=0;i<int(w.breakables().size());++i){const auto& b=w.breakables()[size_t(i)];if(b.material==17&&w.breakableIntact(i))pane(b.x1,b.y1,b.x2,b.y2,b.bottom,b.top);}
 for(int i=0;i<int(w.structures().size());++i)if(const auto& s=w.structures()[size_t(i)];s.material==17&&!w.isBreakableStructure(i))pane(s.x1,s.y1,s.x2,s.y2,s.bottom,s.top);
 for(size_t r=0;r<rooms.size();++r){const auto& room=rooms[r];if(room.gone())continue;const float top=w.waterSurface((room.x1+room.x2)*.5f,(room.y1+room.y2)*.5f);if(top<=room.bottom)continue;
  if(room.fill>0){out.push_back({room.x1,room.y1,room.level(),room.x2,room.y2,room.level(),4,int(r),top-room.level()});continue;}
  auto within=[&](float x,float y,float z){for(const auto& s:w.structures())if(x>s.x1&&x<s.x2&&y>s.y1&&y<s.y2&&z>s.bottom&&z<s.top)return true;return false;};
  SeaWindow hole{1e9f,1e9f,room.level(),-1e9f,-1e9f,room.level(),4,int(r),top-room.level()};constexpr float step=.5f;
  for(float y=room.y1+step*.5f;y<room.y2;y+=step)for(float x=room.x1+step*.5f;x<room.x2;x+=step){
   if(within(x,y,room.bottom+.4f))continue;   // the foot of a wall is not a hole, however little is under it
   if(w.supportBelow(x,y,room.bottom+.3f)>room.bottom-.35f||w.waterSurface(x,y,room.bottom-.3f)<room.bottom-.3f)continue;
   hole.x1=std::min(hole.x1,x-step*.5f);hole.y1=std::min(hole.y1,y-step*.5f);hole.x2=std::max(hole.x2,x+step*.5f);hole.y2=std::max(hole.y2,y+step*.5f);}
  if(hole.x2>hole.x1)out.push_back(hole);}
 return out;}
}
