// Getting up again (GetUp.h). A man who lost his balance is winded, not unconscious: he lies there a few seconds, works out
// where his arms are, and gets up angry. Choke him or put him in a locker and he stays down, same as ever.
#include "Game.h"
#include "GetUp.h"
#include <algorithm>
#include <cmath>
namespace retro {
namespace {
constexpr float Pace=1.15f;                                  // the takes are of a man with nobody shooting at him
constexpr std::array<int,9> Before{6,9,6,6,7,6,10,6,6};          // clips each body had before these two were put on the end (BakeCleanupDirect.py --append-getup)
float eased(float a,float b,float t){t=std::clamp((t-a)/(b-a),0.f,1.f);return t*t*(3-2*t);}
}
namespace getup {
int clip(ActorVisual visual,bool faceDown){const int role=cleanupActorBody(visual);if(role<0||role>=int(Before.size()))return -1;
 const int c=Before[size_t(role)]+(faceDown?1:0);return cleanupAnimationDuration(visual,Before[size_t(role)]+1)>0?c:-1;}
bool rising(ActorVisual visual,int c){const int back=clip(visual,false);return back>=0&&(c==back||c==back+1);}
float seconds(ActorVisual visual,bool faceDown){return cleanupAnimationDuration(visual,clip(visual,faceDown))/Pace;}
}
// How long he lies there: the map's word for it, or a few seconds, longer the harder he went down. No two alike.
void Game::windNpc(size_t actor,float speed){
 if(actor>=m_friendlyActors.size())return;++m_downs[actor];m_lying.erase(actor);const auto& track=m_friendlyActors[actor].track();const float told=track.ai.riseSeconds;
 if(getup::clip(track.visual,false)<0||told==0){setState(friendlyKey(actor,"winded_ms"),0);return;}
 const unsigned roll=unsigned(actor)*2654435761u^unsigned(std::lround(m_elapsed*60))*2246822519u;
 const float s=told>0?told:3.2f+.8f*std::min(speed,3.f)+2.f*float((roll>>16)&255)/255.f;setState(friendlyKey(actor,"winded_ms"),std::max(1,int(std::lround(s*1000))));
}
bool Game::npcRising(size_t actor)const{return actor<m_friendlyActors.size()&&state(friendlyKey(actor,"rise_ms"))>0;}
// Up he comes: from where his body really is, whichever way up it is. False: no room to stand yet.
bool Game::beginRise(size_t actor,ActorPose& pose){
 const auto& npc=m_friendlyActors[actor];const auto& track=npc.track();const float scale=track.scale/1.6f;
 // Flat on his back along the end of the fall, for a man nobody has a body for (a map no renderer looks at).
 const Vec2 facing{std::sin(pose.yaw),std::cos(pose.yaw)};Vec2 hips=pose.position,head=facing*-1.f;bool down=false;
 if(const auto it=m_lying.find(actor);it!=m_lying.end()&&it->second.level==npc.level&&length(npc.pose.position-Vec2{it->second.hips.x,it->second.hips.y})<3.f){
  hips={it->second.hips.x,it->second.hips.y};const Vec2 up{it->second.chest.x-hips.x,it->second.chest.y-hips.y};if(length(up)>.05f)head=normalized(up);down=it->second.faceDown;}
 const Vec2 ahead=down?head:head*-1.f,right{ahead.y,-ahead.x};const int clip=getup::clip(track.visual,down);const Point3 from=cleanupPelvis(track.visual,clip,0);
 const Vec2 root=hips-right*(from.x*scale)-ahead*(from.z*scale);
 // Where he ends up standing: there, or as near as there is room.
 const World& w=friendlyWorld(npc.level);const float z=pose.z;Vec2 goal=root;float feet=z;bool room=false;
 for(int ring=0;ring<6&&!room;++ring)for(int k=0;k<(ring?12:1)&&!room;++k){const float a=float(k)*kPi/6;const Vec2 at=root+Vec2{std::cos(a),std::sin(a)}*(.18f*float(ring));
  if(at.x<.4f||at.y<.4f||at.x>23.6f||at.y>23.6f)continue;const float floor=w.supportBelow(at.x,at.y,z+.3f);if(std::fabs(floor-z)>.3f)continue;
  bool clear=w.rayClear(hips,z+.35f,at,z+.35f);for(int side=0;side<8&&clear;++side){const float b=float(side)*kPi/4;clear=w.fits(at.x+std::cos(b)*.24f,at.y+std::sin(b)*.24f,floor+.32f,track.scale-.35f,true);}
  if(clear){goal=at;feet=floor;room=true;}}
 if(!room)return false;
 auto put=[&](const char* field,int v){setState(friendlyKey(actor,field),v);};auto mm=[](float v){return int(std::lround(v*1000));};
 for(const char* field:{"restraint","restraint_ms","restraint_fraction","restraint_by","winded_ms"})put(field,0);
 put("rise_ms",1);put("rise_down",down);put("rise_x",mm(root.x));put("rise_y",mm(root.y));put("rise_tx",mm(goal.x));put("rise_ty",mm(goal.y));put("rise_tz",mm(feet));put("rise_z",mm(z));
 std::erase_if(m_corpsePoses,[&](const auto& e){return !std::get<0>(e.first)&&std::get<2>(e.first)==(0xA000000000000000ull|actor);});   // the body in the book is his no longer
 pose.yaw=std::atan2(ahead.x,ahead.y);pose.lookAtActor=-1;return true;
}
// Lying winded, or on the way up. True: this is what he is doing, and his mind can wait.
bool Game::updateRise(size_t actor,ActorPose& pose,float dt){
 auto key=[&](const char* field){return friendlyKey(actor,field);};auto& npc=m_friendlyActors[actor];const auto& track=npc.track();
 if(npcIncapacitated(actor)){const int left=state(key("winded_ms"));if(left<=0)return false;
  if(npcHeld(actor)||state(key("guard_stowed"))){setState(key("winded_ms"),0);return false;}       // somebody has seen to it that he stays down
  if(dt<=0||(m_bodyGrab.active&&m_bodyGrab.npc==int(actor))||m_draggedNpc==int(actor))return false;  // nobody gets up while he is being dragged
  if(left>1){setState(key("winded_ms"),std::max(1,left-int(std::lround(dt*1000))));return false;}
  pose=npc.pose;if(!beginRise(actor,pose)){setState(key("winded_ms"),700);return false;}}             // under a table: he'll try again
 int age=state(key("rise_ms"));if(age<=0)return false;
 const bool down=state(key("rise_down"))!=0;const int clip=getup::clip(track.visual,down);const float total=getup::seconds(track.visual,down)*1000;
 if(clip<0||total<=0){setState(key("rise_ms"),0);return false;}
 if(dt>0)setState(key("rise_ms"),age=age+std::max(1,int(std::lround(dt*1000))));
 const float t=std::min(1.f,float(age)/total),k=eased(.35f,.85f,t);auto at=[&](const char* field){return state(key(field))*.001f;};
 pose.position={at("rise_x")+(at("rise_tx")-at("rise_x"))*k,at("rise_y")+(at("rise_ty")-at("rise_y"))*k};pose.z=at("rise_z")+(at("rise_tz")-at("rise_z"))*k;
 pose.lookAtActor=-1;pose.clip=clip;pose.phase=std::min(t,.999f);
 if(t>=1){for(const char* field:{"rise_ms","rise_down","rise_x","rise_y","rise_z","rise_tx","rise_ty","rise_tz"})setState(key(field),0);pose.clip=0;pose.phase=0;}
 npc.pose=pose;saveRestrainedPose(actor);
 // He has no idea what that was, but he is going to find out.
 if(t>=1&&track.ai.mode==ActorAiMode::Guard&&guardState(actor)!=GuardState::Alert){auto put=[&](const char* field,int v){setState(key(field),v);};
  put("guard_x",int(std::lround(pose.position.x*1000)));put("guard_y",int(std::lround(pose.position.y*1000)));put("guard_z",int(std::lround(pose.z*1000)));
  put("guard_memory",track.ai.searchMs);put("guard_travel",0);put("guard_search",0);put("guard_mode",int(GuardState::Investigate));}
 return true;
}
}
