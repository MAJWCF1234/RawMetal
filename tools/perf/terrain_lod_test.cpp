// From a VS developer prompt at the repository root:
// cl /std:c++20 /EHsc /Isrc tools/perf/terrain_lod_test.cpp /Fe:.build/terrain_lod_test.exe
#include "renderer/DistantGround.h"
#include <cassert>
#include <iostream>
#include <set>
#include <tuple>

int main(){
 using namespace retro;
 std::vector<TerrainTriangle> faces;
 for(int y=0;y<4;++y)for(int x=0;x<4;++x){
  TerrainVertex a{x-.5f,y-.5f,2},b{x+.5f,y-.5f,2},c{x+.5f,y+.5f,2},d{x-.5f,y+.5f,2};
  faces.push_back({a,b,c});faces.push_back({a,c,d});
 }
 auto paint=[](int,int){return 0;};
 auto reduced=detail::distantGround(faces,paint);
 assert(faces.size()==32&&reduced.size()==16);
 auto edges=[](auto& tris){
  std::set<std::tuple<float,float,float,float>> boundary;
  double area=0;
  for(auto& t:tris){
   const float twice=(t.b.x-t.a.x)*(t.c.y-t.a.y)-(t.b.y-t.a.y)*(t.c.x-t.a.x);
   assert(twice>0);area+=twice/2;
   auto edge=[&](auto p,auto q){
    if(!boundary.erase({q.x,q.y,p.x,p.y}))boundary.emplace(p.x,p.y,q.x,q.y);
   };
   edge(t.a,t.b);edge(t.b,t.c);edge(t.c,t.a);
  }
  assert(area==16);return boundary;
 };
 assert(edges(faces)==edges(reduced));
 assert(detail::distantGround(faces,[](int x,int){return x>2;}).size()==32);
 faces.front().b.z+=.5f;assert(detail::distantGround(faces,paint).size()==32);
 faces.front().b.z-=.5f;faces.front().material=TerrainCave;
 assert(detail::distantGround(faces,paint).size()==32);
 faces.erase(faces.begin(),faces.begin()+2);assert(detail::distantGround(faces,paint).size()==30);
 std::cout<<"PASS terrain 32 to 16, identical boundary edges, area and winding, paint, slopes, caves and holes preserved\n";
}
