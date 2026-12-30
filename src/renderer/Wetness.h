#pragma once
// Where a map is wet. A floor is dry unless something wets it: the edges round its WATER, the floor
// under drips and spray and round steam leaks (EMITTER kinds 6, 7, 2, a plume indoors; steam
// HAZARDs), floor drains (med_floor_drain fixtures), authored WET patches, and outdoors the open sky
// when it rains. The map's wetness value (World::wetness) scales all of that: a damp map has bigger,
// wetter patches and seeps along the foot of its walls; it never coats a whole floor.
//
// The mask is baked with the map's light probes (LightProbes.h ProbeBake), over the probes' 24 x 24 m
// at a quarter metre: r the floor's wetness, g where puddles gather (low spots, drains, a pool's
// splash), b wet streaks down a wall under a source, a the height of the floor the wet lies on (in
// tenths of a metre above the volume's origin), so a deck, a table or a crate over a wet floor stays
// dry. scene.frag reads it per pixel (GpuRenderer's wetness atlas, the probe volume's slot), the CPU
// rasteriser per vertex.
#include "world/World.h"
#include <array>
#include <cstdint>
#include <vector>

namespace retro {
struct WetnessMask {
 static constexpr int Size=96;static constexpr float Texel=.25f;
 float originZ=0;
 // 0xAABBGGRR per texel, row y then column x, map-local metres (x+.5) * Texel.
 std::vector<std::uint32_t> texels;
 bool empty()const{return texels.empty();}
 // Bilinear, as the shader samples it: wet, puddle, streak (0-1) and the floor's height (metres).
 std::array<float,4> at(float x,float y)const;
 // The wetness a floor at height z here takes (0 dry): its wet where z is the mask's floor.
 float floorWet(float x,float y,float z)const;
};
// The outline of the films of water lying on a map's floor (World.h waterFilm). They have no shape of their own:
// every film at one level is laid into one field with the pools it meets, walls and kerbs standing out of the water
// count as inside it, and the field, blurred, is cut along one ragged waterline. Patches side by side or overlapping
// are one body, a film running into a pool makes its shore, and water against a wall or a built edge lies flush.
// inside > 0 is water; values are at (x0 + (i + .5) * Cell, y0 + (j + .5) * Cell), map-local metres.
struct FilmShape {
 static constexpr float Cell=.08f;
 float surface=0,x0=0,y0=0,murk=0;int width=0,height=0;
 std::vector<float> inside;
 float at(float x,float y)const;   // bilinear; dry (-1) outside the field
};
std::vector<FilmShape> shapeFilms(const World& world);
WetnessMask bakeWetness(const World& world,float originZ);
// What its floors remember (WEAR records, and the dust and foot polish every room has), on the same squares:
// r dust, g polish, b oil, a decay. The GPU draws it; the CPU rasteriser has enough to do.
std::vector<std::uint32_t> bakeWear(const World& world);
// Four RGBA layers per volume, 16 heights over the same span as the light probes.
// Keep hanging and climbing plants separate from water streaks and floor wear.
inline constexpr int GrowthSlices=4;
std::vector<std::uint32_t> bakeWallGrowth(const World&,const std::vector<std::uint32_t>& wear,float originZ,float span);
// What the plants have done to the floor they came up through: r how far it is cracked and lifted, g how far it is gone
// and down to soil. Made from the plants themselves, so it goes where they go; only where there is decay (WEAR kind 3),
// or every potted fern in the campaign would be in a crater.
std::vector<std::uint32_t> bakeRoots(const World&,const std::vector<std::uint32_t>& wear);
// What has been painted on by hand (WEAR kinds 4-7, and any with heights). floor: r cracks, g dirt, b rust, a damp, one
// layer. walls: the same at WeatherLevels heights, then r worn, g oil and (on floors upstairs) b dust and a moss at the same
// heights; read just off the face, so the two sides of a wall keep their own dirt. Empty where nobody painted, and the
// shader skips it. The heights run from `low` to `high`, whole metres round what was painted: they used to run from the
// bottom of the room to the top of it, which in a tall one put the brush's strokes two thirds of a metre apart.
inline constexpr int WeatherLevels=32;
struct WeatherMasks {std::vector<std::uint32_t> floor,walls;int flags=0;float low=0,high=0; // flags: 1 floor, 2 walls, 4 the second set of heights
 // Both ends in one float: a probe volume has one to spare. Whole metres, so 12 bits each go a long way.
 float packed()const{return float((int(low)+2048)*4096+(int(high)+2048));}
 void refit(float lo,float hi);};   // the same marks at other heights, for the Builder's live painting
WeatherMasks bakeWeather(const World&,float originZ,float span);
// Layers of the wet atlas a map takes: wet, wear, its wall growth, its roots, its weather. scene.frag counts on the 72.
inline constexpr int GroundLayers=2+GrowthSlices+1+1+2*WeatherLevels;
static_assert(GroundLayers==72,"scene.frag divides by this");
// All of it. A few milliseconds, where the light takes the best part of a second.
struct GroundMasks {WetnessMask wet;std::vector<std::uint32_t> wear,wallGrowth,roots;WeatherMasks weather;std::uint64_t stamp=0;};
GroundMasks bakeGround(const World&,float originZ,float span);
// The Builder's live painting: what is on screen creeps toward what was painted. The middle of a dab gets there first and
// the rest follows, a texel at its own pace, so a crack runs, dirt gathers and a stain spreads. Wiping is quicker, as in
// life. True while anything moved. The game never calls this: a map is loaded as it was left.
bool growToward(std::vector<std::uint32_t>& shown,const std::vector<std::uint32_t>& target,float dt);
// Seconds, for that and for sprouting plants. A test sets it (0 or more) and holds time in its hand.
double& livePaintTime();
double livePaintClock();
// Rain on what sees the sky, outdoors (0 indoors): the map's wetness, or rainOverride when the lab
// sets one (0 dry, 1 pouring).
inline float& rainOverride(){static float v=-1;return v;}
float outdoorRain(const World& world);
}
