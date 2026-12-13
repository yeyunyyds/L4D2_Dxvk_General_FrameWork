// SPDX-License-Identifier: MIT
#pragma once
// Actual Vulkan-only, 3-slot offscreen C03 color residual converter.
// Requires two pre-copied, *fully fenced* private input images from
// the same original F7 backbuffer/Present. No independent HUD alpha
// certification, no FFX Submit, no swapchain image or generated Present.
#include "fsr_f7_stream_converter.h"
#include "fsr_c03_deferred_handoff.h"
#include "../../integration/host_extension/f7_prehud_witness.h"
#include <array>
#include <cstdint>
#include <stdexcept>
namespace ldgf_c03_display_gpu {
using Ops=ldgf_f7_stream_convert::Ops;
inline constexpr std::uint32_t Slots=3;
struct Source{
 VkDevice device{};VkPhysicalDevice physical{};VkQueue queue{};
 VkImage before{},final{};
 VkImageLayout beforeLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageLayout finalLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkFormat format=VK_FORMAT_UNDEFINED;
 std::uint32_t family=UINT32_MAX,width=0,height=0,generation=0,epoch=0;
 std::uint32_t stageUid=0,alphaUid=0,presentUid=0;
 std::uint64_t serial=0;
 bool originalPresentSucceeded=false,bothCopiesFenced=false;
 bool privateOwnersHeld=false;
 bool valid()const noexcept{
  const bool display=format==VK_FORMAT_B8G8R8A8_UNORM||
    format==VK_FORMAT_R8G8B8A8_UNORM||
    format==VK_FORMAT_A2B10G10R10_UNORM_PACK32||
    format==VK_FORMAT_A2R10G10B10_UNORM_PACK32;
  return device&&physical&&queue&&before&&final&&before!=final&&
    beforeLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    finalLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    display&&family!=UINT32_MAX&&width>=8&&height>=8&&
    width<=4096&&height<=4096&&generation&&epoch&&serial&&
    stageUid&&alphaUid>stageUid&&presentUid>alphaUid&&
    originalPresentSucceeded&&bothCopiesFenced&&privateOwnersHeld;
 }
};
struct Output{
 VkImage residual{},replay{},mask{};
 VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkFormat residualFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
 VkFormat replayFormat=VK_FORMAT_R8G8B8A8_UNORM;
 VkFormat maskFormat=VK_FORMAT_R8_UNORM;
 std::uint32_t slot=UINT32_MAX,width=0,height=0,generation=0,epoch=0;
 std::uint64_t serial=0;
 bool fenceComplete=false,sourceReplayOnly=true;
 bool hudCertified=false,overlayAlphaCertified=false,sdkDispatched=false;
 bool generatedPresent=false;
};
enum class Result:std::uint8_t {Submitted,Backpressure,Invalid,Poisoned};
inline void checked(VkResult r,const char* why){
 if(r!=VK_SUCCESS)throw std::runtime_error(why);
}
class Converter {
 struct Image{VkImage image{};VkDeviceMemory memory{};VkImageView view{};};
 struct Slot {
  Image residual{},replay{},mask{};
  VkCommandBuffer command{};VkFence fence{};
  VkDescriptorSet set{};
  VkImageView preView{},finalView{};
  Source source{};
  bool used=false,pending=false,ready=false,poisoned=false;
 };
 Ops v_{};
 VkDevice device_{};VkPhysicalDevice physical_{};VkQueue queue_{};
 std::uint32_t family_=UINT32_MAX,width_=0,height_=0;
 VkFormat format_=VK_FORMAT_UNDEFINED;
 VkPhysicalDeviceMemoryProperties memory_{};
 VkCommandPool pool_{};
 VkDescriptorPool descriptors_{};
 VkDescriptorSetLayout layout_{};
 VkPipelineLayout pipelineLayout_{};
 VkPipeline pipeline_{};
 VkShaderModule shader_{};
 VkSampler sampler_{};
 std::array<Slot,Slots> slots_{};
 std::uint64_t lastSerial_=0;
 std::uint32_t lastGeneration_=0,lastEpoch_=0;
 std::uint32_t submitted_=0,retired_=0,reused_=0;
 bool poisoned_=false;
 std::uint32_t type(std::uint32_t mask)const{
  for(std::uint32_t i=0;i<memory_.memoryTypeCount;++i)
   if((mask&(1u<<i))&&(memory_.memoryTypes[i].propertyFlags&
       VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
    return i;
  throw std::runtime_error("C03 no device local GPU memory");
 }
 VkImageView view(VkImage image,VkFormat format){
  VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  ci.image=image;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.format=format;
  ci.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  VkImageView out{};
  checked(v_.CreateImageView(device_,&ci,nullptr,&out),
          "C03 image view");
  return out;
 }
 Image create(VkFormat format){
  Image out{};
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;
  ci.extent={width_,height_,1};ci.mipLevels=1;ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
           VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  checked(v_.CreateImage(device_,&ci,nullptr,&out.image),
          "C03 output image");
  VkMemoryRequirements req{};
  v_.GetImageMemoryRequirements(device_,out.image,&req);
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize=req.size;alloc.memoryTypeIndex=type(req.memoryTypeBits);
  checked(v_.AllocateMemory(device_,&alloc,nullptr,&out.memory),
          "C03 image memory");
  checked(v_.BindImageMemory(device_,out.image,out.memory,0),
          "C03 image bind");
  out.view=view(out.image,format);
  return out;
 }
 void drop(Image& i)noexcept{
  if(i.view)v_.DestroyImageView(device_,i.view,nullptr);
  if(i.image)v_.DestroyImage(device_,i.image,nullptr);
  if(i.memory)v_.FreeMemory(device_,i.memory,nullptr);
  i={};
 }
 void dropSources(Slot& s)noexcept{
  if(s.preView)v_.DestroyImageView(device_,s.preView,nullptr);
  if(s.finalView)v_.DestroyImageView(device_,s.finalView,nullptr);
  s.preView=s.finalView=VK_NULL_HANDLE;
 }
 void outputTransition(VkCommandBuffer cmd,VkImage image){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.image=image;b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  b.dstAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  v_.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
 }
 void configure(Slot& s){
  const VkDescriptorImageInfo images[5]={
   {sampler_,s.preView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {sampler_,s.finalView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {VK_NULL_HANDLE,s.residual.view,VK_IMAGE_LAYOUT_GENERAL},
   {VK_NULL_HANDLE,s.replay.view,VK_IMAGE_LAYOUT_GENERAL},
   {VK_NULL_HANDLE,s.mask.view,VK_IMAGE_LAYOUT_GENERAL}
  };
  VkWriteDescriptorSet writes[5]{};
  for(std::uint32_t i=0;i<5;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=s.set;writes[i].dstBinding=i;
   writes[i].descriptorCount=1;
   writes[i].descriptorType=i<2?
      VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
      VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   writes[i].pImageInfo=&images[i];
  }
  v_.UpdateDescriptorSets(device_,5,writes,0,nullptr);
 }
 void record(Slot& s,float threshold){
  checked(v_.ResetCommandBuffer(s.command,0),"C03 cmd reset");
  VkCommandBufferBeginInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  ci.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  checked(v_.BeginCommandBuffer(s.command,&ci),"C03 cmd begin");
  for(auto image:{s.residual.image,s.replay.image,s.mask.image})
   outputTransition(s.command,image);
  v_.CmdBindPipeline(s.command,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_);
  v_.CmdBindDescriptorSets(s.command,VK_PIPELINE_BIND_POINT_COMPUTE,
     pipelineLayout_,0,1,&s.set,0,nullptr);
  struct Push{float threshold;std::uint32_t mode;};
  const Push constants{threshold,0u};
  v_.CmdPushConstants(s.command,pipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,
     0,sizeof(constants),&constants);
  v_.CmdDispatch(s.command,(width_+7u)/8u,(height_+7u)/8u,1u);
  VkImageMemoryBarrier barriers[3]{};
  VkImage images[]={s.residual.image,s.replay.image,s.mask.image};
  for(std::uint32_t i=0;i<3;++i){
   auto& b=barriers[i];
   b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.image=images[i];b.oldLayout=b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
   b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  v_.CmdPipelineBarrier(s.command,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,3,barriers);
  checked(v_.EndCommandBuffer(s.command),"C03 cmd end");
 }
public:
 Converter()=default;
 Converter(const Converter&)=delete;
 Converter& operator=(const Converter&)=delete;
 // No Vulkan/device access in destructor: unknown Reset lifetime.
 ~Converter()=default;
 bool initialized()const noexcept{return device_!=VK_NULL_HANDLE;}
 bool matchesNative(VkDevice device,VkQueue queue)const noexcept{
  return initialized()&&device_==device&&queue_==queue;
 }
 bool poisoned()const noexcept{return poisoned_;}
 std::uint32_t occupied()const noexcept{
  std::uint32_t count=0;
  for(auto& s:slots_)count+=unsigned(s.pending||s.ready||s.poisoned);
  return count;
 }
 std::uint32_t submitted()const noexcept{return submitted_;}
 std::uint32_t retired()const noexcept{return retired_;}
 std::uint32_t reused()const noexcept{return reused_;}
 bool same(const Source& src)const noexcept{
  return initialized()&&device_==src.device&&physical_==src.physical&&
   queue_==src.queue&&family_==src.family&&width_==src.width&&
   height_==src.height&&format_==src.format;
 }
 void init(const Source& src,const Ops& ops,
           const VkPhysicalDeviceMemoryProperties& memory,
           const std::uint32_t* words,std::size_t count){
  if(initialized()||!src.valid()||!words||count<5||
     words[0]!=0x07230203||!ops.CreateImage||!ops.QueueSubmit)
   throw std::runtime_error("C03 init source/shader invalid");
  device_=src.device;physical_=src.physical;queue_=src.queue;
  family_=src.family;width_=src.width;height_=src.height;
  format_=src.format;memory_=memory;v_=ops;
  VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cp.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  cp.queueFamilyIndex=family_;
  checked(v_.CreateCommandPool(device_,&cp,nullptr,&pool_),"C03 cmd pool");
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ca.commandPool=pool_;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ca.commandBufferCount=Slots;
  VkCommandBuffer commands[Slots]{};
  checked(v_.AllocateCommandBuffers(device_,&ca,commands),
          "C03 command buffers");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  for(std::uint32_t i=0;i<Slots;++i){
   auto& slot=slots_[i];
   slot.command=commands[i];
   checked(v_.CreateFence(device_,&fi,nullptr,&slot.fence),
          "C03 output fence");
   slot.residual=create(VK_FORMAT_R16G16B16A16_SFLOAT);
   slot.replay=create(VK_FORMAT_R8G8B8A8_UNORM);
   slot.mask=create(VK_FORMAT_R8_UNORM);
  }
  VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sampler.magFilter=sampler.minFilter=VK_FILTER_NEAREST;
  sampler.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=
     VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  checked(v_.CreateSampler(device_,&sampler,nullptr,&sampler_),
          "C03 sampler");
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sm.codeSize=count*sizeof(std::uint32_t);sm.pCode=words;
  checked(v_.CreateShaderModule(device_,&sm,nullptr,&shader_),
          "C03 shader");
  const VkDescriptorSetLayoutBinding binds[5]={
   {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {3,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}
  };
  VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dl.bindingCount=5;dl.pBindings=binds;
  checked(v_.CreateDescriptorSetLayout(device_,&dl,nullptr,&layout_),
          "C03 descriptor layout");
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,8};
  VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  li.setLayoutCount=1;li.pSetLayouts=&layout_;
  li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
  checked(v_.CreatePipelineLayout(device_,&li,nullptr,&pipelineLayout_),
          "C03 pipeline layout");
  VkComputePipelineCreateInfo pi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  pi.layout=pipelineLayout_;
  pi.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  pi.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
  pi.stage.module=shader_;pi.stage.pName="main";
  checked(v_.CreateComputePipelines(device_,VK_NULL_HANDLE,1,&pi,
      nullptr,&pipeline_),"C03 compute pipeline");
  VkDescriptorPoolSize sizes[]={
   {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,Slots*2},
   {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,Slots*3}
  };
  VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool.maxSets=Slots;pool.poolSizeCount=2;pool.pPoolSizes=sizes;
  checked(v_.CreateDescriptorPool(device_,&pool,nullptr,&descriptors_),
          "C03 descriptor pool");
  VkDescriptorSetLayout layouts[Slots]{};
  for(auto& l:layouts)l=layout_;
  VkDescriptorSetAllocateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  di.descriptorPool=descriptors_;di.descriptorSetCount=Slots;
  di.pSetLayouts=layouts;
  VkDescriptorSet sets[Slots]{};
  checked(v_.AllocateDescriptorSets(device_,&di,sets),
          "C03 descriptor alloc");
  for(std::uint32_t i=0;i<Slots;++i)slots_[i].set=sets[i];
 }
 Result submit(const Source& src,float threshold,
               void(*lock)(void*),void(*unlock)(void*),
               void* context,std::uint32_t& outputSlot)noexcept{
  outputSlot=UINT32_MAX;
  if(poisoned_)return Result::Poisoned;
  if(!src.valid()||!same(src)||threshold<0.f||threshold>1.f)
   return Result::Invalid;
  const auto epochDecision=ldgf_c03_deferred::admitConverterEpoch(
    lastGeneration_,lastEpoch_,lastSerial_,
    src.generation,src.epoch,src.serial,occupied());
  if(epochDecision==ldgf_c03_deferred::ConverterEpoch::WaitForDrain)
   return Result::Backpressure;
  if(epochDecision!=ldgf_c03_deferred::ConverterEpoch::Eligible)
   return Result::Invalid;
  std::uint32_t index=UINT32_MAX;
  for(std::uint32_t i=0;i<Slots;++i)
   if(!slots_[i].pending&&!slots_[i].ready&&!slots_[i].poisoned){
    index=i;break;
   }
  if(index==UINT32_MAX)return Result::Backpressure;
  auto& s=slots_[index];
  bool locked=false;
  try{
   if(s.used){checked(v_.ResetFences(device_,1,&s.fence),
                       "C03 fence reset");++reused_;}
   dropSources(s);
   s.preView=view(src.before,src.format);
   s.finalView=view(src.final,src.format);
   configure(s);record(s,threshold);
   VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   si.commandBufferCount=1;si.pCommandBuffers=&s.command;
   if(lock){lock(context);locked=true;}
   s.pending=true; // quarantine on ambiguous VkQueueSubmit
   const VkResult result=v_.QueueSubmit(queue_,1,&si,s.fence);
   if(locked){unlock(context);locked=false;}
   checked(result,"C03 Vulkan queue submit");
   s.source=src;s.used=true;
   lastSerial_=src.serial;lastGeneration_=src.generation;
   lastEpoch_=src.epoch;
   outputSlot=index;++submitted_;
   return Result::Submitted;
  }catch(...){
   if(locked&&unlock)unlock(context);
   s.poisoned=true;poisoned_=true;return Result::Poisoned;
  }
 }
 bool poll(std::uint32_t index,const Source& native)noexcept{
  if(index>=Slots||!slots_[index].pending||poisoned_||!same(native))
   return false;
  auto& s=slots_[index];
  auto result=v_.GetFenceStatus(device_,s.fence);
  if(result==VK_NOT_READY)return false;
  if(result!=VK_SUCCESS){s.poisoned=poisoned_=true;return false;}
  s.pending=false;s.ready=true;
  dropSources(s);return true;
 }
 bool inspect(std::uint32_t index,Output& out)const noexcept{
  out={};
  if(index>=Slots||!slots_[index].ready||slots_[index].poisoned)
   return false;
  const auto& s=slots_[index];
  out.residual=s.residual.image;out.replay=s.replay.image;
  out.mask=s.mask.image;out.layout=VK_IMAGE_LAYOUT_GENERAL;
  out.slot=index;out.width=width_;out.height=height_;
  out.generation=s.source.generation;out.epoch=s.source.epoch;
  out.serial=s.source.serial;out.fenceComplete=true;
  return true;
 }
 bool retire(std::uint32_t index,const Source& source)noexcept{
  if(index>=Slots||!slots_[index].ready||
     !same(source)||slots_[index].source.serial!=source.serial||
     slots_[index].source.generation!=source.generation||
     slots_[index].source.epoch!=source.epoch)return false;
  slots_[index].ready=false;++retired_;return true;
 }
 bool closeOnLiveDevice(bool nativeIdentical)noexcept{
  if(!nativeIdentical||!initialized()||poisoned_||occupied())
   return false;
  for(auto& s:slots_){
   dropSources(s);
   drop(s.residual);drop(s.replay);drop(s.mask);
   if(s.fence)v_.DestroyFence(device_,s.fence,nullptr);
   s={};
  }
  if(descriptors_)v_.DestroyDescriptorPool(device_,descriptors_,nullptr);
  if(pipeline_)v_.DestroyPipeline(device_,pipeline_,nullptr);
  if(pipelineLayout_)v_.DestroyPipelineLayout(device_,pipelineLayout_,nullptr);
  if(layout_)v_.DestroyDescriptorSetLayout(device_,layout_,nullptr);
  if(shader_)v_.DestroyShaderModule(device_,shader_,nullptr);
  if(sampler_)v_.DestroySampler(device_,sampler_,nullptr);
  if(pool_)v_.DestroyCommandPool(device_,pool_,nullptr);
  device_=VK_NULL_HANDLE;return true;
 }
};
} // namespace ldgf_c03_display_gpu
