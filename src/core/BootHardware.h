#pragma once
#include <algorithm>
#include <atomic>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace retro {
struct BootHardware {
 unsigned processors;
 unsigned long long totalMiB = 0, availableMiB = 0;
 unsigned workers() const {
  // Use smaller batches on memory-constrained systems to limit simultaneous atlas buffers.
  const bool tight = (totalMiB && totalMiB <= 4096) || (availableMiB && availableMiB < 2048);
  return std::clamp(processors, 1u, tight ? 2u : 16u);
 }
};
inline std::atomic_bool simulateWeakBoot{false};
inline const BootHardware& bootHardware() {
 static const BootHardware simulated{2,4096,1024};
 if(simulateWeakBoot.load(std::memory_order_relaxed))return simulated;
 static const BootHardware detected = [] {
  BootHardware result{std::thread::hardware_concurrency()};
#ifdef _WIN32
  MEMORYSTATUSEX memory{};
  memory.dwLength = sizeof(memory);
  if (GlobalMemoryStatusEx(&memory)) {
   result.totalMiB = memory.ullTotalPhys >> 20;
   result.availableMiB = memory.ullAvailPhys >> 20;
  }
#endif
  return result;
 }();
 return detected;
}
}
