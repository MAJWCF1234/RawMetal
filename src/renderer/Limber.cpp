#include "Limber.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <unordered_map>
namespace retro::limber {
namespace {
using namespace humanoid;
constexpr int FootL=12,FootR=13,Parts=14;
int parentOf(int p){switch(p){case Belly:case ThighL:case ThighR:return Pelvis;case Chest:return Belly;case Head:case UpperArmL:case UpperArmR:return Chest;case ForearmL:return UpperArmL;case ForearmR:return UpperArmR;case ShinL:return ThighL;case ShinR:return ThighR;case FootL:return ShinL;case FootR:return ShinR;default:return -1;}}
float dot(Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Point3 cross(Point3 a,Point3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
float len(Point3 a){return std::sqrt(dot(a,a));}
Point3 unit(Point3 a,Point3 other={0,1,0}){const float l=len(a);return l>1e-6f?a*(1/l):other;}
using Turn=std::array<Point3,3>;   // its columns
constexpr Turn Still{Point3{1,0,0},Point3{0,1,0},Point3{0,0,1}};
Point3 turned(const Turn& t,Point3 p){return t[0]*p.x+t[1]*p.y+t[2]*p.z;}
Turn after(const Turn& a,const Turn& b){return {turned(a,b[0]),turned(a,b[1]),turned(a,b[2])};}
Turn about(Point3 axis,float angle){const float c=std::cos(angle),s=std::sin(angle);auto r=[&](Point3 p){return p*c+cross(axis,p)*s+axis*(dot(axis,p)*(1-c));};return {r({1,0,0}),r({0,1,0}),r({0,0,1})};}
Turn between(Point3 a,Point3 b){a=unit(a);b=unit(b);Point3 x=cross(a,b);const float s=len(x),c=std::clamp(dot(a,b),-1.f,1.f);if(s<1e-5f)return Still;return about(x*(1/s),std::atan2(s,c));}
}
const Skin& skinOf(int key,const Labels& labels,const std::vector<MeshTriangle>& bind){
 static std::mutex guard;static std::map<int,Skin> made;std::lock_guard lock(guard);auto found=made.find(key);if(found!=made.end())return found->second;
 Skin s;const size_t T=bind.size();s.ok=labels.ok&&labels.part.size()==T&&T>0;if(!s.ok)return made.emplace(key,std::move(s)).first->second;
 std::vector<Point3> at;s.corner.resize(T*3);
 {std::unordered_map<std::uint64_t,int> cells;auto q=[](float v){return std::uint64_t(std::int64_t(std::floor(v*500.f+.5f)))&0x1fffffu;};
  for(size_t t=0;t<T;++t)for(int k=0;k<3;++k){const auto p=bind[t].v[k].p;auto [slot,fresh]=cells.try_emplace(q(p.x)|q(p.y)<<21|q(p.z)<<42,int(at.size()));if(fresh)at.push_back(p);s.corner[t*3+size_t(k)]=slot->second;}}
 const float H=labels.height;float y0=1e30f;for(auto p:at)y0=std::min(y0,p.y);
 // A foot is the shin's last twentieth of him.
 auto partOf=[&](size_t t){int p=labels.part[t];if(p==ShinL||p==ShinR){const float y=(bind[t].v[0].p.y+bind[t].v[1].p.y+bind[t].v[2].p.y)/3;if(y<y0+.055f*H)return p==ShinL?FootL:FootR;}return p;};
 std::vector<std::uint32_t> touch(at.size(),0);std::vector<int> cornerOf(at.size(),0);for(size_t t=0;t<T;++t)for(int k=0;k<3;++k){const int v=s.corner[t*3+size_t(k)];touch[size_t(v)]|=1u<<partOf(t);cornerOf[size_t(v)]=int(t*3)+k;}
 std::array<std::vector<int>,Parts> ring;for(int p=1;p<Parts;++p){const int up=parentOf(p);if(up<0)continue;for(size_t v=0;v<at.size();++v)if((touch[v]>>p&1)&&(touch[v]>>up&1)){ring[size_t(p)].push_back(int(v));s.seam[size_t(p)].push_back(cornerOf[v]);}}
 for(int p:std::initializer_list<int>{ThighL,ThighR,ShinL,ShinR,FootL,FootR,UpperArmL,UpperArmR,ForearmL,ForearmR,Belly,Chest,Head})if(ring[size_t(p)].empty())s.ok=false;
 if(!s.ok)return made.emplace(key,std::move(s)).first->second;
 s.points.resize(at.size());
 for(size_t v=0;v<at.size();++v){int own=0;while(!(touch[v]>>own&1))++own;
  // Near a joint the skin goes a share with each side: half and half on the seam itself.
  auto& P=s.points[v];P.part={(unsigned char)own,0,0};float total=0;int n=1;
  for(int p=1;p<Parts&&n<3;++p){const int up=parentOf(p);if(up<0||(p!=own&&up!=own))continue;const float R=(p==FootL||p==FootR?.03f:p==ForearmL||p==ForearmR?.045f:p==Belly||p==Chest?.10f:.065f)*H;float d=R;for(int r:ring[size_t(p)])d=std::min(d,len(at[size_t(r)]-at[v]));if(d>=R)continue;
   float w=.5f*(1-d/R);w=w*w*2;P.part[size_t(n)]=(unsigned char)(p==own?up:p);P.weight[size_t(n)]=w;total+=w;++n;}
  if(total>.66f)for(int k=1;k<n;++k)P.weight[size_t(k)]*=.66f/total;P.weight[0]=1-P.weight[1]-P.weight[2];}
 // Which of the two is the -x one, and the ends of his hands and feet.
 auto meanX=[&](int part){float x=0;int n=0;for(size_t v=0;v<at.size();++v)if(touch[v]>>part&1){x+=at[v].x;++n;}return x/float(std::max(1,n));};
 s.leg=meanX(ThighL)<meanX(ThighR)?std::array<int,2>{0,1}:std::array<int,2>{1,0};s.arm=meanX(ForearmL)<meanX(ForearmR)?std::array<int,2>{0,1}:std::array<int,2>{1,0};
 for(int k=0;k<2;++k){const int fore=ForearmL+s.arm[size_t(k)];Point3 elbow{};for(int r:ring[size_t(fore)])elbow=elbow+at[size_t(r)];elbow=elbow*(1/float(ring[size_t(fore)].size()));float far=0;for(size_t v=0;v<at.size();++v)if(touch[v]>>fore&1)far=std::max(far,len(at[v]-elbow));
  for(size_t v=0;v<at.size();++v)if((touch[v]>>fore&1)&&len(at[v]-elbow)>.72f*far)s.tip[size_t(k)].push_back(cornerOf[v]);
  const int foot=FootL+s.leg[size_t(k)];for(size_t v=0;v<at.size();++v)if((touch[v]>>foot&1)&&at[v].y<y0+.02f*H)s.sole[size_t(k)].push_back(cornerOf[v]);s.ok&=!s.tip[size_t(k)].empty()&&!s.sole[size_t(k)].empty();}
 return made.emplace(key,std::move(s)).first->second;}
Point3 Bend::carry(int part,Point3 p)const{return to[size_t(part)]+turned(turn[size_t(part)],p-from[size_t(part)]);}
Point3 Bend::chest(Point3 p)const{return carry(Chest,p);}
Bend bend(const Skin& s,const std::vector<MeshTriangle>& posed,const balance::Pose& pose,const std::array<Point3,2>& foot,const std::array<Point3,2>& hand,Point3 foldAxis,float fold,float drop,Point3 hole,bool guns){
 auto mean=[&](const std::vector<int>& c){Point3 m{};for(int i:c)m=m+posed[size_t(i/3)].v[i%3].p;return m*(1.f/float(std::max<size_t>(1,c.size())));};
 Bend b;b.turn.fill(Still);std::array<Point3,16> joint{};for(int p=1;p<Parts;++p)joint[size_t(p)]=mean(s.seam[size_t(p)]);joint[Pelvis]=(joint[ThighL]+joint[ThighR])*.5f;
 auto put=[&](int p,Point3 to,const Turn& t){b.from[size_t(p)]=joint[size_t(p)];b.to[size_t(p)]=to;b.turn[size_t(p)]=t;};
 put(Pelvis,joint[Pelvis]-Point3{0,drop,0},Still);
 // The waist in two halves, and the head mostly stays level: people look where they are falling.
 const Turn half=about(foldAxis,fold*.5f);put(Belly,b.carry(Pelvis,joint[Belly]),half);const Turn whole=after(half,half);put(Chest,b.carry(Belly,joint[Chest]),whole);put(Head,b.carry(Chest,joint[Head]),about(foldAxis,fold*.35f));
 // The hole is in his chest, however he is crouched; not in the air over it.
 {const Point3 neck=(b.carry(Chest,joint[UpperArmL])+b.carry(Chest,joint[UpperArmR]))*.5f,down=unit(b.carry(Pelvis,joint[Pelvis])-neck,{0,-1,0}),front=unit(Point3{0,0,1}-down*down.z,{0,0,1});b.hole=neck+Point3{hole.x,0,0}+down*hole.z+front*hole.y;}
 // Two bones to a place: the knee or the elbow stays on the side it was bent to.
 auto limb=[&](int upper,int lower,Point3 root,const Turn& base,Point3 end,Point3 want,float hold,Point3 pole){
  const Point3 J=joint[size_t(upper)],K=joint[size_t(lower)];const Point3 k0=root+turned(base,K-J),e0=root+turned(base,end-J);
  const Point3 target=e0+(want-e0)*hold;const float a=len(K-J),c=len(end-K);Point3 d=target-root;float l=len(d);const float most=(a+c)*.998f,least=std::fabs(a-c)*1.02f+.01f;const float r=std::clamp(l,least,most);d=unit(d,{0,-1,0});
  const float along=(a*a+r*r-c*c)/(2*r),off=std::sqrt(std::max(0.f,a*a-along*along));Point3 side=k0-root;side=side-d*dot(side,d);const Point3 p=pole-d*dot(pole,d);side=unit(side)*std::min(1.f,len(side)*30)+unit(p)*(.6f*hold);side=unit(side-d*dot(side,d),unit(p));
  const Point3 knee=root+d*along+side*off,tip=root+d*r;
  const Turn t1=after(between(k0-root,knee-root),base);put(upper,root,t1);
  const Turn t2=after(between(turned(t1,end-K),tip-knee),t1);put(lower,knee,t2);return tip;};
 for(int k=0;k<2;++k){const int L=s.leg[size_t(k)],thigh=ThighL+L,shin=ShinL+L,sole=FootL+L;const Point3 under=mean(s.sole[size_t(k)]),ankle=joint[size_t(sole)];
  // Asked for a place on the floor; his clip's own lift of the foot is not wanted there.
  const Point3 want=ankle+(foot[size_t(k)]-under);const Point3 got=limb(thigh,shin,b.carry(Pelvis,joint[size_t(thigh)]),Still,ankle,want,pose.footHold[size_t(k)],{0,0,1});put(sole,got,Still);}
 for(int k=0;k<2;++k){const int A=s.arm[size_t(k)],upper=UpperArmL+A,fore=ForearmL+A;const Point3 tip=mean(s.tip[size_t(k)]);const float hold=guns?0.f:pose.handHold[size_t(k)];
  limb(upper,fore,b.carry(Chest,joint[size_t(upper)]),whole,tip,hand[size_t(k)]+(b.hole-hand[size_t(k)])*pose.onHole[size_t(k)],hold,{k?.6f:-.6f,-.5f,-.6f});}
 return b;}
Bend bendAt(const Skin& skin,const std::vector<MeshTriangle>& posed,const balance::Pose& pose,Point3 at,float yaw,float scale,Vec2 lean,bool guns){
 const float c=std::cos(yaw),s=std::sin(yaw),drop=.5f*(lean.x*lean.x+lean.y*lean.y);
 // Back out of the lean and the turn, into the mesh's own space.
 auto inside=[&](Point3 p){const float up=(p.z-at.z)/(1-drop);const float dx=p.x-at.x-lean.x*up,dy=p.y-at.y-lean.y*up;return Point3{(dx*c-dy*s)/scale,up/scale,(dx*s+dy*c)/scale};};
 const Vec2 f=pose.fold;const float fold=length(f);const Point3 axis=fold>1e-4f?cross({0,1,0},Point3{(f.x*c-f.y*s)/fold,0,(f.x*s+f.y*c)/fold}):Point3{1,0,0};
 return bend(skin,posed,pose,{inside(pose.foot[0]),inside(pose.foot[1])},{inside(pose.hand[0]),inside(pose.hand[1])},axis,fold,pose.drop/scale,pose.hole*(1/scale),guns);}
Bend posed(const Skin& s,const std::vector<MeshTriangle>& faces,const std::array<float,3>& head,const std::array<std::array<float,3>,12>& J,float left){
 Bend b;b.turn.fill(Still);std::array<Point3,16> joint{};
 for(int p=1;p<Parts;++p){Point3 m{};const auto& seam=s.seam[size_t(p)];for(int i:seam)m=m+faces[size_t(i/3)].v[i%3].p;joint[size_t(p)]=m*(1.f/float(std::max<size_t>(1,seam.size())));}
 joint[Pelvis]=(joint[ThighL]+joint[ThighR])*.5f;b.from[Pelvis]=b.to[Pelvis]=joint[Pelvis];
 // lean is to its right for the trunk and outward for a limb, which is the other way round on the other side of him.
 const auto bent=[&](const std::array<float,3>& a,float out,bool shutsBack){return after(about({0,1,0},-a[0]*left),after(about({0,0,1},a[2]*out*left),about({1,0,0},shutsBack?a[1]:-a[1])));};
 const auto hang=[&](int p,int up,const Turn& own){b.from[size_t(p)]=joint[size_t(p)];b.to[size_t(p)]=b.carry(up,joint[size_t(p)]);b.turn[size_t(p)]=after(b.turn[size_t(up)],own);};
 hang(Belly,Pelvis,bent(J[1],1,false));hang(Chest,Belly,bent(J[0],1,false));hang(Head,Chest,bent(head,1,false));
 for(int side=0;side<2;++side){   // 0 its left
  const size_t k=(left>0)==(side==0)?1:0;const float out=side?-1.f:1.f;const int A=s.arm[k],L=s.leg[k];const auto of=[&](int first){return J[size_t(first+side)];};
  hang(UpperArmL+A,Chest,bent(of(2),out,false));hang(ForearmL+A,UpperArmL+A,bent(of(4),out,false));
  hang(ThighL+L,Pelvis,bent(of(6),out,false));hang(ShinL+L,ThighL+L,bent(of(8),out,true));hang(FootL+L,ShinL+L,bent(of(10),out,false));}
 return b;}
void apply(const Skin& s,const Bend& b,const std::vector<MeshTriangle>& posed,std::vector<MeshTriangle>& out){
 out=posed;for(size_t t=0;t<out.size();++t)for(int k=0;k<3;++k){const auto& P=s.points[size_t(s.corner[t*3+size_t(k)])];const Point3 p=out[t].v[k].p;Point3 q=b.carry(P.part[0],p)*P.weight[0];for(int j=1;j<3;++j)if(P.weight[size_t(j)]>0)q=q+b.carry(P.part[size_t(j)],p)*P.weight[size_t(j)];out[t].v[k].p=q;}}
}
