// SPDX-License-Identifier: MIT
#pragma once
// Ownership of a pending Vulkan command graph includes every image read by
// that command, not merely the converter's private output and fence.
namespace ldgf_fsr_retire {
struct Pending {
 bool converter=false,sceneCurrent=false,scenePrevious=false;
 bool presentCurrent=false,presentPrevious=false;
};
constexpr bool quarantine(const Pending& p) noexcept {
 return p.converter||p.sceneCurrent||p.scenePrevious||
        p.presentCurrent||p.presentPrevious;
}
} // namespace ldgf_fsr_retire
