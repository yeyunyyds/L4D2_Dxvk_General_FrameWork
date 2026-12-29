// SPDX-License-Identifier: MIT
#pragma once
#include "c25_regions.h"
namespace c50 {
// Caller supplies an already transitioned, pinned single-mip BGRA8 surface.
inline void readTiles(VkCommandBuffer cmd,VkImage image,VkBuffer tinyDepthBuffer,
                      unsigned width,unsigned height,VkDeviceSize offset,
                      PFN_vkCmdCopyImageToBuffer transfer,PFN_vkCmdPipelineBarrier barrier){
   VkBufferImageCopy regions[c25::count]{};
   for(unsigned i=0;i<c25::count;++i){
    auto& region=regions[i];
    region.bufferOffset=offset+256*i;
    region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    region.imageOffset={int32_t(c25::origin(width,i,0)),int32_t(c25::origin(height,i,1)),0};
    region.imageExtent={8,8,1};
   }
   transfer(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,tinyDepthBuffer,c25::count,regions);
   VkBufferMemoryBarrier host{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
   host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
   host.srcQueueFamilyIndex=host.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   host.buffer=tinyDepthBuffer;host.offset=offset;host.size=256*c25::count;
   barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&host,0,nullptr);
}
}
