// SPDX-License-Identifier: MIT
#pragma once
// F7 metadata camera receipt uses the EXACT same admitted producer
// serial as Type 8. The legacy 24-frame experiment stays finite;
// continuous mode has a fixed-size Host ledger, not a lifetime cap.
// A zero report limit means unlimited streaming (never zero payloads).
#include "../../integration/host_extension/f7_stage_witness.h"
#include <cstdint>
namespace ldgf_f7_camera_claim {
inline constexpr std::uint32_t LegacyCap=24u;
// Diagnostic checkpoint only; no longer a maximum session length.
inline constexpr std::uint32_t ContinuousCheckpoint=ldgf_bridge::F7ContinuousCap;
inline constexpr std::uint32_t Unbounded=0u;
inline constexpr std::uint32_t cap(bool continuous)noexcept{
 return continuous?Unbounded:LegacyCap;
}
inline constexpr bool allowedCap(std::uint32_t n)noexcept{
 return n==LegacyCap||n==Unbounded;
}
inline constexpr bool withinLimit(std::uint64_t attempt,
                                  std::uint32_t reportCap)noexcept{
 return allowedCap(reportCap)&&
   (reportCap==Unbounded||attempt<reportCap);
}
inline constexpr bool emit(std::uint64_t attempt,
                           std::uint32_t reportCap,
                           bool streamActive)noexcept{
 return streamActive&&withinLimit(attempt,reportCap);
}
} // namespace ldgf_f7_camera_claim
