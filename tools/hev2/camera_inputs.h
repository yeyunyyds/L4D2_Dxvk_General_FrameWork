// SPDX-License-Identifier: MIT
#pragma once
// Reusable camera-input component for the existing FSR3-facing compute shader
// (shaders/fsr_camera_inputs.comp). Records onto a CALLER-owned command
// buffer; never creates a queue, submits work, waits or presents.
// Outputs are camera-only candidates: no world/HUD/motion certification.
#define VK_NO_PROTOTYPES
#include <ldb_gpu.h>
#include <vulkan/vulkan.h>
#include <cstddef>
#include "../core/frame.h"
#include "../../integration/host_extension/f7_camera_witness.h"
#include "../../integration/host_extension/f7_stage_witness.h"
#include "../host_extension/fsr_f7_camera_push_contract.h"
#include "camera_inputs_spirv.h"
#include <array>
#include <cstdint>
#include <cstring>

namespace ldgf::hev2 {
struct CameraPush {
 float rows[16]{};
 uint32_t flags[4]{};
};
static_assert(sizeof(CameraPush)==80,"FSR camera shader push ABI drift");

// Validated candidate frame. Camera matrices come from the F7 witness paired
// with the same source serial/epoch/thread/dimensions; they never certify the
// scene or display output.
struct CameraFrame {
 uint64_t generation{};
 uint32_t epoch{},width{},height{};
 uint64_t serial{};
 bool presented{},cameraCandidate{};
 std::array<float,16> worldToScreen{},worldToView{};
};
inline bool cameraFrame(const ldgf_bridge::F7EngineCameraWitness& camera,
                        const ldgf_bridge::F7StageWitness& stage,
                        uint64_t generation,uint32_t width,uint32_t height,
                        bool presented,CameraFrame& out)noexcept{
 out={};
 if(!generation||!width||!height||camera.status!=ldgf_bridge::F7EngineCameraReady||
    !camera.epoch||!stage.epoch||camera.epoch!=stage.epoch||
    !camera.thread||camera.thread!=stage.thread||
    !camera.serial||camera.serial!=stage.serial||
    camera.width!=width||camera.height!=height||
    stage.width!=width||stage.height!=height)return false;
 out.generation=generation;out.epoch=camera.epoch;out.width=width;out.height=height;
 out.serial=camera.serial;out.presented=presented;out.cameraCandidate=true;
 std::memcpy(out.worldToScreen.data(),camera.worldToScreen,sizeof(camera.worldToScreen));
 std::memcpy(out.worldToView.data(),camera.worldToView,sizeof(camera.worldToView));
 return true;
}

// Adjacent source pair plus rigid-camera association. Returns false with a
// zero push whenever generation/epoch/dimensions/serial history or camera
// evidence is incomplete; the caller must still seed depth and zero motion.
// No frame interval is fabricated here; interval telemetry stays with the
// Host's observed Present timing.
inline bool prepareCameraPush(const CameraFrame& previous,const CameraFrame& current,
                              CameraPush& out,
                              bool currentPrePresentQualified=false)noexcept{
 out=CameraPush{};
 if(!previous.cameraCandidate||!current.cameraCandidate)return false;
 if(!previous.generation||previous.generation!=current.generation||
    !previous.epoch||previous.epoch!=current.epoch||
    !previous.width||previous.width!=current.width||
    !previous.height||previous.height!=current.height||
    !previous.serial||current.serial!=previous.serial+1)return false;
 ldgf_f7_camera_push::Frame a{},b{};
 a.generation=previous.generation;a.epoch=previous.epoch;a.serial=previous.serial;
 a.presented=previous.presented;a.cameraCandidate=true;
 a.worldToScreen=previous.worldToScreen;a.worldToView=previous.worldToView;
 b.generation=current.generation;b.epoch=current.epoch;b.serial=current.serial;
 b.presented=current.presented;b.cameraCandidate=true;
 b.worldToScreen=current.worldToScreen;b.worldToView=current.worldToView;
 float rows[16]{};
 if(!ldgf_f7_camera_push::prepare(a,b,rows,currentPrePresentQualified))return false;
 std::memcpy(out.rows,rows,sizeof(rows));
 out.flags[0]=1u;
 return true;
}

// Owns only the immutable compute objects/descriptors. Outputs and source
// views are caller-owned so one component can be shared across bounded
// capture slots. Descriptor updates are serialized: the caller must not
// call recordPair again until the command buffer using the previous pair has
// completed. recordPair never submits or retains borrowed image handles.
class CameraConvert {
 struct Ops {
  PFN_vkCreateSampler createSampler{};
  PFN_vkDestroySampler destroySampler{};
  PFN_vkCreateShaderModule createShader{};
  PFN_vkDestroyShaderModule destroyShader{};
  PFN_vkCreateDescriptorSetLayout createSetLayout{};
  PFN_vkDestroyDescriptorSetLayout destroySetLayout{};
  PFN_vkCreateDescriptorPool createPool{};
  PFN_vkDestroyDescriptorPool destroyPool{};
  PFN_vkAllocateDescriptorSets allocateSets{};
  PFN_vkUpdateDescriptorSets updateSets{};
  PFN_vkCreatePipelineLayout createPipelineLayout{};
  PFN_vkDestroyPipelineLayout destroyPipelineLayout{};
  PFN_vkCreateComputePipelines createPipelines{};
  PFN_vkDestroyPipeline destroyPipeline{};
  PFN_vkCmdPipelineBarrier barrier{};
  PFN_vkCmdBindPipeline bindPipeline{};
  PFN_vkCmdBindDescriptorSets bindSets{};
  PFN_vkCmdPushConstants pushConstants{};
  PFN_vkCmdDispatch dispatch{};
  bool complete()const noexcept{
   return createSampler&&destroySampler&&createShader&&destroyShader&&
          createSetLayout&&destroySetLayout&&createPool&&destroyPool&&
          allocateSets&&updateSets&&createPipelineLayout&&destroyPipelineLayout&&
          createPipelines&&destroyPipeline&&barrier&&bindPipeline&&bindSets&&
          pushConstants&&dispatch;
  }
 };
 VkDevice device_{};
 VkSampler sampler_{};
 VkDescriptorSetLayout setLayout_{};
 VkDescriptorPool pool_{};
 VkPipelineLayout pipelineLayout_{};
 VkPipeline pipeline_{};
 VkShaderModule shader_{};
 VkDescriptorSet sets_[2]{};
 Ops v_{};
 bool poisoned_{};
 void destroyObjects()noexcept{
  if(!device_||!v_.destroyPipeline)return;
  if(pipeline_){v_.destroyPipeline(device_,pipeline_,nullptr);pipeline_=VK_NULL_HANDLE;}
  if(pipelineLayout_){v_.destroyPipelineLayout(device_,pipelineLayout_,nullptr);pipelineLayout_=VK_NULL_HANDLE;}
  if(pool_){v_.destroyPool(device_,pool_,nullptr);pool_=VK_NULL_HANDLE;}
  if(setLayout_){v_.destroySetLayout(device_,setLayout_,nullptr);setLayout_=VK_NULL_HANDLE;}
  if(shader_){v_.destroyShader(device_,shader_,nullptr);shader_=VK_NULL_HANDLE;}
  if(sampler_){v_.destroySampler(device_,sampler_,nullptr);sampler_=VK_NULL_HANDLE;}
  sets_[0]=sets_[1]=VK_NULL_HANDLE;
 }
 static void imageBarrier(const Ops& v,VkCommandBuffer cmd,VkImage image,
   VkImageLayout before,VkImageLayout after,VkAccessFlags src,VkAccessFlags dst,
   VkPipelineStageFlags from,VkPipelineStageFlags to)noexcept{
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.image=image;b.oldLayout=before;b.newLayout=after;
  b.srcAccessMask=src;b.dstAccessMask=dst;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  v.barrier(cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
 }
 void writeSet(VkDescriptorSet set,VkImageView source,VkImageView depth,
               VkImageView motion,VkImageView previous)noexcept{
  VkDescriptorImageInfo info[4]{};
  info[0]={sampler_,source,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  info[1]={VK_NULL_HANDLE,depth,VK_IMAGE_LAYOUT_GENERAL};
  info[2]={VK_NULL_HANDLE,motion,VK_IMAGE_LAYOUT_GENERAL};
  info[3]={VK_NULL_HANDLE,previous,VK_IMAGE_LAYOUT_GENERAL};
  constexpr VkDescriptorType types[4]={
   VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
   VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
  constexpr uint32_t bindings[4]={0,1,2,4};
  VkWriteDescriptorSet writes[4]{};
  for(unsigned i=0;i<4;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=set;writes[i].dstBinding=bindings[i];
   writes[i].descriptorCount=1;writes[i].descriptorType=types[i];
   writes[i].pImageInfo=&info[i];
  }
  v_.updateSets(device_,4,writes,0,nullptr);
 }
public:
 CameraConvert()=default;
 CameraConvert(const CameraConvert&)=delete;
 CameraConvert& operator=(const CameraConvert&)=delete;
 ~CameraConvert(){/* Host must close on the live device after drain. */}
 bool initialized()const noexcept{return device_&&pipeline_;}
 bool poisoned()const noexcept{return poisoned_;}
 void poison()noexcept{poisoned_=true;}
 // Creates immutable pipeline/descriptor state on the live device.
 // spvWords==nullptr uses the pinned shader blob compiled from
 // shaders/fsr_camera_inputs.comp.
 bool init(const LDBGpuContext& ctx,const uint32_t* spvWords=nullptr,
           size_t wordCount=0)noexcept{
  if(initialized())return false;
  if(!ctx.device||!ctx.instance||!ctx.physicalDevice||!ctx.getInstanceProcAddr)return false;
  if(!spvWords){spvWords=cameraInputsSpirv;wordCount=sizeof(cameraInputsSpirv)/sizeof(uint32_t);}
  if(!spvWords||wordCount<5||spvWords[0]!=0x07230203u)return false;
  auto d=reinterpret_cast<VkDevice>(ctx.device);
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx.getInstanceProcAddr);
  Ops o{};
#define GET_CAMERA(member,name) o.member=reinterpret_cast<PFN_##name>(lookup(reinterpret_cast<VkInstance>(ctx.instance),#name));if(!o.member)return false
  GET_CAMERA(createSampler,vkCreateSampler);GET_CAMERA(destroySampler,vkDestroySampler);
  GET_CAMERA(createShader,vkCreateShaderModule);GET_CAMERA(destroyShader,vkDestroyShaderModule);
  GET_CAMERA(createSetLayout,vkCreateDescriptorSetLayout);GET_CAMERA(destroySetLayout,vkDestroyDescriptorSetLayout);
  GET_CAMERA(createPool,vkCreateDescriptorPool);GET_CAMERA(destroyPool,vkDestroyDescriptorPool);
  GET_CAMERA(allocateSets,vkAllocateDescriptorSets);GET_CAMERA(updateSets,vkUpdateDescriptorSets);
  GET_CAMERA(createPipelineLayout,vkCreatePipelineLayout);GET_CAMERA(destroyPipelineLayout,vkDestroyPipelineLayout);
  GET_CAMERA(createPipelines,vkCreateComputePipelines);GET_CAMERA(destroyPipeline,vkDestroyPipeline);
  GET_CAMERA(barrier,vkCmdPipelineBarrier);GET_CAMERA(bindPipeline,vkCmdBindPipeline);
  GET_CAMERA(bindSets,vkCmdBindDescriptorSets);GET_CAMERA(pushConstants,vkCmdPushConstants);
  GET_CAMERA(dispatch,vkCmdDispatch);
#undef GET_CAMERA
  if(!o.complete())return false;
  device_=d;v_=o;
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  si.magFilter=si.minFilter=VK_FILTER_NEAREST;
  si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  if(v_.createSampler(device_,&si,nullptr,&sampler_)!=VK_SUCCESS){destroyObjects();return false;}
  const VkDescriptorSetLayoutBinding bindings[4]={
   {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount=4;li.pBindings=bindings;
  if(v_.createSetLayout(device_,&li,nullptr,&setLayout_)!=VK_SUCCESS){destroyObjects();return false;}
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(CameraPush)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&setLayout_;
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&range;
  if(v_.createPipelineLayout(device_,&pl,nullptr,&pipelineLayout_)!=VK_SUCCESS){destroyObjects();return false;}
  VkShaderModuleCreateInfo shader{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  shader.codeSize=wordCount*sizeof(uint32_t);shader.pCode=spvWords;
  if(v_.createShader(device_,&shader,nullptr,&shader_)!=VK_SUCCESS){destroyObjects();return false;}
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.layout=pipelineLayout_;
  cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
  cp.stage.module=shader_;cp.stage.pName="main";
  if(v_.createPipelines(device_,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline_)!=VK_SUCCESS){
   destroyObjects();return false;
  }
  const VkDescriptorPoolSize sizes[2]={
   {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},
   {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,6}};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets=2;dpi.poolSizeCount=2;dpi.pPoolSizes=sizes;
  if(v_.createPool(device_,&dpi,nullptr,&pool_)!=VK_SUCCESS){destroyObjects();return false;}
  VkDescriptorSetLayout layouts[2]={setLayout_,setLayout_};
  VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  da.descriptorPool=pool_;da.descriptorSetCount=2;da.pSetLayouts=layouts;
  if(v_.allocateSets(device_,&da,sets_)!=VK_SUCCESS){destroyObjects();return false;}
  return true;
 }
 // Destroys immutable objects. Only after all caller command buffers using
 // this component have completed or the device is being destroyed.
 void close()noexcept{
  destroyObjects();
  device_=nullptr;v_={};poisoned_=false;
 }
 // Records two passes into cmd:
 //   pass 0 converts the prior (or current when history is invalid) source
 //          depth into previousDepth with flags disabled;
 //   pass 1 converts currentSource into currentDepth and computes
 //          previousPixel-currentPixel motion against previousDepth, or
 //          zero motion when history/camera is invalid.
 // All three output images must be distinct RGBA/R32F/RG32F-sized images in
 // GENERAL layout with matching caller-owned views. Source views must be
 // SHADER_READ_ONLY_OPTIMAL with prior memory visibility. Returns false and
 // poisons the component if the descriptor state cannot be recorded.
 bool recordPair(VkCommandBuffer cmd,uint32_t width,uint32_t height,
                 VkImageView previousSource,VkImageView currentSource,
                 bool adjacentHistory,
                 VkImage previousDepth,VkImageView previousDepthView,
                 VkImage currentDepth,VkImageView currentDepthView,
                 VkImage motion,VkImageView motionView,
                 const CameraPush& camera,bool cameraValid)noexcept{
  if(!initialized()||poisoned_||!cmd||!width||!height||
     !currentSource||!previousDepthView||!currentDepthView||!motionView||
     !previousDepth||!currentDepth||!motion||
     previousDepth==currentDepth||previousDepth==motion||currentDepth==motion){
   return false;
  }
  if(adjacentHistory&&!previousSource)return false;
  const VkImageView source0=adjacentHistory?previousSource:currentSource;
  writeSet(sets_[0],source0,previousDepthView,motionView,currentDepthView);
  writeSet(sets_[1],currentSource,currentDepthView,motionView,previousDepthView);
  // Discard prior private output contents; prior readers have completed by
  // component contract.
  imageBarrier(v_,cmd,previousDepth,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
     0,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  imageBarrier(v_,cmd,currentDepth,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
     0,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  imageBarrier(v_,cmd,motion,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
     0,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  const uint32_t groupsX=(width+7u)/8u,groupsY=(height+7u)/8u;
  const CameraPush seed{};
  v_.bindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline_);
  v_.bindSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout_,0,1,&sets_[0],0,nullptr);
  v_.pushConstants(cmd,pipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(seed),&seed);
  v_.dispatch(cmd,groupsX,groupsY,1);
  const VkAccessFlags rw=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
  imageBarrier(v_,cmd,previousDepth,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,
     VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  imageBarrier(v_,cmd,motion,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,
     VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_WRITE_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  CameraPush pass{};
  if(adjacentHistory&&cameraValid&&camera.flags[0]){
   pass=camera;pass.flags[0]=1u;
  }
  v_.bindSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipelineLayout_,0,1,&sets_[1],0,nullptr);
  v_.pushConstants(cmd,pipelineLayout_,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(pass),&pass);
  v_.dispatch(cmd,groupsX,groupsY,1);
  imageBarrier(v_,cmd,previousDepth,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,
     VK_ACCESS_SHADER_WRITE_BIT,rw,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  imageBarrier(v_,cmd,currentDepth,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,
     VK_ACCESS_SHADER_WRITE_BIT,rw,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  imageBarrier(v_,cmd,motion,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,
     VK_ACCESS_SHADER_WRITE_BIT,rw,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  return true;
 }
};
} // namespace ldgf::hev2
