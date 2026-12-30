// Curtains, straps and cables as they play (Cloth.h): built from the map's CLOTH records, stepped on Vectra.
#include "Cloth.h"
#include "Game.h"
#include "physics/PropBodies.h"
#include "../core/Tune.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
using namespace vectra;
constexpr float ClothStep=1.f/120;
Material clothMaterial(){return {.85f,.7f,.02f,.02f};}
V3 v3of(Point3 p){return {p.x,p.y,p.z};}
// A CLOTH record's beads and joints, hanging as the map lays it out.
std::shared_ptr<ClothRun> buildCloth(const ClothSpec& c){
 auto run=std::make_shared<ClothRun>();ClothRun& r=*run;r.spec=c;
 const float stiff=c.stiffness>0?c.stiffness:tune("cloth.hertz",120.f);   // (at 30 Hz a 1.2 m strap of 15 links stretched 9 cm under its own weight)
 const V3 a=v3of(c.at),b=v3of(c.to);std::vector<V3> pos;std::vector<char> pinned;float total=0;
 if(c.kind==ClothKind::Curtain){
  // Columns every 20 cm along the rail, rows every 20 cm down it; the top row on the rail.
  const float width=len(b-a),drop=c.drop>0?c.drop:1.6f;
  r.cols=std::clamp(int(std::lround(width/.2f))+1,3,14);r.rows=std::clamp(int(std::lround(drop/.2f))+1,3,12);r.bead=.03f;
  for(int row=0;row<r.rows;++row)for(int col=0;col<r.cols;++col){pos.push_back(a+(b-a)*(float(col)/float(r.cols-1))-V3{0,0,drop*float(row)/float(r.rows-1)});pinned.push_back(row==0);}
  total=c.mass>0?c.mass:.35f*width*drop;}
 else if(c.kind==ClothKind::Strap){
  const float length=c.length>0?c.length:1.f;r.cols=std::clamp(int(std::lround(length/.08f))+1,4,20);r.rows=1;
  r.bead=std::clamp((c.width>0?c.width:.05f)*.5f,.012f,.05f);
  for(int k=0;k<r.cols;++k){pos.push_back(a-V3{0,0,length*float(k)/float(r.cols-1)});pinned.push_back(k==0);}
  total=c.mass>0?c.mass:.25f;}
 else{
  // A cable: along a parabola from end to end as deep as its spare length asks (length = span + 8 d^2 / 3 span). Loose, it
  // is measured straight here and hung further down.
  const float span=std::max(.05f,len(b-a)),length=std::max(span,c.length>0?c.length:1.15f*span);
  r.cols=std::clamp(int(std::lround(length/.08f))+1,5,32);r.rows=1;r.bead=std::max(.012f,c.radius>0?c.radius:.012f);
  const float sag=c.loose?0.f:std::sqrt(3*span*(length-span)/8);const V3 way=c.loose?norm(b-a)*length:b-a;
  for(int k=0;k<r.cols;++k){const float t=float(k)/float(r.cols-1);pos.push_back(a+way*t-V3{0,0,4*sag*t*(1-t)});pinned.push_back(k==0||(!c.loose&&k==r.cols-1));}
  total=c.mass>0?c.mass:.4f*length;}
 r.beads=int(pos.size());int free=0;for(char p:pinned)free+=!p;const float each=total/float(std::max(1,free));
 r.shapes.emplace_back();Shape& bead=r.shapes.back();bead.add(PartKind::Sphere,{},{r.bead,r.bead,r.bead});bead.finish();
 for(int i=0;i<r.beads;++i){Body body;body.shape=&bead;body.x=pos[size_t(i)];body.material=clothMaterial();body.kinematic=pinned[size_t(i)]!=0;body.setMass(each);body.updateInertia();
  body.linearDamping=tune("cloth.drag",1.2f);body.angularDamping=2;body.group=1;body.id=i;body.user=i;r.space.bodies.push_back(body);}
 r.safe.assign(size_t(r.beads),Point3{});for(int i=0;i<r.beads;++i)r.safe[size_t(i)]={pos[size_t(i)].x,pos[size_t(i)].y,pos[size_t(i)].z};
 r.floor.assign(size_t(r.beads),-1e9f);r.probe.assign(size_t(r.beads),Point3{1e9f,1e9f,1e9f});r.open.assign(size_t(r.beads),0);
 // Ropes between neighbours (held at most as far apart as they hang, slack nearer: it folds and drapes), and a weak spring
 // across every other bead along its length and down it (it bends rather than kinks).
 auto join=[&](JointKind kind,int i,int j,float hertz){if(pinned[size_t(i)]&&pinned[size_t(j)])return;r.joints.push_back(std::make_unique<Joint>());Joint& jt=*r.joints.back();jt.kind=kind;jt.a=i;jt.b=j;
  jt.attachEnds(r.space,pos[size_t(i)],pos[size_t(j)]);if(kind==JointKind::Spring){jt.springHertz=hertz;jt.springDamping=.6f;}else{jt.lockHertz=hertz;jt.lockDamping=1;}r.space.constraints.push_back(&jt);};
 auto id=[&](int col,int row){return row*r.cols+col;};
 for(int row=0;row<r.rows;++row)for(int col=0;col+1<r.cols;++col)join(JointKind::Rope,id(col,row),id(col+1,row),stiff);
 for(int row=0;row+1<r.rows;++row)for(int col=0;col<r.cols;++col)join(JointKind::Rope,id(col,row),id(col,row+1),stiff);
 // (A curtain has none: it hangs in folds, and its grid's ropes were already most of its cost.)
 const float bend=tune("cloth.bend",1.5f);
 if(r.rows==1)for(int col=0;col+2<r.cols;++col)join(JointKind::Spring,id(col,0),id(col+2,0),bend);
 // Two joint passes a substep (four substeps a step): a grid of ropes this light converges in two, at half the cost.
 r.space.settings.sleepTime=.4f;r.space.settings.jointIterations=2;
 // A torn cable has been hanging there for years. Laid out straight it was a pole leaning on nothing until the room woke up:
 // so straight down it goes, and what is left over lies on the floor in a curl. (The joints are measured on the straight one.)
 if(c.kind==ClothKind::Cable&&c.loose){const float step=len(pos[1]-pos[0]),drop=std::max(0.f,a.z-b.z);float turn=std::atan2(b.y-a.y,b.x-a.x);V3 at=a;
  for(int i=1;i<r.beads;++i){const float down=std::clamp(at.z-(a.z-drop),0.f,step);
   if(down>=step*.999f)at.z-=step;
   else{const float along=std::sqrt(std::max(0.f,step*step-down*down));at=at+V3{std::cos(turn)*along,std::sin(turn)*along,-down};turn+=along/.28f;}
   r.space.bodies[size_t(i)].x=at;r.safe[size_t(i)]={at.x,at.y,at.z};}}
 r.spacing=r.rows>1?len(pos[size_t(id(1,0))]-pos[size_t(id(0,0))]):len(pos[1]-pos[0]);
 return run;}
// The capsule a person is (a standing man's height, a creature's), kept for the step.
const Shape& personShape(float radius,float height){static std::deque<std::pair<std::pair<int,int>,Shape>> cache;const std::pair<int,int> key{int(radius*1000),int(height*1000)};
 for(auto& [k,s]:cache)if(k==key)return s;cache.push_back({key,{}});Shape& s=cache.back().second;s.addCapsule({},radius,std::max(0.f,height*.5f-radius));s.finish();return s;}
}

static void letGo(ClothRun& r,int bead);
void Game::stashClothPoses(int level){
 const auto shelf=m_clothShelf.find(level);const auto& cloths=level==m_clothLevel?m_cloths:shelf!=m_clothShelf.end()?shelf->second.cloths:m_cloths;
 if(level<0||cloths.empty()||(&cloths==&m_cloths&&level!=m_clothLevel))return;
 m_clothPoses.erase(std::remove_if(m_clothPoses.begin(),m_clothPoses.end(),[&](const ClothPose& c){return c.level==level;}),m_clothPoses.end());
 for(size_t i=0;i<cloths.size();++i){const ClothRun& r=*cloths[i];ClothPose pose;pose.level=level;pose.index=int(i);pose.beads.resize(size_t(r.beads));
  for(int b=0;b<r.beads;++b){const auto& body=r.space.bodies[size_t(b)];pose.beads[size_t(b)]={body.x.x,body.x.y,body.x.z,body.v.x,body.v.y,body.v.z};}
  m_clothPoses.push_back(std::move(pose));}}
void Game::applyClothPoses(int level){
 for(const auto& pose:m_clothPoses){if(pose.level!=level||pose.index<0||pose.index>=int(m_cloths.size()))continue;
  ClothRun& r=*m_cloths[size_t(pose.index)];if(int(pose.beads.size())!=r.beads)continue;
  for(int b=0;b<r.beads;++b){auto& body=r.space.bodies[size_t(b)];const auto& p=pose.beads[size_t(b)];
   if(!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2]))continue;
   // Fixed, and saved somewhere else: it had come off.
   if(body.kinematic&&len(V3{p[0],p[1],p[2]}-body.x)>.05f)letGo(r,b);
   body.x={p[0],p[1],p[2]};body.v={p[3],p[4],p[5]};body.sleeping=false;body.sleepTime=0;
   if(size_t(b)<r.safe.size())r.safe[size_t(b)]={p[0],p[1],p[2]};}}}
// Every cloth on a map, for drawing: live where somebody is, and next door as it was left. (The ward on the far side of
// the door used to have no curtains until you were in it. Then it had all of them.)
const std::vector<std::shared_ptr<ClothRun>>& Game::clothsSeen(int level)const{
 if(level==m_clothLevel)return m_cloths;
 if(const auto* live=clothsOn(level))return *live;
 const World& w=chunkWorld(level);auto& far=m_clothFar[level];
 if(far.map!=w.mapData()){far.map=w.mapData();far.cloths.clear();for(const auto& c:w.cloths())far.cloths.push_back(buildCloth(c));
  for(const auto& pose:m_clothPoses){if(pose.level!=level||pose.index<0||pose.index>=int(far.cloths.size()))continue;auto& r=*far.cloths[size_t(pose.index)];if(int(pose.beads.size())!=r.beads)continue;
   for(int b=0;b<r.beads;++b){const auto& p=pose.beads[size_t(b)];if(std::isfinite(p[0]+p[1]+p[2]))r.space.bodies[size_t(b)].x={p[0],p[1],p[2]};}}}
 return far.cloths;}
// Hung afresh at the next step from what a load (or a restart) says of it: only fire takes pieces off one for good.
void Game::clothAgain(){m_clothShelf.clear();m_clothFar.clear();if(std::none_of(m_cloths.begin(),m_cloths.end(),[](const auto& r){return !r->gone.empty();}))return;m_cloths.clear();m_clothMap=nullptr;m_clothLevel=-1;}
// Another map's cloth takes the stage; what was up goes on the shelf as it hangs.
void Game::turnCloths(int level){
 if(m_clothLevel==level)return;
 m_clothFar.erase(level);m_clothFar.erase(m_clothLevel);
 if(m_clothLevel>=0)m_clothShelf[m_clothLevel]={std::move(m_cloths),m_clothMap,m_clothPlayerAt,m_clothPlayerSeen};
 m_cloths.clear();m_clothMap=nullptr;m_clothLevel=-1;m_clothPlayerSeen=false;
 if(const auto it=m_clothShelf.find(level);it!=m_clothShelf.end()){auto& h=it->second;m_cloths=std::move(h.cloths);m_clothMap=h.map;m_clothPlayerAt=h.playerAt;m_clothPlayerSeen=h.playerSeen;m_clothLevel=level;m_clothShelf.erase(it);}}
const std::vector<std::shared_ptr<ClothRun>>* Game::clothsOn(int level)const{
 const bool home=level==(m_foreignFrame?m_foreignHome:m_level),visited=level>=0&&size_t(level)<m_netForeign.size()&&m_netForeign[size_t(level)];
 if(!home&&!visited)return nullptr;
 if(level==m_clothLevel)return m_cloths.empty()?nullptr:&m_cloths;
 const auto it=m_clothShelf.find(level);return it==m_clothShelf.end()||it->second.cloths.empty()?nullptr:&it->second.cloths;}
void Game::stepCloth(float dt){
 const AuthoredMapData* data=m_world.mapData();
 // Moved on: the map left is shelved if somebody is still on it, else only how its cloth hung is kept.
 if(m_level!=m_clothLevel){turnCloths(m_level);
  if(!m_foreignFrame)for(auto it=m_clothShelf.begin();it!=m_clothShelf.end();){stashClothPoses(it->first);if(clothsOn(it->first))++it;else it=m_clothShelf.erase(it);}}
 if(data!=m_clothMap||m_level!=m_clothLevel){
  if(m_clothLevel>=0&&!m_cloths.empty())stashClothPoses(m_clothLevel);
  m_cloths.clear();m_clothMap=data;m_clothLevel=m_level;m_clothPlayerSeen=false;for(const auto& c:m_world.cloths())m_cloths.push_back(buildCloth(c));
  applyClothPoses(m_level);}
 if(m_cloths.empty()||dt<=0)return;
 // The player's own velocity (as the frames move him), for what he walks through.
 // (On another map it is his body in that map's frame, which matters only across a seam.)
 const Player& self=m_foreignFrame?m_foreignLocal:m_player;const bool here=!m_foreignFrame||stitchedTo(m_foreignHome,m_level);
 const Point3 feet{self.pos.x,self.pos.y,self.z};Point3 moved{};
 if(m_clothPlayerSeen&&dt>1e-5f)moved=(feet-m_clothPlayerAt)*(1/dt);m_clothPlayerAt=feet;m_clothPlayerSeen=true;
 if(std::sqrt(moved.x*moved.x+moved.y*moved.y+moved.z*moved.z)>15)moved={};   // (a teleport, not a walk)
 // Out under the sky the breeze the plants bend in (Foliage.cpp: turning and gusting, harder in the storm); none indoors.
 const bool open=m_world.hasTerrain();const float now=m_elapsed;V3 breeze{};
 if(open){const float storm=std::clamp(stormIntensity(),0.f,1.f),gust=.5f+.5f*std::sin(now*.37f)*std::sin(now*.11f+1.f);
  const float speed=tune("plants.wind",1.f)*(1.f+.35f*std::sin(now*.21f)+.25f*std::sin(now*.57f+1.3f))*(1.f+2.5f*storm)*(.6f+.8f*gust),angle=.7f+.35f*std::sin(now*.031f);
  breeze=V3{std::cos(angle),std::sin(angle),0}*(speed*tune("cloth.wind",1.2f));}
 for(int i=0;i<int(m_cloths.size())&&i<64;++i){const auto& r=*m_cloths[size_t(i)];m_world.curtainDown(i,!r.gone.empty()&&std::count(r.gone.begin(),r.gone.end(),1)*5>r.beads*2);}
 struct Walker{Vec2 at;float z,wide,tall;Vec2 speed;};std::vector<Walker> walkers;
 {const size_t n=m_enemies.size()+m_friendlyActors.size();const bool known=m_clothFeetOf==m_level&&m_clothFeet.size()==n;if(!known)m_clothFeet.assign(n,Vec2{});m_clothFeetOf=m_level;
  auto walks=[&](size_t i,Vec2 at,float z,float wide,float tall){Vec2 v=known?(at-m_clothFeet[i])*(1/std::max(1e-3f,dt)):Vec2{};m_clothFeet[i]=at;if(lengthSq(v)>12*12||lengthSq(v)<.05f*.05f)v={};walkers.push_back({at,z,wide,tall,v});};
  for(size_t i=0;i<m_enemies.size();++i){const auto& e=m_enemies[i];if(e.alive)walks(i,e.pos,e.z,.35f,1.7f);}
  for(size_t i=0;i<m_friendlyActors.size();++i){const auto& a=m_friendlyActors[i];if(a.level==m_level&&a.pose.clip!=4&&!npcIncapacitated(i))walks(m_enemies.size()+i,a.pose.position,a.pose.z,.28f,1.75f);}}
 for(auto& run:m_cloths){ClothRun& r=*run;r.carry=std::min(r.carry+dt,4*ClothStep);
  while(r.carry>=ClothStep){r.carry-=ClothStep;
   Space& s=r.space;s.bodies.resize(size_t(r.beads));
   // Its box, and what moves in or near it: props, the player, creatures (kinematic bodies of their own shapes).
   // A ward has thirty of these, and most of them are asleep. A sleeping one has not moved, and nothing asleep can wake it.
   const bool still=r.boxed&&r.asleep();
   V3 lo{1e9f,1e9f,1e9f},hi{-1e9f,-1e9f,-1e9f};if(still){lo={r.lo.x,r.lo.y,r.lo.z};hi={r.hi.x,r.hi.y,r.hi.z};}else for(int i=0;i<r.beads;++i){const V3 x=s.bodies[size_t(i)].x;lo={std::min(lo.x,x.x),std::min(lo.y,x.y),std::min(lo.z,x.z)};hi={std::max(hi.x,x.x),std::max(hi.y,x.y),std::max(hi.z,x.z)};}
   r.lo={lo.x,lo.y,lo.z};r.hi={hi.x,hi.y,hi.z};r.boxed=true;const float reach=.4f;
   auto inReach=[&](V3 c,float radius,float top,float bottom){return c.x+radius>lo.x-reach&&c.x-radius<hi.x+reach&&c.y+radius>lo.y-reach&&c.y-radius<hi.y+reach&&top>lo.z-reach&&bottom<hi.z+reach;};
   bool stirring=open;
   for(int i=0;i<int(m_clutter.size());++i){const Clutter& c=m_clutter[size_t(i)];if(c.model<0||c.broken||(still&&c.sleeping&&i!=m_heldClutter)||c.pos.x<lo.x-4||c.pos.x>hi.x+4||c.pos.y<lo.y-4||c.pos.y>hi.y+4)continue;const auto e=c.extent();const float rad=std::max(e[0],e[1])*1.5f;
    if(!inReach({c.pos.x,c.pos.y,0},rad,c.z+2*e[2],c.z))continue;Body b;vectra::toBody(c,b);b.kinematic=true;b.setMass(1);b.sleeping=false;b.group=0;b.id=100000+i;b.user=-1;b.updateInertia();
    if(!c.sleeping&&(lenSq(b.v)>1e-6f||lenSq(b.w)>1e-6f))stirring=true;else{b.v={};b.w={};}s.bodies.push_back(b);}
   auto person=[&](Vec2 at,float z,float radius,float height,V3 velocity,int id){if(!inReach({at.x,at.y,0},radius,z+height,z))return;Body b;b.shape=&personShape(radius,height);b.x={at.x,at.y,z+height*.5f};b.kinematic=true;b.setMass(1);b.v=velocity;b.group=0;b.id=id;b.user=-1;b.updateInertia();b.material={.12f,.08f,0,.002f};   // (cloth slides over clothes and skin: it parts round her, it is not carried along)
    s.bodies.push_back(b);if(lenSq(velocity)>1e-4f)stirring=true;};
   if(here)person(self.pos,self.z,.28f,self.hullHeight(),{moved.x,moved.y,moved.z},200000);
   if(m_foreignFrame){for(const auto& p:m_remoteBodies)if(p.level==m_level&&!p.hidden)person(p.body.pos,p.body.z,.28f,p.body.hullHeight(),{p.velocity.x,p.velocity.y,0},200001+p.id);}
   else for(const auto& p:m_remotePlayers)if(p.alive)person({p.position.x,p.position.y},p.position.z,.28f,p.prone?.6f:p.crouched?1.1f:1.8f,{p.velocity.x,p.velocity.y,0},200001+int(p.slot));
   // Whatever else walks through here. They used to stand in it like furniture.
   for(size_t i=0;i<walkers.size();++i){const auto& w=walkers[i];person(w.at,w.z,w.wide,w.tall,{w.speed.x,w.speed.y,0},300000+int(i));}
   // Asleep with nothing moving near and no wind: nothing to step.
   // A draught (Smoke.cpp), asked once in the middle of it: near enough for a curtain.
   Point3 draught{};if(!open){draught=windAt(m_level,{(lo.x+hi.x)*.5f,(lo.y+hi.y)*.5f,(lo.z+hi.z)*.5f});stirring|=draught.x*draught.x+draught.y*draught.y>.01f;}
   if(!stirring&&r.asleep()){s.bodies.resize(size_t(r.beads));continue;}
   const V3 blow=open?breeze:V3{draught.x,draught.y,draught.z}*tune("cloth.wind",1.2f);
   if(open||lenSq(blow)>.01f)for(int i=0;i<r.beads;++i){Body& b=s.bodies[size_t(i)];if(b.kinematic)continue;
    // Each bead's own share, flickering by its place (a cloth ripples in a gust, it does not swing as one board).
    const float flick=.75f+.25f*std::sin(now*2.3f+float(i)*1.7f);b.force=blow*(flick/std::max(1e-6f,b.invMass)*1.5f);b.sleeping=false;b.sleepTime=0;}
   // The world: the floor under each bead and the walls round it (a bead in a wall meets it toward where it was last clear).
   s.worldContacts=[&](Space& sp,int bi,float margin,std::vector<Manifold>& out){if(bi>=r.beads)return;const Body& b=sp.bodies[size_t(bi)];const V3 x=b.x;const float rad=r.bead;
    // (Asked again only once it has gone 5 cm: the floor under it, and whether there is any wall within a bead and 5 cm.)
    Point3& probe=r.probe[size_t(bi)];if((x.x-probe.x)*(x.x-probe.x)+(x.y-probe.y)*(x.y-probe.y)>.0025f||std::fabs(x.z-probe.z)>.05f){r.floor[size_t(bi)]=m_world.supportBelow(x.x,x.y,x.z+.05f,true);probe={x.x,x.y,x.z};
     bool clear=true;const float d=rad+.05f;for(int k=0;k<4&&clear;++k)clear=m_world.fits(x.x+(k==0?d:k==1?-d:0),x.y+(k==2?d:k==3?-d:0),x.z-rad,2*rad,true,true);r.open[size_t(bi)]=clear&&m_world.fits(x.x,x.y,x.z-rad,2*rad,true,true);}
    auto one=[&](V3 normal,V3 at,float sep,int cluster){Manifold m;m.a=bi;m.b=-1;m.partA=0;m.partB=cluster;m.normal=normal;m.material=Material::mix(b.material,{.6f,.5f,0,.004f});auto& c=m.points[0];c=ContactPoint{};c.p=at;c.separation=sep;c.localA=b.q.unrotate(at-b.x);c.localB=at;m.count=1;out.push_back(m);};
    const float sep=x.z-rad-r.floor[size_t(bi)];if(sep<margin&&sep>-.06f)one({0,0,-1},{x.x,x.y,x.z-rad},sep,0);
    if(r.open[size_t(bi)]){r.safe[size_t(bi)]={x.x,x.y,x.z};return;}
    const bool clear=m_world.fits(x.x,x.y,x.z-rad*.5f,rad,true,true);
    if(clear){r.safe[size_t(bi)]={x.x,x.y,x.z};
     // Round it, a bead's width out: a wall there is met at no gap (it slides along it, not into it).
     for(int k=0;k<4;++k){const V3 d=k==0?V3{1,0,0}:k==1?V3{-1,0,0}:k==2?V3{0,1,0}:V3{0,-1,0};const V3 q=x+d*rad;if(!m_world.fits(q.x,q.y,x.z-rad*.5f,rad,true,true))one(d,q,0.f,1+k);}}
    else{const Point3 s0=r.safe[size_t(bi)];V3 n{x.x-s0.x,x.y-s0.y,0};const float l=len(n);if(l>1e-4f&&l<.5f)one(n*(1/l),x,-l,5);}};
   s.step(ClothStep);s.worldContacts=nullptr;s.bodies.resize(size_t(r.beads));}}}

// What held it there lets go of it: a bead like the ones next to it from here on.
static void letGo(ClothRun& r,int bead){auto& b=r.space.bodies[size_t(bead)];if(!b.kinematic||r.isGone(bead))return;const int next=bead>0?bead-1:bead+1;
 const auto& like=r.space.bodies[size_t(next)];r.loose.push_back(bead);
 b.kinematic=false;b.setMass(like.invMass>0?1/like.invMass:.05f);b.updateInertia();for(int i=0;i<r.beads;++i)r.space.wake(i);}
// A blast: it all goes outward, and a cable comes off its clips. (A curtain's rail is a rail. It takes more than that.)
void Game::loosenCloth(int cloth,int bead){if(cloth<0||size_t(cloth)>=m_cloths.size())return;auto& r=*m_cloths[size_t(cloth)];if(bead>=0&&bead<r.beads)letGo(r,bead);}
std::vector<std::pair<int,int>> Game::looseCloth(int level)const{std::vector<std::pair<int,int>> out;const auto* list=clothsOn(level);if(!list)return out;
 for(size_t i=0;i<list->size();++i)for(int b:(*list)[i]->loose)out.push_back({int(i),b});return out;}
void Game::jarCloth(Point3 at,float reach,float strength){
 if(m_netPropsHost&&!m_cloths.empty())m_netStirs.push_back({m_level,1,at,{},reach,strength});
 for(auto& run:m_cloths){ClothRun& r=*run;bool hit=false;
  for(int i=0;i<r.beads;++i){Body& b=r.space.bodies[size_t(i)];const V3 d=b.x-v3of(at);const float far=len(d);if(far>=reach)continue;const float k=strength*(1-far/reach);
   if(b.kinematic&&r.spec.kind!=ClothKind::Curtain&&r.spec.attached>0&&k>(r.spec.attached==1?.15f:r.spec.attached==2?.4f:.8f))letGo(r,i);
   if(!b.kinematic){b.v=b.v+d*(6*k/std::max(.2f,far));hit=true;}}
  if(hit)for(int i=0;i<r.beads;++i)r.space.wake(i);}}
void Game::shootCloth(Point3 origin,Point3 end){
 const V3 o=v3of(origin),e=v3of(end),way=e-o;const float l2=lenSq(way);if(l2<1e-8f)return;const V3 dir=way*(1/std::sqrt(l2));bool touched=false;
 for(auto& run:m_cloths){ClothRun& r=*run;bool hit=false;
  for(int i=0;i<r.beads;++i){Body& b=r.space.bodies[size_t(i)];const float t=std::clamp(dot(b.x-o,way)/l2,0.f,1.f);const float d=len(o+way*t-b.x);
   // On the clip: a good shot, and worth something.
   if(b.kinematic&&r.spec.kind!=ClothKind::Curtain&&(r.spec.attached==1||r.spec.attached==2)&&d<std::max(.07f,r.bead+.04f)){letGo(r,i);hit=true;}
   if(b.kinematic)continue;
   const float reach=std::max(r.bead+.04f,r.spacing*.6f);if(d>reach)continue;
   // The round knocks the beads it passes (most the nearest), and on along its way.
   const float k=1-d/reach;b.v=b.v+dir*(tune("cloth.shot",4.f)*k);hit=true;}
  if(hit)for(int i=0;i<r.beads;++i)r.space.wake(i);
  touched|=hit;}
 if(touched&&m_netPropsHost)m_netStirs.push_back({m_level,0,origin,end});}

bool Game::clothBeads(int index,std::vector<Point3>& points,int& cols,int& rows,float& bead)const{
 if(index<0||index>=int(m_cloths.size()))return false;const ClothRun& r=*m_cloths[size_t(index)];cols=r.cols;rows=r.rows;bead=r.bead;points.resize(size_t(r.beads));
 for(int i=0;i<r.beads;++i){const V3 x=r.space.bodies[size_t(i)].x;points[size_t(i)]={x.x,x.y,x.z};}return true;}
const ClothRun* Game::clothRun(int index)const{return index>=0&&index<int(m_cloths.size())?m_cloths[size_t(index)].get():nullptr;}
}
