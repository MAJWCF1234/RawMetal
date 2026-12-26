// Do his feet stay where he puts them (world/BipedWalker.h, game/Stride.cpp, renderer/Limber.cpp)?
//
// foot-slide: every body walked straight, round a corner, sideways, backwards, crouched, up stairs, on the spot and to a
// halt, and the sole of the mesh as it is drawn measured from the moment it is down to the moment it leaves. The old way
// beside it. foot-slide.txt.
// foot-slide-game: the same in the game, on a guard, a member of staff, a man on rails and a guest's guard.
// foot-film: the old way and the new, side by side, as frames for a video (foot-film/*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/Balance.h"
#include "game/EngineRegressionScene.h"
#include "game/Stride.h"
#include "renderer/ClaireOutside.h"
#include "renderer/Limber.h"
#include "vr/VrRuntime.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n1(double v,int d=1){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
struct Moment {Vec2 at{};float z=0,yaw=0;bool going=true;};
struct Slide {float worst=0,sum=0;int steps=0,crossed=0;float deepest=0,highest=0,cost=0;int frames=0;float jerk=0;int planted=0,off=0;float sag=0,air=0,meanSag=0,tiptoe=0,stray=0;int free=0;float hover()const{return planted?100.f*float(off)/float(planted):0;}float mean()const{return steps?sum/float(steps):0;}};
struct Body {int id=0;Mesh* mesh=nullptr;const limber::Skin* skin=nullptr;bool centred=false;float height=1.75f;ActorVisual visual{};};
// One man down one path. `clip`: the walk he walks it in; `stand`: how he stands; `pose`: the clip the rest of him is in.
Slide along(const Body& b,int clip,int stand,int pose,const std::function<Moment(float)>& path,float seconds,float hz,bool walker,const biped::Ground& ground){
 Slide s;biped::Walker w;const float dt=1/hz;const auto* g=biped::gaitOf(b.id,clip);if(!g){s.worst=9;return s;}
 const float tall=b.mesh->maximum.y-b.mesh->minimum.y,scale=b.height/tall;const Point3 c=b.centred?(b.mesh->minimum+b.mesh->maximum)*.5f:Point3{0,b.mesh->minimum.y,0};
 float phase=0,walk=0;std::array<bool,2> down{};std::array<Vec2,2> since{};std::array<float,2> gone{};Vec2 last=path(0).at;float lastDrop=0,sag=0;
 for(int n=0;float(n)*dt<seconds;++n){const Moment m=path(float(n)*dt);const Vec2 v=(m.at-last)*(1/dt);last=m.at;const float speed=length(v);const bool going=m.going&&speed>.01f;
  float cadence=0;if(going){const float full=clip>=7&&clip<=10?1.7f:2.44f;cadence=b.id>=biped::PlayerFirst?speed/full*(walker?1+(std::max(1.f,full/(biped::longestCycle(*g)*b.height*w.shorter()))-1)*w.care:1):walker?stride::rate(b.visual,v,m.yaw):speed*1.1f;}   // (a player's is the footsteps' and always was: Movement.cpp)
  if(going&&walk<=0&&walker&&w.ready){const int k=dot(w.foot[0].at-w.foot[1].at,v)<=0?0:1;phase=biped::share(cadence<0?g->foot[size_t(k)].on-.01f:g->foot[size_t(k)].off+.01f);}
  phase=biped::share(phase+cadence*dt);walk=std::clamp(walk+(going?dt:-dt)*6.5f,0.f,1.f);
  biped::Input in;in.root=m.at;in.z=m.z;in.yaw=m.yaw;in.height=b.height;in.gait=going?g:nullptr;in.phase=phase;in.cadence=cadence;in.stand=biped::standOf(b.id,stand);in.held=b.id<biped::PlayerFirst&&stand==5;
  if(walker){const auto began=std::chrono::steady_clock::now();w.update(in,dt,ground);s.cost+=std::chrono::duration<float,std::micro>(std::chrono::steady_clock::now()-began).count();++s.frames;}
  // The rest of him, as Scene3D has it.
  if(pose!=clip)b.mesh->poseCreature(pose,0);else b.mesh->poseCreatureBlend(stand,0,clip,phase,walker?std::max(1e-4f,walk*walk*(3-2*walk)):going?1.f:1e-4f);
  auto& tri=b.mesh->triangles;const auto toMesh=[&](Point3 p){const Vec2 d=Vec2{p.x,p.y}-m.at;return Point3{dot(d,biped::rightOf(m.yaw))/scale+c.x,(p.z-m.z)/scale+b.mesh->minimum.y,dot(d,biped::aheadOf(m.yaw))/scale+c.z};};
  const auto toWorld=[&](Point3 p){p=p-Point3{c.x,b.mesh->minimum.y,c.z};const Vec2 q=m.at+biped::rightOf(m.yaw)*(p.x*scale)+biped::aheadOf(m.yaw)*(p.z*scale);return Point3{q.x,q.y,m.z+p.y*scale};};
  if(walker){std::array<Point3,2> foot;balance::Pose p;p.stretch=true;p.base={1,1};p.footHold=w.keep;p.hips=Vec2{dot(w.sway,biped::rightOf(m.yaw)),dot(w.sway,biped::aheadOf(m.yaw))}*(1/scale);p.twist=w.twist;p.sank=sag;p.give=n?1.8f*dt/scale:1e9f;for(int k=0;k<2;++k){const auto& f=w.foot[size_t(k)];foot[size_t(k)]=toMesh({f.at.x,f.at.y,f.z+f.lift});p.turned[size_t(k)]=biped::turnOf(f.yaw-m.yaw);p.down[size_t(k)]=f.planted();p.level[size_t(k)]=f.level;}
   const auto still=tri;const auto bent=limber::plant(*b.skin,tri,p,foot,(m.z-w.body+w.dip)/scale);sag=bent.sag;
   // Given back, he is the clip again, to the millimetre.
   if(float(n)*dt>1.6f&&w.keep[0]+w.keep[1]<=0&&w.busy<=0){++s.free;if(w.care<.001f)for(size_t i=0;i<tri.size();i+=7)s.stray=std::max(s.stray,[](Point3 d){return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}(tri[i].v[0].p-still[i].v[0].p)*scale);}s.meanSag+=sag*scale;if(sag*scale>s.sag){s.sag=sag*scale;}{balance::Pose q=p;q.sank=0;q.give=1e9f;for(int k=0;k<2;++k)if(!p.down[size_t(k)])q.footHold[size_t(k)]=0;auto t2=still;s.air=std::max(s.air,limber::plant(*b.skin,t2,q,foot,(m.z-w.body+w.dip)/scale).sag*scale);}if(b.id>=biped::PlayerFirst)for(int k=0;k<2;++k)w.tired[size_t(k)]=w.keep[size_t(k)]>.9f&&bent.lacking[size_t(k)]*scale>.012f;const float sunk=bent.sunk*scale;const float hips=m.z-sunk;if(n>3)s.jerk=std::max(s.jerk,std::fabs(hips-lastDrop)*hz);lastDrop=hips;if((w.landed[0]||w.landed[1])&&w.foot[0].planted()&&w.foot[1].planted()){const float gap=dot(w.foot[1].at-w.foot[0].at,biped::rightOf(m.yaw+w.twist)),his=(in.stand->x[1]-in.stand->x[0])*b.height;if(n>int(hz*.3f)&&gap<std::min(-.04f,his-.03f))++s.crossed;}}
  std::array<Point3,2> sole;for(int k=0;k<2;++k){sole[size_t(k)]=toWorld(limber::footbase(*b.skin,tri,k));
   const auto& G=g->foot[size_t(k)];const bool on=walker?w.foot[size_t(k)].planted()&&w.keep[size_t(k)]>.95f:!going||biped::share(phase-G.off)>=biped::share(G.on-G.off);
   const Vec2 at{sole[size_t(k)].x,sole[size_t(k)].y};if(on){if(!down[size_t(k)]){since[size_t(k)]=at;gone[size_t(k)]=0;}gone[size_t(k)]=std::max(gone[size_t(k)],length(at-since[size_t(k)]));
     const Vec2 toe=biped::aheadOf(m.yaw)*(.045f*b.height);const float up=sole[size_t(k)].z+.1f,over=sole[size_t(k)].z-std::max(ground(at+toe,up),ground(at-toe,up));s.deepest=std::max(s.deepest,-over);s.highest=std::max(s.highest,over);++s.planted;s.off+=std::fabs(over)>.03f;
     // Nobody stands on his toes with that leg out in front of him. (The players' hips are a good way in front of their middles.)
     if(walker&&w.foot[size_t(k)].down>.18f){const Vec2 d=w.foot[size_t(k)].at-m.at;const float ahead=speed>.1f?dot(d,v)/speed:0;if(ahead>(b.id>=biped::PlayerFirst?.3f:.1f))s.tiptoe=std::max(s.tiptoe,limber::pitch(*b.skin,tri,k));}}
   if(!on&&down[size_t(k)]&&n>int(hz*.3f)){s.worst=std::max(s.worst,gone[size_t(k)]);s.sum+=gone[size_t(k)];++s.steps;}down[size_t(k)]=on;}
 }
 if(s.frames)s.cost/=float(s.frames);return s;}
bool slides(){
 std::ofstream o("foot-slide.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 auto r=std::make_unique<SoftwareRenderer>(160,90);std::vector<Body> men;
 for(int i:{0,2,6,8,10}){auto& mesh=LabAccess::humanMesh(*r,i);men.push_back({i,&mesh,&limber::skinOf(i<6?i:-1-(i-6),LabAccess::humanParts(*r,i),mesh.bindTriangles()),false,1.75f,i==0?ActorVisual::Worker:i==2?ActorVisual(int(ActorVisual::Scientist)+1):i==6?ActorVisual::Cleanup:i==8?ActorVisual(int(ActorVisual::Cleanup)+2):ActorVisual(int(ActorVisual::Cleanup)+4)});if(stride::body(men.back().visual)!=i)o<<"FAIL that is not body "<<i<<" but "<<stride::body(men.back().visual)<<'\n';}
 for(int c:{0,1,2}){auto& b=r->playerBody(c);men.push_back({biped::PlayerFirst+c,b.mesh,&limber::skinOfPlayer(c,b.mesh->bindTriangles()),true,1.7f,{}});}
 const biped::Ground flat=[](Vec2,float){return 0.f;};const biped::Ground stairs=[](Vec2 p,float from){const float h=std::clamp(std::floor((p.y-1.5f)/.3f)+1,0.f,10.f)*.17f;return std::min(h,std::max(0.f,std::floor(from/.17f+1e-3f)*.17f));};
 struct Case {const char* name;std::function<Moment(float)> path;float seconds;bool crouch=false;bool steps=false;float most=.02f;};
 const std::vector<Case> cases{
  {"straight, 1.4 m/s",[](float t){return Moment{{0,1.4f*t},0,0};},5},{"hurrying, 2.5 m/s",[](float t){return Moment{{0,2.5f*t},0,0};},4,false,false,.02f},{"dawdling, 0.5 m/s",[](float t){return Moment{{0,.5f*t},0,0};},6},
  {"round a corner",[](float t){const float d=1.4f*t,bend=2;if(d<bend)return Moment{{0,d},0,0};const float a=std::min((d-bend)/.7f,kPi*.5f),past=std::max(0.f,d-bend-.7f*kPi*.5f);return Moment{{.7f*(1-std::cos(a))+past,bend+.7f*std::sin(a)},0,a};},5},
  {"a corner taken square",[](float t){const float d=1.4f*t;const float turn=std::clamp((d-2)/1.4f*6,0.f,kPi*.5f);return Moment{d<2?Vec2{0,d}:Vec2{d-2,2},0,turn};},5},
  {"sideways",[](float t){return Moment{{1.2f*t,0},0,0};},5},{"backwards",[](float t){return Moment{{0,-1.2f*t},0,0};},5},{"crouched",[](float t){return Moment{{0,.77f*t},0,0};},5,true},
  {"upstairs",[&](float t){const float y=1.2f*t;return Moment{{0,y},stairs({0,y+.12f},99),0};},4,false,true,.03f},{"downstairs",[&](float t){const float y=5.5f-1.2f*t;return Moment{{0,y},stairs({0,y+.12f},99),kPi};},4,false,true,.03f},
  {"turning on the spot",[](float t){return Moment{{0,0},0,1.6f*t,false};},5},{"stop and start",[](float t){const float f=std::fmod(t,2.f);return Moment{{0,1.4f*(std::floor(t*.5f)*1.2f+std::min(f,1.2f))},0,0,f<1.2f};},8}};
 o<<"How far a foot that is down goes before it is picked up: the old way, then the new (mean / worst, cm)\n";
 std::vector<float> oldMean(cases.size()),newMean(cases.size());float cost=0;int n=0;
 for(size_t c=0;c<cases.size();++c){const auto& q=cases[c];float worst=0,mean=0,hover=0,jerk=0,tiptoe=0;int crossed=0;std::string who;o<<q.name<<'\n';
  for(const auto& b:men){const bool player=b.id>=biped::PlayerFirst;int clip=player?int(ClaireOutside::Walk):1,stand=0,pose=clip;if(q.crouch){if(player){clip=pose=ClaireOutside::CrouchWalk;stand=ClaireOutside::CrouchIdle;}else if(b.id>=biped::CleanupFirst){stand=pose=5;}else continue;}
   if(player&&q.name==std::string("sideways"))clip=pose=17;if(player&&q.name==std::string("backwards"))clip=pose=16;if(player&&q.name[0]=='h')clip=pose=ClaireOutside::RunForward;
   const auto was=along(b,clip,stand,pose,q.path,q.seconds,60,false,q.steps?stairs:flat),is=along(b,clip,stand,pose,q.path,q.seconds,60,true,q.steps?stairs:flat);
   o<<"   body "<<b.id<<": "<<n1(was.mean()*100)<<" / "<<n1(was.worst*100)<<"  ->  "<<n1(is.mean()*100)<<" / "<<n1(is.worst*100)<<"   ("<<is.steps<<" steps, crossed "<<is.crossed<<", under the floor "<<n1(is.deepest*100)<<", over it "<<n1(is.highest*100)<<", off it by 3 cm or more "<<n1(is.hover())<<"% of the time, sagging "<<n1(is.sag*100)<<" (mean "<<n1(is.meanSag/float(std::max(1,is.frames))*100)<<", for planted feet alone "<<n1(is.air*100)<<"), on tiptoe "<<n1(is.tiptoe*57.3f,0)<<", hips "<<n1(is.jerk,2)<<" m/s, the clip's own "<<n1(is.frames?100.f*float(is.free)/float(is.frames):0,0)<<"% of the time)\n";
   if(q.name[0]=='s'&&q.name[2]=='r'||q.name[0]=='h')check(is.free>is.frames/3&&is.stray<.002f,"   and walking along he is the animator's ("+n1(is.stray*1000)+" mm out)");
   oldMean[c]+=was.mean();newMean[c]+=is.mean();if(is.worst>worst){worst=is.worst;who=std::to_string(b.id);}mean=std::max(mean,is.mean());hover=std::max(hover,is.hover());jerk=std::max(jerk,is.jerk);tiptoe=std::max(tiptoe,is.tiptoe);crossed=std::max(crossed,is.crossed);cost+=is.cost;++n;}
  check(mean<=q.most&&worst<=.09f,std::string(q.name)+": a foot that is down stays down: "+n1(mean*100)+" cm a step at the most, never more than "+n1(worst*100)+(who.empty()?"":" (body "+who+")"));check(tiptoe<.6f||q.steps,std::string(q.name)+": and not on his toes with it out in front ("+n1(tiptoe*57.3f,0)+" degrees)");check(crossed<=2,std::string(q.name)+": nobody plaits his legs ("+std::to_string(crossed)+" times)");check(hover<(q.steps?25.f:8.f),std::string(q.name)+": on the floor, not in it or over it (off it "+n1(hover)+"% of the time)");check(jerk<(q.steps?3.5f:2.6f),std::string(q.name)+": his hips do not drop out from under him ("+n1(jerk,2)+" m/s)");}
 for(float hz:{30.f,144.f}){const auto a=along(men[2],1,0,1,cases[3].path,5,hz,true,flat);check(a.worst<.03f,"round the corner at "+n1(hz,0)+" frames a second as well ("+n1(a.worst*100)+" cm, "+std::to_string(a.steps)+" steps)");}
 o<<"The walker itself: "<<n1(cost/float(std::max(1,n)),2)<<" microseconds a man a frame\n";
 {auto& b=men[2];b.mesh->poseCreature(1,.3f);const auto keep=b.mesh->triangles;std::array<Point3,2> f{limber::footbase(*b.skin,keep,0),limber::footbase(*b.skin,keep,1)};const auto t0=std::chrono::steady_clock::now();for(int i=0;i<200;++i){b.mesh->triangles=keep;balance::Pose p;p.stretch=true;p.base=p.footHold={1,1};p.turned={.1f,.1f};p.twist=.1f;limber::plant(*b.skin,b.mesh->triangles,p,f,.01f);}const float us=std::chrono::duration<float,std::micro>(std::chrono::steady_clock::now()-t0).count()/200;o<<"Bending "<<keep.size()<<" faces to it: "<<n1(us)<<" microseconds\n";}
 return ok;}
// A yard with a pillar to walk round; he goes round it for ever.
std::unique_ptr<Game> yard(bool lights,ActorVisual visual,ActorAiMode mode=ActorAiMode::Guard){auto m=regression::room();m->definition.playerStart={3,3};if(lights)for(Vec2 at:{Vec2{9,9},Vec2{15,9},Vec2{12,15}})m->lights.push_back({at,2.9f,WorldLightMount::Ceiling,0,3.4f,14});
 m->structures.push_back({11,11,13,13,0,1.1f});if(lights)for(int i=0;i<13;++i){const float q=8+float(i)*.6f;m->structures.push_back({q,8,q+.03f,16,0,.004f});m->structures.push_back({8,q,16,q+.03f,0,.004f});}auto a=regression::guard({10,10},{10,10});a.visual=visual;a.scale=1.75f;a.ai.mode=mode;a.ai.patrol={{{10,14},0,0},{{14,14},0,0},{{14,10},0,0},{{10,10},0,0}};m->actorTracks.push_back(a);
 // And one on rails, up and down the far side.
 ActorTrack t;t.timerState=stateId("reg_guard_clock");t.scale=1.75f;t.visual=ActorVisual::Scientist;t.keys={{0,{7,17},0,kPi*.5f,1},{6000,{15,17},0,kPi*.5f,1}};m->actorTracks.push_back(t);
 auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::player(*g).pos={3,3};LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::clutter(*g).clear();return g;}
bool inGame(){
 std::ofstream o("foot-slide-game.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 for(auto visual:{ActorVisual::Cleanup,ActorVisual::Scientist}){auto g=yard(false,visual);std::array<bool,2> down{},trod{};std::array<Vec2,2> at{};float worst=0,walked=0;int steps=0,heard=0;Vec2 was=g->npcActors()[0].pose.position;bool legs=true;
  for(int i=0;i<60*14;++i){LabAccess::player(*g).pos={3,3};g->update({},1/60.f);for(const auto& s:g->sounds())heard+=s.radius==17;const auto& n=g->npcActors()[0];walked+=length(n.pose.position-was);was=n.pose.position;const auto* L=g->npcLegs(stride::minded(0));legs&=i<3||L!=nullptr;if(!L)continue;
   for(int k=0;k<2;++k){const auto& f=L->pose.foot[size_t(k)];const bool on=L->down[size_t(k)]&&L->pose.footHold[size_t(k)]>.95f;const Vec2 p{f.x,f.y};if(on&&down[size_t(k)])worst=std::max(worst,length(p-at[size_t(k)]));if(on&&!down[size_t(k)])at[size_t(k)]=p;down[size_t(k)]=on;steps+=L->down[size_t(k)]&&!trod[size_t(k)];trod[size_t(k)]=L->down[size_t(k)];}}
  o<<"  walked "<<n1(walked)<<" m in "<<steps<<" steps, "<<heard<<" heard\n";check(legs,"he has legs the whole way");check(walked>8&&steps>8,"he goes round the pillar");check(worst<.03f,"and no foot that is down moves ("+n1(worst*100)+" cm)");check(heard<=steps+4&&heard>=steps*2/5,"his steps are heard as they land");
  // Saved in the middle of a stride and picked up again.
  const auto save=LabAccess::encodeSave(*g);auto back=yard(false,visual);check(LabAccess::decodeSave(*back,save),"a save made in mid stride loads");for(int i=0;i<30;++i)back->update({},1/60.f);check(back->npcLegs(stride::minded(0))!=nullptr,"and he has his legs again");}
 return ok;}
bool film(){
 std::filesystem::create_directories("foot-film");auto r=std::make_unique<SoftwareRenderer>(960,1080);if(!r->enableHardware())return false;r->setEnvironmentInspection(true);std::vector<std::unique_ptr<Game>> g;std::vector<Vec2> eye;
 for(int side=0;side<2;++side)g.push_back(yard(true,ActorVisual::Cleanup));
 // (RM_FILM=1/3: the first third of it, for doing the thirds at once)
 int part=1,of=1;if(const char* e=std::getenv("RM_FILM"))std::sscanf(e,"%d/%d",&part,&of);const int frames=14*30;
 for(int frame=0;frame<frames*part/of;++frame){Image out(1920,1080);for(int side=0;side<2;++side){stride::Enabled=side==1;auto& G=*g[size_t(side)];LabAccess::resetRenderer(*r);
   for(int i=0;i<2;++i){LabAccess::player(G).pos={3,3};G.update({},1/60.f);}
   if(frame<frames*(part-1)/of)continue;
   const Player was=LabAccess::player(G);const Vec2 him=G.npcActors()[0].pose.position,from=him+normalized(him-Vec2{12,12})*3.f;const float z=1.f;LabAccess::setCamera(G,from,z-was.eye,std::atan2(him.y-from.y,him.x-from.x),0);r->render(G);LabAccess::player(G)=was;
   const auto pic=Image::of(r->pixels(),r->width(),r->height());for(int y=0;y<1080;++y)for(int x=0;x<960;++x)out.at(side*960+x,y)=pic.pixels[size_t(y)*960+size_t(x)];drawText(out,side*960+24,24,side?"NOW":"BEFORE",0xffffff);}
  if(frame<frames*(part-1)/of)continue;
  char name[64];std::snprintf(name,sizeof name,"foot-film/%04d.png",frame);savePng(name,out);}
 stride::Enabled=true;return true;}
// The four players, walked past the camera, round a corner, and sideways; and looking down at your own feet.
bool players(){
 auto r=std::make_unique<SoftwareRenderer>(640,480);if(!r->enableHardware())return false;
 const auto sheet=[&](const std::vector<Image>& all,const char* name){const int across=6,down=int(all.size()+across-1)/across;Image out(640*across,480*down);for(size_t i=0;i<all.size();++i)for(int y=0;y<480;++y)for(int x=0;x<640;++x)out.at(int(i%across)*640+x,int(i/across)*480+y)=all[i].pixels[size_t(y)*640+size_t(x)];savePng(name,out);};
 for(int old=0;old<2;++old)for(int take=0;take<3;++take){stride::Enabled=!old;auto g=yard(true,ActorVisual::Cleanup);LabAccess::resetRenderer(*r);r->setEnvironmentInspection(true);auto& them=LabAccess::remotePlayers(*g);std::vector<Image> all;
  for(int i=0;i<4;++i){net::RemotePlayer p;p.slot=std::uint8_t(i+1);p.position={7.6f-float(i)*.2f,8.f+float(i)*.75f,0};p.character=i;p.weapon=i%3;them.push_back(p);}
  for(int f=0;f<96;++f){const float t=float(f)/60;for(auto& p:them){const float a=take==1?std::clamp((t-.7f)/.35f,0.f,1.f)*-kPi*.5f:0;p.velocity=Vec2{std::cos(a),std::sin(a)}*2.4f;p.angle=take==2?-kPi*.5f:a;p.position.x+=p.velocity.x/60;p.position.y+=p.velocity.y/60;}
   const auto keep=them;g->update({},1/60.f);them=keep;const Player was=LabAccess::player(*g);const Vec2 at{keep[0].position.x+.2f,take==1?5.2f:5.4f};LabAccess::setCamera(*g,at,.7f-was.eye,kPi*.5f,-.08f);r->render(*g);LabAccess::player(*g)=was;if(f%8==0||(take==1&&f>40&&f%4==0))all.push_back(Image::of(r->pixels(),640,480));}
  sheet(all,(std::string(old?"old-":"")+(take==0?"players-ahead.png":take==1?"players-corner.png":"players-sideways.png")).c_str());}
 stride::Enabled=true;
 // Your own.
 {auto g=yard(true,ActorVisual::Cleanup);LabAccess::resetRenderer(*r);r->setEnvironmentInspection(false);LabAccess::playerCamera(*g);auto& p=LabAccess::player(*g);p.pos={8,8};p.angle=0;p.pitch=-200;std::vector<Image> all;
  for(int f=0;f<144;++f){InputState in;in.forward=f<60||f>84;in.right=f>84;g->update(in,1/60.f);LabAccess::player(*g).pitch=-200;r->render(*g);if(f%8==0)all.push_back(Image::of(r->pixels(),640,480));}sheet(all,"own-feet.png");}
 // In a headset, about your own room with the stick alone; and then down on your haunches.
 {auto g=yard(true,ActorVisual::Cleanup);LabAccess::resetRenderer(*r);LabAccess::playerCamera(*g);auto& p=LabAccess::player(*g);p.pos={8,8};p.angle=0;p.pitch=0;VrRuntime run;VrRuntime::VrScript pose;InputState in;std::vector<Image> all;float was=0;
  for(int f=0;f<260;++f){const float along=std::clamp((float(f)-60)/80.f,0.f,1.f)*1.1f,down=f<170?0.f:std::min(1.f,float(f-170)/40.f)*.6f;pose.velocity={};pose.grip={false,false};pose.trigger={false,false};pose.headForward={0,-.2f,-1};pose.head={0,1.63f-down,-along};
   for(int s=0;s<2;++s)pose.joints[size_t(s)]=VrRuntime::scriptHand(pose.head+Point3{s?.22f:-.22f,-.55f,-.25f},{0,0,-1},{0,1,0},s==0);
   g->moveVrRoom({along-was,0});was=along;run.script(*g,in,pose,1/60.f);g->update(in,1/60.f);Player look=g->view();look.pos={8.6f,5.6f};look.z=0;look.eye=.8f;look.angle=kPi*.5f;look.pitch=0;r->renderVrScripted(*g,&look);
   if(f>=60&&f%8==0)all.push_back(Image::of(r->pixels(),640,480));}sheet(all,"headset.png");}
 return true;}
const bool playersTube=add({.name="foot-players",.summary="the players' own bodies walking, and looking down at your feet (*.png)",.needsGpu=true,.standalone=players});
const bool slideTube=add({.name="foot-slide",.summary="every body on every sort of path: how far a planted sole moves, old and new (foot-slide.txt)",.needsGpu=true,.standalone=slides});
const bool gameTube=add({.name="foot-slide-game",.summary="the same in the game: guard, staff, steps heard, a save in mid stride",.needsGpu=true,.standalone=inGame});
const bool filmTube=add({.name="foot-film",.summary="the old walk and the new, side by side (foot-film/*.png)",.needsGpu=true,.standalone=film});
}
}
