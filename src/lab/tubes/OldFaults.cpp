// goods: everything the main game leaves lying about for you to eat, drink and bandage with (tools: place_goods), reached for by
// somebody standing where a person can stand. rails: things too thin to stand on, stood on.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "world/CustomCampaign.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
namespace retro::lab {
namespace {
std::string n2(double v){char b[32];std::snprintf(b,sizeof b,"%.2f",v);return b;}
bool goods(){
 std::ofstream o("goods.txt");auto g=std::make_unique<Game>();LabAccess::bareHands(*g);LabAccess::setGod(*g,true);int seen=0,got=0;std::map<StateId,int> kinds;
 const int n=std::min(109,g->chunkCount());
 for(int level=0;level<n;++level){const auto* map=LabAccess::chunkWorld(*g,level).mapData();if(!map)continue;bool any=false;for(const auto& p:map->pickupSpawns)any|=p.item!=0;if(!any)continue;
  LabAccess::loadLevel(*g,level);auto& all=LabAccess::pickups(*g);
  for(size_t i=0;i<all.size();++i){if(all[i].kind!=Pickup::Kind::Good||!all[i].active)continue;++seen;++kinds[all[i].item];const Vec2 put=all[i].pos;const float z=all[i].z;bool stood=false;
   const auto reach=[&](Vec2 at){bool had=false;LabAccess::pickups(*g)[i].pos=at;LabAccess::pickups(*g)[i].active=true;
   LabAccess::emptyPockets(*g);   // nobody can hold ten bandages
   for(int ring=0;ring<6&&!had;++ring)for(int k=0;k<16&&!had;++k){const float a=k*kPi/8,d=.32f+.09f*float(ring);const Vec2 from=at-Vec2{std::cos(a),std::sin(a)}*d;const float feet=LabAccess::groundHeight(*g,from,z+.1f);
    if(z-feet>1.25f||z-feet<-.5f||!LabAccess::hullFits(*g,from,feet+.02f,false,true))continue;stood=true;auto& p=LabAccess::player(*g);p.pos=from;p.z=feet;p.grounded=true;p.angle=a;p.pitch=-.4f;LabAccess::velocity(*g)={};
    LabAccess::updatePickups(*g);had=!LabAccess::pickups(*g)[i].active;}
    return had;};
   bool had=reach(put);const Vec2 at=put;got+=had;if(!had)o<<"FAIL map "<<level<<" ("<<map->name<<"): the thing at "<<n2(at.x)<<','<<n2(at.y)<<','<<n2(z)<<(stood?" is out of reach from anywhere near it":" has nowhere to stand by it")<<'\n';
   // Somewhere else on the same desk, then, for whoever has to move it.
   if(!had)for(int pass=0;pass<2&&!had;++pass)for(const auto& f:LabAccess::world(*g).fixtures()){
     // Not on this one? Any other desk or bench on the map, then.
     if(pass){if(!f.visible||f.height<.7f||f.height>1.f||f.width<1.f||f.depth<.5f)continue;}
     else if(std::fabs(f.position.x-put.x)>std::max(f.width,f.depth)*.5f+.05f||std::fabs(f.position.y-put.y)>std::max(f.width,f.depth)*.5f+.05f)continue;const float c=std::cos(f.yaw),s=std::sin(f.yaw);float best=1e9f;Vec2 to{};
     for(float u=-.5f*f.width+.07f;u<=.5f*f.width-.07f;u+=.1f)for(float v=-.5f*f.depth+.07f;v<=.5f*f.depth-.07f;v+=.1f){const Vec2 q=f.position+Vec2{u*c+v*s,-u*s+v*c};if(length(q-put)<best&&reach(q)){best=length(q-put);to=q;}}
     if(best<1e8f){o<<"MOVE "<<level<<' '<<n2(put.x)<<' '<<n2(put.y)<<' '<<n2(to.x)<<' '<<n2(to.y)<<" model "<<f.model<<" height "<<n2(f.height)<<'\n';if(!pass){had=true;break;}}}}}
 o<<(seen>=40&&got==seen&&kinds.size()==4?"PASS ":"FAIL ")<<got<<" of "<<seen<<" things to eat, drink and bandage with can be picked up, "<<kinds.size()<<" kinds\n";return seen>=40&&got==seen&&kinds.size()==4;
}
bool rails(){
 std::ofstream o("rails.txt");bool ok=true;auto check=[&](bool c,const std::string& w){o<<(c?"PASS ":"FAIL ")<<w<<'\n';ok&=c;};
 std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Rails|0\nMAP|0|Rails|0|0|12|16|0|0|5|0.3|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
 for(int row=0;row<24;++row)t+="ROW|0|0|"+std::to_string(row)+"|"+(row==0||row==23?std::string(24,'#'):"#"+std::string(22,'.')+"#")+"\n";
 t+="STRUCT|0|4|8.00|12|8.05|0|1.05|0|3|1\nSTRUCT|0|4|12.0|12|12.3|0|1.05|0|3|1\nSTRUCT|0|16.0|4|16.05|12|0|1.05|0|3|1\nSTRUCT|0|16.3|4|17.0|12|0|2.6|0|3|1\n--- CUSTOM_CAMPAIGN_DATA_END ---\n";
 auto g=std::make_unique<Game>(loadCustomCampaignText(t,"Rails.rmc"));LabAccess::bareHands(*g);LabAccess::setGod(*g,true);
 auto fall=[&](Vec2 at,float walk){auto& p=LabAccess::player(*g);p.pos=at;p.z=1.05f;p.grounded=true;p.verticalVelocity=0;p.angle=walk;LabAccess::velocity(*g)={};InputState in;in.forward=walk!=0;for(int i=0;i<72;++i)g->update(in,1/60.f);return p.z;};
 for(float off:{-.12f,0.f,.12f})check(fall({8,8.025f+off},0)<.2f,"stood still on a handrail ("+n2(off)+" m off its middle), her boots come off it");
 check(LabAccess::player(*g).pos.y>8.2f,"on the side she was nearest to");
 check(fall({6,8.025f},.02f)<.2f,"walking along it is no better");
 check(fall({8,12.15f},0)>1,"a wall a foot wide is still a wall you can stand on");
 check(fall({16.025f,8},0)<.2f&&LabAccess::player(*g).pos.x<16,"with a wall on one side she comes off the other");
 return ok;
}
const bool a=add({.name="goods",.summary="every drink, meal, bandage and beer placed in the main game, reached for (goods.txt)",.needsGpu=false,.standalone=goods});
const bool b=add({.name="rails",.summary="handrails are not for standing on (rails.txt)",.needsGpu=false,.standalone=rails});
}
}
