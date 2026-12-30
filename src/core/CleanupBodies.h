#pragma once
#include <array>
namespace retro {
// The direct-Mixamo Cleanup bodies (cleanupActorBody): 0-5 the squad roles,
// 6 the company Investigator, 7 the Incinerator, 8 the riot guard (both tools/BakeIncinerator.py). Each is a bind OBJ, an RMA3 bank with layer
// joints and durations, body and head textures, and RMC2 arm calibration.
constexpr int kCleanupBodies=9;
struct CleanupBodyResources {int mesh,animation;std::array<int,2> textures;int skin;};
constexpr CleanupBodyResources cleanupBodyResources(int body){
 // The Investigator's single atlas covers the coat, hat and mask alike.
 return body<6?CleanupBodyResources{303+body*5,304+body*5,{305+body*5,306+body*5},340+body}:body==6?CleanupBodyResources{2200,2201,{2202,2202},2203}:body==7?CleanupBodyResources{7323,7324,{7325,7325},7326}:CleanupBodyResources{7330,7331,{7332,7332},7333};
}
}
