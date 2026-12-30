 // A LIFT's moving parts (Elevator.cpp builds the shaft): the car in its look, its doors, the landing gates and the rope.
 // Included in the middle of the scene pass, because that is where box, quad and facility live.
#include "SceneLiftLooks.inc"
 auto drawElevator=[&](const Elevator& e){
  if(e.fine()){drawFineLift(e);return;}
  static const Texture panelGlow=[](){Texture t{1,1,{0xfff2ead2u}};t.emission={0xffe8dcb4u};return t;}();
  static const Texture deadGlow=[](){Texture t{1,1,{0xff4a4844u}};return t;}();
  static const Texture callLamp=[](){Texture t{1,1,{0xffffb040u}};t.emission={0xffd08020u};return t;}();
  const float z=e.z,x1=e.x1,x2=e.x2,y1=e.y1,y2=e.y2,width=x2-x1,depth=y2-y1,mx=(x1+x2)*.5f,my=(y1+y2)*.5f,H=e.tall;
  const bool platform=e.look==Elevator::Platform,passenger=e.look==Elevator::Passenger,mesh=e.look==Elevator::Cage||e.look==Elevator::Mine,live=!e.need||game.state(e.need);
  const auto used=e.usedSides();const int here=e.stopAt(z,.03f);
  const Texture& steel=e.look==Elevator::Mine?m_ironTexture:e.look==Elevator::Freight?m_yellowSteel:m_paleSteel;
  Structure skinned{};skinned.material=e.wall>=0?e.wall:28;const Texture& panel=passenger?structureTexture(skinned):m_bulkhead;
  auto put=[&](const ElevatorBox& b,const Texture& t,float light){if(b.x2>b.x1&&b.y2>b.y1&&b.top>b.bottom)box({b.x1,b.y1,b.bottom},{b.x2,b.y2,b.top},t,light);};
  // One leaf of a door or gate: solid steel for a lift with walls, wire in a frame for the rest, a bar for a platform.
  auto leaf=[&](int side,float out,float from,float to,float bottom,float top){if(to-from<.03f)return;
   auto b=e.sideBox(side,out-.02f,out+.02f,0,bottom,top);auto part=b;auto span=[&](float a,float c){part=b;if(side&1){part.y1=y1+a;part.y2=y1+c;}else{part.x1=x1+a;part.x2=x1+c;}};
   if(passenger){span(from,to);put(part,m_paleSteel,1.f);span(to-.02f,to);part.bottom+=.02f;put(part,m_panelMetal,.6f);return;}
   if(platform){for(float h:{.45f,1.f}){span(from,to);part.bottom=bottom+h-.05f;part.top=bottom+h;put(part,m_hazard,1.f);}return;}
   span(from+.03f,to-.03f);if(side&1){part.x1+=.012f;part.x2-=.012f;}else{part.y1+=.012f;part.y2-=.012f;}put(part,e.look==Elevator::Freight?m_panelMetal:m_chainLink,1.f);
   for(float a:{from,to-.045f}){span(a,a+.045f);put(part,steel,1.f);}
   for(float h:{bottom,bottom+(top-bottom)*.45f,top-.05f}){span(from,to);part.bottom=h;part.top=h+.05f;put(part,steel,1.f);}};
  // Two leaves that part from the middle, and slip behind the jambs.
  auto doors=[&](int side,float out,float openness,float bottom,float top){const float length=side&1?depth:width,jamb=e.jamb(side),half=(length-jamb*2)*.5f,gone=half*std::clamp(openness,0.f,1.f);
   leaf(side,out,jamb+std::max(0.f,-gone+0.f),jamb+half-gone,bottom,top);leaf(side,out,jamb+half+gone,length-jamb,bottom,top);};
  if(e.gates)for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1)
   doors(side,.035f,here==int(stop)?e.doors:0.f,e.stops[stop]+.012f,e.stops[stop]+e.gateHeight());
  // Which stop the car is at, over every landing; amber where it has been called.
  const int called=std::clamp(game.state(e.going),0,int(e.stops.size()))-1;
  if(!platform)for(size_t stop=0;stop<e.stops.size();++stop)for(int side=0;side<4;++side)if(e.open[stop]>>side&1){const auto at=e.landing(side,.075f);const float h=e.stops[stop]+e.gateHeight()+.02f;
   const Texture& lamp=!live?deadGlow:here==int(stop)?panelGlow:called==int(stop)?callLamp:deadGlow;box({at.x-.05f,at.y-.05f,h},{at.x+.05f,at.y+.05f,h+.06f},lamp,1.f);}
  if(!sphereVisible({mx,my,z+H*.5f},std::max({width,depth,H})*1.2f+6.f))return;
  // ---- The car ----
  const bool oneDoor=used&&!(used&(used-1));const int front=used&1?0:used&2?1:used&4?2:3;
  // The pack's own cage, stretched to the shaft, where a lift has one way in (its back is solid).
  const bool boughtCage=e.look==Elevator::Mine&&oneDoor;
  box({x1+.01f,y1+.01f,z-.18f},{x2-.01f,y2-.01f,z-(boughtCage?.02f:0.f)},m_pressureMetal,.95f);
  if(boughtCage){const bool turned=front&1;facility(model::mine_lift,mx,my,z-.03f,turned?depth:width,turned?width:depth,H*1.45f,front==0?0.f:front==1?kPi*.5f:front==2?kPi:-kPi*.5f);}
  else{
   if(passenger){const Texture* carpet=finishMaterial(44);quad({x1+.02f,y1+.02f,z+.014f},{x2-.02f,y1+.02f,z+.014f},{x2-.02f,y2-.02f,z+.014f},{x1+.02f,y2-.02f,z+.014f},carpet?*carpet:m_officeCarpet,1.f,{width,depth});}
   else quad({x1+.02f,y1+.02f,z+.014f},{x2-.02f,y1+.02f,z+.014f},{x2-.02f,y2-.02f,z+.014f},{x1+.02f,y2-.02f,z+.014f},platform||mesh?m_floor:m_ironTexture,1.f,{width*.5f,depth*.5f});
   const float high=platform?1.05f:H;
   for(float x:{x1+.005f,x2-.085f})for(float y:{y1+.005f,y2-.085f})box({x,y,z},{x+.08f,y+.08f,z+high},steel,1.f);
   for(int side=0;side<4;++side){const bool doorway=used>>side&1;
    if(doorway){if(e.gates&&!platform)doors(side,-.045f,here>=0&&(e.open[size_t(here)]>>side&1)?e.doors:0.f,z+.016f,z+e.gateHeight());
     else if(platform){const auto tread=e.sideBox(side,-.2f,-.02f,.1f,z+.014f,z+.02f);put(tread,m_hazard,1.f);}
     if(!platform)put(e.sideBox(side,-.07f,-.01f,.08f,z+e.gateHeight(),z+H),passenger?m_paleSteel:steel,1.f);continue;}
    if(platform){for(float h:{.5f,1.f})put(e.sideBox(side,-.06f,-.02f,.06f,z+h-.05f,z+h),m_yellowSteel,1.f);put(e.sideBox(side,-.05f,-.02f,.06f,z,z+.12f),m_yellowSteel,1.f);continue;}
    if(passenger){put(e.sideBox(side,-.05f,-.01f,.06f,z,z+H),panel,1.f);put(e.sideBox(side,-.13f,-.1f,.2f,z+.92f,z+.96f),m_paleSteel,1.1f);put(e.sideBox(side,-.06f,-.05f,.06f,z,z+.14f),m_paleSteel,.9f);}
    else{put(e.sideBox(side,-.05f,-.01f,.06f,z,z+(mesh?.3f:1.1f)),panel,.95f);put(e.sideBox(side,-.045f,-.03f,.06f,z+(mesh?.3f:1.1f),z+H-.2f),m_chainLink,1.f);put(e.sideBox(side,-.06f,-.01f,.06f,z+H-.2f,z+H),steel,1.f);
     put(e.sideBox(side,-.1f,-.05f,.15f,z+.95f,z+1.f),m_metal,1.1f);}
   }
   if(!platform){box({x1+.005f,y1+.005f,z+H},{x2-.005f,y2-.005f,z+H+.12f},m_pressureMetal,.85f);
    const float lx=std::min(.55f,width*.28f),ly=std::min(.3f,depth*.2f);box({mx-lx,my-ly,z+H-.03f},{mx+lx,my+ly,z+H},live&&e.lamp?panelGlow:deadGlow,1.f);}
  }
  // The panel inside, on the right hand as you turn to leave.
  if(!platform){const auto out=e.outward(front);const Vec2 along{-out.y,out.x};const float half=(front&1?depth:width)*.5f;const Vec2 at=e.landing(front,-.42f)+along*(half-.085f);const Vec2 in=along*-1.f;
   box({at.x-(front&1?.14f:.02f),at.y-(front&1?.02f:.14f),z+1.02f},{at.x+(front&1?.14f:.02f),at.y+(front&1?.02f:.14f),z+1.46f},m_panelMetal,1.f);
   const Vec2 face=at+in*.024f;const Vec2 wide=out*.1f;quad({face.x-wide.x,face.y-wide.y,z+1.08f},{face.x+wide.x,face.y+wide.y,z+1.08f},{face.x+wide.x,face.y+wide.y,z+1.4f},{face.x-wide.x,face.y-wide.y,z+1.4f},m_facilityTextures.at("keypad_1"),1.3f);
   quad({face.x+wide.x,face.y+wide.y,z+1.08f},{face.x-wide.x,face.y-wide.y,z+1.08f},{face.x-wide.x,face.y-wide.y,z+1.4f},{face.x+wide.x,face.y+wide.y,z+1.4f},m_facilityTextures.at("keypad_1"),1.3f);}
  // What holds it up: ropes to the headframe, or a ram under a platform.
  if(platform){const float foot=e.stops.front()-.16f;if(z-.18f>foot+.05f){box({mx-.16f,my-.16f,foot},{mx+.16f,my+.16f,foot+(z-foot)*.5f},m_panelMetal,.9f);box({mx-.1f,my-.1f,foot},{mx+.1f,my+.1f,z-.18f},m_paleSteel,1.f);}}
  else{const float top=e.stops.back()+H+.3f;if(top>z+H+.15f)for(float o:{-.09f,.06f})box({mx+o,my-.015f,z+H+.12f},{mx+o+.03f,my+.015f,top},m_metal,.7f);box({mx-.3f,my-.06f,z+H+.12f},{mx+.3f,my+.06f,z+H+.2f},m_panelMetal,.9f);}
 };
