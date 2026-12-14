// SPDX-License-Identifier: MIT
// Fail-close pure test only: no synthetic source can authorize a game FFX
// Present, even when the complete fixture is internally self-consistent.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_layer_ready_window.h"
#include <cassert>
using namespace ldgf_c03_layer_ready_window;
int main(){
 Input v{};
 assert(assess(v)==Decision::Missing);
 v.generation=7;v.epoch=5;v.serial=71;
 v.sourceStageUid=120;v.beforePresentUid=124;
 v.currentBeforePresentActive=true;v.exactLayerV2Observed=true;
 v.captured.registration=19;v.captured.device=0xA000u;
 v.captured.swapchain=0xB000u;v.captured.generation=31;
 v.captured.frame=212;v.captured.width=1280;v.captured.height=720;
 v.captured.imageIndex=1;v.captured.acquireId=411;
 v.live=v.captured;v.observedLayerGeneration=31;
 ldgf_c03_consumer_family::Observation c{};
 c.size=ldgf_c03_consumer_family::ConsumerAbiBytes;
 c.version=ldgf_c03_consumer_family::ConsumerVersion;
 c.queried=true;c.device=v.captured.device;
 c.graphics=2;c.asyncCompute=4;c.flags=ldgf_c03_consumer_family::AsyncEnabled;
 v.sharing=ldgf_c03_queue_sharing::derive(c,c.device,2,8);
 assert(v.sharing.valid()&&v.sharing.concurrent());
 assert(assess(v)==Decision::MissingActualProducerSubmit);
 v.actualPrivateCopyQueued=true;v.realLayerSourceLeaseRetained=true;
 assert(assess(v)==Decision::InvalidReadySemaphores);
 v.graphicsReadySemaphore=0x111u;v.interpolationReadySemaphore=0x222u;
 assert(assess(v)==Decision::UnverifiedWorldUiMotion);
 auto& p=v.proof;
 p.trueWorldPhase=p.gameCorrectToneMap=p.verifiedPreHudBoundary=true;
 p.uiOverlayFromSameFrame=p.dynamicMotionCertified=true;
 p.sceneDepthMatchesFrame=p.nativeCameraCalibrated=true;
 p.producerGpuFenceCompleted=p.queueOwnershipResolved=true;
 p.nativeAcquireAuthenticated=p.realLeaseLifetime=p.explicitUserOptIn=true;
 assert(assess(v)==Decision::CandidateOnly);
 // Even this is not a submit permit; the actual Layer must prove its
 // own Session still owns the exact acquired frame when the ABI runs.
 auto bad=v;bad.afterPresentUid=125;
 assert(assess(bad)==Decision::ExpiredBeforePresent);
 bad=v;bad.currentBeforePresentActive=false;
 assert(assess(bad)==Decision::ExpiredBeforePresent);
 bad=v;bad.originalPresentReturned=true;
 assert(assess(bad)==Decision::ExpiredBeforePresent);
 bad=v;bad.beforePresentUid=120;
 assert(assess(bad)==Decision::ExpiredBeforePresent);
 bad=v;bad.live.acquireId=412;
 assert(assess(bad)==Decision::AcquireChanged);
 bad=v;bad.live.frame++;
 assert(assess(bad)==Decision::AcquireChanged);
 bad=v;bad.live.imageIndex++;
 assert(assess(bad)==Decision::AcquireChanged);
 bad=v;bad.live.swapchain++;
 assert(assess(bad)==Decision::AcquireChanged);
 bad=v;bad.captured.reserved=1;
 assert(assess(bad)==Decision::InvalidLayerTicket);
 bad=v;bad.captured.acquireId=0;
 assert(assess(bad)==Decision::InvalidLayerTicket);
 bad=v;bad.observedLayerGeneration++;
 assert(assess(bad)==Decision::WrongSourceGeneration);
 bad=v;bad.sharing.device++;
 assert(assess(bad)==Decision::WrongSourceGeneration);
 bad=v;bad.sharing.decision=ldgf_c03_queue_sharing::Decision::MissingLayer;
 assert(assess(bad)==Decision::WrongConsumerQueue);
 bad=v;bad.actualPrivateCopyQueued=false;
 assert(assess(bad)==Decision::MissingActualProducerSubmit);
 bad=v;bad.realLayerSourceLeaseRetained=false;
 assert(assess(bad)==Decision::MissingActualProducerSubmit);
 bad=v;bad.graphicsReadySemaphore=bad.interpolationReadySemaphore;
 assert(assess(bad)==Decision::InvalidReadySemaphores);
 bad=v;bad.interpolationReadySemaphore=0;
 assert(assess(bad)==Decision::InvalidReadySemaphores);
 bad=v;bad.proof.dynamicMotionCertified=false;
 assert(assess(bad)==Decision::UnverifiedWorldUiMotion);
 bad=v;bad.proof.uiOverlayFromSameFrame=false;
 assert(assess(bad)==Decision::UnverifiedWorldUiMotion);
 bad=v;bad.proof.explicitUserOptIn=false;
 assert(assess(bad)==Decision::UnverifiedWorldUiMotion);
 bad=v;bad.exactLayerV2Observed=false;
 assert(assess(bad)==Decision::Missing);
 // Critical current Host reality: the converter's completed() is
 // observed in a later AfterPresent callback, so no live source window.
 Input actualLater=v;actualLater.afterPresentUid=127;
 actualLater.currentBeforePresentActive=false;
 actualLater.originalPresentReturned=true;
 actualLater.proof={};
 assert(assess(actualLater)==Decision::ExpiredBeforePresent);
 return 0;
}
