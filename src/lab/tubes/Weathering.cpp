// Weathering (the Campaign Builder's Weathering brush): cracks, dirt, rust, damp, worn and oil, painted on floors and
// up walls as WEAR records (Wetness.cpp bakeWeather, scene.frag).
//
// weathering: the masks, from authored marks:
//  - nothing painted, nothing baked: the flags that make the shader do any work stay 0;
//  - a mark up a wall is at its own height and on its own side, and a floor mark is on the floor only;
//  - the room has its say: dirt thicker in the corner than in the open, cracks by the door, damp down to the floor,
//    rust under what is bolted to the wall;
//  - a pass of nothing wipes; the bake is quick enough to brush by.
// Pictures: a wall and floor with each, before and after.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "game/EngineRegressionScene.h"
#include "world/ModelIds.h"
#include "renderer/Wetness.h"
#include <chrono>
#include <cstdio>
namespace retro::lab {
namespace {
constexpr float Ceiling=3.6f;constexpr int N=WetnessMask::Size;
std::string fixed(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
WearMark mark(int kind,float x1,float y1,float x2,float y2,float width,float amount){WearMark m;m.kind=kind;m.x1=x1;m.y1=y1;m.x2=x2;m.y2=y2;m.width=width;m.amount=amount;return m;}
WearMark up(WearMark m,float z1,float z2){m.z1=z1;m.z2=z2;return m;}
void walls(AuthoredMapData& m){m.definition.ceiling=Ceiling;m.definition.playerStart={12,5};m.layers[0].rows[10]=std::string(24,'#');}
void paint(AuthoredMapData& m){walls(m);
 // Left to right along the wall at y 10, and on the floor in front of it.
 const int kinds[]={WearMark::Dirt,WearMark::Crack,WearMark::Damp,WearMark::Rust,WearMark::Polish,WearMark::Oil};
 for(int i=0;i<6;++i){const float x=5.5f+2.6f*float(i);m.wearMarks.push_back(up(mark(kinds[i],x-.3f,9.85f,x+.3f,9.85f,1.9f,.85f),1.9f,1.9f));m.wearMarks.push_back(mark(kinds[i],x-.3f,8.f,x+.3f,8.f,1.8f,.85f));}
 for(float x:{7.f,12.f,17.f}){WorldLight lamp;lamp.position={x,6.5f};lamp.z=Ceiling-.1f;lamp.intensity=1.3f;lamp.range=9;m.lights.push_back(lamp);}}
WeatherMasks bake(const std::vector<WearMark>& marks,void(*more)(AuthoredMapData&)=nullptr){auto m=regression::room();walls(*m);m->wearMarks=marks;if(more)more(*m);
 const auto g=std::make_unique<Game>(regression::campaign(m));return bakeWeather(g->world(),0.f,Ceiling);}
int floorAt(const WeatherMasks& m,int channel,float x,float y){return m.floor.empty()?0:int(m.floor[size_t(int(y*4)*N+int(x*4))]>>(8*channel)&255u);}
int wallAt(const WeatherMasks& m,int channel,float x,float y,float z){if(z<m.low-.1f||z>m.high+.1f)return 0;const size_t k=size_t(std::clamp(int((z-m.low)/std::max(.01f,m.high-m.low)*(WeatherLevels-1)+.5f),0,WeatherLevels-1)+(channel>3?WeatherLevels:0)),i=(k*N+size_t(y*4))*N+size_t(x*4);
 return i<m.walls.size()?int(m.walls[i]>>(8*(channel%4))&255u):0;}
const bool tube=add({
 .name="weathering",.summary="the Weathering brush's marks: cracks, dirt, rust, damp, worn and oil on floors and up walls, each on its own side and at its own height, quick enough to brush by",
 .friends={"growth","floor-wear"},.fixtures={"weathering"},
 .author=[](Scene&,AuthoredMapData& m){paint(m);},
 .setup=[](Scene& s){LabAccess::setCamera(s.g(),{12.f,2.6f},0,kPi*.5f,0);},
 .capture=[](Scene& s,const Frame&){if(s.frame==40)s.shoot("all six");
  if(s.frame>=41&&s.frame<=46){const float x=5.5f+2.6f*float(s.frame-41);LabAccess::setCamera(s.g(),{x,6.f},0,kPi*.5f,-10.f);s.renderer->render(s.g());static const char* names[]={"dirt","cracks","damp","rust","worn","oil"};s.shoot(names[s.frame-41]);}},
 .metrics=[](Scene&,Report& rep){
  const auto none=bake({mark(WearMark::Dust,8,8,8,8,2,1),mark(WearMark::Oil,8,8,8,8,2,1)});
  rep.check("floor wear alone costs the shader nothing",none.flags==0&&none.floor.empty()&&none.walls.empty(),std::to_string(none.flags));
  const auto wall=bake({up(mark(WearMark::Crack,12,9.85f,12,9.85f,1.6f,.8f),1.8f,1.8f)});
  rep.check("a mark up a wall is there",wall.flags==2&&wallAt(wall,0,12,9.8f,1.8f)>170,std::to_string(wallAt(wall,0,12,9.8f,1.8f)));
  rep.check("not at the ceiling, not at the floor",wallAt(wall,0,12,9.8f,3.5f)==0&&wallAt(wall,0,12,9.8f,.1f)==0,"");
  rep.check("not on the other side of the wall",wallAt(wall,0,12,11.2f,1.8f)==0,std::to_string(wallAt(wall,0,12,11.2f,1.8f)));
  const auto ground=bake({mark(WearMark::Dirt,12,9,12,5,6.f,.8f)});
  rep.check("a floor mark is on the floor only",ground.flags==1&&ground.walls.empty(),std::to_string(ground.flags));
  rep.check("dirt lies thicker by the wall",floorAt(ground,1,12,9.7f)>floorAt(ground,1,12,6.f)+40,std::to_string(floorAt(ground,1,12,9.7f))+" against "+std::to_string(floorAt(ground,1,12,6.f)));
  const auto damp=bake({up(mark(WearMark::Damp,12,9.85f,12,9.85f,1.4f,.8f),1.f,1.f)}),high=bake({up(mark(WearMark::Damp,12,9.85f,12,9.85f,1.2f,.8f),2.6f,2.6f)});
  rep.check("damp near the floor comes up out of it",wallAt(damp,3,12,9.8f,.05f)>120,std::to_string(wallAt(damp,3,12,9.8f,.05f)));
  rep.check("damp up high runs down, not up",wallAt(high,3,12,9.8f,1.65f)>0&&wallAt(high,3,12,9.8f,3.55f)==0,std::to_string(wallAt(high,3,12,9.8f,1.65f)));
  const std::vector<WearMark> rust{up(mark(WearMark::Rust,12,9.85f,12,9.85f,1.2f,.8f),2.4f,2.4f)};
  const auto bare=bake(rust),box=bake(rust,[](AuthoredMapData& m){retro::Fixture f{model::med_floor_drain,{12.f,9.85f},2.1f,.5f,.2f,.5f,kPi,false};m.fixtures.push_back(f);});
  rep.check("rust bleeds from what is bolted up",wallAt(box,2,12,9.8f,1.3f)>wallAt(bare,2,12,9.8f,1.3f)+40,std::to_string(wallAt(box,2,12,9.8f,1.3f))+" against "+std::to_string(wallAt(bare,2,12,9.8f,1.3f)));
  const auto oil=bake({up(mark(WearMark::Oil,12,9.85f,12,9.85f,1.4f,.8f),1.8f,1.8f)});rep.check("oil and worn have their own bank",oil.flags==6&&wallAt(oil,5,12,9.8f,1.8f)>170,std::to_string(oil.flags));
  const auto wiped=bake({mark(WearMark::Dirt,12,6,12,6,4.f,.8f),mark(WearMark::Dirt,12,6,12,6,2.f,0.f)});
  rep.check("a pass of nothing wipes",floorAt(wiped,1,12,6)<8&&floorAt(wiped,1,12,7.4f)>0,std::to_string(floorAt(wiped,1,12,6)));
  // Two storeys share the heights: a mark on the upper slab must not fall between two, and dust and moss lie up there as well.
  {auto two=regression::room();walls(*two);two->wearMarks={up(mark(WearMark::Dirt,12,6,12,6,1.5f,.8f),3.85f,3.85f)};const auto g=std::make_unique<Game>(regression::campaign(two));const auto m=bakeWeather(g->world(),0.f,7.2f);
   const int k=std::clamp(int((3.85f-m.low)/std::max(.01f,m.high-m.low)*(WeatherLevels-1)+.5f),0,WeatherLevels-1),there=m.walls.empty()?0:int(m.walls[size_t((k*N+24)*N+48)]>>8&255u);rep.check("a mark on the floor upstairs is upstairs",m.flags==2&&there>100&&(int(m.walls[size_t((1*N+24)*N+48)]>>8&255u)==0),std::to_string(there));}
  {auto two=regression::room();two->wearMarks={up(mark(WearMark::Dust,8,6,8,6,2.f,.9f),3.6f,3.6f),up(mark(WearMark::Decay,16,6,16,6,2.f,.9f),3.6f,3.6f)};const auto g=std::make_unique<Game>(regression::campaign(two));const auto m=bakeWeather(g->world(),0.f,9.f);const auto wear=bakeWear(g->world());
   rep.check("dust and moss lie on the floor they were given",m.flags==6&&wallAt(m,6,8,6,3.6f)>170&&wallAt(m,7,16,6,3.6f)>170&&wallAt(m,6,8,6,2.6f)==0,std::to_string(wallAt(m,6,8,6,3.6f))+", "+std::to_string(wallAt(m,7,16,6,3.6f)));
   rep.check("and not on the one under it",(wear[size_t(24*N+64)]>>24)==0,std::to_string(wear[size_t(24*N+64)]>>24));}
  {const auto low=bake({up(mark(WearMark::Dirt,11,9.85f,13,9.85f,.4f,.9f),1.f,1.f)});rep.check("a hand's width of dirt stays a hand's width",wallAt(low,1,12,9.8f,1.f)>150&&wallAt(low,1,12,9.8f,1.35f)==0,std::to_string(wallAt(low,1,12,9.8f,1.f))+", "+std::to_string(wallAt(low,1,12,9.8f,1.35f)));}
  auto busy=regression::room();walls(*busy);for(int i=0;i<200;++i){const float x=2.f+float(i%20),y=2.f+float(i/20)*.7f;busy->wearMarks.push_back(i%2?mark(WearMark::Crack+i%4,x,y,x+1,y,2,.7f):up(mark(WearMark::Crack+i%4,x,9.85f,x+1,9.85f,2,.7f),1.8f,1.8f));}
  const auto g=std::make_unique<Game>(regression::campaign(busy));const auto from=std::chrono::steady_clock::now();for(int k=0;k<5;++k)bakeGround(g->world(),0.f,Ceiling);
  const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-from).count()/5;rep.check("200 marks still bake while you brush",ms<80,fixed(ms)+" ms");},
 .needsGpu=true});
}
}
