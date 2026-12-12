// SPDX-License-Identifier: MIT
#pragma once
// Private GPU-only experimental conversion of two fenced DXVK snapshots.
// No swapchain, no Present, no SDK dispatch and no cross-device image lease.
#include "fsr_gpu_snapshot.h"
#include "host_fsr_inputs_spirv.h"
#include "host_fsr_overlay_spirv.h"
#include <cstring>
#include <array>
namespace ldgf_fsr_convert {
using Resources=ldgf_fsr_snapshot::Snapshot::Resources;
class Converter {
 ldgf_depth::Ref<ID3D9VkInteropDevice> interop;
 VkDevice device{};VkPhysicalDevice physical{};VkQueue queue{};
 uint32_t family=0,width=0,height=0;
 VkCommandPool pool{};VkCommandBuffer cmd{};VkFence fence{};
 VkSampler sampler{};VkShaderModule module{};
 VkBuffer sampleBuffer{};VkDeviceMemory sampleMemory{};
 struct SampleStats{
  uint32_t count=0,midDepth=0,agree=0,disagree=0,nonzero=0,invalid=0;
  float motionMax=0;bool readback=false;
  uint64_t sampledFingerprint=0;
 } sample{};
 VkDescriptorSetLayout setLayout{};VkPipelineLayout layout{};
 VkPipeline pipeline{};VkDescriptorPool descriptorPool{};VkDescriptorSet descriptor{};
 struct Image{VkImage image{};VkDeviceMemory memory{};VkImageView view{};VkFormat format=VK_FORMAT_UNDEFINED;};
 Image depthPrevious,depthCurrent,motion,output,overlayMask,neutralNearBefore,neutralNearAfter;
 // Native F7 HDR16F -> bounded, private RGBA8 scene-color candidates.
 Image sceneColorPrevious,sceneColorCurrent;
 bool sceneColorsConverted=false;
 std::array<float,16> sceneVp{};
 VkImageView sourcePrevious{},sourceCurrent{},sourceCameraColor{},sourcePresentColor{};
 VkDescriptorSetLayout overlaySetLayout{};
 VkPipelineLayout overlayLayout{};
 VkDescriptorPool overlayDescriptorPool{};
 VkDescriptorSet overlayDescriptor{};
 VkPipeline overlayPipeline{};
 bool pending=false,completed=false,usedHistory=false,sceneOnly=false;
#define CVT_FN(n) PFN_##n n=nullptr
 CVT_FN(vkCreateCommandPool);CVT_FN(vkDestroyCommandPool);
 CVT_FN(vkAllocateCommandBuffers);CVT_FN(vkResetCommandPool);
 CVT_FN(vkBeginCommandBuffer);CVT_FN(vkEndCommandBuffer);
 CVT_FN(vkCreateFence);CVT_FN(vkDestroyFence);CVT_FN(vkResetFences);
 CVT_FN(vkWaitForFences);CVT_FN(vkGetFenceStatus);CVT_FN(vkQueueSubmit);
 CVT_FN(vkCreateImage);CVT_FN(vkDestroyImage);
 CVT_FN(vkGetImageMemoryRequirements);CVT_FN(vkAllocateMemory);
 CVT_FN(vkFreeMemory);CVT_FN(vkBindImageMemory);
 CVT_FN(vkCreateBuffer);CVT_FN(vkDestroyBuffer);
 CVT_FN(vkGetBufferMemoryRequirements);CVT_FN(vkBindBufferMemory);
 CVT_FN(vkMapMemory);CVT_FN(vkUnmapMemory);CVT_FN(vkCmdCopyImageToBuffer);
 CVT_FN(vkCmdBlitImage);
 CVT_FN(vkCreateImageView);CVT_FN(vkDestroyImageView);
 CVT_FN(vkCreateSampler);CVT_FN(vkDestroySampler);
 CVT_FN(vkCreateShaderModule);CVT_FN(vkDestroyShaderModule);
 CVT_FN(vkCreateDescriptorSetLayout);CVT_FN(vkDestroyDescriptorSetLayout);
 CVT_FN(vkCreatePipelineLayout);CVT_FN(vkDestroyPipelineLayout);
 CVT_FN(vkCreateComputePipelines);CVT_FN(vkDestroyPipeline);
 CVT_FN(vkCreateDescriptorPool);CVT_FN(vkDestroyDescriptorPool);
 CVT_FN(vkAllocateDescriptorSets);CVT_FN(vkUpdateDescriptorSets);
 CVT_FN(vkCmdPipelineBarrier);CVT_FN(vkCmdClearColorImage);CVT_FN(vkCmdBindPipeline);
 CVT_FN(vkCmdBindDescriptorSets);CVT_FN(vkCmdPushConstants);CVT_FN(vkCmdDispatch);
#undef CVT_FN
 VkPhysicalDeviceMemoryProperties memory{};
 VkDeviceMemory allocate(VkMemoryRequirements r) {
  for(uint32_t i=0;i<memory.memoryTypeCount;++i)
   if((r.memoryTypeBits&(1u<<i))&&
      (memory.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)){
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    a.allocationSize=r.size;a.memoryTypeIndex=i;
    VkDeviceMemory m{};
    ldgf_depth::check(vkAllocateMemory(device,&a,nullptr,&m),"FSR input allocate");
    return m;
   }
  throw std::runtime_error("FSR input no device-local memory type");
 }
 VkImageView makeView(VkImage source,VkFormat fmt,VkImageAspectFlags aspect) {
  VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  ci.image=source;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;ci.format=fmt;
  ci.subresourceRange={aspect,0,1,0,1};
  VkImageView out{};
  ldgf_depth::check(vkCreateImageView(device,&ci,nullptr,&out),"FSR input view");
  return out;
 }
 void make(Image& o,VkFormat fmt,bool readOnly=false) {
  o.format=fmt;
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=fmt;ci.extent={width,height,1};
  ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|
           (readOnly?0u:(VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT));
  ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  ldgf_depth::check(vkCreateImage(device,&ci,nullptr,&o.image),"FSR input image");
  VkMemoryRequirements req{};
  vkGetImageMemoryRequirements(device,o.image,&req);
  o.memory=allocate(req);
  ldgf_depth::check(vkBindImageMemory(device,o.image,o.memory,0),"FSR input bind");
  o.view=makeView(o.image,fmt,VK_IMAGE_ASPECT_COLOR_BIT);
 }
 void drop(Image& o) noexcept {
  if(o.view&&vkDestroyImageView)vkDestroyImageView(device,o.view,nullptr);
  if(o.image&&vkDestroyImage)vkDestroyImage(device,o.image,nullptr);
  if(o.memory&&vkFreeMemory)vkFreeMemory(device,o.memory,nullptr);
  o={};
 }
 void init(IDirect3DDevice9* d,const Resources& old,const Resources& now,
           const Resources* present){
  // Null present is an explicit F7 scene-only GPU conversion: never
  // reinterpret a primary BGRA8 backbuffer as the postscene HDR16F image.
  ldgf_depth::require(old.complete&&now.complete&&old.device&&
   old.device==now.device&&old.physical==now.physical&&
   old.queue==now.queue&&old.family==now.family&&
   old.width==now.width&&old.height==now.height&&
   old.colorFormat==now.colorFormat&&old.depthFormat==now.depthFormat&&
   old.depth&&now.depth&&old.depth!=now.depth&&
   old.color&&now.color&&old.color!=now.color&&
   old.width>=64&&old.height>=64&&old.width<=2560&&old.height<=1440&&
   (!present||(present->complete&&present->device==now.device&&
   present->physical==now.physical&&present->queue==now.queue&&
   present->family==now.family&&present->width==now.width&&
   present->height==now.height&&present->color&&
   present->color!=now.color&&present->colorFormat==now.colorFormat)),
   "FSR input snapshot ownership/shape mismatch");
  ldgf_depth::require(SUCCEEDED(d->QueryInterface(
   __uuidof(ID3D9VkInteropDevice),reinterpret_cast<void**>(interop.put())))
   &&interop.p,"FSR input DXVK device missing");
  VkInstance instance{};VkPhysicalDevice p{};VkDevice native{};
  VkQueue q{};uint32_t fam=0;
  interop->GetVulkanHandles(&instance,&p,&native);
  interop->GetSubmissionQueue(&q,nullptr,&fam);
  ldgf_depth::require(native==now.device&&p==now.physical&&
    q==now.queue&&fam==now.family,"FSR input wrong Vulkan device or queue");
  device=native;physical=p;queue=q;family=fam;width=now.width;height=now.height;
  sceneOnly=present==nullptr;
  HMODULE dll=GetModuleHandleW(L"vulkan-1.dll");
  auto gipa=dll?reinterpret_cast<PFN_vkGetInstanceProcAddr>(
    GetProcAddress(dll,"vkGetInstanceProcAddr")):nullptr;
  ldgf_depth::require(gipa!=nullptr,"FSR input Vulkan loader missing");
  auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
    gipa(instance,"vkGetDeviceProcAddr"));
  ldgf_depth::require(gdpa!=nullptr,"FSR input Vulkan device procedures missing");
#define CVT_LOAD(n) n=reinterpret_cast<PFN_##n>(gdpa(device,#n));ldgf_depth::require(n!=nullptr,#n)
  CVT_LOAD(vkCreateCommandPool);CVT_LOAD(vkDestroyCommandPool);
  CVT_LOAD(vkAllocateCommandBuffers);CVT_LOAD(vkResetCommandPool);
  CVT_LOAD(vkBeginCommandBuffer);CVT_LOAD(vkEndCommandBuffer);
  CVT_LOAD(vkCreateFence);CVT_LOAD(vkDestroyFence);CVT_LOAD(vkResetFences);
  CVT_LOAD(vkWaitForFences);CVT_LOAD(vkGetFenceStatus);CVT_LOAD(vkQueueSubmit);
  CVT_LOAD(vkCreateImage);CVT_LOAD(vkDestroyImage);
  CVT_LOAD(vkGetImageMemoryRequirements);CVT_LOAD(vkAllocateMemory);
  CVT_LOAD(vkFreeMemory);CVT_LOAD(vkBindImageMemory);
  CVT_LOAD(vkCreateBuffer);CVT_LOAD(vkDestroyBuffer);
  CVT_LOAD(vkGetBufferMemoryRequirements);CVT_LOAD(vkBindBufferMemory);
  CVT_LOAD(vkMapMemory);CVT_LOAD(vkUnmapMemory);CVT_LOAD(vkCmdCopyImageToBuffer);
  CVT_LOAD(vkCmdBlitImage);
  CVT_LOAD(vkCreateImageView);CVT_LOAD(vkDestroyImageView);
  CVT_LOAD(vkCreateSampler);CVT_LOAD(vkDestroySampler);
  CVT_LOAD(vkCreateShaderModule);CVT_LOAD(vkDestroyShaderModule);
  CVT_LOAD(vkCreateDescriptorSetLayout);CVT_LOAD(vkDestroyDescriptorSetLayout);
  CVT_LOAD(vkCreatePipelineLayout);CVT_LOAD(vkDestroyPipelineLayout);
  CVT_LOAD(vkCreateComputePipelines);CVT_LOAD(vkDestroyPipeline);
  CVT_LOAD(vkCreateDescriptorPool);CVT_LOAD(vkDestroyDescriptorPool);
  CVT_LOAD(vkAllocateDescriptorSets);CVT_LOAD(vkUpdateDescriptorSets);
  CVT_LOAD(vkCmdPipelineBarrier);CVT_LOAD(vkCmdClearColorImage);
  CVT_LOAD(vkCmdBindPipeline);
  CVT_LOAD(vkCmdBindDescriptorSets);CVT_LOAD(vkCmdPushConstants);CVT_LOAD(vkCmdDispatch);
#undef CVT_LOAD
  auto getMemory=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
    gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
  auto getFormats=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
    gipa(instance,"vkGetPhysicalDeviceFormatProperties"));
  ldgf_depth::require(getMemory&&getFormats,"FSR input capability query missing");
  auto getFamilies=reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
    gipa(instance,"vkGetPhysicalDeviceQueueFamilyProperties"));
  ldgf_depth::require(getFamilies!=nullptr,"FSR input queue properties unavailable");
  uint32_t familyCount=0;getFamilies(physical,&familyCount,nullptr);
  ldgf_depth::require(familyCount>0&&familyCount<=256&&family<familyCount,
                      "FSR input queue family invalid");
  std::vector<VkQueueFamilyProperties> families(familyCount);
  getFamilies(physical,&familyCount,families.data());
  ldgf_depth::require((families[family].queueFlags&VK_QUEUE_COMPUTE_BIT)!=0,
                      "FSR input DXVK queue lacks compute");
  VkFormatProperties depthProps{};
  getFormats(physical,now.depthFormat,&depthProps);
  ldgf_depth::require(
    (depthProps.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)!=0,
    "FSR input raw depth cannot be sampled");
  if(sceneOnly){
   // Clamped floating-point -> UNORM format adaptation, not the original
   // game's tone mapper, and not an authenticated pre-HUD display color.
   ldgf_depth::require(old.colorFormat==VK_FORMAT_R16G16B16A16_SFLOAT&&
    now.colorFormat==VK_FORMAT_R16G16B16A16_SFLOAT&&
    old.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    now.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    "F7 scene color requires fenced private HDR16F images");
   VkFormatProperties src{},dst{};
   getFormats(physical,old.colorFormat,&src);
   getFormats(physical,VK_FORMAT_R8G8B8A8_UNORM,&dst);
   ldgf_depth::require((src.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT)!=0&&
    (dst.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT)!=0,
    "F7 HDR16F to RGBA8 native blit unsupported");
  }
  getMemory(physical,&memory);
  for(VkFormat format:{VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32_SFLOAT,
                       VK_FORMAT_R8G8B8A8_UNORM}){
   VkFormatProperties props{};getFormats(physical,format,&props);
   ldgf_depth::require(
    (props.optimalTilingFeatures&
     (VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))==
     (VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT),
    "FSR input float storage format unsupported");
  }
  VkFormatProperties neutralProps{};
  getFormats(physical,VK_FORMAT_R16G16B16A16_SFLOAT,&neutralProps);
  ldgf_depth::require(
   (neutralProps.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)!=0,
   "FSR disabled near HDR16F sampling unsupported");
  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  poolInfo.queueFamilyIndex=family;
  ldgf_depth::check(vkCreateCommandPool(device,&poolInfo,nullptr,&pool),
                    "FSR input pool");
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;
  ldgf_depth::check(vkAllocateCommandBuffers(device,&ca,&cmd),"FSR input command");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  ldgf_depth::check(vkCreateFence(device,&fi,nullptr,&fence),"FSR input fence");
  make(depthPrevious,VK_FORMAT_R32_SFLOAT);
  make(depthCurrent,VK_FORMAT_R32_SFLOAT);
  make(motion,VK_FORMAT_R32G32_SFLOAT);
  if(sceneOnly){
   make(sceneColorPrevious,VK_FORMAT_R8G8B8A8_UNORM);
   make(sceneColorCurrent,VK_FORMAT_R8G8B8A8_UNORM);
  }
  if(!sceneOnly){
   make(output,VK_FORMAT_R8G8B8A8_UNORM);
   make(overlayMask,VK_FORMAT_R8G8B8A8_UNORM);
   make(neutralNearBefore,VK_FORMAT_R16G16B16A16_SFLOAT,true);
   make(neutralNearAfter,VK_FORMAT_R16G16B16A16_SFLOAT,true);
  }
  sourcePrevious=makeView(old.depth,old.depthFormat,VK_IMAGE_ASPECT_DEPTH_BIT);
  sourceCurrent=makeView(now.depth,now.depthFormat,VK_IMAGE_ASPECT_DEPTH_BIT);
  if(present){
   sourceCameraColor=makeView(now.color,now.colorFormat,VK_IMAGE_ASPECT_COLOR_BIT);
   sourcePresentColor=makeView(present->color,present->colorFormat,VK_IMAGE_ASPECT_COLOR_BIT);
  }
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  si.magFilter=si.minFilter=VK_FILTER_NEAREST;
  si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  ldgf_depth::check(vkCreateSampler(device,&si,nullptr,&sampler),"FSR input sampler");
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sm.codeSize=sizeof(hostFsrInputsSpirv);sm.pCode=hostFsrInputsSpirv;
  ldgf_depth::check(vkCreateShaderModule(device,&sm,nullptr,&module),"FSR input shader");
  VkDescriptorSetLayoutBinding bindings[]={
    {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
    {1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
    {2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
    {4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}
  };
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount=4;li.pBindings=bindings;
  ldgf_depth::check(vkCreateDescriptorSetLayout(device,&li,nullptr,&setLayout),"FSR input set layout");
  VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(ldgf_depth::Push)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&setLayout;
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
  ldgf_depth::check(vkCreatePipelineLayout(device,&pl,nullptr,&layout),"FSR input pipeline layout");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.layout=layout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=module;cp.stage.pName="main";
  ldgf_depth::check(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),
                    "FSR input pipeline");
  VkDescriptorPoolSize sizes[]={
    {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},
    {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,3}};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets=1;dpi.poolSizeCount=2;dpi.pPoolSizes=sizes;
  ldgf_depth::check(vkCreateDescriptorPool(device,&dpi,nullptr,&descriptorPool),
                    "FSR input descriptor pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=descriptorPool;ai.descriptorSetCount=1;ai.pSetLayouts=&setLayout;
  ldgf_depth::check(vkAllocateDescriptorSets(device,&ai,&descriptor),"FSR input descriptor");
  if(present)setupOverlay();
 }
 void setupOverlay(){
  VkDescriptorSetLayoutBinding bindings[]={
   {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount=3;li.pBindings=bindings;
  ldgf_depth::check(vkCreateDescriptorSetLayout(device,&li,nullptr,&overlaySetLayout),
                    "FSR overlay set layout");
  VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,16};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&overlaySetLayout;
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
  ldgf_depth::check(vkCreatePipelineLayout(device,&pl,nullptr,&overlayLayout),
                    "FSR overlay pipeline layout");
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sm.codeSize=sizeof(hostFsrOverlaySpirv);sm.pCode=hostFsrOverlaySpirv;
  VkShaderModule shader{};
  ldgf_depth::check(vkCreateShaderModule(device,&sm,nullptr,&shader),
                    "FSR overlay shader module");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.layout=overlayLayout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=shader;cp.stage.pName="main";
  const VkResult status=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cp,
                                                 nullptr,&overlayPipeline);
  vkDestroyShaderModule(device,shader,nullptr);
  ldgf_depth::check(status,"FSR overlay pipeline");
  VkDescriptorPoolSize sizes[]={
   {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},
   {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
  VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  poolInfo.maxSets=1;poolInfo.poolSizeCount=2;poolInfo.pPoolSizes=sizes;
  ldgf_depth::check(vkCreateDescriptorPool(device,&poolInfo,nullptr,&overlayDescriptorPool),
                    "FSR overlay descriptor pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=overlayDescriptorPool;ai.descriptorSetCount=1;
  ai.pSetLayouts=&overlaySetLayout;
  ldgf_depth::check(vkAllocateDescriptorSets(device,&ai,&overlayDescriptor),
                    "FSR overlay descriptor");
  VkDescriptorImageInfo infos[]={
   {sampler,sourceCameraColor,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {sampler,sourcePresentColor,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {VK_NULL_HANDLE,overlayMask.view,VK_IMAGE_LAYOUT_GENERAL}};
  VkWriteDescriptorSet writes[3]{};
  for(uint32_t i=0;i<3;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=overlayDescriptor;
   writes[i].dstBinding=i;writes[i].descriptorCount=1;
   writes[i].descriptorType=bindings[i].descriptorType;
   writes[i].pImageInfo=&infos[i];
  }
  vkUpdateDescriptorSets(device,3,writes,0,nullptr);
 }
 void recordOverlay(){
  ldgf_depth::check(vkResetCommandPool(device,pool,0),"FSR overlay reset pool");
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&bi),"FSR overlay begin");
  VkImageMemoryBarrier image{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  image.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  image.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  image.dstAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
  image.srcQueueFamilyIndex=image.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  image.image=overlayMask.image;
  image.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&image);
  struct OverlayPush{uint32_t width,height;float threshold;uint32_t reserved;};
  static_assert(sizeof(OverlayPush)==16,"overlay push constant ABI");
  const OverlayPush p{width,height,.125f,0};
  // Explicit near-protection-OFF compatibility resources only. Each is a
  // distinct, initialized RGBA16F texture. Do not claim world/viewmodel
  // before/after evidence or ever set the near-protection flag from these.
  VkClearColorValue black{};
  for(VkImage n:{neutralNearBefore.image,neutralNearAfter.image}){
   VkImageMemoryBarrier before{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   before.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
   before.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   before.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   before.srcQueueFamilyIndex=before.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   before.image=n;
   before.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&before);
   vkCmdClearColorImage(cmd,n,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        &black,1,&before.subresourceRange);
   before.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   before.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   before.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   before.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&before);
  }
  vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,overlayPipeline);
  vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,
    overlayLayout,0,1,&overlayDescriptor,0,nullptr);
  vkCmdPushConstants(cmd,overlayLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
  vkCmdDispatch(cmd,(width+7)/8,(height+7)/8,1);
  image.oldLayout=image.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  image.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
  image.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&image);
  ldgf_depth::check(vkEndCommandBuffer(cmd),"FSR overlay end");
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount=1;si.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true;
  const VkResult submitted=vkQueueSubmit(queue,1,&si,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(submitted,"FSR overlay submit");
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,250000000ull),
                    "FSR overlay fence");
  pending=false;
  ldgf_depth::check(vkResetFences(device,1,&fence),"FSR overlay fence reset");
 }
 void record(bool first,VkImageView source,Image& depthOut,
             Image& previousDepth,const ldgf_depth::Push& push){
  ldgf_depth::check(vkResetCommandPool(device,pool,0),"FSR input pool reset");
  VkDescriptorImageInfo images[]={
    {sampler,source,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
    {VK_NULL_HANDLE,depthOut.view,VK_IMAGE_LAYOUT_GENERAL},
    {VK_NULL_HANDLE,motion.view,VK_IMAGE_LAYOUT_GENERAL},
    {VK_NULL_HANDLE,previousDepth.view,VK_IMAGE_LAYOUT_GENERAL}
  };
  const uint32_t binding[]={0,1,2,4};
  VkDescriptorType types[]={
    VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
  VkWriteDescriptorSet writes[4]{};
  for(int i=0;i<4;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=descriptor;writes[i].dstBinding=binding[i];
   writes[i].descriptorCount=1;writes[i].descriptorType=types[i];
   writes[i].pImageInfo=&images[i];
  }
  vkUpdateDescriptorSets(device,4,writes,0,nullptr);
  VkCommandBufferBeginInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  ci.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&ci),"FSR input begin");
  // First pass initializes ALL descriptor-bound writable images,
  // including depthCurrent which is only a history placeholder initially.
  // Second pass keeps completed previous depth in GENERAL for imageLoad.
  Image* targets[]={&depthPrevious,&depthCurrent,&motion,&output};
  for(unsigned i=0;i<4;++i){
   if(sceneOnly&&i==3)continue; // no Present-color output in F7 scene-only mode
   if(!first&&i==3)continue; // output target remains GENERAL
   if(!first&&i==0)continue; // previous depth is read-only on second pass
   Image* out=targets[i];
   VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   bar.oldLayout=first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_GENERAL;
   bar.newLayout=VK_IMAGE_LAYOUT_GENERAL;
   bar.srcAccessMask=first?0:VK_ACCESS_SHADER_WRITE_BIT;
   bar.dstAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
   bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   bar.image=out->image;bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(cmd,first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&bar);
  }
  if(!first){
   VkImageMemoryBarrier history{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   history.oldLayout=history.newLayout=VK_IMAGE_LAYOUT_GENERAL;
   history.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
   history.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   history.srcQueueFamilyIndex=history.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   history.image=previousDepth.image;
   history.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&history);
  }
  vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&descriptor,0,nullptr);
  vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(push),&push);
  vkCmdDispatch(cmd,(width+7)/8,(height+7)/8,1);
  ldgf_depth::check(vkEndCommandBuffer(cmd),"FSR input end");
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount=1;si.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true;
  const VkResult submitted=vkQueueSubmit(queue,1,&si,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(submitted,"FSR input submit");
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,250000000ull),
                    "FSR input fence");
  pending=false;
  ldgf_depth::check(vkResetFences(device,1,&fence),"FSR input reset fence");
 }
 // Native, privately fenced HDR16F -> RGBA8 transfer for the next FSR
 // input research stage. Color conversion saturates HDR, it is NOT the
 // engine's display tone mapper and grants no HUD/source semantics.
 void blitSceneColor(VkImage from,Image& to){
  ldgf_depth::require(sceneOnly&&from&&to.image&&
   to.format==VK_FORMAT_R8G8B8A8_UNORM,"F7 scene blit input absent");
  ldgf_depth::check(vkResetCommandPool(device,pool,0),"F7 color pool reset");
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&bi),"F7 color begin");
  VkImageMemoryBarrier b[2]{};
  for(auto& x:b){
   x.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   x.srcQueueFamilyIndex=x.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   x.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  b[0].image=from;
  b[0].oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b[0].newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  b[0].srcAccessMask=VK_ACCESS_SHADER_READ_BIT;
  b[0].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  b[1].image=to.image;
  b[1].oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  b[1].newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b[1].dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,b);
  VkImageBlit region{};
  region.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  region.dstSubresource=region.srcSubresource;
  region.srcOffsets[1]={int32_t(width),int32_t(height),1};
  region.dstOffsets[1]=region.srcOffsets[1];
  vkCmdBlitImage(cmd,from,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
   to.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region,VK_FILTER_NEAREST);
  b[0].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  b[0].newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b[0].srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  b[0].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  b[1].oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b[1].newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  b[1].srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  b[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,2,b);
  ldgf_depth::check(vkEndCommandBuffer(cmd),"F7 color end");
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true;
  const auto status=vkQueueSubmit(queue,1,&submit,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(status,"F7 color transfer submit");
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,250000000ull),
                    "F7 color transfer fence");
  pending=false;
  ldgf_depth::check(vkResetFences(device,1,&fence),"F7 color reset fence");
 }
 // Match existing 25 x 8x8 D24 CPU patches with 19,200 bytes of
 // PRIVATE converted R32F+RG32F output; an extra fence gates mapping.
 void sampleSceneOutputs(const uint32_t* expected) {
  constexpr uint32_t N=ldgf_f7_pixels::Samples;
  constexpr VkDeviceSize DepthBytes=N*sizeof(float),Bytes=3*DepthBytes;
  ldgf_depth::require(expected!=nullptr,"F7 output missing expected D24");
  VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  info.size=Bytes;info.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  info.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  ldgf_depth::check(vkCreateBuffer(device,&info,nullptr,&sampleBuffer),
                    "F7 output create staging");
  VkMemoryRequirements req{};
  vkGetBufferMemoryRequirements(device,sampleBuffer,&req);
  uint32_t index=memory.memoryTypeCount;
  for(uint32_t i=0;i<memory.memoryTypeCount;++i)
   if((req.memoryTypeBits&(1u<<i))&&
      (memory.memoryTypes[i].propertyFlags&
       (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
      (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){
    index=i;break;
   }
  ldgf_depth::require(index<memory.memoryTypeCount,
                      "F7 output no coherent staging memory");
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize=req.size;alloc.memoryTypeIndex=index;
  ldgf_depth::check(vkAllocateMemory(device,&alloc,nullptr,&sampleMemory),
                    "F7 output allocate staging");
  ldgf_depth::check(vkBindBufferMemory(device,sampleBuffer,sampleMemory,0),
                    "F7 output bind staging");
  ldgf_depth::check(vkResetCommandPool(device,pool,0),"F7 output reset pool");
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&begin),"F7 output begin");
  VkImage imgs[2]{depthCurrent.image,motion.image};
  VkImageMemoryBarrier bar[2]{};
  for(uint32_t i=0;i<2;++i){
   auto& b=bar[i];b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
   b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
   b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.image=imgs[i];b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,bar);
  for(uint32_t aspect=0;aspect<2;++aspect){
   VkBufferImageCopy regions[ldgf_f7_pixels::Tiles]{};
   for(uint32_t t=0;t<ldgf_f7_pixels::Tiles;++t){
    auto& x=regions[t];
    x.bufferOffset=(aspect?DepthBytes:0u)+
     VkDeviceSize(t)*ldgf_f7_pixels::PixelsPerTile*(aspect?8u:4u);
    x.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    x.imageOffset={int32_t(ldgf_f7_pixels::offset(width,t%ldgf_f7_pixels::Grid)),
                   int32_t(ldgf_f7_pixels::offset(height,t/ldgf_f7_pixels::Grid)),0};
    x.imageExtent={ldgf_f7_pixels::Tile,ldgf_f7_pixels::Tile,1};
   }
   vkCmdCopyImageToBuffer(cmd,imgs[aspect],
    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,sampleBuffer,ldgf_f7_pixels::Tiles,regions);
  }
  for(auto& b:bar){
   b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
   b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  }
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,2,bar);
  ldgf_depth::check(vkEndCommandBuffer(cmd),"F7 output end");
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true;
  const VkResult status=vkQueueSubmit(queue,1,&submit,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(status,"F7 output submit");
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,250000000ull),
                    "F7 output fence");
  pending=false;
  void* mapped=nullptr;
  ldgf_depth::check(vkMapMemory(device,sampleMemory,0,Bytes,0,&mapped),
                    "F7 output map");
  ldgf_depth::require(mapped!=nullptr,"F7 output mapped null");
  const float* z=static_cast<const float*>(mapped);
  const float* flow=z+N;
  SampleStats result{};result.count=N;
  for(uint32_t i=0;i<N;++i){
   const uint32_t d=expected[i]&ldgf_f7_pixels::Mask;
   if(!std::isfinite(z[i])||z[i]<0||z[i]>1.000001f){
    ++result.disagree;
   }else if(d>0&&d<ldgf_f7_pixels::Mask){
    ++result.midDepth;
    if(std::abs(double(z[i])-double(d)/double(ldgf_f7_pixels::Mask))<=0.002)
     ++result.agree;
    else ++result.disagree;
   }
   const float dx=flow[2u*i],dy=flow[2u*i+1u];
   if(!std::isfinite(dx)||!std::isfinite(dy)||
      std::abs(dx)>float(width)||std::abs(dy)>float(height)){
    ++result.invalid;
   }else{
    const float length=std::hypot(dx,dy);
    if(length>0.01f)++result.nonzero;
    if(length>result.motionMax)result.motionMax=length;
   }
  }
  // Retain a bounded raw-float signature. The independent GPU consumer
  // compares the same pixels after both source snapshots are retired.
  uint64_t fingerprint=14695981039346656037ull;
  const auto* raw=static_cast<const uint8_t*>(mapped);
  for(VkDeviceSize n=0;n<Bytes;++n){
   fingerprint^=raw[n];fingerprint*=1099511628211ull;
  }
  vkUnmapMemory(device,sampleMemory);
  result.sampledFingerprint=fingerprint;
  result.readback=true;sample=result;
  ldgf_depth::check(vkResetFences(device,1,&fence),"F7 output reset fence");
 }

public:
 // A previously timed-out converter may later finish; checking its fence
 // is a nonblocking ownership query, not evidence of FSR3 source validity.
 bool pollRetiredFence() noexcept {
  if(!pending)return true;
  if(!device||!fence||!vkGetFenceStatus)return false;
  if(vkGetFenceStatus(device,fence)!=VK_SUCCESS)return false;
  pending=false;return true;
 }
 bool gpuPending() const noexcept {return pending;}
 // The output images may outlive BOTH source snapshots only after the final
 // fenced sample completes and borrowed source VkImageViews are destroyed.
 // Never destroy a source VkImage while the converter still owns its view.
 bool detachCompletedSceneSources() noexcept {
  if(!sceneOnly||!completed||pending||!device||!vkDestroyImageView)
   return false;
  if(sourcePrevious){vkDestroyImageView(device,sourcePrevious,nullptr);sourcePrevious=nullptr;}
  if(sourceCurrent){vkDestroyImageView(device,sourceCurrent,nullptr);sourceCurrent=nullptr;}
  return !sourcePrevious&&!sourceCurrent;
 }
 bool sceneSourcesDetached() const noexcept {
  return sceneOnly&&completed&&!pending&&!sourcePrevious&&!sourceCurrent;
 }
 Converter()=default;
 Converter(const Converter&)=delete;
 Converter& operator=(const Converter&)=delete;
 ~Converter(){
  if(!device)return;
  // Do not destroy any pipeline, image, descriptor or command buffer
  // potentially referenced by an incomplete GPU submission.
  // One-shot diagnostic only: quarantine allocations until device teardown
  // rather than hang the main thread in unbounded vkQueueWaitIdle.
  if(pending)return;
  if(sampleBuffer&&vkDestroyBuffer)vkDestroyBuffer(device,sampleBuffer,nullptr);
  if(sampleMemory&&vkFreeMemory)vkFreeMemory(device,sampleMemory,nullptr);
  if(descriptorPool&&vkDestroyDescriptorPool)vkDestroyDescriptorPool(device,descriptorPool,nullptr);
  if(pipeline&&vkDestroyPipeline)vkDestroyPipeline(device,pipeline,nullptr);
  if(layout&&vkDestroyPipelineLayout)vkDestroyPipelineLayout(device,layout,nullptr);
  if(setLayout&&vkDestroyDescriptorSetLayout)vkDestroyDescriptorSetLayout(device,setLayout,nullptr);
  if(module&&vkDestroyShaderModule)vkDestroyShaderModule(device,module,nullptr);
  if(sampler&&vkDestroySampler)vkDestroySampler(device,sampler,nullptr);
  if(sourceCurrent&&vkDestroyImageView)vkDestroyImageView(device,sourceCurrent,nullptr);
  if(sourcePrevious&&vkDestroyImageView)vkDestroyImageView(device,sourcePrevious,nullptr);
  if(overlayDescriptorPool&&vkDestroyDescriptorPool)vkDestroyDescriptorPool(device,overlayDescriptorPool,nullptr);
  if(overlayPipeline&&vkDestroyPipeline)vkDestroyPipeline(device,overlayPipeline,nullptr);
  if(overlayLayout&&vkDestroyPipelineLayout)vkDestroyPipelineLayout(device,overlayLayout,nullptr);
  if(overlaySetLayout&&vkDestroyDescriptorSetLayout)vkDestroyDescriptorSetLayout(device,overlaySetLayout,nullptr);
  if(sourceCameraColor&&vkDestroyImageView)vkDestroyImageView(device,sourceCameraColor,nullptr);
  if(sourcePresentColor&&vkDestroyImageView)vkDestroyImageView(device,sourcePresentColor,nullptr);
  drop(neutralNearAfter);drop(neutralNearBefore);
  drop(overlayMask);drop(output);drop(motion);drop(depthCurrent);drop(depthPrevious);
  drop(sceneColorCurrent);drop(sceneColorPrevious);
  if(fence&&vkDestroyFence)vkDestroyFence(device,fence,nullptr);
  if(pool&&vkDestroyCommandPool)vkDestroyCommandPool(device,pool,nullptr);
 }
 struct Result {
  uint32_t width=0,height=0;bool shaderCompleted=false,historyUsed=false;
  VkFormat depthFormat=VK_FORMAT_UNDEFINED,motionFormat=VK_FORMAT_UNDEFINED;
  uint32_t sampleCount=0,depthMid=0,depthAgree=0,depthDisagree=0;
  uint32_t motionNonzero=0,motionInvalid=0;float maxMotionPx=0;
  bool sampleReadback=false;
  uint64_t sampledFingerprint=0;
 };
 struct PrivateOutputs {
  VkDevice device{};
  VkQueue queue{};
  VkImage previousDepth{},currentDepth{},motion{},output{},mask{};
  VkImage neutralBefore{},neutralAfter{};
  bool neutralNearProtectedOff=false;
  VkFormat neutralFormat=VK_FORMAT_UNDEFINED;
  VkImageLayout neutralLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout convertedDepthLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout motionLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout maskLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout layout=VK_IMAGE_LAYOUT_GENERAL;
  uint32_t width=0,height=0;
  bool fenceComplete=false,historyUsed=false;
  uint64_t sampledFingerprint=0;
  VkImage previousColor{},currentColor{};
  VkImageLayout sceneColorLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkFormat sceneColorFormat=VK_FORMAT_UNDEFINED;
  bool sceneColorsConverted=false;
  std::array<float,16> sceneViewProjection{};
 };
 PrivateOutputs outputs() const noexcept {
  return {device,queue,depthPrevious.image,depthCurrent.image,
          motion.image,output.image,overlayMask.image,
          neutralNearBefore.image,neutralNearAfter.image,completed,
          neutralNearBefore.format,
          completed?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,
          completed?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,
          completed?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,
          completed?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,
          completed?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,
          width,height,completed,usedHistory,sample.sampledFingerprint,
           sceneColorPrevious.image,sceneColorCurrent.image,
           sceneColorsConverted?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
             VK_IMAGE_LAYOUT_UNDEFINED,
           sceneColorsConverted?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_UNDEFINED,
           sceneColorsConverted,sceneVp};
 }
 Result run(IDirect3DDevice9* d,const Resources& previous,
            const Resources& current,const Resources& present,
            const float* previousClip,const float* currentClip) {
  ldgf_depth::require(!device,"FSR input conversion is single-use");
  init(d,previous,current,&present);
  ldgf_depth::Push first{}; // First private depth converted with no motion.
  record(true,sourcePrevious,depthPrevious,depthCurrent,first);
  ldgf_depth::Push next{};
  const bool projection=previousClip&&currentClip&&
   ldgf_depth::transform(currentClip,previousClip,next.rows);
  next.flags[0]=projection?1u:0u;
  record(false,sourceCurrent,depthCurrent,depthPrevious,next);
  recordOverlay();
  completed=true;usedHistory=projection;
  return {width,height,completed,projection,
          VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32_SFLOAT};
 }
 // F7 research path: consecutive private scene snapshots, WITHOUT a
 // Present resource, HUD comparison, near-field placeholder or SDK lease.
 // Both depth images must be fully fenced and restored by their owners.
 Result runSceneOnly(IDirect3DDevice9* d,const Resources& previous,
                     const Resources& current,const float* previousClip,
                     const float* currentClip,const uint32_t* expectedD24) {
  ldgf_depth::require(!device,"F7 scene converter is single-use");
  ldgf_depth::require(previousClip&&currentClip,
                      "F7 scene conversion needs two exact-stage cameras");
  ldgf_depth::Push next{};
  ldgf_depth::require(ldgf_depth::transform(currentClip,previousClip,next.rows),
                      "F7 scene camera reprojection invalid");
  next.flags[0]=1u; // Candidate only; NOT dynamic-object motion.
  std::memcpy(sceneVp.data(),currentClip,sizeof(float)*16u);
  init(d,previous,current,nullptr);
  ldgf_depth::Push first{};
  record(true,sourcePrevious,depthPrevious,depthCurrent,first);
  record(false,sourceCurrent,depthCurrent,depthPrevious,next);
  blitSceneColor(previous.color,sceneColorPrevious);
  blitSceneColor(current.color,sceneColorCurrent);
  sceneColorsConverted=true;
  sampleSceneOutputs(expectedD24);
  completed=true;usedHistory=true;
  return {width,height,true,true,
          VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32_SFLOAT,
          sample.count,sample.midDepth,sample.agree,sample.disagree,
          sample.nonzero,sample.invalid,sample.motionMax,sample.readback,
          sample.sampledFingerprint};
 }
};
} // namespace ldgf_fsr_convert
