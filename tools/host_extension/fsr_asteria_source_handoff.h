// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_asteria_source_copy.h"
#include "fsr_asteria_v2_provider.h"
#include <cstring>
// One authoritative bridge between fenced F7 private source copies and
// Asteria's own native V2 FFX/Present. No LDGF-generated output is submitted.
// This function must run against the REAL Layer functions and authenticated
// source claim evidence before any generated-Present attempt is possible.
namespace ldgf_asteria_handoff {
inline std::uint64_t nativeImage(VkImage image)noexcept {
 static_assert(sizeof(VkImage)==sizeof(std::uint64_t),
               "Asteria source handoff requires native x64 VkImage handle");
 std::uint64_t token{};
 std::memcpy(&token,&image,sizeof(token));return token;
}
inline bool submit(ldgf_asteria_copy::Lease& gpu,
                   ldgf_asteria_v2::Provider& provider,
                   ldgf_asteria_v2::Submission submission,
                   ldgf_asteria_v2::CallbackLease& owner,
                   const ldgf_asteria_v2::SourceProof& proof)noexcept{
 // Matching Vulkan queue-family creation mode is required for
 // the exact PRIVATE images. This does not prove queue submission
 // ordering, actual consumer fence or game-world input provenance.
 if(gpu.stage()!=ldgf_asteria_copy::Stage::Ready||
    !gpu.nativeQueueTopologyBound()||
    !gpu.gpuCopyFenceVerified()||
    !gpu.depthImage()||!gpu.motionImage()||
    submission.ticket.generation!=gpu.generation()||
    submission.depthImage!=nativeImage(gpu.depthImage())||
    submission.motionImage!=nativeImage(gpu.motionImage())||
    submission.depthImage==submission.motionImage||
    submission.imageLayout!=ldgf_asteria_v2::LayoutShaderReadOnly||
    !proof.qualified())
   return false;
 // The Layer must first retain the owner. If it fails after a retain,
 // GPU resources enter quarantine: no code is allowed to reclaim them.
 if(!provider.submit(submission,owner,proof)){
  if(owner.retained.load(std::memory_order_acquire)!=0u)
   gpu.quarantine();
  return false;
 }
 if(!gpu.leaseToPresenter(owner)){
  gpu.quarantine();return false;
 }
 return true;
}
inline bool retire(ldgf_asteria_copy::Lease& gpu,
                   const ldgf_asteria_v2::CallbackLease& receipt)noexcept {
 if(!gpu.releasedByPresenter(receipt))return false;
 return gpu.retire();
}
// GPU-QUEUED path only. Keep the Provider registered after callback
// release until the real final read VkFence completes for the exact
// owned images. Only this successful path clears the native GPU reader.
// The legacy retire() above is not sufficient for a queued source.
inline bool retireQueued(ldgf_asteria_copy::Lease& gpu,
                         ldgf_asteria_v2::Provider& layer,
                         ldgf_asteria_v2::CallbackLease& receipt)noexcept {
 if(!receipt.nativeGpuReaderPending.load(std::memory_order_acquire)||
    !gpu.releasedByPresenter(receipt)||!gpu.retire())
   return false;
 return layer.confirmNativeGpuRetired(receipt);
}
} // namespace ldgf_asteria_handoff
