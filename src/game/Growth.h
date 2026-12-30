#pragma once
// What grows out of the walls here: what counts as one, when it is dead, and what is inside it.
//
// Fire kills it where it stands: it shrivels, blackens and stops moving, and what is left goes to ash at the next knock. A blast
// close to does not leave that much. No new state for any of it: dead is Clutter::heat.burnt at 1, which is saved and told to a
// match's guests already, and burst is a prop broken like any other.
#include "Game.h"
#include "../world/ModelIds.h"
namespace retro::growth {
constexpr float Direct=1.75f,Reach=4;   // metres from a blast (and half its own width): near enough to burst it, and to cook it
inline bool is(const Clutter& c){return c.model>=0&&c.traits&&c.traits->burns>0&&c.traits->anchored>0&&c.material()==PropMaterial::Organic;}
inline bool dead(const Clutter& c){return c.heat.burnt>=1;}
// A web has nothing in it to leave behind.
inline bool husk(const Clutter& c){return c.model!=model::cave_web_corner&&c.model!=model::hor_cobweb&&c.model!=model::hor_cobweb_wide;}
// Somebody in the creature list who bleeds the right colour: blue in the blue ones, the wasp's yellow in anything that glows or drips.
inline CreatureKind bleeds(const Clutter& c){
 if(c.model>=model::cave_fungus_bulbs&&c.model<=model::cave_fungus_spire)return CreatureKind::Brute;
 if(c.model==model::grow_slime_blob||c.model==model::grow_spore_pod||c.model==model::grow_angler_plant||c.model==model::cave_nest_pod)return CreatureKind::Wasp;
 return CreatureKind::Mutant;}
}
