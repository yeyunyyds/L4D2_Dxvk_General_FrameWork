// SPDX-License-Identifier: MIT
#pragma once
// One-shot *offline* real FidelityFX SDK GPU recording/submission pilot.
// No game swapchain Present, HUD injection, UI mask, or visual truth claim.
// Input: two private, source-detached F7 RGBA8/R32F/RG32F GPU image owners.
// Output: private SDK-owned VkImage, never shared with the game's swapchain.
#include "fsr_gpu_convert.h"
#include "fsr_quality_stats.h"
#include "fsr_private_output_compose.h"
#include "../fsr_backend_api.h"
#include "../ldgf_fsr_scene_api.h"
#include "../../integration/ldb/fsr_camera.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <stdexcept>
#include <string>
#include <chrono>

namespace ldgf_f7_sdk {
using Outputs=ldgf_fsr_convert::Converter::PrivateOutputs;
struct Receipt {
 uint32_t dispatched=0,fenced=0;
 VkImage privateOutput{};
 bool contextCreated=false,hadOutput=false;
 uint32_t samplePixels=0,sampleBytes=0,sampleNonblack=0,sampleAlpha=0;
 uint32_t sampleDistinctTiles=0;
 uint64_t sampleHash=0;
 bool sampleSubmitted=false,sampleFenced=false,sampleReadback=false;
 ldgf_fsr_quality::Stats compared{};
 uint32_t composedSamplePixels=0,composedAlphaOpaque=0,
          composedRgbMatches=0;
 uint64_t composedHash=14695981039346656037ull;
 bool fullResPrivateCompositor=false;
 uint32_t sdkFrame2WallUs=0,sdkFrame3WallUs=0,sampleWallUs=0,contextWallUs=0;
};
struct DeviceAudit {
 const char* stage="not-started";
 int createStatus=-9999;
 char createMessage[512]{};
 char gpuName[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE]{};
 uint32_t apiVersion=0,vendor=0,deviceId=0,driverVersion=0;
 uint32_t memoryHeaps=0,memoryTypes=0,shaderInt64=0,shaderInt16=0;
 uint32_t storageFormatMask=0,cameraCompatibleMask=0;
 float cameraNear[2]{},cameraFar[2]{},cameraFov[2]{};
};
class Probe {
 ldgf_depth::Ref<ID3D9VkInteropDevice> interop;
 VkDevice device{};VkPhysicalDevice physical{};VkQueue queue{};
 VkInstance nativeInstance{};
 ldgf_fsr_private_compose::Candidate* composed=nullptr;
 uint32_t family=0;
 HMODULE dll{};
 const LdbFsrApi* legacy{};
 const ldgf_fsr_scene::Api* scene{};
 void* backend{};
 VkCommandPool pool{};
 VkCommandBuffer cmd{};
 VkFence fence{};
 VkBuffer sampleBuffer{};VkDeviceMemory sampleMemory{};
 uint32_t auditWidth=0,auditHeight=0;
 bool pending=false;
 DeviceAudit audit_{};
#define F7SDK_FN(name) PFN_##name name=nullptr
 F7SDK_FN(vkCreateCommandPool);F7SDK_FN(vkDestroyCommandPool);
 F7SDK_FN(vkAllocateCommandBuffers);F7SDK_FN(vkResetCommandPool);
 F7SDK_FN(vkBeginCommandBuffer);F7SDK_FN(vkEndCommandBuffer);
 F7SDK_FN(vkCreateFence);F7SDK_FN(vkDestroyFence);
 F7SDK_FN(vkResetFences);F7SDK_FN(vkWaitForFences);
 F7SDK_FN(vkGetFenceStatus);F7SDK_FN(vkQueueSubmit);
 F7SDK_FN(vkCreateBuffer);F7SDK_FN(vkDestroyBuffer);
 F7SDK_FN(vkGetBufferMemoryRequirements);F7SDK_FN(vkAllocateMemory);
 F7SDK_FN(vkFreeMemory);F7SDK_FN(vkBindBufferMemory);
 F7SDK_FN(vkMapMemory);F7SDK_FN(vkUnmapMemory);
 F7SDK_FN(vkCmdPipelineBarrier);F7SDK_FN(vkCmdCopyImageToBuffer);
#undef F7SDK_FN
 static bool eligible(const Outputs& x) noexcept {
  return x.device&&x.queue&&x.width>=64&&x.height>=64&&
   x.fenceComplete&&x.historyUsed&&x.sceneColorsConverted&&
   x.currentColor&&x.currentDepth&&x.motion&&
   x.sceneColorFormat==VK_FORMAT_R8G8B8A8_UNORM&&
   x.sceneColorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
   x.convertedDepthLayout==VK_IMAGE_LAYOUT_GENERAL&&
   x.motionLayout==VK_IMAGE_LAYOUT_GENERAL&&
   x.currentColor!=x.currentDepth&&x.currentColor!=x.motion&&
   x.currentDepth!=x.motion;
 }
 void start(IDirect3DDevice9* d,HMODULE hostModule,
            const Outputs& a,const Outputs& b) {
  audit_.stage="verify-private-inputs";
  auditWidth=a.width;auditHeight=a.height;
  ldgf_depth::require(d&&hostModule&&eligible(a)&&eligible(b)&&
   a.device==b.device&&a.queue==b.queue&&
   a.width==b.width&&a.height==b.height&&
   a.currentDepth!=b.currentDepth&&a.motion!=b.motion&&
   a.currentColor!=b.currentColor,
   "F7 SDK trial missing two valid native private GPU frames");
  ldgf_depth::require(SUCCEEDED(d->QueryInterface(
   __uuidof(ID3D9VkInteropDevice),reinterpret_cast<void**>(interop.put())))
   &&interop.p,"F7 SDK DXVK interop missing");
  audit_.stage="dxvk-interop-handles";
  VkInstance instance{};
  interop->GetVulkanHandles(&instance,&physical,&device);
  nativeInstance=instance;
  interop->GetSubmissionQueue(&queue,nullptr,&family);
  ldgf_depth::require(instance&&physical&&device==a.device&&queue==a.queue,
                      "F7 SDK Vulkan device/queue mismatch");
  // Diagnostic preflight only. Do not infer SDK compatibility from one
  // feature flag or convert these facts into forged source admission.
  // Collect them BEFORE context creation, so even an SDK exception leaves
  // useful hardware evidence in the single-run Host log.
  audit_.stage="physical-device-audit";
  auto vulkan=GetModuleHandleW(L"vulkan-1.dll");
  if(vulkan){
   const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
    GetProcAddress(vulkan,"vkGetInstanceProcAddr"));
   if(gipa){
    const auto props=reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
      gipa(instance,"vkGetPhysicalDeviceProperties"));
    const auto features=reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(
      gipa(instance,"vkGetPhysicalDeviceFeatures"));
    const auto memory=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
      gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
    const auto formats=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
      gipa(instance,"vkGetPhysicalDeviceFormatProperties"));
    if(props){
     VkPhysicalDeviceProperties p{};props(physical,&p);
     audit_.apiVersion=p.apiVersion;audit_.vendor=p.vendorID;
     audit_.deviceId=p.deviceID;audit_.driverVersion=p.driverVersion;
     std::snprintf(audit_.gpuName,sizeof(audit_.gpuName),"%s",p.deviceName);
    }
    if(features){
     VkPhysicalDeviceFeatures f{};features(physical,&f);
     audit_.shaderInt16=f.shaderInt16;
     audit_.shaderInt64=f.shaderInt64;
    }
    if(memory){
     VkPhysicalDeviceMemoryProperties m{};memory(physical,&m);
     audit_.memoryHeaps=m.memoryHeapCount;
     audit_.memoryTypes=m.memoryTypeCount;
    }
    if(formats){
     constexpr VkFormat types[]{
       VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R32_SFLOAT,
       VK_FORMAT_R32G32_SFLOAT,VK_FORMAT_R16G16_SFLOAT,
       VK_FORMAT_R16G16_SINT,VK_FORMAT_R32_UINT};
     for(unsigned i=0;i<6;++i){
      VkFormatProperties p{};formats(physical,types[i],&p);
      if((p.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)!=0)
       audit_.storageFormatMask|=1u<<i;
     }
    }
   }
  }
  audit_.stage="camera-projection-preflight";
  const Outputs candidate[2]{a,b};
  for(unsigned i=0;i<2u;++i){
   ldb_fsr::Camera computed{};
   if(ldb_fsr::cameraFromViewProjection(
     candidate[i].sceneViewProjection,0.0254f,computed)){
    audit_.cameraCompatibleMask|=1u<<i;
    audit_.cameraNear[i]=computed.nearPlane;
    audit_.cameraFar[i]=computed.farPlane;
    audit_.cameraFov[i]=computed.verticalFov;
   }
  }
  audit_.stage="dll-path";
  wchar_t path[32768]{};
  const DWORD n=GetModuleFileNameW(hostModule,path,32768);
  ldgf_depth::require(n&&n<32768,"F7 SDK Host module path missing");
  wchar_t* slash=wcsrchr(path,L'\\');
  ldgf_depth::require(slash!=nullptr,"F7 SDK Host directory unavailable");
  ldgf_depth::require(wcscpy_s(slash+1,32768-static_cast<size_t>(
   slash+1-path),L"LDGFFsrTrial64.dll")==0,
   "F7 SDK DLL name too long");
  audit_.stage="dll-load";
  dll=LoadLibraryExW(path,nullptr,
                     LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|
                     LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  ldgf_depth::require(dll!=nullptr,"F7 SDK trial DLL load failed");
  audit_.stage="resolve-exports";
  auto getLegacy=reinterpret_cast<LdbFsrGetApi>(
   GetProcAddress(dll,"LdbFsrGetInterface"));
  auto getScene=reinterpret_cast<ldgf_fsr_scene::GetApi>(
   GetProcAddress(dll,"LdgfFsrGetSceneInterface"));
  ldgf_depth::require(getLegacy&&getScene,"F7 SDK private scene ABI missing");
  legacy=getLegacy(LDB_FSR_API_VERSION);
  scene=getScene(ldgf_fsr_scene::Version);
  ldgf_depth::require(legacy&&legacy->size==sizeof(LdbFsrApi)&&
   legacy->version==LDB_FSR_API_VERSION&&legacy->create&&legacy->destroy&&
   scene&&scene->size==sizeof(ldgf_fsr_scene::Api)&&
   scene->version==ldgf_fsr_scene::Version&&scene->dispatch&&
   scene->outputImage,"F7 SDK private scene ABI mismatch");
  char error[512]{};
  audit_.stage="official-sdk-context-create";
  // The previous require(create(...)==0, error[0]?error:...) read error[0]
  // as an UNSEQUENCED function argument. MSVC can evaluate the message
  // before create() fills it, losing the precise SDK error every time.
  const int status=legacy->create(device,physical,a.width,a.height,
                                   &backend,error,sizeof(error));
  audit_.createStatus=status;
  std::snprintf(audit_.createMessage,sizeof(audit_.createMessage),
                "%s",error[0]?error:"no detailed SDK error returned");
  if(status!=0||!backend){
   std::string reason="F7 official SDK context create status="+
                       std::to_string(status)+" detail="+audit_.createMessage+
                       (backend?" partial_context=1":" partial_context=0");
   throw std::runtime_error(reason);
  }
  audit_.stage="sdk-context-created";
  // Use the same physical Vulkan loader already queried in the audit.

  ldgf_depth::require(vulkan!=nullptr,"F7 SDK Vulkan loader missing");
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
   GetProcAddress(vulkan,"vkGetInstanceProcAddr"));
  ldgf_depth::require(gipa!=nullptr,"F7 SDK Vulkan instance dispatch missing");
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
   gipa(instance,"vkGetDeviceProcAddr"));
  ldgf_depth::require(gdpa!=nullptr,"F7 SDK Vulkan device dispatch missing");
#define F7SDK_LOAD(name) name=reinterpret_cast<PFN_##name>(gdpa(device,#name));ldgf_depth::require(name!=nullptr,"F7 SDK missing "#name)
  F7SDK_LOAD(vkCreateCommandPool);F7SDK_LOAD(vkDestroyCommandPool);
  F7SDK_LOAD(vkAllocateCommandBuffers);F7SDK_LOAD(vkResetCommandPool);
  F7SDK_LOAD(vkBeginCommandBuffer);F7SDK_LOAD(vkEndCommandBuffer);
  F7SDK_LOAD(vkCreateFence);F7SDK_LOAD(vkDestroyFence);
  F7SDK_LOAD(vkResetFences);F7SDK_LOAD(vkWaitForFences);
  F7SDK_LOAD(vkGetFenceStatus);F7SDK_LOAD(vkQueueSubmit);
  F7SDK_LOAD(vkCreateBuffer);F7SDK_LOAD(vkDestroyBuffer);
  F7SDK_LOAD(vkGetBufferMemoryRequirements);F7SDK_LOAD(vkAllocateMemory);
  F7SDK_LOAD(vkFreeMemory);F7SDK_LOAD(vkBindBufferMemory);
  F7SDK_LOAD(vkMapMemory);F7SDK_LOAD(vkUnmapMemory);
  F7SDK_LOAD(vkCmdPipelineBarrier);F7SDK_LOAD(vkCmdCopyImageToBuffer);
#undef F7SDK_LOAD
  audit_.stage="create-native-command-owner";
  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  poolInfo.queueFamilyIndex=family;
  ldgf_depth::check(vkCreateCommandPool(device,&poolInfo,nullptr,&pool),
                    "F7 SDK create command pool");
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount=1;
  ldgf_depth::check(vkAllocateCommandBuffers(device,&ai,&cmd),
                    "F7 SDK command buffer");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  ldgf_depth::check(vkCreateFence(device,&fi,nullptr,&fence),
                    "F7 SDK create fence");
  // Four matching 25 x 8x8 RGBA8 samples: generated, sources 2/3
  // and full-resolution privately normalized output.
  // Three matching 25 x 8x8 RGBA8 samples: generated and both scene
  // source colors. No full-frame CPU export or game Present access.
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=4u*ldgf_f7_pixels::Bytes;
  bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  ldgf_depth::check(vkCreateBuffer(device,&bi,nullptr,&sampleBuffer),
                    "F7 SDK output staging buffer");
  VkMemoryRequirements req{};
  vkGetBufferMemoryRequirements(device,sampleBuffer,&req);
  const auto memoryQuery=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
   gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
  ldgf_depth::require(memoryQuery!=nullptr,
                      "F7 SDK output memory query missing");
  VkPhysicalDeviceMemoryProperties props{};memoryQuery(physical,&props);
  uint32_t index=props.memoryTypeCount;
  for(uint32_t i=0;i<props.memoryTypeCount;++i){
   const auto flags=props.memoryTypes[i].propertyFlags;
   if((req.memoryTypeBits&(1u<<i))&&
      (flags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|
              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
             (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|
              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){
    index=i;break;
   }
  }
  ldgf_depth::require(index<props.memoryTypeCount,
                      "F7 SDK output coherent staging unsupported");
  VkMemoryAllocateInfo sampleAlloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  sampleAlloc.allocationSize=req.size;sampleAlloc.memoryTypeIndex=index;
  ldgf_depth::check(vkAllocateMemory(device,&sampleAlloc,nullptr,&sampleMemory),
                    "F7 SDK output sample memory");
  ldgf_depth::check(vkBindBufferMemory(device,sampleBuffer,sampleMemory,0),
                    "F7 SDK output sample memory binding");
  audit_.stage="ready-for-dispatch";
 }
 void one(const Outputs& x,uint64_t serial,Receipt& result) {
  ldgf_depth::check(vkResetCommandPool(device,pool,0),
                    "F7 SDK reset command pool");
  VkCommandBufferBeginInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  ci.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&ci),"F7 SDK begin recording");
  ldgf_fsr_scene::Frame f{};
  f.width=x.width;f.height=x.height;f.frame=serial;
  f.flags=ldgf_fsr_scene::Required;
  f.color=x.currentColor;f.depth=x.currentDepth;f.motion=x.motion;
  std::memcpy(f.viewProjection,x.sceneViewProjection.data(),
              sizeof(f.viewProjection));
  // A diagnostic fixed interval, not authenticated game frame timing.
  f.frameTimeMs=16.6667f;
  char error[512]{};
  const int outcome=scene->dispatch(backend,cmd,&f,error,sizeof(error));
  if(outcome<=0) {
   const std::string reason=error[0]?error:
    "F7 SDK private scene record refused without detailed error";
   throw std::runtime_error(reason);
  }
  ldgf_depth::check(vkEndCommandBuffer(cmd),"F7 SDK end recording");
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true; // Unknown submit outcome is quarantined.
  const VkResult status=vkQueueSubmit(queue,1,&submit,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(status,"F7 SDK queue submission failed");
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,500000000ull),
                    "F7 SDK queue submission fence timeout");
  pending=false;
  ++result.dispatched;++result.fenced;
  result.privateOutput=scene->outputImage(backend);
  ldgf_depth::require(result.privateOutput!=VK_NULL_HANDLE,
                      "F7 SDK private output resource missing");
  result.hadOutput=true;
  ldgf_depth::check(vkResetFences(device,1,&fence),
                    "F7 SDK reset submission fence");
 }

 // Observe the private official SDK output AFTER two dispatched frames.
 // Runs on a distinct queue submit/fence, never game Present or its image.
 // Only sparse fixed tiles are copied; sampled content is NOT full-image
 // semantic certification, native tone mapping or successful presentation.
 void sampleOutput(Receipt& r,const Outputs& previous,const Outputs& current){
  const VkImage output=scene&&backend?
    scene->outputImage(backend):VK_NULL_HANDLE;
  ldgf_depth::require(output&&sampleBuffer&&sampleMemory&&
   r.dispatched==2u&&r.fenced==2u&&r.privateOutput==output&&
   previous.currentColor&&current.currentColor&&
   previous.currentColor!=current.currentColor&&
   previous.device==device&&current.device==device,
   "F7 SDK output sampler requires fenced private SDK image");
  ldgf_depth::require(!composed,
                      "F7 private compositor must be single-shot");
  composed=new ldgf_fsr_private_compose::Candidate;
  composed->init(nativeInstance,physical,device,output,
                 auditWidth,auditHeight);
  ldgf_depth::check(vkResetCommandPool(device,pool,0),
                    "F7 SDK output sampler reset pool");
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&begin),
                    "F7 SDK output sampler begin");
  VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  bar.image=output;
  bar.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
  bar.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  bar.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
  bar.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&bar);
  VkBufferImageCopy regions[ldgf_f7_pixels::Tiles]{};
  for(uint32_t t=0;t<ldgf_f7_pixels::Tiles;++t){
   auto& x=regions[t];
   x.bufferOffset=VkDeviceSize(t)*ldgf_f7_pixels::PixelsPerTile*4u;
   x.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   x.imageOffset={
    int32_t(ldgf_f7_pixels::offset(auditWidth,t%ldgf_f7_pixels::Grid)),
    int32_t(ldgf_f7_pixels::offset(auditHeight,t/ldgf_f7_pixels::Grid)),0};
   x.imageExtent={ldgf_f7_pixels::Tile,ldgf_f7_pixels::Tile,1};
  }
  vkCmdCopyImageToBuffer(cmd,output,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         sampleBuffer,ldgf_f7_pixels::Tiles,regions);
  bar.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  bar.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  bar.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  bar.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&bar);
  // Compare with the two actual source frames passed to the FFX SDK.
  VkImageMemoryBarrier sources[2]{};
  const VkImage sourceImages[2]{previous.currentColor,current.currentColor};
  for(unsigned i=0;i<2;++i){
   auto& b=sources[i];b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.image=sourceImages[i];
   b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,2,sources);
  for(uint32_t owner=0;owner<2u;++owner){
   VkBufferImageCopy patches[ldgf_f7_pixels::Tiles]{};
   for(uint32_t t=0;t<ldgf_f7_pixels::Tiles;++t){
    patches[t]=regions[t];
    patches[t].bufferOffset+=VkDeviceSize(owner+1u)*ldgf_f7_pixels::Bytes;
   }
   vkCmdCopyImageToBuffer(cmd,sourceImages[owner],
    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,sampleBuffer,
    ldgf_f7_pixels::Tiles,patches);
  }
  for(auto& b:sources){
   b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  }
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,2,sources);
  // Full-frame RGBA output with alpha normalized to opaque, still
  // PRIVATE. Read the same 25 pixels after the compute shader writes.
  composed->recordAndCopy(cmd,sampleBuffer,3u*ldgf_f7_pixels::Bytes);
  ldgf_depth::check(vkEndCommandBuffer(cmd),
                    "F7 SDK output sampler command end");
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
  interop->LockSubmissionQueue();
  pending=true; // Never free a possibly in-flight Vulkan owner.
  const VkResult status=vkQueueSubmit(queue,1,&submit,fence);
  interop->ReleaseSubmissionQueue();
  ldgf_depth::check(status,"F7 SDK output sampler queue submit");
  r.sampleSubmitted=true;
  ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,500000000ull),
                    "F7 SDK output sampler fence");
  pending=false;r.sampleFenced=true;
  void* raw=nullptr;
  ldgf_depth::check(vkMapMemory(device,sampleMemory,0,
                    4u*ldgf_f7_pixels::Bytes,0,&raw),
                    "F7 SDK output sample map");
  ldgf_depth::require(raw!=nullptr,
                      "F7 SDK output sample map returned null");
  const auto* pixels=static_cast<const uint8_t*>(raw);
  r.sampleBytes=ldgf_f7_pixels::Bytes;
  r.samplePixels=ldgf_f7_pixels::Samples;
  uint64_t hash=14695981039346656037ull;
  uint64_t firstTileHash=0;
  for(uint32_t t=0;t<ldgf_f7_pixels::Tiles;++t){
   uint64_t tileHash=14695981039346656037ull;
   for(uint32_t i=0;i<ldgf_f7_pixels::PixelsPerTile;++i){
    const uint32_t n=(t*ldgf_f7_pixels::PixelsPerTile+i)*4u;
    if(pixels[n]||pixels[n+1u]||pixels[n+2u])++r.sampleNonblack;
    if(pixels[n+3u])++r.sampleAlpha;
    for(uint32_t c=0;c<4;++c){
     hash^=pixels[n+c];hash*=1099511628211ull;
     tileHash^=pixels[n+c];tileHash*=1099511628211ull;
    }
   }
   if(t==0)firstTileHash=tileHash;
   else if(tileHash!=firstTileHash)++r.sampleDistinctTiles;
  }
  r.sampleHash=hash;r.sampleReadback=true;
  r.compared=ldgf_fsr_quality::analyze(pixels,
   pixels+ldgf_f7_pixels::Bytes,
   pixels+2u*ldgf_f7_pixels::Bytes,ldgf_f7_pixels::Bytes);
  const auto* opaque=pixels+3u*ldgf_f7_pixels::Bytes;
  for(uint32_t i=0;i<ldgf_f7_pixels::Samples;++i){
   const uint32_t off=i*4u;
   if(opaque[off]==pixels[off]&&
      opaque[off+1]==pixels[off+1]&&
      opaque[off+2]==pixels[off+2])++r.composedRgbMatches;
   if(opaque[off+3]==255u)++r.composedAlphaOpaque;
   for(unsigned c=0;c<4;++c){
    r.composedHash^=opaque[off+c];
    r.composedHash*=1099511628211ull;
   }
  }
  r.composedSamplePixels=ldgf_f7_pixels::Samples;
  r.fullResPrivateCompositor=(composed->image()!=VK_NULL_HANDLE);
  vkUnmapMemory(device,sampleMemory);
  ldgf_depth::check(vkResetFences(device,1,&fence),
                    "F7 SDK output sampler reset fence");
 }
public:
 Probe()=default;
 Probe(const Probe&)=delete;
 Probe& operator=(const Probe&)=delete;
 ~Probe(){
  if(pending)return; // Quarantine owner & dependent DLL on uncertain GPU work.
  delete composed;composed=nullptr; // GPU child before SDK image owner
  if(fence&&vkDestroyFence)vkDestroyFence(device,fence,nullptr);
  if(sampleBuffer&&vkDestroyBuffer)
   vkDestroyBuffer(device,sampleBuffer,nullptr);
  if(sampleMemory&&vkFreeMemory)
   vkFreeMemory(device,sampleMemory,nullptr);
  if(pool&&vkDestroyCommandPool)vkDestroyCommandPool(device,pool,nullptr);
  if(backend&&legacy&&legacy->destroy)legacy->destroy(backend);
  if(dll)FreeLibrary(dll);
 }
 const DeviceAudit& audit() const noexcept{return audit_;}
 void logAudit(FILE* out,uint32_t hostDevice,uint32_t generation,
               uint32_t presentUid) const noexcept {
  if(!out)return;
  std::fprintf(out,
   "LDGF_F7_SDK_CREATE_AUDIT schema=1 device=%u generation=%u present_uid=%u stage=%s create_status=%d vulkan_api=%u.%u.%u vendor=%08x gpu_device=%08x driver_version=%u memory_heaps=%u memory_types=%u shader_int16=%u shader_int64=%u storage_formats_mask=%02x camera_compatible_mask=%02x camera0_near=%.5g camera0_far=%.5g camera0_fov=%.5g camera1_near=%.5g camera1_far=%.5g camera1_fov=%.5g gpu_name=[%s] create_detail=[%s] generated_present=0\n",
   hostDevice,generation,presentUid,audit_.stage,audit_.createStatus,
   VK_VERSION_MAJOR(audit_.apiVersion),VK_VERSION_MINOR(audit_.apiVersion),
   VK_VERSION_PATCH(audit_.apiVersion),audit_.vendor,audit_.deviceId,
   audit_.driverVersion,audit_.memoryHeaps,audit_.memoryTypes,
   audit_.shaderInt16,audit_.shaderInt64,audit_.storageFormatMask,
   audit_.cameraCompatibleMask,
   double(audit_.cameraNear[0]),double(audit_.cameraFar[0]),double(audit_.cameraFov[0]),
   double(audit_.cameraNear[1]),double(audit_.cameraFar[1]),double(audit_.cameraFov[1]),
   audit_.gpuName[0]?audit_.gpuName:"unknown",audit_.createMessage);
 }
 bool gpuPending() const noexcept{return pending;}
 bool pollRetiredFence() noexcept {
  if(!pending)return true;
  if(!device||!vkGetFenceStatus||!fence||
     vkGetFenceStatus(device,fence)!=VK_SUCCESS)return false;
  pending=false;return true;
 }
 Receipt run(IDirect3DDevice9* d,HMODULE hostModule,
             const Outputs& a,const Outputs& b) {
  ldgf_depth::require(!device,"F7 SDK pilot is single-shot");
  Receipt r{};
  start(d,hostModule,a,b);
  r.contextCreated=true;
  using Clock=std::chrono::steady_clock;
  const auto before2=Clock::now();
  one(a,2,r);
  const auto before3=Clock::now();
  one(b,3,r);
  const auto beforeSample=Clock::now();
  sampleOutput(r,a,b); // Third fence, plus two source color images.
  const auto finished=Clock::now();
  const auto usec=[](Clock::time_point x,Clock::time_point y){
   return static_cast<uint32_t>(std::chrono::duration_cast<
    std::chrono::microseconds>(y-x).count());
  };
  r.sdkFrame2WallUs=usec(before2,before3);
  r.sdkFrame3WallUs=usec(before3,beforeSample);
  r.sampleWallUs=usec(beforeSample,finished);
  r.contextWallUs=usec(before2,finished);
  return r;
 }
};
} // namespace ldgf_f7_sdk
