#pragma once
#include "../core/Math.h"
#include "../audio/Sound.h"
#include <array>
#include <cstddef>
#include <stdexcept>

namespace retro {
// A chunk index is local to a world. Never use it as a global content identity.
// What a shot struck, for the dust, chips, splinters or blood it throws (World::impactMaterial).
enum class ImpactMaterial:int {Concrete,Metal,Wood,Dirt,Rock,Tile,Plaster,Glass,Flesh,Fabric,Count};
enum class PropMaterial:int {Paper,Cardboard,Plastic,Wood,Metal,Glass,Ceramic,Electronic,Cloth,Organic,Count};
struct PropMaterialTraits {const char* name;float restitution,friction,breakSpeed;int shards;bool floats;Sound impact;float impactPitch,impactGain;Sound breakSound;float breakPitch,blockMass;
 // Heat, fire and current (game/Heat.h). soaks: J per kg per degree. skin: the share of it that warms before the rest
 // knows (a plank's face catches long before its middle is warm; a steel drum is one temperature). passes: W per m2 per
 // degree across a touch. ignites: degrees C, 0 never. burns: seconds a kilo of it lasts. flame: how big it burns, by its
 // size. current: carries it.
 float soaks,skin,passes,ignites,burns,flame;bool current;};
inline const PropMaterialTraits& propMaterialTraits(PropMaterial m){
 static constexpr PropMaterialTraits table[]={
 {"PAPER",.02f,10,0,0,true,Sound::JunkSoft,1.15f,.5f,Sound::JunkSoft,1,0,1400,.25f,10,233,14,1.f,false},
 {"CARDBOARD",.04f,8,0,0,true,Sound::JunkSoft,.9f,.65f,Sound::JunkSoft,1,0,1400,.25f,8,258,26,1.1f,false},
 {"PLASTIC",.15f,6,0,0,true,Sound::WoodImpact,1.25f,.7f,Sound::JunkSoft,1,4,1700,.2f,25,390,55,.9f,false},
 {"WOOD",.1f,7,0,6,true,Sound::WoodImpact,.8f,.8f,Sound::WoodBreak,1,4,1700,.10f,20,300,70,1.f,false},
 {"METAL",.2f,5,0,0,false,Sound::JunkMetal,1,1,Sound::JunkMetal,1,4,480,1,400,0,0,0,true},
 {"GLASS",.2f,6,4.5f,10,true,Sound::JunkGlass,1,1,Sound::BottleBreak,1,0,840,.5f,60,0,0,0,false},
 {"CERAMIC",.15f,6,5.5f,8,false,Sound::JunkGlass,.8f,1,Sound::BottleBreak,.8f,4,900,.4f,60,0,0,0,false},
 {"ELECTRONIC",.12f,5,0,0,false,Sound::JunkMetal,.85f,1,Sound::JunkMetal,1,4,900,.3f,80,430,40,.6f,true},
 {"CLOTH",0,12,0,0,true,Sound::JunkSoft,.7f,.4f,Sound::JunkSoft,1,0,1300,.2f,8,255,24,1.2f,false},
 {"ORGANIC",.05f,10,6,0,false,Sound::JunkSoft,.6f,.7f,Sound::PunchHit,.7f,0,3400,.15f,40,480,90,.4f,false}};
 return table[int(m)];
}
enum class WorldId { Campaign, Ashfall, Custom };
enum class Environment { Interior, Outdoor };
enum class FloorMaterial { Industrial, OfficeCarpet };
// 24-38: OFFICE pack furniture and computers (assets/office, OFFICE-SOURCE.md).
// 39-46: Mega Pack industrial set pieces (assets/facility/industrial).
inline constexpr int FacilityModelCount=677;
enum class CreatureKind { Huntsman, Wasp, Brute, Warden, Mutant, Snatcher, Chimera, Transformed, Machine, Miner, Pointer };
inline constexpr int CreatureKindCount=int(CreatureKind::Pointer)+1;
// One record per creature kind: what it is called, how much it takes, the
// standing height navigation and hits use (hull) against its visible top, its
// pace, bite, wind-up before a strike and the step it can climb; its call set
// (0 huntsman, 1 wasp, 2 the big bodies) and pitch; whether it works doors;
// and whether it is a skinned body posed from baked clips. Then how its clips
// run against game time: the idle loop's length, gait radians per metre walked
// (one move-clip cycle every 2*pi of gait), how fast a flinch decays, and how
// long the death clip takes before the corpse settles. Last, how it fights:
// melee reach, the rush speed of a stalker (0: it does not stalk; a stalker
// stares, flanks to the blind side, rushes, and hides when badly hurt), how
// long a strike lands for and the cooldown after it.
struct CreatureTraits {const char* name;float health,hull,top,speed,damage,windup,step;int voice;float voicePitch;bool opensDoors,baked;
 float idleSeconds,gaitPerMetre,painDecay,deathSeconds,reach,rushSpeed,strikeSeconds,cooldown;
 // A stalker that freezes while the player watches it (the reactor's thing);
 // one that does not ends its stare-down and charges when caught flanking.
 bool freezesWatched;
 // Its senses. How far it sees and the facing dot its view ends at; how long
 // (ms) it takes to make the player out at the full rate, which the guards'
 // formula slows with distance, a crouch, stillness, the edge of view and
 // shadow (aiRecognitionRate); how much shadow counts against it (1 a sight
 // hunter, 0 one that hunts by ear); and how far sounds carry to it (x radius).
 float sightRange,sightDot;int noticeMs;float lightWeight,hearingScale;
 // How it is heard before it is seen. A footfall each half gait cycle on the
 // floor it treads (Game::stepSoundAt) at this gain and pitch, a limp's every
 // other one at stepLimp of the gain (0: an even gait; 0 gain: no feet); and
 // while unaware, its idle sound about every idlePeriod seconds (0: none).
 float stepGain,stepPitch,stepLimp;Sound idleSound;float idleGain,idlePitch,idlePeriod;
 // A kind that bites: a strike that kills a person takes his head, and it
 // stays over the body this many seconds (0: neither), worrying it with the
 // span of its attack clip between these phases. Feeding is a window to slip
 // past; a hurt, or the player close in its view, ends it at once.
 float feedSeconds=0,worryFrom=0,worryTo=0;
 // Its body: where in its attack clip the blow lands, how wide it stands (navigation
 // and collision) and how close it lets a body come; a heavy thing's short lurch at
 // prey close by (m/s, 0 none); the share of a round's damage that gets through its
 // hide (a blast, a blow or the plant's current is not a round); and whether it
 // stands dead among the plant until something wakes it (Machine.cpp).
 float contact=.4f,radius=.2f,contactRadius=.38f,lurchSpeed=0,armour=1;bool dormant=false;
 // Blind to bodies: it goes by light that moves, seen this far off (0: eyes like everybody else). Pointer.cpp.
 float lightSight=0;};
inline const CreatureTraits& creatureTraits(CreatureKind kind){
 static constexpr CreatureTraits table[]={
  // Senses: the huntsman sees well enough in the dark; the wasp hunts by eye
  // (its wings are its idle sound); the scissor fiend is slow to make a shape
  // out; the reactor's thing and the chimera are quick and need little light;
  // the mutated human sees less far and hunts by ear.
   {"HUNTSMAN",       110,1.05f,1.05f,2.2f, 9,.32f,.62f,0,1.f,  false,false,2.5f,7.f, 5.f,1.15f,1.05f,0.f, .25f,1.f,false, 11,-.25f,500,.8f,1,    .2f, 1.45f,0,  Sound::SpiderCall,.12f,.62f,7, 0,0,0,.4f,.2f,.4f},
   {"XENOWASP",        85,1.6f, 1.55f,2.7f,9,.32f,.46f,1,1.f,  false,false,2.5f,7.f, 5.f,1.15f,1.05f,0.f, .25f,.8f,false, 11,-.25f,450,1,  1,    0,   1,    0,  Sound::Wings,     0,   1,   0},
   {"SCISSOR FIEND",  280,1.85f,1.85f,1.35f,18,.8f, .34f,2,1.f,  false,false,2.5f,7.f, 5.f,1.15f,1.25f,0.f, .25f,1.6f,false, 11,-.25f,700,1,  1,    .55f,.62f,0,  Sound::BruteCall, .16f,.6f, 8, 0,0,0,.4f,.3f,.55f},
  {"REACTOR STALKER",320,1.85f,1.85f,1.4f,30,.55f,.38f,2,.78f, true, true, 2.5f,7.f, 5.f,1.15f,1.1f, 3.8f,.45f,1.05f,true, 11,-.25f,600,.6f,1,    .42f,.7f, 0,  Sound::BruteCall, .12f,.5f, 10},
   {"MUTATED HUMAN",  180,1.85f,1.85f,2.7f,16,.55f,.34f,2,1.f,  true, true, 2.5f,7.f, 5.f,1.15f,1.05f,0.f, .25f,1.6f,false, 9, -.25f,800,.3f,1.25f,.36f,.88f,0,  Sound::BruteCall, .14f,.78f,6},
  // A transformed worker that ambushes rather than chases: it limps at 1.1 m/s
  // (its injured walk covers 1.9 m a cycle), crouches for .65 s before a 4.6 m/s
  // lunge, and needs 2.2 s before it can snatch again. Its dragged foot falls
  // at under half the weight of the good one.
  {"SNATCHER",       140,1.85f,1.85f,1.1f,14,.65f,.34f,2,1.32f,true, true, 3.f, 3.3f,1.8f,1.2f,1.35f,4.6f,.3f, 2.2f,false, 11,-.25f,600,1,  1,    .3f, .95f,.45f,Sound::BruteCall,.1f, 1.15f,8},
  // A resonance specimen on four legs, and a hunter: it stares a player down,
  // circles to the side they are not watching and comes at 5.8 m/s on all
  // fours; caught circling, it charges rather than freezing. A long reach and a
  // slam that lands hard; it takes a lot of killing. Sharp eyes, a heavy tread.
   {"CHIMERA",        560,1.9f, 2.f, 2.8f,28,.9f, .5f, 2,.62f, true, true, 2.5f,3.6f, 2.2f,1.8f,1.7f, 5.8f,.35f,2.f,false, 13,-.25f,400,.5f,1,    .5f, .66f,0,  Sound::BruteCall, .18f,.48f,9, 7.f,.6f,.78f,.58f,.45f,1.f},
  // A worker the zone's energy changed, still in its suit and still at its
  // habits: it clutches its head in its idle, then comes at a run as fast as a
  // walking player (its lunge run covers 3 m a cycle at 3.6 m/s). It leaps on and
  // pins its prey to bite (14 a bite) or, slower and readable, raises both
  // fists for an overhead blow (the wind-up below, 26 when it lands). Every
  // faction's squads are prey too. A hard hit staggers it; it dies on its back.
  {"TRANSFORMED",    150,1.85f,1.85f,3.6f,26,1.05f,.34f,2,1.12f,true, true, 3.7f,2.1f, 1.1f,2.5f,1.5f, 0.f,.7f, 1.6f,false, 11,-.25f,600,.8f,1,    .4f, .9f, 0,  Sound::BruteCall, .12f,.95f,7},
  // The plant's own equipment, a pressure vessel on a piston leg and a crutch, run
  // by the ore's current. It stands dead among the real plant until power, a used
  // terminal, a torch in its face or a loud noise wakes it (Machine.cpp); then it
  // hunts by ear and toward light at a heavy 1 m/s (one limp cycle a metre), with a
  // 2.3 m/s lurch at prey close by and a slow, wide swing of the lantern on its
  // chain that lands at a third of the clip. Rounds mostly spark off it (an eighth
  // gets through); live current takes it apart in a second or two. Loud on its feet.
  {"CURSED EQUIPMENT",420,2.f, 2.1f,1.f, 34,1.15f,.26f,2,.45f, true, true, 2.5f,6.28f,1.7f,1.8f,1.75f,0.f,.67f,2.4f,false, 7, -.1f, 1100,1,  1.6f, .62f,.55f,.6f,Sound::Machine,.12f,.55f,6, 0,0,0,.33f,.42f,.75f,2.3f,.125f,true},
  // Engineering's mining robot (the XRK line), hung dead on its own frame in its cage: it twitches and spits sparks
  // until its row wakes (Machine.cpp), then comes at a dragging lurch, both arms out. A third of a round gets through
  // its plating; live current stops it like the rest of the plant.
  {"MINING ROBOT",   170,1.85f,2.05f,1.75f,18,.7f,.34f,2,.62f, true, true, 3.2f,4.76f,1.7f,1.9f,1.5f,0.f,.6f,1.7f,false, 9, -.2f, 800,.7f,1.4f, .5f, .8f, .6f,Sound::Machine,.1f, .9f, 6, 0,0,0,.4f,.28f,.5f,2.6f,.35f,true},
  // Field Measurement's dogs, R-46 and R-47: no eyes, so its sight below is a hand's reach all round and the light that
  // moves is the last number (Pointer.cpp). On all fours it covers 1.4 m a cycle; it roars for a second before it comes.
  {"POINTER",        240,1.85f,2.f, 1.3f,22,.45f,.34f,2,.78f, false,true, 2.1f,4.5f, 2.f, 1.6f,1.2f, 5.f, .35f,1.8f,false, 1.3f,-1.f, 0, 0,  1.1f, .3f, .9f, 0,  Sound::BruteCall, .08f,1.3f,9, 0,0,0,.45f,.28f,.45f,0,1.f,false,16.f}};
 return table[int(kind)];
}
// The transformed's leap (seconds in the air), its pin and the stumble after a
// miss or being knocked off; the AI and the renderer's clip timing share them.
// The Pointer's: the roar, the crouch and the lunge after it, the hold and the sprawl.
inline constexpr float PointerTell=1.f,PointerCrouch=.3f,PointerLunge=.5f,PointerHold=1.4f,PointerSprawl=.9f;
inline constexpr float TransformedLeap=.4f,TransformedHold=2.f,TransformedStumble=.9f;
// The Hollowed getting off the floor: filling, then standing.
inline constexpr float HollowedRise=1.2f;
// The area score a map plays; stitched maps share one so the loop carries on.
// Silence: the map plays no score at all (held quiet for effect; its ambience carries it).
enum class MusicCue { Default, Freight, Undercover, Subliminal, PitchBlack, Heat, Darkness, LastChapter, DeathClose, Research, Clinic, Silence, Count };
enum class PickupKind { Health, Ammo, HandgunAmmo, MacAmmo, MachinePistol, Handgun, Shotgun, Sniper, SniperAmmo, Medkit, Good }; // Values retain the existing save format (HandgunAmmo from version 19; the handgun and the shotgun themselves from its version 3; the MAC-11's box and the gun itself from the pickups section's version 2).
// The air of a map or zone: linear RGB haze colour (0-1) and density per metre
// (0-.1). A negative density leaves it to the environment, today's look:
// interior .11,.15,.18 at .008, outdoors by sky (World::haze). Density also
// sets how brightly lamps glow through the air (post.frag), so a dense zone
// brightens its shafts: a smoky furnace bay at .016 doubles them.
using Haze=std::array<float,4>;
inline constexpr Haze EnvironmentHaze{0,0,0,-1};
inline bool validHaze(const Haze& h){return h[3]<0||(h[0]>=0&&h[0]<=1&&h[1]>=0&&h[1]<=1&&h[2]>=0&&h[2]<=1&&h[3]>=0&&h[3]<=.1f);}
struct ChunkDefinition {
    Vec2 origin;
    Vec2 playerStart;
    float spawnHeight;
    Environment environment;
    bool lift=false;
    float ceiling=3.4f;
    float ambient=.27f;
    int residencyGroup=-1;
    FloorMaterial floorMaterial=FloorMaterial::Industrial;
    MusicCue musicCue=MusicCue::Default;
    float spawnYaw=.08f,spawnPitch=0;
    // Off-duty openings: no weapon drawn and no viewmodel until the first punch.
    bool startUnarmed=false;
    Haze haze=EnvironmentHaze;
    // How wet the floors are (0 dry .. 1 flooded); negative leaves it to World::wetness.
    // A polished or damp floor carries the lamps down a hall as reflections.
    float wetness=-1;
    // How far the map is meant to be seen, metres (0: the engine's own, Game::viewDistance). A megastructure
    // (an underground city across a gulf) sets it long; its haze is then the darkness distance fades into.
    float viewDistance=0;
    // What an outdoor map changes about its sky (MAP sun_turn= sun_height= sun_strength= sun_colour= clouds=
    // wildlife= music=); below zero, or a turn past -900, leaves it to the sky's row in SkyboxCatalog.h.
    float sunTurn=-999,sunHeight=-1,sunStrength=-1;std::array<float,3> sunColour{-1,-1,-1};
    int clouds=-1,wildlife=-1;
    bool edgeFade=true;   // MAP edgefade=0: no haze closing in where the map stops (Game::viewFade)
    float musicLevel=-1;
    // How much of the board's display grade (composite.frag displayGrade: teal shadows, more colour) lies over
    // this map, 0 none to 1 full (MAP grade=). Below zero: full indoors, none outdoors (World::displayGrade).
    float grade=-1;
    // How far the player's own eyes take over from the camera in the dark (MAP dark_vision=, renderer/DarkVision.h):
    // 0 not at all, 1 fully. Below zero: fully indoors, not at all outdoors (World::darkVision). A DARK box may say otherwise for itself.
    float darkVision=-1;
    // Seconds anybody can run flat out in here before they have to walk. Below zero: whatever the campaign says (MULTIPLAYER stamina=, normally for ever).
    float stamina=-1;
    // MAP land=0: a sky like any other and no ground under it. Whatever stands here, somebody built, however far down.
    bool land=true;
    // How high anybody can pull themselves up in here, metres (game/Vault.cpp): 0 is not at all. Below zero: 2 m, what a tuck jump always got them.
    float climb=-1;
};
inline constexpr int CampaignChunkCount=205;
inline constexpr int AshfallChunkCount=15;
inline constexpr int WorldChunkCapacity=512;
// Chunks 34 on are the descent chapters (power plant to the Dark Below),
// generated from tools/campaign/plan.py; their builders live in the
// CampaignChapter*.cpp files.
// Maps 10-31 are the generated freight district. Chunks from 32 on are
// stitched extensions of earlier areas: their index is an authoring ID, and
// they sit wherever their origin places them in the world.
inline constexpr int FreightDistrictEnd=32;
inline constexpr int ReactorCoreChunk=32,CoolantLoopChunk=33;
// The Security Office prologue, where New Game starts, stands
// on the grid north of the Foundry with its lift shaft opening into it.
inline constexpr int PrologueChunk=179;
inline constexpr int EngineeringServiceChunk=180,EngineeringIsolationChunk=181;
// Chapter 2's Engineering block: 180-181 are its entry spine; 182-203 are its three floors: upper 182-188 (up the
// control-room stair from 180), ground 189-195 with the Chapter 3 passage 202 and the vent trunk 203, basement 196-201; 204 is
// the air handling hall between those two, with the duct you crawl out through;
// laid west of 181 on the world grid.
inline constexpr int EngineeringFirstNewChunk=182,EngineeringLastChunk=204;
// Every campaign map is authored data: chunk c is resource CampaignMapResourceBase + c (src/assets/campaigns/maps/,
// edited in the Campaign Builder like any map).
inline constexpr int CampaignMapResourceBase=7000;
static_assert(CampaignChunkCount<=WorldChunkCapacity&&AshfallChunkCount<=WorldChunkCapacity,"World storage must cover every authored chunk");
inline constexpr std::array<ChunkDefinition,CampaignChunkCount> CampaignChunks{{
    // Maps 0-2: brighter fill for their darker brick, rust panel and green steel finishes.
    {{0,0},{3.5f,4.5f},0,Environment::Interior,false,3.4f,.38f,96},
    {{18,24},{3.5f,3.5f},0,Environment::Interior,false,3.4f,.36f},
    {{36,48},{3.5f,3.5f},0,Environment::Interior,false,3.4f,.36f},
    // The Reactor Complex (3, 32, 33) streams by world position: the core and
    // coolant loop are stitched east of the lift. The Service Gallery and the
    // Coolant Return share an open seam, so they stay resident together.
    {{54,72},{3.5f,3.5f},0,Environment::Interior,true,3.4f,.27f,8},
    {{69,96},{14.5f,1.5f},-9,Environment::Interior,false,3.4f,.27f,9},
    {{69,120},{12,2},-9,Environment::Interior,false,3.4f,.27f,9},
    {{74,144},{3.5f,2},-9,Environment::Interior,false,-4.65f,.68f},
    {{92,168},{3.5f,2},-9,Environment::Interior,false,-1,.74f},
    {{109,192},{3.5f,2},-4,Environment::Interior,false,-.8f,.62f},
    {{127,216},{3.5f,2},-9,Environment::Interior,false,-5.3f,.64f},
    {{145,240},{3.5f,2},-12,Environment::Interior,false,-8.5f,.34f,0},
    {{145,264},{12,2},-12,Environment::Interior,false,1,.30f,0},
    {{145,288},{12,2},-12,Environment::Interior,false,1,.28f,0},
    {{145,312},{12,2},-19,Environment::Interior,false,-1,.30f,1},
    {{169,312},{2,12},-25,Environment::Interior,false,-1,.30f,1},
    {{169,336},{12,2},-25,Environment::Interior,false,-1,.29f,1},
    {{169,360},{12,2},-25,Environment::Interior,false,2,.32f,2},
    {{193,360},{2,12},-25,Environment::Interior,false,2,.32f,2},
    {{193,384},{12,2},-19,Environment::Interior,false,2,.32f,2},
    {{169,384},{22,12},-13,Environment::Interior,false,2,.32f,2},
    {{169,408},{12,2},-7,Environment::Interior,false,-3.4f,.48f,3},
    {{169,432},{12,2},-7,Environment::Interior,false,-3.4f,.46f,3},
    {{169,456},{12,2},-7,Environment::Interior,false,-1,.31f,4},
    {{169,480},{12,2},-25,Environment::Interior,false,-1,.30f,4},
    {{169,504},{12,2},-25,Environment::Interior,false,-1,.29f,4},
    {{169,528},{12,2},-25,Environment::Interior,false,-18,.36f,5},
    {{169,552},{12,2},-25,Environment::Interior,false,-18,.28f,5},
    {{169,576},{12,2},-25,Environment::Interior,false,-5,.32f,6},
    {{169,600},{12,2},-28,Environment::Interior,false,-5,.31f,6},
    {{169,624},{12,2},-19,Environment::Interior,false,-5,.30f,6},
    {{169,648},{12,2},-25,Environment::Interior,false,-19,.25f,7},
    {{169,672},{12,2},-25,Environment::Interior,false,-17,.23f,7},
    {{78,72},{1.5f,12.f},-9,Environment::Interior,false,4.f,.3f,8},
    {{78,48},{12.f,22.5f},-9,Environment::Interior,false,-2.f,.3f,8},
    // PLAN:CHUNKS BEGIN (tools/campaign/plan.py)
    {{169,696},{19.f,2.2f},-25.f,Environment::Interior,false,-18.f,0.22f,10,FloorMaterial::Industrial,MusicCue::Subliminal,1.571f},
    {{169,720},{12.f,2.2f},-25.f,Environment::Interior,false,-16.f,0.26f,10,FloorMaterial::Industrial,MusicCue::Subliminal,1.571f},
    {{193,720},{2.2f,11.5f},-25.f,Environment::Interior,false,-17.f,0.26f,11,FloorMaterial::Industrial,MusicCue::Subliminal,0},
    {{145,720},{21.8f,11.5f},-25.f,Environment::Interior,false,-10.f,0.26f,12,FloorMaterial::Industrial,MusicCue::Subliminal,3.142f},
    {{217,720},{2.2f,17.5f},-28.f,Environment::Interior,false,-25.2f,0.18f,11,FloorMaterial::Industrial,MusicCue::Subliminal,0},
    {{217,744},{16.f,2.2f},-28.f,Environment::Interior,false,-19.f,0.26f,13,FloorMaterial::Industrial,MusicCue::Subliminal,1.571f},
    {{145,744},{12.f,2.2f},-19.f,Environment::Interior,false,-15.5f,0.26f,12,FloorMaterial::Industrial,MusicCue::Subliminal,1.571f},
    {{169,744},{12.f,2.2f},-25.f,Environment::Interior,false,6.f,0.26f,14,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,744},{2.2f,12.f},-28.f,Environment::Interior,false,6.f,0.26f,14,FloorMaterial::Industrial,MusicCue::Heat,0},
    {{169,768},{12.f,2.2f},-28.f,Environment::Interior,false,6.f,0.26f,14,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,768},{12.f,2.2f},-28.f,Environment::Interior,false,6.f,0.26f,14,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,792},{16.f,2.2f},-22.f,Environment::Interior,false,-12.f,0.26f,15,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,792},{21.8f,6.f},-22.f,Environment::Interior,false,-19.4f,0.16f,15,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{169,816},{6.f,2.2f},-22.f,Environment::Interior,false,-15.f,0.26f,16,FloorMaterial::Industrial,MusicCue::PitchBlack,1.571f},
    {{145,816},{21.8f,16.f},-25.f,Environment::Interior,false,-20.f,0.2f,17,FloorMaterial::Industrial,MusicCue::PitchBlack,3.142f},
    {{145,840},{10.f,2.2f},-25.f,Environment::Interior,false,-16.f,0.26f,17,FloorMaterial::Industrial,MusicCue::PitchBlack,1.571f},
    {{193,816},{2.2f,10.f},-25.f,Environment::Interior,false,20.f,0.26f,18,FloorMaterial::Industrial,MusicCue::PitchBlack,0},
    {{193,840},{12.f,2.2f},-28.f,Environment::Interior,false,20.f,0.26f,18,FloorMaterial::Industrial,MusicCue::PitchBlack,1.571f},
    {{217,840},{2.2f,8.f},-19.f,Environment::Interior,false,-12.f,0.26f,19,FloorMaterial::Industrial,MusicCue::PitchBlack,0},
    {{217,864},{12.f,2.2f},-19.f,Environment::Interior,false,-15.f,0.26f,20,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{193,864},{21.8f,11.5f},-19.f,Environment::Interior,false,-12.f,0.26f,21,FloorMaterial::Industrial,MusicCue::Undercover,3.142f},
    {{217,888},{12.f,2.2f},-19.f,Environment::Interior,false,-13.f,0.26f,22,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{241,864},{2.2f,11.5f},-19.f,Environment::Interior,false,-15.5f,0.26f,20,FloorMaterial::Industrial,MusicCue::Undercover,0},
    {{217,912},{12.f,2.2f},-19.f,Environment::Interior,false,-15.5f,0.26f,23,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{217,936},{12.f,2.2f},-19.f,Environment::Interior,false,-10.f,0.26f,24,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{241,936},{2.2f,12.f},-19.f,Environment::Interior,false,-10.f,0.26f,24,FloorMaterial::Industrial,MusicCue::Darkness,0},
    {{217,960},{12.f,2.2f},-19.f,Environment::Interior,false,-12.f,0.26f,25,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,960},{21.8f,11.f},-16.f,Environment::Interior,false,-10.5f,0.26f,25,FloorMaterial::Industrial,MusicCue::Darkness,3.142f},
    {{217,984},{12.f,2.2f},-19.f,Environment::Interior,false,-13.f,0.26f,26,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,984},{21.8f,16.5f},-19.f,Environment::Interior,false,-12.f,0.26f,27,FloorMaterial::Industrial,MusicCue::Darkness,3.142f},
    {{193,1008},{10.f,2.2f},-19.f,Environment::Interior,false,-11.f,0.26f,27,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1032},{12.f,2.2f},-16.f,Environment::Interior,false,-12.5f,0.26f,28,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1056},{12.f,2.2f},-16.f,Environment::Interior,false,8.f,0.26f,29,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1080},{12.f,2.2f},-16.f,Environment::Interior,false,8.f,0.26f,29,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1104},{12.f,2.2f},-12.f,Environment::Interior,false,-8.5f,0.26f,30,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1128},{12.f,2.2f},-12.f,Environment::Interior,false,-8.8f,0.26f,30,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{169,1128},{21.8f,11.5f},-12.f,Environment::Interior,false,-6.f,0.26f,31,FloorMaterial::Industrial,MusicCue::Research,3.142f},
    {{217,1128},{2.2f,11.5f},-12.f,Environment::Interior,false,-8.8f,0.26f,32,FloorMaterial::Industrial,MusicCue::Clinic,0},
    {{241,1128},{2.2f,11.5f},-12.f,Environment::Interior,false,-8.8f,0.26f,32,FloorMaterial::Industrial,MusicCue::Clinic,0},
    {{217,1152},{12.f,2.2f},-12.f,Environment::Interior,false,-9.f,0.26f,33,FloorMaterial::Industrial,MusicCue::Clinic,1.571f},
    {{241,1152},{2.2f,11.5f},-12.f,Environment::Interior,false,-9.f,0.26f,33,FloorMaterial::Industrial,MusicCue::Clinic,0},
    {{217,1176},{12.f,2.2f},-12.f,Environment::Interior,false,-9.f,0.26f,34,FloorMaterial::Industrial,MusicCue::Clinic,1.571f},
    {{217,1200},{12.f,2.2f},-12.f,Environment::Interior,false,-9.f,0.26f,34,FloorMaterial::Industrial,MusicCue::Clinic,1.571f},
    {{241,1200},{2.2f,11.5f},-12.f,Environment::Interior,false,-8.5f,0.26f,35,FloorMaterial::Industrial,MusicCue::Clinic,0},
    {{217,1224},{12.f,2.2f},-12.f,Environment::Interior,false,-8.5f,0.26f,35,FloorMaterial::Industrial,MusicCue::Clinic,1.571f},
    {{193,1152},{12.f,2.2f},-12.f,Environment::Interior,false,-6.f,0.26f,36,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{169,1152},{21.8f,11.5f},-12.f,Environment::Interior,false,-8.f,0.26f,36,FloorMaterial::Industrial,MusicCue::Research,3.142f},
    {{193,1176},{12.f,2.2f},-12.f,Environment::Interior,false,-8.5f,0.26f,37,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{169,1176},{21.8f,11.5f},-12.f,Environment::Interior,false,-8.5f,0.26f,37,FloorMaterial::Industrial,MusicCue::Research,3.142f},
    {{193,1200},{12.f,2.2f},-12.f,Environment::Interior,false,-8.5f,0.26f,38,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{169,1200},{8.f,2.2f},-12.f,Environment::Interior,false,-7.f,0.26f,38,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1224},{12.f,2.2f},-12.f,Environment::Interior,false,-6.f,0.26f,39,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{169,1224},{21.8f,11.5f},-12.f,Environment::Interior,false,4.f,0.26f,39,FloorMaterial::Industrial,MusicCue::Research,3.142f},
    {{169,1248},{12.f,2.2f},-12.f,Environment::Interior,false,6.f,0.26f,40,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1248},{12.f,2.2f},-12.f,Environment::Interior,false,6.f,0.26f,40,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{169,1272},{12.f,2.2f},-12.f,Environment::Interior,false,6.f,0.26f,40,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1272},{12.f,2.2f},-12.f,Environment::Interior,false,6.f,0.26f,40,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{145,1248},{21.8f,11.5f},-12.f,Environment::Interior,false,-8.f,0.26f,41,FloorMaterial::Industrial,MusicCue::Research,3.142f},
    {{145,1272},{12.f,2.2f},-12.f,Environment::Interior,false,-6.f,0.26f,41,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{145,1296},{12.f,2.2f},-16.f,Environment::Interior,false,-4.f,0.26f,42,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{217,1248},{12.f,2.2f},-15.f,Environment::Interior,false,-11.5f,0.26f,43,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{217,1272},{12.f,2.2f},-15.f,Environment::Interior,false,-8.f,0.26f,44,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{241,1272},{2.2f,11.5f},-15.f,Environment::Interior,false,-9.f,0.26f,44,FloorMaterial::Industrial,MusicCue::DeathClose,0},
    {{241,1296},{12.f,2.2f},-15.f,Environment::Interior,false,-11.6f,0.26f,45,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{217,1296},{12.f,2.2f},-15.f,Environment::Interior,false,-8.f,0.26f,45,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{217,1320},{12.f,2.2f},-15.f,Environment::Interior,false,-6.f,0.26f,46,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{241,1248},{2.2f,11.5f},-15.f,Environment::Interior,false,-11.f,0.26f,43,FloorMaterial::Industrial,MusicCue::DeathClose,0},
    {{241,1320},{12.f,2.2f},-15.f,Environment::Interior,false,-8.f,0.26f,46,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{193,1296},{21.8f,11.5f},-15.f,Environment::Interior,false,-4.f,0.26f,47,FloorMaterial::Industrial,MusicCue::DeathClose,3.142f},
    {{193,1320},{12.f,2.2f},-15.f,Environment::Interior,false,-10.f,0.26f,47,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{193,1344},{12.f,2.2f},-15.f,Environment::Interior,false,-9.f,0.26f,48,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{217,1344},{2.2f,11.5f},-15.f,Environment::Interior,false,-7.f,0.26f,48,FloorMaterial::Industrial,MusicCue::Research,0},
    {{193,1368},{12.f,2.2f},-15.f,Environment::Interior,false,-10.f,0.26f,49,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1392},{12.f,2.2f},-15.f,Environment::Interior,false,5.f,0.26f,50,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1416},{12.f,2.2f},-15.f,Environment::Interior,false,-9.f,0.26f,51,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1440},{12.f,2.2f},-15.f,Environment::Interior,false,-5.f,0.26f,51,FloorMaterial::Industrial,MusicCue::Research,1.571f},
    {{193,1464},{12.f,2.2f},-15.f,Environment::Interior,false,2.f,0.26f,52,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1464},{21.8f,12.f},-15.f,Environment::Interior,false,-2.f,0.26f,52,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{193,1488},{12.f,2.2f},-4.f,Environment::Interior,false,2.f,0.26f,53,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,1512},{12.f,2.2f},-28.f,Environment::Interior,false,-20.f,0.26f,54,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1512},{21.8f,12.f},-28.f,Environment::Interior,false,-20.f,0.26f,54,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{145,1512},{21.8f,12.f},-24.f,Environment::Interior,false,-10.f,0.26f,55,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{145,1536},{11.f,2.2f},-24.f,Environment::Interior,false,-12.f,0.26f,55,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1536},{11.f,2.2f},-28.f,Environment::Interior,false,16.f,0.26f,56,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1560},{12.f,2.2f},-28.f,Environment::Interior,false,16.f,0.26f,56,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,1536},{12.f,2.2f},-28.f,Environment::Interior,false,16.f,0.26f,57,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,1560},{12.f,2.2f},-28.f,Environment::Interior,false,-24.5f,0.26f,57,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1584},{11.f,2.2f},-20.f,Environment::Interior,false,-14.f,0.26f,58,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{145,1584},{21.8f,12.f},-20.f,Environment::Interior,false,-12.f,0.26f,58,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{169,1608},{12.f,2.2f},-20.f,Environment::Interior,false,-10.f,0.26f,59,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,1608},{2.2f,12.f},-20.f,Environment::Interior,false,-6.f,0.26f,60,FloorMaterial::Industrial,MusicCue::Heat,0},
    {{145,1608},{21.8f,12.f},-20.f,Environment::Interior,false,8.f,0.26f,61,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{145,1632},{12.f,2.2f},-24.f,Environment::Interior,false,8.f,0.26f,61,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{121,1608},{21.8f,12.f},-16.f,Environment::Interior,false,-11.f,0.26f,61,FloorMaterial::Industrial,MusicCue::Heat,3.142f},
    {{169,1632},{12.f,2.2f},-20.f,Environment::Interior,false,20.f,0.26f,62,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1656},{12.f,2.2f},-28.f,Environment::Interior,false,-16.f,0.26f,63,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{193,1656},{2.2f,12.f},-28.f,Environment::Interior,false,-25.f,0.26f,64,FloorMaterial::Industrial,MusicCue::Heat,0},
    {{193,1680},{12.f,2.2f},-28.f,Environment::Interior,false,-24.f,0.26f,64,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1680},{12.f,2.2f},-28.f,Environment::Interior,false,10.f,0.26f,65,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1704},{12.f,2.2f},-10.f,Environment::Interior,false,20.f,0.26f,66,FloorMaterial::Industrial,MusicCue::Heat,1.571f},
    {{169,1728},{12.f,2.2f},-10.f,Environment::Interior,false,12.f,0.26f,67,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,1752},{12.f,2.2f},-16.f,Environment::Interior,false,12.f,0.26f,67,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,1776},{12.f,2.2f},-28.f,Environment::Interior,false,4.f,0.26f,68,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1776},{2.2f,12.f},-28.f,Environment::Interior,false,4.f,0.26f,68,FloorMaterial::Industrial,MusicCue::Darkness,0},
    {{193,1800},{12.f,2.2f},-24.f,Environment::Interior,false,16.f,0.26f,69,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1824},{12.f,2.2f},-28.f,Environment::Interior,false,16.f,0.26f,69,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,1824},{21.8f,12.f},-20.f,Environment::Interior,false,20.f,0.26f,70,FloorMaterial::Industrial,MusicCue::Darkness,3.142f},
    {{145,1824},{21.8f,12.f},-28.f,Environment::Interior,false,-14.f,0.26f,71,FloorMaterial::Industrial,MusicCue::Darkness,3.142f},
    {{145,1848},{12.f,2.2f},-28.f,Environment::Interior,false,-20.f,0.26f,71,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{145,1872},{12.f,2.2f},-28.f,Environment::Interior,false,16.f,0.26f,72,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,1872},{2.2f,12.f},-20.f,Environment::Interior,false,20.f,0.26f,73,FloorMaterial::Industrial,MusicCue::Darkness,0},
    {{169,1896},{12.f,2.2f},-24.f,Environment::Interior,false,8.f,0.26f,73,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,1896},{2.2f,12.f},-24.f,Environment::Interior,false,-8.f,0.26f,74,FloorMaterial::Industrial,MusicCue::Darkness,0},
    {{193,1920},{12.f,2.2f},-24.f,Environment::Interior,false,-6.f,0.26f,74,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,1920},{12.f,2.2f},-24.f,Environment::Interior,false,4.f,0.26f,75,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,1944},{12.f,2.2f},-20.f,Environment::Interior,false,6.f,0.26f,76,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{145,1944},{21.8f,12.f},-20.f,Environment::Interior,false,6.f,0.26f,76,FloorMaterial::Industrial,MusicCue::Undercover,3.142f},
    {{169,1968},{12.f,2.2f},-20.f,Environment::Interior,false,-12.f,0.26f,77,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{145,1968},{12.f,2.2f},-20.f,Environment::Interior,false,-6.f,0.26f,77,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{193,1968},{2.2f,12.f},-20.f,Environment::Interior,false,10.f,0.26f,78,FloorMaterial::Industrial,MusicCue::Undercover,0},
    {{193,1992},{12.f,2.2f},-20.f,Environment::Interior,false,-10.f,0.26f,78,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{145,1992},{12.f,2.2f},-20.f,Environment::Interior,false,20.f,0.26f,79,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{145,2016},{12.f,2.2f},-20.f,Environment::Interior,false,-4.f,0.26f,79,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{169,1992},{12.f,2.2f},-20.f,Environment::Interior,false,16.f,0.26f,80,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{169,2016},{12.f,2.2f},-20.f,Environment::Interior,false,16.f,0.26f,80,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{169,2040},{12.f,2.2f},-20.f,Environment::Interior,false,4.f,0.26f,81,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{193,2040},{2.2f,12.f},-20.f,Environment::Interior,false,12.f,0.26f,81,FloorMaterial::Industrial,MusicCue::Undercover,0},
    {{169,2064},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,82,FloorMaterial::Industrial,MusicCue::Undercover,1.571f},
    {{169,2088},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,83,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,2112},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,83,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,2136},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,84,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{169,2160},{12.f,2.2f},-20.f,Environment::Interior,false,20.f,0.26f,85,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,2160},{2.2f,12.f},-20.f,Environment::Interior,false,8.f,0.26f,85,FloorMaterial::Industrial,MusicCue::Darkness,0},
    {{145,2160},{21.8f,12.f},-20.f,Environment::Interior,false,4.f,0.26f,85,FloorMaterial::Industrial,MusicCue::Darkness,3.142f},
    {{169,2184},{12.f,2.2f},-20.f,Environment::Interior,false,24.f,0.26f,86,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{145,2184},{21.8f,12.f},-20.f,Environment::Interior,false,16.f,0.26f,87,FloorMaterial::Industrial,MusicCue::Darkness,3.142f},
    {{145,2208},{12.f,2.2f},-20.f,Environment::Interior,false,24.f,0.26f,87,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{193,2184},{2.2f,12.f},-20.f,Environment::Interior,false,12.f,0.26f,88,FloorMaterial::Industrial,MusicCue::Darkness,0},
    {{217,2184},{2.2f,12.f},-20.f,Environment::Interior,false,24.f,0.26f,88,FloorMaterial::Industrial,MusicCue::DeathClose,0},
    {{217,2208},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,89,FloorMaterial::Industrial,MusicCue::Darkness,1.571f},
    {{193,2208},{21.8f,12.f},-20.f,Environment::Interior,false,28.f,0.26f,89,FloorMaterial::Industrial,MusicCue::DeathClose,3.142f},
    {{169,2208},{21.8f,12.f},-20.f,Environment::Interior,false,28.f,0.26f,90,FloorMaterial::Industrial,MusicCue::DeathClose,3.142f},
    {{169,2232},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,91,FloorMaterial::Industrial,MusicCue::LastChapter,1.571f},
    {{169,2256},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,92,FloorMaterial::Industrial,MusicCue::DeathClose,1.571f},
    {{169,2280},{12.f,2.2f},-20.f,Environment::Interior,false,28.f,0.26f,93,FloorMaterial::Industrial,MusicCue::LastChapter,1.571f},
    // PLAN:CHUNKS END
    // 179: the Security Office, where New Game starts.
    {{0,-24},{4.6f,5.75f},9,Environment::Interior,false,12.f,.3f,96,FloorMaterial::OfficeCarpet,MusicCue::Default,-1.5707963f,-14.f,true},
    // 180-181: the optional Chapter 2 service branch, immediately west of 108.
    {{169,1416},{21.5f,14.5f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{145,1416},{21.5f,14.5f},-15.f,Environment::Interior,false,-10.5f,.25f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    // 182-203: the Engineering block's floors (see EngineeringFirstNewChunk).
    {{169,1392},{16.f,21.f},-15.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{169,1368},{18.f,18.f},-8.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{121,1392},{12.f,22.f},-8.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{121,1368},{18.f,18.f},-8.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{145,1368},{18.f,18.f},-8.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{97,1392},{18.f,18.f},-15.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{145,1392},{12.f,12.f},-8.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{73,1416},{12.f,18.f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{97,1416},{12.f,19.f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{121,1440},{18.f,18.f},-21.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{121,1416},{18.f,18.f},-15.f,Environment::Interior,false,-4.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{145,1440},{18.f,18.f},-21.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{97,1440},{9.f,12.f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{73,1440},{18.f,18.f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{121,1464},{18.f,18.f},-21.f,Environment::Interior,false,-17.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{97,1464},{21.5f,12.f},-21.f,Environment::Interior,false,-17.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{73,1464},{18.f,18.f},-21.f,Environment::Interior,false,-17.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{97,1488},{18.f,18.f},-21.f,Environment::Interior,false,-17.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{145,1464},{12.f,12.f},-21.f,Environment::Interior,false,-17.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{121,1488},{12.f,12.f},-21.f,Environment::Interior,false,-17.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{73,1392},{12.f,12.f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{49,1416},{18.f,18.f},-15.f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
    {{49,1392},{18.f,4.f},-18.2f,Environment::Interior,false,-11.2f,.26f,97,FloorMaterial::Industrial,MusicCue::Research,3.14159265f},
}};
inline constexpr std::array<const char*,CampaignChunkCount> CampaignMapNames{{
 "FOUNDRY","PRESSURE WORKS","TURBINE GANTRY","REACTOR COMPLEX","SERVICE GALLERY","COOLANT RETURN","CABLE VAULTS","PUMP ANNEX","UTILITY JUNCTION","WASTE HANDLING",
 "FREIGHT ACCESS","LIFT MACHINERY","AUXILIARY FREIGHT LIFT","RECEIVING OVERLOOK","RECEIVING LANES","WAREHOUSE INTAKE",
 "WAREHOUSE / A-B","WAREHOUSE / C BLOCK","WAREHOUSE / D BLOCK","WAREHOUSE / UPPER RACKS","MANIFEST OFFICES","MANIFEST ROUTING",
 "TRANSFER / CONVEYORS","TRANSFER / SORTING","TRANSFER / RAIL YARD","EMPTY PLATFORM","PLATFORM / SERVICE END",
 "DEPOT / TRACKSIDE","DEPOT / INSPECTION PITS","DEPOT / GANTRIES","CARGO / MAINTENANCE BORE","CARGO / DEEP JUNCTION",
 "REACTOR CORE","COOLANT LOOP",
    // PLAN:NAMES BEGIN (tools/campaign/plan.py)
 "POWER DISTRIBUTION","DISTRIBUTION / HUB","SUBSTATION A","SWITCH HALL","CABLE TRENCH","EMERGENCY GENERATION",
 "LOAD CONTROL","MACHINE HALL / NORTH GALLERY","MACHINE HALL / EXCITER BAY","MACHINE HALL / TURBINE FLOOR","MACHINE HALL / CRANE END","VENTILATION WORKS",
 "AIR HANDLING","WATER TREATMENT","DRAINAGE GALLERY","SUMP WORKS","COOLING TOWERS / BASIN","COOLING TOWERS / SHELL",
 "HEAT EXCHANGE","MAINTENANCE DISTRICT","CENTRAL STORES","FABRICATION SHOP","MAINTENANCE / AID STATION","OPERATIONS CORRIDOR",
 "SECURITY PERIMETER / YARD","SECURITY PERIMETER / GATEHOUSE","CHECKPOINT DELTA","ADMINISTRATIVE LINK","PERSONNEL TRANSIT","RESTRICTED UTILITIES",
 "RESEARCH RECEIVING","DECONTAMINATION","ENERGY RESEARCH / FORECOURT","ENERGY RESEARCH / GREAT DOOR","RESEARCH INTAKE","PERSONNEL PROCESSING",
 "RESEARCH ADMINISTRATION","MEDICAL SCREENING","MEDICAL / TRIAGE","MEDICAL / IMAGING","MEDICAL / PHARMACY","MEDICAL / WARD C NORTH",
 "MEDICAL / WARD C SOUTH","MEDICAL / SURGERY","MEDICAL / MORGUE","MATERIALS INTAKE","SAMPLE STORAGE","ANALYTICAL CHEMISTRY",
 "INSTRUMENTATION","ENERGY DIAGNOSTICS / LAB 4","FIELD MEASUREMENT","RESONANCE LABORATORY","HIGH-ENERGY TEST BAY","OBSERVATION RING / NORTH-WEST",
 "OBSERVATION RING / NORTH-EAST","OBSERVATION RING / SOUTH-WEST","OBSERVATION RING / SOUTH-EAST","SHIELDING CORRIDOR","EXPERIMENTAL POWER","CONVERSION LAB",
 "QUARANTINE WARD","CONTAINMENT INTAKE","CONTAINMENT A","CONTAINMENT SERVICE","CONTAINMENT B","SPECIMEN HANDLING",
 "ISOLATION WING","OBSERVATION THEATER","BREACH SECTOR","EMERGENCY CONTAINMENT","DEEP MATERIALS LAB","BORE SAMPLE ARCHIVE",
 "GEOPHYSICS","ENERGY CORE RESEARCH","DEEP ACCESS CONTROL","EXTRACTION INTERFACE","MINE ACCESS","EQUIPMENT DEPOT",
 "PERSONNEL DESCENT","UPPER MINE","ORE HAULAGE","CRUSHER STATION","SCREENING PLANT","CONVEYOR CANYON / UPPER",
 "CONVEYOR CANYON / LOWER","VENTILATION SHAFT","MAINTENANCE DRIFT","LOWER MINE","PUMP STATION DEEP","SHAFT JUNCTION",
 "BORING WORKS","DRILL ASSEMBLY / GALLERY","DRILL ASSEMBLY / HEAD","DRILL CONTROL","DEEP BORE","EXTRACTION FACE",
 "SURVEY DRIFT","ABANDONED HEADING","BREACH SHAFT","THRESHOLD","THE BREACH","DESCENT",
 "BLACKWATER / SHORE","BLACKWATER / LAKE","BROKEN SHELF / UPPER","BROKEN SHELF / LOWER","HANGING CAVERNS","NESTING GROUNDS",
 "BONE PASSAGE","SINK","IRON FALL","SCRAP FIELDS","WRECK HOLLOW","THE TANGLE",
 "SCRAP GATE","OUTER SHANTIES / GATE ROW","OUTER SHANTIES / LAMP STREET","LOWER MARKET","FURNACE ROW","CABLE DISTRICT",
 "FLOODED QUARTER","SCRAP TOWERS","FOUNDRY BELOW","CENTRAL SPAN / NORTH","CENTRAL SPAN / SOUTH","INNER CITY",
 "MACHINE SHRINE","CLIFF EDGE","THE BRIDGE / SCRAP SIDE","THE BRIDGE / CITY SIDE","CITY OF ANGELS / THE WALL","CITY OF ANGELS / DEAD QUARTER",
 "CITY OF ANGELS / THE NEST","CITY OF ANGELS / OUTCAST SHOP","CITY OF ANGELS / THE FRONT","CITY OF ANGELS / STRING STREETS","CITY OF ANGELS / MARIONETTE STAGE","CITY OF ANGELS / OSSUARY",
 "CITY OF ANGELS / DEATH HALL","CITY OF ANGELS / PALE TERRACES","CITY OF ANGELS / CELESTIAL COURT","CITY OF ANGELS / DARK HEART","THE OTHER SIDE / ARRIVAL","THE OTHER SIDE / LAST SHIFT",
 "THE OTHER SIDE / HER REST",
    // PLAN:NAMES END
 "SECURITY OFFICE","ENGINEERING / SERVICE SPINE","ENGINEERING / FEED ISOLATION",
 "ENGINEERING / CONTROL ROOM","ENGINEERING / FOREMAN OFFICE",
 "ENGINEERING / CATWALK RING","ENGINEERING / HOIST HOUSE",
 "ENGINEERING / VENT FAN HOUSE","ENGINEERING / POWER SUBSTATION",
 "ENGINEERING / CABLE GALLERY","ENGINEERING / GENERATOR HALL",
 "ENGINEERING / LAMP ROOM","ENGINEERING / LOCKER ROOM",
 "ENGINEERING / ROBOTICS HALL","ENGINEERING / COMPRESSOR ROOM",
 "ENGINEERING / PARTS STORE","ENGINEERING / TEST BAY",
 "ENGINEERING / PUMP ROOM","ENGINEERING / MEAT HALL",
 "ENGINEERING / COLD STORE","ENGINEERING / SCRAP CRUSHER",
 "ENGINEERING / SERVICE TUNNEL A","ENGINEERING / SERVICE TUNNEL B",
 "ENGINEERING / OLD TUNNEL","ENGINEERING / VENT TRUNK","ENGINEERING / AIR HANDLING",
}};
// The campaign chunk whose 24 m square contains a world-space point, or -1.
inline int campaignChunkAt(Vec2 global){
 for(int i=0;i<CampaignChunkCount;++i){auto o=CampaignChunks[size_t(i)].origin;
  if(global.x>=o.x&&global.x<o.x+24&&global.y>=o.y&&global.y<o.y+24)return i;}
 return -1;
}
// Preserve the original 4 x 3 chunk IDs for old saves. Three new eastern
// chunks extend the same stitched world into a 120 x 72 m coastline.
inline constexpr std::array<ChunkDefinition,AshfallChunkCount> AshfallChunks{{
    {{0,0},{3.5f,4.5f},0,Environment::Outdoor},
    {{24,0},{12.f,12.f},0,Environment::Outdoor},
    {{48,0},{12.f,12.f},0,Environment::Outdoor},
    {{72,0},{12.f,12.f},0,Environment::Outdoor},
    {{0,24},{12.f,12.f},0,Environment::Outdoor},
    {{24,24},{12.f,12.f},0,Environment::Outdoor},
    {{48,24},{12.f,12.f},0,Environment::Outdoor},
    {{72,24},{12.f,12.f},0,Environment::Outdoor},
    {{0,48},{12.f,12.f},0,Environment::Outdoor},
    {{24,48},{12.f,12.f},0,Environment::Outdoor},
    {{48,48},{12.f,12.f},0,Environment::Outdoor},
    {{72,48},{12.f,12.f},0,Environment::Outdoor},
    {{96,0},{3.5f,12.f},0,Environment::Outdoor},
    {{96,24},{3.5f,12.f},0,Environment::Outdoor},
    {{96,48},{3.5f,12.f},0,Environment::Outdoor}
}};
inline constexpr int worldChunkCount(WorldId world){return world==WorldId::Campaign?CampaignChunkCount:world==WorldId::Ashfall?AshfallChunkCount:0;}
// noinline on purpose. Let the link-time optimiser fold the whole table into a loop over people and it falls over (C1001),
// in a different file every time the table grows. We have met it three times now.
__declspec(noinline) inline const ChunkDefinition& chunkDefinition(WorldId world,int chunk){
    if(world==WorldId::Campaign)return CampaignChunks.at(std::size_t(chunk));
    if(world==WorldId::Ashfall)return AshfallChunks.at(std::size_t(chunk));
    throw std::out_of_range("Custom worlds use runtime chunk definitions");
}
}
