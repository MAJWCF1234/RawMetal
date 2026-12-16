#include "../../Game.h"
#include "../Navigation.h"
#include <algorithm>
#include <cmath>
namespace retro {
// The Pointer (CreatureTraits::lightSight): R-46 and R-47, the dogs the surveyors took down to find the ore with. It has
// no eyes. It goes to light that moves, stops where the light stopped, and waits there for the next one. It has no idea
// you exist until you touch it, make a noise, or wave a torch about like everybody does.
//
// What moves: a torch being swung, walked or run with (not one held still, and not one carried at a crouch), a muzzle
// flash, and a lamp the map says moves (LIGHT lure=1: a chase rig, a hand lamp, a bulb about to go). The rest of the
// plant's lamps are furniture to it.
namespace {
constexpr float FlashSeen=18.f,TorchNear=6.f,BeamWidth=.5f,BeamSpread=.1f;
// Seconds a torch still counts as moving after it stops: long enough that nobody can beat it by jittering the mouse.
constexpr float MovingFor=.6f,SampleEvery=.15f;
float segmentGap(Point3 a,Point3 b,Point3 p){const Point3 ab=b-a,ap=p-a;const float l=ab.x*ab.x+ab.y*ab.y+ab.z*ab.z;
 const float t=l>1e-6f?std::clamp((ap.x*ab.x+ap.y*ab.y+ap.z*ab.z)/l,0.f,1.f):0.f;const Point3 d=ap-ab*t;return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}
Point3 normal(Point3 d){const float n=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);return n>1e-4f?d*(1/n):Point3{};}
// Would light get from one to the other: through glass, not through a shut door. Stops short of the far end, which is a
// lamp, and a lamp is usually inside its own cage. Tried from three places a head apart, because a window bar is two
// inches wide and it has blinded this thing once already. (Not lightRayClear: that goes blind through glass in any map with water in it.)
bool lightReaches(const World& w,Point3 from,Point3 to){
 const Point3 d=to-from;const float n=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z),flat=std::sqrt(d.x*d.x+d.y*d.y);if(n<.7f)return true;
 const Point3 side=flat>.01f?Point3{-d.y/flat*.3f,d.x/flat*.3f,0}:Point3{.3f,0,0};
 for(const float k:{0.f,1.f,-1.f}){const Point3 a=from+side*k,r=to-a,end=a+r*((n-.5f)/n);Point3 face;
  if(w.outdoors()?!w.lightRayClear({a.x,a.y},a.z,{end.x,end.y},end.z):w.lightRayHit(a,end,face)<1)continue;
  bool shut=false;for(float at=.12f;at<n-.5f&&!shut;at+=.12f){const Point3 p=a+r*(at/n);shut=w.doorBlocks(p.x,p.y,p.z,.015f,true);}
  if(!shut)return true;}
 return false;}
}
void Game::updateLightTrails(float dt){
 bool wanted=false;for(const auto& e:m_enemies)wanted|=e.alive&&creatureTraits(e.kind).lightSight>0;
 if(!wanted){m_lightTrails.clear();return;}                              // most of the game: nobody is watching the lamps
 for(const auto& p:players()){if(!p.body)continue;const Player& b=*p.body;
  auto it=std::find_if(m_lightTrails.begin(),m_lightTrails.end(),[&](const LightTrail& t){return t.id==p.id;});
  if(it==m_lightTrails.end()){m_lightTrails.push_back({p.id,{},0,0,b.angle,false});it=m_lightTrails.end()-1;}
  const bool first=it->sample==0&&!it->lit&&it->moving==0&&it->spot.x==0;   // a torch already burning when we start looking has not moved yet
  auto& t=*it;const float turn=std::fabs(wrapAngle(b.angle-t.yaw))/std::max(dt,1e-4f);t.yaw=b.angle;
  if(!playerTorch(p)){t.moving=0;t.lit=false;t.sample=SampleEvery;continue;}
  t.moving=std::max(0.f,t.moving-dt);
  if((t.sample-=dt)<=0||!t.lit){t.sample=SampleEvery;   // one trace each time
   const float pitch=b.pitch/140.f;const Point3 eye{b.pos.x,b.pos.y,b.z+b.eye},dir{std::cos(b.angle)*std::cos(pitch),std::sin(b.angle)*std::cos(pitch),std::sin(pitch)};
   const ShotHit hit=traceShot(eye,dir,16.f);const Point3 spot=hit.kind!=ShotKind::None?hit.point:eye+dir*16.f;
   // Switching it on is a light that was not there before. That counts.
   const Point3 d=spot-t.spot;if(!first&&(!t.lit||std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z)>.45f))t.moving=MovingFor;
   t.spot=spot;t.lit=true;}
  if(turn>1.4f||length(playerVelocity(p))>2.2f)t.moving=MovingFor;
 }
}
bool Game::movingTorch(const PlayerView& p,Point3* spot)const{
 for(const auto& t:m_lightTrails)if(t.id==p.id){if(spot)*spot=t.spot;return t.lit&&t.moving>0;}
 return false;
}
// Is this one lit up to it: the beam sweeping over it, the torch itself going about near it, or a muzzle flash.
bool Game::seesMovingLight(const Enemy& e,const PlayerView& p)const{
 const Player& b=*p.body;const Point3 chest{e.pos.x,e.pos.y,e.z+.8f*e.scale},eye{b.pos.x,b.pos.y,b.z+b.eye};
 const Point3 d=chest-eye;const float far=std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z),reach=creatureTraits(e.kind).lightSight;
 Point3 spot;bool lit=movingTorch(p,&spot)&&far<reach&&(far<TorchNear||segmentGap(eye,spot+normal(spot-eye)*1.2f,chest)<BeamWidth+BeamSpread*far);
   // (past the spot: the light stops on the hands it holds out, which are a long way in front of the rest of it)
 lit=lit||(p.local&&far<FlashSeen&&muzzleFlash()>0);
 return lit&&lightReaches(m_world,chest,eye);
}
// The light it would go to with nothing on it: the one that came on last, or the spot a moving torch throws. The answer is
// where to stand, which is as near as its own legs take it: the dog at the glass, not the dog in a wall.
bool Game::lightLure(Enemy& e,Vec2& goal,float& goalZ,float dt){
 const float reach=creatureTraits(e.kind).lightSight;const Vec2 eye=e.pos;const Point3 face{eye.x,eye.y,e.z+.8f*e.hull()};
 Point3 at{};float newest=1e9f;
 for(const auto& p:players()){Point3 spot;if(!p.alive()||!movingTorch(p,&spot))continue;
  const Vec2 flat{spot.x,spot.y},back=normalized(p.body->pos-flat);const Vec2 seen=flat+back*.25f;   // just off the wall it lands on
  if(length(flat-eye)<reach&&lightReaches(m_world,face,{seen.x,seen.y,spot.z})){at={seen.x,seen.y,spot.z};newest=0;}}
 if(newest>0)for(const auto& lamp:m_world.lights()){if(lamp.lure<=0||lampPower(lamp)<.3f)continue;
  const Point3 l=lamp.emitter();if(length(Vec2{l.x,l.y}-eye)>reach||!lightReaches(m_world,face,l))continue;
  float age=1e6f;if(lamp.period>0){double t=std::fmod(double(m_elapsed)+lamp.phase,double(lamp.period));if(t<0)t+=lamp.period;age=float(t);}
  if(age<newest){newest=age;at=l;}}
 if(newest>=1e9f){e.lureClock=0;return false;}
 e.lureAt={at.x,at.y};
 // Where to stand is worth a look twice a second, not sixty times.
 if((e.lureClock-=dt)>0){goal=e.lureStand;goalZ=e.lureStandZ;return true;}
 e.lureClock=.45f;
 standNear(e,{at.x,at.y});goal=e.lureStand;goalZ=e.lureStandZ;return true;
}
void Game::standNear(Enemy& e,Vec2 at){
 // Quarter metres, nearest first: on a railed walk there is half a metre to stand in, and a coarser grid steps over it.
 struct Step {float x,y,gap;};static const std::vector<Step> ring=[]{std::vector<Step> out;for(int y=-14;y<=14;++y)for(int x=-14;x<=14;++x)if(x*x+y*y<=196)out.push_back({x*.25f,y*.25f,(x*x+y*y)*.0625f});
  std::sort(out.begin(),out.end(),[](const Step& a,const Step& b){return a.gap<b.gap;});return out;}();
 struct Spot {Vec2 p;float z;}near{at,e.z};int tried=0;
 // The nearest it can simply walk to; failing that the nearest at all, and the route finder can earn its keep.
 for(const auto& s:ring){const Vec2 p{at.x+s.x,at.y+s.y};if(p.x<.5f||p.y<.5f||p.x>World::Width-.5f||p.y>World::Height-.5f)continue;
  const float z=m_world.supportBelow(p.x,p.y,e.z+.3f);if(std::fabs(z-e.z)>.6f||!hullFits(p,z,e.hull(),e.radius(),false,false))continue;
  if(!tried)near={p,z};
  if(length(p-e.pos)<.1f||aiWalkSegment(m_world,e.pos,e.z,p,e.hull())){near={p,z};break;}
  if(++tried>=48)break;}
 e.lureStand=near.p;e.lureStandZ=near.z;
}
}
