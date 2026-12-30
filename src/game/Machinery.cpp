// What Machinery.h describes, going round: movers, belts, carts on rails, chutes, machines and boxes with things in them.
// World answers what is solid (world/Machinery.cpp); this decides where it has got to. The rule is the lifts' rule: where a
// thing is is one state. Whoever runs the scripts writes it, a save keeps it, a guest works it out for himself and is put
// right now and then.
#include "Game.h"
#include "../world/ModelIds.h"
#include "../world/CustomCampaign.h"
#include "../core/Ray.h"
#include <algorithm>
#include <cmath>

namespace retro {
namespace {
constexpr int Whole=1000000,Section=100000,Resting=100000;
constexpr float Reach=1.9f,Roll=.22f,Top=14.f;
constexpr int CartUse=1000,StoreUse=2000;
float wrapped(float a){while(a>kPi)a-=kTwoPi;while(a<-kPi)a+=kTwoPi;return a;}
bool wanted(int model,StateId group,const Clutter& c){return model>=0?c.model==model:group&&c.traits&&c.traits->group==group;}
StateId itemState(const ItemMachine& m,int i){return stateId("machine/"+std::to_string(m.made)+"/"+std::to_string(i));}
bool overBox(const PlacedBox& b,Vec2 q,float r){return q.x>b.x1-r&&q.x<b.x2+r&&q.y>b.y1-r&&q.y<b.y2+r;}
}
std::vector<Clutter>& Game::clutterOf(int level){return level==m_level?m_clutter:m_chunks[size_t(level)].clutter;}
// In a hand, on a hook, or on its way down a pipe: not the machinery's to take.
bool Game::clutterSpoken(int level,size_t i){const auto& c=clutterOf(level)[i];return c.broken||c.hung||c.pinned||c.seated||c.netHolder>=0||(level==m_level&&int(i)==m_heldClutter);}

// Something solid has gone from one place to another in one go. Whoever was standing on it goes too, turning with it.
// Whoever was in its road is put aside the shortest way there is, and if there is none, it is the machine that gives way.
bool Game::carryWith(int level,size_t which,const Pose& before,bool blockable){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const Placement& p=w.placements()[which];const Pose& now=p.now;const float turned=wrapped(now.angle()-before.angle());
 const auto aboard=[&](Vec2 at,float feet,float r){const Vec2 q=before.in(at);for(const auto& b:p.boxes)if(std::fabs(feet-b.top-before.z)<.07f&&overBox(b,q,r)&&w.placedShut(b))return true;return false;};
 const auto carried=[&](Vec2 at){return now.out(before.in(at));};
 // The ways out of it, nearest first.
 // (Everybody here is square and faces north, so a gate at an angle needs more room to clear a corner of them.)
 const float cornered=std::fabs(now.c)+std::fabs(now.s);
 const auto aside=[&](Vec2 at,float feet,float tall,float r,auto&& fits,Vec2& to){r*=cornered;
  for(const auto& b:p.boxes){if(!w.placedShut(b)||feet>=b.top+now.z-.03f||feet+tall<=b.bottom+now.z+.01f)continue;const Vec2 q=now.in(at);if(!overBox(b,q,r-.005f))continue;
   std::array<std::pair<float,Vec2>,4> ways{{{std::fabs(b.x1-r-q.x),{b.x1-r-.01f,q.y}},{std::fabs(b.x2+r-q.x),{b.x2+r+.01f,q.y}},{std::fabs(b.y1-r-q.y),{q.x,b.y1-r-.01f}},{std::fabs(b.y2+r-q.y),{q.x,b.y2+r+.01f}}}};
   std::sort(ways.begin(),ways.end(),[](const auto& a,const auto& c){return a.first<c.first;});
   for(const auto& [d,v]:ways)if(d<.75f){const Vec2 out=now.out(v);if(fits(out)){to=out;return 1;}}
   return -1;}
  return 0;};
 if(level==m_level&&blockable){
  // Nobody is moved until everybody can be.
  const float hull=m_player.hullHeight();Vec2 to{};const bool mine=!dead()&&!m_haul.on;
  const bool rides=mine&&aboard(m_player.pos,m_player.z,.2f);Vec2 me=rides?carried(m_player.pos):m_player.pos;float feet=rides?m_player.z+now.z-before.z:m_player.z;
  const auto room=[&](Vec2 at){return hullFits(at,feet,hull,.20f,true,false);};
  bool pushed=false;
  if(rides&&!room(me)){if(now.z>before.z+1e-6f)return false;me=m_player.pos;if(!room(me))return false;}
  else if(mine&&!rides)if(const int way=aside(me,feet,hull,.24f,room,to);way<0)return false;else if(way>0){me=to;pushed=true;}
  if(opsHost())for(const auto& other:players())if(!other.local&&other.body&&other.alive()&&other.level==level){const auto& b=*other.body;Vec2 out{};
   if(aboard(b.pos,b.z,.2f))continue;const float theirs=b.hullHeight();if(aside(b.pos,b.z,theirs,.12f,[&](Vec2 at){return hullFits(at,b.z,theirs,.20f,false,false);},out)<0)return false;}
  for(auto& e:m_enemies)if(e.alive&&!aboard(e.pos,e.z,e.radius())){Vec2 out{};const int way=aside(e.pos,e.z,e.hull(),e.radius(),[&](Vec2 at){return hullFits(at,e.z,e.hull(),e.radius(),false,false);},out);if(way<0)return false;if(way>0)e.pos=out;}
  if(rides||pushed){m_player.pos=me;m_player.z=feet;if(rides){m_player.verticalVelocity=0;m_player.grounded=true;if(!m_vrInputActive)m_player.angle+=turned;const float c=std::cos(turned),s=std::sin(turned);m_velocity={m_velocity.x*c-m_velocity.y*s,m_velocity.x*s+m_velocity.y*c};}}
  for(auto& e:m_enemies)if(aboard(e.pos,e.z,e.radius()*.7f)){e.pos=carried(e.pos);e.z+=now.z-before.z;}}
 for(size_t a=0;a<m_friendlyActors.size();++a){auto& npc=m_friendlyActors[a];if(npc.level!=level)continue;
  if(aboard(npc.pose.position,npc.pose.z,.15f)){npc.pose.position=carried(npc.pose.position);npc.pose.z+=now.z-before.z;npc.pose.yaw+=turned;}
  else if(level==m_level){Vec2 out{};if(aside(npc.pose.position,npc.pose.z,1.7f,.2f,[&](Vec2 at){return friendlyBodyFits(level,at,npc.pose.z,1.7f);},out)>0)npc.pose.position=out;}}
 auto& list=clutterOf(level);
 for(size_t i=0;i<list.size();++i){auto& c=list[i];if(clutterSpoken(level,i))continue;const auto e=c.extent();
  if(c.pos.x+e[0]<p.x1-.2f||c.pos.x-e[0]>p.x2+.2f||c.pos.y+e[1]<p.y1-.2f||c.pos.y-e[1]>p.y2+.2f||c.z>p.top+.25f||c.z+c.height()<p.bottom-.2f)continue;
  bool on=false;const Vec2 q=before.in(c.pos);for(const auto& b:p.boxes)if(std::fabs(c.z-b.top-before.z)<.05f&&overBox(b,q,.02f)){on=true;break;}
  if(on){c.pos=carried(c.pos);c.z+=now.z-before.z;c.yaw+=turned;c.restTime=0;if(c.vz<0)c.vz=0;}
  c.sleeping=false;}
 return true;
}
void Game::updateMovers(int level,float dt){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
 for(size_t index=0;index<w.movers().size();++index){const Mover m=w.movers()[index];const int said=state(m.place);
  float at=said>0?float(said-1)/Whole:0;const float was=at;const bool live=m.when?state(m.when)>0:true;
  // `at` is a place on the road, or, for one that goes round and round, a place in the whole round trip.
  const float trip=2*(m.seconds+m.wait);const auto along=[&](float a){if(!m.loop||m.spin!=0||m.follows)return a;float t=a*trip;if(t<m.seconds)return t/m.seconds;t-=m.seconds;if(t<m.wait)return 1.f;t-=m.wait;return t<m.seconds?1-t/m.seconds:0.f;};
  if(dt>0){
   if(m.spin!=0){if(live){at+=std::fabs(m.spin)/360*dt;at-=std::floor(at);}}
   else if(m.loop&&!m.follows){if(live){at+=dt/trip;at-=std::floor(at);}}
   else{const float to=m.follows?std::clamp(state(m.follows),0,100)*.01f*(state(m.follows)==1?100.f:1.f):(m.when?live:state(m.going)>0)?1.f:0.f;at+=std::clamp(to-at,-dt/m.seconds,dt/m.seconds);}}
  const float from=w.movers()[index].at,to=m.spin<0?1-along(at):along(at);
  if(to!=from||m.fresh||dt<=0){
   std::vector<std::pair<size_t,Pose>> parts;if(dt>0&&to!=from&&!m.fresh)for(size_t i:w.placedMoving())if(w.placements()[i].mover==int(index))parts.emplace_back(i,w.placements()[i].now);
   w.setMover(index,to);
   for(const auto& [i,before]:parts)if(!carryWith(level,i,before,true)){w.setMover(index,from);at=was;break;}}
  const float rests=w.movers()[index].at;const bool moving=rests!=from&&!m.fresh,moved=m_moverBusy.contains({level,int(index)});
  if(moving!=moved&&dt>0&&m.spin==0){const Point3 p=m.poseAt(rests).out(Point3{m.x,m.y,0});const Point3 noise{p.x+shift.x,p.y+shift.y,p.z+w.floorHeight(std::clamp(m.x,0.f,23.9f),std::clamp(m.y,0.f,23.9f))+1};
   if(moving){m_moverBusy.insert({level,int(index)});soundAt(Sound::OneMetalDrag,noise,.3f,.7f);}else{m_moverBusy.erase({level,int(index)});soundAt(Sound::JunkMetal,noise,.35f,.55f);}}
  setState(m.place,int(std::lround(at*Whole))+1);
  if(opsHost()&&m.spin==0){const int there=rests<=0?1:rests>=1?2:0;if(state(m.arrived)!=there)setState(m.arrived,there);}}
}
void Game::updateBelts(int level,float dt){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;auto& belts=w.conveyors();if(belts.empty())return;auto& list=clutterOf(level);const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
 for(size_t n=0;n<belts.size();++n){auto& b=belts[n];float to=b.speed;if(b.when&&state(b.when)<=0)to=0;if(b.follows){const int v=state(b.follows);to*=v==1?1.f:std::clamp(v,0,100)*.01f;}
  b.now+=std::clamp(to-b.now,-2.5f*dt,2.5f*dt);if(dt<=0)b.now=to;b.run+=b.now*dt;if(b.now==0)continue;
  const Pose pose=Pose::standing({b.x,b.y,0},b.yaw);const float far=std::hypot(b.length,b.width)*.5f+.3f;
  for(size_t i=0;i<list.size();++i){auto& c=list[i];if(std::fabs(c.pos.x-b.x)>far||std::fabs(c.pos.y-b.y)>far||c.z<b.z-.2f||c.z>b.z+.35f||clutterSpoken(level,i))continue;
   const Vec2 q=pose.in(c.pos);const bool over=std::fabs(q.x)<b.width*.5f+.05f&&std::fabs(q.y)<b.length*.5f+.05f;
   if(over&&c.sleeping){c.sleeping=false;c.restTime=0;}
   // The filter: at the middle of the belt an arm nobody ever sees has made up its mind.
   if(b.sorts()&&c.netId&&!(m_netPropsRemote&&c.netId!=Clutter::NetDebris)&&wanted(b.takesModel,b.takesGroup,c)){const auto key=std::make_pair(level*1000+int(n),c.netId);
    if(over&&std::fabs(q.y)<.3f)m_sorting.insert(key);
    if(m_sorting.contains(key)){if(over){const Vec2 v=pose.way(Vec2{b.turn>0?-1.9f:1.9f,0});c.velocity=v;c.sleeping=false;}
     else{m_sorting.erase(key);if(b.sets&&opsHost())setState(b.sets,state(b.sets)+1);soundAt(Sound::JunkMetal,{b.x+shift.x,b.y+shift.y,b.z},.25f,1.5f);}}}}
 }
 if(level==m_level)for(auto& e:m_enemies)if(e.alive){const Vec2 v=w.beltAt(e.pos.x,e.pos.y,e.z);if(lengthSq(v)>0)if(const Vec2 next=e.pos+v*dt;hullFits(next,e.z,e.hull(),e.radius(),false,false))e.pos=next;}
}
void Game::updateCarts(int level,float dt){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;auto& carts=w.carts();if(carts.empty())return;const auto& track=w.tracks();const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
 for(size_t n=0;n<carts.size();++n){auto& c=carts[n];if(c.section<0)continue;const MineCart was=c;
  // What the states say, when that is not what we thought ourselves: a save, or the host.
  if(const int said=state(c.place);said>0){const int section=(said-1)/Section;const float along=float((said-1)%Section)*.001f;if(section<int(track.size())&&(section!=c.section||std::fabs(along-c.along)>.0025f)){const bool jump=section!=c.section||std::fabs(along-c.along)>1.f;c.section=section;c.along=along;w.placeCart(c,jump);}
   if(const int pace=state(c.pace);pace&&std::fabs(float(pace-Resting)*.001f-c.v)>.0025f)c.v=float(pace-Resting)*.001f;}
  const auto noise=[&](Sound s,float gain,float pitch){soundAt(s,{c.at.x+shift.x,c.at.y+shift.y,c.at.z+.4f},gain,pitch);};
  if(dt>0){const auto* t=&track[size_t(c.section)];const float slope=(t->b.z-t->a.z)/std::max(.01f,t->length);const bool on=!t->when||state(t->when)>0;using K=TrackPiece::Kind;
   c.v-=9.81f*slope*dt;const auto drag=[&](float a){const float hold=std::fabs(9.81f*slope);if(std::fabs(c.v)<=a*dt+(a>hold?hold*dt:0)&&a>hold)c.v=0;else c.v-=std::copysign(std::min(a*dt,std::fabs(c.v)),c.v);};
   if(t->kind==K::Powered&&on)c.v+=std::clamp(t->speed-c.v,-2.4f*dt,2.4f*dt)+9.81f*slope*dt;
   else if(t->kind==K::Brake&&on){if(!c.braked&&std::fabs(c.v)>.8f)noise(Sound::OneMetalDrag,.45f,1.5f);drag(9.f);}
   else drag(Roll);
   c.braked=t->kind==K::Brake&&on;c.v=std::clamp(c.v,-Top,Top);
   float go=c.v*dt;c.rolled+=std::fabs(go);
   for(int hops=0;hops<8&&go!=0;++hops){t=&track[size_t(c.section)];const float want=c.along+go;if(want>=0&&want<=t->length){c.along=want;break;}
    const int end=want>t->length?1:0;const float left=end?want-t->length:-want;
    if(t->next[end]<0){c.along=end?t->length:0;if(std::fabs(c.v)>.5f)noise(Sound::OneMetalBang,std::min(.7f,.15f*std::fabs(c.v)),.8f);c.v*=-.25f;if(std::fabs(c.v)<.2f)c.v=0;break;}
    const int into=t->nextEnd[end];const float pace=std::fabs(c.v);c.section=t->next[end];const auto& other=track[size_t(c.section)];c.along=into?other.length:0;c.v=into?-pace:pace;go=into?-left:left;}
   w.placeCart(c,false,dt*(1.5f+std::fabs(c.v)*1.6f));
   // The rattle, once every couple of sleepers.
   if(std::floor(c.rolled/1.15f)!=std::floor(was.rolled/1.15f)&&std::fabs(c.v)>.3f)noise(Sound::JunkMetal,std::min(.5f,.08f+.05f*std::fabs(c.v)),.62f+.03f*std::fabs(c.v));}
  // Into the back of another one: they swap.
  for(size_t k=0;k<carts.size()&&dt>0;++k)if(k!=n&&carts[k].section>=0){auto& o=carts[k];const Point3 d=o.at-c.at;const float gap=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);if(gap>MineCart::Long+.08f||gap<.01f)continue;
   const auto way=[&](const MineCart& a){const auto& t=track[size_t(a.section)];return (t.b-t.a)*(1/std::max(.01f,t.length));};const Point3 a=way(c),b=way(o),line=d*(1/gap);const float ca=a.x*line.x+a.y*line.y+a.z*line.z,cb=b.x*line.x+b.y*line.y+b.z*line.z,va=c.v*ca,vb=o.v*cb;
   if(va-vb<=0)continue;const float mine=vb*.85f+va*.15f,theirs=va*.85f+vb*.15f;const float hit=va-vb;c=was;c.v=std::fabs(ca)>.2f?mine/ca:0;o.v=std::fabs(cb)>.2f?theirs/cb:0;setState(o.pace,int(std::lround(o.v*1000))+Resting);if(hit>.4f)noise(Sound::OneMetalBang,std::min(.8f,.2f*hit),.9f);break;}
  for(size_t i:w.placedMoving())if(w.placements()[i].cart==int(n)){const Pose before=w.placements()[i].now;w.setCart(n);const float moved=std::fabs(c.at.x-was.at.x)+std::fabs(c.at.y-was.at.y)+std::fabs(c.at.z-was.at.z)+std::fabs(c.yaw-was.yaw);
   if(dt>0&&!was.fresh&&moved>1e-6f&&!carryWith(level,i,before,true)){const float hit=std::fabs(c.v);c=was;c.v=0;w.setCart(n);
    if(hit>2.5f){noise(Sound::OneMetalBang,.5f,.7f);if(opsHost()&&level==m_level)for(const auto& p:players())if(p.level==level&&p.alive()&&p.body&&length(p.body->pos-Vec2{c.at.x,c.at.y})<1.6f&&std::fabs(p.body->z-c.at.z)<.4f){hurtPlayer(p,hit*6,{c.at.x,c.at.y},false,false);break;}
     if(opsHost()&&level==m_level)for(auto& e:m_enemies)if(e.alive&&length(e.pos-Vec2{c.at.x,c.at.y})<1.7f&&std::fabs(e.z-c.at.z)<.5f&&applyEnemyDamage(e,hit*16)){c.v=was.v*.6f;break;}}}
   break;}
  setState(c.place,c.section*Section+int(std::lround(c.along*1000))+1);setState(c.pace,int(std::lround(c.v*1000))+Resting);}
 if(opsHost())for(size_t i=0;i<track.size();++i)if(track[i].sets){bool on=false;for(const auto& c:carts)on|=c.section==int(i);if((state(track[i].sets)>0)!=on)setState(track[i].sets,on);}
}
// A guest's props are somebody else's to move about. He only watches them go by.
void Game::updateChutes(int level,float dt){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;if(w.chutes().empty()||m_netPropsRemote)return;auto& list=clutterOf(level);const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
 for(size_t n=0;n<w.chutes().size();++n){const auto& pipe=w.chutes()[n];const float end=pipe.length();const bool open=!pipe.when||state(pipe.when)>0;
  for(size_t i=0;i<list.size();++i){auto& c=list[i];if(c.model<0)continue;const auto key=std::make_pair(level*1000+int(n),c.netId);const auto ride=m_chuteRides.find(key);
   const Point3 mid{c.pos.x,c.pos.y,c.z+c.height()*.5f};
   if(clutterSpoken(level,i)){if(ride!=m_chuteRides.end())m_chuteRides.erase(ride);continue;}
   if(ride==m_chuteRides.end()){
    const Point3 d=mid-pipe.path.front();const auto s=c.size();const float off=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);
    // Something asleep in the middle of a pipe was on its way when somebody saved.
    if(c.sleeping&&off>.05f){float best=.04f,at=-1;for(float a=.1f;a<end;a+=.05f){const Point3 q=pipe.at(a)-mid;const float l=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z);if(l<best){best=l;at=a;}}if(at>=0)m_chuteRides[key]=at;continue;}
    if(!open||off>pipe.radius+.15f||std::min({s[0],s[1],s[2]})>pipe.radius*2||std::max({s[0],s[1],s[2]})>pipe.radius*3.4f||((pipe.takesModel>=0||pipe.takesGroup)&&!wanted(pipe.takesModel,pipe.takesGroup,c)))continue;
    m_chuteRides[key]=0;soundAt(Sound::OneDebris,{mid.x+shift.x,mid.y+shift.y,mid.z},.5f,1.7f);continue;}
   ride->second+=pipe.speed*dt;Point3 way;const Point3 p=pipe.at(ride->second,&way);c.pos={p.x,p.y};c.z=p.z-c.height()*.5f;c.sleeping=true;c.velocity={};c.vz=c.spin=c.pitchSpeed=c.rollSpeed=0;c.restTime=0;
   if(ride->second<end)continue;
   m_chuteRides.erase(ride);c.sleeping=false;c.velocity=Vec2{way.x,way.y}*pipe.speed;c.vz=way.z*pipe.speed;c.pos+=Vec2{way.x,way.y}*.06f;c.z+=way.z*.06f;soundAt(Sound::OneDebris,{p.x+shift.x,p.y+shift.y,p.z},.55f,1.25f);
   if(pipe.sets&&opsHost())setState(pipe.sets,state(pipe.sets)+1);}}
}
Clutter* Game::clutterByNet(int level,std::uint32_t id,int& found,size_t& index){
 const size_t low=id&0xFFFFu;
 if(chunkResident(level)){auto& list=clutterOf(level);if(low>=1&&low<=list.size()&&list[low-1].netId==id){found=level;index=low-1;return &list[index];}}
 for(int l=0;l<chunkCount();++l)if(chunkResident(l)){auto& list=clutterOf(l);for(size_t i=0;i<list.size();++i)if(list[i].netId==id){found=l;index=i;return &list[i];}}
 return nullptr;
}
void Game::updateMachines(int level,float dt){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);
 for(size_t n=0;n<w.itemMachines().size();++n){const auto& m=w.itemMachines()[n];const Pose pose=Pose::standing(m.at,m.yaw);const Point3 mouth=pose.out(m.mouth());const Vec2 front=pose.way(Vec2{0,1});
  const auto noise=[&](Sound s,float gain,float pitch){soundAt(s,{mouth.x+shift.x,mouth.y+shift.y,mouth.z},gain,pitch);};
  // ---- What is out and what is not. An odd number is out, and says for the how-manieth time.
  for(int i=0;i<m.stock;++i){const StateId id=itemState(m,i);const int said=state(id);const std::uint32_t name=(std::uint32_t(level+1)<<16)|std::uint32_t(m.firstSpawn+i+1);
   // (Seen while it was still in: so the first time it comes out is news, and one that was out when the game was loaded is not.)
   if(!said){m_stockSeen.insert_or_assign(name,0);continue;}
   int on=-1;size_t at=0;Clutter* c=clutterByNet(level,name,on,at);if(!c)continue;auto known=m_stockSeen.find(name);const bool first=known==m_stockSeen.end();if(first)known=m_stockSeen.emplace(name,opsHost()?said:0).first;
   if(!(said&1)){if(!opsHost()&&!c->broken&&known->second!=said){c->broken=true;c->sleeping=true;}known->second=said;continue;}
   if(known->second!=said){known->second=said;c->broken=false;c->damage=0;c->heat={};c->dents.clear();c->hung=c->pinned=false;c->restTime=0;const Vec2 off=chunkOffset(level)-chunkOffset(on);const Vec2 out=Vec2{mouth.x,mouth.y}+front*(c->size()[1]*.5f)+off;
    c->pos=out;c->z=mouth.z;c->yaw=-m.yaw;c->pitch=c->roll=0;c->velocity=front*m.speed;c->vz=m.speed*.25f;c->spin=c->pitchSpeed=c->rollSpeed=0;c->sleeping=false;noise(m.kind==ItemMachine::Kind::Maker?Sound::LockerLatch:Sound::OneMetalBang,.45f,1.3f);}
   else if(opsHost()&&c->broken&&!first)setState(id,said+1);}   // smashed, eaten, pocketed or sold: back behind the wall
  if(!opsHost()||dt<=0)continue;
  auto& run=m_machineRuns[{level,int(n)}];
  const auto give=[&]{const int made=state(m.made);if(!m.again&&made>=m.stock){noise(Sound::LockerKnock,.4f,.8f);return false;}
   for(int k=0;k<m.stock;++k){const int i=(made+k)%m.stock;const std::uint32_t name=(std::uint32_t(level+1)<<16)|std::uint32_t(m.firstSpawn+i+1);int on=-1;size_t at=0;const Clutter* c=clutterByNet(level,name,on,at);
    if(!c||(!c->broken&&clutterSpoken(on,at))||(k==0&&false))continue;const StateId id=itemState(m,i);const int said=state(id);if(!m.again&&said)continue;
    setState(id,(said|1)+(said?2:0));setState(m.made,made+1);if(m.sets)setState(m.sets,made+1);return true;}
   return false;};
  if(m.kind==ItemMachine::Kind::Dispenser){const bool on=m.when&&state(m.when)>0;
   if(m.every>0){if(!m.when||on){run+=dt;if(run>=m.every){run=0;give();}}else run=0;}
   else{const bool before=state(m.seen)>0;if(on!=before){setState(m.seen,on);if(on)give();}}
   continue;}
  // ---- The maker. One of its hoppers is open to the sky, and it is not fussy how things get in.
  if(m.when&&state(m.when)<=0)continue;auto& list=clutterOf(level);
  const auto full=[&]{for(const auto& want:m.wants)if(state(want.have)<want.count)return false;return true;};
  if(!state(m.busy)){
   for(size_t i=0;i<list.size();++i){const auto& c=list[i];if(std::fabs(c.pos.x-m.at.x)>2||std::fabs(c.pos.y-m.at.y)>2||c.model<0||clutterSpoken(level,i))continue;const Point3 q=pose.in(Point3{c.pos.x,c.pos.y,c.z+c.height()*.5f});
    if(q.x<-1.2f||q.x>-.44f||std::fabs(q.y)>.42f||q.z<.7f||q.z>1.25f)continue;
    for(const auto& want:m.wants)if(wanted(want.model,want.group,c)&&state(want.have)<want.count){takeAwayClutter(level,i);setState(want.have,state(want.have)+1);noise(Sound::JunkMetal,.4f,1.1f);break;}}
   if(full()){for(const auto& want:m.wants)setState(want.have,state(want.have)-want.count);setState(m.busy,int(std::ceil(m.seconds*10))+1);run=0;noise(Sound::LiftCreak,.45f,.8f);}}
  else{run+=dt;while(run>=.1f&&state(m.busy)>1){run-=.1f;setState(m.busy,state(m.busy)-1);if(state(m.busy)%12==0)noise(Sound::LiftMotor,.35f,1.1f);}
   if(state(m.busy)<=1){setState(m.busy,0);run=0;noise(Sound::OneMetalFall,.4f,.8f);give();}}}
}
void Game::updateStorages(int level,float dt){
 World& w=level==m_level?m_world:m_chunks[size_t(level)].world;auto& all=w.storages();if(all.empty())return;auto& list=clutterOf(level);bool counts=false;
 for(size_t n=0;n<all.size();++n){auto& s=all[n];counts|=s.count||s.full;if(!s.lidded())continue;
  if(s.startOpen&&opsHost())if(const StateId begun=stateId("storage/"+std::to_string(s.open));!state(begun)){setState(begun,1);setState(s.open,1);}
  const float to=state(s.open)>0?1.f:0.f,was=s.swing;if(dt<=0){s.swing=to;continue;}if(s.swing==to)continue;s.swing+=std::clamp(to-s.swing,-dt*2.2f,dt*2.2f);
  // The lid was holding something up, or is about to.
  if((was<.4f)!=(s.swing<.4f)){const float r=std::hypot(s.outer().x,s.outer().y)*.5f+.2f;for(size_t i=0;i<list.size();++i)if(length(list[i].pos-Vec2{s.at.x,s.at.y})<r&&list[i].z>s.at.z-.1f&&list[i].z<s.at.z+s.outer().z+.2f&&!clutterSpoken(level,i)){list[i].sleeping=false;list[i].restTime=0;}}}
 if(!opsHost()||!counts)return;
 if(dt>0){auto& next=m_machineRuns[{level,-1}];next-=dt;if(next>0)return;next=.2f;}
 std::vector<int> in(all.size());for(size_t i=0;i<list.size();++i){const auto& c=list[i];if(c.model<0||clutterSpoken(level,i))continue;if(const int at=w.storageAt({c.pos.x,c.pos.y,c.z+c.height()*.5f});at>=0)++in[size_t(at)];}
 for(size_t n=0;n<all.size();++n){const auto& s=all[n];if(s.count&&state(s.count)!=in[n])setState(s.count,in[n]);const int full=std::min(100,int(std::lround(100.f*float(in[n])/float(std::max(1,s.capacity())))));if(s.full&&state(s.full)!=full)setState(s.full,full);}
}
void Game::updateMachinery(float dt){
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const auto* map=chunkWorld(level).mapData();if(!map)continue;
  if(!map->movers.empty())updateMovers(level,dt);
  if(!map->conveyors.empty())updateBelts(level,dt);
  if(!map->carts.empty())updateCarts(level,dt);
  if(!map->chutes.empty()&&dt>0)updateChutes(level,dt);
  if(!map->machines.empty())updateMachines(level,dt);
  if(!map->storages.empty())updateStorages(level,dt);}
}
// ---- A hand on it ----
// Carts and boxes, in front of whoever is asking.
Game::MachineHand Game::nearbyMachinery()const{
 if(dead()||(m_world.carts().empty()&&m_world.storages().empty())||holdingClutter())return {};
 const float pitch=m_player.pitch/140.f,flat=std::cos(pitch);const Point3 eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye},ahead{std::cos(m_player.angle)*flat,std::sin(m_player.angle)*flat,std::sin(pitch)};
 MachineHand best;float nearest=1;const Point3 reach=ahead*Reach;
 const auto look=[&](const Pose& p,Point3 lo,Point3 hi){const Vec2 d=Pose{p.c,p.s}.in(Vec2{reach.x,reach.y});return rayBoxFraction(p.in(eye),{d.x,d.y,reach.z},lo,hi);};
 for(size_t i=0;i<m_world.carts().size();++i){const auto& c=m_world.carts()[i];if(c.section<0)continue;const Pose p=Pose::standing(c.at,c.yaw);const Vec2 q=p.in(m_player.pos),f=Pose{p.c,p.s}.in(Vec2{std::cos(m_player.angle),std::sin(m_player.angle)});
  constexpr float L=MineCart::Long*.5f,W=MineCart::Wide*.5f;const bool inside=std::fabs(q.x)<W&&std::fabs(q.y)<L&&m_player.z>c.at.z+.2f&&m_player.z<c.at.z+MineCart::Rim-.1f,along=std::fabs(f.y)>.75f;
  if(inside){if(nearbyClutter()>=0)continue;return {MachineHand::Cart,int(i),along?f.y>0?1:-1:0,true};}
  const float t=look(p,{-W,-L,0},{W,L,MineCart::Rim+.55f});if(t>=nearest)continue;nearest=t;const bool end=std::fabs(q.y)>L-.05f&&along;best={MachineHand::Cart,int(i),end?f.y>0?1:-1:0,false};}
 for(size_t i=0;i<m_world.storages().size();++i){const auto& s=m_world.storages()[i];if(!s.lidded())continue;const Point3 o=s.outer();const Pose p=Pose::standing(s.at,s.yaw);const float t=look(p,{-o.x*.5f,-o.y*.5f,0},{o.x*.5f,o.y*.5f,o.z});if(t>=nearest)continue;
  // Open, with something in it you could take: you came for that.
  if(s.swing>.4f&&nearbyClutter()>=0)continue;
  // (And from behind a locker there is no door.)
  if(s.kind==Storage::Kind::Locker&&p.in(m_player.pos).y<0)continue;
  nearest=t;best={MachineHand::Store,int(i),0,false};}
 if(best.index>=0){const Point3 to=reach*std::max(0.f,nearest-.04f);if(!m_world.lightRayClear(m_player.pos,eye.z,m_player.pos+Vec2{to.x,to.y},eye.z+to.z))return {};}
 return best;
}
const char* Game::machineryHint()const{
 const auto h=nearbyMachinery();if(h.index<0)return nullptr;static thread_local std::string line;line=m_vrInputActive?"GRIP / ":"E / ";
 if(h.what==MachineHand::Cart)line+=h.push?"PUSH":h.inside?"GET OUT":"GET IN";
 else{const auto& s=m_world.storages()[size_t(h.index)];if(state(s.open)<=0&&s.need&&!state(s.need))line=s.locked.empty()?"LOCKED":s.locked;else line+=state(s.open)>0?"SHUT IT":"OPEN IT";}
 return line.c_str();
}
bool Game::workMachinery(int who,int level,int code){
 if(!opsHost()||level<0||level>=chunkCount()||!chunkResident(level))return false;World& w=level==m_level?m_world:m_chunks[size_t(level)].world;const Vec2 shift=chunkOffset(level)-chunkOffset(m_level);(void)who;
 if(code>=StoreUse){const size_t n=size_t(code-StoreUse);if(n>=w.storages().size())return false;const auto& s=w.storages()[n];if(!s.lidded())return false;const Point3 at{s.at.x+shift.x,s.at.y+shift.y,s.at.z+.6f};const bool open=state(s.open)>0;
  if(!open&&s.need&&!state(s.need)){soundAt(Sound::LockerKnock,at,.5f,.9f);return true;}
  setState(s.open,open?0:1);const bool wood=s.kind==Storage::Kind::Crate;soundAt(wood?Sound::OneHouseCreak:open?Sound::LockerShut:Sound::LockerCreak,at,.5f,wood?1.2f:1.f);return true;}
 const int n=(code-CartUse)/2;if(n<0||size_t(n)>=w.carts().size())return false;auto& c=w.carts()[size_t(n)];if(c.section<0)return false;const auto& t=w.tracks()[size_t(c.section)];
 const Vec2 way=Vec2{std::sin(c.yaw),std::cos(c.yaw)}*(code&1?-1.f:1.f);const float along=dot(way,Vec2{t.b.x-t.a.x,t.b.y-t.a.y})>0?1.f:-1.f;
 const float v=c.v*along;if(v<3.2f)c.v=along*std::min(3.2f,std::max(0.f,v)+2.1f);
 setState(c.place,c.section*Section+int(std::lround(c.along*1000))+1);setState(c.pace,int(std::lround(c.v*1000))+Resting);soundAt(Sound::OneMetalCreak,{c.at.x+shift.x,c.at.y+shift.y,c.at.z+.5f},.4f,1.1f);return true;
}
bool Game::machineryInteract(){
 const auto h=nearbyMachinery();if(h.index<0)return false;
 if(h.what==MachineHand::Cart&&!h.push){const auto& c=m_world.carts()[size_t(h.index)];const Pose p=Pose::standing(c.at,c.yaw);
  if(!h.inside){const Point3 in{c.at.x,c.at.y,c.at.z+MineCart::Floor};if(!hullFits({in.x,in.y},in.z,m_player.hullHeight(),.20f,true,true))return true;startHaul(in,.45f);return true;}
  // Out over whichever side she is looking at, or the other one.
  const Vec2 f=Pose{p.c,p.s}.in(Vec2{std::cos(m_player.angle),std::sin(m_player.angle)});
  for(const Vec2 q:{Vec2{f.x>0?1.f:-1.f,0},Vec2{f.x>0?-1.f:1.f,0},Vec2{0,1.35f},Vec2{0,-1.35f}}){const Vec2 out=p.out(q);const float z=groundHeight(out,c.at.z+.4f);if(z>c.at.z-1.2f&&hullFits(out,z,m_player.hullHeight(),.20f,true,true)){startHaul({out.x,out.y,z},.4f);return true;}}
  return true;}
 const int code=h.what==MachineHand::Cart?CartUse+h.index*2+(h.push<0?1:0):StoreUse+h.index;
 if(opsHost())return workMachinery(m_netSlot,m_level,code);
 net::NetHand hand;hand.kind=net::NetHand::Kind::Work;hand.level=m_level;hand.actor=code;m_netHands.push_back(hand);sound(Sound::LockerLatch,.3f);return true;
}
}
