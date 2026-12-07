// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <d3d9.h>
#include <vulkan/vulkan.h>
#include "dxvk_interop.h"
#include "host_depth_spirv.h"
#include "depth_math.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "live_models.h"
#include "host_motion_spirv.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <chrono>
namespace ldgf_depth {
template<class T> struct Ref {T* p=nullptr;~Ref(){if(p)p->Release();} T** put(){return &p;} T* operator->()const{return p;}};
inline void check(VkResult r,const char* text){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(text)+" VkResult="+std::to_string(int(r)));}
inline void require(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
struct Evidence{uint32_t samples=0,finiteDepth=0,nonclear=0,projected=0,moving=0,minBits=0,maxBits=0,maxMotionBits=0,depthMatch=0,disoccluded=0;};
struct Push{float rows[16]{};uint32_t flags[4]{};};
static_assert(sizeof(Evidence)==40&&sizeof(Push)==80,"compute ABI");
inline float asFloat(uint32_t x){float f;std::memcpy(&f,&x,4);return f;}
class Probe {
 Ref<ID3D9VkInteropDevice> interop;
 VkInstance instance{};VkPhysicalDevice physical{};VkDevice device{};VkQueue queue{};uint32_t family=0;
 VkPhysicalDeviceMemoryProperties memory{};
 VkCommandPool pool{};VkCommandBuffer cmd{};VkFence fence{};
 VkShaderModule module{};VkDescriptorSetLayout setLayout{};VkPipelineLayout pipeLayout{};VkPipeline pipeline{};VkDescriptorPool descriptors{};VkDescriptorSet set{};VkSampler sampler{};
 VkBuffer stats{};VkDeviceMemory statsMemory{};void* mapped=nullptr;
 struct Image{VkImage image{};VkDeviceMemory mem{};VkImageView view{};};
 Image sourceCopy,depth[2],motion;
 bool pending=false,initialized=false,graphicsQueue=false;
 VkQueryPool timestamps{};uint32_t timestampBits=0;double timestampPeriod=0;
 bool lateSnapshot=false;
 uint32_t write=0,width=0,height=0;VkFormat format=VK_FORMAT_UNDEFINED;
#define FN(n) PFN_##n n=nullptr
 FN(vkCreateCommandPool);FN(vkDestroyCommandPool);FN(vkResetCommandPool);FN(vkAllocateCommandBuffers);FN(vkBeginCommandBuffer);FN(vkEndCommandBuffer);
 FN(vkCreateQueryPool);FN(vkDestroyQueryPool);FN(vkCmdResetQueryPool);FN(vkCmdWriteTimestamp);FN(vkGetQueryPoolResults);
 FN(vkCreateFence);FN(vkDestroyFence);FN(vkResetFences);FN(vkWaitForFences);FN(vkQueueSubmit);FN(vkQueueWaitIdle);
 FN(vkCreateImage);FN(vkDestroyImage);FN(vkGetImageMemoryRequirements);FN(vkAllocateMemory);FN(vkFreeMemory);FN(vkBindImageMemory);
 FN(vkCreateImageView);FN(vkDestroyImageView);FN(vkCreateSampler);FN(vkDestroySampler);
 FN(vkCreateBuffer);FN(vkDestroyBuffer);FN(vkGetBufferMemoryRequirements);FN(vkBindBufferMemory);FN(vkMapMemory);FN(vkUnmapMemory);FN(vkFlushMappedMemoryRanges);FN(vkInvalidateMappedMemoryRanges);
 FN(vkCreateShaderModule);FN(vkDestroyShaderModule);FN(vkCreateDescriptorSetLayout);FN(vkDestroyDescriptorSetLayout);FN(vkCreatePipelineLayout);FN(vkDestroyPipelineLayout);FN(vkCreateComputePipelines);FN(vkDestroyPipeline);
 FN(vkCreateDescriptorPool);FN(vkDestroyDescriptorPool);FN(vkAllocateDescriptorSets);FN(vkUpdateDescriptorSets);
 FN(vkCmdPipelineBarrier);FN(vkCmdCopyImage);FN(vkCmdBindPipeline);FN(vkCmdBindDescriptorSets);FN(vkCmdPushConstants);FN(vkCmdDispatch);
#undef FN
 VkDeviceMemory alloc(VkMemoryRequirements req,VkMemoryPropertyFlags flags){
  for(uint32_t i=0;i<memory.memoryTypeCount;++i)if((req.memoryTypeBits&(1u<<i))&&(memory.memoryTypes[i].propertyFlags&flags)==flags){
   VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;a.memoryTypeIndex=i;VkDeviceMemory m{};check(vkAllocateMemory(device,&a,nullptr,&m),"allocate");return m;}
  throw std::runtime_error("no memory type");
 }
 void image(Image& out,VkFormat format,uint32_t w,uint32_t h,VkImageUsageFlags usage,VkImageAspectFlags aspect){
  VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};i.imageType=VK_IMAGE_TYPE_2D;i.format=format;i.extent={w,h,1};i.mipLevels=1;i.arrayLayers=1;i.samples=VK_SAMPLE_COUNT_1_BIT;i.tiling=VK_IMAGE_TILING_OPTIMAL;i.usage=usage;i.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  check(vkCreateImage(device,&i,nullptr,&out.image),"create image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(device,out.image,&req);out.mem=alloc(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);check(vkBindImageMemory(device,out.image,out.mem,0),"bind image");
  VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};v.image=out.image;v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=format;v.subresourceRange={aspect,0,1,0,1};
  check(vkCreateImageView(device,&v,nullptr,&out.view),"image view");
 }
 void drop(Image& i){if(i.view)vkDestroyImageView(device,i.view,nullptr);if(i.image)vkDestroyImage(device,i.image,nullptr);if(i.mem)vkFreeMemory(device,i.mem,nullptr);}
 void barrier(VkImage image,VkImageAspectFlags aspect,VkImageLayout old,VkImageLayout next,VkPipelineStageFlags from,VkPipelineStageFlags to,VkAccessFlags access,VkAccessFlags dest){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.srcAccessMask=access;b.dstAccessMask=dest;b.oldLayout=old;b.newLayout=next;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=image;b.subresourceRange={aspect,0,1,0,1};
  vkCmdPipelineBarrier(cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
 }
 void bufferBarrier(VkPipelineStageFlags from,VkPipelineStageFlags to,VkAccessFlags access,VkAccessFlags dest){
  VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};b.srcAccessMask=access;b.dstAccessMask=dest;b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.buffer=stats;b.size=VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(cmd,from,to,0,0,nullptr,1,&b,0,nullptr);
 }
 void setup(IDirect3DDevice9* d,VkFormat fmt,uint32_t w,uint32_t h){
  require(SUCCEEDED(d->QueryInterface(__uuidof(ID3D9VkInteropDevice),reinterpret_cast<void**>(interop.put())))&&interop.p,"DXVK device interop unavailable");
  interop->GetVulkanHandles(&instance,&physical,&device);interop->GetSubmissionQueue(&queue,nullptr,&family);
  require(instance&&physical&&device&&queue,"null native handles");
  auto loader=GetModuleHandleW(L"vulkan-1.dll");require(loader!=nullptr,"Vulkan loader unavailable");
  auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader,"vkGetInstanceProcAddr"));require(gipa!=nullptr,"Vulkan instance proc");
  auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(instance,"vkGetDeviceProcAddr"));
  auto getProperties=reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(gipa(instance,"vkGetPhysicalDeviceProperties"));
  auto getMemory=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
  auto getFamilies=reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(gipa(instance,"vkGetPhysicalDeviceQueueFamilyProperties"));
  auto getFormats=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(gipa(instance,"vkGetPhysicalDeviceFormatProperties"));
  require(gdpa&&getMemory&&getFamilies&&getFormats,"Vulkan query functions");
  getMemory(physical,&memory);uint32_t count=0;getFamilies(physical,&count,nullptr);require(count&&count<=256,"queue family count");std::vector<VkQueueFamilyProperties> families(count);getFamilies(physical,&count,families.data());require(family<count&&(families[family].queueFlags&VK_QUEUE_COMPUTE_BIT),"graphics queue lacks compute");graphicsQueue=(families[family].queueFlags&VK_QUEUE_GRAPHICS_BIT)!=0;
  if(getProperties){VkPhysicalDeviceProperties props{};getProperties(physical,&props);timestampBits=families[family].timestampValidBits;timestampPeriod=props.limits.timestampPeriod;}
  VkFormatProperties f{};getFormats(physical,fmt,&f);require((f.optimalTilingFeatures&(VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT))==(VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT),"depth snapshot format unsupported");
  for(auto format:{VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32B32A32_SFLOAT}){getFormats(physical,format,&f);require(f.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT,"storage format unsupported");}
#define LOAD(n) n=reinterpret_cast<PFN_##n>(gdpa(device,#n));require(n!=nullptr,#n)
  LOAD(vkCreateCommandPool);LOAD(vkDestroyCommandPool);LOAD(vkResetCommandPool);LOAD(vkAllocateCommandBuffers);LOAD(vkBeginCommandBuffer);LOAD(vkEndCommandBuffer);
  LOAD(vkCreateFence);LOAD(vkDestroyFence);LOAD(vkResetFences);LOAD(vkWaitForFences);LOAD(vkQueueSubmit);LOAD(vkQueueWaitIdle);
  LOAD(vkCreateImage);LOAD(vkDestroyImage);LOAD(vkGetImageMemoryRequirements);LOAD(vkAllocateMemory);LOAD(vkFreeMemory);LOAD(vkBindImageMemory);LOAD(vkCreateImageView);LOAD(vkDestroyImageView);LOAD(vkCreateSampler);LOAD(vkDestroySampler);
  LOAD(vkCreateBuffer);LOAD(vkDestroyBuffer);LOAD(vkGetBufferMemoryRequirements);LOAD(vkBindBufferMemory);LOAD(vkMapMemory);LOAD(vkUnmapMemory);LOAD(vkFlushMappedMemoryRanges);LOAD(vkInvalidateMappedMemoryRanges);
  LOAD(vkCreateShaderModule);LOAD(vkDestroyShaderModule);LOAD(vkCreateDescriptorSetLayout);LOAD(vkDestroyDescriptorSetLayout);LOAD(vkCreatePipelineLayout);LOAD(vkDestroyPipelineLayout);LOAD(vkCreateComputePipelines);LOAD(vkDestroyPipeline);
  LOAD(vkCreateDescriptorPool);LOAD(vkDestroyDescriptorPool);LOAD(vkAllocateDescriptorSets);LOAD(vkUpdateDescriptorSets);
  LOAD(vkCmdPipelineBarrier);LOAD(vkCmdCopyImage);LOAD(vkCmdBindPipeline);LOAD(vkCmdBindDescriptorSets);LOAD(vkCmdPushConstants);LOAD(vkCmdDispatch);
#undef LOAD
  image(sourceCopy,fmt,w,h,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
  for(auto& z:depth)image(z,VK_FORMAT_R32_SFLOAT,w,h,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
  image(motion,VK_FORMAT_R32G32B32A32_SFLOAT,w,h,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_NEAREST;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  check(vkCreateSampler(device,&si,nullptr,&sampler),"sampler");
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=sizeof(Evidence);bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;check(vkCreateBuffer(device,&bi,nullptr,&stats),"stats buffer");
  VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,stats,&req);statsMemory=alloc(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);check(vkBindBufferMemory(device,stats,statsMemory,0),"bind stats");check(vkMapMemory(device,statsMemory,0,VK_WHOLE_SIZE,0,&mapped),"map stats");
  Evidence init{};init.minBits=0x7f800000;std::memcpy(mapped,&init,sizeof(init));VkMappedMemoryRange mr{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};mr.memory=statsMemory;mr.size=VK_WHOLE_SIZE;check(vkFlushMappedMemoryRanges(device,1,&mr),"flush stats");
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=sizeof(hostDepthSpirv);sm.pCode=hostDepthSpirv;check(vkCreateShaderModule(device,&sm,nullptr,&module),"shader");
  VkDescriptorSetLayoutBinding bindings[5]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{3,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sl.bindingCount=5;sl.pBindings=bindings;check(vkCreateDescriptorSetLayout(device,&sl,nullptr,&setLayout),"descriptor layout");
  VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Push)};VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&setLayout;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pr;check(vkCreatePipelineLayout(device,&pl,nullptr,&pipeLayout),"pipeline layout");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=module;cp.stage.pName="main";cp.layout=pipeLayout;check(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),"compute pipeline");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,3},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
  VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dp.maxSets=1;dp.poolSizeCount=3;dp.pPoolSizes=sizes;check(vkCreateDescriptorPool(device,&dp,nullptr,&descriptors),"descriptor pool");
  VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};da.descriptorPool=descriptors;da.descriptorSetCount=1;da.pSetLayouts=&setLayout;check(vkAllocateDescriptorSets(device,&da,&set),"descriptor set");
  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};pi.queueFamilyIndex=family;check(vkCreateCommandPool(device,&pi,nullptr,&pool),"command pool");
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;check(vkAllocateCommandBuffers(device,&ca,&cmd),"command buffer");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};check(vkCreateFence(device,&fi,nullptr,&fence),"fence");
  if(timestampBits&&timestampBits<=64&&timestampPeriod>0){
#define OPT(n) n=reinterpret_cast<PFN_##n>(gdpa(device,#n))
   OPT(vkCreateQueryPool);OPT(vkDestroyQueryPool);OPT(vkCmdResetQueryPool);OPT(vkCmdWriteTimestamp);OPT(vkGetQueryPoolResults);
#undef OPT
   if(vkCreateQueryPool&&vkDestroyQueryPool&&vkCmdResetQueryPool&&vkCmdWriteTimestamp&&vkGetQueryPoolResults){VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};qi.queryType=VK_QUERY_TYPE_TIMESTAMP;qi.queryCount=2;if(vkCreateQueryPool(device,&qi,nullptr,&timestamps)!=VK_SUCCESS)timestamps={};}
  }
  width=w;height=h;format=fmt;
 }
public:
 Probe()=default;Probe(const Probe&)=delete;
 ~Probe(){
  if(!device)return;
  drain();destroyRaster();if(timestamps)vkDestroyQueryPool(device,timestamps,nullptr);
  if(mapped)vkUnmapMemory(device,statsMemory);if(fence)vkDestroyFence(device,fence,nullptr);if(pool)vkDestroyCommandPool(device,pool,nullptr);
  if(descriptors)vkDestroyDescriptorPool(device,descriptors,nullptr);if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);if(pipeLayout)vkDestroyPipelineLayout(device,pipeLayout,nullptr);if(setLayout)vkDestroyDescriptorSetLayout(device,setLayout,nullptr);if(module)vkDestroyShaderModule(device,module,nullptr);
  if(sampler)vkDestroySampler(device,sampler,nullptr);if(stats)vkDestroyBuffer(device,stats,nullptr);if(statsMemory)vkFreeMemory(device,statsMemory,nullptr);
  drop(motion);drop(depth[0]);drop(depth[1]);drop(sourceCopy);
 }
 void drain() noexcept{if(pending){interop->LockSubmissionQueue();vkQueueWaitIdle(queue);interop->ReleaseSubmissionQueue();pending=false;}}
 void clockBegin(){if(timestamps){vkCmdResetQueryPool(cmd,timestamps,0,2);vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,timestamps,0);}}
 void clockEnd(){if(timestamps)vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,timestamps,1);}
 double clockMs(){if(!timestamps)return -1;uint64_t ticks[2]{};if(vkGetQueryPoolResults(device,timestamps,0,2,sizeof(ticks),ticks,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT)!=VK_SUCCESS)return -1;const uint64_t mask=timestampBits==64?~uint64_t(0):(uint64_t(1)<<timestampBits)-1;return double((ticks[1]-ticks[0])&mask)*timestampPeriod/1e6;}
 #include "live_raster.inc"
 bool compatible(uint32_t w,uint32_t h,VkFormat fmt)const noexcept{return !device||(w==width&&h==height&&fmt==format);}
 struct Result{Evidence evidence{};uint32_t width=0,height=0,format=0;bool history=false;double sourceMs=0,submitMs=0,restoreMs=0,copyWaitMs=0,computeWaitMs=0,copyGpuMs=-1,computeGpuMs=-1;};
 Result run(IDirect3DDevice9* d,IDirect3DSurface9* ds,uint32_t w,uint32_t h,Push push){
  Ref<ID3D9VkInteropTexture> tex;
  require(SUCCEEDED(ds->QueryInterface(__uuidof(ID3D9VkInteropTexture),reinterpret_cast<void**>(tex.put())))&&tex.p,"depth interop unavailable");
  VkImage src{};VkImageLayout original{};VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  require(SUCCEEDED(tex->GetVulkanImageInfo(&src,&original,&ci))&&src,"depth native image missing");
  require(w&&h&&w<=4096&&h<=4096&&ci.extent.width==w&&ci.extent.height==h&&ci.extent.depth==1&&ci.imageType==VK_IMAGE_TYPE_2D&&ci.samples==VK_SAMPLE_COUNT_1_BIT&&ci.mipLevels==1&&ci.arrayLayers==1&&(ci.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)&&original!=VK_IMAGE_LAYOUT_UNDEFINED,"depth extent/layout/usage unsupported");
  require(ci.format==VK_FORMAT_D24_UNORM_S8_UINT||ci.format==VK_FORMAT_D32_SFLOAT_S8_UINT||ci.format==VK_FORMAT_D32_SFLOAT,"depth format unsupported");
  if(!device)setup(d,ci.format,w,h);
  require(width==w&&height==h&&format==ci.format,"depth history extent/format changed");
  const bool compareOnly=push.flags[1]==1;
  lateSnapshot=false;
  require(!compareOnly||initialized,"late comparison without early depth");
  if(!initialized||compareOnly)push.flags[0]=0;
  if(initialized){check(vkResetCommandPool(device,pool,0),"reset command pool");check(vkResetFences(device,1,&fence),"reset fence");}
  Evidence init{};init.minBits=compareOnly?0:0x7f800000;std::memcpy(mapped,&init,sizeof(init));VkMappedMemoryRange resetStats{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};resetStats.memory=statsMemory;resetStats.size=VK_WHOLE_SIZE;check(vkFlushMappedMemoryRanges(device,1,&resetStats),"reset stats");
  VkDescriptorImageInfo ii[]={{sampler,sourceCopy.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{VK_NULL_HANDLE,depth[write].view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,motion.view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,depth[write^1u].view,VK_IMAGE_LAYOUT_GENERAL}};
  VkDescriptorBufferInfo db{stats,0,sizeof(Evidence)};VkWriteDescriptorSet writes[5]{};
  for(unsigned j=0;j<5;++j){auto& x=writes[j];x.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;x.dstSet=set;x.dstBinding=j;x.descriptorCount=1;x.descriptorType=j==0?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:j==3?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;if(j==3)x.pBufferInfo=&db;else x.pImageInfo=&ii[j==4?3:j];}
  vkUpdateDescriptorSets(device,5,writes,0,nullptr);
  VkImageAspectFlags aspects=VK_IMAGE_ASPECT_DEPTH_BIT;if(ci.format!=VK_FORMAT_D32_SFLOAT)aspects|=VK_IMAGE_ASPECT_STENCIL_BIT;
  VkImageSubresourceRange range{aspects,0,1,0,1};
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;check(vkBeginCommandBuffer(cmd,&begin),"begin copy");clockBegin();
  barrier(sourceCopy.image,aspects,initialized?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,initialized?(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT):VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,initialized?VK_ACCESS_SHADER_READ_BIT:0,VK_ACCESS_TRANSFER_WRITE_BIT);
  // DXVK transitions the actual source. The private copy has separate ownership.
  VkImageCopy copy{};copy.srcSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};copy.dstSubresource=copy.srcSubresource;copy.extent={w,h,1};
  vkCmdCopyImage(cmd,src,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,sourceCopy.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
  barrier(sourceCopy.image,aspects,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
  clockEnd();check(vkEndCommandBuffer(cmd),"end copy");
  struct Restore{Probe& p;ID3D9VkInteropTexture* tex;VkImageSubresourceRange range;VkImageLayout old;bool active=true;void apply()noexcept{if(!active)return;p.drain();p.interop->TransitionTextureLayout(tex,&range,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,old);p.interop->FlushRenderingCommands();active=false;}~Restore(){apply();}};
  const auto startSource=std::chrono::steady_clock::now();
  interop->TransitionTextureLayout(tex.p,&range,original,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  Restore restore{*this,tex.p,range,original};
  interop->FlushRenderingCommands();require(interop->WaitForResource(ds,0),"DXVK source wait");
  const auto startSubmit=std::chrono::steady_clock::now();
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();VkResult submitted=vkQueueSubmit(queue,1,&submit,fence);interop->ReleaseSubmissionQueue();check(submitted,"submit");pending=true;
  check(vkWaitForFences(device,1,&fence,VK_TRUE,5000000000ull),"GPU diagnostic fence");pending=false;
  const auto startRestore=std::chrono::steady_clock::now();const double copyGpu=clockMs();
  restore.apply();require(interop->WaitForResource(ds,0),"DXVK restore wait");
  const auto endRestore=std::chrono::steady_clock::now();
  // The engine-owned image is restored before private compute is recorded/submitted.
  // The private submission has no dependency on a live D3D surface.
  check(vkResetCommandPool(device,pool,0),"reset private pool");check(vkResetFences(device,1,&fence),"reset private fence");
  check(vkBeginCommandBuffer(cmd,&begin),"begin private compute");clockBegin();
  for(auto* i:{&depth[0],&depth[1],&motion})barrier(i->image,VK_IMAGE_ASPECT_COLOR_BIT,initialized?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,initialized?VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,initialized?(VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT):0,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
  bufferBarrier(VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_HOST_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
  vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeLayout,0,1,&set,0,nullptr);vkCmdPushConstants(cmd,pipeLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(push),&push);vkCmdDispatch(cmd,(w+7)/8,(h+7)/8,1);
  bufferBarrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT);clockEnd();check(vkEndCommandBuffer(cmd),"end private compute");
  const auto startCompute=std::chrono::steady_clock::now();
  interop->LockSubmissionQueue();submitted=vkQueueSubmit(queue,1,&submit,fence);interop->ReleaseSubmissionQueue();check(submitted,"submit private compute");pending=true;
  check(vkWaitForFences(device,1,&fence,VK_TRUE,5000000000ull),"private diagnostic fence");pending=false;
  const auto endCompute=std::chrono::steady_clock::now();const double computeGpu=clockMs();
  VkMappedMemoryRange mr{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};mr.memory=statsMemory;mr.size=VK_WHOLE_SIZE;check(vkInvalidateMappedMemoryRanges(device,1,&mr),"invalidate stats");
  Result out{};std::memcpy(&out.evidence,mapped,sizeof(Evidence));out.width=w;out.height=h;out.format=uint32_t(ci.format);out.history=push.flags[0]!=0;out.sourceMs=std::chrono::duration<double,std::milli>(startSubmit-startSource).count();out.copyWaitMs=std::chrono::duration<double,std::milli>(startRestore-startSubmit).count();out.computeWaitMs=std::chrono::duration<double,std::milli>(endCompute-startCompute).count();out.submitMs=out.copyWaitMs+out.computeWaitMs;out.copyGpuMs=copyGpu;out.computeGpuMs=computeGpu;out.restoreMs=std::chrono::duration<double,std::milli>(endRestore-startRestore).count();initialized=true;lateSnapshot=compareOnly;if(!compareOnly)write^=1u;return out;
 }
};
}
