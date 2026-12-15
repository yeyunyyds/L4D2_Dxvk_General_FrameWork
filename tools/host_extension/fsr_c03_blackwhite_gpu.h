// SPDX-License-Identifier: MIT
#pragma once
// Native Vulkan-only three-slot OFFSCREEN black/white effective-alpha
// reconstruction and compositing of an independent private scene.
// Admission requires a verified identical-draw BLACK/WHITE replay trace,
// four independently fenced source images, including the original
// final display, and exact epoch/serial identity.
// PR #15's before/after snapshots categorically DO NOT qualify.
// The source replay witness is not yet available in live game code.
// No FFX/Layer Submit, no generated Present, no opaque fallback.
#include "fsr_f7_stream_converter.h"
#include "fsr_c03_deferred_handoff.h"
#include "fsr_c03_blackwhite_contract.h"
#include "fsr_c03_native_ui_sharing.h"
#include <array>
#include <cstdint>
#include <stdexcept>
namespace ldgf_c03_blackwhite_gpu {
using Ops=ldgf_f7_stream_convert::Ops;
inline constexpr std::uint32_t Slots=3;
struct Source {
 VkDevice device{};VkPhysicalDevice physical{};VkQueue queue{};
 VkImage black{},white{},generated{},observedFinal{};
 VkImageLayout blackLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageLayout whiteLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageLayout generatedLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageLayout observedFinalLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkFormat format=VK_FORMAT_UNDEFINED;
 std::uint32_t family=UINT32_MAX,width=0,height=0,generation=0,epoch=0;
 std::uint64_t serial=0;
 ldgf_c03_blackwhite::Trace witness{};
 bool blackFenced=false,whiteFenced=false,generatedFenced=false;
 bool observedFinalFenced=false;
 bool privateOwnersHeld=false;
 // The present Host owns actual black/white shadow D3D9 Draw copies,
 // but cannot yet prove that queries/target reads/non-Draw UI are safe.
 // The third image is the original PRE-HUD scene candidate, NOT an
 // independently generated frame. Such sources are COMPUTE-TEST only.
 bool researchOnlyUnproven=false;
 bool thirdIsOriginalPreHud=false;
 bool nativeShadowDrawsIssued=false;
 bool privateInputsValid()const noexcept{
  const bool display=format==VK_FORMAT_B8G8R8A8_UNORM||
    format==VK_FORMAT_R8G8B8A8_UNORM||
    format==VK_FORMAT_A2B10G10R10_UNORM_PACK32||
    format==VK_FORMAT_A2R10G10B10_UNORM_PACK32;
  return device&&physical&&queue&&black&&white&&generated&&
    observedFinal&&observedFinal!=black&&observedFinal!=white&&
    observedFinal!=generated&&
    black!=white&&black!=generated&&white!=generated&&
    blackLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    whiteLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    generatedLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    observedFinalLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    display&&family!=UINT32_MAX&&width>=8&&height>=8&&
    width<=4096&&height<=4096&&generation&&epoch&&serial&&
    blackFenced&&whiteFenced&&generatedFenced&&
    observedFinalFenced&&privateOwnersHeld;
 }
 bool valid()const noexcept{
  return !researchOnlyUnproven&&privateInputsValid()&&
    ldgf_c03_blackwhite::assess(witness)==
        ldgf_c03_blackwhite::Decision::PrivateAlphaCandidateOnly&&
    ldgf_c03_blackwhite::matchesSource(witness,generation,epoch,
       serial,witness.presentUid)&&
    witness.width==width&&witness.height==height;
 }
 bool privateResearchValid()const noexcept{
  // NOT an independent UI alpha proof and NEVER FFX/Layer admission.
  // A field-trial source cannot set the shader's replayProven=1 flag.
  return researchOnlyUnproven&&thirdIsOriginalPreHud&&
    nativeShadowDrawsIssued&&privateInputsValid()&&
    witness.thread&&witness.generation==generation&&witness.epoch==epoch&&
    witness.serial==serial&&witness.stageUid&&
    witness.stageUid<witness.firstAlphaUid&&
    witness.firstAlphaUid<=witness.lastDrawUid&&
    witness.lastDrawUid<witness.presentUid&&
    witness.width==width&&witness.height==height&&
    witness.originalPresentSucceeded&&
    witness.drawCount&&witness.drawCount<=512&&
    witness.drawCount==witness.blackDraws&&
    witness.drawCount==witness.whiteDraws&&
    witness.originalDrawHash!=0&&
    witness.originalDrawHash==witness.blackDrawHash&&
    witness.originalDrawHash==witness.whiteDrawHash&&
    witness.feedbackRead; // explicitly UNKNOWN / unverified
 }
};
struct Output{
 VkImage premultipliedUi{},composite{},validMask{};
 // Native V2 RGBA8 overlay, from the SAME exact FP16-quantized pixels.
 VkImage premultipliedUiRgba8{};
 VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkFormat uiFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
 VkFormat nativeUiFormat=VK_FORMAT_R8G8B8A8_UNORM;
 VkImageLayout nativeUiLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkSharingMode nativeUiSharingMode=VK_SHARING_MODE_EXCLUSIVE;
 VkFormat compositeFormat=VK_FORMAT_R8G8B8A8_UNORM;
 VkFormat maskFormat=VK_FORMAT_R8_UNORM;
 std::uint32_t slot=UINT32_MAX,width=0,height=0,generation=0,epoch=0;
 std::uint64_t serial=0;
 bool fenceComplete=false,privateAlphaCandidateOnly=true;
 bool gameDrawsVerified=false,nativeLayerSubmitted=false;
 bool generatedPresent=false;
 bool researchPreviewOnly=false,thirdInputIsOriginalPreHud=false;
 bool alphaAuthorized=false;
 // Format+fence proof, not scene/HUD pixel semantic certification.
 bool nativeUiQuantizedFromFp16=false;
 // Per-slot image create-time exact topology is NOT a current Acquire
 // source proof, nor proof that the Layer finished reading this image.
 bool nativeUiExactTopologyAtCreation=false;
 bool nativeUiFinalGpuReaderComplete=false;
};
enum class Result:std::uint8_t {Submitted,Backpressure,Invalid,Poisoned};
inline void checked(VkResult r,const char* why){
 if(r!=VK_SUCCESS)throw std::runtime_error(why);
}
class Converter {
 struct Image{VkImage image{};VkDeviceMemory memory{};VkImageView view{};};
 struct Slot {
  Image premultipliedUi{},composite{},validMask{},nativeUiRgba8{},frameRejectLatch{};
  VkCommandBuffer command{};VkFence fence{},privateReaderFence{};
  bool privateReaderSubmitted=false,privateReaderCompleted=false;
  bool privateReaderFenceUsed=false;
  VkDescriptorSet set{};
  VkImageView blackView{},whiteView{},generatedView{},observedFinalView{};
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
 ldgf_c03_native_ui_sharing::Topology nativeUiTopology_{};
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
 Image create(VkFormat format,bool nativeUi=false,bool singleTexel=false){
  Image out{};
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;
  ci.extent={singleTexel?1u:width_,singleTexel?1u:height_,1};
  ci.mipLevels=1;ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
           VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  // Only a matching exact Layer Acquire V2 may specify more than one
  // consumer family at immutable VkImage creation time. In the normal
  // live research Host no such Acquire is present, hence EXCLUSIVE.
  // A concurrent create is topology only: NO generated-frame admission.
  if(nativeUi&&nativeUiTopology_.validFor(
        static_cast<std::uint64_t>(
           reinterpret_cast<std::uintptr_t>(device_)),family_)&&
     nativeUiTopology_.plan.concurrent()){
   ci.sharingMode=VK_SHARING_MODE_CONCURRENT;
   ci.queueFamilyIndexCount=nativeUiTopology_.plan.count;
   ci.pQueueFamilyIndices=nativeUiTopology_.plan.families.data();
  }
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
  if(s.blackView)v_.DestroyImageView(device_,s.blackView,nullptr);
  if(s.whiteView)v_.DestroyImageView(device_,s.whiteView,nullptr);
  if(s.generatedView)v_.DestroyImageView(device_,s.generatedView,nullptr);
  if(s.observedFinalView)v_.DestroyImageView(device_,s.observedFinalView,nullptr);
  s.blackView=s.whiteView=s.generatedView=s.observedFinalView=VK_NULL_HANDLE;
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
  const VkDescriptorImageInfo images[9]={
   {sampler_,s.blackView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {sampler_,s.whiteView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {sampler_,s.generatedView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {VK_NULL_HANDLE,s.premultipliedUi.view,VK_IMAGE_LAYOUT_GENERAL},
   {VK_NULL_HANDLE,s.composite.view,VK_IMAGE_LAYOUT_GENERAL},
   {VK_NULL_HANDLE,s.validMask.view,VK_IMAGE_LAYOUT_GENERAL},
   {VK_NULL_HANDLE,s.nativeUiRgba8.view,VK_IMAGE_LAYOUT_GENERAL},
   {sampler_,s.observedFinalView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {VK_NULL_HANDLE,s.frameRejectLatch.view,VK_IMAGE_LAYOUT_GENERAL}
  };
  VkWriteDescriptorSet writes[9]{};
  for(std::uint32_t i=0;i<9;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=s.set;writes[i].dstBinding=i;
   writes[i].descriptorCount=1;
   writes[i].descriptorType=i<3||i==7?
     VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
     VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   writes[i].pImageInfo=&images[i];
  }
  v_.UpdateDescriptorSets(device_,9,writes,0,nullptr);
 }
 void record(Slot& s,float spread,float tolerance,
             bool verifiedReplay){
  checked(v_.ResetCommandBuffer(s.command,0),"C03 cmd reset");
  VkCommandBufferBeginInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  ci.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  checked(v_.BeginCommandBuffer(s.command,&ci),"C03 cmd begin");
  for(auto image:{s.premultipliedUi.image,s.composite.image,
                  s.validMask.image,s.nativeUiRgba8.image,
                  s.frameRejectLatch.image})
   outputTransition(s.command,image);
  v_.CmdBindPipeline(s.command,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_);
  v_.CmdBindDescriptorSets(s.command,VK_PIPELINE_BIND_POINT_COMPUTE,
     pipelineLayout_,0,1,&s.set,0,nullptr);
  // Per-frame GPU-only global latch. Three separate compute passes
  // (clear -> scan -> emit) with full compute memory barriers enforce
  // cross-workgroup ordering without blocking the real producer queue.
  struct Push{float spread,tolerance;
    std::uint32_t replayProven,maxObservedResidualU8,phase;};
  Push constants{spread,tolerance,verifiedReplay?1u:0u,5u,0u};
  VkMemoryBarrier sequence{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  sequence.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
  sequence.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|
                         VK_ACCESS_SHADER_WRITE_BIT;
  for(std::uint32_t phase=0;phase<3;++phase){
   constants.phase=phase;
   v_.CmdPushConstants(s.command,pipelineLayout_,
      VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(constants),&constants);
   if(phase==0)
    v_.CmdDispatch(s.command,1u,1u,1u);
   else
    v_.CmdDispatch(s.command,(width_+7u)/8u,(height_+7u)/8u,1u);
   if(phase<2)
    v_.CmdPipelineBarrier(s.command,
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
      0,1,&sequence,0,nullptr,0,nullptr);
  }
  VkImageMemoryBarrier barriers[4]{};
  VkImage images[]={s.premultipliedUi.image,s.composite.image,
                    s.validMask.image,s.nativeUiRgba8.image};
  for(std::uint32_t i=0;i<4;++i){
   auto& b=barriers[i];
   b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.image=images[i];b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
   // The RGBA8 native UI output is now physically transitioned into
   // the VkImage layout required by V2 Layer shader sampling.
   b.newLayout=i==3?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                    VK_IMAGE_LAYOUT_GENERAL;
   b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  v_.CmdPipelineBarrier(s.command,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,4,barriers);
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
 bool sameSlotSource(const Slot& slot,const Source& src)const noexcept{
  return same(src)&&slot.source.generation==src.generation&&
    slot.source.epoch==src.epoch&&slot.source.serial==src.serial&&
    slot.source.researchOnlyUnproven==src.researchOnlyUnproven&&
    slot.source.black==src.black&&slot.source.white==src.white&&
    slot.source.generated==src.generated&&
    slot.source.observedFinal==src.observedFinal;
 }
 void init(const Source& src,const Ops& ops,
           const VkPhysicalDeviceMemoryProperties& memory,
           const std::uint32_t* words,std::size_t count,
           const ldgf_c03_native_ui_sharing::Topology& exactUi={}){
  if(initialized()||!(src.valid()||src.privateResearchValid())||
     !words||count<5||
     words[0]!=0x07230203||!ops.CreateImage||!ops.QueueSubmit)
   throw std::runtime_error("C03 init source/shader invalid");
  if(exactUi.present()&&!exactUi.validFor(
       static_cast<std::uint64_t>(
         reinterpret_cast<std::uintptr_t>(src.device)),src.family))
   throw std::runtime_error("C03 native UI sharing lacks exact Acquire");
  nativeUiTopology_=exactUi;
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
   checked(v_.CreateFence(device_,&fi,nullptr,&slot.privateReaderFence),
          "C03 independent GPU reader fence");
   slot.premultipliedUi=create(VK_FORMAT_R16G16B16A16_SFLOAT);
   slot.composite=create(VK_FORMAT_R8G8B8A8_UNORM);
   slot.validMask=create(VK_FORMAT_R8_UNORM);
   slot.nativeUiRgba8=create(VK_FORMAT_R8G8B8A8_UNORM,true);
   slot.frameRejectLatch=create(VK_FORMAT_R32_UINT,false,true);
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
  const VkDescriptorSetLayoutBinding binds[9]={
   {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {3,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {5,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {6,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {7,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {8,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}
  };
  VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dl.bindingCount=9;dl.pBindings=binds;
  checked(v_.CreateDescriptorSetLayout(device_,&dl,nullptr,&layout_),
          "C03 descriptor layout");
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,20};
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
   {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,Slots*4},
   {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,Slots*5}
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
 Result submit(const Source& src,float spread,float tolerance,
               void(*lock)(void*),void(*unlock)(void*),
               void* context,std::uint32_t& outputSlot)noexcept{
  outputSlot=UINT32_MAX;
  if(poisoned_)return Result::Poisoned;
  if(!(src.valid()||src.privateResearchValid())||
     !same(src)||spread<0.f||spread>.1f||
     tolerance<0.f||tolerance>.1f)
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
   if(s.used){
    checked(v_.ResetFences(device_,1,&s.fence),
                       "C03 fence reset");
    if(s.privateReaderFenceUsed){
     if(!s.privateReaderCompleted)
      throw std::runtime_error("C03 private reader not completed");
     checked(v_.ResetFences(device_,1,&s.privateReaderFence),
             "C03 reader fence reset");
    }
    s.privateReaderSubmitted=false;
    s.privateReaderCompleted=false;
    s.privateReaderFenceUsed=false;++reused_;
   }
   dropSources(s);
   s.blackView=view(src.black,src.format);
   s.whiteView=view(src.white,src.format);
   s.generatedView=view(src.generated,src.format);
   s.observedFinalView=view(src.observedFinal,src.format);
   configure(s);record(s,spread,tolerance,src.valid());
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
  // A device/family/dimension match does NOT identify the same frame.
  if(index>=Slots||!slots_[index].pending||poisoned_||
     !sameSlotSource(slots_[index],native))return false;
  auto& s=slots_[index];
  auto result=v_.GetFenceStatus(device_,s.fence);
  if(result==VK_NOT_READY)return false;
  if(result!=VK_SUCCESS){s.poisoned=poisoned_=true;return false;}
  s.pending=false;s.ready=true;
  dropSources(s);return true;
 }
 // PRIVATE diagnostic consumer only. Real Vulkan QueueSubmit is issued
 // on the exact producer queue after its source fence completed.
 // Not an Asteria/FFX final-reader certificate or Layer permission.
 Result queuePrivateUiRead(std::uint32_t index,const Source& source,
                           VkCommandBuffer command,
                           void(*lock)(void*)=nullptr,
                           void(*unlock)(void*)=nullptr,
                           void* context=nullptr)noexcept{
  if(poisoned_)return Result::Poisoned;
  if(index>=Slots||!command||!slots_[index].ready||
     slots_[index].poisoned||slots_[index].privateReaderSubmitted||
     !sameSlotSource(slots_[index],source))
    return Result::Invalid;
  auto& slot=slots_[index];
  bool locked=false;
  try{
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;submit.pCommandBuffers=&command;
   if(lock){lock(context);locked=true;}
   slot.privateReaderSubmitted=true; // fail-closed on ambiguous submit
   const VkResult queued=v_.QueueSubmit(
       queue_,1,&submit,slot.privateReaderFence);
   if(locked){unlock(context);locked=false;}
   checked(queued,"C03 independent private GPU UI reader submit");
   slot.privateReaderFenceUsed=true;
   return Result::Submitted;
  }catch(...){
   if(locked&&unlock)unlock(context);
   slot.poisoned=poisoned_=true;
   return Result::Poisoned;
  }
 }
 bool pollPrivateUiRead(std::uint32_t index,
                        const Source& source)noexcept{
  if(poisoned_||index>=Slots||!slots_[index].ready||
     !sameSlotSource(slots_[index],source)||
     !slots_[index].privateReaderSubmitted||
     !slots_[index].privateReaderFenceUsed)return false;
  auto& slot=slots_[index];
  if(slot.privateReaderCompleted)return true;
  const VkResult status=v_.GetFenceStatus(device_,slot.privateReaderFence);
  if(status==VK_SUCCESS){
   slot.privateReaderCompleted=true;return true;
  }
  if(status==VK_NOT_READY)return false;
  slot.poisoned=poisoned_=true;
  return false;
 }
 bool inspect(std::uint32_t index,Output& out)const noexcept{
  out={};
  if(index>=Slots||!slots_[index].ready||slots_[index].poisoned)
   return false;
  const auto& s=slots_[index];
  out.premultipliedUi=s.premultipliedUi.image;
  out.premultipliedUiRgba8=s.nativeUiRgba8.image;
  out.nativeUiQuantizedFromFp16=true;
  out.nativeUiLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  out.nativeUiExactTopologyAtCreation=
      nativeUiTopology_.validFor(
         static_cast<std::uint64_t>(
             reinterpret_cast<std::uintptr_t>(device_)),family_);
  out.nativeUiSharingMode=out.nativeUiExactTopologyAtCreation&&
         nativeUiTopology_.plan.concurrent()?
         VK_SHARING_MODE_CONCURRENT:VK_SHARING_MODE_EXCLUSIVE;
  out.nativeUiFinalGpuReaderComplete=false;
  out.composite=s.composite.image;out.validMask=s.validMask.image;out.layout=VK_IMAGE_LAYOUT_GENERAL;
  out.slot=index;out.width=width_;out.height=height_;
  out.generation=s.source.generation;out.epoch=s.source.epoch;
  out.serial=s.source.serial;out.fenceComplete=true;
  out.researchPreviewOnly=s.source.researchOnlyUnproven;
  out.thirdInputIsOriginalPreHud=s.source.thirdIsOriginalPreHud;
  out.privateAlphaCandidateOnly=!s.source.researchOnlyUnproven;
  // Even the "verified" path has no Layer authentication here.
  out.alphaAuthorized=false;
  return true;
 }
 bool retire(std::uint32_t index,const Source& source)noexcept{
  if(index>=Slots||!slots_[index].ready||
     slots_[index].poisoned||
     !sameSlotSource(slots_[index],source))return false;
  auto& slot=slots_[index];
  if(slot.privateReaderSubmitted&&!slot.privateReaderCompleted)
   return false;
  slot.ready=false;++retired_;return true;
 }
 bool closeOnLiveDevice(bool nativeIdentical)noexcept{
  if(!nativeIdentical||!initialized()||poisoned_||occupied())
   return false;
  for(auto& s:slots_){
   dropSources(s);
   drop(s.premultipliedUi);drop(s.composite);drop(s.validMask);
   drop(s.nativeUiRgba8);drop(s.frameRejectLatch);
   if(s.privateReaderFence)
    v_.DestroyFence(device_,s.privateReaderFence,nullptr);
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
  nativeUiTopology_={};device_=VK_NULL_HANDLE;return true;
 }
};
} // namespace ldgf_c03_blackwhite_gpu
