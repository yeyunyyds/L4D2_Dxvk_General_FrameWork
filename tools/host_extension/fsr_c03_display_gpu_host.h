// SPDX-License-Identifier: MIT
#pragma once
// Windows x64 Host adapter. A pair of source-owned D3D9 StretchRect
// snapshots is *first* duplicated into separately fenced private native
// VkImages by Snapshot::beginColorPairAsync. Only then submit the GPU
// signed residual shader; the original Host must retain the Snapshot
// and both D3D9 color leases until the independent compute fence retires.
#include "fsr_c03_display_gpu.h"
#include "fsr_c03_prehud_color.h"
#include "fsr_gpu_snapshot.h"
#include "fsr_f7_stream_converter_host.h"
// Existing Host builds need no C03 SPIR-V or changed build inputs.
#if defined(LDGF_HOST_C03_DISPLAY_GPU)
#include "host_c03_display_spirv.h"
#endif
#include <windows.h>
namespace ldgf_c03_display_host {
using Source=ldgf_c03_display_gpu::Source;
using Output=ldgf_c03_display_gpu::Output;
using Capture=ldgf_c03_prehud::Capture;
using Receipt=ldgf_c03_prehud::Receipt;
using Native=ldgf_f7_stream_host::Live;
inline Source source(const Receipt& receipt,
 const ldgf_fsr_snapshot::Snapshot::ColorPairResources& pixels)noexcept{
 Source s{};
 if(!pixels.fullyFenced||!pixels.device||!pixels.queue||
    !pixels.preAlpha||!pixels.finalDisplay||
    receipt.width!=pixels.width||receipt.height!=pixels.height||
    !receipt.d3d9CopyIssued||!receipt.finalDisplayColorCopied||
    !receipt.originalPresentSucceeded||!receipt.gpuCopiesComplete||
    !receipt.stageUid||
    !(receipt.stageUid<receipt.candidateUid&&
      receipt.candidateUid<receipt.beforePresentUid&&
      receipt.beforePresentUid==receipt.presentUid))
  return s;
 s.device=pixels.device;s.physical=pixels.physical;s.queue=pixels.queue;
 s.family=pixels.family;s.width=pixels.width;s.height=pixels.height;
 s.before=pixels.preAlpha;s.final=pixels.finalDisplay;
 s.beforeLayout=pixels.preLayout;s.finalLayout=pixels.finalLayout;
 s.format=pixels.format;s.generation=receipt.generation;
 s.epoch=receipt.epoch;s.serial=receipt.serial;
 s.stageUid=receipt.stageUid;s.alphaUid=receipt.candidateUid;
 s.presentUid=receipt.presentUid;
 s.originalPresentSucceeded=true;
 s.bothCopiesFenced=true;s.privateOwnersHeld=true;
 return s;
}
inline bool init(ldgf_c03_display_gpu::Converter& converter,
                 const Native& live,const Source& s)noexcept{
#if !defined(LDGF_HOST_C03_DISPLAY_GPU)
 (void)converter;(void)live;(void)s;
 return false; // No native shader compiled in ordinary Host.
#else
 if(converter.initialized())return converter.same(s);
 if(!live.dxvk.p||!live.instance||live.physical!=s.physical||
    live.device!=s.device||live.queue!=s.queue||live.family!=s.family||
    !s.valid())return false;
 try{
  HMODULE loader=GetModuleHandleW(L"vulkan-1.dll");
  if(!loader)return false;
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
    GetProcAddress(loader,"vkGetInstanceProcAddr"));
  if(!gipa)return false;
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
    gipa(live.instance,"vkGetDeviceProcAddr"));
  const auto getMemory=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
    gipa(live.instance,"vkGetPhysicalDeviceMemoryProperties"));
  const auto getFormat=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
    gipa(live.instance,"vkGetPhysicalDeviceFormatProperties"));
  if(!gdpa||!getMemory||!getFormat)return false;
  // R8 mask is optionally storage-image supported. Refuse the
  // extension rather than silently changing output ABI on this GPU.
  for(VkFormat fmt:{VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8_UNORM}){
   VkFormatProperties props{};
   getFormat(live.physical,fmt,&props);
   if(!(props.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT))
     return false;
  }
  VkPhysicalDeviceMemoryProperties memory{};
  getMemory(live.physical,&memory);
  converter.init(s,ldgf_c03_display_gpu::Ops::load(live.device,gdpa),
       memory,hostC03DisplaySpirv,
       sizeof(hostC03DisplaySpirv)/sizeof(std::uint32_t));
  return true;
 }catch(...){return false;}
#endif
}
inline ldgf_c03_display_gpu::Result submit(
 ldgf_c03_display_gpu::Converter& converter,
 IDirect3DDevice9* device,const Source& s,
 std::uint32_t& outputSlot)noexcept{
 outputSlot=UINT32_MAX;
 Native live=ldgf_f7_stream_host::native(device);
 if(!init(converter,live,s))
  return ldgf_c03_display_gpu::Result::Invalid;
 return converter.submit(s,2.f/255.f,
   &ldgf_f7_stream_host::queueLock,
   &ldgf_f7_stream_host::queueUnlock,
   live.dxvk.p,outputSlot);
}
} // namespace ldgf_c03_display_host
