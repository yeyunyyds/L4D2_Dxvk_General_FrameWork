// SPDX-License-Identifier: MIT
#pragma once
// A drained F7 private native converter can rebase only to a NEW
// producer epoch or a strictly newer pair after source frame loss.
// Repeated or backward pairs must NEVER become eligible simply
// because there are no outstanding VkFences.
#include <cstdint>
namespace ldgf_f7_history {
constexpr bool rebase(std::uint32_t priorGeneration,
                      std::uint32_t priorEpoch,
                      std::uint64_t priorNewSerial,
                      std::uint32_t nextGeneration,
                      std::uint32_t nextEpoch,
                      std::uint64_t nextOldSerial,
                      std::uint64_t nextNewSerial,
                      bool allGpuConsumersRetired)noexcept{
 if(!allGpuConsumersRetired||!priorGeneration||!priorEpoch||
    !priorNewSerial||!nextGeneration||!nextEpoch||!nextOldSerial||
    !nextNewSerial||nextOldSerial==UINT64_MAX||
    nextNewSerial!=nextOldSerial+1u||
    nextGeneration!=priorGeneration)return false;
 return nextEpoch!=priorEpoch || nextOldSerial>priorNewSerial;
}
} // namespace ldgf_f7_history
