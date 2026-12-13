// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_mutation_hooks.h"
#include <cassert>
int main(){
 using namespace ldgf_c03_host_shadow;
 static_assert(Slots==3&&MaxTailDraws==512);
 Capture capture;
 ldgf_c03_query::Tracker query;
 query.enable();capture.bindQueryTracker(&query);
 assert(capture.idle()&&!capture.armed()&&!capture.disabled());
 ldgf_bridge::F7PreHudWitness candidate{};
 candidate.serial=1;candidate.epoch=2;
 candidate.width=128;candidate.height=96;
 candidate.format=ldgf_bridge::F7BGRA8;candidate.thread=123;
 assert(!capture.arm(nullptr,1,10,11,candidate));
 IDirect3DSurface9 *black=nullptr,*white=nullptr;
 Receipt receipt{};receipt.generation=1;receipt.epoch=2;
 receipt.serial=1;receipt.presentUid=13;
 assert(!capture.acquire(receipt,&black,&white));
 assert(!black&&!white);
 assert(!capture.releaseGpu(receipt,false));
 assert(!capture.beforePresent(nullptr,1,12,false));
 assert(!capture.afterPresent(1,13,true).serial);
 assert(!Hook::get().install(nullptr,&capture));
 // The real Host load harness deliberately passes device=(void*)1.
 // Invalid yet non-null pointers must be rejected before dereference.
 assert(!Hook::get().install(
   reinterpret_cast<IDirect3DDevice9*>(1),&capture));
 assert(!ldgf_c03_shadow_mutation::MutatorHooks::get().install(
   reinterpret_cast<IDirect3DDevice9*>(1),&capture));
 // No COM method is invoked by arm(): this fake but stable device
 // pointer probes the real native capture source gate in isolation.
 auto* fake=reinterpret_cast<IDirect3DDevice9*>(1);
 using Reason=ldgf_c03_shadow_mutation::Reason;
 for(const auto hazard:{
   Reason::Clear,Reason::StretchRect,Reason::ColorFill,
   Reason::SetRenderTarget,Reason::SetViewport,
   Reason::SetDepthStencil,Reason::QueryIssue}){
  ++candidate.serial;
  assert(capture.arm(fake,1,10,11,candidate));
  assert(capture.armed()&&capture.mutationStatus().recording);
  assert(capture.originalMutation(hazard));
  assert(!capture.armed());
  assert(!capture.beforePresent(fake,1,13,true));
 }
 assert(capture.mutationRefusals()==7);
 // The real x86 producer can restart a source epoch without the Host
 // device being Reset. Reject same-epoch replay, admit fresh serial=1.
 candidate.serial=8;candidate.epoch=2;
 assert(!capture.arm(fake,1,10,11,candidate));
 candidate.serial=1;candidate.epoch=3;
 assert(capture.arm(fake,1,10,11,candidate));
 assert(capture.originalMutation(Reason::Clear));
 assert(!capture.armed());
 assert(!capture.arm(fake,1,10,11,candidate));
 candidate.serial=2;
 assert(capture.arm(fake,1,10,11,candidate));
 assert(capture.originalMutation(Reason::Clear));
 assert(!capture.armed());
 capture.stop(false);
 assert(capture.disabled()&&!capture.armed());
 return 0;
}
