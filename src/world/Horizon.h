#pragma once
// What lies past a map's edge (HORIZON records): land nobody can walk on, worked out from world
// position alone, so the strips two maps draw meet without a seam. It began as woods round one
// outdoor zone. A cave has a roof, a megastructure has towers and perhaps no ground at all, and the
// world beyond the gate is not going to have our trees, so all of that is the author's now.
#include "TerrainField.h"
namespace retro {
struct Horizon {
    static constexpr int Woods=-1,None=-2;  // ground: grass and leaf litter; nothing there at all
    static constexpr float Unset=-10000;
    std::string set;                        // set=: the name a MAP asks for (horizon=); empty, every outdoor map on the land
    float depth=0,spacing=6,rise=0;         // metres out, metres between models, metres it climbs (or falls) on the way
    std::vector<int> models;float sizeLow=.8f,sizeHigh=1.3f; // model_size=LOW,HIGH: a three metre rock is nothing at three hundred
    int ground=Woods;                       // ground=: a structure material
    float floor=0,rough=0;                  // floor=: its height where there is no TERRAIN; rough=: lumps, metres
    float roof=Unset;int roofMaterial=Woods; // roof=: a ceiling at this height, down to the ground at the far end
    float towerLow=0,towerHigh=0,towerSize=18;int towerMaterial=15; // towers=LOW,HIGH, tower_size=, tower_material=
    float gap=0;                            // gap=: nothing stands nearer than this, so a gulf is a gulf
    float lights=0;                         // lights=: 0 dark towers to 1 every floor working late
    bool operator==(const Horizon&)const=default;
    bool roofed()const{return roof>Unset;}
};
inline float horizonEase(float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}
// Nothing at the map's edge, the lot twelve metres out: the first step off the map must not be a step.
inline float horizonLumps(const Horizon& h,std::uint32_t seed,float x,float y,float away){
 if(h.rough<=0)return 0;
 return h.rough*std::min(1.f,away/12.f)*(.7f*terrainValueNoise(seed,x/19.f,y/19.f)+.3f*terrainValueNoise(seed+1,x/7.f,y/7.f));
}
// `away`: metres past the nearest map of this horizon.
inline float horizonFloor(const Horizon& h,const TerrainShape* land,float x,float y,float away){
 return (land?authoredTerrainHeight(*land,x,y):h.floor)+h.rise*horizonEase(away/std::max(1.f,h.depth*.6f))+horizonLumps(h,7919,x,y,away);
}
// The roof comes down to the ground before the strip ends, or a cave would have daylight at the back.
inline float horizonRoof(const Horizon& h,float floor,float x,float y,float away){
 const float shut=std::max(h.depth*.5f,h.depth-9.f),from=std::min(h.depth*.7f,shut-1.f);
 const float open=std::max(floor+.5f,h.roof+horizonLumps(h,104729,x,y,away));
 return open+(floor-.5f-open)*horizonEase((away-from)/std::max(1.f,shut-from));
}
}
