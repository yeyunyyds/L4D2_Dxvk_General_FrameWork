// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
#include <vulkan/vulkan.h>
namespace ldgf::core {
// One serialized queue owner. Only usable by a backend which owns WSI.
// Not callable through HEV2 presentOnce. Never retry with a consumed signal.
class Presenter {
 Window window;
 VkDevice device{};
 VkSwapchainKHR swapchain{};
 U64 owner{},generation{};
 unsigned images{},width{},height{};
public:
 Presenter(U64 ownerId,VkDevice d,VkSwapchainKHR sc,U64 gen,unsigned count,unsigned w,unsigned h)
 :device(d),swapchain(sc),owner(ownerId),generation(gen),images(count),width(w),height(h){}
 Presenter(const Presenter&)=delete;
 Presenter& operator=(const Presenter&)=delete;
 bool acquired(U64 frame,U64 acquire,unsigned index,Target& result) noexcept{
  if(index>=images)return false;
  Target t{owner,(U64)device,(U64)swapchain,generation,frame,acquire,index,width,height};
  if(!window.begin(t))return false;
  result=t;return true;
 }
 void retire()noexcept{window.quarantine();}
 struct Receipt {bool attempted=false;VkResult result=VK_NOT_READY;};
 Receipt present(const Target& target,VkQueue queue,VkSemaphore wait,PFN_vkQueuePresentKHR fn)noexcept{
  if(!queue||!wait||!fn||!window.claim(target))return {};
  VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
  p.waitSemaphoreCount=1;p.pWaitSemaphores=&wait;
  p.swapchainCount=1;p.pSwapchains=&swapchain;p.pImageIndices=&target.index;
  auto r=fn(queue,&p);
  if(r!=VK_SUCCESS)retire();
  return {true,r};
 }
};
}
