#pragma once
#include "../world/World.h"
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <vector>
#include <deque>
namespace retro {
// The minimap's floor plans. One per map you are near: what is wall, floor, furniture or water on the storey you stand
// on, every quarter of a metre, read from the same collision you walk on, so the map cannot disagree with your shins.
// A plan is nine thousand questions. In the window they are asked a slice a frame, nearest map first, and the plan you
// had stays up until the new one is whole; a still picture or a test asks them all at once.
class MinimapCache {
public:
 static constexpr int Side=World::Width*4;
 enum Cell:std::uint8_t{Nothing=0,Floor=1,Furniture=2,Water=3};
 struct Plan {int level=-1;const void* map=nullptr;std::uint64_t state=0,used=0;float height=0;bool ready=false;
  std::array<std::uint8_t,Side*Side> cells{};std::array<std::int8_t,Side*Side> rise{}; // rise: the floor there above (or below) `height`, in 10 cm
  std::uint8_t at(int x,int y)const{return x<0||y<0||x>=Side||y>=Side?std::uint8_t(Nothing):cells[size_t(y)*Side+x];}};
 struct Statistics {std::uint64_t queries=0,rebuilds=0;};
 inline static std::atomic<bool> enabled{true};  // off: every plan is made anew for each frame (the renderer's own check)
 inline static std::atomic<bool> sliced{false};  // the window turns this on
 static Statistics statistics(){return s_statistics;}
 static void resetStatistics(){s_statistics={};}
 void begin(){++m_frame;m_spent=0;}
 // The plan of `world` for feet at z; null until its first one is done.
 const Plan* plan(int level,const World& world,float z);
 static void sample(const World& world,float z,int row,Plan& plan);
 static bool test();
private:
 static std::uint64_t stateOf(const World& world);
 struct Entry {Plan shown,next;int row=-1;};
 std::deque<Entry> m_entries;   // a deque: whoever asked for map one still holds its plan while we make room for map nine. A vector moved house.
 std::uint64_t m_frame=0;double m_spent=0;
 inline static thread_local Statistics s_statistics{};
};
}
