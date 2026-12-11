// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_phase_surface_probe.h"
#include <cstdint>

// Real native D3D9 binding identity at *observed* game Camera -> Present.
// Camera/pose packets are untrusted and do not attest world or HUD stages.
// The VkImage identities are ephemeral, never borrowed or used as GPU owners.
namespace ldgf_live_binding {
using Pair=ldgf_phase_surface::Pair;
// Native metadata read failure; none of these statuses grants world/depth proof.
enum class ReadReason : uint32_t {
 Complete=0, NullDevice=1, ViewportApi=2, ViewportBounds=3,
 ViewportDepthRange=4, RenderTargetApi=5, DepthStencilApi=6,
 ColorInterop=7, DepthInterop=8, BothInterop=9
};
constexpr bool viewportBounds(uint32_t x,uint32_t y,uint32_t w,uint32_t h) noexcept {
 return !x&&!y&&w>=64&&h>=64&&w<=4096&&h<=4096;
}
constexpr bool depthRange(float nearZ,float farZ) noexcept {
 return nearZ==0.f&&farZ==1.f;
}
struct Receipt {
 uint32_t generation=0,view=0,cameraUid=0,presentUid=0;
 bool sampled=false,ordered=false,backendOk=false,complete=false;
 bool cameraColor=false,cameraDepth=false,presentColor=false,presentDepth=false;
 bool sameColor=false,sameDepth=false,sameExtent=false;
 bool sameFormats=false,sameLayouts=false;
 // No renderer trust, scene content validation, GPU lease or FSR3 dispatch.
 bool worldVerified=false,preHudVerified=false,depthPixelsVerified=false;
 bool gpuLease=false,fsr3Dispatch=false;
};
class Gate {
 static constexpr uint32_t Limit=24;
 uint32_t generation_=0,lastView_=0,view_=0,cameraUid_=0,pendingUid_=0;
 uint32_t sampled_=0,complete_=0,changedDepth_=0;
 Pair cameraPair_{},presentPair_{};
 void clearPending() noexcept {
  view_=cameraUid_=pendingUid_=0;
  cameraPair_={};presentPair_={};
 }
public:
 void reset() noexcept {
  generation_=lastView_=sampled_=complete_=changedDepth_=0;
  clearPending();
 }
 bool wantsCamera(uint32_t gen,uint32_t view) const noexcept {
  return gen&&view&&sampled_<Limit&&view>lastView_&&
     (!generation_||generation_==gen);
 }
 bool camera(uint32_t gen,uint32_t view,uint32_t uid,
             const Pair& bound) noexcept {
  if(!uid||!wantsCamera(gen,view))return false;
  clearPending();generation_=gen;lastView_=view;
  view_=view;cameraUid_=uid;cameraPair_=bound;
  return true;
 }
 bool hasPendingCamera(uint32_t gen,uint32_t view) const noexcept {
  return cameraUid_&&view_==view&&generation_==gen&&!pendingUid_&&
    sampled_<Limit;
 }
 bool before(uint32_t gen,uint32_t view,uint32_t uid,
             const Pair& bound) noexcept {
  if(!view_||!uid||!cameraUid_||gen!=generation_||
     view!=view_||uid<=cameraUid_||pendingUid_){
   clearPending();return false;
  }
  pendingUid_=uid;presentPair_=bound;return true;
 }
 Receipt after(uint32_t gen,uint32_t view,uint32_t uid,
               bool success) noexcept {
  Receipt r{};
  if(!pendingUid_)return r;
  r.generation=generation_;r.view=view_;r.cameraUid=cameraUid_;
  r.presentUid=pendingUid_;
  r.sampled=true;
  r.ordered=gen==generation_&&view==view_&&uid==pendingUid_;
  r.backendOk=success&&r.ordered;
  r.cameraColor=cameraPair_.color.available;
  r.cameraDepth=cameraPair_.depth.available;
  r.presentColor=presentPair_.color.available;
  r.presentDepth=presentPair_.depth.available;
  r.complete=r.backendOk&&cameraPair_.full()&&presentPair_.full();
  if(r.complete){
   r.sameColor=cameraPair_.color.id==presentPair_.color.id;
   r.sameDepth=cameraPair_.depth.id==presentPair_.depth.id;
   r.sameExtent=cameraPair_.color.width==presentPair_.color.width&&
    cameraPair_.color.height==presentPair_.color.height&&
    cameraPair_.depth.width==presentPair_.depth.width&&
    cameraPair_.depth.height==presentPair_.depth.height;
   r.sameFormats=cameraPair_.color.format==presentPair_.color.format&&
    cameraPair_.depth.format==presentPair_.depth.format;
   r.sameLayouts=cameraPair_.color.layout==presentPair_.color.layout&&
    cameraPair_.depth.layout==presentPair_.depth.layout;
   ++complete_;
   if(!r.sameDepth)++changedDepth_;
  }
  if(sampled_<Limit)++sampled_;
  clearPending();
  return r;
 }
 uint32_t sampled()const noexcept{return sampled_;}
 uint32_t complete()const noexcept{return complete_;}
 uint32_t changedDepth()const noexcept{return changedDepth_;}
};
} // namespace ldgf_live_binding
