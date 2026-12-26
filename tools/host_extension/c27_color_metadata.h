// SPDX-License-Identifier: MIT
#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
namespace c27_metadata {
// Structural checks only. Distinct images can still alias the same allocation.
enum class Result : unsigned { Missing, Unsupported, Duplicate, Pair, Quartet };
struct Image { VkImage handle{}; VkImageCreateInfo info{}; };
inline Result inspect(const Image (&images)[4],unsigned count,std::uint32_t width,
                      std::uint32_t height)noexcept{
 if((count!=2&&count!=4)||!width||!height)return Result::Missing;
 for(unsigned j=0;j<count;++j){
  const auto& x=images[j];const auto& i=x.info;
  if(!x.handle)return Result::Missing;
  if(i.sType!=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO||i.imageType!=VK_IMAGE_TYPE_2D||
     i.extent.width!=width||i.extent.height!=height||i.extent.depth!=1||
     i.arrayLayers!=1||i.mipLevels!=1||i.samples!=VK_SAMPLE_COUNT_1_BIT||
     !(i.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||i.format!=images[0].info.format||
     (i.format!=VK_FORMAT_R8G8B8A8_UNORM&&i.format!=VK_FORMAT_B8G8R8A8_UNORM))
    return Result::Unsupported;
  for(unsigned k=0;k<j;++k)if(images[k].handle==x.handle)return Result::Duplicate;
 }
 return count==2?Result::Pair:Result::Quartet;
}
}
