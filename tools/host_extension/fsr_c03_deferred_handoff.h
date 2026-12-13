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

// Prefer retiring a completed owner from an older stream when a new
// F7 epoch restarts serial=1. Numeric serial alone is NOT a global
// chronology across epochs; keep same-epoch images whenever possible.
constexpr bool preferReusable(std::uint32_t activeGeneration,
                              std::uint32_t activeEpoch,
                              std::uint32_t candidateGeneration,
                              std::uint32_t candidateEpoch,
                              std::uint64_t candidateSerial,
                              std::uint32_t selectedGeneration,
                              std::uint32_t selectedEpoch,
                              std::uint64_t selectedSerial) noexcept {
 const bool candidateStale=candidateGeneration!=activeGeneration||
                           candidateEpoch!=activeEpoch;
 const bool selectedStale=selectedGeneration!=activeGeneration||
                          selectedEpoch!=activeEpoch;
 if(candidateStale!=selectedStale)return candidateStale;
 if(candidateGeneration!=selectedGeneration)
  return candidateGeneration<selectedGeneration;
 if(candidateEpoch!=selectedEpoch)return candidateEpoch<selectedEpoch;
 return candidateSerial<selectedSerial;
}

// A native Vulkan converter can accept a fresh producer epoch only
// after ALL old-epoch GPU outputs and their consumers have retired.
// Merely resetting serial while a VkFence still owns old images is unsafe.
enum class ConverterEpoch : std::uint8_t {
 InvalidSource,Replay,WaitForDrain,Eligible
};
constexpr ConverterEpoch admitConverterEpoch(
 std::uint32_t previousGeneration,std::uint32_t previousEpoch,
 std::uint64_t previousSerial,
 std::uint32_t nextGeneration,std::uint32_t nextEpoch,
 std::uint64_t nextSerial,std::uint32_t occupiedGpuSlots)noexcept{
 if(!nextGeneration||!nextEpoch||!nextSerial)
  return ConverterEpoch::InvalidSource;
 if(!previousSerial)return ConverterEpoch::Eligible;
 // A new Host device generation must recreate the Vulkan converter
 // and prove its VkDevice/queue identity again.
 if(previousGeneration!=nextGeneration)
  return ConverterEpoch::InvalidSource;
 if(previousEpoch==nextEpoch)
  return nextSerial>previousSerial?ConverterEpoch::Eligible:
    ConverterEpoch::Replay;
 return occupiedGpuSlots?ConverterEpoch::WaitForDrain:
   ConverterEpoch::Eligible;
}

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
