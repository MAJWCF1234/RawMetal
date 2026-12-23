// Eyes in the dark (docs/Systems/dark-vision.md): what a player sees with the lights out, how long it takes, what
// spoils it, and whose eyes shine back.
//
// dark-vision: the numbers (dark-vision.txt), and dark-room.png to look at. DARK_PART=picture, time, beasts or cost runs one
// part, so four can run side by side (not the cost; it wants the card to itself).
// dark-vision-look: real maps, the old picture against the new. DARK_LOOK names a file of "name map x y z yaw pitch
// [torch] [walk]" lines; dark-look-NAME.png each. DARK_WINDOW=1 also asks a real window, upscaling and all.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "core/FrameProfile.h"
#include "game/EngineRegressionScene.h"
#include "platform/Win32Window.h"
#include "renderer/DarkVision.h"
#include "renderer/EyeShine.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include "world/ModelIds.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
namespace retro::lab {
namespace {
using View=SoftwareRenderer::DarkView;
struct BackToAuto {~BackToAuto(){SoftwareRenderer::setDarkView(View::Auto);}};
std::string num(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
Image shot(SoftwareRenderer& r,Game& g,View v){SoftwareRenderer::setDarkView(v);r.render(g);return Image::of(r.pixels(),r.width(),r.height());}
double luma(std::uint32_t p){return .2126*(p>>16&255)+.7152*(p>>8&255)+.0722*(p&255);}
double mean(const Image& i){double s=0;for(auto p:i.pixels)s+=luma(p);return s/double(i.pixels.size());}
int worst(const Image& a,const Image& b){int w=0;for(size_t i=0;i<a.pixels.size();++i)for(int s:{0,8,16})w=std::max(w,std::abs(int(a.pixels[i]>>s&255)-int(b.pixels[i]>>s&255)));return w;}
// The picture in blocks: what is left once the eye has averaged its own noise away.
std::vector<double> blocks(const Image& i,int n){std::vector<double> o;for(int y=0;y+n<=i.height*4/5;y+=n)for(int x=0;x+n<=i.width;x+=n){double s=0;for(int v=0;v<n;++v)for(int u=0;u<n;++u)s+=luma(i.pixels[size_t(y+v)*size_t(i.width)+size_t(x+u)]);o.push_back(s/(n*n));}return o;}
double correlation(const std::vector<double>& a,const std::vector<double>& b){double ma=0,mb=0;for(size_t i=0;i<a.size();++i){ma+=a[i];mb+=b[i];}ma/=double(a.size());mb/=double(b.size());
 double ab=0,aa=0,bb=0;for(size_t i=0;i<a.size();++i){ab+=(a[i]-ma)*(b[i]-mb);aa+=(a[i]-ma)*(a[i]-ma);bb+=(b[i]-mb)*(b[i]-mb);}return aa>1e-9&&bb>1e-9?ab/std::sqrt(aa*bb):0;}
// The fine half only: each pixel against the 5x5 round it.
std::vector<double> fine(const Image& i){std::vector<double> o;for(int y=2;y<i.height*4/5;++y)for(int x=2;x<i.width-2;++x){double s=0;for(int v=-2;v<=2;++v)for(int u=-2;u<=2;++u)s+=luma(i.pixels[size_t(y+v)*size_t(i.width)+size_t(x+u)]);o.push_back(luma(i.pixels[size_t(y)*size_t(i.width)+size_t(x)])-s/25);}return o;}
// Somebody with a monitor and no shame.
Image cranked(Image i){for(auto& p:i.pixels){std::uint32_t o=0;for(int s:{0,8,16})o|=std::uint32_t(std::min(255.,255*std::pow(4*double(p>>s&255)/255,.6)))<<s;p=o;}return i;}
Clutter thing(int model,Vec2 at,float yaw=0){Clutter c;c.kind=7;c.model=model;c.dims=Game::propTraits(model).size;c.pos=c.home=at;c.yaw=yaw;c.sleeping=true;return c;}
struct Dark {bool lamps=false,zone=true;float ambient=.3f;double vision=-1,box=-1;std::vector<CreatureSpawn> beasts;bool man=false;};
std::unique_ptr<Game> room(const Dark& d){auto m=regression::room();m->definition.playerStart={12,3};m->definition.ambient=d.ambient;m->definition.darkVision=float(d.vision);
 if(d.lamps)for(Vec2 at:{Vec2{8,8},Vec2{16,8},Vec2{8,16},Vec2{16,16}})m->lights.push_back({at,3.4f,WorldLightMount::Ceiling,0,1.2f,11});
 m->definition.ceiling=3.6f;m->structures.push_back({9,14,10,15,0,3.6f});m->structures.push_back({15.5f,12,16.6f,13,0,1.2f});
 if(d.zone){DarkZone z;z.jamFlashlight=false;z.darkVision=float(d.box);m->darkZones.push_back(z);}
 for(const auto& b:d.beasts)m->creatureSpawns.push_back(b);
 if(d.man){auto a=regression::guard({12,21},{12,21});a.ai.armed=false;m->actorTracks.push_back(a);}
 auto g=std::make_unique<Game>(regression::campaign(m));LabAccess::setGod(*g,true);LabAccess::bareHands(*g);auto& props=LabAccess::clutter(*g);props.clear();
 for(auto c:{thing(model::wooden_crate,{11.2f,9.5f},.3f),thing(model::prop_cardboard_box,{13.6f,8.2f},-.4f),thing(model::ind_barrel,{14.4f,10.4f}),thing(model::wooden_crate,{8.3f,10.6f}),thing(model::office_chair,{12.6f,7.4f},2)})props.push_back(c);
 LabAccess::setCamera(*g,{12,3},0,kPi/2,-6);return g;}
void torch(Game& g,bool on){if(on)LabAccess::engineeringTorch(g);else g.setState(stateId("flashlight_on"),0);}
bool numbers(){
 BackToAuto back;std::ofstream o("dark-vision.txt");bool ok=true;auto check=[&](bool pass,const std::string& what,const std::string& got=""){o<<(pass?"PASS ":"FAIL ")<<what<<(got.empty()?"":" ["+got+"]")<<'\n';o.flush();ok&=pass;};
 const char* only=std::getenv("DARK_PART");auto part=[&](std::string_view name){return !only||name==only;};
 auto hold=std::make_unique<SoftwareRenderer>(1280,720);auto& r=*hold;if(!r.enableHardware()){o<<"no graphics card\n";return false;}r.setEnvironmentInspection(true);
 auto fresh=[&]{LabAccess::resetRenderer(r);};
 // 1. A lit room is somebody else's business.
 if(part("picture")){auto g=room({.lamps=true,.zone=false});g->update({},1.f/60);fresh();const auto was=shot(r,*g,View::Off);shot(r,*g,View::Live);const auto now=shot(r,*g,View::Live),pinned=shot(r,*g,View::Adapted);
  const auto m=LabAccess::gpu(r)->darkMeter();o<<"lit room: log average "<<num(m.average,4)<<", plain "<<num(m.glare,4)<<'\n';
  check(worst(was,now)==0&&worst(was,pinned)==0,"a lit room is the same picture, to the bit","off by "+std::to_string(std::max(worst(was,now),worst(was,pinned))));}
 // 2. A black room: shapes, no colour, no black. The yardstick is the same room with the lights off but the zone gone.
 if(part("picture")){auto g=room({}),plain=room({.zone=false,.ambient=1.f});for(auto* q:{g.get(),plain.get()})q->update({},1.f/60);
  fresh();const auto truth=shot(r,*plain,View::Off);fresh();const auto was=shot(r,*g,View::Off),blind=shot(r,*g,View::Fresh),used=shot(r,*g,View::Adapted);
  const auto m=LabAccess::gpu(r)->darkMeter();o<<"black room: log average "<<num(m.average,5)<<", plain "<<num(m.glare,5)<<'\n';
  const double seen=correlation(blocks(truth,20),blocks(used,20)),first=correlation(blocks(truth,20),blocks(blind,20)),before=correlation(blocks(truth,20),blocks(was,20));
  o<<"brightness: before "<<num(mean(was))<<", just in "<<num(mean(blind))<<", adapted "<<num(mean(used))<<" of 255\nshapes: before "<<num(before)<<", just in "<<num(first)<<", adapted "<<num(seen)<<'\n';
  check(seen>.5,"adapted, the room's shapes are there",num(seen));check(mean(used)>mean(blind)*1.5,"far more than when you came in",num(mean(used))+" against "+num(mean(blind)));
  check(mean(used)<45,"and it is still dark",num(mean(used)));
  double black=0,off=0,lit=0;std::array<double,3> tone{};for(auto p:blind.pixels)black+=luma(p)<3;for(auto p:used.pixels){for(int c=0;c<3;++c)tone[size_t(c)]+=double(p>>(16-8*c)&255);}
  const double all=tone[0]+tone[1]+tone[2];for(auto p:used.pixels){const double l=double(p>>16&255)+double(p>>8&255)+double(p&255);if(l<24)continue;++lit;for(int c=0;c<3;++c)off+=std::fabs(double(p>>(16-8*c)&255)-l*tone[size_t(c)]/all)/l;}
  check(black/double(blind.pixels.size())<.02,"nothing is black, not even at first",num(100*black/double(blind.pixels.size()),1)+"% under 3");
  check(lit>0&&off/lit<.05,"it is all one colour",num(off/std::max(1.,lit),3));check(tone[2]>tone[0]&&tone[2]<tone[0]*2.2,"and that one leans blue",num(tone[2]/tone[0]));
  // Turning the monitor up.
  const double detail=correlation(fine(truth),fine(used)),louder=correlation(fine(truth),fine(cranked(used))),blindLouder=correlation(blocks(truth,20),blocks(cranked(blind),20));
  check(std::fabs(louder)<.12&&louder<=detail+.03,"a brighter screen finds no detail in it",num(louder,3)+" of the fine picture, "+num(detail,3)+" before");
  check(blindLouder<seen*.75,"nor the room you have not got used to",num(blindLouder)+" of its shapes");
  // The middle is the worst place to look.
  const auto strip=[&](const Image& i,double x0,double x1){double s=0;int n=0;for(int y=i.height*35/100;y<i.height*65/100;++y)for(int x=int(i.width*x0);x<int(i.width*x1);++x){s+=luma(i.pixels[size_t(y)*size_t(i.width)+size_t(x)]);++n;}return s/n;};
  Dark wall;auto w=room(wall);LabAccess::clutter(*w).clear();LabAccess::setCamera(*w,{4,21},0,kPi/2,0);w->update({},1.f/60);fresh();const auto even=shot(r,*w,View::Adapted),closing=shot(r,*w,View::Fresh);
  check(strip(even,.44,.56)<strip(even,.15,.27)*.85,"adapted, the centre is dimmer than the side",num(strip(even,.44,.56))+" against "+num(strip(even,.15,.27)));
  check(strip(closing,.44,.56)>strip(closing,.0,.1)*1.02,"not adapted, the edges go first",num(strip(closing,.44,.56))+" against "+num(strip(closing,.0,.1)));
  // The shimmer.
  auto grain=[&](const Image& a,const Image& b){double s=0;for(size_t i=0;i<a.pixels.size();++i)s+=std::fabs(luma(a.pixels[i])-luma(b.pixels[i]))/std::max(4.,luma(a.pixels[i]));return s/double(a.pixels.size());};
  const auto again=shot(r,*g,View::Adapted);LabAccess::elapsed(*g)+=.09f;const auto later=shot(r,*g,View::Adapted),blindLater=shot(r,*g,View::Fresh);
  check(worst(used,again)==0,"stopped time, stopped noise");check(grain(used,later)>.02,"the dark never holds still",num(grain(used,later),3));check(grain(used,later)<.35,"but it is not a television",num(grain(used,later),3));
  check(grain(blind,blindLater)>grain(used,later),"and there is more of it the less there is to see",num(grain(blind,blindLater),3)+" against "+num(grain(used,later),3));
  auto quiet=room({});auto& s=LabAccess::settings(*quiet);s.darkNoise=0;LabAccess::elapsed(*quiet)=1;fresh();const auto q0=shot(r,*quiet,View::Adapted);LabAccess::elapsed(*quiet)+=.09f;check(worst(q0,shot(r,*quiet,View::Adapted))==0,"SHIMMER IN THE DARK at nothing is nothing");
  s.darkVision=0;fresh();const auto none=shot(r,*quiet,View::Adapted),old=shot(r,*quiet,View::Off);check(worst(none,old)==0,"DARK VISION at nothing is the old picture");
  Image sheet(1280,720);const Image* pictures[]={&truth,&was,&blind,&used};const char* names[]={"LIGHTS ON","BEFORE","JUST IN","AFTER 14 SECONDS"};
  for(int i=0;i<4;++i){const auto half=scaled(*pictures[i],640,360);for(int y=0;y<360;++y)for(int x=0;x<640;++x)sheet.at(x+(i%2)*640,y+(i/2)*360)=half.pixels[size_t(y)*640+size_t(x)];drawText(sheet,(i%2)*640+8,(i/2)*360+8,names[i],0xffff60);}savePng("dark-room.png",sheet);}
 // 3. In, out, and at any frame rate. The whole loop: the picture, its meter, the eyes, the next picture.
 if(part("time")){struct Run {float early=0,four=0,full=0,lamp=0,after=0,return4=0;};
  auto live=[&](float hz){auto thumb=std::make_unique<SoftwareRenderer>(320,180);auto& r=*thumb;Run run;if(!r.enableHardware())return run;r.setEnvironmentInspection(true);auto g=room({});SoftwareRenderer::setDarkView(View::Live);torch(*g,true);const float dt=1/hz;
   auto go=[&](float seconds){for(int i=0,n=int(std::lround(seconds*hz));i<n;++i){g->update({},dt);LabAccess::setCamera(*g,{12,3},0,kPi/2,-6);r.render(*g);}return r.darkEyes().adapted;};
   LabAccess::setCamera(*g,{12,6.4f},0,kPi/2,-14);for(int i=0,n=int(hz*3);i<n;++i){g->update({},dt);LabAccess::setCamera(*g,{12,6.4f},0,kPi/2,-14);r.render(*g);}run.lamp=r.darkEyes().adapted;
   torch(*g,false);run.early=go(1);run.four=go(3);go(8);run.full=go(6);torch(*g,true);run.after=go(1);torch(*g,false);run.return4=go(4);return run;};
  const auto a=live(60),b=live(144);
  o<<"eyes, 0 blind to 1 adapted: by torchlight "<<num(a.lamp)<<", dark 1 s "<<num(a.early)<<", 4 s "<<num(a.four)<<", 18 s "<<num(a.full)<<", torch back on 1 s "<<num(a.after)<<", off again 4 s "<<num(a.return4)<<"\n";
  check(a.lamp<=.36f,"by torchlight they do not get used to the dark",num(a.lamp));check(a.four<a.lamp+.35f&&a.full>.98f,"it takes its time",num(a.four)+" at 4 s, "+num(a.full)+" at 18 s");
  check(a.after<.45f,"a torch undoes it in a second",num(a.after));check(a.return4<.8f,"and you wait all over again",num(a.return4));
  double apart=0;for(auto p:{std::pair{a.early,b.early},{a.four,b.four},{a.full,b.full},{a.lamp,b.lamp},{a.after,b.after},{a.return4,b.return4}})apart=std::max(apart,double(std::fabs(p.first-p.second)));
  check(apart<.03,"60 and 144 frames a second agree",num(apart,3));}
 if(part("time")){auto after=[](float hz,float seconds,float glare,float from){DarkEyes e;e.dark=1;e.adapted=from;for(int i=0,n=int(std::lround(seconds*hz));i<n;++i)e.step(1/hz,{.0005f,glare,true});return e.adapted;};
  check(std::fabs(after(30,6,.0005f,0)-after(240,6,.0005f,0))<.02f&&std::fabs(after(30,.5f,.6f,1)-after(240,.5f,.6f,1))<.005f,"thirty and two hundred and forty, too");
  const float flash=after(120,.06f,.6f,1);check(flash>.4f&&flash<.75f,"one muzzle flash costs a third to a half of it",num(1-flash));check(after(120,1,.12f,1)<.1f,"a lit room costs all of it in a second",num(after(120,1,.12f,1)));}
 // 4. Whose dark it is: the map's word, and a box's over it.
 if(part("picture")){auto off=room({.vision=0}),boxed=room({.vision=1,.box=0}),half=room({.vision=.5});for(auto* q:{off.get(),boxed.get(),half.get()})q->update({},1.f/60);
  for(auto* q:{off.get(),boxed.get()}){fresh();const auto now=shot(r,*q,View::Adapted),old=shot(r,*q,View::Off);check(worst(now,old)==0,q==off.get()?"dark_vision=0 on a map is the old picture":"dark_vision=0 on a DARK box is the old picture, in there");}
  {auto m=std::make_shared<AuthoredMapData>(*regression::room());m->definition.environment=Environment::Outdoor;DarkZone z;z.x1=0;z.y1=0;z.x2=8;z.y2=24;m->darkZones.push_back(z);Game out(regression::campaign(m));
   LabAccess::player(out).pos={18,12};const float sky=out.darkVision();LabAccess::player(out).pos={4,12};check(sky==0&&out.darkVision()==1,"under a night sky it keeps out of the way, but for a DARK box",num(sky)+" and "+num(out.darkVision()));}
  auto all=room({});all->update({},1.f/60);fresh();const double full=mean(shot(r,*all,View::Adapted));fresh();const double some=mean(shot(r,*half,View::Adapted));check(some<full*.9&&some>1,"half is half",num(some)+" against "+num(full));}
 if(part("picture")){std::string text="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|D|0\nMAP|0|Dark|0|0|2|2|0|0|2.8|0.3|psx_clear_day|0|0|0|0|0|dark_vision=0.25\nLAYER|0|0|Ground|0|0\n";
  for(int y=0;y<24;++y)text+="ROW|0|0|"+std::to_string(y)+"|"+std::string(24,'.')+"\n";text+="DARK|0|2|2|12|12|dark_vision=0.75\nCREATURE|0|0|14|6|0|eyeshine=00FF80\nCREATURE|0|1|16|6|0|eyeshine=off\n--- CUSTOM_CAMPAIGN_DATA_END ---\n";
  auto once=loadCustomCampaignText(text,"dark.rmc");auto twice=loadCustomCampaignText(exportRmc("D",{{once->maps[0],-1}}).text,"dark-again.rmc");const auto& m=*twice->maps[0];
  check(m.definition.darkVision==.25f&&m.darkZones.size()==1&&m.darkZones[0].darkVision==.75f&&m.creatureSpawns.size()==2&&m.creatureSpawns[0].traits&&m.creatureSpawns[0].traits->eyeshine==0x00FF80&&m.creatureSpawns[1].traits&&m.creatureSpawns[1].traits->eyeshine==-2,"dark_vision= and eyeshine= come back out of the map file as they went in");
  Game in(once);LabAccess::player(in).pos={5,5};const float box=in.darkVision();LabAccess::player(in).pos={18,18};check(box==.75f&&in.darkVision()==.25f,"the box where the box is, the map everywhere else",num(box)+" and "+num(in.darkVision()));}
 // 5. Eyes in the torch, past where the torch gives up; none on what has none, and none on people.
 if(part("beasts")){auto glints=[&](std::vector<CreatureSpawn> who,bool man,bool on,std::string trait=""){for(auto& b:who)if(!trait.empty()){auto t=std::make_shared<EntityTraits>();t->eyeshine=trait=="off"?-2:0x2040FF;b.traits=t;}
   auto g=room({.beasts=who,.man=man});LabAccess::clutter(*g).clear();for(auto& e:LabAccess::enemies(*g)){e.heading=-kPi/2;e.wakeState=0;}torch(*g,on);g->update({},1.f/600);for(auto& e:LabAccess::enemies(*g)){e.heading=-kPi/2;}
   LabAccess::setCamera(*g,{12,2},0,kPi/2,0);fresh();return shot(r,*g,View::Fresh);};
  auto count=[&](const Image& i,int channel=-1){int n=0;for(int y=i.height/4;y<i.height*3/4;++y)for(int x=i.width*3/8;x<i.width*5/8;++x){const auto p=i.pixels[size_t(y)*size_t(i.width)+size_t(x)];const int c[3]={int(p>>16&255),int(p>>8&255),int(p&255)};
    if(channel<0?std::max({c[0],c[1],c[2]})>110:c[channel]>110&&c[channel]>c[(channel+1)%3]*3/2&&c[channel]>c[(channel+2)%3]*3/2)++n;}return n;};
  auto at=[](CreatureKind k){CreatureSpawn s;s.kind=k;s.position={12,21};return std::vector<CreatureSpawn>{s};};
  Image faces(1280,720);int spot=0;
  for(auto [kind,name]:{std::pair{CreatureKind::Huntsman,"huntsman"},{CreatureKind::Wasp,"wasp"},{CreatureKind::Warden,"warden"},{CreatureKind::Chimera,"chimera"}}){
   const auto lit=glints(at(kind),false,true),unlit=glints(at(kind),false,false);const int on=count(lit),none=count(unlit);check(on>=2&&none==0,std::string("nineteen metres off, the ")+name+"'s eyes find the torch",std::to_string(on)+" bright pixels, "+std::to_string(none)+" with it off");
   for(int y=0;y<360;++y)for(int x=0;x<640;++x)faces.at(x+(spot%2)*640,y+(spot/2)*360)=lit.pixels[size_t(180+y)*1280+size_t(320+x)];drawText(faces,(spot%2)*640+8,(spot/2)*360+8,name,0xffff60);++spot;}
  savePng("dark-eyes.png",faces);
  check(count(glints(at(CreatureKind::Mutant),false,true))==0,"the mutant has no eyes and shows none");check(count(glints({},true,true))==0,"a man in the dark is only a man in the dark");
  check(count(glints(at(CreatureKind::Huntsman),false,true,"off"))==0,"eyeshine=off keeps them shut");const auto blue=glints(at(CreatureKind::Huntsman),false,true,"blue");check(count(blue,2)>=1&&count(blue,1)==0,"eyeshine=2040FF makes them blue",std::to_string(count(blue,2))+" blue pixels");}
 // 6. What it costs at 1080p.
 // A capture runs it as a pass of its own, so the card can time it by itself (a window's composite also counts the wait for
 // the window). That pass does a copy the composite does not: the truth is a little under this.
 if(part("cost")){auto big=std::make_unique<SoftwareRenderer>(1920,1080);if(!big->enableHardware())check(false,"a card to time it on");else{
   big->setEnvironmentInspection(true);auto black=room({}),bright=room({.lamps=true,.zone=false});black->update({},1.f/60);bright->update({},1.f/60);const bool was=perf::enabled;perf::enabled=true;
   auto time=[&](Game& g){std::vector<double> t[2];for(int block=0;block<12;++block){SoftwareRenderer::setDarkView(block%2?View::Adapted:View::Off);for(int i=0;i<16;++i){perf::costs.fill(0);big->render(g);if(i>5)t[block%2].push_back(perf::costs[perf::GpuTaa]);}}
    for(auto& v:t)std::sort(v.begin(),v.end());return std::pair{t[0][t[0].size()/2],t[1][t[1].size()/2]};};
   const auto dark=time(*black),lit=time(*bright);perf::enabled=was;o<<"cost at 1920 x 1080 (its own pass, median of 60): black room "<<num(dark.second-dark.first,3)<<" ms, lit room "<<num(lit.second-lit.first,3)<<" ms\n";
   check(dark.second>0&&dark.second-dark.first<.3,"under three tenths of a millisecond in the dark",num(dark.second-dark.first,3));
   SoftwareRenderer::setDarkView(View::Live);for(int i=0;i<90;++i){bright->update({},1.f/60);LabAccess::setCamera(*bright,{12,3},0,kPi/2,-6);big->render(*bright);}check(big->darkEyes().dark==0,"in a lit room it is off, not merely faint",num(big->darkEyes().dark,4));}}
 return ok;}
bool look(){
 BackToAuto back;const char* list=std::getenv("DARK_LOOK");if(!list)return true;std::ifstream in(list);auto hold=std::make_unique<SoftwareRenderer>(1280,720);auto& r=*hold;if(!r.enableHardware())return false;r.setEnvironmentInspection(true);
 std::ofstream o("dark-look.txt");const bool wantWindow=std::getenv("DARK_WINDOW")!=nullptr;
 for(std::string line;std::getline(in,line);){std::istringstream words(line);std::string name;int level=0;float x=0,y=0,z=0,yaw=0,pitch=0;if(!(words>>name>>level>>x>>y>>z>>yaw>>pitch)||name[0]=='#')continue;bool lamp=false,beasts=false;std::vector<std::string> states;std::string file;for(std::string w;words>>w;){lamp|=w=="torch";beasts|=w=="beasts";if(w.starts_with("set="))states.push_back(w.substr(4));if(w.starts_with("file="))file=w.substr(5);}
  std::replace(file.begin(),file.end(),'~',' ');
  auto g=file.empty()?Game::mapInspection({x,y},yaw,pitch,level,false,z,!beasts):Game(loadCustomCampaignFile(file));if(!file.empty()){if(g.level()!=level)LabAccess::loadLevel(g,level);if(!beasts)LabAccess::enemies(g).clear();}for(const auto& w:states)g.setState(stateId(w),1);
  LabAccess::setCamera(g,{x,y},z<-900?g.world().floorHeight(x,y):z,yaw,pitch);z=LabAccess::player(g).z;if(lamp)torch(g,true);LabAccess::resetRenderer(r);
  // Old and new, from the same spot.
  std::array<Image,3> p;const View views[]={View::Off,View::Fresh,View::Adapted};for(size_t i=0;i<3;++i){shot(r,g,views[i]);p[i]=shot(r,g,views[i]);}
  if(!r.hardwareActive()){o<<name<<" lost the card (too many of these at once?)\n";return false;}
  const auto m=LabAccess::gpu(r)->darkMeter();o<<name<<" map "<<level<<" darkness "<<num(g.darkness())<<" log "<<num(m.average,4)<<" plain "<<num(m.glare,4)<<" -> dark "<<num(sceneDark(m.average))<<" allowed "<<num(DarkEyes::allowed(m.glare))<<" means "<<num(mean(p[0]))<<' '<<num(mean(p[1]))<<' '<<num(mean(p[2]))<<" worst "<<worst(p[0],p[2])<<'\n';o.flush();
  for(size_t i=0;i<3;++i)savePng("dark-look-"+name+(i==0?"-before":i==1?"-fresh":"-adapted")+".png",p[i]);
  if(wantWindow){Win32Window window(1280,720,L"Depthworks dark vision check",nullptr,true);auto shown=std::make_unique<SoftwareRenderer>(DisplayWidth,DisplayHeight);if(!shown->enableHardware(window.handle()))return false;shown->setEnvironmentInspection(true);SoftwareRenderer::setDarkView(View::Auto);
   std::vector<std::uint32_t> grabbed;for(int i=0;i<40;++i){window.pump();g.setRenderScale(.67f);g.update({},1.f/60);LabAccess::setCamera(g,{x,y},z,yaw,pitch);if(i==39)shown->grabPresented(&grabbed);shown->render(g);}
   const auto size=LabAccess::gpu(*shown)->surfaceExtent();if(!grabbed.empty()&&grabbed.size()==size_t(size.first)*size_t(size.second))savePng("dark-look-"+name+"-window.png",Image::of(grabbed.data(),size.first,size.second));else o<<"no window picture: "<<grabbed.size()<<" pixels of "<<size.first<<" x "<<size.second<<'\n';}}
 return true;}
const bool numbersTube=add({.name="dark-vision",.summary="the dark as an eye has it: lit rooms untouched, shapes without colour, adapting and losing it, noise, eyes in the torch, map fields, cost; dark-vision.txt, dark-room.png, dark-eyes.png",.needsGpu=true,.standalone=numbers});
const bool lookTube=add({.name="dark-vision-look",.summary="real maps before and after dark vision, from the views listed in DARK_LOOK (dark-look-*.png)",.needsGpu=true,.standalone=look});
}
}
