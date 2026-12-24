#include "../Game.h"
#include "../../net/Match.h"
#include "../../world/CampaignExport.h"
#include "../../world/CustomCampaign.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
// Decision points (world/Decisions.cpp), thought at by a guard on his round, by a creature with nothing on and by a
// computer player. engine.decisions in the lab.
namespace retro {
namespace {
std::string pondered(const std::string& things){
 std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Ponder|0\nMAP|0|Room|0|0|2.5|22|0|0|3.4|0.3|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int row=0;row<24;++row){std::string r(24,row==0||row==23||row==18?'#':'.');r.front()=r.back()='#';t+="ROW|0|0|"+std::to_string(row)+"|"+r+"\n";}
 return t+things+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";
}
// Three ways to go, one of them three times as likely; one only for the hurt, one behind a switch nobody throws.
const char* const corner="DECISION|0|corner|12|9|0|radius=2|again=2\nCHOICE|0|corner|walk|4|4|0|0|chance=3|sets=often\nCHOICE|0|corner|hide|20|4|0|1.5708|chance=1|seconds=1|sets=seldom\n"
 "CHOICE|0|corner|run|4|15|0|0|chance=10|only=hurt|sets=wounded\nCHOICE|0|corner|wait|20|15|0|0|chance=10|when=never|sets=locked\n";
}
bool Game::testDecisions(std::ostream& report){
 bool ok=true;const float dt=1.f/60;auto check=[&](bool c,const std::string& what){report<<(c?"PASS ":"FAIL ")<<what<<'\n';report.flush();ok&=c;return c;};
 const auto S=[](const char* n){return stateId(n);};
 struct Seen{int often=0,seldom=0,wounded=0,locked=0;std::string text()const{return std::to_string(often)+" often, "+std::to_string(seldom)+" seldom, "+std::to_string(wounded)+" hurt, "+std::to_string(locked)+" locked";}};
 const auto count=[&](Game& g,Seen& n){for(auto [name,to]:{std::pair{"often",&n.often},{"seldom",&n.seldom},{"wounded",&n.wounded},{"locked",&n.locked}})if(g.state(S(name))){++*to;g.setState(S(name),0);}};
 {  // The file: read, written, read again, and refused when it is nonsense
  const auto c=loadCustomCampaignText(pondered(corner),"Ponder.rmc");const auto& m=*c->maps[0];
  check(m.decisions.size()==1&&m.choices.size()==4&&m.choices[3].of==0&&m.choices[1].what==Choice::Do::Hide&&m.choices[2].only==Choice::Only::Hurt,"a point and its four choices are read and joined up");
  const auto again=loadCustomCampaignText(exportRmc("Ponder",{{c->maps[0],-1}}).text,"Ponder.rmc");const auto& q=*again->maps[0];
  check(q.choices.size()==4&&q.choices[0].chance==3&&q.choices[1].seconds==1&&q.decisions[0].radius==2&&q.choices[3].when==S("never"),"and come through being saved");
  const auto refused=[&](const char* line){try{(void)loadCustomCampaignText(pondered(line),"Ponder.rmc");}catch(const std::exception&){return true;}return false;};
  check(refused("CHOICE|0|x|dance|4|4|0|0\n")&&refused("DECISION|0|x|4|4|0|who=nobody\n")&&refused("DECISION|0|x|40|4|0\n")&&!refused("CHOICE|0|orphan|walk|4|4|0|0\n"),"a word it does not know is refused; a choice with no point yet is not");
  const auto two=loadCustomCampaignText(pondered("DECISION|0|a|4|4|0\nDECISION|0|a|20|16|0\nCHOICE|0|a|walk|18|16|0|0\nCHOICE|0|a|walk|6|4|0|0\n"),"Ponder.rmc");
  check(two->maps[0]->choices[0].of==1&&two->maps[0]->choices[1].of==0,"copy a point with its choices, and each keeps its own");}
 {  // A guard whose round goes past it
  auto g=std::make_unique<Game>(loadCustomCampaignText(pondered(std::string("TIMED_SEQUENCE|0|clock|done|0|0|24|24|-0.2|8|30000|30000|0|0|0|0|1|1\nACTOR|0|clock|4|1.6|0|0|0\nACTOR_AI|0|0|3||1.8|2|6\nACTOR_GUARD|0|0|3|0.65|600|4000|\nACTOR_PATROL|0|0|12|13|0|500\nACTOR_PATROL|0|0|12|5|0|500\nACTOR_KEY|0|0|0|12|13|0|0|0|0\nACTOR_KEY|0|0|60000|12|13|0|0|0|1\n")+corner),"Ponder.rmc"));
  g->m_god=true;Seen n;float far=0;int round=0;for(int f=0;f<int(260/dt);++f){g->update(InputState{},dt);count(*g,n);const auto& a=g->friendlyActors()[0];far=std::max(far,length(a.pose.position-Vec2{12,9}));round+=length(a.pose.position-Vec2{12,5})<.4f;}
  check(n.often+n.seldom>=6&&n.often>n.seldom&&n.seldom>0&&!n.wounded&&!n.locked,"a guard on his round takes the likelier way more often, and neither of the ones that are not for him: "+n.text());
  check(far>8&&round>0,"he walks there, and goes back to his round");}
 {  // Something with nothing on
  auto g=std::make_unique<Game>(loadCustomCampaignText(pondered(std::string("CREATURE|0|1|12|9|0\n")+corner),"Ponder.rmc"));g->m_god=true;
  Seen n;float far=0;for(int f=0;f<int(400/dt);++f){g->update(InputState{},dt);count(*g,n);if(!g->m_enemies.empty())far=std::max(far,length(g->m_enemies[0].pos-Vec2{12,9}));}
  check(!g->m_enemies.empty()&&n.often+n.seldom>=5&&n.often>n.seldom&&!n.wounded&&!n.locked&&far>7,"a creature left alone wanders off to one, comes back and thinks again: "+n.text());
  if(!g->m_enemies.empty()){auto& e=g->m_enemies[0];e.hp=e.maxHp*.3f;Seen h;for(int f=0;f<int(120/dt);++f){e.hp=std::min(e.hp,e.maxHp*.3f);g->update(InputState{},dt);count(*g,h);}check(h.wounded>0,"hurt, it takes the one for the hurt: "+h.text());}}
 {  // Loaded from a save halfway: standing at a flag, with no idea how it got there
  auto g=std::make_unique<Game>(loadCustomCampaignText(pondered(std::string("CREATURE|0|1|4|4|0\n")+corner),"Ponder.rmc"));g->m_god=true;Seen n;for(int f=0;f<int(90/dt);++f){g->update(InputState{},dt);count(*g,n);}
  check(n.often+n.seldom>0,"one loaded from a save at the end of a choice goes back to the point it came from: "+n.text());}
 {  // A computer player with the place to itself
  const auto file=std::filesystem::current_path()/"ponder.rmc";std::ofstream(file,std::ios::binary)<<pondered(std::string("MULTIPLAYER|deathmatch=1|maxplayers=2\nSPAWN|map=0|x=12|y=16|z=0\nSPAWN|map=0|x=3|y=9|z=0\nSPAWN|map=0|x=21|y=9|z=0\nPICKUP|0|2|12|15|0\n")+corner);
  Seen n;const bool ran=net::botsAlone(file,1,300,[&](Game& g){count(g,n);});
  check(ran&&n.often+n.seldom>=6&&n.often>n.seldom&&n.seldom>0&&!n.wounded&&!n.locked,"a computer player stops at it, picks one, and does it: "+n.text());}
 return ok;
}
}
