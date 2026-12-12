// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_live_handoff.h"
#include "../fsr_presenter_api.h"
// Pure, side-effect-free conversion from the EXISTING LDB/Asteria
// presenter ABI to the new continuous FSR3 output owner. This does not
// query, create or invent a swapchain Acquire ticket; producer is not
// permitted to supply a self-issued token.
namespace ldgf_fsr_present_bridge {
inline bool nativeTicket(const LdbFgFrameTicketV1& f,
                         ldgf_live_handoff::NativeTicket& out) noexcept {
 out={};
 if(f.reserved||!f.generation||!f.frameId||!f.swapchain||
    f.imageIndex==UINT32_MAX||!f.acquireSequence)return false;
 out.swapchain=static_cast<uint64_t>(f.swapchain);
 out.generation=f.generation;
 out.frame=f.frameId;
 out.acquireSequence=f.acquireSequence;
 out.imageIndex=f.imageIndex;
 return out.valid();
}
inline bool qualifyingSourceInputs(const LdbFgFrameInputsV1& f) noexcept {
 constexpr uint32_t requirements=LDB_FG_INPUT_COLOR|LDB_FG_INPUT_DEPTH|
   LDB_FG_INPUT_CAMERA_MOTION|LDB_FG_INPUT_MOTION_IMAGE|
   LDB_FG_INPUT_GPU_READY|LDB_FG_INPUT_PRESENT_TICKET;
 if((f.flags&requirements)!=requirements||
    !LdbFgValidateFrameInputsV1(f)||!f.motion||!f.motionFormat||
    !f.readySemaphore||!f.readyValue||
    f.color==f.depth||f.color==f.motion||f.depth==f.motion)
  return false;
 ldgf_live_handoff::NativeTicket t{};
 return nativeTicket(f.ticket,t);
}
// Presenter retirement value comes from its own timeline and cannot be
// inferred from this producer semaphore; the caller must provide it.
inline ldgf_live_handoff::Result handoff(
 ldgf_live_handoff::Scheduler& scheduler,uint32_t slot,
 const LdbFgFrameTicketV1& authoritativePresenterTicket,
 const ldgf_fsr_gate::Evidence& independentlyVerified,
 uint64_t presenterRetireValue,
 ldgf_live_handoff::Output& result) noexcept {
 ldgf_live_handoff::NativeTicket t{};
 if(!nativeTicket(authoritativePresenterTicket,t)){
  result={};return ldgf_live_handoff::Result::Stale;
 }
 return scheduler.handoff(slot,t,independentlyVerified,
                          presenterRetireValue,result);
}
} // namespace ldgf_fsr_present_bridge
