// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_pass.h>
namespace ldgf::hev2 {
// Precondition: caller owns the completed single-sample GENERAL source on
// this graphics family and has verified BLIT_SRC / BLIT_DST format features.
// Only for an explicitly matched private worker output. Never pass a WSI target.
inline bool writeWorker(VkCommandBuffer cmd,const LdbPassFrameV2& dst,VkDevice device,
 VkImage src,VkExtent2D size,PFN_vkCmdPipelineBarrier barrier,PFN_vkCmdBlitImage blit){
 if(!cmd||!barrier||!blit||!src||!device||device!=dst.device||!dst.token||
    !dst.image||src==dst.image||!size.width||!size.height||!dst.extent.width||
    !dst.extent.height||dst.extent.depth!=1||!dst.layout||dst.samples!=VK_SAMPLE_COUNT_1_BIT||
    dst.format!=VK_FORMAT_B8G8R8A8_UNORM||!(dst.usage&VK_IMAGE_USAGE_TRANSFER_DST_BIT))return false;
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=dst.image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.oldLayout=dst.layout;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
 b.srcAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
 barrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 VkImageBlit r{};r.srcSubresource=r.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 r.srcOffsets[1]={int32_t(size.width),int32_t(size.height),1};
 r.dstOffsets[1]={int32_t(dst.extent.width),int32_t(dst.extent.height),1};
 blit(cmd,src,VK_IMAGE_LAYOUT_GENERAL,dst.image,b.newLayout,1,&r,VK_FILTER_NEAREST);
 b.oldLayout=b.newLayout;b.newLayout=dst.layout;
 b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
 barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
 return true;
}
}
