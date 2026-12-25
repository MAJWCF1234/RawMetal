// The Waterworks Yard's drill lane and the way over its roofs, in both Starter Maps as shipped, played with the keys a person has (drill.txt, drill-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "lab/LabFixture.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
struct Leg {Vec2 to;bool run,jump;float z;const char* what;};   // jump: held whenever something is in the way, or the edge is close
bool drill(const char* file){
 std::ofstream o("drill.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 auto r=std::make_unique<SoftwareRenderer>(960,540);
 {
  const auto c=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/file);if(!c){check(false,std::string("loads ")+file);return false;}
  int level=-1;for(size_t i=0;i<c->maps.size();++i)if(c->maps[i]&&c->maps[i]->name.find("Waterworks Yard")!=std::string::npos)level=int(i);
  if(level<0){check(false,std::string("no yard in ")+file);return false;}
  auto g=std::make_unique<Game>(c);LabAccess::loadLevel(*g,level);LabAccess::bareHands(*g);LabAccess::setGod(*g,true);auto& p=LabAccess::player(*g);
  auto walk=[&](Vec2 from,float z,std::initializer_list<Leg> legs,const char* name,bool film){
   p.pos=from;p.z=z;p.grounded=true;p.crouched=p.prone=false;LabAccess::velocity(*g)={};LabAccess::resetRenderer(*r);std::vector<Image> shots;int vaults=0;bool was=false;float clock=0;
   for(const auto& leg:legs){bool there=false;for(int i=0;i<420&&!there;++i){const Vec2 d=leg.to-p.pos;p.angle=std::atan2(d.y,d.x);InputState in{};in.forward=true;in.sprint=leg.run;
     // Off the edge at a run, or up against a face: that is when a person's thumb goes down.
     in.jump=leg.jump&&(i%24<14);if(leg.run&&leg.jump){Vec2 ahead=p.pos+normalized(d)*.35f;in.jump=p.grounded?LabAccess::worldAt(*g,ahead).supportBelow(ahead.x,ahead.y,p.z+.03f)<p.z-.5f:true;}
     g->update(in,1/60.f);clock+=1/60.f;if(g->vaulting()&&!was)++vaults;was=g->vaulting();there=p.grounded&&!g->vaulting()&&length(leg.to-p.pos)<.45f&&std::fabs(p.z-leg.z)<.12f;
     if(film&&clock>.4f*float(shots.size())&&shots.size()<16){r->render(*g);shots.push_back(scaled(Image::of(r->pixels(),r->width(),r->height()),384,216));}}
    char b[200];std::snprintf(b,sizeof b,"%s: %s (at %.1f %.1f, %.2f up)",file,leg.what,p.pos.x,p.pos.y,p.z);check(there,b);if(!there)break;}
   o<<"  "<<name<<": "<<clock<<" s, "<<vaults<<" ledges\n";
   if(film){Image out(384*4,216*int((shots.size()+3)/4),0x101010);for(size_t n=0;n<shots.size();++n)for(int y=0;y<216;++y)for(int x=0;x<384;++x)out.at(int(n%4)*384+x,int(n/4)*216+y)=shots[n].pixels[size_t(y)*384+x];savePng(std::string("drill-")+name+".png",out);}};
  const bool film=file[11]=='.';
  walk({9.4f,2.35f},.05f,{{{11.9f,2.35f},false,true,.05f,"over the wall"},{{13.9f,2.2f},false,true,.05f,"over the rail"},{{16.2f,2.35f},false,true,.05f,"through the window"},{{18.5f,2.35f},false,true,1.78f,"up onto the block"},{{20.8f,2.35f},false,false,.05f,"and down"}},"lane",film);
  walk({9.6f,11.4f},0,{{{7.6f,11.4f},false,true,1.68f,"up the block"},{{5.6f,11.4f},false,true,3.2f,"onto the store's roof"},{{2.2f,11.4f},false,false,3.2f,"back for a run-up"},{{11.5f,11.4f},true,true,3.03f,"across to the stack"},{{10.95f,12.2f},false,false,3.03f,"round on top of it"},{{16.2f,11.0f},true,true,3.2f,"across to the other store"}},"roofs",film);}
 return ok;}
// One tube a map, so the two of them load side by side.
const bool drillTube=add({.name="drill",.summary="the Waterworks Yard's obstacle lane and its roofs, played (drill.txt)",.needsGpu=true,.standalone=[]{return drill("Starter Map.rmc");}});
const bool drillOldTube=add({.name="drill-old",.summary="the same in the old Starter Map (drill.txt)",.needsGpu=true,.standalone=[]{return drill("Starter Map (old).rmc");}});
}
}
