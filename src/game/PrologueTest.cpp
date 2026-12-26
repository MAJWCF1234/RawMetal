#include "Game.h"
#include "../world/CustomCampaign.h"
#include <fstream>
#include <filesystem>
#include <chrono>

namespace retro {
// Views: 0 desk at shift start, 1 chat open, 2 corridor during the alarm,
// 3 lobby facing the waiting cab, 4 inside the cab after impact. The office
// floor is z 9 (the shaft floor is level with the Foundry's).
Game Game::prologueInspection(int stage){
 Game g;g.startNewGame();
 auto frames=[&](int count){for(int i=0;i<count;++i)g.update({},1.f/60);};
 auto place=[&](Vec2 p,float z,Vec2 target,float pitch){g.m_player.pos=p;g.m_player.z=z;g.m_player.angle=std::atan2(target.y-p.y,target.x-p.x);g.m_player.pitch=pitch;};
 frames(120);
 if(stage>=1){InputState use;use.use=true;g.update(use,1.f/60);frames(stage==1?60*18:60*37);}
 if(stage==2)place({13.f,5.5f},9,{18.f,5.8f},-4);
 if(stage==3)place({17.f,10.5f},9,{17.f,17.f},-8);
 // 5-8: wide from the south-east corner, the doorway, over the shoulder at the desk, west side.
 if(stage>=5&&stage<=8){const Vec2 eye[]={{9.1f,9.1f},{9.6f,6.f},{4.6f,5.6f},{2.7f,5.f}},look[]={{4.2f,3.f},{3.f,4.f},{4.6f,3.f},{6.5f,3.f}};const float pitch[]={-10,-8,-24,-12};place(eye[stage-5],9,look[stage-5],pitch[stage-5]);}
 // 9-10: standing against corridor walls (close-range post and lamp checks).
 if(stage==9)place({18.3f,5.6f},9,{20.f,5.6f},-4);
 if(stage==10)place({13.f,5.15f},9,{13.4f,3.f},2);
 if(stage==4){place({17.f,16.8f},9,{17.f,13.f},0);g.update({},1.f/60);g.setState(stateId("office_drop"),1);frames(60*4);place({16.f,17.5f},g.player().z,{18.f,15.2f},10);}
 // 11-14: the man in the records room (at work, then at the glass), the lobby once the lights have gone, the foot of the shaft.
 if(stage==11){g=Game();g.startNewGame();frames(120);place({13.6f,6.5f},9,{13.6f,3.f},-3);frames(60);}
 if(stage==12)place({13.2f,6.5f},9,{13.5f,3.f},-3);
 if(stage==13)place({13.8f,12.6f},9,{18.f,16.f},-3);
 if(stage==14){place({17.f,16.8f},9,{17.f,13.f},0);g.update({},1.f/60);g.setState(stateId("office_drop"),1);frames(60*14);place({17.4f,20.6f},0,{12.f,20.8f},-3);frames(60);}
 g.m_logTime=std::min(g.m_logTime,1.f);g.equipWeapon(WeaponId::Fists);g.update({},1.f/60);
 return g;
}
// Claire in play, for --body-inspection: the most open spot on the Foundry
// floor (the one with the longest clear sight lines all round, 4 m at most),
// shotgun drawn, so she can run a second each way and the camera circle her.
Game Game::bodyInspection(){
 auto g=mapInspection({3.5f,4.5f},0,0,0,true,0,true);g.m_inspectionCamera=false;
 const auto&w=g.m_world;float best=-1;Vec2 spot{3.5f,4.5f};
 for(int y=2;y<22;++y)for(int x=2;x<22;++x){Vec2 at{x+.5f,y+.5f};const float feet=w.floorHeight(at.x,at.y);float open=4;
  for(int k=0;k<16;++k){const float a=k*kPi/8;for(float r=.5f;r<=4.f;r+=.5f){Vec2 q=at+Vec2{std::cos(a),std::sin(a)}*r;
   if(std::fabs(w.floorHeight(q.x,q.y)-feet)>.05f||!w.rayClear(at,feet+1.f,q,feet+1.f)){open=std::min(open,r-.5f);break;}}}
  if(open>best){best=open;spot=at;}}
 g.m_player.pos=spot;g.m_player.z=w.floorHeight(spot.x,spot.y);g.m_player.angle=0;g.m_player.pitch=0;g.equipWeapon(WeaponId::Shotgun);g.m_holster=0;
 for(int i=0;i<30;++i)g.update({},1.f/60);return g;
}
// UI captures: 0 title, 1 HUD armed, 2 pause menu, 3 death, 4 inventory, 5 prologue objective.
Game Game::uiInspection(int view){
 if(view==5)return prologueInspection(0);
 // A conversation: the Silent Acre's camp elder by his fire (ZonePeopleTest's spot), from a pace and a half.
 if(view==10){auto g=zoneInspection(15,{13,14},0,0);int elder=-1;float nearest=1.5f;
  for(size_t i=0;i<g.m_friendlyActors.size();++i){const auto& npc=g.m_friendlyActors[i];if(npc.level!=g.level())continue;const float d=length(npc.pose.position-Vec2{19.5f,12.8f});if(d<nearest){nearest=d;elder=int(i);}}
  if(elder>=0){const auto at=g.m_friendlyActors[size_t(elder)].pose.position;g.m_player.pos=at+Vec2{.5f,-1.6f};g.m_player.z=g.groundHeight(g.m_player.pos,float(World::TerrainMaxZ+1));
   g.m_player.angle=std::atan2(at.y-g.m_player.pos.y,at.x-g.m_player.pos.x);g.m_player.pitch=0;g.equipWeapon(WeaponId::Fists);for(int i=0;i<30;++i)g.update({},1.f/60);
   InputState use{};use.use=true;g.update(use,1.f/60);for(int i=0;i<90;++i)g.update({},1.f/60);}
  return g;}
 Game g;
 // The title, settled (its hologram struck up long ago); 19 to 21 the other three CCTV feeds; 22 a feed changing,
 // a fifth of a second in: the last picture still burning, the new one rolling.
 if(view==0||(view>=19&&view<=22)){g.showTitleScreen();g.update({},1.f/60);g.m_holo.time=9.3f;g.m_holo.boot=-10;g.m_holo.nextTear=99;
  if(view>=19&&view<=21){g.m_holo.camera=view-18;g.m_holo.cameraAt=-10;}
  if(view==22){g.m_holo.camera=0;g.m_holo.cameraAt=-10;InputState right{};right.menuRight=true;g.update(right,1.f/60);g.m_holo.cameraAt=g.m_holo.time-.21f;}
  return g;}
 for(int i=0;i<30;++i)g.update({},1.f/60);
 if(view==2)g.m_paused=true;
 if(view==3)g.m_player.health=0;
 if(view==4||view==23)g.m_inventoryOpen=true;
 // 24-27: every weapon and its ammunition in the same pack, including
 // a three-digit count, a partial magazine and a completely loaded pool.
 if(view>=24&&view<=27){
  g.grantHandgun(36);g.grantMachinePistol(130);g.grantSniper(5);
  g.m_player.pool(WeaponId::Handgun)={view==25?1000:36,7};
  g.m_player.pool(WeaponId::MachinePistol)={130,24};
  g.m_player.pool(WeaponId::Sniper)={5,5};
  g.m_inventoryOpen=true;
  const int key[]={2000+int(WeaponId::Shotgun),1000+int(WeaponId::Handgun),1000+int(WeaponId::MachinePistol),1000+int(WeaponId::Sniper)};
  const auto items=g.inventoryItems();
  for(int i=0;i<int(items.size());++i)if(items[size_t(i)].key==key[view-24])g.m_inv.selected=i;
 }
 // 23: the pack mid-drag, the long gun taken off its mount and carried over the grid.
 if(view==23){auto press=[&](int x,int y,bool held){InputState c{};c.fire=held;c.pointerX=Inv::pointer(x);c.pointerY=Inv::pointer(y);g.update(c,1.f/60);};
  const auto r=inventorySlotRect(0);press(r.x+60,r.y+70,false);press(r.x+60,r.y+70,true);press(r.x+200,r.y+20,true);press(Inv::GridX+90,Inv::GridY+130,true);}
 // The plate pages: save (two slots filled), load, the overwrite question, then the console.
 if(view>=6&&view<=8){g.m_paused=true;g.m_menuPage=view==6?MenuPage::Save:view==7?MenuPage::Load:MenuPage::Overwrite;g.m_menuSelection=view==8?1:0;
  g.m_slotLabels[0]="SLOT 1 / MAP 14 / 42 MIN / HP 82";g.m_slotLabels[1]="SLOT 2 / MAP 3 / 12 MIN / HP 100";g.m_slotLabels[2]="SLOT 3 / EMPTY";g.m_checkpointLabel="AUTOSAVE / MAP 14 / 40 MIN / HP 90";}
 // The custom map archive, then the multiplayer page with no link.
 if(view==13){g.showTitleScreen();if(!g.m_customMapDirectory.empty())g.loadCustomCampaignDirectory(g.m_customMapDirectory);g.m_customMapsOpen=true;g.m_titleSelection=0;g.update({},1.f/60);return g;}
 if(view==14){g.showTitleScreen();g.openTitlePage(TitlePage::Multiplayer);g.update({},1.f/60);return g;}
 // In play: the run won, a log terminal up, a note in hand, a hit just taken.
 if(view==15)g.m_won=true;
 if(view==16||view==17){const auto& all=g.world().terminals();for(size_t i=0;i<all.size();++i)if(all[i].paper()==(view==17)){g.m_activeLog=int(i);g.m_logTime=5;break;}}
 if(view==18)g.m_damageFlash=.5f;
 // Settings: AUDIO with its first row lit, then CONTROLS scrolled to its last row.
 if(view==11||view==12){g.m_paused=true;g.openSettings(view==11?SettingsTab::Audio:SettingsTab::Controls);g.m_settingsOnTabs=false;
  g.m_menuSelection=view==11?0:int(g.settingsRows().size())-1;g.keepSettingsInView();}
 if(view==9){g.m_consoleOpen=true;g.m_consoleLog.push_back("> where");g.m_consoleLog.push_back("MAP 0 FOUNDRY / 12.4 3.1 0.0");}
 return g;
}
// Plays the Security Office prologue with real input: open the chat, wait out
// the alarm, run to the service lift, ride the drop, open the cab door and walk
// the shaft passage into Map 0 without the session restarting.
bool Game::testPrologue(){
 std::ofstream report("prologue-test.txt");int checks=0,failed=0;
 auto check=[&](bool ok,const char*text){++checks;failed+=!ok;report<<(ok?"PASS ":"FAIL ")<<text<<'\n';report.flush();};
 try{
  {Game menu;menu.showTitleScreen();menu.m_titleSelection=0;InputState accept{};accept.menuAccept=true;menu.update(accept,.01f);menu.update({},.01f);menu.update(accept,.01f);menu.update({},.01f);
   check(menu.worldId()==WorldId::Campaign&&menu.level()==PrologueChunk&&!menu.titleScreen(),"New Game from the title opens the Security Office on the campaign grid");}
  auto saves=std::filesystem::temp_directory_path()/("rawmetal-prologue-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::create_directories(saves);
  Game g;g.startNewGame();g.m_saveDirectory=saves.wstring();
  auto frames=[&](int count,InputState input={}){for(int i=0;i<count;++i)g.update(input,1.f/60);};
  frames(2);
  check(g.activeObjectiveText()=="Answer the message on your workstation","Shift starts on the workstation objective");
  check(g.nearbyTerminal()>=0,"Spawn faces a usable workstation");
  frames(120);
  check(g.state("office_lift_arrived")!=0,"Service lift is waiting at the security level before the alarm");
  InputState use;use.use=true;g.update(use,1.f/60);frames(1);
  check(g.state("office_chat")>0,"E opens the Lab 4 chat");
  const auto lit=[&](Vec2 at,float reach){int on=0;for(const auto& l:g.world().lights())if(length(l.position-at)<reach&&g.lampSwitchedOn(l))++on;return on;};
  const auto man=[&]{return g.world().actorPose(0);};
  check(g.state("office_power")==0&&man().position.y<2.6f,"The lights are on and the man in the records room is at his cabinets");
  frames(60*12);
  {int desk=g.activeLog();check(desk>=0&&g.logTime()>0&&g.terminalMessages(desk).size()>=3&&g.terminalConversationActive(desk),"Workstation stays open past the old 9 s limit while Lab 4 is still messaging");}
  frames(60*16);
  check(g.state("office_chat")>0&&!g.state("office_run"),"Chat plays before the alarm without a premature run order");
  check(g.alarmPulse()==0,"No alarm wash during the quiet chat");
  check(g.state("office_power")==1,"The tremor comes before the alarm, and the lights start to go");
  frames(60*7);
  check(g.state("office_alarm")>0&&g.state("office_run")!=0,"Alarm follows the chat and orders the run");
  check(g.activeObjectiveText()=="Get to the service lift","Run objective replaces the workstation objective");
  check(g.state("office_power")==2&&lit({17,13.6f},.5f)==1&&lit({12.2f,6},.4f)==0,"The lockdown takes the corridor lights and leaves the lift's");
  check(length(man().position-Vec2{13.4f,3.5f})<.2f&&man().clip==3,"The man in the records room is at the glass");
  {Game resumed;resumed.m_saveDirectory=saves.wstring();bool loaded=resumed.loadCheckpoint();check(loaded&&resumed.worldId()==WorldId::Campaign&&resumed.level()==PrologueChunk&&resumed.state("office_run")&&resumed.activeObjectiveText()=="Get to the service lift","Run checkpoint reloads the embedded prologue in a fresh session");}
  {float peak=0;for(int i=0;i<120;++i){g.update({},1.f/60);peak=std::max(peak,g.alarmPulse());}check(peak>.8f,"Alarm klaxon drives the red beacon wash");}
  auto walk=[&](Vec2 target){for(int i=0;i<900&&length(g.player().pos-target)>.15f;++i){auto d=target-g.player().pos;g.m_player.angle=std::atan2(d.y,d.x);InputState step;step.forward=true;step.sprint=true;g.update(step,1.f/60);}return length(g.player().pos-target)<=.15f;};
  bool ran=walk({8.f,5.5f});check(g.logTime()==0,"Walking away from the desk closes the computer");ran=ran&&walk({10.5f,5.5f})&&walk({17.f,5.8f})&&walk({17.f,13.f})&&walk({17.f,16.8f});
  report<<"player="<<g.player().pos.x<<','<<g.player().pos.y<<','<<g.player().z<<'\n';
  check(ran&&std::fabs(g.player().z-9)<.1f,"Real movement runs from the desk through the corridor onto the lift");
  const unsigned revision=g.sessionRevision();
  frames(60*4);
  check(g.state("office_lift_bottom")!=0&&g.player().z<.5f,"Cable failure drops the cab and its passenger to the sub-level");
  check(g.state("office_crash")>0,"Impact starts the crash beat");
  {bool early=walk({17.f,18.6f});g.m_player.angle=kPi*.5f;InputState open;open.use=true;g.update(open,1.f/60);frames(60);
   InputState push;push.forward=true;for(int i=0;i<60;++i)g.update(push,1.f/60);
   report<<"settling="<<early<<' '<<g.player().pos.x<<','<<g.player().pos.y<<" done="<<g.state("office_prologue_done")<<'\n';
   check(g.state("office_prologue_done")||g.player().pos.y<19.3f,"The cab door holds while the crash is still settling");}
  frames(60*6);
  check(g.worldId()==WorldId::Campaign&&g.level()==PrologueChunk&&g.activeObjectiveText()=="Get out of the shaft","The crash leaves you in the shaft with a way out to find");
  {g.m_player.angle=kPi*.5f;InputState open;open.use=true;g.update(open,1.f/60);frames(90);}
  bool out=walk({17.f,20.6f})&&walk({3.5f,20.6f})&&walk({3.5f,23.5f});
  report<<"passage="<<g.player().pos.x<<','<<g.player().pos.y<<','<<g.player().z<<" level "<<g.level()<<'\n';
  check(out,"The cab door opens on the shaft passage, which runs to the Foundry seam");
  for(int i=0;i<120&&g.level()!=0;++i){g.m_player.angle=kPi*.5f;InputState step;step.forward=true;g.update(step,1.f/60);}
  check(g.worldId()==WorldId::Campaign&&g.level()==0&&g.sessionRevision()==revision&&!g.titleScreen()&&g.player().health==100,"Walking down the passage streams into the Foundry: no restart, no cut");
  check(walk({3.5f,4.f})&&g.objective(stateId("office_out"))==ObjectiveStatus::Complete,"The passage comes out in the Foundry's lift alcove and the shaft objective is done");
  std::error_code error;std::filesystem::remove_all(saves,error);
 }catch(const std::exception&e){report<<"Runtime exception: "<<e.what()<<'\n';check(false,"Prologue runs without an exception");}
 report<<checks-failed<<'/'<<checks<<" checks passed\n";return failed==0;
}
}
