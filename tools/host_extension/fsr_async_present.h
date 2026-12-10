// SPDX-License-Identifier: MIT
#pragma once
// Explicitly opt-in Host experiment: borrowed DXVK D3D9 Present color only.
// Bounded to 24 observations. No world/UI attestation, depth, FSR3 or Present
// override. Never free source COM or GPU owners before BOTH copy and DXVK
// return fences are proven complete. A Reset with in-flight work quarantines.
#include "depth_gpu.h"
#include "fsr_async_fences.h"
#include "fsr_source_pin.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <stdexcept>

namespace ldgf_fsr_async_present {
enum class Outcome : uint8_t { Disabled, Captured, Dropped, Refused };
constexpr uint32_t MaxObservations=24u;
// Captured only after the DXVK queue lock returns. The owner reports all
// entries once, after draining; no per-Present file I/O is introduced.
struct LockObservation {
 uint32_t view=0,slot=0,otherOwners=0;
 uint64_t uid=0,durationNs=0;
};
class Capture {
 enum class Waiting:uint8_t {None, CopyFence, ReturnFence, DXVKResource};
 using Surface=ldgf_depth::Ref<IDirect3DSurface9>;
 using Texture=ldgf_depth::Ref<ID3D9VkInteropTexture>;
 using Device=ldgf_depth::Ref<ID3D9VkInteropDevice>;
 struct Slot {
  VkImage privateImage{};
  VkDeviceMemory privateMemory{};
  VkCommandBuffer command{};
  VkFence copyFence{},returnFence{};
  ldgf_fsr_source_pin::Pin<IDirect3DSurface9,ID3D9VkInteropTexture> pin;
  IDirect3DSurface9* borrowed=nullptr;
  ldgf_fsr_async::Ticket ticket{};
  bool submitted=false,returnQueued=false,copyReady=false,used=false;
  Waiting waiting=Waiting::None;
 };
 Device dxvk_;
 VkInstance instance_{};
 VkPhysicalDevice physical_{};
 VkDevice device_{};
 VkQueue queue_{};
 uint32_t family_=0,width_=0,height_=0;
 VkFormat format_=VK_FORMAT_UNDEFINED;
 VkCommandPool pool_{};
 VkPhysicalDeviceMemoryProperties memory_{};
 ldgf_fsr_async::Ring ring_{};
 std::array<Slot,ldgf_fsr_async::slots> slots_{};
 uint32_t attempts_=0,captured_=0,dropped_=0,retired_=0;
 uint32_t copyNotReady_=0,returnNotReady_=0,dxvkStillBusy_=0;
 uint32_t markerRetireWhileBusy_=0,skippedDXVKBusyProbe_=0,busyQueryCalls_=0;
 uint64_t sourceFlushNs_=0,copyLockNs_=0,copySubmitNs_=0;
 uint64_t returnFlushNs_=0,markerLockNs_=0,markerSubmitNs_=0;
 uint64_t busyQueryNs_=0,pollCpuNs_=0;
 // Bounded one-sample-per-capture latency histogram. It is immutable
 // until the owner retires and never stores native GPU handles.
 std::array<LockObservation,MaxObservations> copyLockSamples_{};
 uint32_t copyLockSampleCount_=0;
 bool markerRetire_=false,fastMarkerRetire_=false;
 using Clock=std::chrono::steady_clock;
 static uint64_t elapsedNs(Clock::time_point earlier) noexcept {
  return static_cast<uint64_t>(
    std::chrono::duration_cast<std::chrono::nanoseconds>(
      Clock::now()-earlier).count());
 }
 bool failed_=false,ambiguous_=false;
 bool awaitingPresent_=false;
 uint32_t awaitingUid_=0;
 char refusal_[128]{"none"};
 // Check the live D3D9 interop object before ANY fence poll on a
 // previously acquired native VkDevice. An unchanged Host device ID is
 // not evidence that a wrapper preserved its internal GPU device.
 bool nativeMatches(IDirect3DDevice9* d) noexcept {
  if(!device_)return true; // No native work was possible yet.
  Device live;
  const bool queried=d&&SUCCEEDED(d->QueryInterface(
       __uuidof(ID3D9VkInteropDevice),
       reinterpret_cast<void**>(live.put())))&&live.p;
  if(!queried){
   std::snprintf(refusal_,sizeof(refusal_),"native_device_identity_unavailable");
   failed_=ambiguous_=true;return false;
  }
  VkInstance actualInstance{};
  VkPhysicalDevice actualPhysical{};
  VkDevice actualDevice{};
  VkQueue actualQueue{};
  uint32_t actualFamily=0;
  live->GetVulkanHandles(&actualInstance,&actualPhysical,&actualDevice);
  live->GetSubmissionQueue(&actualQueue,nullptr,&actualFamily);
  const bool match=actualInstance==instance_&&
       actualPhysical==physical_&&actualDevice==device_&&
       actualQueue==queue_&&actualFamily==family_;
  if(!match){
   std::snprintf(refusal_,sizeof(refusal_),"native_device_or_queue_changed");
   failed_=ambiguous_=true;
  }
  return match;
 }
#define PROC(x) PFN_##x x=nullptr
 PROC(vkCreateCommandPool);PROC(vkDestroyCommandPool);
 PROC(vkAllocateCommandBuffers);PROC(vkResetCommandBuffer);
 PROC(vkBeginCommandBuffer);PROC(vkEndCommandBuffer);
 PROC(vkCreateImage);PROC(vkDestroyImage);
 PROC(vkGetImageMemoryRequirements);PROC(vkAllocateMemory);
 PROC(vkFreeMemory);PROC(vkBindImageMemory);
 PROC(vkCreateFence);PROC(vkDestroyFence);PROC(vkResetFences);
 PROC(vkQueueSubmit);PROC(vkGetFenceStatus);
 PROC(vkCmdPipelineBarrier);PROC(vkCmdCopyImage);
#undef PROC
 void init(IDirect3DDevice9* d) {
  ldgf_depth::require(SUCCEEDED(d->QueryInterface(
      __uuidof(ID3D9VkInteropDevice),
      reinterpret_cast<void**>(dxvk_.put())))&&dxvk_.p,
      "async Present requires DXVK interop");
  dxvk_->GetVulkanHandles(&instance_,&physical_,&device_);
  dxvk_->GetSubmissionQueue(&queue_,nullptr,&family_);
  ldgf_depth::require(instance_&&physical_&&device_&&queue_,
                      "async Present native queue unavailable");
  // Wine/DXVK need not have loaded a vulkan-1.dll module yet.
  HMODULE loader=LoadLibraryW(L"vulkan-1.dll");
  ldgf_depth::require(loader!=nullptr,"async Vulkan loader unavailable");
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
      GetProcAddress(loader,"vkGetInstanceProcAddr"));
  ldgf_depth::require(gipa!=nullptr,"async Vulkan instance proc absent");
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
      gipa(instance_,"vkGetDeviceProcAddr"));
  ldgf_depth::require(gdpa!=nullptr,"async Vulkan device proc absent");
#define LOAD(x) x=reinterpret_cast<PFN_##x>(gdpa(device_,#x));ldgf_depth::require(x!=nullptr,#x)
  LOAD(vkCreateCommandPool);LOAD(vkDestroyCommandPool);
  LOAD(vkAllocateCommandBuffers);LOAD(vkResetCommandBuffer);
  LOAD(vkBeginCommandBuffer);LOAD(vkEndCommandBuffer);
  LOAD(vkCreateImage);LOAD(vkDestroyImage);
  LOAD(vkGetImageMemoryRequirements);LOAD(vkAllocateMemory);
  LOAD(vkFreeMemory);LOAD(vkBindImageMemory);
  LOAD(vkCreateFence);LOAD(vkDestroyFence);LOAD(vkResetFences);
  LOAD(vkQueueSubmit);LOAD(vkGetFenceStatus);
  LOAD(vkCmdPipelineBarrier);LOAD(vkCmdCopyImage);
#undef LOAD
  const auto props=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
      gipa(instance_,"vkGetPhysicalDeviceMemoryProperties"));
  ldgf_depth::require(props!=nullptr,"async physical memory proc absent");
  props(physical_,&memory_);
  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.queueFamilyIndex=family_;
  poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  ldgf_depth::check(vkCreateCommandPool(device_,&poolInfo,nullptr,&pool_),
                    "async command pool");
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool_;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount=ldgf_fsr_async::slots;
  std::array<VkCommandBuffer,ldgf_fsr_async::slots> commands{};
  ldgf_depth::check(vkAllocateCommandBuffers(device_,&ai,commands.data()),
                    "async command buffers");
  for(size_t i=0;i<slots_.size();++i)slots_[i].command=commands[i];
 }
 uint32_t memoryType(uint32_t mask) const {
  for(uint32_t i=0;i<memory_.memoryTypeCount;++i)
   if((mask&(1u<<i))&&
      (memory_.memoryTypes[i].propertyFlags&
       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)==VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
    return i;
  throw std::runtime_error("async private image device memory unavailable");
 }
 void allocate(VkFormat format,uint32_t width,uint32_t height) {
  ldgf_depth::require(width>=64u&&height>=64u&&width<=2560u&&height<=1440u,
                      "async source dimensions refused");
  ldgf_depth::require(format==VK_FORMAT_B8G8R8A8_UNORM||
                      format==VK_FORMAT_R8G8B8A8_UNORM,
                      "async source format refused");
  width_=width;height_=height;format_=format;
  for(auto& slot:slots_) {
   VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
   ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;
   ci.extent={width,height,1};ci.mipLevels=1;ci.arrayLayers=1;
   ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;
   ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
   ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
   ldgf_depth::check(vkCreateImage(device_,&ci,nullptr,&slot.privateImage),
                     "async private image");
   VkMemoryRequirements req{};
   vkGetImageMemoryRequirements(device_,slot.privateImage,&req);
   VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
   a.allocationSize=req.size;a.memoryTypeIndex=memoryType(req.memoryTypeBits);
   ldgf_depth::check(vkAllocateMemory(device_,&a,nullptr,&slot.privateMemory),
                     "async private image memory");
   ldgf_depth::check(vkBindImageMemory(device_,slot.privateImage,
                                      slot.privateMemory,0),"async image bind");
   VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   ldgf_depth::check(vkCreateFence(device_,&fi,nullptr,&slot.copyFence),
                     "async copy fence");
   ldgf_depth::check(vkCreateFence(device_,&fi,nullptr,&slot.returnFence),
                     "async DXVK return fence");
  }
 }
 void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout old,
              VkImageLayout next,VkAccessFlags from,VkAccessFlags to,
              VkPipelineStageFlags src,VkPipelineStageFlags dst) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout=old;b.newLayout=next;b.srcAccessMask=from;b.dstAccessMask=to;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(cmd,src,dst,0,0,nullptr,0,nullptr,1,&b);
 }
 void record(Slot& s,VkImage source) {
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(s.command,&bi),
                    "async present begin");
  barrier(s.command,s.privateImage,VK_IMAGE_LAYOUT_UNDEFINED,
          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkImageCopy c{};
  c.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  c.dstSubresource=c.srcSubresource;c.extent={width_,height_,1};
  vkCmdCopyImage(s.command,source,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 s.privateImage,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&c);
  barrier(s.command,s.privateImage,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  ldgf_depth::check(vkEndCommandBuffer(s.command),"async present end");
 }
 bool pollSlot(Slot& s) {
  if(!s.submitted)return true;
  const VkResult copy=vkGetFenceStatus(device_,s.copyFence);
  if(copy==VK_NOT_READY){
   s.waiting=Waiting::CopyFence;++copyNotReady_;return false;
  }
  ldgf_depth::check(copy,"async copy completion");
  if(!s.copyReady){
   ldgf_depth::require(ring_.copyFence(s.ticket,ldgf_fsr_async::Fence::Signaled),
                       "async copy ticket mismatch");
   s.copyReady=true;
  }
  if(!s.returnQueued){
   s.waiting=Waiting::ReturnFence;return false;
  }
  const VkResult returned=vkGetFenceStatus(device_,s.returnFence);
  if(returned==VK_NOT_READY){
   s.waiting=Waiting::ReturnFence;++returnNotReady_;return false;
  }
  ldgf_depth::check(returned,"async DXVK return marker");
  // D3D9 backbuffer may stay busy due to *later* game rendering.
  // That is not the external copy/return lease still being alive.
  // In the separate marker-retirement research variant, the copy fence
  // and independent return marker have BOTH signaled. DXVK 2.6.1
  // lockSubmission() synchronizes the internal submission queue before
  // acquiring the graphics queue lock, so a marker after return Flush
  // cannot overtake that restore's Vulkan submission on this queue.
  // Fast-marker experiment omits this *additional* D3D9 resource-busy
  // query. DXVK WaitForResource(DONOTWAIT) is not free: it can synchronize
  // the D3D9 command stream or hint a flush despite being nonblocking.
  // Both native queue fences and DXVK restore completion are already
  // required above; this mode never infers whether later DXVK work
  // currently uses the backbuffer.
  if(fastMarkerRetire_){
   ++skippedDXVKBusyProbe_;
  }else{
   const auto busyStart=Clock::now();
   const bool idle=dxvk_->WaitForResource(s.borrowed,D3DLOCK_DONOTWAIT);
   busyQueryNs_+=elapsedNs(busyStart);
   ++busyQueryCalls_;
   if(!idle){
    ++dxvkStillBusy_;
    if(!markerRetire_){
     s.waiting=Waiting::DXVKResource;return false;
    }
    ++markerRetireWhileBusy_;
   }
  }
  ldgf_depth::require(ring_.discardCompleted(s.ticket),
                      "async source owner retirement refused");
  s.pin.release();
  s.borrowed=nullptr;
  s.submitted=s.returnQueued=s.copyReady=false;
  s.waiting=Waiting::None;
  ++retired_;
  return true;
 }
 void destroy() noexcept {
  if(!device_)return;
  for(auto& s:slots_){
   if(s.copyFence&&vkDestroyFence)vkDestroyFence(device_,s.copyFence,nullptr);
   if(s.returnFence&&vkDestroyFence)vkDestroyFence(device_,s.returnFence,nullptr);
   if(s.privateImage&&vkDestroyImage)vkDestroyImage(device_,s.privateImage,nullptr);
   if(s.privateMemory&&vkFreeMemory)vkFreeMemory(device_,s.privateMemory,nullptr);
   s.pin.release();
  }
  if(pool_&&vkDestroyCommandPool)vkDestroyCommandPool(device_,pool_,nullptr);
 }
public:
 explicit Capture(bool markerRetire=false,bool fastMarkerRetire=false):
   markerRetire_(markerRetire),fastMarkerRetire_(markerRetire&&fastMarkerRetire){}
 Capture(const Capture&)=delete;
 Capture& operator=(const Capture&)=delete;
 ~Capture(){
  // The Host must detach/leak this whole object if the VkDevice is no
  // longer known live or any native submission/return is ambiguous.
  if(!ambiguous_&&!ring_.occupied())destroy();
 }
 bool poll() noexcept {
  const auto start=Clock::now();
  if(!device_||ambiguous_){
   pollCpuNs_+=elapsedNs(start);
   return !ambiguous_&&ring_.occupied()==0;
  }
  try{
   for(auto& slot:slots_)pollSlot(slot);
   pollCpuNs_+=elapsedNs(start);
   return ring_.occupied()==0;
  }catch(...){
   pollCpuNs_+=elapsedNs(start);
   failed_=ambiguous_=true;return false;
  }
 }
 Outcome beforePresent(IDirect3DDevice9* d,uint32_t generation,
                       uint32_t ordinal,uint32_t uid) noexcept {
  // A missing AfterPresent means actual D3D9 source continuity is unknown.
  if(awaitingPresent_){
   std::snprintf(refusal_,sizeof(refusal_),"missing_AfterPresent");
   failed_=true;ambiguous_=true;return Outcome::Refused;
  }
  if(failed_||attempts_>=MaxObservations)return Outcome::Disabled;
  ldgf_fsr_async::Ticket acquired{};
  bool transitionRequested=false;
  try{
   ldgf_depth::require(d&&generation&&ordinal&&uid,
                       "async Present invalid observation");
   if(!device_)init(d);
   ldgf_depth::require(nativeMatches(d),
                       "async native device identity changed");
   poll();
   ldgf_depth::require(!failed_,"async source polling failed");
   const ldgf_fsr_async::Identity key{
     generation,ordinal,uid,
     static_cast<uint64_t>(reinterpret_cast<uintptr_t>(device_)),
     static_cast<uint64_t>(reinterpret_cast<uintptr_t>(queue_))};
   const auto ticket=ring_.reserve(key);
   if(!ticket){
    if(ring_.occupied()==ldgf_fsr_async::slots&&ring_.skipAtCapacity(key)){
     ++attempts_;++dropped_;
     awaitingPresent_=true;awaitingUid_=uid;
     return Outcome::Dropped;
    }
    throw std::runtime_error("async source lease refused");
   }
   acquired=ticket;
   auto& s=slots_[ticket.slot];
   ldgf_depth::require(!s.submitted,"async source slot reused too early");
   if(s.used){
    ldgf_depth::check(vkResetFences(device_,1,&s.copyFence),
                      "async copy fence rearm");
    ldgf_depth::check(vkResetFences(device_,1,&s.returnFence),
                      "async return fence rearm");
    ldgf_depth::check(vkResetCommandBuffer(s.command,0),
                      "async command rearm");
   }
   Surface surface;
   ldgf_depth::require(SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,
                                                surface.put()))&&surface.p,
                       "async primary backbuffer absent");
   Texture texture;
   ldgf_depth::require(SUCCEEDED(surface.p->QueryInterface(
      __uuidof(ID3D9VkInteropTexture),
      reinterpret_cast<void**>(texture.put())))&&texture.p,
      "async native backbuffer absent");
   VkImage native{};
   VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
   VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
   ldgf_depth::require(SUCCEEDED(texture->GetVulkanImageInfo(
      &native,&layout,&info))&&native,
      "async source image identity absent");
   ldgf_depth::require(info.imageType==VK_IMAGE_TYPE_2D&&
      info.extent.depth==1&&info.samples==VK_SAMPLE_COUNT_1_BIT&&
      info.mipLevels==1&&info.arrayLayers==1&&
      (info.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)!=0&&
      layout!=VK_IMAGE_LAYOUT_UNDEFINED,
      "async incompatible source properties");
   if(!width_)allocate(info.format,info.extent.width,info.extent.height);
   ldgf_depth::require(width_==info.extent.width&&
      height_==info.extent.height&&format_==info.format,
      "async source changed size/format during lease");
   ldgf_depth::require(s.pin.hold(surface.p,texture.p),
                       "async source COM pin refused");
   s.borrowed=surface.p;s.ticket=ticket;s.used=true;
   s.waiting=Waiting::None;
   record(s,native);
   const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   // From here the DXVK CS thread or GPU may own this native image.
   // A later failure must quarantine this slot, even if vkQueueSubmit
   // never reports success.
   transitionRequested=true;
   auto stage=Clock::now();
   dxvk_->TransitionTextureLayout(texture.p,&range,layout,
                                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   dxvk_->FlushRenderingCommands(); // CS thread drain, not a GPU wait
   sourceFlushNs_+=elapsedNs(stage);
   VkSubmitInfo copy{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   copy.commandBufferCount=1;copy.pCommandBuffers=&s.command;
   stage=Clock::now();
   dxvk_->LockSubmissionQueue();
   const uint64_t lockCostNs=elapsedNs(stage);
   copyLockNs_+=lockCostNs;
   if(copyLockSampleCount_<copyLockSamples_.size()){
    const uint32_t other=ring_.occupied()-1u; // reserved ticket included
    copyLockSamples_[copyLockSampleCount_++]={
      ordinal,ticket.slot,other,uid,lockCostNs
    };
   }
   stage=Clock::now();
   s.submitted=true; // even a failed submission must be quarantined
   const VkResult submitted=vkQueueSubmit(queue_,1,&copy,s.copyFence);
   dxvk_->ReleaseSubmissionQueue();
   copySubmitNs_+=elapsedNs(stage);
   // Even on a failed native submit, request the original DXVK layout
   // back before checking status. The whole slot remains quarantined if
   // submission status or the return marker is uncertain.
   stage=Clock::now();
   dxvk_->TransitionTextureLayout(texture.p,&range,
      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,layout);
   dxvk_->FlushRenderingCommands();
   returnFlushNs_+=elapsedNs(stage);
   ldgf_depth::check(submitted,"async native source submit");
   ldgf_depth::require(ring_.submitted(ticket,true),
                       "async source ring submit refused");
   VkSubmitInfo marker{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   stage=Clock::now();
   dxvk_->LockSubmissionQueue();
   markerLockNs_+=elapsedNs(stage);
   stage=Clock::now();
   const VkResult marked=vkQueueSubmit(queue_,1,&marker,s.returnFence);
   dxvk_->ReleaseSubmissionQueue();
   markerSubmitNs_+=elapsedNs(stage);
   ldgf_depth::check(marked,"async DXVK return marker");
   s.returnQueued=true;
   ++attempts_;++captured_;
   awaitingPresent_=true;awaitingUid_=uid;
   return Outcome::Captured;
  }catch(...){
   // Capture the precise refusal before the native exception is swallowed
   // by this noexcept Host callback. Stable single-token text for logs.
   try{throw;}
   catch(const std::exception& error){
    std::snprintf(refusal_,sizeof(refusal_),"%s",error.what());
   }catch(...){
    std::snprintf(refusal_,sizeof(refusal_),"unknown_native_failure");
   }
   for(char* p=refusal_;*p;++p)
    if(*p==' '||*p=='\n'||*p=='\r'||*p=='\t')*p='_';
   failed_=true;
   if(!transitionRequested&&acquired){
    // Native Vulkan work never began: return the slot and COM pins
    // without pretending that any fence has retired.
    auto& s=slots_[acquired.slot];
    if(ring_.cancelUnsubmitted(acquired)){
     s.pin.release();
     s.borrowed=nullptr;
     s.submitted=s.returnQueued=s.copyReady=false;
    }else ambiguous_=true;
   }
   // A queued layout transition, failed submit, or poisoned ring has an
   // uncertain owner. Never destruct its COM/Vulkan graph at teardown.
   if(transitionRequested||ring_.poisoned())ambiguous_=true;
   return Outcome::Refused;
  }
 }
 // A failed or missing actual D3D9 Present invalidates history. No
 // later ordinal may be captured, but already-submitted GPU work may
 // still retire on a live-device AfterPresent/BeforeReset callback.
 bool afterPresent(IDirect3DDevice9* d,uint32_t uid,
                   bool orderedAndSucceeded) noexcept {
  const bool sameDevice=nativeMatches(d);
  if(!awaitingPresent_)return sameDevice;
  const bool valid=sameDevice&&orderedAndSucceeded&&uid==awaitingUid_;
  awaitingPresent_=false;awaitingUid_=0;
  if(!valid){
   // D3D9 Present failure may mean device loss. Neither the native queue
   // nor its VkFence objects can be assumed live after this callback.
   failed_=ambiguous_=true;
   if(sameDevice)
    std::snprintf(refusal_,sizeof(refusal_),"Present_failed_or_unpaired");
  }
  return valid;
 }
 const char* refusal()const noexcept{return refusal_;}
 // Only use with a valid Host callback's device. A reset with changed
 // native handles must quarantine rather than poll the retired VkDevice.
 bool liveDeviceMatches(IDirect3DDevice9* d)noexcept{
  return nativeMatches(d);
 }
 bool drained() const noexcept{return !ambiguous_&&ring_.occupied()==0;}
 bool exhausted()const noexcept{return attempts_>=MaxObservations;}
 bool failed()const noexcept{return failed_;}
 uint32_t captures()const noexcept{return captured_;}
 uint32_t drops()const noexcept{return dropped_;}
 uint32_t retired()const noexcept{return retired_;}
 uint32_t outstanding()const noexcept{return ring_.occupied();}
 uint32_t waitingCopy()const noexcept {
  uint32_t n=0;for(const auto& s:slots_)
   if(s.submitted&&s.waiting==Waiting::CopyFence)++n;
  return n;
 }
 uint32_t waitingReturn()const noexcept {
  uint32_t n=0;for(const auto& s:slots_)
   if(s.submitted&&s.waiting==Waiting::ReturnFence)++n;
  return n;
 }
 uint32_t waitingDXVK()const noexcept {
  uint32_t n=0;for(const auto& s:slots_)
   if(s.submitted&&s.waiting==Waiting::DXVKResource)++n;
  return n;
 }
 uint32_t copyNotReadyPolls()const noexcept{return copyNotReady_;}
 uint32_t returnNotReadyPolls()const noexcept{return returnNotReady_;}
 uint32_t dxvkBusyPolls()const noexcept{return dxvkStillBusy_;}
 bool markerRetirement()const noexcept{return markerRetire_;}
 uint32_t markerRetiresWhileBusy()const noexcept {
  return markerRetireWhileBusy_;
 }
 bool fastMarkerRetirement()const noexcept{return fastMarkerRetire_;}
 uint32_t skippedDXVKBusyProbes()const noexcept{
  return skippedDXVKBusyProbe_;
 }
 // CPU wall-clock only (not GPU execution time). Report each stage
 // separately; a queue-lock operation can internally synchronize DXVK.
 uint64_t sourceFlushUs()const noexcept{return sourceFlushNs_/1000u;}
 uint64_t copyLockUs()const noexcept{return copyLockNs_/1000u;}
 uint32_t copyLockSamples()const noexcept{return copyLockSampleCount_;}
 LockObservation copyLockObservation(uint32_t index)const noexcept{
  return index<copyLockSampleCount_?copyLockSamples_[index]:LockObservation{};
 }
 uint64_t copyLockFirstUs()const noexcept{
  return copyLockSampleCount_?copyLockSamples_[0].durationNs/1000u:0;
 }
 uint64_t copyLockRestUs()const noexcept{
  return copyLockSampleCount_>1?
    (copyLockNs_-copyLockSamples_[0].durationNs)/1000u:0;
 }
 uint64_t copyLockMaxUs()const noexcept{
  uint64_t maximum=0;
  for(uint32_t i=0;i<copyLockSampleCount_;++i)
   maximum=std::max(maximum,copyLockSamples_[i].durationNs);
  return maximum/1000u;
 }
 uint32_t copyLockSlow1ms()const noexcept{
  uint32_t n=0;
  for(uint32_t i=0;i<copyLockSampleCount_;++i)
   if(copyLockSamples_[i].durationNs>=1000000u)++n;
  return n;
 }
 uint64_t copyLockPercentileUs(uint32_t percentile)const noexcept{
  if(!copyLockSampleCount_||percentile<1||percentile>100)return 0;
  std::array<uint64_t,MaxObservations> sorted{};
  for(uint32_t i=0;i<copyLockSampleCount_;++i)
   sorted[i]=copyLockSamples_[i].durationNs;
  std::sort(sorted.begin(),sorted.begin()+copyLockSampleCount_);
  const uint32_t rank=
    (copyLockSampleCount_*percentile+99u)/100u-1u;
  return sorted[rank]/1000u;
 }
 uint64_t copyLockP50Us()const noexcept{
  return copyLockPercentileUs(50);
 }
 uint64_t copyLockP95Us()const noexcept{
  return copyLockPercentileUs(95);
 }
 uint64_t copySubmitUs()const noexcept{return copySubmitNs_/1000u;}
 uint64_t returnFlushUs()const noexcept{return returnFlushNs_/1000u;}
 uint64_t markerLockUs()const noexcept{return markerLockNs_/1000u;}
 uint64_t markerSubmitUs()const noexcept{return markerSubmitNs_/1000u;}
 uint64_t busyQueryUs()const noexcept{return busyQueryNs_/1000u;}
 uint64_t pollCpuUs()const noexcept{return pollCpuNs_/1000u;}
 uint32_t busyQueryCalls()const noexcept{return busyQueryCalls_;}
};
} // namespace ldgf_fsr_async_present
