// The generator start (189): D4 goes to the crank and holds it, three starters get thrown, it runs. Then he is wrecked, his
// drive goes in a pocket and complains, and he is built again.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <string>

namespace retro::lab { namespace {
struct Crank {bool waits=false,goes=false,reach=false,slips=false,leaves=false,runs=false,freed=false,kept=false,spoke=false,back=false;bool loads=false;float took=0;std::string where;};
thread_local Crank got;
Enemy* him(Game& g){for(auto& e:LabAccess::enemies(g))if(e.companion())return &e;return nullptr;}
int st(Game& g,const char* name){return LabAccess::scriptState(g,stateId(name));}
void run(Game& g,float seconds){for(float t=0;t<seconds;t+=.05f)g.update({},.05f);}
const bool registered=add({
  .name="d4-crank",
  .summary="D4 holds the generator's crank while three starters are thrown; wrecked, his drive rides along and talks",
  .fixtures={"d4-crank"},
  .setup=[](Scene& s){got={};Game& g=s.g();LabAccess::setGod(g,true);LabAccess::loadLevel(g,189);LabAccess::playerCamera(g);
    auto& p=LabAccess::player(g);p.pos={9.6f,16.6f};p.z=-15.f;p.angle=1.57f;p.pitch=0;
    for(const char* on:{"eng_substation_on","eng_d4_head","eng_d4_arm","eng_d4_leg","eng_d4_drive"})g.setState(stateId(on),1);},
  .step=[](Scene& s,float){
    Game& g=s.g();auto& p=LabAccess::player(g);p.z=-15.f;
    if(s.frame==2){run(g,1);g.setState(stateId("eng_generator"),1);run(g,1);got.waits=st(g,"eng_generator")==1&&!st(g,"eng_d4_crank");   // nobody to send yet
      Game other;LabAccess::loadLevel(other,192);if(const auto* e=him(other)){Enemy walk=*e;walk.pos=walk.home={9.5f,19.4f};walk.z=walk.homeZ=-15.f;walk.originLevel=192;walk.originHome=e->home;LabAccess::enemies(g).push_back(walk);}
      g.setState(stateId("d4_order"),1);}
    if(s.frame==4){run(g,.5f);got.goes=st(g,"eng_generator")==0&&st(g,"d4_order")==4;
      for(;got.took<20&&!st(g,"eng_d4_crank");got.took+=.05f)g.update({},.05f);got.reach=st(g,"eng_d4_crank")==1;if(const auto* e=him(g))got.where="at "+std::to_string(e->pos.x)+","+std::to_string(e->pos.y)+" bound for "+std::to_string(e->home.x)+","+std::to_string(e->home.y)+", awareness "+std::to_string(e->awareness);p.pos={13.4f,16.6f};p.angle=-2.1f;}
    if(s.frame==11){Game again;got.loads=LabAccess::decodeSave(again,LabAccess::encodeSave(g));for(int i=0;i<60;++i)again.update({},.05f);got.loads=got.loads&&st(again,"eng_d4_crank")==1&&him(again)&&length(him(again)->pos-Vec2{12.1f,14.3f})<.8f;}
    if(s.frame==12){g.setState(stateId("eng_start_1"),1);run(g,46.5f);got.slips=st(g,"eng_start_1")==0&&!st(g,"eng_power_restored")&&st(g,"eng_d4_crank")==1;
      g.setState(stateId("d4_order"),1);run(g,.3f);got.leaves=st(g,"eng_d4_crank")==0;run(g,2);
      g.setState(stateId("eng_generator"),1);for(int i=0;i<400&&!st(g,"eng_d4_crank");++i)g.update({},.05f);}
    if(s.frame==14){for(const char* on:{"eng_start_1","eng_start_2","eng_start_3"})g.setState(stateId(on),1);run(g,.5f);
      got.runs=st(g,"eng_power_restored")==1;got.freed=st(g,"d4_order")==1&&st(g,"eng_d4_crank")==0;}
    if(s.frame==22){g.setState(stateId("eng_d4_wreck"),1);run(g,.2f);got.kept=st(g,"kept_drive")==1&&him(g)&&him(g)->sleeping();
      p.pos=him(g)?him(g)->pos+Vec2{4.5f,0}:p.pos;for(int i=0;i<300&&!got.spoke;++i){g.update({},.05f);got.spoke=g.pickupNotice().find("D4: IT IS DARK IN YOUR POCKET")!=std::string::npos;}
      if(auto* e=him(g)){for(const char* on:{"eng_d4_head","eng_d4_arm","eng_d4_leg"})g.setState(stateId(on),1);run(g,.5f);const bool early=st(g,"eng_d4_drive")==1;
        p.pos=e->pos+Vec2{1.2f,0};run(g,.3f);got.back=!early&&st(g,"eng_d4_drive")==1&&st(g,"kept_drive")==0&&!him(g)->sleeping();}}
    g.update({},.05f);
  },
  .capture=[](Scene& s,const Frame&){if(s.frame==10)s.shoot("crank-hold");if(s.frame==18)s.shoot("crank-runs");},
  .metrics=[](Scene&,Report& r){
    r.check("asking with nobody there waits for him",got.waits);r.check("he is sent",got.goes);
    r.check("he reaches the crank",got.reach,std::to_string(got.took)+" s, "+got.where);r.check("a load leaves him holding it",got.loads);r.check("it slips if you are slow",got.slips);
    r.check("calling him away lets go of it, and he can be sent again",got.leaves);r.check("three starters and it runs",got.runs);
    r.check("he is let go afterwards",got.freed);r.check("wrecked, you have his drive",got.kept);
    r.check("and it talks",got.spoke);r.check("it goes back in last, by itself",got.back);
  }
});
}}
