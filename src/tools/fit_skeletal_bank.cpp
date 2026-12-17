#include "../ThirdParty/ufbx/ufbx.h"
#include "../renderer/SkeletalBank.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

// A baked vertex bank (RMA3) turned back into the bones that made it (RMS1, SkeletalBank.h):
//   fit MODEL.fbx IN.bin OUT.bin
// For when the takes a bank was cut from are long gone. The model's own skin says how much of each vertex belongs to
// which bone; each sample is then a handful of rigid bodies to lay over a cloud of points, solved bone by bone until
// nothing moves. Prints how far off the result is, and refuses to write one anybody would notice.
using retro::skeletal::kQuat;using retro::skeletal::kMetre;
struct P{double x=0,y=0,z=0;};
static P operator+(P a,P b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
static P operator-(P a,P b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static P operator*(P a,double s){return {a.x*s,a.y*s,a.z*s};}
struct Rigid{double q[4]={0,0,0,1};P at;double r[9]={1,0,0,0,1,0,0,0,1};
 void unpack(){const double x=q[0],y=q[1],z=q[2],w=q[3];const double m[9]={1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)};std::copy(m,m+9,r);}
 P turn(P v)const{return {r[0]*v.x+r[1]*v.y+r[2]*v.z,r[3]*v.x+r[4]*v.y+r[5]*v.z,r[6]*v.x+r[7]*v.y+r[8]*v.z};}
 P operator()(P v)const{return turn(v)+at;}};
// The rotation that best lays one cloud on another (Horn): the largest eigenvector of a 4x4, by Jacobi.
static void best(const double S[9],double q[4]){
 const double xx=S[0],xy=S[1],xz=S[2],yx=S[3],yy=S[4],yz=S[5],zx=S[6],zy=S[7],zz=S[8];
 double a[4][4]={{xx+yy+zz,yz-zy,zx-xz,xy-yx},{yz-zy,xx-yy-zz,xy+yx,zx+xz},{zx-xz,xy+yx,-xx+yy-zz,yz+zy},{xy-yx,zx+xz,yz+zy,-xx-yy+zz}},v[4][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
 for(int sweep=0;sweep<40;++sweep){double off=0,on=0;for(int i=0;i<4;++i)for(int j=0;j<4;++j)(i==j?on:off)+=a[i][j]*a[i][j];if(off<=1e-26*on||on==0)break;
  for(int p=0;p<3;++p)for(int r=p+1;r<4;++r){if(std::fabs(a[p][r])<1e-300)continue;const double th=(a[r][r]-a[p][p])/(2*a[p][r]),t=(th>=0?1:-1)/(std::fabs(th)+std::sqrt(th*th+1)),c=1/std::sqrt(t*t+1),s=t*c;
   for(int k=0;k<4;++k){const double x=a[k][p],y=a[k][r];a[k][p]=c*x-s*y;a[k][r]=s*x+c*y;}
   for(int k=0;k<4;++k){const double x=a[p][k],y=a[r][k];a[p][k]=c*x-s*y;a[r][k]=s*x+c*y;}
   for(int k=0;k<4;++k){const double x=v[k][p],y=v[k][r];v[k][p]=c*x-s*y;v[k][r]=s*x+c*y;}}}
 int top=0;for(int i=1;i<4;++i)if(a[i][i]>a[top][top])top=i;
 q[3]=v[0][top];q[0]=v[1][top];q[1]=v[2][top];q[2]=v[3][top];
}
int main(int argc,char**argv){
 if(argc!=4){std::cerr<<"fit MODEL.fbx IN.bin OUT.bin\n";return 1;}
 ufbx_load_opts options{};options.target_axes=ufbx_axes_right_handed_y_up;options.target_unit_meters=1;options.evaluate_skinning=true;
 const ufbx_scene* scene=ufbx_load_file(argv[1],&options,nullptr);if(!scene)return 2;
 std::ifstream in(argv[2],std::ios::binary);const std::vector<unsigned char> bank{std::istreambuf_iterator<char>(in),{}};
 if(bank.size()<20||std::memcmp(bank.data(),"RMA3",4)){std::cerr<<"not an RMA3 bank\n";return 3;}
 uint32_t corners,total,clips,unique;std::memcpy(&corners,&bank[4],4);std::memcpy(&total,&bank[8],4);std::memcpy(&clips,&bank[12],4);std::memcpy(&unique,&bank[16],4);
 retro::skeletal::Topology topo;if(!retro::skeletal::topology(scene,topo)||topo.corners.size()!=corners||topo.unique.size()!=unique){std::cerr<<"topology "<<topo.corners.size()<<" "<<topo.unique.size()<<" against "<<corners<<" "<<unique<<"\n";return 4;}
 std::vector<uint16_t> remap(corners);std::memcpy(remap.data(),&bank[20],corners*2);if(remap!=topo.remap){std::cerr<<"corner order differs\n";return 4;}
 std::vector<uint32_t> count(clips);std::memcpy(count.data(),&bank[20+size_t(corners)*2],clips*4);
 const size_t payload=20+size_t(corners)*2+size_t(clips)*4,end=payload+size_t(total)*unique*6;if(bank.size()<end)return 5;
 const auto skeleton=retro::skeletal::bonesOf(scene);const uint32_t bones=uint32_t(skeleton.list.size());
 std::vector<std::array<float,3>> scale(bones),pivot(bones);double apart=0;
 for(auto n:scene->nodes)if(n->mesh){if(n->mesh->skin_deformers.count!=1){std::cerr<<"a mesh without one skin\n";return 6;}
  for(auto c:n->mesh->skin_deformers[0]->clusters)for(int e=0;e<12;++e)apart=std::max(apart,double(std::fabs(c->geometry_to_bone.v[e]-skeleton.list[skeleton.of.at(c)]->geometry_to_bone.v[e])));}
 if(apart>1e-3){std::cerr<<"its meshes were not bound in one space ("<<apart<<")\n";return 6;}
 for(uint32_t k=0;k<bones;++k){const auto* c=skeleton.list[k];const auto s=c->geometry_to_world_transform.scale;scale[k]={float(s.x),float(s.y),float(s.z)};
  const ufbx_matrix back=ufbx_matrix_invert(&c->geometry_to_bone);const ufbx_vec3 p=ufbx_transform_position(&back,{0,0,0});pivot[k]={float(p.x),float(p.y),float(p.z)};}
 struct Hold{uint32_t vertex;double w;P v;};std::vector<std::vector<Hold>> holds(bones);
 for(uint32_t i=0;i<unique;++i){const uint32_t source=topo.unique[i].second;const ufbx_mesh* worn=scene->nodes[topo.unique[i].first]->mesh;const ufbx_skin_deformer* skin=worn->skin_deformers[0];
  const auto sv=skin->vertices[source];double sum=0;for(uint32_t k=0;k<sv.num_weights;++k){const auto w=skin->weights[sv.weight_begin+k];if(skin->clusters[w.cluster_index]->bone_node)sum+=w.weight;}
  if(sum<=0){std::cerr<<"vertex without weights\n";return 6;}
  for(uint32_t k=0;k<sv.num_weights;++k){const auto w=skin->weights[sv.weight_begin+k];if(!skin->clusters[w.cluster_index]->bone_node||w.weight<=0)continue;const auto b=worn->vertices[source];const auto c=skeleton.of.at(skin->clusters[w.cluster_index]);
   holds[c].push_back({i,double(float(w.weight/sum)),{(b.x-pivot[c][0])*scale[c][0],(b.y-pivot[c][1])*scale[c][1],(b.z-pivot[c][2])*scale[c][2]}});}}
 std::vector<std::vector<Rigid>> fitted;fitted.reserve(total);
 std::vector<Rigid> now(bones);
 for(uint32_t k=0;k<bones;++k){const auto x=skeleton.list[k]->geometry_to_world_transform;now[k].q[0]=x.rotation.x;now[k].q[1]=x.rotation.y;now[k].q[2]=x.rotation.z;now[k].q[3]=x.rotation.w;now[k].unpack();
  const P t{x.translation.x,x.translation.y,x.translation.z};now[k].at=t+now[k].turn({pivot[k][0]*scale[k][0],pivot[k][1]*scale[k][1],pivot[k][2]*scale[k][2]});}
 std::vector<P> want(unique),have(unique);std::vector<double> errors;size_t at=payload;double worst=0,sumSq=0;
 uint32_t sample=0;
 for(uint32_t c=0;c<clips;++c)for(uint32_t s=0;s<count[c];++s,++sample){
  for(auto&p:want){int16_t v[3];std::memcpy(v,&bank[at],6);at+=6;p={v[0]/1000.,v[1]/1000.,v[2]/1000.};}
  const auto before=now;
  auto solve=[&](uint32_t k,bool alone){
   auto&h=holds[k];if(h.empty())return;double W=0;P a{},b{};std::vector<P> y(h.size());std::vector<double> ww(h.size());
   for(size_t i=0;i<h.size();++i){const auto&e=h[i];if(alone){y[i]=want[e.vertex];ww[i]=e.w*e.w*e.w*e.w;}else{y[i]=(want[e.vertex]-have[e.vertex])*(1/e.w)+now[k](e.v);ww[i]=e.w*e.w;}
    W+=ww[i];a=a+e.v*ww[i];b=b+y[i]*ww[i];}
   // A faint memory of the last sample keeps a bone that holds next to nothing from spinning.
   const double keep=alone?1e-6:1e-4,arm=.03;P marks[6]={{arm,0,0},{-arm,0,0},{0,arm,0},{0,-arm,0},{0,0,arm},{0,0,-arm}};
   for(auto&m:marks){W+=keep;a=a+m*keep;b=b+before[k](m)*keep;}
   a=a*(1/W);b=b*(1/W);double S[9]={};auto add=[&](P v,P t,double w){v=v-a;t=t-b;S[0]+=w*v.x*t.x;S[1]+=w*v.x*t.y;S[2]+=w*v.x*t.z;S[3]+=w*v.y*t.x;S[4]+=w*v.y*t.y;S[5]+=w*v.y*t.z;S[6]+=w*v.z*t.x;S[7]+=w*v.z*t.y;S[8]+=w*v.z*t.z;};
   for(size_t i=0;i<h.size();++i)add(h[i].v,y[i],ww[i]);for(auto&m:marks)add(m,before[k](m),keep);
   Rigid next;best(S,next.q);next.unpack();next.at=b-next.turn(a);
   if(!alone)for(const auto&e:h)have[e.vertex]=have[e.vertex]+(next(e.v)-now[k](e.v))*e.w;
   now[k]=next;};
  if(!s)for(uint32_t k=0;k<bones;++k)solve(k,true);
  auto settle=[&]{std::fill(have.begin(),have.end(),P{});for(uint32_t k=0;k<bones;++k)for(const auto&e:holds[k])have[e.vertex]=have[e.vertex]+now[k](e.v)*e.w;};settle();
  double last=1e9;for(int round=0;round<(s?120:400);++round){for(uint32_t k=0;k<bones;++k)solve(round&1?bones-1-k:k,false);
   double e=0;for(uint32_t i=0;i<unique;++i){const P d=want[i]-have[i];e+=d.x*d.x+d.y*d.y+d.z*d.z;}if(last-e<1e-4*e&&round>6)break;last=e;}
  if(std::getenv("FIT_TRACE")){double e=0;uint32_t w=0;int over=0;for(uint32_t i=0;i<unique;++i){const P d=want[i]-have[i];const double l=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);over+=l>.003;if(l>e){e=l;w=i;}}
   if(e>.003){std::cout<<"clip "<<c<<" sample "<<s<<"/"<<count[c]<<": "<<over<<" vertices over 3 mm, worst "<<e*1000<<" at "<<want[w].x<<","<<want[w].y<<","<<want[w].z<<" held by";for(uint32_t k=0;k<bones;++k)for(auto&h:holds[k])if(h.vertex==w)std::cout<<' '<<(skeleton.list[k]->bone_node?skeleton.list[k]->bone_node->name.data:"?")<<' '<<h.w;std::cout<<'\n';}}
  for(uint32_t i=0;i<unique;++i){const P d=want[i]-have[i];const double e=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);sumSq+=e*e;worst=std::max(worst,e);errors.push_back(e);}
  fitted.push_back(now);
 }
 std::nth_element(errors.begin(),errors.begin()+errors.size()*999/1000,errors.end());
 std::cout<<"fitted "<<total<<" samples, "<<bones<<" bones: rms "<<std::sqrt(sumSq/double(errors.size()))*1000<<" mm, 99.9% within "<<errors[errors.size()*999/1000]*1000<<" mm, worst "<<worst*1000<<" mm\n";
 std::vector<unsigned char> rms;auto add=[&](const void* p,size_t n){const auto* b=static_cast<const unsigned char*>(p);rms.insert(rms.end(),b,b+n);};
 add("RMS1",4);for(uint32_t v:{corners,total,clips,unique,bones})add(&v,4);add(remap.data(),remap.size()*2);
 for(auto&u:topo.unique)add(&u.first,4);for(auto&u:topo.unique)add(&u.second,4);
 add(count.data(),count.size()*4);for(uint32_t c=0;c<clips;++c){const uint8_t loop=2;add(&loop,1);}   // closed already, and standing where it stood
 for(auto&s:scale)add(s.data(),12);for(auto&p:pivot)add(p.data(),12);
 std::vector<int32_t> firstAt;std::vector<int16_t> stream;size_t from=0;
 for(uint32_t c=0;c<clips;++c){for(uint32_t k=0;k<bones;++k){double q0[4]={};std::vector<std::array<double,4>> q(count[c]);
   for(uint32_t s=0;s<count[c];++s){double d=0;for(int a=0;a<4;++a){q[s][size_t(a)]=fitted[from+s][k].q[a];d+=q[s][size_t(a)]*q0[a];}if(s&&d<0)for(auto&v:q[s])v=-v;for(int a=0;a<4;++a)q0[a]=q[s][size_t(a)];}
   for(int a=0;a<4;++a){int last=0;for(uint32_t s=0;s<count[c];++s){const int v=int(std::lround(std::clamp(q[s][size_t(a)],-1.,1.)*kQuat));stream.push_back(int16_t(v-last));last=v;}}
   for(int a=0;a<3;++a){int32_t last=0;for(uint32_t s=0;s<count[c];++s){const P&p=fitted[from+s][k].at;const int32_t v=int32_t(std::llround((a==0?p.x:a==1?p.y:p.z)*kMetre));if(!s)firstAt.push_back(v);else{if(std::abs(v-last)>32767){std::cerr<<"a bone jumps\n";return 7;}stream.push_back(int16_t(v-last));}last=v;}}}
  from+=count[c];}
 add(firstAt.data(),firstAt.size()*4);const uint32_t changes=uint32_t(stream.size());add(&changes,4);
 std::vector<uint16_t> zig(stream.size());for(size_t i=0;i<stream.size();++i){const int v=stream[i];zig[i]=uint16_t((unsigned(v)<<1)^unsigned(v>>31));}
 for(auto z:zig){const uint8_t b=uint8_t(z);add(&b,1);}for(auto z:zig){const uint8_t b=uint8_t(z>>8);add(&b,1);}
 rms.insert(rms.end(),bank.begin()+std::ptrdiff_t(end),bank.end());   // joints and clip lengths ride along as they were
 std::string error;const auto back=retro::skeletal::expand(scene,rms,error);if(back.size()!=bank.size()||std::memcmp(back.data(),bank.data(),payload)||std::memcmp(back.data()+end,bank.data()+end,bank.size()-end)){std::cerr<<"does not load back: "<<error<<"\n";return 8;}
 size_t off[8]={};int far=0;for(size_t i=payload;i<end;i+=2){int16_t a,b;std::memcpy(&a,&bank[i],2);std::memcpy(&b,&back[i],2);const int d=std::abs(int(a)-int(b));++off[std::min(d,7)];far=std::max(far,d);}
 std::cout<<bank.size()<<" -> "<<rms.size()<<" bytes; loaded back, a number is off by 0/1/2/3/4/5/6/7+ mm:";for(auto n:off)std::cout<<' '<<n;std::cout<<"; worst "<<far<<" mm\n";
 // A loop that did not close by itself was closed by sliding its points home, which shortens a leg on the way. Bones do not
 // shorten, so those few samples come back better than they went in; everything else has to come back the same.
 if(errors[errors.size()*999/1000]>.0025){std::cerr<<"not good enough to ship\n";return 9;}
 std::ofstream out(argv[3],std::ios::binary);out.write(reinterpret_cast<const char*>(rms.data()),std::streamsize(rms.size()));return out?0:10;
}
