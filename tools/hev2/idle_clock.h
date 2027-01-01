// SPDX-License-Identifier: MIT
#pragma once
#include <chrono>
#include <cstdint>
namespace ldgf::hev2 {
// Same MSVC QPC time domain in the x64 driver and the test DLL.
inline uint64_t idleNs()noexcept{
 using namespace std::chrono;
 return uint64_t(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}
}
