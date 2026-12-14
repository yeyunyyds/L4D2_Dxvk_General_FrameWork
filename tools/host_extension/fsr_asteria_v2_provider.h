// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_asteria_v2_ticket.h"
#include <atomic>
#include <cstdint>
#include <memory>
// This narrow friend entrypoint is the ONLY way to discharge the native
// GPU-reader count. A callback alone is not a GPU Fence receipt.
namespace ldgf_asteria_copy { class Lease; }
namespace ldgf_c01 { struct TicketObserver; }
namespace ldgf_asteria_v2 { class Provider; struct CallbackLease; }
namespace ldgf_asteria_handoff {
bool retireQueued(ldgf_asteria_copy::Lease&,
                  ldgf_asteria_v2::Provider&,
                  ldgf_asteria_v2::CallbackLease&) noexcept;
}
// Native Presenter adapter for the pinned Asteria V2 source-input ABI.
// Only the *actual* Vulkan Layer can issue a valid Acquire ticket.
// This adapter never synthesizes a ticket or a GPU completion signal.
namespace ldgf_asteria_v2 {
struct Registration {
 uint32_t size=sizeof(Registration),version=Version;
 uint32_t maxLiveLeases=3,reserved=0;
};
static_assert(sizeof(Registration)==16,"Asteria provider registration ABI changed");
using RegisterFn=int32_t (*)(const Registration*,uint64_t*);
using UnregisterFn=int32_t (*)(uint64_t);
using QueryFn=int32_t (*)(uint64_t,uint64_t,uint64_t,Ticket*);
using SubmitFn=int32_t (*)(const Submission*);
struct Functions {
 RegisterFn registerProvider=nullptr;
 UnregisterFn unregisterProvider=nullptr;
 QueryFn queryTicket=nullptr;
 SubmitFn submitFrameInputsV2=nullptr;
 bool complete()const noexcept {
  return registerProvider&&unregisterProvider&&queryTicket&&submitFrameInputsV2;
 }
};
// Evidence for *Asteria* input submission, NOT for output display through
// an already-run LDGF SDK. Each claim must be populated by the matching
// producer/generation and authoritative native layer, never from the mere
// presence of a VkImage or a fabricated HUD_ABSENT flag.
struct SourceProof {
 bool trueWorldPhase=false;
 bool gameCorrectToneMap=false;
 bool verifiedPreHudBoundary=false;
 bool uiOverlayFromSameFrame=false;
 bool dynamicMotionCertified=false;
 bool sceneDepthMatchesFrame=false;
 bool nativeCameraCalibrated=false;
 bool producerGpuFenceCompleted=false;
 // Early clone submitted behind its producer on the SAME native VkQueue.
 // A pending CPU fence is not a failed or completed producer.
 // Only actual native submit evidence may populate these fields.
 bool producerGpuQueuedOnExactQueue=false;
 bool producerReadySignalsSubmitted=false;
 bool nativeReadyWaitsSupported=false;
 uint64_t graphicsReadySemaphore=0,interpolationReadySemaphore=0;
 bool queueOwnershipResolved=false;
 bool nativeAcquireAuthenticated=false;
 bool realLeaseLifetime=false;
 bool explicitUserOptIn=false;
 // Exactly one mode is permitted. For queued GPU readiness, both
 // independently signaled binary semaphores must be passed to the real
 // Layer's exact ticket and the FFX queues must subsequently WAIT on them.
 // This check alone is NOT ArmReadyWaits or final-GPU-use confirmation.
 constexpr bool gpuReadyForNativeSubmit()const noexcept{
  if(producerGpuFenceCompleted)
   return !producerGpuQueuedOnExactQueue&&!producerReadySignalsSubmitted;
  return producerGpuQueuedOnExactQueue&&producerReadySignalsSubmitted&&
   nativeReadyWaitsSupported&&graphicsReadySemaphore&&
   interpolationReadySemaphore&&
   graphicsReadySemaphore!=interpolationReadySemaphore;
 }
 constexpr bool matchesSubmissionSync(uint32_t flags)const noexcept{
  const uint32_t mask=flags&(GpuCompleted|GpuOrdered);
  return mask==(producerGpuFenceCompleted?GpuCompleted:GpuOrdered);
 }
 constexpr bool qualified()const noexcept {
  return trueWorldPhase&&gameCorrectToneMap&&verifiedPreHudBoundary&&
   uiOverlayFromSameFrame&&dynamicMotionCertified&&
   sceneDepthMatchesFrame&&nativeCameraCalibrated&&
   gpuReadyForNativeSubmit()&&queueOwnershipResolved&&
   nativeAcquireAuthenticated&&realLeaseLifetime&&explicitUserOptIn;
 }
};
static_assert(!SourceProof{}.qualified(),
              "Private F7 images cannot authorize Asteria frame generation");
struct CallbackLease {
 std::atomic<uint32_t> retained{0},released{0};
 // Shared independently of Provider lifetime: the Layer may call back
 // on another thread after an ambiguous submit or Host Reset.
 std::shared_ptr<std::atomic<uint32_t>> outstanding{};
 std::shared_ptr<std::atomic<uint32_t>> violations{};
 // Separate from the CPU callback: SDK/UI/Present GPU readers may finish
 // AFTER release(). Only a scoped native last-read fence may clear this.
 std::shared_ptr<std::atomic<uint32_t>> nativeGpuReaders{};
 std::atomic<bool> nativeGpuReaderPending{false};
 static void
#if defined(_WIN32)
 __stdcall
#endif
 retain(void* owner)noexcept{
  if(owner){
   auto* lease=static_cast<CallbackLease*>(owner);
   // Publish the shared count FIRST: a different Layer thread may
   // release the lease immediately after it observes retained==1.
   // Publishing retained first could make release underflow a still-zero
   // outstanding count despite its own correctly paired callback.
   if(lease->outstanding)
    lease->outstanding->fetch_add(1u,std::memory_order_acq_rel);
   lease->retained.fetch_add(1u,std::memory_order_release);
  }
 }
 static void
#if defined(_WIN32)
 __stdcall
#endif
 release(void* owner)noexcept{
  if(!owner)return;
  auto* lease=static_cast<CallbackLease*>(owner);
  // Never subtract a global lease without a matching retain. Release
  // can arrive on another Layer thread or be erroneously duplicated.
  auto observed=lease->released.load(std::memory_order_acquire);
  for(;;){
   const auto holds=lease->retained.load(std::memory_order_acquire);
   if(observed>=holds){
    if(lease->violations)
     lease->violations->fetch_add(1u,std::memory_order_acq_rel);
    return;
   }
   if(lease->released.compare_exchange_weak(observed,observed+1u,
       std::memory_order_acq_rel,std::memory_order_acquire)){
    if(lease->outstanding)
     lease->outstanding->fetch_sub(1u,std::memory_order_acq_rel);
    return;
   }
  }
 }
 bool complete()const noexcept {
  return retained.load(std::memory_order_acquire)==1u &&
         released.load(std::memory_order_acquire)==1u &&
         !(violations&&violations->load(std::memory_order_acquire));
 }
 bool pending()const noexcept {
  return retained.load(std::memory_order_acquire)!=
         released.load(std::memory_order_acquire)||
         (violations&&violations->load(std::memory_order_acquire));
 }
};
class Provider {
 Functions api_{};
 uint64_t registration_=0,device_=0,swapchain_=0;
 std::shared_ptr<std::atomic<uint32_t>> outstanding_=
   std::make_shared<std::atomic<uint32_t>>(0);
 // Shared across all owners; detached callback invalidity is permanent.
 std::shared_ptr<std::atomic<uint32_t>> violations_=
   std::make_shared<std::atomic<uint32_t>>(0);
 std::shared_ptr<std::atomic<uint32_t>> nativeGpuReaders_=
   std::make_shared<std::atomic<uint32_t>>(0);
 bool poisoned_=false;
public:
 explicit Provider(Functions api):api_(api){}
 Provider(const Provider&)=delete;
 Provider& operator=(const Provider&)=delete;
 uint64_t registration()const noexcept{return registration_;}
 uint32_t outstandingLeases()const noexcept {
  return outstanding_->load(std::memory_order_acquire);
 }
 uint32_t pendingNativeGpuReaders()const noexcept {
  return nativeGpuReaders_->load(std::memory_order_acquire);
 }
private:
 friend bool ldgf_asteria_handoff::retireQueued(
    ldgf_asteria_copy::Lease&,ldgf_asteria_v2::Provider&,
    ldgf_asteria_v2::CallbackLease&)noexcept;
 // Inaccessible to external callers. Only retireQueued() can clear this
 // after Lease::releasedByPresenter() and Lease::retire() succeed.
 bool confirmNativeGpuRetired(CallbackLease& owner)noexcept{
  if(!owner.complete()||owner.nativeGpuReaders!=nativeGpuReaders_||
     !owner.nativeGpuReaderPending.load(std::memory_order_acquire))
    return false;
  if(!owner.nativeGpuReaderPending.exchange(false,
        std::memory_order_acq_rel))return false;
  nativeGpuReaders_->fetch_sub(1u,std::memory_order_acq_rel);
  return true;
 }
public:
 bool poisoned()const noexcept{return poisoned_;}
 // A source was accepted by the real Layer but its exact ready-wait
 // handshake failed or changed Acquire. There is no native undo API;
 // prevent any further source submission or unregister on this session.
 void quarantineNativeHandshake()noexcept{poisoned_=true;}
private:
 friend struct ldgf_c01::TicketObserver;
 // ATTACH to an ALREADY-REGISTERED native Layer singleton owned by
 // TicketObserver. Never issue a second native Register call: the pinned
 // Asteria implementation intentionally refuses it as BUSY. The caller
 // MUST hand off sole unregister ownership only after a fresh exact
 // swapchain+Acquire requery succeeds here.
 bool adoptObservedRegistration(uint64_t existing,uint64_t device,
                                uint64_t swapchain,
                                const Ticket& observed)noexcept{
  if(!api_.complete()||registration_||poisoned_||!existing||
     !device||!swapchain)return false;
  ldgf_live_handoff::NativeTicket validated{};
  if(!validateTicket(observed,existing,device,swapchain,
       observed.generation,observed.frame,
       observed.width,observed.height,validated))
   return false;
  Ticket actual{};
  if(api_.queryTicket(existing,device,swapchain,&actual)!=Ok)
   return false;
  // Avoid trusting a merely plausible observed registration: the
  // exact native Layer Acquire, including image index and acquireId,
  // must still match the independently observed ticket.
  if(actual.size!=observed.size||actual.version!=observed.version||
     actual.registration!=observed.registration||
     actual.device!=observed.device||
     actual.swapchain!=observed.swapchain||
     actual.generation!=observed.generation||
     actual.frame!=observed.frame||
     actual.width!=observed.width||actual.height!=observed.height||
     actual.imageIndex!=observed.imageIndex||
     actual.acquireId!=observed.acquireId||
     actual.reserved!=observed.reserved)
    return false;
  registration_=existing;device_=device;swapchain_=swapchain;
  return true;
 }
public:
 bool registerProvider(uint64_t device,uint64_t swapchain)noexcept {
  if(!api_.complete()||registration_||poisoned_||!device||!swapchain)
   return false;
  Registration config{};
  uint64_t id=0;
  if(api_.registerProvider(&config,&id)!=Ok||!id)return false;
  registration_=id;device_=device;swapchain_=swapchain;return true;
 }
 // This only succeeds when the Vulkan Layer currently has a matching
 // unambiguous Acquire, backed by its own internal ticket.
 bool query(uint64_t generation,uint64_t frame,uint32_t width,
            uint32_t height,Ticket& ticket)noexcept{
  ticket={};
  if(!registration_||poisoned_||!generation||!frame)return false;
  Ticket actual{};
  if(api_.queryTicket(registration_,device_,swapchain_,&actual)!=Ok)
   return false;
  ldgf_live_handoff::NativeTicket validated{};
  if(!validateTicket(actual,registration_,device_,swapchain_,
                     generation,frame,width,height,validated))
   return false;
  ticket=actual;return true;
 }
 // Exactly ONE Asteria FFX pipeline: this submits source images, NOT
 // images already generated by the separate LDGF offscreen stream SDK.
 // Safe source ownership is represented by the actual layer callback.
 bool submit(Submission submission,CallbackLease& owner,
             const SourceProof& proof)noexcept{
  if(!registration_||poisoned_||!proof.qualified()||
     !proof.matchesSubmissionSync(submission.flags)||
     (submission.flags&NoUiResources))return false;
  // Refuse reuse of a lease owner which was ever retained/released.
  if(owner.retained.load(std::memory_order_acquire)!=0||
     owner.released.load(std::memory_order_acquire)!=0)return false;
  ldgf_live_handoff::NativeTicket valid{};
  if(!validateTicket(submission.ticket,registration_,device_,swapchain_,
                     submission.ticket.generation,submission.ticket.frame,
                     submission.ticket.width,submission.ticket.height,valid))
   return false;
  // Requery immediately before submission; a previously valid Acquire
  // may now refer to a different native image or generation. The actual
  // layer will perform a final authoritative ticket check on Submit.
  Ticket fresh{};
  if(!query(submission.ticket.generation,submission.ticket.frame,
            submission.ticket.width,submission.ticket.height,fresh)||
     fresh.imageIndex!=submission.ticket.imageIndex||
     fresh.acquireId!=submission.ticket.acquireId)return false;
  owner.outstanding=outstanding_;
  owner.violations=violations_;
  submission.leaseContext=&owner;
  submission.retain=&CallbackLease::retain;
  submission.release=&CallbackLease::release;
  if(!validateSubmission(submission))return false;
  // Reserve the GPU-reader liability BEFORE crossing the native Layer
  // boundary. An asynchronously released callback does not remove it.
  // Failure after touching the Layer is conservative quarantine.
  const bool nativeQueued=(submission.flags&GpuOrdered)!=0u;
  if(nativeQueued){
   owner.nativeGpuReaders=nativeGpuReaders_;
   nativeGpuReaders_->fetch_add(1u,std::memory_order_acq_rel);
   owner.nativeGpuReaderPending.store(true,std::memory_order_release);
  }
  const int32_t result=api_.submitFrameInputsV2(&submission);
  if(result==Ok&&
      (owner.retained.load(std::memory_order_acquire)!=1u||
       violations_->load(std::memory_order_acquire)!=0u)){
   // The pinned Layer must retain the source owner before acceptance.
   poisoned_=true;return false;
  }
  if(result!=Ok){
   // Once the Layer was invoked the binary semaphore/read ownership
   // might have escaped even without a synchronous retain callback.
   // Never free a queued source or permit unregister based on guesses.
   if(owner.pending()||nativeQueued)poisoned_=true;
   return false;
  }
  return true;
 }
 // No destructor/unregister here: the Host must explicitly ensure ALL
 // callback owners have been released or quarantine the Layer module.
 bool unregisterWhenSafe()noexcept{
  if(!registration_||poisoned_||outstandingLeases()!=0||
     pendingNativeGpuReaders()!=0u||
     violations_->load(std::memory_order_acquire)!=0u)return false;
  if(api_.unregisterProvider(registration_)!=Ok){
   poisoned_=true;return false;
  }
  registration_=device_=swapchain_=0;return true;
 }
};
} // namespace ldgf_asteria_v2
