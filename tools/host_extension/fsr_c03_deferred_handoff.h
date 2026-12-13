// SPDX-License-Identifier: MIT
#pragma once
// Bounded cross-Present retention for real Host x64 D3D9/Vulkan sources.
// This is an ownership scheduling rule, NOT a HUD or FSR3 frame proof.
#include <cstdint>
namespace ldgf_c03_deferred {
inline constexpr std::uint64_t ShadowHoldSerials=2;

// A live frame stream may restart its serial after an epoch change.
// Only an authoritative currently observed generation+epoch may advance
// admission; older arrivals are refused rather than mistaken for fresh.
// Native cross-input identity: real F7 GPU source and real C03 color
// must reference the exact SAME source BeforePresent and Layer Acquire.
struct WindowIdentity {
 std::uint32_t hostGeneration=0,epoch=0,beforeUid=0;
 std::uint64_t serial=0,nativeFrame=0,nativeAcquire=0,swapchain=0;
 bool exact=false;
};
constexpr bool sameWindow(const WindowIdentity& a,
                          const WindowIdentity& b)noexcept{
 return a.exact&&b.exact&&a.hostGeneration&&a.epoch&&a.beforeUid&&
   a.serial&&a.nativeFrame&&a.nativeAcquire&&a.swapchain&&
   a.hostGeneration==b.hostGeneration&&a.epoch==b.epoch&&
   a.beforeUid==b.beforeUid&&a.serial==b.serial&&
   a.nativeFrame==b.nativeFrame&&
   a.nativeAcquire==b.nativeAcquire&&a.swapchain==b.swapchain;
}
struct SourceWatermark {
 std::uint32_t generation=0,epoch=0;
 std::uint64_t serial=0;
 constexpr bool canClaim(std::uint32_t gen,std::uint32_t ep,
                         std::uint64_t nextSerial,
                         std::uint32_t activeGen,
                         std::uint32_t activeEpoch)const noexcept{
  return gen&&ep&&nextSerial&&gen==activeGen&&ep==activeEpoch&&
     ((generation!=gen||epoch!=ep)||nextSerial>serial);
 }
 constexpr bool claim(std::uint32_t gen,std::uint32_t ep,
                      std::uint64_t nextSerial,
                      std::uint32_t activeGen,
                      std::uint32_t activeEpoch)noexcept{
  if(!canClaim(gen,ep,nextSerial,activeGen,activeEpoch))return false;
  generation=gen;epoch=ep;serial=nextSerial;return true;
 }
 constexpr void reset()noexcept{
  generation=epoch=0;serial=0;
 }
};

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
