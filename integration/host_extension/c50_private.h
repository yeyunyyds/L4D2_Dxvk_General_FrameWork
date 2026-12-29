// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c50 {
// Never use a queue requested by DXVK or any of the four FG role queues.
// For compute-only families, the first three indices cover every possible
// Present, async and acquire choice, including subsequent swapchains.
constexpr bool spare(unsigned index,unsigned appCount,unsigned earlier,bool computeOnly,
                     bool assigned,bool reservedFlags) noexcept {
 return index!=UINT32_MAX&&index>=3&&index>=appCount&&earlier==3&&computeOnly&&!assigned&&!reservedFlags;
}
constexpr bool sample(std::uint64_t serial) noexcept {
 return serial==2||serial==5||serial==9||serial==122||
        (serial>=3072&&serial<=6656&&serial%512==0);
}
inline constexpr unsigned postType=0x4c443550;
}
