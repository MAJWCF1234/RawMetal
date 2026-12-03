// The mining robots up close: hanging in their cages twitching and sparking, waking, coming, and shorted out.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include <cmath>
#include <string>

namespace retro::lab { namespace {
thread_local int sparks=0,count=0;thread_local float turned=0,phase0=-1;
const bool registered=add({
  .name="miner-view",
  .summary="Engineering's mining robots: they twitch and spark asleep in their cages, then walk, strike and die on their own clips",
  .fixtures={"miner-view"},
  .setup=[](Scene& s){sparks=0;turned=0;phase0=-1;Game& g=s.g();LabAccess::setGod(g,true);LabAccess::loadLevel(g,192);
    auto& list=LabAccess::enemies(g);std::erase_if(list,[](const Enemy& e){return e.kind!=CreatureKind::Miner;});count=int(list.size());},
  .step=[](Scene& s,float){
    Game& g=s.g();auto& list=LabAccess::enemies(g);if(list.empty())return;auto& e=list[0];
    if(s.frame==200){e.pos={12.f,20.f};e.z=-15.f;e.heading=kPi*.5f;e.wakeState=0;LabAccess::damageEnemy(g,e,e.hp+1);}
    for(int i=0;i<2;++i){g.update({},1.f/60);if(s.frame<150)sparks=std::max(sparks,int(LabAccess::sparkBursts(g)));}
    if(s.frame<150){if(phase0<0)phase0=e.visualPhase;turned=std::max(turned,std::fabs(e.visualPhase-phase0));}
    const bool wide=s.frame>=100&&s.frame<150;const Vec2 at=wide?Vec2{12.f,11.9f}:e.pos;
    const float a=s.frame<150?kPi*.5f+.35f:e.heading+.55f;const float reach=wide?0.f:s.frame<70?.95f:s.frame<150?2.6f:2.9f;
    Vec2 eye{at.x+std::cos(a)*reach,at.y+std::sin(a)*reach};if(wide)eye={13.5f,10.6f};
    const Vec2 to=(wide?Vec2{9.f,7.f}:e.pos)-eye;
    if(s.frame>=200){LabAccess::setCamera(g,{14.4f,21.6f},-15.f,std::atan2(-1.6f,-2.4f),-18.f);return;}
    LabAccess::setCamera(g,eye,std::max(e.z,-14.9f)+.02f,std::atan2(to.y,to.x),wide?-2.f:-8.f);
  },
  // A film: 30 frames a second, in real time.
  .capture=[](Scene& s,const Frame&){if(s.frame>=10&&s.frame<270)s.shoot("miner-"+std::to_string(s.frame));},
  .metrics=[](Scene& s,Report& r){
    r.check("six mining robots",count==6,std::to_string(count));
    r.check("asleep they keep moving",turned>.1f,std::to_string(turned));
    r.check("asleep they spit sparks",sparks>0,std::to_string(sparks));}
});
}}
