// The wall over a lifting door (World::doorHead). For a year the engine hung two bare sheets from the ceiling to
// every frame, wall or no wall. Now it carries on whatever stands either side, or nothing. This checks both, then
// walks every map we ship and lists what each door got (door-heads.txt).
//   RM_DOORHEAD_SHOTS=a-b photographs doors a to b of that list, those whose head is not the plain tile wall's.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "game/EngineRegressionScene.h"
#include "world/CustomCampaign.h"
#include "world/CampaignMaps.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
namespace retro::lab {
namespace {
std::string n2(float v){char b[32];std::snprintf(b,sizeof b,"%.2f",double(v));return b;}
std::string told(const World::DoorHead& h){return h?n2(h.bottom)+" to "+n2(h.top)+(h.toRoof?" (ceiling)":"")+", faces "+n2(h.front)+" "+n2(h.back)+(h.structure>=0?", as its STRUCT":", tile wall"):h.why==World::DoorHead::Built?std::string("built over by the mapmaker"):h.why==World::DoorHead::Askew?std::string("nothing: its two walls are not in line"):std::string("nothing: no wall ")+(h.why==World::DoorHead::NoWallLeft?"left":"right");}
// What stands in the gap a mapmaker filled. Collision nobody can see would leave a hole now that the sheets are gone.
std::string filling(const World& w,const Door& d){const Vec2 c=d.centre();const float z=std::min(w.floorHeight(c.x,c.y)+d.z+3.f,w.ceilingHeight(c.x,c.y))+.06f;std::string out;bool drawn=false;
 for(const auto& s:w.structures())if(s.solid&&c.x>=s.x1&&c.x<s.x2&&c.y>=s.y1&&c.y<s.y2&&z>s.bottom&&z<s.top){out+=" m"+std::to_string(s.material)+" "+n2(s.bottom)+".."+n2(s.top)+" "+n2(s.x2-s.x1)+"x"+n2(s.y2-s.y1);drawn|=s.material!=CollisionProxyMaterial;}
 return out.empty()?" [NO STRUCT]":(drawn?" [":" [UNSEEN")+out+"]";}
// Most maps have no lifting door, and building a World to find that out costs a second a time.
bool any(const AuthoredMapData& m){return std::any_of(m.doors.begin(),m.doors.end(),[](const Door& d){return !d.swinging;});}
Door lifting(){Door d;d.left=11;d.right=13;d.y=8.5f;return d;}
// A door in the room, with a wall of its own if asked: thickness, height, which sides have it.
std::shared_ptr<AuthoredMapData> room(bool tiles,float thick,float tall,int sides=3){auto m=regression::room();m->definition.playerStart={12,4};m->doors.push_back(lifting());
 if(tiles)for(int x=1;x<23;++x)if(x!=11&&x!=12)m->layers.front().rows[8][size_t(x)]='#';
 if(thick>0){if(sides&1)m->structures.push_back({5,8.5f-thick*.5f,11,8.5f+thick*.5f,0,tall,false,42});if(sides&2)m->structures.push_back({13,8.5f-thick*.5f,19,8.5f+thick*.5f,0,tall,false,42});}
 return m;}
void look(Scene& s,Game& g,const std::string& label,Vec2 at,float z,Vec2 to,float pitch){LabAccess::setCamera(g,at,z,std::atan2(to.y-at.y,to.x-at.x),pitch);s.renderer->render(g);s.shoot(label);}
void bothSides(Scene& s,Game& g,const Door& d,const std::string& label){const World& w=g.world();const Vec2 c=d.centre();const float base=w.floorHeight(c.x,c.y)+d.z;
 for(float side:{-1.f,1.f})for(float reach:{5.f,3.5f,2.2f}){bool done=false;for(float across:{1.6f,-1.6f,0.f}){const Vec2 at=d.world((d.left+d.right)*.5f+across,d.y+side*reach);
   if(at.x<.5f||at.y<.5f||at.x>World::Width-.5f||at.y>World::Height-.5f||!w.fits(at.x,at.y,base+.1f,1.6f,false)||!w.rayClear(at,base+1.6f,c,base+1.6f,false,false))continue;
   look(s,g,label+(side<0?" front":" back"),at,-999,c,reach>4?16.f:26.f);done=true;break;}if(done)break;}}
const bool tube=add({
 .name="door-heads",.summary="the wall over a lifting door is as thick, as high and as real as the walls beside it; every shipped map's doors listed",
 .fixtures={"door-heads"},
 .capture=[](Scene& s,const Frame&){if(!s.last())return;
  struct Case{const char* name;std::shared_ptr<AuthoredMapData> map;};
  std::vector<Case> cases={{"standing free",room(false,0,0)},{"thin wall to the ceiling",room(false,.2f,8)},{"thin wall 4.5 m high",room(false,.2f,4.5f)},{"tile wall",room(true,0,0)},{"a wall on one side only",room(false,.2f,8,1)}};
  {auto m=room(false,.2f,8);m->structures.push_back({11,8.4f,13,8.6f,3,8,false,42});cases.push_back({"already built over",m});}
  for(auto& c:cases){Game g(regression::campaign(c.map));bothSides(s,g,g.world().doors().front(),c.name);}
  // RM_DOORHEAD_MAPS=a,b,c: every lifting door of those campaign maps.
  if(const char* maps=std::getenv("RM_DOORHEAD_MAPS")){std::stringstream in(maps);for(std::string one;std::getline(in,one,',');){const int level=std::stoi(one);Game g;LabAccess::loadLevel(g,level);
    const auto doors=g.world().doors();for(size_t k=0;k<doors.size();++k)if(!doors[k].swinging&&k<6)bothSides(s,g,doors[k],"campaign "+one+" door "+std::to_string(k));}}
  if(const char* range=std::getenv("RM_DOORHEAD_SHOTS")){int a=0,b=0;std::sscanf(range,"%d-%d",&a,&b);int n=0;
   for(const auto& f:std::filesystem::directory_iterator(std::filesystem::path(labRoot())/"custom maps"))if(f.path().extension()==".rmc"){auto c=loadCustomCampaignFile(f.path());
    for(size_t i=0;i<c->maps.size();++i){if(!any(*c->maps[i]))continue;std::unique_ptr<Game> g;World w(int(i),c->maps[i]);for(size_t k=0;k<w.doors().size();++k){const Door& d=w.doors()[k];const Vec2 at=d.centre();
      if(d.swinging||d.leaf==1||w.ceilingHeight(at.x,at.y)<=w.floorHeight(at.x,at.y)+d.z+3.05f)continue;const auto h=w.doorHead(d);if(h&&h.toRoof&&h.structure<0&&h.front<=-.5f&&h.back>=.5f)continue;
      if(n++<a||n>b+1)continue;if(!g){g=std::make_unique<Game>(c);LabAccess::loadLevel(*g,int(i));}bothSides(s,*g,d,std::to_string(n-1)+" "+c->maps[i]->name+" door "+std::to_string(k));}}}}},
 .metrics=[](Scene&,Report& r){
  const auto head=[](std::shared_ptr<AuthoredMapData> m){const World w(0,m);return w.doorHead(w.doors().front());};
  auto h=head(room(false,0,0));r.check("a door standing free has nothing over it",!h,told(h));
  h=head(room(false,.2f,8));r.check("in a thin wall the head is as thin as the wall",h&&h.toRoof&&h.structure>=0&&std::fabs(h.front+.1f)<.01f&&std::fabs(h.back-.1f)<.01f,told(h));
  h=head(room(false,.2f,4.5f));r.check("in a low wall it stops where the wall stops",h&&!h.toRoof&&std::fabs(h.top-4.5f)<.03f,told(h));
  h=head(room(true,0,0));r.check("in a tile wall it fills the metre to the ceiling",h&&h.toRoof&&h.structure<0&&h.front==-.5f&&h.back==.5f,told(h));
  h=head(room(false,.2f,8,1));r.check("at the end of a wall nothing hangs over it",!h,told(h));
  {auto m=room(false,.2f,8);m->structures.push_back({11,8.4f,13,8.6f,3,8,false,42});h=head(m);r.check("a wall the mapmaker built over it is left alone",!h,told(h));}
  {auto m=room(true,0,0);m->structures.push_back({11,8.4f,13,8.6f,3,8,false,42});h=head(m);r.check("a thin panel in a thick wall leaves no niche",h&&h.toRoof&&h.front==-.5f&&h.back==.5f,told(h));}
  {auto m=room(false,.2f,8);m->structures.push_back({11,8.4f,13,8.6f,2.6f,3.4f,false,42});h=head(m);r.check("a beam over it is met, not buried",h&&h.toRoof&&std::fabs(h.bottom-3.4f)<.06f,told(h));}
  {auto m=room(false,0,0);auto& d=m->doors.front();d.alongY=true;d.left=7;d.right=9;d.y=12;m->structures.push_back({11.8f,3,12.2f,7,0,8,false,42});m->structures.push_back({11.8f,9,12.2f,14,0,8,false,42});h=head(m);
   r.check("a door along Y measures its wall the same way",h&&h.toRoof&&std::fabs(h.front+.2f)<.01f&&std::fabs(h.back-.2f)<.01f,told(h));}
  std::ofstream list("door-heads.txt");int total=0,free=0,changed=0,n=0;
  const auto survey=[&](const std::string& file,int level,std::shared_ptr<const AuthoredMapData> m){if(!any(*m))return;const World w(level,m);for(size_t k=0;k<w.doors().size();++k){const Door& d=w.doors()[k];const Vec2 c=d.centre();
    if(d.swinging||w.ceilingHeight(c.x,c.y)<=w.floorHeight(c.x,c.y)+d.z+3.05f)continue;++total;const auto hd=w.doorHead(d);const bool plain=hd&&hd.toRoof&&hd.structure<0&&hd.front<=-.5f&&hd.back>=.5f;free+=!hd;changed+=!plain;
    if(!plain&&d.leaf!=1)list<<n++<<' ';else list<<"- ";list<<file<<" map "<<level<<" '"<<m->name<<"' door "<<k<<" at "<<n2(c.x)<<' '<<n2(c.y)<<(d.leaf==1?" grille":"")<<": "<<(plain?"as before":told(hd))<<(hd.why==World::DoorHead::Built?filling(w,d):"")<<", ceiling "<<n2(w.ceilingHeight(c.x,c.y))<<'\n';}};
  for(const auto& f:std::filesystem::directory_iterator(std::filesystem::path(labRoot())/"custom maps"))if(f.path().extension()==".rmc"){auto c=loadCustomCampaignFile(f.path());for(size_t i=0;i<c->maps.size();++i)survey(f.path().filename().string(),int(i),c->maps[i]);}
  for(int level=0;level<CampaignChunkCount;++level)if(const auto m=campaignMap(level))survey("campaign",level,m);
  r.metric("lifting doors under a higher ceiling",total);r.metric("nothing over them now",free);r.metric("not the plain tile head",changed);
  r.check("every shipped map's doors were surveyed",total>20,std::to_string(total));}
});
}
}
