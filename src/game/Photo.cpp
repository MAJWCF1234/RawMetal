#include "Game.h"
#include <algorithm>
#include <cmath>
// The camera when it is not in her head: photo mode (PAUSE / PHOTO MODE), and the shots a map takes over the screen for
// (the Builder's film cameras with "Show the player when" set). Both run the same path.
namespace retro {
namespace {
constexpr float Tether=9,Slow=2.2f,Fast=6,Widest=.7f,Tightest=4.5f;
float turn(float a){while(a>kPi)a-=2*kPi;while(a<-kPi)a+=2*kPi;return a;}
}
// Where the camera is `t` seconds along these keys: through every one, no corner at any, still at both ends. keys[i].seconds
// is the way from i to i+1; the last one's is how long it stays there.
CameraKey Game::cameraAt(const std::vector<CameraKey>& keys,float t){
 if(keys.empty())return {};size_t i=0;while(i+1<keys.size()&&t>=keys[i].seconds){t-=keys[i].seconds;++i;}
 if(i+1>=keys.size())return keys.back();
 const CameraKey &a=keys[i],&b=keys[i+1];const float d=std::max(.01f,a.seconds),u=std::clamp(t/d,0.f,1.f),u2=u*u,u3=u2*u;
 // Speeds at each end, from the neighbours; a hard cut on either side (cut) counts as an end.
 auto speed=[&](size_t k,auto value){if(k==0||k+1>=keys.size()||keys[k].cut||keys[k+1].cut)return 0.f;return value(keys[k-1],keys[k+1])/std::max(.02f,keys[k-1].seconds+keys[k].seconds);};
 if(b.cut)return a;
 auto along=[&](float from,float delta,auto value){return from+(u3-2*u2+u)*d*speed(i,value)+(3*u2-2*u3)*delta+(u3-u2)*d*speed(i+1,value);};
 CameraKey k=a;
 k.at.x=along(a.at.x,b.at.x-a.at.x,[](const CameraKey& p,const CameraKey& q){return q.at.x-p.at.x;});
 k.at.y=along(a.at.y,b.at.y-a.at.y,[](const CameraKey& p,const CameraKey& q){return q.at.y-p.at.y;});
 k.at.z=along(a.at.z,b.at.z-a.at.z,[](const CameraKey& p,const CameraKey& q){return q.at.z-p.at.z;});
 k.angle=along(a.angle,turn(b.angle-a.angle),[](const CameraKey& p,const CameraKey& q){return turn(q.angle-p.angle);});
 k.pitch=along(a.pitch,b.pitch-a.pitch,[](const CameraKey& p,const CameraKey& q){return q.pitch-p.pitch;});
 k.zoom=std::clamp(along(a.zoom,b.zoom-a.zoom,[](const CameraKey& p,const CameraKey& q){return q.zoom-p.zoom;}),Widest,Tightest);
 return k;
}
float Game::cameraLength(const std::vector<CameraKey>& keys){float t=0;for(const auto& k:keys)t+=k.seconds;return t;}
// A lens of some size, in the room and not in the wall. Photo mode is for looking at what you can see already.
bool Game::lensFits(Point3 p)const{
 if(p.x<.25f||p.y<.25f||p.x>World::Width-.25f||p.y>World::Height-.25f)return false;
 for(float x:{-.12f,.12f})for(float y:{-.12f,.12f})if(!m_world.fits(p.x+x,p.y+y,p.z-.12f,.24f)||m_world.doorBlocks(p.x+x,p.y+y,p.z-.12f,.24f))return false;
 return true;
}
Player Game::cameraBody(const CameraKey& k)const{Player v=m_player;v.pos={k.at.x,k.at.y};v.eye=v.stanceEye();v.z=k.at.z-v.eye;v.angle=k.angle;v.pitch=k.pitch*140;return v;}
bool Game::openPhoto(){
 if(m_matchView.active&&m_matchView.mode!=net::Mode::Coop){m_menuMessage="NOT IN A FIGHT. IT WOULD SEE ROUND CORNERS.";return false;}
 if(dead()||hiddenLocker()>=0||lockerViewLocked()||m_grabbed>0||m_shot.on){m_menuMessage="NOT FROM IN HERE.";return false;}
 m_photo={};m_photo.on=true;m_photo.settle=true;
 if(m_vrInputActive){m_photo.hand=true;holdFrame();m_photo.said="HOLD THE FRAME UP. TRIGGER TAKES IT, MENU PUTS IT AWAY";m_photo.saidFor=7;return true;}
 // Off her shoulder and turned back on her a little, wherever there is room for that; else out of her own eyes.
 const Point3 head{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye};m_photo.now={head,m_player.angle,m_player.pitch/140,1};
 const Vec2 out{std::cos(m_player.angle),std::sin(m_player.angle)},side{-out.y,out.x};
 for(float reach=2.2f;reach>.7f;reach-=.3f){const Vec2 at=m_player.pos+out*(reach*.85f)+side*(reach*.5f);const Point3 p{at.x,at.y,head.z+.05f};
  if(!lensFits(p)||!m_world.rayClear(m_player.pos,head.z,at,p.z))continue;const Vec2 back=m_player.pos-at;m_photo.now={p,std::atan2(back.y,back.x),-.1f,1};break;}
 return true;
}
// The frame stands on the fist of the hand without the gun and turns to face you: what is inside it is the picture.
void Game::holdFrame(){
 auto& p=m_photo;const int side=m_vrHandValid[0]?0:1;if(!m_vrHandValid[size_t(side)])return;
 constexpr float Wide=.30f,High=Wide*9/16;
 auto unit=[](Point3 v,Point3 instead){const float l=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);return l>1e-4f?v*(1/l):instead;};
 const auto dot=[](Point3 a,Point3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
 const Point3 hand=m_vrHandPosition[size_t(side)],eye{m_player.pos.x,m_player.pos.y,m_player.z+m_player.eye};Point3 up=unit(m_vrHandUp[size_t(side)],{0,0,1});
 if(up.z<.35f)up=unit(up+Point3{0,0,1},{0,0,1});   // on its side is a choice, upside down is an accident
 const Point3 centre=hand+up*(.095f+High*.5f),away=unit(centre-eye,{1,0,0});up=unit(up-away*dot(up,away),{0,0,1});
 // Nearly level is meant to be level.
 {const Point3 level=unit(Point3{0,0,1}-away*away.z,up);if(dot(level,up)>.978f)up=level;}
 const Point3 right{up.y*away.z-up.z*away.y,up.z*away.x-up.x*away.z,up.x*away.y-up.y*away.x};
 p.frame={centre-right*(Wide*.5f)+up*(High*.5f),centre+right*(Wide*.5f)+up*(High*.5f),centre+right*(Wide*.5f)-up*(High*.5f),centre-right*(Wide*.5f)-up*(High*.5f)};
 p.now={eye,std::atan2(away.y,away.x),std::asin(std::clamp(away.z,-1.f,1.f)),1};
}
void Game::closePhoto(){m_photo={};m_suppressFire=true;}
void Game::updatePhoto(const InputState& input,float dt){
 auto& p=m_photo;p.saidFor=std::max(0.f,p.saidFor-dt);p.shoot=false;
 auto pressed=[&](bool InputState::*key){return input.*key&&!(p.last.*key);};
 if(p.settle){p.settle=false;p.last=input;return;}   // the click that opened it is not a picture
 if(dead()){closePhoto();return;}
 if(pressed(&InputState::fire)){p.shoot=true;}
 if(p.hand){p.last=input;holdFrame();return;}   // the rest of the keys are for a keyboard
 if(pressed(&InputState::guard)||pressed(&InputState::subdue))p.help=!p.help;
 if(pressed(&InputState::use))p.her=!p.her;
 if(pressed(&InputState::flashlight))p.soft=(p.soft+1)%3;
 if(pressed(&InputState::reload)&&!p.playing){if(p.marks.size()>=24){p.said="THAT IS ENOUGH MARKS";}else{auto k=p.now;k.seconds=1.2f;
   if(!p.marks.empty()){auto& a=p.marks.back();const Point3 d=k.at-a.at;const float away=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z),round=std::fabs(turn(k.angle-a.angle))+std::fabs(k.pitch-a.pitch);a.seconds=std::max({1.f,away/1.5f,round/.7f});}
   p.marks.push_back(k);p.said="MARK "+std::to_string(p.marks.size());}p.saidFor=1.6f;}
 if(pressed(&InputState::prone)&&!p.marks.empty()&&!p.playing){p.marks.pop_back();p.said=p.marks.empty()?"NO MARKS":"BACK TO MARK "+std::to_string(p.marks.size());p.saidFor=1.6f;}
 if(pressed(&InputState::physglove)){if(p.playing)p.playing=false;else if(p.marks.size()<2){p.said="LEAVE TWO MARKS FIRST";p.saidFor=1.8f;}else{p.playing=true;p.clock=0;}}
 p.last=input;
 if(p.playing){p.clock+=dt;p.now=cameraAt(p.marks,p.clock);if(p.clock>=cameraLength(p.marks))p.playing=false;return;}
 const float tight=1/p.now.zoom;
 p.now.angle=turn(p.now.angle+(input.mouseDx*.0022f*m_settings.sensitivity+input.controllerLook.x*dt)*tight);
 p.now.pitch=std::clamp(p.now.pitch+(-input.mouseDy*.0022f*m_settings.sensitivity*(m_settings.invertMouse?-1.f:1.f)+input.controllerLook.y*dt)*tight,-1.45f,1.45f);
 if(input.weaponScroll)p.zoomTo=std::clamp(p.zoomTo*std::pow(1.12f,float(std::clamp(input.weaponScroll,-4,4))),Widest,Tightest);
 if(input.menuUp)p.zoomTo=std::min(Tightest,p.zoomTo*(1+dt));if(input.menuDown)p.zoomTo=std::max(Widest,p.zoomTo*(1-dt));
 p.now.zoom+=(p.zoomTo-p.now.zoom)*std::min(1.f,dt*9);
 const Vec2 out{std::cos(p.now.angle),std::sin(p.now.angle)},side{-out.y,out.x};const float ahead=float(int(input.forward)-int(input.back))+input.controllerMove.y,across=float(int(input.right)-int(input.left))+input.controllerMove.x;
 Point3 want{out.x*ahead*std::cos(p.now.pitch)+side.x*across,out.y*ahead*std::cos(p.now.pitch)+side.y*across,ahead*std::sin(p.now.pitch)+float(int(input.jump)-int(input.crouch))};
 if(const float n=std::sqrt(want.x*want.x+want.y*want.y+want.z*want.z);n>1)want=want*(1/n);
 p.drift=p.drift+(want*(input.sprint?Fast:Slow)-p.drift)*std::min(1.f,dt*8);
 // An axis at a time, in steps no longer than the lens: it slides along a wall and never through one.
 const Point3 go=p.drift*dt;const int steps=std::max(1,int(std::ceil(std::sqrt(go.x*go.x+go.y*go.y+go.z*go.z)/.1f)));const Point3 head{m_player.pos.x,m_player.pos.y,m_player.z+1.2f};
 for(int s=0;s<steps;++s)for(int k=0;k<3;++k){Point3 next=p.now.at;(k==0?next.x:k==1?next.y:next.z)+=(k==0?go.x:k==1?go.y:go.z)/float(steps);const Point3 d=next-head,was=p.now.at-head;
  const float far2=d.x*d.x+d.y*d.y+d.z*d.z;if((lensFits(next)||!lensFits(p.now.at))&&(far2<Tether*Tether||far2<was.x*was.x+was.y*was.y+was.z*was.z))p.now.at=next;}
}
void Game::photoSaved(const std::string& name){m_photo.said=name.empty()?"COULD NOT SAVE THAT":"SAVED TO PICTURES / DEPTHWORKS";m_photo.saidFor=2.6f;sound(Sound::UiSelect,.6f,1);}
// ---- What a map shows you ----
// A shot starts when its state turns on (not when it was on already: a loaded game does not replay them). Those on one state
// run one after another; one that starts where the last ended is the same move, any other is a cut.
void Game::updateShots(float dt){
 for(int level=0;level<chunkCount();++level){if(!chunkResident(level))continue;const World& w=level==m_level?m_world:m_chunks[size_t(level)].world;
  const auto& cameras=w.shotCameras();if(cameras.empty())continue;
  std::vector<StateId> looked;for(const auto& c:cameras){if(std::find(looked.begin(),looked.end(),c.when)!=looked.end())continue;looked.push_back(c.when);
   const bool on=state(c.when)!=0;auto seen=m_shotSeen.find({level,c.when});if(seen==m_shotSeen.end()){m_shotSeen[{level,c.when}]=on;continue;}
   if(seen->second==on)continue;seen->second=on;if(!on)continue;
   std::vector<CameraKey> keys;for(const auto& s:cameras){if(s.when!=c.when)continue;CameraKey a{s.from,s.fromTurn,s.fromTilt,s.zoom,std::max(.05f,s.seconds)},b{s.to,s.toTurn,s.toTilt,s.zoomTo>0?s.zoomTo:s.zoom,.0f};
    const bool on1=!keys.empty()&&std::fabs(keys.back().at.x-a.at.x)+std::fabs(keys.back().at.y-a.at.y)+std::fabs(keys.back().at.z-a.at.z)<.06f&&std::fabs(turn(keys.back().angle-a.angle))<.02f;
    if(on1)keys.pop_back();else a.cut=!keys.empty();keys.push_back(a);keys.push_back(b);}
   const float lasts=cameraLength(keys);m_shotShield[level]=std::max(m_shotShield[level],lasts);
   if(level==m_level&&!dead()&&!m_vrInputActive&&!m_photo.on){m_shot={};m_shot.on=true;m_shot.keys=std::move(keys);m_shot.level=level;m_shot.length=lasts;m_shot.bars=c.bars;}}}
 for(auto& s:m_shotShield)s.second=std::max(0.f,s.second-dt);
 if(!m_shot.on)return;m_shot.time+=dt;if(m_shot.time>=m_shot.length||m_shot.level!=m_level||dead()){m_shot={};m_suppressFire=true;}
}
bool Game::shotShields(int level)const{const auto s=m_shotShield.find(level);return s!=m_shotShield.end()&&s->second>0;}
float Game::lensZoom()const{return m_photo.on&&!m_photo.hand?m_photo.now.zoom:m_shot.on?cameraAt(m_shot.keys,m_shot.time).zoom:1.f;}
bool Game::cameraAway()const{return (m_photo.on&&!m_photo.hand)||m_shot.on;}
}
