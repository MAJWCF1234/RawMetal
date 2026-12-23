// Fire, heat and current through ordinary things (game/Heat.h). Nothing here is staged past "put these side by side and
// light one": what catches, what conducts, what cracks and who gets hurt is up to the materials.
//
// heat: the numbers (heat.txt). heat-film: the same as strips (heat-*.png), for eyes.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "game/EngineRegressionScene.h"
#include "game/physics/PropBodies.h"
#include "world/CampaignKit.h"
#include "world/ModelIds.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
namespace retro::lab {
namespace {
std::string num(double v,int d=2){char b[32];std::snprintf(b,sizeof b,"%.*f",d,v);return b;}
// A box of a material: any model's shape will do, the material is what is on trial.
Clutter lump(PropMaterial m,Vec2 at,float z,std::array<float,3> size,float kg,int model=model::wooden_crate){Clutter c;c.kind=7;c.model=model;c.dims=size;c.pos=c.home=at;c.z=c.homeZ=z;c.sleeping=true;auto t=std::make_shared<EntityTraits>();t->mass=kg;t->material=int(m);c.traits=t;return c;}
Clutter thing(int model,Vec2 at,float z=0,float yaw=0){Clutter c;c.kind=7;c.model=model;c.dims=Game::propTraits(model).size;c.pos=c.home=at;c.z=c.homeZ=z;c.yaw=yaw;c.sleeping=true;return c;}
Clutter bottle(Vec2 at,liquid::Kind k,float z=0){static Game filler(regression::campaign(regression::room()));auto c=thing(model::glass_bottle,at,z);filler.fillLiquid(c,k,.95f);return c;}
// The middle of a frame: the health bar is not what is being judged.
Image middle(const Image& i){const int w=i.width*11/20,h=i.height*11/20,x0=(i.width-w)/2,y0=(i.height-h)*2/5;Image o(w,h);for(int y=0;y<h;++y)for(int x=0;x<w;++x)o.at(x,y)=i.pixels[size_t(y0+y)*size_t(i.width)+size_t(x0+x)];return o;}
struct Room {
 std::unique_ptr<Game> g;SoftwareRenderer* r=nullptr;float dt=1.f/60;int frame=0,every=30;std::vector<Image> strip;Vec2 lookAt{12,12},from{0,-3};float eye=1.5f;
 explicit Room(std::vector<Vec2> men={},float hz=60,bool lead=false,bool pool=false,float light=1){dt=1/hz;auto m=regression::room();m->definition.playerStart={3,3};
  if(light<1){m->definition.ambient=.12f;m->lights.clear();m->lights.push_back({{12,9},3.1f,WorldLightMount::Ceiling,0,light,8});}
  for(size_t i=0;i<men.size();++i){auto a=regression::guard(men[i],men[i]);a.visual=ActorVisual::Cleanup;a.scale=1.75f;a.ai.armed=false;a.damageState=stateId("heat_damage_"+std::to_string(i));a.deadState=stateId("heat_dead_"+std::to_string(i));m->actorTracks.push_back(a);}
  if(pool)m->waterVolumes.push_back({14,10,18,14,-.6f,-.05f});
  // (The lead's other end is on a cell no one minds losing.)
  if(lead){kit::prop(*m,model::anl_cell_charged,2.2f,12,0,0);kit::lead(*m,{1.012f,12,1.2f},0,{0,0,.41f},2.4f,8,true,.007f);}
  g=std::make_unique<Game>(regression::campaign(m));LabAccess::player(*g).pos={3,3};LabAccess::setGod(*g,true);LabAccess::bareHands(*g);if(!lead)LabAccess::clutter(*g).clear();}
 std::vector<Clutter>& props(){return LabAccess::clutter(*g);}
 heat::State& hot(size_t i){return props()[i].heat;}
 void film(SoftwareRenderer& renderer,int n){r=&renderer;every=n;frame=0;LabAccess::resetRenderer(renderer);}
 void tick(){g->update({},dt);if(r)for(size_t i=0;i<g->npcActors().size();++i)if(g->npcActors()[i].pose.clip==4)LabAccess::humanCorpse(*r,*g,int(i));   // (whoever draws the dead also lays them)
  if(r&&frame%every==0){auto& cam=LabAccess::player(*g);const Player was=cam;const Vec2 at=lookAt+from;LabAccess::setCamera(*g,at,eye-cam.eye,std::atan2(-from.y,-from.x),-std::atan2(eye-.45f,length(from))*140.f);r->render(*g);strip.push_back(scaled(middle(Image::of(r->pixels(),r->width(),r->height())),320,180));cam=was;LabAccess::playerCamera(*g);}++frame;}
 void run(float s){for(int i=0,n=int(std::lround(s/dt));i<n;++i)tick();}
 void save(const std::string& name,int columns=6){if(strip.empty())return;const int w=320,h=180,rows=int((strip.size()+size_t(columns)-1)/size_t(columns));Image out(w*columns,h*rows,0x101010);
  for(size_t i=0;i<strip.size();++i){const int x0=int(i%size_t(columns))*w,y0=int(i/size_t(columns))*h;for(int y=0;y<h;++y)for(int x=0;x<w;++x)out.at(x0+x,y0+y)=strip[i].pixels[size_t(y)*w+x];drawText(out,x0+4,y0+4,num(double(i)*every*dt,1)+" S",0xffff60);}savePng("heat-"+name+".png",out);}
 // Tear the lead off and let it hang; where its bare end came to.
 Point3 tear(){auto& ropes=const_cast<std::vector<LeadRope>&>(LabAccess::world(*g).leadRopes());ropes[0].torn=true;ropes[0].tornAt=g->elapsed();ropes[0].sleeping=false;run(3);return ropes[0].points.back();}
};
constexpr std::array<float,3> Box{.5f,.5f,.5f};
bool numbers(){
 std::ofstream o("heat.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';o.flush();ok&=pass;};
 // 1. A row: burning wood, wood against it, steel against that, cloth against the steel, wood a stride away.
 auto row=[&](float hz){auto s=std::make_unique<Room>(std::vector<Vec2>{},hz);s->props()={lump(PropMaterial::Wood,{11,12},0,Box,9),lump(PropMaterial::Wood,{11.505f,12},0,Box,9),lump(PropMaterial::Metal,{12.01f,12},0,Box,14),lump(PropMaterial::Cloth,{12.515f,12},0,Box,3),lump(PropMaterial::Wood,{11,14},0,Box,9)};
   s->g->igniteClutter(0,0);return s;};
 {auto s=row(60);float second=-1,cloth=-1,steel=0;for(int i=0;i<60*120;++i){s->tick();if(second<0&&s->hot(1).alight)second=i/60.f;if(cloth<0&&s->hot(3).alight)cloth=i/60.f;steel=std::max(steel,s->hot(2).over);}
  o<<"A ROW: the crate beside catches at "<<num(second,1)<<" s; steel past it reaches "<<num(steel,0)<<" C over; cloth on its far side catches at "<<num(cloth,1)<<" s\n";
  check(second>2&&second<45,"wood against burning wood catches, in its own time");check(steel>150,"steel against a fire gets hot");check(!s->hot(2).alight,"and does not burn");check(cloth>second,"and lights the cloth on its far side, after");
  check(!s->hot(4).alight&&s->hot(4).over<60&&s->hot(4).burnt==0,"wood a stride and a half away is left alone ("+num(s->hot(4).over,0)+" C over)");
  auto a=row(60),b=row(60),c=row(144);a->run(40);b->run(40);c->run(40);bool same=true,alike=true;for(size_t i=0;i<5;++i){same&=a->hot(i).over==b->hot(i).over&&a->hot(i).burnt==b->hot(i).burnt;alike&=std::fabs(a->hot(i).burnt-c->hot(i).burnt)<.02f&&a->hot(i).alight==c->hot(i).alight;}
  check(same,"the same twice, to the bit");check(alike,"60 and 144 frames a second burn alike");}
 // 2. Burnt out: black, and quiet again.
 {Room s;s.props()={lump(PropMaterial::Cardboard,{12,12},0,{.4f,.4f,.4f},1)};s.g->igniteClutter(0,0);float out=-1;for(int i=0;i<60*90&&out<0;++i){s.tick();if(!s.hot(0).alight)out=i/60.f;}s.run(15);
  o<<"A CARDBOARD BOX burns for "<<num(out,1)<<" s\n";check(out>5&&out<60&&s.hot(0).burnt>=1,"a cardboard box burns out to char");check(s.g->fires().empty(),"and the last of its smoke goes");check(!s.g->igniteClutter(0,0),"char does not light again");}
 // 3. Water on it; and oil under it.
 {Room s;s.props()={lump(PropMaterial::Wood,{12,12},0,{.35f,.35f,.35f},4)};s.g->igniteClutter(0,0);s.run(5);const bool lit=s.hot(0).alight;auto b=bottle({12,12},liquid::Kind::Water,.6f);s.props().push_back(b);LabAccess::breakClutter(*s.g,1,{0,0,-1});s.run(1.5f);
  check(lit&&!s.hot(0).alight,"a bottle of water broken over a burning box puts it out (wet "+num(s.hot(0).wet)+")");
  Room d;d.props()={lump(PropMaterial::Wood,{12,12},0,{.35f,.35f,.35f},4)};d.g->igniteClutter(0,0);d.run(6.5f);check(d.hot(0).alight,"without it, it burns on");}
 {Room s;s.props()={lump(PropMaterial::Cardboard,{12.45f,12},0,{.4f,.4f,.4f},1),bottle({12,12},liquid::Kind::Oil,.3f)};LabAccess::breakClutter(*s.g,1,{0,0,-1});s.run(1.5f);const auto n=s.g->puddles().size();const bool cold=s.g->fires().empty();
  const auto at=n?s.g->puddles()[0].at:Point3{12,12,0};BulletImpact m{{at.x,at.y},at.z+.01f,{0,0},s.g->elapsed()+.02f,0,false,0,0};LabAccess::impacts(*s.g).push_back(m);s.run(1);const bool lit=std::any_of(s.g->puddles().begin(),s.g->puddles().end(),[](const auto& p){return p.alight>0;});float box=-1;for(int i=0;i<60*30&&box<0;++i){s.tick();if(s.hot(0).alight)box=i/60.f;}
  check(n>0&&cold&&lit,"spilt oil lies there until a round lands in it, and then it burns");check(box>=0,"and lights the box beside it ("+num(box,1)+" s)");s.run(60);check(std::none_of(s.g->puddles().begin(),s.g->puddles().end(),[](const auto& p){return p.alight>0;}),"and burns away");}
 // A bottle of oil in a fire: nobody touches anything.
 {Room s;s.props()={lump(PropMaterial::Wood,{12,12},0,Box,9),bottle({12.33f,12},liquid::Kind::Oil)};s.g->igniteClutter(0,0);float crack=-1,oil=-1;for(int i=0;i<60*60&&oil<0;++i){s.tick();if(crack<0&&s.props()[1].broken)crack=i/60.f;for(const auto& p:s.g->puddles())if(p.alight>0)oil=i/60.f;}
  check(crack>0&&oil>=crack,"a bottle of oil beside a fire cracks ("+num(crack,1)+" s) and what it held burns");}
 // 4. Current: down a torn lead into steel, through steel that touches it and water it stands in, and not through wood.
 {Room s({{2.915f,11.64f}},60,true);const Point3 tip=s.tear();auto& p=s.props();o<<"THE LEAD'S END came to "<<num(tip.x)<<","<<num(tip.y)<<","<<num(tip.z)<<"\n";const size_t first=p.size();const float x=tip.x+.26f;
  p.push_back(lump(PropMaterial::Metal,{x,tip.y},0,{.5f,.4f,.5f},14));p.push_back(lump(PropMaterial::Metal,{x+.505f,tip.y},0,{.5f,.4f,.5f},14));p.push_back(lump(PropMaterial::Wood,{x+1.01f,tip.y},0,{.5f,.4f,.5f},9));p.push_back(lump(PropMaterial::Metal,{x+1.515f,tip.y},0,{.5f,.4f,.5f},14));
  auto& ropes=const_cast<std::vector<LeadRope>&>(LabAccess::world(*s.g).leadRopes());for(auto* c:{&p[first]})c->z=0;s.run(.5f);const float gap=std::fabs(ropes[0].points.back().x-(p[first].pos.x-.25f));
  o<<"  end "<<num(gap*100,1)<<" cm off the steel\n";
  check(s.hot(first).live&&s.hot(first+1).live,"steel at a live end is live, and so is the steel touching it");check(!s.hot(first+2).live&&!s.hot(first+3).live,"wood stops it");
  auto& man=LabAccess::friendlies(*s.g)[0];const int before=0;   // (thrown off it the first time: that counts)
  s.run(.6f);o<<"  he stands at "<<num(man.pose.position.x)<<","<<num(man.pose.position.y)<<"\n";const int hurt=s.g->state(stateId("heat_damage_0"))-before;check(hurt>0,"a man leaning on the far end of it is shocked ("+std::to_string(hurt)+")");
  // Me too.
  LabAccess::setGod(*s.g,false);auto& me=LabAccess::player(*s.g);me.health=100;me.pos={x,tip.y+.42f};s.run(.3f);check(me.health<100&&me.health>70,"and so am I ("+num(100-me.health,0)+")");}
 {Room s({},60,false,true);LabAccess::clutter(*s.g).clear();Hazard h;h.kind=Hazard::Kind::Electricity;(void)h;
  // (Pool, no source: a drowned drum in quiet water is a drum.)
  s.props()={lump(PropMaterial::Metal,{16,12},-.6f,Box,14)};s.run(1);check(!s.hot(0).live,"with nothing live about, nothing is");}
 // 5. Saves.
 {auto s=row(60);s->run(30);std::vector<heat::State> was;for(auto& c:s->props())was.push_back(c.heat);const auto bytes=LabAccess::encodeSave(*s->g);for(auto& c:s->props())c.heat={};const bool loaded=LabAccess::decodeSave(*s->g,bytes);bool same=loaded&&s->props().size()==was.size();for(size_t i=0;same&&i<was.size();++i)same=s->hot(i).over==was[i].over&&s->hot(i).burnt==was[i].burnt&&s->hot(i).alight==was[i].alight;
  check(same,"saved and loaded, everything is as hot, as burnt and as alight");s->run(1);check(!s->g->fires().empty(),"and goes on burning");}
 // 6. Cost.
 {using Clock=std::chrono::steady_clock;auto cost=[&](int n,int lit){Room s;for(int i=0;i<n;++i)s.props().push_back(lump(i%3==2?PropMaterial::Metal:PropMaterial::Wood,{4.5f+1.4f*float(i%10),6.f+1.4f*float(i/10)},0,Box,9));for(int i=0;i<lit;++i)s.g->igniteClutter(0,size_t(i*n/std::max(1,lit)));s.run(1);
   double ms=0,worst=0;for(int i=0;i<120;++i){const auto t=Clock::now();LabAccess::heatStep(*s.g,s.dt);const double d=std::chrono::duration<double,std::milli>(Clock::now()-t).count();ms+=d;worst=std::max(worst,d);}o<<"COST: "<<n<<" props, "<<lit<<" alight: "<<num(ms/120,4)<<" ms a frame (worst "<<num(worst,3)<<")\n";return ms/120;};
  const double cold=cost(100,0);cost(100,10);const double hot=cost(100,40);check(cold<.01,"a hundred cold props cost nothing worth measuring");check(hot<.5,"forty fires cost under half a millisecond a frame");}
 return ok;}
bool film(){
 auto storage=std::make_unique<SoftwareRenderer>(640,360);auto& r=*storage;if(!r.enableHardware())return false;r.setEnvironmentInspection(false);
 {Room s({},60,false,false,.45f);s.props()={thing(model::wooden_crate,{11.2f,12}),thing(model::wooden_crate,{11.93f,12.03f},0,.05f),thing(model::prop_cardboard_box,{12.62f,12}),thing(model::psx_locker,{13.3f,12.2f})};s.film(r,300);s.lookAt={12.2f,12};s.from={.4f,-3.4f};s.g->igniteClutter(0,0);s.run(89.9f);s.save("spread");}
 {Room s({},60,false,false,.45f);s.props()={thing(model::prop_cardboard_box,{12.4f,12}),bottle({12,12},liquid::Kind::Oil,.5f),bottle({12.1f,11.7f},liquid::Kind::Water,1.2f)};s.film(r,60);s.lookAt={12.2f,12};s.from={.2f,-2.4f};LabAccess::breakClutter(*s.g,1,{0,0,-1});s.run(1);if(!s.g->puddles().empty())s.g->igniteOil(0,s.g->puddles()[0].at,.2f);s.run(16.9f);s.save("oil");}
 {Room s({},60,false,false,.45f);s.props()={thing(model::prop_cardboard_box,{12,12})};s.film(r,30);s.from={.2f,-2.2f};s.g->igniteClutter(0,0);s.run(4);s.props().push_back(bottle({12,12},liquid::Kind::Water,.7f));LabAccess::breakClutter(*s.g,1,{0,0,-1});s.run(4.9f);s.save("doused");}
 {Room s({{2.915f,11.62f}},60,true,false,.45f);const Point3 tip=s.tear();auto& p=s.props();const float x=tip.x+.26f;p.push_back(lump(PropMaterial::Metal,{x,tip.y},0,{.5f,.4f,.5f},14,model::metal_shelf));p.back().dims={.5f,.4f,1.1f};p.push_back(p.back());p.back().pos.x+=.505f;p.back().home=p.back().pos;s.lookAt={x+.4f,tip.y-.2f};s.from={1.5f,-2.4f};s.film(r,6);s.run(2.35f);s.save("current");}
 return true;}
// Somebody on his feet set alight, the dead beside a fire, a creature, and a curtain: the renderer lays the dead, so this one
// needs it. burn.txt says what happened; burn-*.png is what it looked like.
bool bodies(){
 std::ofstream o("burn.txt");bool ok=true;auto check=[&](bool pass,const std::string& what){o<<(pass?"PASS ":"FAIL ")<<what<<'\n';o.flush();ok&=pass;};
 auto storage=std::make_unique<SoftwareRenderer>(640,360);auto& r=*storage;if(!r.enableHardware())return false;r.setEnvironmentInspection(false);
 using heat::Flesh;auto health=[](Game& g,int i){const auto& t=g.npcActors()[size_t(i)].track();return t.health-g.state(t.damageState);};auto dead=[](Game& g,int i){return g.state(g.npcActors()[size_t(i)].track().deadState)!=0;};
 {// He stands in burning oil: he catches, runs about in it, dies of it, and goes on burning where he fell.
  Room s({{12,12}},60,false,false,.45f);s.props()={thing(model::prop_cardboard_box,{12.5f,12}),bottle({12.05f,12},liquid::Kind::Oil,.4f)};s.film(r,45);s.lookAt={12.1f,12};s.from={.3f,-5.2f};s.eye=1.7f;s.run(.3f);LabAccess::breakClutter(*s.g,1,{0,0,-1});s.run(.8f);
  const int before=health(*s.g,0);s.g->igniteOil(0,{12,12,0},.6f);float caught=-1,died=-1,ran=0;for(int i=0;i<60*22;++i){s.tick();const auto& n=s.g->npcActors()[0];if(caught<0&&s.g->fleshAlight(Flesh::Person,0,0))caught=float(i)/60;if(died<0&&dead(*s.g,0))died=float(i)/60;if(died<0)ran=std::max(ran,length(n.pose.position-Vec2{12,12}));}
  o<<"A MAN IN BURNING OIL: "<<before<<" health, catches at "<<num(caught,1)<<" s, gets "<<num(ran,2)<<" m from where he stood, dies at "<<num(died,1)<<" s\n";
  check(caught>.2f&&caught<3,"in flames he catches");check(ran>.3f,"and does not stand there for it");check(died>caught&&died-caught<10,"it kills him");
  const float burnt=s.g->fleshBurnt(Flesh::Person,0,0);check(s.g->fleshAlight(Flesh::Person,0,0)&&burnt>.2f,"he goes on burning where he fell ("+num(burnt)+" gone)");
  const std::string kept=LabAccess::encodeSave(*s.g);s.run(.5f);check(LabAccess::decodeSave(*s.g,kept)&&std::fabs(s.g->fleshBurnt(Flesh::Person,0,0)-burnt)<.02f&&s.g->fleshAlight(Flesh::Person,0,0),"a save keeps him burning");
  s.save("burn-man",8);float out=-1;s.every=100000;for(int i=0;i<60*50&&out<0;++i){s.tick();if(!s.g->fleshAlight(Flesh::Person,0,0))out=float(i)/60;}check(out>0&&s.g->fleshBurnt(Flesh::Person,0,0)>=1,"and burns out to char ("+num(out,0)+" s on)");}
 {// Set alight and put out: he lives.
  Room s({{12,12}},60,false,false,.45f);s.run(.3f);s.g->igniteFlesh(Flesh::Person,0,0);s.run(.8f);const int hurt=health(*s.g,0);const auto at=s.g->npcActors()[0].pose;s.props().push_back(bottle(at.position,liquid::Kind::Water,1.75f));LabAccess::breakClutter(*s.g,s.props().size()-1,{0,0,-1});s.run(1.2f);
  check(!s.g->fleshAlight(Flesh::Person,0,0)&&!dead(*s.g,0),"a bottle of water over him puts him out");const int then=health(*s.g,0);s.run(3);check(health(*s.g,0)>=then,"and it stops hurting ("+std::to_string(hurt)+" to "+std::to_string(health(*s.g,0))+")");}
 {// A dead man beside a burning crate, and the room round him.
  Room s({{12,12},{4,20}},60,false,false,.45f);s.film(r,120);s.lookAt={12.2f,12};s.from={.3f,-3.2f};LabAccess::hurtNpc(*s.g,0,1000,{12,11});s.run(3);Point3 lies{12,12,.1f};for(const auto& [key,c]:s.g->corpsePoses())if(!c.sections.empty())lies={c.sections[0][0],c.sections[0][1],c.sections[0][2]};
  s.props().push_back(thing(model::prop_cardboard_box,{lies.x+.3f,lies.y+.05f}));s.g->igniteClutter(0,s.props().size()-1);float caught=-1;for(int i=0;i<60*18;++i){s.tick();if(caught<0&&s.g->fleshAlight(Flesh::Person,0,0))caught=float(i)/60;}
  o<<"A DEAD MAN BESIDE A FIRE: catches at "<<num(caught,1)<<" s\n";check(caught>0,"the dead catch from what burns beside them");check(!s.g->fleshAlight(Flesh::Person,0,1)&&s.g->fleshBurnt(Flesh::Person,0,1)==0,"a man across the room is not touched");s.save("burn-dead",6);}
 {// A curtain lit at its foot: up it goes, and what hung below the hole comes down.
  auto s=std::make_unique<Room>(std::vector<Vec2>{},60.f,false,false,.45f);auto m=regression::room();m->definition.playerStart={3,3};m->definition.ambient=.12f;m->lights.clear();m->lights.push_back({{12,9},3.1f,WorldLightMount::Ceiling,0,.45f,8});
  ClothSpec c;c.kind=ClothKind::Curtain;c.at={11,12,2.3f};c.to={13,12,2.3f};c.drop=2.1f;m->cloths.push_back(c);c=ClothSpec{};c.kind=ClothKind::Strap;c.at={13.6f,12,2.2f};c.length=1.4f;c.alight=true;m->cloths.push_back(c);c=ClothSpec{};c.kind=ClothKind::Cable;c.at={10.3f,12,1.9f};c.to={11.1f,11.9f,1.9f};m->cloths.push_back(c);
  s->g=std::make_unique<Game>(regression::campaign(m));auto& g=*s->g;LabAccess::player(g).pos={3,3};LabAccess::setGod(g,true);LabAccess::bareHands(g);LabAccess::clutter(g).clear();s->film(r,45);s->lookAt={12.1f,12};s->from={.2f,-3.4f};s->eye=1.4f;
  s->run(1);check(g.clothBurnt(1)!=nullptr,"a strap the map says is alight is");check(!g.igniteCloth(2,1),"a cable does not burn");const auto* run=g.clothRun(0);g.igniteCloth(0,(run->rows-1)*run->cols+run->cols/2);
  float top=-1,all=-1,low=9;for(int i=0;i<60*22;++i){s->tick();const auto* b=g.clothBurnt(0);if(!b)continue;run=g.clothRun(0);int gone=0;for(int k=0;k<int(b->size());++k){gone+=(*b)[size_t(k)]>=1;if(k<run->cols&&top<0&&(*b)[size_t(k)]>0)top=float(i)/60;if((*b)[size_t(k)]<1)low=std::min(low,run->space.bodies[size_t(k)].x.z);}if(all<0&&gone>=int(b->size())*9/10)all=float(i)/60;}
  o<<"A CURTAIN LIT AT ITS FOOT: the rail at "<<num(top,1)<<" s, nine tenths gone at "<<num(all,1)<<" s, lowest scrap "<<num(low,2)<<" m\n";
  check(top>1.5f&&top<14,"it reaches the rail in its own time");check(all>top,"and takes the lot");check(low<.12f,"what the fire cut loose came down");s->save("burn-curtain",8);}
 {// Water on half of a curtain.
  auto m=regression::room();m->definition.playerStart={3,3};ClothSpec c;c.kind=ClothKind::Curtain;c.at={11,12,2.3f};c.to={13,12,2.3f};c.drop=2.1f;m->cloths.push_back(c);Game g(regression::campaign(m));LabAccess::setGod(g,true);for(int i=0;i<30;++i)g.update({},1.f/60);
  const auto* run=g.clothRun(0);g.igniteCloth(0,(run->rows-1)*run->cols);for(int i=0;i<60*5;++i)g.update({},1.f/60);const std::string kept=LabAccess::encodeSave(g);auto gone=[](const Game& q){int n=0;for(float b:*q.clothBurnt(0))n+=b>=1;return n;};const int was=gone(g);
  Game back(regression::campaign(m));const bool loaded=LabAccess::decodeSave(back,kept);for(int i=0;i<6;++i)back.update({},1.f/60);int cut=0;if(const auto* q=back.clothRun(0))for(int k=0;k<q->beads;++k)cut+=q->isGone(k);check(loaded&&was>0&&cut>=was&&cut<was+12,"a save keeps the hole in it ("+std::to_string(was)+" beads, "+std::to_string(cut)+" after)");}
 // Cost: ten men alight at once.
 {std::vector<Vec2> men;for(int i=0;i<10;++i)men.push_back({5.f+1.5f*float(i),12});Room s(men);s.run(.3f);for(int i=0;i<10;++i)s.g->igniteFlesh(Flesh::Person,0,i);using Clock=std::chrono::steady_clock;double ms=0;for(int i=0;i<120;++i){const auto t=Clock::now();LabAccess::heatStep(*s.g,s.dt);ms+=std::chrono::duration<double,std::milli>(Clock::now()-t).count();}
  o<<"COST: ten men alight "<<num(ms/120,4)<<" ms a frame\n";check(ms/120<.5,"ten men on fire cost under half a millisecond a frame");}
 return ok;}
const bool burnTube=add({.name="burn-bodies",.summary="people alive and dead, a curtain and a strap on fire: catching, spreading, water, saves, cost; burn.txt and burn-*.png",.needsGpu=true,.standalone=bodies});
const bool heatTube=add({.name="heat",.summary="fire, heat and current by material: what catches, what conducts, water, oil, a torn lead, saves, 60 and 144 frames a second, cost",.standalone=numbers});
const bool filmTube=add({.name="heat-film",.summary="things burning and live steel as strips for judging (heat-*.png)",.needsGpu=true,.standalone=film});
}
}
