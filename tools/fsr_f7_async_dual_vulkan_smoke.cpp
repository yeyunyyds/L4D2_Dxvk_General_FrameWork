// SPDX-License-Identifier: MIT
// Native Vulkan fixture for the async F7 *GPU* resource contract:
// Three persistent dual-image output slots, independent copy+return
// completion fences, nine source frames, six safe slot reuses.
// Synthetic R16G16B16A16_SFLOAT color + converted R32F depth: this
// does not exercise DXVK's borrowed D24 depth or certify game stages.
#include "semantic_vulkan_fixture.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {
void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout old,
             VkImageLayout next,VkAccessFlags src,VkAccessFlags dst,
             VkPipelineStageFlags from,VkPipelineStageFlags to){
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=old;b.newLayout=next;
 b.srcAccessMask=src;b.dstAccessMask=dst;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
}
uint64_t hash(const uint8_t* data,size_t count){
 uint64_t h=14695981039346656037ull;
 for(size_t i=0;i<count;++i){h^=data[i];h*=1099511628211ull;}
 return h;
}
struct Slot {
 std::unique_ptr<Image> color,depth;
 VkCommandBuffer command{};
 VkFence copyFence{},returnFence{};
 bool busy=false;
 uint32_t frames=0;
};
}
int main(){
 try {
  W=128;H=96;Driver d(true);
  const VkImageUsageFlags usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
     VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
  Image sourceColor(d,VK_FORMAT_R16G16B16A16_SFLOAT,usage);
  Image sourceDepth(d,VK_FORMAT_R32_SFLOAT,usage);
  d.begin();
  sourceColor.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
    0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT);
  sourceDepth.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
    0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT);
  d.submit();
  VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  ci.queueFamilyIndex=d.family;
  ci.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  VkCommandPool pool{};
  vkcheck(vkCreateCommandPool(d.device,&ci,nullptr,&pool),
          "F7 async triple command pool");
  std::array<Slot,3> slots{};
  VkCommandBufferAllocateInfo cb{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cb.commandPool=pool;cb.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cb.commandBufferCount=3;
  std::array<VkCommandBuffer,3> commands{};
  vkcheck(vkAllocateCommandBuffers(d.device,&cb,commands.data()),
          "F7 async three command buffers");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  for(uint32_t i=0;i<3;++i){
   slots[i].color=std::make_unique<Image>(
     d,VK_FORMAT_R16G16B16A16_SFLOAT,usage);
   slots[i].depth=std::make_unique<Image>(
     d,VK_FORMAT_R32_SFLOAT,usage);
   slots[i].command=commands[i];
   vkcheck(vkCreateFence(d.device,&fi,nullptr,&slots[i].copyFence),
           "F7 async copy fence");
   vkcheck(vkCreateFence(d.device,&fi,nullptr,&slots[i].returnFence),
           "F7 async return marker fence");
  }
  constexpr size_t colorFrameBytes=128u*96u*8u;
  constexpr size_t depthFrameBytes=128u*96u*4u;
  Buffer colorRead(d,colorFrameBytes*3),depthRead(d,depthFrameBytes*3);
  VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  uint32_t submitted=0,retired=0,reused=0,copies=0;
  uint64_t combined=14695981039346656037ull;
  for(uint32_t frame=1;frame<=9;++frame){
   auto& s=slots[(frame-1u)%3u];
   if(s.busy)throw std::runtime_error("F7 GPU owner reused before return fence");
   if(s.frames>0){
    const VkFence f[]{s.copyFence,s.returnFence};
    vkcheck(vkResetFences(d.device,2,f),"F7 async reset both fences");
    vkcheck(vkResetCommandBuffer(s.command,0),"F7 async reset existing command");
    ++reused;
   }
   VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
   vkcheck(vkBeginCommandBuffer(s.command,&begin),"F7 async begin frame");
   VkClearColorValue cc{},dd{};
   cc.float32[0]=float(frame)/16.f;
   cc.float32[1]=float(frame)/32.f;
   cc.float32[2]=float(frame)/64.f;
   cc.float32[3]=1.f;
   dd.float32[0]=float(frame)/96.f;
   vkCmdClearColorImage(s.command,sourceColor.image,VK_IMAGE_LAYOUT_GENERAL,
                        &cc,1,&range);
   vkCmdClearColorImage(s.command,sourceDepth.image,VK_IMAGE_LAYOUT_GENERAL,
                        &dd,1,&range);
   auto copySource=[&](Image& source,Image& out){
    barrier(s.command,source.image,VK_IMAGE_LAYOUT_GENERAL,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,
       VK_ACCESS_TRANSFER_READ_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    // UNDEFINED deliberately discards previous output only AFTER the
    // last consumer returned both fences for this particular slot.
    barrier(s.command,out.image,VK_IMAGE_LAYOUT_UNDEFINED,
       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,
       VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkImageCopy region{};
    region.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    region.dstSubresource=region.srcSubresource;
    region.extent={W,H,1};
    vkCmdCopyImage(s.command,source.image,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,out.image,
       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
    barrier(s.command,out.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
       VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    barrier(s.command,source.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
       VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_TRANSFER_READ_BIT,
       VK_ACCESS_TRANSFER_WRITE_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
   };
   copySource(sourceColor,*s.color);
   copySource(sourceDepth,*s.depth);
   vkcheck(vkEndCommandBuffer(s.command),"F7 async end frame");
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;submit.pCommandBuffers=&s.command;
   vkcheck(vkQueueSubmit(d.queue,1,&submit,s.copyFence),
           "F7 async nonblocking queue submit");
   VkSubmitInfo marker{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   vkcheck(vkQueueSubmit(d.queue,1,&marker,s.returnFence),
           "F7 async independent return marker");
   ++submitted;++copies;s.busy=true;++s.frames;
   if(frame%3u!=0u)continue;
   // The standalone test may WAIT at the batch boundary. The actual
   // Host only uses nonblocking vkGetFenceStatus on subsequent Presents.
   // We deliberately submit THREE native command buffers before waiting.
   std::array<VkFence,6> fences{};
   for(uint32_t i=0;i<3;++i){
    fences[i*2]=slots[i].copyFence;
    fences[i*2+1]=slots[i].returnFence;
   }
   vkcheck(vkWaitForFences(d.device,6,fences.data(),VK_TRUE,3000000000ull),
           "F7 async fixture drain three copy/return pairs");
   for(auto& x:slots){
    if(vkGetFenceStatus(d.device,x.copyFence)!=VK_SUCCESS||
       vkGetFenceStatus(d.device,x.returnFence)!=VK_SUCCESS)
     throw std::runtime_error("F7 async native completion missing");
   }
   d.begin();
   for(uint32_t i=0;i<3;++i){
    auto& x=slots[i];
    auto recordRead=[&](Image& src,Buffer& buf,VkDeviceSize offset){
     barrier(d.cmd,src.image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_READ_BIT,
       VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT);
     VkBufferImageCopy copy{};
     copy.bufferOffset=offset;
     copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
     copy.imageExtent={W,H,1};
     vkCmdCopyImageToBuffer(d.cmd,src.image,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buf.buffer,1,&copy);
     barrier(d.cmd,src.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
       VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    };
    recordRead(*x.color,colorRead,colorFrameBytes*i);
    recordRead(*x.depth,depthRead,depthFrameBytes*i);
   }
   d.submit();
   std::array<uint64_t,3> fingerprints{};
   for(uint32_t i=0;i<3;++i){
    const auto* c=static_cast<const uint8_t*>(colorRead.mapped)
                   +colorFrameBytes*i;
    const auto* p=static_cast<const uint8_t*>(depthRead.mapped)
                   +depthFrameBytes*i;
    fingerprints[i]=hash(c,colorFrameBytes)^hash(p,depthFrameBytes);
    if(fingerprints[i]==0)throw std::runtime_error("F7 async empty sample");
    combined^=fingerprints[i];combined*=1099511628211ull;
    slots[i].busy=false;++retired;
   }
   if(fingerprints[0]==fingerprints[1]||
      fingerprints[1]==fingerprints[2]||
      fingerprints[0]==fingerprints[2])
    throw std::runtime_error("F7 asynchronous output aliased across slots");
  }
  for(auto& s:slots){
   if(s.busy)throw std::runtime_error("F7 async unretired GPU slot");
   vkDestroyFence(d.device,s.copyFence,nullptr);
   vkDestroyFence(d.device,s.returnFence,nullptr);
   s.color.reset();s.depth.reset();
  }
  vkDestroyCommandPool(d.device,pool,nullptr);
  if(validationErrors.load()||submitted!=9||retired!=9||reused!=6||
     copies!=9)
   throw std::runtime_error("F7 asynchronous native Vulkan ring failed");
  std::cout<<"LDGF_F7_ASYNC_DUAL_VULKAN_PASS frames=9 slots=3"
           <<" resident_reuses=6 copy_submissions=9"
           <<" return_marker_fences=9 private_images=6"
           <<" original_general_restored=1 output_unique=1"
           <<" combined_hash="<<combined
           <<" validation_errors=0 generated_present=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
