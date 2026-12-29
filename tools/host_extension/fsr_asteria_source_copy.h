// SPDX-License-Identifier: MIT
#pragma once
// Vulkan-native, PRESENTER-ISOLATED GPU copy of pinned F7 R32F+RG32F inputs.
// F7 images remain in GENERAL for the original SDK/Converter. New independent
// images become SHADER_READ_ONLY_OPTIMAL for Asteria V2. This component
// records commands ONLY, never submits, waits, modifies game Present, or
// invents an Acquire ticket. The caller MUST retain both source owners until
// its GPU completion fence and the destination lease until the real Asteria
// release callback. No implicit cross-queue ownership transfer.
#include <vulkan/vulkan.h>
#include "fsr_asteria_v2_provider.h"
#include "fsr_c03_queue_sharing_plan.h"
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
namespace ldgf_asteria_copy {
inline void require(bool ok,const char* reason){
 if(!ok)throw std::runtime_error(reason);
}
inline void check(VkResult value,const char* reason){
 if(value!=VK_SUCCESS)throw std::runtime_error(reason);
}
struct Dispatch {
 PFN_vkCreateImage createImage{};
 PFN_vkDestroyImage destroyImage{};
 PFN_vkGetImageMemoryRequirements imageMemory{};
 PFN_vkAllocateMemory allocate{};
 PFN_vkFreeMemory free{};
 PFN_vkBindImageMemory bind{};
 PFN_vkCmdPipelineBarrier barrier{};
 PFN_vkCmdCopyImage copy{};
 PFN_vkCreateFence createFence{};
 PFN_vkDestroyFence destroyFence{};
 PFN_vkCreateSemaphore createSemaphore{};
 PFN_vkDestroySemaphore destroySemaphore{};
 PFN_vkGetFenceStatus fenceStatus{};
 bool complete()const noexcept {
  return createImage&&destroyImage&&imageMemory&&allocate&&free&&bind&&
         barrier&&copy&&createFence&&destroyFence&&
         createSemaphore&&destroySemaphore&&fenceStatus;
 }
 static Dispatch fromDevice(VkDevice device,PFN_vkGetDeviceProcAddr get){
  require(device&&get,"Asteria copy Vulkan dispatch unavailable");
  Dispatch f{};
#define GET(member,symbol) f.member=reinterpret_cast<PFN_##symbol>(get(device,#symbol))
  GET(createImage,vkCreateImage);GET(destroyImage,vkDestroyImage);
  GET(imageMemory,vkGetImageMemoryRequirements);
  GET(allocate,vkAllocateMemory);GET(free,vkFreeMemory);
  GET(bind,vkBindImageMemory);
  GET(barrier,vkCmdPipelineBarrier);GET(copy,vkCmdCopyImage);
  GET(createFence,vkCreateFence);GET(destroyFence,vkDestroyFence);
  GET(fenceStatus,vkGetFenceStatus);
  GET(createSemaphore,vkCreateSemaphore);
  GET(destroySemaphore,vkDestroySemaphore);
#undef GET
  require(f.complete(),"Asteria source copy Vulkan functions missing");
  return f;
 }
};
struct Source {
 VkImage image{};
 VkFormat format=VK_FORMAT_UNDEFINED;
 VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
 std::uint32_t width=0,height=0,queueFamily=UINT32_MAX;
 std::uint64_t generation=0,owner=0;
 bool producerFenceCompleted=false;
 // Must originate from the source image create contract. Vulkan cannot
 // query creation usage flags from an arbitrary external VkImage.
 VkImageUsageFlags originalUsage=0;
 // Explicit alternative for an independent *private converter output*:
 // its real producer VkQueueSubmit has already been queued on the SAME
 // queue before the private clone copy. No CPU fence completion is
 // claimed; a producer-shader-write -> clone-transfer-read barrier in
 // the clone command is required for GPU memory visibility.
 bool producerQueuedEarlierSameQueue=false;
};
enum class Stage : std::uint8_t {
 Empty,Allocated,Recorded,Submitted,Ready,Leased,Retired,Quarantined
};
class Lease {
 VkDevice device_{};
 Dispatch f_{};
 VkPhysicalDeviceMemoryProperties memory_{};
 Source depth_{},motion_{};
 // Bound to the exact native VkDevice and verified physical queue-family
 // indices. The original DXVK Source images are never recreated.
 ldgf_c03_queue_sharing::Plan queuePlan_{};
 struct Image {VkImage handle{};VkDeviceMemory memory{};};
 Image depthCopy_{},motionCopy_{};
 Stage stage_=Stage::Empty;
 std::uint32_t width_=0,height_=0;
 std::uint64_t generation_=0;
 std::uint64_t submittedValue_=0;
 // Borrowed producer fence: MUST be the actual vkQueueSubmit fence for
 // THIS copy command buffer, never reset/destroyed until Lease retires.
 VkFence copyCompletionFence_{};
 bool copyFenceOwned_=false;
 bool copyFenceObserved_=false;
 // Two distinct real binary semaphores signaled by the SAME private
 // clone VkQueueSubmit as its completion fence. The SDK must consume
 // each exactly once (graphics + interpolation) while retaining this
 // Lease until both its GPU and Layer reader lifetimes have retired.
 VkSemaphore graphicsReady_{},interpolationReady_{};
 const ldgf_asteria_v2::CallbackLease* presenterReceipt_=nullptr;
 VkFence lastUseFence_{};
 static bool valid(const Source& s,VkFormat format) noexcept {
  return s.image&&s.format==format&&
    s.layout==VK_IMAGE_LAYOUT_GENERAL&&
    s.width>=64&&s.height>=64&&s.width<=4096&&s.height<=4096&&
    s.queueFamily!=UINT32_MAX&&s.generation&&s.owner&&
    // Claim exactly one: CPU-observed fence OR prior same-queue submit.
    // Both simultaneously would falsify the native completion mode.
    (s.producerFenceCompleted!=s.producerQueuedEarlierSameQueue)&&
    (s.originalUsage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)!=0;
 }
 void releaseResources()noexcept {
  // A dedicated clone fence belongs to this Lease, NOT to the converter
  // three-slot ring, and stays alive through all presenter GPU readers.
  if(copyFenceOwned_&&copyCompletionFence_&&f_.destroyFence)
   f_.destroyFence(device_,copyCompletionFence_,nullptr);
  copyCompletionFence_=VK_NULL_HANDLE;copyFenceOwned_=false;
  if(graphicsReady_&&f_.destroySemaphore)
   f_.destroySemaphore(device_,graphicsReady_,nullptr);
  if(interpolationReady_&&f_.destroySemaphore)
   f_.destroySemaphore(device_,interpolationReady_,nullptr);
  graphicsReady_=interpolationReady_=VK_NULL_HANDLE;
  for(auto* image:{&motionCopy_,&depthCopy_}){
   if(image->handle&&f_.destroyImage)f_.destroyImage(device_,image->handle,nullptr);
   if(image->memory&&f_.free)f_.free(device_,image->memory,nullptr);
   *image={};
  }
 }
 Image allocate(VkFormat format){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;
  ci.extent={width_,height_,1};ci.mipLevels=ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  // Sharing is a creation-time property, not a late ownership barrier.
  // If Asteria graphics or async compute differs from DXVK producer,
  // create PRIVATE clone images as CONCURRENT across the unique set.
  require(queuePlan_.valid(),"Asteria clone queue topology missing");
  ci.sharingMode=queuePlan_.concurrent()?
     VK_SHARING_MODE_CONCURRENT:VK_SHARING_MODE_EXCLUSIVE;
  if(queuePlan_.concurrent()){
   ci.queueFamilyIndexCount=queuePlan_.count;
   ci.pQueueFamilyIndices=queuePlan_.families.data();
  }
  ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|
           VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_STORAGE_BIT;
  Image image{};
  check(f_.createImage(device_,&ci,nullptr,&image.handle),
        "Asteria source copy image allocation");
  VkMemoryRequirements req{};
  f_.imageMemory(device_,image.handle,&req);
  std::uint32_t type=memory_.memoryTypeCount;
  for(std::uint32_t i=0;i<memory_.memoryTypeCount;++i){
   if((req.memoryTypeBits&(1u<<i))&&
      (memory_.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)){
    type=i;break;
   }
  }
  if(type==memory_.memoryTypeCount){
   f_.destroyImage(device_,image.handle,nullptr);
   throw std::runtime_error("Asteria source copy device-local memory missing");
  }
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;ai.memoryTypeIndex=type;
  try{
   check(f_.allocate(device_,&ai,nullptr,&image.memory),
         "Asteria source copy memory allocation");
   check(f_.bind(device_,image.handle,image.memory,0),
         "Asteria source copy memory bind");
  }catch(...){
   if(image.memory)f_.free(device_,image.memory,nullptr);
   f_.destroyImage(device_,image.handle,nullptr);
   throw;
  }
  return image;
 }
 void barriers(VkCommandBuffer cmd,bool forward){
  VkImageMemoryBarrier b[4]{};
  const VkImage images[4]{depth_.image,motion_.image,
                          depthCopy_.handle,motionCopy_.handle};
  for(std::uint32_t i=0;i<4;++i){
   auto& v=b[i];v.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   v.image=images[i];
   v.srcQueueFamilyIndex=v.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   if(forward){
    v.oldLayout=i<2?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED;
    v.newLayout=i<2?VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    v.srcAccessMask=i<2?(VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT):0;
    v.dstAccessMask=i<2?VK_ACCESS_TRANSFER_READ_BIT:VK_ACCESS_TRANSFER_WRITE_BIT;
   }else{
    v.oldLayout=i<2?VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    v.newLayout=i<2?VK_IMAGE_LAYOUT_GENERAL:
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    v.srcAccessMask=i<2?VK_ACCESS_TRANSFER_READ_BIT:VK_ACCESS_TRANSFER_WRITE_BIT;
    v.dstAccessMask=i<2?(VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT):
                     VK_ACCESS_SHADER_READ_BIT;
   }
  }
  f_.barrier(cmd,forward?VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:
                       VK_PIPELINE_STAGE_TRANSFER_BIT,
             forward?VK_PIPELINE_STAGE_TRANSFER_BIT:
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
             0,0,nullptr,0,nullptr,4,b);
 }
public:
 Lease()=default;
 Lease(const Lease&)=delete;
 Lease& operator=(const Lease&)=delete;
 ~Lease(){
  // UNKNOWN GPU work or an outstanding Asteria lease must not be freed.
  // Resources are intentionally quarantined until the owner and VkDevice
  // themselves are retired. The Host must retain this object on failure.
  if(stage_==Stage::Submitted||stage_==Stage::Leased||
     stage_==Stage::Quarantined)return;
  releaseResources();
 }
 unsigned pixelWidth()const noexcept{return width_;}
 unsigned pixelHeight()const noexcept{return height_;}
 Stage stage()const noexcept{return stage_;}
 std::uint64_t generation()const noexcept{return generation_;}
 bool nativeQueueTopologyBound()const noexcept{
  return queuePlan_.valid()&&stage_!=Stage::Empty&&stage_!=Stage::Quarantined;
 }
 bool gpuCopyFenceVerified()const noexcept {
  return copyFenceObserved_&&(stage_==Stage::Ready||stage_==Stage::Leased||
                              stage_==Stage::Retired);
 }
 const ldgf_c03_queue_sharing::Plan& queuePlan()const noexcept{
  return queuePlan_;
 }
 VkImage depthImage()const noexcept {
  return (stage_==Stage::Ready||stage_==Stage::Leased)?depthCopy_.handle:VK_NULL_HANDLE;
 }
 VkImage motionImage()const noexcept {
  return (stage_==Stage::Ready||stage_==Stage::Leased)?motionCopy_.handle:VK_NULL_HANDLE;
 }
 // Queue-ordered, NOT CPU-fenced: only valid after the real source
 // clone VkQueueSubmit has been enqueued on the exact producer VkQueue.
 // Exposing handles is NOT a native Layer admission or HUD proof.
 VkImage queuedDepthImage()const noexcept{
  return stage_==Stage::Submitted&&copyFenceOwned_&&
    graphicsReady_&&interpolationReady_?depthCopy_.handle:VK_NULL_HANDLE;
 }
 VkImage queuedMotionImage()const noexcept{
  return stage_==Stage::Submitted&&copyFenceOwned_&&
    graphicsReady_&&interpolationReady_?motionCopy_.handle:VK_NULL_HANDLE;
 }
 // Record on the SAME Vulkan queue family as both original F7 sources.
 void init(VkDevice device,const Dispatch& functions,
           const VkPhysicalDeviceMemoryProperties& properties,
           const Source& depth,const Source& motion,
           const ldgf_c03_queue_sharing::Plan& sharing){
  require(stage_==Stage::Empty&&device&&functions.complete()&&
    sharing.valid()&&
    sharing.device==static_cast<std::uint64_t>(
      reinterpret_cast<std::uintptr_t>(device))&&
    sharing.producerFamily==depth.queueFamily&&
    valid(depth,VK_FORMAT_R32_SFLOAT)&&
    valid(motion,VK_FORMAT_R32G32_SFLOAT)&&
    depth.image!=motion.image&&
    depth.width==motion.width&&depth.height==motion.height&&
    depth.generation==motion.generation&&
    depth.owner==motion.owner&&
    depth.producerFenceCompleted==motion.producerFenceCompleted&&
    depth.producerQueuedEarlierSameQueue==motion.producerQueuedEarlierSameQueue&&
    depth.queueFamily==motion.queueFamily,
    "Asteria source lease invalid private fenced images or queue generation");
  device_=device;f_=functions;memory_=properties;
  queuePlan_=sharing;
  depth_=depth;motion_=motion;width_=depth.width;height_=depth.height;
  generation_=depth.generation;
  stage_=Stage::Allocated;
  depthCopy_=allocate(VK_FORMAT_R32_SFLOAT);
  motionCopy_=allocate(VK_FORMAT_R32G32_SFLOAT);
 }
 void record(VkCommandBuffer cmd){
  require(stage_==Stage::Allocated&&cmd,
          "Asteria source copy requires allocated image owners");
  barriers(cmd,true);
  for(std::uint32_t i=0;i<2;++i){
   VkImageCopy region{};
   region.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   region.dstSubresource=region.srcSubresource;
   region.extent={width_,height_,1};
   f_.copy(cmd,i?motion_.image:depth_.image,
    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    i?motionCopy_.handle:depthCopy_.handle,
    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
  }
  barriers(cmd,false);
  stage_=Stage::Recorded;
 }
 // Call immediately BEFORE vkQueueSubmit(cmd, fence). An uncertain or
 // failed queue submission MUST quarantine this owner; never assign a
 // guessed sequence or already signaled unrelated fence as GPU proof.
 void submitted(VkDevice device,VkFence copyFence,
                std::uint64_t completionValue) {
  require(stage_==Stage::Recorded&&completionValue&&copyFence&&
          device==device_&&!copyCompletionFence_&&f_.fenceStatus&&
          f_.fenceStatus(device_,copyFence)==VK_NOT_READY,
          "Asteria source copy needs real unsignaled VkQueueSubmit fence");
  copyCompletionFence_=copyFence;
  submittedValue_=completionValue;
  stage_=Stage::Submitted;
 }
 // Called only after recording the PRIVATE copy; gives the Lease an
 // unsignaled, never-reused VkFence. This is the correct path when the
 // converter's command-buffer slot can be recycled while the Layer
 // retains independent image owners.
 void armOwnedCopyFence(std::uint64_t completionValue){
  require(stage_==Stage::Recorded&&!copyCompletionFence_&&
          !graphicsReady_&&!interpolationReady_&&
          f_.createFence&&f_.destroyFence&&
          f_.createSemaphore&&f_.destroySemaphore,
          "Asteria clone cannot own new source GPU ready semaphores");
  VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkSemaphoreCreateInfo readyInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  VkFence fence{};
  VkSemaphore graphics{},interpolation{};
  try{
   check(f_.createFence(device_,&info,nullptr,&fence),
         "Asteria clone dedicated GPU fence create");
   check(f_.createSemaphore(device_,&readyInfo,nullptr,&graphics),
         "Asteria clone graphics GPU ready semaphore create");
   check(f_.createSemaphore(device_,&readyInfo,nullptr,&interpolation),
         "Asteria clone interpolation GPU ready semaphore create");
   require(graphics&&interpolation&&graphics!=interpolation,
           "Asteria clone needs two distinct producer-ready semaphores");
   submitted(device_,fence,completionValue);
  }catch(...){
   if(interpolation)f_.destroySemaphore(device_,interpolation,nullptr);
   if(graphics)f_.destroySemaphore(device_,graphics,nullptr);
   if(fence)f_.destroyFence(device_,fence,nullptr);
   throw;
  }
  graphicsReady_=graphics;interpolationReady_=interpolation;
  copyFenceOwned_=true;
 }
 // Only actual vkQueueSubmit needs these handles, never a guessed
 // signaled serial. The producer submit MUST signal both alongside
 // this owner's copy fence. An optional Layer ready ABI may consume
 // them strictly once each, after exact live Acquire admission.
 VkSemaphore nativeGraphicsReady()const noexcept{
  return copyFenceOwned_&&(stage_==Stage::Submitted||
      stage_==Stage::Ready||stage_==Stage::Leased)?
       graphicsReady_:VK_NULL_HANDLE;
 }
 VkSemaphore nativeInterpolationReady()const noexcept{
  return copyFenceOwned_&&(stage_==Stage::Submitted||
      stage_==Stage::Ready||stage_==Stage::Leased)?
       interpolationReady_:VK_NULL_HANDLE;
 }
#if defined(LDGF_C27_TEST_COPY_FENCE)
 VkFence testCopyFence()const noexcept{return copyCompletionFence_;}
#endif
 VkFence nativeCopyFence()const noexcept{
  return stage_==Stage::Submitted?copyCompletionFence_:VK_NULL_HANDLE;
 }
 // Numeric sequence alone is NEVER a source completion proof. A
 // successfully signaled REAL Vulkan fence is mandatory even if a
 // separate owner's monotonically increasing serial appears complete.
 // A Layer may retain the queued images BEFORE the private clone copy
 // finishes on the GPU. We can observe that dedicated copy Fence later,
 // without returning a Leased resource to the unowned Ready state.
 bool completed(std::uint64_t actualCompletedValue) noexcept{
  if((stage_!=Stage::Submitted&&stage_!=Stage::Leased)||
     copyFenceObserved_||!submittedValue_||
     actualCompletedValue<submittedValue_||!copyCompletionFence_||
     !f_.fenceStatus)return false;
  if(stage_==Stage::Leased&&!presenterReceipt_)return false;
  const VkResult result=f_.fenceStatus(device_,copyCompletionFence_);
  if(result==VK_NOT_READY)return false;
  if(result!=VK_SUCCESS){quarantine();return false;}
  copyFenceObserved_=true;
  if(stage_==Stage::Submitted)stage_=Stage::Ready;
  return true;
 }
 bool leaseToPresenter(const ldgf_asteria_v2::CallbackLease& receipt) noexcept {
  if(stage_!=Stage::Ready||!gpuCopyFenceVerified()||
     receipt.retained.load(std::memory_order_acquire)!=1u||
     receipt.released.load(std::memory_order_acquire)>1u)return false;
  stage_=Stage::Leased;presenterReceipt_=&receipt;return true;
 }
 // AFTER an authentic Provider::submit and the Layer's exact same-Acquire
 // ReadyWaits arm, attach the resulting retained callback owner while the
 // queue-ordered clone is still GPU-pending. This does NOT perform those
 // Layer calls or claim any scene/HUD certification.
 // Must NOT transfer/delete this Lease until the copy's own VkFence is
 // observed and its independent final GPU-reader lifetime is released.
 bool leaseQueuedToPresenter(const ldgf_asteria_v2::CallbackLease& receipt) noexcept {
  if(stage_!=Stage::Submitted||!copyFenceOwned_||copyFenceObserved_||
     !copyCompletionFence_||!graphicsReady_||!interpolationReady_||
     graphicsReady_==interpolationReady_||presenterReceipt_||
     !receipt.outstanding||!receipt.violations||
     receipt.violations->load(std::memory_order_acquire)!=0u||
     receipt.retained.load(std::memory_order_acquire)!=1u||
     receipt.released.load(std::memory_order_acquire)>1u)return false;
  stage_=Stage::Leased;presenterReceipt_=&receipt;return true;
 }
 // The presenter owns a dedicated fence covering its final GPU read of these
 // exact images. Keep that fence alive and unreset until retirement succeeds.
 bool bindLastUse(const ldgf_asteria_v2::CallbackLease& receipt,
                  VkDevice device,VkFence fence) noexcept{
  if(stage_!=Stage::Leased||presenterReceipt_!=&receipt||device!=device_||
     !fence||fence==copyCompletionFence_||lastUseFence_)return false;
  lastUseFence_=fence;return true;
 }
 bool releasedByPresenter(const ldgf_asteria_v2::CallbackLease& receipt) noexcept {
  if(stage_!=Stage::Leased||presenterReceipt_!=&receipt||!receipt.complete()||
     !copyFenceObserved_||!lastUseFence_)return false;
  const auto result=f_.fenceStatus(device_,lastUseFence_);
  if(result==VK_NOT_READY)return false;
  if(result!=VK_SUCCESS){quarantine();return false;}
  stage_=Stage::Retired;return true;
 }
 bool retire() noexcept{
  if(stage_!=Stage::Ready&&stage_!=Stage::Retired)return false;
  releaseResources();
  presenterReceipt_=nullptr;lastUseFence_=VK_NULL_HANDLE;
  copyCompletionFence_=VK_NULL_HANDLE;copyFenceOwned_=false;
  submittedValue_=0;copyFenceObserved_=false;queuePlan_={};
  stage_=Stage::Empty;
  return true;
 }
 void quarantine()noexcept{stage_=Stage::Quarantined;}
};
} // namespace ldgf_asteria_copy
