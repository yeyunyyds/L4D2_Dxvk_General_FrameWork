// SPDX-License-Identifier: MIT
// An injected fake Vulkan-layer function table verifies callback ownership;
// it is NOT a simulated real generated Present.
#include "../tools/host_extension/fsr_asteria_v2_provider.h"
#include <cassert>
#include <cstdio>
using namespace ldgf_asteria_v2;
namespace {
uint64_t reg=0;uint32_t registered=0,submitted=0,unregistered=0;
bool acquired=false,failAfterRetain=false;
Submission accepted{};
int32_t registerMock(const Registration* r,uint64_t* out){
 if(!r||!out||r->version!=1||r->size!=16||r->maxLiveLeases!=3)return -1;
 reg=42;*out=reg;++registered;return Ok;
}
int32_t unregisterMock(uint64_t id){
 if(id!=reg)return -1;
 ++unregistered;reg=0;return Ok;
}
int32_t queryMock(uint64_t registration,uint64_t device,
                  uint64_t swapchain,Ticket* result){
 if(!acquired||!result||registration!=42||device!=11||swapchain!=22)
  return -2;
 *result={};
 result->registration=42;result->device=11;result->swapchain=22;
 result->generation=1;result->frame=2;result->width=1920;
 result->height=1200;result->imageIndex=1;result->acquireId=100;
 return Ok;
}
int32_t submitMock(const Submission* s){
 if(!s||!validateSubmission(*s))return -1;
 accepted=*s;++submitted;
 s->retain(s->leaseContext);
 if(failAfterRetain)return -4; // ambiguous native lifetime
 return Ok;
}
SourceProof approved(){
 SourceProof p{};
 p.trueWorldPhase=p.gameCorrectToneMap=p.verifiedPreHudBoundary=true;
 p.uiOverlayFromSameFrame=p.dynamicMotionCertified=true;
 p.sceneDepthMatchesFrame=p.nativeCameraCalibrated=true;
 p.producerGpuFenceCompleted=p.queueOwnershipResolved=true;
 p.nativeAcquireAuthenticated=p.realLeaseLifetime=p.explicitUserOptIn=true;
 assert(p.qualified());return p;
}
Submission make(Ticket t){
 Submission x{};x.ticket=t;
 x.depthImage=101;x.motionImage=102;
 x.hudlessImage=103;x.uiImage=104;x.producerQueue=999;
 x.depthFormat=FormatR32;x.motionFormat=FormatRG32;
 x.hudlessFormat=x.uiFormat=FormatRGBA8;
 x.imageLayout=LayoutShaderReadOnly;x.motionSource=1;
 x.flags=DepthScene|HudAbsent|GpuCompleted|UiPremultiplied;
 x.frameTimeMs=16.67f;x.nearPlane=.1f;x.farPlane=1000.f;
 x.verticalFov=1.2f;x.metersPerUnit=.0254f;
 return x;
}
}
int main(){
 Functions funcs{registerMock,unregisterMock,queryMock,submitMock};
 Provider provider(funcs);
 Ticket t{};
 assert(provider.registerProvider(11,22));
 assert(!provider.registerProvider(11,22));
 assert(!provider.query(1,2,1920,1200,t));
 acquired=true;
 assert(!provider.query(1,3,1920,1200,t)); // wrong source frame
 assert(!provider.query(1,2,1280,720,t));  // wrong viewport
 assert(provider.query(1,2,1920,1200,t));
 CallbackLease lease{};
 assert(!provider.submit(make(t),lease,SourceProof{}));
 bool SourceProof::*required[]{
  &SourceProof::trueWorldPhase,&SourceProof::gameCorrectToneMap,
  &SourceProof::verifiedPreHudBoundary,&SourceProof::uiOverlayFromSameFrame,
  &SourceProof::dynamicMotionCertified,&SourceProof::sceneDepthMatchesFrame,
  &SourceProof::nativeCameraCalibrated,&SourceProof::producerGpuFenceCompleted,
  &SourceProof::queueOwnershipResolved,&SourceProof::nativeAcquireAuthenticated,
  &SourceProof::realLeaseLifetime,&SourceProof::explicitUserOptIn};
 for(auto member:required){
  auto missing=approved();missing.*member=false;
  assert(!missing.qualified());
  assert(!provider.submit(make(t),lease,missing));
 }
 auto stale=make(t);stale.ticket.acquireId++;
 assert(!provider.submit(stale,lease,approved()));
 assert(provider.outstandingLeases()==0);
 assert(provider.submit(make(t),lease,approved()));
 assert(lease.retained.load()==1&&lease.released.load()==0);
 assert(lease.pending());
 assert(provider.outstandingLeases()==1);
 assert(!provider.submit(make(t),lease,approved()));  // no owner reuse
 assert(!provider.unregisterWhenSafe());
 accepted.release(accepted.leaseContext); // authentic layer release callback
 assert(lease.complete());
 assert(provider.outstandingLeases()==0);
 assert(provider.unregisterWhenSafe());
 assert(registered==1&&unregistered==1&&submitted==1);
 // In a failed submit after retain, ownership becomes ambiguous and
 // the provider must be quarantined, never auto freed.
 Provider unsafe(funcs);
 assert(unsafe.registerProvider(11,22));
 assert(unsafe.query(1,2,1920,1200,t));
 CallbackLease orphan{};
 failAfterRetain=true;
 assert(!unsafe.submit(make(t),orphan,approved()));
 assert(unsafe.poisoned()&&orphan.pending());
 assert(unsafe.outstandingLeases()==1);
 assert(!unsafe.unregisterWhenSafe());
 accepted.release(accepted.leaseContext); // runtime may finish later
 assert(orphan.complete()); // but quarantine is irreversible
 assert(unsafe.outstandingLeases()==0);
 assert(unsafe.poisoned());
 std::puts("LDGF_ASTERIA_V2_PROVIDER_PASS real_acquire_required=1 stale_acquire_requery=1 denied_missing_proof=12 callbacks=1 async_release=1 ambiguous_submit_quarantine=1 no_generated_present=1");
 return 0;
}
