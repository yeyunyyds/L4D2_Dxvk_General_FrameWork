// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_display.h>
#include <atomic>
namespace ldgf::hev2 {
// One instance per provider, stable until both releases finish. Observation only.
// A successful queue call never proves scan-out or final GPU use.
struct Display {
 ldb::DisplayTracker tracker;
 std::atomic<unsigned> links{},calls{},ok{},miss{};
 using Observe=void(*)(const ldb::DisplayIdentity&);
 Observe observe=nullptr;
 static Display& self(void* p){return *static_cast<Display*>(p);}
 LdbWsiProviderV2 provider(){
  return {sizeof(LdbWsiProviderV2),2,this,
   [](void* p,PFN_vkCreateSwapchainKHR fn,VkDevice d,const VkSwapchainCreateInfoKHR* c,const VkAllocationCallbacks* a,VkSwapchainKHR* h){
    auto r=fn(d,c,a,h);
    if(r==VK_SUCCESS)self(p).tracker.created(*h);
    return r;
   },
   [](void* p,PFN_vkGetSwapchainImagesKHR fn,VkDevice d,VkSwapchainKHR h,uint32_t* n,VkImage* images){
    auto r=fn(d,h,n,images);
    if(images&&r==VK_SUCCESS)self(p).tracker.images(d,h,*n,images);
    return r;
   },
   [](void* p,PFN_vkAcquireNextImageKHR fn,VkDevice d,VkSwapchainKHR h,uint64_t t,VkSemaphore s,VkFence f,uint32_t* i){
    auto r=fn(d,h,t,s,f,i);
    if(r==VK_SUCCESS||r==VK_SUBOPTIMAL_KHR)self(p).tracker.acquired(h,*i);
    return r;
   },
   [](void* p,PFN_vkQueuePresentKHR fn,VkQueue q,const VkPresentInfoKHR* info){
    auto& o=self(p);
    for(unsigned i=0;i<info->swapchainCount;++i){
     auto id=o.tracker.presenting(info->pSwapchains[i],info->pImageIndices[i]);
     if(!id.acquireId||!id.source.outputFrameId)++o.miss;
     if(o.observe)o.observe(id);
    }
    ++o.calls;
    auto r=fn(q,info);
    if(r==VK_SUCCESS||r==VK_SUBOPTIMAL_KHR)++o.ok;
    return r;
   },
   [](void* p,PFN_vkDestroySwapchainKHR fn,VkDevice d,VkSwapchainKHR h,const VkAllocationCallbacks* a){
    self(p).tracker.retiring(h);fn(d,h,a);
   }};
 }
 LdbStagePassV2 finalPass(){
  return {{sizeof(LdbStagePassV2),5,this,
   [](void* p,const LdbPassFrameV2* f)->VkCommandBuffer{
    auto& o=self(p);
    if(f&&o.tracker.link(*reinterpret_cast<const LdbLinkedFrameV2*>(f)))++o.links;
    return VK_NULL_HANDLE;
   },[](void*,uint64_t,uint32_t){}},LDB_PASS_FINAL,0};
 }
};
}
