// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// A frame/pose receipt is evidence of transport, NOT of drawable geometry
// or owned Vulkan resources. This contract deliberately fails closed.
namespace ldgf::motion_admission {
enum Missing : uint32_t {
  NoAssociatedPose=1u<<0,
  NoTemporalPair=1u<<1,
  NoVerifiedNativeFrame=1u<<2,
  NoOwnedMeshRevision=1u<<3,
  NoValidBindSpace=1u<<4,
  NoWorldPassCoverage=1u<<5,
  NoVisibleDepth=1u<<6,
  NoVkQueueLease=1u<<7,
  NoGpuLifetime=1u<<8
};
struct Evidence {
  bool associatedPose=false, temporalPair=false, nativeFrame=false;
  bool meshRevision=false, bindSpace=false, worldCoverage=false;
  bool visibleDepth=false, queueLease=false, gpuLifetime=false;
};
inline constexpr uint32_t missing(const Evidence& e) noexcept {
  return (e.associatedPose?0u:NoAssociatedPose) |
    (e.temporalPair?0u:NoTemporalPair) |
    (e.nativeFrame?0u:NoVerifiedNativeFrame) |
    (e.meshRevision?0u:NoOwnedMeshRevision) |
    (e.bindSpace?0u:NoValidBindSpace) |
    (e.worldCoverage?0u:NoWorldPassCoverage) |
    (e.visibleDepth?0u:NoVisibleDepth) |
    (e.queueLease?0u:NoVkQueueLease) |
    (e.gpuLifetime?0u:NoGpuLifetime);
}
inline constexpr bool canRasterMotion(const Evidence& e) noexcept {
  return missing(e)==0;
}
} // namespace ldgf::motion_admission
