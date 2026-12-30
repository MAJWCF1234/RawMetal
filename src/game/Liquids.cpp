// Liquid in bottles (Liquids.h): the slosh, the pour, the leak, the spill, the drops and puddles, and the save.
#include "Game.h"
#include "physics/PropBodies.h"
#include "../world/ModelIds.h"
#include <cmath>
#include <cstring>
namespace retro {
namespace liquid {
bool vessel(int m){return m==model::glass_bottle||m==model::med_specimen_jar||m==model::med_pill_bottle;}
const Profile& profileOf(int m){return profiles[m==model::med_specimen_jar?1:m==model::med_pill_bottle?2:0];}
Inner innerOf(int m,std::array<float,3> d){const Profile& p=profileOf(m);const float R=.5f*std::min(d[0],d[1]);Inner in;in.count=p.count;
 for(int i=0;i<p.count;++i)in.ring[size_t(i)]={(p.ring[i].z-.5f)*d[2],p.ring[i].r*R};
 in.r=in.ring[0].r;in.bottom=in.ring[0].z;in.neck=in.ring[size_t(p.count-1)].r;in.top=in.ring[size_t(p.count-1)].z;return in;}
float capacity(int m,std::array<float,3> d){if(!vessel(m))return 0;const Inner in=innerOf(m,d);float v=0;
 for(int i=1;i<in.count;++i){const auto&a=in.ring[size_t(i-1)],&b=in.ring[size_t(i)];v+=kPi/3*(b.z-a.z)*(a.r*a.r+a.r*b.r+b.r*b.r);}return v;}
Kind kindNamed(const char* n){for(int k=0;k<3;++k)if(std::strcmp(n,traits[k].name)==0)return Kind(k);return Kind::None;}
}
namespace {
using vectra::V3;using vectra::Quat;
V3 v3(Point3 p){return {p.x,p.y,p.z};}
Point3 p3(V3 v){return {v.x,v.y,v.z};}
constexpr float Gravity=14.f;   // the props' own (vectra::Body::gravity)
constexpr int MaxDrops=700,MaxPuddles=48;
constexpr float MostSpilt=.05f;   // cubic metres in one puddle, as far as a save believes
// Points through the inner cylinder (unit radius and height, about its middle): the volume below a plane is the share
// of them under it. Deterministic, stratified.
const std::vector<V3>& unitCylinder(){static const std::vector<V3> pts=[]{std::vector<V3> out;for(int k=0;k<10;++k)for(int i=0;i<24;++i){const float r=std::sqrt((float(i%6)+.5f)/6.f),a=(float(i/6)+.37f*float(k%4)+.5f)*kPi*.5f+float(i%6)*.7f;
   out.push_back({r*std::cos(a),r*std::sin(a),(float(k)+.5f)/10.f-.5f});}return out;}();return pts;}
using liquid::Inner;
Inner innerOf(const Clutter& c){return liquid::innerOf(c.model,c.size());}
// The plane offset that leaves `level` of the inside under it, for a unit normal n (bottle frame): the sample points
// over the inside's height, each at the radius there and weighted by that height's cross-section.
float planeFor(const Inner& in,V3 n,float level){const auto& pts=unitCylinder();const float mid=(in.bottom+in.top)*.5f,h=in.top-in.bottom;
 auto at=[&](const V3& u,float& weight){const float z=mid+u.z*h,r=in.radius(z);weight=r*r;return V3{u.x*r,u.y*r,z};};
 float lo=1e9f,hi=-1e9f,total=0;for(const auto& u:pts){float wt;const float s=vectra::dot(n,at(u,wt));lo=std::min(lo,s);hi=std::max(hi,s);total+=wt;}
 // Each point stands for a lump of the inside, not a dot in it: a hard count fell a layer at a time, and a bottle emptied
 // in steps. Half a layer tall, upright, is exact.
 const float lump=h*.05f*std::fabs(n.z)+in.r*.18f*std::sqrt(std::max(0.f,1-n.z*n.z));lo-=lump;hi+=lump;
 if(level<=0)return lo;if(level>=1)return hi;
 for(int it=0;it<16;++it){const float m=(lo+hi)*.5f;float under=0;for(const auto& u:pts){float wt;const float s=vectra::dot(n,at(u,wt));under+=wt*std::clamp((m-s)/(2*lump)+.5f,0.f,1.f);}if(under/total<level)lo=m;else hi=m;}
 return (lo+hi)*.5f;}
}
bool Game::fillLiquid(Clutter& c,liquid::Kind kind,float level){if(!liquid::vessel(c.model)||kind==liquid::Kind::None){c.liquid={};return false;}
 c.liquid=liquid::State{};c.liquid.kind=kind;c.liquid.level=std::clamp(level,0.f,1.f);c.liquid.plane=planeFor(innerOf(c),{0,0,1},c.liquid.level);return true;}
void Game::seedLiquid(Clutter& c){const bool can=c.model==model::med_extinguisher;if(can){c.liquid={};c.liquid.kind=liquid::Kind::Powder;c.liquid.level=1;}if(!c.traits)return;std::string kind;float fill=can?1.f:.75f;
 for(const auto&[k,v]:c.traits->properties){if(k=="liquid")kind=v;else if(k=="fill"){try{fill=std::stof(v);}catch(...){}}}
 if(can){c.liquid.level=std::clamp(fill,0.f,1.f);return;}
 if(!kind.empty())fillLiquid(c,liquid::kindNamed(kind.c_str()),fill);}
void Game::holeLiquid(Clutter& c,Point3 at){if(!c.liquid.holds()||c.liquid.holed)return;const Quat q=vectra::propOrientation(c);const V3 l=q.unrotate(v3(at)-vectra::propCentre(c));
 // On the inner wall where the round went in, at its height.
 const Inner in=innerOf(c);const float r=std::sqrt(l.x*l.x+l.y*l.y);const float wall=in.radius(l.z);const float k=r>1e-4f?wall/r:0.f;c.liquid.hole={l.x*k,l.y*k,std::clamp(l.z,in.bottom+.01f,in.top-.01f)};c.liquid.holed=true;
 c.sleeping=false;c.restTime=0;}
void Game::emitLiquid(Point3 at,Point3 velocity,liquid::Kind kind,float volume,int drops,int stream){
 if(drops<=0||volume<=0)return;const float each=volume/float(drops),spread=stream?.012f:.18f;
 for(int i=0;i<drops&&int(m_liquidDrops.size())<MaxDrops;++i){const float h=float((m_liquidDrops.size()*2654435761u+unsigned(i)*40503u)%1000)/1000.f,a=h*6.283f;
  // A stream's drops leave along it a little apart (so it reads as one run of liquid); a spill's fly every way.
  const float lead=stream?float(i)/float(drops):0.f;const Point3 jitter{std::cos(a)*spread*h,std::sin(a)*spread*h,(h-.5f)*spread};
  m_liquidDrops.push_back({at+velocity*(lead/60.f),velocity+jitter,kind,each,stream,m_level});}}
void Game::spillLiquid(int level,Clutter& c,Point3 velocity,float share){
 if(!c.liquid.holds()||c.liquid.level<=0||level!=m_level)return;const float volume=c.liquid.level*share*liquid::capacity(c.model,c.size());const V3 m=vectra::propCentre(c);
 for(int i=0;i<24;++i){const float a=float(i)*2.399963f,r=.6f+.25f*float(i%4);emitLiquid(p3(m),velocity+Point3{std::cos(a)*r,std::sin(a)*r,.8f+.15f*float(i%5)},c.liquid.kind,volume/24.f,1);}
 c.liquid.level*=1-share;if(c.liquid.level<.002f)c.liquid.level=0;}
// How far so much of it spreads. Oil lies thicker; nothing covers more floor than a man can jump.
float Game::puddleRadius(liquid::Kind kind,float volume){return std::min(1.2f,std::sqrt(std::max(0.f,volume)/(kPi*(kind==liquid::Kind::Oil?.004f:.0025f)))+.03f);}
void Game::updateLiquids(float dt){
 if(dt<=0)return;
 for(int index=0;index<int(m_clutter.size());++index){auto& c=m_clutter[size_t(index)];auto& L=c.liquid;if(!L.holds()||c.broken)continue;
  const auto&tr=liquid::of(L.kind);const Quat q=vectra::propOrientation(c);const V3 x=vectra::propCentre(c);const Inner in=innerOf(c);
  // The bottle's acceleration from its middle's own path (held, carried, thrown or knocked alike).
  const V3 v=L.primed?(x-v3(L.lastX))*(1/dt):V3{};V3 a=L.primed?(v-v3(L.lastV))*(1/dt):V3{};const float al=vectra::len(a);if(al>60)a=a*(60/al);
  const Quat last{L.lastQ[0],L.lastQ[1],L.lastQ[2],L.lastQ[3]};
  V3 n=v3(L.normal);
  if(L.primed){
   // The bottle turned: the surface stays level in the world but for what the liquid's thickness carries along.
   const V3 kept=q.unrotate(last.rotate(n));n=vectra::norm(n*tr.follow+kept*(1-tr.follow),n);
   const V3 want=q.unrotate(vectra::norm(V3{-a.x,-a.y,Gravity-a.z},{0,0,1}));   // against the effective gravity (gravity less its acceleration)
   const float w=2*kPi*tr.hertz;V3 rate=v3(L.rate);const V3 err=vectra::cross(n,want);
   rate=rate+(err*(w*w)-rate*(2*tr.damping*w))*dt;const float rl=vectra::len(rate);if(rl>12)rate=rate*(12/rl);
   if(vectra::len(rate)*dt>1e-6f)n=vectra::norm(Quat::axisAngle(rate,vectra::len(rate)*dt).rotate(n),n);
   // Not further than 70 degrees off where it wants to be.
   if(vectra::dot(n,want)<.34f)n=vectra::norm(want*.7f+n*.3f,want);
   L.rate=p3(rate);
   // How rough it is: thrown about by jerks and by its own slosh, and calm again in about a second.
   const float knock=std::max(0.f,vectra::len(a)-4)*.022f+std::max(0.f,vectra::len(rate)-1.2f)*.10f,thick=L.kind==liquid::Kind::Oil?.35f:1.f;
   L.stir=std::max(L.stir*std::exp(-dt*(L.kind==liquid::Kind::Oil?4.f:1.9f)),std::min(1.f,knock)*thick);if(L.stir<.004f)L.stir=0;
   L.froth=std::clamp(L.froth+dt*(std::max(0.f,L.stir-.35f)*3.f-L.froth/tr.froths),0.f,1.f);if(L.froth<.004f)L.froth=0;
   // It wets the glass as high as it is flung, and the film takes its time coming down.
   L.coat=std::clamp(std::max(L.coat-dt/tr.clings,std::min(1.f,L.stir*1.3f+(1-vectra::dot(n,want))*2.f)),0.f,1.f);}
  else n=q.unrotate(V3{0,0,1});
  L.normal=p3(n);L.lastX=p3(x);L.lastV=p3(v);L.lastQ={q.w,q.x,q.y,q.z};L.primed=true;
  // A bottle nobody touches keeps the plane it has: this is the dear part, and most bottles are furniture.
  const bool still=L.settled&&vectra::dot(n,v3(L.planeN))>.9999999f&&L.level==L.planeLevel;
  if(!still){L.plane=planeFor(in,n,L.level);L.planeN=p3(n);L.planeLevel=L.level;L.settled=true;}
  // Out of the mouth and the hole: the head of liquid over each, along the surface's normal.
  L.pouring=0;if(L.level<=0)continue;const float cap=liquid::capacity(c.model,c.size());
  auto run=[&](V3 at,float radius,V3 outward,int stream){const float head=L.plane-vectra::dot(n,at);if(head<=.002f)return;
   const float speed=std::sqrt(2*Gravity*std::min(head,.3f))*tr.run;float flow=kPi*radius*radius*speed*.6f;   // m^3/s
   // Upside down, what goes out of the neck has to let air in past it: it glugs.
   if(stream==index*2+1&&in.neck<in.r*.6f&&q.rotate(V3{0,0,1}).z<-.25f){L.glug+=dt*2*kPi*(L.kind==liquid::Kind::Oil?1.7f:3.3f);if(L.glug>2*kPi)L.glug-=2*kPi;
    flow*=1+.6f*std::sin(L.glug);L.stir=std::max(L.stir,(L.kind==liquid::Kind::Oil?.12f:.4f)*(.6f+.4f*std::sin(L.glug)));L.coat=1;}
   float out=std::min(flow*dt,L.level*cap);L.level-=out/std::max(cap,1e-6f);L.pouring+=flow*1000.f;
   const V3 wAt=x+q.rotate(at),wOut=q.rotate(outward);const V3 wv=v+wOut*(speed*.8f);
   // A few drops a frame along the stream (fewer for a thick oil): what they carry is what left.
   const int drops=std::clamp(int(flow*1e5f*dt)+1,1,4);emitLiquid(p3(wAt),p3(wv),L.kind,out,drops,stream);};
  const float mouth=std::max(.008f,in.neck*.8f);run({0,0,in.top},mouth,{0,0,1},index*2+1);
  if(L.holed){const V3 h=v3(L.hole);run(h,.006f,vectra::norm(V3{h.x,h.y,0},{1,0,0}),index*2+2);}
  if(L.level<.002f)L.level=0;
  if(L.pouring>0){c.sleeping=false;c.restTime=0;}}
 // The drops: flying, then into water (a splash) or onto a floor (a puddle), each in the map it was spilt in (its
 // places that map's own); a drop whose map is no longer kept loaded is gone.
 for(size_t i=0;i<m_liquidDrops.size();){auto& d=m_liquidDrops[i];if(!chunkResident(d.level)){m_liquidDrops.erase(m_liquidDrops.begin()+long(i));continue;}
  const World& world=chunkWorld(d.level);d.v.z-=Gravity*dt;const Point3 next=d.p+d.v*dt;bool gone=false;
  const float floor=world.supportBelow(next.x,next.y,d.p.z+.02f,true),water=world.waterSurface(next.x,next.y,d.p.z);
  if(water>-999.f&&next.z<=water&&water>floor){if(d.volume>2e-5f)raiseWaterSplash(d.level,{next.x,next.y,water},d.v,.25f,WaterSplashKind::Step);gone=true;}
  else if(next.z<=floor+.002f){
   // Pooled where it fell: into the nearest puddle of its kind within reach, or a new one.
   Puddle* into=nullptr;float best=1e9f;for(auto& p:m_puddles){if(p.level!=d.level||p.kind!=d.kind||std::fabs(p.at.z-floor)>.05f)continue;const float dd=length(Vec2{p.at.x-next.x,p.at.y-next.y});if(dd<p.radius+.12f&&dd<best){best=dd;into=&p;}}
   if(!into&&int(m_puddles.size())<MaxPuddles){m_puddles.push_back({{next.x,next.y,floor},d.kind,0,0,d.level,0,m_elapsed});into=&m_puddles.back();}
   if(into){const float total=into->volume+d.volume;const float k=d.volume/std::max(total,1e-9f);into->at.x+=(next.x-into->at.x)*k*.5f;into->at.y+=(next.y-into->at.y)*k*.5f;into->volume=total;into->made=m_elapsed;
    into->radius=puddleRadius(d.kind,total);}
   gone=true;}
  else if(next.z<-50)gone=true;
  if(gone){m_liquidDrops.erase(m_liquidDrops.begin()+long(i));continue;}   // (kept in order: a stream is drawn from them)
  d.p=next;++i;}
}
// The host's floors, for a guest. His own spill is kept for two seconds, while the host is still hearing about the bottle.
void Game::hearPuddles(int level,const std::vector<Puddle>& told){
 std::vector<char> known(m_puddles.size(),0);
 for(auto p:told){Puddle* mine=nullptr;float best=.5f;size_t at=0;
  for(size_t k=0;k<known.size();++k){auto& o=m_puddles[k];if(known[k]||o.level!=level||o.kind!=p.kind||std::fabs(o.at.z-p.at.z)>.1f)continue;const float d=length(Vec2{o.at.x-p.at.x,o.at.y-p.at.y});if(d<best){best=d;mine=&o;at=k;}}
  if(mine){known[at]=1;mine->at=p.at;mine->volume=p.volume;mine->radius=puddleRadius(p.kind,p.volume);}
  else if(int(m_puddles.size())<2*MaxPuddles){p.level=level;p.radius=puddleRadius(p.kind,p.volume);p.alight=0;p.made=-99;m_puddles.push_back(p);}}
 size_t k=0;std::erase_if(m_puddles,[&](const Puddle& p){const size_t i=k++;return i<known.size()&&!known[i]&&p.level==level&&m_elapsed-p.made>2;});
}
void Game::registerLiquidSave(){
 // "puddles": what lies on the floors, and whether it burns. A save made mid-pour keeps what was in the air too: it has
 // landed by the time anybody loads it.
 registerSaveSection({.name="puddles",.version=1,
  .write=[](Game& g,SaveOut& out){auto all=g.m_puddles;
   for(const auto& d:g.m_liquidDrops){if(!g.chunkResident(d.level))continue;const World& w=g.chunkWorld(d.level);const float floor=w.supportBelow(d.p.x,d.p.y,d.p.z+.02f,true);if(w.waterSurface(d.p.x,d.p.y,d.p.z)>floor)continue;
    Puddle* into=nullptr;for(auto& p:all)if(p.level==d.level&&p.kind==d.kind&&std::fabs(p.at.z-floor)<.05f&&length(Vec2{p.at.x-d.p.x,p.at.y-d.p.y})<p.radius+.3f){into=&p;break;}
    if(!into){if(int(all.size())>=MaxPuddles||floor<-50)continue;all.push_back({{d.p.x,d.p.y,floor},d.kind,0,.03f,d.level});into=&all.back();}into->volume+=d.volume;}
   std::erase_if(all,[&](const Puddle& p){return !(p.volume>0)||p.level<0||p.level>=g.chunkCount();});
   if(all.empty())return;int n=std::min(int(all.size()),MaxPuddles);out(n);
   for(int k=0;k<n;++k){auto& p=all[size_t(k)];int kind=int(p.kind);float volume=std::min(p.volume,MostSpilt);out(p.level,kind,p.at.x,p.at.y,p.at.z,volume,p.alight);}},
  .read=[](Game& g,SaveIn& in,int){g.m_puddles.clear();g.m_liquidDrops.clear();int n=0;in(n);if(n<0||n>MaxPuddles)throw std::runtime_error("invalid puddle count");
   for(int k=0;k<n;++k){Puddle p;int kind=0;in(p.level,kind,p.at.x,p.at.y,p.at.z,p.volume,p.alight);
    if(p.level<0||p.level>=g.chunkCount()||kind<0||kind>2||!(p.at.x>=-1&&p.at.x<=World::Width+1)||!(p.at.y>=-1&&p.at.y<=World::Height+1)||!(std::fabs(p.at.z)<1000)||!(p.volume>=0&&p.volume<=MostSpilt)||!(p.alight>=0&&p.alight<1e6f))throw std::runtime_error("invalid puddle");
    p.kind=liquid::Kind(kind);p.radius=puddleRadius(p.kind,p.volume);g.m_puddles.push_back(p);}},
  .absent=[](Game& g){g.m_puddles.clear();g.m_liquidDrops.clear();}});
 // "liquids", after "props" (it indexes their lists) and "physics": per chunk, each prop holding liquid by its place:
 // kind, level, the surface's normal (bottle frame) and offset, and a hole if it has one. A save without the section
 // (older) fills the map's bottles as authored.
 registerSaveSection({.name="liquids",.version=1,
  .write=[](Game& g,SaveOut& out){std::vector<std::pair<int,std::vector<int>>> chunks;
   for(int level=0;level<g.chunkCount();++level){const auto& list=g.m_chunks[size_t(level)].clutter;std::vector<int> held;for(int i=0;i<int(list.size());++i)if(list[size_t(i)].liquid.holds()||list[size_t(i)].liquid.charged())held.push_back(i);if(!held.empty())chunks.push_back({level,held});}
   if(chunks.empty())return;int n=int(chunks.size());out(n);
   for(auto& [level,held]:chunks){int l=level,count=int(held.size());out(l,count);for(int i:held){auto L=g.m_chunks[size_t(level)].clutter[size_t(i)].liquid;int index=i,kind=int(L.kind);out(index,kind,L.level,L.normal.x,L.normal.y,L.normal.z,L.plane,L.holed);if(L.holed)out(L.hole.x,L.hole.y,L.hole.z);}}},
  .read=[](Game& g,SaveIn& in,int){for(int level=0;level<g.chunkCount();++level)for(auto& c:g.m_chunks[size_t(level)].clutter)c.liquid={};
   int n=0;in(n);if(n<0||n>g.chunkCount())throw std::runtime_error("invalid liquid chunk count");
   for(int k=0;k<n;++k){int level=0,count=0;in(level,count);if(level<0||level>=g.chunkCount())throw std::runtime_error("invalid liquid chunk");auto& list=g.m_chunks[size_t(level)].clutter;if(count<1||size_t(count)>list.size())throw std::runtime_error("invalid liquid count");
    for(int j=0;j<count;++j){int index=0,kind=0;liquid::State L;in(index,kind,L.level,L.normal.x,L.normal.y,L.normal.z,L.plane,L.holed);if(L.holed)in(L.hole.x,L.hole.y,L.hole.z);
     if(index<0||size_t(index)>=list.size()||kind<0||kind>3||!(L.level>=0&&L.level<=1))throw std::runtime_error("invalid liquid");
     L.kind=liquid::Kind(kind);const float nl=std::sqrt(L.normal.x*L.normal.x+L.normal.y*L.normal.y+L.normal.z*L.normal.z);L.normal=nl>.5f?L.normal*(1/nl):Point3{0,0,1};list[size_t(index)].liquid=L;}}
   // A bottle that ever held anything is in that list, drained or not. One that is not, and should be, was filled by the
   // map since the save was made: fill it.
   for(int level=0;level<g.chunkCount();++level)for(auto& c:g.m_chunks[size_t(level)].clutter)if(!c.broken&&!c.liquid.holds()&&!c.liquid.charged())g.seedLiquid(c);},
  .absent=[](Game& g){for(int level=0;level<g.chunkCount();++level)for(auto& c:g.m_chunks[size_t(level)].clutter)if(!c.liquid.holds()&&!c.liquid.charged())g.seedLiquid(c);}});
}
namespace {const bool liquidSave=[]{Game::registerLiquidSave();return true;}();}
}
