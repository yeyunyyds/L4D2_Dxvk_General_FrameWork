// SPDX-License-Identifier: MIT
#pragma once
// EXACT Host-Layer source readiness admission. Never turn an observed GPU
// fence, expired Acquire, or queued VkSemaphore into a frame-generation
// submission. A synthetic fixture can test the checks but cannot create
// the real content/scene/Layer provenance this gate demands.
#include "fsr_c03_exact_ticket_contract.h"
#include "fsr_c03_queue_sharing_plan.h"
#include "fsr_asteria_v2_provider.h"
#include <cstdint>
namespace ldgf_c03_layer_ready_window {
enum class Decision : std::uint8_t {
 Missing, WrongSourceGeneration, ExpiredBeforePresent,
 InvalidLayerTicket, AcquireChanged, WrongConsumerQueue,
 MissingActualProducerSubmit, InvalidReadySemaphores,
 UnverifiedWorldUiMotion, CandidateOnly
};
struct Input {
 std::uint32_t generation=0,epoch=0,sourceStageUid=0,beforePresentUid=0;
 std::uint32_t afterPresentUid=0,observedLayerGeneration=0;
 std::uint64_t serial=0;
 bool currentBeforePresentActive=false,originalPresentReturned=false;
 bool exactLayerV2Observed=false,actualPrivateCopyQueued=false;
 bool realLayerSourceLeaseRetained=false;
 ldgf_asteria_v2::Ticket captured{},live{};
 ldgf_c03_queue_sharing::Plan sharing{};
 std::uint64_t graphicsReadySemaphore=0,interpolationReadySemaphore=0;
 ldgf_asteria_v2::SourceProof proof{};
};
// CandidateOnly is *not* a Presenter/FFX submission permission.
// It only says the stated evidence matches a still-open Host window;
// the caller must separately use the real Layer ABI and check its result.
inline Decision assessCore(const Input& v,bool requireRetained)noexcept{
 if(!v.generation||!v.epoch||!v.serial||
    !v.sourceStageUid||!v.beforePresentUid||!v.exactLayerV2Observed)
  return Decision::Missing;
 if(v.observedLayerGeneration!=v.captured.generation ||
    v.sharing.device!=v.captured.device||
    v.sharing.producerFamily==UINT32_MAX)
  return Decision::WrongSourceGeneration;
 if(!v.currentBeforePresentActive||v.originalPresentReturned||
    v.afterPresentUid||v.beforePresentUid<=v.sourceStageUid)
  return Decision::ExpiredBeforePresent;
 ldgf_live_handoff::NativeTicket native{};
 if(!ldgf_asteria_v2::validateTicket(v.captured,
       v.captured.registration,v.captured.device,
       v.captured.swapchain,v.captured.generation,v.captured.frame,
       v.captured.width,v.captured.height,native))
  return Decision::InvalidLayerTicket;
 if(!ldgf_c03_exact_ticket::equalIdentity(v.captured,v.live))
  return Decision::AcquireChanged;
 if(!v.sharing.valid()||!v.sharing.includes(v.sharing.producerFamily))
  return Decision::WrongConsumerQueue;
 if(!v.actualPrivateCopyQueued||
    (requireRetained&&!v.realLayerSourceLeaseRetained))
  return Decision::MissingActualProducerSubmit;
 if(!v.graphicsReadySemaphore||!v.interpolationReadySemaphore||
    v.graphicsReadySemaphore==v.interpolationReadySemaphore)
  return Decision::InvalidReadySemaphores;
 if(!v.proof.qualified())return Decision::UnverifiedWorldUiMotion;
 return Decision::CandidateOnly;
}
// This is a PRE-SUBMIT candidate check. A retained callback CANNOT yet
// exist; it MUST be checked again after native Layer Submit succeeds.
// CandidateOnly from either check is never an independent FFX permit.
inline Decision assessBeforeSubmit(const Input& v)noexcept{
 if(v.realLayerSourceLeaseRetained)return Decision::MissingActualProducerSubmit;
 return assessCore(v,false);
}
inline Decision assess(const Input& v)noexcept{
 return assessCore(v,true);
}
static_assert(!ldgf_asteria_v2::SourceProof{}.qualified(),
 "Uncertified private camera/depth cannot arm FFX");
} // namespace ldgf_c03_layer_ready_window
