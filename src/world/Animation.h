#pragma once
// Authored animations: a named clip of keys over a rig, and the places in a map where one is played. Both are
// ordinary map records (ANIM, ANIM_KEY, ANIM_SPAWN; GUIDE.html), written by the Builder's Animator and by hand.
// The sampling here is the one the game plays and the Builder previews.
#include "../core/Math.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace retro {
struct EntityTraits;
// What a key moves. Values a..f by channel; every channel works with every rig that can show it.
//   root   right, forward, up (metres from the spawn), turn, nose up, roll (degrees)
//   head   turn, up, cock (degrees)                                   skinbot
//   armL armR legL legR   the blade tip: right, forward, up (metres from where it stands)   skinbot
//   clip   clip number, phase 0..1                                    creatures and people
//   sound  sound number, gain: played once as the clock passes the key
//   state  value, then the state's name: set as the clock passes (doors, lamps, scripts, other spawns)
//   shake  strength: the player's view is jolted as the clock passes
//   view   pull 0..1: how hard the player's view is drawn to the body (never in VR)
//   size   width, height, depth factors                               models
//   chest waist shoulderL shoulderR elbowL elbowR hipL hipR kneeL kneeR footL footR   (and head)
//          turn, lift, lean (degrees), on top of whatever the clip has it doing. Lift is the way the joint goes when it is
//          used: an arm or a leg forward and up, an elbow or a knee shut. Lean is outward for a limb, to its right for a
//          body.                                                       people, and creatures built like them
enum class AnimChannel {Root,Head,ArmL,ArmR,LegL,LegR,Clip,Sound,State,Shake,View,Size,Chest,Waist,ShoulderL,ShoulderR,ElbowL,ElbowR,HipL,HipR,KneeL,KneeR,FootL,FootR,Count};
inline constexpr int AnimJoints=int(AnimChannel::Count)-int(AnimChannel::Chest);
inline constexpr const char* AnimChannelNames[int(AnimChannel::Count)]={"root","head","armL","armR","legL","legR","clip","sound","state","shake","view","size","chest","waist","shoulderL","shoulderR","elbowL","elbowR","hipL","hipR","kneeL","kneeR","footL","footR"};
inline int animChannel(std::string_view word){for(int i=0;i<int(AnimChannel::Count);++i)if(word==AnimChannelNames[i])return i;return -1;}

struct AnimKey {float time=0;AnimChannel channel=AnimChannel::Root;bool ease=false;std::array<float,6> v{};std::string text;};

// What plays it: the skinbot posed limb by limb, any creature, any person, any model of the library, or nothing
// seen at all (a timeline of sounds, states and jolts). Written skinbot, creature:K, person:V, model:N, none.
enum class AnimRig {Skinbot,Creature,Person,Model,None};
struct AnimClip {std::string name;AnimRig rig=AnimRig::Skinbot;int index=0;float seconds=2;bool loop=false;std::vector<AnimKey> keys;};
inline std::string animRigText(const AnimClip& c){
 switch(c.rig){case AnimRig::Creature:return "creature:"+std::to_string(c.index);case AnimRig::Person:return "person:"+std::to_string(c.index);
  case AnimRig::Model:return "model:"+std::to_string(c.index);case AnimRig::None:return "none";default:return "skinbot";}
}
inline bool readAnimRig(std::string_view text,AnimClip& c){
 if(text=="skinbot"){c.rig=AnimRig::Skinbot;return true;}
 if(text=="none"){c.rig=AnimRig::None;return true;}
 const auto colon=text.find(':');if(colon==std::string_view::npos||colon+1>=text.size()||text.size()-colon>8)return false;
 int n=0;for(char ch:text.substr(colon+1)){if(ch<'0'||ch>'9')return false;n=n*10+(ch-'0');}
 const auto kind=text.substr(0,colon);
 if(kind=="creature")c.rig=AnimRig::Creature;else if(kind=="person")c.rig=AnimRig::Person;else if(kind=="model")c.rig=AnimRig::Model;else return false;
 c.index=n;return true;
}

// Where and when a clip plays. It starts when every condition given holds: the state at its value, the player
// within `radius`. `delay` seconds later the body appears and plays; `life` seconds after that it is gone (0: when
// the clip ends; a looping clip with no life stays). `once`: never again in that save.
struct AnimSpawn {
 std::string name,clip;Vec2 pos{};float z=0,yaw=0;      // yaw in radians, 0 east, a quarter turn south
 std::string state;int value=1;float radius=0,delay=0,life=0,scale=1;bool once=true,face=false;
 std::shared_ptr<const EntityTraits> look;   // tint= and eyeshine=, as a CREATURE has them: the thing under the door is the thing in the vent
 std::string by;    // by=NAME: that creature (its name= or display=) plays it itself, once it is here and on its feet. Its own body, its own missing arm.
 bool held=false;   // while=1: it stops the moment its state stops holding, and starts again when it does. Anything with a switch.
};

// A creature's move: when `who` reaches `moment`, the clip plays where it stands, in its place. who: skinbot,
// kind:K (every creature of that kind) or a creature's name=. The first move whose state holds is the one, so a
// director picks between them by setting states. A skinbot clip for the skinbot; any rig for a creature.
inline constexpr const char* AnimMoments[]={"wake","notice","windup","strike","hold","hurt","death"};
inline int animMoment(std::string_view word){for(int i=0;i<7;++i)if(word==AnimMoments[i])return i;return -1;}
struct CreatureMove {std::string who;int moment=0;std::string clip,state;int value=1;};

struct AnimPose {
 std::array<float,3> offset{};float yaw=0,pitch=0,roll=0;       // offset right, forward, up; angles in radians
 std::array<float,3> head{};
 std::array<std::array<float,3>,4> limb{};
 int clip=0;float phase=0;
 float view=0;std::array<float,3> size{1,1,1};
 std::array<std::array<float,3>,size_t(AnimJoints)> joint{};bool jointed=false;   // people's joints, radians; jointed: some key moves one
};

// One channel at time t: straight (or eased) between its keys, held before the first and after the last.
inline bool sampleAnimChannel(const AnimClip& c,AnimChannel channel,float t,std::array<float,6>& out){
 const AnimKey* before=nullptr;const AnimKey* after=nullptr;
 for(const auto& k:c.keys){if(k.channel!=channel)continue;
  if(k.time<=t){if(!before||k.time>=before->time)before=&k;}else if(!after||k.time<after->time)after=&k;}
 if(!before&&!after)return false;
 if(!before){out=after->v;return true;}
 if(!after){out=before->v;return true;}
 float u=(t-before->time)/std::max(.0001f,after->time-before->time);
 if(before->ease)u=u*u*(3-2*u);
 for(size_t i=0;i<6;++i)out[i]=before->v[i]+(after->v[i]-before->v[i])*u;
 return true;
}

inline AnimPose sampleAnim(const AnimClip& c,float time){
 const float length=std::max(.01f,c.seconds),t=c.loop?std::fmod(std::max(0.f,time),length):std::clamp(time,0.f,length);
 constexpr float Rad=3.14159265f/180.f;
 AnimPose p;std::array<float,6> v{};
 if(sampleAnimChannel(c,AnimChannel::Root,t,v)){p.offset={v[0],v[1],v[2]};p.yaw=v[3]*Rad;p.pitch=v[4]*Rad;p.roll=v[5]*Rad;}
 if(sampleAnimChannel(c,AnimChannel::Head,t,v))p.head={v[0]*Rad,v[1]*Rad,v[2]*Rad};
 for(int i=0;i<4;++i)if(sampleAnimChannel(c,AnimChannel(int(AnimChannel::ArmL)+i),t,v))p.limb[size_t(i)]={v[0],v[1],v[2]};
 for(int i=0;i<AnimJoints;++i)if(sampleAnimChannel(c,AnimChannel(int(AnimChannel::Chest)+i),t,v)){p.joint[size_t(i)]={v[0]*Rad,v[1]*Rad,v[2]*Rad};p.jointed=true;}
 if(c.rig==AnimRig::Person||c.rig==AnimRig::Creature)p.jointed|=p.head[0]!=0||p.head[1]!=0||p.head[2]!=0;
 if(sampleAnimChannel(c,AnimChannel::View,t,v))p.view=std::clamp(v[0],0.f,1.f);
 if(sampleAnimChannel(c,AnimChannel::Size,t,v))p.size={std::max(.01f,v[0]),std::max(.01f,v[1]),std::max(.01f,v[2])};
 // A clip does not blend: the last key passed names it, and its phase runs toward the next key of the same clip.
 const AnimKey* before=nullptr;const AnimKey* after=nullptr;
 for(const auto& k:c.keys){if(k.channel!=AnimChannel::Clip)continue;
  if(k.time<=t){if(!before||k.time>=before->time)before=&k;}else if(!after||k.time<after->time)after=&k;}
 if(const AnimKey* k=before?before:after){p.clip=std::clamp(int(k->v[0]+.5f),0,15);p.phase=k->v[1];
  if(before&&after&&int(after->v[0]+.5f)==p.clip)p.phase=before->v[1]+(after->v[1]-before->v[1])*(t-before->time)/std::max(.0001f,after->time-before->time);
  else if(before&&p.clip==1)p.phase=std::fmod(before->v[1]+(t-before->time),1.f);}
 return p;
}
inline const AnimClip* findAnim(const std::vector<AnimClip>& clips,std::string_view name){for(const auto& c:clips)if(c.name==name)return &c;return nullptr;}
}
