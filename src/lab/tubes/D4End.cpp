// How D4 ends (189, tools/campaign/d4_end.py): it has him by the leg at the jammed door, he comes apart on the way under it,
// and what is left is a drive that says nothing. Then a second body, made of other people's pieces, and it goes in.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <memory>
#include <string>

namespace retro::lab { namespace {
struct End {bool came=false,stood=false,held=false,partway=false,gone=false,kept=false,told=false,silent=true,loads=false,midway=false,again=false,rides=true;int pieces=0;float moved=0;std::string how,trail;};
thread_local End got;
Enemy* him(Game& g){for(auto& e:LabAccess::enemies(g))if(e.companion()&&e.alive)return &e;return nullptr;}
std::string where(Game& g){for(int l=0;l<g.chunkCount();++l)for(const auto& e:g.chunkEnemies(l))if(e.traits&&e.traits->display=="D4")return std::to_string(l)+"@"+std::to_string(e.pos.x).substr(0,4)+","+std::to_string(e.pos.y).substr(0,4)+(e.alive?"":"dead")+(e.sleeping()?"asleep":"")+" o"+std::to_string(e.order);return "nowhere";}
int st(Game& g,const char* name){return LabAccess::scriptState(g,stateId(name));}
// Built, and left standing in the robotics hall while you went and stood at the door. He has to come by himself.
void ready(Game& g){LabAccess::setGod(g,true);LabAccess::loadLevel(g,192);
  for(const char* on:{"eng_d4_head","eng_d4_arm","eng_d4_leg","eng_d4_drive"})g.setState(stateId(on),1);
  LabAccess::fitParts(g);g.setState(stateId("d4_order"),2);g.setState(stateId("eng_power_restored"),1);
  LabAccess::loadLevel(g,189);for(auto& e:LabAccess::enemiesIn(g,192))if(e.traits&&e.traits->display=="D4"){e.wakeState=0;e.pos=e.home={16.6f,9.4f};e.moveOut(192);}   // (going there and back puts him on his hook again)
  auto& p=LabAccess::player(g);p.pos={12.f,6.2f};p.z=-15;p.angle=-1.5f;p.pitch=-34;}
const bool registered=add({
  .name="d4-end",
  .summary="The blast door: D4 is taken apart in front of you, his pieces stay, his drive is yours and silent, and another body takes it",
  .fixtures={"d4-end"},
  .setup=[](Scene& s){got={};Game& g=s.g();LabAccess::playerCamera(g);ready(g);got.trail+=" start "+where(g);},
  .step=[](Scene& s,float){
    Game& g=s.g();auto& p=LabAccess::player(g);
    constexpr float dt=.05f;
    // One frame of the tube is a tenth of a second from the moment it has hold of him.
    if(s.frame==1){p.pos={17,8};g.setState(stateId("eng_blast_lift"),1);for(int i=0;i<600&&!st(g,"eng_blast_jam");++i)g.update({},dt);
      const auto* e=him(g);got.came=e!=nullptr;for(int i=0;i<int(11/dt)&&!st(g,"eng_d4_taken");++i){g.update({},dt);if(i%10==0){const auto* w=him(g);got.trail+=w?" "+std::to_string(w->pos.x).substr(0,4)+","+std::to_string(w->pos.y).substr(0,4):" -"+where(g);}}
      p.pos={12.f,6.2f};e=him(g);got.stood=e&&length(e->pos-Vec2{12.4f,2.6f})<1.5f;if(e)got.how="at "+std::to_string(e->pos.x)+","+std::to_string(e->pos.y);
      for(int i=0;i<300&&!(him(g)&&him(g)->staged>0);++i)g.update({},dt);}
    p.pos={12.f,6.2f};p.z=-15;p.angle=-1.5f;p.pitch=-34;
    for(int i=0;i<2;++i){g.update({},dt);if(g.pickupNotice().find("DRIVE")!=std::string::npos)got.silent=false;}
    if(const auto* e=him(g)){got.moved=std::max(got.moved,2.6f-e->pos.y);got.held|=e->staged>0;}
    got.partway|=LabAccess::looseParts(g)==2&&!st(g,"eng_d4_leg")&&!st(g,"eng_d4_arm")&&st(g,"eng_d4_head");
    if(s.frame==28){Game half;got.midway=LabAccess::decodeSave(half,LabAccess::encodeSave(g));LabAccess::setGod(half,true);for(int i=0;i<int(34/dt);++i)half.update({},dt);
      got.midway=got.midway&&!him(half)&&st(half,"kept_drive")==1&&st(half,"eng_blast_told")==1;}
    if(s.frame==100){got.gone=!him(g);got.pieces=LabAccess::looseParts(g);got.kept=st(g,"kept_drive")==1;got.told=st(g,"eng_blast_told")==1;
      Game after;got.loads=LabAccess::decodeSave(after,LabAccess::encodeSave(g));for(int i=0;i<40;++i)after.update({},dt);got.loads=got.loads&&!him(after)&&st(after,"kept_drive")==1&&LabAccess::looseParts(after)==3;
      const std::string was=g.pickupNotice();for(int i=0;i<int(50/dt);++i){g.update({},dt);if(g.pickupNotice().find("D4:")!=std::string::npos&&g.pickupNotice()!=was)got.silent=false;}
      p.pos={12.4f,2.2f};for(int i=0;i<10;++i)g.update({},dt);got.rides=st(g,"eng_d4_drive_out")==0;
      // Another floor, another body. Its head came off something else.
      Enemy body;const auto& all=g.chunkEnemies(192);for(const auto& e:all)if(e.traits&&e.traits->display=="D4")body=e;for(const auto& e:LabAccess::enemies(g))if(e.traits&&e.traits->display=="D4")body=e;
      if(body.traits){auto look=std::make_shared<EntityTraits>(*body.traits);look->scrapped=look->wrecked=0;for(auto& part:look->parts)part.state=stateId("again_"+part.name);
        body.traits=look;body.alive=true;body.deathTime=0;body.hp=body.maxHp;body.wakeState=look->parts.back().state;body.partsOn=255;body.pos=body.home={12.f,12.f};body.z=body.homeZ=-15;LabAccess::enemies(g).push_back(body);
        p.pos={12,13.2f};for(int i=0;i<10;++i)g.update({},dt);const bool early=st(g,"again_drive")==1;for(const auto& part:look->parts)if(part.name!="drive")g.setState(part.state,1);
        for(int i=0;i<10;++i)g.update({},dt);got.again=!early&&st(g,"again_drive")==1&&st(g,"kept_drive")==0&&him(g)&&!him(g)->sleeping();}}
  },
  .capture=[](Scene& s,const Frame&){for(int f:{4,9,13,18,21,26,30,34,38,42,46,49,51,53,55,57,60,66,72,95})if(s.frame==f)s.shoot(("end-"+std::string(f<10?"0":"")+std::to_string(f)).c_str());},
  .metrics=[](Scene&,Report& r){
    r.check("left two rooms away, he comes when the door needs him",got.came,got.trail);r.check("he stands at the door",got.stood,got.how+got.trail);
    r.check("it is him that is moved, not a copy",got.held&&got.moved>1.6f,std::to_string(got.moved)+" m");
    r.check("a leg and an arm are off and the head is not, yet",got.partway);r.check("then there is no D4",got.gone);
    r.check("a head, an arm and a leg stay on the floor",got.pieces==3,std::to_string(got.pieces));r.check("his drive is yours",got.kept);
    r.check("and says nothing for a minute",got.silent);r.check("you pick it up by walking over",got.rides);r.check("the way on opens after it, not before",got.told);
    r.check("a save in the middle of it still ends the same way",got.midway);r.check("a load afterwards leaves him gone and the pieces where they were",got.loads);
    r.check("a second body made of scrap takes the drive, last, and gets up",got.again);
  }
});
}}
