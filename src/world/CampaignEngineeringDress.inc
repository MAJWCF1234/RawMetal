// Chapter 2 Engineering, chunks 182-203: the architecture and dressing over the walkable plan (CampaignEngineeringFloors.inc).
// Each area is planned the way the rest of Chapter 2 is: its own wall, floor and ceiling finish; partitions, glazing, mesh
// cages and dropped ceilings that make rooms inside the 24 m square; light fittings over the places people worked; purchased
// pack models grouped into scenes. All of it is ordinary map data (STRUCT, FIXTURE, PIPE, CHAIN, LIGHT...), so the artist moves,
// swaps or deletes any piece in the Builder. Gameplay pieces (doors, terminals, script events, decks, stairs, ducts) stay in
// CampaignEngineeringFloors.inc.
namespace eng {
constexpr int Dado=44,Cap=12,Jamb=15,Beam=12,Blood=16,Rust=47,Tread=46,Yellow=18,Pale=20,CeilingTile=22;
bool wallTile(const Map& m,char side,int t){const auto& r=m.layers.front().rows;
 switch(side){case 'N':return r[0][size_t(t)]=='#';case 'S':return r[23][size_t(t)]=='#';case 'W':return r[size_t(t)][0]=='#';default:return r[size_t(t)][23]=='#';}}
// Is there floor to stand on at `level` beside the wall tile t on `side`? The base layer is floor everywhere; a deck only where '='.
bool floorBeside(const AuthoredLayerData* deck,char side,int t){
 if(!deck)return true;const auto& r=deck->rows;
 switch(side){case 'N':return r[1][size_t(t)]=='=';case 'S':return r[22][size_t(t)]=='=';case 'W':return r[size_t(t)][1]=='=';default:return r[size_t(t)][22]=='=';}}
// A strip along `side` between a and b, from lo to hi, standing `out` metres off the wall face.
void strip(Map& m,char side,float a,float b,float lo,float hi,float out,int material,bool solid=true){
 if(side=='N')wall(m,a,1,b,1+out,lo,hi,material);else if(side=='S')wall(m,a,23-out,b,23,lo,hi,material);
 else if(side=='W')wall(m,1,a,1+out,b,lo,hi,material);else wall(m,23-out,a,23,b,lo,hi,material);
 m.structures.back().solid=solid;
}
void surfaces(Map& m,int walls,int floor,int ceiling){m.wallSurface=walls;m.floorSurface=floor;m.ceilingSurface=ceiling;}
// A partition in the room's own wall finish (material 3 follows the map's wall surface).
void P(Map& m,float x1,float y1,float x2,float y2,float lo,float hi){wall(m,x1,y1,x2,y2,lo,hi,3);}
// Light fittings. tube: a ceiling fitting at z. troffer: a recessed panel in a dropped ceiling at z.
// wlamp: a caged bulkhead on a wall, its glass facing `yaw` (drS +y, drN -y, drE +x, drW -x).
void tube(Map& m,float x,float y,float z,float i=.65f,float r=6.5f,float k=4200,float flicker=0,bool shadows=true){
 auto l=lamp({x,y},z,i,r,k,0,WorldLightMount::Ceiling,0,shadows);l.flicker=flicker;m.lights.push_back(l);}
void troffer(Map& m,float x,float y,float z,float i=.55f,float r=6.f,float k=4600){tube(m,x,y,z-.08f,i,r,k);}
void wlamp(Map& m,float x,float y,float z,float yaw,float i=.55f,float r=6.5f,float k=3600,float flicker=0){
 drModel(m,model::lamp_bulkhead,x,y,z,yaw,false);
 // Bare: the bulkhead model is its housing; the light stands at its glass.
 auto l=lamp({x+std::sin(yaw)*.26f,y+std::cos(yaw)*.26f},z,i,r,k,0,WorldLightMount::Bare);l.flicker=flicker;m.lights.push_back(l);}
// A suspended ceiling at z: the tile plane and its grid (CampaignKit ceilingGrid). Lights under it are troffers.
void dropCeiling(Map& m,float x1,float y1,float x2,float y2,float z){wall(m,x1,y1,x2,y2,z,z+.1f,CeilingTile);ceilingGrid(m,x1,y1,x2,y2,z);}
// A steel guard rail: posts every 1.4 m or less, top and knee rails, a toe board, and an invisible proxy that holds a body.
void railing(Map& m,float x1,float y1,float x2,float y2,float z){
 const bool alongX=x2-x1>=y2-y1;const float a=alongX?x1:y1,b=alongX?x2:y2,c=alongX?(y1+y2)*.5f:(x1+x2)*.5f;
 auto bar=[&](float s1,float s2,float lo,float hi,float t){if(alongX)wall(m,s1,c-t,s2,c+t,lo,hi,Yellow);else wall(m,c-t,s1,c+t,s2,lo,hi,Yellow);m.structures.back().solid=false;};
 bar(a,b,z+1.04f,z+1.1f,.03f);bar(a,b,z+.52f,z+.56f,.018f);bar(a,b,z,z+.1f,.008f);
 const int n=std::max(1,int(std::ceil((b-a)/1.4f)));
 for(int i=0;i<=n;++i){const float s=a+(b-a)*float(i)/float(n);bar(std::max(a,s-.025f),std::min(b,s+.025f),z,z+1.04f,.025f);}
 wall(m,x1,y1,x2,y2,z,z+1.1f,CollisionProxyMaterial);
}
// Chain-link (the pack's mesh fence) along x or y at c from a to b, on steel posts, with a proxy that holds a body;
// g1..g2 is left open as a gateway under a steel header.
void meshRun(Map& m,float a,float b,float c,bool alongX,float f,float h){
 if(b-a<.25f)return;const int n=std::max(1,int(std::ceil((b-a)/3.f)));const float w=(b-a)/float(n);
 for(int i=0;i<n;++i){const float s=a+w*(float(i)+.5f);
  if(alongX)drFix(m,model::mine_mesh_fence,s,c,f,w,.06f,h,drS,false);else drFix(m,model::mine_mesh_fence,c,s,f,w,.06f,h,drE,false);}
 for(int i=0;i<=n;++i){const float s=a+w*float(i);
  if(alongX)wall(m,s-.03f,c-.03f,s+.03f,c+.03f,f,f+h+.04f,Cap);else wall(m,c-.03f,s-.03f,c+.03f,s+.03f,f,f+h+.04f,Cap);}
 if(alongX)wall(m,a,c-.03f,b,c+.03f,f,f+h,CollisionProxyMaterial);else wall(m,c-.03f,a,c+.03f,b,f,f+h,CollisionProxyMaterial);
}
void mesh(Map& m,float a,float b,float c,bool alongX,float f,float g1=0,float g2=0,float h=2.6f){
 if(g2<=g1){meshRun(m,a,b,c,alongX,f,h);return;}
 meshRun(m,a,g1,c,alongX,f,h);meshRun(m,g2,b,c,alongX,f,h);
 if(alongX)wall(m,g1,c-.04f,g2,c+.04f,f+2.2f,f+2.28f,Cap);else wall(m,c-.04f,g1,c+.04f,g2,f+2.2f,f+2.28f,Cap);
}
// A painted plinth band and cap round the four faces of a solid block (x1..x2 by y1..y2) standing on f.
void boxDado(Map& m,float x1,float y1,float x2,float y2,float f){
 drDado(m,x1,y1-.04f,x2,y1,f);drDado(m,x1,y2,x2,y2+.04f,f);drDado(m,x1-.04f,y1,x1,y2,f);drDado(m,x2,y1,x2+.04f,y2,f);}

enum Pipes {NoPipes=0,NorthPipe=1,SouthPipe=2,BothPipes=3};
// The shared shell trim: concrete jambs where wall runs meet openings, a painted dado band and cap along the outer walls on every
// level that has floor beside them (rooms in bare concrete or brick only: painted and tiled finishes carry their own), roof beams,
// a red lockdown beacon that blinks until the generator restores power, and service pipes along the long walls.
void frame(Map& m,int pipes=BothPipes,bool beams=true,bool dado=true){
 const float R=roof(m);
 std::vector<std::pair<float,const AuthoredLayerData*>> levels{{m.layers.front().elevation,nullptr}};
 for(const auto& l:m.layers)if(l.thickness>0)levels.push_back({l.elevation,&l});
 for(char side:{'N','S','W','E'}){
  for(int t=1;t<23;){
   if(!wallTile(m,side,t)){++t;continue;}
   const int a=t;while(t<23&&wallTile(m,side,t))++t;const int b=t;
   if(a>1)strip(m,side,float(a),float(a)+.4f,m.layers.front().elevation,R,.22f,Jamb);
   if(b<23)strip(m,side,float(b)-.4f,float(b),m.layers.front().elevation,R,.22f,Jamb);
   if(dado)for(auto [z,deck]:levels)for(int s=a;s<b;){
    if(!floorBeside(deck,side,s)){++s;continue;}
    const int s1=s;while(s<b&&floorBeside(deck,side,s))++s;
    const float x1=float(s1)+(s1==a&&a>1?.4f:0),x2=float(s)-(s==b&&b<23?.4f:0);
    if(x2-x1<.3f)continue;
    strip(m,side,x1,x2,z,z+1.1f,.04f,Dado,false);strip(m,side,x1,x2,z+1.1f,z+1.16f,.07f,Cap,false);
   }
  }
 }
 if(beams)for(float y:{3.f,9.f,15.f,21.f})wall(m,1,y-.12f,23,y+.12f,R-.32f,R,Beam);
 const float top=levels.back().first;
 m.lights.push_back(drBeacon({1.02f,5.5f},top+2.5f,lE,.37f*float(m.lights.size()%5),stateId("eng_power_restored")));
 if(pipes&NorthPipe)servicePipe(m,{1.5f,1.6f},{22.5f,1.6f},R-.75f,.11f,3);
 if(pipes&SouthPipe)servicePipe(m,{1.5f,22.4f},{22.5f,22.4f},R-.6f,.07f,4);
}
// Model helpers: pack models at their own proportions (drModel) or explicit sizes (engine models 0-62 carry no size table).
void M(Map& m,int model,float x,float y,float z,float yaw=0,bool solid=true,float s=1){drModel(m,model,x,y,z,yaw,solid,s);}
void F(Map& m,int model,float x,float y,float z,float w,float d,float h,float yaw,bool solid=true){drFix(m,model,x,y,z,w,d,h,yaw,solid);}
// The office chair model faces -y at yaw 0: chair(x,y,z,yaw) with yaw 0 for someone facing north, kPi facing south.
void chair(Map& m,float x,float y,float z,float yaw){F(m,model::office_chair,x,y,z,.55f,.55f,.95f,yaw,false);}
void console(Map& m,float x,float y,float z,float yaw){F(m,model::control_console,x,y,z,1.6f,.8f,1.1f,yaw);}
void cabinet(Map& m,float x,float y,float z,float yaw){F(m,model::electrical_cabinet,x,y,z,.9066f,.4956f,2.2f,yaw);}
const AuthoredLayerData* deckAt(const Map& m,float z){for(const auto& l:m.layers)if(l.thickness>0&&std::fabs(l.elevation-z)<.01f)return &l;return nullptr;}
// Steel flights: open treads in tread plate, painted steel stringers (after freightFinish opens them).
void steelStairs(Map& m){freightFinish(m,-1);for(auto& st:m.stairs){st.tread=Tread;st.stringer=Cap;}}
void blood(Map& m,float x1,float y1,float x2,float y2,float floor){floorLine(m,x1,y1,x2,y2,floor,Blood);m.structures.back().solid=false;}
// What the skinbot leaves of a worker it has taken the skin from: the opened body (or none, where it dragged it off), a pool,
// meat torn loose round it, the hard hat knocked away, and a drag smear `drag` metres toward `yaw` (0 +y, a quarter turn +x).
// Every piece is an ordinary FIXTURE or floor stain, so the artist moves or deletes any of it in the Builder.
void remains(Map& m,float x,float y,float f,float yaw,float drag=0,bool body=true,int meat=3){
 if(body)F(m,model::med_corpse_supine,x,y,f,.744f,1.753f,.411f,yaw,false);
 blood(m,x-.65f,y-.55f,x+.65f,y+.55f,f);
 for(int i=0;i<meat;++i){const float a=yaw+1.9f*float(i)+.7f,r=.8f+.3f*float(i),w=.12f+.05f*float(i%3);blood(m,x+std::sin(a)*r-w,y+std::cos(a)*r-w,x+std::sin(a)*r+w,y+std::cos(a)*r+w,f);}   // spatter thrown off it
 for(float t=.7f;t<drag;t+=.55f){const float cx=x+std::sin(yaw)*t,cy=y+std::cos(yaw)*t,w=.22f-.06f*t/std::max(drag,1.f);blood(m,cx-w,cy-w,cx+w,cy+w,f);}
 M(m,model::mine_hard_hat,x+std::sin(yaw+2.3f)*1.25f,y+std::cos(yaw+2.3f)*1.25f,f,yaw*3.f+1.f,false);
}
// The struggle round it, kept sparse. Loose props are CLUTTER: they can be shoved, and the artist re-poses them in the Builder.
void struggle(Map& m,float x,float y,float f,int seed,bool lantern=true){
 (void)lantern;const float a=1.3f*float(seed)+.4f;
 // Only what a worker had on them: the toolbox kicked onto its side, and one fitting overhead left flickering.
 if(seed%2==0)kit::propPose(m,model::store_toolbox,x+std::sin(a+2.4f)*1.4f,y+std::cos(a+2.4f)*1.4f,f+.18f,a,0,1.5708f);
 tube(m,x-.5f,y-.3f,roof(m)-.3f,.8f,5.f,3100,.35f+.1f*float(seed%3));
}
// A steel collar round a crawl duct's open end, so the mouth reads as a fitted opening. alongY: the duct runs along y.
void ductMouth(Map& m,float xc,float yc,float z,bool alongY){
 const float w=VW+.06f;
 if(alongY){wall(m,xc-w,yc-.05f,xc+w,yc+.05f,z+VH-.02f,z+VH+.08f,Hazard);wall(m,xc-w,yc-.05f,xc-VW,yc+.05f,z,z+VH,Hazard);wall(m,xc+VW,yc-.05f,xc+w,yc+.05f,z,z+VH,Hazard);}
 else{wall(m,xc-.05f,yc-w,xc+.05f,yc+w,z+VH-.02f,z+VH+.08f,Hazard);wall(m,xc-.05f,yc-w,xc+.05f,yc-VW,z,z+VH,Hazard);wall(m,xc-.05f,yc+VW,xc+.05f,yc+w,z,z+VH,Hazard);}
}
// Flanges every `step` along a floor crawl duct, so it reads as sections bolted together.
void ductFlangesY(Map& m,float xc,float y1,float y2,float z,float step=1.5f){for(float y=y1;y<y2;y+=step){wall(m,xc-VW-.04f,y,xc+VW+.04f,y+.07f,z,z+VH+.05f,DarkSteel);m.structures.back().solid=false;}}
void ductFlangesX(Map& m,float yc,float x1,float x2,float z,float step=1.5f){for(float x=x1;x<x2;x+=step){wall(m,x,yc-VW-.04f,x+.07f,yc+VW+.04f,z,z+VH+.05f,DarkSteel);m.structures.back().solid=false;}}

// ---------------------------------------------------------------- upper floor
// 182: the control room is a glazed room on the deck at -8 with a dropped ceiling, two console banks either side of the line
// of the north door; south of the glass a landing runs from the west door to the stair head, over a walled stair hall.
// An overhead carcass or tool rail: a flat steel bar hung under the roof, drawn only.
// An I-beam: two flanges and the web between them.
void hangRail(Map& m,float x1,float y1,float x2,float y2,float z){
 for(auto [t,lo,hi]:{std::tuple{.065f,z,z+.018f},{.012f,z+.018f,z+.132f},{.065f,z+.132f,z+.15f}}){
  wall(m,std::min(x1,x2)-t,std::min(y1,y2)-t,std::max(x1,x2)+t,std::max(y1,y2)+t,lo,hi,Rust);m.structures.back().solid=false;}}
// A heavy cable slung between two points, hanging `drop` metres at its middle.
void slung(Map& m,Point3 a,Point3 b,float drop,float radius=.035f,int material=6){
 Point3 last=a;const int n=8;
 for(int i=1;i<=n;++i){const float t=float(i)/n;const Point3 p{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t-drop*4*t*(1-t)};
  m.pipes.push_back({{last.x,last.y},{p.x,p.y},last.z,radius,p.z,material});last=p;}}
// A jointed assembly arm on a bolted base, reaching toward `yaw` (0 +y, a quarter turn +x): shoulder, elbow, wrist and a two-finger claw.
void robotArm(Map& m,float x,float y,float f,float yaw,float lift=0){
 wall(m,x-.42f,y-.42f,x+.42f,y+.42f,f,f+.22f,DarkSteel);wall(m,x-.24f,y-.24f,x+.24f,y+.24f,f+.22f,f+.95f,Yellow);
 const float s=std::sin(yaw),c=std::cos(yaw);const Vec2 e{x-s*.35f,y-c*.35f},w{x+s*1.15f,y+c*1.15f};const float ez=f+2.25f+lift*.5f,wz=f+1.75f+lift;
 m.pipes.push_back({{x,y},e,f+.9f,.13f,ez,Yellow});m.pipes.push_back({e,w,ez,.1f,wz,Yellow});
 m.pipes.push_back({w,{w.x+s*.1f,w.y+c*.1f},wz,.07f,wz-.4f,DarkSteel});
 for(float t:{-.13f,.13f})m.pipes.push_back({{w.x+s*.1f,w.y+c*.1f},{w.x+s*.16f+c*t,w.y+c*.16f-s*t},wz-.4f,.03f,wz-.68f,Steel});
}
void dressControlRoom(Map& m){
 surfaces(m,SurfacePaintedGreen,SurfaceClinicTile,SurfaceOfficePlaster);
 frame(m,NoPipes,true,false);const float R=roof(m),C=Up+2.9f;
 drGlaze(m,1,8.8f,9.6f,9.f,Up,R);drGlaze(m,14.4f,8.8f,23,9.f,Up,R);
 wall(m,9.6f,8.8f,14.4f,9.f,Up+2.4f,R,3);for(float x:{9.6f,14.34f})wall(m,x,8.76f,x+.06f,9.04f,Up,Up+2.4f,Pale);
 dropCeiling(m,1,1,23,8.8f,C);
 for(float x:{3.5f,7.f,17.f,20.5f})for(float y:{3.f,6.6f})troffer(m,x,y,C);
 troffer(m,12,5.2f,C,.7f);
 // The plant mimic: the board every desk faces. It stands across the north door, so you come in behind it.
 wall(m,9.8f,3.2f,14.2f,3.42f,Up,Up+2.75f,DarkSteel);boxDado(m,9.8f,3.2f,14.2f,3.42f,Up);
 for(float x:{10.7f,11.65f,13.3f})cabinet(m,x,2.95f,Up,drN);M(m,model::pwr_breaker_panel_open,12.5f,3.12f,Up+1.1f,drN,false);   // the board's own relays, at its back
 for(int c=0;c<3;++c)for(int k=0;k<2;++k)M(m,model::lab_control_board,10.62f+1.38f*float(c),3.53f,Up+1.25f+.66f*float(k),drS,false);
 m.lights.push_back(drGlow({12.f,3.95f},Up+1.8f,.5f,4.5f,{.45f,1.f,.75f},5200));
 for(float x:{10.35f,12.f,13.65f})console(m,x,5.95f,Up,drS);
 chair(m,10.5f,7.05f,Up,.3f);chair(m,13.5f,7.2f,Up,2.2f);
 F(m,model::office_chair,12.1f,7.5f,Up,.55f,.55f,.95f,1.2f,false);
 // The banks: a row on the north wall and an island behind it, both facing their operators.
 for(float x:{2.3f,3.95f,5.6f,7.25f,16.75f,18.4f,20.05f,21.7f})console(m,x,1.45f,Up,drS);
 for(float x:{3.1f,4.75f,6.4f,17.6f,19.25f,20.9f})console(m,x,4.4f,Up,drS);
 for(auto [x,y,t]:{std::tuple{3.1f,2.5f,-.2f},{6.4f,2.6f,.15f},{17.6f,2.5f,.3f},{20.9f,2.55f,0.f},{4.75f,5.55f,.2f},{19.25f,5.6f,-.3f},{21.4f,6.4f,1.9f}})chair(m,x,y,Up,t);
 for(float x:{3.1f,6.4f,17.6f,20.9f})M(m,model::lab_status_display,x,1.04f,Up+2.05f,drS,false);
 M(m,model::lab_wall_clock,12.f,1.03f,Up+2.5f,drS,false);M(m,model::lab_pa_horn,22.5f,1.4f,Up+2.5f,drW,false);
 for(float y:{6.4f,7.5f})M(m,model::mach_control_panel,1.24f,y,Up,drE);
 for(float y:{6.f,6.6f})F(m,model::file_cabinet_tall,22.7f,y,Up,.5f,.6f,1.4f,drW);
 F(m,model::water_cooler,22.75f,7.7f,Up,.4f,.4f,1.2f,drW);
 for(float x:{2.6f,5.9f,17.2f,20.3f})kit::prop(m,model::office_paper_stack,x,1.6f,Up+1.1f,x);
 kit::prop(m,model::mug,7.6f,1.5f,Up+1.1f,.09f,.09f,.1f,0);kit::prop(m,model::item_walkie,18.9f,4.3f,Up+1.1f,.4f);
 paperDrift(m,2,2.6f,22,8.4f,Up,14,182u);
 // The landing: the printer by the glass, a bench, the notices, the rail over the stair hall.
 M(m,model::lab_photocopier,20.7f,9.75f,Up,drS);
 P(m,1,15.f,14.8f,15.2f,Up,R);P(m,21.2f,15.f,23,15.2f,Up,R);
 F(m,model::bench,6.5f,14.55f,Up,1.86f,.44f,.63f,0);M(m,model::lab_notice_board,6.5f,14.96f,Up+1.3f,drN,false);
 M(m,model::pwr_fire_cabinet,3.f,14.9f,Up+1.1f,drN,false);extinguisher(m,2.2f,14.92f,Up+.6f,drN);
 railing(m,14.8f,14.95f,16.9f,15.05f,Up);railing(m,19.1f,14.95f,21.2f,15.05f,Up);
 for(float x:{4.f,10.f,15.5f,21.f})tube(m,x,12.f,R-.3f,.55f,6.f,4200);
 // The stair hall: walled to the stair's width plus a passage either side, lit from the roof.
 P(m,14.6f,15.2f,14.8f,23,Ground,R);P(m,21.2f,15.2f,21.4f,23,Ground,R);
 M(m,model::pwr_fire_cabinet,14.93f,20.f,Ground+1.1f,drE,false);M(m,model::store_shelf_metal,15.1f,17.4f,Ground,drE);
 for(Vec2 d:{Vec2{20.6f,22.3f},Vec2{20.55f,21.6f}})F(m,model::drum,d.x,d.y,Ground,.6f,.6f,.9f,d.y);
 M(m,model::mine_crate,20.5f,16.3f,Ground,.2f);
 servicePipe(m,{15.f,15.5f},{21.f,15.5f},Ground+3.2f,.09f,4);
 tube(m,18.f,17.f,R-.3f,.8f,12.f,4000);tube(m,18.f,21.f,Up-.3f,.6f,8.f,3800);
 steelStairs(m);
 blood(m,15.4f,13.f,16.6f,14.4f,Up);   // a smear on the landing: the first hint
}
// 183: the foreman's office behind glass (Floors.inc), a records room and a coat alcove along the north, the shift room with its
// canteen, lockers and kitchenette, all under one dropped ceiling.
void dressForemanOffice(Map& m){
 surfaces(m,SurfacePaintedGreen,SurfaceClinicTile,SurfaceOfficePlaster);
 frame(m,NoPipes,true,false);const float C=Up+2.9f,R=roof(m);
 dropCeiling(m,1,1,23,23,C);
 // The office.
 M(m,model::lab_exec_desk,19.f,3.f,Up,drS);chair(m,19.f,1.95f,Up,kPi);
 M(m,model::lab_desk_lamp,20.f,2.9f,Up+.89f,drN+.3f,false);M(m,model::lab_monitoring_screen,18.5f,2.85f,Up+.89f,kPi,false);
 kit::prop(m,model::office_paper_stack,19.4f,3.2f,Up+.89f,.3f);kit::prop(m,model::mug,20.3f,3.3f,Up+.89f,.09f,.09f,.1f,0);
 F(m,model::wooden_chair,18.6f,4.35f,Up,.417f,.525f,.95f,drN+.25f,false);
 M(m,model::office_bookcase,16.3f,1.3f,Up,drS);
 for(float y:{2.3f,2.9f})F(m,model::file_cabinet_tall,22.7f,y,Up,.5f,.6f,1.4f,drW);
 M(m,model::mach_wall_box,16.5f,8.88f,Up+1.3f,drN,false);M(m,model::lab_potted_plant,22.4f,8.4f,Up,0,false);
 M(m,model::lab_notice_board,22.96f,6.f,Up+1.3f,drW,false);
 troffer(m,17.f,5.5f,C);troffer(m,21.f,5.5f,C);
 // The records room (west), its door on the shift room.
 P(m,9.f,1,9.2f,8.6f,Up,R);wallDoor(m,1,9.2f,8.6f,8.8f,6.f,7.f,Up,R,1);
 for(float x=1.6f;x<8.5f;x+=.95f)M(m,model::med_records_cabinet,x,1.3f,Up,drS);
 for(float y:{3.5f,4.5f,5.5f})M(m,model::med_records_cabinet,8.68f,y,Up,drW);
 M(m,model::fur_desk_worn,4.2f,5.2f,Up,drS);chair(m,4.2f,6.3f,Up,.3f);
 M(m,model::office_file_cabinet_open,2.f,7.6f,Up,drE+kPi*.5f);
 for(auto [x,y]:{std::pair{3.6f,5.3f},{4.6f,5.f}})kit::prop(m,model::office_paper_stack,x,y,Up+.89f,x);
 troffer(m,5.f,4.5f,C,.4f);
 // The coat alcove: overalls on pegs, a bench under them.
 for(float x:{10.2f,11.2f,12.2f,13.2f})drSuit(m,x,1.27f,Up+2.05f,.05f*(x-11.7f));
 F(m,model::bench,11.7f,2.6f,Up,1.86f,.44f,.63f,0);M(m,model::mine_hard_hat,11.f,2.6f,Up+.63f,.7f,false);
 troffer(m,11.6f,5.f,C,.45f);
 // The shift room: canteen tables, lockers on the west wall, a sofa, the kitchenette.
 for(float y:{16.5f,19.5f})for(float x:{5.5f,8.3f}){M(m,model::fur_dining_table,x,y,Up,0);
  F(m,model::wooden_chair,x-.3f,y-.85f,Up,.417f,.525f,.95f,drS,false);F(m,model::wooden_chair,x+.25f,y+.85f,Up,.417f,.525f,.95f,drN+.3f,false);}
 for(int i=0;i<7;++i)F(m,model::psx_locker,1.35f,15.6f+float(i)*.86f,Up,.64f,.85f,2.42f,0);
 M(m,model::office_couch_green,22.3f,16.5f,Up,drW);M(m,model::fur_armchair,20.2f,19.2f,Up,drN-.5f);
 drCounter(m,15.f,22.f,20.5f,23.f,Up);F(m,model::coffee_machine,16.f,22.5f,Up+.9f,.35f,.35f,.45f,drN,false);
 M(m,model::home_microwave,17.3f,22.5f,Up+.9f,drN,false);M(m,model::home_fridge,21.5f,22.5f,Up,drN);
 F(m,model::water_cooler,14.4f,22.6f,Up,.4f,.4f,1.2f,drN);M(m,model::home_trash_can,22.5f,20.6f,Up,0);
 M(m,model::lab_notice_board,6.f,22.94f,Up+1.3f,drN,false);M(m,model::lab_wall_clock,17.f,9.24f,Up+2.3f,drS,false);
 for(auto [x,y]:{std::pair{4.5f,11.f},{9.5f,11.f},{18.f,12.5f},{6.9f,18.f},{18.f,19.5f},{12.f,20.f},{3.f,21.5f}})troffer(m,x,y,C);
 paperDrift(m,15,10,23,21,Up,8,183u);
}
// 184: the ring round the hoist shaft head. The four corner housings are plant rooms in the wall finish with a painted plinth,
// cabinets on the faces toward the cross and pipe risers at the corners; the shaft head is a kerb, a grating and a rail.
void dressCatwalkRing(Map& m){
 surfaces(m,SurfacePaintedTeal,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);const float R=roof(m);
 for(auto [x,y]:{std::pair{4.f,4.f},{15.f,4.f},{4.f,15.f},{15.f,15.f}}){
  boxDado(m,x,y,x+5,y+5,Up);
  for(auto [cx,cy]:{std::pair{x-.15f,y-.15f},{x+5.15f,y-.15f},{x-.15f,y+5.15f},{x+5.15f,y+5.15f}})m.pipes.push_back({{cx,cy},{cx,cy},Up,.08f,R,3});
  const bool west=x<10,north=y<10;
  cabinet(m,west?x+5.25f:x-.25f,y+2.5f,Up,west?drE:drW);
  M(m,model::pwr_vent_grille,x+2.5f,north?y+5.03f:y-.03f,Up+1.3f,north?drS:drN,false);
  M(m,model::mach_wall_box,west?x+5.08f:x-.08f,y+1.f,Up+1.3f,west?drE:drW,false);
 }
 // The shaft head (the kerb is in Floors.inc): grating on top, a rail round it, the hoist motor above.
 for(float x=10.5f;x<13.4f;x+=1.f)for(float y=10.5f;y<13.4f;y+=1.f)F(m,model::scrap_catwalk_grate,x+.5f,y+.5f,Up+.25f,1.f,1.f,.05f,0,false);
 railing(m,10.5f,10.45f,13.5f,10.55f,Up+.25f);railing(m,10.5f,13.45f,13.5f,13.55f,Up+.25f);
 railing(m,10.45f,10.5f,10.55f,13.5f,Up+.25f);railing(m,13.45f,10.5f,13.55f,13.5f,Up+.25f);
 wall(m,11.4f,11.4f,12.6f,12.6f,R-.7f,R,Yellow);wall(m,10.5f,11.85f,13.5f,12.15f,R-.32f,R,Beam);
 chain(m,{12.f,12.f,R-.7f},2.1f);
 M(m,model::store_shelf_metal,6.5f,1.4f,Up,drS);F(m,model::drum,2.2f,2.2f,Up,.6f,.6f,.9f,0);M(m,model::mine_barrel,21.8f,21.8f,Up);
 M(m,model::lab_pa_horn,12.f,1.3f,Up+2.6f,drS,false);M(m,model::pwr_fire_cabinet,22.88f,6.5f,Up+1.1f,drW,false);
 for(float z:{Up+2.3f,Up+2.8f}){cableTray(m,{2.f,1.35f},{22.f,1.35f},z);cableTray(m,{2.f,22.65f},{22.f,22.65f},z);}
 for(float y:{4.f,9.f,15.f,20.f}){M(m,model::mach_wall_box,1.08f,y,Up+1.3f,drE,false);M(m,model::mach_wall_box,22.92f,y,Up+1.3f,drW,false);}
 // The first one you find: opened in the corridor and dragged to the shaft rail.
 remains(m,12.f,7.6f,Up,.35f,2.6f);struggle(m,12.f,7.6f,Up,1);blood(m,11.3f,10.35f,12.7f,10.5f,Up+.25f);
 // Half the ring's fittings are dead; what is left is dim and uneven, so the corridors fall into dark between pools.
 for(auto [x,y,i,fl]:{std::tuple{12.f,2.5f,.5f,0.f},{2.5f,12.f,.3f,.4f},{21.5f,12.f,.45f,0.f},{12.f,21.5f,.35f,.2f},{2.5f,2.5f,.25f,0.f},{21.5f,21.5f,.4f,.6f}})
  tube(m,x,y,R-.3f,i,6.f,4000,fl);
}
// 185: the hoist bay under the runway (the lift cage, the hook over a hatch), the winch room behind glass to the south-west,
// the motor cage to the north-east, stores to the south-east.
void dressHoistHouse(Map& m){
 surfaces(m,SurfaceBrick,SurfaceConcrete,SurfaceCorrugated);
 frame(m);const float R=roof(m);
 wall(m,4,6.92f,14,7.08f,R-.9f,R-.5f,Beam);wall(m,4,6.75f,14,7.25f,R-.95f,R-.9f,Beam);wall(m,4,6.75f,14,7.25f,R-.5f,R-.45f,Beam);
 wall(m,8.6f,6.6f,9.4f,7.4f,R-1.25f,R-.95f,Yellow);chain(m,{9.f,7.f,R-1.25f},R-1.25f-(Up+1.2f));
 for(float x:{4.f,14.f})wall(m,x-.1f,6.6f,x+.1f,7.4f,R-1.f,R,Beam);
 M(m,model::mine_lift,9.f,2.5f,Up,drS,true,.9f);
 wall(m,7.7f,5.9f,10.3f,8.1f,Up,Up+.03f,Rust);
 for(auto [x1,y1,x2,y2]:{std::tuple{7.6f,5.8f,10.4f,5.92f},{7.6f,8.08f,10.4f,8.2f},{7.6f,5.92f,7.72f,8.08f},{10.28f,5.92f,10.4f,8.08f}}){floorLine(m,x1,y1,x2,y2,Up+.03f,Hazard);m.structures.back().solid=false;}
 // The winch room: glazing on the bay, a door beside it, the winch and its reels on their pad.
 drGlaze(m,1,13.4f,5.6f,13.6f,Up,R);wallDoor(m,5.6f,9.6f,13.4f,13.6f,6.4f,7.4f,Up,R,1);P(m,9.4f,13.6f,9.6f,23,Up,R);
 equipmentPad(m,2.f,16.f,8.6f,21.2f,Up);M(m,model::mach_generator,5.3f,17.4f,Up+.1f,drS);
 for(float x:{3.8f,6.8f})F(m,model::cable_reel,x,19.9f,Up+.1f,.5f,1.f,1.f,0);
 M(m,model::mach_control_panel,3.5f,13.95f,Up,drN);chair(m,3.5f,14.8f,Up,.2f);
 M(m,model::lab_wall_clock,5.f,22.96f,Up+2.2f,drN,false);
 // The motor cage.
 equipmentPad(m,15,3,21,6.8f,Up);M(m,model::mach_generator,18.f,4.1f,Up+.1f,drS);F(m,model::cable_reel,16.2f,5.7f,Up+.1f,.5f,1.f,1.f,0);
 mesh(m,14.6f,23,7.4f,true,Up);mesh(m,1,7.4f,14.6f,false,Up);
 // Stores.
 M(m,model::ind_pallets,20.f,19.f,Up);M(m,model::mine_crate,19.f,21.5f,Up,.3f);M(m,model::mine_hard_hat,19.f,21.5f,Up+1.16f,1.1f,false);
 M(m,model::store_shelf_metal,22.4f,15.5f,Up,drW);M(m,model::mine_barrel,15.f,22.f,Up);
 tube(m,9.f,9.5f,R-.3f,.85f,8.f,4200);tube(m,9.f,3.5f,R-1.f,.5f,5.f,3800,0,false);tube(m,5.f,18.5f,R-.3f,.6f,6.f,3800);
 tube(m,18.f,4.5f,R-.3f,.45f,5.f,3600,.3f);tube(m,17.f,11.f,R-.3f,.6f,7.f,4200);tube(m,17.5f,19.f,R-.3f,.55f,6.f,4000);tube(m,12.f,20.f,R-.3f,.45f,6.f,4000);
}
// 186: the fans in a chain-link bay along the north wall under their trunk duct; the crawl duct runs south along the floor
// from its collared mouth; a filter bench and spares on the south side.
void dressVentFanHouse(Map& m){
 surfaces(m,SurfacePaintedTeal,SurfaceConcrete,SurfaceCorrugated);
 frame(m,SouthPipe,true,false);const float R=roof(m);
 for(float x:{4.f,9.f,15.f,20.f}){equipmentPad(m,x-1.5f,1.1f,x+1.5f,4.2f,Up);M(m,model::pwr_air_handler,x,2.6f,Up+.1f,drS,true,1.3f);
  m.pipes.push_back({{x,2.6f},{x,2.6f},Up+3.4f,.36f,R,2});}
 wall(m,1,2.f,23,3.2f,R-.8f,R-.05f,Steel);for(float x=2.f;x<23.f;x+=2.f){wall(m,x,1.95f,x+.1f,3.25f,R-.84f,R-.05f,DarkSteel);}
 mesh(m,1,23,6.9f,true,Up,11.2f,12.8f,2.8f);
 tube(m,6.5f,4.5f,R-.3f,.45f,6.f,3800,.25f);tube(m,17.5f,4.5f,R-.3f,.45f,6.f,3800);
 ductMouth(m,16.5f,12.f,Up,true);ductFlangesY(m,16.5f,13.4f,23.f,Up);
 M(m,model::pwr_vent_grille,15.6f,12.6f,Up,drS+.3f,false);
 M(m,model::home_prep_table,7.f,21.9f,Up,drN);M(m,model::store_toolbox,7.4f,21.9f,Up+.92f,.2f,false);
 for(auto [x,y]:{std::pair{4.4f,22.3f},{3.5f,22.3f}})M(m,model::store_box_stack,x,y,Up,x);
 M(m,model::ind_pallets,20.5f,20.3f,Up,.1f);M(m,model::pwr_wall_ladder,1.06f,18.f,Up,drE,false);
 M(m,model::mach_wall_box,22.92f,17.f,Up+1.3f,drW,false);M(m,model::pwr_duct_fan_unit,22.5f,8.f,Up,drW);
 for(auto [x,y]:{std::pair{6.f,10.f},{12.f,9.5f},{19.f,10.f},{6.f,18.f},{12.f,17.f},{20.f,18.f}})tube(m,x,y,R-.3f,.6f,6.5f,4200);
}
// 187: the switch room on the deck (breakers on the west wall, a back-to-back cabinet row, the transformer), a vestibule behind
// the keycard door; below, the transformer cage, the cable stores and the stair down to the shutter, lit under the deck.
void dressPowerSubstation(Map& m){
 surfaces(m,SurfacePaintedTeal,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);const float R=roof(m),U=Up-.25f;
 for(float y:{3.f,6.f,9.f})M(m,model::pwr_switchgear_cabinet,1.45f,y,Up,drE);
 M(m,model::pwr_breaker_panel_open,1.95f,9.f,Up+1.3f,drE,false);
 equipmentPad(m,7.6f,2.6f,12.4f,5.4f,Up);F(m,model::transformer,10.f,4.f,Up+.1f,4.4f,2.4f,2.6f,drS);
 for(float x:{15.f,16.2f})M(m,model::pwr_step_transformer,x,3.f,Up,drS);
 for(float x=6.8f;x<16.f;x+=1.2f){M(m,model::anl_switch_cabinet_1,x,7.3f,Up,drN);M(m,model::anl_switch_cabinet_1,x,8.f,Up,drS);}
 for(float x:{6.f,12.f})M(m,model::pwr_cable_bundle,x,1.08f,Up+2.4f,drS,false);
 M(m,model::pwr_tall_switch_cabinet,22.5f,3.f,Up,drW);M(m,model::pwr_control_cabinet,22.75f,7.f,Up,drW);
 railing(m,1,14.95f,9.9f,15.05f,Up);railing(m,14.1f,14.95f,23,15.05f,Up);
 remains(m,5.5f,12.2f,Up,kPi*.5f,4.f,false,2);struggle(m,5.5f,12.2f,Up,2,false);   // taken: only the trail to the stair hole
 M(m,model::home_prep_table,19.f,12.6f,Up,drS);M(m,model::store_toolbox,18.6f,12.6f,Up+.92f,.3f,false);
 M(m,model::pwr_breaker_panel_open,22.9f,5.f,Up+1.3f,drW,false);M(m,model::store_box_stack,21.6f,13.6f,Up,.4f);
 for(auto [x,y]:{std::pair{4.f,4.5f},{4.f,11.f},{10.f,10.5f},{16.5f,5.f},{16.5f,10.5f},{21.5f,6.f},{21.5f,12.5f}})tube(m,x,y,R-.3f,.6f,6.f,4800);
 // Under the deck.
 if(const auto* d=deckAt(m,Up))deckSupports(m,*d,Ground);
 mesh(m,1,9.f,8.6f,true,Ground,5.f,6.2f);mesh(m,1,8.6f,9.f,false,Ground);
 F(m,model::transformer,4.5f,4.2f,Ground,4.4f,2.4f,2.6f,drS);for(float x:{2.f,7.5f})M(m,model::pwr_step_transformer,x,7.4f,Ground,drN);
 for(float x:{15.5f,19.5f})rack(m,x,2.f,Ground,2);
 for(auto [x,y]:{std::pair{16.f,9.5f},{17.6f,9.5f}})F(m,model::cable_reel,x,y,Ground,.5f,1.f,1.f,0);
 M(m,model::ind_pallets,4.f,20.f,Ground);M(m,model::ind_pallets,19.5f,20.5f,Ground,.2f);M(m,model::mine_barrel,2.f,22.f,Ground);
 M(m,model::home_prep_table,20.5f,16.3f,Ground,drS);M(m,model::store_toolbox,20.2f,16.3f,Ground+.92f,.3f,false);
 for(auto [x,y]:{std::pair{5.f,5.f},{5.f,11.5f},{12.f,8.f},{18.f,6.f},{18.f,12.f}})tube(m,x,y,U,.6f,6.5f,4200);
 tube(m,5.f,19.f,R-.3f,.8f,11.f,4000);tube(m,19.f,19.f,R-.3f,.8f,11.f,4000);wlamp(m,8.f,22.94f,Ground+2.9f,drN,.5f,6.f);
 steelStairs(m);
}
// 188: the gallery (cable trays two tiers deep on both walls, risers, junction cabinets, bulkheads); the north passage to the fan
// house between walls, the battery room off it.
void dressCableGallery(Map& m){
 surfaces(m,SurfacePaintedTeal,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);
 // Something pulled this one into the vent.
 remains(m,12.5f,11.6f,Up,kPi*.75f,4.6f,false,4);struggle(m,12.5f,11.6f,Up,3);blood(m,16.f,9.3f,17.f,10.2f,Up);   // taken into the vent
 for(float z:{Up+2.f,Up+2.6f}){for(auto [a,b]:{std::pair{1.f,10.f},std::pair{14.f,23.f}})cableTray(m,{a,8.45f},{b,8.45f},z);cableTray(m,{1,15.55f},{23,15.55f},z);}
 for(int i=0;i<3;++i){const float o=-.1f+float(i)*.1f;
  for(auto [a,b]:{std::pair{1.f,10.f},std::pair{14.f,23.f}})m.pipes.push_back({{a,8.45f+o},{b,8.45f+o},Up+2.06f,.03f,Up+2.06f,6});
  m.pipes.push_back({{1,15.55f+o},{23,15.55f+o},Up+2.06f,.03f,Up+2.06f,6});}
 for(float x:{2.5f,6.5f,18.5f,21.5f})m.pipes.push_back({{x,8.3f},{x,8.3f},Up+.4f,.05f,roof(m),6});
 for(float x:{4.5f,9.f,13.5f,19.f})m.pipes.push_back({{x,15.7f},{x,15.7f},Up+.4f,.05f,roof(m),6});
 for(float x:{3.5f,20.f})cabinet(m,x,8.45f,Up,drS);for(float x:{7.f,16.f})cabinet(m,x,15.55f,Up,drN);
 M(m,model::mach_wall_box,5.2f,15.68f,Up+1.2f,drN,false);looseLead(m,{5.2f,15.62f,Up+1.35f},{5.5f,15.f,Up},1.4f);
 F(m,model::cable_reel,11.f,14.6f,Up,.5f,1.f,1.f,kPi*.5f);
 ductMouth(m,16.5f,9.2f,Up,true);
 for(auto [x,y,yaw]:{std::tuple{6.f,8.26f,drS},{21.5f,8.26f,drS},{11.f,15.74f,drN},{17.5f,15.74f,drN},{2.5f,15.74f,drN}})wlamp(m,x,y,Up+2.3f,yaw,.7f,7.5f,3400,x>20?.3f:0.f);
 for(auto [x,i,fl]:{std::tuple{3.f,.55f,0.f},{8.f,.25f,.5f},{16.f,.4f,0.f},{21.f,.6f,.15f}})tube(m,x,12.f,roof(m)-.3f,i,7.f,3800,fl);   // one dead, one dying
 // Fire walls between the circuits, staggered: the run is walked as an S and neither end shows from the other.
 P(m,7.7f,8.2f,8.f,12.5f,Up,roof(m));P(m,19.3f,11.4f,19.6f,15.8f,Up,roof(m));
 for(float y:{9.3f,11.f})M(m,model::pwr_switchgear_cabinet,8.45f,y,Up,drE);
 for(float y:{12.4f,14.1f})M(m,model::pwr_switchgear_cabinet,18.85f,y,Up,drW);
 m.lights.push_back(drGlow({8.95f,10.2f},Up+1.9f,.35f,3.f,{1.f,.35f,.2f},2600));
 // Concrete ribs carry the roof, so the run reads as bays: rib, pipe alcove, rib. Covers over the floor trenches, raised a finger.
 for(float x:{4.2f,9.7f,14.6f,22.3f}){for(auto [a,b]:{std::pair{8.2f,8.62f},{15.38f,15.8f}})wall(m,x-.18f,a,x+.18f,b,Up,roof(m),Jamb);
  wall(m,x-.18f,8.62f,x+.18f,15.38f,roof(m)-.42f,roof(m),Jamb);}
 for(float x=1.1f;x<18.6f;x+=1.25f){floorLine(m,x,13.2f,x+1.2f,13.95f,Up,Tread);}
 for(auto [a,b,d]:{std::tuple{4.2f,9.7f,.75f},{9.7f,14.6f,.5f},{14.6f,22.3f,.95f}})for(int k=0;k<3;++k)
  slung(m,{a,10.f+.14f*float(k),roof(m)-.5f},{b,10.3f+.12f*float(k),roof(m)-.5f},d-.13f*float(k),.04f);
 M(m,model::cave_oldcity_rubble,12.f,9.5f,Up,.7f,false);kit::propPose(m,model::mine_ore_cart,12.9f,14.2f,Up-.05f,.5f,0,1.5708f);
 // The fire wall you face from the west door: the circuits come down it to their breakers.
 for(int k=0;k<4;++k)m.pipes.push_back({{7.64f,9.1f+.13f*float(k)},{7.64f,9.1f+.13f*float(k)},Up+1.95f,.04f,roof(m),6});
 M(m,model::mach_wall_box,7.62f,9.3f,Up+1.3f,drW,false);for(float y:{10.4f,11.2f})M(m,model::pwr_breaker_panel_open,7.6f,y,Up+1.05f,drW,false);
 M(m,model::pwr_fire_cabinet,7.6f,12.1f,Up+1.1f,drW,false);
 // The north passage and the battery room.
 wallDoorY(m,1,8,9.8f,10.f,3.6f,4.6f,Up,roof(m),-1);P(m,14.f,1,14.2f,8,Up,roof(m));
 for(float x:{2.6f,4.4f,6.2f,8.f})M(m,model::store_shelf_metal,x,1.35f,Up,drS);
 for(float x=2.f;x<8.6f;x+=.42f)for(float z:{.62f,1.22f})kit::prop(m,(int(x*10)%3)?model::anl_cell_spent:model::anl_cell_charged,x,1.35f,Up+z,0);
 drCounter(m,1.2f,5.4f,1.9f,7.6f,Up);M(m,model::mach_wall_box,1.08f,4.4f,Up+1.3f,drE,false);
 tube(m,5.f,4.5f,roof(m)-.3f,.6f,6.f,3600,.35f);tube(m,12.f,4.f,roof(m)-.3f,.7f,7.f,4000); // Round the crawl duct the bay is solid: nobody gets out of the duct into a room with no door.
 P(m,14.2f,1,16.f,8,Up,roof(m));P(m,17.f,1,23,8,Up,roof(m));P(m,16.f,1,17.f,8,Up+.85f,roof(m));
}
// ---------------------------------------------------------------- ground floor
// 189: the generator hall, two storeys of brick: pilasters, a crane runway on both long walls with its bridge and hook, a service
// walkway along the north wall over the blast door's concrete portal, the generator in its chain-link pen, high-bay lights.
void dressBigArea(Map& m){
 surfaces(m,SurfaceBrick,SurfaceConcrete,SurfaceCorrugated);
 frame(m);const float R=roof(m),G=Ground;
 for(float y:{3.5f,8.5f,15.5f,20.5f}){steelColumn(m,1.3f,y,G,G+7.5f,false);steelColumn(m,22.7f,y,G,G+7.5f,false);}
 for(float x:{1.3f,22.7f}){wall(m,x-.2f,1,x+.2f,23,G+7.5f,G+7.9f,Yellow);}
 wall(m,1.5f,7.7f,22.5f,8.3f,G+7.9f,G+8.5f,Yellow);for(float x:{1.5f,21.9f})wall(m,x,7.4f,x+.6f,8.6f,G+7.9f,G+8.6f,Beam);
 wall(m,11.4f,7.6f,12.6f,8.4f,G+7.45f,G+7.9f,Beam);chain(m,{12.f,8.f,G+7.45f},3.6f);
 // The walkway on the north wall and its ladder.
 wall(m,1,1,23,2.2f,G+4.2f,G+4.32f,Tread);for(float x=1.5f;x<23;x+=3.f)wall(m,x,1,x+.12f,2.2f,G+3.7f,G+4.2f,Beam);
 railing(m,1,2.15f,23,2.25f,G+4.32f);M(m,model::pwr_wall_ladder,3.f,1.05f,G,drS,false);
 // The blast door's portal and what the Investigator's crew left in front of it.
 for(float x:{9.2f,14.f})wall(m,x,1,x+.8f,1.7f,G,G+3.6f,Jamb);wall(m,9.2f,1,14.8f,1.7f,G+3.2f,G+3.6f,Jamb);
 for(float y=1.75f;y<3.8f;y+=.5f){floorLine(m,9.9f,y,10.1f,y+.25f,G,Hazard);floorLine(m,13.9f,y,14.1f,y+.25f,G,Hazard);}
 M(m,model::urb_jersey_barrier,10.f,3.6f,G,.3f);M(m,model::urb_jersey_barrier,14.f,3.6f,G,-.3f);
 M(m,model::store_cement_pallet,13.5f,21.f,G);M(m,model::mine_crate,14.8f,21.5f,G,.15f);M(m,model::ind_pallets,4.f,3.5f,G);
 // The generator pen.
 equipmentPad(m,1.8f,16.6f,8.2f,20.6f,G);M(m,model::pwr_diesel_genset,5.f,18.6f,G+.1f,drS,true,2.2f);
 m.pipes.push_back({{3.5f,18.2f},{3.5f,18.2f},G+2.7f,.2f,R,2});
 mesh(m,1,9.f,15.6f,true,G,5.f,6.2f);mesh(m,15.6f,23,9.f,false,G);
 M(m,model::mach_control_panel,9.35f,18.7f,G,drE);
 for(Vec2 c:{Vec2{8.f,8.5f},Vec2{16.f,8.5f},Vec2{8.f,15.5f},Vec2{16.f,15.5f}})steelColumn(m,c.x,c.y,G,R);
 for(float y:{16.4f,20.5f})F(m,model::storage_tank,21.f,y,G,3.f,1.4f,1.8f,drE);
 ductMouth(m,17.5f,18.f,G,true);ductFlangesY(m,17.5f,19.4f,23.f,G);
 pipeRoute(m,{{1.5f,12.f,R-.6f},{22.5f,12.f,R-.6f}},.16f,3,R);
 for(auto [x,y]:{std::pair{6.f,6.f},{18.f,6.f},{6.f,18.f},{18.f,18.f},{12.f,12.f}})tube(m,x,y,R-.6f,1.15f,15.f,4800);
 for(auto [x,y,yaw]:{std::tuple{1.06f,6.f,drE},{1.06f,18.f,drE},{22.94f,6.f,drW},{22.94f,18.f,drW},{6.f,22.94f,drN},{19.f,22.94f,drN}})wlamp(m,x,y,G+3.3f,yaw,.6f,8.f,3600);
 remains(m,10.f,21.5f,Ground,kPi*.5f,3.f,false,3);struggle(m,10.f,21.5f,Ground,4,false);
}
// 190: the lamp room: four chain-link lamp cages with charging racks, the cross of passages between them, the speaker by the
// north door that will not stop talking.
void dressLampRoom(Map& m){
 surfaces(m,SurfacePaintedMaroon,SurfaceConcrete,SurfaceConcrete);
 frame(m,BothPipes,true,false);const float G=Ground;
 mesh(m,1,9.4f,9.4f,false,G,4.4f,5.6f);mesh(m,1,9.4f,9.4f,true,G);
 mesh(m,1,9.4f,14.6f,false,G,4.4f,5.6f);mesh(m,14.6f,23,9.4f,true,G);
 mesh(m,14.6f,23,9.4f,false,G,18.4f,19.6f);mesh(m,1,9.4f,14.6f,true,G);
 mesh(m,14.6f,23,14.6f,false,G,18.4f,19.6f);mesh(m,14.6f,23,14.6f,true,G);
 for(float y:{4.f,19.f})for(float x:{3.f,7.f,17.f,21.f}){M(m,model::store_shelf_metal,x,y,G,y<12?drS:drN);
  for(int k=-1;k<=1;++k){M(m,model::mine_lantern,x+float(k)*.5f,y,G+1.8f,.4f*float(k),false);}
  m.lights.push_back(drGlow({x,y},G+2.f,.75f,5,{1.f,.85f,.6f},3300));}
 for(float y=2;y<8.6f;y+=.6f){M(m,model::mine_cage_lamp,1.12f,y,G+1.5f,drE,false);M(m,model::mine_cage_lamp,22.88f,y,G+1.5f,drW,false);}
 M(m,model::scrap_server_cabinet,14.2f,4.5f,G,drW);M(m,model::lab_pa_horn,14.2f,4.5f,G+1.12f,drW,false);
 // The issue counter, where a shift queued for its lamps: charging racks back to back inside a ring of counter. It is the
 // brightest thing on the floor and it stands in the crossing, so every way through goes round it.
 drCounter(m,10.6f,10.6f,13.4f,11.1f,G);drCounter(m,10.6f,12.9f,13.4f,13.4f,G);
 for(float y:{11.75f,12.25f})M(m,model::store_shelf_metal,12.f,y,G,y<12?drN:drS);
 for(int k=-3;k<=3;++k)for(float z:{.62f,1.22f,1.8f})if((k*7+int(z*10))%5)M(m,model::mine_lantern,12.f+float(k)*.22f,12.f+(k%2?.2f:-.2f),G+z,.4f*float(k),false);
 m.lights.push_back(drGlow({12.f,11.2f},G+2.2f,.9f,6.f,{1.f,.85f,.6f},3300));m.lights.push_back(drGlow({12.f,12.8f},G+2.2f,.9f,6.f,{1.f,.85f,.6f},3300));
 M(m,model::mine_hard_hat,10.95f,10.85f,G+.9f,.7f,false);M(m,model::mine_hard_hat,13.f,13.15f,G+.9f,2.f,false);
 // Ribs along the outer walls, a trench cover across each way in, and the cart that went over in the rush for the lamps.
 for(float s:{9.6f,14.4f})for(char side:{'N','S','W','E'})if(wallTile(m,side,int(s)))strip(m,side,s-.18f,s+.18f,G,roof(m),.34f,Jamb);
 for(float t=1.2f;t<22.6f;t+=1.25f)if(t<9.3f||t>13.6f){floorLine(m,t,11.65f,t+1.2f,12.35f,G,Tread);}
 for(float o:{0.f,.14f,.27f})slung(m,{6.f,9.5f+o,roof(m)-.45f},{18.f,9.9f+o,roof(m)-.45f},1.05f-o,.04f);
 kit::propPose(m,model::mine_ore_cart,16.6f,10.6f,G-.05f,1.2f,0,1.5708f);M(m,model::cave_oldcity_rubble,7.4f,13.6f,G,1.9f,false);
 for(auto [x,y,t]:{std::tuple{15.6f,11.9f,.3f},{17.f,11.f,2.f},{16.5f,12.5f,1.1f}})kit::propPose(m,model::mine_lantern,x,y,G-.1f,t,0,1.5708f);
 // The pens: lockers, the tally board, the spares.
 for(float x:{2.f,2.86f,3.72f})F(m,model::psx_locker,x,9.03f,G,.64f,.85f,2.42f,kPi*.5f);
 for(float x:{20.3f,21.16f,22.02f})F(m,model::psx_locker,x,14.97f,G,.64f,.85f,2.42f,-kPi*.5f);
 M(m,model::lab_notice_board,7.4f,1.06f,G+1.3f,drS,false);M(m,model::mine_ore_cart,16.6f,7.6f,G,.2f);
 M(m,model::mine_crate,2.2f,16.4f,G,.15f);M(m,model::mine_crate,2.4f,16.4f,G+1.16f,.5f);M(m,model::ind_pallets,7.f,21.4f,G,.1f);
 F(m,model::bench,5.f,14.3f,G,1.86f,.44f,.63f,0);M(m,model::mine_hard_hat,4.6f,14.3f,G+.63f,.4f,false);
 for(Vec2 c:{Vec2{6,6},Vec2{18,6},Vec2{6,18},Vec2{18,18}})steelColumn(m,c.x,c.y,G,roof(m));
 pipeRoute(m,{{1.5f,12.f,roof(m)-.55f},{22.5f,12.f,roof(m)-.55f}},.14f,4,roof(m));
 for(auto [x,y]:{std::pair{12.f,6.5f},{12.f,17.5f},{6.5f,12.f},{17.5f,12.f}})tube(m,x,y,roof(m)-.3f,.45f,6.f,4000);
}
// 191: the locker room on the deck (rows of lockers, benches, wash basins, a dropped ceiling) over the shower and drying room
// at the foot of the stair, where the coveralls hang in rows.
void dressLockerRoom(Map& m){
 surfaces(m,SurfaceClinicTile,SurfaceClinicTile,SurfaceOfficePlaster);
 frame(m,NoPipes,true,false);const float G=Ground,C=G+3.f,R=roof(m);
 dropCeiling(m,1,1,23,11.9f,C);dropCeiling(m,1,11.9f,9.9f,14.9f,C);dropCeiling(m,14.1f,11.9f,23,14.9f,C);
 for(float x=1.6f;x<9.3f;x+=.86f)F(m,model::psx_locker,x,1.33f,G,.64f,.85f,2.42f,-kPi*.5f);
 for(float x=15.2f;x<22.3f;x+=.86f)F(m,model::psx_locker,x,1.33f,G,.64f,.85f,2.42f,-kPi*.5f);
 for(float x=2.f;x<9.2f;x+=.86f){F(m,model::psx_locker,x,6.07f,G,.64f,.85f,2.42f,kPi*.5f);F(m,model::psx_locker,x,6.93f,G,.64f,.85f,2.42f,-kPi*.5f);}
 for(float x=14.8f;x<20.1f;x+=.86f){F(m,model::psx_locker,x,6.07f,G,.64f,.85f,2.42f,kPi*.5f);F(m,model::psx_locker,x,6.93f,G,.64f,.85f,2.42f,-kPi*.5f);}
 for(Vec2 b:{Vec2{5.5f,3.6f},Vec2{18.f,3.6f},Vec2{5.5f,8.6f},Vec2{17.4f,8.6f}})F(m,model::bench,b.x,b.y,G,1.86f,.44f,.63f,0);
 for(float y:{3.4f,4.5f,5.6f})M(m,model::med_scrub_sink,22.7f,y,G,drW);for(float y:{3.9f,5.2f})M(m,model::med_washroom_mirror,22.97f,y,G+1.2f,drW,false,.6f);
 M(m,model::home_hand_dryer,22.9f,2.4f,G+1.2f,drW,false);M(m,model::home_trash_can,22.4f,7.2f,G,0);
 // Where the peeled worker lies: the body, what ran from it, his lunch on the bench.
 M(m,model::med_corpse_supine,21.1f,9.7f,G,drE+.2f,false);blood(m,20.f,8.9f,22.4f,10.7f,G);blood(m,18.6f,9.6f,20.f,10.1f,G);
 M(m,model::store_toolbox,17.9f,8.6f,G+.63f,.3f,false);
 railing(m,1,14.95f,9.9f,15.05f,G);railing(m,14.1f,14.95f,23,15.05f,G);
 for(float x:{3.5f,8.f,16.f,20.5f})for(float y:{4.f,9.5f})troffer(m,x,y,C);troffer(m,12.f,6.f,C);
 // Below: the showers along the south wall, the drying rails to the east, the floor wet.
 for(float x:{2.1f,4.25f,6.4f,8.55f})M(m,model::med_washroom_stall,x,22.2f,Low,drN);
 M(m,model::med_floor_drain,6.f,20.f,Low,0,false);wetBox(m,1,15.2f,23,23,.8f,false);
 for(float y:{18.f,20.6f}){wall(m,15.f,y-.02f,22.5f,y+.02f,Low+2.42f,Low+2.46f,Pale);m.structures.back().solid=false;
  for(float x=15.6f;x<22.2f;x+=1.3f)hungSuit(m,{x,y,Low+2.4f},drN+.15f*(x-18.f));
  for(float x:{15.f,22.46f})m.pipes.push_back({{x,y},{x,y},Low,.03f,Low+2.46f,6});}
 tube(m,5.f,19.f,R-.3f,1.1f,13.f,4400);tube(m,12.f,19.f,R-.3f,.9f,12.f,4400);tube(m,19.f,19.f,R-.3f,1.f,13.f,4400,.2f);
 wlamp(m,1.06f,19.f,Low+2.8f,drE,.75f,8.f);wlamp(m,22.94f,19.f,Low+2.8f,drW,.7f,8.f);
 steelStairs(m);
}
// 192: the robotics hall: three rows of cages under a cable tray each with a power lead dropped into every cage, hazard lines
// round the rows, two bridge cranes on runways along the catwalk edges, high-bay lights, workbenches along the south wall.
void dressRoboticsHall(Map& m){
 surfaces(m,SurfacePaintedTeal,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);const float G=Ground,R=roof(m);
 for(int r=0;r<3;++r){const float y=6.f+float(r)*5.f;
  for(auto [x1,y1,x2,y2]:{std::tuple{4.55f,y-.5f,17.65f,y-.42f},{4.55f,y+2.6f,17.65f,y+2.68f},{4.55f,y-.42f,4.63f,y+2.6f},{17.57f,y-.42f,17.65f,y+2.6f}}){floorLine(m,x1,y1,x2,y2,G,Hazard);m.structures.back().solid=false;}
  cableTray(m,{4.6f,y+1.f},{17.6f,y+1.f},G+3.4f);
  for(int c=0;c<4;++c){const float x=5.f+float(c)*3.5f;
   equipmentPad(m,x+.2f,y+.2f,x+2.2f,y+1.8f,G);
   if(c==1||c==3){looseLead(m,{x+1.2f,y+1.f,G+3.36f},{x+1.5f,y+1.2f,G+.2f},3.6f,7,false,.018f);continue;}
   // An occupied cage: round bars inside the mesh at the back and one side, a lamp low behind the unit that throws them and
   // it across the floor, and the feed slung from the tray to the post behind its back.
   for(float bx=x+.25f;bx<x+2.2f;bx+=.28f)m.pipes.push_back({{bx,y+.1f},{bx,y+.1f},G+.1f,.018f,G+2.55f,12});
   const float side=c==0?x+2.28f:x+.12f;for(float by=y+.3f;by<y+1.9f;by+=.28f)m.pipes.push_back({{side,by},{side,by},G+.1f,.018f,G+2.55f,12});
   slung(m,{x+1.2f,y+1.f,G+3.4f},{x+1.05f,y+.16f,G+1.7f},.12f,.03f);slung(m,{x+.5f,y+1.f,G+3.4f},{x+1.35f,y+.16f,G+1.55f},.35f,.024f);
   auto fault=drGlow({x+1.2f,y+.45f},G+2.35f,(r+c/2)%2?.55f:.8f,6.f,(r+c/2)%2?Point3{1.f,.16f,.08f}:Point3{1.f,.6f,.22f},3000);fault.flicker=.25f+.15f*float((r*2+c)%3);fault.shadows=true;m.lights.push_back(fault);}}
 for(float x:{3.15f,20.85f})wall(m,x-.15f,3,x+.15f,22,G+9.6f,G+9.9f,Beam);
 for(float y:{8.5f,17.5f}){wall(m,3,y-.3f,21,y+.3f,G+9.9f,G+10.4f,Yellow);wall(m,11.5f,y-.4f,12.5f,y+.4f,G+9.5f,G+9.9f,Beam);chain(m,{12.f,y,G+9.5f},2.8f);}
 // The repair line along the south wall, either side of the door: a unit on its stand, the arm that works on it, the bench.
 for(auto [x,arm]:{std::pair{4.9f,6.5f},{8.9f,7.4f},{15.6f,17.1f},{19.2f,18.1f}}){(void)arm;
  equipmentPad(m,x-.7f,21.3f,x+.7f,22.7f,G);M(m,model::xrk_stand,x,22.f,G+.1f,drN);}
 for(float x:{6.9f,17.4f}){robotArm(m,x,22.2f,G,x<12?kPi*.5f:-kPi*.5f,.15f);M(m,model::store_toolbox,x,21.4f,G,.4f,false);}
 floorLine(m,3.6f,21.f,10.f,21.1f,G,Hazard);floorLine(m,14.f,21.f,20.2f,21.1f,G,Hazard);
 // Lifted off the line and left on the crane: one over the door, one in pieces.
 M(m,model::xrk_hung,12.f,17.5f+2.1f,G+1.35f,drN,false);chain(m,{12.f,19.6f,G+9.5f},6.1f);
 M(m,model::xrk_drone,12.2f,14.4f,G+4.2f,drE,false);chain(m,{12.2f,14.4f,G+9.5f},2.8f);
 sparkShower(m,{12.2f,14.2f},G+5.3f,{.2f,-.3f,-.2f},3.5f,30);sparkShower(m,{12.1f,19.5f},G+2.7f,{-.3f,-.2f,.1f},6.f,22);
 slung(m,{9.f,14.4f,G+9.f},{12.1f,14.4f,G+5.9f},1.6f);slung(m,{15.5f,15.f,G+9.f},{12.3f,14.5f,G+5.6f},2.2f,.028f);
 {auto red=drGlow({12.2f,13.9f},G+5.f,.9f,7.f,{1.f,.22f,.1f},2600);red.flicker=.5f;m.lights.push_back(red);}
 for(float x:{6.2f,13.2f})M(m,model::dress_scrap_metal,x,14.2f,G,x,false);
 for(float x:{4.5f,7.5f,15.5f})M(m,model::store_hanging_shelf,x,22.83f,G+1.5f,drN,false);
 for(Vec2 c:{Vec2{22.3f,21.2f},Vec2{21.5f,22.3f}})M(m,model::mine_crate,c.x,c.y,G,.2f);
 if(const auto* d=deckAt(m,Up))deckHangers(m,*d,R);
 for(float x:{6.2f,12.f,17.8f})for(float y:{8.5f,13.5f,18.5f})tube(m,x,y,G+9.3f,1.4f,14.f,4600);
 for(int r=0;r<3;++r)for(float x:{7.5f,14.5f})tube(m,x,6.f+float(r)*5.f+1.f,G+3.25f,.6f,6.f,4800,0,false);
 for(auto [x,y]:{std::pair{1.5f,6.f},{1.5f,13.f},{1.5f,19.f},{22.5f,6.f},{22.5f,19.f},{7.f,1.5f},{15.f,1.5f}})tube(m,x,y,Up-.25f,.5f,6.f,4000,0,false);
 for(auto [x,y]:{std::pair{1.5f,9.f},{22.5f,9.f},{12.f,1.5f}})tube(m,x,y,R-.3f,.5f,6.f,4200,0,false);
 steelStairs(m);
 remains(m,22.2f,19.5f,Ground,kPi,2.5f,false,2);remains(m,3.2f,13.5f,Ground,0,0,false,4);
}
// 193: the compressors on the deck, their receivers and air headers; a glazed booth in the east corner to shout in; below, the
// condensate pit with the dewatering pump.
void dressCompressorRoom(Map& m){
 surfaces(m,SurfacePressure,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);const float G=Ground,R=roof(m);
 for(float x:{6.f,12.f,18.f}){equipmentPad(m,x-2.1f,2.f,x+2.1f,4.6f,G);M(m,model::ind_generator,x,3.3f,G+.1f,drS,true,1.1f);
  vessel(m,{x-1.2f,7.2f},.55f,G,G+2.6f,1);m.pipes.push_back({{x-1.2f,4.1f},{x-1.2f,6.6f},G+1.5f,.07f,G+1.5f,3});
  m.pipes.push_back({{x-1.2f,7.2f},{x-1.2f,7.2f},G+2.6f,.07f,R-1.f,3});}
 pipeRoute(m,{{1.5f,7.2f,R-1.f},{22.5f,7.2f,R-1.f}},.1f,3,R);
 pipeRoute(m,{{1.5f,12.f,R-.55f},{22.5f,12.f,R-.55f}},.12f,3,R);
 // The booth.
 drGlaze(m,16.5f,8.4f,23,8.6f,G,R);drGlaze(m,16.4f,8.6f,16.6f,11.6f,G,R);doorwayY(m,11.6f,12.8f,16.4f,16.6f,G,R);
 P(m,16.4f,12.8f,16.6f,13.8f,G,R);P(m,16.4f,13.8f,23,14.f,G,R);dropCeiling(m,16.6f,8.6f,23,13.8f,G+2.7f);
 for(float x:{18.4f,20.05f})console(m,x,9.05f,G,drS);chair(m,18.6f,10.1f,G,.2f);
 M(m,model::pwr_control_cabinet,22.75f,12.f,G,drW);M(m,model::mine_hard_hat,20.f,9.05f,G+1.1f,.5f,false);
 troffer(m,19.8f,11.2f,G+2.7f,.5f);
 railing(m,1,15.95f,9.9f,16.05f,G);railing(m,14.1f,15.95f,23,16.05f,G);
 for(auto [x,y]:{std::pair{3.5f,6.5f},{9.f,6.5f},{14.5f,6.5f},{9.f,11.5f},{4.f,12.5f},{12.f,1.8f}})tube(m,x,y,R-.3f,.65f,6.5f,4400);
 // The pit below.
 M(m,model::mine_dewatering_pump,5.f,21.f,Low,drS);F(m,model::drum,16.2f,22.f,Low,.6f,.6f,.9f,0);F(m,model::drum,17.f,22.3f,Low,.6f,.6f,.9f,0);
 // The air receivers: three tanks rising out of the pit past the rail, piped back to the compressors above.
 for(auto [x,y,r]:{std::tuple{3.1f,18.4f,1.05f},{21.2f,18.3f,1.05f},{21.2f,21.4f,1.05f}}){
  vessel(m,{x,y},r,Low,G+1.9f,1);m.pipes.push_back({{x,y},{x,y},G+1.9f,.1f,R-1.f,3});m.pipes.push_back({{x,y},{x,14.6f},R-1.f,.1f,R-1.f,3});
  M(m,model::lab_pressure_gauge,x+(x<12?r+.03f:-r-.03f),y,Low+1.6f,x<12?drE:drW,false);}
 m.lights.push_back(drGlow({4.6f,18.4f},Low+1.8f,.4f,3.5f,{1.f,.3f,.15f},2600));
 for(float x:{6.5f,8.2f})M(m,model::pwr_switchgear_cabinet,x,16.7f,Low,drS);M(m,model::pwr_circulation_pump,16.f,17.f,Low,drS);
 for(float x:{3.f,7.f,17.f,21.f})m.pipes.push_back({{x,16.4f},{x,16.4f},Low+.6f,.06f,G-.25f,3});
 pipeRoute(m,{{2.5f,16.6f,Low+.6f},{21.5f,16.6f,Low+.6f}},.08f,3,G-.3f);
 wetBox(m,1,16.2f,23,23,.9f,true);
 tube(m,5.f,19.5f,R-.3f,1.1f,13.f,4000);tube(m,12.f,19.5f,R-.3f,.9f,12.f,4000);tube(m,19.f,19.5f,R-.3f,1.f,13.f,4000);
 wlamp(m,1.06f,20.f,Low+2.8f,drE,.75f,8.f);wlamp(m,22.94f,20.f,Low+2.8f,drW,.75f,8.f);
 steelStairs(m);
 remains(m,18.f,19.5f,Low,-kPi*.5f,2.f,false,3);struggle(m,18.f,19.5f,Low,5);
}
// 194: the stores: a T of passages from the three doors, chain-link cages of shelving either side, and the south cage behind its
// issue counter, where the escape duct starts.
void dressPartsStore(Map& m){
 surfaces(m,SurfacePaintedGreen,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);const float G=Ground,R=roof(m);
 mesh(m,1,9.6f,9.6f,false,G,7.4f,8.6f);mesh(m,1,9.6f,9.6f,true,G);
 mesh(m,1,9.6f,14.4f,false,G,7.4f,8.6f);mesh(m,14.4f,23,9.6f,true,G);
 mesh(m,1,9.6f,14.4f,true,G,3.f,4.2f);mesh(m,14.4f,23,14.4f,true,G,16.f,17.2f);
 drCounter(m,9.6f,14.1f,14.4f,14.7f,G);
 // Shelving: rows in the north cages, rows and the stock cage in the south one.
 for(float x0:{1.f,14.4f})for(float dx:{1.5f,3.6f,5.7f}){const float x=x0+dx+.15f;
  M(m,model::mine_shelving,x,1.32f,G,drS);M(m,model::mine_shelving,x,4.3f,G,drN);M(m,model::mine_shelving,x,4.86f,G,drS);}
 for(float x:{8.f,10.1f,12.2f,14.3f,16.4f,18.5f}){M(m,model::mine_shelving,x,18.7f,G,drN);M(m,model::mine_shelving,x,19.26f,G,drS);}
 for(float x:{8.f,10.1f,12.2f,14.3f})M(m,model::mine_shelving,x,22.7f,G,drN);
 F(m,model::stock_cage,20.6f,22.4f,G,2.4f,1.f,1.1f,drN);
 for(float y:{3.f,5.5f})M(m,model::store_shelf_tall,22.75f,y,G,drW);
 int k=0;for(float x0:{2.65f,4.75f,6.85f,16.05f,18.15f,20.25f})for(float y:{1.32f,4.86f}){++k;if(k%3==0)continue;
  kit::prop(m,k%2?model::prop_cardboard_box:model::store_wooden_crate,x0+(k%2?-.4f:.4f),y,G+.02f,float(k));}
 M(m,model::fur_desk_worn,3.2f,21.6f,G,drN);chair(m,3.2f,20.5f,G,kPi);M(m,model::lab_data_terminal,3.f,21.8f,G+.89f,drS,false,.8f);
 M(m,model::lab_data_terminal,13.4f,14.4f,G+.9f,drS,false,.7f);
 M(m,model::pwr_vent_grille,6.4f,17.6f,G,drW+.3f,false);
 ductMouth(m,6.f,16.5f,G,false);ductFlangesX(m,16.5f,1.2f,5.6f,G);
 for(auto [x,y]:{std::pair{12.f,12.f},{5.f,12.f},{19.f,12.f},{12.f,5.f},{5.f,5.f},{19.f,5.f},{6.f,19.5f},{12.f,21.f},{18.f,21.f}})tube(m,x,y,R-.3f,.55f,6.f,4200);
}
// 195: the test bay: an observation room behind glass along the north, the trial floor below it (the chair under its lamp, the
// cart, the instruments on stands, the suits hung for the imitation trials), stores east of the duct.
void dressTestBay(Map& m){
 surfaces(m,SurfaceLabPanel,SurfaceClinicTile,SurfaceLabPanel);
 frame(m,NoPipes,true,false);const float G=Ground,R=roof(m),C=G+2.7f;
 drGlaze(m,1,6.4f,8.4f,6.6f,G,R);drGlaze(m,9.6f,6.4f,16.8f,6.6f,G,R);
 for(float x:{8.4f,9.5f})wall(m,x,6.4f,x+.1f,6.6f,G,R,Pale);swingDoor(m,8.5f,9.5f,6.5f,G,R,1);
 P(m,16.8f,1,17.f,6.6f,G,R);
 dropCeiling(m,1,1,16.8f,6.4f,C);troffer(m,4.f,3.5f,C);troffer(m,13.f,3.5f,C);
 for(float x:{3.3f,4.95f,6.6f,12.5f,14.15f})console(m,x,5.9f,G,drN);
 for(auto [x,t]:{std::pair{4.1f,kPi+.2f},{6.f,kPi-.3f},{13.3f,kPi}})chair(m,x,4.8f,G,t);
 M(m,model::med_nurse_desk,12.f,2.f,G,drS);M(m,model::lab_instrument_terminal,12.f,2.f,G+.81f,drS,false);chair(m,12.f,2.9f,G,0);
 M(m,model::lab_specimen_cabinet,1.7f,2.5f,G,drE);
 // The trial floor.
 const Vec2 s{8.5f,14.5f};
 for(auto [x1,y1,x2,y2]:{std::tuple{s.x-2.f,s.y-2.f,s.x+2.f,s.y-1.9f},{s.x-2.f,s.y+1.9f,s.x+2.f,s.y+2.f},{s.x-2.f,s.y-1.9f,s.x-1.9f,s.y+1.9f},{s.x+1.9f,s.y-1.9f,s.x+2.f,s.y+1.9f}}){floorLine(m,x1,y1,x2,y2,G,Hazard);m.structures.back().solid=false;}
 M(m,model::lab_boardroom_chair,s.x,s.y,G,drN);M(m,model::med_floor_drain,s.x,s.y+1.2f,G,0,false);
 M(m,model::med_crash_cart,s.x-1.5f,s.y-.6f,G,drE);M(m,model::med_vitals_monitor,s.x-1.5f,s.y-.6f,G+1.f,drE,false);
 for(float a:{0.f,2.1f,4.2f})m.pipes.push_back({{s.x+2.6f+.25f*std::cos(a),s.y+.25f*std::sin(a)},{s.x+2.6f,s.y},G,.02f,G+1.4f,6});
 M(m,model::lab_scope_monitor,s.x+2.6f,s.y,G+1.4f,drW,false);
 F(m,model::clinic_ceiling_lamp_1,s.x,s.y,R-.17f,1.05f,1.04f,.16f,0,false);tube(m,s.x,s.y,R-.3f,1.1f,7.f,5600);
 M(m,model::lab_specimen_cabinet,1.42f,9.f,G,drE);M(m,model::lab_analyzer_cabinet,2.2f,19.f,G,drE);
 wall(m,11.5f,20.48f,15.5f,20.52f,G+2.42f,G+2.46f,Pale);m.structures.back().solid=false;for(float x:{11.6f,15.4f})m.pipes.push_back({{x,20.5f},{x,20.5f},G+2.44f,.02f,R,6});
 for(float x:{12.4f,13.6f,14.8f})hungSuit(m,{x,20.5f,G+2.4f},drN+.1f*(x-13.6f));
 M(m,model::med_wheelchair,4.f,21.f,G,.6f);M(m,model::med_ward_bed_tossed,13.f,9.5f,G,.2f);
 for(auto [x,y,fl]:{std::tuple{4.f,10.f,0.f},{13.f,13.5f,.4f},{4.f,20.f,0.f},{13.f,18.5f,0.f}})tube(m,x,y,R-.3f,.4f,6.f,5200,fl);
 pipeRoute(m,{{1.5f,11.f,R-.6f},{15.5f,11.f,R-.6f}},.1f,4,R);
 // East of the duct.
 for(Vec2 c:{Vec2{20.5f,3.f},Vec2{21.f,6.5f}})M(m,model::mine_crate,c.x,c.y,G,c.y);M(m,model::ind_pallets,20.5f,20.5f,G,.2f);
 ductFlangesY(m,17.5f,1.f,15.5f,G,2.f);ductFlangesX(m,16.5f,18.8f,23.f,G,2.f);
 tube(m,20.5f,6.f,R-.3f,.45f,6.f,4200);tube(m,20.5f,19.5f,R-.3f,.45f,6.f,4200);
}
// ---------------------------------------------------------------- basement
// 196: the pump room: four pump skids on their headers, columns, motor control cabinets, the sump kerb in the middle, the floor
// wet; lit low by bulkheads on the walls.
void dressPumpRoom(Map& m){
 surfaces(m,SurfaceConcrete,SurfaceStone,SurfaceConcrete);
 frame(m,NoPipes);const float R=roof(m),z=R-.7f;
 for(Vec2 c:{Vec2{4,4},Vec2{20,4},Vec2{4,20},Vec2{20,20}}){
  const P3 out=pumpSkid(m,c,Low,c.x<12?0.f:kPi,z);const float header=c.y<12?1.8f:22.2f;
  m.pipes.push_back({{out.x,out.y},{out.x,header},z,.11f,z,3});}
 for(float y:{1.8f,22.2f})pipeRoute(m,{{1.5f,y,z},{22.5f,y,z}},.16f,3,R);
 gateValve(m,{12.f,1.8f,z},{1,0},.16f,Low);gateValve(m,{12.f,22.2f,z},{1,0},.16f,Low,-1);
 for(Vec2 c:{Vec2{8,8},Vec2{16,8},Vec2{8,16},Vec2{16,16}})steelColumn(m,c.x,c.y,Low,R);
 pipeRoute(m,{{1.5f,12.f,R-1.1f},{22.5f,12.f,R-1.1f}},.22f,1,R);
 for(float y:{6.f,7.f})cabinet(m,1.25f,y,Low,drE);for(float y:{17.f,18.f})cabinet(m,22.75f,y,Low,drW);
 wall(m,10.5f,10.5f,13.5f,13.5f,Low,Low+.25f,Jamb);wetBox(m,10.7f,10.7f,13.3f,13.3f,1.f,true);
 railing(m,10.5f,10.45f,13.5f,10.55f,Low+.25f);railing(m,10.5f,13.45f,13.5f,13.55f,Low+.25f);railing(m,10.45f,10.55f,10.55f,13.45f,Low+.25f);
 for(auto [x,y,yaw]:{std::tuple{1.06f,4.f,drE},{1.06f,19.f,drE},{22.94f,5.f,drW},{22.94f,20.f,drW},{6.f,1.06f,drS},{18.f,1.06f,drS},{6.f,22.94f,drN},{18.f,22.94f,drN}})wlamp(m,x,y,Low+2.5f,yaw,.5f,7.f,3400,x>20&&y<10?.4f:0.f);
 tube(m,12.f,12.f,R-.3f,.5f,7.f,4000);
 remains(m,6.f,6.f,Low,0,0,false,4);
}
// 197: the meat hall. A tiled wall with two doorways screens the rail room (north) where the coveralls hang like skins and the
// bare chains swing; south of it the butchery bench, the drain, the nest. Barely lit.
void dressMeatHall(Map& m){
 surfaces(m,SurfacePressure,SurfaceClinicTile,SurfaceConcrete);
 frame(m,BothPipes,true,false);const float R=roof(m),H=R-.55f;
 // The canteen's butchery, worked in one direction: carcasses rolled in on the rail from the cold store (west), hung and bled
 // in the north hall, scalded in the tank, cut on the line. It kept the line running. It changed what hangs on it.
 P(m,1,9.6f,5,9.8f,Low,R);P(m,7,9.6f,17,9.8f,Low,R);P(m,19,9.6f,23,9.8f,Low,R);
 wall(m,17.f,9.6f,19.f,9.8f,Low+2.3f,R,3);for(float x:{5.f,6.94f,17.f,18.94f})wall(m,x,9.56f,x+.06f,9.84f,Low,Low+2.3f,Pale);   // (the west way is open to the roof: the rail runs through it)
 hangRail(m,1,12,6,12,H);hangRail(m,6,4,6,15,H);hangRail(m,3,4,21,4,H);hangRail(m,3,7,21,7,H);hangRail(m,21,4,21,7,H);hangRail(m,3,4,3,7,H);hangRail(m,6,15,20,15,H);
 // The hanging hall: two lines of them, close enough to have to push between. Blood only under the fresh ones.
 for(auto [x,y,drop,turn,fresh]:{std::tuple{3.6f,4.f,2.3f,.4f,1.1f},{5.1f,4.f,2.05f,-.9f,0.f},{7.3f,4.f,2.45f,2.6f,.6f},{8.f,4.f,2.2f,.3f,0.f},{11.1f,4.f,2.2f,-2.2f,0.f},{12.35f,4.f,2.4f,.7f,.9f},{15.6f,4.f,2.1f,1.9f,0.f},{16.9f,4.f,2.38f,1.3f,1.4f},{19.6f,4.f,2.15f,-.3f,.35f},
   {4.4f,7.f,2.2f,1.2f,0.f},{8.8f,7.f,2.4f,-1.4f,.8f},{9.7f,7.f,2.1f,2.2f,0.f},{13.4f,7.f,2.35f,.1f,.5f},{16.2f,7.f,2.15f,-2.7f,0.f},{20.1f,7.f,2.3f,.9f,0.f}}){
  hungSuit(m,{x,y,Low+drop},kPi+turn);m.pipes.push_back({{x,y},{x,y},Low+drop,.012f,H,6});
  if(fresh>0)blood(m,x-.3f*fresh,y-.31f,x+.42f*fresh,y+.3f,Low);}
 for(auto [x,y,len]:{std::tuple{6.3f,7.f,1.1f},{11.9f,7.f,1.4f},{18.f,4.f,1.f},{2.2f,12.f,1.2f},{4.f,12.f,.8f},{16.6f,15.f,1.3f},{18.9f,15.f,.9f},{3.f,5.2f,1.7f},{7.9f,7.f,1.9f},{10.4f,4.f,1.2f},{14.4f,4.f,1.8f},{14.9f,7.f,1.5f},{21.f,5.6f,1.6f},{6.f,8.6f,1.f},{6.f,10.9f,1.5f},{8.f,15.f,1.4f},{12.f,15.f,1.8f},{14.4f,15.f,1.1f}})chain(m,{x,y,H},len);
 for(float y:{4.f,7.f}){floorLine(m,3.f,y+.42f,21.f,y+.6f,Low,DarkSteel);m.structures.back().solid=false;}   // the blood gutters
 M(m,model::med_floor_drain,12.f,5.5f,Low,0,false);M(m,model::med_floor_drain,18.f,5.5f,Low,0,false);
 for(float x:{1.7f,22.3f})M(m,model::store_barrel_rusty,x,2.2f,Low,x);M(m,model::store_barrel_rusty,2.5f,1.7f,Low,.8f);
 // The scalding tank under its hood, across the way from door to door: you go round it, close along either side.
 wall(m,9.7f,11.1f,14.3f,12.9f,Low,Low+1.05f,Steel);wall(m,9.6f,11.f,9.75f,13.f,Low,R,Pale);wall(m,14.25f,11.f,14.4f,13.f,Low,R,Pale);
 wall(m,9.75f,11.f,14.25f,13.f,Low+2.35f,R,DarkSteel);floorLine(m,9.9f,11.3f,14.1f,12.7f,Low+1.05f,Blood);
 tube(m,12.f,12.f,Low+2.2f,.6f,4.5f,5400,.2f);pipeRoute(m,{{14.6f,12.f,Low+.4f},{16.2f,12.f,Low+.4f}},.06f,3,R);
 // The cutting line, under its own run of rail, either side of the way south.
 for(float x:{4.9f,6.7f,8.5f,16.4f,18.2f})M(m,model::home_prep_table,x,15.95f,Low,drN);
 M(m,model::hor_butcher_knife,6.4f,15.85f,Low+.92f,.6f,false);M(m,model::hor_saw_blade,16.1f,15.9f,Low+.92f,.4f,false);M(m,model::mine_tray,8.5f,15.9f,Low+.92f,.3f,false);
 M(m,model::hor_meat,8.6f,15.85f,Low+.94f,.8f,false);M(m,model::hor_meat,18.4f,16.1f,Low+.92f,2.f,false);M(m,model::hor_meat,5.1f,16.1f,Low+.92f,-.6f,false);
 M(m,model::med_autopsy_table,20.8f,14.6f,Low,drE);blood(m,19.9f,13.2f,21.9f,16.1f,Low);
 for(float x:{5.4f,8.1f,17.f})blood(m,x,16.5f,x+.9f,17.1f,Low);
 // The wash wall, across the south door: boots and hands before you came in. What lives here stands behind it.
 P(m,9.6f,18.4f,12.5f,18.6f,Low,R);for(float x:{10.1f,10.9f,11.7f})M(m,model::med_scrub_sink,x,18.1f,Low,drN);
 P(m,16.6f,18.4f,20.4f,18.6f,Low,R);for(float x:{17.3f,18.16f,19.02f})F(m,model::psx_locker,x,18.95f,Low,.64f,.85f,2.42f,-kPi*.5f);
 M(m,model::store_barrel_rusty,3.f,21.5f,Low);M(m,model::store_barrel_rusty,3.8f,22.2f,Low,.5f);M(m,model::ind_pallets,5.5f,20.6f,Low,.15f);
 // Someone slept here.
 M(m,model::scrap_bedroll,20.4f,21.4f,Low,drE,false);M(m,model::dress_garbage_bag,22.2f,20.3f,Low,.5f,false);
 // Half the fittings are dead: one over each end of the hanging hall, one over the west of the line. Its corner (14,20) has none.
 tube(m,5.f,5.5f,R-.3f,.7f,8.f,2800,.2f);tube(m,17.5f,5.5f,R-.3f,.6f,8.f,2700,.5f);tube(m,7.f,16.6f,R-.3f,.8f,7.f,3000,.15f);
 wlamp(m,22.94f,15.f,Low+2.5f,drW,.45f,6.f,2900,.3f);wlamp(m,1.06f,17.f,Low+2.5f,drE,.45f,6.f,2900);
 remains(m,4.f,13.4f,Low,kPi*.5f,2.f,false,4);
}
// 198: the cold store: an insulated room behind a steel-framed opening hung with strip curtain (shelving, the hooks, the recorder
// on its crate), the anteroom with the fridges, the condenser and a forklift.
void dressColdStore(Map& m){
 surfaces(m,SurfaceLabPanel,SurfaceConcrete,SurfaceLabPanel);
 frame(m,BothPipes,true,false);const float R=roof(m);
 for(float y:{9.84f,14.f})wall(m,7.9f,y,8.3f,y+.16f,Low,Low+3.f,Pale);wall(m,7.9f,9.84f,8.3f,14.16f,Low+2.9f,Low+3.05f,Pale);
 for(float y=10.1f;y<14.f;y+=.3f){wall(m,8.08f,y,8.12f,y+.22f,Low+.35f,Low+2.9f,17);m.structures.back().solid=false;}
 for(float x:{3.f,5.f}){M(m,model::store_shelf_metal,x,3.4f,Low,drS);M(m,model::store_shelf_metal,x,19.6f,Low,drN);}
 for(float y:{7.f,16.f})M(m,model::store_shelf_metal,1.35f,y,Low,drE);
 M(m,model::mine_crate,4.f,5.2f,Low);M(m,model::dress_radio,4.f,5.f,Low+1.16f,drS,false);
 for(float y:{8.f,12.f,16.f})chain(m,{3.f,y,R-.1f},1.6f);
 hungSuit(m,{5.5f,12.f,Low+2.2f},drE);m.pipes.push_back({{5.5f,12.f},{5.5f,12.f},Low+2.2f,.012f,R-.1f,6});
 wetBox(m,1,1,8,23,.5f,false);
 M(m,model::med_supply_cabinet,22.6f,6.f,Low,drW);for(float y:{17.f,17.8f})M(m,model::home_fridge,22.6f,y,Low,drW);
 M(m,model::store_box_stack,20.f,22.3f,Low,.2f);M(m,model::pwr_duct_fan_unit,22.5f,3.f,Low,drW);
 M(m,model::mine_depot_forklift,15.f,4.2f,Low,drN+.1f);M(m,model::ind_pallets,16.f,20.f,Low,.15f);
 tube(m,4.5f,6.f,R-.3f,.45f,6.f,6500,.1f);tube(m,4.5f,18.f,R-.3f,.4f,6.f,6500);
 tube(m,15.f,7.f,R-.3f,.55f,7.f,4200);tube(m,15.f,17.f,R-.3f,.55f,7.f,4200);
 remains(m,12.f,12.f,Low,0,0,false,5);
}
// 199: the crusher hall: the crusher fed by a belt from the east, the railed sump in front of it, scrap in the bays, D4's dock in
// its own alcove in the north-east.
void dressScrapCrusher(Map& m){
 surfaces(m,SurfaceConcrete,SurfaceConcrete,SurfaceCorrugated);
 frame(m);const float R=roof(m);
 wall(m,4,6,12,12,Low,Low+1.1f,DarkSteel);wall(m,4.3f,6.4f,7.7f,11.6f,Low+1.1f,Low+2.7f,Rust);wall(m,8.3f,6.4f,11.7f,11.6f,Low+1.1f,Low+2.7f,Rust);
 wall(m,4,6,12,6.25f,Low+2.7f,Low+2.9f,Hazard);wall(m,4,11.75f,12,12,Low+2.7f,Low+2.9f,Hazard);
 wall(m,4,6,4.25f,12,Low+2.7f,Low+2.9f,Hazard);wall(m,11.75f,6,12,12,Low+2.7f,Low+2.9f,Hazard);
 M(m,model::mach_generator,8.f,5.3f,Low,drS);
 beltConveyor(m,12.f,16.5f,8.5f,Low+3.f,R);
 railing(m,4,17.95f,12,18.05f,Low);railing(m,3.95f,13.f,4.05f,18.f,Low);railing(m,11.95f,13.f,12.05f,18.f,Low);
 M(m,model::scrap_trash_heap,2.f,16.f,Low,drS);M(m,model::mine_muck_pile,14.f,16.f,Low,.4f,false);
 for(Vec2 s:{Vec2{13.f,7.f},Vec2{13.6f,12.6f},Vec2{3.2f,13.2f},Vec2{16.f,9.f}})M(m,model::dress_scrap_metal,s.x,s.y,Low,s.x,false);
 M(m,model::mine_ore_cart,20.f,18.f,Low,.3f);M(m,model::pwr_sheet_steel_stack,15.5f,21.f,Low,drE);
 // D4's alcove: the lift station on its pad, scorched, its feed torn out.
 P(m,16.8f,1,17.f,7.5f,Low,R);P(m,17.f,7.3f,19.f,7.5f,Low,R);
 equipmentPad(m,17.8f,2.8f,21.2f,5.2f,Low);M(m,model::pwr_lift_station,19.5f,4.f,Low+.1f,drS);
 floorLine(m,18.3f,4.9f,20.7f,5.6f,Low+.1f,DarkSteel);looseLead(m,{19.5f,3.f,Low+1.9f},{19.9f,5.8f,Low},2.6f);
 pipeRoute(m,{{1.5f,14.5f,R-.6f},{22.5f,14.5f,R-.6f}},.12f,4,R);
 tube(m,8.f,9.f,R-.3f,1.1f,9.f,3600);tube(m,14.f,14.f,R-.3f,.8f,8.f,4000);tube(m,20.f,12.f,R-.3f,.75f,8.f,4000);
 tube(m,20.f,4.f,R-.3f,.65f,6.f,3800,.3f);tube(m,8.f,20.5f,R-.3f,.7f,8.f,3600,.2f);tube(m,19.f,20.f,R-.3f,.6f,7.f,3800);tube(m,2.5f,9.f,R-.3f,.5f,6.f,3600);
 remains(m,15.f,11.6f,Low,-2.2f,3.f);struggle(m,15.f,11.6f,Low,6);
}
// 200-201: the service tunnel's L: painted plinth along both faces, ribs, pipes, bulkheads.
void dressServiceTunnel(Map& m){
 surfaces(m,SurfaceConcrete,SurfaceConcrete,SurfaceConcrete);const float R=roof(m);
 drDado(m,9.96f,0,10,10,Low);drDado(m,14,0,14.04f,14,Low);drDado(m,0,9.96f,10,10,Low);drDado(m,0,14,14,14.04f,Low);
 tunnelRibs(m,10,14,Low,R,1.5f,9.5f,4);
 m.pipes.push_back({{10.4f,0},{10.4f,10.4f},Low+2.5f,.12f,Low+2.5f,3});m.pipes.push_back({{0,10.4f},{10.4f,10.4f},Low+2.5f,.12f,Low+2.5f,3});
 m.pipes.push_back({{13.6f,0},{13.6f,13.6f},Low+2.3f,.08f,Low+2.3f,4});m.pipes.push_back({{0,13.6f},{13.6f,13.6f},Low+2.3f,.08f,Low+2.3f,4});
 wetBox(m,10.5f,3,13.5f,8,.7f,false);
 for(auto [x,y,yaw]:{std::tuple{13.94f,4.f,drW},{10.06f,9.f,drE},{5.f,13.94f,drN},{12.f,13.94f,drN}})wlamp(m,x,y,Low+2.6f,yaw,.45f,6.5f,3400,x<6?.35f:0.f);
}
void dressChapter3Passage(Map& m){
 surfaces(m,SurfaceConcrete,SurfaceConcrete,SurfaceConcrete);const float R=roof(m);
 drDado(m,9.96f,2,10,24,Ground);drDado(m,14,2,14.04f,24,Ground);
 tunnelRibs(m,10,14,Ground,R,9,23,4);
 for(float y:{3.f,5.5f,8.f})F(m,model::mine_timber_set,12.f,y,Ground,4.f,.27f,3.3f,drS,false);
 M(m,model::mine_rail_straight,12.f,6.3f,Ground,0,false);M(m,model::mine_rail_straight,12.f,14.6f,Ground,0,false);
 F(m,model::mine_rail_straight,12.f,21.35f,Ground,1.8f,5.2f,.1f,0,false);
 F(m,model::mine_board_barricade,12.f,2.15f,Ground,3.9f,.2f,3.3f,drS);
 m.pipes.push_back({{13.6f,2},{13.6f,24},R-.7f,.1f,R-.7f,3});
 M(m,model::mine_cage_lamp,11.f,2.32f,Ground+2.2f,drS,false);m.lights.push_back(drGlow({11.f,2.5f},Ground+2.f,.4f,4.f,{1.f,.8f,.55f},3000));
 for(auto [x,y,yaw]:{std::tuple{10.06f,8.f,drE},{13.94f,14.f,drW},{10.06f,20.f,drE}})wlamp(m,x,y,Ground+2.5f,yaw,.45f,6.5f,3400);
}
void dressVentTrunk(Map& m){
 surfaces(m,SurfacePressure,SurfaceConcrete,SurfaceCorrugated);
 frame(m,BothPipes,true,false);const float R=roof(m);
 for(float x=3;x<22;x+=2.f){wall(m,x,3.88f,x+.12f,6.12f,Ground+1.66f,Ground+2.94f,DarkSteel);wall(m,x,19.88f,x+.12f,22.12f,Ground+1.66f,Ground+2.94f,DarkSteel);}
 for(float y=7;y<20;y+=2.f)wall(m,3.88f,y,6.12f,y+.12f,Ground+1.66f,Ground+2.94f,DarkSteel);
 for(float y:{5.f,21.f})M(m,model::pwr_duct_fan_unit,22.6f,y,Ground,drW);
 ductFlangesX(m,5.f,6.5f,21.5f,Ground+1.62f,2.f);ductFlangesX(m,21.f,6.5f,21.5f,Ground+1.62f,2.f);
 // The air handlers the trunk feeds: three on a pad in the middle, a branch duct to each from the west leg, filter racks in a cage.
 equipmentPad(m,10.f,10.4f,15.8f,15.6f,Ground);
 for(float y:{11.4f,13.f,14.6f}){M(m,model::pwr_air_handler,12.6f,y,Ground+.1f,drE);
  wall(m,6.f,y-.35f,11.7f,y+.35f,Ground+2.2f,Ground+2.9f,Steel);ductFlangesX(m,y,6.6f,11.4f,Ground+2.16f,1.6f);
  M(m,model::pwr_vent_grille,8.8f,y-.36f,Ground+2.15f,drN,false,.6f);}
 for(float y:{11.4f,13.f,14.6f})m.pipes.push_back({{13.4f,y},{14.6f,y},Ground+.4f,.04f,Ground+.4f,6});
 mesh(m,9.6f,16.4f,16.6f,false,Ground,12.4f,13.6f);mesh(m,16.6f,21.4f,9.6f,true,Ground);mesh(m,16.6f,21.4f,16.4f,true,Ground);mesh(m,9.6f,16.4f,21.4f,false,Ground);
 for(float y:{10.4f,15.6f})M(m,model::store_shelf_metal,19.f,y,Ground,y<12?drS:drN);
 for(float y:{10.4f,15.6f})for(float x:{18.3f,19.f,19.7f})kit::prop(m,model::store_wooden_crate,x,y,Ground+.95f,0);
 M(m,model::home_prep_table,19.f,13.f,Ground,drE);M(m,model::store_toolbox,19.f,12.8f,Ground+.92f,.6f,false);M(m,model::pwr_vent_grille,19.f,13.4f,Ground+.92f,0,false,.5f);
 M(m,model::mine_crate,8.f,18.f,Ground,.3f);M(m,model::mine_crate,8.9f,18.4f,Ground,1.1f);M(m,model::store_toolbox,8.f,18.f,Ground+1.16f,.6f,false);
 for(auto [x,y]:{std::pair{9.f,8.5f},{9.f,17.5f},{14.f,8.5f},{14.f,17.5f},{19.f,8.f},{19.f,18.f},{13.f,13.f}})tube(m,x,y,R-.3f,.8f,8.f,4200);
 wlamp(m,22.94f,16.f,Ground+2.4f,drW,.45f,6.f);
}
}
