// SPDX-License-Identifier: MIT
#pragma once
// Topology-only Vulkan VkImage sharing contract for new PRIVATE F7 clones.
// This never changes DXVK's existing images or grants an FFX submission.
// Concurrent sharing removes queue-family ownership transfers ONLY; the
// producer and native Layer still need real execution/memory ordering,
// proof of final use, image layout and an exact Acquire source window.
#include "fsr_c03_consumer_family_gate.h"
#include <array>
#include <cstdint>

namespace ldgf_c03_queue_sharing {
enum class Decision : std::uint8_t {
 MissingLayer, InvalidConsumer, WrongDevice, InvalidQueueCount,
 FamilyOutOfBounds, Accepted
};
struct Plan {
 Decision decision=Decision::MissingLayer;
 std::uint64_t device=0;
 std::uint32_t producerFamily=UINT32_MAX;
 std::array<std::uint32_t,3> families{};
 std::uint32_t count=0;
 constexpr bool valid()const noexcept{
  return decision==Decision::Accepted&&device&&producerFamily!=UINT32_MAX&&
         count>=1&&count<=families.size()&&families[0]==producerFamily;
 }
 constexpr bool concurrent()const noexcept{return valid()&&count>1;}
 constexpr bool includes(std::uint32_t index)const noexcept{
  for(std::uint32_t i=0;i<count&&i<families.size();++i)
   if(families[i]==index)return true;
  return false;
 }
};
constexpr Plan derive(const ldgf_c03_consumer_family::Observation& observed,
                      std::uint64_t producerDevice,
                      std::uint32_t producerFamily,
                      std::uint32_t physicalQueueFamilyCount)noexcept{
 Plan plan{};
 const auto c=ldgf_c03_consumer_family::assess(
   observed,producerDevice,producerFamily);
 if(c==ldgf_c03_consumer_family::Decision::Missing){
  plan.decision=Decision::MissingLayer;return plan;
 }
 if(c==ldgf_c03_consumer_family::Decision::WrongDevice){
  plan.decision=Decision::WrongDevice;return plan;
 }
 if(c!=ldgf_c03_consumer_family::Decision::SameFamilyCandidate&&
    c!=ldgf_c03_consumer_family::Decision::ExplicitOwnershipTransferRequired){
  plan.decision=Decision::InvalidConsumer;return plan;
 }
 if(physicalQueueFamilyCount==0||physicalQueueFamilyCount>256){
  plan.decision=Decision::InvalidQueueCount;return plan;
 }
 if(producerFamily>=physicalQueueFamilyCount||
    observed.graphics>=physicalQueueFamilyCount||
    ((observed.flags&ldgf_c03_consumer_family::AsyncEnabled)&&
     observed.asyncCompute>=physicalQueueFamilyCount)){
  plan.decision=Decision::FamilyOutOfBounds;return plan;
 }
 plan.device=producerDevice;
 plan.producerFamily=producerFamily;
 plan.families[0]=producerFamily;plan.count=1;
 if(observed.graphics!=producerFamily)
  plan.families[plan.count++]=observed.graphics;
 if((observed.flags&ldgf_c03_consumer_family::AsyncEnabled)&&
    !plan.includes(observed.asyncCompute))
  plan.families[plan.count++]=observed.asyncCompute;
 plan.decision=Decision::Accepted;
 return plan;
}
static_assert(!Plan{}.valid(),"C03 native queue sharing needs actual Layer evidence");
} // namespace ldgf_c03_queue_sharing

namespace ldgf_c03_queue_sharing {
// A sharing set alone cannot detect a swap of graphics and compute roles.
inline bool stableRoles(const Plan& plan,const ldgf_c03_consumer_family::Observation& a,
                        const ldgf_c03_consumer_family::Observation& b)noexcept{
 if(!plan.valid()||!a.queried||!b.queried||a.device!=plan.device||b.device!=plan.device||
    a.graphics!=b.graphics||a.asyncCompute!=b.asyncCompute||
    a.flags!=ldgf_c03_consumer_family::AsyncEnabled||a.flags!=b.flags||
    !plan.includes(a.graphics)||!plan.includes(a.asyncCompute))return false;
 const auto valid=[&](const auto& c){
  using namespace ldgf_c03_consumer_family;
  const auto result=assess(c,plan.device,plan.producerFamily);
  return result==ldgf_c03_consumer_family::Decision::SameFamilyCandidate||
         result==ldgf_c03_consumer_family::Decision::ExplicitOwnershipTransferRequired;
 };
 return valid(a)&&valid(b);
}
}
