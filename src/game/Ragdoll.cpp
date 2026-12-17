#include "Ragdoll.h"
#include "Game.h"
#include "../core/PackedResource.h"
#include <fstream>
#include <limits>
#include <map>
#include <tuple>
namespace retro {
static float dotR(RagPoint a,RagPoint b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static float lenR(RagPoint v){return std::sqrt(dotR(v,v));}
static RagPoint unitR(RagPoint v){return v*(1/std::max(.00001f,lenR(v)));}
static RagPoint crossR(RagPoint a,RagPoint b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
// Capsule envelopes include the visible suit, not only the underlying skeleton.
static const std::array<float,15>& collisionRadii(){static const auto values=[](){
 std::array<float,15> r{.23f,.23f,.18f,.13f,.105f,.09f,.13f,.105f,.09f,.16f,.12f,.13f,.16f,.12f,.13f};
 const auto&a=Ragdoll::asset();for(const auto&v:a.vertices)for(int j:{int(v.a),int(v.b)}){
  if((j==v.a?v.weight:1-v.weight)<=0)continue;
  auto segment=a.rest[Ragdoll::ends[j]]-a.rest[j];float t=std::clamp(dotR(v.p-a.rest[j],segment)/std::max(.00001f,dotR(segment,segment)),0.f,1.f);
  float distance=lenR(v.p-(a.rest[j]+segment*t))+.008f;
  r[j]=std::max(r[j],distance);r[Ragdoll::ends[j]]=std::max(r[Ragdoll::ends[j]],distance);
 }return r;}();return values;}
static constexpr int links[][2]={{0,1},{1,2},{1,3},{3,4},{4,5},{1,6},{6,7},{7,8},{0,9},{9,10},{10,11},{0,12},{12,13},{13,14},{3,6},{9,12},{3,0},{6,0},{1,9},{1,12}};
const HazmatAsset& Ragdoll::asset(){static const HazmatAsset data=[](){
 auto bytes=loadResource(245);size_t at=4;auto read=[&]<class T>(){if(at+sizeof(T)>bytes.size())throw std::runtime_error("Truncated hazmat asset");T v;std::memcpy(&v,bytes.data()+at,sizeof(v));at+=sizeof(v);return v;};
 if(bytes.size()<8||std::memcmp(bytes.data(),"RMR1",4))throw std::runtime_error("Invalid hazmat asset");auto count=read.operator()<uint32_t>();if(count>100000||count%3)throw std::runtime_error("Invalid hazmat triangles");HazmatAsset a;
 for(auto& p:a.rest){p={read.operator()<float>(),read.operator()<float>(),read.operator()<float>()};}
 a.vertices.resize(count);for(auto&v:a.vertices){v.p={read.operator()<int16_t>()*.001f,read.operator()<int16_t>()*.001f,read.operator()<int16_t>()*.001f};v.u=read.operator()<uint16_t>()/65535.f;v.v=1-read.operator()<uint16_t>()/65535.f;v.a=read.operator()<uint8_t>();v.b=read.operator()<uint8_t>();v.weight=read.operator()<uint8_t>()/255.f;v.material=read.operator()<uint8_t>();if(v.a>=15||v.b>=15||v.material>=3)throw std::runtime_error("Invalid hazmat skin");}
 if(at!=bytes.size())throw std::runtime_error("Hazmat trailing data");return a;}();return data;}
void Ragdoll::seed(const World& world){
 static const Ragdoll settled=[&](){Ragdoll r;r.initialized=true;for(int i=0;i<Count;++i){auto v=asset().rest[i];r.p[i]={8.9f-v.x*.766f+v.y*.643f,8.2f-v.z,.45f-v.x*.643f-v.y*.766f};}
  // Author an interrupted, sideways collapse, then let constraints and contact
  // settle it. Avoid the symmetric supine bind pose of a sleeping character.
  r.p[2]=r.p[2]+RagPoint{-.09f,-.035f,.03f};
  r.p[4]=r.p[4]+RagPoint{-.18f,-.38f,.12f};r.p[5]=r.p[5]+RagPoint{-.42f,-.70f,.08f};
  r.p[7]=r.p[7]+RagPoint{.12f,.05f,.05f};r.p[8]=r.p[8]+RagPoint{.20f,-.12f,.02f};
  r.p[10]=r.p[10]+RagPoint{-.34f,-.10f,.18f};r.p[11]=r.p[11]+RagPoint{-.30f,-.65f,.15f};
  r.p[13]=r.p[13]+RagPoint{.13f,.02f,.03f};r.p[14]=r.p[14]+RagPoint{.22f,-.04f,.02f};r.previous=r.p;
  for(int i=0;i<300;++i)r.update(world,1.f/120);r.sleeping=true;r.previous=r.p;r.quiet=1;r.accumulator=0;return r;}();*this=settled;
}
// Hung by the hood: the standing rest pose turned to face `facing` (it faces +y), its head joint
// on `head`, then let fall slack from there and settled.
void Ragdoll::hang(const World& world,RagPoint head,float facing,float empty){
 // Every suit on every rail falls slack the same way, so one of them does it, once, in the middle of nowhere, and the
 // rest are copies turned round. Settling each where it hung cost the locker hall five seconds of the loading screen.
 // One with something in its way still has to find out for itself.
 thread_local std::vector<std::pair<float,Ragdoll>> slackSuits;
 auto known=std::find_if(slackSuits.begin(),slackSuits.end(),[&](const auto& s){return s.first==empty;});
 if(known==slackSuits.end()){Ragdoll one;one.settleHung(nullptr,{0,0,0},0,empty);slackSuits.push_back({empty,one});known=slackSuits.end()-1;}
 const float c=std::cos(facing),s=std::sin(facing);auto placed=[&](RagPoint q){return head+RagPoint{q.x*c-q.y*s,q.x*s+q.y*c,q.z};};
 *this=known->second;for(auto&q:p)q=placed(q);previous=p;pinAt=placed(pinAt);pinAt2=placed(pinAt2);hook=head;
 const auto&radii=collisionRadii();bool clear=true;
 for(int i=0;i<Count&&clear;++i){const float r=radii[i];clear=world.supportBelow(p[i].x,p[i].y,p[i].z+.05f)<p[i].z-r;
  for(float x:{-r,r})for(float y:{-r,r})clear=clear&&world.fits(p[i].x+x,p[i].y+y,p[i].z-.015f,r+.015f)&&!world.doorBlocks(p[i].x+x,p[i].y+y,p[i].z-.015f,r+.015f);}
 if(!clear)settleHung(&world,head,facing,empty);
}
void Ragdoll::settleHung(const World* world,RagPoint head,float facing,float empty){
 *this={};initialized=true;pin=2;pinAt=head;slack=empty;const float c=std::cos(facing),s=std::sin(facing);const auto top=asset().rest[2];
 for(int i=0;i<Count;++i){const auto v=asset().rest[i]-top;p[i]=head+RagPoint{v.x*s+v.y*c,v.y*s-v.x*c,v.z};}
 // Nothing inside it: the shoulders drop and fall in, the hands hang a little forward.
 for(int i:{3,6})p[i]=p[i]+RagPoint{0,0,-.08f};for(int i:{10,13})p[i]=p[i]+RagPoint{c*.04f,s*.04f,0};   // the knees a little forward, slackfor(int i:{5,8})p[i]=p[i]+RagPoint{c*.04f,s*.04f,-.03f};
 // On a hanger by its shoulders, not by the hood: hung by the hood a row of suits reads as hanged men.
 // The hanger's hook is where the hood was; the hood, with nothing in it, falls back off the hanger.
 pin=3;pinAt=p[3];pin2=6;pinAt2=p[6];hook=head;p[2]=p[2]+RagPoint{-c*.06f,-s*.06f,-.02f};
 previous=p;for(int i=0;i<360&&!sleeping;++i)step(world,1.f/120);sleeping=true;previous=p;quiet=1;accumulator=0;
}
void Ragdoll::impulse(int joint,RagPoint velocity){if(!initialized||joint<0||joint>=Count)return;sleeping=false;quiet=0;previous[joint]=previous[joint]-velocity*(1.f/120);}
void Ragdoll::update(const World&w,float dt){step(&w,dt);}
// No world: nothing to land on and nothing to hit.
void Ragdoll::step(const World*w,float dt){
 if(!initialized||sleeping)return;const auto&radii=collisionRadii();accumulator+=std::clamp(dt,0.f,.05f);constexpr float step=1.f/120;
 std::vector<RagPoint> surface;surface.reserve(asset().vertices.size());
 while(accumulator>=step){accumulator-=step;auto before=p;
  // Ground support follows the oriented suit envelope. A spherical torso proxy
  // is useful for ray/wall tests but otherwise leaves a prone body hovering.
  std::array<float,Count> support;support.fill(.015f);skin(surface);
  for(size_t k=0;k<surface.size();++k){const auto&v=asset().vertices[k];for(int j:{int(v.a),int(v.b)}){
   if((j==v.a?v.weight:1-v.weight)<=0)continue;int end=ends[j];auto segment=p[end]-p[j];
   float t=std::clamp(dotR(surface[k]-p[j],segment)/std::max(.00001f,dotR(segment,segment)),0.f,1.f);
   float depth=(p[j]+segment*t).z-surface[k].z+.005f;support[j]=std::max(support[j],depth);support[end]=std::max(support[end],depth);
  }}
  for(int i=0;i<Count;++i){auto velocity=(p[i]-previous[i])*.985f;if(lenR(velocity)>.12f)velocity=unitR(velocity)*.12f;previous[i]=p[i];p[i]=p[i]+velocity+RagPoint{0,0,-14*step*step};}
  auto constraint=[&](int a,int b,float target){auto d=p[b]-p[a];float length=lenR(d);if(length<.00001f)return;auto correction=d*((length-target)/length*.5f);p[a]=p[a]+correction;p[b]=p[b]-correction;};
  for(int iteration=0;iteration<12;++iteration){
   for(auto&link:links)constraint(link[0],link[1],lenR(asset().rest[link[1]]-asset().rest[link[0]]));
   for(auto pair:{std::array<int,3>{3,4,5},{6,7,8},{9,10,11},{12,13,14}}){float full=lenR(asset().rest[pair[1]]-asset().rest[pair[0]])+lenR(asset().rest[pair[2]]-asset().rest[pair[1]]);if(lenR(p[pair[2]]-p[pair[0]])<full*.55f)constraint(pair[0],pair[2],full*.55f);}
   if(w)for(int i=0;i<Count;++i){float r=radii[i];float floor=w->supportBelow(p[i].x,p[i].y,std::max(before[i].z,p[i].z)+.05f);p[i].z=std::max(p[i].z,floor+support[i]);
    bool fits=true;for(float x:{-r,r})for(float y:{-r,r})fits=fits&&w->fits(p[i].x+x,p[i].y+y,p[i].z-support[i],support[i]+r)&&!w->doorBlocks(p[i].x+x,p[i].y+y,p[i].z-support[i],support[i]+r);
    if(!fits){p[i].x=before[i].x;p[i].y=before[i].y;previous[i].x=p[i].x;previous[i].y=p[i].y;}
   }
   if(pin>=0)p[pin]=pinAt;if(pin2>=0)p[pin2]=pinAt2;
  }
  if(pin>=0)previous[pin]=pinAt;if(pin2>=0)previous[pin2]=pinAt2;
  float motion=0;for(int i=0;i<Count;++i){float floor=w?w->supportBelow(p[i].x,p[i].y,p[i].z+.01f):-1e9f;if(p[i].z<=floor+support[i]+.003f){previous[i].x=p[i].x-(p[i].x-previous[i].x)*.65f;previous[i].y=p[i].y-(p[i].y-previous[i].y)*.65f;previous[i].z=p[i].z;}
   motion=std::max(motion,lenR(p[i]-before[i]));}
  quiet=motion<.0015f?quiet+step:0;if(quiet>.6f){sleeping=true;previous=p;accumulator=0;break;}
 }
}
float Ragdoll::rayHit(RagPoint origin,RagPoint direction,int& joint)const{
 float nearest=1e9f;joint=-1;if(!initialized)return nearest;const auto&radii=collisionRadii();
 for(int i=0;i<Count;++i){auto delta=p[i]-origin;float along=dotR(delta,direction);if(along>0&&along<nearest&&lenR(delta-direction*along)<radii[i]){nearest=along;joint=i;}}return nearest;
}
namespace {
struct SkinFrame{RagPoint axis,front,side;};
using SkinFrames=std::array<SkinFrame,Ragdoll::Count>;
SkinFrames skinFrames(const std::array<RagPoint,Ragdoll::Count>& joints){
 const auto across=joints[3]-joints[6],front=unitR(crossR(across,joints[1]-joints[0]));
 auto frame=[](RagPoint axis,RagPoint front,RagPoint across){axis=unitR(axis);auto v=front-axis*dotR(front,axis);if(lenR(v)<.01f)v=across-axis*dotR(across,axis);v=unitR(v);return SkinFrame{axis,v,crossR(axis,v)};};
 SkinFrames frames;
 for(int i=0;i<Ragdoll::Count;++i)frames[i]=frame(joints[Ragdoll::ends[i]]-joints[i],front,across);
 return frames;
}
// UV seams and material boundaries duplicate triangle corners. Skin one
// position for each exact (point, joints, weight), retaining the original
// corner order for the renderer. Project into the rest frames just once.
struct SkinBinding {
 struct Point {RagPoint a,b;float weight;uint32_t first;uint8_t jointA,jointB;};
 std::vector<Point> points;
 std::vector<uint32_t> source;
 explicit SkinBinding(const HazmatAsset& mesh){
  auto rest=skinFrames(mesh.rest);
  auto local=[&](RagPoint point,int joint){
   const auto v=point-mesh.rest[joint];const auto& f=rest[joint];
   return RagPoint{dotR(v,f.axis),dotR(v,f.front),dotR(v,f.side)};
  };
  std::map<std::tuple<float,float,float,uint8_t,uint8_t,float>,uint32_t> first;
  source.reserve(mesh.vertices.size());
  for(const auto& v:mesh.vertices){
   auto [it,added]=first.try_emplace(std::make_tuple(v.p.x,v.p.y,v.p.z,v.a,v.b,v.weight),uint32_t(source.size()));
   if(added)points.push_back({local(v.p,v.a),local(v.p,v.b),v.weight,it->second,v.a,v.b});
   source.push_back(it->second);
  }
 }
};
const SkinBinding& skinBinding(){static const SkinBinding binding(Ragdoll::asset());return binding;}
}
void Ragdoll::skin(std::vector<RagPoint>& result)const{
 const auto& binding=skinBinding();
 const auto frames=skinFrames(p);
 const float hood=std::sqrt(slack),flatten=slack<1?.78f:1.f;
 auto deform=[&](RagPoint v,int joint){
  const auto& f=frames[joint];const float k=joint==2?hood:slack;
  return p[joint]+f.axis*v.x+f.front*(v.y*k*flatten)+f.side*(v.z*k);
 };
 result.resize(binding.source.size());
 for(const auto& v:binding.points)
  result[v.first]=deform(v.a,v.jointA)*v.weight+deform(v.b,v.jointB)*(1-v.weight);
 for(size_t i=0;i<binding.source.size();++i)result[i]=result[binding.source[i]];
}
bool Ragdoll::test(){World world(3);Ragdoll rag;rag.seed(world);auto initial=rag.p;rag.impulse(5,{1.5f,1.f,2.f});for(int i=0;i<480;++i)rag.update(world,1.f/120);
 std::ofstream report("hazmat-physics-test.txt");float error=0;for(auto&link:links)error=std::max(error,std::fabs(lenR(rag.p[link[1]]-rag.p[link[0]])-lenR(asset().rest[link[1]]-asset().rest[link[0]])));
 float minimum=100;for(auto v:rag.skin())minimum=std::min(minimum,v.z);report<<"constraint error "<<error<<" minimum skinned height "<<minimum<<" sleeping "<<rag.sleeping<<'\n';
 for(int i=0;i<Count;++i)report<<"joint "<<i<<" radius "<<collisionRadii()[i]<<" height "<<rag.p[i].z<<'\n';
 Ragdoll fast,slow;fast.seed(world);slow=fast;fast.impulse(5,{1.5f,1,2});slow.impulse(5,{1.5f,1,2});
 for(int i=0;i<240;++i)fast.update(world,1.f/60);for(int i=0;i<480;++i)slow.update(world,1.f/120);
 float drift=0;for(int i=0;i<Count;++i)drift=std::max(drift,lenR(fast.p[i]-slow.p[i]));report<<"60/120 Hz drift "<<drift<<'\n';
 const RagPoint hook{8.9f,8.2f,1.47f};Ragdoll hung;hung.hang(world,hook,.6f);float lowest=100;for(auto v:hung.skin())lowest=std::min(lowest,v.z);
 auto onHanger=[&]{return lenR(hung.p[3]-hung.pinAt)<.001f&&lenR(hung.p[6]-hung.pinAt2)<.001f&&hung.pinAt.z<hook.z&&hung.pinAt2.z<hook.z;};
 const bool hangs=hung.sleeping&&onHanger()&&hung.p[2].z<hook.z-.05f&&hung.p[0].z>.75f&&hung.p[0].z<1.1f&&lowest>-.005f;const auto hand=hung.p[5];
 hung.impulse(5,{1.5f,0,.2f});for(int i=0;i<30;++i)hung.update(world,1.f/120);const bool swings=lenR(hung.p[5]-hand)>.02f&&onHanger();
 for(int i=0;i<2400&&!hung.sleeping;++i)hung.update(world,1.f/120);
 report<<"hung suit: pelvis "<<hung.p[0].z<<" lowest "<<lowest<<" hangs "<<hangs<<" swings "<<swings<<" settles "<<hung.sleeping<<" shoulders on hanger "<<onHanger()<<" hood "<<hook.z-hung.p[2].z<<" below the hook"<<'\n';
 // Compare every corner with the original two-joint calculation, including
 // the moving, slack and settled poses. UV splits must keep their order.
 auto matches=[&](const Ragdoll& doll){
  const auto rest=skinFrames(asset().rest),current=skinFrames(doll.p);
  const auto pose=doll.skin();
  auto deform=[&](RagPoint point,int joint){
   auto v=point-asset().rest[joint];auto a=rest[joint],b=current[joint];
   const float k=joint==2?std::sqrt(doll.slack):doll.slack;
   return doll.p[joint]+b.axis*dotR(v,a.axis)+b.front*(dotR(v,a.front)*k*(doll.slack<1?.78f:1.f))+b.side*(dotR(v,a.side)*k);
  };
  if(pose.size()!=asset().vertices.size())return false;
  for(size_t i=0;i<pose.size();++i){
   auto&v=asset().vertices[i];const auto ref=deform(v.p,v.a)*v.weight+deform(v.p,v.b)*(1-v.weight);
   if(pose[i].x!=ref.x||pose[i].y!=ref.y||pose[i].z!=ref.z)return false;
  }
  return true;
 };
 auto moving=hung;moving.impulse(5,{1.5f,0,.2f});moving.update(world,1.f/60);
 const bool exact=matches(rag)&&matches(fast)&&matches(hung)&&matches(moving);
 report<<"skinning unique "<<skinBinding().points.size()<<" corners "<<asset().vertices.size()<<" exact "<<exact<<'\n';
 return exact&&error<.035f&&minimum>-.005f&&lenR(initial[5]-rag.p[5])>.02f&&rag.sleeping&&drift<.001f&&hangs&&swings&&hung.sleeping&&onHanger();
}
void Game::updateHungSuits(float dt){
 if(m_hungSuits.size()<size_t(chunkCount()))m_hungSuits.resize(size_t(chunkCount()));m_suitPushCooldown=std::max(0.f,m_suitPushCooldown-dt);
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const auto&w=level==m_level?m_world:m_chunks[size_t(level)].world;auto&suits=m_hungSuits[size_t(level)];
  if(suits.size()!=w.hungSuits().size()){suits.assign(w.hungSuits().size(),{});for(size_t i=0;i<suits.size();++i){const auto&h=w.hungSuits()[i];suits[i].hang(w,{h.hook.x,h.hook.y,h.hook.z},h.facing);}}
  if(level!=m_level)continue;
  for(auto&suit:suits){
   // Brushed past, it swings away from her.
   if(length(m_velocity)>.5f&&m_suitPushCooldown<=0){int nearest=-1;float best=.42f*.42f;
    for(int j=0;j<Ragdoll::Count;++j){auto p=suit.p[j];float d=lengthSq(Vec2{p.x,p.y}-m_player.pos);if(d<best&&p.z>m_player.z&&p.z<m_player.z+1.8f){nearest=j;best=d;}}
    if(nearest>=0){suit.impulse(nearest,{m_velocity.x*.12f,m_velocity.y*.12f,.04f});m_suitPushCooldown=.12f;}}
   suit.update(w,dt);}
 }
}
Game Game::hazmatInspection(int view){int camera=view%3;auto game=mapInspection(camera==0?Vec2{7.2f,6.1f}:camera==1?Vec2{10.8f,6.1f}:Vec2{8.9f,9.5f},camera==0?.65f:camera==1?2.55f:-kPi*.5f,-35,3,false,0,true);if(view==3)game.m_hazmat.impulse(5,{1.5f,1,2});return game;}
bool Game::testHazmat(){
 if(!Ragdoll::test())return false;auto game=hazmatInspection(0);game.m_hazmat.impulse(5,{1,0,2});game.update({},.025f);
 auto data=game.encodeSave();Game restored;if(!restored.decodeSave(data))return false;
 // Save loading may intentionally reconcile stripped/older authored content with
 // the current build, so a synthetic scenery-only inspection save is not
 // required to re-encode byte-for-byte. The hazmat state itself must survive.
 if(!restored.m_hazmat.initialized||restored.m_hazmat.sleeping!=game.m_hazmat.sleeping)return false;
 for(int i=0;i<Ragdoll::Count;++i){auto a=restored.m_hazmat.p[i],b=game.m_hazmat.p[i];if(lenR(a-b)>.0001f)return false;}
 int joint=-1;auto point=game.m_hazmat.p[1];if(game.m_hazmat.rayHit(point+RagPoint{0,0,2},{0,0,-1},joint)>2.3f||joint<0)return false;
 return true;
}
}
