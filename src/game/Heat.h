#pragma once
// Heat, fire and current by what a thing is made of (Heat.cpp).
//
// Nothing in here knows what a crate is. Every prop material says how much heat it soaks up, how readily it passes it on,
// at what temperature it catches, how long it burns and whether it carries current (WorldDefinition.h
// propMaterialTraits), and the rest follows from what touches what: a torn lead on a steel drum makes the drum live and
// whoever is leaning on it sorry; a burning crate cooks the drum beside it, and the drum lights the curtain on its far
// side; a bottle of water ends the discussion.
//
//  - Heat is kept in degrees over the room. It moves ten times a second between things that touch (the solver's own
//    shapes decide that, asleep or not), from flames into what stands in them, and off into the air.
//  - What reaches its material's `ignites` burns until its fuel is gone, and is then char: black, and brittle.
//  - Current starts at a torn live lead, or in a live hazard's box, and goes through everything that conducts and touches,
//    and through water: puddles and pools. The living it reaches are shocked, the dead twitch, and what burns may catch.
//  - People and creatures, alive or dead, catch when they are in flames for most of a second. The living run about in it,
//    lose their health to it and light what they blunder into; most go out by dying. The dead char.
//  - So does the player, but he is given a chance: a second and a half in it to catch, a few seconds of it, and water,
//    a bottle or patience to be rid of it.
//  - A wooden door (DOOR leaf 3, or burns=1) catches from what burns against it, and in a minute or so is a doorway.
//  - A curtain or a strap (CLOTH) burns bead by bead, up faster than across and across faster than down; a bead that is
//    gone lets go of its neighbours, so what hung from it falls, still alight, on whatever is underneath.
//  - Moving air (Smoke.cpp) leans flames over, and what is downwind of them catches first.
//  - Resonance drinks fire: near a crystal or a charged cell flames go violet, thin out and die, and once the stone has
//    had enough it hands the lot back as one arc to whoever is nearest. Do not put your fire out with it.
//  - A room where nothing is warm and nothing live is loose costs a glance at a flag.
//
// By hand, per prop (CLUTTER named fields): burns=0|1, conducts=0|1, alight=1 (burning when the map opens). A CLOTH takes
// burns and alight, a DOOR that swings burns and alight, a CREATURE burns.
#include "../core/Math.h"
#include <vector>
namespace retro::heat {
// One prop's (Clutter::heat). Saved in the "heat" section when there is anything to say.
struct State {
 float over=0;        // degrees over the room (C)
 float burnt=0;       // how much of its fuel is gone, 0..1 (1: char)
 float age=0;         // seconds it has been burning this time (the flames grow over the first few)
 bool alight=false;
 float wet=0;         // water on it, 1 soaked (it must dry before it will catch)
 bool live=false;     // current in it now (not saved: found again)
 bool cold()const{return over<=0&&burnt<=0&&!alight;}
};
// Whose skin: somebody of the map's or a guard (Game::npcActors), a figure on the map's own track, a creature.
enum class Flesh {Person,Figure,Creature,Player};   // Player: by number, 0 this one
// What of a fire there is to see: flames; steam (one put out, or water on hot metal); smoke alone (smouldering, a dead one).
enum class Kind {Flame,Steam,Smoke};
// Something burning, as the picture, the light and the sound want it (Game::fires): the middle of its base, in its
// map's own coordinates, half as wide and as tall as its flames, 0..1 how well it is going.
struct Fire {Point3 at{};float skirt=0;   // skirt: how far up and down `at` its sides burn too
 float half=.2f,tall=.4f,strength=1,since=0;unsigned seed=1;int level=0;Kind kind=Kind::Flame;float until=1e30f;
 Vec2 lean{};float drained=0;   // which way the air pushes its tops (metres); how much of it resonance has drunk, 0..1 (violet)
 bool home=false;};              // the map said this was burning: nobody who works here is surprised by it
// What a fire has done to one map, as a match's guests are told it (Game::heatTold, Game::hearHeat). They run none of this.
struct Told {
 struct Prop {unsigned id=0;float over=0,burnt=0;bool alight=false,live=false,wet=false;};
 struct Skin {int kind=0,index=0;float burnt=0;bool alight=false;};
 struct Rag {int index=0;std::vector<float> burnt;};
 struct Door {int index=0;float burnt=0;bool alight=false,gone=false;};
 std::vector<Prop> props;std::vector<Skin> skins;std::vector<Rag> rags;std::vector<Door> doors;
};
}
