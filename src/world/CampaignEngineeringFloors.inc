// Chapter 2 Engineering, chunks 182-203: the walkable greybox of the three floors (docs/Design/chapter2-engineering-plan-v3.md,
// lore: docs/Design/chapter2-engineering-lore-v2.md). Plain blocks stand in for machines; the art comes later. Everything here is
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
// Where a duct passes a seam it has its own one-tile opening (openEdge), filled above the duct so only the duct goes through.
void ductSeam(Map& m,char side,float a,float z){
 openEdge(m,{side,a,a+1,z,false,0});
 const float hi=roof(m);
 if(side=='N')block(m,a,0,a+1,1,z+VH,hi,Concrete);
 if(side=='S')block(m,a,23,a+1,24,z+VH,hi,Concrete);
 if(side=='W')block(m,0,a,1,a+1,z+VH,hi,Concrete);
 if(side=='E')block(m,23,a,24,a+1,z+VH,hi,Concrete);
}
// A stair from `lo` to `hi`, 0.19 m a step on 0.28 m treads, running along y (alongY) or x; `ascending` climbs toward +y/+x.
// It starts at `from` and runs as far as it needs.
void stair(Map& m,float a,float b,float from,float lo,float hi,bool alongY,bool ascending){
 const int steps=int(std::ceil((hi-lo)/.19f));const float run=steps*.28f;
 const float s1=ascending?from:from-run,s2=ascending?from+run:from;
 if(alongY)m.stairs.push_back({a,s1,b,s2,lo,hi,steps,true,ascending});
 else m.stairs.push_back({s1,a,s2,b,lo,hi,steps,false,ascending});
}
}

// ---------------------------------------------------------------- upper floor (z -8)
std::shared_ptr<const Map> engControlRoom(){
 using namespace eng;auto p=shell(182,Ground,{{'S',17,19,Ground,true,stateId("eng_upper_sealed")},{'N',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;
 // The stair door follows eng_upper_sealed = 0: open on the way in, shut and locked once the floor above is sealed.
 {auto& d=m.doors.back();d.follow=true;d.requireValue=0;d.open=1;d.opening=true;d.leaf=2;d.label="DOOR";d.locked="SEALED BY INTERNAL INVESTIGATIONS";}
 const float R=roof(m);
 // The control room is a deck at -8 over the stair hall; the stair climbs north from the door.
 deck(m,Up,0,0,24,12);deck(m,Up,0,12,17,15);deck(m,Up,19,12,24,15);
 stair(m,17,19,22.4f,Ground,Up,true,false);
 guardRail(m,16.9f,11.9f,17,15,Up);guardRail(m,19,11.9f,19.1f,15,Up);
 block(m,0,15,16.9f,15.2f,Ground,Up-.22f,Concrete);block(m,19.1f,15,24,15.2f,Ground,Up-.22f,Concrete);   // the stair hall's walls under the deck edge
 // Consoles along the north wall, the window bench to the west (over the catwalks), the printer by the stair head.
 block(m,3,1,15,2.2f,Up,Up+.95f,DarkSteel);block(m,1,4,2.2f,9,Up,Up+.95f,DarkSteel);block(m,20,8.6f,21.4f,9.6f,Up,Up+1.f,Panel);
 note(m,{8,2.4f},7,Readable::Screen,"ALARM PANEL / PUMP 2","ALARM MUTED. THE KEY IS TAPED DOWN.","PUMP 2 HIGH LEVEL: 41 HOURS UNACKNOWLEDGED.");
 note(m,{20.7f,9.9f},7,Readable::Letter,"INTERNAL INVESTIGATIONS / PRINTER TRAY","ENGINEERING: SEALED EFFECTIVE IMMEDIATELY. LOG AS EQUIPMENT FAULT.","UNACCOUNTED PERSONNEL: SEE ATTACHED.",0);
 // The lock-in: at the top of the stair the door below swings shut and the order comes over the radio.
 event(m,"eng_upper_lockin",ScriptEvent::Scope::Box,0,0,24,15,Up-.6f,R,{},
  {act(ScriptAction::Type::Seal,"eng_upper_sealed",1),act(ScriptAction::Type::Shake,nullptr,0,nullptr,.25f),
   act(ScriptAction::Type::ShowMessage,nullptr,0,"RADIO: ENGINEERING IS SEALED. DO NOT OPEN THE DOORS.")});
 lamps(m,R-.4f,{{6,6},{14,6},{6,18},{18,19}});
 m.lights.push_back(lamp({18,23.f},Ground+2.6f,.9f,6,3600,0,WorldLightMount::Wall,kPi*.5f));   // over the stair door, under the deck
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engForemanOffice(){
 using namespace eng;auto p=shell(183,Up,{{'S',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // The office is a glazed box in the north-east corner; the rest is the shift room.
 block(m,14,0,14.2f,4,Up,R);block(m,14,6,14.2f,9,Up,R);block(m,14,9,24,9.2f,Up,R);
 block(m,17,2,21,3.1f,Up,Up+.78f,Panel);                                   // the foreman's desk
 block(m,22.6f,1,23.6f,4,Up,Up+1.3f,DarkSteel);                            // the drawer cabinet
 note(m,{19,3.4f},0,Readable::Note,"DESK / HANDOVER","PUMP 2 ALARM MUTED PER PS. AUDIT IS THURSDAY. WRITTEN UP AS SCHEDULED MAINTENANCE.","DO NOT TOUCH THE KEY. -HB");
 note(m,{22.3f,2.5f},0,Readable::Letter,"DRAWER / INSPECTIONS","PUMP AND BREAKER INSPECTIONS, SIX WEEKS, ONE PEN, ONE AFTERNOON.","SIGNED H. BRANDT, SHIFT LEAD.",kPi*.5f);
 note(m,{16.5f,7.8f},0,Readable::Note,"KEY HOOK / SUBSTATION","E: TAKE THE FOREMAN'S KEYCARD.","SUBSTATION. AUTHORISED PERSONNEL ONLY.",0,stateId("eng_keycard"));
 block(m,3,15,9,17,Up,Up+.75f,Panel);block(m,3,19,9,21,Up,Up+.75f,Panel);   // shift-room tables
 lamps(m,R-.4f,{{19,5},{6,10},{6,19},{18,17}});
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engCatwalkRing(){
 using namespace eng;auto p=shell(184,Up,{{'E',10,14,Up,false,0},{'N',10,14,Up,false,0},{'S',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // A ring of walkway round a machinery well: four corner blocks leave the cross of passages and the loop round them.
 block(m,4,4,9,9,Up,R,Concrete);block(m,15,4,20,9,Up,R,Concrete);block(m,4,15,9,20,Up,R,Concrete);block(m,15,15,20,20,Up,R,Concrete);
 block(m,10.5f,10.5f,13.5f,13.5f,Up,Up+1.1f,DarkSteel);                    // the hoist pit's kerb in the middle
 floorLine(m,11.f,16.5f,11.2f,23.5f,Up,Hazard);floorLine(m,11.6f,17.f,11.8f,23.f,Up,Hazard);   // drag scuffs toward the hall stair
 lamps(m,R-.4f,{{12,2},{2,12},{22,12},{12,22}},.9f,8);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engHoistHouse(){
 using namespace eng;auto p=shell(185,Up,{{'S',10,14,Up,false,0},{'E',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 block(m,6,6,12,8,R-1.2f,R-.8f,DarkSteel);                                 // the hoist beam
 block(m,8.8f,6.8f,9.2f,7.2f,Up+1.2f,R-1.2f,Steel);                        // the chain
 block(m,8.75f,6.75f,9.25f,7.25f,Up+.9f,Up+1.2f,DarkSteel);                // one boot on the hook
 block(m,3,15,10,21,Up,Up+2.2f,Steel);block(m,15,3,21,7,Up,Up+1.6f,Steel); // winch housings
 note(m,{9,8.2f},0,Readable::Note,"HOIST / TAG","HOIST OUT OF SERVICE. DO NOT RIDE THE HOOK.","",0);
 lamps(m,R-.4f,{{9,10},{18,12},{9,19}},.8f,8,3600);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engVentFanHouse(){
 using namespace eng;auto p=shell(186,Up,{{'S',10,14,Up,false,0},{'E',10,14,Up,false,0},{'W',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 for(float x:{4.f,9.f,15.f,20.f})block(m,x-1.6f,1,x+1.6f,4.2f,Up,Up+3.2f,DarkSteel);   // the fan housings along the north wall
 // The crawl duct starts here, behind the fans, and runs south under the floor of the gallery (to 188).
 ductSeam(m,'S',16,Up);ductY(m,16.5f,12,24,Up);
 note(m,{14.6f,12.2f},0,Readable::Note,"VENT / ACCESS","FANS OFF FOR SERVICE. CRAWL DUCT TO THE CABLE GALLERY.","",0);
 AmbientEmitter fans;fans.sound=Sound::AmbFan;fans.position={12,3};fans.z=Up+1.5f;fans.gain=.7f;fans.radius=14;m.ambients.push_back(fans);
 lamps(m,R-.4f,{{6,8},{18,8},{8,18}},.8f,8,3800);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engPowerSubstation(){
 using namespace eng;
 auto p=shell(187,Ground,{{'S',10,14,Ground,true,stateId("eng_substation_on")},{'E',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // The way down to the lamp room opens once the three breakers are on.
 {auto& d=m.doors.back();d.leaf=2;d.label="SHUTTER";d.locked="LOCKED. THROW ALL THREE BREAKERS.";}
 deck(m,Up,0,0,24,13);deck(m,Up,0,13,10,15);deck(m,Up,14,13,24,15);
 stair(m,10,14,23.4f,Ground,Up,true,false);
 guardRail(m,9.9f,13,10,15,Up);guardRail(m,14,13,14.1f,15,Up);
 // The breaker room is behind the foreman's keycard: a wall along y at x 20 with its door.
 block(m,19.9f,0,20.1f,10,Up,R);block(m,19.9f,12,20.1f,15,Up,R);
 slider(m,10,12,20,7,true,2,"eng_keycard",1,false,"DOOR","LOCKED. FOREMAN'S KEYCARD.");
 // The breakers, west wall. Breaker 3 needs its part (the crusher, 199).
 for(float y:{3.f,6.f,9.f})block(m,1,y-.9f,1.7f,y+.9f,Up,Up+2.1f,DarkSteel);
 note(m,{2.f,3},7,Readable::Screen,"BREAKER 1","E: THROW BREAKER 1.","FEEDS: PUMPS, LIGHTING.",kPi*.5f,stateId("eng_substation_1"));
 note(m,{2.f,6},7,Readable::Screen,"BREAKER 2","E: THROW BREAKER 2.","FEEDS: HALL, DOORS.",kPi*.5f,stateId("eng_substation_2"));
 note(m,{2.f,9},7,Readable::Screen,"BREAKER 3","E: FIT THE PART AND THROW BREAKER 3.","FEEDS: GENERATOR FIELD.",kPi*.5f,stateId("eng_substation_3"),stateId("eng_breaker_part"));
 note(m,{2.2f,10.4f},7,Readable::Sticky,"LOCK-OUT TAG","DO NOT ENERGISE. BREAKER 3 PULLED FOR REPAIR. PART IN SCRAP.","R.T. 14:20",kPi*.5f);
 wallSign(m,19.8f,6,Up+1.7f,"LOCK OUT BEFORE SERVICE","",2.2f,0);
 event(m,"eng_substation_rule",ScriptEvent::Scope::Map,0,0,24,24,-100,100,
  {{"eng_substation_1",1},{"eng_substation_2",1},{"eng_substation_3",1}},
  {act(ScriptAction::Type::SetState,"eng_substation_on",1),act(ScriptAction::Type::ShowMessage,nullptr,0,"ALL THREE BREAKERS ARE ON. THE GENERATOR WILL TAKE A START.")});
 lamps(m,R-.4f,{{6,6},{22,6},{12,19}},.9f,8,4800);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engCableGallery(){
 using namespace eng;auto p=shell(188,Up,{{'E',10,14,Up,false,0},{'W',10,14,Up,false,0},{'N',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // One long gallery east to west (y 9-15) with the fan-house stair in from the north; cable trays both walls.
 block(m,0,8,10,8.2f,Up,R);block(m,14,8,15.9f,8.2f,Up,R);block(m,17.1f,8,24,8.2f,Up,R);block(m,15.9f,8,17.1f,8.2f,Up+.85f,R);
 block(m,0,15.8f,24,16,Up,R);
 for(float x=1;x<23;x+=2.f){block(m,x,8.2f,x+1.6f,8.6f,Up+2.f,Up+2.1f,DarkSteel);block(m,x,15.4f,x+1.6f,15.8f,Up+2.f,Up+2.1f,DarkSteel);}
 ductSeam(m,'N',16,Up);ductY(m,16.5f,0,9.2f,Up);
 block(m,5,15.5f,5.4f,15.8f,Up+1.2f,Up+1.4f,Hazard);                       // the intercom line, cut clean
 note(m,{5.2f,15.3f},0,Readable::Note,"INTERCOM LINE","CUT. CLEAN, WITH SIDE CUTTERS.","SOMEONE WANTED IT TO STOP TALKING.",0);
 lamps(m,R-.4f,{{4,12},{12,12},{20,12}},.7f,7,3600);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}

// ---------------------------------------------------------------- ground floor (z -15)
std::shared_ptr<const Map> engBigArea(){
 using namespace eng;
 auto p=shell(189,Ground,{{'E',10,14,Ground,false,0},{'S',10,14,Ground,false,0},{'W',10,14,Ground,false,0},{'N',10,14,Ground,true,stateId("eng_power_restored")}});auto& m=*p;const float R=roof(m);
 {auto& d=m.doors.back();d.label="BLAST DOOR";d.locked="SEALED. NO POWER TO THE DOOR.";}
 // The Chapter 3 door: tape and a weld bead across it, on the Investigator's order.
 block(m,10,1,14,1.06f,Ground+.9f,Ground+1.f,Hazard);block(m,10,1,14,1.06f,Ground+1.7f,Ground+1.8f,Hazard);
 note(m,{15.2f,1.3f},0,Readable::Letter,"SEAL NOTICE","CLOSED ON THE ORDER OF INTERNAL INVESTIGATIONS.","DO NOT BREAK THE SEAL. DO NOT RESTORE POWER.",0);
 // The generator, west side, and its start panel.
 block(m,2,16,8,21,Ground,Ground+2.4f,DarkSteel);block(m,8.4f,18,9.2f,19.4f,Ground,Ground+1.3f,Panel);
 note(m,{9.6f,18.7f},0,Readable::Screen,"GENERATOR / START","E: CRANK AND START THE GENERATOR.","NEEDS: BREAKERS 1, 2 AND 3 ON.",-kPi*.5f,stateId("eng_generator"),stateId("eng_substation_on"));
 event(m,"eng_generator_rule",ScriptEvent::Scope::Map,0,0,24,24,-100,100,{{"eng_generator",1}},
  {act(ScriptAction::Type::SetState,"eng_power_restored",1),act(ScriptAction::Type::Shake,nullptr,0,nullptr,.3f),
   act(ScriptAction::Type::ShowMessage,nullptr,0,"THE GENERATOR CATCHES. POWER IS BACK ON THE DOORS.")});
 // The escape duct comes in from the test bay (195) and opens by the east wall, under the gantry.
 ductSeam(m,'S',17,Ground);ductY(m,17.5f,18,24,Ground);
 block(m,15,5,22,7,Ground+3.4f,Ground+3.6f,Steel);for(float x:{15.2f,21.6f})block(m,x,5,x+.2f,7,Ground,Ground+3.4f,Steel);   // the gantry
 lamps(m,R-.4f,{{6,6},{18,6},{6,18},{18,18}},1.2f,10,4200);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engLampRoom(){
 using namespace eng;auto p=shell(190,Ground,{{'E',10,14,Ground,false,0},{'W',10,14,Ground,false,0},{'S',10,14,Ground,false,0},{'N',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 // Racks of work lamps: the brightest room on the floor, and the one it will not come into while the lamps swing.
 for(float y:{4.f,19.f})for(float x:{3.f,7.f,17.f,21.f}){block(m,x-.9f,y-.6f,x+.9f,y+.6f,Ground,Ground+1.4f,Panel);m.lights.push_back(lamp({x,y},Ground+1.7f,.9f,5,3300));}
 block(m,11.4f,3,12.6f,4.2f,Ground,Ground+1.1f,DarkSteel);                // the speaker cabinet
 note(m,{12,4.5f},0,Readable::Screen,"SPEAKER / LOOP","HEY, YOU THERE? ... I'M ON THE CATWALK. HEY.","THE SAME VOICE. THE SAME PAUSE. AGAIN.",0);
 lamps(m,R-.4f,{{12,12}},1.,10,4000);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engLockerRoom(){
 using namespace eng;auto p=shell(191,Low,{{'N',10,14,Ground,false,0},{'E',10,14,Ground,false,0},{'W',10,14,Ground,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 // The lockers on a floor at -15; a stair down to the basement (196) from the middle.
 deck(m,Ground,0,0,24,12);deck(m,Ground,0,12,10,15);deck(m,Ground,14,12,24,15);
 stair(m,10,14,21.f,Low,Ground,true,false);
 guardRail(m,9.9f,12,10,15,Ground);guardRail(m,14,12,14.1f,15,Ground);
 block(m,0,15,9.9f,15.2f,Low,Ground-.22f,Concrete);block(m,14.1f,15,24,15.2f,Low,Ground-.22f,Concrete);
 for(float y:{2.5f,6.5f})block(m,2,y-.3f,20,y+.3f,Ground,Ground+1.9f,Steel);   // two rows of lockers
 block(m,20.6f,9,21.6f,10.2f,Ground,Ground+.12f,Hazard);                    // where the peeled worker lies
 note(m,{21.1f,8.6f},6,Readable::Note,"LOCKER 14","NO NAME ON THE DOOR. LUNCHBOX OPEN ON THE BENCH.","",0);
 lamps(m,R-.4f,{{6,4},{18,4},{12,19}},.9f,8,4000);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engRoboticsHall(){
 using namespace eng;
 auto p=shell(192,Ground,{{'E',14,15,Ground,false,0},{'W',10,14,Ground,false,0},{'S',10,14,Ground,false,0},{'N',10,14,Up,false,0}});auto& m=*p;const float R=roof(m);
 // Two storeys: the cage floor at -15, a catwalk ring at -8 (north, west and east sides) down by a stair on the north side.
 deck(m,Up,0,0,24,3);deck(m,Up,0,3,3,22);deck(m,Up,21,3,24,22);
 stair(m,18,20,13.4f,Ground,Up,true,false);
 guardRail(m,3,3,17.9f,3.1f,Up);guardRail(m,20.1f,3,21,3.1f,Up);guardRail(m,2.9f,3,3,22,Up);guardRail(m,21,3,21.1f,22,Up);
 // The shutter back to Feed Isolation (181) waits on power.
 slider(m,14,15,23.6f,0,true,2,"eng_power_restored",1,true,"SHUTTER","NO POWER.");
 // Three rows of cages, four to a row, chain-link on three sides and a grille door south. Each row's doors follow
 // eng_cage_N = 1, the states the Engineering Director (map 180) sets row by row after the lockdown; D4's cage stands open.
 const char* rows[3]={"eng_cage_1","eng_cage_2","eng_cage_3"};
 for(int r=0;r<3;++r){const float y=6.f+r*5.f;
  for(int c=0;c<4;++c){const float x=5.f+c*3.5f;
   block(m,x,y,x+2.4f,y+.05f,Ground,Ground+2.6f,Mesh);block(m,x,y,x+.05f,y+2,Ground,Ground+2.6f,Mesh);block(m,x+2.35f,y,x+2.4f,y+2,Ground,Ground+2.6f,Mesh);
   block(m,x,y,x+2.4f,y+2,Ground+2.6f,Ground+2.65f,Mesh);
   const bool d4=r==0&&c==3;
   auto& d=slider(m,x+.2f,x+2.2f,y+2.f,0,false,1,d4?nullptr:rows[r],1,!d4,"CAGE","");if(d4)d.open=1;}}
 note(m,{6.2f,8.2f},0,Readable::Sticky,"CAGE TAG / UNIT D1","REPAIR, THEN RETURN TO LINE.","DO NOT POWER WITH THE DOOR OPEN.",0);
 note(m,{9.7f,8.2f},0,Readable::Sticky,"CAGE TAG / UNIT D2","REPAIR, THEN RETURN TO LINE.","DO NOT POWER WITH THE DOOR OPEN.",0);
 note(m,{16.7f,8.2f},0,Readable::Sticky,"CAGE TAG / UNIT D4 / SUPERVISOR","OUT OF SERVICE. DO NOT ISSUE ORDERS.","UNIT DOES NOT STOP WHEN ASKED.",0);
 // Workbenches along the south: cover, and the loops round the cage rows.
 for(float x:{5.f,12.f})block(m,x,20.5f,x+4.5f,21.5f,Ground,Ground+.95f,Panel);
 lamps(m,R-.4f,{{6,6},{18,6},{6,18},{18,18}},1.2f,11,4300);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engCompressorRoom(){
 using namespace eng;auto p=shell(193,Low,{{'W',10,14,Ground,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 deck(m,Ground,0,0,24,14);deck(m,Ground,0,14,10,16);deck(m,Ground,14,14,24,16);
 stair(m,10,14,23.f,Low,Ground,true,false);
 guardRail(m,9.9f,14,10,16,Ground);guardRail(m,14,14,14.1f,16,Ground);
 block(m,0,16,9.9f,16.2f,Low,Ground-.22f,Concrete);block(m,14.1f,16,24,16.2f,Low,Ground-.22f,Concrete);
 for(float x:{4.f,10.f,16.f})block(m,x,2,x+4,6,Ground,Ground+2.8f,DarkSteel);   // the compressors
 wallSign(m,23.8f,9,Ground+1.7f,"HEARING PROTECTION REQUIRED","",2.6f,kPi*.5f);
 AmbientEmitter hum;hum.sound=Sound::Machine;hum.position={12,4};hum.z=Ground+1.5f;hum.gain=.9f;hum.radius=16;m.ambients.push_back(hum);
 lamps(m,R-.4f,{{6,9},{18,9},{12,20}},.9f,9,4400);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engPartsStore(){
 using namespace eng;auto p=shell(194,Ground,{{'E',10,14,Ground,false,0},{'N',10,14,Ground,false,0},{'W',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 for(float y:{3.f,6.5f})for(float x:{3.f,15.f})rack(m,x,y,Ground,4);
 for(float x:{3.f,15.f})rack(m,x,20,Ground,4);
 note(m,{12,20.6f},0,Readable::Letter,"STOCK SHEET","GLOVES L: 12. BOOTS 9: 4. OVERALLS: 31 (WAS 38).","ACTUATORS 40MM: 0. REORDER.",0);
 // The escape duct's mouth, low in the west wall's corner, and its run west to the test bay (195).
 ductSeam(m,'W',16,Ground);ductX(m,0,6,16.5f,Ground);
 lamps(m,R-.4f,{{9,5},{9,17},{20,12}},.8f,8,3800);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engTestBay(){
 using namespace eng;auto p=shell(195,Ground,{{'E',10,14,Ground,false,0},{'N',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 block(m,5,5,6.4f,6.4f,Ground,Ground+.5f,DarkSteel);block(m,5,6.2f,6.4f,6.4f,Ground+.5f,Ground+1.5f,DarkSteel);   // the seat with its restraints
 block(m,9.9f,4.9f,10.1f,5.1f,Ground,Ground+1.5f,Steel);                   // the camera on its tripod
 note(m,{6.9f,5.7f},0,Readable::Note,"TEST LOG","IMITATION TRIAL 9. SUBJECT DID NOT NOTICE FOR FOUR MINUTES.","",0);
 // The escape duct crosses the bay: in from the parts store (east), round a corner, north to the big area (189).
 ductSeam(m,'E',16,Ground);ductX(m,18,24,16.5f,Ground);ductCorner(m,17.5f,16.5f,Ground,"WS");
 ductY(m,17.5f,0,16,Ground);ductSeam(m,'N',17,Ground);
 lamps(m,R-.4f,{{6,10},{14,16}},.8f,8,4000);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}

// ---------------------------------------------------------------- basement (z -21)
std::shared_ptr<const Map> engPumpRoom(){
 using namespace eng;auto p=shell(196,Low,{{'N',10,14,Low,false,0},{'W',10,14,Low,false,0},{'E',10,14,Low,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 for(float x:{4.f,20.f})for(float y:{4.f,20.f})block(m,x-1.2f,y-1.2f,x+1.2f,y+1.2f,Low,Low+1.8f,DarkSteel);   // the pumps
 wetBox(m,0,0,24,24,1.f,true);
 AmbientEmitter alarm;alarm.sound=Sound::AlarmDistant;alarm.position={19,4};alarm.z=Low+2;alarm.gain=.5f;alarm.radius=14;m.ambients.push_back(alarm);
 lamps(m,R-.4f,{{12,6},{12,18}},.8f,9,3600);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engMeatHall(){
 using namespace eng;auto p=shell(197,Low,{{'E',10,14,Low,false,0},{'W',10,14,Low,false,0},{'S',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 for(float x=4;x<21;x+=3.f)for(float y:{4.f,8.f})block(m,x,y,x+.12f,y+.12f,R-2.6f,R,Steel);   // the hooks on their rail
 block(m,3,3.9f,21,4.1f,R-.2f,R,DarkSteel);block(m,3,7.9f,21,8.1f,R-.2f,R,DarkSteel);
 block(m,17,20,20,21.2f,Low,Low+.18f,Panel);                               // the bedroll
 block(m,20.6f,20,21.6f,20.6f,Low,Low+.3f,Hazard);                          // folded clothes
 lamps(m,R-.4f,{{12,6},{12,18}},.5f,7,3000);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engColdStore(){
 using namespace eng;auto p=shell(198,Low,{{'E',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 block(m,8,0,8.2f,10,Low,R);block(m,8,14,8.2f,24,Low,R);                   // the cold room's wall with its open doorway
 block(m,2,3,6,4,Low,Low+1.8f,Steel);block(m,2,19,6,20,Low,Low+1.8f,Steel);
 note(m,{4,4.4f},0,Readable::Screen,"VOICE LOG","I STAYED BECAUSE SOMEONE HAD TO TURN THE PUMP BACK ON.","IT ANSWERS WHEN YOU TALK TO IT. DON'T.",0);
 lamps(m,R-.4f,{{4,12},{16,12}},.6f,8,6500);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engScrapCrusher(){
 using namespace eng;auto p=shell(199,Low,{{'N',10,14,Low,false,0},{'E',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 block(m,4,6,12,12,Low,Low+2.6f,DarkSteel);                                // the crusher
 block(m,4,13,12,18,Low-.01f,Low+.02f,Steel);wetBox(m,4,13,12,18,1.f,true); // the sump
 note(m,{12.4f,9},0,Readable::Screen,"CRUSHER / JAM","E: PULL THE BREAKER PART OUT OF THE JAWS.","BREAKER 3, SUBSTATION. SOMEBODY THREW IT IN.",-kPi*.5f,stateId("eng_breaker_part"));
 block(m,18,3,21,5,Low,Low+1.4f,Hazard);                                   // D4's charging dock, scorched
 note(m,{19.5f,5.4f},0,Readable::Screen,"MAINTENANCE LOG / D4","UNIT ASKED TO STOP. REQUEST DENIED.","UNIT ASKED TO STOP. REQUEST DENIED.",0);
 lamps(m,R-.4f,{{8,4},{18,14}},.7f,8,3600);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engServiceTunnel(int chunk){
 using namespace eng;const bool a=chunk==200;
 auto p=a?shell(200,Low,{{'W',10,14,Low,false,0},{'N',10,14,Low,false,0}}):shell(201,Low,{{'N',10,14,Low,false,0},{'W',10,14,Low,false,0}});auto& m=*p;const float R=roof(m);
 // An L of tunnel joining its two openings (north and west), the rest solid rock.
 block(m,0,0,10,10,Low,R,Concrete);block(m,14,0,24,24,Low,R,Concrete);block(m,0,14,14,24,Low,R,Concrete);
 for(float y:{3.f,7.f})floorLine(m,11.6f,y,12.4f,y+.6f,Low,Hazard);       // painted arrows toward the stair
 note(m,{3,12},0,Readable::Sticky,"PAINTED ARROW","STAIRS ->","",0);
 lamps(m,R-.4f,{{12,6},{5,12}},.5f,7,3200);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engChapter3Passage(){
 using namespace eng;auto p=shell(202,Ground,{{'S',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 block(m,0,0,10,24,Ground,R,Concrete);block(m,14,0,24,24,Ground,R,Concrete);block(m,10,0,14,2,Ground,R,Concrete);   // one passage north, ending at the mine (Chapter 3)
 lamps(m,R-.4f,{{12,8},{12,18}},.6f,8,3600);
 zone(m,m.name.c_str(),0,0,24,24,-1000,1000,LabAir);
 return p;
}
std::shared_ptr<const Map> engVentTrunk(){
 using namespace eng;auto p=shell(203,Ground,{{'E',10,14,Ground,false,0}});auto& m=*p;const float R=roof(m);
 // The trunk the floor's ducts feed: big square ducts overhead, low enough to duck under.
 block(m,2,4,22,6,Ground+1.7f,Ground+2.9f,Steel);block(m,2,20,22,22,Ground+1.7f,Ground+2.9f,Steel);block(m,4,6,6,20,Ground+1.7f,Ground+2.9f,Steel);
 wallSign(m,23.8f,8,Ground+1.7f,"WATCH YOUR HEAD","",2.f,kPi*.5f);
 lamps(m,R-.4f,{{12,12}},.6f,9,3800);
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
