// The two things a headset did not have: photo mode (a frame held up in the hand) and saying something in a match without a
// keyboard. vr-photo: the rules, with made-up hands and a made-up eye. The scene "photo" is what it looks like from inside.
// SteamVR's own keyboard and the real eye's picture want a real headset; what is asked of them is asked in VrRuntime.cpp.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "net/Loopback.h"
#include "net/Match.h"
#include "platform/Picture.h"
#include "vr/VrRuntime.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
namespace retro::lab {
namespace {
constexpr float dt=1/60.f;
float gap(Point3 v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);}
// An eye at `at` looking along `a`, as OpenVR's come: column major, y down the picture.
std::array<float,16> eyeAt(Point3 at,float a,float half){const Point3 f{std::cos(a),std::sin(a),0},r{-std::sin(a),std::cos(a),0},u{0,0,1};const float k=1/half;
 const auto row=[&](Point3 v,float s){return std::array<float,4>{v.x*s,v.y*s,v.z*s,-(v.x*at.x+v.y*at.y+v.z*at.z)*s};};const auto X=row(r,k),Y=row(u,-k),W=row(f,1);
 std::array<float,16> m{};for(size_t c=0;c<4;++c){m[c*4]=X[c];m[c*4+1]=Y[c];m[c*4+2]=0;m[c*4+3]=W[c];}return m;}
InputState tracked(Game& g){InputState in{};in.vrTracked=true;in.vrYaw=LabAccess::player(g).angle;in.vrEye=1.42f;return in;}
void hands(Game& g,Point3 left){const auto& p=LabAccess::player(g);const Vec2 f{std::cos(p.angle),std::sin(p.angle)},r{-f.y,f.x};
 const auto at=[&](Point3 v){return Point3{p.pos.x+f.x*v.x+r.x*v.y,p.pos.y+f.y*v.x+r.y*v.y,p.z+v.z};};g.setVrHand(0,at(left),{f.x,f.y,0},true);g.setVrHand(1,at({.3f,.25f,.9f}),{f.x,f.y,-.2f},true);}
bool rules(){
 namespace fs=std::filesystem;std::ofstream o("vr-photo.txt");bool ok=true;const auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<std::endl;ok&=pass;return pass;};
 const fs::path maps=fs::path(labRoot())/"custom maps",file=maps/"Starter Map.rmc";const auto map=loadCustomCampaignFile(file);
 {auto g=std::make_unique<Game>(map);LabAccess::setGod(*g,true);auto& p=LabAccess::player(*g);const auto go=[&](InputState in,Point3 left={.45f,-.05f,1.30f}){hands(*g,left);g->update(in,dt);};
  for(int i=0;i<30;++i)go(tracked(*g));auto esc=tracked(*g);esc.escape=true;go(esc);go(tracked(*g));check(g->paused()&&g->pauseCount()==7,"alone, PAUSE has its seven rows");
  for(int i=0;i<PausePhoto;++i){auto down=tracked(*g);down.menuDown=true;go(down);go(tracked(*g));}auto yes=tracked(*g);yes.menuAccept=true;go(yes);go(tracked(*g));
  if(!check(g->photo().on&&g->photo().hand&&!g->paused(),"PHOTO MODE opens in a headset"))return false;check(!g->cameraAway(),"and the eyes stay hers");
  const auto f=g->photo().frame;const Point3 eye{p.pos.x,p.pos.y,p.z+p.eye},mid=(f[0]+f[2])*.5f;
  check(std::fabs(gap(f[1]-f[0])-.3f)<.002f&&std::fabs(gap(f[3]-f[0])-.16875f)<.002f&&gap(mid-eye)<.8f,"a frame, 30 cm across, "+std::to_string(gap(mid-eye))+" m away");
  check(std::fabs(gap(f[0]-eye)-gap(f[2]-eye))<.01f&&std::fabs(f[0].z-f[1].z)<.002f&&f[0].z>f[3].z,"it faces her, level");
  check(!g->vrChatCaption().empty(),"it says once how it works: "+g->vrChatCaption());
  // What is inside it, and only that, is the picture. A made-up eye, with the frame's inside painted red.
  constexpr int W=900,H=900;std::array<std::array<float,2>,4> at{};const auto clip=eyeAt(eye,p.angle,1.1f);check(photoCorners(clip,f,W,H,at)&&at[0][0]<at[1][0]&&at[0][1]<at[3][1],"it is in front of the eye, the right way round and the right way up");
  std::vector<std::uint32_t> seen(size_t(W)*H,0x0000ff),out;for(int y=int(at[0][1])+1;y<int(at[3][1]);++y)for(int x=int(at[0][0])+1;x<int(at[1][0]);++x)seen[size_t(y)*W+size_t(x)]=x<int((at[0][0]+at[1][0])*.5f)?0xff0000:0x00ff00;
  cutPicture(seen,W,H,at,out,640,360);int wrong=0;for(auto c:out)wrong+=(c&0xff)!=0;check(out.size()==640*360&&wrong==0&&out[180*640+40]==0xff0000&&out[180*640+600]==0x00ff00,"the picture is what is inside it ("+std::to_string(wrong)+" wrong)");
  check(!photoCorners(eyeAt(eye,p.angle+kPi,1.1f),f,W,H,at),"behind you there is no picture");
  const float t0=g->elapsed();const Vec2 stood=p.pos;auto fire=tracked(*g);fire.fire=true;fire.vrMoveForward=1;go(fire);check(g->photo().shoot,"the trigger takes it");go(tracked(*g));check(!g->photo().shoot&&g->elapsed()==t0&&length(p.pos-stood)<.001f,"one, and nothing has moved meanwhile");
  go(tracked(*g),{.25f,-.05f,1.30f});check(gap((g->photo().frame[0]+g->photo().frame[2])*.5f-eye)<gap(mid-eye)-.1f,"nearer to the face it takes in more");
  go(esc);go(tracked(*g));check(!g->photo().on&&!g->paused(),"the menu button puts it away");}
 {net::LoopbackHub hub;hub.latencyTicks=8;auto a=hub.connect("Hana"),b=hub.connect("Gus");const auto make=[&](net::Session* s){auto g=std::make_unique<Game>(map);LabAccess::customMaps(*g,maps.wstring(),map);g->setNetSession(s);return g;};
  auto host=make(a.get()),gus=make(b.get());const auto tick=[&](int n,InputState in={},bool vr=false){for(int i=0;i<n;++i){host->update({},dt);if(vr)hands(*gus,{.45f,-.05f,1.3f});gus->update(in,dt);}};
  tick(1);{net::HostOptions h;h.mode=net::Mode::Coop;h.map="Starter Map.rmc";std::ifstream in(file,std::ios::binary);const std::string bytes((std::istreambuf_iterator<char>(in)),{});h.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(bytes.data()),bytes.size());h.maxPlayers=4;a->host(h);}
  tick(2);b->joinCode(a->lobby().joinCode);for(int i=0;i<1200&&!(gus->match()&&gus->match()->started());++i)tick(1);tick(60);if(!check(gus->match()&&gus->match()->started(),"a guest in a headset is in"))return false;
  const auto press=[&](auto key){auto in=tracked(*gus);in.*key=true;tick(1,in,true);tick(1,tracked(*gus),true);};tick(10,tracked(*gus),true);
  press(&InputState::escape);check(gus->paused()&&gus->pauseCount()==6&&gus->pauseRow(3)==PauseMatchSay&&gus->pauseRow(5)==PauseMatchLeave,"PAUSE in a match has one row more in a headset");
  for(int i=0;i<3;++i)press(&InputState::menuDown);press(&InputState::menuAccept);check(gus->menuPage()==Game::MenuPage::Say&&gus->menuRows()==8,"SAY SOMETHING opens its page");
  press(&InputState::menuDown);press(&InputState::menuAccept);check(!gus->paused(),"saying it closes the menu");tick(60,tracked(*gus),true);
  check(!host->matchView().chat.empty()&&host->matchView().chat.back().text=="OVER HERE"&&host->matchView().chat.back().from=="Gus","the host reads it: "+(host->matchView().chat.empty()?std::string("nothing"):host->matchView().chat.back().text));
  press(&InputState::escape);for(int i=0;i<3;++i)press(&InputState::menuDown);press(&InputState::menuAccept);for(int i=0;i<Game::SayType;++i)press(&InputState::menuDown);press(&InputState::menuAccept);
  check(gus->takeVrKeyboard()&&!gus->takeVrKeyboard(),"TYPE IT asks SteamVR for its keyboard, once");tick(120,tracked(*gus),true);gus->vrTyped("the lift is stuck again");tick(60,tracked(*gus),true);
  check(!gus->paused()&&host->matchView().chat.back().text=="the lift is stuck again","and what was typed on it arrives");
  press(&InputState::escape);for(int i=0;i<3;++i)press(&InputState::menuDown);press(&InputState::menuAccept);press(&InputState::escape);check(gus->paused()&&gus->menuPage()==Game::MenuPage::Pause&&gus->menuSelection()==3,"the menu button goes back a page");
  check(host->pauseCount()==5,"at a desk PAUSE is as it was");}
 return ok;
}
const bool registered=add({.name="vr-photo",.summary="photo mode and saying something in a headset, with made-up hands (vr-photo.txt)",.needsGpu=false,.standalone=rules});
}
}
