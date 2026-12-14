// SPDX-License-Identifier: MIT
#pragma once
// Exact-Acquire derived VkImage CREATE-TIME queue-family topology for
// private C03 RGBA8 UI. This is NOT source pixel or lifetime certification.
// VK_SHARING_MODE_CONCURRENT avoids ownership transfers across these
// families; real semaphore execution/memory ordering and GPU final-use
// leases remain mandatory before native V2 Submit.
#include "fsr_c03_queue_sharing_plan.h"
#include "fsr_c03_exact_ticket_contract.h"
#include <cstdint>
namespace ldgf_c03_native_ui_sharing {
using Plan=ldgf_c03_queue_sharing::Plan;
using Exact=ldgf_asteria_v2::ConsumerExact;
using Ticket=ldgf_asteria_v2::Ticket;
struct Topology {
 Plan plan{};
 Ticket acquired{};
 bool exactAcquired=false;
 constexpr bool present()const noexcept {
  return exactAcquired||plan.device||plan.count;
 }
 bool validFor(std::uint64_t device,std::uint32_t producer)const noexcept {
  if(!exactAcquired||!plan.valid()||plan.device!=device||
     plan.producerFamily!=producer)return false;
  for(std::uint32_t i=0;i<plan.count;++i){
   if(plan.families[i]==UINT32_MAX)return false;
   for(std::uint32_t j=0;j<i;++j)
    if(plan.families[j]==plan.families[i])return false;
  }
  ldgf_live_handoff::NativeTicket real{};
  return ldgf_asteria_v2::validateTicket(
      acquired,acquired.registration,device,acquired.swapchain,
      acquired.generation,acquired.frame,acquired.width,acquired.height,
      real);
 }
};
// Only a real Layer exact-V2 consumer response paired with the same exact
// acquired ticket may determine image CREATE-TIME sharing families.
// Caller MUST requery the Layer in the current frame before any native
// Submit; this topology evidence alone never grants admission.
inline Topology derive(const Exact& consumer,const Ticket& acquired,
                       std::uint64_t device,std::uint32_t producer,
                       std::uint32_t physicalFamilyCount)noexcept{
 Topology out{};
 ldgf_live_handoff::NativeTicket real{};
 if(consumer.size!=sizeof(Exact)||consumer.version!=2u||
    consumer.reserved||
    consumer.flags!=ldgf_c03_consumer_family::AsyncEnabled||
    !ldgf_c03_exact_ticket::equalIdentity(consumer.ticket,acquired)||
    !ldgf_asteria_v2::validateTicket(
       acquired,acquired.registration,device,acquired.swapchain,
       acquired.generation,acquired.frame,acquired.width,acquired.height,
       real))return out;
 ldgf_c03_consumer_family::Observation observed{};
 observed.queried=true;
 observed.size=ldgf_c03_consumer_family::ConsumerAbiBytes;
 observed.version=ldgf_c03_consumer_family::ConsumerVersion;
 observed.device=device;
 observed.graphics=consumer.graphicsFamily;
 observed.asyncCompute=consumer.asyncComputeFamily;
 observed.flags=consumer.flags;
 out.plan=ldgf_c03_queue_sharing::derive(
    observed,device,producer,physicalFamilyCount);
 if(out.plan.valid()){
  out.acquired=acquired;
  out.exactAcquired=true;
 }
 return out;
}
} // namespace ldgf_c03_native_ui_sharing
