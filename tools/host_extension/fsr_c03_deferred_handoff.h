// SPDX-License-Identifier: MIT
#pragma once
// Bounded cross-Present retention for real Host x64 D3D9/Vulkan sources.
// This is an ownership scheduling rule, NOT a HUD or FSR3 frame proof.
#include <cstdint>
namespace ldgf_c03_deferred {
inline constexpr std::uint64_t ShadowHoldSerials=2;
constexpr bool retainShadow(std::uint32_t sourceGeneration,
                            std::uint32_t activeGeneration,
                            std::uint32_t sourceEpoch,
                            std::uint32_t newestEpoch,
                            std::uint64_t sourceSerial,
                            std::uint64_t newestSerial,
                            bool exactSceneStillLive) noexcept {
 return exactSceneStillLive&&sourceGeneration&&
   sourceGeneration==activeGeneration&&sourceEpoch&&
   sourceEpoch==newestEpoch&&sourceSerial&&
   newestSerial>=sourceSerial&&
   newestSerial-sourceSerial<ShadowHoldSerials;
}
} // namespace ldgf_c03_deferred
