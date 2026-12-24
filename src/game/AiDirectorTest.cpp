// The Director and the AI blocks (--each-test=ai-director; the Builder's AI and Entity Manager writes these records): an AI record over half a room, a lamp inside its zone
// and one outside, and a block wired to the Director's beat: the lamps go dark for two seconds, a noise behind the
// player that monsters within 10 m hear, and a door state set a second and a half later. The player walks in, the
// menace climbs, a beat comes after the calm, the blocks act on it, and it all comes back from a save.
#include "../world/ModelIds.h"
#include "Game.h"
#include "../world/CampaignExport.h"
#include "../world/CustomCampaign.h"
#include <cmath>
#include <fstream>
namespace retro {
bool Game::testAiDirector(){
 std::ofstream report("ai-director-test.txt");int failed=0;
 auto check=[&](bool ok,const std::string& text){failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<text<<'\n';report.flush();};
 try{
  std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Director|0\nMAP|0|Engineering|0|0|3|20|0|0|6|0.8|industrial_night|0|0|0|0|0|-1|0|0|0\nLAYER|0|0|Floor|0|0\n";
  // Row 6 a wall with a doorway at x 8-10 (the lockdown's door, gated on engineering_open).
  for(int y=0;y<24;++y)t+="ROW|0|0|"+std::to_string(y)+"|"+(y==0||y==23?std::string(24,'#'):y==6?std::string(8,'#')+".."+std::string(14,'#'):"#"+std::string(22,'.')+"#")+'\n';
  t+="DOOR|0|8|10|6.5|0|0|0|1|0|-1|engineering_open|1|0|1|1|1|0\n";
  // The Director over the east half (x 12-23); calm 5 s, a beat at the latest 10 s after the last.
  t+="AI|0|director|director|12|1|23|23|-5|10|pressure=0.8|calm=5|peak=10\n";
  t+="LIGHT|0|16|12|3\nLIGHT|0|6|12|3\n";
  t+="SCRIPT_EVENT|0|on_beat|0|0|24|24|-100|100||1|0\nSCRIPT_REQUIRE|0|on_beat|director_beat|>=|1\nSCRIPT_TRIGGER|0|on_beat|map|all|0\n"
     "SCRIPT_ACTION|0|on_beat|LIGHTS|director|dark|2\nSCRIPT_ACTION|0|on_beat|NOISE|metal_drag|1|behind|10\nSCRIPT_ACTION|0|on_beat|LATER|engineering_locked|1|1.5\n";
  // The rhythm (a block on every beat, one only on the fights) and a lockdown that seals the door as the player comes in.
  t+="SCRIPT_EVENT|0|on_any_beat|0|0|24|24|-100|100||1|0\nSCRIPT_REQUIRE|0|on_any_beat|director_pulse|=|1\nSCRIPT_TRIGGER|0|on_any_beat|map|all|1\nSCRIPT_ACTION|0|on_any_beat|ADD|beats_seen|1\n"
     "SCRIPT_EVENT|0|on_fight|0|0|24|24|-100|100||1|0\nSCRIPT_REQUIRE|0|on_fight|director_pulse|=|1\nSCRIPT_REQUIRE|0|on_fight|director_mood|=|1\nSCRIPT_TRIGGER|0|on_fight|map|all|1\nSCRIPT_ACTION|0|on_fight|ADD|fights|1\n"
     "SCRIPT_EVENT|0|lockdown|12|1|23|23|-5|10||1|0\nSCRIPT_TRIGGER|0|lockdown|box|all|0\nSCRIPT_ACTION|0|lockdown|SEAL|engineering_open|0\n";
  t+="--- CUSTOM_CAMPAIGN_DATA_END ---\n";
  auto campaign=loadCustomCampaignText(t,"director.rmc");
  check(campaign!=nullptr,"the AI record and the LIGHTS, NOISE and LATER blocks load");
  Game g(campaign);g.m_enemies.clear();g.update({},1.f/60);
  const auto& lights=g.m_world.lights();
  check(lights.size()>=2&&lights[0].directed==0&&lights[1].directed<0,"the lamp in the Director's zone answers to it, the one outside does not");
  auto step=[&](float seconds){for(float s=0;s<seconds;s+=1.f/60)g.update({},1.f/60);};
  // Outside the zone: nothing climbs.
  g.m_player.pos={5,12};g.m_player.z=0;step(3);
  check(g.state(stateId("director_inside"))==0&&g.state(stateId("director_tension"))==0,"outside its zone the menace stays at 0");
  // In the zone: the menace climbs, and after the calm a beat comes.
  g.m_player.pos={18,12};g.m_player.angle=0;size_t soundsBefore=0;
  float beatAt=-1;for(float s=0;s<20&&beatAt<0;s+=1.f/60){soundsBefore=g.m_sounds.size();g.update({},1.f/60);if(g.state(stateId("director_beat"))>=1)beatAt=s;}
  check(g.state(stateId("director_inside"))==1,"in its zone the Director counts the player in");
  check(beatAt>=5.f&&beatAt<=10.5f,"a beat comes after the calm and by the peak ("+std::to_string(beatAt)+" s)");
  bool noise=false;for(const auto& e:g.m_sounds)if(e.aiRadius>=9.f&&e.aiRadius<=11.f&&e.position.x<18.f)noise=true;(void)soundsBefore;
  check(noise,"the NOISE block plays behind the player, heard by monsters within 10 m");
  check(g.lampPower(g.m_world.lights()[0])==0&&g.lampPower(g.m_world.lights()[1])>0,"the LIGHTS block darkens the zone's lamp, not the one outside");
  check(g.state(stateId("engineering_locked"))==0,"the LATER block waits");
  step(1.7f);
  check(g.state(stateId("engineering_locked"))==1,"the LATER block sets its state after 1.5 s");
  step(.6f);
  check(g.lampPower(g.m_world.lights()[0])>0,"the zone's lamp comes back when the LIGHTS block's two seconds are up");
  check(g.state(stateId("director_tension"))>0&&g.state(stateId("director_tension"))<100,"the menace is a 0-100 gauge ("+std::to_string(g.state(stateId("director_tension")))+")");
  // The rhythm: quiet when the player came in, a fight on the first beat, quiet on the next, a fight again.
  check(g.state(stateId("beats_seen"))==1&&g.state(stateId("fights"))==1&&g.state(stateId("director_mood"))==1,"the first beat's pulse fires a repeating block once and turns the rhythm to a fight");
  check(g.state(stateId("director_pulse"))==0,"the beat's pulse lasts one frame");
  // The lockdown: the open door gated on engineering_open swung shut when the player came into the zone.
  {const auto& d=g.m_world.doors().at(0);check(!d.opening&&d.open<.9f&&g.doorLocked(d),"the SEAL block swings the open, gated door shut and it stays locked ("+std::to_string(d.open)+")");}
  {bool second=false;for(float s=0;s<24&&g.state(stateId("beats_seen"))<3;s+=1.f/60){g.update({},1.f/60);
    if(!second&&g.state(stateId("beats_seen"))==2){second=true;check(g.state(stateId("director_mood"))==2&&g.state(stateId("fights"))==1,"the second beat turns it quiet and the fight block waits");}}
   check(second&&g.state(stateId("beats_seen"))==3&&g.state(stateId("fights"))==2&&g.state(stateId("director_mood"))==1,"the third beat is a fight again (beats "+std::to_string(g.state(stateId("beats_seen")))+", fights "+std::to_string(g.state(stateId("fights")))+")");}
  // Memory: it keeps the 4 m patch where it last heard someone, hears nothing from a quiet step, and can ring there.
  {g.m_player.pos={18,12};g.m_player.z=0;g.setState(stateId("director_lead"),0);g.setState(stateId("director_haunt"),0);
   g.m_stepNoise=1;g.m_stepNoiseAge=0;g.update({},1.f/60);
   check(g.state(stateId("director_lead"))==0,"a quiet step leaves the Director nothing to remember");
   g.m_stepNoise=8;g.m_stepNoiseAge=0;g.update({},1.f/60);
   check(g.state(stateId("director_lead"))==23&&g.state(stateId("director_haunt"))==23,"a loud step is remembered by its patch ("+std::to_string(g.state(stateId("director_lead")))+")");
   g.m_player.pos={5,12};g.m_stepNoise=0;step(.5f);
   ScriptAction seek;seek.type=ScriptAction::Type::Noise;seek.sound=Sound::OneMetalDrag;seek.amount=.8f;seek.value=30;seek.index=2;
   const size_t heard=g.m_sounds.size();g.executeScriptAction(seek);
   check(g.m_sounds.size()==heard+1&&std::fabs(g.m_sounds.back().position.x-18)<.01f&&std::fabs(g.m_sounds.back().position.y-14)<.01f&&g.m_sounds.back().aiRadius==30,
         "NOISE lead rings in that patch after the player has left it, for monsters to hear");
   g.setState(stateId("director_lead"),0);const size_t none=g.m_sounds.size();g.executeScriptAction(seek);
   check(g.m_sounds.size()==none,"with nothing remembered it makes no sound");}
  // A SEAL record writes back as SEAL.
  {const auto text=exportRmc("Director",{{campaign->maps.at(0)}}).text;check((text.find("|SEAL|engineering_open|0")!=std::string::npos||text.find("|SEAL|#"+std::to_string(stateId("engineering_open"))+"|0")!=std::string::npos),"the exporter writes the SEAL block by name");}
  // ----- What it learns about how they get about (Habits.cpp), and what a creature does with it. -----
  {std::string h="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Habits|0\nMAP|0|Hall|0|0|4|4|0|0|6|0.8|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
   for(int y=0;y<24;++y)h+="ROW|0|0|"+std::to_string(y)+"|"+(y==0||y==23?std::string(24,'#'):"#"+std::string(22,'.')+"#")+'\n';
   h+="AI|0|director|director|1|1|23|23|-5|10|learns=1\nFIXTURE|0|"+std::to_string(model::psx_locker)+"|20|12|0|0.6|0.6|2|3.14159|1\n--- CUSTOM_CAMPAIGN_DATA_END ---\n";
   Game q(loadCustomCampaignText(h,"habits.rmc"));q.m_enemies.clear();q.m_god=true;const auto S=[&](const char* n){return q.state(stateId(n));};
   auto go=[&](float seconds,float speed,bool low){for(int i=0;i<int(seconds*60);++i){q.m_player.pos={4,4};q.m_player.crouched=low;q.m_velocity={0,0};q.m_velocity.x=speed;q.learnHabits(1.f/60);}};
   go(60,5,false);const int ran=S("director_runs"),crept=S("director_creeps");check(ran>60&&crept<5,"a minute of running and it knows they run ("+std::to_string(ran)+")");
   go(60,0,false);check(S("director_runs")==ran,"standing still teaches it nothing");
   go(60,1,true);check(S("director_creeps")>60&&S("director_runs")<ran/2,"a minute of creeping and it has changed its mind (creeps "+std::to_string(S("director_creeps"))+", runs "+std::to_string(S("director_runs"))+")");
   Enemy lost{};lost.kind=CreatureKind::Mutant;lost.alive=true;lost.pos=lost.lastKnown={15,12};lost.hp=100;lost.awareness=3;lost.hunchTrail={5,0};
   const auto know=[&](float r,float c,float hd){auto& m=q.m_aiMinds.at(0).habits;m={r,c,hd,0};q.learnHabits(0);};
   auto e=lost;know(0,0,0);check(!q.creatureHunch(e)&&e.awareness==3,"a creature that knows nothing about them gives up where it stands");
   e=lost;know(0,0,80);check(q.creatureHunch(e)&&e.hunchLocker==0&&length(e.lastKnown-Vec2{20,12})<1.6f,"they hide: it goes to try the locker ("+std::to_string(e.lastKnown.x)+", "+std::to_string(e.lastKnown.y)+")");
   e.pos=e.lastKnown;const bool more=q.creatureHunch(e);check(!more||e.hunchLocker!=0,"and does not try the same one twice running");
   e=lost;e.pos=e.lastKnown={6,18};know(80,0,0);check(q.creatureHunch(e)&&e.lastKnown.x>11&&std::fabs(e.lastKnown.y-18)<.1f,"they run: it goes on the way they were going ("+std::to_string(e.lastKnown.x)+")");
   e=lost;e.pos=e.lastKnown={6,18};know(0,80,0);int tries=0;while(tries<9&&q.creatureHunch(e)){++tries;e.pos=e.lastKnown;}check(tries>=2&&tries<=4&&length(e.lastKnown-Vec2{6,18})<13,"they creep: it looks about close by, "+std::to_string(tries)+" places, and then lets it go");
   know(70,20,40);q.setState(stateId("director_nook"),9);q.setState(stateId("a_door"),1);q.freshStart();
   check(S("director_runs")==70&&S("director_hides")==40&&S("director_nook")==9&&S("a_door")==0,"a fresh start wipes the shift and not what it learnt");}
  // Two of them after one player, round a block of wall: the near one straight on, the far one round the other side (Habits.cpp, goRound).
  // Without an AI that learns there, both come the same way, as they always did.
  for(const bool learns:{true,false}){std::string h="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Pair|0\nMAP|0|Ring|0|0|11.5|3.5|0|0|4|0.8|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
   for(int y=0;y<24;++y){std::string row=y==0||y>17?std::string(24,'#'):"####"+std::string(16,'.')+"####";if(y>=7&&y<=13)row.replace(8,7,7,'#');h+="ROW|0|0|"+std::to_string(y)+"|"+row+'\n';}
   if(learns)h+="AI|0|director|director|1|1|23|23|-5|10|learns=1\n";
   Game q(loadCustomCampaignText(h+"--- CUSTOM_CAMPAIGN_DATA_END ---\n","pair.rmc"));q.m_god=true;q.m_enemies.clear();
   for(const Vec2 at:{Vec2{5.5f,8.5f},Vec2{5.5f,14.5f}}){Enemy c{};c.kind=CreatureKind::Mutant;c.alive=true;c.pos=c.home=at;c.hp=100;c.lastKnown={11.5f,3.5f};c.awareness=10;c.state=Enemy::State::Chase;q.m_enemies.push_back(c);}
   Vec2 in[2]{};bool here[2]{};float quietest=9;
   for(int i=0;i<60*20&&!(here[0]&&here[1]);++i){q.m_player.pos={11.5f,3.5f};q.m_player.z=0;q.m_velocity={};q.update({},1.f/60);
    for(int k=0;k<2;++k){auto& c=q.m_enemies[size_t(k)];if(!here[k]){c.lastKnown={11.5f,3.5f};c.awareness=std::max(c.awareness,5.f);if(length(c.pos-q.m_player.pos)<3.3f){here[k]=true;in[k]=c.pos;}}if(k==1&&c.roundLeft>0)quietest=std::min(quietest,c.voiceTimer);}}
   const std::string where="near one in at "+std::to_string(in[0].x)+", "+std::to_string(in[0].y)+", far one at "+std::to_string(in[1].x)+", "+std::to_string(in[1].y);
   check(here[0]&&here[1],"both of them get there ("+where+")");
   if(learns){check(in[0].x<11.5f&&in[1].x>11.5f,"the far one comes in from the other side");check(quietest<9&&quietest>=0,"and it was quiet about it");}
   else check(in[0].x<11.5f&&in[1].x<11.5f,"with nothing that learns, they queue up as before");}
 }catch(const std::exception& e){check(false,std::string("exception: ")+e.what());}
 report<<(failed?"FAIL":"PASS")<<'\n';return failed==0;
}
}
