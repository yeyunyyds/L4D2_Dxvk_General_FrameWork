// SPDX-License-Identifier: MIT
#pragma once
// ABI mirror of AsteriaFrameInputApi.h (MIT) pinned at
// Anokianx/L4D2-Asteria-Graphics-Enhancement@5c78e76b08171cfa1e797e4eece0b4a42bf9018b
// plus this repository's integration/fg/asteria-x64.patch.
// The actual Presenter uses V2 source-input submission to RUN ITS OWN FFX.
// It is NOT a generated-output Present API. Do not dispatch FXX twice.
#include <cstdint>
#include <cmath>
#include "fsr_live_handoff.h"
namespace ldgf_asteria_v2 {
inline constexpr uint32_t Version=1,SubmissionVersion=2;
inline constexpr int32_t Ok=0;
inline constexpr uint32_t FormatR32=1,FormatRG16=2,FormatRG32=3,
                           FormatRGBA8=4,FormatBGRA8=5;
inline constexpr uint32_t LayoutShaderReadOnly=1;
inline constexpr uint32_t DepthScene=1, GpuCompleted=2, HudAbsent=4,
    HistoryReset=8,GpuOrdered=16,NoUiResources=32;
#if defined(_WIN32)
#define LDGF_AST_CALL __stdcall
#else
#define LDGF_AST_CALL
#endif
#pragma pack(push,8)
struct Ticket {
 uint32_t size=sizeof(Ticket),version=Version;
 uint64_t registration=0,device=0,swapchain=0,generation=0,frame=0;
 uint32_t width=0,height=0,imageIndex=UINT32_MAX,reserved=0;
 uint64_t acquireId=0;
};
// Exact native AsteriaFrameInputConsumerV1 mirror. Returned values are
// device-scoped and only topology evidence, not a swapchain-specific lease.
struct Consumer {
 uint32_t size=sizeof(Consumer),version=Version;
 uint64_t device=0;
 uint32_t graphicsFamily=UINT32_MAX,asyncComputeFamily=UINT32_MAX;
 uint32_t flags=0,reserved=0;
};
using QueryConsumerFn=int32_t(LDGF_AST_CALL*)(Consumer*);
// V2 Layer ABI returns a single exact acquired-swapchain consumer. Unlike
// the legacy device-scoped V1 family query this includes the live ticket.
struct ConsumerExact {
 uint32_t size=sizeof(ConsumerExact),version=2;
 Ticket ticket{};
 uint32_t graphicsFamily=UINT32_MAX,asyncComputeFamily=UINT32_MAX;
 uint32_t flags=0,reserved=0;
};
static_assert(sizeof(ConsumerExact)==96,
              "Asteria pinned exact native consumer ABI diverged");
using QueryConsumerExactFn=int32_t(LDGF_AST_CALL*)(ConsumerExact*);
// ABI mirror for the pinned real Layer's opt-in exact Acquire readiness
// handshake. Both values MUST be distinct actual VkBinarySemaphore signals
// from the producer's GPU copy submit, not generated completion claims.
struct ReadyWaits {
 uint32_t size=sizeof(ReadyWaits),version=1;
 Ticket ticket{};
 uint64_t graphicsReadySemaphore=0,interpolationReadySemaphore=0;
 uint32_t flags=0,reserved=0;
};
static_assert(sizeof(ReadyWaits)==104,"Asteria native ready handshake ABI diverged");
using ArmReadyWaitsFn=int32_t(LDGF_AST_CALL*)(const ReadyWaits*);
using LeaseCallback=void(LDGF_AST_CALL*)(void*);
struct Submission {
 uint32_t size=sizeof(Submission),version=SubmissionVersion;
 Ticket ticket{};
 uint64_t depthImage=0,motionImage=0,hudlessImage=0,uiImage=0,
          producerQueue=0;
 uint32_t depthFormat=0,motionFormat=0,hudlessFormat=0,uiFormat=0,
          imageLayout=0,motionSource=0,flags=0,reserved=0;
 float frameTimeMs=0,nearPlane=0,farPlane=0,verticalFov=0,metersPerUnit=0;
 float position[3]{},up[3]{},right[3]{},forward[3]{},motionScale[2]{};
 void* leaseContext=nullptr;
 LeaseCallback retain=nullptr,release=nullptr;
};
#pragma pack(pop)
static_assert(sizeof(Ticket)==72,"Asteria pinned native ticket ABI diverged");
static_assert(sizeof(Consumer)==32,"Asteria native consumer queue ABI diverged");
static_assert(sizeof(Submission)==256,"Asteria pinned source V2 ABI diverged");
inline bool validateTicket(const Ticket& t,uint64_t registration,
 uint64_t device,uint64_t swapchain,uint64_t generation,uint64_t frame,
 uint32_t width,uint32_t height,
 ldgf_live_handoff::NativeTicket& native)noexcept{
 native={};
 if(t.size!=sizeof(Ticket)||t.version!=Version||t.reserved||
    !t.registration||!t.device||!t.swapchain||!t.generation||
    !t.frame||!t.width||!t.height||!t.acquireId||
    t.imageIndex==UINT32_MAX||
    t.registration!=registration||t.device!=device||
    t.swapchain!=swapchain||t.generation!=generation||
    t.frame!=frame||t.width!=width||t.height!=height)
   return false;
 native.swapchain=t.swapchain;native.generation=t.generation;
 native.frame=t.frame;native.imageIndex=t.imageIndex;
 native.acquireSequence=t.acquireId;
 return native.valid();
}
// V2 submission goes to the replacement swapchain's OWN official FFX.
// Only a fully sourced, genuinely acquired frame may be submitted.
// HUD flags are NOT display authorization without a real overlay image.
// Mirrors the numeric contract of the pinned Asteria ValidFrameInputs.
// Passing does not establish the provenance of a game camera.
inline bool cameraFieldsValid(const Submission& s)noexcept {
 if(!std::isfinite(s.frameTimeMs)||s.frameTimeMs<=0||s.frameTimeMs>250||
    !std::isfinite(s.nearPlane)||s.nearPlane<=0||
    !std::isfinite(s.farPlane)||s.farPlane<=s.nearPlane||
    !std::isfinite(s.verticalFov)||s.verticalFov<=0||s.verticalFov>=3.14f||
    !std::isfinite(s.metersPerUnit)||s.metersPerUnit<=0||
    (s.motionSource!=1u&&s.motionSource!=2u))return false;
 for(float x:s.motionScale)if(!std::isfinite(x)||x<=0)return false;
 for(unsigned i=0;i<3;++i)
  if(!std::isfinite(s.position[i])||!std::isfinite(s.up[i])||
     !std::isfinite(s.right[i])||!std::isfinite(s.forward[i]))return false;
 const auto dot=[](const float* a,const float* b){
  return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2];
 };
 return std::abs(dot(s.up,s.up)-1)<.001&&std::abs(dot(s.right,s.right)-1)<.001&&
        std::abs(dot(s.forward,s.forward)-1)<.001&&std::abs(dot(s.up,s.right))<.001&&
        std::abs(dot(s.up,s.forward))<.001&&std::abs(dot(s.right,s.forward))<.001;
}
inline bool validateSubmission(const Submission& s)noexcept {
 if(s.size!=sizeof(Submission)||s.version!=SubmissionVersion||
    s.reserved||s.ticket.reserved||!s.producerQueue||
    !s.depthImage||!s.motionImage||
    s.depthImage==s.motionImage||
    s.depthFormat!=FormatR32||
    (s.motionFormat!=FormatRG16&&s.motionFormat!=FormatRG32)||
    s.imageLayout!=LayoutShaderReadOnly||
    s.motionSource==0||
    !s.leaseContext||!s.retain||!s.release||
    !(s.flags&DepthScene)||!(s.flags&HudAbsent)||
    !(s.flags&(GpuCompleted|GpuOrdered))||
    (s.flags&~(DepthScene|GpuCompleted|HudAbsent|HistoryReset|
               GpuOrdered|NoUiResources))||
    !(s.frameTimeMs>0&&s.frameTimeMs<=250.f)||
    !(s.nearPlane>0&&s.farPlane>s.nearPlane)||
    !(s.verticalFov>0&&s.verticalFov<3.14f)||
    !(s.metersPerUnit>0))
   return false;
 ldgf_live_handoff::NativeTicket native{};
 if(!validateTicket(s.ticket,s.ticket.registration,s.ticket.device,
    s.ticket.swapchain,s.ticket.generation,s.ticket.frame,
    s.ticket.width,s.ticket.height,native))return false;
 const bool sceneOnly=(s.flags&NoUiResources)!=0;
 if(sceneOnly){
  if(s.hudlessImage||s.uiImage||s.hudlessFormat||s.uiFormat)
   return false;
 }else{
  if(!s.hudlessImage||!s.uiImage||
     (s.hudlessFormat!=FormatRGBA8&&s.hudlessFormat!=FormatBGRA8)||
     s.uiFormat!=FormatRGBA8||
     s.hudlessImage==s.uiImage||
     s.hudlessImage==s.depthImage||s.hudlessImage==s.motionImage||
     s.uiImage==s.depthImage||s.uiImage==s.motionImage)
   return false;
 }
 return true;
}
#undef LDGF_AST_CALL
} // namespace ldgf_asteria_v2
