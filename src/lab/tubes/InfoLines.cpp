// The blue "i" at the lower right: up, read, gone. And what it must never do, which is sit on top of the prompt you are
// trying to answer, or come back every frame because somebody forgot to write down that it had been said.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabImage.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <memory>
namespace retro::lab { namespace {
std::string room(const std::string& body){std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|R|0\nMAP|0|PUMP ROOM|0|0|4|12|0|0|4|0.6|industrial_night|0|0|0|0|0|-1|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int y=0;y<24;++y)t+="ROW|0|0|"+std::to_string(y)+"|"+std::string(24,'.')+"\n";return t+body+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";}
bool infoLines(){
 std::ofstream o("info-lines.txt");bool good=true;const auto say=[&](bool ok,const std::string& what){good&=ok;o<<(ok?"ok   ":"BAD  ")<<what<<std::endl;};
 const auto campaign=loadCustomCampaignText(room(
  "LIGHT|0|12|12|3.4|0|0|1.2|14\nCLUTTER|0|7|12.2|9.2|0|0|251|0.28|0.35|0.15|0|0|\n"
  "TERMINAL|0|12|9|0|0|PUMP 2|FEEDS: LOWER GALLERY.||pump_on|0|mains_on|1.5707964|desk=1|prompt=START THE PUMP|info=Nothing. There is no power to it.\n"
  "OBJECTIVE_TEXT|0|get_out|Get out before the water does.\nOBJECTIVE_TEXT|0|and_then|Find whoever is still down there.\n"
  "SCRIPT_EVENT|0|told|0|0|24|24|-100|100||1|0\nSCRIPT_REQUIRE|0|told|say_it|=|1\nSCRIPT_TRIGGER|0|told|map|all|0\nSCRIPT_ACTION|0|told|TIP|The water is rising. {rung} rungs are still dry.|6\n"
  "SCRIPT_EVENT|0|goal|0|0|24|24|-100|100||1|0\nSCRIPT_REQUIRE|0|goal|set_it|=|1\nSCRIPT_TRIGGER|0|goal|map|all|0\nSCRIPT_ACTION|0|goal|OBJECTIVE|get_out|1\n"),"info.rmc");
 {Game g(campaign);LabAccess::playerCamera(g);const auto wait=[&](float s){for(float t=0;t<s;t+=.05f)g.update({},.05f);};wait(.2f);
  say(g.infoLines().empty(),"nothing to say, nothing on the screen");
  g.setState(stateId("rung"),4);g.setState(stateId("say_it"),1);wait(.5f);
  say(g.infoLines().size()==1&&g.infoLines()[0].text=="The water is rising. 4 rungs are still dry."&&Game::infoAlpha(g.infoLines()[0])>.95f&&g.pickupNoticeTime()<=0,"TIP shows as an info line with its count filled in, and not as a caption");
  g.setState(stateId("set_it"),1);wait(.5f);
  say(g.infoLines().size()==2&&g.infoLines()[1].text=="Get out before the water does.","a new objective comes up under it");
  wait(3);const size_t before=g.infoLines().size();wait(12);say(before==2&&g.infoLines().empty(),"both go by themselves, and the objective does not come back");
  say(g.activeObjectiveText()=="Get out before the water does.","it is still the objective (the pause page has it)");
  g.showInfo("One");g.showInfo("One");g.showInfo("Two");g.showInfo("Three");g.showInfo("Four");say(g.infoLines().size()==3&&g.infoLines().back().text=="Four","said twice is one line, and there are never more than three");
  wait(12);
  // The dead switch: tried, it says so. Alive, it starts the pump and says nothing.
  auto& p=LabAccess::player(g);p.pos={12.9f,9};p.angle=kPi;p.pitch=0;wait(.2f);const char* hint=g.interactionHint();const std::string asked=hint?hint:"";InputState use{};use.use=true;g.update(use,.05f);wait(.1f);
  say(asked.find("START THE PUMP")!=std::string::npos&&g.infoLines().size()==1&&g.infoLines()[0].text=="Nothing. There is no power to it."&&g.logTime()<=0&&!g.state("pump_on"),"a dead control ("+asked+") clunks and says why, and opens no page");
  say(LabAccess::held(g)<0,"and the hand that tried it did not take the crate beside it");
  wait(12);g.setState(stateId("mains_on"),1);g.update(use,.05f);wait(.1f);say(g.infoLines().empty()&&g.state("pump_on")==1,"with the power on it just works");}
 {const auto text=exportRmc("R",{{campaign->maps[0],-1}}).text;const auto again=loadCustomCampaignText(text,"info-again.rmc");
  say(text.find("|TIP|")!=std::string::npos&&again&&again->maps[0]->terminals[0].info=="Nothing. There is no power to it."&&compareAuthoredMaps(*campaign->maps[0],*again->maps[0],false).empty(),"both are written out and read back the same");}
 for(const char* bad:{"SCRIPT_ACTION|0|told|TIP||6\n","SCRIPT_ACTION|0|told|TIP|Words|0\n","SCRIPT_ACTION|0|told|TIP|Words\n"}){bool refused=false;try{loadCustomCampaignText(room(std::string("SCRIPT_EVENT|0|told|0|0|24|24|-100|100||1|0\n")+bad),"bad.rmc");}catch(...){refused=true;}say(refused,std::string("refused: ")+bad);}
 // And to look at: one line, three, one with a prompt in the way, and on a small window.
 for(const int H:{900,540}){const int W=H*16/9;auto r=std::make_unique<SoftwareRenderer>(W,H);if(!r->enableHardware()){say(false,"no card");break;}
  for(int k=0;k<4;++k){Game g(campaign);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);p.pos={12.9f,9};p.angle=k==2?kPi:kPi*.75f;p.pitch=0;for(int i=0;i<10;++i)g.update({},.05f);
   g.showInfo("Get out before the water does.",9);if(k)g.showInfo("The pumps stopped nine days ago. Nobody who went down to look has come back up, and the lift will not answer.",9);if(k==2)g.showInfo("Press E to try the switch",9);
   if(k==3){LabAccess::showCaption(g,"D4: PLEASE DO NOT TOUCH THAT. IT IS HOLDING THE REST OF THE ROOM TOGETHER, AND SO AM I.",9);}
   for(int i=0;i<12;++i)g.update({},.05f);LabAccess::resetRenderer(*r);for(int i=0;i<10;++i)r->render(g);savePng("info-"+std::to_string(H)+"-"+std::to_string(k)+".png",Image::of(r->pixels(),W,H));}}
 o<<(good?"PASS":"FAIL")<<std::endl;return good;}
const bool registered=add({.name="info-lines",.summary="Info lines (TIP, objectives, a dead control): said once, gone by themselves, never over a prompt (info-*.png)",.needsGpu=true,.standalone=infoLines});
}}
