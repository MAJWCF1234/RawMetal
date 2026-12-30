#include "Game.h"
#include "../net/Loopback.h"
#include "../net/Match.h"
#include "../world/CustomCampaign.h"
#include "../world/CampaignExport.h"
#include "../world/ModelIds.h"
#include <cmath>
#include <filesystem>
#include <fstream>
// Machinery (Machinery.h): a wall at an angle, everything that moves, everything that hands out, eats or keeps things; rows of
// copies; a save in the middle; and a guest who sees and does the same. --each-test=machinery, and engine.machinery in the lab.
namespace retro {
namespace {
constexpr int Tin=model::dress_paint_can;   // small, square, and nobody minds what happens to it
std::string machineryText(){
 std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Machinery|0\nMULTIPLAYER|coop=1\nMAP|0|Works|0|0|12|21|0|0|6|0.05|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int row=0;row<24;++row){std::string r(24,'.');r.front()=r.back()='#';if(row==0||row==23)r=std::string(24,'#');t+="ROW|0|0|"+std::to_string(row)+"|"+r+"\n";}
 // A wall at 45 degrees; a deck that slides four metres east when told; a door that turns a quarter; a wheel that never stops.
 t+="STRUCT|0|2|4|6|4.2|0|3|0|15|1|angle=45\n"
  "MOVER|0|9|3|name=deck|dx=4|seconds=2|when=go\nSTRUCT|0|8|2|10|4|0.9|1.1|0|15|1|mover=deck\nLIGHT|0|9|3|2.5|0|0|1|5|4000|0|mover=deck\nFIXTURE|0|57|9|2.4|1.1|0.3|0.3|0.3|0|0|1|mover=deck\n"
  "MOVER|0|18|3|name=gate|turn=90|seconds=1\nSTRUCT|0|18|2.9|20|3.1|0|2.4|0|15|1|mover=gate\n"
  "MOVER|0|21|7|name=wheel|spin=90\nSTRUCT|0|20|6|22|8|0.1|0.2|0|15|1|mover=wheel\n"
  "MOVER|0|15|1|name=press|dz=-2.2|seconds=1|when=crush\nSTRUCT|0|14|0.99|16|2.5|2.6|3|0|15|1|mover=press\n"
  // A belt east, and one that puts the bottles off to its right.
  "CONVEYOR|0|4|8|0.7|5|0.8|1.5708|speed=1.2|when=belts\nCONVEYOR|0|12|8|0.7|6|0.8|1.5708|speed=1|takes=odd|side=right|sets=sorted\n"
  // A line that goes downhill, is thrown along and is stopped.
  "TRACK|0|2|12|0.8|6|12|0\nTRACK|0|6|12|0|10|12|0|powered|speed=3\nTRACK|0|10|12|0|14|12|0|brake|when=stop|sets=atstop\nTRACK|0|14|12|0|20|12|0\nCART|0|2.1|12|name=tub\n"
  "CHUTE|0|3|15|1.2|8|15|1.5|via=0,0,1.6;5,0,1.6|speed=5|sets=piped\n"
  "MACHINE|0|dispenser|12|16|0|0|gives="+std::to_string(Tin)+"|when=want|count=3|name=vend|sets=given\nMACHINE|0|maker|18|17|0|0|gives="+std::to_string(Tin)+"|wants=part*2|seconds=1|name=mill|sets=milled\n"
  "STORAGE|0|chest|3|19|0|0|name=box|count=inbox|full=fullbox|open=boxopen\nSTORAGE|0|crate|6|19|0|0|needs=key|locked=NAILED SHUT|start=shut\nSTORAGE|0|shelf|9|19|0|0|count=onshelf\n"
  "PRIM|0|column|3|22|0|0.2|0.2|1.5|0|15|1|repeat=4x1x2|step=1.2,0,2|name=post\nPRIM|0|bars|12|20|0|2|0.04|2.4|0|11|1|gap=0.12\nSTRUCT|0|14|20|16|20.1|0|2|0|17|1|glass=c03020\n"
  "CLUTTER|0|0|12|22|-999|0\n";
 return t+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";
}
}
bool Game::testMachinery(std::ostream& report){
 bool ok=true;const float dt=1.f/60;auto check=[&](bool c,const std::string& what){report<<(c?"PASS ":"FAIL ")<<what<<'\n';report.flush();ok&=c;return c;};
 const auto one=[](float v){char b[32];std::snprintf(b,sizeof b,"%.2f",double(v));return std::string(b);};const auto S=[](const char* n){return stateId(n);};
 try{
 const std::string source=machineryText();const auto campaign=loadCustomCampaignText(source,"Machinery.rmc");
 {auto g=std::make_unique<Game>(campaign);g->m_netSlot=0;auto run=[&](float s){for(int i=0,n=int(s/dt+.5f);i<n;++i)g->update(InputState{},dt);};auto is=[&](const char* n){return g->state(S(n));};
  const auto put=[&](Vec2 at,float z,float angle){g->m_player.pos=at;g->m_player.z=z;g->m_player.angle=angle;g->m_player.pitch=-10;g->m_velocity={};g->m_player.verticalVelocity=0;run(.1f);};
  const auto press=[&]{InputState in;in.use=true;g->update(in,dt);g->update(InputState{},dt);};const auto hint=[&]{const char* h=g->interactionHint();return std::string(h?h:"nothing");};
  const float tall=Player::StandingHeight;run(.1f);const World& w=g->world();
  // ---- At an angle.
  check(!w.fits(4,4.1f,0,tall)&&!w.fits(3,3.1f,0,tall)&&w.fits(2.4f,4.1f,0,tall)&&w.fits(5.7f,4.1f,0,tall),"the wall stands where it was turned to, and not where it was drawn");
  check(w.supportBelow(3.f,3.1f,5)>2.9f&&w.structureSupportBelow(3.f,3.1f,.2f,5)>2.9f&&w.supportBelow(2.3f,4.1f,5)<.1f,"there is a top to stand on, along its length");
  check(!w.structureSegmentClear({3,5},0,{4.8f,3.4f},tall)&&w.structureSegmentClear({2.2f,5},0,{2.2f,2},tall),"nobody walks through it, and anybody walks past");
  check(!w.lightRayClear({3,5},1,{5,3.2f},1)&&w.lightRayClear({3,5},1,{5,6.5f},1),"it throws a shadow");
  {Point3 n;const float t=w.shotFraction({3,5.1f,1},{5,3.1f,1},n);check(t<.7f&&t>.3f&&n.x*n.y<0&&std::fabs(std::fabs(n.x)-.707f)<.02f,"a round stops on its face, square to it ("+one(n.x)+", "+one(n.y)+")");}
  // ---- Movers.
  check(is("deck_at")==1&&w.supportBelow(9,3,3)>1.05f&&w.lights()[0].position.x==9,"the deck is at home");put({9,3},1.1f,0);
  g->setState(S("go"),1);run(1);const float mid=w.movers()[0].pose.x;check(mid>1&&mid<3&&std::fabs(g->m_player.pos.x-9-mid)<.03f&&std::fabs(g->m_player.z-1.1f)<.02f,"half way, with a rider aboard: "+one(mid)+" metres, and "+one(g->m_player.pos.x-9));
  {const auto saved=g->encodeSave();auto b=std::make_unique<Game>(campaign);b->m_netSlot=0;const bool in=b->decodeSave(saved);b->update({},0);check(in&&std::fabs(b->world().movers()[0].pose.x-mid)<.03f,"a save keeps it there");}
  run(1.5f);check(is("deck_at")==2&&std::fabs(g->m_player.pos.x-13)<.03f&&std::fabs(w.lights()[0].position.x-13)<.01f&&w.supportBelow(9,3,3)<.1f,"it gets there, with everything that was on it");
  {bool fixture=false;for(const auto& p:w.placements())if(p.fixture>=0)fixture=std::fabs(p.now.x-13)<.01f;check(fixture,"and the thing screwed to it");}
  put({11,8.9f},0,0);g->setState(S("go"),0);run(3);check(is("deck_at")==1,"told no, it goes home");
  // Somebody in the way of a gate is put aside; under a press he is not.
  put({18.6f,3.5f},0,0);g->setState(S("gate_go"),1);run(2);check(is("gate_at")==2&&w.fits(19.5f,3,0,tall)&&!w.fits(18,4.5f,0,tall)&&g->hullFits(g->m_player.pos,g->m_player.z,tall),"the gate swings a quarter turn and pushes whoever was in its road ("+std::to_string(is("gate_at"))+", "+std::to_string(is("gate_mm"))+", "+one(w.movers()[1].pose.angle())+"; "+one(g->m_player.pos.x)+", "+one(g->m_player.pos.y)+")");
  put({15,1.9f},0,0);g->setState(S("crush"),1);run(2);const float ram=2.6f+w.movers()[3].pose.z;check((ram>=tall-.02f||length(g->m_player.pos-Vec2{15,1.9f})>.4f)&&g->hullFits(g->m_player.pos,g->m_player.z,g->m_player.hullHeight()),"nobody is inside the press ("+one(ram)+")");
  put({12,14},0,0);run(1);check(is("press_at")==2,"and it finishes once they are out");
  {const float before=w.movers()[2].pose.angle();run(1);const float turned=std::fabs(std::remainder(w.movers()[2].pose.angle()-before,kTwoPi));check(std::fabs(turned-kPi/2)<.06f,"the wheel does its quarter turn a second ("+one(turned)+")");}
  // ---- Belts.
  auto& prop=g->m_clutter;const auto drop=[&](Vec2 at,float z,const char* group,Point3 size={.2f,.2f,.2f}){auto& c=prop.back();c.model=Tin;c.dims={size.x,size.y,size.z};c.pos=at;c.z=z;c.velocity={};c.vz=c.spin=c.pitch=c.roll=c.pitchSpeed=c.rollSpeed=0;c.sleeping=false;c.broken=false;c.damage=0;
   if(group){auto t=std::make_shared<EntityTraits>();t->group=S(group);c.traits=t;}else c.traits=nullptr;};
  drop({2.2f,8},.72f,nullptr);run(1);check(std::fabs(prop.back().pos.x-2.2f)<.1f,"on a belt that is off a thing stays where it is");g->setState(S("belts"),1);run(1.5f);check(prop.back().pos.x>3.2f&&prop.back().z>.65f,"on one that runs it is carried ("+one(prop.back().pos.x)+")");
  put({2.5f,8},.7f,0);run(1.5f);check(g->m_player.pos.x>3.6f&&g->m_player.z>.65f,"so is anybody standing on it ("+one(g->m_player.pos.x)+")");put({12,14},0,0);
  drop({9.4f,8},.72f,nullptr);run(7);check(prop.back().pos.x>14.5f&&!is("sorted"),"what the filter was not told about goes straight on ("+one(prop.back().pos.x)+")");
  drop({9.4f,8},.72f,"odd");run(5);check(is("sorted")==1&&prop.back().pos.y>8.4f&&prop.back().pos.x<13.5f,"what it was goes off to the right, and is counted ("+one(prop.back().pos.x)+", "+one(prop.back().pos.y)+")");
  // ---- The cart.
  const auto& cart=w.carts()[0];check(cart.section==1||cart.at.x>4,"on a slope a cart does not wait to be asked");
  g->setState(cart.place,101);g->setState(cart.pace,100000);run(.05f);{const float x=cart.at.x;run(1.2f);check(cart.at.x>x+.2f,"it runs down by itself ("+one(cart.v)+" m/s)");}
  g->setState(S("stop"),1);run(9);check(cart.section==2&&cart.v==0&&is("atstop")==1,"the powered rail throws it on and the brake holds it (rail "+std::to_string(cart.section)+", "+one(cart.v)+")");
  put({cart.at.x,cart.at.y+1.25f},0,-kPi/2);check(hint()=="E / GET IN","from the side: \""+hint()+"\"");press();run(1);check(std::fabs(g->m_player.z-cart.at.z-MineCart::Floor)<.05f,"and in");
  g->setState(S("stop"),0);g->m_player.angle=0;check(hint()=="E / PUSH","looking along the line from inside: \""+hint()+"\"");{const float x=cart.at.x;press();run(1);check(cart.at.x>x+1&&std::fabs(g->m_player.pos.x-cart.at.x)<.5f,"pushed off, with somebody in it ("+one(cart.at.x-x)+" m)");}
  run(4);g->m_player.angle=kPi/2;press();run(1);check(g->m_player.z<.1f&&std::fabs(g->m_player.pos.y-cart.at.y)>.7f,"and out again");
  // ---- The pipe.
  put({12,14},0,0);drop({3,15},1.1f,nullptr);run(.6f);{const float z=prop.back().z;check(z>1.5f,"the pipe takes it ("+one(z)+")");}run(2.5f);check(is("piped")==1&&prop.back().pos.x>7.6f&&prop.back().z<.8f,"and hands it out at the other end ("+one(prop.back().pos.x)+")");
  // ---- Machines.
  const auto stock=[&](int first){int out=0;for(int i=0;i<3;++i)out+=!prop[size_t(first+i)].broken;return out;};const int vend=w.itemMachines()[0].firstSpawn;check(stock(vend)==0,"nothing has come out of the wall yet");
  g->setState(S("want"),1);run(1);check(stock(vend)==1&&is("given")==1&&!prop[size_t(vend)].broken&&prop[size_t(vend)].pos.y>16.4f,"told once, one comes out, at the front");g->setState(S("want"),0);run(.1f);g->setState(S("want"),1);run(1);check(stock(vend)==2,"told again, another");
  {const auto saved=g->encodeSave();auto b=std::make_unique<Game>(campaign);b->m_netSlot=0;const bool in=b->decodeSave(saved);for(int i=0;i<30;++i)b->update(InputState{},dt);int out=0;for(int i=0;i<3;++i)out+=!b->m_clutter[size_t(vend+i)].broken;check(in&&out==2&&length(b->m_clutter[size_t(vend)].pos-prop[size_t(vend)].pos)<.2f,"a save has the same two, lying where they lay");}
  for(int i=0;i<2;++i){g->setState(S("want"),0);run(.1f);g->setState(S("want"),1);run(.5f);}check(is("given")==4&&stock(vend)==3,"out of stock, it takes the first one back and gives you that");
  drop({17.2f,17},1.1f,"part");run(1);check(g->state(w.itemMachines()[1].wants[0].have)==1&&prop.back().broken,"the maker eats a part");drop({17.2f,17},1.1f,nullptr);run(1);check(!prop.back().broken,"and leaves what it has no use for");
  drop({17.2f,17},1.1f,"part");run(.5f);check(is("mill_busy")>0,"two, and it goes to work");run(2);check(is("milled")==1&&!prop[size_t(w.itemMachines()[1].firstSpawn)].broken&&prop[size_t(w.itemMachines()[1].firstSpawn)].pos.x>18.3f,"and there is what it makes, in the tray");
  // ---- Boxes.
  put({3,20.1f},0,-kPi/2);g->m_player.pitch=-90;run(.1f);check(hint()=="E / OPEN IT","a chest: \""+hint()+"\"");check(w.shotFraction({3,19,2},{3,19,.2f},*std::make_unique<Point3>())<.95f,"shut, there is a lid on it");
  press();run(1);check(is("boxopen")==1&&w.storages()[0].swing==1,"open");drop({3,19},.7f,nullptr,{.15f,.15f,.15f});run(1.5f);check(is("inbox")==1&&is("fullbox")==17&&prop.back().z<.2f,"something dropped in it is in it: "+std::to_string(is("inbox"))+", "+std::to_string(is("fullbox"))+"% full");
  g->setState(S("boxopen"),0);run(1);g->m_player.pitch=-90;check(hint()=="E / OPEN IT"&&g->nearbyClutter()<0,"shut in it, nobody can reach it");
  put({6,20.4f},0,-kPi/2);g->m_player.pitch=-50;run(.1f);check(hint()=="NAILED SHUT","a locked one says why: \""+hint()+"\"");press();run(1);check(w.storages()[1].swing==0,"and stays shut");g->setState(S("key"),1);press();run(1);check(w.storages()[1].swing==1,"until there is a key");
  drop({9,19},1.02f,nullptr,{.15f,.15f,.15f});run(1.5f);check(is("onshelf")==1&&prop.back().z>.9f,"a shelf holds what is put on it");
  // ---- And the rest.
  int posts=0;for(const auto& p:w.mapData()->primitives)posts+=p.kind=="column";check(posts==8&&!w.fits(6.6f,22,0,tall)&&!w.fits(6.6f,22,2.1f,1)&&w.mapData()->entity("post_8"),"four posts in a row, and four on top of them ("+std::to_string(posts)+")");
  check(!w.fits(12,20,0,tall)&&w.shotFraction({12.07f,19,1},{12.07f,21,1},*std::make_unique<Point3>())>0,"nobody walks through the bars");
  int through=0;for(int i=0;i<20;++i){Point3 n;through+=w.shotFraction({11.3f+float(i)*.07f,19,.8f},{11.3f+float(i)*.07f,21,.8f},n)>=1;}check(through>6&&through<20,"some rounds go between them ("+std::to_string(through)+" of 20)");
 }
 // ---- Written out and read back, it is the same map.
 {const auto text=exportRmc("Machinery",{{campaign->maps.at(0)}}).text;std::string why;const auto again=loadCustomCampaignText(text,"Again.rmc");const auto& a=*campaign->maps[0];const auto& b=*again->maps[0];
  bool same=a.movers.size()==b.movers.size()&&a.conveyors.size()==b.conveyors.size()&&a.tracks.size()==b.tracks.size()&&a.carts.size()==b.carts.size()&&a.chutes.size()==b.chutes.size()&&a.machines.size()==b.machines.size()&&a.storages.size()==b.storages.size()&&a.angledParts.size()==b.angledParts.size()&&a.primitives.size()==b.primitives.size()&&a.structures.size()==b.structures.size();
  for(size_t i=0;same&&i<a.structures.size();++i)same=std::fabs(a.structures[i].x1-b.structures[i].x1)<.002f&&a.structures[i].placed==b.structures[i].placed&&a.structures[i].glass==b.structures[i].glass;
  same=same&&b.chutes[0].path.size()==4&&b.machines[1].wants.size()==1&&b.movers[0].dx==4&&b.conveyors[1].turn==1;check(same,"exported and read back, it is the same map");}
 {const auto refused=[&](const std::string& line){auto bad=source;bad.insert(bad.find("CLUTTER|0|0|12"),line+"\n");try{(void)loadCustomCampaignText(bad,"Bad.rmc");return false;}catch(const std::exception&){return true;}};
  for(const char* bad:{"MOVER|0|3|3|dx=2","MOVER|0|3|3|name=idle","MOVER|0|3|3|name=both|dx=1|spin=30","STRUCT|0|1|1|2|2|0|1|0|15|1|mover=nobody","CONVEYOR|0|3|3|0.5|3|1|0|takes=odd","TRACK|0|1|1|0|1|1|3","CART|0|40|2","CHUTE|0|1|1|1|1|1|1","MACHINE|0|dispenser|3|3|0|0|gives=57","MACHINE|0|maker|3|3|0|0|gives=57","MACHINE|0|oven|3|3|0|0|gives=57|when=a","STORAGE|0|bag|3|3|0|0","PRIM|0|ladder|3|3|0|0.6|0.1|3|0|11|1|angle=20","MAP|1|x|0|0|1|1|0|0|3|0|0|repeat=3","CLUTTER|0|0|1|1|-999|0|repeat=2000"})check(refused(bad),std::string("refused: ")+bad);}
 {// Somebody else's works.
  namespace fs=std::filesystem;const fs::path root=fs::temp_directory_path()/"rawmetal-machinery-test";std::error_code ec;fs::create_directories(root,ec);{std::ofstream(root/"Machinery.rmc",std::ios::binary)<<machineryText();}const auto shared=loadCustomCampaignFile(root/"Machinery.rmc");
  net::LoopbackHub hub;auto sh=hub.connect("Hana"),sg=hub.connect("Gus");std::vector<std::unique_ptr<Game>> all;for(int i=0;i<2;++i){all.push_back(std::make_unique<Game>(shared));all.back()->m_customMapDirectory=root.wstring();all.back()->m_customCampaigns.push_back(shared);}
  auto& h=*all[0];auto& g=*all[1];h.setNetSession(sh.get());g.setNetSession(sg.get());
  InputState still;auto frames=[&](int n){for(int i=0;i<n;++i)for(auto& x:all)x->update(still,dt);};
  frames(1);net::HostOptions o;o.mode=net::Mode::Coop;o.map="Machinery.rmc";{std::ifstream in(root/"Machinery.rmc",std::ios::binary);const std::string b((std::istreambuf_iterator<char>(in)),{});o.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(b.data()),b.size());}o.maxPlayers=4;sh->host(o);frames(2);
  sg->joinCode(sh->lobby().joinCode);for(int i=0;i<600&&!(g.m_match&&g.m_match->started());++i)frames(1);frames(90);if(!check(g.m_match&&g.m_match->started(),"a guest is in"))return false;const int gs=g.m_match->m_selfSlot;
  const auto stand=[&](Game& of,Vec2 at,float angle,float pitch){if(&of==&h)of.m_player.pos=at;else h.m_match->placePlayer(gs,0,{at.x,at.y,0});frames(20);of.m_player.angle=angle;of.m_player.pitch=pitch;frames(10);};
  stand(h,{20,20},0,0);stand(g,{20,18},0,0);h.setState(S("go"),1);frames(60);check(std::fabs(g.world().movers()[0].pose.x-h.world().movers()[0].pose.x)<.35f&&g.world().movers()[0].pose.x>.6f,"the deck moves on the guest's own screen ("+one(g.world().movers()[0].pose.x)+" against "+one(h.world().movers()[0].pose.x)+")");frames(180);check(std::fabs(g.world().movers()[0].pose.x-4)<.01f,"and stops where it should");
  stand(g,{3,20.1f},-kPi/2,-90);check(g.machineryHint()&&std::string(g.machineryHint())=="E / OPEN IT","the guest is at the chest");g.machineryInteract();frames(90);check(h.world().storages()[0].swing==1&&g.world().storages()[0].swing==1,"a guest opens it, for everybody");
  h.setState(S("want"),1);frames(60);{const int vend=h.world().itemMachines()[0].firstSpawn;const auto& a=h.m_clutter[size_t(vend)];const auto& b=g.m_clutter[size_t(vend)];check(!a.broken&&!b.broken&&length(a.pos-b.pos)<.25f,"what the machine hands out is there for the guest too");}
  h.setState(S("stop"),1);frames(400);const auto& mine=g.world().carts()[0];const auto& theirs=h.world().carts()[0];check(mine.section==theirs.section&&std::fabs(mine.along-theirs.along)<.15f,"the cart is on the same rail for both");
  h.setState(S("stop"),0);stand(g,{theirs.at.x-1.5f,12},0,-10);{const float x=theirs.at.x;const std::string said=g.machineryHint()?g.machineryHint():"nothing";g.machineryInteract();std::string road;float went=0;for(int i=0;i<10;++i){frames(15);went=std::max(went,std::fabs(theirs.at.x-x));road+=" "+one(theirs.at.x)+"/"+one(theirs.v)+"/"+one(mine.at.x);}check(went>.35f&&std::fabs(mine.at.x-theirs.at.x)<.4f,"and the guest gives it a push ("+one(went)+" m; "+said+"; he is at "+one(g.m_player.pos.x)+", "+one(g.m_player.pos.y)+";"+road+")");}
  for(auto& x:all)x->setNetSession(nullptr);fs::remove_all(root,ec);
 }
 }catch(const std::exception& e){check(false,e.what());}
 report<<(ok?"PASS":"FAIL")<<" machinery\n";return ok;
}
}
