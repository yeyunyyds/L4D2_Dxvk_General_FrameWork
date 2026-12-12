// SPDX-License-Identifier: MIT
#pragma once
// Independent, bounded Vulkan consumer of TWO pre-converted R32F/RG32F pairs.
// Executed only AFTER source snapshots are destroyed. No SDK, no Present,
// no source D3D image borrowing, and no full-frame readback.
// The caller pins both producer Converter owners through the consumer fence.
#include "fsr_gpu_convert.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace ldgf_f7_consumer {
using Outputs=ldgf_fsr_convert::Converter::PrivateOutputs;
struct Receipt {
 uint32_t depthMid=0,motionNonzero=0,motionInvalid=0,bytes=0;
 uint32_t matchedFingerprints=0;
 uint32_t colorSamples=0,colorNonzero=0,colorStable=0;
 uint64_t fingerprint[2]{};
 bool recorded=false,submitted=false,fenced=false;
};
class Consumer {
 ldgf_depth::Ref<ID3D9VkInteropDevice> interop;
 VkDevice device{};VkQueue queue{};VkPhysicalDevice physical{};
 uint32_t family=0,width=0,height=0;
 VkCommandPool pool{};VkCommandBuffer cmd{};VkFence fence{};
 VkBuffer stage{};VkDeviceMemory memory{};
 bool pending=false,initialized=false;
 std::array<uint64_t,4> colorHashBaseline{};
 bool colorBaselineRecorded=false;
#define CO_FN(n) PFN_##n n=nullptr
 CO_FN(vkCreateCommandPool);CO_FN(vkDestroyCommandPool);
 CO_FN(vkResetCommandPool);CO_FN(vkAllocateCommandBuffers);
 CO_FN(vkBeginCommandBuffer);CO_FN(vkEndCommandBuffer);
 CO_FN(vkCreateFence);CO_FN(vkDestroyFence);CO_FN(vkResetFences);
 CO_FN(vkWaitForFences);CO_FN(vkGetFenceStatus);CO_FN(vkQueueSubmit);
 CO_FN(vkCreateBuffer);CO_FN(vkDestroyBuffer);
 CO_FN(vkGetBufferMemoryRequirements);CO_FN(vkAllocateMemory);
 CO_FN(vkFreeMemory);CO_FN(vkBindBufferMemory);
 CO_FN(vkMapMemory);CO_FN(vkUnmapMemory);
 CO_FN(vkCmdPipelineBarrier);CO_FN(vkCmdCopyImageToBuffer);
#undef CO_FN
 static constexpr VkDeviceSize DepthBytes=ldgf_f7_pixels::Samples*sizeof(float);
 static constexpr VkDeviceSize DepthMotionBytes=3u*DepthBytes;
 static constexpr VkDeviceSize ColorBytes=ldgf_f7_pixels::Samples*4u;
 static constexpr VkDeviceSize OneOutputBytes=DepthMotionBytes+2u*ColorBytes;
 static constexpr VkDeviceSize TotalBytes=2u*OneOutputBytes;
 static bool eligible(const Outputs& o) noexcept {
  return o.device&&o.queue&&o.width>=64&&o.height>=64&&
   o.previousDepth&&o.currentDepth&&o.motion&&o.fenceComplete&&
   o.historyUsed&&o.sampledFingerprint&&
   o.sceneColorsConverted&&o.previousColor&&o.currentColor&&
   o.previousColor!=o.currentColor&&
   o.sceneColorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
   o.sceneColorFormat==VK_FORMAT_R8G8B8A8_UNORM&&
   o.convertedDepthLayout==VK_IMAGE_LAYOUT_GENERAL&&
   o.motionLayout==VK_IMAGE_LAYOUT_GENERAL;
 }
 void init(IDirect3DDevice9* d,const Outputs& a,const Outputs& b) {
  ldgf_depth::require(d&&eligible(a)&&eligible(b)&&
   a.device==b.device&&a.queue==b.queue&&
   a.width==b.width&&a.height==b.height&&
   a.currentDepth!=b.currentDepth&&a.motion!=b.motion&&
   a.currentDepth!=b.motion&&b.currentDepth!=a.motion&&
   a.previousColor!=b.previousColor&&a.currentColor!=b.currentColor&&
   a.currentColor!=b.previousColor&&b.currentColor!=a.previousColor,
   "F7 GPU consumer missing independently owned paired outputs");
  ldgf_depth::require(SUCCEEDED(d->QueryInterface(
   __uuidof(ID3D9VkInteropDevice),reinterpret_cast<void**>(interop.put())))
   &&interop.p,"F7 consumer DXVK interop unavailable");
  VkInstance instance{};
  interop->GetVulkanHandles(&instance,&physical,&device);
  interop->GetSubmissionQueue(&queue,nullptr,&family);
  ldgf_depth::require(instance&&physical&&device==a.device&&
   queue==a.queue,"F7 consumer device/queue mismatch");
  width=a.width;height=a.height;
  auto loader=GetModuleHandleW(L"vulkan-1.dll");
  ldgf_depth::require(loader!=nullptr,"F7 consumer Vulkan loader unavailable");
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
   GetProcAddress(loader,"vkGetInstanceProcAddr"));
  ldgf_depth::require(gipa!=nullptr,"F7 consumer Vulkan instance proc unavailable");
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
   gipa(instance,"vkGetDeviceProcAddr"));
  ldgf_depth::require(gdpa!=nullptr,"F7 consumer Vulkan device proc unavailable");
#define CO_LOAD(n) n=reinterpret_cast<PFN_##n>(gdpa(device,#n));ldgf_depth::require(n!=nullptr,"F7 consumer missing "#n)
  CO_LOAD(vkCreateCommandPool);CO_LOAD(vkDestroyCommandPool);
  CO_LOAD(vkResetCommandPool);CO_LOAD(vkAllocateCommandBuffers);
  CO_LOAD(vkBeginCommandBuffer);CO_LOAD(vkEndCommandBuffer);
  CO_LOAD(vkCreateFence);CO_LOAD(vkDestroyFence);CO_LOAD(vkResetFences);
  CO_LOAD(vkWaitForFences);CO_LOAD(vkGetFenceStatus);CO_LOAD(vkQueueSubmit);
  CO_LOAD(vkCreateBuffer);CO_LOAD(vkDestroyBuffer);
  CO_LOAD(vkGetBufferMemoryRequirements);CO_LOAD(vkAllocateMemory);
  CO_LOAD(vkFreeMemory);CO_LOAD(vkBindBufferMemory);
  CO_LOAD(vkMapMemory);CO_LOAD(vkUnmapMemory);
  CO_LOAD(vkCmdPipelineBarrier);CO_LOAD(vkCmdCopyImageToBuffer);
#undef CO_LOAD
  const auto memoryInfo=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
   gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
  ldgf_depth::require(memoryInfo!=nullptr,"F7 consumer memory properties unavailable");
  VkPhysicalDeviceMemoryProperties props{};memoryInfo(physical,&props);
  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  poolInfo.queueFamilyIndex=family;
  ldgf_depth::check(vkCreateCommandPool(device,&poolInfo,nullptr,&pool),
                    "F7 consumer command pool");
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount=1;
  ldgf_depth::check(vkAllocateCommandBuffers(device,&ai,&cmd),
                    "F7 consumer command buffer");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  ldgf_depth::check(vkCreateFence(device,&fi,nullptr,&fence),
                    "F7 consumer fence");
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=TotalBytes;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  ldgf_depth::check(vkCreateBuffer(device,&bi,nullptr,&stage),
                    "F7 consumer staging buffer");
  VkMemoryRequirements requirements{};
  vkGetBufferMemoryRequirements(device,stage,&requirements);
  uint32_t index=props.memoryTypeCount;
  for(uint32_t i=0;i<props.memoryTypeCount;++i){
   const auto flags=props.memoryTypes[i].propertyFlags;
   if((requirements.memoryTypeBits&(1u<<i))&&
      (flags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|
              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
      (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|
       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){index=i;break;}
  }
  ldgf_depth::require(index<props.memoryTypeCount,
                      "F7 consumer coherent staging unavailable");
  VkMemoryAllocateInfo allocate{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  allocate.allocationSize=requirements.size;allocate.memoryTypeIndex=index;
  ldgf_depth::check(vkAllocateMemory(device,&allocate,nullptr,&memory),
                    "F7 consumer staging allocation");
  ldgf_depth::check(vkBindBufferMemory(device,stage,memory,0),
                    "F7 consumer staging binding");
  initialized=true;
 }
 void record(const Outputs& a,const Outputs& b) {
  ldgf_depth::check(vkResetCommandPool(device,pool,0),
                    "F7 consumer reset command pool");
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&begin),
                    "F7 consumer command begin");
  // Retain two depth-motion pairs AND their four source-only RGBA8 colors.
  // These eight images belong to two Converter owners, not the game's RTs.
  const VkImage images[8]{
   a.currentDepth,a.motion,a.previousColor,a.currentColor,
   b.currentDepth,b.motion,b.previousColor,b.currentColor};
  VkImageMemoryBarrier barriers[8]{};
  for(unsigned n=0;n<8;++n){
   auto& x=barriers[n];x.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   x.image=images[n];
   x.oldLayout=(n%4u)>=2u?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                           VK_IMAGE_LAYOUT_GENERAL;
   x.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   x.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
   x.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   x.srcQueueFamilyIndex=x.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   x.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,8,barriers);
  for(uint32_t n=0;n<8u;++n){
   const uint32_t owner=n/4u,role=n%4u;
   const VkDeviceSize offset=owner*OneOutputBytes+
    (role==0u?0u:role==1u?DepthBytes:
     role==2u?DepthMotionBytes:DepthMotionBytes+ColorBytes);
   const VkDeviceSize pixelSize=role==1u?8u:4u;
   VkBufferImageCopy regions[ldgf_f7_pixels::Tiles]{};
   for(uint32_t t=0;t<ldgf_f7_pixels::Tiles;++t){
    auto& x=regions[t];
    x.bufferOffset=offset+VkDeviceSize(t)*
     ldgf_f7_pixels::PixelsPerTile*pixelSize;
    x.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    x.imageOffset={int32_t(ldgf_f7_pixels::offset(width,t%ldgf_f7_pixels::Grid)),
      int32_t(ldgf_f7_pixels::offset(height,t/ldgf_f7_pixels::Grid)),0};
    x.imageExtent={ldgf_f7_pixels::Tile,ldgf_f7_pixels::Tile,1};
   }
   vkCmdCopyImageToBuffer(cmd,images[n],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          stage,ldgf_f7_pixels::Tiles,regions);
  }
  for(unsigned n=0;n<8;++n){
   auto& x=barriers[n];
   x.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   x.newLayout=(n%4u)>=2u?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                           VK_IMAGE_LAYOUT_GENERAL;
   x.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   x.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
  }
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,8,barriers);
  ldgf_depth::check(vkEndCommandBuffer(cmd),"F7 consumer command end");
 }
public:
 Consumer()=default;
 Consumer(const Consumer&)=delete;
 Consumer& operator=(const Consumer&)=delete;
 ~Consumer(){
  if(!device||pending)return; // Never release a possibly in-flight resource.
  if(stage&&vkDestroyBuffer)vkDestroyBuffer(device,stage,nullptr);
  if(memory&&vkFreeMemory)vkFreeMemory(device,memory,nullptr);
  if(fence&&vkDestroyFence)vkDestroyFence(device,fence,nullptr);
  if(pool&&vkDestroyCommandPool)vkDestroyCommandPool(device,pool,nullptr);
 }
 bool gpuPending() const noexcept{return pending;}
 bool pollRetiredFence() noexcept {
  if(!pending)return true;
  if(!device||!vkGetFenceStatus||!fence||
     vkGetFenceStatus(device,fence)!=VK_SUCCESS)return false;
  pending=false;return true;
 }
 Receipt sample(IDirect3DDevice9* d,const Outputs& a,const Outputs& b){
  ldgf_depth::require(!pending,"F7 consumer previous fence incomplete");
  if(!initialized)init(d,a,b);
  ldgf_depth::require(eligible(a)&&eligible(b)&&
   device==a.device&&device==b.device&&
   queue==a.queue&&queue==b.queue&&
   width==a.width&&width==b.width&&
   height==a.height&&height==b.height,
   "F7 consumer output identity changed");
  record(a,b);
  Receipt r{};r.recorded=true;
  VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  info.commandBufferCount=1;info.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true; // Submission failures can leave queue ownership ambiguous.
  const VkResult status=vkQueueSubmit(queue,1,&info,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(status,"F7 consumer Vulkan submit");
  r.submitted=true;
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,250000000ull),
                    "F7 consumer fence timeout");
  pending=false;r.fenced=true;
  void* raw=nullptr;
  ldgf_depth::check(vkMapMemory(device,memory,0,TotalBytes,0,&raw),
                    "F7 consumer staging map");
  ldgf_depth::require(raw!=nullptr,"F7 consumer null staging mapping");
  const auto* bytes=static_cast<const uint8_t*>(raw);
  const uint64_t expected[2]{a.sampledFingerprint,b.sampledFingerprint};
  r.bytes=uint32_t(TotalBytes);
  for(unsigned slot=0;slot<2;++slot){
   const uint8_t* slice=bytes+slot*OneOutputBytes;
   uint64_t hash=14695981039346656037ull;
   for(VkDeviceSize i=0;i<DepthMotionBytes;++i){
    hash^=slice[i];hash*=1099511628211ull;
   }
   r.fingerprint[slot]=hash;
   if(hash==expected[slot])++r.matchedFingerprints;
   const float* z=reinterpret_cast<const float*>(slice);
   const float* flow=reinterpret_cast<const float*>(slice+DepthBytes);
   for(uint32_t j=0;j<ldgf_f7_pixels::Samples;++j){
    if(!std::isfinite(z[j])||z[j]<0.f||z[j]>1.000001f)
     ++r.motionInvalid;
    else if(z[j]<0.999999f)++r.depthMid;
    const float dx=flow[2*j],dy=flow[2*j+1];
    if(!std::isfinite(dx)||!std::isfinite(dy)||
       std::abs(dx)>float(width)||std::abs(dy)>float(height))
     ++r.motionInvalid;
    else if(std::hypot(dx,dy)>0.01f)++r.motionNonzero;
   }
   for(unsigned role=0;role<2;++role){
    const auto index=slot*2u+role;
    const auto* color=slice+DepthMotionBytes+role*ColorBytes;
    uint64_t hash=14695981039346656037ull;
    for(VkDeviceSize k=0;k<ColorBytes;++k){
     hash^=color[k];hash*=1099511628211ull;
    }
    if(colorBaselineRecorded&&colorHashBaseline[index]==hash)
     ++r.colorStable;
    colorHashBaseline[index]=hash;
    r.colorSamples+=ldgf_f7_pixels::Samples;
    for(uint32_t k=0;k<ldgf_f7_pixels::Samples;++k)
     if(color[4u*k]||color[4u*k+1u]||color[4u*k+2u])
      ++r.colorNonzero;
   }
  }
  colorBaselineRecorded=true;
  vkUnmapMemory(device,memory);
  ldgf_depth::check(vkResetFences(device,1,&fence),
                    "F7 consumer reset fence");
  ldgf_depth::require(r.matchedFingerprints==2u&&r.motionInvalid==0&&
                      r.depthMid>0&&r.colorSamples==6400u&&r.colorNonzero>0,"F7 consumer output contents mismatch");
  return r;
 }
};
} // namespace ldgf_f7_consumer
