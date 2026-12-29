#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/Game.h"
#include "game/ai/guard/Resolve.h"
#include <fstream>
namespace retro::lab {
namespace {
bool intakeSetup(){
 std::ofstream log("intake-setup.txt");
 bool ok=true;
 auto check=[&](bool pass,const char* name){log<<(pass?"PASS ":"FAIL ")<<name<<'\n';ok&=pass;};
 for(bool contact:{true,false}){
  auto game=std::make_unique<Game>();auto& g=*game;
  LabAccess::loadLevel(g,68);
  auto& p=LabAccess::player(g);p.pos={12.f,2.2f};p.z=g.world().floorHeight(12,2.2f);
  auto state=[&](const char* name){return LabAccess::scriptState(g,stateId(name));};
  auto tick=[&](int n){while(n-->0)g.update({},.05f);};
  tick(1);
  check(!state("rf_intake_deploy")&&!state("rf_intake_sweep"),"The reserve starts on standby");
  if(contact){
   LabAccess::setState(g,stateId("rf_intake_lead_damage"),20);tick(3);
   check(state("rf_intake_deploy")&&!state("rf_intake_sweep"),"A wound deploys the reserve without completing the story cue");
   int kits=g.medkits();p.pos={12,3.4f};tick(2);
   check(g.medkits()==kits+1,"The vestibule kit can be picked up");
   auto loaded=std::make_unique<Game>();
   check(LabAccess::decodeSave(*loaded,LabAccess::encodeSave(g))&&
     LabAccess::scriptState(*loaded,stateId("rf_intake_deploy"))&&loaded->medkits()==g.medkits(),
     "Deployment and kit survive save/load");
  }else{
   LabAccess::setGod(g,true);tick(400);
   check(state("rf_intake_sweep")&&state("rf_intake_deploy"),"The radio sequence still completes and releases the reserve");
  }
 }
 return ok;
}
const bool setup=add({.name="intake-setup",.summary="Research Intake deployment, kit and save/load",.standalone=intakeSetup});
bool training(){
 std::ofstream log("guard-training.txt");
 bool ok=true;
 auto check=[&](bool passed,const char* name){log<<(passed?"PASS ":"FAIL ")<<name<<'\n';ok&=passed;log.flush();};
 const GuardResolve point{true,false,false},rear{true,true,false},alone{false,false,false},hurt{false,false,true};
 using Role=GuardSquadRole;
 check(point.holdDistance(Role::Assault,10,1.35f)<rear.holdDistance(Role::Heavy,10,1.35f),"point advances while rear holds a longer lane");
 check(hurt.holdDistance(Role::Assault,10,1.35f)>alone.holdDistance(Role::Assault,10,1.35f),"unsupported wounded guard hangs back");
 check(point.regroupMs()<rear.regroupMs()&&rear.regroupMs()<hurt.regroupMs(),"support shortens hesitation");
 check(hurt.holdDistance(Role::Rusher,10,1.1f)==1.1f,"rusher keeps authored behavior");
 check(Game::testGuardTactics(),"tactics");
 check(Game::testGuardDefense(),"defense");
 check(Game::testGuardRoles(),"roles");
 check(Game::testGuardPatient(),"medic rendezvous and treatment");
 check(Game::testGuardCombat(),"combat");
 check(Game::testGuardSchedule(),"schedule");
 check(Game::testGuardCover(),"cover");
 return ok;
}
const bool contact=add({.name="guard-contact",.summary="Squad cutoff and radio call timing",.standalone=[]{return Game::testAlarm();}});
const bool registered=add({.name="guard-training",.summary="Guard spacing, confidence and combat regression checks",.standalone=training});
}
}
