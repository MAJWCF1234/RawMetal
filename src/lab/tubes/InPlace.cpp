// The new physics where it has to live: real rooms of the campaign, with the props their author stood there.
//
// physics-in-place: finds rooms with things standing about, throws a dead guard into them and sets one alight. Everything
// must come to rest, nothing may be thrown across the room, and it says what a frame of it costs.
// physics-in-place-film: the same as strips (in-place-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Spot {int level=-1,guard=-1,prop=-1;Vec2 at{};float z=0;Vec2 stand{};};
bool loose(const Clutter& c){return c.model>=0&&!c.broken&&c.mass()>.3f&&c.mass()<45&&!(c.traits&&(c.traits->anchored>0||c.traits->frozen>0));}
// The busiest patch of loose things on this floor that a man can stand beside.
Spot spotOn(const Game& g,int level){Spot best;int most=2;const auto& list=g.chunkClutter(level);const World& w=g.chunkWorld(level);
 int guard=-1;for(size_t i=0;i<g.npcActors().size();++i){const auto& n=g.npcActors()[i];if(n.level==level&&humanActorVisual(n.track().visual)&&n.track().ai.mode==ActorAiMode::Guard&&!n.track().platform){guard=int(i);break;}}if(guard<0)return best;
 for(size_t i=0;i<list.size();++i){const auto& c=list[i];if(!loose(c)||c.z-w.supportBelow(c.pos.x,c.pos.y,c.z+.05f)>.05f)continue;int near_=0;for(size_t k=0;k<list.size();++k){const auto& o=list[k];if(!loose(o)||length(o.pos-c.pos)>1.1f||std::fabs(o.z-c.z)>1.2f)continue;++near_;}
  if(near_<=most)continue;
  for(int a=0;a<12;++a){const float t=float(a)*kPi/6;const Vec2 s=c.pos+Vec2{std::cos(t),std::sin(t)}*1.05f;bool room=w.fits(s.x,s.y,c.z+.05f,.3f)&&w.fits(s.x,s.y,c.z+1.f,.3f);for(const auto& o:list)room&=!(o.model>=0&&!o.broken&&length(o.pos-s)<o.footprint()+.2f&&o.z<c.z+1.7f&&o.z+o.height()>c.z+.1f);if(!room)continue;
   best={level,guard,int(i),c.pos,c.z,s};most=near_;break;}}
 return best;}
struct Strip {SoftwareRenderer& r;std::vector<Image> shots;void take(Game& g,Vec2 look,float z,Vec2 from){auto& cam=LabAccess::player(g);const Player was=cam;const Vec2 at=look+from;LabAccess::setCamera(g,at,z+1.5f-cam.eye,std::atan2(-from.y,-from.x),-std::atan2(1.5f-.45f,length(from))*140.f);r.render(g);shots.push_back(scaled(Image::of(r.pixels(),r.width(),r.height()),320,180));cam=was;LabAccess::playerCamera(g);}
 void save(const std::string& name,float gap){if(shots.empty())return;const int w=320,h=180,C=5,rows=int((shots.size()+C-1)/C);Image out(w*C,h*rows,0x101010);for(size_t i=0;i<shots.size();++i){const int x0=int(i%C)*w,y0=int(i/C)*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=shots[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,n2(double(i)*gap,1)+" S",0xffff60);}savePng("in-place-"+name+".png",out);}};
bool run(bool film){
 std::ofstream o("in-place.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};using Clock=std::chrono::steady_clock;
 auto storage=film?std::make_unique<SoftwareRenderer>(640,360):std::make_unique<SoftwareRenderer>(160,90);auto& r=*storage;if(film&&!r.enableHardware())return false;if(film)r.setEnvironmentInspection(false);
 auto game=std::make_unique<Game>(WorldId::Campaign);auto& g=*game;int found=0;
 for(int level=2;level<70&&found<3;level+=2){LabAccess::loadLevel(g,level);if(g.level()!=level)continue;const Spot s=spotOn(g,level);if(s.level<0)continue;++found;
  LabAccess::setGod(g,true);auto& me=LabAccess::player(g);Vec2 view{};for(int a=0;a<16;++a){const float t=float(a)*kPi/8;const Vec2 v{std::cos(t)*2.7f,std::sin(t)*2.7f};Point3 normal;if(g.chunkWorld(level).shotFraction({s.at.x,s.at.y,s.z+.9f},{s.at.x+v.x*1.1f,s.at.y+v.y*1.1f,s.z+1.5f},normal)>=1){view=v;break;}}
  if(length(view)<1){--found;continue;}
  const Vec2 home=me.pos;auto& n=LabAccess::friendlies(g)[size_t(s.guard)];n.pose.position=s.stand;n.pose.z=s.z;n.pose.yaw=std::atan2(s.at.x-s.stand.x,s.at.y-s.stand.y);
  LabAccess::killNpc(g,size_t(s.guard),s.stand+(s.stand-s.at)*2.f);const auto was=LabAccess::clutter(g);Strip strip{r};double ms=0,worst=0,later=0;int worstAt=0;const int frames=60*7;
  for(int i=0;i<frames;++i){const auto t=Clock::now();g.update({},1.f/60);LabAccess::humanCorpse(r,g,s.guard);const double d=std::chrono::duration<double,std::milli>(Clock::now()-t).count();ms+=d;if(d>worst){worst=d;worstAt=i;}if(i>=10)later=std::max(later,d);if(film&&i%12==0&&i<180)strip.take(g,s.at,s.z,view);me.pos=home;}
  if(film)strip.save("body-"+std::to_string(level),.2f);
  int moved=0,awake=0;float far_=0;const auto& now=LabAccess::clutter(g);for(size_t i=0;i<was.size()&&i<now.size();++i){const float d=length(now[i].pos-was[i].pos);moved+=d>.02f||(now[i].broken&&!was[i].broken);if(!now[i].broken)far_=std::max(far_,d);awake+=now[i].model>=0&&!now[i].broken&&!now[i].sleeping;}
  auto* b=LabAccess::humanCorpse(r,g,s.guard);const Point3 c=b?b->carcass.centre():Point3{99,99,0};
  o<<"MAP "<<level<<" at "<<n2(s.at.x,1)<<","<<n2(s.at.y,1)<<": "<<was.size()<<" props; "<<moved<<" moved, furthest "<<n2(far_)<<" m; he lies "<<n2(length(Vec2{c.x,c.y}-s.stand))<<" m from where he stood; "<<n2(ms/frames)<<" ms a frame (worst "<<n2(worst)<<" on frame "<<worstAt<<"; after the tenth "<<n2(later)<<")\n";
  check(b&&b->carcass.asleep()&&length(Vec2{c.x,c.y}-s.stand)<1.8f,"map "+std::to_string(level)+": he goes down among them and lies still");check(awake==0,"and so do they ("+std::to_string(awake)+" still moving)");check(far_<2.5f,"nothing is thrown across the room");
 }
 // And a fire: the rooms with the most of what burns standing together.
 struct Pyre {int level=-1,prop=-1,count=0;};std::vector<Pyre> pyres;auto burns=[](const Clutter& c){const auto m=c.material();return c.model>=0&&!c.broken&&c.mass()>.5f&&(m==PropMaterial::Wood||m==PropMaterial::Cardboard||m==PropMaterial::Paper||m==PropMaterial::Cloth);};
 for(int level=2;level<110;level+=film?4:3){LabAccess::loadLevel(g,level);if(g.level()!=level)continue;const auto& list=g.chunkClutter(level);Pyre best{level,-1,1};for(size_t i=0;i<list.size();++i){if(!burns(list[i]))continue;int n=0;for(const auto& o:list)n+=burns(o)&&length(o.pos-list[i].pos)<1.2f&&std::fabs(o.z-list[i].z)<1.2f;if(n>best.count){best.count=n;best.prop=int(i);}}if(best.prop>=0)pyres.push_back(best);}
 std::stable_sort(pyres.begin(),pyres.end(),[](const Pyre& a,const Pyre& b){return a.count>b.count;});if(pyres.size()>2)pyres.resize(2);check(!pyres.empty(),"somewhere in the campaign things that burn stand together");
 for(const auto& y:pyres){LabAccess::loadLevel(g,y.level);LabAccess::setGod(g,true);auto& me=LabAccess::player(g);const Vec2 home=me.pos;const auto c=LabAccess::clutter(g)[size_t(y.prop)];Vec2 view{};for(int a=0;a<16;++a){const float t=float(a)*kPi/8;const Vec2 v{std::cos(t)*2.6f,std::sin(t)*2.6f};Point3 normal;if(g.chunkWorld(y.level).shotFraction({c.pos.x,c.pos.y,c.z+c.height()+.1f},{c.pos.x+v.x*1.1f,c.pos.y+v.y*1.1f,c.z+1.5f},normal)>=1){view=v;break;}}
  Strip fire{r};double before=0,heat=0;for(int i=0;i<120;++i){const auto t=Clock::now();g.update({},1.f/60);before+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();me.pos=home;}
  const bool lit=g.igniteClutter(y.level,size_t(y.prop));int most=0,out=0;for(int i=0;i<60*45;++i){const auto t=Clock::now();g.update({},1.f/60);heat+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();if(film&&length(view)>1&&i%180==60)fire.take(g,c.pos,c.z,view);me.pos=home;int on=0;for(const auto& x:LabAccess::clutter(g))on+=x.heat.alight;most=std::max(most,on);}
  for(const auto& x:LabAccess::clutter(g))out+=x.heat.burnt>=1;if(film)fire.save("fire-"+std::to_string(y.level),3);
  o<<"FIRE on map "<<y.level<<" at "<<n2(c.pos.x,1)<<","<<n2(c.pos.y,1)<<": "<<y.count<<" things that burn within 1.2 m; "<<most<<" alight at once, "<<out<<" burnt out in 45 s; "<<n2(before/120)<<" ms a frame before, "<<n2(heat/2700)<<" with it\n";check(lit&&most>0,"map "+std::to_string(y.level)+": it burns");}
 check(found>0,"rooms to try it in ("+std::to_string(found)+")");return ok;}
const bool placeTube=add({.name="physics-in-place",.summary="a body among, and a fire lit among, the props of real campaign rooms",.standalone=[]{return run(false);}});
const bool placeFilm=add({.name="physics-in-place-film",.summary="physics-in-place as strips for judging (in-place-*.png)",.needsGpu=true,.standalone=[]{return run(true);}});
}
}
