// Operations with tracked hands and nobody in the headset: a cell out of its crate and into the generator, a medkit on
// somebody, somebody dragged by a closed hand and let go by opening it. The Claim in the Starter Map, as shipped. The hands
// are numbers here, so this says the rules work. Whether it feels like holding a person is for a person. crew-vr.txt.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "world/CustomCampaign.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
bool hands(){
 std::ofstream o("crew-vr.txt");bool ok=true;constexpr float dt=1/60.f;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 const auto map=loadCustomCampaignFile(std::filesystem::path(labRoot())/"custom maps"/"Starter Map.rmc");Game g(map);int claim=-1;for(size_t i=0;i<map->maps.size();++i)if(map->maps[i]->name=="Starter Map / The Claim")claim=int(i);
 LabAccess::loadLevel(g,claim);LabAccess::bareHands(g);auto& p=LabAccess::player(g);auto& props=LabAccess::clutter(g);const auto on=[&](const char* s){return LabAccess::scriptState(g,stateId(s));};
 Point3 right{},left{};bool grip=false;
 const auto tick=[&](float s){for(int i=0,n=std::max(1,int(s/dt));i<n;++i){const Vec2 f{std::cos(p.angle),std::sin(p.angle)};left={p.pos.x-f.y*-.25f,p.pos.y+f.x*-.25f,p.z+.9f};
   g.setVrHand(0,left,{f.x,f.y,0},true);g.setVrHand(1,right,{f.x,f.y,-.2f},true);InputState in{};in.vrTracked=true;in.vrYaw=p.angle;in.vrEye=1.42f;in.vrGrip[1]=grip;in.use=grip;g.update(in,dt);}};
 const auto stand=[&](Vec2 at,float angle){p.pos=at;p.z=.02f;p.angle=angle;p.pitch=0;LabAccess::velocity(g)={};const Vec2 f{std::cos(angle),std::sin(angle)};right={at.x+f.x*.45f,at.y+f.y*.45f,1.f};};
 // The cell.
 int cell=-1;for(size_t i=0;i<props.size();++i)if(props[i].traits&&props[i].traits->charge>0){cell=int(i);break;}
 if(cell<0){check(false,"no cell in the Claim");return false;}
 stand(props[size_t(cell)].pos+Vec2{.55f,0},kPi);tick(.3f);right={props[size_t(cell)].pos.x,props[size_t(cell)].pos.y,props[size_t(cell)].z+props[size_t(cell)].height()*.5f};tick(.1f);grip=true;tick(.2f);
 check(LabAccess::held(g)==cell,"a hand closes on a power cell");
 const auto& all=map->maps[size_t(claim)]->stations;const auto seat=stationSeat(*std::find_if(all.begin(),all.end(),[](const auto& s){return s.kind==Station::Kind::Socket;}));
 p.pos={seat.x,seat.y+.8f};p.angle=-kPi*.5f;right={seat.x,seat.y,seat.z+.35f};tick(.6f);const bool carried=LabAccess::held(g)==cell;grip=false;tick(.9f);
 check(carried&&props[size_t(cell)].seated&&on("claim_power")==1,"lowered onto the generator and let go, and there is power");
 // The medkit.
 const int pat=Game::CrewPractice,sam=pat+1;LabAccess::medkits(g)=1;stand({7.4f,19.6f},0);tick(.2f);const char* hint=g.interactionHint();o<<"  the hint: "<<(hint?hint:"none")<<'\n';grip=true;tick(.1f);grip=false;tick(.1f);
 check(g.crewState(pat)==Game::CrewState::Fit&&g.medkits()==0,"a grip by Pat uses the medkit");
 // The drag.
 stand({10.4f,20.2f},75*kPi/180);tick(.2f);grip=true;tick(.4f);check(g.crewDragging()==sam,"a hand closes on Sam's collar");tick(1.f);check(g.crewDragging()==sam,"and keeps hold");
 grip=false;tick(.2f);check(g.crewDragging()<0,"an open hand lets go");grip=true;tick(.3f);check(g.crewDragging()==sam,"and takes hold again");
 float t=0;for(;t<20&&g.crewState(sam)!=Game::CrewState::Fit;t+=dt){const Vec2 d=Vec2{2.9f,20.3f}-p.pos;if(length(d)>.2f)p.pos+=normalized(d)*(1.2f*dt);right={p.pos.x+.3f,p.pos.y,.8f};tick(dt);}
 check(g.crewState(sam)==Game::CrewState::Fit,"dragged to the bed by hand in "+std::to_string(int(t))+" s");
 return ok;
}
const bool registered=add({.name="crew-vr",.summary="Operations with made-up tracked hands: a cell, a medkit and a drag (crew-vr.txt)",.needsGpu=false,.standalone=[]{return hands();}});
}
}
