// SPDX-License-Identifier: MIT
#pragma once
// A real native Vulkan queue-side execution/memory dependency prototype.
//
// Every GPU consumer lane gets its OWN binary producer-ready semaphore and
// its OWN read-done semaphore. One final VkQueueSubmit waits on ALL read-done
// semaphores and signals a dedicated fence. A single binary semaphore MUST
// NOT be consumed twice (graphics + async compute).
//
// This is reusable native code for exact ticket-scoped GPU ownership, but
// is NOT hooked into Asteria's actual FFX internal queue submits yet.
// The caller MUST supply genuine Layer queues, hold their external Vulkan
// submission locks, and submit actual final shader reads before treating
// the fence as a presenter lifetime receipt. No generated Present.
#include <vulkan/vulkan.h>
#include "fsr_c03_queue_sharing_plan.h"
#include "fsr_c03_exact_ticket_contract.h"
#include <array>
#include <cstdint>
#include <stdexcept>

namespace ldgf_asteria_queue_fence {
inline void require(bool ok,const char* why){
 if(!ok)throw std::runtime_error(why);
}
struct QueueLane {
 VkQueue queue=VK_NULL_HANDLE;
 std::uint32_t family=UINT32_MAX;
};
struct Dispatch {
 PFN_vkCreateSemaphore createSemaphore{};
 PFN_vkDestroySemaphore destroySemaphore{};
 PFN_vkCreateFence createFence{};
 PFN_vkDestroyFence destroyFence{};
 PFN_vkGetFenceStatus fenceStatus{};
 PFN_vkQueueSubmit queueSubmit{};
 bool valid()const noexcept{
  return createSemaphore&&destroySemaphore&&createFence&&destroyFence&&
         fenceStatus&&queueSubmit;
 }
 static Dispatch load(VkDevice device,PFN_vkGetDeviceProcAddr get){
  require(device&&get,"missing real Vulkan device dispatch");
  Dispatch f{};
#define LDGF_GET(field,symbol) f.field=reinterpret_cast<PFN_##symbol>(get(device,#symbol))
  LDGF_GET(createSemaphore,vkCreateSemaphore);
  LDGF_GET(destroySemaphore,vkDestroySemaphore);
  LDGF_GET(createFence,vkCreateFence);
  LDGF_GET(destroyFence,vkDestroyFence);
  LDGF_GET(fenceStatus,vkGetFenceStatus);
  LDGF_GET(queueSubmit,vkQueueSubmit);
#undef LDGF_GET
  require(f.valid(),"missing Vulkan queue synchronization entrypoints");
  return f;
 }
};
enum class Stage : std::uint8_t {
 Empty,Armed,CopyQueued,ConsumersQueued,FinalQueued,Completed,Quarantined
};
class Fanout {
 VkDevice device_=VK_NULL_HANDLE;
 Dispatch f_{};
 VkQueue producer_=VK_NULL_HANDLE;
 QueueLane lanes_[2]{};
 ldgf_asteria_v2::Ticket exact_{};
 std::array<VkSemaphore,2> ready_{},done_{};
 VkFence copyFence_=VK_NULL_HANDLE,lastFence_=VK_NULL_HANDLE;
 std::uint32_t count_=0,readerMask_=0;
 Stage stage_=Stage::Empty;
 bool matches(const ldgf_asteria_v2::Ticket& t)const noexcept{
  return ldgf_c03_exact_ticket::equalIdentity(exact_,t);
 }
 void destroySafe()noexcept {
  if(!device_||!f_.valid())return;
  if(copyFence_)f_.destroyFence(device_,copyFence_,nullptr);
  if(lastFence_)f_.destroyFence(device_,lastFence_,nullptr);
  for(unsigned i=0;i<2;++i){
   if(ready_[i])f_.destroySemaphore(device_,ready_[i],nullptr);
   if(done_[i])f_.destroySemaphore(device_,done_[i],nullptr);
  }
  copyFence_=lastFence_=VK_NULL_HANDLE;
  ready_={};done_={};
 }
public:
 Fanout()=default;
 Fanout(const Fanout&)=delete;
 Fanout& operator=(const Fanout&)=delete;
 ~Fanout(){
  // Unknown/outstanding GPU submissions MUST NOT have their semaphore
  // and fence handles destroyed. Intentional quarantine until VkDevice
  // teardown; the caller should retain the owner object on failure.
  if(stage_==Stage::Armed||stage_==Stage::Completed)destroySafe();
 }
 Stage stage()const noexcept{return stage_;}
 std::uint32_t consumerCount()const noexcept{return count_;}
 // 'exact' must be a real TicketObserver exact Acquire before Present.
 // The private clone VkImage sharing plan is checked, not inferred.
 void arm(VkDevice device,const Dispatch& dispatch,VkQueue producer,
          const ldgf_c03_queue_sharing::Plan& plan,
          const ldgf_c03_consumer_family::Observation& exactConsumer,
          const ldgf_asteria_v2::Ticket& exact,
          QueueLane graphics,QueueLane async,bool asyncEnabled){
  ldgf_live_handoff::NativeTicket native{};
  require(stage_==Stage::Empty&&device&&dispatch.valid()&&producer&&
   plan.valid()&&plan.device==std::uint64_t(
      reinterpret_cast<std::uintptr_t>(device))&&
   ldgf_asteria_v2::validateTicket(
      exact,exact.registration,plan.device,exact.swapchain,
      exact.generation,exact.frame,exact.width,exact.height,native)&&
   exactConsumer.queried&&
   exactConsumer.device==plan.device&&
   exactConsumer.graphics==graphics.family&&
   (bool(exactConsumer.flags&ldgf_c03_consumer_family::AsyncEnabled)==
      asyncEnabled)&&
   graphics.queue&&plan.includes(graphics.family)&&
   (!asyncEnabled||(async.queue&&
     exactConsumer.asyncCompute==async.family&&
     plan.includes(async.family))),
   "Asteria queue fanout needs exact Layer Acquire and native queue plan");
  device_=device;f_=dispatch;producer_=producer;exact_=exact;
  lanes_[0]=graphics;
  if(asyncEnabled)lanes_[1]=async;
  count_=asyncEnabled?2u:1u;
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  try{
   for(unsigned i=0;i<count_;++i){
    require(f_.createSemaphore(device_,&si,nullptr,&ready_[i])==VK_SUCCESS&&ready_[i],
       "Asteria producer-ready semaphore create failed");
    require(f_.createSemaphore(device_,&si,nullptr,&done_[i])==VK_SUCCESS&&done_[i],
       "Asteria consumer-done semaphore create failed");
   }
   require(f_.createFence(device_,&fi,nullptr,&copyFence_)==VK_SUCCESS&&copyFence_,
        "Asteria queue copy fence create failed");
   require(f_.createFence(device_,&fi,nullptr,&lastFence_)==VK_SUCCESS&&lastFence_,
        "Asteria queue last-use fence create failed");
  }catch(...){
   destroySafe();device_=VK_NULL_HANDLE;stage_=Stage::Empty;throw;
  }
  stage_=Stage::Armed;
 }
 VkFence producerCopyFence()const noexcept{
  return stage_==Stage::Armed?copyFence_:VK_NULL_HANDLE;
 }
 // This fence must be bound to the exact presenter Lease BEFORE the
 // final aggregation submit. A previously signaled unrelated fence is
 // never acceptable proof.
 VkFence finalUseFence()const noexcept{
  return stage_==Stage::Armed||stage_==Stage::CopyQueued||
         stage_==Stage::ConsumersQueued?lastFence_:VK_NULL_HANDLE;
 }
 bool submitCopy(VkCommandBuffer actualCloneCmd,
                 const ldgf_asteria_v2::Ticket& ticket)noexcept{
  if(stage_!=Stage::Armed||!actualCloneCmd||!matches(ticket))return false;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount=1;si.pCommandBuffers=&actualCloneCmd;
  si.signalSemaphoreCount=count_;si.pSignalSemaphores=ready_.data();
  const VkResult r=f_.queueSubmit(producer_,1,&si,copyFence_);
  if(r!=VK_SUCCESS){stage_=Stage::Quarantined;return false;}
  stage_=Stage::CopyQueued;return true;
 }
 bool submitRead(std::uint32_t lane,
                 const ldgf_asteria_v2::Ticket& ticket,
                 VkCommandBuffer actualConsumerReadCmd)noexcept{
  if((stage_!=Stage::CopyQueued&&stage_!=Stage::ConsumersQueued)||
     lane>=count_||(readerMask_&(1u<<lane))||
     !matches(ticket)||!actualConsumerReadCmd)return false;
  VkPipelineStageFlags stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.waitSemaphoreCount=1;si.pWaitSemaphores=&ready_[lane];
  si.pWaitDstStageMask=&stage;
  si.commandBufferCount=1;si.pCommandBuffers=&actualConsumerReadCmd;
  si.signalSemaphoreCount=1;si.pSignalSemaphores=&done_[lane];
  // No Vulkan QueueSubmit without its caller's external submission lock.
  // The queue must be the actual Layer graphics/async FFX consumer queue.
  const VkResult r=f_.queueSubmit(lanes_[lane].queue,1,&si,VK_NULL_HANDLE);
  if(r!=VK_SUCCESS){stage_=Stage::Quarantined;return false;}
  readerMask_|=1u<<lane;
  stage_=Stage::ConsumersQueued;return true;
 }
 bool submitFinalMarker(const ldgf_asteria_v2::Ticket& ticket)noexcept{
  if(stage_!=Stage::ConsumersQueued||!matches(ticket)||
     readerMask_!=((1u<<count_)-1u))return false;
  std::array<VkPipelineStageFlags,2> stages{
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.waitSemaphoreCount=count_;
  si.pWaitSemaphores=done_.data();
  si.pWaitDstStageMask=stages.data();
  // No commands: this queue-side fence covers all previously signaled
  // graphics and async GPU reads via the two binary semaphore waits.
  const VkResult r=f_.queueSubmit(producer_,1,&si,lastFence_);
  if(r!=VK_SUCCESS){stage_=Stage::Quarantined;return false;}
  stage_=Stage::FinalQueued;return true;
 }
 bool pollFinal()noexcept{
  if(stage_!=Stage::FinalQueued)return stage_==Stage::Completed;
  const VkResult r=f_.fenceStatus(device_,lastFence_);
  if(r==VK_SUCCESS){stage_=Stage::Completed;return true;}
  if(r!=VK_NOT_READY)stage_=Stage::Quarantined;
  return false;
 }
 bool retire()noexcept{
  if(stage_!=Stage::Completed)return false;
  destroySafe();device_=VK_NULL_HANDLE;stage_=Stage::Empty;
  readerMask_=count_=0;exact_={};
  return true;
 }
};
} // namespace ldgf_asteria_queue_fence
