// SPDX-License-Identifier: MIT
// Pure mock Layer ABI: NEVER a real game, GPU fence, or FSR3 Present.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_asteria_v2_provider.h"
#include <cassert>
#include <cstdint>
#include <memory>
#include <thread>
using namespace ldgf_asteria_v2;
namespace {
int32_t reg(const Registration* c,std::uint64_t* id){
 if(!c||c->size!=16||!id)return -1;
 *id=55;return 0;
}
int32_t unreg(std::uint64_t id){return id==55?0:-1;}
int32_t query(std::uint64_t id,std::uint64_t dev,std::uint64_t swap,Ticket* t){
 if(id!=55||dev!=11||swap!=22||!t)return -2;
 *t={};t->registration=id;t->device=dev;t->swapchain=swap;
 t->generation=7;t->frame=8;t->width=160;t->height=90;
 t->imageIndex=1;t->acquireId=111;return 0;
}
int32_t goodSubmit(const Submission* s){
 if(!s||!validateSubmission(*s))return -1;
 s->retain(s->leaseContext);return 0;
}
int32_t badSubmit(const Submission* s){
 if(!s||!validateSubmission(*s))return -1;
 s->retain(s->leaseContext);
 s->release(s->leaseContext);
 s->release(s->leaseContext); // Deliberately violates Layer contract.
 return 0;
}
SourceProof fullSyntheticProof(){
 SourceProof p{};
 p.trueWorldPhase=p.gameCorrectToneMap=p.verifiedPreHudBoundary=true;
 p.uiOverlayFromSameFrame=p.dynamicMotionCertified=true;
 p.sceneDepthMatchesFrame=p.nativeCameraCalibrated=true;
 p.producerGpuFenceCompleted=p.queueOwnershipResolved=true;
 p.nativeAcquireAuthenticated=p.realLeaseLifetime=p.explicitUserOptIn=true;
 return p;
}
Submission sample(const Ticket& t){
 Submission s{};s.ticket=t;
 s.depthImage=101;s.motionImage=102;s.hudlessImage=103;s.uiImage=104;
 s.producerQueue=88;
 s.depthFormat=FormatR32;s.motionFormat=FormatRG32;
 s.hudlessFormat=FormatRGBA8;s.uiFormat=FormatRGBA8;
 s.imageLayout=LayoutShaderReadOnly;s.motionSource=1;
 s.flags=DepthScene|HudAbsent|GpuCompleted;
 s.frameTimeMs=16.66f;s.nearPlane=0.1f;s.farPlane=2048.f;
 s.verticalFov=1.2f;s.metersPerUnit=0.0254f;
 return s;
}
}
int main(){
 auto outstanding=std::make_shared<std::atomic<std::uint32_t>>(0);
 auto invalid=std::make_shared<std::atomic<std::uint32_t>>(0);
 CallbackLease early{};
 early.outstanding=outstanding;early.violations=invalid;
 CallbackLease::release(&early);
 assert(outstanding->load()==0&&invalid->load()==1);
 assert(!early.complete()&&early.pending());
 // Proper retentions/release, then repeated release must not
 // underflow the global outstanding count.
 auto cleanOutstanding=std::make_shared<std::atomic<std::uint32_t>>(0);
 auto violations=std::make_shared<std::atomic<std::uint32_t>>(0);
 CallbackLease owner{};owner.outstanding=cleanOutstanding;
 owner.violations=violations;
 CallbackLease::retain(&owner);
 assert(owner.pending()&&cleanOutstanding->load()==1);
 CallbackLease::release(&owner);
 assert(owner.complete()&&!owner.pending()&&cleanOutstanding->load()==0);
 CallbackLease::release(&owner);
 assert(violations->load()==1&&cleanOutstanding->load()==0);
 assert(!owner.complete()&&owner.pending());
 // Two genuine native release callbacks racing one retained callback.
 auto raceOutstanding=std::make_shared<std::atomic<std::uint32_t>>(0);
 auto raceBad=std::make_shared<std::atomic<std::uint32_t>>(0);
 CallbackLease raced{};raced.outstanding=raceOutstanding;
 raced.violations=raceBad;
 CallbackLease::retain(&raced);
 std::thread a([&]{CallbackLease::release(&raced);});
 std::thread b([&]{CallbackLease::release(&raced);});
 a.join();b.join();
 assert(raced.retained.load()==1&&raced.released.load()==1);
 assert(raceOutstanding->load()==0&&raceBad->load()==1);
 assert(!raced.complete()&&raced.pending());
 // Race a real producer retain against a release on another thread
 // as soon as the published retain becomes observable. Outstanding must
 // have been incremented BEFORE that observation, or it could underflow.
 for(int i=0;i<128;++i){
  auto count=std::make_shared<std::atomic<std::uint32_t>>(0);
  auto badCallbacks=std::make_shared<std::atomic<std::uint32_t>>(0);
  CallbackLease parallel{};
  parallel.outstanding=count;parallel.violations=badCallbacks;
  std::thread producer([&]{CallbackLease::retain(&parallel);});
  while(parallel.retained.load(std::memory_order_acquire)==0)
   std::this_thread::yield();
  CallbackLease::release(&parallel);
  producer.join();
  assert(count->load()==0&&badCallbacks->load()==0);
  assert(parallel.complete()&&!parallel.pending());
 }
 Provider good({reg,unreg,query,goodSubmit});
 assert(good.registerProvider(11,22));
 Ticket ticket{};assert(good.query(7,8,160,90,ticket));
 auto frame=sample(ticket);
 CallbackLease valid{};
 assert(!good.submit(frame,valid,{})); // real proof missing
 assert(good.submit(frame,valid,fullSyntheticProof()));
 assert(good.outstandingLeases()==1&&!good.unregisterWhenSafe());
 CallbackLease::release(&valid);
 assert(valid.complete()&&good.outstandingLeases()==0);
 assert(good.unregisterWhenSafe());
 // Queued producer: the CPU fence has NOT completed. A real prior same-
 // queue submit and TWO real semaphore signals are mandatory evidence.
 // This is a mock Layer, not proof of actual Vulkan queue completion.
 Provider queued({reg,unreg,query,goodSubmit});
 assert(queued.registerProvider(11,22));
 Ticket queuedTicket{};assert(queued.query(7,8,160,90,queuedTicket));
 auto queuedFrame=sample(queuedTicket);
 queuedFrame.flags=DepthScene|HudAbsent|GpuOrdered;
 CallbackLease queuedOwner{};
 auto earlyProof=fullSyntheticProof();
 earlyProof.producerGpuFenceCompleted=false;
 assert(!queued.submit(queuedFrame,queuedOwner,earlyProof));
 earlyProof.producerGpuQueuedOnExactQueue=true;
 earlyProof.producerReadySignalsSubmitted=true;
 earlyProof.nativeReadyWaitsSupported=true;
 assert(!queued.submit(queuedFrame,queuedOwner,earlyProof));
 earlyProof.graphicsReadySemaphore=0x111;
 earlyProof.interpolationReadySemaphore=0x111;
 assert(!queued.submit(queuedFrame,queuedOwner,earlyProof));
 earlyProof.interpolationReadySemaphore=0x222;
 auto dual=queuedFrame;
 dual.flags|=GpuCompleted;
 assert(!queued.submit(dual,queuedOwner,earlyProof));
 auto wrong=queuedFrame;
 wrong.flags=(wrong.flags&~GpuOrdered)|GpuCompleted;
 assert(!queued.submit(wrong,queuedOwner,earlyProof));
 assert(earlyProof.gpuReadyForNativeSubmit()&&
        earlyProof.matchesSubmissionSync(queuedFrame.flags));
 assert(!earlyProof.matchesSubmissionSync(wrong.flags));
 assert(queued.submit(queuedFrame,queuedOwner,earlyProof));
 assert(queued.outstandingLeases()==1&&
        queued.pendingNativeGpuReaders()==1);
 CallbackLease::release(&queuedOwner);
 assert(queuedOwner.complete()&&queued.outstandingLeases()==0);
 // No real Vulkan last-read Fence exists in this *pure* mock test.
 // Even a released Layer callback cannot authorize unregister.
 assert(queued.pendingNativeGpuReaders()==1);
 assert(!queued.unregisterWhenSafe());
 // A *completed-fence* source must not be submitted with GPU-ordered
 // claims. Both bits at once must also fail.
 Provider completed({reg,unreg,query,goodSubmit});
 assert(completed.registerProvider(11,22));
 Ticket t2{};assert(completed.query(7,8,160,90,t2));
 auto s2=sample(t2);CallbackLease completedOwner{};
 s2.flags=DepthScene|HudAbsent|GpuOrdered;
 assert(!completed.submit(s2,completedOwner,fullSyntheticProof()));
 s2.flags|=GpuCompleted;
 assert(!completed.submit(s2,completedOwner,fullSyntheticProof()));
 s2.flags=DepthScene|HudAbsent|GpuCompleted;
 assert(completed.submit(s2,completedOwner,fullSyntheticProof()));
 CallbackLease::release(&completedOwner);
 assert(completed.unregisterWhenSafe());
 Provider bad({reg,unreg,query,badSubmit});
 assert(bad.registerProvider(11,22));
 Ticket badTicket{};assert(bad.query(7,8,160,90,badTicket));
 auto another=sample(badTicket);
 CallbackLease invalidOwner{};
 assert(!bad.submit(another,invalidOwner,fullSyntheticProof()));
 assert(bad.poisoned()&&bad.outstandingLeases()==0);
 assert(!invalidOwner.complete()&&invalidOwner.pending());
 assert(!bad.unregisterWhenSafe());
 return 0;
}
