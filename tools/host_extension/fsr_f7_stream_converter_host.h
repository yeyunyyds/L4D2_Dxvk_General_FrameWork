// SPDX-License-Identifier: MIT
#pragma once
// Exact Windows x64 Host adapter from TWO fenced private DXVK F7
// Snapshots into the existing camera-input compute SPIR-V. Both source
// owners remain pinned outside this adapter through VkFence completion.
// The Host preserves all world/HUD/Presenter SourceProof fields as FALSE.
#include "fsr_f7_stream_converter.h"
#include "fsr_f7_async_gpu_capture.h"
#include "fsr_f7_camera_push_contract.h"
#include "host_fsr_inputs_spirv.h"
#include <windows.h>
#include <new>

namespace ldgf_f7_stream_host {
using Pair=ldgf_f7_async_gpu::Pair;
using Source=ldgf_f7_stream_convert::Source;
inline Source source(const Pair& pair)noexcept{
 Source s{};
 const bool ordinary=pair.decision==ldgf_f7_gpu_pair::Decision::Accepted&&
    !pair.currentPrePresentQualified;
 const bool early=pair.privateEarlyConversion&&
    pair.currentPrePresentQualified&&!pair.current.presentConfirmed;
 if(!ordinary&&!early)return s;
 const auto& a=pair.previousGpu;
 const auto& b=pair.currentGpu;
 if(a.device!=b.device||a.physical!=b.physical||a.queue!=b.queue||
    a.family!=b.family||a.width!=b.width||a.height!=b.height||
    a.depthFormat!=b.depthFormat)return s;
 s.device=b.device;s.physical=b.physical;s.queue=b.queue;
 s.oldDepth=a.depth;s.newDepth=b.depth;s.format=b.depthFormat;
 s.oldLayout=a.depthLayout;s.newLayout=b.depthLayout;
 s.family=b.family;s.width=b.width;s.height=b.height;
 s.generation=pair.current.generation;
 s.epoch=pair.current.sourceEpoch;
 s.oldSerial=pair.previous.serial;s.newSerial=pair.current.serial;
 s.priorCopyFenced=pair.previous.gpuFenced;
 s.currentCopyFenced=pair.current.gpuFenced;
 s.priorReturnFenced=pair.previous.sourceReturnFenced;
 s.currentReturnFenced=pair.current.sourceReturnFenced;
 s.priorPresented=pair.previous.presentConfirmed;
 s.currentPresented=pair.current.presentConfirmed;
 s.currentPrePresentQualified=early;
 s.currentGpuOrderedQueued=pair.currentGpuOrderedQueued;
 return s;
}
inline void queueLock(void* interop)noexcept{
 static_cast<ID3D9VkInteropDevice*>(interop)->LockSubmissionQueue();
}
inline void queueUnlock(void* interop)noexcept{
 static_cast<ID3D9VkInteropDevice*>(interop)->ReleaseSubmissionQueue();
}
struct Live {
 ldgf_depth::Ref<ID3D9VkInteropDevice> dxvk;
 VkInstance instance{};
 VkPhysicalDevice physical{};
 VkDevice device{};
 VkQueue queue{};
 uint32_t family=UINT32_MAX;
 Live()=default;
 Live(const Live&)=delete;
 Live& operator=(const Live&)=delete;
 // The existing ldgf_depth::Ref is not move-aware. Explicitly STEAL
 // its raw pointer on function return to prevent COM double-Release
 // when compiler NRVO is disabled.
 Live(Live&& x)noexcept:
  instance(x.instance),physical(x.physical),device(x.device),
  queue(x.queue),family(x.family){
  dxvk.p=x.dxvk.p;x.dxvk.p=nullptr;
 }
 bool match(const Source& s)const noexcept{
  return dxvk.p&&instance&&physical==s.physical&&
         device==s.device&&queue==s.queue&&family==s.family;
 }
};
inline Live native(IDirect3DDevice9* d)noexcept{
 Live live{};
 if(!d||FAILED(d->QueryInterface(
  __uuidof(ID3D9VkInteropDevice),reinterpret_cast<void**>(live.dxvk.put())))||
    !live.dxvk.p)return live;
 live.dxvk->GetVulkanHandles(&live.instance,&live.physical,&live.device);
 live.dxvk->GetSubmissionQueue(&live.queue,nullptr,&live.family);
 return live;
}
// Vulkan device-scoped queue families are read from the exact native
// VkInstance/VkPhysicalDevice returned by DXVK, not hard-coded family 0.
// This never creates a queue or changes game submission ordering.
inline std::uint32_t physicalQueueFamilyCount(const Live& live)noexcept{
 if(!live.instance||!live.physical||!live.device)return 0;
 HMODULE loader=GetModuleHandleW(L"vulkan-1.dll");
 if(!loader)return 0;
 const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
   GetProcAddress(loader,"vkGetInstanceProcAddr"));
 if(!gipa)return 0;
 const auto families=reinterpret_cast<
   PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
      gipa(live.instance,"vkGetPhysicalDeviceQueueFamilyProperties"));
 if(!families)return 0;
 std::uint32_t count=0;
 families(live.physical,&count,nullptr);
 return count;
}
inline bool init(ldgf_f7_stream_convert::Converter& converter,
                 const Live& live,const Source& s)noexcept{
 if(converter.initialized())return converter.sameNative(s);
 if(!live.match(s)||!s.valid())return false;
 try{
  HMODULE dll=GetModuleHandleW(L"vulkan-1.dll");
  if(!dll)return false;
  auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
     GetProcAddress(dll,"vkGetInstanceProcAddr"));
  if(!gipa)return false;
  auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
     gipa(live.instance,"vkGetDeviceProcAddr"));
  auto memoryFn=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
     gipa(live.instance,"vkGetPhysicalDeviceMemoryProperties"));
  if(!gdpa||!memoryFn)return false;
  VkPhysicalDeviceMemoryProperties props{};
  memoryFn(live.physical,&props);
  auto ops=ldgf_f7_stream_convert::Ops::load(live.device,gdpa);
  converter.init(s,ops,props,hostFsrInputsSpirv,
      sizeof(hostFsrInputsSpirv)/sizeof(uint32_t));
  return true;
 }catch(...){return false;}
}
// Form a rigid CAMERA reprojection candidate only when BOTH private
// source receipts carry exact-stage, source-serial-matched camera data
// and their independently extracted projections agree. This never
// certifies animated models, occlusion, or native FFX admission.
inline bool cameraPush(const Pair& pair,
                      ldgf_f7_stream_convert::Push& out)noexcept{
 out={};
 if(pair.decision!=ldgf_f7_gpu_pair::Decision::Accepted&&
    !pair.privateEarlyConversion)return false;
 const auto toFrame=[](const ldgf_f7_async_gpu::Receipt& receipt){
  ldgf_f7_camera_push::Frame f{};
  f.generation=receipt.generation;f.epoch=receipt.sourceEpoch;
  f.serial=receipt.serial;f.presented=receipt.presentConfirmed;
  f.cameraCandidate=receipt.cameraCandidate;
  f.worldToScreen=receipt.worldToScreen;
  f.worldToView=receipt.worldToView;
  return f;
 };
 if(!ldgf_f7_camera_push::prepare(
      toFrame(pair.previous),toFrame(pair.current),out.rows,
      pair.privateEarlyConversion))return false;
 out.flags[0]=1u;
 return true;
}
inline ldgf_f7_stream_convert::Result submit(
 ldgf_f7_stream_convert::Converter& converter,
 IDirect3DDevice9* device,const Pair& pair,uint32_t& outSlot)noexcept{
 outSlot=UINT32_MAX;
 const Source s=source(pair);
 Live live=native(device);
 if(!live.match(s)||!init(converter,live,s))
  return ldgf_f7_stream_convert::Result::Invalid;
 // Compute the same candidate rigid-camera transform as the proven
 // short F7 converter, but only from the continuously retained pair's
 // exact-stage receipts. Fall back to zero when any evidence is missing.
 // This never enables dynamic-object motion or FG native presentation.
 ldgf_f7_stream_convert::Push camera{};
 const bool rigidCameraCandidate=cameraPush(pair,camera);
 (void)rigidCameraCandidate;
 return converter.submit(s,camera,
     &queueLock,&queueUnlock,live.dxvk.p,outSlot);
}
} // namespace ldgf_f7_stream_host
