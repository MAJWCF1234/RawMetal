#include "Game.h"
#include "../world/CustomCampaign.h"
#include <cmath>
#include <fstream>

namespace retro {
// --each-test=lifts: LIFT records find their floors and doors, come when called, carry, wait, keep their place in a save.
bool Game::testElevators(){
 std::ofstream out("lifts-test.txt");bool pass=true;
 auto check=[&](bool ok,const std::string& what){out<<(ok?"PASS ":"FAIL ")<<what<<'\n';pass&=ok;};
 try{
  std::string head="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Lifts|0\nMAP|0|Hall|0|0|12|12|0|0|13|0.35||0|0|0|0|0\nLAYER|0|0|Floor|0|0\n",tail="--- CUSTOM_CAMPAIGN_DATA_END ---\n";
  auto rows=[&](int layer,auto cell){for(int y=0;y<24;++y){std::string row;for(int x=0;x<24;++x)row+=cell(x,y);head+="ROW|0|"+std::to_string(layer)+"|"+std::to_string(y)+"|"+row+"\n";}};
  rows(0,[](int x,int y){return x==0||y==0||x==23||y==23?'#':'.';});
  for(int layer=1;layer<3;++layer){head+="LAYER|0|"+std::to_string(layer)+"|Deck|"+std::to_string(layer*4)+"|0.3\n";rows(layer,[](int x,int y){return x>=1&&x<=22&&y>=1&&y<=8?'=':'.';});}
  auto hall=[&](const std::string& records){return Game(loadCustomCampaignText(head+records+tail,"lift-hall.rmc"));};
  auto run=[](Game& g,float seconds){for(int i=0;i<int(seconds*120);++i)g.update({},1.f/120);};
  auto press=[](Game& g){InputState in;in.use=true;g.update(in,1.f/120);g.update({},1.f/120);};
  {Game g=hall("LIFT|0|3|4|5|6\n");const auto& e=g.world().elevators().at(0);
   check(e.open[0]==2&&e.open[1]==2&&e.open[2]==2,"left to itself, its door faces the long way across the floor, the same side at every stop ("+std::to_string(e.open[0])+","+std::to_string(e.open[1])+","+std::to_string(e.open[2])+")");}
  {Game g=hall("LIFT|0|3|4|5|6|sides=s|floors=GROUND,STORES,OFFICES\n");const auto& e=g.world().elevators().at(0);
   check(e.stops.size()==3&&std::fabs(e.stops[1]-4)<.01f&&std::fabs(e.stops[2]-8)<.01f,"a bare LIFT finds the floors beside it");
   check(e.z==0&&g.world().elevatorSupport(4,5,0)==0,"it starts at the bottom");
   // A floor is cut away round the shaft, and its rails leave the landing alone.
   check(g.world().supportBelow(4,5,7.f)<2.6f,"the decks above are cut back to the shaft, down to the roof of the car");
   g.m_enemies.clear();g.m_player.pos={4,6.9f};g.m_player.z=4;g.m_player.angle=-kPi*.5f;run(g,.1f);
   check(!g.hullFits({4,6.15f},4,g.m_player.hullHeight()),"the gate upstairs is shut while the car is away");
   const char* hint=g.interactionHint();check(hint&&std::string(hint)=="E / CALL THE LIFT",std::string("the landing offers to call it: ")+(hint?hint:"nothing"));
   press(g);run(g,.2f);hint=g.interactionHint();check(hint&&std::string(hint)=="THE LIFT IS COMING","and says it is coming");
   run(g,6);check(std::fabs(g.world().elevators()[0].z-4)<.01f&&g.world().elevators()[0].doors>.99f,"it comes to the floor it was called to and opens");
   check(g.state(g.world().elevators()[0].arrived)==2,"<name>_at says which floor");
   check(g.hullFits({4,6.f},4,g.m_player.hullHeight()),"and the way in is clear");
   g.m_player.pos={4,5};g.m_player.z=4;run(g,.05f);g.m_player.pitch=0;hint=g.interactionHint();
   check(hint&&std::string(hint)=="E / UP TO OFFICES",std::string("aboard, it names where it goes: ")+(hint?hint:"nothing"));
   press(g);run(g,1.8f);const float mid=g.m_player.z;check(mid>4.2f&&mid<7.9f&&std::fabs(mid-g.world().elevators()[0].z)<.02f,"it carries the rider");
   check(!g.hullFits({4,6.f},mid,g.m_player.hullHeight()),"with the doors shut on the way");
   Game back=hall("LIFT|0|3|4|5|6|sides=s|floors=GROUND,STORES,OFFICES\n");check(back.decodeSave(g.encodeSave())&&(back.update({},0),std::fabs(back.world().elevators()[0].z-mid)<.03f),"a save keeps it between floors");
   run(g,5);check(std::fabs(g.m_player.z-8)<.02f,"and sets the rider down at the top");
   // Somebody under it: it waits.
   g.m_player.pos={4,5};g.m_player.z=0;g.setState(g.world().elevators()[0].going,1);run(g,12);const float held=g.world().elevators()[0].z;check(held>1.4f&&held<3.2f,"it stops over whoever stands under it ("+std::to_string(held)+")");
   g.m_player.pos={12,12};run(g,5);check(g.world().elevators()[0].z<.01f,"and comes down when they have gone");}
  {Game g=hall("LIFT|0|3|4|5|6|name=yard|look=platform|stops=0,4|wait=1|needs=power\n");const auto& e=g.world().elevators().at(0);run(g,4);check(e.z==0,"without its power it stands still");
   g.setState(stateId("power"),1);float high=0;for(int i=0;i<40;++i){run(g,.25f);high=std::max(high,e.z);}check(high>3.9f,"with it, a lift with wait= runs by itself");}
  {Game g=hall("LIFT|0|3|4|5|6|name=shaft|stops=0,8|sides=n,s|look=passenger\n");const auto& e=g.world().elevators().at(0);check(e.open[0]==5&&e.open[1]==5,"sides= is obeyed");g.setState(stateId("shaft_go"),2);run(g,9);check(e.z==8,"a script sends it by <name>_go");}
  // Every look there is: it carries somebody up, and nothing about it is in his way. (The round ones have corners he cannot stand in.)
  for(const char* look:{"cage","mine","freight","passenger","platform","scissor","slab","birdcage","lantern","screw","grown"}){Game g=hall(std::string("LIFT|0|3|4|5.4|6.4|stops=0,4|sides=s|name=l|look=")+look+"\n");g.m_enemies.clear();g.m_player.pos={4.2f,5.2f};g.m_player.z=0;run(g,.2f);
   const bool in=g.hullFits({4.2f,5.2f},0,g.m_player.hullHeight());g.setState(stateId("l_go"),2);run(g,14);check(in&&std::fabs(g.m_player.z-4)<.02f&&g.hullFits({4.2f,6.9f},4,g.m_player.hullHeight()),std::string("look=")+look+" takes somebody up ("+std::to_string(g.m_player.z)+")");}
  for(const char* bad:{"LIFT|0|3|4|5|6|look=escalator\n","LIFT|0|3|4|5|6|stops=4,0\n","LIFT|0|3|4|3.2|6\n","LIFT|0|3|4|5|6|sides=up\n"}){bool refused=false;try{hall(bad);}catch(const std::exception&){refused=true;}check(refused,std::string("refused: ")+std::string(bad,std::string(bad).size()-1));}
 }catch(const std::exception& e){check(false,e.what());}
 return pass;
}
}
