// SPDX-License-Identifier: MIT
#pragma once
// Default-OFF native Layer two-phase source handshake. No hook or generated
// Present is installed here. The caller must independently certify actual
// game scene/HUD/camera/motion and current Layer Acquire authenticity.
// This adapter turns already-queued REAL Vulkan producer signals into an
// exact V2 Submit -> V1 Arm chain, never a CPU-fence-completion claim.
#include "fsr_c03_layer_ready_window.h"
#include "fsr_f7_stream_converter.h"
#include "fsr_asteria_v2_provider.h"
#include <cstdint>
#include <cstring>
namespace ldgf_c03_native_ready {
using ldgf_asteria_v2::Ticket;
using ldgf_asteria_v2::ReadyWaits;
using ldgf_asteria_v2::ConsumerExact;
enum class Result : std::uint8_t {
  RefusedPreflight, WrongSourceIdentity, WrongExactConsumer,
  WrongProducerHandles, SourceRejected, SourceRejectedAfterRetain,
  AcquireExpiredAfterSubmit, NativeArmRejected, LeaseAttachFailed,
  NativeLeaseArmed // NOT generated Present or final GPU-use certification
};
inline std::uint64_t nativeHandle(VkQueue queue)noexcept{
 static_assert(sizeof(VkQueue)==sizeof(std::uint64_t),
               "Native Layer requires 64-bit queue ABI");
 std::uint64_t bits{};std::memcpy(&bits,&queue,sizeof(bits));return bits;
}
inline std::uint64_t nativeHandle(VkImage image)noexcept{
 static_assert(sizeof(VkImage)==sizeof(std::uint64_t),
               "Native Layer requires 64-bit image ABI");
 std::uint64_t bits{};std::memcpy(&bits,&image,sizeof(bits));return bits;
}
inline std::uint64_t nativeHandle(VkSemaphore sem)noexcept{
 static_assert(sizeof(VkSemaphore)==sizeof(std::uint64_t),
               "Native Layer requires 64-bit semaphore ABI");
 std::uint64_t bits{};std::memcpy(&bits,&sem,sizeof(bits));return bits;
}
// Real exact-swapchain V2 consumer claim must agree with the queued clone
// sharing plan. V1 device-first observation alone is not sufficient.
// Native V2 reports the SDK's ACTUAL configured interpolation queue.
// With GameQueue composition and allowAsyncWorkloads=false, graphics and
// interpolation GPU waits occur on the same graphics family, but use two
// distinct binary source-ready semaphores with independent one-shot waits.
// Reject a no-async report that still advertises a DIFFERENT queue family.
inline bool exactConsumer(const ConsumerExact& c,
                          const ldgf_c03_layer_ready_window::Input& w)noexcept{
 return c.size==sizeof(ConsumerExact)&&c.version==2u&&!c.reserved&&
   (c.flags&~ldgf_c03_consumer_family::AsyncEnabled)==0u&&
   c.graphicsFamily!=UINT32_MAX&&
   c.asyncComputeFamily!=UINT32_MAX&&
   // The real pinned SDK uses GameQueue interpolation when
   // allowAsyncWorkloads=false. No-async is not absence of a consumer:
   // interpolation is a second GPU wait on the SAME graphics family.
   // Reject no-async results describing a phantom different queue.
   ((c.flags&ldgf_c03_consumer_family::AsyncEnabled)!=0u||
      c.asyncComputeFamily==c.graphicsFamily)&&
   w.sharing.valid()&&
   ldgf_c03_exact_ticket::equalIdentity(c.ticket,w.captured)&&
   w.sharing.includes(c.graphicsFamily)&&
   w.sharing.includes(c.asyncComputeFamily);
}
// Native Layer must have actually accepted/retained this exact source
// before ArmReadyWaits; its SDK owns the two subsequent GPU queue waits.
// On any failure AFTER acceptance, Vulkan images and owner are quarantined:
// there is no native rollback and no guesswork about consumed semaphores.
inline Result submitQueued(
    ldgf_f7_stream_convert::Converter& converter,
    std::uint32_t slot,const ldgf_f7_stream_convert::Source& source,
    const ldgf_c03_layer_ready_window::Input& window,
    const ConsumerExact& consumer,
    ldgf_asteria_v2::QueryConsumerExactFn queryExactConsumer,
    ldgf_asteria_v2::Provider& layer,
    ldgf_asteria_v2::Submission submission,
    ldgf_asteria_v2::CallbackLease& owner,
    ldgf_asteria_v2::ArmReadyWaitsFn arm)noexcept{
 if(!arm||!queryExactConsumer||!layer.registration()||layer.poisoned()||
    ldgf_c03_layer_ready_window::assessBeforeSubmit(window)!=
      ldgf_c03_layer_ready_window::Decision::CandidateOnly||
    !window.proof.producerGpuQueuedOnExactQueue||
    window.proof.producerGpuFenceCompleted||
    !window.proof.producerReadySignalsSubmitted||
    !window.proof.nativeReadyWaitsSupported)
  return Result::RefusedPreflight;
 if(!source.valid()||!source.currentPrePresentQualified||
    !source.currentGpuOrderedQueued||source.currentPresented||
    !converter.matchesNative(source.device,source.queue)||
    source.generation!=window.generation||
    source.epoch!=window.epoch||
    source.newSerial!=window.serial||
    window.sharing.device!=static_cast<std::uint64_t>(
       reinterpret_cast<std::uintptr_t>(source.device))||
    window.sharing.producerFamily!=source.family||
    !ldgf_c03_exact_ticket::equalIdentity(submission.ticket,window.captured)||
    submission.producerQueue!=nativeHandle(source.queue)||
    !window.proof.matchesSubmissionSync(submission.flags)||
    !ldgf_asteria_v2::validateSubmission(
         [&](){ auto s=submission; s.leaseContext=&owner;
                s.retain=&ldgf_asteria_v2::CallbackLease::retain;
                s.release=&ldgf_asteria_v2::CallbackLease::release;
                return s; }()))
  return Result::WrongSourceIdentity;
 if(!exactConsumer(consumer,window))return Result::WrongExactConsumer;
 // Query the PINNED Layer's actual exact-V2 consumer export while this
 // original BeforePresent is open. A device-first V1 or cached V2
 // observation cannot authorize GPU queue-family handoff.
 ConsumerExact freshConsumer{};freshConsumer.ticket=window.captured;
 if(queryExactConsumer(&freshConsumer)!=ldgf_asteria_v2::Ok||
    !exactConsumer(freshConsumer,window)||
    freshConsumer.graphicsFamily!=consumer.graphicsFamily||
    freshConsumer.asyncComputeFamily!=consumer.asyncComputeFamily||
    freshConsumer.flags!=consumer.flags)
   return Result::WrongExactConsumer;
 VkImage depth{},motion{};
 VkSemaphore graphics{},interpolation{};
 if(!converter.queuedCloneHandles(slot,source,depth,motion,graphics,interpolation)||
    !depth||!motion||!graphics||!interpolation||
    submission.depthImage!=nativeHandle(depth)||
    submission.motionImage!=nativeHandle(motion)||
    window.graphicsReadySemaphore!=nativeHandle(graphics)||
    window.interpolationReadySemaphore!=nativeHandle(interpolation)||
    window.proof.graphicsReadySemaphore!=nativeHandle(graphics)||
    window.proof.interpolationReadySemaphore!=nativeHandle(interpolation))
   return Result::WrongProducerHandles;
 // Provider itself re-queries the authoritative exact native ticket and
 // requires the real Layer retain callback before reporting success.
 if(!layer.submit(submission,owner,window.proof)){
   if(owner.retained.load(std::memory_order_acquire)!=0u){
     converter.quarantineAcceptedQueuedClone(slot,source);
     layer.quarantineNativeHandshake();
     return Result::SourceRejectedAfterRetain;
   }
   return Result::SourceRejected;
 }
 const auto quarantine=[&](){
   converter.quarantineAcceptedQueuedClone(slot,source);
   layer.quarantineNativeHandshake();
 };
 // No previously cached ticket authorizes Arm after a time-of-check/use
 // window. The real Layer independently checks that the SAME Acquire is
 // still alive at the Arm call; if either check fails, nothing is freed.
 Ticket fresh{};
 if(!layer.query(window.captured.generation,window.captured.frame,
                 window.captured.width,window.captured.height,fresh)||
    !ldgf_c03_exact_ticket::equalIdentity(fresh,window.captured)){
   quarantine();return Result::AcquireExpiredAfterSubmit;
 }
 ReadyWaits waits{};waits.ticket=fresh;
 waits.graphicsReadySemaphore=nativeHandle(graphics);
 waits.interpolationReadySemaphore=nativeHandle(interpolation);
 if(arm(&waits)!=ldgf_asteria_v2::Ok){
   quarantine();return Result::NativeArmRejected;
 }
 auto after=window;
 after.realLayerSourceLeaseRetained=
   owner.retained.load(std::memory_order_acquire)==1u;
 if(ldgf_c03_layer_ready_window::assess(after)!=
       ldgf_c03_layer_ready_window::Decision::CandidateOnly||
    !converter.attachAcceptedQueuedPresenter(slot,source,owner)){
   quarantine();return Result::LeaseAttachFailed;
 }
 return Result::NativeLeaseArmed;
}
} // namespace ldgf_c03_native_ready
