#include "../ThirdParty/ufbx/ufbx.h"
#include "../renderer/SkeletalBank.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <functional>
#include <map>

// Mixamo takes onto a Mixamo-named rig (the transformed worker):
//   bake --takes target.fbx out.bin TAKE.fbx:FIRST:LAST[:drift] ...
// one take per clip, five or more in the runtime's order (idle, move, strike,
// pain, death, then any extra). FIRST and LAST are the take's own frames at its
// own rate (1 is its first); each clip is sampled at every frame of that window and
// written as RMA3. Each take's own static pose is its rest. The target may name
// its bones Mixamo's way or Claire's (Hips, Spine1-3, LegUp_L, Arm_R...). The hips keep
// their rise and fall, and with :drift their travel across the floor too (a
// lunge that carries the body forward); the idle and move loops, and any take
// marked :loop, are crossfaded over their last fifth so they close on their
// first frame. Beside OUT, OUT.anchors holds each sample's right and left hand
// in the same grounded space (what a held weapon attaches to).
// --skeletal-takes takes the same arguments and writes the bank as bones (RMS1,
// src/renderer/SkeletalBank.h): each sample's skin-cluster transforms instead of
// its vertices, skinned back into this RMA3 bank on load. It needs a model with
// one skinned mesh, and fails unless the bank it loads back is within half a
// millimetre of the vertex bank.
static int bakeTakes(int argc,char**argv,bool skeletal=false){
 ufbx_load_opts options{};options.target_axes=ufbx_axes_right_handed_y_up;options.target_unit_meters=1;options.evaluate_skinning=true;
 auto target=ufbx_load_file(argv[2],&options,nullptr);if(!target)return 2;
 const char* bones[]={"Hips","Spine","Spine1","Spine2","Neck","Head","LeftUpLeg","RightUpLeg","LeftLeg","RightLeg","LeftFoot","RightFoot","LeftToeBase","RightToeBase","LeftShoulder","RightShoulder","LeftArm","RightArm","LeftForeArm","RightForeArm","LeftHand","RightHand"};
 std::vector<std::string> fingers;for(const char* side:{"Left","Right"})for(const char* finger:{"Thumb","Index","Middle","Ring","Pinky"})for(int joint=1;joint<=3;++joint)fingers.push_back(std::string(side)+"Hand"+finger+std::to_string(joint));
 auto inverse=[](ufbx_quat q){return ufbx_quat{-q.x,-q.y,-q.z,q.w};};
 auto rotation=[](ufbx_node*n){return ufbx_matrix_to_transform(&n->node_to_world).rotation;};
 auto difference=[](ufbx_node*a,ufbx_node*b){return ufbx_vec3{b->node_to_world.m03-a->node_to_world.m03,b->node_to_world.m13-a->node_to_world.m13,b->node_to_world.m23-a->node_to_world.m23};};
 auto unit=[](ufbx_vec3 v){double n=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return ufbx_vec3{v.x/n,v.y/n,v.z/n};};
 auto arc=[&](ufbx_vec3 a,ufbx_vec3 b){a=unit(a);b=unit(b);ufbx_quat q{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,1+a.x*b.x+a.y*b.y+a.z*b.z};double length=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);if(length<1e-6){auto axis=unit(std::fabs(a.x)<.8?ufbx_vec3{0,a.z,-a.y}:ufbx_vec3{-a.z,0,a.x});return ufbx_quat{axis.x,axis.y,axis.z,0};}return ufbx_quat{q.x/length,q.y/length,q.z/length,q.w/length};};
 ufbx_evaluate_opts eo{};eo.evaluate_skinning=true;
 std::vector<std::pair<uint32_t,uint32_t>> corners;
 for(auto n:target->nodes)if(auto mesh=n->mesh){std::vector<uint32_t> ids(mesh->max_face_triangles*3);for(auto face:mesh->faces){auto count=ufbx_triangulate_face(ids.data(),ids.size(),mesh,face);for(size_t i=0;i<count*3;++i)corners.push_back({n->typed_id,ids[i]});}}
 std::vector<std::pair<uint32_t,uint32_t>> unique;std::vector<uint16_t> remap;std::map<std::pair<uint32_t,uint32_t>,uint16_t> lookup;
 for(auto [node,index]:corners){auto key=std::make_pair(node,target->nodes[node]->mesh->vertex_indices[index]);auto it=lookup.find(key);
  if(it==lookup.end()){if(unique.size()>=65535)return 3;uint16_t id=uint16_t(unique.size());lookup[key]=id;unique.push_back({node,index});remap.push_back(id);}else remap.push_back(it->second);
 }
 // A Mixamo bone of the target, by its Mixamo name or Claire's.
 std::map<std::string,std::string> claire{{"Spine","Spine1"},{"Spine1","Spine2"},{"Spine2","Spine3"},{"LeftUpLeg","LegUp_L"},{"RightUpLeg","LegUp_R"},{"LeftLeg","LegLow_L"},{"RightLeg","LegLow_R"},{"LeftFoot","Foot_L"},{"RightFoot","Foot_R"},{"LeftToeBase","Toe_L"},{"RightToeBase","Toe_R"},{"LeftShoulder","Shoulder_L"},{"RightShoulder","Shoulder_R"},{"LeftArm","Arm_L"},{"RightArm","Arm_R"},{"LeftForeArm","ForeArm_L"},{"RightForeArm","ForeArm_R"},{"LeftHand","Hand_L"},{"RightHand","Hand_R"}};
 for(const char* side:{"Left","Right"})for(const char* finger:{"Thumb","Index","Middle","Ring","Pinky"})for(int joint=1;joint<=3;++joint)
  claire[std::string(side)+"Hand"+finger+std::to_string(joint)]=std::string(finger)+std::to_string(joint)+(side[0]=='L'?"_L":"_R");
 auto bone=[&](const char* name)->ufbx_node*{if(auto n=ufbx_find_node(target,(std::string("mixamorig:")+name).c_str()))return n;auto alias=claire.find(name);return ufbx_find_node(target,alias==claire.end()?name:alias->second.c_str());};
 std::vector<std::string> logical(target->nodes.count);
 // A take may also be one action of a Quaternius library (FILE@ACTION:FIRST:LAST): its
 // bones are the Unreal mannequin's, and its rest is the library's A_TPose action.
 // :sN samples the window N times instead of once a frame (a long take kept small).
 struct Take{std::string file,action;int first=1,last=1,count=0;bool drift=false,loop=false,about=false;};std::vector<Take> takes;
 for(int i=4;i<argc;++i){std::string spec=argv[i];Take t;t.loop=i<6;
  for(bool more=true;more;){more=false;
   if(spec.ends_with(":loop")){t.loop=true;spec.resize(spec.size()-5);more=true;}
   if(spec.ends_with(":about")){t.about=true;spec.resize(spec.size()-6);more=true;}   // (some takes were shot with their back to us)
   if(spec.ends_with(":drift")){t.drift=true;spec.resize(spec.size()-6);more=true;}
   auto s=spec.rfind(":s");if(s!=std::string::npos&&s+2<spec.size()&&spec.find_first_not_of("0123456789",s+2)==std::string::npos){t.count=std::stoi(spec.substr(s+2));spec.resize(s);more=true;}}
  auto b=spec.rfind(':'),a=b==std::string::npos?b:spec.rfind(':',b-1);if(a==std::string::npos||a<2)return 1; // a drive letter's colon is never the field separator
  t.file=spec.substr(0,a);t.first=std::stoi(spec.substr(a+1,b-a-1));t.last=std::stoi(spec.substr(b+1));if(t.first<1||t.last<=t.first)return 1;
  if(auto at=t.file.rfind('@');at!=std::string::npos){t.action=t.file.substr(at+1);t.file.resize(at);}
  takes.push_back(t);}
 std::vector<uint32_t> samples;for(auto&t:takes)samples.push_back(uint32_t(std::clamp(t.count>0?t.count:t.last-t.first+1,8,240)));
 // The Unreal mannequin's names for Mixamo's bones (Quaternius' libraries use them).
 std::map<std::string,std::string> mannequin{{"Hips","pelvis"},{"Spine","spine_01"},{"Spine1","spine_02"},{"Spine2","spine_03"},{"Neck","neck_01"},{"Head","Head"},
  {"LeftUpLeg","thigh_l"},{"RightUpLeg","thigh_r"},{"LeftLeg","calf_l"},{"RightLeg","calf_r"},{"LeftFoot","foot_l"},{"RightFoot","foot_r"},{"LeftToeBase","ball_l"},{"RightToeBase","ball_r"},
  {"LeftShoulder","clavicle_l"},{"RightShoulder","clavicle_r"},{"LeftArm","upperarm_l"},{"RightArm","upperarm_r"},{"LeftForeArm","lowerarm_l"},{"RightForeArm","lowerarm_r"},{"LeftHand","hand_l"},{"RightHand","hand_r"}};
 for(const char* side:{"Left","Right"})for(const char* finger:{"Thumb","Index","Middle","Ring","Pinky"})for(int joint=1;joint<=3;++joint){std::string lower=finger;lower[0]=char(std::tolower(lower[0]));
  mannequin[std::string(side)+"Hand"+finger+std::to_string(joint)]=lower+"_0"+std::to_string(joint)+(side[0]=='L'?"_l":"_r");}
 std::ofstream anchors(std::string(argv[3])+".anchors",std::ios::binary);
 std::vector<unsigned char> bank;auto put=[&](const void* p,size_t n){const auto* b=static_cast<const unsigned char*>(p);bank.insert(bank.end(),b,b+n);};put("RMA3",4);uint32_t vertices=uint32_t(corners.size()),frames=0,clipCount=uint32_t(takes.size()),count=uint32_t(unique.size());
 for(auto s:samples)frames+=s;
 for(auto value:{vertices,frames,clipCount,count})put(&value,4);put(remap.data(),remap.size()*2);put(samples.data(),samples.size()*4);
 // Skeletal: the one skinned mesh, and each sample's cluster transforms.
 ufbx_node* skinNode=nullptr;
 if(skeletal){for(auto n:target->nodes)if(n->mesh){if(skinNode||n->mesh->skin_deformers.count!=1){std::cerr<<"--skeletal-takes needs one mesh with one skin\n";return 11;}skinNode=n;}if(!skinNode)return 11;}
 const size_t clusterCount=skinNode?skinNode->mesh->skin_deformers[0]->clusters.count:0;
 std::vector<std::vector<std::vector<retro::skeletal::Bone>>> clusterBones(takes.size());std::vector<std::array<float,3>> clusterScale(clusterCount);bool scaleKnown=false;double scaleDrift=0;
 for(size_t c=0;c<takes.size();++c){const auto&take=takes[c];
  auto source=ufbx_load_file(take.file.c_str(),&options,nullptr);if(!source||source->anim_stacks.count==0)return 4;auto clip=source->anim_stacks[0];
  auto action=[&](const std::string& name){for(auto a:source->anim_stacks){std::string label=a->name.data;auto separator=label.rfind('|');if(label.substr(separator==std::string::npos?0:separator+1)==name)return a;}return (ufbx_anim_stack*)nullptr;};
  ufbx_scene* rest=source;
  if(!take.action.empty()){clip=action(take.action);auto tpose=action("A_TPose");if(!clip||!tpose)return 5;rest=ufbx_evaluate_scene(source,tpose->anim,tpose->time_begin,&eo,nullptr);if(!rest)return 4;}
  auto sourceBone=[&](const std::string& name)->ufbx_node*{if(auto n=ufbx_find_node(source,("mixamorig:"+name).c_str()))return n;auto alias=mannequin.find(name);return alias==mannequin.end()?nullptr:ufbx_find_node(source,alias->second.c_str());};
  auto restBone=[&](const std::string& name)->ufbx_node*{auto n=sourceBone(name);return n?rest->nodes[n->typed_id]:nullptr;};
  const double rate=source->settings.frames_per_second>0?source->settings.frames_per_second:30.;
  std::vector<int> mapping(target->nodes.count,-1);
  for(auto name:bones){auto a=bone(name),b=sourceBone(name);if(!a||!b)return 3;mapping[a->typed_id]=int(b->typed_id);logical[a->typed_id]=name;}
  for(auto&name:fingers){auto a=bone(name.c_str()),b=sourceBone(name);if(a&&b){mapping[a->typed_id]=int(b->typed_id);logical[a->typed_id]=name;}}
  auto tr=bone("RightArm"),tl=bone("LeftArm"),sr=restBone("RightArm"),sl=restBone("LeftArm");
  double yaw=std::atan2(sr->node_to_world.m23-sl->node_to_world.m23,sr->node_to_world.m03-sl->node_to_world.m03)-std::atan2(tr->node_to_world.m23-tl->node_to_world.m23,tr->node_to_world.m03-tl->node_to_world.m03);
  ufbx_quat align{0,std::sin(yaw*.5),0,std::cos(yaw*.5)};
  // Wrist and finger bends are carried in each forearm's frame: the rigs' rest arms point differently.
  ufbx_quat toTarget[2];for(int side=0;side<2;++side){const char* f=side?"RightForeArm":"LeftForeArm";const char* h=side?"RightHand":"LeftHand";
   toTarget[side]=ufbx_quat_mul(arc(ufbx_quat_rotate_vec3(align,difference(restBone(f),restBone(h))),difference(bone(f),bone(h))),align);}
  auto sourceHips=sourceBone("Hips");ufbx_vec3 start{};
  double minimumArmAlignment=1;std::vector<std::vector<ufbx_vec3>> clipFrames;
  for(unsigned sample=0;sample<samples[c];++sample){double frame=take.first-1+double(sample)*(take.last-take.first)/(samples[c]-1);
   auto pose=ufbx_evaluate_scene(source,clip->anim,clip->time_begin+frame/rate,&eo,nullptr);if(!pose)return 6;
   if(sample==0)start=pose->nodes[sourceHips->typed_id]->node_to_world.cols[3];
   std::vector<ufbx_quat> world(target->nodes.count);std::vector<bool> ready(target->nodes.count);std::vector<ufbx_transform_override> changes;
   std::function<ufbx_quat(ufbx_node*)> solve=[&](ufbx_node*n)->ufbx_quat{
    if(!n)return {0,0,0,1};if(ready[n->typed_id])return world[n->typed_id];auto parent=solve(n->parent);auto tr=n->local_transform;int mapped=mapping[n->typed_id];
    auto global=ufbx_quat_mul(parent,tr.rotation);
    if(mapped>=0){auto delta=ufbx_quat_mul(rotation(pose->nodes[mapped]),inverse(rotation(rest->nodes[mapped])));delta=ufbx_quat_mul(align,ufbx_quat_mul(delta,inverse(align)));global=ufbx_quat_mul(delta,rotation(n));
     const std::string label=logical[n->typed_id];const char* child=label.ends_with("LeftArm")?"LeftForeArm":label.ends_with("RightArm")?"RightForeArm":label.ends_with("LeftForeArm")?"LeftHand":label.ends_with("RightForeArm")?"RightHand":nullptr;
     if(child){auto end=bone(child);auto desired=ufbx_quat_rotate_vec3(align,difference(pose->nodes[mapped],pose->nodes[mapping[end->typed_id]]));global=ufbx_quat_mul(arc(difference(n,end),desired),rotation(n));}
     if(label.find("Hand")!=std::string::npos){const int up=int(source->nodes[mapped]->parent->typed_id);
      auto bend=ufbx_quat_mul(inverse(ufbx_quat_mul(rotation(pose->nodes[up]),inverse(rotation(rest->nodes[up])))),ufbx_quat_mul(rotation(pose->nodes[mapped]),inverse(rotation(rest->nodes[mapped]))));
      const auto q=toTarget[label.starts_with("Right")];bend=ufbx_quat_mul(q,ufbx_quat_mul(bend,inverse(q)));
      global=ufbx_quat_mul(ufbx_quat_mul(parent,inverse(rotation(n->parent))),ufbx_quat_mul(bend,rotation(n)));}
     tr.rotation=ufbx_quat_mul(inverse(parent),global);
     if(label=="Hips"){double scale=n->node_to_world.m13/rest->nodes[mapped]->node_to_world.m13;auto at=pose->nodes[mapped]->node_to_world.cols[3];
      ufbx_vec3 move{take.drift?(at.x-start.x)*scale:0.,(at.y-rest->nodes[mapped]->node_to_world.m13)*scale,take.drift?(at.z-start.z)*scale:0.};move=ufbx_quat_rotate_vec3(align,move);
      auto inv=ufbx_matrix_invert(&n->parent->node_to_world);auto delta=ufbx_transform_direction(&inv,move);tr.translation.x+=delta.x;tr.translation.y+=delta.y;tr.translation.z+=delta.z;}
     changes.push_back({n->typed_id,tr});
    }
    ready[n->typed_id]=true;return world[n->typed_id]=global;
   };
   for(auto n:target->nodes)solve(n);
   ufbx_anim_opts ao{};ao.ignore_connections=true;ao.transform_overrides={changes.data(),changes.size()};auto anim=ufbx_create_anim(target,&ao,nullptr);
   auto skinned=ufbx_evaluate_scene(target,anim,0,&eo,nullptr);if(!skinned)return 7;
   for(const char* side:{"Left","Right"})for(const char* part:{"Arm","ForeArm"}){
    auto joint=bone((std::string(side)+part).c_str()),end=bone((std::string(side)+(std::string(part)=="Arm"?"ForeArm":"Hand")).c_str());
    auto actual=unit(difference(skinned->nodes[joint->typed_id],skinned->nodes[end->typed_id]));auto desired=unit(ufbx_quat_rotate_vec3(align,difference(pose->nodes[mapping[joint->typed_id]],pose->nodes[mapping[end->typed_id]])));
    minimumArmAlignment=std::min(minimumArmAlignment,actual.x*desired.x+actual.y*desired.y+actual.z*desired.z);
   }
   // Grounded: each frame's lowest point stands on the floor.
   std::vector<ufbx_vec3> positions;double floor=1e9;
   for(auto [node,index]:unique){auto n=skinned->nodes[node];auto p=ufbx_get_vertex_vec3(&n->mesh->skinned_position,index);if(n->mesh->skinned_is_local)p=ufbx_transform_position(&n->geometry_to_world,p);positions.push_back(p);floor=std::min(floor,double(p.y));}
   for(auto&p:positions){p.y-=floor;if(take.about){p.x=-p.x;p.z=-p.z;}}
   for(const char* hand:{"RightHand","LeftHand"}){auto n=skinned->nodes[bone(hand)->typed_id];const float s=take.about?-1.f:1.f;float xyz[]={s*float(n->node_to_world.m03),float(n->node_to_world.m13-floor),s*float(n->node_to_world.m23)};anchors.write(reinterpret_cast<char*>(xyz),sizeof(xyz));}
   clipFrames.push_back(std::move(positions));
   if(skeletal){const auto* skin=skinned->nodes[skinNode->typed_id]->mesh->skin_deformers[0];std::vector<retro::skeletal::Bone> sample(clusterCount);
    for(size_t k=0;k<clusterCount;++k){const auto x=skin->clusters[k]->geometry_to_world_transform;auto& b=sample[k];
     b.t[0]=x.translation.x;b.t[1]=x.translation.y;b.t[2]=x.translation.z;b.q[0]=x.rotation.x;b.q[1]=x.rotation.y;b.q[2]=x.rotation.z;b.q[3]=x.rotation.w;
     if(take.about){b.t[0]=-b.t[0];b.t[2]=-b.t[2];const auto q0=b.q[0],q1=b.q[1],q2=b.q[2],q3=b.q[3];b.q[0]=q2;b.q[1]=q3;b.q[2]=-q0;b.q[3]=-q1;}
     const float sc[3]={float(x.scale.x),float(x.scale.y),float(x.scale.z)};
     if(!scaleKnown)for(int a=0;a<3;++a)clusterScale[k][size_t(a)]=sc[a];
     for(int a=0;a<3;++a)scaleDrift=std::max(scaleDrift,double(std::fabs(sc[a]-clusterScale[k][size_t(a)])));}
    scaleKnown=true;clusterBones[c].push_back(std::move(sample));}
   ufbx_free_scene(skinned);ufbx_free_anim(anim);ufbx_free_scene(pose);
  }
  if(take.loop){const auto first=clipFrames.front(),last=clipFrames.back();const double n=double(clipFrames.size()-1);
   for(size_t f=0;f<clipFrames.size();++f){const double w=std::clamp((double(f)-n*.8)/(n*.2),0.,1.);
    for(size_t i=0;i<first.size();++i){auto& p=clipFrames[f][i];p.x+=w*(first[i].x-last[i].x);p.y+=w*(first[i].y-last[i].y);p.z+=w*(first[i].z-last[i].z);}}}
  for(const auto&frame:clipFrames)for(const auto&p:frame)for(double v:{p.x,p.y,p.z}){if(std::fabs(v)>32.7)return 8;int16_t q=int16_t(std::lround(v*1000));put(&q,2);}
  std::cout<<take.file<<" "<<take.first<<"-"<<take.last<<": "<<samples[c]<<" skeletal samples, minimum arm direction dot "<<minimumArmAlignment<<'\n';if(minimumArmAlignment<.985)return 10;
  if(rest!=source)ufbx_free_scene(rest);ufbx_free_scene(source);
 }
 std::cout<<vertices/3<<" triangles; "<<count<<" skinned vertices; "<<clipCount<<" clips\n";
 if(skeletal){
  // A bone's scale must hold still: it is kept once per cluster.
  if(scaleDrift>1e-4){std::cerr<<"a cluster's scale changes by "<<scaleDrift<<"\n";return 12;}
  std::vector<unsigned char> rms;auto add=[&](const void* p,size_t n){const auto* b=static_cast<const unsigned char*>(p);rms.insert(rms.end(),b,b+n);};
  const uint32_t clusters=uint32_t(clusterCount);add("RMS1",4);for(uint32_t v:{vertices,frames,clipCount,count,clusters})add(&v,4);add(remap.data(),remap.size()*2);
  for(auto [node,index]:unique){const uint32_t n=node;add(&n,4);}for(auto [node,index]:unique){const uint32_t v=target->nodes[node]->mesh->vertex_indices[index];add(&v,4);}
  add(samples.data(),samples.size()*4);for(const auto& t:takes){const uint8_t loop=t.loop;add(&loop,1);}
  for(const auto& s:clusterScale)add(s.data(),12);
  // Each cluster's pivot: its bone's origin in mesh space, which moves only as the bone does.
  std::vector<std::array<float,3>> pivot(clusterCount);
  for(size_t k=0;k<clusterCount;++k){const auto* cluster=skinNode->mesh->skin_deformers[0]->clusters[k];const ufbx_matrix back=ufbx_matrix_invert(&cluster->geometry_to_bone);
   const ufbx_vec3 p=ufbx_transform_position(&back,{0,0,0});pivot[k]={float(p.x),float(p.y),float(p.z)};add(pivot[k].data(),12);}
  std::vector<int32_t> firstAt;std::vector<int16_t> stream;
  for(size_t c=0;c<takes.size();++c){const auto& clip=clusterBones[c];
   for(size_t k=0;k<clusterCount;++k){
    // Where the pivot lands each sample (the decoder takes the rotation back off).
    std::vector<std::array<double,3>> at(clip.size());
    for(size_t s=0;s<clip.size();++s){const double zero[3]={0,0,0};const ufbx_matrix m=retro::skeletal::matrix(zero,clip[s][k].q,clusterScale[k].data(),pivot[k].data());
     const ufbx_vec3 turned=ufbx_vec3{-m.cols[3].x,-m.cols[3].y,-m.cols[3].z};for(int a=0;a<3;++a)at[s][size_t(a)]=clip[s][k].t[a]+(&turned.x)[a];}
    // Quaternions kept on one side, so each sample's change is small.
    std::vector<std::array<double,4>> q(clip.size());for(size_t s=0;s<clip.size();++s){for(int a=0;a<4;++a)q[s][size_t(a)]=clip[s][k].q[a];
     if(s){double d=0;for(int a=0;a<4;++a)d+=q[s][size_t(a)]*q[s-1][size_t(a)];if(d<0)for(auto& v:q[s])v=-v;}}
    for(int a=0;a<4;++a){int last=0;for(size_t s=0;s<clip.size();++s){const int v=int(std::lround(std::clamp(q[s][size_t(a)],-1.,1.)*retro::skeletal::kQuat));stream.push_back(int16_t(v-last));last=v;}}
    for(int a=0;a<3;++a){int32_t last=0;for(size_t s=0;s<clip.size();++s){const int32_t v=int32_t(std::llround(at[s][size_t(a)]*retro::skeletal::kMetre));
     if(!s)firstAt.push_back(v);else{if(std::abs(v-last)>32767){std::cerr<<"a bone moves more than 3.2 m in a sample\n";return 15;}stream.push_back(int16_t(v-last));}last=v;}}}}
  add(firstAt.data(),firstAt.size()*4);const uint32_t changes=uint32_t(stream.size());add(&changes,4);
  std::vector<uint16_t> zig(stream.size());for(size_t i=0;i<stream.size();++i){const int v=stream[i];zig[i]=uint16_t((unsigned(v)<<1)^unsigned(v>>31));}
  for(auto z:zig){const uint8_t b=uint8_t(z);add(&b,1);}for(auto z:zig){const uint8_t b=uint8_t(z>>8);add(&b,1);}
  // Loaded back, it must be the vertex bank to within half a millimetre.
  std::string error;const auto back=retro::skeletal::expand(target,rms,error);
  if(back.size()!=bank.size()){std::cerr<<"skeletal bank does not load back: "<<error<<"\n";return 13;}
  const size_t payload=20+size_t(vertices)*2+size_t(clipCount)*4;int worst=0;
  if(std::memcmp(back.data(),bank.data(),payload)){std::cerr<<"skeletal bank header differs\n";return 13;}
  for(size_t i=payload;i+1<bank.size();i+=2){int16_t a,b;std::memcpy(&a,bank.data()+i,2);std::memcpy(&b,back.data()+i,2);worst=std::max(worst,std::abs(int(a)-int(b)));}
  std::cout<<"skeletal bank: "<<rms.size()<<" bytes for a "<<bank.size()<<"-byte vertex bank; worst vertex "<<worst<<" mm off\n";
  if(worst>1){ufbx_free_scene(target);return 14;}
  bank=std::move(rms);}
 std::ofstream out(argv[3],std::ios::binary);out.write(reinterpret_cast<const char*>(bank.data()),std::streamsize(bank.size()));
 ufbx_free_scene(target);return out?0:9;
}
// Offline skeletal retargeting. Bake skinned vertices in importer triangle order;
// the runtime interpolates samples without evaluating an FBX scene per monster.
int main(int argc,char**argv){
 if(argc>=9&&std::string(argv[1])=="--takes")return bakeTakes(argc,argv);
 if(argc>=9&&std::string(argv[1])=="--skeletal-takes")return bakeTakes(argc,argv,true);
 if(argc==2){ufbx_load_opts o{};auto s=ufbx_load_file(argv[1],&o,nullptr);if(!s)return 2;for(auto a:s->anim_stacks)std::cout<<a->name.data<<' '<<(a->time_end-a->time_begin)*(s->settings.frames_per_second>0?s->settings.frames_per_second:30.)<<" frames\n";for(auto n:s->nodes)if(n->bone)std::cout<<"BONE "<<n->name.data<<'\n';ufbx_free_scene(s);return 0;}
 if(argc!=4&&argc!=5)return 1;
 ufbx_load_opts options{};options.target_axes=ufbx_axes_right_handed_y_up;options.target_unit_meters=1;options.evaluate_skinning=true;
 auto target=ufbx_load_file(argv[1],&options,nullptr),source=ufbx_load_file(argv[2],&options,nullptr);if(!target||!source)return 2;
 const char* pairs[][2]={{"Hips","pelvis"},{"Spine","spine_01"},{"Spine1","spine_02"},{"Spine2","spine_03"},{"Neck","neck_01"},{"Head","Head"},{"LeftUpLeg","thigh_l"},{"RightUpLeg","thigh_r"},{"LeftLeg","calf_l"},{"RightLeg","calf_r"},{"LeftFoot","foot_l"},{"RightFoot","foot_r"},{"LeftToeBase","ball_l"},{"RightToeBase","ball_r"},{"LeftShoulder","clavicle_l"},{"RightShoulder","clavicle_r"},{"LeftArm","upperarm_l"},{"RightArm","upperarm_r"},{"LeftForeArm","lowerarm_l"},{"RightForeArm","lowerarm_r"},{"LeftHand","hand_l"},{"RightHand","hand_r"}};
 std::vector<int> mapping(target->nodes.count,-1);
 for(auto&p:pairs){auto a=ufbx_find_node(target,(std::string("mixamorig:")+p[0]).c_str()),b=ufbx_find_node(source,p[1]);if(!a||!b)return 3;mapping[a->typed_id]=int(b->typed_id);}
 auto inverse=[](ufbx_quat q){return ufbx_quat{-q.x,-q.y,-q.z,q.w};};
 auto rotation=[](ufbx_node*n){return ufbx_matrix_to_transform(&n->node_to_world).rotation;};
 auto difference=[](ufbx_node*a,ufbx_node*b){return ufbx_vec3{b->node_to_world.m03-a->node_to_world.m03,b->node_to_world.m13-a->node_to_world.m13,b->node_to_world.m23-a->node_to_world.m23};};
 auto unit=[](ufbx_vec3 v){double n=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return ufbx_vec3{v.x/n,v.y/n,v.z/n};};
 auto arc=[&](ufbx_vec3 a,ufbx_vec3 b){a=unit(a);b=unit(b);ufbx_quat q{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,1+a.x*b.x+a.y*b.y+a.z*b.z};double length=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);if(length<1e-6){auto axis=unit(std::fabs(a.x)<.8?ufbx_vec3{0,a.z,-a.y}:ufbx_vec3{-a.z,0,a.x});return ufbx_quat{axis.x,axis.y,axis.z,0};}return ufbx_quat{q.x/length,q.y/length,q.z/length,q.w/length};};
 auto stack=[&](const char* name){for(auto a:source->anim_stacks){std::string label=a->name.data;auto separator=label.rfind('|');if(label.substr(separator==std::string::npos?0:separator+1)==name)return a;}return (ufbx_anim_stack*)nullptr;};
 ufbx_evaluate_opts eo{};eo.evaluate_skinning=true;
 auto rest=ufbx_evaluate_scene(source,stack("A_TPose")->anim,0,&eo,nullptr);if(!rest)return 4;
 auto tr=ufbx_find_node(target,"mixamorig:RightArm"),tl=ufbx_find_node(target,"mixamorig:LeftArm"),sr=ufbx_find_node(rest,"upperarm_r"),sl=ufbx_find_node(rest,"upperarm_l");
 double yaw=std::atan2(sr->node_to_world.m23-sl->node_to_world.m23,sr->node_to_world.m03-sl->node_to_world.m03)-std::atan2(tr->node_to_world.m23-tl->node_to_world.m23,tr->node_to_world.m03-tl->node_to_world.m03);
 ufbx_quat align{0,std::sin(yaw*.5),0,std::cos(yaw*.5)};
 std::vector<std::pair<uint32_t,uint32_t>> corners;
 for(auto n:target->nodes)if(auto mesh=n->mesh){std::vector<uint32_t> ids(mesh->max_face_triangles*3);for(auto face:mesh->faces){auto count=ufbx_triangulate_face(ids.data(),ids.size(),mesh,face);for(size_t i=0;i<count*3;++i)corners.push_back({n->typed_id,ids[i]});}}
 std::vector<std::string> clips{"Idle_Loop","Walk_Loop","Punch_Cross","Hit_Chest","Death01"};
 if(argc==5)clips.push_back("Crouch_Idle_Loop");
 std::vector<std::pair<uint32_t,uint32_t>> unique;std::vector<uint16_t> remap;std::map<std::pair<uint32_t,uint32_t>,uint16_t> lookup;
 for(auto [node,index]:corners){auto key=std::make_pair(node,target->nodes[node]->mesh->vertex_indices[index]);auto it=lookup.find(key);
  if(it==lookup.end()){uint16_t id=uint16_t(unique.size());lookup[key]=id;unique.push_back({node,index});remap.push_back(id);}else remap.push_back(it->second);
 }
 std::ofstream out(argv[3],std::ios::binary);out.write("RMA2",4);uint32_t vertices=uint32_t(corners.size()),frames=16,clipsCount=uint32_t(clips.size());
 for(auto value:{vertices,frames,clipsCount})out.write(reinterpret_cast<char*>(&value),4);
 uint32_t count=uint32_t(unique.size());out.write(reinterpret_cast<char*>(&count),4);out.write(reinterpret_cast<char*>(remap.data()),remap.size()*2);
 std::ofstream anchors;if(argc==5)anchors.open(std::string(argv[3])+".anchors",std::ios::binary);
 for(auto& name:clips){auto clip=stack(name.c_str());if(!clip)return 5;double minimumArmAlignment=1;
  for(unsigned sample=0;sample<frames;++sample){double phase=double(sample)/(frames-1);auto pose=ufbx_evaluate_scene(source,clip->anim,clip->time_begin+phase*(clip->time_end-clip->time_begin),&eo,nullptr);if(!pose)return 6;
   std::vector<ufbx_quat> world(target->nodes.count);std::vector<bool> ready(target->nodes.count);std::vector<ufbx_transform_override> changes;
   std::function<ufbx_quat(ufbx_node*)> solve=[&](ufbx_node*n)->ufbx_quat{
    if(!n)return {0,0,0,1};if(ready[n->typed_id])return world[n->typed_id];auto parent=solve(n->parent);auto tr=n->local_transform;int mapped=mapping[n->typed_id];
    auto global=ufbx_quat_mul(parent,tr.rotation);
    if(mapped>=0){auto delta=ufbx_quat_mul(rotation(pose->nodes[mapped]),inverse(rotation(rest->nodes[mapped])));delta=ufbx_quat_mul(align,ufbx_quat_mul(delta,inverse(align)));global=ufbx_quat_mul(delta,rotation(n));
     // Bone rolls differ between these rigs. Match the actual shoulder/elbow/
     // wrist directions rather than assuming their rotational bases agree.
     std::string label=n->name.data;const char* child=label.ends_with("LeftArm")?"LeftForeArm":label.ends_with("RightArm")?"RightForeArm":label.ends_with("LeftForeArm")?"LeftHand":label.ends_with("RightForeArm")?"RightHand":nullptr;
     if(child){auto end=ufbx_find_node(target,(std::string("mixamorig:")+child).c_str());auto desired=ufbx_quat_rotate_vec3(align,difference(pose->nodes[mapped],pose->nodes[mapping[end->typed_id]]));global=ufbx_quat_mul(arc(difference(n,end),desired),rotation(n));}
     if(label.ends_with("LeftHand")||label.ends_with("RightHand"))global=ufbx_quat_mul(parent,ufbx_quat_mul(inverse(rotation(n->parent)),rotation(n)));
     tr.rotation=ufbx_quat_mul(inverse(parent),global);
     if(std::string(n->name.data)=="mixamorig:Hips"){double scale=n->node_to_world.m13/rest->nodes[mapped]->node_to_world.m13;auto inv=ufbx_matrix_invert(&n->parent->node_to_world);auto delta=ufbx_transform_direction(&inv,{0,(pose->nodes[mapped]->node_to_world.m13-rest->nodes[mapped]->node_to_world.m13)*scale,0});tr.translation.x+=delta.x;tr.translation.y+=delta.y;tr.translation.z+=delta.z;}
     changes.push_back({n->typed_id,tr});
    }
    ready[n->typed_id]=true;return world[n->typed_id]=global;
   };
   for(auto n:target->nodes)solve(n);
   ufbx_anim_opts ao{};ao.ignore_connections=true;ao.transform_overrides={changes.data(),changes.size()};auto anim=ufbx_create_anim(target,&ao,nullptr);
   auto skinned=ufbx_evaluate_scene(target,anim,0,&eo,nullptr);if(!skinned)return 7;
   for(const char* side:{"Left","Right"})for(const char* part:{"Arm","ForeArm"}){
    auto joint=ufbx_find_node(target,(std::string("mixamorig:")+side+part).c_str()),end=ufbx_find_node(target,(std::string("mixamorig:")+side+(std::string(part)=="Arm"?"ForeArm":"Hand")).c_str());
    auto actual=unit(difference(skinned->nodes[joint->typed_id],skinned->nodes[end->typed_id]));auto desired=unit(ufbx_quat_rotate_vec3(align,difference(pose->nodes[mapping[joint->typed_id]],pose->nodes[mapping[end->typed_id]])));
    minimumArmAlignment=std::min(minimumArmAlignment,actual.x*desired.x+actual.y*desired.y+actual.z*desired.z);
   }
   std::vector<ufbx_vec3> positions;double floor=1e9;
   for(auto [node,index]:unique){auto n=skinned->nodes[node];auto p=ufbx_get_vertex_vec3(&n->mesh->skinned_position,index);if(n->mesh->skinned_is_local)p=ufbx_transform_position(&n->geometry_to_world,p);positions.push_back(p);floor=std::min(floor,double(p.y));}
   // These are grounded clips: correct proportion-related floor penetration.
   if(anchors)for(const char* joint:{"mixamorig:RightHand","mixamorig:RightForeArm"}){auto n=ufbx_find_node(skinned,joint);float xyz[]={float(n->node_to_world.m03),float(n->node_to_world.m13-floor),float(n->node_to_world.m23)};anchors.write(reinterpret_cast<char*>(xyz),sizeof(xyz));}
   for(auto p:positions){p.y-=floor;
    for(double value:{p.x,p.y,p.z}){if(std::fabs(value)>32)return 8;int16_t q=int16_t(std::round(value*1000));out.write(reinterpret_cast<char*>(&q),2);}
   }
   if(std::string(name)=="Punch_Cross"){auto hand=ufbx_find_node(skinned,"mixamorig:RightHand"),hips=ufbx_find_node(skinned,"mixamorig:Hips");std::cout<<"swing phase "<<phase<<" hand reach "<<hand->node_to_world.m23-hips->node_to_world.m23<<'\n';}
   ufbx_free_scene(skinned);ufbx_free_anim(anim);ufbx_free_scene(pose);
  }
  std::cout<<name<<": "<<frames<<" skeletal samples, "<<vertices<<" corners, minimum arm direction dot "<<minimumArmAlignment<<'\n';if(minimumArmAlignment<.985)return 10;
 }
 ufbx_free_scene(rest);ufbx_free_scene(source);ufbx_free_scene(target);return out?0:9;
}
