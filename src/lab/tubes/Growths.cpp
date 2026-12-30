// What grows, moving (renderer/Growths.h).
//
// growths: every model that moves has frames that fit its mesh, holds on to the floor, comes round without a jump (growths.txt).
// growths-film: all of them as strips, calm, then burning (growths-*.png), for eyes.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "game/Growth.h"
#include "renderer/Growths.h"
#include "world/CampaignKit.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
namespace retro::lab {
namespace {
struct Kind {int model;const char* name;};
constexpr Kind Kinds[]={{model::grow_alien_fungus,"alien-fungus"},{model::grow_spore_pod,"spore-pod"},{model::grow_slime_blob,"slime-blob"},{model::grow_polyp_spire,"polyp-spire"},{model::grow_fungal_tower,"fungal-tower"},{model::grow_angler_plant,"angler-plant"},
 {model::cave_fungus_bulbs,"bulbs"},{model::cave_fungus_funnel,"funnel"},{model::cave_fungus_giant,"giant"},{model::cave_fungus_spire,"spire"},{model::cave_nest_pod,"nest-pod"}};
float size(Point3 p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);}
bool numbers(){
 std::ofstream log("growths.txt");bool ok=true;auto check=[&](bool good,const std::string& what){log<<(good?"PASS ":"FAIL ")<<what<<'\n';ok&=good;};
 auto r=std::make_unique<SoftwareRenderer>(320,180);
 for(const auto& k:Kinds){const std::string name=k.name;const Mesh& mesh=LabAccess::facilityMesh(*r,k.model);const auto* s=growths::of(k.model,mesh);check(s!=nullptr,name+": its frames fit its mesh");if(!s)continue;
  std::vector<Point3> a,b;float most=0,foot=0,jump=0,fast=0;
  for(float upset:{0.f,1.f})for(int i=0;i<=360;++i){growths::pose(*s,i/60.,.3f,1,upset,a);growths::pose(*s,(i+1)/60.,.3f,1,upset,b);
   for(size_t f=0;f<mesh.triangles.size();++f)for(int c=0;c<3;++c){const size_t v=growths::vertex(*s,f,c);const float off=size(a[v]),step=size(b[v]-a[v]);most=std::max(most,off);(upset>0?fast:jump)=std::max(upset>0?fast:jump,step);if(mesh.triangles[f].v[c].p.y-mesh.minimum.y<.005f)foot=std::max(foot,off);}}
  growths::pose(*s,1,.3f,0,0,a);float still=0;for(const auto& p:a)still=std::max(still,size(p));
  log<<name<<": moves up to "<<most<<" m, "<<jump*60<<" m/s calm, "<<fast*60<<" m/s upset\n";
  check(most>.01f&&most<.35f,name+": moves, and not off its stalk");check(foot<.004f,name+": stays where it is rooted");check(jump<.012f&&fast<.05f,name+": no jump anywhere, the seam of the loop included");check(still==0,name+": stands still when told to");}
 return ok;}
bool film(){
 auto r=std::make_unique<SoftwareRenderer>(640,480);if(!r->enableHardware())return false;
 for(const bool burning:{false,true})for(const auto& k:Kinds){
  auto m=regression::room();m->definition.playerStart={3,3};m->definition.ambient=.9f;m->lights.clear();for(int i=0;i<9;++i)m->lights.push_back({{5.f+7*(i%3),5.f+7*(i/3)},3.1f,WorldLightMount::Ceiling,0,1.6f,11});
  const float* d=model::size[k.model];const float fit=1.5f/std::max({d[0],d[1],d[2]});retro::Fixture f{};f.model=k.model;f.position={12,12};f.width=d[0]*fit;f.depth=d[1]*fit;f.height=d[2]*fit;f.yaw=0;m->fixtures.push_back(f);
  auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::resetRenderer(*r);
  Clutter* it=nullptr;for(auto& c:LabAccess::clutter(*g))if(c.model==k.model)it=&c;if(!it)return false;
  const int columns=8,count=16;Image out(320*columns,240*count/columns,0x101010);
  for(int i=0;i<count;++i){for(int j=0;j<(burning?6:20);++j){auto& p=LabAccess::player(*g);p.pos={12,8.6f};if(burning){for(auto& c:LabAccess::clutter(*g))if(c.model==k.model){c.heat.over=200;}}g->update({},1/60.f);}
   auto& cam=LabAccess::player(*g);LabAccess::setCamera(*g,{12.5f,9.6f},1.35f-cam.eye,std::atan2(2.4f,-.5f),-std::atan2(.6f,2.4f)*140);r->render(*g);const Image shot=scaled(Image::of(r->pixels(),r->width(),r->height()),320,240);LabAccess::playerCamera(*g);
   for(int y=0;y<240;++y)for(int x=0;x<320;++x)out.at(i%columns*320+x,i/columns*240+y)=shot.pixels[size_t(y)*320+x];}
  savePng(std::string(burning?"growths-hot-":"growths-")+k.name+".png",out);}
 return true;}
// The family portrait. RM_GROWTHS_REEL is where the film goes; the second half of it somebody has turned the heat up.
bool reel(){
 const char* to=std::getenv("RM_GROWTHS_REEL");if(!to)return true;constexpr int W=1920,H=1080;auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware())return false;r->setEnvironmentInspection(true);
 auto m=regression::room();m->definition.playerStart={3,3};m->definition.ambient=.75f;m->lights.clear();for(int i=0;i<4;++i){WorldLight l{{4.5f+5*i,9.5f},3.1f,WorldLightMount::Ceiling,0,1.9f,9};l.kelvin=i&1?5200.f:3000.f;m->lights.push_back(l);}
 const float yaw[]={0,kPi,0,.4f,0,-.5f};
 for(int i=0;i<6;++i){const float* d=model::size[Kinds[i].model];const float fit=(i==2?1.9f:i==0?1.7f:1.75f)/std::max({d[0],d[1],d[2]});retro::Fixture f{};f.model=Kinds[i].model;f.position={6.2f+2.0f*i,11.4f+(i&1?.5f:-.2f)};f.width=d[0]*fit;f.depth=d[1]*fit;f.height=d[2]*fit;f.yaw=yaw[i];m->fixtures.push_back(f);}
 auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::resetRenderer(*r);
 FILE* pipe=_popen(("ffmpeg -v error -y -f rawvideo -pix_fmt bgr0 -s 1920x1080 -r 60 -i - -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p \""+std::string(to)+"\"").c_str(),"wb");if(!pipe)return false;
 for(int i=-12;i<60*9;++i){auto& cam=LabAccess::player(*g);cam.pos={11.3f,3};if(i>60*5)for(auto& c:LabAccess::clutter(*g))if(growths::moves(c.model))c.heat.over=std::min(150.f,60.f+(i-300)*1.f);
  g->update({},1/60.f);const float u=std::max(0,i)/540.f,x=9.4f+3.8f*u;LabAccess::setCamera(*g,{x,5.6f},1.5f-cam.eye,std::atan2(5.8f,11.3f-x),-std::atan2(.75f,5.8f)*140);r->render(*g);if(i>=0)std::fwrite(r->pixels(),4,size_t(W)*H,pipe);LabAccess::playerCamera(*g);}
 _pclose(pipe);return true;}
const bool reelTube=add({.name="growths-reel",.summary="your six in a row, filmed (RM_GROWTHS_REEL=file.mp4)",.needsGpu=true,.standalone=reel});
// The Starter Map's scrapyard, where all of it stands: the back of the bus and the man with the plate.
bool yard(){
 const auto map=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/"Starter Map.rmc");auto r=std::make_unique<SoftwareRenderer>(1280,720);if(!r->enableHardware())return false;
 struct View {int level;Vec2 at,to;const char* name;};bool ok=true;std::ofstream log("yard.txt");
 for(const auto& v:{View{77,{8.2f,13.2f},{1.6f,20.f},"growths"},View{76,{8.4f,5.6f},{17,-.4f},"plate"},View{77,{2.2f,11.f},{4.f,16.f},"burner"},View{77,{12.6f,10.2f},{19.2f,12.4f},"drum"}}){
  auto g=std::make_unique<Game>(map);LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::resetRenderer(*r);
  auto& p=LabAccess::player(*g);LabAccess::loadLevel(*g,v.level);p.pos=v.at;p.z=g->world().supportBelow(v.at.x,v.at.y,1)+.05f;p.angle=std::atan2(v.to.y-v.at.y,v.to.x-v.at.x);p.pitch=-14;
  for(int i=0;i<60*6;++i){g->update({},1/60.f);if(i%20==0)r->render(*g);}
  int moving=0;for(const auto& c:LabAccess::clutter(*g))moving+=growths::moves(c.model);log<<v.name<<": level "<<g->level()<<", "<<moving<<" growths here, "<<g->npcActors().size()<<" men\n";ok&=g->level()==v.level;
  r->render(*g);savePng(std::string("yard-")+v.name+".png",Image::of(r->pixels(),r->width(),r->height()));
  if(std::string(v.name)!="drum")continue;
  LabAccess::detonateBarrel(*g,19,12);for(int i=0;i<60*9;++i){g->update({},1/60.f);if(i==24||i==60*9-1){r->render(*g);savePng(i==24?"yard-drum-goes.png":"yard-drum-gone.png",Image::of(r->pixels(),r->width(),r->height()));}else if(i%20==0)r->render(*g);}
  int burst=0,dead=0,well=0;for(const auto& c:LabAccess::clutter(*g))if(c.pos.x>17&&growths::moves(c.model)){burst+=c.broken;dead+=!c.broken&&growth::dead(c);well+=!c.broken&&!growth::dead(c);}
  log<<"the drum: "<<burst<<" burst, "<<dead<<" withered, "<<well<<" untouched\n";ok&=burst>=1&&dead>=1&&!well;}
 return ok;}
const bool yardTube=add({.name="growths-yard",.summary="the Starter Map's scrapyard: the growths, the Incinerator and the man with the plate (yard-*.png)",.needsGpu=true,.standalone=yard});
retro::Fixture put(int model,Vec2 at,float tall,float yaw=0){const float* d=model::size[model];const float fit=tall/std::max({d[0],d[1],d[2]});retro::Fixture f{};f.model=model;f.position=at;f.width=d[0]*fit;f.depth=d[1]*fit;f.height=d[2]*fit;f.yaw=yaw;return f;}
// How they go: burnt, blown up, cooked from further off, and safe behind a wall.
bool death(){
 std::ofstream log("growth-death.txt");bool ok=true;auto check=[&](bool good,const std::string& what){log<<(good?"PASS ":"FAIL ")<<what<<'\n';log.flush();ok&=good;};
 auto room=[&](std::vector<retro::Fixture> all,bool wall=false){auto m=regression::room();m->definition.playerStart={3,3};for(auto& f:all)m->fixtures.push_back(f);if(wall)kit::wall(*m,12.5f,8,12.7f,16,0,4);return regression::campaign(m);};
 auto begin=[&](Game& g){LabAccess::setGod(g,true);LabAccess::bareHands(g);g.update({},1/60.f);};auto run=[&](Game& g,float s){for(int i=0;i<int(s*60);++i)g.update({},1/60.f);};
 auto one=[&](Game& g,int model)->Clutter*{for(auto& c:LabAccess::clutter(g))if(c.model==model)return &c;return nullptr;};
 auto wet=[&](Game& g,CreatureKind who){int n=0;for(const auto& b:LabAccess::impacts(g))n+=b.blood&&b.tint==int(who);return n;};
 for(const auto& k:Kinds){const std::string name=k.name;const auto camp=room({put(k.model,{12,12},1.2f)});
  {Game g(camp);begin(g);auto* c=one(g,k.model);if(!c){check(false,name+": is one");continue;}LabAccess::blast(g,{12.9f,12.2f,.4f});run(g,.2f);c=one(g,k.model);const int marks=wet(g,growth::bleeds(*c));check(c->broken&&marks>=6,name+": a blast at its feet bursts it ("+std::to_string(marks)+" splats)");}
  {Game g(camp);begin(g);LabAccess::blast(g,{12,15.1f,.5f});auto* c=one(g,k.model);check(!c->broken&&c->heat.alight,name+": one three metres off sets it alight");float took=0;while(took<20&&!growth::dead(*one(g,k.model))){run(g,.25f);took+=.25f;}c=one(g,k.model);
   check(!c->broken&&growth::dead(*c)&&!c->heat.alight,name+": and it is dead and standing "+std::to_string(took).substr(0,4)+" s later");const size_t before=LabAccess::impacts(g).size();(void)before;const int marks=wet(g,growth::bleeds(*c));
   LabAccess::blast(g,{12.6f,12.2f,.4f});run(g,.1f);c=one(g,k.model);check(c->broken&&wet(g,growth::bleeds(*c))==marks,name+": the husk goes to ash, with nothing in it to splash");}}
 {Game g(room({put(model::grow_spore_pod,{12,12},1.2f)},true));begin(g);LabAccess::blast(g,{13.4f,12,.5f});run(g,1);auto* c=one(g,model::grow_spore_pod);check(!c->broken&&c->heat.burnt<=0&&!c->heat.alight,"behind a wall it does not notice");}
 {Game g(room({put(model::cave_web_corner,{12,12},1.f)}));begin(g);g.igniteClutter(0,0);run(g,20);check(LabAccess::clutter(g)[0].broken,"a web just goes");}
 {const auto camp=room({put(model::grow_spore_pod,{12,12},1.2f)});Game g(camp);begin(g);g.igniteClutter(0,0);run(g,16);const auto text=LabAccess::encodeSave(g);Game h(room({put(model::grow_spore_pod,{12,12},1.2f)}));const bool in=LabAccess::decodeSave(h,text);
  check(in&&growth::dead(*one(h,model::grow_spore_pod))&&!one(h,model::grow_spore_pod)->broken,"a save brings the husk back as a husk");}
 return ok;}
// Three stand in a row. Something goes off beside the first.
bool deathReel(){
 const char* to=std::getenv("RM_GROWTHS_REEL");if(!to)return true;constexpr int W=1920,H=1080;auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware())return false;r->setEnvironmentInspection(true);
 auto m=regression::room();m->definition.playerStart={3,3};m->definition.ambient=.75f;m->lights.clear();for(int i=0;i<3;++i){WorldLight l{{6.f+5*i,10.5f},3.1f,WorldLightMount::Ceiling,0,1.9f,9};l.kelvin=i&1?5200.f:3200.f;m->lights.push_back(l);}
 m->layers[0].rows[11][8]='B';kit::wall(*m,4,13.6f,20,13.9f,0,4);
 m->fixtures.push_back(put(model::grow_spore_pod,{9.9f,12},1.6f,kPi));m->fixtures.push_back(put(model::cave_fungus_bulbs,{7.f,12.3f},1.3f));m->fixtures.push_back(put(model::grow_slime_blob,{11.6f,11.4f},1.4f));m->fixtures.push_back(put(model::grow_fungal_tower,{12.1f,12.7f},1.7f));
 auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);LabAccess::resetRenderer(*r);
 FILE* pipe=_popen(("ffmpeg -v error -y -f rawvideo -pix_fmt bgr0 -s 1920x1080 -r 60 -i - -c:v libx264 -preset veryfast -crf 14 -pix_fmt yuv420p \""+std::string(to)+"\"").c_str(),"wb");if(!pipe)return false;
 for(int i=-12;i<60*13;++i){auto& cam=LabAccess::player(*g);cam.pos={9.8f,3};if(i==90)LabAccess::detonateBarrel(*g,8,11);
  g->update({},1/60.f);LabAccess::setCamera(*g,{9.8f,7.3f},1.6f-cam.eye,std::atan2(1.f,0.f),-std::atan2(.75f,4.8f)*140);r->render(*g);if(i>=0)std::fwrite(r->pixels(),4,size_t(W)*H,pipe);LabAccess::playerCamera(*g);}
 _pclose(pipe);return true;}
const bool deathTube=add({.name="growth-death",.summary="burnt they wither and stand, blown up they burst, behind a wall they do not care; growth-death.txt",.standalone=death});
const bool deathReelTube=add({.name="growth-death-reel",.summary="a drum goes off among four of them (RM_GROWTHS_REEL=file.mp4)",.needsGpu=true,.standalone=deathReel});
const bool numbersTube=add({.name="growths",.summary="every growth that moves: frames fit, feet stay, loops close; growths.txt",.standalone=numbers});
const bool filmTube=add({.name="growths-film",.summary="every growth, calm and too hot (growths-*.png)",.needsGpu=true,.standalone=film});
}
}
