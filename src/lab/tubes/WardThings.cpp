// Somebody went to push a curtain in Medical and it was a wall. The bandage by the bed could be picked up and thrown at a
// man but not kept. Every jar on the floor was empty. All three had worked for months, on the Starter Map.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "game/ai/Perception.h"
#include "world/ModelIds.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include "world/CampaignMaps.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
namespace retro::lab { namespace {
bool wardThings(){
 std::ofstream o("ward-things.txt");bool good=true;const auto say=[&](bool ok,const std::string& t){good&=ok;o<<(ok?"ok   ":"BAD  ")<<t<<std::endl;};
 const StateId bandage=stateId("bandage");int curtains=0,crossed=0,kept=0,offered=0,full=0,jars=0;
 // RM_WARD=k/n does every nth map from the kth: a map is two seconds to load and there are two hundred.
 int part=0,parts=1,seen=0;if(const char* e=std::getenv("RM_WARD"))std::sscanf(e,"%d/%d",&part,&parts);
 for(int level=0;level<CampaignChunkCount;++level){
  const auto data=campaignMap(level);if(!data||(data->cloths.empty()&&std::none_of(data->clutterSpawns.begin(),data->clutterSpawns.end(),[](const auto& c){return c.model==model::item_bandage||c.model==model::med_specimen_jar||c.model==model::med_pill_bottle;})))continue;
  if(seen++%parts!=part)continue;
  Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);auto& list=LabAccess::clutter(g);const World& w=g.world();const std::string at="map "+std::to_string(level)+" ";
  o<<"     "<<at<<"cloth records "<<data->cloths.size()<<", in the world "<<w.cloths().size()<<", structs "<<w.structures().size()<<std::endl;
  // Through every curtain, both ways, wherever there is floor to stand on at both sides of it.
  for(size_t i=0;i<w.cloths().size();++i){const auto& c=w.cloths()[i];if(c.kind!=ClothKind::Curtain)continue;++curtains;
   const Vec2 a{c.at.x,c.at.y},b{c.to.x,c.to.y},along=normalized(b-a),out{-along.y,along.x};const float drop=c.drop>0?c.drop:1.6f,wide=length(b-a);bool anywhere=false,through=true;std::string stuck;
   for(float t=.25f;t<=wide-.2f||(wide<.45f&&t<.26f);t+=.3f)for(const float side:{-1.f,1.f}){
    const Vec2 mid=a+along*(wide<.45f?wide*.5f:t),from=mid+out*(.6f*side),to=mid-out*(.6f*side);const float floor=w.supportBelow(mid.x,mid.y,c.at.z-drop+.4f,true);
    const auto stands=[&](Vec2 q){const float f=w.supportBelow(q.x,q.y,c.at.z-drop+.4f,true);return std::fabs(f-floor)<.25f&&LabAccess::hullFits(g,q,f+.01f,1.72f);};
    bool lane=true;for(float k=0;k<=1.01f;k+=.1f)lane&=stands(from+(to-from)*k);if(!lane)continue;
    anywhere=true;p.pos=from;p.z=floor;p.angle=std::atan2(-out.y*side,-out.x*side);p.pitch=0;InputState on{};on.forward=true;for(int f=0;f<50;++f)g.update(on,1.f/60);
    if(g.level()!=level){LabAccess::loadLevel(g,level);continue;}   // out the other side and into the next map
    const float went=dot(p.pos-mid,out)*-side;if(went<.3f){through=false;stuck=" stuck at "+std::to_string(mid.x)+","+std::to_string(mid.y);}
    // Nobody sees him through it.
    if(wide>.45f&&t<.3f&&side>0)if(aiCanSee(w,from,floor+1.4f,normalized(to-from),to,floor+1.2f,9,.2f))say(false,at+"curtain "+std::to_string(i)+" hides nobody");}
   if(anywhere){++crossed;if(!through)say(false,at+"curtain "+std::to_string(i)+stuck);}}
  // And nobody is shut in: every place near a curtain where a man can stand is joined to the rest of the room.
  if(!w.cloths().empty()){constexpr float Step=.12f;constexpr int N=int(24/Step);std::vector<int> group(size_t(N*N),-1);std::vector<float> feet(size_t(N*N),-999);
   const auto& first=w.cloths().front();const float low=w.supportBelow((first.at.x+first.to.x)*.5f,(first.at.y+first.to.y)*.5f,first.at.z-(first.drop>0?first.drop:1.6f)+.1f,true);
   for(int y=0;y<N;++y)for(int x=0;x<N;++x){const Vec2 q{(x+.5f)*Step,(y+.5f)*Step};const float f=w.supportBelow(q.x,q.y,low+.4f,true);if(std::fabs(f-low)<.4f&&LabAccess::hullFits(g,q,f+.2f,1.5f))feet[size_t(y*N+x)]=f;}
   std::vector<int> size;for(int k=0;k<N*N;++k){if(feet[size_t(k)]<-900||group[size_t(k)]>=0)continue;const int id=int(size.size());size.push_back(0);std::vector<int> todo{k};group[size_t(k)]=id;
    while(!todo.empty()){const int c=todo.back();todo.pop_back();++size[size_t(id)];const int cx=c%N,cy=c/N;for(const auto [dx,dy]:{std::pair{1,0},{-1,0},{0,1},{0,-1}}){const int nx=cx+dx,ny=cy+dy;if(nx<0||ny<0||nx>=N||ny>=N)continue;const int n=ny*N+nx;if(feet[size_t(n)]<-900||group[size_t(n)]>=0||std::fabs(feet[size_t(n)]-feet[size_t(c)])>.4f)continue;group[size_t(n)]=id;todo.push_back(n);}}}
   for(int id=0;id<int(size.size());++id){if(size[size_t(id)]<3||size[size_t(id)]>1500)continue;Vec2 mid{},lo{99,99},hi{-99,-99};for(int k=0;k<N*N;++k)if(group[size_t(k)]==id){const Vec2 q{(k%N+.5f)*Step,(k/N+.5f)*Step};mid=mid+q*(1.f/size[size_t(id)]);lo={std::min(lo.x,q.x),std::min(lo.y,q.y)};hi={std::max(hi.x,q.x),std::max(hi.y,q.y)};}
    float gap=99;for(const auto& c:w.cloths()){const Vec2 a{c.at.x,c.at.y},d=Vec2{c.to.x,c.to.y}-a;const float t=std::clamp(dot(mid-a,d)/std::max(1e-4f,lengthSq(d)),0.f,1.f);gap=std::min(gap,length(a+d*t-mid));}
    char line[200];std::snprintf(line,sizeof line,"%spocket of %.2f m2 at %.1f,%.1f to %.1f,%.1f, %.1f m from a curtain",at.c_str(),size[size_t(id)]*Step*Step,lo.x,lo.y,hi.x,hi.y,gap);if(gap<1.3f)say(false,line);else o<<"     "<<line<<std::endl;}}
  // A bandage off the floor: offered, taken, in the pack, on the arm.
  for(size_t i=0;i<list.size();++i){const auto& c=list[i];if(c.model==model::med_specimen_jar||c.model==model::med_pill_bottle){++jars;full+=c.liquid.holds()&&c.liquid.level>0;}
   if(c.model!=model::item_bandage||c.broken)continue;++offered;const int had=g.questItemCount(bandage);
   if(!LabAccess::pocket(g,int(i))){say(had>=9,at+"bandage "+std::to_string(i)+" will not go in the pack");continue;}
   const bool gone=list[i].broken&&g.questItemCount(bandage)==had+1;p.health=50;g.useGood(bandage);const bool healed=std::fabs(p.health-70)<.6f&&g.questItemCount(bandage)==had;p.health=100;
   kept+=gone&&healed;if(!gone||!healed)say(false,at+"bandage "+std::to_string(i)+(gone?" does not heal: ":" is still lying there, ")+std::to_string(p.health));}}
 // And by hand: walk up, look down, press E.
 {Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,72);LabAccess::playerCamera(g);auto& p=LabAccess::player(g);auto& list=LabAccess::clutter(g);bool said=false,took=false;
  for(size_t i=0;i<list.size()&&!took;++i)if(list[i].model==model::item_bandage)for(int k=0;k<8&&!took;++k){const Vec2 way{std::cos(k*kPi/4),std::sin(k*kPi/4)},at=list[i].pos-way*.8f;if(!LabAccess::hullFits(g,at,list[i].z+.02f,1.72f))continue;
    p.pos=at;p.z=list[i].z;p.angle=std::atan2(way.y,way.x);p.pitch=-std::atan2(p.eye-.03f,.8f)*140;g.update({},1.f/60);const char* h=g.interactionHint();said|=h&&std::string(h)=="E / TAKE BANDAGE";
    InputState e{};e.use=true;g.update(e,1.f/60);took=g.questItemCount(bandage)==1;g.update({},1.f/60);if(took)o<<"     "<<(h?h:"")<<'\n';}
  // Save with it in the pack, load: still in the pack, still off the floor.
  if(took){size_t gone=0;while(gone<list.size()&&!(list[gone].model==model::item_bandage&&list[gone].broken))++gone;const std::string kept=LabAccess::encodeSave(g);Game back;const bool read=LabAccess::decodeSave(back,kept);const auto& after=LabAccess::clutter(back);
   say(read&&back.questItemCount(bandage)==1&&gone<after.size()&&after[gone].broken,"72: saved and loaded, it is in the pack and not on the floor");}
  say(said&&took,"72: walked up to a bandage, was offered it, pressed E and has it");}
 say(parts>1||(curtains>60&&crossed>curtains*2/5),"curtains: "+std::to_string(curtains)+", walked through "+std::to_string(crossed)+" (the rest have a bed or a wall on one side)");
 say((parts>1||offered>20)&&kept==offered,"bandages: "+std::to_string(kept)+" of "+std::to_string(offered)+" kept and used");
 say(parts>1||(full>60&&full<jars),"jars and bottles: "+std::to_string(full)+" of "+std::to_string(jars)+" have something in them");
 o<<(good?"PASS":"FAIL")<<std::endl;return good;}
// What it looks like, since a curtain that swings and looks like a bedsheet nailed to a pipe is no better than the slab.
void show(Scene& s,Game& g,const std::string& label,Vec2 at,Vec2 to,float pitch,float rise=0){const float f=g.world().supportBelow(at.x,at.y,-11.f,true);LabAccess::setCamera(g,at,f+rise+.01f,std::atan2(to.y-at.y,to.x-at.x),pitch);s.renderer->render(g);s.renderer->render(g);s.shoot(label);}
const bool looks=add({.name="ward-look",.summary="Pictures: the campaign's curtains hanging, pushed through and seen from the next map, and what is in the jars",.fixtures={"door-heads"},
 .capture=[](Scene& s,const Frame&){if(!s.last())return;
  for(const int level:{72,75,76,73,94,81}){Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);LabAccess::playerCamera(g);const World& w=g.world();for(int i=0;i<120;++i)g.update({},1.f/60);
   int shown=0;for(size_t i=0;i<w.cloths().size()&&shown<2;++i){const auto& c=w.cloths()[i];const Vec2 a{c.at.x,c.at.y},b{c.to.x,c.to.y},along=normalized(b-a),out{-along.y,along.x},mid=(a+b)*.5f;if((length(b-a)<.6f)!=(level==81))continue;
    for(const float side:{1.f,-1.f})for(const float slant:{.9f,-.9f}){const Vec2 at=mid+out*(2.1f*side)+along*slant;const float f=w.supportBelow(at.x,at.y,c.at.z-1.f,true);if(!LabAccess::hullFits(g,at,f+.05f,1.72f)||!w.rayClear(at,f+1.55f,mid,f+1.4f,false,false))continue;
     const std::string n=std::to_string(level)+" curtain "+std::to_string(i);show(s,g,n,at,mid,-6);
     if(!shown){auto& p=LabAccess::player(g);p.pos=mid-out*(.5f*side);p.z=f;p.angle=std::atan2(out.y*side,out.x*side);InputState on{};on.forward=true;for(int k=0;k<14;++k)g.update(on,1.f/60);show(s,g,n+" pushed",at,mid,-6);}
     ++shown;goto next;}
    next:;}}
  // The wards run into each other: 75 from 76's end and the other way about.
  {Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,75);LabAccess::playerCamera(g);for(int i=0;i<120;++i)g.update({},1.f/60);show(s,g,"75 down the ward",{8.45f,14.f},{8.45f,30.f},-3);LabAccess::loadLevel(g,76);LabAccess::playerCamera(g);for(int i=0;i<120;++i)g.update({},1.f/60);show(s,g,"76 back up the ward",{8.45f,6.f},{8.45f,-10.f},-3);}
  for(const int level:{80,81}){Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);LabAccess::playerCamera(g);for(int i=0;i<30;++i)g.update({},1.f/60);int shown=0;
   for(const auto& c:LabAccess::clutter(g)){if(!c.liquid.holds()||shown>=2)continue;for(int k=0;k<8;++k){const Vec2 way{std::cos(k*kPi/4),std::sin(k*kPi/4)},at=c.pos-way*.8f;const float f=g.world().supportBelow(at.x,at.y,-11.f,true);if(!LabAccess::hullFits(g,at,f+.05f,1.72f)||!g.world().rayClear(at,f+1.55f,c.pos,c.z+.3f,false,false))continue;
     show(s,g,std::to_string(level)+" jars "+std::to_string(shown),at,c.pos,-std::atan2(f+1.55f-c.z,.8f)*140/1.6f);++shown;break;}}}},
 .metrics=[](Scene& s,Report& r){r.check("pictures taken",s.shots.size()>12,std::to_string(s.shots.size()));}});
// One of each thing tools/campaign/refresh.py brings in, from two metres off. A shove for the lamps, since that is the point of them.
const bool fresh=add({.name="refresh-look",.summary="Pictures: a lamp on its flex, a cable off its tray, hung suits, rust, damp, moss, water with a colour, a door that has been hit",.fixtures={"door-heads"},
 .capture=[](Scene& s,const Frame&){if(!s.last())return;
  const auto from=[&](Game& g,Vec2 at,float z,const std::string& n,float off=2.3f){const World& w=g.world();const float base=w.supportBelow(at.x,at.y,z,true);float best=-1;Vec2 eye{};
   for(int k=0;k<16;++k)for(const float d:{off,off*.7f,off*1.5f}){const Vec2 q=at+Vec2{std::cos(k*kPi/8),std::sin(k*kPi/8)}*d;const float f=w.supportBelow(q.x,q.y,base+1,true);if(std::fabs(f-base)>1.2f||!LabAccess::hullFits(g,q,f+.05f,1.72f)||!w.rayClear(q,f+1.5f,at,z,false,false))continue;const float v=10-std::fabs(d-off)+(w.rayClear(at,z,at+(q-at)*2.f,z,false,false)?1:0);if(v>best){best=v;eye=q;}}
   if(best<0)return false;const float f=w.supportBelow(eye.x,eye.y,base+1,true),d=length(at-eye);show(s,g,n,eye,at,std::atan2(z-f-1.5f,d)*140);return true;};
  int lamps=0,cables=0,suits=0,rust=0,damp=0,moss=0,crack=0,doors=0;
  int part=0,parts=1,turn=0;if(const char* e=std::getenv("RM_WARD"))std::sscanf(e,"%d/%d",&part,&parts);
  for(const int level:{5,48,65,54,79,95,30,38,47,50,58,14,9,33,3,1}){if(turn++%parts!=part)continue;Game g;LabAccess::setGod(g,true);LabAccess::loadLevel(g,level);LabAccess::playerCamera(g);const World& w=g.world();for(int i=0;i<60;++i)g.update({},1.f/60);const std::string n=std::to_string(level)+" ";
   for(const auto& c:LabAccess::clutter(g))if(c.model==model::mine_cage_lamp&&lamps<3&&from(g,c.pos,c.z,n+"lamp",3)){++lamps;for(auto& q:LabAccess::clutter(g))if(q.model==model::mine_cage_lamp){q.velocity={2.2f,1.f};q.sleeping=false;}for(int k=0;k<20;++k)LabAccess::stepProps(g,1/60.f);from(g,c.pos,c.z,n+"lamp swung",3);break;}
   for(const auto& c:w.cloths())if(c.kind==ClothKind::Cable&&cables<3&&from(g,{c.at.x,c.at.y},c.at.z-1.f,n+"cable",3)){++cables;break;}
   for(const auto& h:w.hungSuits())if(suits<2&&from(g,{h.hook.x,h.hook.y},h.hook.z-.5f,n+"suit")){++suits;break;}
   for(const auto& m:w.mapData()->wearMarks){int* c=m.kind==6?&rust:m.kind==7?&damp:m.kind==3?&moss:m.kind==4?&crack:nullptr;if(!c||*c>=2)continue;const Vec2 at{(m.x1+m.x2)*.5f,(m.y1+m.y2)*.5f};if(from(g,at,w.supportBelow(at.x,at.y,w.floorHeight(at.x,at.y)+2,true)+.1f,n+(m.kind==6?"rust":m.kind==7?"damp":m.kind==3?"moss":"cracks"))){++*c;break;}}
   for(const auto& d:w.doors())if(d.battered&&doors<2&&from(g,d.centre(),w.floorHeight(d.centre().x,d.centre().y)+1.2f,n+"door",2)){++doors;break;}
   if(!w.waterVolumes().empty()&&(level==47||level==48||level==33||level==9||level==5)){const auto& v=w.waterVolumes().front();from(g,{v.x1+.6f,v.y1+.6f},v.surface,n+"water",3);}}},
 .metrics=[](Scene& s,Report& r){r.check("pictures taken",s.shots.size()>1,std::to_string(s.shots.size()));}});
const bool registered=add({.name="ward-things",.summary="Every campaign curtain is walked through both ways and hides a man; every bandage goes in the pack and heals; jars hold liquid",.needsGpu=false,.standalone=wardThings});
}}
