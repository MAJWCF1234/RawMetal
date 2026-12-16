// The lamp a skin stealer will not walk under (LIGHT shun=). Three rooms: the lamp burning, the lamp out (the control: it had
// better catch somebody, or the first room proves nothing) and a lamp swinging on a rope with the safe place going with it.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/SkinbotWalker.h"
#include <algorithm>
#include <cmath>
#include <string>
namespace retro::lab { namespace {
constexpr Vec2 Still{12.f,14.f};constexpr float StillKeeps=2.6f;
void stand(Game& g,Vec2 at){auto& p=LabAccess::player(g);p.pos=at;p.z=0;p.pitch=0;if(const auto* w=g.skinbotWalker())p.angle=std::atan2(w->y-at.y,w->x-at.x);}
void begin(Scene& s,const char* lamp){Game& g=s.g();LabAccess::setGod(g,true);LabAccess::playerCamera(g);g.setState(stateId("lamp_hunt"));if(lamp)g.setState(stateId(lamp));
 s.board["near"]=99;s.board["moved"]=0;stand(g,Still);}
void watchStill(Scene& s){Game& g=s.g();const auto* w=g.skinbotWalker();if(!w)return;
 if(!s.board["hooked"])stand(g,Still);
 s.board["hooked"]=std::max(s.board["hooked"],w->hooking?1.0:0.0);
 s.board["near"]=std::min(s.board["near"],double(length(Vec2{w->x,w->y}-Still)));}
const bool lit=add({
 .name="skinbot-lamp",.summary="a skin stealer comes to the edge of a shunned lamp's light and no further",.fixtures={"skinbot-lamp"},
 .setup=[](Scene& s){begin(s,"lamp_still");},.step=[](Scene& s,float){watchStill(s);},
 .capture=[](Scene& s,const Frame&){if(s.frame==600||s.frame==1200)s.shoot("lit-"+std::to_string(s.frame));},
 .metrics=[](Scene& s,Report& r){
  r.check("it comes for them",s.board["near"]<StillKeeps+1.6f,std::to_string(s.board["near"]));
  r.check("it never sets foot in the light",s.board["near"]>StillKeeps-.15f,std::to_string(s.board["near"]));
  r.check("whoever stands in the light is left alone",s.board["hooked"]==0);}});
const bool dark=add({
 .name="skinbot-lamp-out",.summary="the same room with the lamp out: it walks straight in",.fixtures={"skinbot-lamp"},
 .setup=[](Scene& s){begin(s,nullptr);},.step=[](Scene& s,float){watchStill(s);},
 .metrics=[](Scene& s,Report& r){r.check("with the lamp out it walks in",s.board["near"]<StillKeeps-.6f,std::to_string(s.board["near"]));}});
const bool swing=add({
 .name="skinbot-lamp-swing",.summary="a lamp swinging on a rope: it stays out of the light wherever the light has got to",.fixtures={"skinbot-lamp"},
 .setup=[](Scene& s){begin(s,"lamp_swing");s.board["lo"]=99;s.board["hi"]=-99;},
 .step=[](Scene& s,float){Game& g=s.g();const auto* w=g.skinbotWalker();if(!w)return;stand(g,{12.f,18.f});
  for(const auto& lamp:g.world().lights())if(lamp.shun>0&&lamp.prop>=0){Point3 at;if(!g.hungLampAt(lamp,at))continue;
   s.board["lo"]=std::min(s.board["lo"],double(at.x));s.board["hi"]=std::max(s.board["hi"],double(at.x));
   const double in=lamp.shun-length(Vec2{w->x-at.x,w->y-at.y});s.board["deep"]=std::max(s.board["deep"],in);if(in>.3)++s.board["inside"];}
  s.board["past"]=std::max(s.board["past"],double(w->y));},
 .capture=[](Scene& s,const Frame&){if(s.frame%100==0&&s.frame<900)s.shoot("swing-"+std::to_string(s.frame));},
 .metrics=[](Scene& s,Report& r){
  r.check("the lamp swings",s.board["hi"]-s.board["lo"]>1.5,std::to_string(s.board["lo"])+" to "+std::to_string(s.board["hi"]));
  r.check("caught by the light it gets out of it",s.board["inside"]<90,std::to_string(int(s.board["inside"]))+" frames, deepest "+std::to_string(s.board["deep"]));
  r.check("it gets past in the end",s.board["past"]>13.5,std::to_string(s.board["past"]));}});
}}
