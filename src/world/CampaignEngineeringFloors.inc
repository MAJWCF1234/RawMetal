// Chapter 2 Engineering, chunks 182-203: the walkable greybox of the three floors (docs/Design/chapter2-engineering-plan-v3.md,
// lore: docs/Design/chapter2-engineering-lore-v2.md). The pack-model dressing over it is CampaignEngineeringDress.inc. Everything here is
// ordinary map data (rooms, decks, stairs, doors, terminals, script events), so each area exports to the Builder and back
// unchanged (--campaign-override-test) and the artist edits it there.
//
// The thread through it:
//  * The lock-in. The control room's stair door (182, south) follows eng_upper_sealed = 0; reaching the top of the stair
//    seals it (a Seal block) and the Investigator's order comes over the radio.
//  * Power. Three breakers in the substation (187), behind the foreman's keycard (183); breaker 3 needs its part, pulled
//    from the scrap crusher in the basement (199). All three on sets eng_substation_on; the generator in the big area (189)
//    then starts and sets eng_power_restored, which opens the Chapter 3 door (189, north) and the shutter back to Feed
//    Isolation (192, east). (D4 takes over the generator start in step 5.)
//  * The vents. Two crawl runs in the Builder's vent-kit sizes (0.9 m wide, 0.75 m clear): the fan house to the cable gallery
//    upstairs (186 -> 188), and the escape run from the parts store through the test bay to the big area (194 -> 195 -> 189).
namespace eng {
constexpr float Up=-8.f,Ground=-15.f,Low=-21.f;
constexpr int Steel=2,Panel=3,DarkSteel=8,Hazard=13,Concrete=5,Mesh=52;
using Edges=std::initializer_list<EdgeSpec>;

std::shared_ptr<Map> shell(int chunk,float base,Edges edges){
 auto p=std::make_shared<Map>();auto& m=*p;
 m.name=CampaignMapNames[size_t(chunk)];m.definition=CampaignChunks[size_t(chunk)];
 m.wallSurface=SurfaceConcrete;m.floorSurface=SurfaceConcrete;m.ceilingSurface=SurfaceConcrete;
 m.layers.push_back(floorLayer(m.name.c_str(),base));
 for(const auto& e:edges)openEdge(m,e);
 return p;
}
float roof(const Map& m){return m.definition.ceiling;}
void block(Map& m,float x1,float y1,float x2,float y2,float lo,float hi,int material=Panel){wall(m,x1,y1,x2,y2,lo,hi,material);}
void lamps(Map& m,float z,std::initializer_list<Vec2> at,float intensity=1.1f,float range=9.f,float kelvin=4200){for(auto p:at)m.lights.push_back(lamp(p,z,intensity,range,kelvin));}
// A paper or screen: z is over the map's base floor (World::floorHeight), so a deck 7 m up takes z 7.
void note(Map& m,Vec2 p,float z,Readable kind,const char* title,const char* a,const char* b,float yaw=kPi,StateId state=0,StateId need=0){
 terminal(m,p,title,a,b,z,state,need);auto& t=m.terminals.back();t.readable=kind;t.yaw=yaw;
}
ScriptAction act(ScriptAction::Type type,const char* id=nullptr,int value=1,const char* text=nullptr,float amount=0){
 ScriptAction a;a.type=type;if(id)a.id=stateId(id);a.value=value;if(text)a.text=text;a.amount=amount;return a;
}
void event(Map& m,const char* id,ScriptEvent::Scope scope,float x1,float y1,float x2,float y2,float bottom,float top,
           std::initializer_list<std::pair<const char*,int>> when,std::vector<ScriptAction> actions){
 ScriptEvent e;e.id=stateId(id);e.scope=scope;e.x1=x1;e.y1=y1;e.x2=x2;e.y2=y2;e.bottom=bottom;e.top=top;
 for(auto [s,v]:when){ScriptCondition c;c.id=stateId(s);c.value=v;e.conditions.push_back(c);}
 e.actions=std::move(actions);m.scriptEvents.push_back(std::move(e));
}
// A sliding door inside the map (not on a seam): along x at y, or along y at x (alongY). z over the base floor.
Door& slider(Map& m,float a,float b,float at,float z,bool alongY,int leaf,const char* state=nullptr,int value=1,bool follow=false,const char* label="",const char* locked=""){
 Door d{a,b,at,0};d.alongY=alongY;d.z=z;d.leaf=leaf;if(state){d.requireState=stateId(state);d.requireValue=value;}d.follow=follow;d.label=label;d.locked=locked;
 m.doors.push_back(d);return m.doors.back();
}
// Crawl ducts in the Builder's vent-kit sizes (tools/campaign/kits.py duct_shell): 1 m outside, 0.75 m clear inside.
constexpr float VW=.5f,VH=.85f,VS=.05f;
void ductY(Map& m,float xc,float y1,float y2,float z){
 block(m,xc-VW,y1,xc+VW,y2,z,z+VS,DarkSteel);block(m,xc-VW,y1,xc+VW,y2,z+VH-VS,z+VH,Steel);
 block(m,xc-VW,y1,xc-VW+VS,y2,z+VS,z+VH-VS,Steel);block(m,xc+VW-VS,y1,xc+VW,y2,z+VS,z+VH-VS,Steel);
}
void ductX(Map& m,float x1,float x2,float yc,float z){
 block(m,x1,yc-VW,x2,yc+VW,z,z+VS,DarkSteel);block(m,x1,yc-VW,x2,yc+VW,z+VH-VS,z+VH,Steel);
 block(m,x1,yc-VW,x2,yc-VW+VS,z+VS,z+VH-VS,Steel);block(m,x1,yc+VW-VS,x2,yc+VW,z+VS,z+VH-VS,Steel);
}
// A corner cell closed on the two named sides ('N' low y, 'S' high y, 'W' low x, 'E' high x).
void ductCorner(Map& m,float xc,float yc,float z,const char* closed){
 block(m,xc-VW,yc-VW,xc+VW,yc+VW,z,z+VS,DarkSteel);block(m,xc-VW,yc-VW,xc+VW,yc+VW,z+VH-VS,z+VH,Steel);
 for(const char* c=closed;*c;++c){
  if(*c=='N')block(m,xc-VW,yc-VW,xc+VW,yc-VW+VS,z+VS,z+VH-VS,Steel);
  if(*c=='S')block(m,xc-VW,yc+VW-VS,xc+VW,yc+VW,z+VS,z+VH-VS,Steel);
  if(*c=='W')block(m,xc-VW,yc-VW,xc-VW+VS,yc+VW,z+VS,z+VH-VS,Steel);
  if(*c=='E')block(m,xc+VW-VS,yc-VW,xc+VW,yc+VW,z+VS,z+VH-VS,Steel);}
}
// Where a duct passes a seam it has its own one-tile opening (openEdge), filled above the duct (in the room's own wall finish,
// material 3) so only the duct goes through.
void ductSeam(Map& m,char side,float a,float z){
 openEdge(m,{side,a,a+1,z,false,0});
 const float hi=roof(m);
 if(side=='N')block(m,a,0,a+1,1,z+VH,hi,3);
 if(side=='S')block(m,a,23,a+1,24,z+VH,hi,3);
 if(side=='W')block(m,0,a,1,a+1,z+VH,hi,3);
 if(side=='E')block(m,23,a,24,a+1,z+VH,hi,3);
}
// A stair from `lo` to `hi`, 0.19 m a step on 0.28 m treads, running along y (alongY) or x; `ascending` climbs toward +y/+x.
// It starts at `from` and runs as far as it needs.
void stair(Map& m,float a,float b,float from,float lo,float hi,bool alongY,bool ascending){
 const int steps=int(std::ceil((hi-lo)/.19f));const float run=steps*.28f;
 const float s1=ascending?from:from-run,s2=ascending?from+run:from;
 if(alongY)m.stairs.push_back({a,s1,b,s2,lo,hi,steps,true,ascending});
 else m.stairs.push_back({s1,a,s2,b,lo,hi,steps,false,ascending});
}
// The Engineering Director over one area (the same AI record map 180's prototype uses; the Builder's AI window edits it): it
// paces the hunt in tension, beats and quiet spells, and stutters the lamps on a scare.
void engDirector(Map& m,float bottom,float top){
 auto spell=[&](const char* n){const auto id=stateId(n);if(std::none_of(m.stateSpellings.begin(),m.stateSpellings.end(),[&](const auto& p){return p.first==id;}))m.stateSpellings.push_back({id,n});return id;};
 AiAgent d;d.name="engineering";d.id=spell("engineering");d.x2=24;d.y2=24;d.bottom=bottom;d.top=top;
 d.pressure=.85f;d.calm=34;d.peak=50;
 d.tension=spell("engineering_tension");d.inside=spell("engineering_inside");d.beat=spell("engineering_beat");
 d.quiet=spell("engineering_quiet");d.pulse=spell("engineering_pulse");d.mood=spell("engineering_mood");
 m.recordFields[recordFieldKey("AI","",int(m.aiAgents.size()))]={{"editorlabel","Engineering Director"}};
 m.aiAgents.push_back(d);
}
// The skin stealer: the skinbot fixture (library model 622, its procedural walker in game/AiAgents.cpp) at x,y with its beat
// (skinbot.route, "x,y;x,y") and the state that turns it on you (skinbot.hunt). z is over the map's base floor.
void engSkinbot(Map& m,float x,float y,float z,float yaw,const char* hunt,const char* route){
 const int index=int(m.fixtures.size());
 m.fixtures.push_back({622,{x,y},z,2.363f,3.099f,2.4f,yaw,false});
 m.recordFields[recordFieldKey("FIXTURE","",index)]={{"editorlabel","Skin stealer"},{"skinbot.route",route},{"skinbot.hunt",hunt}};
}
}
#include "CampaignEngineeringDress.inc"

// ---------------------------------------------------------------- upper floor (z -8)
std::shared_ptr<const Map> engControlRoom(){
 using namespace eng;auto p=shell(182,Ground,{{'S',17,19,Ground,true,stateId("eng_upper_sealed")},{'N',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;
 // The stair door follows eng_upper_sealed = 0: open on the way in, shut and locked once the floor above is sealed.
 {auto& d=m.doors.back();d.follow=true;d.requireValue=0;d.open=1;d.opening=true;d.leaf=2;d.label="DOOR";d.locked="SEALED BY INTERNAL INVESTIGATIONS";}
 const float R=roof(m);
 // The control room is a deck at -8 over the stair hall; the stair climbs north from the door.
 deck(m,Up,0,0,24,12);deck(m,Up,0,12,17,15);deck(m,Up,19,12,24,15);
 stair(m,17,19,22.4f,Ground,Up,true,false);
 railing(m,16.9f,12.1f,17,15,Up);railing(m,19,12.1f,19.1f,15,Up);
 block(m,0,15,16.9f,15.2f,Ground,Up-.22f);block(m,19.1f,15,24,15.2f,Ground,Up-.22f);   // the stair hall's walls under the deck edge
 // Consoles along the north wall, the window bench to the west (over the catwalks), the printer by the stair head.
 note(m,{8,2.4f},7,Readable::Screen,"ALARM PANEL / PUMP 2","ALARM MUTED. THE KEY IS TAPED DOWN.","PUMP 2 HIGH LEVEL: 41 HOURS UNACKNOWLEDGED.",0);
 note(m,{20.7f,9.9f},7,Readable::Letter,"INTERNAL INVESTIGATIONS / PRINTER TRAY","ENGINEERING: SEALED EFFECTIVE IMMEDIATELY. LOG AS EQUIPMENT FAULT.","UNACCOUNTED PERSONNEL: SEE ATTACHED.",0);
 // The lock-in: at the top of the stair the door below swings shut and the order comes over the radio.
 event(m,"eng_upper_lockin",ScriptEvent::Scope::Box,0,0,24,15,Up-.6f,R,{},
  {act(ScriptAction::Type::Seal,"eng_upper_sealed",1),act(ScriptAction::Type::Shake,nullptr,0,nullptr,.25f),
   act(ScriptAction::Type::ShowMessage,nullptr,0,"RADIO: ENGINEERING IS SEALED. DO NOT OPEN THE DOORS.")});
 m.lights.push_back(lamp({18,23.f},Ground+2.6f,.9f,6,3600,0,WorldLightMount::Wall,kPi*.5f));   // over the stair door, under the deck
 dressControlRoom(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engForemanOffice(){
 using namespace eng;auto p=shell(183,Up,{{'S',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // The office is a glazed box in the north-east corner; the rest is the shift room.
 drGlaze(m,14,1,14.2f,4,Up,R);doorwayY(m,4,6,14,14.2f,Up,R);drGlaze(m,14,6,14.2f,9,Up,R);block(m,14,9,24,9.2f,Up,R);
 note(m,{19,3.4f},0,Readable::Note,"DESK / HANDOVER","PUMP 2 ALARM MUTED PER PS. AUDIT IS THURSDAY. WRITTEN UP AS SCHEDULED MAINTENANCE.","DO NOT TOUCH THE KEY. -HB");
 note(m,{22.3f,2.5f},0,Readable::Letter,"DRAWER / INSPECTIONS","PUMP AND BREAKER INSPECTIONS, SIX WEEKS, ONE PEN, ONE AFTERNOON.","SIGNED H. BRANDT, SHIFT LEAD.",kPi*.5f);
 note(m,{16.5f,7.8f},0,Readable::Note,"KEY HOOK / SUBSTATION","E: TAKE THE FOREMAN'S KEYCARD.","SUBSTATION. AUTHORISED PERSONNEL ONLY.",0,stateId("eng_keycard"));
 dressForemanOffice(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engCatwalkRing(){
 using namespace eng;auto p=shell(184,Up,{{'E',10,14,Up,false,0},{'N',10,14,Up,false,0},{'S',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // A ring of walkway round a machinery well: four corner blocks leave the cross of passages and the loop round them.
 block(m,4,4,9,9,Up,R);block(m,15,4,20,9,Up,R);block(m,4,15,9,20,Up,R);block(m,15,15,20,20,Up,R);
 block(m,10.5f,10.5f,13.5f,13.5f,Up,Up+.25f,DarkSteel);                    // the hoist pit's kerb in the middle
 floorLine(m,11.f,16.5f,11.2f,23.5f,Up,16);floorLine(m,11.6f,17.f,11.8f,23.f,Up,16);   // drag scuffs toward the hall stair
 dressCatwalkRing(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engHoistHouse(){
 using namespace eng;auto p=shell(185,Up,{{'S',10,14,Up,false,0},{'E',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 block(m,8.75f,6.75f,9.25f,7.25f,Up+.9f,Up+1.2f,DarkSteel);                // one boot on the hook
 note(m,{9,8.2f},0,Readable::Note,"HOIST / TAG","HOIST OUT OF SERVICE. DO NOT RIDE THE HOOK.","",0);
 dressHoistHouse(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engVentFanHouse(){
 using namespace eng;auto p=shell(186,Up,{{'S',10,14,Up,false,0},{'E',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // The crawl duct starts here, behind the fans, and runs south under the floor of the gallery (to 188).
 ductSeam(m,'S',16,Up);ductY(m,16.5f,12,24,Up);
 note(m,{14.6f,12.2f},0,Readable::Note,"VENT / ACCESS","FANS OFF FOR SERVICE. CRAWL DUCT TO THE CABLE GALLERY.","",0);
 AmbientEmitter fans;fans.sound=Sound::AmbFan;fans.position={12,3};fans.z=Up+1.5f;fans.gain=.7f;fans.radius=14;m.ambients.push_back(fans);
 dressVentFanHouse(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engPowerSubstation(){
 using namespace eng;
 auto p=shell(187,Ground,{{'S',10,14,Ground,true,stateId("eng_substation_on")},{'E',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // The way down to the lamp room opens once the three breakers are on.
 {auto& d=m.doors.back();d.leaf=2;d.label="SHUTTER";d.locked="LOCKED. THROW ALL THREE BREAKERS.";}
 deck(m,Up,0,0,24,12);deck(m,Up,0,12,10,15);deck(m,Up,14,12,24,15);
 stair(m,10,14,22.4f,Ground,Up,true,false);   // a metre of landing before the shutter
 railing(m,9.9f,12.1f,10,15,Up);railing(m,14,12.1f,14.1f,15,Up);
 // The breaker room is behind the foreman's keycard: a wall along y at x 20 with its door.
 block(m,19.9f,0,20.1f,10,Up,R);block(m,19.9f,12,20.1f,15,Up,R);
 slider(m,10,12,20,7,true,2,"eng_keycard",1,false,"DOOR","LOCKED. FOREMAN'S KEYCARD.");
 // The breakers, west wall. Breaker 3 needs its part (the crusher, 199).
 note(m,{2.f,3},7,Readable::Screen,"BREAKER 1","E: THROW BREAKER 1.","FEEDS: PUMPS, LIGHTING.",kPi*.5f,stateId("eng_substation_1"));
 note(m,{2.f,6},7,Readable::Screen,"BREAKER 2","E: THROW BREAKER 2.","FEEDS: HALL, DOORS.",kPi*.5f,stateId("eng_substation_2"));
 note(m,{2.f,9},7,Readable::Screen,"BREAKER 3","E: FIT THE PART AND THROW BREAKER 3.","FEEDS: GENERATOR FIELD.",kPi*.5f,stateId("eng_substation_3"),stateId("eng_breaker_part"));
 note(m,{2.2f,10.4f},7,Readable::Sticky,"LOCK-OUT TAG","DO NOT ENERGISE. BREAKER 3 PULLED FOR REPAIR. PART IN SCRAP.","R.T. 14:20",kPi*.5f);
 wallSign(m,19.8f,6,Up+1.7f,"LOCK OUT BEFORE SERVICE","",2.2f,0);
 event(m,"eng_substation_rule",ScriptEvent::Scope::Map,0,0,24,24,-100,100,
  {{"eng_substation_1",1},{"eng_substation_2",1},{"eng_substation_3",1}},
  {act(ScriptAction::Type::SetState,"eng_substation_on",1),act(ScriptAction::Type::ShowMessage,nullptr,0,"ALL THREE BREAKERS ARE ON. THE GENERATOR WILL TAKE A START.")});
 dressPowerSubstation(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engCableGallery(){
 using namespace eng;auto p=shell(188,Up,{{'E',10,14,Up,false,0},{'W',10,14,Up,false,0},{'N',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // One long gallery east to west (y 9-15) with the fan-house stair in from the north; cable trays both walls.
 block(m,0,8,10,8.2f,Up,R);block(m,14,8,15.9f,8.2f,Up,R);block(m,17.1f,8,24,8.2f,Up,R);block(m,15.9f,8,17.1f,8.2f,Up+.85f,R);
 block(m,0,15.8f,24,16,Up,R);
 ductSeam(m,'N',16,Up);ductY(m,16.5f,0,9.2f,Up);
 note(m,{5.2f,15.3f},0,Readable::Note,"INTERCOM LINE","CUT. CLEAN, WITH SIDE CUTTERS.","SOMEONE WANTED IT TO STOP TALKING.",0);
 dressCableGallery(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}

// ---------------------------------------------------------------- ground floor (z -15)
std::shared_ptr<const Map> engBigArea(){
 using namespace eng;
 auto p=shell(189,Ground,{{'E',10,14,Ground,false,0},{'S',10,14,Ground,false,0},{'W',10,14,Ground,false,0},{'N',10,14,Ground,true,stateId("eng_power_restored")}});auto& m=*p;const float R=roof(m);
 {auto& d=m.doors.back();d.label="BLAST DOOR";d.locked="SEALED. NO POWER TO THE DOOR.";}
 // The Chapter 3 door: tape and a weld bead across it, on the Investigator's order.
 for(float z:{.9f,1.7f}){block(m,10,1,14,1.06f,Ground+z,Ground+z+.1f,Hazard);m.structures.back().solid=false;}   // tape, not a bar
 note(m,{15.2f,1.3f},0,Readable::Letter,"SEAL NOTICE","CLOSED ON THE ORDER OF INTERNAL INVESTIGATIONS.","DO NOT BREAK THE SEAL. DO NOT RESTORE POWER.",0);
 // The generator, west side, and its start panel.
 note(m,{9.6f,18.7f},0,Readable::Screen,"GENERATOR / START","E: CRANK AND START THE GENERATOR.","NEEDS: BREAKERS 1, 2 AND 3 ON.",kPi*.5f,stateId("eng_generator"),stateId("eng_substation_on"));
 event(m,"eng_generator_rule",ScriptEvent::Scope::Map,0,0,24,24,-100,100,{{"eng_generator",1}},
  {act(ScriptAction::Type::SetState,"eng_power_restored",1),act(ScriptAction::Type::Shake,nullptr,0,nullptr,.3f),
   act(ScriptAction::Type::ShowMessage,nullptr,0,"THE GENERATOR CATCHES. POWER IS BACK ON THE DOORS.")});
 // The escape duct comes in from the test bay (195) and opens by the east wall, under the gantry.
 ductSeam(m,'S',17,Ground);ductY(m,17.5f,18,24,Ground);
 dressBigArea(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engLampRoom(){
 using namespace eng;auto p=shell(190,Ground,{{'E',10,14,Ground,false,0},{'W',10,14,Ground,false,0},{'S',10,14,Ground,false,0},{'N',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 // Racks of work lamps: the brightest room on the floor, and the one it will not come into while the lamps swing.
 note(m,{13.75f,4.5f},0,Readable::Screen,"SPEAKER / LOOP","HEY, YOU THERE? ... I'M ON THE CATWALK. HEY.","THE SAME VOICE. THE SAME PAUSE. AGAIN.",-kPi*.5f);
 dressLampRoom(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engLockerRoom(){
 using namespace eng;auto p=shell(191,Low,{{'N',10,14,Ground,false,0},{'E',10,14,Ground,false,0},{'W',10,14,Ground,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 // The lockers on a floor at -15; a stair down to the basement (196) from the middle.
 deck(m,Ground,0,0,24,12);deck(m,Ground,0,12,10,15);deck(m,Ground,14,12,24,15);
 stair(m,10,14,21.f,Low,Ground,true,false);
 railing(m,9.9f,12.1f,10,15,Ground);railing(m,14,12.1f,14.1f,15,Ground);
 block(m,0,15,9.9f,15.2f,Low,Ground-.22f);block(m,14.1f,15,24,15.2f,Low,Ground-.22f);
 note(m,{21.1f,8.6f},6,Readable::Note,"LOCKER 14","NO NAME ON THE DOOR. LUNCHBOX OPEN ON THE BENCH.","",0);
 dressLockerRoom(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engRoboticsHall(){
 using namespace eng;
 auto p=shell(192,Ground,{{'E',14,15,Ground,false,0},{'W',10,14,Ground,false,0},{'S',10,14,Ground,false,0},{'N',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // Two storeys: the cage floor at -15, a catwalk ring at -8 (north, west and east sides) down by a stair on the north side.
 deck(m,Up,0,0,24,3);deck(m,Up,0,3,3,22);deck(m,Up,21,3,24,22);
 stair(m,18,20,13.4f,Ground,Up,true,false);
 railing(m,3,3,17.9f,3.1f,Up);railing(m,20.1f,3,21,3.1f,Up);railing(m,2.9f,3.1f,3,22,Up);railing(m,21,3.1f,21.1f,22,Up);
 railing(m,1,21.95f,3,22.05f,Up);railing(m,21,21.95f,23,22.05f,Up);   // the catwalks' south ends
 // The shutter back to Feed Isolation (181) waits on power.
 slider(m,14,15,23.6f,0,true,2,"eng_power_restored",1,true,"SHUTTER","NO POWER.");
 // Three rows of cages, four to a row, chain-link on three sides and a grille door south. Each row's doors follow
 // eng_cage_N = 1, the states the Engineering Director (map 180) sets row by row after the lockdown; D4's cage stands open.
 const char* rows[3]={"eng_cage_1","eng_cage_2","eng_cage_3"};
 for(int r=0;r<3;++r){const float y=6.f+r*5.f;
  for(int c=0;c<4;++c){const float x=5.f+c*3.5f;
   // Chain-link panels (the pack's mesh fence) on steel corner posts; an invisible proxy in each panel stops a body.
   drFix(m,model::mine_mesh_fence,x+1.2f,y+.03f,Ground,2.4f,.06f,2.6f,drS,false);wall(m,x,y,x+2.4f,y+.06f,Ground,Ground+2.6f,CollisionProxyMaterial);
   for(float sx:{x+.03f,x+2.37f}){drFix(m,model::mine_mesh_fence,sx,y+1,Ground,2.f,.06f,2.6f,drE,false);wall(m,sx-.03f,y,sx+.03f,y+2,Ground,Ground+2.6f,CollisionProxyMaterial);}
   for(float px:{x,x+2.34f})for(float py:{y,y+1.94f})wall(m,px,py,px+.06f,py+.06f,Ground,Ground+2.7f,12);
   const bool d4=r==0&&c==3;
   auto& d=slider(m,x+.2f,x+2.2f,y+2.f,0,false,1,d4?nullptr:rows[r],1,!d4,"CAGE","");if(d4)d.open=1;}}
 note(m,{7.37f,8.006f},1.45f,Readable::Sticky,"CAGE TAG / UNIT D1","REPAIR, THEN RETURN TO LINE.","DO NOT POWER WITH THE DOOR OPEN.",0);m.terminals.back().taped=true;
 note(m,{10.87f,8.006f},1.45f,Readable::Sticky,"CAGE TAG / UNIT D2","REPAIR, THEN RETURN TO LINE.","DO NOT POWER WITH THE DOOR OPEN.",0);m.terminals.back().taped=true;
 note(m,{17.87f,8.006f},1.45f,Readable::Sticky,"CAGE TAG / UNIT D4 / SUPERVISOR","OUT OF SERVICE. DO NOT ISSUE ORDERS.","UNIT DOES NOT STOP WHEN ASKED.",0);m.terminals.back().taped=true;
 // The mining robots stand dead in their cages (two to a row; the empty cages' units got out before you came). Walking in
 // starts the line: the lamps stutter, the lockdown horn, and row by row the cage doors roll up and the units come for you.
 for(int r=0;r<3;++r)for(int c:{0,2}){CreatureSpawn bot{CreatureKind::Miner,{5.f+c*3.5f+1.2f,6.f+r*5.f+1.f},Ground+.1f};   // on the cage's plinth
  
  bot.wakeState=stateId(rows[r]);bot.health=65;m.creatureSpawns.push_back(bot);
  // The feed torn out of its back: it drags the cable after it.
  kit::creatureChain(m,int(m.creatureSpawns.size())-1,{0,-.16f,1.5f},1.5f,.022f,7);}
 engDirector(m,Ground-1,R);
 {ScriptAction horn;horn.type=ScriptAction::Type::Noise;horn.sound=Sound::PaSystemLockdown;horn.amount=.8f;horn.value=20;
  ScriptAction stutter;stutter.type=ScriptAction::Type::Lights;stutter.id=stateId("engineering");stutter.value=1;stutter.amount=6;
  event(m,"eng_cages_rule",ScriptEvent::Scope::Box,3,4,21,22,Ground-.5f,Ground+2.5f,{},
   {stutter,horn,act(ScriptAction::Type::Later,"eng_cage_1",1,nullptr,4),act(ScriptAction::Type::Later,"eng_cage_2",1,nullptr,18),
    act(ScriptAction::Type::Later,"eng_cage_3",1,nullptr,34)});}
 // The skin stealer works the hall once the last row is out: it was here first, under the east catwalk.
 engSkinbot(m,21.8f,8.5f,0,-kPi*.5f,"eng_cage_3","21.8,8.5;21.5,17;19.4,19.5;4,19.4;3.5,9");
 // Workbenches along the south: cover, and the loops round the cage rows.
 dressRoboticsHall(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engCompressorRoom(){
 using namespace eng;auto p=shell(193,Low,{{'W',10,14,Ground,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 deck(m,Ground,0,0,24,14);deck(m,Ground,0,14,10,16);deck(m,Ground,14,14,24,16);
 stair(m,10,14,23.f,Low,Ground,true,false);
 railing(m,9.9f,14.1f,10,16,Ground);railing(m,14,14.1f,14.1f,16,Ground);
 block(m,0,16,9.9f,16.2f,Low,Ground-.22f);block(m,14.1f,16,24,16.2f,Low,Ground-.22f);
 wallSign(m,23.8f,9,Ground+1.7f,"HEARING PROTECTION REQUIRED","",2.6f,kPi*.5f);
 AmbientEmitter hum;hum.sound=Sound::Machine;hum.position={12,4};hum.z=Ground+1.5f;hum.gain=.9f;hum.radius=16;m.ambients.push_back(hum);
 dressCompressorRoom(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engPartsStore(){
 using namespace eng;auto p=shell(194,Ground,{{'E',10,14,Ground,false,0},{'N',10,14,Ground,false,0},{'W',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 note(m,{12,15.3f},0,Readable::Letter,"STOCK SHEET","GLOVES L: 12. BOOTS 9: 4. OVERALLS: 31 (WAS 38).","ACTUATORS 40MM: 0. REORDER.",0);
 // The escape duct's mouth, low in the west wall's corner, and its run west to the test bay (195).
 ductSeam(m,'W',16,Ground);ductX(m,0,6,16.5f,Ground);
 dressPartsStore(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engTestBay(){
 using namespace eng;auto p=shell(195,Ground,{{'E',10,14,Ground,false,0},{'N',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 note(m,{6.9f,5.7f},0,Readable::Note,"TEST LOG","IMITATION TRIAL 9. SUBJECT DID NOT NOTICE FOR FOUR MINUTES.","",0);
 // The escape duct crosses the bay: in from the parts store (east), round a corner, north to the big area (189).
 ductSeam(m,'E',16,Ground);ductX(m,18,24,16.5f,Ground);ductCorner(m,17.5f,16.5f,Ground,"WS");
 ductY(m,17.5f,0,16,Ground);ductSeam(m,'N',17,Ground);
 dressTestBay(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}

// ---------------------------------------------------------------- basement (z -21)
std::shared_ptr<const Map> engPumpRoom(){
 using namespace eng;auto p=shell(196,Low,{{'N',10,14,Low,false,0},{'W',10,14,Low,false,0},{'E',10,14,Low,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 wetBox(m,0,0,24,24,1.f,true);
 AmbientEmitter alarm;alarm.sound=Sound::AlarmDistant;alarm.position={19,4};alarm.z=Low+2;alarm.gain=.5f;alarm.radius=14;m.ambients.push_back(alarm);
 dressPumpRoom(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engMeatHall(){
 using namespace eng;auto p=shell(197,Low,{{'E',10,14,Low,false,0},{'W',10,14,Low,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 block(m,3,3.9f,21,4.1f,R-.2f,R,DarkSteel);block(m,3,7.9f,21,8.1f,R-.2f,R,DarkSteel);
 // Its lair. It hunts here from the moment you come down: you are in its house.
 engDirector(m,Low-1,R);
 engSkinbot(m,14.f,20.f,0,kPi,"eng_upper_sealed","14,20;20.5,13;3.5,13;6,6.5;18,6.5");
 dressMeatHall(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engColdStore(){
 using namespace eng;auto p=shell(198,Low,{{'E',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 block(m,8,0,8.2f,10,Low,R);block(m,8,14,8.2f,24,Low,R);                   // the cold room's wall with its open doorway
 note(m,{4,6.f},0,Readable::Screen,"VOICE LOG","I STAYED BECAUSE SOMEONE HAD TO TURN THE PUMP BACK ON.","IT ANSWERS WHEN YOU TALK TO IT. DON'T.",0);
 dressColdStore(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engScrapCrusher(){
 using namespace eng;auto p=shell(199,Low,{{'N',10,14,Low,false,0},{'E',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 block(m,4,13,12,18,Low-.01f,Low+.02f,Steel);wetBox(m,4,13,12,18,1.f,true); // the sump
 note(m,{12.4f,9},0,Readable::Screen,"CRUSHER / JAM","E: PULL THE BREAKER PART OUT OF THE JAWS.","BREAKER 3, SUBSTATION. SOMEBODY THREW IT IN.",kPi*.5f,stateId("eng_breaker_part"));
 note(m,{19.5f,5.4f},0,Readable::Screen,"MAINTENANCE LOG / D4","UNIT ASKED TO STOP. REQUEST DENIED.","UNIT ASKED TO STOP. REQUEST DENIED.",0);
 dressScrapCrusher(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engServiceTunnel(int chunk){
 using namespace eng;const bool a=chunk==200;
 auto p=a?shell(200,Low,{{'W',10,14,Low,false,0},{'N',10,14,Low,false,0}}):shell(201,Low,{{'N',10,14,Low,false,0},{'W',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 // An L of tunnel joining its two openings (north and west), the rest solid rock.
 block(m,0,0,10,10,Low,R);block(m,14,0,24,24,Low,R);block(m,0,14,14,24,Low,R);
 for(float y:{3.f,7.f})floorLine(m,11.6f,y,12.4f,y+.6f,Low,Hazard);       // painted arrows toward the stair
 note(m,{3,12},0,Readable::Sticky,"PAINTED ARROW","STAIRS ->","",0);
 dressServiceTunnel(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engChapter3Passage(){
 using namespace eng;auto p=shell(202,Ground,{{'S',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 block(m,0,0,10,24,Ground,R);block(m,14,0,24,24,Ground,R);block(m,10,0,14,2,Ground,R);   // one passage north, ending at the mine (Chapter 3)
 dressChapter3Passage(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engVentTrunk(){
 using namespace eng;auto p=shell(203,Ground,{{'E',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 // The trunk the floor's ducts feed: big square ducts overhead, low enough to duck under.
 block(m,2,4,22,6,Ground+1.7f,Ground+2.9f,Steel);block(m,2,20,22,22,Ground+1.7f,Ground+2.9f,Steel);block(m,4,6,6,20,Ground+1.7f,Ground+2.9f,Steel);
 wallSign(m,23.8f,8,Ground+1.7f,"WATCH YOUR HEAD","",2.f,kPi*.5f);
 dressVentTrunk(m);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
void buildEngineeringFloors(CampaignMapTable& maps){
 maps[182]=engControlRoom();maps[183]=engForemanOffice();maps[184]=engCatwalkRing();maps[185]=engHoistHouse();
 maps[186]=engVentFanHouse();maps[187]=engPowerSubstation();maps[188]=engCableGallery();
 maps[189]=engBigArea();maps[190]=engLampRoom();maps[191]=engLockerRoom();maps[192]=engRoboticsHall();
 maps[193]=engCompressorRoom();maps[194]=engPartsStore();maps[195]=engTestBay();
 maps[196]=engPumpRoom();maps[197]=engMeatHall();maps[198]=engColdStore();maps[199]=engScrapCrusher();
 maps[200]=engServiceTunnel(200);maps[201]=engServiceTunnel(201);maps[202]=engChapter3Passage();maps[203]=engVentTrunk();
}
