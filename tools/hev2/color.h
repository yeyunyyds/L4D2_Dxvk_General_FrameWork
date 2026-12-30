// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_gpu.h>
#include <vulkan/vulkan.h>
namespace ldgf::hev2 {
// Callback-local input transition. No borrowed image stored between calls.
// Caller owns a distinct non-aliasing, same-size RGBA8 scratch in GENERAL,
// with transfer-destination, transfer-source and sampled usage, when required.
// Keep this scoped to linear UNORM; it is not an HDR/transfer-function conversion.
struct ColorRead {
 static bool accepts(const LDBGpuImage& a)noexcept{
  if(!a.image||!a.width||!a.height||a.width>32768||a.height>32768||a.depth!=1||
     a.samples!=1||a.mipLevels!=1||a.layers!=1||!(a.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return false;
  if(a.layout!=VK_IMAGE_LAYOUT_GENERAL&&a.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
     a.layout!=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL)return false;
  if(a.layout==VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL&&!(a.usage&VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))return false;
  return (a.format==VK_FORMAT_R8G8B8A8_UNORM&&(a.usage&VK_IMAGE_USAGE_SAMPLED_BIT))||
          a.format==VK_FORMAT_B8G8R8A8_UNORM;
 }
 static void change(PFN_vkCmdPipelineBarrier barrier,VkCommandBuffer cmd,VkImage img,VkImageLayout before,
                    VkImageLayout after,VkAccessFlags from,VkAccessFlags to)noexcept{
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=img;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  b.oldLayout=before;b.newLayout=after;b.srcAccessMask=from;b.dstAccessMask=to;
  barrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,
          0,nullptr,0,nullptr,1,&b);
 }
 static constexpr auto shader=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 static constexpr VkAccessFlags rw=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
 static VkImage begin(const LDBGpuImage& a,VkCommandBuffer cmd,VkImage scratch,bool canBlit,
                      PFN_vkCmdPipelineBarrier barrier,PFN_vkCmdBlitImage blit)noexcept{
  if(!cmd||!barrier||!accepts(a))return {};
  auto src=(VkImage)a.image;
  if(a.format==VK_FORMAT_R8G8B8A8_UNORM){
   change(barrier,cmd,src,VkImageLayout(a.layout),shader,rw,VK_ACCESS_SHADER_READ_BIT);
   return src;
  }
  if(!canBlit||!blit||!scratch||src==scratch)return {};
  constexpr auto from=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,to=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  change(barrier,cmd,src,VkImageLayout(a.layout),from,rw,VK_ACCESS_TRANSFER_READ_BIT);
  change(barrier,cmd,scratch,VK_IMAGE_LAYOUT_GENERAL,to,rw,VK_ACCESS_TRANSFER_WRITE_BIT);
  VkImageBlit region{};
  region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  region.srcOffsets[1]=region.dstOffsets[1]={int32_t(a.width),int32_t(a.height),1};
  blit(cmd,src,from,scratch,to,1,&region,VK_FILTER_NEAREST);
  change(barrier,cmd,src,from,VkImageLayout(a.layout),VK_ACCESS_TRANSFER_READ_BIT,rw);
  change(barrier,cmd,scratch,to,shader,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
  return scratch;
 }
 static void end(const LDBGpuImage& a,VkCommandBuffer cmd,VkImage scene,PFN_vkCmdPipelineBarrier barrier)noexcept{
  change(barrier,cmd,scene,shader,scene==(VkImage)a.image?VkImageLayout(a.layout):VK_IMAGE_LAYOUT_GENERAL,
         VK_ACCESS_SHADER_READ_BIT,rw);
 }
};
}
