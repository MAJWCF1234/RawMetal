#include "SkyboxCatalog.h"
#include "CustomCampaign.h"
#include "Primitives.h"
#include "PrefabTransform.h"
#include "../audio/SoundBank.h"
#include "../core/PackedResource.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cwctype>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace retro {
namespace {
constexpr std::string_view DataStart="--- CUSTOM_CAMPAIGN_DATA_START ---";
// Whatever you write below this line gets thrown away. No error, no warning. Ask me how I know.
constexpr std::string_view DataEnd="--- CUSTOM_CAMPAIGN_DATA_END ---";

std::string readText(const std::filesystem::path& path){
 std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("cannot open custom campaign");
 file.seekg(0,std::ios::end);auto end=file.tellg();if(end<0)throw std::runtime_error("cannot size custom campaign");auto size=std::uint64_t(static_cast<std::streamoff>(end));
 if(size>8ull*1024ull*1024ull)throw std::runtime_error("custom campaign is larger than 8 MB");
 file.seekg(0);std::string text(size_t(size),'\0');if(!text.empty()&&!file.read(text.data(),std::streamsize(text.size())))throw std::runtime_error("cannot read custom campaign");
 return text;
}
std::vector<std::string> fields(std::string_view line){
 std::vector<std::string> out;size_t start=0;
 for(size_t i=0;i<=line.size();++i)if(i==line.size()||line[i]=='|'){out.emplace_back(line.substr(start,i-start));start=i+1;}
 return out;
}
std::string decode(std::string_view value){
 auto hex=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return 10+c-'a';if(c>='A'&&c<='F')return 10+c-'A';return -1;};
 std::string out;out.reserve(value.size());
 for(size_t i=0;i<value.size();++i){
  if(value[i]=='%'&&i+2<value.size()){int a=hex(value[i+1]),b=hex(value[i+2]);if(a>=0&&b>=0){out.push_back(char(a*16+b));i+=2;continue;}}
  out.push_back(value[i]);
 }return out;
}
// SIGN_ART pixels: base64 of RGBA bytes, exactly width x height of them.
bool signPicture(std::string_view text,int width,int height,SignPicture& out){
 if(width<1||height<1||width>256||height>256||width*height>65536)return false;
 auto value=[](char c)->int{if(c>='A'&&c<='Z')return c-'A';if(c>='a'&&c<='z')return c-'a'+26;if(c>='0'&&c<='9')return c-'0'+52;if(c=='+')return 62;if(c=='/')return 63;return -1;};
 std::vector<unsigned char> bytes;bytes.reserve(text.size()*3/4);unsigned acc=0;int bits=0;
 for(char c:text){if(c=='=')break;int v=value(c);if(v<0)return false;acc=(acc<<6)|unsigned(v);bits+=6;if(bits>=8){bits-=8;bytes.push_back((acc>>bits)&255);}}
 if(bytes.size()!=size_t(width)*height*4)return false;
 out.width=width;out.height=height;out.pixels.resize(size_t(width)*height);
 for(size_t i=0;i<out.pixels.size();++i)out.pixels[i]=(std::uint32_t(bytes[i*4+3])<<24)|(std::uint32_t(bytes[i*4])<<16)|(std::uint32_t(bytes[i*4+1])<<8)|bytes[i*4+2];
 return true;
}
int integer(const std::vector<std::string>& f,size_t index,const char* label){
 if(index>=f.size())throw std::runtime_error(std::string("missing ")+label);size_t used=0;int value=0;
 try{value=std::stoi(f[index],&used);}catch(...){throw std::runtime_error(std::string("invalid ")+label);}
 if(used!=f[index].size())throw std::runtime_error(std::string("invalid ")+label);return value;
}
float number(const std::vector<std::string>& f,size_t index,const char* label){
 if(index>=f.size())throw std::runtime_error(std::string("missing ")+label);size_t used=0;float value=0;
 try{value=std::stof(f[index],&used);}catch(...){throw std::runtime_error(std::string("invalid ")+label);}
 if(used!=f[index].size()||!std::isfinite(value)||std::fabs(value)>100000)throw std::runtime_error(std::string("invalid ")+label);return value;
}
bool boolean(const std::vector<std::string>& f,size_t index,const char* label){
 int v=integer(f,index,label);if(v!=0&&v!=1)throw std::runtime_error(std::string("invalid ")+label);return v!=0;
}
// "#1234567" names a state by its id (stateId's hash) instead of its spelling:
// what the campaign exporter writes for a state whose name it does not know.
// It loads back to the identical state. Any other text is hashed as a name.
// Every state name the file spells, so a map written back out keeps its names (CampaignExport.cpp stateReference):
// a map whose only source is its file has no C++ name table behind it.
thread_local std::vector<std::pair<StateId,std::string>>* spelledStates=nullptr;
StateId spelled(std::string_view name){const StateId id=stateId(name);if(spelledStates&&!name.empty())spelledStates->emplace_back(id,std::string(name));return id;}
bool rawState(std::string_view value,StateId& id){
 if(value.size()<2||value[0]!='#')return false;std::uint64_t n=0;
 for(char c:value.substr(1)){if(c<'0'||c>'9')return false;n=n*10+unsigned(c-'0');if(n>0xffffffffull)return false;}
 id=StateId(n);return true;
}
StateId stateField(std::string_view raw){auto value=decode(raw);StateId id=0;return rawState(value,id)?id:spelled(value);}
StateId scriptName(const std::vector<std::string>& f,size_t index,const char* label){
 if(index>=f.size())throw std::runtime_error(std::string("missing ")+label);auto value=decode(f[index]);
 if(StateId id=0;rawState(value,id)){if(!id)throw std::runtime_error(std::string("invalid ")+label);return id;}
 if(value.empty()||value.size()>96||!std::all_of(value.begin(),value.end(),[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c=='/';}))throw std::runtime_error(std::string("invalid ")+label);
 return spelled(value);
}
std::uint64_t campaignKey(std::string value){
 std::transform(value.begin(),value.end(),value.begin(),[](unsigned char c){return char(std::tolower(c));});
 // Saves made while a pack was still "Name.txt" must keep loading after it is renamed "Name.rmc".
 constexpr std::string_view packExtension=".rmc";
 if(value.size()>packExtension.size()&&value.ends_with(packExtension))value.replace(value.size()-packExtension.size(),packExtension.size(),".txt");
 std::uint64_t h=1469598103934665603ull;for(unsigned char c:value){h^=c;h*=1099511628211ull;}return h;
}
std::shared_ptr<AuthoredMapData> mapAt(std::vector<std::shared_ptr<AuthoredMapData>>& maps,const std::vector<std::string>& f,size_t field=1){
 int index=integer(f,field,"map index");if(index<0||index>=WorldChunkCapacity)throw std::runtime_error("custom campaign map index outside engine capacity");
 if(size_t(index)>=maps.size())maps.resize(size_t(index)+1);
 if(!maps[size_t(index)])maps[size_t(index)]=std::make_shared<AuthoredMapData>();
 return maps[size_t(index)];
}
// ---- Multiplayer (docs/Systems/multiplayer.md): named fields only, map format 2 ----
//   MULTIPLAYER|deathmatch=1|coop=1|dmmap=-1|maxplayers=8|fraglimit=20|timelimit=10|friendlyfire=0
//   SPAWN|map=0|x=12.5|y=4|z=0|yaw=90|team=0
// Every MULTIPLAYER field may be left out (its default stands). A SPAWN needs map, x and y:
// x and y are metres in that map (0-24), z the floor the player stands on (as the MAP's spawn
// height), yaw degrees (0 east, 90 south), team 0 any. The map numbers are checked once every
// MAP is read. The fields themselves ride on map 0 like every campaign-wide record's, so the
// exporter writes them back as they were written.
constexpr int MultiplayerSpawnLimit=64;
double multiplayerValue(const NamedField& f,double lo,double hi,bool whole){
 const auto& v=f.value;double value=0;const auto r=std::from_chars(v.data(),v.data()+v.size(),value);
 auto range=[&]{auto t=[](double d){char b[32];auto e=std::to_chars(b,b+sizeof b,d);return std::string(b,e.ptr);};return t(lo)+" to "+t(hi);};
 if(v.empty()||r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!std::isfinite(value))throw std::runtime_error("named field "+f.key+"="+v+": not a number");
 if(whole&&value!=std::floor(value))throw std::runtime_error("named field "+f.key+"="+v+": use a whole number");
 if(value<lo||value>hi)throw std::runtime_error("named field "+f.key+"="+v+": must be "+range());
 return value;
}
bool multiplayerFlag(const NamedField& f){
 if(f.value=="1")return true;if(f.value=="0")return false;
 throw std::runtime_error("named field "+f.key+"="+f.value+": use 1 (on) or 0 (off)");
}
void readMultiplayerRecord(const std::string& tag,const NamedFields& named,MultiplayerSettings& mp){
 std::vector<std::string> seen;
 for(const auto& f:named){
  if(std::find(seen.begin(),seen.end(),f.key)!=seen.end())throw std::runtime_error(tag+" gives "+f.key+"= twice");seen.push_back(f.key);}
 auto has=[&](const char* key){return std::find(seen.begin(),seen.end(),key)!=seen.end();};
 if(tag=="MULTIPLAYER"){
  for(const auto& f:named){const auto& k=f.key;
   if(k=="deathmatch")mp.deathmatch=multiplayerFlag(f);
   else if(k=="coop")mp.coop=multiplayerFlag(f);
   else if(k=="dmmap")mp.deathmatchMap=int(multiplayerValue(f,-1,WorldChunkCapacity-1,true));
   else if(k=="maxplayers")mp.maxPlayers=int(multiplayerValue(f,2,16,true));
   else if(k=="fraglimit")mp.fragLimit=int(multiplayerValue(f,0,999,true));
   else if(k=="timelimit")mp.timeLimitMinutes=float(multiplayerValue(f,0,120,false));
   else if(k=="friendlyfire")mp.friendlyFire=multiplayerFlag(f);
   else if(k=="downed"){if(f.value!="bleed"&&f.value!="respawn")throw std::runtime_error("MULTIPLAYER downed="+f.value+" is not bleed or respawn");mp.bleeds=f.value=="bleed";}
   else if(k=="bots")mp.bots=int(multiplayerValue(f,0,15,true));
   else if(k=="botskill")mp.botSkill=int(multiplayerValue(f,0,2,true));
   else if(k=="stamina")mp.stamina=float(multiplayerValue(f,0,600,false));
   else if(k=="bleed")mp.bleed=float(multiplayerValue(f,5,600,false));
   else throw std::runtime_error("MULTIPLAYER has no field "+k+" (it takes deathmatch, coop, dmmap, maxplayers, fraglimit, timelimit, friendlyfire, downed, bleed, stamina, bots, botskill)");}
  return;}
 for(const char* key:{"map","x","y"})if(!has(key))throw std::runtime_error(std::string("SPAWN needs ")+key+"= (map, x and y; z, yaw and team may be left out)");
 if(mp.spawns.size()>=size_t(MultiplayerSpawnLimit))throw std::runtime_error("too many SPAWN records (at most "+std::to_string(MultiplayerSpawnLimit)+")");
 MultiplayerSpawn s;
 for(const auto& f:named){const auto& k=f.key;
  if(k=="map")s.map=int(multiplayerValue(f,0,WorldChunkCapacity-1,true));
  else if(k=="x")s.x=float(multiplayerValue(f,0,World::Width,false));
  else if(k=="y")s.y=float(multiplayerValue(f,0,World::Height,false));
  else if(k=="z")s.z=float(multiplayerValue(f,-100,400,false));
  else if(k=="yaw")s.yaw=float(multiplayerValue(f,-360,360,false));
  else if(k=="team")s.team=int(multiplayerValue(f,0,4,true));
  else throw std::runtime_error("SPAWN has no field "+k+" (it takes map, x, y, z, yaw, team)");}
 mp.spawns.push_back(s);
}
AuthoredLayerData& layerAt(std::vector<std::shared_ptr<AuthoredMapData>>& maps,const std::vector<std::string>& f){
 auto map=mapAt(maps,f,1);int layer=integer(f,2,"layer index");if(layer<0||layer>31)throw std::runtime_error("invalid custom layer index");
 if(size_t(layer)>=map->layers.size())map->layers.resize(size_t(layer)+1);return map->layers[size_t(layer)];
}
// ---- Prefabs (map format 2): PrefabTransform.h, which the Campaign Builder shares to take kits apart ----
#include "CustomCampaignMachinery.inc"
using PrefabPlacement=prefab::Placement;
const prefab::Transform* prefabTransform(std::string_view tag){return prefab::transformFor(tag);}
bool prefabReferences(std::string_view tag){return prefab::references(tag);}
void placePrefabRecord(std::vector<std::string>& g,const PrefabPlacement& at){prefab::placeRecord(g,at);}
}

int armScriptedCleanup(AuthoredMapData& map){
 int armed=0;
 for(size_t i=0;i<map.actorTracks.size();++i){auto& t=map.actorTracks[i];
  if(t.platform||t.ai.mode!=ActorAiMode::Scripted||t.health>0||!cleanupActorVisual(t.visual)||t.keys.empty())continue;
  // A body laid out on its track (every key the dead clip) is already dead.
  if(std::all_of(t.keys.begin(),t.keys.end(),[](const ActorKey& k){return k.clip==4;}))continue;
  t.health=60;
  // One of the Cleanup force, as its armed men are (CampaignChapterContainmentA caGuard): they do not turn on him.
  if(t.ai.faction==AiFaction::Unspecified)t.ai.faction=AiFaction::Raider;
  if(!t.damageState)t.damageState=actorTrackState(t.timerState,i,"damage");
  if(!t.deadState)t.deadState=actorTrackState(t.timerState,i,"dead");
  ++armed;
 }
 return armed;
}
std::shared_ptr<const CustomCampaign> loadCustomCampaignText(std::string text,std::string sourceFile){
 std::vector<std::pair<StateId,std::string>> spellings;struct Collect{std::vector<std::pair<StateId,std::string>>* was;Collect(std::vector<std::pair<StateId,std::string>>* s):was(spelledStates){spelledStates=s;}~Collect(){spelledStates=was;}} collect(&spellings);
 auto start=text.find(DataStart),end=text.find(DataEnd);
 if(start==std::string::npos||end==std::string::npos||end<=start)throw std::runtime_error("missing CUSTOM_CAMPAIGN_DATA markers");
 start+=DataStart.size();std::istringstream stream(text.substr(start,end-start));std::string line;
 auto campaign=std::make_shared<CustomCampaign>();campaign->sourceFile=std::move(sourceFile);campaign->key=campaignKey(campaign->sourceFile);
 std::vector<std::shared_ptr<AuthoredMapData>> maps;bool sawCampaign=false;std::array<bool,WorldChunkCapacity> declared{};
 std::vector<std::pair<int,int>> guardTargets;std::shared_ptr<TerrainShape> terrain;
 auto horizons=std::make_shared<std::vector<Horizon>>();std::vector<std::pair<int,std::string>> horizonWanted; // MAP horizon=, resolved once every HORIZON is read
 // Test leads named by panel socket and prop terminal, seated once every fixture and prop is read.
 struct Seat{std::shared_ptr<AuthoredMapData> map;size_t lead;int panel;std::string socket,terminal;};std::vector<Seat> seats;
 // Sign pictures by name, and the signs that wear one (resolved after the last record).
 struct MaterialArt {std::shared_ptr<AuthoredMapData> map;size_t index;int line;};std::vector<MaterialArt> materialArt;
 std::map<std::string,std::shared_ptr<const SignPicture>> art;std::vector<std::pair<std::shared_ptr<AuthoredMapData>,size_t>> artUsers;
 // Errors name the file line, counted from the top, so an author can find the record.
 // The stream opens on the rest of the start marker's line, so that first read brings this to the marker's line.
 int lineNumber=int(std::count(text.begin(),text.begin()+std::ptrdiff_t(start),'\n'));
 // ---- Map format 2 (EntityTraits.h): the FORMAT record, named fields, names, prefabs ----
 int format=1;bool sawRecord=false,sawMultiplayer=false;
 // Named fields of the campaign-wide records (CAMPAIGN, TERRAIN...), kept on map 0 once it exists.
 std::vector<std::pair<std::string,NamedFields>> campaignFields;std::map<std::string,int> campaignOrdinals;
 std::map<std::pair<const AuthoredMapData*,std::string>,int> ordinals;
 // Records with a name and custom properties (or a frozen flag), given their states once every MAP is read.
 struct Named {std::shared_ptr<AuthoredMapData> map;int mapIndex;std::shared_ptr<EntityTraits> traits;std::string key;};std::vector<Named> namedEntities;
 // @entity.key in a script: resolved once every record (and name) is read.
 struct PropertyRef {std::shared_ptr<AuthoredMapData> map;int mapIndex;size_t event,slot;bool action;std::string text;int line;};std::vector<PropertyRef> propertyRefs;
 auto propertyRef=[](std::string_view v){return v.size()>3&&v[0]=='@'&&v.find('.')!=std::string_view::npos;};
 // Prefab blocks: their lines as written, by name, with the line each came from.
 struct PrefabLine {int line;std::string text;};std::map<std::string,std::vector<PrefabLine>> prefabs;std::string openPrefab;
 // After a record is read: its named fields kept by key, its name filed, its overrides attached.
 auto noteRecord=[&](const std::string& tag,const std::vector<std::string>& f,const NamedFields& namedFields){
  const bool global=tag=="CAMPAIGN"||tag=="STORM"||tag=="TERRAIN"||tag=="TERRAIN_FLAT"||tag=="TERRAIN_SCULPT"||tag=="TERRAIN_CUT"||tag=="CAVE"||tag=="HORIZON"||tag=="GROUND"||tag=="SIGN_ART"||tag=="MULTIPLAYER"||tag=="SPAWN"||tag=="SHIFT"||tag=="SHIFT_SAY"||tag=="TASK";
  if(global){if(namedFields.empty())++campaignOrdinals[tag];else{const int ordinal=campaignOrdinals[tag]++;
    campaignFields.emplace_back(tag=="SIGN_ART"?recordFieldKey(tag,"*",0)+"/"+decode(f[1]):recordFieldKey(tag,"*",ordinal),namedFields);
    if(findNamedField(namedFields,"name"))throw std::runtime_error("a campaign-wide record takes no name");parseEntityTraits(tag,namedFields);}
   return;}
  auto map=mapAt(maps,f);const int mapIndex=integer(f,1,"map index");
  std::string parent;int ordinal=-1;
  auto eventIndex=[&]{const auto id=scriptName(f,2,"event name");for(size_t i=0;i<map->scriptEvents.size();++i)if(map->scriptEvents[i].id==id)return std::to_string(i);return std::string("?");};
  if(tag.rfind("ACTOR_",0)==0||tag=="SEQUENCE_SIGHT"||tag=="ANIM_KEY")parent=f[2];
  else if(tag=="SCRIPT_REQUIRE"||tag=="SCRIPT_TRIGGER"||tag=="SCRIPT_ACTION")parent=eventIndex();
  else if(tag=="DIALOGUE_REPLY"){const auto node=stateField(f[2]);for(size_t i=0;i<map->dialogue.size();++i)if(map->dialogue[i].id==node)parent=std::to_string(i);}
  else if(tag=="ROW"){parent=f[2];ordinal=integer(f,3,"row index");}
  if(ordinal<0)ordinal=ordinals[{map.get(),tag+"/"+parent}]++;
  if(namedFields.empty())return;
  map->recordFields[recordFieldKey(tag,parent,ordinal)]=namedFields;
  auto traits=std::make_shared<EntityTraits>(parseEntityTraits(tag,namedFields));traits->map=mapIndex;
  if(!traits->name.empty()){
   if(const auto* other=map->entity(traits->name))throw std::runtime_error("the name "+traits->name+" is already taken on map "+std::to_string(mapIndex)+" (by a "+other->tag+"); names are unique per map");
   map->entityNames.push_back({traits->name,tag,ordinal});
   if(!traits->properties.empty()||(traits->frozen>=0&&tag=="CLUTTER"))namedEntities.push_back({map,mapIndex,traits,traits->name});}
  // A record without a name keeps its properties under its id key ("#prop:3", Game::entityIdKey).
  else if(!traits->properties.empty()){std::string kind=tag=="CLUTTER"?"prop":tag;for(auto& c:kind)c=char(std::tolower(static_cast<unsigned char>(c)));
   namedEntities.push_back({map,mapIndex,traits,"#"+kind+":"+std::to_string(ordinal)});}
  const bool overrides=traits->looks()||traits->physical()||traits->body()||traits->scale!=1||traits->solid>=0;
  // Things whose systems read overrides carry them; every record keeps its fields and name.
  if(tag=="FIXTURE"){auto& plant=map->fixtures.back();plant.traits=traits;
   // Nothing grows out of clean concrete. The slab round it is broken and there is soil in the hole, as under the Growth brush.
   if(traits->rooted&&plant.base>-1.5f&&plant.base<.25f&&map->wearMarks.size()<size_t(WearMark::Limit)){WearMark m;m.kind=WearMark::Decay;m.x1=m.x2=plant.position.x;m.y1=m.y2=plant.position.y;
    m.width=std::clamp(std::max(plant.width,plant.depth)*traits->scale*2.6f+.5f,1.1f,5.f);m.amount=.92f;   // the stroke fades at its rim, and a break you cannot see past the leaves is no break
    m.roots=true;map->wearMarks.push_back(m);}}
  else if(tag=="CLUTTER")map->clutterSpawns.back().traits=traits;
  else if(tag=="CREATURE"){map->creatureSpawns.back().traits=traits;
   if(traits->model>=0&&map->creatureSpawns.back().kind!=CreatureKind::Transformed)throw std::runtime_error("body= is for the Transformed (creature kind 7)");}
  else if(tag=="ACTOR")map->actorTracks.back().traits=traits;
  else if(tag=="ANIM_SPAWN"&&(traits->looks()||traits->eyeshine!=-1))map->animSpawns.back().look=traits;
  if(overrides&&(tag=="FIXTURE"||tag=="CLUTTER"||tag=="CREATURE"||tag=="ACTOR"))map->entityTraits=true;
 };
 // A finish named on a STAIR or LAYER: a structure material (World.h finishMaterialAllowed); absent, -1.
 auto finishField=[](const NamedFields& fields,const char* key){
  const auto* field=findNamedField(fields,key);if(!field)return -1;
  int value=-1;const auto& v=field->value;const auto end=v.data()+v.size();const auto r=std::from_chars(v.data(),end,value);
  if(v.empty()||r.ec!=std::errc{}||r.ptr!=end||!finishMaterialAllowed(value))throw std::runtime_error(std::string(key)+"="+v+" is not a finish; use a structure material 0-51 (not 1, 4, 6, 9, 17 or 30) or a debug material 54-80");
  return value;};
 // A material turn (turn=, treadturn=, deckturn=, wallturn=...): degrees the texture is turned on
 // its faces, kept in [0, 360); absent, 0 (the texture runs as it always has).
 const auto fixedField=[](const NamedFields& fields){const auto* field=findNamedField(fields,"fixed");if(!field)return false;
  const auto& v=field->value;if(v=="1"||v=="yes")return true;if(v=="0"||v=="no")return false;throw std::runtime_error("fixed="+v+" is 1 or 0");};
 auto turnField=[](const NamedFields& fields,const char* key){
  const auto* field=findNamedField(fields,key);if(!field)return 0.f;
  float value=0;const auto& v=field->value;const auto end=v.data()+v.size();const auto r=std::from_chars(v.data(),end,value);
  if(v.empty()||r.ec!=std::errc{}||r.ptr!=end||!(value>=-360.f&&value<=360.f))throw std::runtime_error(std::string(key)+"="+v+" is not a turn; use degrees from 0 to 360 (90 turns it a quarter)");
  value=std::fmod(value,360.f);if(value<0)value+=360.f;return value;};
 auto parseRecord=[&](std::vector<std::string> f,const NamedFields& namedFields){
  const std::string tag=f[0];
  // A field the exporter appends to an older record (empty or absent keeps the default).
  auto given=[&](size_t i){return f.size()>i&&!f[i].empty();};
  if(tag=="CAMPAIGN"){
   if(f.size()<3)throw std::runtime_error("malformed CAMPAIGN record");campaign->name=decode(f[1]);campaign->startMap=integer(f,2,"campaign start map");sawCampaign=true;
  }else if(tag=="MAP"){
   if(f.size()<17)throw std::runtime_error("malformed MAP record");auto map=mapAt(maps,f);map->name=decode(f[2]);
   int index=integer(f,1,"map index");if(declared[size_t(index)])throw std::runtime_error("duplicate MAP record");declared[size_t(index)]=true;
   map->definition.origin={number(f,3,"origin x"),number(f,4,"origin y")};
   map->definition.playerStart={number(f,5,"spawn x"),number(f,6,"spawn y")};map->definition.spawnHeight=number(f,7,"spawn z");
   int environment=integer(f,8,"environment");if(environment<0||environment>1)throw std::runtime_error("invalid custom environment");map->definition.environment=Environment(environment);
   map->definition.ceiling=number(f,9,"ceiling");map->definition.ambient=number(f,10,"ambient");map->skybox=decode(f[11]);
   map->openNorth=boolean(f,12,"north boundary");map->openSouth=boolean(f,13,"south boundary");map->openWest=boolean(f,14,"west boundary");map->openEast=boolean(f,15,"east boundary");
   map->definition.lift=boolean(f,16,"lift flag");
   if(f.size()>=18)map->definition.residencyGroup=integer(f,17,"residency group");
   if(f.size()>=19){int style=integer(f,18,"floor material");if(style<0||style>1)throw std::runtime_error("invalid floor material");map->definition.floorMaterial=FloorMaterial(style);}
   if(f.size()>=20){int cue=integer(f,19,"music cue");if(cue<0||cue>=int(MusicCue::Count))throw std::runtime_error("invalid music cue");map->definition.musicCue=MusicCue(cue);}
   if(f.size()>=21)map->definition.spawnYaw=number(f,20,"spawn yaw");
   if(f.size()>=22)map->definition.spawnPitch=number(f,21,"spawn pitch");
   if(f.size()>=23)map->definition.startUnarmed=boolean(f,22,"start unarmed");
   // |hazeR|hazeG|hazeB|hazeDensity: the map's own air (all four, or none for the environment's).
   if(f.size()>=24&&!f[23].empty()){if(f.size()<27)throw std::runtime_error("a map haze needs its red, green, blue and density");
    map->definition.haze={number(f,23,"haze red"),number(f,24,"haze green"),number(f,25,"haze blue"),number(f,26,"haze density")};
    if(map->definition.haze[3]<0||!validHaze(map->definition.haze))throw std::runtime_error("map haze channels must be 0 through 1 and density 0 through 0.1");}
   // |wetness: the floors' sheen and puddles, 0 dry through 1 flooded (empty for the default).
   if(f.size()>=28&&!f[27].empty()){map->definition.wetness=number(f,27,"wetness");if(!(map->definition.wetness>=0&&map->definition.wetness<=1))throw std::runtime_error("map wetness must be 0 through 1");}
   // sun_turn= sun_height= sun_strength= sun_colour= clouds= wildlife= music= grade=: the sky and the grade, changed for this map.
   auto skyNumber=[&](const char* key,float& value,float lo,float hi){const auto* field=findNamedField(namedFields,key);if(!field)return;
    float v=0;const auto& t=field->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);
    if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||!(v>=lo&&v<=hi)){std::ostringstream why;why<<key<<"="<<t<<" is not a number from "<<lo<<" to "<<hi;throw std::runtime_error(why.str());}
    value=v;};
   auto skySwitch=[&](const char* key,int& value){const auto* field=findNamedField(namedFields,key);if(!field)return;
    if(field->value!="0"&&field->value!="1")throw std::runtime_error(std::string(key)+"="+field->value+" is not 1 or 0");value=field->value=="1";};
   skyNumber("sun_turn",map->definition.sunTurn,-360,360);skyNumber("sun_height",map->definition.sunHeight,1,90);skyNumber("sun_strength",map->definition.sunStrength,0,6);
   skySwitch("clouds",map->definition.clouds);{int fade=1;skySwitch("edgefade",fade);map->definition.edgeFade=fade!=0;}{int land=1;skySwitch("land",land);map->definition.land=land!=0;}skySwitch("wildlife",map->definition.wildlife);skyNumber("music",map->definition.musicLevel,0,1);skyNumber("grade",map->definition.grade,0,1);skyNumber("dark_vision",map->definition.darkVision,0,1);skyNumber("stamina",map->definition.stamina,0,600);skyNumber("climb",map->definition.climb,0,2.5f);
   if(const auto* field=findNamedField(namedFields,"sun_colour")){std::string hex=decode(field->value);if(!hex.empty()&&hex[0]=='#')hex.erase(0,1);
    unsigned value=0;const auto r=std::from_chars(hex.data(),hex.data()+hex.size(),value,16);
    if(hex.size()!=6||r.ec!=std::errc{}||r.ptr!=hex.data()+hex.size())throw std::runtime_error("sun_colour="+field->value+" is not a colour; use RRGGBB, like FFD9A0");
    map->definition.sunColour={float(value>>16)/255.f,float(value>>8&255u)/255.f,float(value&255u)/255.f};}
   if(const auto* field=findNamedField(namedFields,"horizon"))horizonWanted.emplace_back(integer(f,1,"map index"),decode(field->value));
   // |view: how far the map is seen, metres (empty for the engine's own; 20 through 1500).
   if(f.size()>=29&&!f[28].empty()){map->definition.viewDistance=number(f,28,"view distance");if(!(map->definition.viewDistance>=20&&map->definition.viewDistance<=1500))throw std::runtime_error("map view distance must be 20 through 1500 metres");}
  }else if(tag=="TERRAIN"){
   // TERRAIN|seed|base|amplitude|scale|roughness: the campaign's outdoor heightfield.
   if(f.size()!=6)throw std::runtime_error("malformed TERRAIN record");if(!terrain)terrain=std::make_shared<TerrainShape>();
   terrain->seed=std::uint32_t(integer(f,1,"terrain seed"));terrain->base=number(f,2,"terrain base");terrain->amplitude=number(f,3,"terrain amplitude");
   terrain->scale=number(f,4,"terrain scale");terrain->roughness=number(f,5,"terrain roughness");
   // fine=1: heights to the centimetre instead of the metre (TerrainField.h).
   if(const auto* fine=findNamedField(namedFields,"fine")){if(fine->value!="0"&&fine->value!="1")throw std::runtime_error("fine="+fine->value+" is not 1 or 0");terrain->fine=fine->value=="1";}
   if(terrain->base<World::TerrainMinZ+2||terrain->base>World::TerrainMaxZ-4||terrain->amplitude<0||terrain->amplitude>28||terrain->scale<6||terrain->scale>400||terrain->roughness<0||terrain->roughness>.9f)throw std::runtime_error("terrain parameters out of range");
   if(terrain->base-terrain->amplitude<World::TerrainMinZ+1||terrain->base+terrain->amplitude>World::TerrainMaxZ-2)throw std::runtime_error("TERRAIN[0] base="+std::to_string(terrain->base)+" amplitude="+std::to_string(terrain->amplitude)+" height range leaves [-29,28] (campaign-wide, all maps)");
  }else if(tag=="TERRAIN_FLAT"){
   // TERRAIN_FLAT|x1|y1|x2|y2|height|blend in world metres: a level pad or road.
   if(f.size()!=7)throw std::runtime_error("malformed TERRAIN_FLAT record");if(!terrain)terrain=std::make_shared<TerrainShape>();
   TerrainFlat flat{number(f,1,"flat x1"),number(f,2,"flat y1"),number(f,3,"flat x2"),number(f,4,"flat y2"),number(f,5,"flat height"),number(f,6,"flat blend")};
   if(flat.x2<flat.x1||flat.y2<flat.y1||flat.blend<0||flat.blend>60||flat.height<World::TerrainMinZ+2||flat.height>World::TerrainMaxZ-4)throw std::runtime_error("invalid TERRAIN_FLAT");
   if(terrain->flats.size()>=512)throw std::runtime_error("too many TERRAIN_FLAT records");terrain->flats.push_back(flat);
  }else if(tag=="TERRAIN_SCULPT"){
   // TERRAIN_SCULPT|x|y|cols|rows|offsets in world metres: raised and lowered ground, one
   // offset a metre cell in decimetres (N*v repeats), added after the flats (TerrainField.h).
   if(f.size()!=6)throw std::runtime_error("malformed TERRAIN_SCULPT record");if(!terrain)terrain=std::make_shared<TerrainShape>();
   TerrainSculpt sculpt{integer(f,1,"sculpt x"),integer(f,2,"sculpt y"),integer(f,3,"sculpt columns"),integer(f,4,"sculpt rows"),{}};
   if(sculpt.cols<1||sculpt.rows<1||sculpt.cols*sculpt.rows>TerrainSculptMaxCells||std::abs(sculpt.x)>100000||std::abs(sculpt.y)>100000)throw std::runtime_error("invalid TERRAIN_SCULPT grid");
   std::string why;if(!parseTerrainSculptValues(f[5],size_t(sculpt.cols*sculpt.rows),sculpt.offsets,why))throw std::runtime_error("invalid TERRAIN_SCULPT: "+why);
   if(terrain->sculpts.size()>=512)throw std::runtime_error("too many TERRAIN_SCULPT records");terrain->sculpts.push_back(std::move(sculpt));
  }else if(tag=="TERRAIN_CUT"){
   // TERRAIN_CUT|x1|y1|x2|y2|bottom[|top] in world metres: a square hole in the land (TerrainField.h).
   if(f.size()!=6&&f.size()!=7)throw std::runtime_error("malformed TERRAIN_CUT record");if(!terrain)terrain=std::make_shared<TerrainShape>();
   TerrainCut cut{number(f,1,"cut x1"),number(f,2,"cut y1"),number(f,3,"cut x2"),number(f,4,"cut y2"),number(f,5,"cut bottom")};
   if(f.size()==7&&!f[6].empty()){cut.top=number(f,6,"cut top");if(!(cut.top<=World::TerrainMaxZ+1))throw std::runtime_error("TERRAIN_CUT top is over the highest land there is ("+std::to_string(World::TerrainMaxZ+1)+"); leave it out for a hole open to the sky");}
   for(float v:{cut.x1,cut.y1,cut.x2,cut.y2})if(!std::isfinite(v)||std::abs(v)>100000)throw std::runtime_error("TERRAIN_CUT point out of range");
   for(float side:{cut.x2-cut.x1,cut.y2-cut.y1})if(!(side>=TerrainCutLeast-.001f&&side<=TerrainCutMost+.001f))throw std::runtime_error("a TERRAIN_CUT is 1 to 96 metres a side");
   if(!(cut.bottom>=World::TerrainMinZ+1&&cut.bottom<=World::TerrainMaxZ))throw std::runtime_error("TERRAIN_CUT bottom is "+std::to_string(World::TerrainMinZ+1)+" to "+std::to_string(World::TerrainMaxZ));
   if(!(cut.top-cut.bottom>=1-.001f))throw std::runtime_error("a TERRAIN_CUT is at least a metre from bottom to top");
   if(terrain->cuts.size()>=256)throw std::runtime_error("too many TERRAIN_CUT records");terrain->cuts.push_back(cut);
  }else if(tag=="CAVE"){
   // CAVE|op|x1|y1|z1|x2|y2|z2|radius[|rough[|strength]] in world metres: a tunnel carved into the land (carve),
   // filled back (fill), its wall pulled (move), evened (smooth) or floored (flatten); CaveField.h.
   if(f.size()<9||f.size()>11)throw std::runtime_error("malformed CAVE record");if(!terrain)terrain=std::make_shared<TerrainShape>();
   CaveStroke cave;cave.op=caveOpFromWord(f[1]);if(cave.op<0)throw std::runtime_error("CAVE op is carve, fill, move, smooth or flatten, not "+f[1]);
   cave.x1=number(f,2,"cave x1");cave.y1=number(f,3,"cave y1");cave.z1=number(f,4,"cave z1");cave.x2=number(f,5,"cave x2");cave.y2=number(f,6,"cave y2");cave.z2=number(f,7,"cave z2");cave.radius=number(f,8,"cave radius");
   if(f.size()>=10&&!f[9].empty())cave.rough=number(f,9,"cave rough");if(f.size()>=11&&!f[10].empty())cave.strength=number(f,10,"cave strength");
   for(float v:{cave.x1,cave.y1,cave.x2,cave.y2})if(!std::isfinite(v)||std::abs(v)>100000)throw std::runtime_error("CAVE point out of range");
   for(float v:{cave.z1,cave.z2})if(!std::isfinite(v)||v<World::TerrainMinZ||v>World::TerrainMaxZ)throw std::runtime_error("CAVE height out of range ("+std::to_string(World::TerrainMinZ)+" to "+std::to_string(World::TerrainMaxZ)+")");
   if(!(cave.radius>=CaveMinRadius&&cave.radius<=CaveMaxRadius)||!(cave.rough>=0&&cave.rough<=1)||!(cave.strength>=0&&cave.strength<=1))throw std::runtime_error("CAVE radius is 0.5 to 8 m, rough and strength 0 to 1");
   if(std::hypot(cave.x2-cave.x1,cave.y2-cave.y1)>64)throw std::runtime_error("a CAVE stroke is at most 64 m long");
   if(terrain->caves.size()>=size_t(CaveMaxStrokes))throw std::runtime_error("too many CAVE records");terrain->caves.push_back(cave);
  }else if(tag=="HORIZON"){
   // HORIZON|depth|spacing|rise|model,model,...: what lies past the edge (Horizon.h). With set= it is for the maps
   // that ask for it (MAP horizon=); without, for every outdoor map on the land, as it always was.
   if(f.size()!=5&&f.size()!=4)throw std::runtime_error("malformed HORIZON record"); // no models: the empty last field may be gone
   Horizon h;h.depth=number(f,1,"horizon depth");h.spacing=number(f,2,"horizon spacing");h.rise=number(f,3,"horizon rise");
   if(h.depth<0||h.depth>1500)throw std::runtime_error("HORIZON depth must be 0 through 1500 metres");
   if(h.spacing<2||h.spacing>200)throw std::runtime_error("HORIZON spacing must be 2 through 200 metres");
   if(h.rise<-400||h.rise>400)throw std::runtime_error("HORIZON rise must be -400 through 400 metres");
   if(f.size()>4){std::stringstream list(f[4]);std::string item;
    while(std::getline(list,item,',')){int model=std::stoi(item);if(model<0||model>=FacilityModelCount)throw std::runtime_error("invalid HORIZON model");h.models.push_back(model);}}
   auto word=[&](const char* key){const auto* field=findNamedField(namedFields,key);return field?decode(field->value):std::string();};
   auto part=[](const char* key,const std::string& t,float lo,float hi){float v=0;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);
    if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||!(v>=lo&&v<=hi)){std::ostringstream why;why<<"HORIZON "<<key<<"="<<t<<" is not a number from "<<lo<<" to "<<hi;throw std::runtime_error(why.str());}
    return v;};
   auto metres=[&](const char* key,float& value,float lo,float hi){if(findNamedField(namedFields,key))value=part(key,word(key),lo,hi);};
   auto finish=[&](const char* key,int& value){if(!findNamedField(namedFields,key))return;const float m=part(key,word(key),0,255);
    if(m!=std::floor(m)||!finishMaterialAllowed(int(m)))throw std::runtime_error(std::string("HORIZON ")+key+"="+word(key)+" is not a structure material");value=int(m);};
   h.set=word("set");if(findNamedField(namedFields,"set")&&(!validEntityName(h.set)||h.set=="none"))throw std::runtime_error("HORIZON set="+h.set+" is not a name: a letter, then letters, digits, _ or -");
   metres("floor",h.floor,-400,400);metres("rough",h.rough,0,60);metres("roof",h.roof,-400,800);
   if(word("ground")=="none")h.ground=Horizon::None;else finish("ground",h.ground);
   finish("roof_material",h.roofMaterial);finish("tower_material",h.towerMaterial);metres("tower_size",h.towerSize,4,120);metres("lights",h.lights,0,1);metres("gap",h.gap,0,1000);
   auto span=[&](const char* key,float& low,float& high,float lo,float hi,float alone){if(!findNamedField(namedFields,key))return;const auto t=word(key);const auto comma=t.find(',');
    high=part(key,comma==std::string::npos?t:t.substr(comma+1),lo,hi);low=comma==std::string::npos?std::max(lo,high*alone):part(key,t.substr(0,comma),lo,hi);if(low>high)std::swap(low,high);};
   span("towers",h.towerLow,h.towerHigh,0,800,.4f);span("model_size",h.sizeLow,h.sizeHigh,.1f,60,.6f);
   if(h.set.empty()&&!terrain)terrain=std::make_shared<TerrainShape>(); // the old record alone has always meant land
   // Two with one name: the last speaks, as it did when there could only be one.
   const auto same=std::find_if(horizons->begin(),horizons->end(),[&](const Horizon& other){return other.set==h.set;});
   if(same!=horizons->end()&&!h.set.empty())throw std::runtime_error("two HORIZON records are called set="+h.set);
   if(same!=horizons->end())*same=std::move(h);else horizons->push_back(std::move(h));
  }else if(tag=="GROUND"){
   // GROUND|x1|y1|x2|y2|kind|edge in world metres: kind 0 short grass, 1 leafy
   // grass, 2 clover, 3 wild, 4 dry dirt, 5 forest litter, 6 gravel, 7 mud, 8 meadow.
   if(f.size()!=7)throw std::runtime_error("malformed GROUND record");if(!terrain)terrain=std::make_shared<TerrainShape>();
   GroundPaint paint{number(f,1,"ground x1"),number(f,2,"ground y1"),number(f,3,"ground x2"),number(f,4,"ground y2"),integer(f,5,"ground kind"),number(f,6,"ground edge")};
   if(paint.x2<paint.x1||paint.y2<paint.y1||paint.kind<0||paint.kind>GroundMeadow||paint.edge<0||paint.edge>8)throw std::runtime_error("invalid GROUND");
   if(terrain->ground.size()>=1024)throw std::runtime_error("too many GROUND records");terrain->ground.push_back(paint);
  }else if(tag=="VISIBLE_GROUP"){
   if(f.size()!=3)throw std::runtime_error("malformed VISIBLE_GROUP record");auto map=mapAt(maps,f);
   int group=integer(f,2,"visible residency group");if(group<0)throw std::runtime_error("visible residency group must be nonnegative");
   auto& groups=map->visibleResidencyGroups;if(std::find(groups.begin(),groups.end(),group)==groups.end())groups.push_back(group);
  }else if(tag=="SURFACE"){
   // SURFACE|map|wall|floor|ceiling: World.h surface sets, -1 keeps the default;
   // 0 concrete, 1 pressure, 2 brick, 3 clinic tile, 4 lab panel, 5 rock,
   // 6 corrugated, 7 office plaster, 8 mine timber, 9 ancient stone, 10-12 clinic
   // paint over a teal, green or maroon dado band, 13-16 foundry, pressure hall, gantry and service finishes.
   if(f.size()!=5)throw std::runtime_error("malformed SURFACE record");auto map=mapAt(maps,f);
   int wall=integer(f,2,"wall surface"),floor=integer(f,3,"floor surface"),ceiling=integer(f,4,"ceiling surface");
   for(int surface:{wall,floor,ceiling})if(surface<SurfaceDefault||surface>=SurfaceCount)throw std::runtime_error("invalid surface; use -1 through 16");
   map->wallSurface=wall;map->floorSurface=floor;map->ceilingSurface=ceiling;
   // wallturn= floorturn= ceilingturn=: each set's texture turned (planks across the room).
   map->wallTurn=turnField(namedFields,"wallturn");map->floorTurn=turnField(namedFields,"floorturn");map->ceilingTurn=turnField(namedFields,"ceilingturn");
   // skirting= skirtheight=: a board along the foot of the walls. Nobody notices one until it is missing.
   map->skirting=finishField(namedFields,"skirting");
   if(const auto* field=findNamedField(namedFields,"skirtheight")){float h=0;const auto& v=field->value;const auto r=std::from_chars(v.data(),v.data()+v.size(),h);
    if(v.empty()||r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!(h>=.03f&&h<=1.f))throw std::runtime_error("skirtheight="+v+" is not a height; use 0.03 to 1 (metres)");
    if(map->skirting<0)throw std::runtime_error("skirtheight= needs skirting= (the board's material)");map->skirtHeight=h;}
  }else if(tag=="AI"){
   // AI|map|name|kind|x1|y1|x2|y2|bottom|top: an AI over a zone of the map (ScriptDefinition.h AiAgent). kind:
   // director. Named fields: pressure= (0-1, how hard it pushes), calm= (seconds it leaves between beats),
   // peak= (seconds after which it calls a beat whatever it reads), lights= (1: it drives the zone's lamps).
   if(f.size()!=10)throw std::runtime_error("malformed AI record");auto map=mapAt(maps,f);AiAgent ai;
   ai.name=decode(f[2]);ai.id=scriptName(f,2,"AI name");ai.level=integer(f,1,"map index");
   for(const auto& other:maps)if(other)for(const auto& previous:other->aiAgents)if(previous.id==ai.id)throw std::runtime_error("duplicate AI name "+ai.name);
   if(decode(f[3])!="director")throw std::runtime_error("unknown AI kind "+decode(f[3])+"; use director");
   ai.x1=number(f,4,"AI x1");ai.y1=number(f,5,"AI y1");ai.x2=number(f,6,"AI x2");ai.y2=number(f,7,"AI y2");ai.bottom=number(f,8,"AI bottom");ai.top=number(f,9,"AI top");
   if(ai.x1<0||ai.y1<0||ai.x2>World::Width||ai.y2>World::Height||ai.x1>=ai.x2||ai.y1>=ai.y2||ai.bottom>=ai.top)throw std::runtime_error("AI "+ai.name+": its zone is outside the map or empty");
   auto knob=[&](const char* key,float& value,float lo,float hi){if(const auto* field=findNamedField(namedFields,key)){float v=0;const auto& t=field->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);
    if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||!(v>=lo&&v<=hi))throw std::runtime_error("AI "+ai.name+": "+key+"="+t+" must be "+std::to_string(lo)+" to "+std::to_string(hi));value=v;}};
   knob("pressure",ai.pressure,0,1);knob("calm",ai.calm,2,600);knob("peak",ai.peak,5,1800);knob("learns",ai.learns,0,1);float lights=1;knob("lights",lights,0,1);ai.lights=lights>=.5f;
   if(ai.peak<ai.calm)throw std::runtime_error("AI "+ai.name+": peak= must be at least calm=");
   ai.tension=stateId(ai.name+"_tension");ai.inside=stateId(ai.name+"_inside");ai.beat=stateId(ai.name+"_beat");ai.quiet=stateId(ai.name+"_quiet");
   ai.pulse=stateId(ai.name+"_pulse");ai.mood=stateId(ai.name+"_mood");
   if(map->aiAgents.size()>=16)throw std::runtime_error("too many AIs on one map (16 at most)");map->aiAgents.push_back(std::move(ai));
  }else if(tag=="OBJECTIVE_TEXT"){
   if(f.size()!=4)throw std::runtime_error("malformed OBJECTIVE_TEXT record");auto map=mapAt(maps,f);auto id=scriptName(f,2,"objective name");auto label=decode(f[3]);
   if(label.empty()||label.size()>120||!std::all_of(label.begin(),label.end(),[](unsigned char c){return c>=32&&c<=126;})||std::all_of(label.begin(),label.end(),[](char c){return c==' ';}))throw std::runtime_error("invalid objective text; use 1 to 120 printable ASCII characters");
   for(const auto&other:maps)if(other)for(const auto&text:other->objectiveTexts)if(text.id==id)throw std::runtime_error("duplicate objective name");
   if(map->objectiveTexts.size()>=128)throw std::runtime_error("too many objective texts");map->objectiveTexts.push_back({id,std::move(label)});
  }else if(tag=="DECAL"){
   // DECAL|map|job|fluid|plane|x|y|z|size|yaw[|alpha|door|r|g|b]: blood, goo, ichor or oil laid by hand, from the sheets a shot
   // creature's marks come from. job 0-5 pool splat burst streak drip drops; fluid 0-3 blood goo ichor oil; plane 0 floor 1 wall.
   if(f.size()<10||f.size()>15)throw std::runtime_error("malformed DECAL record");auto map=mapAt(maps,f);AuthoredDecal d;
   auto has=[&](size_t i){return f.size()>i&&!f[i].empty();};
   d.job=integer(f,2,"decal job");d.fluid=integer(f,3,"decal fluid");d.plane=integer(f,4,"decal plane");
   d.x=number(f,5,"decal x");d.y=number(f,6,"decal y");d.z=number(f,7,"decal z");d.size=number(f,8,"decal size");d.yaw=number(f,9,"decal yaw");
   if(has(10))d.alpha=number(f,10,"decal alpha");if(has(11))d.door=integer(f,11,"decal door");
   if(has(12)||has(13)||has(14)){if(!(has(12)&&has(13)&&has(14)))throw std::runtime_error("a DECAL colour needs red, green and blue");d.r=number(f,12,"decal red");d.g=number(f,13,"decal green");d.b=number(f,14,"decal blue");d.tinted=true;}
   if(d.job<0||d.job>5||d.fluid<0||d.fluid>3||d.plane<0||d.plane>1||!(d.size>=.02f&&d.size<=3.f)||!(d.alpha>=0&&d.alpha<=1)||d.door<-1||d.door>255||!(d.yaw>=-7&&d.yaw<=7)
     ||!(d.r>=0&&d.r<=1&&d.g>=0&&d.g<=1&&d.b>=0&&d.b<=1))throw std::runtime_error("invalid DECAL; job 0-5, fluid 0-3, plane 0-1, size .02-3, alpha 0-1, yaw within 7, door -1-255, colour 0-1");
   if(map->decals.size()>=256)throw std::runtime_error("too many decals");map->decals.push_back(d);
  }else if(tag=="ITEM_TEXT"){
   // ITEM_TEXT|map|item|name|text|kilograms: how a quest item reads in the backpack.
   if(f.size()!=6)throw std::runtime_error("malformed ITEM_TEXT record");auto map=mapAt(maps,f);auto id=scriptName(f,2,"item name");auto name=decode(f[3]),text=decode(f[4]);const float kg=number(f,5,"item weight");
   auto plain=[](const std::string&s){return std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32&&c<=126;});};
   if(name.empty()||name.size()>28||text.size()>140||!plain(name)||!plain(text)||!(kg>=0&&kg<=100))throw std::runtime_error("invalid ITEM_TEXT; a name of 1 to 28 and text of up to 140 plain characters, and 0 to 100 kilograms");
   for(const auto&other:maps)if(other)for(const auto&t:other->itemTexts)if(t.id==id)throw std::runtime_error("duplicate item name");
   if(map->itemTexts.size()>=64)throw std::runtime_error("too many item texts");ItemText item{id,std::move(name),std::move(text),kg};
   for(const auto& n:namedFields){const auto& k=n.key;
    if(k=="verb"){item.verb=decode(n.value);if(item.verb.empty()||item.verb.size()>9||!plain(item.verb))throw std::runtime_error("ITEM_TEXT verb= is one word of up to 9 characters");}
    else if(k=="health")item.health=float(multiplayerValue(n,0,100,false));else if(k=="speed")item.speed=float(multiplayerValue(n,1,1.5,false));
    else if(k=="stamina")item.stamina=float(multiplayerValue(n,1,10,false));else if(k=="seconds")item.seconds=float(multiplayerValue(n,0,3600,false));
    else if(k=="numb")item.numb=multiplayerFlag(n);else if(k=="mends")item.mends=multiplayerFlag(n);
    else if(k=="quiet")item.quiet=int(multiplayerValue(n,0,999,true));   // a suppressor, and how many rounds it is good for
    else if(k=="price")item.price=int(multiplayerValue(n,0,100000,true));else if(k=="look")item.look=int(multiplayerValue(n,0,FacilityModelCount-1,true));
    else throw std::runtime_error("ITEM_TEXT has no field "+k+" (it takes verb, health, speed, stamina, numb, mends, quiet, seconds, price, look)");}
   if((item.speed>1||item.stamina>1||item.numb)&&item.seconds<=0)throw std::runtime_error("ITEM_TEXT speed=, stamina= and numb= need seconds=, how long it lasts");
   map->itemTexts.push_back(std::move(item));
  }else if(tag=="SCRIPT_EVENT"){
   if(f.size()!=12)throw std::runtime_error("malformed SCRIPT_EVENT record");auto map=mapAt(maps,f);ScriptEvent event;event.id=scriptName(f,2,"script event name");event.level=integer(f,1,"map index");
   for(const auto&other:maps)if(other)for(const auto&previous:other->scriptEvents)if(previous.id==event.id)throw std::runtime_error("duplicate script event name");
   event.x1=number(f,3,"event x1");event.y1=number(f,4,"event y1");event.x2=number(f,5,"event x2");event.y2=number(f,6,"event y2");event.bottom=number(f,7,"event bottom");event.top=number(f,8,"event top");
   if(event.x1<0||event.y1<0||event.x2>World::Width||event.y2>World::Height||event.x1>=event.x2||event.y1>=event.y2||event.bottom>=event.top)throw std::runtime_error("map "+f[1]+" scriptEvent["+std::to_string(map->scriptEvents.size())+"] id="+std::to_string(event.id)+" bounds="+std::to_string(event.x1)+","+std::to_string(event.y1)+","+std::to_string(event.x2)+","+std::to_string(event.y2)+" bottom="+std::to_string(event.bottom)+" top="+std::to_string(event.top)+" invalid region");
   if(!f[9].empty())event.requireState=scriptName(f,9,"event gate state");event.requireValue=integer(f,10,"event gate value");
   if(event.requireValue< -100000||event.requireValue>100000||(!event.requireState&&event.requireValue!=1))throw std::runtime_error("invalid script event gate");event.requireEnemiesClear=boolean(f,11,"event enemy-clear gate");event.once=true;
   if(map->scriptEvents.size()>=128)throw std::runtime_error("too many script events");map->scriptEvents.push_back(std::move(event));
  }else if(tag=="SCRIPT_REQUIRE"){
   // SCRIPT_REQUIRE|map|event|name|op|value: one more gate on an event, ANDed with the
   // others unless SCRIPT_TRIGGER says any. op is = != < <= > >=. name is a state, or
   // @kills / @remaining (the event's map), @health or @map.
   if(f.size()!=6)throw std::runtime_error("malformed SCRIPT_REQUIRE record");auto map=mapAt(maps,f);auto eventId=scriptName(f,2,"require event name");
   auto event=std::find_if(map->scriptEvents.begin(),map->scriptEvents.end(),[&](const ScriptEvent&candidate){return candidate.id==eventId;});if(event==map->scriptEvents.end())throw std::runtime_error("SCRIPT_REQUIRE references an undeclared event");
   ScriptCondition c;using S=ScriptCondition::Source;using O=ScriptCondition::Op;const auto name=decode(f[3]);
   if(name=="@kills")c.source=S::Kills;else if(name=="@remaining")c.source=S::Remaining;else if(name=="@health")c.source=S::Health;else if(name=="@map")c.source=S::Map;
   // @squad_killed:NAME, @squad_alive:NAME, @squad_away:NAME count a squad of this map's actors (ACTOR_FACTION).
   else if(name.starts_with("@squad_")&&name.find(':')!=std::string::npos){const auto colon=name.find(':');const auto what=name.substr(0,colon),squad=name.substr(colon+1);
    c.source=what=="@squad_killed"?S::SquadKilled:what=="@squad_alive"?S::SquadAlive:what=="@squad_away"?S::SquadAway:S::State;
    if(c.source==S::State||squad.empty())throw std::runtime_error("unknown squad count "+name+"; use @squad_killed:NAME, @squad_alive:NAME or @squad_away:NAME");c.id=stateField(squad);}
   // @follower:NAME: 1 while that companion (CREATURE display=) is up and on this map.
   else if(name.starts_with("@follower:")&&name.size()>10){c.source=S::Follower;c.id=stateField(name.substr(10));}
   // @entity.key (map format 2): a named record's property, resolved once every name is read.
   else if(propertyRef(name)){c.id=1;propertyRefs.push_back({map,integer(f,1,"map index"),size_t(event-map->scriptEvents.begin()),event->conditions.size(),false,name,lineNumber});}
   // @props:GROUP and @worth:GROUP count what lies in the event's box (no group: anything loose); the rest count people.
   else if(name=="@props"||name.starts_with("@props:")||name=="@worth"||name.starts_with("@worth:")){c.source=name[1]=='p'?S::Props:S::Worth;if(name.size()>7)c.id=stateField(name.substr(7));}
   else if(name=="@players")c.source=S::Players;else if(name=="@players_here")c.source=S::PlayersHere;
   else if(name=="@crew_up")c.source=S::CrewUp;else if(name=="@crew_hurt")c.source=S::CrewHurt;else if(name=="@crew_down")c.source=S::CrewDown;
   else if(!name.empty()&&name[0]=='@')throw std::runtime_error("unknown SCRIPT_REQUIRE value; use a state name, @kills, @remaining, @health, @map, @props:GROUP, @worth:GROUP, @players, @players_here, @crew_up, @crew_hurt or @crew_down");
   else c.id=scriptName(f,3,"require state");
   const auto op=decode(f[4]);
   if(op=="="||op=="==")c.op=O::Equal;else if(op=="!=")c.op=O::NotEqual;else if(op=="<")c.op=O::Less;else if(op=="<=")c.op=O::LessEqual;else if(op==">")c.op=O::Greater;else if(op==">=")c.op=O::GreaterEqual;
   else throw std::runtime_error("invalid SCRIPT_REQUIRE comparison; use = != < <= > >=");
   c.value=integer(f,5,"require value");if(c.value< -100000||c.value>100000)throw std::runtime_error("invalid SCRIPT_REQUIRE value");
   if(event->conditions.size()>=8)throw std::runtime_error("too many SCRIPT_REQUIRE records for one event (8 at most)");event->conditions.push_back(c);
  }else if(tag=="SCRIPT_TRIGGER"){
   // SCRIPT_TRIGGER|map|event|where|match|repeat: where is box (default), map or campaign;
   // match is all (default) or any; repeat 1 fires each time the gates turn true.
   // Optional |once: 0 lets an event that does not repeat fire on every pass its gates hold.
   if(f.size()!=6&&f.size()!=7)throw std::runtime_error("malformed SCRIPT_TRIGGER record");auto map=mapAt(maps,f);auto eventId=scriptName(f,2,"trigger event name");
   auto event=std::find_if(map->scriptEvents.begin(),map->scriptEvents.end(),[&](const ScriptEvent&candidate){return candidate.id==eventId;});if(event==map->scriptEvents.end())throw std::runtime_error("SCRIPT_TRIGGER references an undeclared event");
   const auto where=decode(f[3]),match=decode(f[4]);
   if(where=="box"||where.empty())event->scope=ScriptEvent::Scope::Box;else if(where=="map")event->scope=ScriptEvent::Scope::Map;else if(where=="campaign")event->scope=ScriptEvent::Scope::Campaign;
   else throw std::runtime_error("invalid SCRIPT_TRIGGER scope; use box, map or campaign");
   if(match=="all"||match.empty())event->matchAny=false;else if(match=="any")event->matchAny=true;else throw std::runtime_error("invalid SCRIPT_TRIGGER match; use all or any");
   event->rearm=boolean(f,5,"trigger repeat");event->once=!event->rearm;if(given(6))event->once=boolean(f,6,"trigger once");
   if(const auto* players=findNamedField(namedFields,"players")){const auto v=decode(players->value);
    if(v=="all")event->allPlayers=true;else if(v=="any")event->allPlayers=false;else throw std::runtime_error("players="+players->value+" is not any or all");}
  }else if(tag=="SCRIPT_ACTION"){
   if(f.size()<4)throw std::runtime_error("malformed SCRIPT_ACTION record");auto map=mapAt(maps,f);auto eventId=scriptName(f,2,"action event name");
   auto event=std::find_if(map->scriptEvents.begin(),map->scriptEvents.end(),[&](const ScriptEvent&candidate){return candidate.id==eventId;});if(event==map->scriptEvents.end())throw std::runtime_error("script action references an undeclared event");
   ScriptAction action;const auto&kind=f[3];
   if(kind=="STATE"||kind=="OBJECTIVE"||kind=="ITEM"||kind=="ADD"||kind=="TAKE"){
    if(f.size()!=6)throw std::runtime_error("malformed named SCRIPT_ACTION record");action.value=integer(f,5,"action value");
    // STATE or ADD on @entity.key (map format 2) writes a named record's property.
    if(const auto target=decode(f[4]);propertyRef(target)&&(kind=="STATE"||kind=="ADD")){action.id=1;propertyRefs.push_back({map,integer(f,1,"map index"),size_t(event-map->scriptEvents.begin()),event->actions.size(),true,target,lineNumber});}
    else action.id=scriptName(f,4,"action name");
    if(kind=="STATE"){if(action.value< -100000||action.value>100000)throw std::runtime_error("invalid script state value");action.type=ScriptAction::Type::SetState;}
    else if(kind=="ADD"){if(action.value==0||action.value< -100000||action.value>100000)throw std::runtime_error("invalid ADD amount; use a non-zero whole number");action.type=ScriptAction::Type::AddState;}
    else if(kind=="OBJECTIVE"){if(action.value<0||action.value>3)throw std::runtime_error("invalid script objective status");action.type=ScriptAction::Type::SetObjective;}
    else if(kind=="TAKE"){if(action.value<1||action.value>99)throw std::runtime_error("invalid script item count");action.type=ScriptAction::Type::TakeItem;}
    else{if(action.value<1||action.value>99)throw std::runtime_error("invalid script item count");action.type=ScriptAction::Type::GiveItem;}
   }else if(kind=="MESSAGE"){
    // MESSAGE|text|seconds: a caption; {state_name} shows that state's value.
    if(f.size()!=6)throw std::runtime_error("malformed MESSAGE SCRIPT_ACTION record");action.type=ScriptAction::Type::ShowMessage;action.text=decode(f[4]);action.amount=number(f,5,"message seconds");
    if(action.text.empty()||action.text.size()>96||action.amount<.5f||action.amount>15)throw std::runtime_error("invalid MESSAGE; use 1-96 characters for 0.5-15 seconds");
    if(const auto* voice=findNamedField(namedFields,"voice"))action.voice=voice->value;
   }else if(kind=="TIP"){
    // TIP|text|seconds: an info line, the blue "i" at the lower right. {state_name} works here too.
    if(f.size()!=6)throw std::runtime_error("malformed TIP SCRIPT_ACTION record");action.type=ScriptAction::Type::ShowMessage;action.value=ScriptAction::Info;action.text=decode(f[4]);action.amount=number(f,5,"tip seconds");
    if(action.text.empty()||action.text.size()>120||action.amount<1||action.amount>20)throw std::runtime_error("invalid TIP; use 1-120 characters for 1-20 seconds");
   }else if(kind=="CHECKPOINT"||kind=="COMPLETE"||kind=="ENTER_CAMPAIGN"){
    if(f.size()!=4)throw std::runtime_error("malformed terminal SCRIPT_ACTION record");action.type=kind=="CHECKPOINT"?ScriptAction::Type::Checkpoint:kind=="COMPLETE"?ScriptAction::Type::CompleteCampaign:ScriptAction::Type::EnterMainCampaign;
   }else if(kind=="LIGHTS"){
    // LIGHTS|ai|mode|seconds: the lamps in that AI's zone: normal, flicker, dark or red, for the seconds (0: until changed).
    if(f.size()!=7)throw std::runtime_error("malformed LIGHTS SCRIPT_ACTION record");action.type=ScriptAction::Type::Lights;action.id=scriptName(f,4,"LIGHTS AI");
    const auto mode=decode(f[5]);action.value=mode=="normal"?0:mode=="flicker"?1:mode=="dark"?2:mode=="red"?3:-1;
    if(action.value<0)throw std::runtime_error("invalid LIGHTS mode; use normal, flicker, dark or red");action.amount=number(f,6,"LIGHTS seconds");
    if(action.amount<0||action.amount>600)throw std::runtime_error("invalid LIGHTS seconds; use 0 (until changed) to 600");
   }else if(kind=="NOISE"){
    // NOISE|sound|gain|where|heard: a bank sound near the player (behind, ahead) that monsters within heard metres hear.
    if(f.size()!=8)throw std::runtime_error("malformed NOISE SCRIPT_ACTION record");action.type=ScriptAction::Type::Noise;
    const auto* row=bankSound(decode(f[4]));if(!row)throw std::runtime_error("unknown NOISE sound "+decode(f[4]));action.sound=row->sound;
    action.amount=number(f,5,"NOISE gain");const auto where=decode(f[6]);action.index=where=="behind"?0:where=="ahead"?1:where=="lead"?2:where=="haunt"?3:where=="nook"?4:where=="alone"?5:-1;action.value=integer(f,7,"NOISE heard metres");
    if(action.index<0||action.amount<=0||action.amount>4||action.value<0||action.value>60)throw std::runtime_error("invalid NOISE; gain 0-4, where behind, ahead, lead, haunt, nook or alone, heard 0-60 m");
   }else if(kind=="LATER"){
    // LATER|state|value|seconds: sets the state to the value that many seconds after the event fires.
    if(f.size()!=7)throw std::runtime_error("malformed LATER SCRIPT_ACTION record");action.type=ScriptAction::Type::Later;action.id=scriptName(f,4,"LATER state");
    action.value=integer(f,5,"LATER value");action.amount=number(f,6,"LATER seconds");
    if(action.value< -100000||action.value>100000||action.amount<.1f||action.amount>3600)throw std::runtime_error("invalid LATER; seconds 0.1-3600");
   }else if(kind=="SEAL"){
    // SEAL|state|value: sets the state and swings shut every door on the map that waits on it and is locked by it now.
    if(f.size()!=6)throw std::runtime_error("malformed SEAL SCRIPT_ACTION record");action.type=ScriptAction::Type::Seal;action.id=scriptName(f,4,"SEAL state");
    action.value=integer(f,5,"SEAL value");if(action.value< -100000||action.value>100000)throw std::runtime_error("invalid SEAL value");
   }else if(kind=="RETREAT"){
    // RETREAT|squad|x|y|z: one living member of the squad leaves for the spot on foot; past the map's edge is the map next door.
    if(f.size()!=8)throw std::runtime_error("malformed RETREAT SCRIPT_ACTION record");action.type=ScriptAction::Type::Retreat;if(f[4].empty())throw std::runtime_error("RETREAT names a squad");action.id=stateField(f[4]);
    action.position={number(f,5,"RETREAT x"),number(f,6,"RETREAT y")};action.z=number(f,7,"RETREAT z");
    if(std::fabs(action.position.x-12)>60||std::fabs(action.position.y-12)>60)throw std::runtime_error("invalid RETREAT spot; at most two maps away (-48 to 72)");
   }else if(kind=="SEND"){
    // SEND|who|x|y|z|yaw|state: the companion of that name (CREATURE display=) goes and stands there; state is 1 while it does.
    if(f.size()!=10)throw std::runtime_error("malformed SEND SCRIPT_ACTION record");action.type=ScriptAction::Type::Send;action.text=decode(f[4]);
    action.position={number(f,5,"SEND x"),number(f,6,"SEND y")};action.z=number(f,7,"SEND z");action.amount=number(f,8,"SEND yaw");action.id=scriptName(f,9,"SEND state");
    if(action.text.empty()||action.text.size()>32||action.position.x<0||action.position.y<0||action.position.x>24||action.position.y>24)throw std::runtime_error("invalid SEND; name a companion and a spot on this map");
   }else if(kind=="SHAKE"){
    if(f.size()!=5)throw std::runtime_error("malformed SHAKE SCRIPT_ACTION record");action.type=ScriptAction::Type::Shake;action.amount=number(f,4,"shake amount");
    if(action.amount<=0||action.amount>3)throw std::runtime_error("invalid shake amount; use more than 0 up to 3");
   }else if(kind=="RAW"){
    // RAW|type|state|value|index|creature|x|y|z|amount|sound|text: any action exactly as the
    // engine holds it (ScriptAction), for what the kinds above can not say (doors, sounds, spawns).
    if(f.size()!=15)throw std::runtime_error("malformed RAW SCRIPT_ACTION record");int type=integer(f,4,"action type");
    if(type<0||type>ScriptAction::LastType)throw std::runtime_error("invalid RAW action type");action.type=ScriptAction::Type(type);
    if(given(5))action.id=stateField(f[5]);action.value=integer(f,6,"action value");action.index=integer(f,7,"action index");
    int creature=integer(f,8,"action creature");if(creature<0||creature>=CreatureKindCount)throw std::runtime_error("invalid RAW action creature");action.enemyKind=CreatureKind(creature);
    action.position={number(f,9,"action x"),number(f,10,"action y")};action.z=number(f,11,"action z");action.amount=number(f,12,"action amount");
    int sound=integer(f,13,"action sound");if(sound<0||sound>=int(Sound::Count))throw std::runtime_error("invalid RAW action sound");action.sound=Sound(sound);action.text=decode(f[14]);
   }else throw std::runtime_error("unknown script action type");
   if(event->actions.size()>=16)throw std::runtime_error("too many actions for script event");event->actions.push_back(action);
  }else if(tag=="SIGN"){
   // SIGN|map|x|y|z|width|height|yaw|title|subtitle|colour[|style|icon|ink|art]: the
   // designer's plate style, symbol, lettering colour (0 = the style's) and SIGN_ART picture.
   if(f.size()<11||f.size()>15)throw std::runtime_error("malformed SIGN record");auto map=mapAt(maps,f);
   AuthoredSign sign;sign.position={number(f,2,"sign x"),number(f,3,"sign y")};sign.z=number(f,4,"sign z");
   sign.width=number(f,5,"sign width");sign.height=number(f,6,"sign height");sign.yaw=number(f,7,"sign yaw");
   sign.title=decode(f[8]);sign.subtitle=decode(f[9]);sign.accent=std::uint32_t(integer(f,10,"sign accent"))|0xff000000u;
   if(given(11))sign.style=integer(f,11,"sign style");if(given(12))sign.icon=integer(f,12,"sign symbol");
   if(given(13))sign.ink=std::uint32_t(integer(f,13,"sign ink"))&0xffffffu;if(sign.ink)sign.ink|=0xff000000u;
   if(given(14))sign.art=decode(f[14]);
   if(sign.style<0||sign.style>6||sign.icon<0||sign.icon>10)throw std::runtime_error("invalid sign style or symbol");
   if(sign.width<=0||sign.height<=0)throw std::runtime_error("invalid sign dimensions");
   if(!sign.art.empty())artUsers.push_back({map,map->signs.size()});
   map->signs.push_back(std::move(sign));
  }else if(tag=="AMBIENT"){
   // AMBIENT|map|sound|x|y|z|gain|radius[|mode|every|spread|state|value]: a bank sound (audio/SoundBank.h) placed
   // in the map. mode 0 a looping bed, 1 now and then (every..every+spread seconds), 2 once each time state = value.
   if(f.size()<8||f.size()>13)throw std::runtime_error("malformed AMBIENT record");auto map=mapAt(maps,f);
   const auto* row=bankSound(decode(f[2]));if(!row)throw std::runtime_error("unknown AMBIENT sound "+decode(f[2]));
   AmbientEmitter a;a.sound=row->sound;a.position={number(f,3,"ambient x"),number(f,4,"ambient y")};a.z=number(f,5,"ambient z");a.gain=number(f,6,"ambient gain");a.radius=number(f,7,"ambient radius");
   a.mode=given(8)?integer(f,8,"ambient mode"):row->loop?AmbientEmitter::Loop:AmbientEmitter::Random;
   if(given(9))a.every=number(f,9,"ambient every");if(given(10))a.spread=number(f,10,"ambient spread");if(given(11))a.state=stateField(f[11]);if(given(12))a.value=integer(f,12,"ambient value");
   if(a.gain<=0||a.gain>4||a.radius<=0||a.radius>60||a.mode<AmbientEmitter::Loop||a.mode>AmbientEmitter::OnState||(a.mode==AmbientEmitter::Random&&(a.every<.5f||a.every>3600||a.spread<0||a.spread>3600)))throw std::runtime_error("invalid AMBIENT gain, radius, mode or timing");
   if(a.mode==AmbientEmitter::Loop&&!row->loop)throw std::runtime_error("AMBIENT sound "+std::string(row->name)+" is a single sound, not a loop (use mode 1 or 2)");
   if(a.mode==AmbientEmitter::OnState&&!a.state)throw std::runtime_error("AMBIENT mode 2 needs a state");
   map->ambients.push_back(a);
  }else if(tag=="SHOT"){
   // SHOT|map|name|ax|ay|az|turn|tilt|seconds|bx|by|bz|bturn|btilt[|claire]|when=STATE[|zoom=|zoomto=|bars=no]: what the player
   // is shown when STATE turns on. Written by the Builder as a film camera (# EDITOR_FILM|...); degrees, 0 east, 90 south.
   if(f.size()<14||f.size()>15)throw std::runtime_error("malformed SHOT record");auto map=mapAt(maps,f);ShotCamera s;s.name=decode(f[2]);
   auto angle=[&](int at,const char* what){return number(f,at,what)*kPi/180;};
   s.from={number(f,3,"shot x"),number(f,4,"shot y"),number(f,5,"shot height")};s.fromTurn=angle(6,"shot turn");s.fromTilt=angle(7,"shot tilt");s.seconds=number(f,8,"shot seconds");
   s.to={number(f,9,"shot end x"),number(f,10,"shot end y"),number(f,11,"shot end height")};s.toTurn=angle(12,"shot end turn");s.toTilt=angle(13,"shot end tilt");s.claire=given(14)&&integer(f,14,"shot claire")!=0;
   auto word=[&](const char* key){const auto* field=findNamedField(namedFields,key);return field?decode(field->value):std::string();};
   auto lens=[&](const char* key,float otherwise){const auto w=word(key);if(w.empty())return otherwise;float v=0;const auto r=std::from_chars(w.data(),w.data()+w.size(),v);if(r.ec!=std::errc{}||r.ptr!=w.data()+w.size()||v<.7f||v>4.5f)throw std::runtime_error(std::string("a SHOT's ")+key+" is 0.7 to 4.5");return v;};
   const auto when=word("when");if(when.empty())throw std::runtime_error("a SHOT needs when=, the state that starts it");s.when=stateId(when);
   if(s.seconds==0)s.seconds=3;if(!(s.seconds>=.1f&&s.seconds<=60))throw std::runtime_error("a SHOT lasts 0.1 to 60 seconds");if(std::fabs(s.fromTilt)>1.5f||std::fabs(s.toTilt)>1.5f)throw std::runtime_error("a SHOT tilts at most 85 degrees");
   s.zoom=lens("zoom",1);s.zoomTo=lens("zoomto",0);s.bars=word("bars")!="no";map->shotCameras.push_back(s);
  }else if(tag=="STATION"){
   // STATION|map|kind|x|y|z|yaw and named fields: something a crew uses (World.h Station; Operations.cpp).
   if(f.size()<5||f.size()>7)throw std::runtime_error("malformed STATION record: STATION|map|kind|x|y|z|yaw and then named fields");auto map=mapAt(maps,f);Station s;
   const auto kind=decode(f[2]);const auto word=std::find_if(stationWords.begin(),stationWords.end(),[&](const char* w){return kind==w;});
   if(word==stationWords.end())throw std::runtime_error("a STATION is a medbay, socket, charger, dropoff, teammate or store, not "+kind);s.kind=Station::Kind(word-stationWords.begin());
   s.position={number(f,3,"station x"),number(f,4,"station y")};if(given(5))s.z=number(f,5,"station z");if(given(6))s.yaw=number(f,6,"station turn");   // radians, like everything else you can turn
   if(s.position.x<0||s.position.y<0||s.position.x>World::Width||s.position.y>World::Height||s.z<-10||s.z>30)throw std::runtime_error("a STATION stands inside its map");
   for(const auto& n:namedFields){const auto& k=n.key;const auto text=[&]{const auto v=decode(n.value);if(v.empty())throw std::runtime_error("STATION "+k+"= names nothing");return v;};
    if(k=="name")s.name=decode(n.value);else if(k=="sets")s.sets=stateField(text());else if(k=="takes")s.takes=stateField(text());else if(k=="sells")s.sells=stateField(text());else if(k=="price")s.price=int(multiplayerValue(n,0,100000,true));else if(k=="when")s.when=stateField(text());
    else if(k=="seconds")s.seconds=float(multiplayerValue(n,0,3600,false));else if(k=="radius")s.radius=float(multiplayerValue(n,.3,12,false));
    else if(k=="look"){if(n.value=="none")s.look=-1;else s.look=int(multiplayerValue(n,0,FacilityModelCount-1,true));}
    else if(k=="display"){s.display=text();if(s.display.size()>24)throw std::runtime_error("a teammate's name is 1 to 24 characters");}
    else if(k=="character")s.character=int(multiplayerValue(n,0,2,true));else if(k=="again")s.again=int(multiplayerValue(n,0,3600,true));
    else if(k=="begins"){const auto v=decode(n.value);if(v!="fit"&&v!="hurt"&&v!="down")throw std::runtime_error("a teammate begins= fit, hurt or down");s.begins=v=="hurt"?1:v=="down"?2:0;}}
   if((s.kind==Station::Kind::Socket||s.kind==Station::Kind::DropOff)&&!s.sets)throw std::runtime_error("a "+kind+" needs sets=, the state it runs");
   if(s.kind==Station::Kind::Store&&!s.sells)throw std::runtime_error("a store needs sells=, the item that stands there");
   if(map->stations.size()>=32)throw std::runtime_error("a map holds 32 stations");map->stations.push_back(std::move(s));
  }else if(tag=="SIGNAL"){
   // SIGNAL|map|kind|x|y|z|yaw and named fields: a part of a signal (World.h SignalPart; Signals.cpp).
   if(f.size()<5||f.size()>7)throw std::runtime_error("malformed SIGNAL record: SIGNAL|map|kind|x|y|z|yaw and then named fields");auto map=mapAt(maps,f);SignalPart s;using K=SignalPart::Kind;
   const auto kind=decode(f[2]);const auto word=std::find_if(signalWords.begin(),signalWords.end(),[&](const char* w){return kind==w;});
   if(word==signalWords.end())throw std::runtime_error("a SIGNAL is and, or, not, delay, latch, counter, clock, fade, level, button, switch, dial, sound or light, not "+kind);s.kind=K(word-signalWords.begin());
   s.position={number(f,3,"signal x"),number(f,4,"signal y")};if(given(5))s.z=number(f,5,"signal z");if(given(6))s.yaw=number(f,6,"signal turn");
   if(s.position.x<0||s.position.y<0||s.position.x>World::Width||s.position.y>World::Height||s.z<-10||s.z>30)throw std::runtime_error("a SIGNAL stands inside its map");
   if(s.kind==K::Fade)s.seconds=3;bool rested=false;
   for(const auto& n:namedFields){const auto& k=n.key;const auto text=[&]{const auto v=decode(n.value);if(v.empty())throw std::runtime_error("SIGNAL "+k+"= names nothing");return v;};
    if(k=="name")s.name=decode(n.value);else if(k=="out")s.out=stateField(text());else if(k=="reset")s.reset=stateField(text());else if(k=="reads")s.reads=stateField(text());
    else if(k=="in"){const auto all=text();for(size_t at=0;at<=all.size();){const auto comma=std::min(all.find(',',at),all.size());const auto one=all.substr(at,comma-at);if(!one.empty())s.in.push_back(stateField(one));at=comma+1;}
     if(s.in.size()>size_t(SignalPart::Inputs))throw std::runtime_error("a SIGNAL listens to four states at most: in="+all);}
    else if(k=="seconds"){s.seconds=float(multiplayerValue(n,.05,3600,false));if(!rested)s.rest=s.seconds;}else if(k=="rest"){s.rest=float(multiplayerValue(n,.05,3600,false));rested=true;}
    else if(k=="radius")s.radius=float(multiplayerValue(n,.5,60,false));else if(k=="count")s.count=int(multiplayerValue(n,1,100000,true));
    else if(k=="level")s.level=int(multiplayerValue(n,-100000,100000,true));else if(k=="notches")s.steps=int(multiplayerValue(n,1,20,true));else if(k=="start")s.start=int(multiplayerValue(n,0,100,true));
    else if(k=="look"){if(n.value=="none")s.look=-1;else s.look=int(multiplayerValue(n,0,FacilityModelCount-1,true));}
    else if(k=="prompt"){s.prompt=text();if(s.prompt.size()>40)throw std::runtime_error("SIGNAL prompt= is 1 to 40 characters");}}
   if(!s.out&&!s.reads)throw std::runtime_error("a SIGNAL needs out=, the state it runs");
   if(map->signals.size()>=size_t(SignalPart::Limit))throw std::runtime_error("a map holds 64 signal parts");map->signals.push_back(std::move(s));
  }else if(tag=="SHIFT"){
   // SHIFT|start=STATE|seconds=600|quota=100|counts=STATE|warnings=3|lost=STATE|called=ORE (World.h ShiftRules).
   if(f.size()!=1)throw std::runtime_error("malformed SHIFT record: it takes named fields only");if(campaign->shift.on)throw std::runtime_error("a campaign has one SHIFT");
   ShiftRules s;s.on=true;s.start=stateId("shift_start");s.counts=stateId("shift_ore");s.credit=stateId("company_credit");s.lost=stateId("shift_lost");
   for(const auto& n:namedFields){const auto& k=n.key;const auto text=[&]{const auto v=decode(n.value);if(v.empty())throw std::runtime_error("SHIFT "+k+"= names nothing");return v;};
    if(k=="start")s.start=stateField(text());else if(k=="counts")s.counts=stateField(text());else if(k=="credit")s.credit=stateField(text());else if(k=="lost")s.lost=stateField(text());
    else if(k=="seconds")s.seconds=float(multiplayerValue(n,10,7200,false));else if(k=="quota")s.quota=int(multiplayerValue(n,1,100000,true));else if(k=="chase")s.chase=float(multiplayerValue(n,0,7200,false));
    else if(k=="warnings")s.warnings=int(multiplayerValue(n,1,9,true));else if(k=="jobs")s.jobs=int(multiplayerValue(n,0,20,true));else if(k=="called"){s.called=text();if(s.called.size()>16)throw std::runtime_error("SHIFT called= is at most 16 characters");}
    else throw std::runtime_error("SHIFT has no field "+k+" (it takes start, seconds, quota, counts, warnings, lost, chase, credit, called, jobs)");}
   campaign->shift=s;
  }else if(tag=="SHIFT_SAY"){
   // SHIFT_SAY|when=start|words=GOOD MORNING|voice=shift_start_1 (World.h ShiftSay). As many as you like, up to Limit.
   if(f.size()!=1)throw std::runtime_error("malformed SHIFT_SAY record: it takes named fields only");if(campaign->shiftSays.size()>=ShiftSay::Limit)throw std::runtime_error("a campaign holds "+std::to_string(ShiftSay::Limit)+" SHIFT_SAY lines");
   ShiftSay s;bool when=false;
   for(const auto& n:namedFields){const auto v=decode(n.value);
    if(n.key=="when"){for(size_t i=0;i<shiftSayWords.size();++i)if(v==shiftSayWords[i]){s.when=ShiftSay::When(i);when=true;}
     if(!when)throw std::runtime_error("SHIFT_SAY when="+v+" is not a moment of a shift (start, quota, minute, met, missed, down, fetch, lost, outlast, over, spend, store, bought, short, closed, done, late)");}
    else if(n.key=="words"){s.words=v;if(v.empty()||v.size()>112)throw std::runtime_error("SHIFT_SAY words= is 1 to 112 characters");}
    else if(n.key=="voice")s.voice=v;
    else if(n.key=="sells"){if(v.empty())throw std::runtime_error("SHIFT_SAY sells= names nothing");s.sells=v;}
    else throw std::runtime_error("SHIFT_SAY has no field "+n.key+" (it takes when, words, voice, sells)");}
   if(!when)throw std::runtime_error("SHIFT_SAY needs when=, the moment it is said");if(s.words.empty())throw std::runtime_error("SHIFT_SAY needs words=, or nobody deaf can play");
   if(!s.sells.empty()&&s.when!=ShiftSay::When::Bought)throw std::runtime_error("SHIFT_SAY sells= is for when=bought: what they bought");
   campaign->shiftSays.push_back(std::move(s));
  }else if(tag=="TASK"){
   // TASK|goal=LIGHT THE GALLERY|words=SUPERVISOR: ...|does=STATE|count=1|pays=15|seconds=75|when=STATE|again=1|voice=LINE (World.h ShiftJob).
   if(f.size()!=1)throw std::runtime_error("malformed TASK record: it takes named fields only");if(campaign->jobs.size()>=ShiftJob::Limit)throw std::runtime_error("a campaign holds "+std::to_string(ShiftJob::Limit)+" TASK records");
   ShiftJob j;
   for(const auto& n:namedFields){const auto& k=n.key;const auto v=decode(n.value);if(v.empty())throw std::runtime_error("TASK "+k+"= is empty");
    if(k=="goal"){j.goal=v;if(v.size()>40)throw std::runtime_error("TASK goal= is at most 40 characters: it has to fit under a clock");}
    else if(k=="words"){j.words=v;if(v.size()>112)throw std::runtime_error("TASK words= is at most 112 characters");}
    else if(k=="voice")j.voice=v;else if(k=="does")j.does=stateField(v);else if(k=="when")j.when=stateField(v);
    else if(k=="count")j.count=int(multiplayerValue(n,1,100000,true));else if(k=="pays")j.pays=int(multiplayerValue(n,0,10000,true));
    else if(k=="seconds")j.seconds=float(multiplayerValue(n,5,3600,false));else if(k=="again")j.again=multiplayerValue(n,0,1,true)!=0;
    else throw std::runtime_error("TASK has no field "+k+" (it takes goal, words, voice, does, count, pays, seconds, when, again)");}
   if(j.goal.empty()||!j.does)throw std::runtime_error("TASK needs goal=, what they are to do, and does=, the state that says they did it");
   if(j.words.empty())j.words=j.goal;campaign->jobs.push_back(std::move(j));
  }else if(tag=="REVERB"){
   // REVERB|map|wet|seconds: this map's reverb, instead of the measure the game takes of the space.
   if(f.size()!=4)throw std::runtime_error("malformed REVERB record");auto map=mapAt(maps,f);map->reverbWet=number(f,2,"reverb wet");map->reverbSeconds=number(f,3,"reverb seconds");
   if(map->reverbWet<0||map->reverbWet>1||map->reverbSeconds<.1f||map->reverbSeconds>6)throw std::runtime_error("invalid REVERB (wet 0-1, seconds 0.1-6)");
  }else if(tag=="SIGN_ART"){
   // SIGN_ART|name|width|height|pixels: a picture for signs, RGBA bytes in base64 (at most 256 a side, 65536 pixels).
   if(f.size()!=5)throw std::runtime_error("malformed SIGN_ART record");auto name=decode(f[1]);if(name.empty())throw std::runtime_error("SIGN_ART needs a name");
   int w=integer(f,2,"art width"),h=integer(f,3,"art height");auto picture=std::make_shared<SignPicture>();
   if(!signPicture(f[4],w,h,*picture))throw std::runtime_error("invalid SIGN_ART picture (size or base64)");
   if(!art.emplace(name,std::move(picture)).second)throw std::runtime_error("SIGN_ART "+name+" is defined twice");
  }else if(tag=="LAYER"){
   if(f.size()<6)throw std::runtime_error("malformed LAYER record");auto& layer=layerAt(maps,f);layer.name=decode(f[3]);layer.elevation=number(f,4,"layer elevation");layer.thickness=number(f,5,"layer thickness");
   // deck= edge= railing=: structure materials for a balcony's walking face, its fascia and its rails.
   layer.deck=finishField(namedFields,"deck");layer.edge=finishField(namedFields,"edge");layer.railing=finishField(namedFields,"railing");layer.deckTurn=turnField(namedFields,"deckturn");
  }else if(tag=="ROW"){
   if(f.size()<5)throw std::runtime_error("malformed ROW record");auto& layer=layerAt(maps,f);int row=integer(f,3,"row index");if(row<0||row>=24)throw std::runtime_error("invalid row index");layer.rows[size_t(row)]=f[4];
  }else if(tag=="DOOR"){
   if(f.size()<11)throw std::runtime_error("malformed DOOR record");auto map=mapAt(maps,f);
   Door d;d.left=number(f,2,"door left");d.right=number(f,3,"door right");d.y=number(f,4,"door y");d.z=number(f,5,"door z");
   d.entry=boolean(f,6,"door entry");d.transfer=boolean(f,7,"door transfer");d.swinging=boolean(f,8,"door swinging");d.requireEnemiesClear=boolean(f,9,"door clear flag");d.sign=integer(f,10,"door sign");
   if(f.size()>=12&&!f[11].empty())d.requireState=stateField(f[11]);
   if(given(12))d.requireValue=integer(f,12,"door require value");
   // |control|swing|maxOpen|open|opening: the plant's control gate, the side a swinging
   // leaf opens to (1 or -1), how far it opens (0-1), and how open it starts and whether it is opening.
   if(given(13))d.requireControl=boolean(f,13,"door control gate");
   if(given(14))d.swing=number(f,14,"door swing");
   if(given(15))d.maxOpen=number(f,15,"door max open");
   if(given(16))d.open=number(f,16,"door open");
   if(given(17))d.opening=boolean(f,17,"door opening");
   // |leaf|label|locked: 0 standard, 1 steel grille, 2 painted panel; the prompt's
   // name for it; what the prompt says while it is locked.
   if(given(18))d.leaf=integer(f,18,"door leaf");
   if(f.size()>19)d.label=decode(f[19]);
   if(f.size()>20)d.locked=decode(f[20]);
   // |axis|hinge: 1 stands the door in a wall along Y (left/right are then y,
   // and y is the wall's x); 1 hangs a swinging leaf from `right`. Blank, 0.
   if(given(21))d.alongY=boolean(f,21,"door axis");
   if(given(22))d.hingeRight=boolean(f,22,"door hinge");
   if(d.alongY&&(d.entry||d.transfer))throw std::runtime_error("a seam DOOR (entry or transfer) stands along X");
   // |strength|lock: how much battering a swinging leaf takes before it gives
   // (blank, never); the lock it shows (0 none, 1 keycard, 2 key, 3 power).
   if(given(23))d.strength=number(f,23,"door strength");
   if(given(24))d.lock=integer(f,24,"door lock");
   // |follow: 1 the door is open exactly while its state (fields 11-12) holds; it needs that state.
   if(given(25)){d.follow=boolean(f,25,"door follow");if(d.follow&&!d.requireState)throw std::runtime_error("a following DOOR needs a state to follow (field 11)");}
   if(f.size()>26||!(d.strength>=0&&d.strength<=10000)||d.lock<0||d.lock>3||d.maxOpen<=0||d.maxOpen>1||d.open<0||d.open>1||d.leaf<0||d.leaf>4||d.label.size()>24||d.locked.size()>40)throw std::runtime_error("malformed DOOR record");
   if((d.leaf==3||d.leaf==4)&&(!d.swinging||d.entry||d.transfer))throw std::runtime_error(d.leaf==3?"a wooden DOOR (leaf 3) swings, and is not a seam door":"a glazed DOOR (leaf 4) swings, and is not a seam door");
   // height= metres: a gate a truck fits through, or a hatch you duck for.
   if(const auto* tall=findNamedField(namedFields,"height")){const float h=number({tall->value},0,"door height");if(!(h>=Door::LeastTall&&h<=Door::MostTall))throw std::runtime_error("DOOR height="+tall->value+" is not 1 to 12 metres");d.tall=h;}
   // opens=STATE: as far open as that signal is strong. It is a following door with a dial on it.
   if(const auto* by=findNamedField(namedFields,"opens")){d.requireState=stateField(decode(by->value));d.requireValue=1;d.follow=d.measured=true;d.called=0;
    if(d.swinging||d.entry||d.transfer)throw std::runtime_error("a DOOR with opens= slides, and is not a seam door");}
   // boards=1..4: nailed across it. Nobody opens it until they are off.
   if(const auto* nailed=findNamedField(namedFields,"boards")){if(nailed->value.size()!=1||nailed->value[0]<'0'||nailed->value[0]>'0'+Door::BoardsMost)throw std::runtime_error("door boards is 0 to 4: "+nailed->value);
    d.boards=nailed->value[0]-'0';d.boarded=d.boards>0;if(d.boarded&&(!d.swinging||d.entry||d.transfer||d.follow))throw std::runtime_error("a boarded DOOR swings, is not a seam door and does not follow a state");}
   // burns=1|0, alight=1: whether the leaf takes fire (wood does), and whether it is burning when the map opens.
   for(const auto& n:namedFields)if(n.key=="burns"||n.key=="alight"){if(n.value!="0"&&n.value!="1")throw std::runtime_error("door "+n.key+" is 1 or 0: "+n.value);if(n.key=="burns")d.burns=n.value=="1";else d.alight=n.value=="1";}
   if(const auto* worn=findNamedField(namedFields,"battered");worn&&d.dentable()&&(worn->value=="1"||worn->value=="2")){d.battered=worn->value[0]-'0';d.dents=dents::worn(d.width(),.09f,d.leafHeight(),worn->value[0]-'0',unsigned(int(d.left*64)*131+int(d.y*64)),true);}
   map->doors.push_back(d);
  }else if(tag=="STRUCT"){
   if(f.size()<10)throw std::runtime_error("malformed STRUCT record");auto map=mapAt(maps,f);map->structures.push_back({
    number(f,2,"structure x1"),number(f,3,"structure y1"),number(f,4,"structure x2"),number(f,5,"structure y2"),
     number(f,6,"structure bottom"),number(f,7,"structure top"),boolean(f,8,"structure rail"),integer(f,9,"structure material"),f.size()>10&&!f[10].empty()?boolean(f,10,"structure solid"):true});
   // |shape|facing: a drawn shape (World.h StructureShape, 0 box .. 7 roundel) and the quarter turn it faces.
   if(given(11)){int shape=integer(f,11,"structure shape");if(!authoredShape(shape))throw std::runtime_error("invalid structure shape");map->structures.back().shape=std::uint8_t(shape);}
   if(given(12)){int facing=integer(f,12,"structure facing");if(facing<0||facing>3)throw std::runtime_error("invalid structure facing");map->structures.back().facing=std::uint8_t(facing);}
   // A light shaft is only light: nothing walks into it.
   if(map->structures.back().material==LightShaftMaterial)map->structures.back().solid=false;
   // turn=: degrees its material's texture is turned on every face (planks, tiles, brick courses).
   map->structures.back().turn=turnField(namedFields,"turn");
   // trim= trimwidth=: a flooring's edge band, a structure material along its sides (World::splitFinishes).
   {auto& s=map->structures.back();s.trim=finishField(namedFields,"trim");
    if(const auto* field=findNamedField(namedFields,"trimwidth")){float w=0;const auto& v=field->value;const auto r=std::from_chars(v.data(),v.data()+v.size(),w);
     if(v.empty()||r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!(w>=.01f&&w<=1.f))throw std::runtime_error("trimwidth="+v+" is not a width; use 0.01 to 1 (metres)");
     if(s.trim<0)throw std::runtime_error("trimwidth= needs trim= (the band's material)");s.trimWidth=w;}
    else if(s.trim>=0)s.trimWidth=.1f;
    if(s.trim>=0&&(s.shape!=ShapeBox||s.rail))throw std::runtime_error("trim= is for a plain box (a flooring), not a shape or a rail");}
   // fixed=1: at the height it says. Out on the land everything else is measured from the ground under it.
   map->structures.back().fixedHeight=fixedField(namedFields);
   // drape=1: a flooring that follows the land (a path, a patio on a slope), drawn over the ground.
   if(const auto* drape=findNamedField(namedFields,"drape")){auto& s=map->structures.back();
    if(drape->value!="0"&&drape->value!="1")throw std::runtime_error("drape="+drape->value+" is not 1 or 0");
    s.drape=drape->value=="1";if(s.drape&&(s.shape!=ShapeBox||s.rail))throw std::runtime_error("drape= is for a plain box (a flooring)");}
   // footing= snap= raise= base= cap= capwidth= steps= terrace=: a room or floor on the land, or raised (Footing.h).
   if(const auto* mode=findNamedField(namedFields,"footing")){
    auto& s=map->structures.back();AuthoredMapData::FootingData footing;footing.structure=map->structures.size()-1;
    footing.spec.mode=footingModeOf(mode->value);if(footing.spec.mode<0)throw std::runtime_error("footing="+mode->value+" is not a footing; use pad, foundation, stilts or stepped");
    if(s.shape!=ShapeBox||s.rail||s.x2-s.x1<.2f||s.y2-s.y1<.2f)throw std::runtime_error("footing= is for a plain box at least 0.2 m across");
    footing.spec.x1=s.x1;footing.spec.y1=s.y1;footing.spec.x2=s.x2;footing.spec.y2=s.y2;footing.spec.bottom=s.bottom;footing.spec.top=s.top;
    auto real=[&](const char* key,float low,float high,float fallback){const auto* field=findNamedField(namedFields,key);if(!field)return fallback;float v=0;const auto& text=field->value;const auto r=std::from_chars(text.data(),text.data()+text.size(),v);
     if(text.empty()||r.ec!=std::errc{}||r.ptr!=text.data()+text.size()||!(v>=low&&v<=high))throw std::runtime_error(std::string(key)+"="+text+" is out of range ("+std::to_string(low).substr(0,4)+" to "+std::to_string(high).substr(0,4)+")");return v;};
    if(const auto* snap=findNamedField(namedFields,"snap")){footing.spec.snap=footingSnapOf(snap->value);if(footing.spec.snap<0)throw std::runtime_error("snap="+snap->value+" is not a snap; use low, mean, high or fixed");}
    footing.spec.raise=real("raise",0,FootingMaxRaise,0);footing.spec.terrace=real("terrace",1,12,3);footing.capWidth=real("capwidth",.02f,.5f,.1f);
    footing.base=finishField(namedFields,"base");footing.cap=finishField(namedFields,"cap");
    if(const auto* steps=findNamedField(namedFields,"steps")){if(steps->value!="0"&&steps->value!="1")throw std::runtime_error("steps="+steps->value+" is not 1 or 0");footing.steps=steps->value=="1";}
    map->footings.push_back(std::move(footing));}
   placedParts(*map,map->structures.size()-1,namedFields);
  }else if(tag=="PRIM"){
   if(f.size()<11)throw std::runtime_error("malformed PRIM record");auto map=mapAt(maps,f);
   Primitive primitive{f[2],number(f,3,"primitive x"),number(f,4,"primitive y"),number(f,5,"primitive z"),number(f,6,"primitive width"),number(f,7,"primitive depth"),
    number(f,8,"primitive height"),integer(f,9,"primitive facing"),integer(f,10,"primitive material"),f.size()>11&&!f[11].empty()?boolean(f,11,"primitive solid"):true};
   // FORMAT|2 options: hand=left|right (a spiral stair), rails=both|left|right|none (a catwalk), thick= metres (a curved wall, a culvert).
   try{
    if(const auto* hand=findNamedField(namedFields,"hand")){if(hand->value!="left"&&hand->value!="right")throw std::runtime_error("hand="+hand->value+" is not left or right");primitive.hand=hand->value=="left"?-1:1;}
    if(const auto* rails=findNamedField(namedFields,"rails")){const auto& v=rails->value;if(v!="both"&&v!="left"&&v!="right"&&v!="none")throw std::runtime_error("rails="+v+" is not both, left, right or none");primitive.rails=v=="both"?3:v=="left"?1:v=="right"?2:0;}
    if(const auto* thick=findNamedField(namedFields,"thick")){float t=0;const auto& v=thick->value;const auto r=std::from_chars(v.data(),v.data()+v.size(),t);
     if(v.empty()||r.ec!=std::errc{}||r.ptr!=v.data()+v.size()||!(t>=.05f&&t<=1.5f))throw std::runtime_error("thick="+v+" is out of range (0.05 to 1.5)");primitive.thick=t;}
    primitive.turn=turnField(namedFields,"turn");
    if(const auto* gap=findNamedField(namedFields,"gap")){float v=0;try{v=std::stof(gap->value);}catch(...){}if(!(v>=.04f&&v<=1.f))throw std::runtime_error("gap="+gap->value+" is out of range (0.04 to 1)");primitive.gap=v;}
    // The newest shapes' own (World.h PrimMore), and fixed= for anything.
    auto real=[&](const char* key,float& value,float low,float high){const auto* field=findNamedField(namedFields,key);if(!field)return;float v=0;const auto& t=field->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);
     if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||!(v>=low&&v<=high)){std::ostringstream why;why<<key<<"="<<t<<" is out of range ("<<low<<" to "<<high<<")";throw std::runtime_error(why.str());}value=v;};
    {auto& more=primitive.more;more.fixed=fixedField(namedFields);const bool tilt=primitive.kind=="tilt",tower=primitive.kind=="tower";
     for(const char* key:{"tilt","lean"})if(!tilt&&findNamedField(namedFields,key))throw std::runtime_error(std::string(key)+"= is for a tilted slab (tilt)");
     for(const char* key:{"top","waist","foot","arc"})if(!tower&&findNamedField(namedFields,key))throw std::runtime_error(std::string(key)+"= is for a tapered round wall (tower)");
     real("tilt",more.tilt,-75,75);real("lean",more.lean,-75,75);real("top",more.top,.1f,1);real("waist",more.waist,.1f,1);real("foot",more.foot,.1f,1);real("arc",more.arc,45,360);}
    const size_t first=map->structures.size();addPrimitive(*map,primitive,f.size()>11&&!f[11].empty());
    if(primitive.kind=="ladder"&&(findNamedField(namedFields,"angle")||findNamedField(namedFields,"mover")))throw std::runtime_error("a ladder stands square and stays put");
    placedParts(*map,first,namedFields);}
   catch(const std::runtime_error& e){throw std::runtime_error("map "+f[1]+" PRIM: "+e.what());}
  }else if(tag=="FIXTURE"){
   if(f.size()<11)throw std::runtime_error("malformed FIXTURE record");auto map=mapAt(maps,f);map->fixtures.push_back({
    integer(f,2,"fixture model"),{number(f,3,"fixture x"),number(f,4,"fixture y")},number(f,5,"fixture base"),
    number(f,6,"fixture width"),number(f,7,"fixture depth"),number(f,8,"fixture height"),number(f,9,"fixture yaw"),boolean(f,10,"fixture solid")});
   if(f.size()>=12){float core=number(f,11,"fixture collision core");if(core<0||core>1)throw std::runtime_error("map "+f[1]+" fixture["+std::to_string(map->fixtures.size()-1)+"] core="+std::to_string(core)+" must be in [0,1]");map->fixtures.back().core=core;}
   // 13th field 0: collision only (a neighbouring map draws the model).
   if(f.size()>=13)map->fixtures.back().visible=boolean(f,12,"fixture visible");
   // 14th field 1: a chair that stays where it was put (chairs on a floor are otherwise loose).
   if(f.size()>=14)map->fixtures.back().anchored=boolean(f,13,"fixture anchored");
   // 15th and 16th fields: the slope it lies along (rise per metre east, south).
   if(f.size()==15||f.size()>16)throw std::runtime_error("malformed FIXTURE record");
   if(f.size()==16){map->fixtures.back().slopeX=number(f,14,"fixture slope east");map->fixtures.back().slopeY=number(f,15,"fixture slope south");
    if(std::abs(map->fixtures.back().slopeX)>2||std::abs(map->fixtures.back().slopeY)>2)throw std::runtime_error("fixture slope is -2 to 2 (rise per metre)");}
   if(const auto* m=findNamedField(namedFields,"mover")){if(!validEntityName(decode(m->value)))throw std::runtime_error("mover= is the name of a MOVER");map->angledParts.push_back({AngledPart::Fixture,map->fixtures.size()-1,1,0,decode(m->value)});map->fixtures.back().anchored=true;}
   const auto& fixture=map->fixtures.back();if(fixture.model<0||fixture.model>=FacilityModelCount||fixture.width<=0||fixture.depth<=0||fixture.height<=0)throw std::runtime_error("invalid fixture model or dimensions");
  }else if(tag=="PROP"){
   if(f.size()<11)throw std::runtime_error("malformed PROP record");auto map=mapAt(maps,f);map->props.push_back({
    integer(f,2,"prop kind"),{number(f,3,"prop x"),number(f,4,"prop y")},number(f,5,"prop height"),number(f,6,"prop footprint"),number(f,7,"prop yaw"),
    {number(f,8,"prop half x"),number(f,9,"prop half y")},number(f,10,"prop base")});
   if(map->props.back().kind<0||map->props.back().kind>=4)throw std::runtime_error("invalid prop model");
  }else if(tag=="LIGHT"){
   // LIGHT|map|x|y|z[|mount|yaw|intensity|range|kelvin|tint|state|value|invert|period|onTime|phase|flicker|fitting|width|depth|height|gelR|gelG|gelB]:
   // a lamp; the optional tail switches it like a HAZARD (state gate, timed window) and adds flicker 0-1.
   // A ceiling lamp's fitting is a fixture model drawn flush under its ceiling at width x depth x height.
   // gelR|gelG|gelB (each 0-1, all three) filters its colour: 1|0.1|0.06 is a red emergency lamp.
   // |shadows|prop: 0 casts no shadow; prop rides that CLUTTER record (from 0) when it is carried.
   if(f.size()<5||f.size()>27)throw std::runtime_error("malformed LIGHT record");auto map=mapAt(maps,f);
   WorldLight light{{number(f,2,"light x"),number(f,3,"light y")},number(f,4,"light z")};
   if(f.size()>=6&&!f[5].empty()){int mount=integer(f,5,"light mount");if(mount<0||mount>2)throw std::runtime_error("invalid light mount");light.mount=WorldLightMount(mount);}
   if(f.size()>=7&&!f[6].empty())light.yaw=number(f,6,"light yaw");
   if(f.size()>=8&&!f[7].empty())light.intensity=number(f,7,"light intensity");
   if(f.size()>=9&&!f[8].empty())light.range=number(f,8,"light range");
   if(f.size()>=10&&!f[9].empty()){light.kelvin=number(f,9,"light kelvin");if(light.kelvin<1000||light.kelvin>12000)throw std::runtime_error("light kelvin must be 1000 through 12000");}
   if(f.size()>=11&&!f[10].empty()){light.tint=number(f,10,"light tint");if(light.tint<-1||light.tint>1)throw std::runtime_error("light tint must be -1 through 1");}
   if(f.size()>=12&&!f[11].empty())light.enabledState=scriptName(f,11,"light state");
   if(f.size()>=13&&!f[12].empty())light.enabledValue=integer(f,12,"light state value");
   if(f.size()>=14&&!f[13].empty())light.invert=boolean(f,13,"light invert");
   if(f.size()>=15&&!f[14].empty())light.period=number(f,14,"light period");
   if(f.size()>=16&&!f[15].empty())light.onTime=number(f,15,"light on time");
   if(f.size()>=17&&!f[16].empty())light.phase=number(f,16,"light phase");
   if(f.size()>=18&&!f[17].empty())light.flicker=number(f,17,"light flicker");
   if(f.size()>=19&&!f[18].empty()){
    if(f.size()<22)throw std::runtime_error("a light fitting needs its width, depth and height");
    light.fitting=integer(f,18,"light fitting");if(light.fitting<0||light.fitting>=FacilityModelCount)throw std::runtime_error("invalid light fitting model");
    light.fittingWidth=number(f,19,"fitting width");light.fittingDepth=number(f,20,"fitting depth");light.fittingHeight=number(f,21,"fitting height");
    if(light.fittingWidth<=0||light.fittingDepth<=0||light.fittingHeight<=0)throw std::runtime_error("light fitting size must be positive");
   }
   if(f.size()>=23&&!f[22].empty()){
    if(f.size()<25)throw std::runtime_error("a light gel needs its red, green and blue");
    light.gel={number(f,22,"light gel red"),number(f,23,"light gel green"),number(f,24,"light gel blue")};
    if(!(light.gel.x>=0&&light.gel.x<=1&&light.gel.y>=0&&light.gel.y<=1&&light.gel.z>=0&&light.gel.z<=1)||light.gel.x+light.gel.y+light.gel.z<=0)throw std::runtime_error("light gel channels must be 0 through 1 and not all 0");
   }
   if(given(25))light.shadows=boolean(f,25,"light shadows");
   if(given(26)){light.prop=integer(f,26,"light prop");if(light.prop<-1)throw std::runtime_error("invalid light prop");}
   if(const auto* m=findNamedField(namedFields,"mover")){if(!validEntityName(decode(m->value)))throw std::runtime_error("mover= is the name of a MOVER");map->angledParts.push_back({AngledPart::Light,map->lights.size(),1,0,decode(m->value)});}
   if(light.period<0||light.onTime<0||light.onTime>light.period||light.flicker<0||light.flicker>1)throw std::runtime_error("light switching needs period >= 0, on time within the period and flicker 0 through 1");
   if(const auto* field=findNamedField(namedFields,"lure"))light.lure=boolean({field->value},0,"light lure")?1.f:0.f;
   if(const auto* field=findNamedField(namedFields,"casts")){if(field->value!="0"&&field->value!="1")throw std::runtime_error("light casts is 1 for real moving shadows, or 0");light.casts=field->value=="1";}
   if(const auto* field=findNamedField(namedFields,"rides"))light.rides=decode(field->value);
   if(const auto* field=findNamedField(namedFields,"shun")){light.shun=number({field->value},0,"light shun");
    if(light.shun<0||light.shun>8)throw std::runtime_error("light shun is how many metres a skin stealer keeps from the lamp, 0 to 8");}
   if(const auto* field=findNamedField(namedFields,"dims"))light.dims=stateField(decode(field->value));
   map->lights.push_back(light);
  }else if(tag=="DARK"){
   // DARK|map|x1|y1|x2|y2[|bottom|top|state|value|invert|jam]: true darkness while the
   // player's eye is inside and the zone is active; jam (default 1) kills the flashlight.
   if(f.size()<6||f.size()>12)throw std::runtime_error("malformed DARK record");auto map=mapAt(maps,f);DarkZone zone;
   zone.x1=number(f,2,"dark x1");zone.y1=number(f,3,"dark y1");zone.x2=number(f,4,"dark x2");zone.y2=number(f,5,"dark y2");
   if(f.size()>=7&&!f[6].empty())zone.bottom=number(f,6,"dark bottom");
   if(f.size()>=8&&!f[7].empty())zone.top=number(f,7,"dark top");
   if(f.size()>=9&&!f[8].empty())zone.state=scriptName(f,8,"dark state");
   if(f.size()>=10&&!f[9].empty())zone.value=integer(f,9,"dark state value");
   if(f.size()>=11&&!f[10].empty())zone.invert=boolean(f,10,"dark invert");
   if(f.size()>=12&&!f[11].empty())zone.jamFlashlight=boolean(f,11,"dark flashlight jam");
   if(const auto* field=findNamedField(namedFields,"dark_vision")){zone.darkVision=number({field->value},0,"dark_vision");
    if(!(zone.darkVision>=0&&zone.darkVision<=1))throw std::runtime_error("dark_vision="+field->value+" is not a number from 0 to 1");}
   if(zone.x1>=zone.x2||zone.y1>=zone.y2||zone.bottom>=zone.top)throw std::runtime_error("invalid DARK bounds");
   if(map->darkZones.size()>=64)throw std::runtime_error("too many DARK records in one map");map->darkZones.push_back(zone);
  }else if(tag=="ZONE"){
   // ZONE|map|x1|y1|x2|y2|name[|bottom|top[|title[|hazeR|hazeG|hazeB|hazeDensity]]]: a named (up to 64 characters)
   // HUD location; a title makes it a major area announced by a title card (name
   // may be empty); a haze gives the box its own air (name and title may then both be empty).
   if(f.size()<7||f.size()>14)throw std::runtime_error("malformed ZONE record");auto map=mapAt(maps,f);AuthoredZone zone;
   zone.x1=number(f,2,"zone x1");zone.y1=number(f,3,"zone y1");zone.x2=number(f,4,"zone x2");zone.y2=number(f,5,"zone y2");zone.name=f[6];
   if(f.size()>=8&&!f[7].empty())zone.bottom=number(f,7,"zone bottom");
   if(f.size()>=9&&!f[8].empty())zone.top=number(f,8,"zone top");
   if(f.size()>=10)zone.title=f[9];
   if(f.size()>=11&&!f[10].empty()){if(f.size()<14)throw std::runtime_error("a zone haze needs its red, green, blue and density");
    zone.haze={number(f,10,"zone haze red"),number(f,11,"zone haze green"),number(f,12,"zone haze blue"),number(f,13,"zone haze density")};
    if(zone.haze[3]<0||!validHaze(zone.haze))throw std::runtime_error("zone haze channels must be 0 through 1 and density 0 through 0.1");}
   // air=none: nothing to breathe in it. airwhen=STATE: nothing until that is set (the pumps).
   if(const auto* air=findNamedField(namedFields,"air")){if(air->value!="none"&&air->value!="yes")throw std::runtime_error("ZONE air="+air->value+" is not yes or none");zone.airless=air->value=="none";}
   if(const auto* when=findNamedField(namedFields,"airwhen")){const auto name=decode(when->value);if(name.empty())throw std::runtime_error("ZONE airwhen= names no state");zone.airState=stateId(name);zone.airless=true;}
   // dry=yes: a room with air in it, inside a WATER. flood=STATE lets the water in while that is set; floodtime= seconds, either way.
   if(const auto* dry=findNamedField(namedFields,"dry")){if(dry->value!="yes"&&dry->value!="no")throw std::runtime_error("ZONE dry="+dry->value+" is not yes or no");zone.dry=dry->value=="yes";}
   if(const auto* flood=findNamedField(namedFields,"flood")){const auto name=decode(flood->value);if(name.empty())throw std::runtime_error("ZONE flood= names no state");zone.flood=stateId(name);zone.dry=true;}
   if(const auto* full=findNamedField(namedFields,"full")){const auto name=decode(full->value);if(name.empty())throw std::runtime_error("ZONE full= names no state");zone.full=stateId(name);zone.dry=true;}
   if(const auto* slow=findNamedField(namedFields,"floodtime")){const float s=number({slow->value},0,"zone floodtime");if(!(s>=0&&s<=600))throw std::runtime_error("ZONE floodtime="+slow->value+" is not 0 to 600 seconds");zone.floodSeconds=s;}
   if(const auto* play=findNamedField(namedFields,"ripples")){const float r=number({play->value},0,"zone ripples");if(!(r>=0&&r<=3))throw std::runtime_error("ZONE ripples="+play->value+" is not 0 to 3");zone.ripples=r;}
   if(zone.dry&&(zone.bottom<-900||zone.top>900))throw std::runtime_error("a dry ZONE needs its bottom and its top: the floor and the ceiling of the room");
   if(zone.x1>=zone.x2||zone.y1>=zone.y2||zone.bottom>=zone.top||(zone.name.empty()&&zone.title.empty()&&zone.haze[3]<0&&!zone.airless&&!zone.dry)||zone.name.size()>64||zone.title.size()>64)throw std::runtime_error("invalid ZONE bounds, name or title");
   map->zones.push_back(std::move(zone));
  }else if(tag=="TERMINAL"){
   // A terminal's z is height ABOVE THE FLOOR. Pickups and signs want the real height. Mix them up
   // and your breaker sits 15 metres under the room, which is exactly where three of ours were.
   if(f.size()<9)throw std::runtime_error("malformed TERMINAL record");auto map=mapAt(maps,f);AuthoredTerminalData t;
   t.position={number(f,2,"terminal x"),number(f,3,"terminal y")};t.z=number(f,4,"terminal z");t.control=boolean(f,5,"terminal control");
   t.title=decode(f[6]);t.line1=decode(f[7]);t.line2=decode(f[8]);
   if(f.size()>=10&&!f[9].empty())t.activateState=stateField(f[9]);
   if(f.size()>=11)t.toggleState=boolean(f,10,"terminal toggle");
   if(f.size()>=12&&!f[11].empty())t.requireState=stateField(f[11]);
   if(f.size()>=13&&!f[12].empty())t.yaw=number(f,12,"terminal yaw");
   // |readable|taped|surface|reactor: 0 screen, 1 letter, 2 note, 3 sticky; paper taped to its
   // wall; the desk top paper lies on (-1 its own bench); a reactor console action.
   if(given(13)){int readable=integer(f,13,"terminal readable");if(readable<0||readable>3)throw std::runtime_error("invalid terminal readable");t.readable=Readable(readable);}
   if(given(14))t.taped=boolean(f,14,"terminal taped");
   if(given(15))t.surface=number(f,15,"terminal surface");
   if(given(16))t.reactorAction=integer(f,16,"terminal reactor action");
   // prompt=: what using it does, after the key. The usual words ("OPERATE LOCAL CONTROL") when absent.
   if(const auto* prompt=findNamedField(namedFields,"prompt")){t.prompt=decode(prompt->value);
    if(t.prompt.empty()||t.prompt.size()>40||!std::all_of(t.prompt.begin(),t.prompt.end(),[](unsigned char c){return c>=32&&c<=126;}))throw std::runtime_error("a terminal prompt is 1 to 40 plain characters");}
   if(const auto* info=findNamedField(namedFields,"info")){t.info=decode(info->value);
    if(t.info.empty()||t.info.size()>120||!std::all_of(t.info.begin(),t.info.end(),[](unsigned char c){return c>=32&&c<=126;}))throw std::runtime_error("a terminal info line is 1 to 120 plain characters");}
   if(const auto* desk=findNamedField(namedFields,"desk")){if(desk->value!="0"&&desk->value!="1")throw std::runtime_error("a terminal's desk= is 0 or 1");t.desk=desk->value=="1";}
   map->terminals.push_back(std::move(t));
  }else if(tag=="CARGO_LIFT"){
   if(f.size()<15)throw std::runtime_error("malformed CARGO_LIFT record");auto map=mapAt(maps,f);
   for(size_t key=9;key<15;++key)if(f[key].empty())throw std::runtime_error("cargo lift requires six named states");
   map->cargoLift={number(f,2,"lift x1"),number(f,3,"lift y1"),number(f,4,"lift x2"),number(f,5,"lift y2"),number(f,6,"lift lower"),number(f,7,"lift upper"),number(f,8,"lift speed"),stateField(f[9]),stateField(f[10]),stateField(f[11]),stateField(f[12]),stateField(f[13]),stateField(f[14])};
  }else if(tag=="LIFT"){
   // LIFT|map|x1|y1|x2|y2|look=cage|stops=0,4|...: a car between the floors beside it (Elevator.cpp).
   if(f.size()!=6)throw std::runtime_error("malformed LIFT record: LIFT|map|x1|y1|x2|y2 and then named fields");auto map=mapAt(maps,f);
   Elevator e;e.x1=number(f,2,"lift x1");e.y1=number(f,3,"lift y1");e.x2=number(f,4,"lift x2");e.y2=number(f,5,"lift y2");
   if(!(e.x1>=0&&e.y1>=0&&e.x2<=24&&e.y2<=24&&e.x2-e.x1>=1.f&&e.y2-e.y1>=1.f&&e.x2-e.x1<=10.f&&e.y2-e.y1<=10.f))throw std::runtime_error("a lift is 1 to 10 metres a side, inside its map");
   if(map->elevators.size()>=16)throw std::runtime_error("a map holds 16 lifts");
   auto text=[&](const char* key){const auto* field=findNamedField(namedFields,key);return field?decode(field->value):std::string{};};
   auto parts=[](const std::string& list){std::vector<std::string> out;std::stringstream in(list);for(std::string part;std::getline(in,part,',');)out.push_back(part);return out;};
   auto value=[&](const char* key,float& into,float lo,float hi){const auto t=text(key);if(t.empty())return;
    size_t used=0;float v=0;try{v=std::stof(t,&used);}catch(...){used=0;}
    if(used!=t.size()||!(v>=lo&&v<=hi))throw std::runtime_error(std::string("a lift's ")+key+"="+t+" must be "+std::to_string(lo)+" to "+std::to_string(hi));into=v;};
   auto whole=[&](const char* key,int& into,int lo,int hi){float v=float(into);value(key,v,float(lo),float(hi));if(v!=std::floor(v))throw std::runtime_error(std::string("a lift's ")+key+" is a whole number");into=int(v);};
   e.name=text("name");e.locked=text("locked");
   if(const auto look=text("look");!look.empty()){static constexpr std::array<std::string_view,Elevator::LookCount> looks{"cage","mine","freight","passenger","platform","scissor","slab","birdcage","lantern","screw","grown"};
    const auto found=std::find(looks.begin(),looks.end(),look);if(found==looks.end())throw std::runtime_error("a lift's look= is cage, mine, freight, passenger, platform, scissor, slab, birdcage, lantern, screw or grown");e.look=int(found-looks.begin());}
   if(const auto shaft=text("shaft");!shaft.empty()){static constexpr std::array<std::string_view,3> shafts{"posts","mesh","walls"};
    const auto found=std::find(shafts.begin(),shafts.end(),shaft);if(found==shafts.end())throw std::runtime_error("a lift's shaft= is posts, mesh or walls");e.shaft=int(found-shafts.begin());}
   for(const auto& side:parts(text("sides"))){static constexpr std::string_view names="nesw";const auto at=side.size()==1?names.find(side[0]):std::string_view::npos;
    if(at==std::string_view::npos)throw std::runtime_error("a lift's sides= lists the sides that open: n,e,s,w");e.sides|=1<<at;}
   for(const auto& stop:parts(text("stops"))){size_t used=0;float v=0;try{v=std::stof(stop,&used);}catch(...){used=0;}
    if(!used||used!=stop.size()||!std::isfinite(v)||(!e.stops.empty()&&v<e.stops.back()+.5f))throw std::runtime_error("a lift's stops= are floor heights from the lowest up, at least half a metre apart (0,4,8)");e.stops.push_back(v);}
   if(e.stops.size()==1||e.stops.size()>12)throw std::runtime_error("a lift has 2 to 12 stops (leave stops= out to use every floor beside it)");
   e.floors=parts(text("floors"));
   e.wall=finishField(namedFields,"wall");whole("start",e.start,1,12);value("speed",e.speed,.1f,8.f);value("wait",e.wait,0.f,600.f);value("tall",e.tall,2.1f,6.f);
   int on=1;whole("gates",on,0,1);e.gates=on==1;on=1;whole("lamp",on,0,1);e.lamp=on==1;
   if(const auto need=text("needs");!need.empty())e.need=stateField(need);
   map->elevators.push_back(std::move(e));
  }else if(machineryRecord(tag)){
   parseMachinery(*mapAt(maps,f),tag,f,namedFields);
  }else if(tag=="TIMED_SEQUENCE"){
   if(f.size()<17||f[2].empty()||f[3].empty())throw std::runtime_error("malformed TIMED_SEQUENCE record");auto map=mapAt(maps,f);
   int tick=integer(f,14,"sequence sound");if(tick<0||tick>=int(Sound::Count))throw std::runtime_error("invalid sequence sound");
   map->timedSequences.push_back({stateField(f[2]),stateField(f[3]),number(f,4,"sequence x1"),number(f,5,"sequence y1"),number(f,6,"sequence x2"),number(f,7,"sequence y2"),number(f,8,"sequence bottom"),number(f,9,"sequence top"),integer(f,10,"sequence duration"),integer(f,11,"sequence finish time"),integer(f,12,"sequence sound interval"),integer(f,13,"sequence sound cutoff"),Sound(tick),number(f,15,"sequence gain"),number(f,16,"sequence pitch")});
   if(f.size()>17)map->timedSequences.back().loop=boolean(f,17,"sequence loop");
   // |soundX|soundY|soundZ: where the tick plays when it is not the box's centre.
   if(given(18)&&given(19))map->timedSequences.back().soundAt={number(f,18,"sequence sound x"),number(f,19,"sequence sound y")};
   if(given(20))map->timedSequences.back().soundZ=number(f,20,"sequence sound z");
  }else if(tag=="ACTOR"){
   // ACTOR|map|timer|visual|scale|loop|tool|index[|dropsSidearm]: the optional last field drops a carrier's pistol when he goes down.
   if(f.size()!=8&&f.size()!=9)throw std::runtime_error("malformed ACTOR record");auto map=mapAt(maps,f);int kind=integer(f,3,"actor visual");if(kind<0||kind>int(LastActorVisual)||f[2].empty())throw std::runtime_error("invalid actor visual or timer");
   if(integer(f,7,"actor index")!=int(map->actorTracks.size()))throw std::runtime_error("actor indices must be sequential");
   map->actorTracks.push_back({stateField(f[2]),ActorVisual(kind),number(f,4,"actor scale"),boolean(f,5,"actor loop"),boolean(f,6,"actor tool"),{}});
   if(f.size()==9)map->actorTracks.back().ai.dropsSidearm=boolean(f,8,"actor drops sidearm");
  }else if(tag=="ACTOR_AI"){
   if(f.size()!=8)throw std::runtime_error("malformed ACTOR_AI record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index"),mode=integer(f,3,"actor AI mode");
   if(index<0||index>=int(map->actorTracks.size())||mode<0||mode>3)throw std::runtime_error("invalid actor AI target or mode");
   auto& ai=map->actorTracks[size_t(index)].ai;ai.mode=ActorAiMode(mode);ai.enableState=f[4].empty()?0:stateField(f[4]);ai.speed=number(f,5,"actor speed");ai.followDistance=number(f,6,"follow distance");ai.dangerRange=number(f,7,"danger range");
  }else if(tag=="ACTOR_FACTION"){
   if(f.size()!=5)throw std::runtime_error("malformed ACTOR_FACTION record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index"),faction=integer(f,3,"actor faction");
   if(index<0||index>=int(map->actorTracks.size())||faction<0||faction>5)throw std::runtime_error("invalid actor faction target or value");
   auto&ai=map->actorTracks[size_t(index)].ai;ai.faction=AiFaction(faction);ai.squad=f[4].empty()?0:stateField(f[4]);
  }else if(tag=="ACTOR_GUARD"){
   if(f.size()!=8)throw std::runtime_error("malformed ACTOR_GUARD record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");
   if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("guard configuration has no actor");
   auto& ai=map->actorTracks[size_t(index)].ai;ai.sightRange=number(f,3,"guard sight range");ai.sightDot=number(f,4,"guard sight dot");ai.recognitionMs=integer(f,5,"guard recognition duration");ai.searchMs=integer(f,6,"guard search duration");ai.alertState=f[7].empty()?0:stateField(f[7]);
   guardTargets.emplace_back(integer(f,1,"map index"),index);
  }else if(tag=="ACTOR_WEAPON"){
   if(f.size()!=8)throw std::runtime_error("malformed ACTOR_WEAPON record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");
   if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("weapon configuration has no actor");
   int weapon=integer(f,3,"actor weapon");if(weapon<1||weapon>3)throw std::runtime_error("invalid actor weapon; use Shotgun (1), Handgun (2) or Flamethrower (3)");map->actorTracks[size_t(index)].ai.weapon=weapon;
   auto& ai=map->actorTracks[size_t(index)].ai;ai.armed=true;ai.aimMs=integer(f,4,"weapon aim duration");ai.recoveryMs=integer(f,5,"weapon recovery duration");ai.attackRange=number(f,6,"weapon attack range");ai.attackDamage=number(f,7,"weapon attack damage");
   guardTargets.emplace_back(integer(f,1,"map index"),index);
  }else if(tag=="ACTOR_VOICE"){
   // ACTOR_VOICE|map|actor|role: a voice bank role (1-10) instead of the visual's default.
   if(f.size()!=4)throw std::runtime_error("malformed ACTOR_VOICE record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index"),voice=integer(f,3,"voice role");
   if(index<0||index>=int(map->actorTracks.size())||voice<1||voice>12)throw std::runtime_error("invalid actor voice");map->actorTracks[size_t(index)].voice=voice;
  }else if(tag=="MULTIPLAYER"||tag=="SPAWN"){
   // MULTIPLAYER (one per campaign) and SPAWN (where match players start): named fields only.
   if(format<2&&f.size()>1)throw std::runtime_error(tag+" needs FORMAT|2 as the file's first record (its fields are named)");
   if(f.size()!=1)throw std::runtime_error(tag+" takes named key=value fields only");
   if(tag=="MULTIPLAYER"){if(sawMultiplayer)throw std::runtime_error("a campaign has one MULTIPLAYER record");sawMultiplayer=true;}
   readMultiplayerRecord(tag,namedFields,campaign->multiplayer);
  }else if(tag=="STORM"){
   // STORM|calm ms|warning ms|storm ms|damage per second|ambient ash (0-1): one cycle for the campaign.
   if(f.size()!=6)throw std::runtime_error("malformed STORM record");
   campaign->storm={integer(f,1,"storm calm"),integer(f,2,"storm warning"),integer(f,3,"storm duration"),number(f,4,"storm damage"),number(f,5,"ambient ash")};
   const auto&s=campaign->storm;if(s.calmMs<1000||s.warningMs<0||s.stormMs<1000||s.damage<0||s.damage>100||s.ambientAsh<0||s.ambientAsh>1)throw std::runtime_error("invalid STORM timing or strength");
  }else if(tag=="SHELTER"){
   // SHELTER|map|x1|y1|x2|y2|bottom|top: under this roof the storm does no harm.
   if(f.size()!=8)throw std::runtime_error("malformed SHELTER record");auto map=mapAt(maps,f);
   Shelter s{number(f,2,"shelter x1"),number(f,3,"shelter y1"),number(f,4,"shelter x2"),number(f,5,"shelter y2"),number(f,6,"shelter bottom"),number(f,7,"shelter top")};
   if(s.x2<=s.x1||s.y2<=s.y1||s.top<=s.bottom)throw std::runtime_error("empty SHELTER box");map->shelters.push_back(s);
  }else if(tag=="ACTOR_RISE"){
   // ACTOR_RISE|map|actor|seconds: how long he lies there when he is knocked over (0: he does not get up again).
   if(f.size()!=4)throw std::runtime_error("malformed ACTOR_RISE record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");const float lies=number(f,3,"seconds on the floor");
   if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("ACTOR_RISE has no actor");if(!(lies>=0&&lies<=120))throw std::runtime_error("ACTOR_RISE is 0 to 120 seconds");map->actorTracks[size_t(index)].ai.riseSeconds=lies;
  }else if(tag=="ACTOR_STANCE"){
   // ACTOR_STANCE|map|actor|state: the state holding this squad's stance (0 declared, 1 hostile, 2 truce, 3 ally).
   if(f.size()!=4||f[3].empty())throw std::runtime_error("malformed ACTOR_STANCE record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");
   if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("stance has no actor");map->actorTracks[size_t(index)].ai.stance=stateField(f[3]);
  }else if(tag=="ACTOR_TALK"){
   // ACTOR_TALK|map|actor|node: the dialogue node E opens on this actor.
   if(f.size()!=4||f[3].empty())throw std::runtime_error("malformed ACTOR_TALK record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");
   if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("dialogue has no actor");map->actorTracks[size_t(index)].talk=stateField(f[3]);
  }else if(tag=="DIALOGUE"){
   // DIALOGUE|map|node|speaker|line|voice
   if(f.size()!=6||f[2].empty())throw std::runtime_error("malformed DIALOGUE record");auto map=mapAt(maps,f);
   map->dialogue.push_back({stateField(f[2]),decode(f[3]),decode(f[4]),decode(f[5]),{}});
  }else if(tag=="DIALOGUE_REPLY"){
   // DIALOGUE_REPLY|map|node|text|next|require|requireValue|hide|sets|stance
   // sets: state=value pairs joined by ';'. next and stance may be empty (end; no change).
   if(f.size()!=10||f[2].empty()||f[3].empty())throw std::runtime_error("malformed DIALOGUE_REPLY record");auto map=mapAt(maps,f);StateId node=stateField(f[2]);
   auto owner=std::find_if(map->dialogue.begin(),map->dialogue.end(),[&](const DialogueNode&n){return n.id==node;});
   if(owner==map->dialogue.end())throw std::runtime_error("dialogue reply before its node");
   DialogueReply reply;reply.text=decode(f[3]);reply.next=f[4].empty()?0:stateField(f[4]);reply.require=f[5].empty()?0:stateField(f[5]);
   reply.requireValue=integer(f,6,"reply require value");reply.hide=f[7].empty()?0:stateField(f[7]);
   std::string sets=decode(f[8]);for(size_t at=0;at<sets.size();){size_t end=sets.find(';',at);if(end==std::string::npos)end=sets.size();auto pair=sets.substr(at,end-at);at=end+1;if(pair.empty())continue;
    auto eq=pair.find('=');if(eq==std::string::npos||eq==0)throw std::runtime_error("dialogue reply sets need state=value");reply.sets.push_back({stateField(pair.substr(0,eq)),std::stoi(pair.substr(eq+1))});}
   reply.stance=f[9].empty()?-1:integer(f,9,"reply stance");if(reply.stance<-1||reply.stance>3)throw std::runtime_error("invalid reply stance");
   owner->replies.push_back(std::move(reply));
  }else if(tag=="ACTOR_ROLE"){
   if(f.size()!=4)throw std::runtime_error("malformed ACTOR_ROLE record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index"),role=integer(f,3,"squad role");if(index<0||index>=int(map->actorTracks.size())||role<0||role>int(LastGuardRole))throw std::runtime_error("invalid guard role");map->actorTracks[size_t(index)].ai.role=GuardSquadRole(role);guardTargets.emplace_back(integer(f,1,"map index"),index);
  }else if(tag=="ACTOR_TACTICS"){
   if(f.size()!=5)throw std::runtime_error("malformed ACTOR_TACTICS record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index"),suppress=integer(f,3,"suppress fire");
   if(index<0||index>=int(map->actorTracks.size())||suppress<0||suppress>1)throw std::runtime_error("invalid actor tactics target or suppression");
   auto&ai=map->actorTracks[size_t(index)].ai;ai.suppress=suppress!=0;ai.grenades=integer(f,4,"grenade inventory");guardTargets.emplace_back(integer(f,1,"map index"),index);
  }else if(tag=="ACTOR_PATROL"){
   // Optional |look: the bearing held at this post.
   if(f.size()!=7&&f.size()!=8)throw std::runtime_error("malformed ACTOR_PATROL record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");
   if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("patrol point has no actor");
   map->actorTracks[size_t(index)].ai.patrol.push_back({{number(f,3,"patrol x"),number(f,4,"patrol y")},number(f,5,"patrol height"),integer(f,6,"patrol pause")});
   if(given(7))map->actorTracks[size_t(index)].ai.patrol.back().look=number(f,7,"patrol look");
   guardTargets.emplace_back(integer(f,1,"map index"),index);
  }else if(tag=="ACTOR_HEALTH"){
   if(f.size()!=6||f[4].empty()||f[5].empty())throw std::runtime_error("malformed ACTOR_HEALTH record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("health has no actor");auto& t=map->actorTracks[size_t(index)];t.health=integer(f,3,"actor health");t.damageState=stateField(f[4]);t.deadState=stateField(f[5]);
  }else if(tag=="ACTOR_SUSPEND"){
   if(f.size()!=4)throw std::runtime_error("malformed ACTOR_SUSPEND record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("suspension has no actor");map->actorTracks[size_t(index)].suspensionTop=number(f,3,"suspension top");
  }else if(tag=="ACTOR_PLATFORM"){
   if(f.size()!=6)throw std::runtime_error("malformed ACTOR_PLATFORM record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("platform has no actor");auto& t=map->actorTracks[size_t(index)];t.platform=true;t.footprint={number(f,3,"platform width"),number(f,4,"platform depth")};t.thickness=number(f,5,"platform thickness");
  }else if(tag=="ACTOR_PRELUDE"){
   if(f.size()!=5)throw std::runtime_error("malformed ACTOR_PRELUDE record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("prelude has no actor");auto& actor=map->actorTracks[size_t(index)];actor.idleUntilMs=integer(f,3,"idle duration");actor.approachUntilMs=integer(f,4,"approach end");
  }else if(tag=="SEQUENCE_SIGHT"){
   if(f.size()!=5)throw std::runtime_error("malformed SEQUENCE_SIGHT record");auto map=mapAt(maps,f);int index=integer(f,2,"sequence index");if(index<0||index>=int(map->timedSequences.size()))throw std::runtime_error("sight has no sequence");map->timedSequences[size_t(index)].sightActor=integer(f,3,"sight actor");map->timedSequences[size_t(index)].sightDistance=number(f,4,"sight range");
  }else if(tag=="ACTOR_KEY"||tag=="ACTOR_IDLE_KEY"){
   if(f.size()!=10&&f.size()!=11)throw std::runtime_error("malformed actor key record");auto map=mapAt(maps,f);int index=integer(f,2,"actor index");if(index<0||index>=int(map->actorTracks.size()))throw std::runtime_error("actor key has no actor");
   ActorKey key{integer(f,3,"actor time"),{number(f,4,"actor x"),number(f,5,"actor y")},number(f,6,"actor z"),number(f,7,"actor yaw"),integer(f,8,"actor clip"),number(f,9,"actor phase")};if(f.size()>10)key.lookAtActor=integer(f,10,"look target");
   auto& actor=map->actorTracks[size_t(index)];(tag=="ACTOR_KEY"?actor.keys:actor.idleKeys).push_back(key);
  }else if(tag=="SEQUENCE_CUE"){
   // Optional |aiRadius: how far the AI hears it (0 as its sound allows).
   if(f.size()<10||f.size()>13)throw std::runtime_error("malformed SEQUENCE_CUE record");auto map=mapAt(maps,f);int sound=integer(f,4,"cue sound");if(sound<0||sound>=int(Sound::Count))throw std::runtime_error("invalid cue sound");
   map->sequenceCues.push_back({stateField(f[2]),integer(f,3,"cue time"),Sound(sound),{number(f,5,"cue x"),number(f,6,"cue y")},number(f,7,"cue gain"),number(f,8,"cue pitch"),decode(f[9]),f.size()>=11&&!f[10].empty()?number(f,10,"cue height"):std::numeric_limits<float>::quiet_NaN()});
   if(f.size()>=12)map->sequenceCues.back().voice=decode(f[11]); // a voiced take (NpcVoiceClip::line)
   if(given(12))map->sequenceCues.back().aiRadius=number(f,12,"cue AI radius");
  }else if(tag=="HAZARD"){
   if(f.size()<10)throw std::runtime_error("malformed HAZARD record");auto map=mapAt(maps,f);int kind=integer(f,2,"hazard kind");if(kind<0||kind>int(Hazard::Kind::Anomaly))throw std::runtime_error("invalid hazard kind");
   map->hazards.push_back({Hazard::Kind(kind),number(f,3,"hazard x1"),number(f,4,"hazard y1"),number(f,5,"hazard x2"),number(f,6,"hazard y2"),number(f,7,"hazard bottom"),number(f,8,"hazard top"),number(f,9,"hazard damage")});
   // |state|value|invert|period|onTime|phase: switched like a LIGHT (state gate, timed window).
   {auto& h=map->hazards.back();if(given(10))h.enabledFlag=stateField(f[10]);if(given(11))h.enabledValue=integer(f,11,"hazard state value");if(given(12))h.invertFlag=boolean(f,12,"hazard invert");
    if(given(13))h.period=number(f,13,"hazard period");if(given(14))h.onTime=number(f,14,"hazard on time");if(given(15))h.phase=number(f,15,"hazard phase");}
  }else if(tag=="EMITTER"){
   // EMITTER|map|x|y|z|driftX|driftY|rise|rate|radius|growth|count[|kind|strength|state|value|invert|period|onTime|phase]:
   // `count` puffs in the air at once, each living 1/rate s, leaving at `radius`, swelling by `growth`,
   // carried driftX, driftY, rise metres over its life. kind (World.h ParticleKind): 0 the old plume
   // (steam indoors, smoke under the sky), 1 smoke, 2 steam, 3 sparks (a shower of `count` every 1/rate s
   // along the drift, strength its heat), 4 dust (motes filling a box: drift its half sizes, rise its
   // height), 5 debris (grit from a crack), 6 drips, 7 spray, 8 fire (radius its half width, growth its
   // flames' height), 9 toxic gas (a pool: drift its half sizes, rise its depth), 10 the glow round live
   // current, 11 moving air (Smoke.cpp: drift and rise its reach, growth under 0 an extractor); strength 0-4 how thick or bright; the rest switch it like a HAZARD.
   if(f.size()<12||f.size()>20)throw std::runtime_error("malformed EMITTER record");auto map=mapAt(maps,f);
   ParticleEmitter e{{number(f,2,"emitter x"),number(f,3,"emitter y")},number(f,4,"emitter z"),{number(f,5,"emitter drift x"),number(f,6,"emitter drift y")},number(f,7,"emitter rise"),number(f,8,"emitter rate"),number(f,9,"emitter radius"),number(f,10,"emitter growth"),integer(f,11,"emitter count")};
   if(given(12)){const int kind=integer(f,12,"emitter kind");if(kind<0||kind>=int(ParticleKind::Count))throw std::runtime_error("invalid emitter kind");e.kind=ParticleKind(kind);}
   // A strength past the top is the top: Builders before 1.7.3 could save one, and the whole map was refused.
   if(given(13))e.strength=std::min(number(f,13,"emitter strength"),4.f);if(given(14))e.enabledFlag=stateField(f[14]);if(given(15))e.enabledValue=integer(f,15,"emitter state value");
   if(given(16))e.invertFlag=boolean(f,16,"emitter invert");if(given(17))e.period=number(f,17,"emitter period");if(given(18))e.onTime=number(f,18,"emitter on time");if(given(19))e.phase=number(f,19,"emitter phase");
   if(e.kind==ParticleKind::Plume&&e.count>32)e.count=32;
   if(!validParticleEmitter(e))throw std::runtime_error("emitter parameters out of range");
   if(map->emitters.size()>=64)throw std::runtime_error("too many EMITTER records in one map");map->emitters.push_back(e);
  }else if(tag=="STAIR"){
   if(f.size()<11||f.size()>14)throw std::runtime_error("malformed STAIR record");auto map=mapAt(maps,f);map->stairs.push_back({
    number(f,2,"stair x1"),number(f,3,"stair y1"),number(f,4,"stair x2"),number(f,5,"stair y2"),number(f,6,"stair bottom"),number(f,7,"stair top"),
    integer(f,8,"stair steps"),boolean(f,9,"stair along y"),boolean(f,10,"stair ascending"),f.size()>11&&!f[11].empty()?boolean(f,11,"stair open underside"):false,f.size()>12&&!f[12].empty()?number(f,12,"stair tread thickness"):.12f,f.size()>13&&!f[13].empty()?boolean(f,13,"stair side rails"):false});
   // tread= riser= stringer=: structure materials for the walking face, the step body and the side guards.
   {auto& st=map->stairs.back();st.tread=finishField(namedFields,"tread");st.riser=finishField(namedFields,"riser");st.stringer=finishField(namedFields,"stringer");st.treadTurn=turnField(namedFields,"treadturn");}
  }else if(tag=="CREATURE"){
   if(f.size()<6)throw std::runtime_error("malformed CREATURE record");auto map=mapAt(maps,f);int kind=integer(f,2,"creature kind");if(kind<0||kind>=CreatureKindCount)throw std::runtime_error("invalid creature kind");
   CreatureSpawn spawn{CreatureKind(kind),{number(f,3,"creature x"),number(f,4,"creature y")},number(f,5,"creature z")};
   // Optional: size (.5-2), health (0 the kind's own) and a wake state that
   // keeps it dormant, blind and deaf until set or until it is hurt.
   if(f.size()>6&&!f[6].empty())spawn.scale=number(f,6,"creature scale");
   if(f.size()>7&&!f[7].empty())spawn.health=number(f,7,"creature health");
   if(f.size()>8&&!f[8].empty())spawn.wakeState=stateField(f[8]);
   // A hunter name makes it a recurring animal (it cannot die; it runs, is
   // gone, and spawns sharing the name are it coming back); prey names an
   // actor on this map (track index) it comes out for first.
   if(f.size()>9&&!f[9].empty())spawn.hunter=stateField(f[9]);
   if(f.size()>10&&!f[10].empty())spawn.prey=integer(f,10,"creature prey");
   if(f.size()>11||spawn.scale<.5f||spawn.scale>2||spawn.health<0||spawn.health>5000||spawn.prey<-1||spawn.prey>4096)throw std::runtime_error("creature parameters out of range");
   map->creatureSpawns.push_back(spawn);
  }else if(tag=="PICKUP"){
   if(f.size()<5)throw std::runtime_error("malformed PICKUP record");auto map=mapAt(maps,f);int kind=integer(f,2,"pickup kind");if(kind<0||kind>int(PickupKind::Good))throw std::runtime_error("invalid pickup kind");
   map->pickupSpawns.push_back({{number(f,3,"pickup x"),number(f,4,"pickup y")},PickupKind(kind)});
   if(given(5))map->pickupSpawns.back().z=number(f,5,"pickup z"); // absolute height (empty: on the floor)
   if(const auto* field=findNamedField(namedFields,"respawn")){const float s=number({field->value},0,"pickup respawn");
    if(!(s>=0&&s<=3600))throw std::runtime_error("PICKUP respawn="+field->value+" is not a number of seconds from 0 to 3600");map->pickupSpawns.back().respawn=s;}
   if(const auto* field=findNamedField(namedFields,"item"))map->pickupSpawns.back().item=stateField(decode(field->value));
   if((kind==int(PickupKind::Good))!=(map->pickupSpawns.back().item!=0))throw std::runtime_error("PICKUP kind 10 and item= go together: the kind says it is a thing to use, item= says which");
  }else if(tag=="CLUTTER"){
   if(f.size()<7)throw std::runtime_error("malformed CLUTTER record");auto map=mapAt(maps,f);int kind=integer(f,2,"clutter kind");if(kind<0||kind>7)throw std::runtime_error("invalid clutter kind");
   map->clutterSpawns.push_back({kind,{number(f,3,"clutter x"),number(f,4,"clutter y")},number(f,5,"clutter z"),number(f,6,"clutter yaw")});
   if(kind==7){if(f.size()!=14)throw std::runtime_error("model CLUTTER needs model, dimensions, pose and break state");auto&v=map->clutterSpawns.back();v.model=integer(f,7,"prop model");v.width=number(f,8,"prop width");v.depth=number(f,9,"prop depth");v.height=number(f,10,"prop height");v.pitch=number(f,11,"prop pitch");v.roll=number(f,12,"prop roll");v.breakState=stateField(f[13]);}
  }else if(tag=="BREAKABLE"){
   if(f.size()!=13&&f.size()!=15)throw std::runtime_error("malformed BREAKABLE record");auto map=mapAt(maps,f);
   Breakable v{number(f,2,"breakable x1"),number(f,3,"breakable y1"),number(f,4,"breakable x2"),number(f,5,"breakable y2"),number(f,6,"breakable bottom"),number(f,7,"breakable top"),integer(f,8,"breakable material"),number(f,9,"breakable health"),boolean(f,10,"breakable holds"),stateField(f[11]),stateField(f[12])};
   if(f.size()==15){v.fixture=integer(f,13,"breakable fixture");v.part=unsigned(integer(f,14,"breakable part"));}
   // Map format 2: glaze= how the glass looks (clear dirty tinted frosted wired block diamond roundel honeycomb stained), cracked= star cracks it starts with (0-8).
   if(const auto* g=findNamedField(namedFields,"glaze")){if(!parseGlazeWord(decode(g->value),v.glaze))throw std::runtime_error("named field glaze="+g->value+": use clear, dirty, tinted, frosted, wired, block, diamond, roundel, honeycomb or stained");}
   if(const auto* c=findNamedField(namedFields,"cracked")){int n=-1;try{n=std::stoi(c->value);}catch(...){}if(n<0||n>8||std::to_string(n)!=c->value)throw std::runtime_error("named field cracked="+c->value+": 0 to 8");v.cracks=std::uint8_t(n);}
   if(const auto* g=findNamedField(namedFields,"glass"))v.glass=glassColour(*g);
   map->breakables.push_back(v);
  }else if(tag=="GLAZING"){
   // GLAZING|map|x1|y1|x2|y2|bottom|top, then named fields: a window wall or storefront (World.h Glazing, Openings.cpp).
   auto map=mapAt(maps,f);map->glazings.push_back(parseGlazing(f,namedFields));
  }else if(tag=="JOINT"){
   // JOINT|map|kind|propA|propB|x|y|z[|x2|y2|z2], then named fields: a joint between props, or a prop and
   // the room (propB -1). World.h PropJoint; docs/Systems/map-format.md lists the words and fields.
   if(f.size()!=8&&f.size()!=11)throw std::runtime_error("malformed JOINT record (JOINT|map|kind|propA|propB|x|y|z[|x2|y2|z2])");auto map=mapAt(maps,f);PropJoint j;
   if(!parsePropJointWord(f[2],j.kind))throw std::runtime_error("joint kind is hinge, ball, slider, weld, rope, chain, spring, rod, pulley or winch: "+f[2]);
   j.propA=integer(f,3,"joint prop");j.propB=integer(f,4,"joint other prop");if(j.propA<0||j.propB<-1||j.propA==j.propB)throw std::runtime_error("invalid joint props");
   j.at={number(f,5,"joint x"),number(f,6,"joint y"),number(f,7,"joint z")};j.to=j.at;
   if(f.size()==11)j.to={number(f,8,"joint x2"),number(f,9,"joint y2"),number(f,10,"joint z2")};
   else if(j.rope())throw std::runtime_error("a rope, chain, spring, rod, pulley or winch joint needs its other end (x2|y2|z2)");
   if(j.kind==PropJointKind::Pulley&&j.propB<0)throw std::runtime_error("a pulley joins two props");
   auto num=[](const std::string& v,const char* what){size_t used=0;float x=0;try{x=std::stof(v,&used);}catch(...){used=0;}if(used!=v.size()||!std::isfinite(x))throw std::runtime_error(std::string("invalid joint ")+what+": "+v);return x;};
   auto vec=[&](const std::string& v,const char* what)->Point3{if(v=="x")return {1,0,0};if(v=="y")return {0,1,0};if(v=="z")return {0,0,1};
    const auto a=v.find(','),b=a==std::string::npos?a:v.find(',',a+1);if(b==std::string::npos)throw std::runtime_error(std::string("joint ")+what+" is x, y, z or three numbers a,b,c: "+v);
    return {num(v.substr(0,a),what),num(v.substr(a+1,b-a-1),what),num(v.substr(b+1),what)};};
   const bool angular=j.kind==PropJointKind::Hinge;const float unit=angular?kPi/180:1.f;
   bool overSet=false,over2Set=false;j.axis=j.kind==PropJointKind::Hinge?Point3{1,0,0}:Point3{0,0,1};
   for(const auto& n:namedFields){const std::string& k=n.key;const std::string& v=n.value;
    if(k=="axis"){j.axis=vec(v,"axis");{const float l=std::sqrt(j.axis.x*j.axis.x+j.axis.y*j.axis.y+j.axis.z*j.axis.z);if(l<1e-4f)throw std::runtime_error("joint axis must not be zero");j.axis=j.axis*(1/l);}}
    else if(k=="length"){j.length=num(v,"length");if(j.length<0||j.length>30)throw std::runtime_error("joint length is 0 to 30 m");}
    else if(k=="min"){j.lower=num(v,"min")*unit;j.limited=true;}
    else if(k=="max"){j.upper=num(v,"max")*unit;j.limited=true;}
    else if(k=="cone"){j.cone=num(v,"cone");if(j.cone<0||j.cone>179)throw std::runtime_error("joint cone is 0 to 179 degrees");}
    else if(k=="cone2"){j.cone2=num(v,"cone2");if(j.cone2<0||j.cone2>179)throw std::runtime_error("joint cone2 is 0 to 179 degrees");}
    else if(k=="twist"){j.twist=num(v,"twist");if(j.twist<0||j.twist>179)throw std::runtime_error("joint twist is 0 to 179 degrees");}
    else if(k=="stiffness"){j.hertz=num(v,"stiffness");if(j.hertz<0||j.hertz>60)throw std::runtime_error("joint stiffness is 0 to 60 Hz");}
    else if(k=="damping"){j.damping=num(v,"damping");if(j.damping<0||j.damping>10)throw std::runtime_error("joint damping is 0 to 10");}
    else if(k=="motor"){if(v=="speed")j.motor=1;else if(v=="servo")j.motor=2;else if(v=="off"||v=="none")j.motor=0;else throw std::runtime_error("joint motor is speed, servo or off: "+v);}
    else if(k=="speed")j.speed=num(v,"speed")*unit;
    else if(k=="force"){j.force=num(v,"force");if(j.force<0)throw std::runtime_error("joint force must not be negative");}
    else if(k=="target")j.target=num(v,"target")*unit;
    else if(k=="breaks"){j.breakForce=num(v,"breaks");if(j.breakForce<0)throw std::runtime_error("joint breaks must not be negative");}
    else if(k=="over"){j.over=vec(v,"over");overSet=true;}
    else if(k=="over2"){j.over2=vec(v,"over2");over2Set=true;}
    else if(k=="ratio"){j.ratio=num(v,"ratio");if(j.ratio<.1f||j.ratio>10)throw std::runtime_error("joint ratio is 0.1 to 10");}
    else if(k=="state"||k=="switch"){const std::vector<std::string> one{v};(k=="state"?j.snapState:j.motorState)=scriptName(one,0,k=="state"?"joint state":"joint switch");}
    else if(k=="drive"){const std::vector<std::string> one{v};j.drive=scriptName(one,0,"joint drive");}
    else if(k=="radius"){j.radius=num(v,"radius");if(j.radius<0||j.radius>.1f)throw std::runtime_error("joint radius is 0 to 0.1 m");}
    else if(k=="friction"){j.friction=num(v,"friction");if(j.friction<0||j.friction>5000)throw std::runtime_error("joint friction is 0 to 5000 (N m on a hinge or ball, N on a slider)");}
    else if(k=="detent"){j.detentCount=0;size_t at=0;while(true){const size_t comma=v.find(',',at);const std::string one=v.substr(at,comma==std::string::npos?std::string::npos:comma-at);
      if(j.detentCount>=4)throw std::runtime_error("joint detent takes at most four places: "+v);j.detents[size_t(j.detentCount++)]=num(one,"detent")*unit;if(comma==std::string::npos)break;at=comma+1;}}
    else if(k=="catch"){j.catchRange=num(v,"catch")*unit;if(j.catchRange<=0||j.catchRange>(angular?kPi*.5f:.5f))throw std::runtime_error("joint catch is over 0, at most 90 degrees or 0.5 m");}
    else if(k=="latch"){j.latch=num(v,"latch");if(j.latch<0)throw std::runtime_error("joint latch must not be negative");}}
   if(j.limited&&j.lower>j.upper)throw std::runtime_error("joint min is more than its max");
   if(j.detentCount>0&&j.kind!=PropJointKind::Hinge&&j.kind!=PropJointKind::Slider)throw std::runtime_error("joint detent= is for a hinge or a slider");
   if(j.friction>0&&j.kind!=PropJointKind::Hinge&&j.kind!=PropJointKind::Slider&&j.kind!=PropJointKind::Ball)throw std::runtime_error("joint friction= is for a hinge, a slider or a ball");
   if(j.kind==PropJointKind::Pulley&&(!overSet||!over2Set))throw std::runtime_error("a pulley needs over= and over2= (where each rope goes over)");
   if(j.kind==PropJointKind::Winch&&j.motor==0)j.motor=1;
   map->joints.push_back(j);
  }else if(tag=="CLOTH"){
   // CLOTH|map|kind|x|y|z[|x2|y2|z2], then named fields: a curtain on its rail, a strap, a cable (World.h ClothSpec,
   // game/Cloth.cpp; docs/Systems/map-format.md).
   if(f.size()!=6&&f.size()!=9)throw std::runtime_error("malformed CLOTH record (CLOTH|map|kind|x|y|z[|x2|y2|z2])");auto map=mapAt(maps,f);ClothSpec c;
   if(!parseClothWord(f[2],c.kind))throw std::runtime_error("cloth kind is curtain, strap or cable: "+f[2]);
   c.at={number(f,3,"cloth x"),number(f,4,"cloth y"),number(f,5,"cloth z")};c.to=c.at;
   if(f.size()==9)c.to={number(f,6,"cloth x2"),number(f,7,"cloth y2"),number(f,8,"cloth z2")};
   else if(c.kind!=ClothKind::Strap)throw std::runtime_error("a curtain or a cable needs its other end (x2|y2|z2)");
   auto num=[](const std::string& v,const char* what,float lo,float hi){size_t used=0;float x=0;try{x=std::stof(v,&used);}catch(...){used=0;}
    if(used!=v.size()||!std::isfinite(x)||x<lo||x>hi)throw std::runtime_error(std::string("cloth ")+what+" is "+std::to_string(lo).substr(0,4)+" to "+std::to_string(hi).substr(0,4)+": "+v);return x;};
   for(const auto& n:namedFields){const std::string& k=n.key;const std::string& v=n.value;
    if(k=="drop")c.drop=num(v,"drop",.1f,8);
    else if(k=="length")c.length=num(v,"length",.1f,20);
    else if(k=="width")c.width=num(v,"width",.01f,.5f);
    else if(k=="radius")c.radius=num(v,"radius",.003f,.1f);
    else if(k=="mass")c.mass=num(v,"mass",.01f,50);
    else if(k=="stiffness")c.stiffness=num(v,"stiffness",1,120);
    else if(k=="attached"){if(!parseAttachedWord(v,c.attached))throw std::runtime_error("cloth attached is no, loose, yes or firm: "+v);}
    else if(k=="folds")c.folds=num(v,"folds",0,.15f);
    else if(k=="loose"){if(v=="1"||v=="yes"||v=="true")c.loose=true;else if(v=="0"||v=="no"||v=="false")c.loose=false;else throw std::runtime_error("cloth loose is 1 or 0: "+v);}
    else if(k=="burns"||k=="alight"){if(v!="0"&&v!="1")throw std::runtime_error("cloth "+k+" is 1 or 0: "+v);if(k=="burns")c.burns=v=="1";else c.alight=v=="1";}}
   if(c.kind==ClothKind::Curtain){const float dx=c.to.x-c.at.x,dy=c.to.y-c.at.y;if(dx*dx+dy*dy<.04f)throw std::runtime_error("a curtain's rail is at least 0.2 m long");}
   if(c.loose&&c.kind!=ClothKind::Cable)throw std::runtime_error("cloth loose= is for a cable");
   map->cloths.push_back(c);
  }else if(tag=="BREACH"){
   // BREACH|map|x1|y1|x2|y2|bottom|top, then named fields: a hole broken through a wall (World.h Breach, Openings.cpp).
   auto map=mapAt(maps,f);map->breaches.push_back(parseBreach(f,namedFields));
  }else if(tag=="MATERIAL"){
   // MATERIAL|map|slot|name|base|red|green|blue|tint|brightness|contrast|shine|metal|glow|bumps|size
   if(f.size()!=16&&f.size()!=26)throw std::runtime_error("malformed MATERIAL record");auto map=mapAt(maps,f);MadeMaterial m;
   m.slot=integer(f,2,"material slot");m.name=f[3];m.base=integer(f,4,"material base");
   m.red=integer(f,5,"material red");m.green=integer(f,6,"material green");m.blue=integer(f,7,"material blue");
   const std::pair<float*,std::pair<float,float>> knobs[]={{&m.tint,{0,1}},{&m.brightness,{0,3}},{&m.contrast,{0,3}},{&m.shine,{0,1}},{&m.metal,{0,1}},{&m.glow,{0,1}},{&m.bumps,{0,3}},{&m.size,{.1f,8}}};
   for(size_t i=0;i<8;++i){*knobs[i].first=number(f,8+i,"material setting");if(!(*knobs[i].first>=knobs[i].second.first&&*knobs[i].first<=knobs[i].second.second))throw std::runtime_error("MATERIAL setting out of range");}
   // |weather|dirt|wet|red2|green2|blue2|two|world|seamless|stretch, all or none of them.
   if(f.size()==26){
    for(auto [value,at]:{std::pair{&m.weather,16},{&m.dirt,17},{&m.wet,18},{&m.two,22}}){*value=number(f,size_t(at),"material setting");if(!(*value>=0&&*value<=1))throw std::runtime_error("MATERIAL setting out of range");}
    m.red2=integer(f,19,"material red2");m.green2=integer(f,20,"material green2");m.blue2=integer(f,21,"material blue2");
    m.world=integer(f,23,"material world");m.seamless=integer(f,24,"material seamless");m.stretch=integer(f,25,"material stretch");
    if(m.red2<0||m.red2>255||m.green2<0||m.green2>255||m.blue2<0||m.blue2>255||(m.world&~1)||(m.seamless&~1)||(m.stretch&~1))throw std::runtime_error("MATERIAL second colour is 0-255 and its switches 0 or 1");
   }
   if(!madeMaterialSlot(m.slot)||!plainFinishAllowed(m.base)||m.red<0||m.red>255||m.green<0||m.green>255||m.blue<0||m.blue>255)throw std::runtime_error("MATERIAL needs a slot 200-247, a built-in base finish and colours 0-255");
   for(const auto& other:map->madeMaterials)if(other.slot==m.slot)throw std::runtime_error("two MATERIAL records use one slot");
   if(const auto* own=findNamedField(namedFields,"art")){m.art=decode(own->value);if(m.art.empty())throw std::runtime_error("art= is the name of a SIGN_ART");materialArt.push_back({map,map->madeMaterials.size(),lineNumber});}
   map->madeMaterials.push_back(std::move(m));
  }else if(tag=="PIPE"){
   if(f.size()<9)throw std::runtime_error("malformed PIPE record");auto map=mapAt(maps,f);map->pipes.push_back({
    {number(f,2,"pipe x1"),number(f,3,"pipe y1")},{number(f,4,"pipe x2"),number(f,5,"pipe y2")},number(f,6,"pipe z"),number(f,7,"pipe radius"),number(f,8,"pipe end z"),f.size()>9?integer(f,9,"pipe material"):0});
   // 0-6 the PipeRun finishes; any other number (the campaign has 7, 8 and 20) is drawn as service pipe.
   if(map->pipes.back().material<0||map->pipes.back().material>99)throw std::runtime_error("invalid pipe material");
  }else if(tag=="LEAD"){
   // LEAD|map|ax|ay|az|bx|by|bz|length|radius[|material|live|state|prop|ox|oy|oz|loose|panel|socket|terminal]: prop is the map's
   // CLUTTER record (from 0, file order) it clips to; without one the far end is fixed at b, or loose.
   // Fields after radius may be empty or left off: material 7, not live, no state or prop, offset 0.
   // A test lead names its FIXTURE `panel` (from 0) and that model's `socket`, which places its anchor
   // (ax|ay|az may be empty), and its prop's `terminal`, which places its offset (ox|oy|oz empty).
   if(f.size()<10||f.size()>21)throw std::runtime_error("malformed LEAD record");auto map=mapAt(maps,f);Lead v;
   const bool panel=f.size()>18&&!f[18].empty();auto anchor=[&](size_t i,const char* label){return panel&&f[i].empty()?0.f:number(f,i,label);};
   v.anchor={anchor(2,"lead ax"),anchor(3,"lead ay"),anchor(4,"lead az")};v.end={number(f,5,"lead bx"),number(f,6,"lead by"),number(f,7,"lead bz")};
   v.length=number(f,8,"lead length");v.radius=number(f,9,"lead radius");if(f.size()>10&&!f[10].empty())v.material=integer(f,10,"lead material");
   if(f.size()>11&&!f[11].empty())v.live=boolean(f,11,"lead live");if(f.size()>12&&!f[12].empty())v.state=stateField(f[12]);
   if(f.size()>13&&!f[13].empty())v.prop=integer(f,13,"lead prop");
   auto offset=[&](size_t i,const char* label){return f[i].empty()?0.f:number(f,i,label);};
   if(f.size()>16)v.offset={offset(14,"lead ox"),offset(15,"lead oy"),offset(16,"lead oz")};else if(f.size()>14)throw std::runtime_error("lead offset needs all three of ox, oy and oz");
   if(f.size()>17&&!f[17].empty())v.loose=boolean(f,17,"lead loose");
   const std::string socket=f.size()>19?f[19]:"",terminal=f.size()>20?f[20]:"";
   if(panel!=!socket.empty()||(!terminal.empty()&&v.prop<0))throw std::runtime_error("a LEAD panel needs its socket, and a terminal its prop");
   if(panel||!terminal.empty()){if(panel&&v.loose)v.terminal={0,0,1};seats.push_back({map,map->leads.size(),panel?integer(f,18,"lead panel"):-1,socket,terminal});}
   if(const auto* ends=findNamedField(namedFields,"ends")){
    if(ends->value!="bare"&&ends->value!="clamp")throw std::runtime_error("ends="+ends->value+" is not bare or clamp");v.bareEnds=ends->value=="bare";}
   if(const auto* lit=findNamedField(namedFields,"lit"))v.lit=stateField(decode(lit->value));
   map->leads.push_back(v);
  }else if(tag=="ANIM"){
   // ANIM|map|name|rig|seconds|loop: an animation clip. rig skinbot, creature:K, person:V, model:N or none.
   if(f.size()!=6)throw std::runtime_error("malformed ANIM record");auto map=mapAt(maps,f);AnimClip c;
   (void)scriptName(f,2,"animation name");c.name=decode(f[2]);if(findAnim(map->animClips,c.name))throw std::runtime_error("duplicate ANIM name "+c.name);
   if(!readAnimRig(decode(f[3]),c))throw std::runtime_error("ANIM rig "+decode(f[3])+" is not skinbot, creature:K, person:V, model:N or none");
   if((c.rig==AnimRig::Creature&&c.index>=CreatureKindCount)||(c.rig==AnimRig::Person&&c.index>int(LastActorVisual))||(c.rig==AnimRig::Model&&c.index>=FacilityModelCount))throw std::runtime_error("ANIM rig "+decode(f[3])+" is out of range");
   c.seconds=number(f,4,"animation seconds");if(!(c.seconds>=.05f&&c.seconds<=600))throw std::runtime_error("animation seconds must be 0.05 through 600");
   c.loop=boolean(f,5,"animation loop");if(map->animClips.size()>=128)throw std::runtime_error("too many ANIM records in one map");map->animClips.push_back(std::move(c));
  }else if(tag=="ANIM_KEY"){
   // ANIM_KEY|map|anim|channel|time|ease|a|b|c|d|e|f (Animation.h AnimChannel says what a..f move); channel state: |value|name.
   if(f.size()<7||f.size()>12)throw std::runtime_error("malformed ANIM_KEY record");auto map=mapAt(maps,f);(void)scriptName(f,2,"animation name");const auto name=decode(f[2]);
   AnimClip* clip=nullptr;for(auto& c:map->animClips)if(c.name==name)clip=&c;if(!clip)throw std::runtime_error("ANIM_KEY has no ANIM "+name+" above it");
   const int channel=animChannel(decode(f[3]));if(channel<0)throw std::runtime_error("unknown animation channel "+decode(f[3])+"; use root head armL armR legL legR clip sound state shake view size, or a joint: chest waist shoulderL shoulderR elbowL elbowR hipL hipR kneeL kneeR footL footR");
   AnimKey k;k.channel=AnimChannel(channel);k.time=number(f,4,"key time");if(!(k.time>=0&&k.time<=600))throw std::runtime_error("key time must be 0 through 600");k.ease=boolean(f,5,"key ease");
   if(k.channel==AnimChannel::State){if(f.size()!=8)throw std::runtime_error("a state key is |value|name");k.v[0]=float(integer(f,6,"state value"));(void)scriptName(f,7,"state name");k.text=decode(f[7]);}
   else for(size_t i=6;i<f.size();++i)if(!f[i].empty())k.v[i-6]=number(f,i,"key value");
   if(clip->keys.size()>=1024)throw std::runtime_error("too many keys in animation "+name);clip->keys.push_back(k);
  }else if(tag=="ANIM_SPAWN"){
   // ANIM_SPAWN|map|name|anim|x|y|z|yaw[|state|value|radius|delay|life|once|face|scale]
   if(f.size()<8||f.size()>16)throw std::runtime_error("malformed ANIM_SPAWN record");auto map=mapAt(maps,f);AnimSpawn s;
   (void)scriptName(f,2,"spawn name");s.name=decode(f[2]);for(const auto& other:map->animSpawns)if(other.name==s.name)throw std::runtime_error("duplicate ANIM_SPAWN name "+s.name);
   (void)scriptName(f,3,"animation name");s.clip=decode(f[3]);if(!findAnim(map->animClips,s.clip))throw std::runtime_error("ANIM_SPAWN "+s.name+" names no ANIM "+s.clip+" above it");
   s.pos={number(f,4,"spawn x"),number(f,5,"spawn y")};s.z=number(f,6,"spawn z");s.yaw=number(f,7,"spawn yaw")*3.14159265f/180.f;
   if(given(8)){(void)scriptName(f,8,"spawn state");s.state=decode(f[8]);}if(given(9))s.value=integer(f,9,"spawn value");if(given(10))s.radius=number(f,10,"spawn radius");
   if(given(11))s.delay=number(f,11,"spawn delay");if(given(12))s.life=number(f,12,"spawn life");if(given(13))s.once=boolean(f,13,"spawn once");if(given(14))s.face=boolean(f,14,"spawn face");
   if(given(15))s.scale=number(f,15,"spawn scale");
   if(const auto* field=findNamedField(namedFields,"while")){if(field->value!="0"&&field->value!="1")throw std::runtime_error("ANIM_SPAWN while is 1 to play only while its state holds, or 0");s.held=field->value=="1";
    if(s.held&&s.state.empty())throw std::runtime_error("ANIM_SPAWN "+s.name+": while=1 needs a state to go by");if(s.held)s.once=false;}
   if(const auto* field=findNamedField(namedFields,"by")){s.by=decode(field->value);if(s.by.empty()||s.by.size()>24)throw std::runtime_error("ANIM_SPAWN "+s.name+": by is a creature's name, 1 to 24 characters");}
   if(s.radius<0||s.delay<0||s.life<0||!(s.scale>=.05f&&s.scale<=20))throw std::runtime_error("ANIM_SPAWN "+s.name+": radius, delay and life cannot be negative; scale 0.05 through 20");
   if(map->animSpawns.size()>=128)throw std::runtime_error("too many ANIM_SPAWN records in one map");map->animSpawns.push_back(std::move(s));
  }else if(tag=="CREATURE_MOVE"){
   // CREATURE_MOVE|map|who|moment|anim[|state|value] (Animation.h CreatureMove).
   if(f.size()<5||f.size()>7)throw std::runtime_error("malformed CREATURE_MOVE record");auto map=mapAt(maps,f);CreatureMove m;
   m.who=decode(f[2]);if(m.who.empty()||m.who.size()>64)throw std::runtime_error("CREATURE_MOVE who is skinbot, kind:K or a creature's name");
   m.moment=animMoment(decode(f[3]));if(m.moment<0)throw std::runtime_error("unknown moment "+decode(f[3])+"; use wake notice windup strike hold hurt death");
   (void)scriptName(f,4,"animation name");m.clip=decode(f[4]);if(!findAnim(map->animClips,m.clip))throw std::runtime_error("CREATURE_MOVE names no ANIM "+m.clip+" above it");
   if(given(5)){(void)scriptName(f,5,"move state");m.state=decode(f[5]);}if(given(6))m.value=integer(f,6,"move value");
   if(map->creatureMoves.size()>=128)throw std::runtime_error("too many CREATURE_MOVE records in one map");map->creatureMoves.push_back(std::move(m));
  }else if(tag=="CHAIN"){
   // CHAIN|map|ax|ay|az|length|radius[|creature|ox|oy|oz]: a free hanging physics chain.
   // Without creature it hangs from ax|ay|az. With a CREATURE spawn index it hangs from that
   // creature at local offset (x right, y forward, z up from its feet).
   if(f.size()!=7&&f.size()!=11)throw std::runtime_error("malformed CHAIN record");auto map=mapAt(maps,f);Lead v;
   v.chain=true;v.loose=true;v.material=5;v.live=false;v.prop=-1;
   v.anchor={number(f,2,"chain ax"),number(f,3,"chain ay"),number(f,4,"chain az")};
   v.length=number(f,5,"chain length");v.radius=number(f,6,"chain radius");
   if(v.length<=0||v.radius<=0)throw std::runtime_error("invalid chain length or radius");
   if(f.size()==11){v.creature=integer(f,7,"chain creature");v.offset={number(f,8,"chain ox"),number(f,9,"chain oy"),number(f,10,"chain oz")};
    if(v.creature<0)throw std::runtime_error("chain creature out of range");}
   // cable=: what it is made of (LEAD's materials; 7 and up a torn cable, drawn dark and loose); absent, chain links.
   if(const auto* cable=findNamedField(namedFields,"cable")){int c=0;const auto& t=cable->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),c);
    if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||c<0||c>20)throw std::runtime_error("cable="+t+" is not a cable material 0 to 20");v.material=c;}
   v.end={v.anchor.x,v.anchor.y+.05f,v.anchor.z-v.length};map->leads.push_back(v);
  }else if(tag=="WATER"){
   // WATER|map|x1|y1|x2|y2|bed|surface[|murk][|clarity=|colour=|waves=|foam=|current=|heading=|tank=]: murk 0 clear to 1 black, standing water.
   if(f.size()<8||f.size()>9)throw std::runtime_error("malformed WATER record");auto map=mapAt(maps,f);map->waterVolumes.push_back({
    number(f,2,"water x1"),number(f,3,"water y1"),number(f,4,"water x2"),number(f,5,"water y2"),number(f,6,"water bed"),number(f,7,"water surface")});
   if(given(8)){const float murk=number(f,8,"water murk");if(!(murk>=0&&murk<=1))throw std::runtime_error("water murk is 0 to 1");map->waterVolumes.back().murk=murk;}
   // clarity= metres of sight, colour=#RRGGBB, waves= and foam= (1 as it comes, 0 none).
   auto& water=map->waterVolumes.back();
   auto knob=[&](const char* key,float& value,float lo,float hi){const auto* field=findNamedField(namedFields,key);if(!field)return;
    float v=0;const auto& t=field->value;const auto r=std::from_chars(t.data(),t.data()+t.size(),v);
    if(t.empty()||r.ec!=std::errc{}||r.ptr!=t.data()+t.size()||!(v>=lo&&v<=hi))throw std::runtime_error("WATER "+std::string(key)+"="+t+" is out of range");value=v;};
   knob("clarity",water.clarity,.1f,60);knob("waves",water.waves,0,3);knob("foam",water.foam,0,2);knob("current",water.current,0,4);
   if(const auto* field=findNamedField(namedFields,"tank")){const auto& v=field->value;if(v!="yes"&&v!="no"&&v!="1"&&v!="0")throw std::runtime_error("WATER tank="+v+" is yes or no");water.tank=v=="yes"||v=="1";
    if(water.tank&&water.surface-water.bed<.1f)throw std::runtime_error("a tank is at least 0.1 m deep");}
   {float degrees=0;knob("heading",degrees,-360,360);water.heading=degrees*kPi/180;}   // 0 east, 90 south, as every other turn on the plan
   if(const auto* field=findNamedField(namedFields,"colour")){std::string hex=decode(field->value);if(!hex.empty()&&hex[0]=='#')hex.erase(0,1);
    int c=0;const auto r=std::from_chars(hex.data(),hex.data()+hex.size(),c,16);
    if(hex.size()!=6||r.ec!=std::errc{}||r.ptr!=hex.data()+hex.size())throw std::runtime_error("colour="+field->value+" is not a colour; use RRGGBB, like 3FA7B0");water.colour=c;}
  }else if(tag=="WET"){
   // WET|map|x|y|radius|amount[|puddle]: a round wet patch; WET|map|x1|y1|x2|y2|amount|puddle: a box.
   // amount 0-1 how wet; puddle 1 lets puddles gather in it.
   if(f.size()<6||f.size()>8)throw std::runtime_error("malformed WET record");auto map=mapAt(maps,f);WetPatch p;
   if(f.size()==8){p.x1=number(f,2,"wet x1");p.y1=number(f,3,"wet y1");p.x2=number(f,4,"wet x2");p.y2=number(f,5,"wet y2");p.amount=number(f,6,"wet amount");p.puddle=boolean(f,7,"wet puddle");
    if(!(p.x2>p.x1&&p.y2>p.y1))throw std::runtime_error("WET box must have x2 > x1 and y2 > y1");}
   else{const float x=number(f,2,"wet x"),y=number(f,3,"wet y"),r=number(f,4,"wet radius");if(!(r>0&&r<=24))throw std::runtime_error("WET radius is over 0 and at most 24");
    p={x-r,y-r,x+r,y+r,number(f,5,"wet amount"),given(6)&&boolean(f,6,"wet puddle"),true};}
   if(!(p.amount>=0&&p.amount<=1))throw std::runtime_error("WET amount is 0 to 1");
   if(map->wetPatches.size()>=64)throw std::runtime_error("too many WET records in one map");map->wetPatches.push_back(p);
  }else if(tag=="WEAR"){
   // WEAR|map|kind|x1|y1|x2|y2|width[|amount[|z1[|z2]]]: what the building remembers. kind 0 dust, 1 polish, 2 oil, 3 decay,
   // 4 cracks, 5 dirt, 6 rust, 7 damp. With heights it is on the walls there; dust and decay, on whatever floor is at that height.
   if(f.size()<8||f.size()>11)throw std::runtime_error("malformed WEAR record");auto map=mapAt(maps,f);WearMark w;
   w.kind=integer(f,2,"wear kind");w.x1=number(f,3,"wear x1");w.y1=number(f,4,"wear y1");w.x2=number(f,5,"wear x2");w.y2=number(f,6,"wear y2");w.width=number(f,7,"wear width");if(given(8))w.amount=number(f,8,"wear amount");
   if(given(9)){w.z1=w.z2=number(f,9,"wear z1");if(given(10))w.z2=number(f,10,"wear z2");}
   if(w.kind<0||w.kind>=WearMark::Kinds||!(w.width>=.25f&&w.width<=24)||!(w.amount>=0&&w.amount<=1))throw std::runtime_error("invalid WEAR; kind 0-7 (dust, polish, oil, decay, cracks, dirt, rust, damp), width .25-24, amount 0-1");
   if(w.raised()&&!(std::fabs(w.z1)<=1000&&std::fabs(w.z2)<=1000))throw std::runtime_error("invalid WEAR; z1 and z2 are heights in metres");
   if(map->wearMarks.size()>=size_t(WearMark::Limit))throw std::runtime_error("too many WEAR records in one map");map->wearMarks.push_back(w);
  }else if(tag=="COMPACTOR"){
   if(f.size()<9)throw std::runtime_error("malformed COMPACTOR record");auto map=mapAt(maps,f);map->compactors.push_back({
    number(f,2,"compactor x1"),number(f,3,"compactor y1"),number(f,4,"compactor x2"),number(f,5,"compactor y2"),number(f,6,"compactor bed"),number(f,7,"compactor raised"),number(f,8,"compactor period"),0});
   if(given(9))map->compactors.back().stopState=stateField(f[9]); // |stop: a state that halts it
  }else if(tag=="HUNG_SUIT"){
   // HUNG_SUIT|map|x|y|z|facing: an empty suit hung by its hood from a hook (absolute height).
   if(f.size()!=6)throw std::runtime_error("malformed HUNG_SUIT record");auto map=mapAt(maps,f);
   map->hungSuits.push_back({{number(f,2,"suit hook x"),number(f,3,"suit hook y"),number(f,4,"suit hook z")},number(f,5,"suit facing")});
  }else if(tag=="CRATE"){
   // CRATE|map|x|y|z|size: a heavy crate to shove; z above the map's first floor.
   if(f.size()!=6)throw std::runtime_error("malformed CRATE record");auto map=mapAt(maps,f);PushCrate crate;
   crate.position={number(f,2,"crate x"),number(f,3,"crate y")};crate.z=number(f,4,"crate z");crate.size=number(f,5,"crate size");
   if(crate.size<=0||crate.size>3)throw std::runtime_error("invalid crate size");map->pushCrates.push_back(crate);
  }else if(tag=="CRATE_PLATE"){
   // CRATE_PLATE|map|x|y|state: a floor plate; its state is 1 while a crate rests on it.
   if(f.size()!=5)throw std::runtime_error("malformed CRATE_PLATE record");auto map=mapAt(maps,f);
   map->cratePlates.push_back({{number(f,2,"plate x"),number(f,3,"plate y")},given(4)?stateField(f[4]):0});
  }else if(tag=="CRATE_RESET"){
   // CRATE_RESET|map|state: setting it sends every crate on the map home.
   if(f.size()!=3)throw std::runtime_error("malformed CRATE_RESET record");auto map=mapAt(maps,f);map->crateReset=given(2)?stateField(f[2]):0;
  }else if(tag=="DECISION"){
   // DECISION|map|id|x|y|z and who= radius= again=: whoever comes by here picks one of the CHOICEs with the same id.
   if(f.size()<5||f.size()>6)throw std::runtime_error("malformed DECISION record: DECISION|map|id|x|y|z and then named fields");auto map=mapAt(maps,f);Decision d;
   d.id=decode(f[2]);if(d.id.empty()||d.id.size()>32)throw std::runtime_error("a DECISION's id is 1 to 32 characters");d.position={number(f,3,"decision x"),number(f,4,"decision y")};if(given(5))d.z=number(f,5,"decision z");
   if(d.position.x<0||d.position.y<0||d.position.x>World::Width||d.position.y>World::Height)throw std::runtime_error("a DECISION stands inside its map");
   for(const auto& n:namedFields){const auto& k=n.key;if(k=="name")d.name=decode(n.value);else if(k=="radius")d.radius=float(multiplayerValue(n,.3,12,false));else if(k=="again")d.again=float(multiplayerValue(n,0,3600,false));
    else if(k=="who"){const auto v=decode(n.value);const auto w=std::find_if(whoWords.begin(),whoWords.end(),[&](const char* p){return v==p;});if(w==whoWords.end())throw std::runtime_error("a DECISION is for who= everybody, players, guards or creatures");d.who=whoBits[size_t(w-whoWords.begin())];}}
   if(map->decisions.size()>=128)throw std::runtime_error("a map holds 128 decision points");map->decisions.push_back(std::move(d));
  }else if(tag=="CHOICE"){
   // CHOICE|map|id|do|x|y|z|yaw and chance= seconds= only= when= sets=: one thing to do from the DECISION with that id.
   if(f.size()<6||f.size()>8)throw std::runtime_error("malformed CHOICE record: CHOICE|map|id|do|x|y|z|yaw and then named fields");auto map=mapAt(maps,f);Choice c;
   c.id=decode(f[2]);if(c.id.empty()||c.id.size()>32)throw std::runtime_error("a CHOICE names the DECISION it is for");const auto word=decode(f[3]);const auto at=std::find_if(choiceWords.begin(),choiceWords.end(),[&](const char* p){return word==p;});
   if(at==choiceWords.end())throw std::runtime_error("a CHOICE is to walk, run, wait, hide, look or leave, not "+word);c.what=Choice::Do(at-choiceWords.begin());
   c.position={number(f,4,"choice x"),number(f,5,"choice y")};if(given(6))c.z=number(f,6,"choice z");if(given(7))c.yaw=number(f,7,"choice turn");
   if(c.position.x<0||c.position.y<0||c.position.x>World::Width||c.position.y>World::Height)throw std::runtime_error("a CHOICE stands inside its map");
   c.seconds=c.what==Choice::Do::Wait?5.f:c.what==Choice::Do::Hide?10.f:c.what==Choice::Do::Look?3.f:0.f;
   for(const auto& n:namedFields){const auto& k=n.key;if(k=="chance")c.chance=float(multiplayerValue(n,0,10,false));else if(k=="seconds")c.seconds=float(multiplayerValue(n,0,3600,false));else if(k=="when")c.when=stateField(decode(n.value));else if(k=="sets")c.sets=stateField(decode(n.value));
    else if(k=="only"){const auto v=decode(n.value);const auto w=std::find_if(onlyWords.begin(),onlyWords.end(),[&](const char* p){return v==p;});if(w==onlyWords.end())throw std::runtime_error("a CHOICE is only= always, hurt, fit, hunting or calm");c.only=Choice::Only(w-onlyWords.begin());}}
   if(map->choices.size()>=512)throw std::runtime_error("a map holds 512 choices");map->choices.push_back(std::move(c));
  }else if(tag=="CHASE"){
   // CHASE|map|name|creature|state and slow= fast= near= far= hurts= done= ends=: while the state is set, that creature comes along the line.
   if(f.size()!=5)throw std::runtime_error("malformed CHASE record: CHASE|map|name|creature|state and then named fields");auto map=mapAt(maps,f);Chase c;
   c.name=decode(f[2]);c.creature=decode(f[3]);if(c.name.empty()||c.name.size()>32)throw std::runtime_error("a CHASE's name is 1 to 32 characters");if(c.creature.empty())throw std::runtime_error("a CHASE names the creature that does the chasing (CREATURE name=)");
   c.state=stateField(f[4]);if(!c.state)throw std::runtime_error("a CHASE needs the state that starts it");
   for(const auto& n:namedFields){const auto& k=n.key;if(k=="slow")c.slow=float(multiplayerValue(n,.2,8,false));else if(k=="fast")c.fast=float(multiplayerValue(n,.2,12,false));else if(k=="near")c.close=float(multiplayerValue(n,.5,20,false));else if(k=="far")c.wide=float(multiplayerValue(n,1,60,false));
    else if(k=="hurts")c.hurts=float(multiplayerValue(n,0,500,false));else if(k=="done")c.done=stateField(decode(n.value));
    else if(k=="ends"){const auto v=decode(n.value);if(v!="stops"&&v!="breaks")throw std::runtime_error("a CHASE ends= stops or breaks");c.breaks=v=="breaks";}}
   if(c.fast<c.slow||c.wide<=c.close)throw std::runtime_error("a CHASE's fast= is at least its slow=, and its far= is past its near=");
   for(const auto& o:map->chases)if(o.name==c.name)throw std::runtime_error("two CHASEs called "+c.name+" on one map");
   if(map->chases.size()>=16)throw std::runtime_error("a map holds 16 chases");map->chases.push_back(std::move(c));
  }else if(tag=="CHASE_POINT"){
   // CHASE_POINT|map|name|x|y|z: the next bend in that CHASE's line. They are walked in the order they are written.
   if(f.size()!=6)throw std::runtime_error("malformed CHASE_POINT record: CHASE_POINT|map|name|x|y|z");auto map=mapAt(maps,f);const auto name=decode(f[2]);
   const auto c=std::find_if(map->chases.begin(),map->chases.end(),[&](const Chase& o){return o.name==name;});if(c==map->chases.end())return;   // its CHASE was deleted: bends in nothing, and no reason to refuse the whole map
   const Point3 p{number(f,3,"chase x"),number(f,4,"chase y"),number(f,5,"chase z")};if(p.x<0||p.y<0||p.x>World::Width||p.y>World::Height)throw std::runtime_error("a CHASE_POINT stands inside its map");
   if(c->path.size()>=64)throw std::runtime_error("a chase has 64 bends");c->path.push_back(p);
  }else if(tag=="NAV_HINT"){
   if(f.size()!=6)throw std::runtime_error("malformed NAV_HINT record");auto map=mapAt(maps,f);int hint=integer(f,5,"nav hint kind");
   if(hint<0||hint>1)throw std::runtime_error("invalid nav hint kind; use Path (0) or Cover (1)");
   map->navHints.push_back({{number(f,2,"nav hint x"),number(f,3,"nav hint y")},number(f,4,"nav hint z"),hint});
  }else throw std::runtime_error("unknown custom campaign record: "+tag);
  noteRecord(tag,f,namedFields);
 };
 // repeat= step=: the record, and then the same again so many times over. The copies wait for the end of the file: something
 // further down may count records from the top, and nobody's numbers may move because somebody upstairs wanted a row of bollards.
 struct Again {int line;std::vector<std::string> f;NamedFields named;std::array<int,3> many;std::array<float,3> step;};std::vector<Again> again;
 auto readRecord=[&](std::vector<std::string> f,NamedFields named){
  const auto* repeat=findNamedField(named,"repeat");if(!repeat){if(findNamedField(named,"step"))throw std::runtime_error("step= needs repeat=, how many");parseRecord(std::move(f),named);return;}
  if(!prefabTransform(f[0]))throw std::runtime_error("a "+f[0]+" cannot be repeated");
  Again a{lineNumber,f,named,{1,1,1},{1,1,0}};
  {std::stringstream in(repeat->value);int n=0;for(std::string p;std::getline(in,p,'x');++n){int v=0;const auto r=std::from_chars(p.data(),p.data()+p.size(),v);if(n>2||r.ec!=std::errc{}||r.ptr!=p.data()+p.size()||v<1)throw std::runtime_error("repeat="+repeat->value+": how many east, south and up, as 5 or 5x3 or 5x3x2");a.many[size_t(n)]=v;}}
  if(a.many[0]*a.many[1]*a.many[2]>1024)throw std::runtime_error("repeat="+repeat->value+" is more than 1024 copies");
  if(const auto* step=findNamedField(named,"step")){std::stringstream in(step->value);int n=0;for(std::string p;std::getline(in,p,',');++n){float v=0;const auto r=std::from_chars(p.data(),p.data()+p.size(),v);if(n>2||r.ec!=std::errc{}||r.ptr!=p.data()+p.size()||!std::isfinite(v))throw std::runtime_error("step="+step->value+": how far apart, in metres, east,south,up");a.step[size_t(n)]=v;}
   if(n==1){a.step[1]=a.step[0];a.step[2]=0;}}
  if(a.many[2]>1&&a.step[2]==0)throw std::runtime_error("copies going up need step= to say how far (1,1,3)");
  std::erase_if(a.named,[](const NamedField& n){return n.key=="repeat"||n.key=="step";});
  parseRecord(std::move(f),a.named);again.push_back(std::move(a));};
 while(std::getline(stream,line)){
  if(!line.empty()&&line.back()=='\r')line.pop_back();
  // The Builder's film cameras are its own business, until one is to be shown to the player.
  if(line.rfind("# EDITOR_FILM|",0)==0&&line.find("|when=")!=std::string::npos)line.replace(0,13,"SHOT");
  if(line.empty()||line[0]=='#'){++lineNumber;continue;}
  auto f=fields(line);if(f.empty()){++lineNumber;continue;}const std::string tag=f[0];
  ++lineNumber;try{
  if(tag=="FORMAT"){
   // FORMAT|version: the first record. 2 turns on named fields, names and prefabs.
   if(sawRecord)throw std::runtime_error("FORMAT must be the first record");if(f.size()!=2)throw std::runtime_error("malformed FORMAT record");
   format=integer(f,1,"format version");if(format<1)throw std::runtime_error("invalid format version");
   if(format>MapFormatVersion)throw std::runtime_error("this map is format "+std::to_string(format)+"; this build reads formats up to "+std::to_string(MapFormatVersion)+" (update the game)");
   campaign->format=format;sawRecord=true;continue;}
  sawRecord=true;
  if(!openPrefab.empty()){
   // Inside PREFAB|name ... PREFAB_END: the lines are kept as written, read at each PREFAB_PLACE.
   if(tag=="PREFAB_END"){if(f.size()!=1)throw std::runtime_error("malformed PREFAB_END record");if(prefabs[openPrefab].empty())throw std::runtime_error("PREFAB "+openPrefab+" holds no records");openPrefab.clear();}
   else if(tag=="PREFAB"||tag=="PREFAB_PLACE")throw std::runtime_error("a PREFAB cannot hold another PREFAB or a PREFAB_PLACE (close it with PREFAB_END)");
   else{if(!prefabTransform(tag))throw std::runtime_error("a PREFAB cannot hold "+tag+(prefabReferences(tag)?" (it refers to other records by number)":" (it has no place to move)"));prefabs[openPrefab].push_back({lineNumber,line});}
   continue;}
  if(tag=="PREFAB"){
   // PREFAB|name: the records up to PREFAB_END are a group placed by PREFAB_PLACE, in metres from its origin.
   if(format<2)throw std::runtime_error("PREFAB needs FORMAT|2 as the file's first record");
   if(f.size()!=2||!validEntityName(decode(f[1])))throw std::runtime_error("malformed PREFAB record (PREFAB|name; a name is letters, digits, _ or -)");
   openPrefab=decode(f[1]);if(prefabs.count(openPrefab))throw std::runtime_error("PREFAB "+openPrefab+" is defined twice");prefabs[openPrefab];continue;}
  if(tag=="PREFAB_END")throw std::runtime_error("PREFAB_END without a PREFAB");
  NamedFields namedFields;if(format>=2)namedFields=peelNamedFields(f);
  if(tag=="PREFAB_PLACE"){
   // PREFAB_PLACE|map|prefab|x|y|z|yaw[|prefix]: the prefab's records, turned by yaw (radians) about
   // its origin, set down at x,y (map metres) and raised by z; prefix goes before each name= in it.
   if(f.size()<7||f.size()>8)throw std::runtime_error("malformed PREFAB_PLACE record");
   const auto name=decode(f[2]);auto found=prefabs.find(name);if(found==prefabs.end())throw std::runtime_error("PREFAB_PLACE names PREFAB "+name+", which is not defined above it");
   const int mapIndex=integer(f,1,"map index");mapAt(maps,f);
   const PrefabPlacement at{number(f,3,"place x"),number(f,4,"place y"),number(f,5,"place z"),number(f,6,"place yaw")};
   const std::string prefix=f.size()>7?decode(f[7]):std::string();if(!prefix.empty()&&!validEntityName(prefix+"a"))throw std::runtime_error("invalid PREFAB_PLACE prefix (letters, digits, _ or -)");
   for(const auto& source:found->second){
    try{auto g=fields(source.text);auto gNamed=peelNamedFields(g);if(g.size()<2)throw std::runtime_error("malformed record");
     g[1]=std::to_string(mapIndex);placePrefabRecord(g,at);turnNamed(g[0],gNamed,at.yaw);
     for(auto& n:gNamed)if(n.key=="name"||(n.key=="mover"&&!prefix.empty()))n.value=prefix+n.value;
     readRecord(std::move(g),gNamed);}
    catch(const std::exception& error){throw std::runtime_error("PREFAB "+name+" (its line "+std::to_string(source.line)+"): "+error.what());}}
   noteRecord(tag,f,namedFields);continue;}
  readRecord(std::move(f),namedFields);
  }catch(const std::exception& error){
   std::string why=error.what();
   // A version 1 file reads key=value fields as positional: say what is missing.
   if(format<2){auto g=fields(line);NamedField n;if(g.size()>2&&splitNamedField(g.back(),n))why+=" (named key=value fields need FORMAT|2 as the file's first record)";}
   throw std::runtime_error("line "+std::to_string(lineNumber)+" ("+tag+"): "+why);}
 }
 for(const auto& a:again)for(int k=0;k<a.many[2];++k)for(int j=0;j<a.many[1];++j)for(int i=0;i<a.many[0];++i)if(i||j||k)try{
  auto g=a.f;auto named=a.named;PrefabPlacement at;at.x=float(i)*a.step[0];at.y=float(j)*a.step[1];at.z=float(k)*a.step[2];at.yaw=0;placePrefabRecord(g,at);
  for(auto& n:named)if(n.key=="name")n.value+="_"+std::to_string(1+i+a.many[0]*(j+a.many[1]*k));
  parseRecord(std::move(g),named);}catch(const std::exception& error){throw std::runtime_error("line "+std::to_string(a.line)+" ("+a.f[0]+" repeat=): "+error.what());}
 if(!openPrefab.empty())throw std::runtime_error("PREFAB "+openPrefab+" has no PREFAB_END");
 for(size_t n=0;n<maps.size();++n)if(maps[n])for(const auto& part:maps[n]->angledParts)if(!part.mover.empty()&&std::none_of(maps[n]->movers.begin(),maps[n]->movers.end(),[&](const Mover& m){return m.name==part.mover;}))
  throw std::runtime_error("map "+std::to_string(n)+": mover="+part.mover+" is on something, and there is no MOVER of that name");
 // Campaign-wide named fields ride on map 0; scripts' @entity.key resolve to property states.
  // The names every map spells, once each, on each map (an exported map keeps them).
 {std::sort(spellings.begin(),spellings.end());spellings.erase(std::unique(spellings.begin(),spellings.end()),spellings.end());
  for(auto& map:maps)if(map)for(const auto& s:spellings)if(std::none_of(map->stateSpellings.begin(),map->stateSpellings.end(),[&](const auto& p){return p.first==s.first;}))map->stateSpellings.push_back(s);}
 if(!maps.empty()&&maps[0])for(auto& [key,value]:campaignFields)maps[0]->recordFields[key]=std::move(value);
 for(auto& n:namedEntities){
  auto& t=*n.traits;
  for(const auto& [key,value]:t.properties)n.map->propertySeeds.push_back({entityPropertyState(n.mapIndex,n.map->name,n.key,key),entityPropertyValue(value),n.key,key});
  if(t.frozen>=0&&t.tag=="CLUTTER"&&!t.name.empty()){t.frozenState=entityPropertyState(n.mapIndex,n.map->name,t.name,"frozen");n.map->propertySeeds.push_back({t.frozenState,t.frozen,t.name,"frozen"});}
 }
 for(const auto& ref:propertyRefs){
  try{
   std::string_view v=ref.text;v.remove_prefix(1);int target=ref.mapIndex;
   if(const auto colon=v.find(':');colon!=std::string_view::npos){int n=0;auto r=std::from_chars(v.data(),v.data()+colon,n);if(r.ec!=std::errc{}||r.ptr!=v.data()+colon)throw std::runtime_error("use @entity.key or @map:entity.key");target=n;v.remove_prefix(colon+1);}
   const auto dot=v.find('.');const auto entity=v.substr(0,dot),key=v.substr(dot+1);
   if(!validEntityName(entity)||!validPropertyKey(key))throw std::runtime_error("use @entity.key or @map:entity.key (a key is letters, digits and _)");
   if(target<0||target>=int(maps.size())||!maps[size_t(target)])throw std::runtime_error("no map "+std::to_string(target));
   const auto& owner=*maps[size_t(target)];if(!owner.entity(entity))throw std::runtime_error("no record named "+std::string(entity)+" on map "+std::to_string(target));
   const StateId id=entityPropertyState(target,owner.name,entity,key);
   auto& event=ref.map->scriptEvents[ref.event];if(ref.action)event.actions[ref.slot].id=id;else event.conditions[ref.slot].id=id;
   ref.map->stateSpellings.emplace_back(id,ref.text);
   auto& seeds=maps[size_t(target)]->propertySeeds;if(std::none_of(seeds.begin(),seeds.end(),[&](const auto& p){return p.id==id;}))seeds.push_back({id,0,std::string(entity),std::string(key),false});}
  catch(const std::exception& error){throw std::runtime_error("line "+std::to_string(ref.line)+" ("+ref.text+"): "+error.what());}}
 for(auto& own:materialArt){auto& m=own.map->madeMaterials[own.index];const auto found=art.find(m.art);if(found==art.end())throw std::runtime_error("line "+std::to_string(own.line)+" (MATERIAL): there is no SIGN_ART "+m.art);
  m.picture=found->second;m.pictureKey=1469598103934665603ull;for(auto p:m.picture->pixels)m.pictureKey=(m.pictureKey^p)*1099511628211ull;}
 for(auto& [map,index]:artUsers){auto& sign=map->signs[index];auto found=art.find(sign.art);
  if(found==art.end())throw std::runtime_error("SIGN record names SIGN_ART "+sign.art+", which is not in the file");sign.picture=found->second;}
 for(auto& seat:seats)if(const auto error=seatTestLead(*seat.map,seat.map->leads[seat.lead],seat.panel,seat.socket,seat.terminal);!error.empty())throw std::runtime_error("LEAD record: "+error);
 for(const auto& map:maps)for(size_t i=0;i<map->leads.size();++i){const auto&l=map->leads[i];if(l.chain&&l.creature>=0&&l.creature>=int(map->creatureSpawns.size()))throw std::runtime_error("CHAIN record "+std::to_string(i)+" creature out of range");}
 for(auto& map:maps)linkChoices(map->decisions,map->choices);
 // A CHASE with nowhere to go is somebody half way through drawing one. It loads, nothing comes, and the Builder says so.
 for(const auto& target:guardTargets)if(maps[size_t(target.first)]->actorTracks[size_t(target.second)].ai.mode!=ActorAiMode::Guard)throw std::runtime_error("guard configuration, weapon or patrol requires Guard actor AI mode");
 if(!sawCampaign||campaign->name.empty())throw std::runtime_error("missing CAMPAIGN record");
 if(maps.empty()||maps.size()>WorldChunkCapacity)throw std::runtime_error("custom campaign has no maps or exceeds engine capacity");
 // Footings (Footing.h) measure the land before any of them cuts it, then put their pads in.
 if(terrain){std::vector<TerrainFlat> pads;
  for(auto& map:maps)if(map&&!map->footings.empty()){
   const bool land=map->definition.land&&map->definition.environment==Environment::Outdoor&&terrainSkybox(map->skybox);const auto origin=map->definition.origin;
   for(auto& footing:map->footings){footing.land=land;
    footing.parts=planFooting(footing.spec,land,[&](float x,float y){return authoredTerrainSurface(*terrain,origin.x,origin.y,x,y);});
    if(land){auto made=footingPads(footing.spec,footing.parts,origin.x,origin.y);pads.insert(pads.end(),made.begin(),made.end());}}}
  if(terrain->flats.size()+pads.size()>4096)throw std::runtime_error("too many footings on the land");
  terrain->flats.insert(terrain->flats.end(),pads.begin(),pads.end());}
 // The underground, carved once into the finished land (CaveField.h): every chunk samples the same field.
 if(terrain&&!terrain->caves.empty())buildTerrainCaves(*terrain);
 for(auto& map:maps)if(map)for(auto& footing:map->footings)if(footing.parts.empty())footing.parts=planFooting(footing.spec,false,[](float,float){return 0.f;});
 for(size_t i=0;i<maps.size();++i){
  if(!maps[i]||!declared[i])throw std::runtime_error("custom campaign maps require contiguous MAP records");
  if(maps[i]->layers.empty())throw std::runtime_error("custom campaign map has no layers");
  for(const auto&event:maps[i]->scriptEvents){
   if(event.actions.empty())throw std::runtime_error("script event requires at least one action");
   for(const auto&action:event.actions)if(action.type==ScriptAction::Type::SetObjective){bool named=false;for(const auto&other:maps)if(other)for(const auto&label:other->objectiveTexts)named|=label.id==action.id;if(!named)throw std::runtime_error("script objective has no OBJECTIVE_TEXT");}
  }
  for(auto& layer:maps[i]->layers){
   if(layer.name.empty())layer.name="Custom floor";
   for(auto& row:layer.rows)if(row.size()!=24)throw std::runtime_error("custom map rows must be exactly 24 characters");
  }
  auto spawn=maps[i]->definition.playerStart;if(spawn.x<0||spawn.x>=World::Width||spawn.y<0||spawn.y>=World::Height)throw std::runtime_error("custom map spawn is outside its chunk");
  for(size_t j=0;j<i;++j){auto a=maps[i]->definition.origin,b=maps[j]->definition.origin;
   if(a.x<b.x+World::Width&&a.x+World::Width>b.x&&a.y<b.y+World::Height&&a.y+World::Height>b.y)throw std::runtime_error("custom map chunk footprints overlap");
  }
  maps[i]->terrain=terrain;armScriptedCleanup(*maps[i]);
  if(!horizons->empty()){auto& map=*maps[i];map.horizons=horizons;
   std::string wanted;for(const auto& [index,name]:horizonWanted)if(index==int(i))wanted=name;
   const bool land=terrain&&map.definition.land&&map.definition.environment==Environment::Outdoor&&terrainSkybox(map.skybox);
   for(size_t k=0;k<horizons->size();++k)if((*horizons)[k].set==wanted&&(!wanted.empty()||land))map.horizon=int(k);
   if(map.horizon<0&&!wanted.empty()&&wanted!="none")throw std::runtime_error("map "+map.name+" asks for horizon="+wanted+", but no HORIZON record has set="+wanted);
  }else for(const auto& [index,name]:horizonWanted)if(index==int(i)&&name!="none")throw std::runtime_error("map "+maps[i]->name+" asks for horizon="+name+", but there is no HORIZON record");
  // Reject malformed geometry during discovery, while the caller can report
  // a per-file error, rather than crashing when a player selects the pack.
  World validated(int(i),maps[i]);
 }
 if(campaign->startMap<0||campaign->startMap>=int(maps.size()))throw std::runtime_error("custom campaign start map is invalid");
 {const auto& mp=campaign->multiplayer;const int count=int(maps.size());
  if(mp.deathmatchMap>=count)throw std::runtime_error("MULTIPLAYER dmmap="+std::to_string(mp.deathmatchMap)+": the campaign has "+std::to_string(count)+" maps (0 to "+std::to_string(count-1)+"; -1 the start map)");
  for(size_t i=0;i<mp.spawns.size();++i)if(mp.spawns[i].map>=count)throw std::runtime_error("SPAWN "+std::to_string(i)+" map="+std::to_string(mp.spawns[i].map)+": the campaign has "+std::to_string(count)+" maps");}
 campaign->maps.reserve(maps.size());for(auto& map:maps)campaign->maps.push_back(std::move(map));
 return campaign;
}
static std::wstring lowerExtension(const std::filesystem::path& path){
 auto ext=path.extension().wstring();std::transform(ext.begin(),ext.end(),ext.begin(),[](wchar_t c){return wchar_t(std::towlower(c));});return ext;
}
static bool isRawMetalCampaignName(const std::string& file){return lowerExtension(std::filesystem::path(file))==L".rmc";}
bool isCustomCampaignFile(const std::filesystem::path& path){
 auto ext=lowerExtension(path);return ext==L".rmc"||ext==L".txt";
}
std::shared_ptr<const CustomCampaign> loadCustomCampaignFile(const std::filesystem::path& path){
 return loadCustomCampaignText(readText(path),path.filename().string());
}
std::shared_ptr<const CustomCampaign> loadEmbeddedExclusionZoneCampaign(){
 // Packed resource 346 is the Ashfall Exclusion Zone wasteland custom campaign TXT.
 auto bytes=loadResource(346);return loadCustomCampaignText(std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size()),"RawMetal-Ashfall-Exclusion-Zone.txt");
}
std::shared_ptr<const CustomCampaign> loadEmbeddedAshfallCampaign(){
 auto bytes=loadResource(7228);return loadCustomCampaignText(std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size()),AshfallMapFile);
}
std::shared_ptr<const CustomCampaign> loadEmbeddedDeathmatchCampaign(){
 // Packed resource 3398 is Industry Deathmatch, the game's own deathmatch map.
 auto bytes=loadResource(3398);return loadCustomCampaignText(std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size()),DeathmatchMapFile);
}
std::string embeddedText(int id){try{const auto bytes=loadResource(id);return std::string(reinterpret_cast<const char*>(bytes.data()),bytes.size());}catch(...){return {};}}
std::shared_ptr<const CustomCampaign> builtInCampaignForKey(std::uint64_t key){
 auto ashfall=loadEmbeddedAshfallCampaign();if(ashfall->key==key)return ashfall;
 auto exclusion=loadEmbeddedExclusionZoneCampaign();if(exclusion->key==key)return exclusion;
 auto arena=loadEmbeddedDeathmatchCampaign();if(arena->key==key)return arena;
 return nullptr;
}
static bool isOfficialCampaignExport(const std::filesystem::path& path){
 std::ifstream in(path,std::ios::binary);if(!in)return false;
 std::string head(4096,'\0');in.read(head.data(),std::streamsize(head.size()));
 head.resize(size_t(std::max<std::streamsize>(0,in.gcount())));
 return head.find("CAMPAIGN_BASE|chunk=")!=std::string::npos;
}
std::vector<std::shared_ptr<const CustomCampaign>> loadCustomCampaignDirectory(const std::filesystem::path& directory,std::vector<std::string>* errors){
 std::vector<std::shared_ptr<const CustomCampaign>> result;std::error_code ec;
 if(std::filesystem::exists(directory,ec))for(auto& entry:std::filesystem::directory_iterator(directory,ec)){
  if(ec)break;if(!entry.is_regular_file()||!isCustomCampaignFile(entry.path()))continue;
  // An exported official level stays in Open from campaign. It is not a project.
  if(isOfficialCampaignExport(entry.path()))continue;
  try{result.push_back(loadCustomCampaignFile(entry.path()));}
  catch(const std::exception& error){if(errors)errors->push_back(entry.path().filename().string()+": "+error.what());}
 }
 // "Name.txt" left beside its renamed "Name.rmc" is the same pack; the renamed file wins.
 auto isPack=[](const auto& c){return isRawMetalCampaignName(c->sourceFile);};
 std::stable_sort(result.begin(),result.end(),[&](auto&a,auto&b){return isPack(a)&&!isPack(b);});
 std::vector<std::uint64_t> seen;
 std::erase_if(result,[&](const auto& c){if(std::find(seen.begin(),seen.end(),c->key)!=seen.end())return true;seen.push_back(c->key);return false;});
 // One-file friend builds have no sidecar custom-maps folder. Keep Ashfall available from the
 // embedded payload unless a disk copy already wins. The old Exclusion Zone is not listed: a
 // leftover copy of it in someone's folder still loads, because it is just a file.
 if(std::none_of(result.begin(),result.end(),[](const auto&c){return c->sourceFile==AshfallMapFile;})){
  try{result.push_back(loadEmbeddedAshfallCampaign());}
  catch(const std::exception& error){if(errors)errors->push_back(std::string("embedded Ashfall: ")+error.what());}
 }
 // The deathmatch map is listed for a lone exe too; a copy in the folder wins.
 if(std::none_of(result.begin(),result.end(),[](const auto&c){return c->sourceFile==DeathmatchMapFile;})){
  try{result.push_back(loadEmbeddedDeathmatchCampaign());}
  catch(const std::exception& error){if(errors)errors->push_back(std::string("embedded Industry Deathmatch: ")+error.what());}
 }
 std::sort(result.begin(),result.end(),[](auto&a,auto&b){return a->name<b->name;});return result;
}
}
