// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_f7_stream_history_contract.h"
// Vulkan-only, nonblocking OFFSCREEN F7 depth/motion converter.
// Reuses the existing shaders/fsr_camera_inputs.comp ABI. No native
// Present, no SDK dispatch, no world/HUD/motion semantic certification.
// Lifetime: caller holds both fully fenced private source Snapshots until
// this converter's output VkFence signals. All images remain private.
// CPU and Vulkan commands are owned by a single Host dispatcher thread.
#include <vulkan/vulkan.h>
#include "fsr_asteria_source_copy.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <stdexcept>

namespace ldgf_f7_stream_convert {
constexpr uint32_t Slots=3;
struct Push {
 float rows[16]{};
 uint32_t flags[4]{};
};
static_assert(sizeof(Push)==80,"FSR camera shader push ABI drift");
struct Source {
 VkDevice device{};
 VkPhysicalDevice physical{};
 VkQueue queue{};
 VkImage oldDepth{},newDepth{};
 VkFormat format=VK_FORMAT_UNDEFINED;
 VkImageLayout oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageLayout newLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 uint32_t family=UINT32_MAX,width=0,height=0;
 uint32_t generation=0,epoch=0;
 uint64_t oldSerial=0,newSerial=0;
 bool priorCopyFenced=false,currentCopyFenced=false;
 bool priorReturnFenced=false,currentReturnFenced=false;
 bool priorPresented=false,currentPresented=false;
 // This alternative is ONLY for a fenced private conversion in the
 // owning BeforePresent callback; it does not grant native FG admission.
 bool currentPrePresentQualified=false;
 // Current native GPU copy and DXVK return marker are on this EXACT
 // queue, but their VkFences have NOT completed on the CPU.
 bool currentGpuOrderedQueued=false;
 bool privateSourceOwnership=true;
 bool valid()const noexcept {
  return device&&physical&&queue&&oldDepth&&newDepth&&
   oldDepth!=newDepth&&(format==VK_FORMAT_D24_UNORM_S8_UINT||
   format==VK_FORMAT_D32_SFLOAT||format==VK_FORMAT_D32_SFLOAT_S8_UINT)&&
   oldLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
   newLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
   family!=UINT32_MAX&&width>=64&&height>=64&&width<=2560&&height<=1440&&
   generation&&epoch&&oldSerial&&newSerial==oldSerial+1&&
   priorCopyFenced&&priorReturnFenced&&priorPresented&&
   (currentPresented!=currentPrePresentQualified)&&
   (currentGpuOrderedQueued?
      (currentPrePresentQualified&&
       !currentCopyFenced&&!currentReturnFenced):
      (currentCopyFenced&&currentReturnFenced))&&
   privateSourceOwnership;
 }
};
struct Outputs {
 VkImage previousDepth{},currentDepth{},motion{};
 VkFormat depthFormat=VK_FORMAT_R32_SFLOAT,motionFormat=VK_FORMAT_R32G32_SFLOAT;
 VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
 uint32_t width=0,height=0,slot=UINT32_MAX;
 uint64_t previousSerial=0,currentSerial=0;
 uint32_t generation=0,epoch=0;
 bool fenceComplete=false,sourceOwnersStillHeld=false;
 bool cameraRequested=false;
 bool cameraOnlyMotion=false,hudCertified=false,worldCertified=false;
 bool generatedPresent=false;
};
enum class Result:uint8_t { Submitted,Backpressure,Invalid,Poisoned };
struct Ops {
 ldgf_asteria_copy::Dispatch copy{};
#define F(n) PFN_vk##n n=nullptr
 F(CreateCommandPool);F(DestroyCommandPool);F(AllocateCommandBuffers);
 F(BeginCommandBuffer);F(EndCommandBuffer);F(ResetCommandBuffer);
 F(CreateFence);F(DestroyFence);F(ResetFences);F(GetFenceStatus);
 F(QueueSubmit);
 F(CreateImage);F(DestroyImage);F(GetImageMemoryRequirements);
 F(AllocateMemory);F(FreeMemory);F(BindImageMemory);
 F(CreateImageView);F(DestroyImageView);
 F(CreateSampler);F(DestroySampler);F(CreateShaderModule);F(DestroyShaderModule);
 F(CreateDescriptorSetLayout);F(DestroyDescriptorSetLayout);
 F(CreatePipelineLayout);F(DestroyPipelineLayout);
 F(CreateComputePipelines);F(DestroyPipeline);
 F(CreateDescriptorPool);F(DestroyDescriptorPool);
 F(AllocateDescriptorSets);F(UpdateDescriptorSets);
 F(CmdPipelineBarrier);F(CmdBindPipeline);F(CmdBindDescriptorSets);
 F(CmdPushConstants);F(CmdDispatch);
#undef F
 static Ops load(VkDevice device,PFN_vkGetDeviceProcAddr proc){
  if(!device||!proc)throw std::runtime_error("missing Vulkan device dispatch");
  Ops o{};
  o.copy=ldgf_asteria_copy::Dispatch::fromDevice(device,proc);
#define LOAD(n) o.n=reinterpret_cast<PFN_vk##n>(proc(device,"vk"#n));if(!o.n)throw std::runtime_error("missing vk"#n)
  LOAD(CreateCommandPool);LOAD(DestroyCommandPool);LOAD(AllocateCommandBuffers);
  LOAD(BeginCommandBuffer);LOAD(EndCommandBuffer);LOAD(ResetCommandBuffer);
  LOAD(CreateFence);LOAD(DestroyFence);LOAD(ResetFences);LOAD(GetFenceStatus);
  LOAD(QueueSubmit);LOAD(CreateImage);LOAD(DestroyImage);
  LOAD(GetImageMemoryRequirements);LOAD(AllocateMemory);LOAD(FreeMemory);
  LOAD(BindImageMemory);LOAD(CreateImageView);LOAD(DestroyImageView);
  LOAD(CreateSampler);LOAD(DestroySampler);LOAD(CreateShaderModule);
  LOAD(DestroyShaderModule);LOAD(CreateDescriptorSetLayout);
  LOAD(DestroyDescriptorSetLayout);LOAD(CreatePipelineLayout);
  LOAD(DestroyPipelineLayout);LOAD(CreateComputePipelines);LOAD(DestroyPipeline);
  LOAD(CreateDescriptorPool);LOAD(DestroyDescriptorPool);
  LOAD(AllocateDescriptorSets);LOAD(UpdateDescriptorSets);
  LOAD(CmdPipelineBarrier);LOAD(CmdBindPipeline);LOAD(CmdBindDescriptorSets);
  LOAD(CmdPushConstants);LOAD(CmdDispatch);
#undef LOAD
  return o;
 }
};
inline void checked(VkResult result,const char* reason){
 if(result!=VK_SUCCESS)throw std::runtime_error(reason);
}
class Converter {
 struct Image{
  VkImage image{};VkDeviceMemory memory{};VkImageView view{};
 };
 struct Slot {
  Image previous{},current{},motion{};
  VkImageView oldSource{},newSource{};
  VkCommandBuffer command{},cloneCommand{};
  VkFence fence{};
  VkDescriptorSet descriptors[2]{};
  Source source{};
  ldgf_asteria_copy::Lease* clone=nullptr; // explicitly retired only on the owning live device
  bool cameraRequested=false;
  bool used=false,pending=false,ready=false,leased=false,poisoned=false;
 };
 VkDevice device_{};
 VkPhysicalDevice physical_{};
 VkQueue queue_{};
 uint32_t family_=UINT32_MAX,width_=0,height_=0;
 VkFormat sourceFormat_=VK_FORMAT_UNDEFINED;
 VkPhysicalDeviceMemoryProperties memory_{};
 Ops v_{};
 VkCommandPool commandPool_{};
 VkDescriptorSetLayout descriptorLayout_{};
 VkDescriptorPool descriptorPool_{};
 VkPipelineLayout pipelineLayout_{};
 VkPipeline pipeline_{};
 VkShaderModule shader_{};
 VkSampler sampler_{};
 std::array<Slot,Slots> slots_{};
 bool poisoned_=false;
 uint64_t lastSerial_=0;
 uint32_t lastGeneration_=0,lastEpoch_=0;
 uint32_t submitted_=0,retired_=0,backpressure_=0,reused_=0;
 static bool alive(const Slot& slot)noexcept{
  return slot.pending||slot.leased||slot.poisoned;
 }
 uint32_t memoryType(uint32_t mask)const{
  for(uint32_t i=0;i<memory_.memoryTypeCount;++i)
   if((mask&(1u<<i))&&
      (memory_.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
    return i;
  throw std::runtime_error("no device-local memory for stream converter");
 }
 VkImageView view(VkImage image,VkFormat format,VkImageAspectFlags aspect){
  VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  ci.image=image;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.format=format;
  ci.subresourceRange={aspect,0,1,0,1};
  VkImageView output{};
  checked(v_.CreateImageView(device_,&ci,nullptr,&output),
          "stream image view");
  return output;
 }
 Image create(VkFormat format){
  Image out{};
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  info.imageType=VK_IMAGE_TYPE_2D;info.format=format;
  info.extent={width_,height_,1};info.mipLevels=1;info.arrayLayers=1;
  info.samples=VK_SAMPLE_COUNT_1_BIT;
  info.tiling=VK_IMAGE_TILING_OPTIMAL;
  info.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
             VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  checked(v_.CreateImage(device_,&info,nullptr,&out.image),
          "stream image");
  VkMemoryRequirements req{};
  v_.GetImageMemoryRequirements(device_,out.image,&req);
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize=req.size;
  alloc.memoryTypeIndex=memoryType(req.memoryTypeBits);
  checked(v_.AllocateMemory(device_,&alloc,nullptr,&out.memory),
          "stream image memory");
  checked(v_.BindImageMemory(device_,out.image,out.memory,0),
          "stream image bind");
  out.view=view(out.image,format,VK_IMAGE_ASPECT_COLOR_BIT);
  return out;
 }
 void destroy(Image& x)noexcept{
  if(x.view)v_.DestroyImageView(device_,x.view,nullptr);
  if(x.image)v_.DestroyImage(device_,x.image,nullptr);
  if(x.memory)v_.FreeMemory(device_,x.memory,nullptr);
  x={};
 }
 void releaseSources(Slot& slot)noexcept{
  if(slot.oldSource)v_.DestroyImageView(device_,slot.oldSource,nullptr);
  if(slot.newSource)v_.DestroyImageView(device_,slot.newSource,nullptr);
  slot.oldSource=slot.newSource=VK_NULL_HANDLE;
 }
 void transition(VkCommandBuffer command,VkImage image,
                 VkImageLayout before,VkAccessFlags src,
                 VkAccessFlags dst,VkPipelineStageFlags srcStage) {
  VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  bar.image=image;bar.oldLayout=before;
  bar.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  bar.srcAccessMask=src;bar.dstAccessMask=dst;
  bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  v_.CmdPipelineBarrier(command,srcStage,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&bar);
 }
 void visibility(VkCommandBuffer command,VkImage image,
                 VkAccessFlags oldAccess,VkAccessFlags nextAccess) {
  transition(command,image,VK_IMAGE_LAYOUT_GENERAL,
             oldAccess,nextAccess,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 }
 void descriptors(Slot& slot){
  const VkDescriptorType types[]={
   VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
   VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
   VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
   VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
  };
  const uint32_t bindings[]={0,1,2,4};
  for(uint32_t pass=0;pass<2;++pass){
   const VkDescriptorImageInfo images[]={
    {sampler_,pass?slot.newSource:slot.oldSource,
       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
    {VK_NULL_HANDLE,pass?slot.current.view:slot.previous.view,
       VK_IMAGE_LAYOUT_GENERAL},
    {VK_NULL_HANDLE,slot.motion.view,VK_IMAGE_LAYOUT_GENERAL},
    {VK_NULL_HANDLE,pass?slot.previous.view:slot.current.view,
       VK_IMAGE_LAYOUT_GENERAL}
   };
   VkWriteDescriptorSet writes[4]{};
   for(uint32_t i=0;i<4;++i){
    writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[i].dstSet=slot.descriptors[pass];
    writes[i].dstBinding=bindings[i];
    writes[i].descriptorCount=1;writes[i].descriptorType=types[i];
    writes[i].pImageInfo=&images[i];
   }
   v_.UpdateDescriptorSets(device_,4,writes,0,nullptr);
  }
 }
 // A device match alone is insufficient: a later pair may reuse the slot.
 // Both sources must be the ones retained at QueueSubmit. valid() also
 // enforces layouts, private ownership and the corresponding fence mode.
 bool samePair(const Slot& slot,const Source& exact)const noexcept{
  const auto& owner=slot.source;
  return exact.valid()&&sameNative(exact)&&
   owner.generation==exact.generation&&owner.epoch==exact.epoch&&
   owner.oldSerial==exact.oldSerial&&owner.newSerial==exact.newSerial&&
   owner.oldDepth==exact.oldDepth&&owner.newDepth==exact.newDepth&&
   owner.currentPrePresentQualified==exact.currentPrePresentQualified&&
   owner.currentGpuOrderedQueued==exact.currentGpuOrderedQueued;
 }
 void record(Slot& slot,const Push& camera,const Source& source){
  auto cmd=slot.command;
  checked(v_.ResetCommandBuffer(cmd,0),"stream cmd reset");
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  checked(v_.BeginCommandBuffer(cmd,&begin),"stream cmd begin");
  if(source.currentGpuOrderedQueued){
   // GPU submission order is only sufficient when paired with an
   // explicit transfer-write -> compute-read memory dependency on the
   // SAME queue. Snapshot's private depth layout is scheduled by its
   // earlier copy command; do not perform a speculative layout change.
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.image=source.newDepth;
   b.oldLayout=b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   // Combined formats require both aspects without separate depth/stencil layouts.
   VkImageAspectFlags aspects=VK_IMAGE_ASPECT_DEPTH_BIT;
   if(source.format!=VK_FORMAT_D32_SFLOAT)aspects|=VK_IMAGE_ASPECT_STENCIL_BIT;
   b.subresourceRange={aspects,0,1,0,1};
   v_.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
  }
  // Discard previous output contents only when the external lease and
  // previous GPU fence have retired. VkImages remain persistent.
  for(VkImage image:{slot.previous.image,slot.current.image,slot.motion.image})
   transition(cmd,image,VK_IMAGE_LAYOUT_UNDEFINED,0,
      VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT);
  v_.CmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_);
  v_.CmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,
      pipelineLayout_,0,1,&slot.descriptors[0],0,nullptr);
  const Push first{}; // Flags disabled: previous depth initializes history.
  v_.CmdPushConstants(cmd,pipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,
      0,sizeof(first),&first);
  v_.CmdDispatch(cmd,(width_+7)/8,(height_+7)/8,1);
  visibility(cmd,slot.previous.image,VK_ACCESS_SHADER_WRITE_BIT,
             VK_ACCESS_SHADER_READ_BIT);
  visibility(cmd,slot.motion.image,VK_ACCESS_SHADER_WRITE_BIT,
             VK_ACCESS_SHADER_WRITE_BIT);
  v_.CmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,
      pipelineLayout_,0,1,&slot.descriptors[1],0,nullptr);
  v_.CmdPushConstants(cmd,pipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,
      0,sizeof(camera),&camera);
  v_.CmdDispatch(cmd,(width_+7)/8,(height_+7)/8,1);
  for(VkImage image:{slot.previous.image,slot.current.image,slot.motion.image})
   visibility(cmd,image,VK_ACCESS_SHADER_WRITE_BIT,
      VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
  checked(v_.EndCommandBuffer(cmd),"stream cmd end");
 }
public:
 Converter()=default;
 Converter(const Converter&)=delete;
 Converter& operator=(const Converter&)=delete;
 ~Converter(){
  // Never query/destroy VkDevice from object destructor after native
  // Reset. The Host must call closeOnLiveDevice after every consumer
  // and producer fence; unknown owners remain intentionally quarantined.
 }
 bool initialized()const noexcept{return device_!=VK_NULL_HANDLE;}
 bool matchesNative(VkDevice device,VkQueue queue)const noexcept{
  return initialized()&&device_==device&&queue_==queue;
 }
 bool poisoned()const noexcept{return poisoned_;}
 uint32_t submitted()const noexcept{return submitted_;}
 uint32_t retired()const noexcept{return retired_;}
 uint32_t reused()const noexcept{return reused_;}
 uint32_t backpressure()const noexcept{return backpressure_;}
 uint32_t occupied()const noexcept{
  uint32_t n=0;for(const auto& s:slots_)
   n+=unsigned(s.pending||s.ready||s.leased||s.poisoned);
  return n;
 }
 void init(const Source& templateSource,const Ops& ops,
           const VkPhysicalDeviceMemoryProperties& properties,
           const uint32_t* words,size_t wordCount){
  if(device_||!templateSource.valid()||!words||wordCount<5||
      words[0]!=0x07230203||!ops.CreateImage||!ops.CmdDispatch)
    throw std::runtime_error("stream converter invalid init");
  device_=templateSource.device;physical_=templateSource.physical;
  queue_=templateSource.queue;family_=templateSource.family;
  width_=templateSource.width;height_=templateSource.height;
  sourceFormat_=templateSource.format;
  memory_=properties;v_=ops;
  VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pool.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pool.queueFamilyIndex=family_;
  checked(v_.CreateCommandPool(device_,&pool,nullptr,&commandPool_),
          "stream command pool");
  VkCommandBufferAllocateInfo cmds{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cmds.commandPool=commandPool_;cmds.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  // Each converter slot owns a SECOND command buffer. An early clone
  // can be recorded and submitted while the first converter command
  // buffer is STILL EXECUTING on the same queue; never reset it.
  cmds.commandBufferCount=Slots*2;
  VkCommandBuffer out[Slots*2]{};
  checked(v_.AllocateCommandBuffers(device_,&cmds,out),
          "stream converter + early clone command allocation");
  VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  for(uint32_t i=0;i<Slots;++i){
   auto& s=slots_[i];s.command=out[i];s.cloneCommand=out[i+Slots];
   checked(v_.CreateFence(device_,&fenceInfo,nullptr,&s.fence),
           "stream output fence");
   s.previous=create(VK_FORMAT_R32_SFLOAT);
   s.current=create(VK_FORMAT_R32_SFLOAT);
   s.motion=create(VK_FORMAT_R32G32_SFLOAT);
  }
  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sampler.magFilter=sampler.minFilter=VK_FILTER_NEAREST;
  sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=
      VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  checked(v_.CreateSampler(device_,&sampler,nullptr,&sampler_),
          "stream sampler");
  VkShaderModuleCreateInfo shader{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  shader.codeSize=wordCount*sizeof(uint32_t);shader.pCode=words;
  checked(v_.CreateShaderModule(device_,&shader,nullptr,&shader_),
          "stream camera shader");
  const VkDescriptorSetLayoutBinding binds[]={
   {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}
  };
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount=4;li.pBindings=binds;
  checked(v_.CreateDescriptorSetLayout(device_,&li,nullptr,&descriptorLayout_),
          "stream descriptor layout");
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Push)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&descriptorLayout_;
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&range;
  checked(v_.CreatePipelineLayout(device_,&pl,nullptr,&pipelineLayout_),
          "stream pipeline layout");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.layout=pipelineLayout_;
  cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
  cp.stage.module=shader_;cp.stage.pName="main";
  checked(v_.CreateComputePipelines(device_,VK_NULL_HANDLE,1,&cp,nullptr,
      &pipeline_),"stream camera conversion pipeline");
  const VkDescriptorPoolSize sizes[]={
   {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,Slots*2},
   {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,Slots*6}};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets=Slots*2;dpi.poolSizeCount=2;dpi.pPoolSizes=sizes;
  checked(v_.CreateDescriptorPool(device_,&dpi,nullptr,&descriptorPool_),
          "stream descriptor pool");
  VkDescriptorSetLayout layouts[Slots*2]{};
  for(auto& l:layouts)l=descriptorLayout_;
  VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  da.descriptorPool=descriptorPool_;da.descriptorSetCount=Slots*2;
  da.pSetLayouts=layouts;
  VkDescriptorSet sets[Slots*2]{};
  checked(v_.AllocateDescriptorSets(device_,&da,sets),
          "stream descriptor sets");
  for(uint32_t i=0;i<Slots;++i){
   slots_[i].descriptors[0]=sets[i*2];
   slots_[i].descriptors[1]=sets[i*2+1];
  }
 }
 bool resetHistoryIfDrained(const Source& next)noexcept{
  if(!initialized()||poisoned_||!next.valid()||
     !sameNative(next)||
     !ldgf_f7_history::rebase(
       lastGeneration_,lastEpoch_,lastSerial_,
       next.generation,next.epoch,next.oldSerial,next.newSerial,
       occupied()==0))return false;
  lastSerial_=0;lastGeneration_=lastEpoch_=0;return true;
 }
 bool sameNative(const Source& s)const noexcept{
  return device_==s.device&&physical_==s.physical&&queue_==s.queue&&
         family_==s.family&&width_==s.width&&height_==s.height&&
         sourceFormat_==s.format;
 }
 // Caller must hold DXVK's native queue lock around the callback.
 // Actual callback issues vkQueueSubmit(queue_,...) without waiting.
 // No source-owner may be retired until poll() returns completion.
 Result submit(const Source& src,const Push& camera,
               void (*lock)(void*),void (*unlock)(void*),
               void* queueOwner,std::uint32_t& outputSlot)noexcept{
  outputSlot=UINT32_MAX;
  if(poisoned_)return Result::Poisoned;
  if(!initialized()||!src.valid()||!sameNative(src)||
     (lastSerial_&&
       (src.generation!=lastGeneration_||src.epoch!=lastEpoch_||
        src.oldSerial!=lastSerial_)))
    return Result::Invalid;
  uint32_t index=UINT32_MAX;
  for(uint32_t i=0;i<Slots;++i){
   const auto& s=slots_[i];
   if(!s.pending&&!s.ready&&!s.leased&&!s.poisoned){
    index=i;break;
   }
  }
  if(index==UINT32_MAX){++backpressure_;return Result::Backpressure;}
  auto& s=slots_[index];
  try{
   if(s.used){
    checked(v_.ResetFences(device_,1,&s.fence),"stream reset retired fence");
    ++reused_;
   }
   releaseSources(s);
   s.oldSource=view(src.oldDepth,src.format,VK_IMAGE_ASPECT_DEPTH_BIT);
   s.newSource=view(src.newDepth,src.format,VK_IMAGE_ASPECT_DEPTH_BIT);
   descriptors(s);
   record(s,camera,src);
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;
   submit.pCommandBuffers=&s.command;
   // If a native QueueSubmit fails after touching the queue, ownership
   // is ambiguous; a corrupted frame must be quarantined.
   if(lock)lock(queueOwner);
   s.pending=true;
   const VkResult result=v_.QueueSubmit(queue_,1,&submit,s.fence);
   if(unlock)unlock(queueOwner);
   checked(result,"stream VkQueueSubmit failed");
   s.used=true;s.source=src;s.cameraRequested=camera.flags[0]!=0;
   lastSerial_=src.newSerial;
   lastGeneration_=src.generation;lastEpoch_=src.epoch;
   ++submitted_;outputSlot=index;
   return Result::Submitted;
  }catch(...){
   s.poisoned=true;poisoned_=true;return Result::Poisoned;
  }
 }
 bool poll(uint32_t slot,const Source& exact)noexcept{
  if(slot>=Slots||!slots_[slot].pending||poisoned_||
     !samePair(slots_[slot],exact))return false;
  auto& s=slots_[slot];
  const VkResult r=v_.GetFenceStatus(device_,s.fence);
  if(r==VK_NOT_READY)return false;
  if(r!=VK_SUCCESS){poisoned_=s.poisoned=true;return false;}
  s.pending=false;s.ready=true;
  // Conversion fence guarantees input source VkImageViews are no
  // longer used; release them before source Snapshot can be recycled.
  releaseSources(s);
  return true;
 }
 bool inspect(uint32_t index,Outputs& out)const noexcept{
  out={};
  if(index>=Slots||!slots_[index].ready||slots_[index].poisoned)
   return false;
  const auto& s=slots_[index];
  out.previousDepth=s.previous.image;out.currentDepth=s.current.image;
  out.motion=s.motion.image;out.layout=VK_IMAGE_LAYOUT_GENERAL;
  out.width=width_;out.height=height_;out.slot=index;
  out.previousSerial=s.source.oldSerial;out.currentSerial=s.source.newSerial;
  out.generation=s.source.generation;out.epoch=s.source.epoch;
  out.fenceComplete=true;
  out.sourceOwnersStillHeld=false;
  out.cameraRequested=s.cameraRequested;
  out.cameraOnlyMotion=s.cameraRequested;
  return true;
 }
 // The slot command and fence are available after the converter fence signaled.
 // Keep the source leased until this second submission has completed.
 bool startClone(const Outputs& expected,
                 const ldgf_c03_queue_sharing::Plan& queuePlan,
                 void (*lock)(void*),
                 void (*unlock)(void*),void* queueOwner)noexcept{
  Outputs out{};
  if(!inspect(expected.slot,out)||out.generation!=expected.generation||
     out.epoch!=expected.epoch||out.previousSerial!=expected.previousSerial||
     out.currentSerial!=expected.currentSerial||bool(lock)!=bool(unlock)||
     !queuePlan.valid()||queuePlan.producerFamily!=family_||
     queuePlan.device!=static_cast<std::uint64_t>(
       reinterpret_cast<std::uintptr_t>(device_)))
   return false;
  auto& slot=slots_[out.slot];
  if(slot.leased||slot.clone)return false;
  try{
   slot.clone=new ldgf_asteria_copy::Lease;
   const auto input=[&](VkImage image,VkFormat format){
    return ldgf_asteria_copy::Source{image,format,out.layout,width_,height_,
      family_,out.generation,out.currentSerial,true,VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
   };
   slot.clone->init(device_,v_.copy,memory_,
                    input(out.currentDepth,out.depthFormat),
                    input(out.motion,out.motionFormat),queuePlan);
   checked(v_.ResetCommandBuffer(slot.command,0),"reset clone command");
   VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   checked(v_.BeginCommandBuffer(slot.command,&begin),"begin clone command");
   slot.clone->record(slot.command);
   checked(v_.EndCommandBuffer(slot.command),"end clone command");
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;submit.pCommandBuffers=&slot.command;
   // The converter slot's OWN fence may be reset when that slot is
   // reused. The exported Asteria clone must NOT borrow that fence:
   // give the PRIVATE copy an independently owned, exact-queue fence.
   slot.clone->armOwnedCopyFence(out.currentSerial);
   // The REAL dedicated GPU copy submission signals BOTH distinct
   // binary producer-ready semaphores. SDK graphics/interpolation
   // queue waits may consume them after an exact V2 Acquire handshake.
   const VkSemaphore ready[]{
     slot.clone->nativeGraphicsReady(),
     slot.clone->nativeInterpolationReady()};
   checked(ready[0]&&ready[1]&&ready[0]!=ready[1]?
      VK_SUCCESS:VK_ERROR_INITIALIZATION_FAILED,
      "source clone ready binary semaphore identity");
   submit.signalSemaphoreCount=2;
   submit.pSignalSemaphores=ready;
   slot.leased=true;
   if(lock)lock(queueOwner);
   const auto result=v_.QueueSubmit(queue_,1,&submit,
                                    slot.clone->nativeCopyFence());
   if(unlock)unlock(queueOwner);
   checked(result,"submit clone command");
   return true;
  }catch(...){
   if(slot.clone){
    if(slot.leased)slot.clone->quarantine();
    else {delete slot.clone;slot.clone=nullptr;}
   }
   slot.poisoned=poisoned_=true;return false;
  }
 }
 // EARLY GPU-ORDERED private clone, exclusively for an actual
 // same-BeforePresent source whose converter was ALREADY submitted on
 // this exact Vulkan queue. Never wait for or reset the in-flight
 // converter's command buffer; use the dedicated per-slot cloneCommand.
 // This still does NOT create Layer/FX source truth, final GPU-use
 // receipt, or an FFX Submit permission.
 bool startCloneQueued(uint32_t index,const Source& current,
                       const ldgf_c03_queue_sharing::Plan& queuePlan,
                       void (*lock)(void*),void (*unlock)(void*),
                       void* queueOwner)noexcept {
  if(index>=Slots||poisoned_||!sameNative(current)||!current.valid()||
     !current.currentPrePresentQualified||
     current.currentPresented||
     bool(lock)!=bool(unlock)||
     !queuePlan.valid()||queuePlan.producerFamily!=family_||
     queuePlan.device!=static_cast<std::uint64_t>(
       reinterpret_cast<std::uintptr_t>(device_)))
   return false;
  auto& slot=slots_[index];
  if(!slot.pending||slot.ready||slot.leased||slot.clone||slot.poisoned||
     !slot.cloneCommand||!samePair(slot,current)||
     !slot.source.currentPrePresentQualified||
     slot.source.generation!=current.generation||
     slot.source.epoch!=current.epoch||
     slot.source.oldSerial!=current.oldSerial||
     slot.source.newSerial!=current.newSerial||
     slot.source.newDepth!=current.newDepth||
     slot.source.oldDepth!=current.oldDepth)
   return false;
  try{
   slot.clone=new ldgf_asteria_copy::Lease;
   // No fake "producerFenceCompleted". The converter's shader-write
   // submission is already queued before this clone submission on the
   // SAME VkQueue, with explicit shader-write -> transfer-read barriers.
   const auto input=[&](VkImage image,VkFormat format){
    ldgf_asteria_copy::Source src{image,format,VK_IMAGE_LAYOUT_GENERAL,
      width_,height_,family_,current.generation,current.newSerial,
      false,VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    src.producerQueuedEarlierSameQueue=true;
    return src;
   };
   slot.clone->init(device_,v_.copy,memory_,
         input(slot.current.image,VK_FORMAT_R32_SFLOAT),
         input(slot.motion.image,VK_FORMAT_R32G32_SFLOAT),queuePlan);
   checked(v_.ResetCommandBuffer(slot.cloneCommand,0),
           "reset independent early clone command");
   VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   checked(v_.BeginCommandBuffer(slot.cloneCommand,&begin),
           "record early clone without waiting for converter fence");
   slot.clone->record(slot.cloneCommand);
   checked(v_.EndCommandBuffer(slot.cloneCommand),
           "end early queue-ordered clone command");
   slot.clone->armOwnedCopyFence(current.newSerial);
   const VkSemaphore ready[]{
      slot.clone->nativeGraphicsReady(),
      slot.clone->nativeInterpolationReady()};
   checked(ready[0]&&ready[1]&&ready[0]!=ready[1]?
         VK_SUCCESS:VK_ERROR_INITIALIZATION_FAILED,
         "early clone requires two separate binary producer signals");
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;
   submit.pCommandBuffers=&slot.cloneCommand;
   submit.signalSemaphoreCount=2;
   submit.pSignalSemaphores=ready;
   // Submits are ordered behind the in-flight shader conversion
   // because the VkQueue is exactly the same. The matching DXVK queue
   // lock prevents concurrent external Host submits from racing.
   slot.leased=true;
   if(lock)lock(queueOwner);
   const VkResult result=v_.QueueSubmit(queue_,1,&submit,
                     slot.clone->nativeCopyFence());
   if(unlock)unlock(queueOwner);
   checked(result,"native queued early clone GPU submit");
   return true;
  }catch(...){
   if(slot.clone){
    if(slot.leased)slot.clone->quarantine();
    else {delete slot.clone;slot.clone=nullptr;}
   }
   poisoned_=slot.poisoned=true;
   return false;
  }
 }
 // Access ONLY while a genuine original BeforePresent is still open.
 // This is a source candidate (the exact Layer Ticket + world/HUD/motion
 // proof gate remains separate), not an unconditional V2 Submit license.
 bool queuedCloneHandles(uint32_t index,const Source& exact,
                         VkImage& depth,VkImage& motion,
                         VkSemaphore& graphics,VkSemaphore& interpolation)const noexcept{
  depth=motion=VK_NULL_HANDLE;graphics=interpolation=VK_NULL_HANDLE;
  if(index>=Slots||poisoned_||!samePair(slots_[index],exact)||
     !exact.currentPrePresentQualified||exact.currentPresented)return false;
  const auto& slot=slots_[index];
  if(!slot.leased||!slot.clone||!slot.pending||slot.poisoned)return false;
  depth=slot.clone->queuedDepthImage();
  motion=slot.clone->queuedMotionImage();
  graphics=slot.clone->nativeGraphicsReady();
  interpolation=slot.clone->nativeInterpolationReady();
  return depth&&motion&&graphics&&interpolation&&
         depth!=motion&&graphics!=interpolation;
 }
 // Called only AFTER real Layer V2 source acceptance and successful
 // exact Acquire semaphore arming. The CallbackLease pointer must outlive
 // this slot and the handed-out clone. No synthetic receipt is sufficient
 // for production (this method does not make Layer calls).
 bool attachAcceptedQueuedPresenter(uint32_t index,const Source& current,
                 const ldgf_asteria_v2::CallbackLease& receipt)noexcept{
  VkImage depth{},motion{};
  VkSemaphore graphics{},interpolation{};
  // Fenced early inputs are private only. Preserve the original Layer gate.
  if(!current.currentGpuOrderedQueued||!queuedCloneHandles(index,current,depth,motion,graphics,interpolation)||
     !current.currentPrePresentQualified||current.currentPresented)
    return false;
  auto& slot=slots_[index];
  return slot.clone&&slot.clone->leaseQueuedToPresenter(receipt);
 }
 // Never detach a queued clone while its converter slot still has
 // unresolved source-GPU work. This prevents recycling its source VkImages
 // before the dependent copy has completed on the actual Vulkan queue.
 // An accepted native Layer source cannot be undone if exact ready arm
 // fails. Keep the independently owned VkImage/fence/semaphores alive,
 // poison the converter, and prevent Reset/slot reuse. The Host owns a
 // matching CallbackLease across any subsequent Layer callback.
 void quarantineAcceptedQueuedClone(uint32_t index,
                                    const Source& exact)noexcept {
  if(index>=Slots||!sameNative(exact))return;
  auto& slot=slots_[index];
  if(slot.clone&&slot.leased&&
     slot.source.generation==exact.generation&&
     slot.source.epoch==exact.epoch&&
     slot.source.oldSerial==exact.oldSerial&&
     slot.source.newSerial==exact.newSerial){
   slot.clone->quarantine();
   poisoned_=slot.poisoned=true;
  }
 }
 // Transfer the independent image owner only after its exact copy fence.
 ldgf_asteria_copy::Lease* takeClone(uint32_t index,const Source& source)noexcept{
  if(index>=Slots||poisoned_||!samePair(slots_[index],source))return nullptr;
  auto& slot=slots_[index];
  if(!slot.ready||slot.pending||!slot.leased||!slot.clone||slot.poisoned)return nullptr;
  // Poll the CLONE's own real fence, never the reusable converter-slot
  // fence. A normal unsignaled result is bounded backpressure, not poison.
  if(!slot.clone->completed(source.newSerial)){
   if(slot.clone->stage()==ldgf_asteria_copy::Stage::Quarantined)
    slot.poisoned=poisoned_=true;
   return nullptr;
  }
  auto* owner=slot.clone;slot.clone=nullptr;slot.leased=false;
  return owner;
 }
 bool retire(uint32_t index,uint64_t serial)noexcept{
  if(index>=Slots||!slots_[index].ready||slots_[index].leased||
     slots_[index].source.newSerial!=serial)return false;
  slots_[index].ready=false;++retired_;return true;
 }
 bool closeOnLiveDevice(bool nativeDeviceStillLive)noexcept{
  if(!nativeDeviceStillLive||!initialized()||poisoned_||occupied())
   return false;
  for(auto& s:slots_){
   releaseSources(s);destroy(s.motion);destroy(s.current);destroy(s.previous);
   if(s.fence)v_.DestroyFence(device_,s.fence,nullptr);
   s={};
  }
  if(descriptorPool_)v_.DestroyDescriptorPool(device_,descriptorPool_,nullptr);
  if(pipeline_)v_.DestroyPipeline(device_,pipeline_,nullptr);
  if(pipelineLayout_)v_.DestroyPipelineLayout(device_,pipelineLayout_,nullptr);
  if(descriptorLayout_)v_.DestroyDescriptorSetLayout(device_,descriptorLayout_,nullptr);
  if(shader_)v_.DestroyShaderModule(device_,shader_,nullptr);
  if(sampler_)v_.DestroySampler(device_,sampler_,nullptr);
  if(commandPool_)v_.DestroyCommandPool(device_,commandPool_,nullptr);
  device_=VK_NULL_HANDLE;return true;
 }
};
} // namespace ldgf_f7_stream_convert
