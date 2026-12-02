#pragma once
// A body as another machine in the match has it while someone drags it: its sections (Carcass::Follow).
#include "../core/Math.h"
#include <array>
#include <cstdint>
#include <vector>
namespace retro {
struct NetBodyPose {int level=0;bool creature=false;std::uint64_t slot=0;std::uint32_t serial=0;bool asleep=false;Point3 centre{};std::vector<std::array<float,10>> sections;};
}
