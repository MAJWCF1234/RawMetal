// Standing water as it is drawn (scene.frag, post.frag), on the campaign's own basins.
//
// water-look: a still of each kind of water there is, from the bank. For looking at, but two of them are measured: the bed of
// the treatment tank has to show through (its grain: 2.3 when water was paint, 6 when it was clean, 3.4 since the 47 tank was given a clarity of 4) and the bed of the foul one must not.
// water-wake: Coolant Return with somebody wading through it, a round into it and a body falling in.
#include "lab/Lab.h"
#include "lab/LabAccess.h"
#include "lab/LabFixture.h"
#include "world/CampaignExport.h"
#include "world/CustomCampaign.h"
#include "game/EngineRegressionScene.h"
#include <cmath>
#include <cstdio>
#include <fstream>
namespace retro::lab {
namespace {
const bool look=add({.name="water-look",.summary="a still of each of the campaign's basins: clear, deep, foul, wide, and two from under it",
 .fixtures={"water-look-cool","water-look-cooldown","water-look-loop","water-look-treat","water-look-drain","water-look-sump","water-look-tower","water-look-foul","water-look-under","water-look-up","water-look-coast","water-look-acre","water-look-pond"},
 .capture=[](Scene& s,const Frame& f){if(f.index!=5)return;s.shoot("look");
  // How much changes from one pixel to the fourth along, in the bottom middle of the picture, where there is only water.
  double grain=0;int n=0;for(int y=f.height*7/10;y<f.height*98/100;++y)for(int x=f.width*26/100;x<f.width*73/100;++x){auto l=[&](int at){const auto p=f.pixels[size_t(y)*f.width+at];return int(p>>16&255)*.3+int(p>>8&255)*.59+int(p&255)*.11;};grain+=std::fabs(l(x+4)-l(x));++n;}
  s.board["water-look.grain"]=grain/std::max(1,n);},
 .metrics=[](Scene& s,Report& r){const double g=s.board["water-look.grain"];r.metric("grain",g);const std::string& name=s.fixture->name;char b[48];std::snprintf(b,sizeof b,"grain %.2f",g);
  if(name.find("treat")!=std::string::npos)r.check("the bed shows through clear water",g>3,b);if(name.find("foul")!=std::string::npos)r.check("and not through foul water",g<3,b);}});
const bool wake=add({.name="water-wake",.summary="a wader's wake, a round and a fall on the coolant, filmed",.fixtures={"water-wake"},
 .step=[](Scene& s,float){Game& g=s.g();const Vec2 o=g.chunkOffset(g.level());const float z=g.world().waterSurface(12,11);
  if(s.frame==10)LabAccess::waterSplash(g,{11.6f,10.6f,z},1.f,WaterSplashKind::Shot);
  if(s.frame==30)LabAccess::waterSplash(g,{12.6f,12.2f,z},2.4f,WaterSplashKind::Entry);
  if(s.frame>=50&&s.frame<140){const Vec2 p{8.2f+(s.frame-50)*.03f,9.8f+(s.frame-50)*.018f};LabAccess::waterField(g).shoulder(p+o,.27f,{1.8f,1.08f},1.f/60);}},
 .capture=[](Scene& s,const Frame& f){if(f.index==26)s.shoot("shot");if(f.index==56)s.shoot("fall");if(f.index==100)s.shoot("wake");if(f.index==139)s.shoot("wake-later");},
 .metrics=[](Scene& s,Report& r){r.check("the water is moving",s.g().waterField().awake());}});
// water-record (standalone): the artist's knobs on a WATER record are read, held to their ranges, and written back.
const bool record=add({.name="water-record",.summary="WATER's clarity, colour, waves and foam: read, refused out of range, written back as they were",.standalone=+[]{
 std::ofstream report("water-record-test.txt");bool passed=true;auto check=[&](bool ok,const std::string& name){report<<(ok?"PASS ":"FAIL ")<<name<<'\n';passed&=ok;};
 auto room=regression::room();room->waterVolumes.push_back({3,6,11,14,-1.2f,-.05f});const std::string plain=exportRmc("Water",{{room,-1}}).text;
 const size_t at=plain.find("\nWATER|"),end=plain.find('\n',at+1);if(at==std::string::npos){check(false,"a WATER record is exported");return false;}
 // (Named fields want FORMAT|2, which goes before the CAMPAIGN line.)
 auto with=[&](const std::string& tail){std::string text=plain.substr(0,end)+tail+plain.substr(end);if(text.find("FORMAT|2")==std::string::npos)text.insert(text.find("CAMPAIGN|"),"FORMAT|2\n");return text;};auto first=[](const std::string& text){return loadCustomCampaignText(text,"water-record")->maps.front();};
 auto refused=[&](const std::string& tail){try{first(with(tail));return false;}catch(const std::exception&){return true;}};
 const auto old=first(plain)->waterVolumes.front();check(old.clarity==0&&old.colour==-1&&old.waves==1&&old.foam==1&&std::fabs(old.sight()-9)<.01f,"a record without them is water as it comes");
 const auto map=first(with("|0.25|clarity=4.5|colour=#3FA7B0|waves=2|foam=0"));const auto v=map->waterVolumes.front();
 check(v.murk==.25f&&v.clarity==4.5f&&v.colour==0x3FA7B0&&v.waves==2&&v.foam==0&&v.sight()==4.5f,"all four are read");
 check(refused("|clarity=0.01")&&refused("|waves=9")&&refused("|foam=-1")&&refused("|colour=teal"),"nonsense is refused");
 const auto again=first(exportRmc("Water",{{map,-1}}).text);const auto differences=compareAuthoredMaps(*map,*again,true);for(const auto& d:differences)report<<"  "<<d<<'\n';
 const auto w=again->waterVolumes.front();check(w.clarity==v.clarity&&w.colour==v.colour&&w.waves==v.waves&&w.foam==v.foam&&differences.empty(),"exported and loaded again they are the same");
 return passed;}});
}
}
