// SPDX-License-Identifier: MIT
#pragma once
#include "c49_gpu.h"
namespace c50 {
// Both commands only sample the immutable C49 quartet. The signal is
// independent of all SDK waits. Its one consumer runs after original Present.
struct Dual {
 c49::Grid late{};
 VkSemaphore ready{};
 PFN_vkDestroySemaphore destroy=nullptr;
 bool sent=false,invalid=false;
 VkImage depth{},motion{};
 unsigned width=0,height=0;
 c42::Colors colors{};
 void init(PFN_vkGetDeviceProcAddr proc){
  if(!proc||!late.device||ready)throw 1;
  auto create=reinterpret_cast<PFN_vkCreateSemaphore>(proc(late.device,"vkCreateSemaphore"));
  destroy=reinterpret_cast<PFN_vkDestroySemaphore>(proc(late.device,"vkDestroySemaphore"));
  VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  if(!create||!destroy||create(late.device,&ci,nullptr,&ready)!=VK_SUCCESS)throw 1;
 }
 bool submit(c49::Grid& early,void(*lock)(void*),void(*unlock)(void*),void* ctx)noexcept{
  if(invalid||!ready||sent||!early.busy||early.uncertain||early.device!=late.device||
     !late.enqueue(late.queue,depth,motion,width,height,colors,lock,unlock,ctx,ready)){
   invalid=true;return false;
  }
  sent=true;return true;
 }
 unsigned badColor=0,badZ=0,badMotion=0;
 const float* pixels(const c49::Grid& g)const noexcept{
  return reinterpret_cast<const float*>(static_cast<const unsigned char*>(g.map)+g.bytes)+4*2560;
 }
 // No mapped data is inspected before both fences.
 bool finish(c49::Grid& early,const unsigned char* ref)noexcept{
  if(!sent||invalid||!early.busy||!late.busy)return false;
  for(auto* grid:{&early,&late}){
   auto r=grid->v.GetFenceStatus(grid->device,grid->fence);
   if(r==VK_NOT_READY)return false;
   if(r!=VK_SUCCESS){invalid=true;return false;}
  }
  if(!late.collect(ref)||!early.collect(ref)){invalid=true;return false;}
  badColor=badZ=badMotion=0;
  auto a=pixels(early),b=pixels(late);
  for(unsigned i=0;i<c48::probes;++i){
   badColor+=std::memcmp(a+4*i,b+4*i,16)!=0;
   const unsigned z=4*(c48::probes+i);
   badZ+=std::memcmp(a+z,b+z,4)!=0;
   badMotion+=std::memcmp(a+z+1,b+z+1,8)!=0;
  }
  sent=false;depth=motion={};colors={};return true;
 }
 void close()noexcept{
  if(sent||invalid||late.busy)return;
  if(ready)destroy(late.device,ready,nullptr);
  ready={};late.close();
 }
};
}
