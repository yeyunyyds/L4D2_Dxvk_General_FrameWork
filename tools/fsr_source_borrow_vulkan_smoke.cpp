// SPDX-License-Identifier: MIT
// Real Vulkan same-queue borrow/restore stress fixture.
// A single emulated engine render target is repeatedly copied into three
// separately owned private images; command buffers are reused only after
// producer and consumer fences signal. No DXVK API and no FSR3 dispatch.
// Source layout is returned to COLOR_ATTACHMENT_OPTIMAL on every frame.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_async_fences.h"
#include <array>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <thread>
using namespace ldgf_fsr_async;
namespace {
constexpr uint32_t Frames=12, Batch=slots;
constexpr size_t Bytes=128u*96u*4u;
struct Slot {
 std::unique_ptr<Buffer> staging,readback;
 std::unique_ptr<Image> privateImage;
 VkFence producer{},consumer{};
 Ticket ticket{};
};
void transition(VkCommandBuffer cmd,VkImage image,VkImageLayout oldLayout,
                VkImageLayout newLayout,VkPipelineStageFlags before,
                VkPipelineStageFlags after,VkAccessFlags from,VkAccessFlags to) {
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=oldLayout;b.newLayout=newLayout;
 b.srcAccessMask=from;b.dstAccessMask=to;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(cmd,before,after,0,0,nullptr,0,nullptr,1,&b);
}
void recordSourceCopy(VkCommandBuffer cmd,Slot& slot,Image& source,
                      bool firstSource,bool firstPrivate) {
 VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
 vkcheck(vkBeginCommandBuffer(cmd,&begin),"borrow begin");
 // Simulated engine producer: the native source image is continually
 // reused, including before the previous private-image consumer retires.
 transition(cmd,source.image,
  firstSource?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
  firstSource?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT,
  firstSource?0u:VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
  VK_ACCESS_TRANSFER_WRITE_BIT);
 VkBufferImageCopy copy{};
 copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 copy.imageExtent={W,H,1};
 vkCmdCopyBufferToImage(cmd,slot.staging->buffer,source.image,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
 transition(cmd,source.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
  VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
 transition(cmd,slot.privateImage->image,
  firstPrivate?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
  firstPrivate?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT,
  firstPrivate?0u:VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
 VkImageCopy x{};
 x.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 x.dstSubresource=x.srcSubresource;x.extent={W,H,1};
 vkCmdCopyImage(cmd,source.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  slot.privateImage->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&x);
 transition(cmd,slot.privateImage->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
  VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT);
 // Explicit source restore on the *same* Vulkan queue and in the same
 // producer command buffer, before any later engine source reuse.
 transition(cmd,source.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
  VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
  VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
 vkcheck(vkEndCommandBuffer(cmd),"borrow end");
}
void recordConsumer(VkCommandBuffer cmd,Slot& slot) {
 VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
 vkcheck(vkBeginCommandBuffer(cmd,&begin),"consumer begin");
 VkBufferImageCopy c{};
 c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};c.imageExtent={W,H,1};
 vkCmdCopyImageToBuffer(cmd,slot.privateImage->image,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       slot.readback->buffer,1,&c);
 VkMemoryBarrier mem{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 mem.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
 mem.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_HOST_BIT,0,1,&mem,0,nullptr,0,nullptr);
 vkcheck(vkEndCommandBuffer(cmd),"consumer end");
}
VkFence createFence(VkDevice device) {
 VkFence f{};
 VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
 vkcheck(vkCreateFence(device,&info,nullptr,&f),"fence create");
 return f;
}
void submit(Driver& d,VkCommandBuffer cmd,VkFence fence) {
 VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
 si.commandBufferCount=1;si.pCommandBuffers=&cmd;
 vkcheck(vkQueueSubmit(d.queue,1,&si,fence),"source submission");
}
template<class F>void pollThree(Driver& d,const std::array<Slot,slots>& slots_,
                              bool producer,F onSignaled) {
 std::array<bool,slots> completed{};
 auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);
 uint32_t left=slots;
 while(left) {
  if(std::chrono::steady_clock::now()>deadline) {
   std::cerr<<"borrowed source fence timeout; leaving GPU owners untouched\n";
   std::_Exit(2);
  }
  for(uint32_t i=0;i<slots;++i)if(!completed[i]) {
   const auto state=vkGetFenceStatus(d.device,
                     producer?slots_[i].producer:slots_[i].consumer);
   if(state==VK_SUCCESS) {
    if(!onSignaled(i))throw std::runtime_error("ring fence mismatch");
    completed[i]=true;--left;
   }else if(state!=VK_NOT_READY){
    std::cerr<<"borrow source fence error\n";std::_Exit(3);
   }
  }
  if(left)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 }
}
void run() {
 Driver d(true,false);
 Ring ring;
 std::array<Slot,slots> all{};
 // SOURCE is the emulated native GPU target, not a private snapshot;
 // one image is reused across twelve real submissions on one queue.
 Image source(d,VK_FORMAT_R8G8B8A8_UNORM,
  VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
 std::array<VkCommandBuffer,slots*2> cmd{};
 VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
 alloc.commandPool=d.pool;alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
 alloc.commandBufferCount=uint32_t(cmd.size());
 vkcheck(vkAllocateCommandBuffers(d.device,&alloc,cmd.data()),"command buffers");
 for(auto& s:all) {
  s.staging=std::make_unique<Buffer>(d,Bytes);
  s.readback=std::make_unique<Buffer>(d,Bytes);
  s.privateImage=std::make_unique<Image>(d,VK_FORMAT_R8G8B8A8_UNORM,
    VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
    VK_IMAGE_USAGE_SAMPLED_BIT);
  s.producer=createFence(d.device);s.consumer=createFence(d.device);
 }
 uint32_t verified=0;
 const uint64_t device=static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.device));
 const uint64_t queue=static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.queue));
 for(uint32_t batch=0;batch<Frames/Batch;++batch) {
  // Command-pool/fence reuse only after ALL producer+consumer fences
  // from the prior batch have retired. This is test-only group polling.
  if(batch) {
   vkcheck(vkResetCommandPool(d.device,d.pool,0),"reset retired pool");
   for(auto& s:all) {
    vkcheck(vkResetFences(d.device,1,&s.producer),"producer fence reset");
    vkcheck(vkResetFences(d.device,1,&s.consumer),"consumer fence reset");
   }
  }
  for(uint32_t i=0;i<slots;++i) {
   auto& s=all[i];const uint32_t frame=batch*slots+i+1;
   auto* input=static_cast<uint8_t*>(s.staging->mapped);
   auto* output=static_cast<uint8_t*>(s.readback->mapped);
   for(size_t k=0;k<Bytes;++k)input[k]=uint8_t((frame*71u+k*5u)&255u);
   std::memset(output,0,Bytes);
   s.ticket=ring.reserve({1,frame,frame,device,queue});
   if(!s.ticket)throw std::runtime_error("borrow slot reservation");
   recordSourceCopy(cmd[i],s,source,frame==1,batch==0);
   submit(d,cmd[i],s.producer);
   if(!ring.submitted(s.ticket,true))throw std::runtime_error("copy submitted");
  }
  if(ring.reserve({1,batch*slots+slots+1,batch*slots+slots+1,device,queue}))
   throw std::runtime_error("missing backpressure");
  pollThree(d,all,true,[&](uint32_t i){
   return ring.copyFence(all[i].ticket,Fence::Signaled);
  });
  for(uint32_t i=0;i<slots;++i) {
   auto& s=all[i];
   recordConsumer(cmd[i+slots],s);
   submit(d,cmd[i+slots],s.consumer);
   if(!ring.consumerSubmitted(s.ticket,true))
    throw std::runtime_error("consumer submitted");
  }
  pollThree(d,all,false,[&](uint32_t i){
   return ring.consumerFence(all[i].ticket,Fence::Signaled);
  });
  for(uint32_t i=0;i<slots;++i) {
   const auto& s=all[i];
   if(std::memcmp(s.staging->mapped,s.readback->mapped,Bytes)!=0)
    throw std::runtime_error("borrowed source readback mismatch");
   if(!ring.retire(s.ticket))throw std::runtime_error("early image retire");
   ++verified;
  }
  if(ring.occupied()!=0)throw std::runtime_error("image ownership leak");
 }
 for(auto& s:all) {
  vkDestroyFence(d.device,s.producer,nullptr);
  vkDestroyFence(d.device,s.consumer,nullptr);
 }
 if(verified!=Frames||!ring.resetIfDrained()||validationErrors.load())
  throw std::runtime_error("source lease Vulkan validation failed");
 std::cout<<"12 source-image borrows/restores; 3 private slots reused; "
             "12 producer and 12 consumer fences retired; "
             "byte-equal readback; zero Vulkan validation errors\n";
}
}
int main() {
 try{run();return 0;}
 catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';
  std::_Exit(4); // do not destroy unknown in-flight GPU owners on failure
 }
}
