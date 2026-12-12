// SPDX-License-Identifier: MIT
#pragma once
// Research-only full-resolution GPU output normalization. The OFFSCREEN
// candidate copies FFX RGB into a new PRIVATE RGBA8 image and forces alpha=1.
// No D3D Present is touched, and no claim is made about game tone mapping,
// world/HUD separation, dynamic objects, or native swapchain ownership.
#include "depth_gpu.h"
#include "ldgf_private_output_compose_spv.h"
#include <vulkan/vulkan.h>
#include <cstdint>
#include <stdexcept>
namespace ldgf_fsr_private_compose {
class Candidate {
 VkDevice d{};VkPhysicalDevice physical{};VkImage source{};
 VkImage owned{};VkDeviceMemory memory{};
 VkImageView inputView{},ownedView{};
 VkDescriptorSetLayout descLayout{};VkDescriptorPool descPool{};
 VkDescriptorSet descriptor{};
 VkPipelineLayout pipelineLayout{};VkPipeline pipeline{};
 uint32_t w=0,h=0;
#define PROC(name) PFN_##name name=nullptr
 PROC(vkCreateImage);PROC(vkDestroyImage);
 PROC(vkGetImageMemoryRequirements);PROC(vkBindImageMemory);
 PROC(vkAllocateMemory);PROC(vkFreeMemory);
 PROC(vkCreateImageView);PROC(vkDestroyImageView);
 PROC(vkCreateDescriptorSetLayout);PROC(vkDestroyDescriptorSetLayout);
 PROC(vkCreateDescriptorPool);PROC(vkDestroyDescriptorPool);
 PROC(vkAllocateDescriptorSets);PROC(vkUpdateDescriptorSets);
 PROC(vkCreatePipelineLayout);PROC(vkDestroyPipelineLayout);
 PROC(vkCreateShaderModule);PROC(vkDestroyShaderModule);
 PROC(vkCreateComputePipelines);PROC(vkDestroyPipeline);
 PROC(vkCmdPipelineBarrier);PROC(vkCmdBindPipeline);
 PROC(vkCmdBindDescriptorSets);PROC(vkCmdPushConstants);PROC(vkCmdDispatch);
 PROC(vkCmdCopyImageToBuffer);
#undef PROC
 void barrier(VkCommandBuffer cmd,VkImageLayout oldLayout,
              VkImageLayout newLayout,VkAccessFlags from,
              VkAccessFlags to,VkPipelineStageFlags before,
              VkPipelineStageFlags after){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.image=owned;b.oldLayout=oldLayout;b.newLayout=newLayout;
  b.srcAccessMask=from;b.dstAccessMask=to;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(cmd,before,after,0,0,nullptr,0,nullptr,1,&b);
 }
 static VkImageView view(VkDevice d,VkImage img,
                         PFN_vkCreateImageView make){
  VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  ci.image=img;ci.viewType=VK_IMAGE_VIEW_TYPE_2D;
  ci.format=VK_FORMAT_R8G8B8A8_UNORM;
  ci.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  VkImageView v{};
  ldgf_depth::check(make(d,&ci,nullptr,&v),
                    "FSR private composed image view");
  return v;
 }
public:
 Candidate()=default;
 Candidate(const Candidate&)=delete;
 Candidate& operator=(const Candidate&)=delete;
 ~Candidate(){reset();}
 void reset() noexcept{
  if(pipeline&&vkDestroyPipeline)vkDestroyPipeline(d,pipeline,nullptr);
  if(pipelineLayout&&vkDestroyPipelineLayout)
   vkDestroyPipelineLayout(d,pipelineLayout,nullptr);
  if(descPool&&vkDestroyDescriptorPool)
   vkDestroyDescriptorPool(d,descPool,nullptr);
  if(descLayout&&vkDestroyDescriptorSetLayout)
   vkDestroyDescriptorSetLayout(d,descLayout,nullptr);
  if(inputView&&vkDestroyImageView)vkDestroyImageView(d,inputView,nullptr);
  if(ownedView&&vkDestroyImageView)vkDestroyImageView(d,ownedView,nullptr);
  if(owned&&vkDestroyImage)vkDestroyImage(d,owned,nullptr);
  if(memory&&vkFreeMemory)vkFreeMemory(d,memory,nullptr);
  pipeline=VK_NULL_HANDLE;pipelineLayout=VK_NULL_HANDLE;
  descPool=VK_NULL_HANDLE;descLayout=VK_NULL_HANDLE;
  inputView=ownedView=VK_NULL_HANDLE;owned=VK_NULL_HANDLE;
  memory=VK_NULL_HANDLE;
 }
 void init(VkInstance instance,VkPhysicalDevice p,VkDevice device,
           VkImage sdkGenerated,uint32_t width,uint32_t height){
  ldgf_depth::require(!d&&instance&&p&&device&&sdkGenerated&&
   width>=64&&height>=64&&width<=2560&&height<=1440,
   "FSR private compositing source/device/extent invalid");
  d=device;physical=p;source=sdkGenerated;w=width;h=height;
  HMODULE loader=GetModuleHandleW(L"vulkan-1.dll");
  ldgf_depth::require(loader!=nullptr,"FSR private compose Vulkan loader");
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
   GetProcAddress(loader,"vkGetInstanceProcAddr"));
  ldgf_depth::require(gipa!=nullptr,"FSR private compose Vulkan dispatch");
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
   gipa(instance,"vkGetDeviceProcAddr"));
  ldgf_depth::require(gdpa!=nullptr,"FSR private compose device dispatch");
#define LOAD(name) name=reinterpret_cast<PFN_##name>(gdpa(d,#name));ldgf_depth::require(name!=nullptr,"FSR private compose missing "#name)
  LOAD(vkCreateImage);LOAD(vkDestroyImage);
  LOAD(vkGetImageMemoryRequirements);LOAD(vkBindImageMemory);
  LOAD(vkAllocateMemory);LOAD(vkFreeMemory);
  LOAD(vkCreateImageView);LOAD(vkDestroyImageView);
  LOAD(vkCreateDescriptorSetLayout);LOAD(vkDestroyDescriptorSetLayout);
  LOAD(vkCreateDescriptorPool);LOAD(vkDestroyDescriptorPool);
  LOAD(vkAllocateDescriptorSets);LOAD(vkUpdateDescriptorSets);
  LOAD(vkCreatePipelineLayout);LOAD(vkDestroyPipelineLayout);
  LOAD(vkCreateShaderModule);LOAD(vkDestroyShaderModule);
  LOAD(vkCreateComputePipelines);LOAD(vkDestroyPipeline);
  LOAD(vkCmdPipelineBarrier);LOAD(vkCmdBindPipeline);
  LOAD(vkCmdBindDescriptorSets);LOAD(vkCmdPushConstants);LOAD(vkCmdDispatch);
  LOAD(vkCmdCopyImageToBuffer);
#undef LOAD
  const auto getMemory=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
    gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
  const auto getFormats=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
    gipa(instance,"vkGetPhysicalDeviceFormatProperties"));
  ldgf_depth::require(getMemory&&getFormats,
                       "FSR private compose physical Vulkan queries");
  VkFormatProperties fmt{};getFormats(physical,VK_FORMAT_R8G8B8A8_UNORM,&fmt);
  ldgf_depth::require((fmt.optimalTilingFeatures&
    VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)!=0,
    "FSR private compose RGBA8 storage format unsupported");
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType=VK_IMAGE_TYPE_2D;ii.format=VK_FORMAT_R8G8B8A8_UNORM;
  ii.extent={w,h,1};ii.mipLevels=ii.arrayLayers=1;
  ii.samples=VK_SAMPLE_COUNT_1_BIT;ii.tiling=VK_IMAGE_TILING_OPTIMAL;
  ii.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  ii.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
           VK_IMAGE_USAGE_SAMPLED_BIT;
  ldgf_depth::check(vkCreateImage(d,&ii,nullptr,&owned),
                    "FSR private compose output image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(d,owned,&req);
  VkPhysicalDeviceMemoryProperties props{};getMemory(p,&props);
  uint32_t index=props.memoryTypeCount;
  for(uint32_t i=0;i<props.memoryTypeCount;++i){
   if((req.memoryTypeBits&(1u<<i))&&
     (props.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)){
    index=i;break;
   }
  }
  ldgf_depth::require(index<props.memoryTypeCount,
                      "FSR private compose device memory missing");
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize=req.size;alloc.memoryTypeIndex=index;
  ldgf_depth::check(vkAllocateMemory(d,&alloc,nullptr,&memory),
                    "FSR private compose image allocation");
  ldgf_depth::check(vkBindImageMemory(d,owned,memory,0),
                    "FSR private compose image memory bind");
  inputView=view(d,source,vkCreateImageView);
  ownedView=view(d,owned,vkCreateImageView);
  VkDescriptorSetLayoutBinding binding[2]{};
  for(uint32_t i=0;i<2;++i)
   binding[i]={i,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,
               VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dl.bindingCount=2;dl.pBindings=binding;
  ldgf_depth::check(vkCreateDescriptorSetLayout(d,&dl,nullptr,&descLayout),
                    "FSR private compose descriptor layout");
  VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,2};
  VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pool.maxSets=1;pool.poolSizeCount=1;pool.pPoolSizes=&size;
  ldgf_depth::check(vkCreateDescriptorPool(d,&pool,nullptr,&descPool),
                    "FSR private compose descriptor pool");
  VkDescriptorSetAllocateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ds.descriptorPool=descPool;ds.descriptorSetCount=1;ds.pSetLayouts=&descLayout;
  ldgf_depth::check(vkAllocateDescriptorSets(d,&ds,&descriptor),
                    "FSR private compose descriptor set");
  VkDescriptorImageInfo images[2]{};
  images[0].imageView=inputView;images[0].imageLayout=VK_IMAGE_LAYOUT_GENERAL;
  images[1].imageView=ownedView;images[1].imageLayout=VK_IMAGE_LAYOUT_GENERAL;
  VkWriteDescriptorSet writes[2]{};
  for(uint32_t i=0;i<2;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=descriptor;writes[i].dstBinding=i;
   writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   writes[i].descriptorCount=1;writes[i].pImageInfo=&images[i];
  }
  vkUpdateDescriptorSets(d,2,writes,0,nullptr);
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,8};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&descLayout;
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&range;
  ldgf_depth::check(vkCreatePipelineLayout(d,&pl,nullptr,&pipelineLayout),
                    "FSR private compose pipeline layout");
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sm.codeSize=ldgf_private_compose_spv::bytes;
  sm.pCode=ldgf_private_compose_spv::words;
  VkShaderModule shader{};
  ldgf_depth::check(vkCreateShaderModule(d,&sm,nullptr,&shader),
                    "FSR private compose shader");
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  ci.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            nullptr,0,VK_SHADER_STAGE_COMPUTE_BIT,shader,"main",nullptr};
  ci.layout=pipelineLayout;
  const VkResult result=vkCreateComputePipelines(d,VK_NULL_HANDLE,1,
                                                 &ci,nullptr,&pipeline);
  vkDestroyShaderModule(d,shader,nullptr);
  ldgf_depth::check(result,"FSR private compose compute pipeline");
 }
 VkImage image() const noexcept {return owned;}
 void recordAndCopy(VkCommandBuffer cmd,VkBuffer dst,VkDeviceSize offset){
  ldgf_depth::require(pipeline&&owned&&source&&cmd&&dst,
                      "FSR private compositor not initialized");
  barrier(cmd,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,0,
          VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,
                          pipelineLayout,0,1,&descriptor,0,nullptr);
  const uint32_t extent[2]{w,h};
  vkCmdPushConstants(cmd,pipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,
                     0,sizeof(extent),extent);
  vkCmdDispatch(cmd,(w+7u)/8u,(h+7u)/8u,1);
  barrier(cmd,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
          VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  constexpr uint32_t Grid=5,Tile=8,Tiles=Grid*Grid;
  VkBufferImageCopy tiles[Tiles]{};
  for(uint32_t t=0;t<Tiles;++t){
   auto& x=tiles[t];
   x.bufferOffset=offset+VkDeviceSize(t)*64u*4u;
   x.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   const auto ofs=[=](uint32_t extent,uint32_t cell) -> int32_t {
    const uint32_t center=extent*(cell+1u)/(Grid+1u);
    const uint32_t start=center>Tile/2u?center-Tile/2u:0u;
    return static_cast<int32_t>(start+Tile<=extent?start:extent-Tile);
   };
   x.imageOffset={ofs(w,t%Grid),ofs(h,t/Grid),0};
   x.imageExtent={Tile,Tile,1};
  }
  vkCmdCopyImageToBuffer(cmd,owned,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         dst,Tiles,tiles);
  barrier(cmd,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
          VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 }
};
} // namespace ldgf_fsr_private_compose
