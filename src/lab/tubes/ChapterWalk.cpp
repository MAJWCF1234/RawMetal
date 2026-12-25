// Chapter 2 on foot. Every room from the Research Intake to the Chapter 3 door (68 to 109, and Engineering, 182 to 203): from
// each way in to each way out, a route is planned over the floor and then walked with the player's own keys: forward, crouch and
// E. A plan alone proves nothing, and a border test alone doesn't either; the desk is always in the middle of the room.
// Locked doors are opened for it and named, since the walk is about the floor and not the plot. chapter-walk-*.txt, one line a walk.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/ChapterRoutes.h"
#include "lab/LabImage.h"
#include "renderer/GpuRenderer.h"
#include "game/ai/Navigation.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <queue>
#include <memory>
#include <set>
#include <tuple>
#include <vector>
namespace retro::lab {
namespace {
bool walk(int first,int last,const char* name){
 std::ofstream o(std::string(name)+".txt");std::vector<int> rooms;for(int i=first>=68?67:0;i<=109;++i)rooms.push_back(i);for(int i=180;i<=204;++i)rooms.push_back(i);
 int walks=0,good=0,none=0,shut=0;float metres=0;std::set<std::string> locks;
 for(int level:rooms){if(level<first||level>last||(level==67&&first>=68))continue;
  Game scout;scout.setDeveloperMode(true);LabAccess::loadLevel(scout,level);auto ways=waysOut(scout,level,rooms);
  // The walk is about the floor, not the plot: a door that only opens a crack (the blast door) still has to let a body through,
  // and a door that follows a story state (the control-room seal) must not slam shut behind the walker.
  auto through=[](World& w){auto doors=w.doors();for(auto& d:doors){d.maxOpen=1;d.follow=false;}w.restoreDoors(doors);};
  World& plan=LabAccess::world(scout);through(plan);for(int i=0;i<int(plan.doors().size());++i)plan.openDoor(i);plan.updateDoors(4);
  // A roof and the dirt under a floor both look like somewhere to stand, right at the line. Nobody gets far on either.
  std::vector<Flood> grounds;for(size_t i=0;i<ways.size();){auto f=flood(scout,plan,ways[i].in,ways[i].z,{},true);if(f.seen.size()<40)ways.erase(ways.begin()+ptrdiff_t(i));else grounds.push_back(std::move(f)),++i;}
  if(ways.empty()){o<<"FAIL "<<level<<" has no way in\n";++walks;++shut;continue;}
  o<<"# "<<level<<": "<<ways.size()<<" ways";for(const auto& w:ways)o<<' '<<w.side<<w.other<<"@"<<n1(w.in.x)<<','<<n1(w.in.y)<<','<<n1(w.z);o<<'\n';
  // Two gaps to the same neighbour at most, the widest: a border with pillars in it is not six ways out.
  // The ones that lead somewhere else first: the floor of the reactor shaft is the widest border on the map, and it leads nowhere.
  {std::vector<int> order;for(int i=0;i<int(ways.size());++i)order.push_back(i);std::vector<int> leads(ways.size(),0);for(size_t i=0;i<ways.size();++i)for(size_t k=0;k<ways.size();++k)leads[i]+=i!=k&&ways[k].other!=ways[i].other&&!route(grounds[i],ways[k]).empty();
   std::stable_sort(order.begin(),order.end(),[&](int a,int b){const bool x=leads[size_t(a)]>0,y=leads[size_t(b)]>0;return x!=y?x:ways[size_t(a)].width>ways[size_t(b)].width;});std::map<int,int> had;
   std::vector<Way> w2;std::vector<Flood> g2;for(int i:order)if(had[ways[size_t(i)].other]++<2)w2.push_back(ways[size_t(i)]),g2.push_back(std::move(grounds[size_t(i)]));ways=std::move(w2);grounds=std::move(g2);}
  std::vector<std::pair<int,int>> pairs;for(int i=1;i<int(ways.size());++i)pairs.push_back({0,i}),pairs.push_back({i,0});if(ways.size()==1)pairs.push_back({0,0});
  auto& floods=grounds;std::map<std::pair<int,int>,std::pair<bool,std::string>> between;
  for(const auto& [a,b]:pairs){const Way &in=ways[size_t(a)],&to=ways[size_t(b)];
   if(in.other==to.other&&a!=b)continue;
   if(a==b){o<<"      "<<level<<" is a dead end: "<<floods[size_t(a)].seen.size()<<" squares of it can be walked\n";continue;}
   ++walks;auto path=route(floods[size_t(a)],to);
   // The plan goes in half-metre squares, and up a steep stair that is a step too tall. It can always come down one, so
   // plan that and let the legs decide whether it goes the other way.
   if(path.empty()){path=route(floods[size_t(b)],in);std::reverse(path.begin(),path.end());}const std::string what=std::to_string(level)+" "+in.side+std::to_string(in.other)+" to "+to.side+std::to_string(to.other);
   if(path.empty()){++none;auto& r=between[{in.other,to.other}];r.second+=" no way over the floor;";o<<"NONE "<<what<<": no way over the floor ("<<floods[size_t(a)].seen.size()<<" squares reached, "<<n1(in.z)<<" to "<<n1(to.z)<<" m)\n";o.flush();continue;}
   auto g=std::make_unique<Game>();g->setDeveloperMode(true);LabAccess::loadLevel(*g,level);LabAccess::enemies(*g).clear();LabAccess::bareHands(*g);
   for(const auto& d:g->world().doors())if(d.requireState||d.requireControl||d.requireEnemiesClear)locks.insert(std::to_string(level)+" "+(d.label.empty()?std::string("a door"):d.label));
   LabAccess::unlockAll(*g,true);LabAccess::setGod(*g,true);for(const auto& d:g->world().doors())if(d.requireState)LabAccess::setState(*g,d.requireState,d.requireValue);   // whoever comes this way has the key on them
   through(LabAccess::world(*g));
   auto& p=LabAccess::player(*g);p.pos=in.in;p.z=in.z+.02f;p.grounded=true;p.pitch=0;
   const Vec2 zero=g->chunkOffset(level);std::vector<Step> steps=path;steps.push_back({to.in,to.z,path.back().low});steps.push_back({to.out,to.z,path.back().low});
   size_t at=0;float stuck=0,t=0,press=0;Vec2 before=p.pos;bool over=false;const float most=float(steps.size())*.5f+14;std::string where;
   std::set<Key> shut;int turned=0;float wedged=0;std::vector<Vec2> trail;std::ostringstream diary;float noted=0,since=0;size_t last=9999;
   for(;t<most+float(turned)*12&&at<steps.size()&&!over;t+=Dt){LabAccess::enemies(*g).clear();p.health=100;const Vec2 me=p.pos+g->chunkOffset(g->level())-zero,d=steps[at].at-me;
    if(length(d)<(at+1<steps.size()?.16f:.3f)){++at;continue;}
    InputState keys{};keys.forward=true;p.angle=std::atan2(d.y,d.x);keys.crouch=steps[at].low||(at+1<steps.size()&&steps[at+1].low)||(at&&steps[at-1].low);
    if(length(me-before)<.006f)stuck+=Dt;else stuck=std::max(0.f,stuck-Dt*2);before=me;press-=Dt;if(trail.empty()||length(trail.back()-me)>.3f)trail.push_back(me);
    // The plan was wrong about this square. Do what a person does: call it a bad idea and look for another way round.
    wedged=stuck>.9f?wedged+Dt:std::max(0.f,wedged-Dt*.5f);if(at!=last)last=at,since=t;if(t-since>4)wedged=9,last=9999;   // shuffling about in front of somebody is stuck too
    if(wedged>1.5f&&turned<5&&g->level()==level&&at+2<steps.size()){shut.insert(keyOf(steps[at]));if(at+3<steps.size())shut.insert(keyOf(steps[at+1]));++turned;wedged=stuck=0;
     // Behind an open door, usually: the plan does not see the leaf. Not this square either, then, and back out the way you came in.
     shut.insert(keyOf({me,p.z,false}));for(int back=0;back<4&&trail.size()>1;++back){trail.pop_back();for(int i=0;i<20;++i){const Vec2 b=trail.back()-(p.pos+g->chunkOffset(g->level())-zero);if(length(b)<.15f)break;p.angle=std::atan2(b.y,b.x);InputState k{};k.forward=true;g->update(k,Dt);t+=Dt;}}
     if(auto again=route(flood(scout,plan,p.pos+g->chunkOffset(g->level())-zero,p.z,shut,true),to);!again.empty()){steps=std::move(again);steps.push_back({to.in,to.z,steps.back().low});steps.push_back({to.out,to.z,steps.back().low});at=0;continue;}}
    const int door=g->world().nearbyDoor(p.pos,normalized(d),p.z);if(press<=0){if(door>=0){const auto& leaf=g->world().doors()[size_t(door)];if(!leaf.opening&&leaf.open<leaf.maxOpen-.08f)keys.use=true,press=.7f;}else if(stuck>.5f)keys.use=true,press=.7f;}   // E on a door that is already open shuts it again
    if(stuck>.8f&&door<0){keys.right=std::fmod(t,3.2f)<1.6f;keys.left=!keys.right;}
    if(t-noted>2){noted=t;diary<<"\n      "<<n1(t,0)<<" s "<<n1(me.x,2)<<','<<n1(me.y,2)<<" for "<<n1(steps[at].at.x,2)<<','<<n1(steps[at].at.y,2)<<" stuck "<<n1(stuck,1)<<" block "<<LabAccess::moveBlock(*g,p.pos+normalized(d)*.05f);const auto& ps=g->npcActors();for(size_t i=0;i<ps.size();++i){const Vec2 q=ps[i].pose.position+g->chunkOffset(ps[i].level)-g->chunkOffset(g->level());if(length(q-p.pos)<2)diary<<", "<<i<<" at "<<n1(q.x,2)<<','<<n1(q.y,2)<<" clip "<<ps[i].pose.clip;}}
    g->update(keys,Dt);over=g->level()==to.other;if(g->dead()){where=" (dead)";break;}}
   const Vec2 me=p.pos+g->chunkOffset(g->level())-zero;over|=at>=steps.size();good+=over;{auto& r=between[{in.other,to.other}];r.first|=over;}metres+=float(path.size())*Cell;
   o<<(over?"PASS ":"FAIL ")<<what<<": "<<n1(float(path.size())*Cell,0)<<" m in "<<n1(t)<<" s"<<(turned?", after "+std::to_string(turned)+" second thoughts":std::string{});if(!over)o<<", stopped at "<<n1(me.x,2)<<','<<n1(me.y,2)<<','<<n1(p.z,2)<<" on the way to "<<n1(steps[std::min(at,steps.size()-1)].at.x,2)<<','<<n1(steps[std::min(at,steps.size()-1)].at.y,2)<<','<<n1(steps[std::min(at,steps.size()-1)].z,2)<<" (a gap "<<n1(to.width)<<" m wide)"<<where;if(!over){float close=9;int who=-1;const auto& people=g->npcActors();for(size_t i=0;i<people.size();++i)if(const float l=length(people[i].pose.position+g->chunkOffset(people[i].level)-g->chunkOffset(g->level())-p.pos);l<close)close=l,who=int(i);if(who>=0&&close<1.5f)o<<", with somebody "<<n1(close)<<" m away (actor "<<who<<")";o<<diary.str()<<"\n     ";
    const auto& ds=g->world().doors();for(size_t i=0;i<ds.size();++i)if(const auto& d=ds[i];length(d.hinge()-p.pos)<2.f)o<<", door "<<i<<" open "<<n1(d.open,2)<<(d.opening?" opening":" shutting")<<" swing "<<n1(d.swing,2);
    o<<"; facing "<<n1(p.angle,2)<<", nudged along it: "<<std::array<const char*,4>{"free","a step","the world","a prop"}[size_t(LabAccess::moveBlock(*g,p.pos+Vec2{std::cos(p.angle),std::sin(p.angle)}*.004f))]<<", "<<LabAccess::busyWith(*g);}o<<'\n';o.flush();}
  for(const auto& [k,r]:between)if(!r.first){float a=99,b=99;for(const auto& w:ways){if(w.other==k.first)a=w.z;if(w.other==k.second)b=w.z;}
   if(std::fabs(a-b)>2.5f&&!r.second.empty()){o<<"APART "<<level<<": "<<k.first<<" and "<<k.second<<" are on different storeys of it ("<<n1(a)<<" and "<<n1(b)<<" m)\n";continue;}
   if(level==195){o<<"MEANT "<<level<<": "<<k.first<<" and "<<k.second<<" do not meet here. The test bay is a dead end with a wall through it (chapter2-engineering-plan-v3.md)\n";continue;}
   if(level==204){o<<"MEANT "<<level<<": "<<k.first<<" to "<<k.second<<" is a crawl with something behind you, and one way (vent-chase does that one)\n";continue;}
   // Two doors are the plot: Internal Investigations seals the one behind you, and the blast door jams at knee height with a face under it.
   if((level==182&&(k.first==180||k.second==180))||(level==189&&(k.first==202||k.second==202))){o<<"MEANT "<<level<<": "<<k.first<<" and "<<k.second<<" have a door between them that the story keeps shut\n";continue;}
   ++shut;o<<"SHUT "<<level<<": nobody gets from "<<k.first<<" to "<<k.second<<'\n';}}
 o<<"# locked at the start: ";for(const auto& l:locks)o<<l<<"; ";o<<'\n';
 o<<(!shut&&good?"PASS ":"FAIL ")<<good<<" of "<<walks<<" walks finished, "<<none<<" have no way over the floor, "<<n1(metres,0)<<" m on foot\n";
 return !shut&&good;
}
#define WALK(id,a,b,text) const bool id=add({.name="chapter-walk-" text,.summary="Rooms " #a "-" #b " walked from every way in to every way out with the player's keys",.needsGpu=false,.standalone=[]{return walk(a,b,"chapter-walk-" text);}})
WALK(one,68,76,"1");WALK(two,77,86,"2");WALK(three,87,97,"3");WALK(four,98,109,"4");WALK(five,180,192,"5");WALK(six,193,204,"6");
WALK(firstWalk1,0,8,"c1-1");
WALK(firstWalk2,9,16,"c1-2");
WALK(firstWalk3,17,24,"c1-3");
WALK(firstWalk4,25,32,"c1-4");
WALK(firstWalk5,33,40,"c1-5");
WALK(firstWalk6,41,49,"c1-6");
WALK(firstWalk7,50,58,"c1-7");
WALK(firstWalk8,59,67,"c1-8");
#undef WALK
// Holes. From everywhere a person can stand, with the doors open, look round, up and down, and count what nobody drew.
// void-N.txt has a line a hole, the worst first; void-LEVEL-n.png is it in pink and as the player gets it.
struct Hole {Vec2 eye{};float z=0,tall=1.42f,yaw=0,pitch=0;int pixels=0,views=0;Point3 at{};};
bool holes(int first,int last,const char* name,bool shut=false){
 constexpr int W=480,H=270;std::ofstream o(std::string(name)+".txt");std::vector<int> rooms;for(int i=first>=68?67:0;i<=109;++i)rooms.push_back(i);for(int i=180;i<=204;++i)rooms.push_back(i);
 auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware()){o<<"FAIL no card to draw it with\n";return false;}r->setEnvironmentInspection(true);const float lens=std::tan(37.5f*kPi/180);int total=0,bad=0;
 const auto pink=[](std::uint32_t c){const int red=int(c>>16&255),green=int(c>>8&255),blue=int(c&255);return std::min(red,blue)>140&&std::min(red,blue)-green>90;};
 for(int level:rooms){if(level<first||level>last||(level==67&&first>=68))continue;
  const auto clock=[]{return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();};const double began=clock();
  const auto tick=[&](const char* what){if(std::getenv("RM_TICKS")){o<<"    "<<what<<" done at "<<n1(clock()-began)<<" s\n";o.flush();}};
  Game g;g.setDeveloperMode(true);LabAccess::loadLevel(g,level);tick("load");World& w=LabAccess::world(g);auto ways=waysOut(g,level,rooms);tick("the ways");
  for(int i=0;i<int(w.doors().size());++i)w.openDoor(i);w.updateDoors(4);
  std::map<Key,Step> stand;for(const auto& way:ways){auto f=flood(g,w,way.in,way.z,{},true);if(f.seen.size()<40)continue;for(const auto& [k,v]:f.seen)stand.try_emplace(k,v.second);}
  std::vector<Step> eyes;for(const auto& [_,s]:stand){bool near_=false;for(const auto& e:eyes)near_|=length(e.at-s.at)<2.4f&&std::fabs(e.z-s.z)<1.2f;if(!near_)eyes.push_back(s);}
  // Doors shut: the room behind is not loaded, so whatever shows round the frame is nothing at all. Go and stand at each of them.
  if(shut){for(const auto& d:w.doors()){const Vec2 mid=d.centre();std::vector<Step> by;for(const auto& [_,s]:stand){const float off=length(s.at-mid);if(off<.6f||off>1.1f||std::fabs(s.z-w.floorHeight(mid.x,mid.y)-d.z)>.6f)continue;bool near_=false;for(const auto& e:by)near_|=length(e.at-s.at)<1.f;if(!near_)by.push_back(s);}
     eyes.insert(eyes.end(),by.begin(),by.end());}LabAccess::loadLevel(g,level);}
  // Colour only: no lamps, no probes, no post. What is there is there in the dark as well.
  tick("the walk over the floor");
  const auto plain=[](bool on){GpuRenderer::nothingIsPink=on;SoftwareRenderer::setLightProbes(!on);SoftwareRenderer::setPostProcessing(!on);SoftwareRenderer::setDetailLayer(1);};
  LabAccess::resetRenderer(*r);plain(true);
  // And a look at the sky from over the roof, where there is nothing: if that is not pink, no clean bill of health below means anything.
  if(!eyes.empty()){LabAccess::setCamera(g,{12,12},40,0,48*kPi/180*140);r->render(g);int all=0;for(int s=0;s<W*H;++s)all+=pink(r->pixels()[s]);if(std::getenv("RM_TICKS")){savePng("over.png",Image::of(r->pixels(),W,H));o<<std::hex<<r->pixels()[W*20+20]<<std::dec<<"\n";}if(all<W*H/2){o<<level<<": BLIND, nothing over the roof comes out at "<<all*100/(W*H)<<"% pink\n";++total;}}
  if(!eyes.empty())for(int i=0;i<12;++i){LabAccess::setCamera(g,eyes[0].at,eyes[0].z,float(i)*.6f,0);r->render(g);}
  tick("first pictures");std::vector<Hole> found;
  // In a duct you are on your belly. A standing eye would be up through its lid, looking at the back of the map.
  for(const auto& e:eyes)for(int v=0;v<14;++v){const float tall=w.fits(e.at.x,e.at.y,e.z+.02f,1.6f)?1.42f:w.fits(e.at.x,e.at.y,e.z+.02f,1.05f)?.92f:.42f;if(&e<&eyes[0]+3)tick("a look");const float pitch=v<6?0.f:v<10?-48.f:48.f,yaw=v<6?float(v)*kPi/3:(float(v%4)+.5f)*kPi*.5f;LabAccess::setCamera(g,e.at,e.z+tall-1.42f,yaw,pitch*kPi/180*140);if(!v)for(int k=0;k<3;++k)LabAccess::streaming(g);r->render(g);
    // The biggest patch of it, and what the middle of that patch is pointing at.
    const auto* px=r->pixels();std::vector<char> seen(size_t(W*H));int most=0;float mx=0,my=0;
    for(int s=0;s<W*H;++s)if(!seen[size_t(s)]&&pink(px[s])){std::vector<int> q{s};seen[size_t(s)]=1;double sx=0,sy=0;for(size_t k=0;k<q.size();++k){const int x=q[k]%W,y=q[k]/W;sx+=x;sy+=y;for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx){const int a=x+dx,b=y+dy;if(a<0||b<0||a>=W||b>=H)continue;const int n=b*W+a;if(!seen[size_t(n)]&&pink(px[n])){seen[size_t(n)]=1;q.push_back(n);}}}
      if(int(q.size())>most){most=int(q.size());const int m=q[q.size()/2];mx=float(m%W);my=float(m/W);const float cx=float(sx/double(q.size())),cy=float(sy/double(q.size()));if(pink(px[int(cy)*W+int(cx)]))mx=cx,my=cy;}}
    if(most<8)continue;
    const float rx=(mx+.5f-W*.5f)/(W*.5f)*lens,ry=(H*.5f-my-.5f)/(W*.5f)*lens,p=pitch*kPi/180,f=std::cos(p)-ry*std::sin(p),up=std::sin(p)+ry*std::cos(p);
    const Vec2 flat{std::cos(yaw)*f-std::sin(yaw)*rx,std::sin(yaw)*f+std::cos(yaw)*rx};const float eye=e.z+tall;float t=.2f;for(;t<40;t+=.1f){const Vec2 a=e.at+flat*t;const float h=eye+up*t;if(a.x<0||a.y<0||a.x>24||a.y>24||!w.rayClear(e.at,eye,a,h,false,false))break;}
    const Point3 at{e.at.x+flat.x*t,e.at.y+flat.y*t,eye+up*t};bool had=false;for(auto& hole:found)if(std::hypot(hole.at.x-at.x,hole.at.y-at.y,hole.at.z-at.z)<1.2f){had=true;++hole.views;if(most>hole.pixels){hole.pixels=most;hole.eye=e.at;hole.z=e.z;hole.tall=tall;hole.yaw=yaw;hole.pitch=pitch;hole.at=at;}break;}
    if(!had)found.push_back({e.at,e.z,tall,yaw,pitch,most,1,at});}
  // Three rooms in a line are loaded, not four. A small dark doorway at the far end of the third is the price of the frame rate.
  const size_t all=found.size();std::erase_if(found,[](const Hole& h){const bool edge=h.at.x<.4f||h.at.y<.4f||h.at.x>23.6f||h.at.y>23.6f;return h.pixels<(edge?400:120)&&h.pitch==0;});const size_t far_=all-found.size();
  std::sort(found.begin(),found.end(),[](const Hole& a,const Hole& b){return a.pixels>b.pixels;});total+=int(found.size());bad+=!found.empty();
  o<<level<<": "<<eyes.size()<<" places stood in, "<<found.size()<<" holes, "<<far_<<" far doorways ("<<n1(clock()-began)<<" s)\n";
  for(size_t i=0;i<found.size();++i){const auto& h=found[i];char b[220];std::snprintf(b,sizeof b,"  %d.%d  %d px, %d views, at %.1f %.1f %.1f, from %.1f %.1f %.1f yaw %.0f pitch %.0f\n",level,int(i),h.pixels,h.views,h.at.x,h.at.y,h.at.z,h.eye.x,h.eye.y,h.z,h.yaw*180/kPi,h.pitch);o<<b;}
  if(!found.empty()){
   for(size_t i=0;i<std::min<size_t>(found.size(),6);++i){const auto& h=found[i];LabAccess::setCamera(g,h.eye,h.z+h.tall-1.42f,h.yaw,h.pitch*kPi/180*140);LabAccess::streaming(g);Image out(W*2,H);
    for(int side=0;side<2;++side){plain(!side);for(int k=0;k<4;++k)r->render(g);const auto* p=r->pixels();for(int y=0;y<H;++y)for(int x=0;x<W;++x)out.at(side*W+x,y)=p[y*W+x];}
    savePng((shut?"shut-":"void-")+std::to_string(level)+"-"+std::to_string(i)+".png",out);}}
  plain(false);o.flush();}
 o<<(total?"FAIL ":"PASS ")<<total<<" holes in "<<bad<<" rooms\n";return !total;
}
// The tour: a handful of pictures a room, from places a person can stand, picked so that between them every prop has been
// looked at from nearby. For judging with eyes, which is the only instrument that knows a bad room when it sees one.
bool tour(int first,int last,const char* name){
 constexpr int W=960,H=540,Views=6;std::ofstream o(std::string(name)+".txt");std::vector<int> rooms;for(int i=first>=68?67:0;i<=109;++i)rooms.push_back(i);for(int i=180;i<=204;++i)rooms.push_back(i);
 auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware()){o<<"FAIL no card to draw it with\n";return false;}r->setEnvironmentInspection(true);int made=0;
 for(int level:rooms){if(level<first||level>last||(level==67&&first>=68))continue;
  Game g;g.setDeveloperMode(true);LabAccess::loadLevel(g,level);World& w=LabAccess::world(g);auto ways=waysOut(g,level,rooms);
  for(int i=0;i<int(w.doors().size());++i)w.openDoor(i);w.updateDoors(4);
  std::map<Key,Step> stand;for(const auto& way:ways){auto f=flood(g,w,way.in,way.z,{},true);if(f.seen.size()<40)continue;for(const auto& [k,v]:f.seen)stand.try_emplace(k,v.second);}
  std::vector<Step> eyes;for(const auto& [_,s]:stand){if(!w.fits(s.at.x,s.at.y,s.z+.02f,1.6f))continue;bool near_=false;for(const auto& e:eyes)near_|=length(e.at-s.at)<1.8f&&std::fabs(e.z-s.z)<1.2f;if(!near_)eyes.push_back(s);}
  struct Seen {Vec2 at;float z;};std::vector<Seen> things;for(const auto& f:w.fixtures())things.push_back({f.position,w.floorHeight(f.position.x,f.position.y)+f.base+f.height*.6f});
  // Who sees what, once. Six views out of the same spots don't need it worked out six times.
  std::vector<std::vector<int>> sees(eyes.size());
  for(size_t e=0;e<eyes.size();++e)for(size_t i=0;i<things.size();++i){const Vec2 d=things[i].at-eyes[e].at;const float off=length(d);
   if(off>=1.4f&&off<=9&&std::fabs(things[i].z-eyes[e].z-1.42f)<=off*.38f&&w.rayClear(eyes[e].at,eyes[e].z+1.42f,things[i].at-d*(.5f/off),things[i].z,false,false))sees[e].push_back(int(i));}
  std::vector<char> done(things.size(),0);LabAccess::resetRenderer(*r);
  for(int v=0;v<Views;++v){int best=0;Step from{};float look=0;std::vector<int> gets;
   for(size_t s=0;s<eyes.size();++s)for(int a=0;a<12;++a){const auto& e=eyes[s];const float yaw=float(a)*kPi/6;const Vec2 ahead{std::cos(yaw),std::sin(yaw)};std::vector<int> got;
    for(int i:sees[s]){if(done[size_t(i)])continue;const Vec2 d=things[size_t(i)].at-e.at;if(dot(d,ahead)>=length(d)*.84f)got.push_back(i);}
    if(int(got.size())>best){best=int(got.size());from=e;look=yaw;gets=std::move(got);}}
   if(!best)break;for(int i:gets)done[size_t(i)]=1;
   LabAccess::setCamera(g,from.at,from.z,look,-3*kPi/180*140);LabAccess::streaming(g);for(int k=0;k<14;++k)r->render(g);
   savePng("tour-"+std::to_string(level)+"-"+std::to_string(v)+".png",Image::of(r->pixels(),W,H));++made;
   char b[160];std::snprintf(b,sizeof b,"%d.%d from %.1f %.1f %.1f yaw %.0f, %d new things\n",level,v,from.at.x,from.at.y,from.z,look*180/kPi,best);o<<b;}
  int missed=0;for(char d:done)missed+=!d;o<<level<<": "<<things.size()<<" things, "<<missed<<" not seen in these\n";o.flush();}
 o<<"PASS "<<made<<" pictures\n";return made>0;
}
#define TOUR(id,a,b,text) const bool id=add({.name="tour-" text,.summary="Pictures of rooms " #a "-" #b ", for a person to judge",.needsGpu=true,.standalone=[]{return tour(a,b,"tour-" text);}})
TOUR(t1,68,75,"1");TOUR(t2,76,84,"2");TOUR(t3,85,93,"3");TOUR(t4,94,101,"4");TOUR(t5,102,109,"5");TOUR(t6,182,187,"6");TOUR(t7,188,193,"7");TOUR(t8,194,203,"8");TOUR(t9,204,204,"9");TOUR(t10,180,181,"10");
TOUR(firstTour1,0,8,"c1-1");
TOUR(firstTour2,9,16,"c1-2");
TOUR(firstTour3,17,24,"c1-3");
TOUR(firstTour4,25,32,"c1-4");
TOUR(firstTour5,33,40,"c1-5");
TOUR(firstTour6,41,49,"c1-6");
TOUR(firstTour7,50,58,"c1-7");
TOUR(firstTour8,59,67,"c1-8");
#undef TOUR
#define HOLES(id,a,b,text) const bool id=add({.name="void-" text,.summary="Rooms " #a "-" #b ": every place a person can stand, looking for what nobody drew",.needsGpu=true,.standalone=[]{return holes(a,b,"void-" text);}})
HOLES(h0,188,188,"one");HOLES(h1,68,73,"1");HOLES(h2,74,79,"2");HOLES(h3,80,86,"3");HOLES(h4,87,93,"4");HOLES(h5,94,100,"5");HOLES(h6,101,109,"6");HOLES(h7,182,185,"7");HOLES(h8,186,189,"8");HOLES(h9,190,191,"9");HOLES(h10,192,193,"10");HOLES(h11,194,197,"11");HOLES(h12,198,203,"12");HOLES(h13,180,181,"13");HOLES(h14,204,204,"14");
HOLES(firstVoid1,0,8,"c1-1");
HOLES(firstVoid2,9,16,"c1-2");
HOLES(firstVoid3,17,24,"c1-3");
HOLES(firstVoid4,25,32,"c1-4");
HOLES(firstVoid5,33,40,"c1-5");
HOLES(firstVoid6,41,49,"c1-6");
HOLES(firstVoid7,50,58,"c1-7");
HOLES(firstVoid8,59,67,"c1-8");
#undef HOLES
#define HOLES(id,a,b,text) const bool id=add({.name="shut-" text,.summary="Rooms " #a "-" #b " with every door shut: cracks round the frames, with nothing loaded behind them",.needsGpu=true,.standalone=[]{return holes(a,b,"shut-" text,true);}})
HOLES(s1,68,73,"1");HOLES(s2,74,79,"2");HOLES(s3,80,86,"3");HOLES(s4,87,93,"4");HOLES(s5,94,100,"5");HOLES(s6,101,109,"6");HOLES(s7,182,185,"7");HOLES(s8,186,189,"8");HOLES(s9,190,191,"9");HOLES(s10,192,193,"10");HOLES(s11,194,197,"11");HOLES(s12,198,203,"12");HOLES(s13,180,181,"13");HOLES(s14,204,204,"14");
HOLES(firstShut1,0,8,"c1-1");
HOLES(firstShut2,9,16,"c1-2");
HOLES(firstShut3,17,24,"c1-3");
HOLES(firstShut4,25,32,"c1-4");
HOLES(firstShut5,33,40,"c1-5");
HOLES(firstShut6,41,49,"c1-6");
HOLES(firstShut7,50,58,"c1-7");
HOLES(firstShut8,59,67,"c1-8");
#undef HOLES
}
}
