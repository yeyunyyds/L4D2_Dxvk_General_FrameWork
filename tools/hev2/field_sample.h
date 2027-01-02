// SPDX-License-Identifier: MIT
#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "read.h"
#include <new>
#include <utility>

namespace ldgf::hev2 {
// Test integration only. The read is ordered by HEV2. Never retain source
// handles, call the queue or wait in an event. One outstanding pair at most.
struct FieldSample {
 ReadSlot slot;
 VkCommandPool pool{};
 VkCommandBuffer cmd{};
 VkBuffer dst{};
 VkDeviceMemory mem{};
 void* mapped{};
 uint32_t id{},family{};
 uint64_t gen{},render{},epoch{},serial{};
 bool ready{};
 PFN_vkDestroyCommandPool destroyPool{};
 PFN_vkDestroyBuffer destroyBuffer{};
 PFN_vkFreeMemory freeMemory{};
 PFN_vkUnmapMemory unmap{};
 PFN_vkBeginCommandBuffer begin{};
 PFN_vkEndCommandBuffer end{};
 PFN_vkResetCommandPool reset{};
 PFN_vkCmdPipelineBarrier barrier{};
 PFN_vkCmdCopyImageToBuffer copy{};
 bool init(const LDBGpuContext& c){
  if(!c.device||!c.instance||!c.physicalDevice||!c.getInstanceProcAddr)return false;
  auto d=(VkDevice)c.device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
#define GET145(name) auto name=reinterpret_cast<PFN_##name>(lookup((VkInstance)c.instance,#name));if(!name)return false
  GET145(vkDestroyCommandPool);GET145(vkDestroyBuffer);GET145(vkFreeMemory);GET145(vkUnmapMemory);
  GET145(vkCreateCommandPool);GET145(vkAllocateCommandBuffers);GET145(vkCreateBuffer);
  GET145(vkGetBufferMemoryRequirements);GET145(vkGetPhysicalDeviceMemoryProperties);
  GET145(vkAllocateMemory);GET145(vkBindBufferMemory);GET145(vkMapMemory);
  GET145(vkBeginCommandBuffer);GET145(vkEndCommandBuffer);GET145(vkResetCommandPool);
  GET145(vkCmdPipelineBarrier);GET145(vkCmdCopyImageToBuffer);
#undef GET145
  destroyPool=vkDestroyCommandPool;destroyBuffer=vkDestroyBuffer;freeMemory=vkFreeMemory;unmap=vkUnmapMemory;
  begin=vkBeginCommandBuffer;end=vkEndCommandBuffer;reset=vkResetCommandPool;
  barrier=vkCmdPipelineBarrier;copy=vkCmdCopyImageToBuffer;
  family=c.queueFamily;
  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.queueFamilyIndex=family;
  if(vkCreateCommandPool(d,&pi,nullptr,&pool)!=VK_SUCCESS)return false;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  if(vkAllocateCommandBuffers(d,&ai,&cmd)!=VK_SUCCESS)return false;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=16;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if(vkCreateBuffer(d,&bi,nullptr,&dst)!=VK_SUCCESS)return false;
  VkMemoryRequirements req{};vkGetBufferMemoryRequirements(d,dst,&req);
  VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties((VkPhysicalDevice)c.physicalDevice,&props);
  VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ma.allocationSize=req.size;
  constexpr auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  for(;ma.memoryTypeIndex<props.memoryTypeCount;++ma.memoryTypeIndex){
   auto i=ma.memoryTypeIndex;
   if((req.memoryTypeBits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags)break;
  }
  if(ma.memoryTypeIndex==props.memoryTypeCount||vkAllocateMemory(d,&ma,nullptr,&mem)!=VK_SUCCESS||
     vkBindBufferMemory(d,dst,mem,0)!=VK_SUCCESS||vkMapMemory(d,mem,0,16,0,&mapped)!=VK_SUCCESS)return false;
  return true;
 }
 void close(VkDevice d){
  if(pool)destroyPool(d,pool,nullptr);
  if(mapped)unmap(d,mem);
  if(dst)destroyBuffer(d,dst,nullptr);
  if(mem)freeMemory(d,mem,nullptr);
  pool={};cmd={};dst={};mem={};mapped=nullptr;ready=false;
 }
 void* record(const LDBGpuContext& c,const LDBGpuImage* a){
  if(a[0].width<=16||a[0].height<=16||!ready||family!=c.queueFamily||a[0].format!=VK_FORMAT_B8G8R8A8_UNORM||
     a[1].format!=VK_FORMAT_D24_UNORM_S8_UINT)return nullptr;
  VkImageMemoryBarrier images[2]{};
  for(unsigned k=0;k<2;++k){
   if(!(a[k].usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||!a[k].layout||
      a[k].depth!=1||a[k].mipLevels!=1||a[k].layers!=1)return nullptr;
   auto& b=images[k];b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.image=(VkImage)a[k].image;b.oldLayout=VkImageLayout(a[k].layout);b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.subresourceRange={VkImageAspectFlags(k?VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT:VK_IMAGE_ASPECT_COLOR_BIT),0,1,0,1};
  }
  VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  info.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if(begin(cmd,&info)!=VK_SUCCESS)return nullptr;
  barrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,images);
  for(unsigned k=0;k<2;++k){
   VkBufferImageCopy regions[2]{};
   auto& r=regions[0];r.bufferOffset=k*4;
   r.imageSubresource={VkImageAspectFlags(k?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT),0,0,1};
   r.imageOffset={int(a[k].width/2),int(a[k].height/2),0};r.imageExtent={1,1,1};
   regions[1]=r;regions[1].bufferOffset+=8;regions[1].imageOffset={16,16,0};
   auto& b=images[k];copy(cmd,b.image,b.newLayout,dst,2,regions);
   std::swap(b.oldLayout,b.newLayout);std::swap(b.srcAccessMask,b.dstAccessMask);
  }
  VkMemoryBarrier cpu{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  cpu.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;cpu.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,0,1,&cpu,0,nullptr,2,images);
  return end(cmd)==VK_SUCCESS?cmd:nullptr;
 }
};
}
