#include "World.h"
#include "CustomCampaign.h"
#include "../renderer/GlassLight.h"
#include <cmath>
#include <ostream>
#include <string>
// Every kind of glass there is, in every place a map may ask for it: a window wall, a pane, a solid. And the drawn sheets meet
// themselves at their edges, because the one time one did not it took a week to see and then could not be unseen.
// --each-test=glass-looks, and engine.glass-looks in the lab.
namespace retro {
bool testGlassLooks(std::ostream& report){
 bool ok=true;auto check=[&](bool c,const std::string& what){report<<(c?"PASS ":"FAIL ")<<what<<'\n';ok&=c;return c;};
 const auto text=[](const std::string& lines){std::string t="--- CUSTOM_CAMPAIGN_DATA_START ---\nFORMAT|2\nCAMPAIGN|Glass|0\nMAP|0|Glass|3|3|12|16|0|0|3.4|0.05|industrial_night|0|0|0|0|0\nLAYER|0|0|Floor|0|0\n";
  for(int row=0;row<24;++row){std::string r(24,'.');r.front()=r.back()='#';if(row==0||row==23||row==12)r=std::string(24,'#');t+="ROW|0|0|"+std::to_string(row)+"|"+r+"\n";}
  return t+lines+"--- CUSTOM_CAMPAIGN_DATA_END ---\n";};
 const auto refused=[&](const std::string& line){try{(void)loadCustomCampaignText(text(line+"\n"),"Glass.rmc");return false;}catch(const std::exception&){return true;}};
 constexpr const char* words[]={"clear","dirty","tinted","frosted","wired","block","diamond","roundel","honeycomb","stained"};
 std::string panes;for(int i=0;i<10;++i)panes+="BREAKABLE|0|"+std::to_string(2+i*2)+"|6|"+std::to_string(3+i*2)+"|6.03|0|2|17|0|"+(i==4?"1":"0")+"|broke"+std::to_string(i)+"||glaze="+words[i]+(i>4?"|glass=2f6fb5":"")+"\n";
 const std::string wall="GLAZING|0|2|12|14|13|0|3.4|cols=6|rows=2|pane=l|panes=bloh|glass=c03020|glasses=-,2f6fb5,-,3c8f4a\n";
 const std::string solid="STRUCT|0|3|18|4|18.05|0|2|0|17|1|||glaze=stained\nPRIM|0|column|8|18|0|1|1|2|0|17|1|glaze=honeycomb|glass=d88a20\n";
 const auto campaign=loadCustomCampaignText(text(panes+wall+solid),"Glass.rmc");const World w(0,campaign->maps.at(0));
 {bool all=w.breakables().size()>=10;for(int i=0;all&&i<10;++i)all=w.breakables()[size_t(i)].glaze==Glaze(i)&&w.breakables()[size_t(i)].glass==(i>4?0x2f6fb5:-1);check(all,"a pane is every kind it says, and the colour");
  bool named=true;for(int i=0;i<int(Glaze::Count);++i){Glaze back{};named&=parseGlazeWord(glazeWord(Glaze(i)),back)&&back==Glaze(i);}check(named&&int(Glaze::Count)==10,"every kind has a word, and the word means it");
  check(w.breakableLimit(5)>4*w.breakableLimit(6),"glass block takes more breaking than leaded glass ("+std::to_string(int(w.breakableLimit(5)))+" against "+std::to_string(int(w.breakableLimit(6)))+")");}
 {std::vector<Breakable> in;for(const auto& b:w.breakables())if(b.y1>11.9f&&b.y2<13.1f)in.push_back(b);
  check(in.size()==12,"the window wall has its twelve panes ("+std::to_string(in.size())+")");
  if(in.size()==12)check(in[0].glaze==Glaze::Block&&in[1].glaze==Glaze::Diamond&&in[2].glaze==Glaze::Roundel&&in[3].glaze==Glaze::Honeycomb&&in[4].glaze==Glaze::Diamond&&in[0].glass==0xc03020&&in[1].glass==0x2f6fb5&&in[2].glass==0xc03020&&in[3].glass==0x3c8f4a&&in[11].glass==0xc03020,
   "each pane has its own kind and colour, and the rest have the wall's");}
 {int stained=0,honey=0;for(const auto& s:w.structures()){stained+=s.glaze==Glaze::Stained&&s.material==17&&s.glass<0;honey+=s.glaze==Glaze::Honeycomb&&s.glass==0xd88a20;}check(stained==1&&honey>=1,"a glass wall and a glass column take it too");}
 check(refused("STRUCT|0|3|18|4|18.05|0|2|0|3|1|||glaze=diamond"),"a concrete wall may not be leaded");
 check(refused("STRUCT|0|3|18|4|18.05|0|2|0|17|1|||glaze=frosted")&&refused("BREAKABLE|0|3|18|4|18.03|0|2|17|0|0|b||glaze=lace")&&refused("GLAZING|0|2|12|14|13|0|3.4|pane=z")&&refused("GLAZING|0|2|12|14|13|0|3.4|glasses=c03020,plum"),"a word nobody knows is said to be one");
 // ---- The sheets ----
 for(Glaze g:{Glaze::Diamond,Glaze::Roundel,Glaze::Honeycomb,Glaze::Stained}){const std::string what=glazeWord(g);const int n=leaded::Side;
  const auto plain=leaded::sheet(g,-1),blue=leaded::sheet(g,0x2f6fb5);const auto lum=[](std::uint32_t p){return int((p>>16)&255)+int((p>>8)&255)+int(p&255);};
  // Across the join a texel is no further from its neighbour than texels inside are from theirs.
  double inside=0,join=0;for(int y=0;y<n;++y){join+=std::abs(lum(plain[size_t(y*n)])-lum(plain[size_t(y*n+n-1)]))+std::abs(lum(plain[size_t(y)])-lum(plain[size_t((n-1)*n+y)]));
   for(int x=1;x<n;++x)inside+=std::abs(lum(plain[size_t(y*n+x)])-lum(plain[size_t(y*n+x-1)]))+std::abs(lum(plain[size_t(x*n+y)])-lum(plain[size_t((x-1)*n+y)]));}
  inside/=double(n-1);check(join<inside*2.5+n*4,what+": the sheet meets itself ("+std::to_string(int(join/n))+" a texel at the join, "+std::to_string(int(inside/n))+" inside)");
  const auto metal=leaded::sheet(g,-1,true);int lead=0,through=0;double b=0,r=0;for(int i=0;i<n*n;++i){const bool solid=(metal[size_t(i)]>>24)>128;lead+=solid;through+=!solid&&(plain[size_t(i)]>>24)<240;b+=blue[size_t(i)]&255;r+=(blue[size_t(i)]>>16)&255;}
  check(lead>n*n/50&&lead<n*n/2&&through>n*n/3,what+": lead you cannot see through, and glass you can ("+std::to_string(lead*100/(n*n))+"% lead)");check(b>r*1.15,what+": blue when it is asked to be");}
 // ---- What the light has to say about it ----
 {const auto lit=loadCustomCampaignText(text("BREAKABLE|0|3|6|4|6.03|0|2|17|0|0|red||glass=c03020\nBREAKABLE|0|6|6|7|6.03|0|2|17|0|0|plain|\nBREAKABLE|0|9|6|10|6.03|0|2|17|0|0|church||glaze=stained\n"
   "STRUCT|0|3|16|5|16.05|0|2|0|17|1|||glass=2f6fb5|angle=45\nSTRUCT|0|9|16|11|18|2|2.05|0|17|1|||glass=3c8f4a\n"),"Light.rmc");World room(0,lit->maps.at(0));
  auto all=glasslight::panes(room);check(all.size()==4,"plain glass has nothing to say about light, and the coloured panes do ("+std::to_string(all.size())+")");
  const auto say=[](Point3 c){char b[64];std::snprintf(b,sizeof(b)," (%.2f %.2f %.2f)",c.x,c.y,c.z);return std::string(b);};
  const auto ask=[&](Point3 a,Point3 b){return glasslight::through(all,a,b);};
  const Point3 red=ask({3.5f,5,1},{3.5f,8,1}),beside=ask({4.5f,5,1},{4.5f,8,1}),clear=ask({6.5f,5,1},{6.5f,8,1}),over=ask({3.5f,5,2.1f},{3.5f,8,2.4f});
  check(red.x>.7f&&red.y<.15f&&red.z<.15f,"light through red glass is red"+say(red));
  check(beside.x==1&&beside.y==1&&clear.x==1&&clear.z==1&&over.y==1,"and beside it, over it and through a clear pane it is not");
  // The angled wall: (4,16.025) is its middle, and its far ends are not where an upright one would have them.
  const Point3 slant=ask({3.4f,14.6f,1},{3.4f,16.2f,1}),square=ask({4.9f,15.6f,1},{4.9f,16.4f,1});check(slant.z>slant.x*2&&square.x==1,"a wall at an angle colours the light where it stands"+say(slant));
  const Point3 sky=ask({10,17,0},{10,17,3.2f});check(sky.y>sky.x*1.5f&&sky.y>sky.z*1.5f,"a pane overhead does it too"+say(sky));
  glasslight::Table t;std::vector<std::array<float,16>> lamps(2);lamps[0]={3.5f,8,2.5f,4};lamps[1]={20,20,2.5f,3};glasslight::fill(t,all,lamps);
  const int first=int(t.of[0]>>8),count=int(t.of[0]&255u);bool has=false;for(int i=0;i<count;++i)has|=int(t.list[first+i])==2; // (walls are listed before panes)
  check(t.head[0]==4&&has&&count<4&&t.of[1]==0&&(t.of[glasslight::Lamps]&255u)==4,"a lamp is told about the glass it can reach, and the sun about all of it");
  check(t.pane[2*4+3][3]>=0||t.pane[0*4+3][3]>=0||t.pane[1*4+3][3]>=0||t.pane[3*4+3][3]>=0,"the church window brings its picture");
  // Shot out, it is a hole, and the light is a lamp's again.
  for(int i=0;i<400&&room.breakableIntact(0);++i)room.damageBreakable(0,25);
  all=glasslight::panes(room);const Point3 gone=ask({3.5f,5,1},{3.5f,8,1});check(!room.breakableIntact(0)&&gone.y==1,"break the red pane and the light is white again");}
 return ok;}
}
