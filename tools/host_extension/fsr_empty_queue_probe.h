// SPDX-License-Identifier: MIT
#pragma once
// Deliberately empty Vulkan command buffer submitted on the DXVK queue.
// This proves queue lock, submit, fence, and retirement ONLY. No FSR shader,
// borrowed Vulkan image, resource transition, generated output or Present.
#include "depth_gpu.h"
#include "fsr_submit_lifecycle.h"
#include <windows.h>
#include <cstdio>
#include <stdexcept>
namespace ldgf_fsr_submit {
struct Result {
 bool recorded=false,submitted=false,fenceComplete=false,retired=false;
 char reason[192]{};
};
inline bool requested() noexcept {
 wchar_t value[3]{};
 DWORD n=GetEnvironmentVariableW(L"LDGF_HOST_FSR_SUBMISSION_PROBE",value,3);
 return n==1&&value[0]==L'1'&&value[1]==L'\0';
}
class EmptyQueueProbe {
 VkDevice device{};VkQueue queue{};
 ldgf_depth::Ref<ID3D9VkInteropDevice> interop;
 PFN_vkDestroyCommandPool destroyPool{};
 PFN_vkDestroyFence destroyFence{};
 PFN_vkQueueWaitIdle queueIdle{};
 VkCommandPool pool{};VkFence fence{};
 bool inFlight=false;
public:
 EmptyQueueProbe()=default;
 EmptyQueueProbe(const EmptyQueueProbe&)=delete;
 EmptyQueueProbe& operator=(const EmptyQueueProbe&)=delete;
 ~EmptyQueueProbe(){
  if(inFlight&&queueIdle&&interop.p){
   // Never retire resources after a timed-out fence without queue drain.
   interop->LockSubmissionQueue();
   const VkResult drained=queueIdle(queue);
   interop->ReleaseSubmissionQueue();
   if(drained!=VK_SUCCESS)return; // fail closed: leak handles, never free in-flight work
   inFlight=false;
  }
  if(fence&&destroyFence)destroyFence(device,fence,nullptr);
  if(pool&&destroyPool)destroyPool(device,pool,nullptr);
 }
 Result run(IDirect3DDevice9* d,VkDevice owner,VkPhysicalDevice physical,
            VkQueue expected,uint32_t expectedFamily) noexcept {
  Result r{};
  Lifecycle stages;
  try {
   ldgf_depth::require(d&&owner&&physical&&expected,
                       "empty submit missing device/queue");
   ldgf_depth::require(SUCCEEDED(d->QueryInterface(
       __uuidof(ID3D9VkInteropDevice),
       reinterpret_cast<void**>(interop.put())))&&interop.p,
       "empty submit DXVK interop unavailable");
   VkInstance instance{};VkPhysicalDevice p{};VkDevice native{};
   VkQueue q{};uint32_t family=0;
   interop->GetVulkanHandles(&instance,&p,&native);
   interop->GetSubmissionQueue(&q,nullptr,&family);
   ldgf_depth::require(instance&&native==owner&&p==physical&&
                       q==expected&&family==expectedFamily,
                       "empty submit DXVK queue/device mismatch");
   device=native;queue=q;
   HMODULE loader=GetModuleHandleW(L"vulkan-1.dll");
   auto gipa=loader?reinterpret_cast<PFN_vkGetInstanceProcAddr>(
       GetProcAddress(loader,"vkGetInstanceProcAddr")):nullptr;
   ldgf_depth::require(gipa!=nullptr,"empty submit Vulkan loader missing");
   auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
       gipa(instance,"vkGetDeviceProcAddr"));
   ldgf_depth::require(gdpa!=nullptr,"empty submit device dispatch missing");
#define SUB_FN(n) auto n=reinterpret_cast<PFN_##n>(gdpa(device,#n));ldgf_depth::require(n!=nullptr,#n)
   SUB_FN(vkCreateCommandPool);
   SUB_FN(vkAllocateCommandBuffers);
   SUB_FN(vkBeginCommandBuffer);
   SUB_FN(vkEndCommandBuffer);
   SUB_FN(vkCreateFence);
   SUB_FN(vkQueueSubmit);
   SUB_FN(vkWaitForFences);
#undef SUB_FN
   destroyPool=reinterpret_cast<PFN_vkDestroyCommandPool>(
       gdpa(device,"vkDestroyCommandPool"));
   destroyFence=reinterpret_cast<PFN_vkDestroyFence>(
       gdpa(device,"vkDestroyFence"));
   queueIdle=reinterpret_cast<PFN_vkQueueWaitIdle>(
       gdpa(device,"vkQueueWaitIdle"));
   ldgf_depth::require(destroyPool&&destroyFence&&queueIdle,
                       "empty submit cleanup functions missing");
   VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
   pi.queueFamilyIndex=family;
   ldgf_depth::check(vkCreateCommandPool(device,&pi,nullptr,&pool),
                     "empty submit create pool");
   VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
   ai.commandPool=pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
   ai.commandBufferCount=1;
   VkCommandBuffer cmd{};
   ldgf_depth::check(vkAllocateCommandBuffers(device,&ai,&cmd),
                     "empty submit allocate command");
   ldgf_depth::require(stages.begin(),"empty submit begin state");
   VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
   ldgf_depth::check(vkBeginCommandBuffer(cmd,&bi),"empty submit begin");
   ldgf_depth::check(vkEndCommandBuffer(cmd),"empty submit end");
   stages.end(true);r.recorded=true;
   VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   ldgf_depth::check(vkCreateFence(device,&fi,nullptr,&fence),
                     "empty submit create fence");
   VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   si.commandBufferCount=1;si.pCommandBuffers=&cmd;
   // The lock is held ONLY across Vulkan queue submit.
   // A driver may report failure after partially accepting work. Mark
   // uncertain in-flight *before* submit and drain before freeing a pool.
   inFlight=true;
   interop->LockSubmissionQueue();
   VkResult status=vkQueueSubmit(queue,1,&si,fence);
   interop->ReleaseSubmissionQueue();
   if(status!=VK_SUCCESS){
    stages.submit(false);
    throw std::runtime_error("empty submit vkQueueSubmit failed");
   }
   stages.submit(true);r.submitted=true;
   const VkResult waited=vkWaitForFences(device,1,&fence,VK_TRUE,5000000000ull);
   if(waited!=VK_SUCCESS){
    stages.fence(false);
    throw std::runtime_error("empty submit fence timeout/error");
   }
   inFlight=false;stages.fence(true);r.fenceComplete=true;
   r.retired=stages.reusable();
   std::snprintf(r.reason,sizeof(r.reason),"ok");
  }catch(const std::exception& e){
   std::snprintf(r.reason,sizeof(r.reason),"%s",e.what());
  }catch(...){
   std::snprintf(r.reason,sizeof(r.reason),"unknown");
  }
  return r;
 }
};
} // namespace ldgf_fsr_submit
