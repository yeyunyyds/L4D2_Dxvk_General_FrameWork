// SPDX-License-Identifier: MIT
// REAL Vulkan binary producer->two-consumer semaphore fanout and aggregate
// final-use VkFence. Vulkan validation enabled, two independently executed
// image reads. Synthetic GPU fixtures: NO Asteria DLL, L4D2, real FFX or
// generated Present. If Lavapipe only supplies one VkQueue, both roles are
// distinct submissions on the same queue, NOT proof of cross-queue FFX.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_asteria_queue_fence.h"
#include <array>
#include <cassert>
#include <cstring>
#include <exception>
#include <iostream>

int main(){
 try{
  W=128;H=96;
  Driver d(true,true);
  const size_t pixels=size_t(W)*H;
  Buffer inDepth(d,pixels*4u),inMotion(d,pixels*8u);
  Buffer outDepth(d,pixels*4u),outMotion(d,pixels*8u);
  for(size_t i=0;i<pixels;++i){
   static_cast<float*>(inDepth.mapped)[i]=float(i%91)/95.f;
   static_cast<float*>(inMotion.mapped)[i*2u]=float(int(i%17)-8)/20.f;
   static_cast<float*>(inMotion.mapped)[i*2u+1u]=float(int(i%37)-18)/40.f;
  }
  const VkImageUsageFlags usage=VK_IMAGE_USAGE_SAMPLED_BIT|
      VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  Image depth(d,VK_FORMAT_R32_SFLOAT,usage);
  Image motion(d,VK_FORMAT_R32G32_SFLOAT,usage);
  using namespace ldgf_asteria_queue_fence;
  ldgf_c03_consumer_family::Observation observed{};
  observed.size=ldgf_c03_consumer_family::ConsumerAbiBytes;
  observed.version=ldgf_c03_consumer_family::ConsumerVersion;
  observed.device=std::uint64_t(reinterpret_cast<std::uintptr_t>(d.device));
  observed.graphics=d.family;
  observed.asyncCompute=d.family;
  observed.flags=ldgf_c03_consumer_family::AsyncEnabled;
  observed.queried=true;
  std::uint32_t count=0;
  vkGetPhysicalDeviceQueueFamilyProperties(d.physical,&count,nullptr);
  auto plan=ldgf_c03_queue_sharing::derive(observed,observed.device,d.family,count);
  if(!plan.valid()||plan.concurrent())
   throw std::runtime_error("same-family native queue plan missing");
  ldgf_asteria_v2::Ticket exact{};
  exact.registration=11;exact.device=observed.device;exact.swapchain=19;
  exact.generation=3;exact.frame=7;exact.width=W;exact.height=H;
  exact.imageIndex=1;exact.acquireId=9221;
  auto dispatch=Dispatch::load(d.device,vkGetDeviceProcAddr);
  Fanout gate;
  const QueueLane lane{d.queue,d.family};
  gate.arm(d.device,dispatch,d.queue,plan,observed,exact,lane,lane,true);
  // A plan that includes a queue family does NOT make it the correct
  // Layer graphics/async role. Exact V2 consumer metadata must agree.
  auto inconsistent=observed;
  inconsistent.graphics=UINT32_MAX;
  bool mismatchedRoleRejected=false;
  try{
   Fanout wrongRole;
   wrongRole.arm(d.device,dispatch,d.queue,plan,inconsistent,exact,
                 lane,lane,true);
  }catch(const std::runtime_error&){mismatchedRoleRejected=true;}
  if(!mismatchedRoleRejected)
   throw std::runtime_error("wrong exact Layer graphics family accepted");
  if(gate.consumerCount()!=2u||!gate.producerCopyFence()||
     !gate.finalUseFence()||gate.submitFinalMarker(exact))
   throw std::runtime_error("invalid Vulkan semaphore fanout initial state");
  auto wrong=exact;++wrong.acquireId;
  if(gate.submitCopy(d.cmd,wrong))
   throw std::runtime_error("invalid native Acquire allowed producer submit");
  d.begin();
  depth.upload(inDepth,true,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  motion.upload(inMotion,true,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  vkcheck(vkEndCommandBuffer(d.cmd),"finish native producer GPU writes");
  if(!gate.submitCopy(d.cmd,exact))
   throw std::runtime_error("producer did not signal BOTH real binary semaphores");
  if(gate.submitCopy(d.cmd,exact))
   throw std::runtime_error("source command buffer submitted twice");
  // Create two native command buffers. Each *actually reads* a separate
  // Vulkan image only after waiting its own ready semaphore, then signals
  // its own final-read-done semaphore.
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ca.commandPool=d.pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ca.commandBufferCount=2;
  std::array<VkCommandBuffer,2> cmds{};
  vkcheck(vkAllocateCommandBuffers(d.device,&ca,cmds.data()),
          "allocate real Vulkan consumer commands");
  VkBufferImageCopy area{};
  area.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  area.imageExtent={W,H,1};
  for(std::uint32_t i=0;i<2u;++i){
   VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   vkcheck(vkBeginCommandBuffer(cmds[i],&bi),"begin native final image read");
   VkImage image=i?motion.image:depth.image;
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.image=image;b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(cmds[i],VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
      VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   VkBuffer dst=i?outMotion.buffer:outDepth.buffer;
   vkCmdCopyImageToBuffer(cmds[i],image,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,dst,1,&area);
   b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmds[i],VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
   vkcheck(vkEndCommandBuffer(cmds[i]),"finish native consumer GPU read");
  }
  if(gate.submitRead(0,wrong,cmds[0])||
     !gate.submitRead(0,exact,cmds[0])||
     gate.submitRead(0,exact,cmds[0])||
     gate.submitFinalMarker(exact))
    throw std::runtime_error("invalid/duplicate/early GPU consumer accepted");
  if(!gate.submitRead(1,exact,cmds[1]))
    throw std::runtime_error("real async-role binary semaphore wait missing");
  if(gate.pollFinal()||gate.submitFinalMarker(wrong))
   throw std::runtime_error("source queue fence accepted missing final marker");
  VkFence actualLast=gate.finalUseFence();
  if(!actualLast||!gate.submitFinalMarker(exact)||
     gate.submitFinalMarker(exact))
    throw std::runtime_error("native fan-in final-use marker not exactly once");
  vkcheck(vkWaitForFences(d.device,1,&actualLast,VK_TRUE,5000000000ULL),
          "actual last-use GPU fan-in fence");
  if(!gate.pollFinal()||
     std::memcmp(inDepth.mapped,outDepth.mapped,pixels*4u)||
     std::memcmp(inMotion.mapped,outMotion.mapped,pixels*8u)||
     !gate.retire()||gate.retire())
   throw std::runtime_error("native producer/consumer images or final fence invalid");
  vkFreeCommandBuffers(d.device,d.pool,2,cmds.data());
  if(validationErrors.load()!=0)
   throw std::runtime_error("Vulkan queue semaphore sync validation errors");
  std::cout
   <<"LDGF_ASTERIA_NATIVE_QUEUE_FANOUT_PASS"
   <<" producer_gpu_submit=1 separate_ready_semaphores=2"
   <<" independent_consumer_submissions=2 consumer_done_semaphores=2"
   <<" gpu_read_pixels="<<pixels<<" exact_match=1"
   <<" final_gpu_read_fence=1 stale_ticket_refused=1"
   <<" wrong_consumer_role_refused=1"
   <<" queue_family_switch_tested=0 real_layer_ffx_wait_hooked=0"
   <<" validation_errors=0 generated_present=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
