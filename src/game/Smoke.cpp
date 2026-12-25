// Smoke, extinguisher powder, and air that moves.
//
// Smoke is a quantity, not a picture of one. Every map with any in it has a coarse box of air (cells a metre across and
// 60 cm tall); fires put soot in, it climbs, spreads under the ceiling, fills the room from the top down, leaks through
// whatever is open and thins out. What is drawn (Particles.cpp) and what an eye cannot see through (smokeThrough) are
// read off the same cells, so if you cannot see him, he cannot see you. Crouch: the good air is at the bottom.
//
//  - Powder is the white stuff out of an extinguisher. Same cells, but it sinks, and it is gone in seconds.
//  - A map's own smoke, steam and fire EMITTERs are not run through this: they are where they are drawn, all day long,
//    and a room somebody dressed with one should not be full by lunchtime. They do stop an eye where they stand.
//  - Wind is an EMITTER of kind 11 (World.h ParticleKind::Wind), or an extraction fan on a wall. It pushes smoke,
//    leans flames (and what they light), and stirs cloth. An extractor swallows what reaches it.
//  - A match's guest runs its own, off the fires it is told of. It decides nothing with it, it only has to look right.
#include "Game.h"
#include "SaveSections.h"
#include "../core/Tune.h"
#include "../world/ModelIds.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
namespace retro {
namespace {
constexpr int N=24,H=12,Cells=N*N*H;constexpr float Tall=.6f,Step=.2f;
constexpr int MostRays=260;        // a step: what it has not looked at yet is shut until it has
constexpr float SootLives=38,PowderLives=8,OutLives=5;
struct Draft {Point3 at{},way{};float reach=0,half=0,swell=0,speed=0;bool takes=false;int emitter=-1;};
struct Plume {Point3 at{},way{};float size=0,swell=0,thick=0;int emitter=-1;};
struct Ore {Point3 at{};float reach=0;};
struct Air {const void* of=nullptr;bool open=false;std::vector<Draft> drafts;std::vector<Plume> plumes;std::vector<Ore> ores;};
struct Cloud {
 int level=0;float base=0;std::vector<float> soot,powder,soot2,powder2;
 std::vector<std::uint16_t> faces;   // six ways out of each cell, two bits each: 0 not looked at, 1 open, 2 shut
 std::vector<char> doors;            // tiles by a door: looked at every time
 std::vector<int> live;
 Cloud(int l,float b):level(l),base(b),soot(Cells),powder(Cells),soot2(Cells),powder2(Cells),faces(Cells),doors(N*N){}
 static int index(int x,int y,int z){return x+N*(y+N*z);}
 Point3 middle(int i)const{return {float(i%N)+.5f,float(i/N%N)+.5f,base+(float(i/(N*N))+.5f)*Tall};}
 int at(Point3 p)const{const int x=int(std::floor(p.x)),y=int(std::floor(p.y)),z=int(std::floor((p.z-base)/Tall));return x<0||y<0||z<0||x>=N||y>=N||z>=H?-1:index(x,y,z);}
 // Down (k<0) or up by whole layers, everything staying where it is in the world.
 void shift(int k){auto move=[&](std::vector<float>& v){std::vector<float> n(Cells);for(int z=0;z<H;++z)if(const int from=z+k;from>=0&&from<H)std::copy_n(v.begin()+from*N*N,N*N,n.begin()+z*N*N);v=std::move(n);};
  move(soot);move(powder);move(soot2);move(powder2);base+=float(k)*Tall;std::fill(faces.begin(),faces.end(),std::uint16_t(0));}
};
// (Stays put while the list grows, and copies when the Game is copied. The library sells the two separately.)
struct Kept:std::unique_ptr<Cloud> {using std::unique_ptr<Cloud>::unique_ptr;Kept(std::unique_ptr<Cloud> c):std::unique_ptr<Cloud>(std::move(c)){}Kept(Kept&&)=default;Kept& operator=(Kept&&)=default;
 Kept(const Kept& o):std::unique_ptr<Cloud>(o?std::make_unique<Cloud>(*o):nullptr){}Kept& operator=(const Kept& o){reset(o?new Cloud(*o):nullptr);return *this;}};
struct Works {std::vector<Air> air;std::vector<Kept> clouds;float clock=0,last=0,hiss=0;unsigned tick=0;int rays=0;};
constexpr int Dx[6]={1,-1,0,0,0,0},Dy[6]={0,0,1,-1,0,0},Dz[6]={0,0,0,0,1,-1};
float span(Point3 p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);}
float dot3(Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
// Whether air gets from one place to the other. A cell's middle can be in a pillar, so it is given three goes.
bool through(const World& w,Point3 a,Point3 b,int& rays){
 const bool sideways=std::fabs(a.z-b.z)<.01f;const Vec2 d{b.x-a.x,b.y-a.y};
 for(const float k:{0.f,.28f,-.28f}){const Vec2 o=sideways?normalized(Vec2{-d.y,d.x})*k:Vec2{k,k*.7f};++rays;
  if(w.doorBlocks(a.x+o.x,a.y+o.y,a.z,.05f,true)||w.doorBlocks(b.x+o.x,b.y+o.y,b.z,.05f,true))continue;
  if(w.rayClear({a.x+o.x,a.y+o.y},a.z,{b.x+o.x,b.y+o.y},b.z,true,true,false,true))return true;}
 return false;}
}
struct SmokeWork {
 Game& g;Works& w;
 explicit SmokeWork(Game& game):g(game),w(game.m_smoke.get<Works>()){}
 static bool runs(const Game& g,const World& W,int emitter){if(emitter<0)return true;const auto& all=W.particleEmitters();if(size_t(emitter)>=all.size())return false;const auto& e=all[size_t(emitter)];
  return (!e.enabledFlag||(g.state(e.enabledFlag)==e.enabledValue)!=e.invertFlag)&&e.window(g.m_elapsed);}
 // What a map's records say about its air: found once a map.
 void survey(int level){if(w.air.size()<size_t(g.chunkCount()))w.air.resize(size_t(g.chunkCount()));auto& a=w.air[size_t(level)];
  if(!g.chunkResident(level)){a={};return;}
  const World& W=g.chunkWorld(level);const void* of=W.mapData()?static_cast<const void*>(&*W.mapData()):static_cast<const void*>(&W);if(a.of==of)return;a={};a.of=of;a.open=W.outdoors();
  auto clearTo=[&](Point3 from,Point3 dir,float reach){float got=.3f;for(;got<reach;got+=.3f){const Point3 p=from+dir*(got+.3f),q=from+dir*got;if(!W.rayClear({q.x,q.y},q.z,{p.x,p.y},p.z,false,false,false,true))break;}return std::min(got,reach);};
  for(int i=0;i<int(W.particleEmitters().size());++i){const auto& e=W.particleEmitters()[size_t(i)];const Point3 at{e.position.x,e.position.y,e.z},way{e.drift.x,e.drift.y,e.rise};const float reach=span(way);
   if(e.kind==ParticleKind::Wind){if(reach<.05f)continue;Draft d;d.takes=e.growth<0;d.at=at;d.way=way*(1/reach);d.half=e.radius;d.swell=std::fabs(e.growth);d.speed=2.5f*e.strength;d.emitter=i;d.reach=clearTo(at,d.takes?d.way*-1.f:d.way,reach);a.drafts.push_back(d);}
   else if(e.kind==ParticleKind::Smoke||e.kind==ParticleKind::Steam||e.kind==ParticleKind::Plume)a.plumes.push_back({at,way,e.radius,std::max(0.f,e.growth),e.strength*(e.kind==ParticleKind::Smoke?.9f:.5f),i});
   else if(e.kind==ParticleKind::Fire)a.plumes.push_back({at+Point3{0,0,e.growth*.9f},{e.drift.x,e.drift.y,2.4f+e.growth},e.radius*.5f,.7f,e.strength*.5f,i});}
  for(const auto& f:W.fixtures()){if(!f.visible)continue;
   if(f.model==model::extraction_fan){Vec2 front{std::sin(f.yaw),std::cos(f.yaw)};const Point3 hub{f.position.x,f.position.y,W.floorHeight(f.position.x,f.position.y)+f.base+f.height*.5f};
    // (Whichever side of it the room is.)
    {const float o=f.depth*.5f+.1f;if(clearTo(hub+Point3{-front.x*o,-front.y*o,0},{-front.x,-front.y,0},4)>clearTo(hub+Point3{front.x*o,front.y*o,0},{front.x,front.y,0},4)+.2f)front=front*-1.f;}
    Draft d;d.takes=true;d.at={f.position.x+front.x*(f.depth*.5f+.1f),f.position.y+front.y*(f.depth*.5f+.1f),W.floorHeight(f.position.x,f.position.y)+f.base+f.height*.5f};d.way={-front.x,-front.y,0};d.half=f.width*.6f;d.swell=1.2f;d.speed=2;d.reach=clearTo(d.at,{front.x,front.y,0},4);a.drafts.push_back(d);}
   else if(f.model>=model::res_crystal_l&&f.model<=model::res_crystal_wall)a.ores.push_back({{f.position.x,f.position.y,W.floorHeight(f.position.x,f.position.y)+f.base+f.height*.4f},std::max(f.width,f.depth)*.5f+.9f});}}
 Cloud& cloud(int level,float z){for(auto& c:w.clouds)if(c->level==level){
    const int k=int(std::floor((z-c->base)/Tall));if(k<0)c->shift(k-1);
    else if(k>=H){int empty=0;for(;empty<H*N*N&&c->soot[size_t(empty)]<=0&&c->powder[size_t(empty)]<=0;++empty);c->shift(std::min(empty/(N*N),k-H+3));}
    return *c;}
  auto c=std::make_unique<Cloud>(level,(std::floor(z/Tall)-1)*Tall);const World& W=g.chunkWorld(level);
  for(const auto& d:W.doors()){const Vec2 at=d.centre();for(int y=0;y<N;++y)for(int x=0;x<N;++x)if(std::fabs(float(x)+.5f-at.x)<1.6f&&std::fabs(float(y)+.5f-at.y)<1.6f)c->doors[size_t(y*N+x)]=1;}
  w.clouds.push_back(std::move(c));return *w.clouds.back();}
 void put(int level,Point3 at,float soot,float powder){if(!g.chunkResident(level)||!std::isfinite(at.x+at.y+at.z))return;at.x=std::clamp(at.x,.01f,23.99f);at.y=std::clamp(at.y,.01f,23.99f);Cloud& c=cloud(level,at.z);
  const int i=c.at(at);if(i<0)return;c.soot[size_t(i)]=std::min(3.f,c.soot[size_t(i)]+soot);c.powder[size_t(i)]=std::min(3.f,c.powder[size_t(i)]+powder);}
 // The cell that way: false when there is a wall. *to null: out of the box, and gone.
 bool next(Cloud& c,int i,int way,Cloud*& to,int& j){
  const int x=i%N+Dx[way],y=i/N%N+Dy[way],z=i/(N*N)+Dz[way];to=&c;const World& W=g.chunkWorld(c.level);const Point3 a=c.middle(i),b=a+Point3{float(Dx[way]),float(Dy[way]),float(Dz[way])*Tall};
  auto& face=c.faces[size_t(i)];const int bit=way*2;int known=(face>>bit)&3;if(c.doors[size_t(i%(N*N))]&&(w.tick+unsigned(i))%5==0)known=0;
  auto learn=[&](bool open){face=std::uint16_t((face&~(3u<<bit))|((open?1u:2u)<<bit));return open;};
  if(z<0||z>=H){to=nullptr;if(!known){if(w.rays>MostRays)return false;known=learn(through(W,a,b,w.rays))?1:2;}return known==1&&(z>=H||a.z<W.supportBelow(a.x,a.y,a.z)-.5f);}
  if(x>=0&&y>=0&&x<N&&y<N){j=Cloud::index(x,y,z);if(!known){if(w.rays>MostRays)return false;known=learn(through(W,a,b,w.rays))?1:2;}return known==1;}
  // Over the seam, into the map beside it, if there is one and both sides are open.
  for(int l=0;l<g.chunkCount();++l){if(l==c.level||!g.chunkResident(l)||!g.stitchedTo(c.level,l))continue;const Vec2 s=g.chunkOffset(c.level)-g.chunkOffset(l);const Point3 q{b.x+s.x,b.y+s.y,b.z};if(q.x<0||q.y<0||q.x>=N||q.y>=N)continue;
   if(!known){if(w.rays>MostRays)return false;const Point3 edge{std::clamp(b.x,.02f,23.98f),std::clamp(b.y,.02f,23.98f),b.z},from{std::clamp(a.x+s.x,.02f,23.98f),std::clamp(a.y+s.y,.02f,23.98f),a.z};
    known=learn(through(W,a,edge,w.rays)&&through(g.chunkWorld(l),from,q,w.rays))?1:2;}
   if(known!=1)return false;to=&cloud(l,q.z);j=to->at(q);if(j<0)to=nullptr;return true;}
  to=nullptr;return W.outdoors();}
 void step(){++w.tick;w.rays=0;
  for(const auto& f:g.fires()){if(!g.chunkResident(f.level))continue;
   if(f.kind==heat::Kind::Flame)put(f.level,f.at+Point3{0,0,f.skirt+f.tall*.8f},tune("smoke.soot",7.f)*f.half*f.strength*Step,0);
   else if(f.kind==heat::Kind::Smoke&&g.m_elapsed<f.until)put(f.level,f.at+Point3{0,0,.4f},.8f*f.half*Step,0);}
  // Doors get opened, walls get blown in: what was looked at once is looked at again now and then.
  for(auto& c:w.clouds){for(int i=int(w.tick%300);i<Cells;i+=300)c->faces[size_t(i)]=0;c->live.clear();for(int i=0;i<Cells;++i)if(c->soot[size_t(i)]>.004f||c->powder[size_t(i)]>.004f)c->live.push_back(i);else c->soot[size_t(i)]=c->powder[size_t(i)]=0;
   c->soot2=c->soot;c->powder2=c->powder;}
  for(size_t k=0;k<w.clouds.size();++k){Cloud& c=*w.clouds[k];const bool open=g.chunkWorld(c.level).outdoors();const auto& air=w.air[size_t(c.level)];const bool windy=open||!air.drafts.empty();
   const float keepS=std::exp(-Step/(open?OutLives:SootLives)),keepP=std::exp(-Step/(open?OutLives:PowderLives));
   for(const int i:c.live){const float d=c.soot[size_t(i)],q=c.powder[size_t(i)];const Point3 at=c.middle(i);const Point3 v=windy?g.windAt(c.level,at):Point3{};
    float gives[6]{},givesP[6]{},sum=0,sumP=0;Cloud* to[6]{};int j[6]{};
    for(int way=0;way<6;++way){if(!next(c,i,way,to[way],j[way]))continue;const float dn=to[way]?to[way]->soot[size_t(j[way])]:0,qn=to[way]?to[way]->powder[size_t(j[way])]:0;
     float a=0,b=0;if(way<4){a=.13f*std::max(0.f,d-dn);b=.11f*std::max(0.f,q-qn);}
     else if(way==4)a=.7f*d*std::clamp((1.5f-dn)/1.5f,0.f,1.f);
     else{a=std::max(0.f,d-1)*.15f+.015f*std::max(0.f,d-dn);b=.045f*q*std::clamp((1.5f-qn)/1.5f,0.f,1.f);}
     const float blown=std::clamp((v.x*float(Dx[way])+v.y*float(Dy[way])+v.z*float(Dz[way])/Tall)*Step,0.f,.8f);a+=d*blown;b+=q*blown;
     gives[way]=a;givesP[way]=b;sum+=a;sumP+=b;}
    const float k1=sum>.95f*d?.95f*d/std::max(sum,1e-6f):1,k2=sumP>.95f*q?.95f*q/std::max(sumP,1e-6f):1;
    for(int way=0;way<6;++way){const float a=gives[way]*k1,b=givesP[way]*k2;if(a<=0&&b<=0)continue;c.soot2[size_t(i)]-=a;c.powder2[size_t(i)]-=b;if(to[way]){to[way]->soot2[size_t(j[way])]+=a;to[way]->powder2[size_t(j[way])]+=b;}}
    // In at the extractor, and it is somebody else's smoke.
    for(const auto& f:air.drafts)if(f.takes&&span(at-f.at)<.95f+f.half&&runs(g,g.chunkWorld(c.level),f.emitter)){c.soot2[size_t(i)]*=.35f;c.powder2[size_t(i)]*=.35f;}
    c.soot2[size_t(i)]*=keepS;c.powder2[size_t(i)]*=keepP;}}
  for(auto& c:w.clouds){std::swap(c->soot,c->soot2);std::swap(c->powder,c->powder2);}
  std::erase_if(w.clouds,[&](const auto& c){return !g.chunkResident(c->level)||(std::none_of(c->soot.begin(),c->soot.end(),[](float d){return d>.004f;})&&std::none_of(c->powder.begin(),c->powder.end(),[](float d){return d>.004f;}));});}
 // ---- The extinguisher ----
 std::vector<Clutter>& list(int level){return level==g.m_level?g.m_clutter:g.m_chunks[size_t(level)].clutter;}
 static Point3 nozzle(const Clutter& c){return Point3{c.pos.x,c.pos.y,c.z+c.height()*.85f}+c.sprayWay*.2f;}
 void hear(int level,Sound s,Point3 at,float gain,float pitch,float heard){const Vec2 o=g.chunkOffset(level)-g.chunkOffset(g.m_level);SoundEvent e{s,Vec2{at.x,at.y}+o,gain,pitch,true,14,at.z};e.aiRadius=heard;g.m_sounds.push_back(e);}
 void spray(float dt){w.hiss-=dt;bool hissed=false;
  for(int level=0;level<g.chunkCount();++level){if(!g.chunkResident(level))continue;auto& all=list(level);for(size_t i=0;i<all.size();++i){auto& c=all[i];if(c.model!=model::med_extinguisher)continue;
    // Left in a fire it goes off, as they do.
    if(!g.m_netPropsRemote&&c.liquid.level>0&&c.heat.over>230){g.burstExtinguisher(level,c);continue;}
    if(c.spraying<=0)continue;c.spraying-=dt;if(c.liquid.level<=0){c.spraying=0;continue;}
    c.liquid.level=std::max(0.f,c.liquid.level-dt/std::max(1.f,tune("extinguisher.seconds",14.f)));const Point3 from=nozzle(c),d=c.sprayWay;
    if(w.hiss<=0){hear(level,Sound::AmbGasLeak,from,.7f,1.15f,7);hissed=true;}
    const World& W=g.chunkWorld(level);float reach=3.4f;for(float t=.3f;t<3.4f;t+=.3f){const Point3 p=from+d*t;if(!W.rayClear({from.x,from.y},from.z,{p.x,p.y},p.z,true,true,false,true)){reach=t-.3f;break;}}
    // Most of it ends up at the far end.
    for(const float t:{.45f,.75f,1.f})put(level,from+d*(reach*t),0,dt*tune("extinguisher.cloud",1.5f)*t);
    if(!g.m_netPropsRemote)g.smotherFires(level,from,d,reach,dt);}}
  if(hissed)w.hiss=.4f;}
 static void save(){Game::registerSaveSection({.name="smoke",.version=1,
  .write=[](Game& g,SaveOut& out){const auto* w=g.m_smoke.peek<Works>();if(!w||w->clouds.empty())return;int n=int(w->clouds.size());out(n);
   auto small=[](float d){return unsigned(std::clamp(std::lround(d*64),0l,255l));};
   for(const auto& c:w->clouds){int level=c->level;float base=c->base;std::vector<unsigned> told;for(int i=0;i<Cells;++i){const unsigned a=small(c->soot[size_t(i)]),b=small(c->powder[size_t(i)]);if(a||b)told.push_back(unsigned(i)|a<<13|b<<21);}int count=int(told.size());out(level,base,count);for(unsigned t:told)out(t);}},
  .read=[](Game& g,SaveIn& in,int){auto& w=g.m_smoke.get<Works>();w=Works{};int n=0;in(n);if(n<0||n>g.chunkCount())throw std::runtime_error("invalid smoke count");
   for(int k=0;k<n;++k){int level=0,count=0;float base=0;in(level,base,count);if(level<0||level>=g.chunkCount()||!(std::fabs(base)<1000)||count<0||count>Cells)throw std::runtime_error("invalid smoke");
    auto c=std::make_unique<Cloud>(level,base);for(int j=0;j<count;++j){unsigned t=0;in(t);const unsigned i=t&8191u;if(i>=unsigned(Cells))throw std::runtime_error("invalid smoke cell");c->soot[i]=float(t>>13&255u)/64;c->powder[i]=float(t>>21&255u)/64;}
    const auto& doors=g.chunkResident(level)?g.chunkWorld(level).doors():std::vector<Door>{};for(const auto& d:doors){const Vec2 at=d.centre();for(int y=0;y<N;++y)for(int x=0;x<N;++x)if(std::fabs(float(x)+.5f-at.x)<1.6f&&std::fabs(float(y)+.5f-at.y)<1.6f)c->doors[size_t(y*N+x)]=1;}
    w.clouds.push_back(std::move(c));}},
  .absent=[](Game& g){g.m_smoke.get<Works>()=Works{};}});}
};
void Game::updateSmoke(float dt){if(dt<=0)return;SmokeWork s(*this);auto& w=s.w;
 if(m_elapsed+.01f<w.last)w.clouds.clear();   // (the clock went back: another game)
 w.last=m_elapsed;for(int level=0;level<chunkCount();++level)s.survey(level);
 s.spray(dt);if(w.clouds.empty()&&fires().empty()){w.clock=0;return;}
 w.clock+=std::min(dt,.25f);while(w.clock>=Step-1e-5f){w.clock-=Step;s.step();}}
bool Game::sprays(const Clutter& c)const{return c.model==model::med_extinguisher&&c.liquid.kind==liquid::Kind::Powder&&c.liquid.level>0&&!c.broken;}
// Shot, or cooked: all of it at once. The best smoke grenade in the building is hanging on the wall.
void Game::burstExtinguisher(int level,Clutter& c){SmokeWork s(*this);const float left=c.liquid.level;if(left<=0)return;c.liquid.level=0;c.spraying=0;const Point3 at{c.pos.x,c.pos.y,c.z+c.height()*.5f};
 for(int k=0;k<36;++k){const Point3 p=at+Point3{float(k%3-1)*.9f,float(k/3%3-1)*.9f,float(k/9)*.6f-.1f};const World& W=chunkWorld(level);if(W.rayClear({at.x,at.y},at.z,{p.x,p.y},p.z,true,true,false,true))s.put(level,p,0,left*(k%9==4?2.6f:1.6f));}
 s.hear(level,Sound::AmbGasLeak,at,1,.8f,12);s.hear(level,Sound::JunkMetal,at,1,.7f,12);if(m_netPropsRemote)return;
 // It leaves the wall it hung on, and does not hang itself up again.
 const float a=float(int(at.x*37+at.y*91)%628)*.01f;c.pos+=Vec2{std::cos(a),std::sin(a)}*.06f;c.velocity+=Vec2{std::cos(a),std::sin(a)}*2.f;c.vz+=1.5f;c.spin+=6;c.sleeping=false;c.restTime=0;c.pinned=false;
 smotherRound(level,at,2.4f*std::sqrt(left));}
// How much of the light gets from one to the other through what is in the air, 0..1 (this map's frame).
float Game::smokeThrough(Vec2 a,float az,Vec2 b,float bz)const{
 const auto* w=m_smoke.peek<Works>();if(!w)return 1;const Point3 from{a.x,a.y,az},way{b.x-a.x,b.y-a.y,bz-az};const float far=span(way);if(far<.01f)return 1;float thick=0;
 const Vec2 here=chunkOffset(m_level);
 for(const auto& c:w->clouds){if(!inPlayerFrame(c->level))continue;const Vec2 o=here-chunkOffset(c->level);const Point3 at=from+Point3{o.x,o.y,0};const int n=std::max(1,int(std::ceil(far/.45f)));
  for(int k=0;k<n;++k){const int i=c->at(at+way*((float(k)+.5f)/float(n)));if(i>=0)thick+=(c->soot[size_t(i)]+c->powder[size_t(i)]*1.3f)*far/float(n);}if(thick>6)return 0;}
 for(int level=0;level<int(w->air.size());++level){const auto& air=w->air[size_t(level)];if(air.plumes.empty()||!inPlayerFrame(level))continue;const Vec2 o=here-chunkOffset(level);const Point3 at=from+Point3{o.x,o.y,0};
  for(const auto& p:air.plumes){const float tall=span(p.way),most=p.size+p.swell;const Point3 mid=p.at+p.way*.5f;
   // The line's nearest to its middle: most are nowhere near.
   const float t=std::clamp(dot3(mid-at,way)/(far*far),0.f,1.f);if(span(at+way*t-mid)>tall*.5f+most)continue;if(!SmokeWork::runs(*this,chunkWorld(level),p.emitter))continue;
   const int n=std::max(1,int(std::ceil(far/.3f)));for(int k=0;k<n;++k){const Point3 q=at+way*((float(k)+.5f)/float(n))-p.at;const float u=std::clamp(dot3(q,p.way)/std::max(1e-4f,tall*tall),0.f,1.f),r=p.size+p.swell*u*.7f,off=span(q-p.way*u);if(off<r)thick+=p.thick*(1-off/r)*(1-.5f*u)*far/float(n);}}}
 return std::exp(-thick);}
std::vector<Game::SmokeCell> Game::smokeCells(int level)const{std::vector<SmokeCell> out;const auto* w=m_smoke.peek<Works>();if(!w)return out;
 // Eased from the step before to this one, or it would tick.
 const float k=std::clamp(w->clock/Step,0.f,1.f);for(const auto& c:w->clouds)if(c->level==level)for(size_t i=0;i<size_t(Cells);++i){const float a=c->soot2[i]+(c->soot[i]-c->soot2[i])*k,b=c->powder2[i]+(c->powder[i]-c->powder2[i])*k;if(a>.03f||b>.03f)out.push_back({c->middle(int(i)),a,b,unsigned(i)});}return out;}
float Game::smokeAt(int level,Point3 at)const{const auto* w=m_smoke.peek<Works>();if(!w)return 0;for(const auto& c:w->clouds)if(c->level==level)if(const int i=c->at(at);i>=0)return c->soot[size_t(i)]+c->powder[size_t(i)];return 0;}
// How the air goes at a place, metres a second (that map's own coordinates).
Point3 Game::windAt(int level,Point3 at)const{Point3 v{};const auto* w=m_smoke.peek<Works>();if(!w||level<0||size_t(level)>=w->air.size())return v;const auto& air=w->air[size_t(level)];
 // Out under the sky, the breeze the plants bend in, near enough.
 if(air.open){const float turn=.7f+.35f*std::sin(m_elapsed*.031f);v={std::cos(turn),std::sin(turn),0};}
 for(const auto& d:air.drafts){const Point3 q=at-d.at;const float along=dot3(q,d.way)*(d.takes?-1.f:1.f);if(along<-.2f||along>d.reach)continue;const float u=std::max(0.f,along)/std::max(.1f,d.reach),half=d.half+d.swell*u,off=span(q-d.way*dot3(q,d.way));if(off>=half)continue;
  if(!SmokeWork::runs(*this,chunkWorld(level),d.emitter))continue;v=v+d.way*(d.speed*(1-.65f*u)*std::min(1.f,2*(1-off/half)));}
 return v;}
// Resonance within reach of a flame: its crystals where the map grew them, and any charged cell that is lying about.
bool Game::oreNear(int level,Point3 at,Point3& ore,int& which)const{const auto* w=m_smoke.peek<Works>();if(!w||level<0||size_t(level)>=w->air.size())return false;
 const auto& ores=w->air[size_t(level)].ores;for(int i=0;i<int(ores.size());++i)if(span(ores[size_t(i)].at-at)<ores[size_t(i)].reach){ore=ores[size_t(i)].at;which=i;return true;}
 const auto& all=chunkClutter(level);for(int i=0;i<int(all.size());++i){const auto& c=all[size_t(i)];if((c.model!=model::anl_cell_charged&&c.model!=model::anl_cell_core)||c.broken)continue;const Point3 p{c.pos.x,c.pos.y,c.z+c.height()*.5f};if(span(p-at)<c.footprint()*.5f+.8f){ore=p;which=10000+i;return true;}}
 return false;}
namespace {const bool smokeSave=[]{SmokeWork::save();return true;}();}
}
