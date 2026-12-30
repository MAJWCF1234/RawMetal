#include "Game.h"
#include "../net/Loopback.h"
#include "../net/Match.h"
#include "../world/CustomCampaign.h"
#include <cmath>
#include <filesystem>
#include <fstream>
// Signals (Signals.cpp): one of every box on a wall, worked by hand, by noise and by light; what obeys them; a save in the
// middle; and a guest who presses the button in somebody else's game. --each-test=signals, and engine.signals in the lab.
namespace retro {
namespace {
std::string signalsText(){
 std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Signals|0\nMULTIPLAYER|coop=1\nMAP|0|Board|0|0|12|16|0|0|3.4|0.05|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int row=0;row<24;++row){std::string r(24,'.');r.front()=r.back()='#';if(row==0||row==23)r=std::string(24,'#');t+="ROW|0|0|"+std::to_string(row)+"|"+r+"\n";}
 t+="SIGNAL|0|button|4|1.05|1.2|0|out=press|seconds=1\nSIGNAL|0|switch|6|1.05|1.2|0|out=lever\nSIGNAL|0|dial|8|1.05|1.2|0|out=knob|prompt=MORE\n"
  "SIGNAL|0|sound|20|22.95|1.2|3.14159|out=noise|radius=6|seconds=1\nSIGNAL|0|light|14|1.1|1.2|0|out=lit|reads=howlit|level=40\n"
  "SIGNAL|0|and|1.1|3|1.5|1.5708|in=lever,press|out=both\nSIGNAL|0|or|1.1|4|1.5|1.5708|in=lever,knob|out=either\nSIGNAL|0|not|1.1|5|1.5|1.5708|in=lever|out=inverse\n"
  "SIGNAL|0|delay|1.1|6|1.5|1.5708|in=lever|out=later|seconds=2\nSIGNAL|0|latch|1.1|7|1.5|1.5708|in=press|out=kept|reset=clear\nSIGNAL|0|latch|1.1|8|1.5|1.5708|in=press|out=flip\n"
  "SIGNAL|0|counter|1.1|9|1.5|1.5708|in=press|out=thrice|count=3|reads=presses\nSIGNAL|0|clock|1.1|10|1.5|1.5708|in=lever|out=tick|seconds=0.5\nSIGNAL|0|fade|1.1|11|1.5|1.5708|in=knob|out=slow|seconds=2\n"
  "SIGNAL|0|level|1.1|12|1.5|1.5708|in=slow|out=enough|level=60\nSIGNAL|0|switch|10|1.05|1.2|0|out=begins|start=1\n"
  "LIGHT|0|16|12|2.6|0|0|1.5|7|4000|0|dims=slow\nLIGHT|0|14|2.6|2.6|0|0|3|7|4000|0|lamp|1\nLEAD|0|4|1.1|1.5|1.1|7|1.7|8|0.008|8|0|lit=press\n"
  "CLUTTER|0|0|8|20|-999|0\nSTRUCT|0|1|16|10|16.4|0|3.4|0|1|1\nSTRUCT|0|12|16|23|16.4|0|3.4|0|1|1\nDOOR|0|10|12|16.2|0|0|0|0|0|0|opens=slow\n";
 return t+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";
}
}
bool Game::testSignals(std::ostream& report){
 bool ok=true;const float dt=1.f/60;auto check=[&](bool c,const std::string& what){report<<(c?"PASS ":"FAIL ")<<what<<'\n';report.flush();ok&=c;return c;};
 const auto one=[](float v){char b[32];std::snprintf(b,sizeof b,"%.2f",double(v));return std::string(b);};const auto S=[](const char* n){return stateId(n);};
 const auto campaign=loadCustomCampaignText(signalsText(),"Signals.rmc");
 {auto g=std::make_unique<Game>(campaign);g->m_netSlot=0;auto run=[&](float s){for(int i=0,n=int(s/dt+.5f);i<n;++i)g->update(InputState{},dt);};auto is=[&](const char* n){return g->state(S(n));};
  auto face=[&](float x){g->m_player.pos={x,2.2f};g->m_player.angle=-kPi/2;g->m_player.pitch=-10;g->m_velocity={};run(.1f);};auto press=[&]{InputState in;in.use=true;g->update(in,dt);g->update(InputState{},dt);};auto hint=[&]{const char* h=g->interactionHint();return std::string(h?h:"");};
  run(.2f);check(is("inverse")==1&&!is("both")&&!is("either")&&is("begins")==1,"nothing is on but the Not, and the switch that starts on");
  face(4);check(hint()=="E / PRESS","looking at the button: \""+hint()+"\"");press();check(is("press")==1&&is("kept")==1&&is("flip")==1&&is("presses")==1,"pressed: the two Remembers take it and the counter counts one");
  run(.8f);check(is("press")==1,"it is on for its second");run(.4f);check(is("press")==0&&is("kept")==1,"and off after it; the Remember is not");
  press();run(1.2f);check(is("flip")==0&&is("kept")==1&&is("presses")==2&&!is("thrice"),"told again, the one with no reset lets go");press();run(.1f);check(is("thrice")==1&&is("presses")==3,"the third press is the third press");run(1.2f);press();run(.1f);check(is("thrice")==0&&is("presses")==1,"and the fourth is the first again");run(1.2f);
  g->setState(S("clear"),1);run(.1f);check(is("kept")==0,"reset lets go of the other");g->setState(S("clear"),0);
  face(6);press();run(.1f);check(is("lever")==1&&is("either")==1&&is("inverse")==0&&is("later")==0&&is("tick")==1&&hint()=="E / SWITCH OFF","the switch: Either is on, Not is off, the wait has not heard yet ("+hint()+")");
  {int flips=0,last=is("tick");for(int i=0;i<180;++i){g->update(InputState{},dt);if(is("tick")!=last)++flips,last=is("tick");}check(flips>=5&&flips<=7,"a half second clock turns over "+std::to_string(flips)+" times in three");}
  check(is("later")==1,"and two seconds later the wait has");face(4);press();check(is("both")==1,"button and switch: Both");run(1.2f);check(is("both")==0,"switch alone: not both");
  // The dial, and everything that has a how much.
  const auto& lamp=g->world().lights()[0];check(g->lampPower(lamp)==0,"a lamp on a dial at nothing is dark");
  face(8);check(hint()=="E / MORE / 0","the dial says what it was told to: \""+hint()+"\"");press();check(is("knob")==20,"one notch is 20");press();press();check(is("knob")==60&&is("slow")<20,"three are 60, and the lamp's fade has only started ("+std::to_string(is("slow"))+")");
  run(3);{const float power=g->lampPower(lamp),door=g->world().doors()[0].open/g->world().doors()[0].maxOpen;check(is("slow")==60&&std::fabs(power-.6f)<.02f&&is("enough")==1,"it gets there: 60, the lamp at "+one(power)+", and that is Enough");
   check(std::fabs(door-.6f)<.03f&&g->world().doors()[0].heldOpen(),"the door stands "+one(door)+" of the way open, and no hand moves it");}
  // A save in the middle of a wait.
  face(6);press();run(1);check(is("lever")==0&&is("later")==1,"switched off, and the wait still says on");
  {const auto saved=g->encodeSave();auto b=std::make_unique<Game>(campaign);b->m_netSlot=0;const bool loaded=b->decodeSave(saved);for(int i=0;i<12;++i)b->update(InputState{},dt);const bool still=b->state(S("later"))==1&&b->state(S("knob"))==60&&b->state(S("begins"))==1;for(int i=0;i<90;++i)b->update(InputState{},dt);
   check(loaded&&still&&b->state(S("later"))==0,"saved and loaded in the middle of it, it still says off when it should");}
  face(8);press();press();press();check(is("knob")==0,"past the top of the dial is the bottom");run(3);check(is("slow")==0&&g->lampPower(lamp)==0&&g->world().doors()[0].open<.02f,"the lamp is out and the door is shut");
  // Eyes and ears.
  face(20);run(.4f);const int dark=is("howlit");check(!is("lit"),"in the dark the light sensor reads "+std::to_string(dark));g->setState(S("lamp"),1);run(.4f);check(is("lit")==1&&is("howlit")>dark+20,"under a lamp it reads "+std::to_string(is("howlit")));g->setState(S("lamp"),0);run(.4f);check(!is("lit"),"and dark again when it goes out");
  g->m_player.pos={14,5};g->m_player.angle=-kPi/2;g->m_player.pitch=0;g->m_velocity={};g->giveQuestItem(Flashlight);g->setState(S("flashlight_on"),1);run(.5f);check(is("lit")==1,"somebody's torch does as well ("+std::to_string(is("howlit"))+")");
  face(20);run(1);check(!is("noise"),"nobody has made a noise");const auto drop=[&](Vec2 at){auto& c=g->m_clutter[0];c.pos=at;c.z=2.f;c.velocity={};c.sleeping=false;for(int i=0;i<90;++i){g->update(InputState{},dt);if(is("noise"))return true;}return false;};
  check(!g->m_clutter.empty()&&drop({20,20.5f}),"something dropped beside the sound sensor");run(4);check(!is("noise"),"and it is quiet again");
  check(!drop({5,6}),"at the far end of the room it is none of its business");
 }
 {const auto refused=[&](const char* line){auto bad=signalsText();bad.insert(bad.find("LIGHT|0|16"),std::string(line)+"\n");try{(void)loadCustomCampaignText(bad,"Bad.rmc");return false;}catch(const std::exception&){return true;}};
  check(refused("SIGNAL|0|xor|3|3|1|0|out=a")&&refused("SIGNAL|0|and|3|3|1|0|in=a")&&refused("SIGNAL|0|and|3|3|1|0|in=a,b,c,d,e|out=f")&&refused("SIGNAL|0|dial|3|3|1|0|out=f|notches=0"),"a kind there is not, a box with nothing to say, five inputs and a dial with no notches are refused");}
 {// Somebody else's game: the guest presses, the host's boxes answer, the guest sees it.
  namespace fs=std::filesystem;const fs::path root=fs::temp_directory_path()/"rawmetal-signals-test";std::error_code ec;fs::create_directories(root,ec);{std::ofstream(root/"Signals.rmc",std::ios::binary)<<signalsText();}const auto shared=loadCustomCampaignFile(root/"Signals.rmc");
  net::LoopbackHub hub;auto sh=hub.connect("Hana"),sg=hub.connect("Gus");std::vector<std::unique_ptr<Game>> all;for(int i=0;i<2;++i){all.push_back(std::make_unique<Game>(shared));all.back()->m_customMapDirectory=root.wstring();all.back()->m_customCampaigns.push_back(shared);}
  auto& h=*all[0];auto& g=*all[1];h.setNetSession(sh.get());g.setNetSession(sg.get());
  InputState still;auto frames=[&](int n){for(int i=0;i<n;++i)for(auto& x:all)x->update(still,dt);};
  frames(1);net::HostOptions o;o.mode=net::Mode::Coop;o.map="Signals.rmc";{std::ifstream in(root/"Signals.rmc",std::ios::binary);const std::string b((std::istreambuf_iterator<char>(in)),{});o.mapHash=net::contentHash(reinterpret_cast<const std::uint8_t*>(b.data()),b.size());}o.maxPlayers=4;sh->host(o);frames(2);
  sg->joinCode(sh->lobby().joinCode);for(int i=0;i<600&&!(g.m_match&&g.m_match->started());++i)frames(1);frames(90);if(!check(g.m_match&&g.m_match->started(),"a guest is in"))return false;const int gs=g.m_match->m_selfSlot;
  const auto stand=[&](Game& of,Vec2 at){if(&of==&h)of.m_player.pos=at;else h.m_match->placePlayer(gs,0,{at.x,at.y,0});frames(20);of.m_player.angle=-kPi/2;of.m_player.pitch=-10;frames(10);};
  stand(h,{18,8});stand(g,{4,2.2f});check(g.signalHint()&&std::string(g.signalHint())=="E / PRESS","the guest is at the button");
  g.signalInteract();frames(20);check(h.state(S("press"))==1&&h.state(S("kept"))==1&&g.state(S("press"))==1&&g.state(S("kept"))==1,"a guest presses it: on for the host, and on the guest's own screen");
  stand(g,{8,2.2f});g.signalInteract();frames(20);g.signalInteract();frames(180);
  check(h.state(S("knob"))==40&&g.state(S("slow"))==40&&std::fabs(g.lampPower(g.world().lights()[0])-.4f)<.03f&&std::fabs(g.world().doors()[0].open/g.world().doors()[0].maxOpen-.4f)<.05f,"two notches of the dial: the guest's lamp is at "+one(g.lampPower(g.world().lights()[0]))+" and its door "+one(g.world().doors()[0].open/g.world().doors()[0].maxOpen)+" open");
  for(auto& x:all)x->setNetSession(nullptr);fs::remove_all(root,ec);
 }
 report<<(ok?"PASS":"FAIL")<<" signals\n";return ok;
}
}
