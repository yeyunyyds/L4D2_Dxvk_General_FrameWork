// SPDX-License-Identifier: MIT
#pragma once
// Research-only F7 shadow/pre-HUD junction. The third image is an
// ORIGINAL PRE-HUD COLOR candidate and is never passed off as FSR3
// generated scene content. Missing occlusion/query/feedback proofs force
// replayProven=0 in the actual native Vulkan compute push constants.
#include "fsr_c03_shadow_join_contract.h"
#include "fsr_c03_blackwhite_gpu.h"
#include "fsr_c03_host_shadow_draw.h"
#include "fsr_c03_prehud_color.h"
#include "fsr_gpu_snapshot.h"
#include "fsr_f7_stream_converter_host.h"
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
#if __has_include("host_c33_replay_spirv.h")
#include "host_c33_replay_spirv.h"
#define LDGF_C33_FOUR_INPUTS 1
#else
#include "host_c03_blackwhite_spirv.h"
#endif
#endif
#include <cstdint>
#include <type_traits>
#include <windows.h>
namespace ldgf_c03_shadow_alpha_host {
using B=ldgf_c03_blackwhite_gpu::Source;
using Shadow=ldgf_c03_host_shadow::Receipt;
using Scene=ldgf_c03_prehud::Receipt;
using Native=ldgf_f7_stream_host::Live;
using Images=ldgf_fsr_snapshot::Snapshot::ColorPairResources;
template<class T>inline std::uint64_t token(T h)noexcept{
 if constexpr(std::is_pointer_v<T>)
  return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(h));
 else return static_cast<std::uint64_t>(h);
}
inline ldgf_c03_shadow_join::Frame frame(const Shadow& x)noexcept{
 return {x.generation,x.epoch,x.width,x.height,x.format,
         x.stageUid,x.candidateUid,x.presentUid,x.serial,
         x.originalPresentSucceeded,x.d3d9ShadowDrawsActuallyIssued};
}
inline ldgf_c03_shadow_join::Frame frame(const Scene& x)noexcept{
 return {x.generation,x.epoch,x.width,x.height,x.format,
         x.stageUid,x.candidateUid,x.presentUid,x.serial,
         x.originalPresentSucceeded,
         x.d3d9CopyIssued&&x.finalDisplayColorCopied&&
         x.gpuCopiesComplete};
}
inline ldgf_c03_shadow_join::Native native(const Images& x)noexcept{
 return {token(x.device),token(x.physical),token(x.queue),
         x.family,x.width,x.height,std::uint32_t(x.format),
         token(x.preAlpha),token(x.finalDisplay),
         x.fullyFenced,x.fullyFenced};
}
inline B source(const Shadow& shadow,const Scene& scene,
                const Images& blackWhite,
                const Images& originalColors)noexcept{
 B out{};
 if(ldgf_c03_shadow_join::assess(
       frame(shadow),frame(scene),native(blackWhite),
       native(originalColors))!=
       ldgf_c03_shadow_join::Decision::PrivateUnverifiedThreeImagesOnly)
  return out;
 if(!shadow.originalDraws||shadow.originalDraws>512||
    shadow.originalDraws!=shadow.blackDraws||
    shadow.originalDraws!=shadow.whiteDraws||
    shadow.originalHash==0||
    shadow.originalHash!=shadow.blackHash||
    shadow.originalHash!=shadow.whiteHash||
    shadow.independentUiAlphaCertified||
    shadow.feedbackFreeCertified||shadow.queryIdleCertified||
    scene.hudCertified||scene.overlayCertified)return out;
 out.device=blackWhite.device;out.physical=blackWhite.physical;
 out.queue=blackWhite.queue;out.family=blackWhite.family;
 out.width=blackWhite.width;out.height=blackWhite.height;
 out.format=blackWhite.format;
 out.black=blackWhite.preAlpha;out.white=blackWhite.finalDisplay;
 out.generated=originalColors.preAlpha;
#if defined(LDGF_C33_FOUR_INPUTS)
 if(out.format==VK_FORMAT_B8G8R8A8_UNORM||out.format==VK_FORMAT_R8G8B8A8_UNORM){
  out.observedFinal=originalColors.finalDisplay;
  out.finalLayout=originalColors.finalLayout;
  out.finalFenced=originalColors.fullyFenced;
 }
#endif
 out.blackLayout=blackWhite.preLayout;
 out.whiteLayout=blackWhite.finalLayout;
 out.generatedLayout=originalColors.preLayout;
 out.generation=shadow.generation;out.epoch=shadow.epoch;
 out.serial=shadow.serial;
 out.blackFenced=out.whiteFenced=out.generatedFenced=true;
 out.privateOwnersHeld=true;
 out.researchOnlyUnproven=true;
 out.thirdIsOriginalPreHud=true;
 out.nativeShadowDrawsIssued=true;
 auto& w=out.witness;
 w.generation=shadow.generation;w.epoch=shadow.epoch;
 w.thread=GetCurrentThreadId();w.serial=shadow.serial;
 w.stageUid=shadow.stageUid;w.firstAlphaUid=shadow.candidateUid;
 w.lastDrawUid=shadow.candidateUid;w.presentUid=shadow.presentUid;
 w.width=shadow.width;w.height=shadow.height;
 w.format=shadow.format;w.drawCount=shadow.originalDraws;
 w.blackDraws=shadow.blackDraws;
 w.whiteDraws=shadow.whiteDraws;
 w.originalDrawHash=shadow.originalHash;
 w.blackDrawHash=shadow.blackHash;
 w.whiteDrawHash=shadow.whiteHash;
 w.originalPresentSucceeded=true;
 w.privateBlackFenced=w.privateWhiteFenced=true;
 // Unknown observer side effects explicitly prohibit certification.
 w.feedbackRead=true;
 w.shaderChangesByTarget=true;
 w.originalSourcePreserved=false;
 return out.privateResearchValid()?out:B{};
}
inline bool init(ldgf_c03_blackwhite_gpu::Converter& converter,
                 const Native& live,const B& s)noexcept{
#if !defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
 (void)converter;(void)live;(void)s;
 return false;
#else
 if(!live.dxvk.p||!live.instance||!live.physical||
    !s.privateResearchValid()||
    live.device!=s.device||live.physical!=s.physical||
    live.queue!=s.queue||live.family!=s.family)return false;
 if(converter.initialized())return converter.same(s);
 try{
  const auto loader=GetModuleHandleW(L"vulkan-1.dll");
  if(!loader)return false;
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
    GetProcAddress(loader,"vkGetInstanceProcAddr"));
  if(!gipa)return false;
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
    gipa(live.instance,"vkGetDeviceProcAddr"));
  const auto getMem=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
    gipa(live.instance,"vkGetPhysicalDeviceMemoryProperties"));
  const auto getFmt=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
    gipa(live.instance,"vkGetPhysicalDeviceFormatProperties"));
  if(!gdpa||!getMem||!getFmt)return false;
#if defined(LDGF_C33_FOUR_INPUTS)
  constexpr bool rgba8Preview=true;
#else
  constexpr bool rgba8Preview=false;
#endif
  for(const VkFormat f:{rgba8Preview?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_R16G16B16A16_SFLOAT,
             VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8_UNORM}){
   VkFormatProperties p{};getFmt(live.physical,f,&p);
   if(!(p.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT))
    return false;
  }
  VkPhysicalDeviceMemoryProperties props{};getMem(live.physical,&props);
  converter.init(s,ldgf_c03_blackwhite_gpu::Ops::load(
     live.device,gdpa),props,hostC03BlackwhiteSpirv,
     sizeof(hostC03BlackwhiteSpirv)/sizeof(std::uint32_t),rgba8Preview);
  return true;
 }catch(...){return false;}
#endif
}
inline ldgf_c03_blackwhite_gpu::Result submit(
 ldgf_c03_blackwhite_gpu::Converter& converter,
 IDirect3DDevice9* d,const B& s,
 std::uint32_t& outputSlot)noexcept{
 outputSlot=UINT32_MAX;
 auto live=ldgf_f7_stream_host::native(d);
 if(!init(converter,live,s))
  return ldgf_c03_blackwhite_gpu::Result::Invalid;
 return converter.submit(s,3.1f/255.f,1.f/255.f,
   &ldgf_f7_stream_host::queueLock,
   &ldgf_f7_stream_host::queueUnlock,
   live.dxvk.p,outputSlot);
}
} // namespace ldgf_c03_shadow_alpha_host
