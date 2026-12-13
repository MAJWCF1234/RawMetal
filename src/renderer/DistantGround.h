#pragma once
#include "../world/World.h"
#include <array>
#include <cmath>
#include <vector>

namespace retro::detail {
// Surface Nets emits a pair of triangles for each crossing. On a regular
// flat patch at distance keep every edge vertex, so different LODs still
// meet exactly. Slopes, cave openings, overhangs and paint edges stay intact.
template<class Paint> std::vector<TerrainTriangle> distantGround(const std::vector<TerrainTriangle>& mesh,Paint paint){
 constexpr int W=World::Width,H=World::Height;
 std::array<int,W*H> cell{};
 for(size_t i=0;i+1<mesh.size();i+=2){
  const auto& t=mesh[i];const auto& u=mesh[i+1];
  if(t.material==TerrainCave||t.material!=u.material)continue;
  int x=int(std::round(t.a.x+.5f)),y=int(std::round(t.a.y+.5f));
  if(x<0||x>=W||y<0||y>=H)continue;
  auto matches=[&](TerrainVertex v,float dx,float dy){
   return v.x==x+dx&&v.y==y+dy&&v.z==t.a.z;
  };
  if(matches(t.a,-.5f,-.5f)&&matches(t.b,.5f,-.5f)&&matches(t.c,.5f,.5f)&&
     matches(u.a,-.5f,-.5f)&&matches(u.b,.5f,.5f)&&matches(u.c,-.5f,.5f)){
   auto& index=cell[y*W+x];index=index?-1:int(i+1);
  }
 }
 std::vector<TerrainTriangle> result;
 std::vector<bool> used(mesh.size());
 // Prefer broad uniform flats. Where an edge, a hole, a material change
 // or a cave rules out the larger patch, try the original smaller footprint.
 // Both fans preserve every edge vertex, including shared 8-to-4 boundaries.
 for(const int side:{8,4})for(int y=0;y+side<=H;++y)for(int x=0;x+side<=W;++x){
  int first=cell[y*W+x];if(first<=0||used[first-1])continue;
  const auto& t=mesh[first-1];const auto colour=paint(x,y);
  bool flat=true;
  for(int j=0;j<side&&flat;++j)for(int i=0;i<side;++i){
   const int n=cell[(y+j)*W+x+i]-1;
   if(n<0||used[n]||mesh[n].a.z!=t.a.z||mesh[n].material!=t.material||paint(x+i,y+j)!=colour){flat=false;break;}
  }
  if(!flat)continue;
  const auto centre=mesh[cell[(y+side/2)*W+x+side/2]-1].a;
  for(int j=0;j<side;++j)for(int i=0;i<side;++i){
   const int n=cell[(y+j)*W+x+i]-1;
   const auto& q=mesh[n];const auto& r=mesh[n+1];
   used[n]=used[n+1]=true;
   if(!j)result.push_back({centre,q.a,q.b,t.material});
   if(i+1==side)result.push_back({centre,q.b,q.c,t.material});
   if(j+1==side)result.push_back({centre,r.b,r.c,t.material});
   if(!i)result.push_back({centre,r.c,r.a,t.material});
  }
 }
 for(size_t i=0;i<mesh.size();++i)if(!used[i])result.push_back(mesh[i]);
 return result;
}
}
