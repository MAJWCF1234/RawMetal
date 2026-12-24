// The camera out of her head (game/Photo.cpp): photo mode, and the shots a map shows the player.
//
// photo: the numbers (photo.txt), and a picture written and read back. photo-film: the pause row, the key strip, a zoom,
// a shot with its bars (photo-*.png).
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "platform/Picture.h"
#include "world/CustomCampaign.h"
#include "world/CampaignExport.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
float apart(Point3 a,Point3 b){const auto d=a-b;return std::sqrt(d.x*d.x+d.y*d.y+d.z*d.z);}
std::shared_ptr<AuthoredMapData> hall(bool shots=false){auto m=regression::room();m->definition.playerStart={12,14};
 for(Vec2 l:{Vec2{6,6},Vec2{18,6},Vec2{6,18},Vec2{18,18},Vec2{12,12}})m->lights.push_back({l,5,WorldLightMount::Ceiling,0,1.3f,16});
 m->structures.push_back({3,9.8f,21,10.2f,0,3,false,42});   // a wall across the room, floor to well over head height
 if(shots){ShotCamera a;a.name="a";a.when=stateId("look");a.from={4,16,2};a.to={10,16,2.4f};a.fromTurn=0;a.toTurn=-.6f;a.seconds=2;ShotCamera b=a;b.name="b";b.from=a.to;b.fromTurn=a.toTurn;b.to={16,18,1.4f};b.toTurn=-1.8f;b.zoomTo=2;m->shotCameras={a,b};}
 return m;}
InputState press(bool InputState::*key){InputState i{};i.*key=true;return i;}
bool numbers(){
 std::ofstream o("photo.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';ok&=pass;o.flush();};
 {Game g(regression::campaign(hall()));for(int i=0;i<20;++i)g.update({},1/60.f);LabAccess::enemies(g).clear();LabAccess::spawnCreature(g,{CreatureKind::Mutant,{12,18},0},1);
  // In from the pause menu's own row, by the pointer.
  g.update(press(&InputState::escape),.01f);g.update({},.01f);InputState at{};at.pointerX=PauseMenuLayout::clickX();at.pointerY=PauseMenuLayout::clickY(PausePhoto,false);g.update(at,.01f);at.fire=true;g.update(at,.01f);
  check(g.photo().on&&!g.paused(),"PAUSE / PHOTO MODE opens it");g.update(at,.01f);check(!g.photo().shoot,"the click that opened it takes no picture");g.update({},.01f);
  const Vec2 beast=LabAccess::enemies(g)[0].pos;const float time=g.elapsed();const Vec2 her=g.player().pos;InputState go{};go.forward=go.right=true;for(int i=0;i<120;++i)g.update(go,1/60.f);
  check(LabAccess::enemies(g)[0].pos.x==beast.x&&LabAccess::enemies(g)[0].pos.y==beast.y&&g.elapsed()==time&&length(g.player().pos-her)==0,"the world stands still while the camera flies");
  float worst=0;bool wall=false;Point3 before=g.photo().now.at;unsigned seed=7;auto roll=[&]{seed=seed*1103515245u+12345u;return float(seed>>16&1023)/1023.f;};
  for(int i=0;i<6000;++i){if(i%50==0){go={};go.forward=roll()>.3f;go.left=roll()>.7f;go.right=roll()>.7f;go.jump=roll()>.7f;go.crouch=roll()>.75f;go.sprint=roll()>.4f;go.mouseDx=(roll()-.5f)*60;go.mouseDy=(roll()-.5f)*30;}g.update(go,1/30.f);
   const auto now=g.photo().now.at;worst=std::max(worst,apart(now,{her.x,her.y,1.2f}));wall|=!LabAccess::lensFits(g,now)||(before.y>10.2f)!=(now.y>10.2f)&&now.z<3&&before.z<3&&now.x>3&&now.x<21;before=now;}
  check(!wall&&worst<9.2f,"200 s flown at random: never in a wall or through one, at most "+n2(worst)+" m from her");
  InputState scroll{};scroll.weaponScroll=2;for(int i=0;i<30;++i)g.update(scroll,1/60.f);for(int i=0;i<60;++i)g.update({},1/60.f);check(g.lensZoom()>4.3f&&g.lensZoom()<4.6f,"the wheel zooms to "+n2(g.lensZoom())+"x");
  g.update(press(&InputState::use),.01f);check(!g.photo().her,"E takes her out of the picture");g.update({},.01f);g.update(press(&InputState::fire),.01f);check(g.photo().shoot,"a click takes one");g.update({},.01f);check(!g.photo().shoot,"and only one");
  g.update(press(&InputState::escape),.01f);check(!g.photo().on&&!g.paused()&&length(g.view().pos-g.player().pos)==0,"Esc puts the camera back in her head");}
 {// Marks: a run through three of them, at two frame rates.
  std::vector<CameraKey> k{{{4,12,1.5f},0,0,1,2},{{8,16,2},1.5f,-.2f,1,1.5f},{{14,13,1},3.f,.1f,2,1}};float jerk=0,off=0;Point3 last=k[0].at,speed{};
  for(int i=0;i<=360;++i){const auto c=Game::cameraAt(k,i/100.f);const Point3 v=(c.at-last)*100;if(i>1)jerk=std::max(jerk,apart(v,speed));speed=v;last=c.at;}
  off=std::max(apart(Game::cameraAt(k,2).at,k[1].at),apart(Game::cameraAt(k,3.5f).at,k[2].at));check(off<.001f,"a run goes through every mark");check(jerk<.25f,"with no jolt (the speed changes by at most "+n2(jerk)+" m/s in a hundredth of a second)");}
 {auto m=hall(true);Game g(regression::campaign(m));for(int i=0;i<30;++i)g.update({},1/60.f);check(!g.shot().on,"a map with shots shows none by itself");
  g.setState(stateId("look"),1);g.update({},1/60.f);g.update({},1/60.f);check(g.shot().on&&std::fabs(g.shot().length-4)<.01f,"its state turns on: two cameras, one move, "+n2(g.shot().length)+" s");
  const Vec2 her=g.player().pos;InputState walk{};walk.forward=true;walk.fire=true;Point3 last{};float jump=0;for(int i=0;i<60;++i){g.update(walk,1/60.f);const auto v=g.view();const Point3 eye{v.pos.x,v.pos.y,v.z+v.eye};if(i)jump=std::max(jump,apart(eye,last));last=eye;}
  const float hp=g.player().health;LabAccess::hurtPlayer(g,30);check(length(g.player().pos-her)<.05f&&g.player().health==hp,"she stands still and nothing hurts her while it plays");
  for(int i=0;i<119;++i){g.update({},1/60.f);const auto v=g.view();const Point3 eye{v.pos.x,v.pos.y,v.z+v.eye};if(g.shot().on)jump=std::max(jump,apart(eye,last));last=eye;}check(jump<.12f,"one camera runs into the next without a cut (at most "+n2(jump*100,0)+" cm a frame)");
  for(int i=0;i<90;++i)g.update({},1/60.f);check(!g.shot().on&&length(g.view().pos-g.player().pos)==0,"then she has her eyes back");
  g.setState(stateId("look"),0);for(int i=0;i<3;++i)g.update({},1/60.f);g.setState(stateId("look"),1);for(int i=0;i<40;++i)g.update({},1/60.f);const bool again=g.shot().on;g.update(press(&InputState::jump),1/60.f);check(again&&!g.shot().on,"on again plays it again, and jump skips it");
  Game late(regression::campaign(m));late.setState(stateId("look"),1);for(int i=0;i<10;++i)late.update({},1/60.f);check(!late.shot().on,"already on when the map loads: not replayed");}
 {// The Builder's own line, read by the game, written back, read again.
  const std::string line="# EDITOR_FILM|0|reveal|4|16|2|0|-5|2.5|10|16|2.4|330|0|0|when=look|zoomto=2";std::string why,out=exportRmc("Test",{{hall()}}).text;if(out.find("FORMAT|2")==std::string::npos)out.insert(out.find("CAMPAIGN|"),"FORMAT|2\n");out.insert(out.find("LIGHT|0"),line+"\n# EDITOR_FILM|0|still|4|16|2|0|0|0|4|16|2|0|0|0\n");
  std::shared_ptr<const CustomCampaign> back;try{back=loadCustomCampaignText(out,"photo-test.rmc");}catch(const std::exception& e){why=e.what();}
  const auto* shots=back&&!back->maps.empty()?&back->maps[0]->shotCameras:nullptr;check(shots&&shots->size()==1&&std::fabs((*shots)[0].toTurn-330*kPi/180)<.001f&&(*shots)[0].zoomTo==2,"a film camera with a switch is read, one without is left alone "+why);
  if(back){const auto twice=exportRmc("Test",{{back->maps[0]}}).text;check(twice.find("# EDITOR_FILM|0|reveal|4|16|2|0|-5|2.5|10|16|2.4|330|0|0|when=look|zoomto=2")!=std::string::npos,"and written back as the Builder wrote it");}}
 {std::vector<std::uint32_t> px(64*48);for(int i=0;i<64*48;++i)px[size_t(i)]=0x204060u+unsigned(i%64);const auto dir=std::filesystem::absolute("pictures");std::filesystem::remove_all(dir);const auto name=savePicture(px.data(),64,48,dir.wstring());const auto second=savePicture(px.data(),64,48,dir.wstring());
  check(!name.empty()&&!second.empty()&&name!=second&&std::filesystem::file_size(dir/name)>80,"two pictures in one second are two files: "+name);}
 return ok;}
bool film(){
 auto r=std::make_unique<SoftwareRenderer>(1600,900);r->captureUi(true);auto shot=[&](Game& g,const char* name){r->render(g);r->render(g);const bool wide=r->uiCanvasWidth()==1600;savePng(std::string("photo-")+name+".png",wide?Image::of(r->uiCanvas(),1600,900):Image::of(r->pixels(),1600,900));};
 Game g(regression::campaign(hall(true)));LabAccess::player(g).angle=2.2f;for(int i=0;i<30;++i)g.update({},1/60.f);g.update(press(&InputState::escape),.01f);g.update({},.01f);g.update(press(&InputState::menuDown),.01f);shot(g,"1-pause");
 g.update({},.01f);{InputState at{};at.pointerX=PauseMenuLayout::clickX();at.pointerY=PauseMenuLayout::clickY(PausePhoto,false);g.update(at,.01f);at.fire=true;g.update(at,.01f);}for(int i=0;i<3;++i)g.update({},.01f);shot(g,"2-open");
 g.update(press(&InputState::reload),.01f);InputState z{};z.weaponScroll=2;for(int i=0;i<6;++i)g.update(z,1/60.f);z={};z.right=true;for(int i=0;i<50;++i)g.update(z,1/60.f);g.update(press(&InputState::reload),.01f);g.update(press(&InputState::flashlight),.01f);shot(g,"3-zoom");
 g.closePhoto();for(int i=0;i<3;++i)g.update({},.01f);g.setState(stateId("look"),1);for(int i=0;i<100;++i)g.update({},1/60.f);shot(g,"4-shot");return true;}
const bool photo=add({.name="photo",.summary="photo mode and the shots a map shows (photo.txt)",.needsGpu=false,.standalone=numbers});
const bool photoFilm=add({.name="photo-film",.summary="photo mode's screens and a shot (photo-*.png)",.needsGpu=true,.standalone=film});
}
}
