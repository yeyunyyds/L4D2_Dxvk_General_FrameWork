// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Capability receipt for the LDGF two-plugin architecture.
// Bits must be asserted by the component that actually verified them;
// receiving a typed message or a COM/DXVK pointer does not prove GPU ownership.
namespace ldgf::runtime {
enum Capability : uint32_t {
  ProducerLoaded=1u<<0, HostLoaded=1u<<1,
  OrderedMessages=1u<<2, VerifiedInstancePose=1u<<3,
  NativeWorldPhase=1u<<4, GeometryRevisionOwned=1u<<5,
  RenderDepthAligned=1u<<6, VkDeviceQueueLease=1u<<7,
  AsyncLifetimeRetained=1u<<8, PresenterReady=1u<<9
};
constexpr uint32_t Transport=ProducerLoaded|HostLoaded|OrderedMessages;
constexpr uint32_t Motion=Transport|VerifiedInstancePose|NativeWorldPhase|
    GeometryRevisionOwned|RenderDepthAligned|VkDeviceQueueLease|AsyncLifetimeRetained;
constexpr uint32_t FrameGeneration=Motion|PresenterReady;
constexpr uint32_t RayTracingScene=Transport|VerifiedInstancePose|NativeWorldPhase|
    GeometryRevisionOwned|VkDeviceQueueLease|AsyncLifetimeRetained;
struct Receipt {
  uint32_t version=1, verified=0;
  uint64_t device=0, generation=0, frame=0;
  // The Host must explicitly echo the producer packet sequence after receipt.
  // Local Bridge UID and independent Host counters are NOT interchangeable.
  uint64_t producerSequence=0, hostSequence=0;
};
enum class Consumer:uint8_t { Transport, Motion, FrameGeneration, RayTracingScene };
inline constexpr uint32_t required(Consumer consumer) noexcept {
  switch(consumer) {
    case Consumer::Transport:return Transport;
    case Consumer::Motion:return Motion;
    case Consumer::FrameGeneration:return FrameGeneration;
    case Consumer::RayTracingScene:return RayTracingScene;
  }
  return 0xffffffffu;
}
inline constexpr uint32_t missing(const Receipt& r,Consumer consumer) noexcept {
  uint32_t absent=required(consumer)&~r.verified;
  if(r.version!=1||!r.device||!r.generation||!r.frame)absent|=Transport;
  if(!r.producerSequence||!r.hostSequence||
     r.hostSequence!=r.producerSequence)absent|=OrderedMessages;
  return absent;
}
inline constexpr bool eligible(const Receipt& r,Consumer c) noexcept {
  return missing(r,c)==0;
}
} // namespace ldgf::runtime
