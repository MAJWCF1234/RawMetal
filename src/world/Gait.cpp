#include "BipedWalker.h"
namespace retro::biped {
namespace {
// Written by the lab's gait-table, off the meshes themselves. Do not tidy it by hand: bake a clip, run it, paste.
constexpr Gait Gaits[]={
#include "GaitData.inc"
};
constexpr Stand Stands[]={
#include "StandData.inc"
};
}
const Gait* gaitOf(int body,int clip){for(const auto& g:Gaits)if(g.body==body&&g.clip==clip)return &g;return nullptr;}
const Stand* standOf(int body,int clip){for(const auto& s:Stands)if(s.body==body&&s.clip==clip)return &s;return nullptr;}
}
