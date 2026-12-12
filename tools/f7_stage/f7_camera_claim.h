// SPDX-License-Identifier: MIT
#pragma once
// Emit the Type-9 camera envelope for every admitted Type-8 F7 source
// in the continuous stream. Do not silently downgrade motion input
// after the first 24 source receipts. This is a bounded metadata-only
// policy; it creates no game draw, GPU copy, or FFX submission.
#include "../../integration/host_extension/f7_stage_witness.h"
#include <cstdint>
namespace ldgf_f7_camera_claim {
inline constexpr std::uint32_t LegacyCap=24u;
inline constexpr std::uint32_t ContinuousCap=ldgf_bridge::F7ContinuousCap;
inline constexpr std::uint32_t cap(bool continuous)noexcept{
 return continuous?ContinuousCap:LegacyCap;
}
inline constexpr bool allowedCap(std::uint32_t n)noexcept{
 return n==LegacyCap||n==ContinuousCap;
}
inline constexpr bool emit(std::uint32_t attempt,
                           std::uint32_t reportCap,
                           bool streamActive)noexcept{
 return streamActive&&allowedCap(reportCap)&&attempt<reportCap;
}
} // namespace ldgf_f7_camera_claim
