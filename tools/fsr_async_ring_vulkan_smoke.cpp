// Actual Vulkan two-stage private-image ring fixture. This is an isolated
// GPU lifetime experiment, not L4D2 source ownership or FSR3 dispatch.
// Three producer copies and three consumer copies use separate fences.
// No queue/device idle or fence wait is performed on the submitted path.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_async_fences.h"
#include <array>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <thread>
using namespace ldgf_fsr_async;
namespace {
constexpr size_t bytes=128u*96u*4u;
struct Pair {
 std::unique_ptr<Buffer> source;
 std::unique_ptr<Buffer> target;
 std::unique_ptr<Image> image;
};
void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout before,
             VkImageLayout after,VkAccessFlags src,VkAccessFlags dst,
             VkPipelineStageFlags a,VkPipelineStageFlags b) {
 VkImageMemoryBarrier v{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 v.oldLayout=before;v.newLayout=after;
 v.srcAccessMask=src;v.dstAccessMask=dst;
 v.srcQueueFamilyIndex=v.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 v.image=image;v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(cmd,a,b,0,0,nullptr,0,nullptr,1,&v);
}
void recordProducer(VkCommandBuffer cmd,Pair& pair){
 VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
 vkcheck(vkBeginCommandBuffer(cmd,&bi),"async producer begin");
 barrier(cmd,pair.image->image,VK_IMAGE_LAYOUT_UNDEFINED,
         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,
         VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkBufferImageCopy copy{};
 copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 copy.imageExtent={W,H,1};
 vkCmdCopyBufferToImage(cmd,pair.source->buffer,pair.image->image,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
 barrier(cmd,pair.image->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,
         VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
         VK_PIPELINE_STAGE_TRANSFER_BIT);
 vkcheck(vkEndCommandBuffer(cmd),"async producer end");
}
void recordConsumer(VkCommandBuffer cmd,Pair& pair){
 VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
 vkcheck(vkBeginCommandBuffer(cmd,&bi),"async consumer begin");
 VkBufferImageCopy copy{};
 copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 copy.imageExtent={W,H,1};
 vkCmdCopyImageToBuffer(cmd,pair.image->image,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        pair.target->buffer,1,&copy);
 VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
 b.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_HOST_BIT,0,1,&b,0,nullptr,0,nullptr);
 vkcheck(vkEndCommandBuffer(cmd),"async consumer end");
}
VkFence makeFence(VkDevice d){
 VkFence fence{};
 VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
 vkcheck(vkCreateFence(d,&info,nullptr,&fence),"async fence create");
 return fence;
}
void submit(Driver& d,VkCommandBuffer cmd,VkFence fence) {
 VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO};
 i.commandBufferCount=1;i.pCommandBuffers=&cmd;
 vkcheck(vkQueueSubmit(d.queue,1,&i,fence),"async queue submit");
}
template<class Complete>
void pollUntil(Driver& d,const std::array<VkFence,slots>& fences,
               Complete complete) {
 std::array<bool,slots> done{};
 uint32_t remaining=slots;
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);
 while(remaining) {
  if(std::chrono::steady_clock::now()>deadline) {
   // Never run C++ destructors on buffers/images still referenced by a
   // potentially live GPU submission.
   std::cerr<<"async Vulkan fence timeout; quarantining by process exit\n";
   std::_Exit(2);
  }
  for(uint32_t j=0;j<slots;++j)if(!done[j]){
   const auto status=vkGetFenceStatus(d.device,fences[j]);
   if(status==VK_SUCCESS) {
    if(!complete(j))throw std::runtime_error("async ring retire state");
    done[j]=true;--remaining;
   }else if(status!=VK_NOT_READY){
    std::cerr<<"async Vulkan fence status error\n";
    std::_Exit(3);
   }
  }
  if(remaining)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 }
}
void run(){
 Driver d(true,false);
 Ring ring;
 std::array<Pair,slots> item{};
 std::array<VkCommandBuffer,slots*2> command{};
 std::array<VkFence,slots> producerFences{},consumerFences{};
 std::array<Ticket,slots> tickets{};
 VkCommandBufferAllocateInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
 ci.commandPool=d.pool;ci.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
 ci.commandBufferCount=uint32_t(command.size());
 vkcheck(vkAllocateCommandBuffers(d.device,&ci,command.data()),"async command buffers");
 for(uint32_t i=0;i<slots;++i){
  item[i].source=std::make_unique<Buffer>(d,bytes);
  item[i].target=std::make_unique<Buffer>(d,bytes);
  item[i].image=std::make_unique<Image>(d,VK_FORMAT_R8G8B8A8_UNORM,
      VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
      VK_IMAGE_USAGE_SAMPLED_BIT); // test fixture creates an ImageView
  auto* src=static_cast<uint8_t*>(item[i].source->mapped);
  auto* dst=static_cast<uint8_t*>(item[i].target->mapped);
  for(size_t k=0;k<bytes;++k)src[k]=uint8_t((i*73u+k*5u)&255u);
  std::memset(dst,0,bytes);
  tickets[i]=ring.reserve({1,i+1,i+1,
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.device)),
      static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.queue))});
  if(!tickets[i])throw std::runtime_error("three slot allocation");
  producerFences[i]=makeFence(d.device);
  consumerFences[i]=makeFence(d.device);
  recordProducer(command[i],item[i]);
  submit(d,command[i],producerFences[i]);
  if(!ring.submitted(tickets[i],true))throw std::runtime_error("producer ownership");
 }
 if(ring.reserve({1,4,4,
       static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.device)),
       static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.queue))}))
  throw std::runtime_error("backpressure bypass");
 pollUntil(d,producerFences,[&](uint32_t i){
  return ring.copyFence(tickets[i],Fence::Signaled);
 });
 for(uint32_t i=0;i<slots;++i){
  recordConsumer(command[i+slots],item[i]);
  submit(d,command[i+slots],consumerFences[i]);
  if(!ring.consumerSubmitted(tickets[i],true))
   throw std::runtime_error("consumer ownership");
 }
 if(ring.occupied()!=slots)throw std::runtime_error("early retire");
 pollUntil(d,consumerFences,[&](uint32_t i){
  return ring.consumerFence(tickets[i],Fence::Signaled);
 });
 for(uint32_t i=0;i<slots;++i){
  if(std::memcmp(item[i].source->mapped,item[i].target->mapped,bytes))
   throw std::runtime_error("private image GPU copy mismatch");
  if(!ring.retire(tickets[i]))throw std::runtime_error("consumer fence retirement");
  vkDestroyFence(d.device,consumerFences[i],nullptr);
  vkDestroyFence(d.device,producerFences[i],nullptr);
 }
 if(!ring.resetIfDrained()||ring.occupied()||
    validationErrors.load()!=0)
  throw std::runtime_error("async Vulkan cleanup/validation failed");
 std::cout<<"3 private Vulkan image copies: producer and consumer fences "
            "polled, image bytes matched, zero validation errors\n";
}
} // namespace
int main(){
 try{run();return 0;}
 catch(const std::exception& e){
  // Even on test failure a submitted command may still own the image.
  // Exit without destructing Vulkan objects in an unknown GPU state.
  std::cerr<<e.what()<<'\n';std::_Exit(4);
 }
}
