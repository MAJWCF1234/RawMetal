// Medical Triage (72): the patient on the bed sits up behind whoever goes past him. A test player once walked by the wrong
// side of his box and it was written down as a missed trigger. At the band desk he waits until you have seen
// the man sitting there; past it he turns for everybody. There is no way through the room that leaves him sitting there.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <fstream>
#include <string>
namespace retro::lab { namespace {
struct Way {const char* name;Vec2 at;float angle;};
const Way ways[]={{"the band desk, looking at the man in the chair",{1.6f,5.f},1.19f},{"the band desk, back to the man, then on past",{1.6f,5.f},kPi},{"round the north side",{9.f,3.f},0},{"in from the east",{19.f,12.f},kPi}};
int st(Game& g,const char* name){return LabAccess::scriptState(g,stateId(name));}
bool past(){
 std::ofstream o("triage.txt");bool all=true;const auto check=[&](const std::string& what,bool ok){all&=ok;o<<(ok?"PASS ":"FAIL ")<<what<<std::endl;};
 for(auto& w:ways){Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,72);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);const float z=p.z;p.pos={3,3};
  for(int i=0;i<20;++i)g.update({},.05f);
  check(std::string("nothing before anybody comes: ")+w.name,!st(g,"md_triage_turn")&&!st(g,"md_triage_risen"));
  p.pos=w.at;p.z=z;p.angle=w.angle;
  if(w.angle==kPi&&w.at.x<5){for(int i=0;i<60;++i)g.update({},.05f);check("with your back to the desk he bides his time",!st(g,"md_triage_turn"));p.pos={9.f,5.f};}
  bool turned=false,saved=&w!=&ways[0];float took=0;
  for(;took<12&&!st(g,"md_triage_risen");took+=.05f){g.update({},.05f);turned|=st(g,"md_triage_turn")==1;
   if(turned&&!saved){Game again;const bool loaded=LabAccess::decodeSave(again,LabAccess::encodeSave(g));for(int i=0;i<200;++i)again.update({},.05f);check("saved as he turned, he still gets up",loaded&&st(again,"md_triage_risen")==1);saved=true;}}
  check(std::string("he turns and gets up: ")+w.name+" ("+std::to_string(took)+" s)",turned&&st(g,"md_triage_risen")==1);}
 return all;}
const bool registered=add({.name="triage",.summary="map 72: the patient turns and gets up whichever way the player comes past, and a save in the middle does not lose him; triage.txt",.standalone=past});
}}
