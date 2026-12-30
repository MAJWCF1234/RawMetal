#pragma once
// Map format 2 (docs/Systems/map-format.md): named fields on any record, entity
// names, per-entity overrides and the custom properties scripts read and write.
//
// A record's positional fields come first, as they always did. After them any
// number of `key=value` fields may follow (a file that starts with FORMAT|2):
//   FIXTURE|0|27|12.5|6|0.75|0.42|0.4|0.38|3.1416|1|name=desk_monitor|tint=1,0.4,0.4
// The parser keeps every named field, known or not, in the order written, so a
// newer key survives an older build's export and the Campaign Builder's save.
// The keys the engine knows are parsed here into EntityTraits; the systems that
// own a thing (Clutter, World, the renderer, creatures, actors) read them.
//
// The words for sides, orders, weapons and roles are the console summon's
// (game/Summon.cpp uses these same parsers), so an authored body can be given
// anything a summoned one can.
#include "../core/Math.h"
#include "ScriptDefinition.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace retro {
struct NamedField {std::string key,value;bool operator==(const NamedField&)const=default;};
using NamedFields=std::vector<NamedField>;

// The map format version a file declares (FORMAT|n, the first record); a file
// without one is version 1, which has no named fields.
inline constexpr int MapFormatVersion=2;

// A key: a lower-case letter, then letters, digits, _ . or - (at most 48). Rows of
// tiles, titles and labels never start that way, so they are never read as keys.
bool namedFieldKey(std::string_view key);
// "key=value" with a valid key; the value is the text after the first '='.
bool splitNamedField(std::string_view field,NamedField& out);
// Takes the trailing named fields off `f` (the positional fields stay) and
// returns them in file order. A named field before a positional one is not
// named: the run is read from the end.
NamedFields peelNamedFields(std::vector<std::string>& f);
const NamedField* findNamedField(const NamedFields& fields,std::string_view key);
// An entity name: a letter or '_', then letters, digits, '_' or '-' (at most 48).
bool validEntityName(std::string_view name);
// A custom property key after "p.": letters, digits and '_' (at most 32).
bool validPropertyKey(std::string_view key);

// ---- The summon vocabulary (console summon and map overrides) ----
bool parseFactionWord(std::string_view word,bool creature,AiFaction& out);
const char* factionWord(AiFaction faction);
// A creature's standing order (Game::SummonOrder): idle patrol wander guard hunt follow.
bool parseOrderWord(std::string_view word,int& out);
const char* orderWord(int order);
// 0 none, 1 rifle (the shotgun class), 2 handgun.
bool parseWeaponWord(std::string_view word,int& out);
bool parseRoleWord(std::string_view word,GuardSquadRole& out);
// An authored man's AI: scripted civilian escort guard, or a summon order
// (idle -> civilian, follow -> escort, patrol/guard/hunt/wander -> guard).
bool parseActorAiWord(std::string_view word,ActorAiMode& out);

// What a Transformed used to be (CREATURE body=): its look, and how you meet it (game/ai/enemy/TransformedBodies.cpp).
enum TransformedBody {TransformedDistilled,TransformedHollowed,TransformedReceiver,TransformedBodies};
// One piece a body can be missing (CREATURE parts=name:state[:RRGGBB],...): it is off until the state is set, by
// carrying the loose prop that names it (CLUTTER part=name) to the body and letting go. The last one listed only
// seats once the others are on. A piece the mesh has (material miner_piece_<name>) is not drawn while it is off,
// and takes the colour once on.
struct CreaturePart {std::string name;StateId state=0;Point3 tint{1,1,1};bool tinted=false;};
// The typed overrides of one record. -1 (or NaN, for floats) is "not given".
struct EntityTraits {
 std::string tag,name;int map=-1;
 // Physics (props: CLUTTER, and the chairs FIXTURE turns loose).
 float mass=-1,health=-1,density=-1,friction=-1,restitution=-1,volume=-1;
 signed char breakable=-1,floats=-1,frozen=-1,soft=-1,anchored=-1,solid=-1;
 // Heat (game/Heat.h): whether it burns and whether it carries current whatever it is made of, and burning when the map opens.
 signed char burns=-1,conducts=-1,alight=-1;
 int material=-1; // PropMaterial
 // Look: a colour the texture is multiplied by, a size factor, another model's
 // sheet, and a glow (0-4) in the texture's own colour (times the tint).
 Point3 tint{1,1,1};bool tinted=false;float scale=1;int texture=-1;float emissive=0;
 int impact=-1; // Sound: what it sounds like when it strikes something
 // Bodies (CREATURE, ACTOR): the summon traits.
 int faction=-1,order=-1,aiMode=-1,weapon=-1,role=-1;float hp=0;std::string display;
 std::vector<CreaturePart> parts;std::string part; // CREATURE parts=; CLUTTER part=
 int model=-1; // CREATURE body= on a Transformed: whose body it wears (TransformedBody); -1 the work suit
 // CREATURE eyeshine=RRGGBB or off: what its eyes throw back at a torch (renderer/EyeShine.h). -1 its kind's own, -2 nothing.
 int eyeshine=-1;
 // CREATURE throws=no, yes or often: does it pick things up and throw them (PropUse.cpp). -1 as its kind does.
 int throws=-1;
 // bends=yes or no: whether a blow leaves a dent (Dents.cpp; sheet metal does). battered=0, 1, 2: as new, knocked about, a wreck.
 int bends=-1,battered=0;
 // attached=no, loose, yes or firm: it stays where it was put, wall or floor or nothing at all, until a hand takes it or a blow
 // worth the name knocks it off (Attached.cpp). Then it is a prop like any other. -1: an extinguisher is, the rest are not.
 signed char attached=-1;
 // armor=yes or no on an ACTOR: whether he counts as armoured (ScriptDefinition.h, actorArmored). -1: look at what he is wearing.
 signed char armor=-1;
 // rooted=1 on a FIXTURE: it came up through the floor, and the floor has to look like it (CustomCampaign.cpp).
 bool rooted=false;
 // hollow=1 on a FIXTURE: a duct, a tank, a locker. Its inner faces take the light that is in there, not the light outside coming
 // straight through the sheet metal, which is what they did for years because nobody had ever been in one.
 bool hollow=false;
 // CREATURE talk=node: the player can talk to it (the map's DIALOGUE). orders=state: that state's value commands it,
 // 1 follow, 2 stay where it is, 3 fight what comes near.
 StateId talk=0,orders=0;
 // CREATURE wrecked=state: while that state is set the body is wrecked, its fitted parts come off and lie where it stood
 // (it must be built again), and the state is cleared.
 StateId wrecked=0;
 // CREATURE keeps=part: that piece does not fall when it is wrecked, you have it on you, and it seats itself once the rest
 // are back on and you stand at the body, or at any other body that takes one.
 std::string keeps;
 // CREATURE scrapped=state: from then on there is no body to go back to. What was still on it lies on the floor and what
 // it keeps is yours. Build him another one.
 StateId scrapped=0;
 // Custom properties (p.<key>=value), without the "p.".
 std::vector<std::pair<std::string,std::string>> properties;
 // A named prop's `frozen` property: scripts write it (SCRIPT_ACTION STATE @name.frozen 0) to let it go.
 StateId frozenState=0;
 // Operations (Operations.cpp). group: what a CLUTTER prop counts as (ore, cells). worth: what it pays at a drop-off.
 // charge: seconds of power in it, which makes it a cell.
 StateId group=0;int worth=0;float charge=0;
 // dig: it is in the rock, and this is how much hitting gets it out (a fist does 1). No hand will. digs: a pick, and what a swing of it does (ShiftWork.cpp).
 int dig=0,digs=0;
 bool looks()const{return tinted||emissive>0||texture>=0;}
 bool physical()const{return mass>0||health>=0||density>0||friction>=0||restitution>=0||volume>=0||breakable>=0||floats>=0||frozen>=0||soft>=0||anchored>=0||material>=0||impact>=0||burns>=0||conducts>=0||alight>=0;}
 bool body()const{return faction>=0||order>=0||aiMode>=0||weapon>=0||role>=0||hp>0||!display.empty()||!parts.empty()||model>=0||eyeshine!=-1||throws>=0||armor>=0||bends>=0||battered>0||talk||orders||wrecked||!keeps.empty()||scrapped;}
 bool any()const{return looks()||physical()||body()||scale!=1||solid>=0||!properties.empty()||!name.empty()||!part.empty()||group||worth||charge>0||attached>=0||dig>0||digs>0;}
};
using EntityTraitsRef=std::shared_ptr<const EntityTraits>;
// The known keys of `fields` for a record of `tag`. Throws std::runtime_error
// naming the key for a bad value; unknown keys are left alone.
bool parseAttachedWord(std::string_view word,signed char& out);   // no 0, loose 1, yes 2, firm 3
EntityTraits parseEntityTraits(std::string_view tag,const NamedFields& fields);
// The keys parseEntityTraits reads (the guide's named-field table documents each;
// tools/campaign/make_custom_map_guide.py NAMED_FIELDS must list the same).
const std::vector<std::string_view>& knownNamedKeys();
// Where a record's named fields are kept (AuthoredMapData::recordFields): its tag,
// the record it hangs off (an actor's index for ACTOR_*, an event's for SCRIPT_*,
// a node's for DIALOGUE_REPLY, a layer's for ROW; empty for the rest) and its
// ordinal among records of that tag and parent in the map (a ROW: its row).
std::string recordFieldKey(std::string_view tag,std::string_view parent,int ordinal);

// The script state that holds property `key` of entity `entity` on map `map`
// (its file index and name). SCRIPT_REQUIRE and SCRIPT_ACTION STATE/ADD name it
// as @entity.key (@N:entity.key for another map).
StateId entityPropertyState(int map,std::string_view mapName,std::string_view entity,std::string_view key);
// The state that marks a property seeded with its authored value (once per game).
StateId entityPropertySeedState(StateId property);
// A property's value as a script reads it: the integer it spells, else 0 (1 for "true"/"yes").
int entityPropertyValue(std::string_view text);
}
