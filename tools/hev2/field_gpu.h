// SPDX-License-Identifier: MIT
#pragma once
// Reusable, offscreen GPU-private capture profile for HEV2 field plugins.
// One submitRead callback records, in order:
//   * borrowed BGRA/RGBA color -> plugin RGBA8 color (layout restored)
//   * borrowed D24S8 depth -> plugin D24S8 history intermediate (layout restored)
//   * camera depth/motion conversion into plugin R32F/RG32F outputs
// It never submits or waits on the queue, never presents generated images and
// never retains borrowed handles after the callback. The Host token is the
// only completion authority. A busy/failed slot is skipped or poisoned; a
// discontinuity seeds depth and zero motion rather than reusing old history.
// Outputs are pre-HUD/world-color and camera-only motion CANDIDATES, not
// HUD/world/motion certification and not presentable FSR3 frames yet.
#include <ldb_gpu.h>
#include <vulkan/vulkan.h>
#include "read.h"
#include "camera_inputs.h"
#include "../core/frame.h"
#include <chrono>
#include <cstdint>
#include <cstring>
#include <new>

namespace ldgf::hev2 {
class FieldGpu {
public:
 struct Counters {
  uint64_t allocated{},submitted{},completed{},busySkipped{},rejected{},
           failed{},resets{},discontinuous{},cameraPairs{},cameraFallbacks{};
  // Fixed-size timing counters on the Host path. completionNs measures the
  // Host-observed submit->completion interval, not a pure GPU timestamp.
  uint64_t recordNs{},completionNs{},maxRecordNs{},maxCompletionNs{};
  uint64_t generated=0;
 };
 struct Outputs {
  VkImage color{},depth{},motion{},generated{};
  VkImageLayout colorLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout depthLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout motionLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout generatedLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  uint32_t width{},height{};
  uint64_t generation{},epoch{},serial{},previousSerial{};
  bool historyAdjacent{},cameraValid{},cameraAssoc{};
  float viewProjection[16]{};
  float frameTimeMs{};
 };
 using RecordSink=bool (*)(void*,VkCommandBuffer,const LDBGpuContext*,const Outputs&);
 struct Capture {
  uint64_t generation{},render{},epoch{},serial{},previousSerial{};
  uint32_t width{},height{};
  bool historyAdjacent{},cameraValid{};
 };
 enum class Issue : uint8_t { Submitted,Busy,Invalid,Poisoned };
 enum class Poll : uint8_t { Pending,Completed,Invalid };
private:
 struct Ops {
  PFN_vkCreateImage createImage{};
  PFN_vkDestroyImage destroyImage{};
  PFN_vkGetImageMemoryRequirements imageMemory{};
  PFN_vkAllocateMemory allocate{};
  PFN_vkFreeMemory free{};
  PFN_vkBindImageMemory bind{};
  PFN_vkCreateImageView createView{};
  PFN_vkDestroyImageView destroyView{};
  PFN_vkCreateCommandPool createPool{};
  PFN_vkDestroyCommandPool destroyPool{};
  PFN_vkAllocateCommandBuffers allocateBuffers{};
  PFN_vkResetCommandPool resetPool{};
  PFN_vkBeginCommandBuffer begin{};
  PFN_vkEndCommandBuffer end{};
  PFN_vkCmdPipelineBarrier barrier{};
  PFN_vkCmdBlitImage blit{};
  PFN_vkCmdCopyImage copyImage{};
  PFN_vkGetPhysicalDeviceMemoryProperties memoryProperties{};
  bool complete()const noexcept{
   return createImage&&destroyImage&&imageMemory&&allocate&&free&&bind&&
          createView&&destroyView&&createPool&&destroyPool&&allocateBuffers&&
          resetPool&&begin&&end&&barrier&&blit&&copyImage&&memoryProperties;
  }
 };
 struct Image {
  VkImage image{};
  VkDeviceMemory memory{};
  VkImageView view{};
 };
 VkInstance instance_{};
 VkPhysicalDevice physical_{};
 VkDevice device_{};
 VkQueue queue_{};
 uint32_t family_{UINT32_MAX};
 VkPhysicalDeviceMemoryProperties memory_{};
 Ops v_{};
 VkCommandPool pool_{};
 VkCommandBuffer cmd_{};
 ReadSlot slot_;
 CameraConvert camera_;
 Image color_,generated_[2]{};
 VkImageLayout generatedLayout_[2]{VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_UNDEFINED};
 Image depthHistory_[2]{};
 Image depthPrevious_,depth_,motion_{};
 Counters counters_{};
 bool ready_{},poisoned_{};
 bool haveHistory_{},haveCamera_{};
 uint32_t historySlot_{};
 uint64_t historyGeneration_{},historyEpoch_{},historySerial_{};
 uint32_t historyWidth_{},historyHeight_{};
 CameraFrame lastCamera_{};
 uint64_t lastCameraRender_{};
 uint64_t pendingRender_{};
 bool pendingCameraValid_{};
 uint64_t pendingPreviousSerial_{};
 bool pendingAdjacent_{};
 uint64_t submittedAt_{};
 static uint64_t nowNs()noexcept{
  using namespace std::chrono;
  return static_cast<uint64_t>(duration_cast<nanoseconds>(
     steady_clock::now().time_since_epoch()).count());
 }

 void destroyImage(Image& image)noexcept{
  if(!device_)return;
  if(image.view&&v_.destroyView)v_.destroyView(device_,image.view,nullptr);
  if(image.image&&v_.destroyImage)v_.destroyImage(device_,image.image,nullptr);
  if(image.memory&&v_.free)v_.free(device_,image.memory,nullptr);
  image={};
 }
 bool allocateImage(Image& out,VkFormat format,VkImageUsageFlags usage,
                    VkImageAspectFlags aspect,uint32_t width,uint32_t height)noexcept{
  if(!device_||!v_.createImage||out.image||out.memory||out.view||!width||!height)return false;
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;
  ci.extent={width,height,1};ci.mipLevels=1;ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=usage;
  if(v_.createImage(device_,&ci,nullptr,&out.image)!=VK_SUCCESS)return false;
  VkMemoryRequirements req{};
  v_.imageMemory(device_,out.image,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;
  uint32_t type=memory_.memoryTypeCount;
  for(uint32_t i=0;i<memory_.memoryTypeCount;++i){
   if((req.memoryTypeBits&(1u<<i))&&
      (memory_.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)){
    type=i;break;
   }
  }
  if(type==memory_.memoryTypeCount){
   v_.destroyImage(device_,out.image,nullptr);out.image=VK_NULL_HANDLE;return false;
  }
  ai.memoryTypeIndex=type;
  if(v_.allocate(device_,&ai,nullptr,&out.memory)!=VK_SUCCESS){
   v_.destroyImage(device_,out.image,nullptr);out.image=VK_NULL_HANDLE;return false;
  }
  if(v_.bind(device_,out.image,out.memory,0)!=VK_SUCCESS){
   v_.free(device_,out.memory,nullptr);out.memory=VK_NULL_HANDLE;
   v_.destroyImage(device_,out.image,nullptr);out.image=VK_NULL_HANDLE;return false;
  }
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image=out.image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
  vi.subresourceRange={aspect,0,1,0,1};
  if(v_.createView(device_,&vi,nullptr,&out.view)!=VK_SUCCESS){
   v_.free(device_,out.memory,nullptr);out.memory=VK_NULL_HANDLE;
   v_.destroyImage(device_,out.image,nullptr);out.image=VK_NULL_HANDLE;return false;
  }
  return true;
 }
 static void imageBarrier(const Ops& v,VkCommandBuffer cmd,VkImage image,
   VkImageLayout before,VkImageLayout after,VkAccessFlags src,VkAccessFlags dst,
   VkPipelineStageFlags from,VkPipelineStageFlags to,
   VkImageAspectFlags aspect)noexcept{
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.image=image;b.oldLayout=before;b.newLayout=after;
  b.srcAccessMask=src;b.dstAccessMask=dst;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.subresourceRange={aspect,0,1,0,1};
  v.barrier(cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
 }
 struct Call {
  FieldGpu* self{};
  core::Source source{};
  uint32_t newSlot{},previousSlot{};
  bool adjacent{},cameraValid{},cameraAssoc{};
  CameraFrame camera{};
  float frameTimeMs{};
  CameraPush push{};
  RecordSink sink{};
  void* sinkUser{};
 };
 bool failCallback()noexcept{
  poisoned_=true;++counters_.failed;
  return false;
 }
 static void* WINAPI recordCallback(void* user,const LDBGpuContext* ctx,
                                    const LDBGpuImage* a,uint32_t n)noexcept{
  auto& call=*static_cast<Call*>(user);
  auto& self=*call.self;
  if(!ctx||!ctx->device||ctx->device!=self.device_||ctx->queue!=self.queue_||
     ctx->queueFamily!=self.family_||!a||n!=2||
     !a[0].image||!a[1].image||a[0].image==a[1].image||self.poisoned_)
   return nullptr;
  const auto& color=a[0];const auto& depth=a[1];
  if(color.width!=call.source.width||color.height!=call.source.height||
     depth.width!=color.width||depth.height!=color.height||
     color.depth!=1||depth.depth!=1||color.samples!=1||depth.samples!=1||
     color.mipLevels!=1||depth.mipLevels!=1||color.layers!=1||depth.layers!=1||
     !color.layout||!depth.layout||
     !(color.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||
     !(depth.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||
     !(color.format==VK_FORMAT_B8G8R8A8_UNORM||
       color.format==VK_FORMAT_R8G8B8A8_UNORM)||
     depth.format!=VK_FORMAT_D24_UNORM_S8_UINT){
   self.failCallback();return nullptr;
  }
  auto cmd=self.cmd_;
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  if(!cmd||self.v_.begin(cmd,&begin)!=VK_SUCCESS){self.failCallback();return nullptr;}
  const auto colorAspect=VK_IMAGE_ASPECT_COLOR_BIT;
  const auto depthAspect=VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT;
  const auto rw=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
  const auto all=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  // 1) Borrowed color -> private RGBA8 color. Restore the borrowed layout
  //    before returning from the callback.
  imageBarrier(self.v_,cmd,(VkImage)color.image,
     VkImageLayout(color.layout),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
     rw,VK_ACCESS_TRANSFER_READ_BIT,all,VK_PIPELINE_STAGE_TRANSFER_BIT,colorAspect);
  imageBarrier(self.v_,cmd,self.color_.image,
     VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
     0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,colorAspect);
  VkImageBlit blit{};
  blit.srcSubresource={colorAspect,0,0,1};
  blit.dstSubresource={colorAspect,0,0,1};
  blit.srcOffsets[1]={int32_t(color.width),int32_t(color.height),1};
  blit.dstOffsets[1]={int32_t(color.width),int32_t(color.height),1};
  self.v_.blit(cmd,(VkImage)color.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
     self.color_.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_NEAREST);
  imageBarrier(self.v_,cmd,(VkImage)color.image,
     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VkImageLayout(color.layout),
     VK_ACCESS_TRANSFER_READ_BIT,rw,VK_PIPELINE_STAGE_TRANSFER_BIT,all,colorAspect);
  imageBarrier(self.v_,cmd,self.color_.image,
     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
     VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,colorAspect);
  // 2) Borrowed D24S8 depth -> private history intermediate. Layout covers
  //    both aspects; the depth copy uses the depth aspect only.
  auto& target=self.depthHistory_[call.newSlot];
  imageBarrier(self.v_,cmd,(VkImage)depth.image,
     VkImageLayout(depth.layout),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
     rw,VK_ACCESS_TRANSFER_READ_BIT,all,VK_PIPELINE_STAGE_TRANSFER_BIT,depthAspect);
  imageBarrier(self.v_,cmd,target.image,
     VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
     0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,depthAspect);
  VkImageCopy copy{};
  copy.srcSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
  copy.dstSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
  copy.extent={color.width,color.height,1};
  self.v_.copyImage(cmd,(VkImage)depth.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
     target.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
  imageBarrier(self.v_,cmd,(VkImage)depth.image,
     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VkImageLayout(depth.layout),
     VK_ACCESS_TRANSFER_READ_BIT,rw,VK_PIPELINE_STAGE_TRANSFER_BIT,all,depthAspect);
  imageBarrier(self.v_,cmd,target.image,
     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
     VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,depthAspect);
  // 3) Camera conversion on the same command buffer. Invalid history still
  //    records both passes: previous depth is seeded from current depth and
  //    motion is zeroed.
  VkImageView previousView=call.adjacent?
     self.depthHistory_[call.previousSlot].view:VK_NULL_HANDLE;
  if(!self.camera_.recordPair(cmd,call.source.width,call.source.height,
       previousView,target.view,call.adjacent,
       self.depthPrevious_.image,self.depthPrevious_.view,
       self.depth_.image,self.depth_.view,
       self.motion_.image,self.motion_.view,call.push,call.cameraValid)){
   self.failCallback();return nullptr;
  }
  if(call.sink){
   Outputs out{};
   out.color=self.color_.image;out.depth=self.depth_.image;out.motion=self.motion_.image;
   auto& generated=self.generated_[call.newSlot];
   // Output is private to this capture slot and is handed to the sink in
   // GENERAL layout. Its prior contents are always disposable.
   imageBarrier(self.v_,cmd,generated.image,
      self.generatedLayout_[call.newSlot],VK_IMAGE_LAYOUT_GENERAL,
      0,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
      colorAspect);
   self.generatedLayout_[call.newSlot]=VK_IMAGE_LAYOUT_GENERAL;
   out.generated=generated.image;
   out.colorLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   out.depthLayout=VK_IMAGE_LAYOUT_GENERAL;
   out.motionLayout=VK_IMAGE_LAYOUT_GENERAL;
   out.generatedLayout=VK_IMAGE_LAYOUT_GENERAL;
   out.width=call.source.width;out.height=call.source.height;
   out.generation=call.source.generation;out.epoch=call.source.epoch;
   out.serial=call.source.serial;out.previousSerial=call.source.serial-1;
   out.historyAdjacent=call.adjacent;out.cameraValid=call.cameraValid;
   out.cameraAssoc=call.cameraAssoc;
   std::memcpy(out.viewProjection,call.camera.worldToScreen.data(),
               sizeof(out.viewProjection));
   out.frameTimeMs=call.frameTimeMs;
   if(!call.sink(call.sinkUser,cmd,ctx,out)){self.failCallback();return nullptr;}
  }
  if(self.v_.end(cmd)!=VK_SUCCESS){self.failCallback();return nullptr;}
  return cmd;
 }
public:
 FieldGpu()=default;
 FieldGpu(const FieldGpu&)=delete;
 FieldGpu& operator=(const FieldGpu&)=delete;
 ~FieldGpu(){/* Host must close on the live device before reset/destroy. */}
 bool ready()const noexcept{return ready_;}
 bool poisoned()const noexcept{return poisoned_;}
 bool occupied()const noexcept{return slot_.phase()!=ReadState::Free;}
 const Counters& counters()const noexcept{return counters_;}
 bool init(const LDBGpuContext& ctx)noexcept{
  if(ready_)return true;
  if(poisoned_)return false;
  if(!ctx.device||!ctx.instance||!ctx.physicalDevice||!ctx.queue||
     !ctx.getInstanceProcAddr||ctx.queueFamily==UINT32_MAX)return false;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx.getInstanceProcAddr);
  Ops o{};
#define GET_GPU(member,name) o.member=reinterpret_cast<PFN_##name>(lookup(reinterpret_cast<VkInstance>(ctx.instance),#name));if(!o.member)return false
  GET_GPU(createImage,vkCreateImage);GET_GPU(destroyImage,vkDestroyImage);
  GET_GPU(imageMemory,vkGetImageMemoryRequirements);
  GET_GPU(allocate,vkAllocateMemory);GET_GPU(free,vkFreeMemory);
  GET_GPU(bind,vkBindImageMemory);
  GET_GPU(createView,vkCreateImageView);GET_GPU(destroyView,vkDestroyImageView);
  GET_GPU(createPool,vkCreateCommandPool);GET_GPU(destroyPool,vkDestroyCommandPool);
  GET_GPU(allocateBuffers,vkAllocateCommandBuffers);
  GET_GPU(resetPool,vkResetCommandPool);
  GET_GPU(begin,vkBeginCommandBuffer);GET_GPU(end,vkEndCommandBuffer);
  GET_GPU(barrier,vkCmdPipelineBarrier);GET_GPU(blit,vkCmdBlitImage);
  GET_GPU(copyImage,vkCmdCopyImage);
  GET_GPU(memoryProperties,vkGetPhysicalDeviceMemoryProperties);
#undef GET_GPU
  if(!o.complete())return false;
  instance_=reinterpret_cast<VkInstance>(ctx.instance);
  physical_=reinterpret_cast<VkPhysicalDevice>(ctx.physicalDevice);
  device_=reinterpret_cast<VkDevice>(ctx.device);
  queue_=reinterpret_cast<VkQueue>(ctx.queue);
  family_=ctx.queueFamily;v_=o;
  v_.memoryProperties(physical_,&memory_);
  // No image allocation yet: extent is fixed by the first source and all
  // resources share it until close/reset.
  if(!camera_.init(ctx)){
   ops_reset();return false;
  }
  ready_=true;poisoned_=false;
  return true;
 }
 // Only on the live device, after outstanding token drain or confirmed loss.
 void close(VkDevice device)noexcept{
  auto d=(VkDevice)device;
  if(d&&d==device_){
   camera_.close();
   destroyImage(color_);destroyImage(generated_[0]);destroyImage(generated_[1]);
   destroyImage(depthHistory_[0]);destroyImage(depthHistory_[1]);
   destroyImage(depthPrevious_);destroyImage(depth_);destroyImage(motion_);
   if(pool_&&v_.destroyPool)v_.destroyPool(device_,pool_,nullptr);
  }
  pool_=VK_NULL_HANDLE;cmd_=VK_NULL_HANDLE;
  generatedLayout_[0]=generatedLayout_[1]=VK_IMAGE_LAYOUT_UNDEFINED;
  slot_.~ReadSlot();new(&slot_) ReadSlot{};
  haveHistory_=haveCamera_=false;historySlot_=0;
  historyGeneration_=historyEpoch_=historySerial_=0;
  historyWidth_=historyHeight_=0;
  lastCamera_={};lastCameraRender_=0;pendingRender_=0;
  pendingCameraValid_=pendingAdjacent_=false;pendingPreviousSerial_=0;submittedAt_=0;
  instance_=nullptr;physical_=nullptr;device_=nullptr;queue_=nullptr;family_=UINT32_MAX;
  memory_={};v_={};ready_=false;poisoned_=false;
 }
 // Counters intentionally survive close/reinit; clear explicitly when a new
 // session starts.
 void resetCounters()noexcept{counters_={};}
 // Validate and prepare caller-owned private resources on the first frame.
 // The extent becomes fixed for this live device; mismatching frames are
 // rejected and poison the profile. currentPrePresentQualified is true only
 // when the caller has qualified the current source before native Present;
 // the prior camera still requires a confirmed presented frame.
 Issue submit(const LDBGpuApi& api,IDirect3DDevice9* device,uint32_t deviceId,
              uint64_t generation,uint64_t render,const core::Source& source,
              IDirect3DResource9* color,IDirect3DResource9* depth,
              const CameraFrame* currentCamera,bool currentPrePresentQualified,
              RecordSink sink=nullptr,void* sinkUser=nullptr,
              float frameTimeMs=0.f)noexcept{
  if(poisoned_)return Issue::Poisoned;
  if(!ready_)return Issue::Invalid;
  if(slot_.phase()==ReadState::Invalidated){poisoned_=true;++counters_.failed;return Issue::Poisoned;}
  if(slot_.phase()!=ReadState::Free){++counters_.busySkipped;return Issue::Busy;}
  if(!device||!deviceId||!generation||!render||!color||!depth||color==depth||
     !source.valid()||source.generation!=generation||source.width<16||
     source.height<16||source.width>4096||source.height>4096){
   ++counters_.rejected;return Issue::Invalid;
  }
  if(!color_.image){
   // Bounded private resources, allocated once per live device.
   const auto colorUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
                         VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT;
   const auto depthUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
                         VK_IMAGE_USAGE_SAMPLED_BIT;
   const auto dataUsage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
   const auto generatedUsage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
                             VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
   const auto w=source.width,h=source.height;
   bool ok=allocateImage(color_,VK_FORMAT_R8G8B8A8_UNORM,colorUsage,
                         VK_IMAGE_ASPECT_COLOR_BIT,w,h);
   for(unsigned i=0;ok&&i<2;++i)
    ok=allocateImage(generated_[i],VK_FORMAT_R8G8B8A8_UNORM,generatedUsage,
                     VK_IMAGE_ASPECT_COLOR_BIT,w,h);
   for(unsigned i=0;ok&&i<2;++i)
    ok=allocateImage(depthHistory_[i],VK_FORMAT_D24_UNORM_S8_UINT,depthUsage,
                     VK_IMAGE_ASPECT_DEPTH_BIT,w,h);
   if(ok)ok=allocateImage(depthPrevious_,VK_FORMAT_R32_SFLOAT,dataUsage,
                          VK_IMAGE_ASPECT_COLOR_BIT,w,h);
   if(ok)ok=allocateImage(depth_,VK_FORMAT_R32_SFLOAT,dataUsage,
                          VK_IMAGE_ASPECT_COLOR_BIT,w,h);
   if(ok)ok=allocateImage(motion_,VK_FORMAT_R32G32_SFLOAT,dataUsage,
                          VK_IMAGE_ASPECT_COLOR_BIT,w,h);
   if(ok){
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pi.queueFamilyIndex=family_;
    ok=v_.createPool(device_,&pi,nullptr,&pool_)==VK_SUCCESS;
   }
   if(ok){
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool=pool_;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount=1;
    ok=v_.allocateBuffers(device_,&ai,&cmd_)==VK_SUCCESS;
   }
   if(!ok){
    // Allocation failure leaves no resumable context; the owning Host closes
    // this profile on reset/destroy while the device is still live.
    camera_.poison();poisoned_=true;++counters_.failed;return Issue::Invalid;
   }
   historyWidth_=w;historyHeight_=h;
   ++counters_.allocated;
  } else if(source.width!=historyWidth_||source.height!=historyHeight_){
   camera_.poison();poisoned_=true;++counters_.rejected;++counters_.failed;
   return Issue::Invalid;
  }
  const bool adjacent=haveHistory_&&
     historyGeneration_==source.generation&&historyEpoch_==source.epoch&&
     historyWidth_==source.width&&historyHeight_==source.height&&
     source.serial==historySerial_+1;
  if(haveHistory_&&!adjacent){++counters_.discontinuous;++counters_.resets;}
  const uint32_t newSlot=adjacent?(historySlot_^1u):0u;
  const uint32_t previousSlot=historySlot_;
  CameraPush push{};
  const bool cameraAssoc=currentCamera&&currentCamera->cameraCandidate&&
     currentCamera->generation==source.generation&&
     currentCamera->epoch==source.epoch&&
     currentCamera->width==source.width&&currentCamera->height==source.height&&
     currentCamera->serial==source.serial;
  bool cameraValid=false;
  if(adjacent&&cameraAssoc&&haveCamera_){
   cameraValid=prepareCameraPush(lastCamera_,*currentCamera,push,currentPrePresentQualified);
  }
  if(cameraValid)++counters_.cameraPairs;
  else if(adjacent)++counters_.cameraFallbacks;
  Call call{};
  call.self=this;call.source=source;call.newSlot=newSlot;
  call.previousSlot=previousSlot;call.adjacent=adjacent;
  call.cameraValid=cameraValid;call.cameraAssoc=cameraAssoc;
  if(cameraAssoc&&currentCamera)call.camera=*currentCamera;
  call.frameTimeMs=frameTimeMs;
  call.push=push;
  call.sink=sink;call.sinkUser=sinkUser;
  const auto recordStart=nowNs();
  auto hr=slot_.issue(api,device,deviceId,source.generation,render,color,
                      &FieldGpu::recordCallback,&call,depth);
  const auto recordTook=nowNs()-recordStart;
  counters_.recordNs+=recordTook;
  if(recordTook>counters_.maxRecordNs)counters_.maxRecordNs=recordTook;
  if(hr!=S_OK){
   // A rejected/failed record must never leave a partially trusted history
   // or a live slot that the next frame could reuse. A callback rejection has
   // already been counted once by failCallback().
   const bool counted=poisoned_;
   poisoned_=true;if(!counted)++counters_.failed;
   haveHistory_=haveCamera_=false;historySlot_=0;
   return Issue::Poisoned;
  }
  haveHistory_=true;historyGeneration_=source.generation;historyEpoch_=source.epoch;
  historySerial_=source.serial;historyWidth_=source.width;historyHeight_=source.height;
  historySlot_=newSlot;
  haveCamera_=cameraAssoc;
  if(cameraAssoc)lastCamera_=*currentCamera;
  lastCameraRender_=cameraAssoc?render:0;
  pendingRender_=render;pendingCameraValid_=cameraValid;
  pendingAdjacent_=adjacent;
  pendingPreviousSerial_=source.serial?source.serial-1:0;
  submittedAt_=nowNs();
  ++counters_.submitted;
  return Issue::Submitted;
 }
 // Call from AFTER_PRESENT with the native result for the submitted render.
 // Only a confirmed native Present makes this camera valid for the next pair.
 void presented(uint64_t render,bool ok)noexcept{
  if(haveCamera_&&lastCameraRender_==render)lastCamera_.presented=ok;
 }
 // Poll on the Host thread. Completion recycles the single command pool only
 // after the Host token is released; no downstream reader exists yet.
 Poll poll(const LDBGpuApi& api,IDirect3DDevice9* device,uint32_t deviceId,
           uint64_t generation,Capture& out)noexcept{
  out={};
  if(!ready_||poisoned_)return Poll::Invalid;
  if(slot_.phase()==ReadState::Free)return Poll::Invalid;
  auto state=slot_.poll(api,device,deviceId,generation);
  if(state==ReadState::Busy)return Poll::Pending;
  if(state!=ReadState::Complete){
   poisoned_=true;++counters_.failed;
   haveHistory_=haveCamera_=false;historySlot_=0;
   return Poll::Invalid;
  }
  if(!slot_.consume(deviceId,generation,pendingRender_)){
   poisoned_=true;++counters_.failed;return Poll::Invalid;
  }
  if(pool_&&v_.resetPool)v_.resetPool(device_,pool_,0);
  out.generation=historyGeneration_;out.render=pendingRender_;
  out.epoch=historyEpoch_;out.serial=historySerial_;
  out.previousSerial=pendingPreviousSerial_;
  out.width=historyWidth_;out.height=historyHeight_;
  out.historyAdjacent=pendingAdjacent_;out.cameraValid=pendingCameraValid_;
  const auto completionTook=submittedAt_?nowNs()-submittedAt_:0;
  counters_.completionNs+=completionTook;
  if(completionTook>counters_.maxCompletionNs)counters_.maxCompletionNs=completionTook;
  ++counters_.completed;
  return Poll::Completed;
 }
private:
 void ops_reset()noexcept{
  instance_=nullptr;physical_=nullptr;device_=nullptr;queue_=nullptr;
  family_=UINT32_MAX;memory_={};v_={};ready_=false;
 }
};
} // namespace ldgf::hev2
