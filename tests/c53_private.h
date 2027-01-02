// SPDX-License-Identifier: MIT
#pragma once
// Test-owned image. Producer is the ordered Host GPU read. The consumer
// records on DXVK's graphics queue only after the producer token completes.
struct PrivateImage53 {
 ldgf::hev2::OutputRead lease;
 VkImage image{};
 VkDeviceMemory memory{};
 VkDevice device{};
 PFN_vkCmdBlitImage blit{};
 PFN_vkCmdCopyImage copy{};
 PFN_vkCmdPipelineBarrier barrier{};
 bool recorded=false;
 std::atomic<bool> ready{};
 void init(const LDBGpuContext& ctx,VkFormat sdkFormat=VK_FORMAT_UNDEFINED){
  auto instance=(VkInstance)ctx.instance;device=(VkDevice)ctx.device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx.getInstanceProcAddr);
  VK(vkCreateImage);VK(vkGetImageMemoryRequirements);VK(vkGetPhysicalDeviceMemoryProperties);
  VK(vkAllocateMemory);VK(vkBindImageMemory);VK(vkCmdBlitImage);VK(vkCmdCopyImage);
  VK(vkCmdPipelineBarrier);VK(vkGetPhysicalDeviceFormatProperties);
  blit=vkCmdBlitImage;copy=vkCmdCopyImage;barrier=vkCmdPipelineBarrier;
  VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  i.imageType=VK_IMAGE_TYPE_2D;i.format=VK_FORMAT_B8G8R8A8_UNORM;
  i.extent={64,64,1};i.mipLevels=i.arrayLayers=1;i.samples=VK_SAMPLE_COUNT_1_BIT;
  i.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if(sdkFormat){
   i.format=sdkFormat;i.extent={320,192,1};
   i.usage|=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
  }
  VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties((VkPhysicalDevice)ctx.physicalDevice,i.format,&fp);
  constexpr auto flags=VK_FORMAT_FEATURE_BLIT_SRC_BIT|VK_FORMAT_FEATURE_BLIT_DST_BIT;
  if(!sdkFormat||sdkFormat==VK_FORMAT_R8G8B8A8_UNORM)assert((fp.optimalTilingFeatures&flags)==flags);
  OK(vkCreateImage(device,&i,nullptr,&image));
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(device,image,&req);
  VkPhysicalDeviceMemoryProperties props{};
  vkGetPhysicalDeviceMemoryProperties((VkPhysicalDevice)ctx.physicalDevice,&props);
  VkMemoryAllocateInfo m{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};m.allocationSize=req.size;
  while(m.memoryTypeIndex<props.memoryTypeCount&&(!(req.memoryTypeBits&(1u<<m.memoryTypeIndex))||
    !(props.memoryTypes[m.memoryTypeIndex].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)))++m.memoryTypeIndex;
  assert(m.memoryTypeIndex<props.memoryTypeCount);
  OK(vkAllocateMemory(device,&m,nullptr,&memory));OK(vkBindImageMemory(device,image,memory,0));
 }
 void produce(VkCommandBuffer cmd,VkImage input){
  assert(!recorded&&image&&input!=image);
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
  VkImageCopy region{};region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  region.extent={64,64,1};
  copy(cmd,input,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,image,b.newLayout,1,&region);
  b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
  recorded=true;
 }
 void close(const LDBGpuContext& ctx){
  auto instance=(VkInstance)ctx.instance;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx.getInstanceProcAddr);
  VK(vkDestroyImage);VK(vkFreeMemory);
  vkDestroyImage(device,image,nullptr);vkFreeMemory(device,memory,nullptr);
 }
};
PrivateImage53 privateImages[4];
bool gpuRoute=false;
unsigned sourceTick=0;
