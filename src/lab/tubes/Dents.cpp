// Bent metal (game/Dents.cpp): drums, cabinets and doors.
//
// dents: the numbers (dents.txt). dents-film: a drum new, dropped, shot, blasted; two kinds of door before and after, and
// two that came battered (dents-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=1){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
Clutter thing(int what,Vec2 at,float z=0){Clutter c;c.kind=7;c.model=what;c.dims=Game::propTraits(what).size;c.pos=c.home=at;c.z=z;return c;}
float deepest(const std::vector<Dent>& d){float m=0;for(const auto& x:d)m=std::max(m,x.depth);return m*100;}
Door door(float left,float y,bool swinging,int leaf=0){Door d;d.left=left;d.right=left+(swinging?1.f:2.f);d.y=y;d.swinging=swinging;d.leaf=leaf;return d;}
std::unique_ptr<Game> yard(std::vector<Clutter> things,std::vector<Door> doors={}){auto m=regression::room();m->definition.playerStart={12,4};m->doors=doors;
 for(const auto& d:doors){for(float side:{d.left-1.2f,d.right})m->structures.push_back({side,d.y-.1f,side+1.2f,d.y+.1f,0,3,false,42});}
 for(Vec2 l:{Vec2{8,7},Vec2{16,7},Vec2{12,10}})m->lights.push_back({l,3.4f,WorldLightMount::Ceiling,0,1.3f,13});
 auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::bareHands(*g);LabAccess::enemies(*g).clear();auto& list=LabAccess::clutter(*g);list.clear();for(auto& c:things)list.push_back(c);return g;}
void run(Game& g,float s){for(float t=0;t<s;t+=1/60.f)g.update({},1/60.f);}
bool numbers(){
 std::ofstream o("dents.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 {auto g=yard({thing(model::ind_barrel,{12,9},1.2f),thing(model::ind_barrel,{9,9}),thing(model::wooden_crate,{15,9},1.6f)});run(*g,3);auto& l=LabAccess::clutter(*g);
  check(!l[0].dents.empty()&&deepest(l[0].dents)>1&&deepest(l[0].dents)<8,"a drum dropped 1.2 m is dented, "+n2(deepest(l[0].dents))+" cm at the worst, "+std::to_string(l[0].dents.size())+" places");
  check(l[1].dents.empty(),"one set down on the floor is not");check(l[2].dents.empty(),"nor is a wooden crate dropped 1.6 m");
  bool inward=true,on=true;const auto s=l[0].size();for(const auto& d:l[0].dents){inward&=dents::dot(d.in,d.at)<=0;on&=std::fabs(d.at.x)<=s[0]*.5f+.001f&&std::fabs(d.at.y)<=s[1]*.5f+.001f&&std::fabs(d.at.z)<=s[2]*.5f+.001f;}check(inward&&on,"every one of them goes in, and is on the drum");
  for(int i=0;i<200;++i)LabAccess::dentProp(*g,1,{9+.26f*std::cos(i*.7f),9+.26f*std::sin(i*.7f),.1f+.004f*i},{-std::cos(i*.7f),-std::sin(i*.7f),0},900);
  check(l[1].dents.size()<=dents::Most&&deepest(l[1].dents)<.21f*53,"200 blows: "+std::to_string(l[1].dents.size())+" dents, none deeper than "+n2(deepest(l[1].dents))+" cm");
  auto heavy=thing(model::ind_barrel,{6,9});auto t=std::make_shared<EntityTraits>();t->mass=400;heavy.traits=t;l.push_back(heavy);auto light=thing(model::ind_barrel,{5,9});l.push_back(light);
  for(size_t i:{size_t(3),size_t(4)})LabAccess::dentProp(*g,i,{l[i].pos.x+.26f,9,.5f},{-1,0,0},500);check(deepest(l[4].dents)>2*deepest(l[3].dents),"the same blow: "+n2(deepest(l[4].dents))+" cm in a drum, "+n2(deepest(l[3].dents))+" in one built like a safe");
  auto no=std::make_shared<EntityTraits>();no->bends=0;l[1].traits=no;l[1].dents.clear();LabAccess::dentProp(*g,1,{9.26f,9,.5f},{-1,0,0},900);check(l[1].dents.empty(),"bends=no: never");}
 {auto g=yard({thing(model::ind_barrel,{12,7.6f})});run(*g,.2f);LabAccess::shootAt(*g,{12,4,1.2f},{12,7.6f,.5f});auto& l=LabAccess::clutter(*g);check(!l[0].dents.empty()&&l[0].dents[0].radius<.14f,"a round leaves a small one ("+(l[0].dents.empty()?std::string("none"):n2(deepest(l[0].dents))+" cm")+")");
  LabAccess::blast(*g,{12,9.2f,.4f});const float after=deepest(l[0].dents);check(after>2.5f,"a grenade a metre and a half off, a big one ("+n2(after)+" cm)");}
 for(bool swinging:{false,true}){auto g=yard({},{door(11,8,swinging,swinging?0:0)});const char* what=swinging?"a steel door":"a bulkhead";run(*g,.1f);const float mid=swinging?11.5f:12;
  LabAccess::shootAt(*g,{mid,4,1.42f},{mid,8,1.3f});const auto shot=g->doorDents(0,0);check(shot.size()==1&&std::fabs(shot[0].at.x-(mid-11))<.05f&&std::fabs(shot[0].at.z-1.31f)<.08f&&shot[0].in.y>.9f,std::string(what)+": a round dents it where it struck, away from the gun");
  LabAccess::blast(*g,{mid,6.8f,1});const auto hit=g->doorDents(0,0);check(deepest(hit)>3&&deepest(hit)<=7.51f,std::string(what)+": a grenade in front of it, "+n2(deepest(hit))+" cm");
  const auto data=LabAccess::encodeSave(*g);auto back=yard({},{door(11,8,swinging)});const bool loaded=LabAccess::decodeSave(*back,data);check(loaded&&back->doorDents(0,0).size()==hit.size()&&std::fabs(deepest(back->doorDents(0,0))-deepest(hit))<.01f,std::string(what)+": still bent in a saved game");}
 {auto g=yard({thing(model::ind_barrel,{12,9})},{door(11,8,true,3),door(6,8,true,1)});LabAccess::dentDoor(*g,{11.5f,8,1.2f},{0,1,0},2000);LabAccess::dentDoor(*g,{6.5f,8,1.2f},{0,1,0},2000);check(g->doorDents(0,0).empty()&&g->doorDents(0,1).empty(),"wood and bars do not dent");
  auto worn1=dents::worn(.5f,.5f,.9f,2,77,false),again=dents::worn(.5f,.5f,.9f,2,77,false);check(!worn1.empty()&&worn1.size()==again.size()&&worn1[0].at.x==again[0].at.x&&deepest(worn1)<10.1f,"battered from the start: the same "+std::to_string(worn1.size())+" dents every time");}
 return ok;}
bool film(){
 auto r=std::make_unique<SoftwareRenderer>(960,540);constexpr int w=640,h=360;Image out(w*3,h*3,0x101010);int cell=0;
 auto shot=[&](Game& g,Vec2 eye,float ez,Point3 at){auto& cam=LabAccess::player(g);const Player was=cam;const Vec2 to{at.x-eye.x,at.y-eye.y};LabAccess::setCamera(g,eye,ez-cam.eye,std::atan2(to.y,to.x),std::atan2(at.z-ez,length(to))*140);for(int i=0;i<3;++i)r->render(g);cam=was;
  const auto i=scaled(Image::of(r->pixels(),960,540),w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(cell%3*w+x,cell/3*h+y)=i.pixels[size_t(y)*w+x];++cell;};
 {auto g=yard({thing(model::ind_barrel,{12,7}),thing(model::ind_barrel,{13.2f,7},1.8f),thing(model::ind_barrel,{10.8f,7})});r->setEnvironmentInspection(true);run(*g,2);auto& l=LabAccess::clutter(*g);l[1].pitch=l[1].roll=0;l[1].pos={13,7};l[1].z=0;l[1].sleeping=true;
  shot(*g,{12,4.6f},1.3f,{12,7,.45f});for(int i=0;i<4;++i)LabAccess::shootAt(*g,{12,4,1.3f},{11.9f+.06f*i,7,.3f+.14f*i});run(*g,1);shot(*g,{12,4.8f},1.3f,{12,l[0].pos.y,.45f});LabAccess::blast(*g,{11.9f,5.9f,.5f});run(*g,14);shot(*g,{l[0].pos.x,l[0].pos.y-2},1.2f,{l[0].pos.x,l[0].pos.y,l[0].z+.3f});}
 {auto g=yard({},{door(8,8,false),door(13,8,true)});r->setEnvironmentInspection(true);run(*g,.1f);shot(*g,{11.2f,4.4f},1.5f,{11.2f,8,1.2f});LabAccess::blast(*g,{9.3f,7,1});LabAccess::blast(*g,{13.5f,7,1.1f});for(int i=0;i<5;++i)LabAccess::shootAt(*g,{13.5f,4,1.4f},{13.3f+.1f*i,8,.8f+.25f*i});run(*g,14);shot(*g,{10.4f,5.6f},1.5f,{9,8,1.2f});shot(*g,{14.4f,6.2f},1.5f,{13.5f,8,1.2f});}
 {auto a=door(8,8,false),b=door(13,8,true,2);a.dents=dents::worn(2,.2f,2.48f,2,5,true);b.dents=dents::worn(1,.09f,2.35f,1,9,true);std::vector<Clutter> l;for(int i=0;i<3;++i){auto c=thing(i==2?model::out_water_barrel:model::ind_barrel,{10.7f+i*.9f,7});const auto s=c.size();c.dents=dents::worn(s[0],s[1],s[2],i==0?1:2,unsigned(i*31+4),false);l.push_back(c);}
  auto g=yard(l,{a,b});r->setEnvironmentInspection(true);run(*g,.1f);shot(*g,{12.6f,6.2f},1.5f,{13.5f,8,1.2f});shot(*g,{10.2f,5.6f},1.5f,{9,8,1.2f});shot(*g,{11.6f,5.2f},1.2f,{11.6f,7,.5f});}
 savePng("dents-film.png",out);return true;}
const bool dentTube=add({.name="dents",.summary="drums and doors take dents (dents.txt)",.needsGpu=false,.standalone=numbers});
const bool dentFilm=add({.name="dents-film",.summary="dented drums and doors (dents-film.png)",.needsGpu=true,.standalone=film});
}
}
