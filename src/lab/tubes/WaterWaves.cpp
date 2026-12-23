// The waves on the water (game/WaterField.h).
//
// water-waves (standalone): the patch by itself (speed, reflection, volume, dying down, the same twice, moving the patch
// under a running wave) and in the game (a crate rocks as a wave goes by, a wader leaves a wake, a dry map does nothing),
// and what a step costs.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/Buoyancy.h"
#include "game/EngineRegressionScene.h"
#include "renderer/WaterRipples.h"
#include "world/ModelIds.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
namespace retro::lab {
namespace {
std::string mm(double v){char b[32];std::snprintf(b,sizeof b,"%.2f mm",v*1000);return b;}
std::string num(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
bool anywhere(float,float){return true;}
void settle(WaterField& f,const WaterField::Open& open){for(int i=0;i<4;++i)f.step(WaterField::Step,open);}   // the mask arrives in slices
float peak(const WaterField& f,Vec2 from,Vec2 way,float to,float& where){float h=0;for(float d=0;d<to;d+=.02f){const float v=std::fabs(f.height(from+way*d));if(v>h){h=v;where=d;}}return h;}
std::shared_ptr<CustomCampaign> pool(bool wet=true){auto m=regression::room();m->definition.playerStart={2,2};if(wet)m->waterVolumes.push_back({3,6,11,14,-1.2f,-.05f});return regression::campaign(m);}

const bool waves=add({.name="water-waves",.summary="waves spread, bounce off walls, lose no water, die down and sleep; a crate rides them; a wader leaves a wake; the cost of a step",.standalone=+[]{
 std::ofstream report("water-waves-test.txt");bool passed=true;auto check=[&](bool ok,const std::string& name,const std::string& detail=""){report<<(ok?"PASS ":"FAIL ")<<name<<(detail.empty()?"":"  ("+detail+")")<<'\n';report.flush();passed&=ok;};
 // Out from where it fell, at the speed waves go.
 {WaterField f;f.centre({50,50});settle(f,anywhere);f.strike({50,50},.2f,.05f,.8f);float r1=0,r2=0;
  // Follow the leading crest: the furthest place still at a third of the tallest.
  auto front=[&]{float w=0;const float top=peak(f,{50,50},{1,0},6,w);float edge=0;for(float d=0;d<6;d+=.02f)if(std::fabs(f.height({50+d,50}))>top*.33f)edge=d;return edge;};
  for(int i=0;i<60;++i)f.step(WaterField::Step,anywhere);r1=front();const float h1=peak(f,{50,50},{1,0},6,r2);for(int i=0;i<120;++i)f.step(WaterField::Step,anywhere);r2=front();float w=0;const float h2=peak(f,{50,50},{1,0},6,w);
  check(r2-r1>1.2f&&r2-r1<2.2f&&h2<h1&&h1>.0005f,"a ring spreads and flattens","front "+num(r1)+" m at 1 s, "+num(r2)+" m at 3 s, peak "+mm(h1)+" then "+mm(h2));
  const float e=std::fabs(f.height({51.f,50})-f.height({50,51.f}));check(e<2e-4f,"it is as round as a square grid can make it",mm(e));
  int steps=0;for(;f.awake()&&steps<60*60;++steps)f.step(WaterField::Step,anywhere);check(!f.awake(),"left alone it goes flat and sleeps",num(steps/60.,1)+" s");}
 // A closed tank: nothing leaks through the walls, no water is lost, and the wave comes back.
 {const WaterField::Open tank=[](float x,float y){return x>48&&x<52&&y>48&&y<52;};WaterField f;f.centre({50,50});settle(f,tank);f.strike({50,50},.2f,.05f);
  auto volume=[&]{double v=0;for(float y=48.05f;y<52;y+=.05f)for(float x=48.05f;x<52;x+=.05f)v+=f.height({x,y})*.0025;return v;};float outside=0,back=0;double worst=0;
  for(int i=0;i<360;++i){f.step(WaterField::Step,tank);worst=std::max(worst,std::fabs(volume()));for(float d=2.15f;d<4;d+=.1f)outside=std::max(outside,std::fabs(f.height({50+d,50})));
   if(i==90)back=0;if(i>200)back=std::max(back,std::fabs(f.height({50,50})));}
  check(outside==0.f,"a wall is a wall",mm(outside)+" behind it");check(worst<2e-4,"the tank holds the water it held",num(worst*1e6,1)+" ml out at worst");check(back>.0004f,"the wave comes back off the walls",mm(back)+" in the middle after 3.3 s");}
 // The same every time.
 {auto run=[]{WaterField f;f.centre({50,50});for(int i=0;i<200;++i){if(i%17==3)f.strike({49.f+.01f*i,50.3f},.1f,.04f,.5f);f.shoulder({48.f+.02f*i,51},.27f,{1.2f,0},WaterField::Step);f.step(WaterField::Step,anywhere);}std::vector<std::int16_t> t(size_t(WaterField::N)*WaterField::N*4);f.pack(t.data());return t;};
  check(run()==run(),"the same trouble makes the same waves");}
 // The patch walks after the player; the wave stays where it was in the world.
 {WaterField f;f.centre({50,50});settle(f,anywhere);f.strike({51,50},.2f,.05f);for(int i=0;i<30;++i)f.step(WaterField::Step,anywhere);const float before=f.height({51.4f,50.1f});f.centre({52.3f,49.1f});const float after=f.height({51.4f,50.1f});
  check(std::fabs(before)>1e-4f&&std::fabs(before-after)<1e-6f,"moving the patch does not move the wave",mm(before)+" and "+mm(after));}
 // A crate, floating, with the water thrown about beside it.
 // (Game::waterLevel is what the water under it is said to be; whoever steps the crate has to ask it.)
 {Game g(pool());LabAccess::player(g).pos={2,2};Clutter c;c.kind=7;c.model=model::wooden_crate;c.dims=Game::propTraits(c.model).size;c.pos={7,10};c.z=-.3f;c.sleeping=false;LabAccess::clutter(g)={c};
  for(int i=0;i<300;++i)g.update({},1.f/60);
  const Vec2 at=LabAccess::clutter(g)[0].pos;LabAccess::waterSplash(g,{at.x+1.1f,at.y,-.05f},3.f,WaterSplashKind::Body);
  float lo=1e9f,hi=-1e9f,lowest=1e9f,highest=-1e9f;for(int i=0;i<180;++i){g.update({},1.f/60);const float level=g.waterLevel(g.world(),at.x,at.y),z=LabAccess::clutter(g)[0].z;lo=std::min(lo,level);hi=std::max(hi,level);lowest=std::min(lowest,z);highest=std::max(highest,z);}
  report<<"the crate itself moved "<<mm(highest-lowest)<<" (its own bob is about 17)\n";
  check(hi-lo>.006f&&hi-lo<.15f&&g.waterLevel(g.world(),2,2)<-999.f,"the water under a crate rises and falls with the wave",mm(hi-lo));
  Clutter still=c,ridden=c;still.z=ridden.z=-.2f;still.velocity=ridden.velocity={};still.vz=ridden.vz=0;for(int i=0;i<30;++i){buoyancy::step(still,-.05f,-1.2f,0,1,1.f/60);buoyancy::step(ridden,-.05f,-1.2f,0,1,1.f/60,{.2f,0});}
  check(ridden.velocity.x<still.velocity.x-.05f,"a float slides down the side of a wave",num(ridden.velocity.x-still.velocity.x)+" m/s");}
 // Wading.
 {Game g(pool());auto m=regression::room();m->definition.playerStart={13,8};m->waterVolumes.push_back({3,4,22,13,-.35f,-.03f});Game w(regression::campaign(m));LabAccess::setCamera(w,{12,8},w.world().floorHeight(12,8),0,0);
  InputState in;in.forward=true;float most=0;for(int i=0;i<90;++i){w.update(in,1.f/60);const Vec2 at=LabAccess::player(w).pos+w.chunkOffset(w.level());for(float b=.3f;b<2;b+=.1f)for(float s=-1;s<=1;s+=.2f)most=std::max(most,std::fabs(w.waterField().height(at-Vec2{b,s})));}
  const float gone=std::sqrt(lengthSq(LabAccess::player(w).pos-Vec2{12,8}));check(gone>1&&w.waterField().awake()&&most>.002f&&most<.12f,"a wader leaves a wake",num(gone)+" m walked, "+mm(most)+" behind");
  Game dry(pool(false));for(int i=0;i<120;++i)dry.update(in,1.f/60);check(!dry.waterField().awake(),"no water, no work");}
 // The cost, and only where they run is the surface cut fine (software renderer, headset).
 {Game g(pool());WaterField& f=LabAccess::waterField(g);const Vec2 o=g.chunkOffset(g.level());f.centre(Vec2{7,10}+o);for(int i=0;i<4;++i)g.update({},1.f/60);
  f.strike(Vec2{7,10}+o,.2f,.05f,.8f);const ripples::Field view{&f,o};g.update({},1.f/60);const auto cut=ripples::cut(view,3,6,11,14);float moving=0;for(const auto&c:cut.moving)moving+=(c.x2-c.x1)*(c.y2-c.y1);
  check(!cut.moving.empty()&&moving<8,"only the moving part of the surface is cut fine",num(moving)+" m2 of 64");
  WaterField busy;busy.centre({50,50});settle(busy,anywhere);std::vector<double> t;std::vector<std::int16_t> texels(size_t(WaterField::N)*WaterField::N*4);double pack=0;
  for(int i=0;i<240;++i){if(i%10==0)busy.strike({47.f+(i%7),47.f+(i%5)*1.5f},.2f,.04f,.6f);const auto a=std::chrono::steady_clock::now();busy.step(WaterField::Step,anywhere);const auto b=std::chrono::steady_clock::now();busy.pack(texels.data());pack+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-b).count();t.push_back(std::chrono::duration<double,std::milli>(b-a).count());}
  {auto plain=texels;busy.pack(texels.data());busy.pack(plain.data(),true);check(plain==texels&&std::any_of(plain.begin(),plain.end(),[](auto v){return v!=0;}),"packed four at a time it is the same waves","");}
  std::sort(t.begin(),t.end());report<<"a full patch: step median "<<num(t[120],3)<<" ms, worst "<<num(t.back(),3)<<" ms; pack "<<num(pack/240,3)<<" ms\n";
  check(t[120]<1.5,"a step over the whole patch is cheap",num(t[120],3)+" ms");}
 return passed;}});
}
}
