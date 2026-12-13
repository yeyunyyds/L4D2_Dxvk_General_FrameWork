// SPDX-License-Identifier: MIT
#pragma once
// Read-only Asteria V1 native consumer queue-family evidence.
// Same family is merely a topology candidate, NOT a Vulkan memory barrier,
// GPU completion fence, live Layer submission or FSR3 output authorization.
#include <cstdint>
namespace ldgf_c03_consumer_family {
enum class Decision : std::uint8_t {
 Missing, InvalidAbi, WrongDevice, InvalidFamilies,
 ExplicitOwnershipTransferRequired, SameFamilyCandidate
};
struct Observation {
 std::uint32_t size=0,version=0;
 std::uint64_t device=0;
 std::uint32_t graphics=UINT32_MAX,asyncCompute=UINT32_MAX,flags=0,reserved=0;
 bool queried=false;
};
inline constexpr std::uint32_t ConsumerVersion=1,AsyncEnabled=1;
inline constexpr std::uint32_t ConsumerAbiBytes=32;
constexpr Decision assess(const Observation& c,std::uint64_t producerDevice,
                          std::uint32_t producerFamily)noexcept{
 if(!c.queried)return Decision::Missing;
 if(c.size!=ConsumerAbiBytes||c.version!=ConsumerVersion||
    c.reserved||(c.flags&~AsyncEnabled))
  return Decision::InvalidAbi;
 if(!producerDevice||c.device!=producerDevice)return Decision::WrongDevice;
 if(producerFamily==UINT32_MAX||c.graphics==UINT32_MAX||
    ((c.flags&AsyncEnabled)&&c.asyncCompute==UINT32_MAX))
  return Decision::InvalidFamilies;
 // This Layer can consume source on the graphics/UI queue AND on async
 // compute. A mismatch on either side needs real Vulkan ownership logic;
 // merely knowing that the device or swapchain matches is not enough.
 if(producerFamily!=c.graphics||
    ((c.flags&AsyncEnabled)&&producerFamily!=c.asyncCompute))
  return Decision::ExplicitOwnershipTransferRequired;
 return Decision::SameFamilyCandidate;
}
} // namespace ldgf_c03_consumer_family
