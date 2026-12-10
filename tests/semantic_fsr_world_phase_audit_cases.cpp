// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_world_phase_audit.h"
#include <cassert>
using namespace ldgf_world_phase_audit;
using namespace ldgf_bridge;
static FrameEnvelope packet(uint32_t kind,uint64_t sequence,uint64_t frame=71,
                            uint64_t producer=9,uint32_t producerGen=4,
                            uint64_t view=12,uint32_t width=640,uint32_t height=360){
 FrameEnvelope e{};
 e.kind=kind;e.sequence=sequence;e.frame=frame;e.producer=producer;
 e.generation=producerGen;e.view=view;e.width=width;e.height=height;
 return e;
}
static void good(Gate& g){
 g.camera(2,12,640,360,11);
 assert(g.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
 assert(g.observe(packet(FrameWorldDepth,103),13)==Observation::AcceptedDepth);
 assert(g.observe(packet(FrameBeforeHud,105),14)==Observation::AcceptedBeforeHud);
 assert(g.beforePresent(900));
 auto p=g.afterPresent(900,true);
 assert(p.transportOrdered&&p.hostGeneration==2&&p.cameraView==12);
 assert(p.producer==9&&p.producerGeneration==4&&p.frame==71);
 assert(p.presentUid==900&&p.width==640&&p.height==360);
 assert(!p.producerAuthenticated&&!p.worldRenderVerified);
 assert(!p.colorGpuOwned&&!p.depthGpuOwned&&!p.sdkDispatch);
 assert(g.completed()==1u);
}
int main(){
 Gate g;good(g);
 // A new camera gets fresh transport UIDs; producer sequences/frame stay
 // strictly increasing. Camera generation need not match producer gen.
 g.camera(2,13,640,360,21);
 assert(g.observe(packet(FrameMain,106,72,9,4,13),22)==Observation::AcceptedMain);
 assert(g.observe(packet(FrameWorldDepth,107,72,9,4,13),23)==Observation::AcceptedDepth);
 assert(g.observe(packet(FrameBeforeHud,108,72,9,4,13),24)==Observation::AcceptedBeforeHud);
 assert(g.beforePresent(901));
 assert(g.afterPresent(901,true).transportOrdered);
 assert(g.completed()==2u);
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameWorldDepth,101),12)==Observation::Rejected);
  assert(!x.beforePresent(1));
  assert(!x.afterPresent(1,true).transportOrdered);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameBeforeHud,102),13)==Observation::Rejected);
  assert(!x.beforePresent(2));
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102,71,77),13)==Observation::Rejected);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102,70),13)==Observation::Rejected);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102,71,9,4,12,800),13)==Observation::Rejected);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,101),13)==Observation::Rejected);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102),12)==Observation::Rejected);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102),13)==Observation::AcceptedDepth);
  assert(!x.beforePresent(400)); // missing BeforeHUD must not arm GPU work
  assert(!x.afterPresent(400,true).transportOrdered);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102),13)==Observation::AcceptedDepth);
  assert(x.observe(packet(FrameBeforeHud,103),14)==Observation::AcceptedBeforeHud);
  assert(x.beforePresent(400));
  assert(!x.afterPresent(401,true).transportOrdered);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameWorldDepth,102),13)==Observation::AcceptedDepth);
  assert(x.observe(packet(FrameBeforeHud,103),14)==Observation::AcceptedBeforeHud);
  assert(x.beforePresent(400));
  assert(!x.afterPresent(400,false).transportOrdered);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  x.camera(2,12,640,360,15); // intervening camera invalidates partial frame
  assert(x.observe(packet(FrameWorldDepth,102),16)==Observation::Rejected);
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  assert(x.observe(packet(FrameMain,101),12)==Observation::AcceptedMain);
  assert(x.observe(packet(FrameInvalidate,102),13)==Observation::Invalidated);
  assert(!x.beforePresent(400));
 }
 {
  Gate x;x.camera(2,12,640,360,11);
  auto hint=packet(FrameObservedView,123);
  hint.flags=1;
  assert(x.observe(hint,12)==Observation::Ignored);
  assert(x.observe(packet(FrameMain,101),13)==Observation::AcceptedMain);
 }
 {
  Gate x;good(x);
  x.camera(2,12,640,360,30);
  assert(x.observe(packet(FrameMain,101),31)==Observation::Rejected);
  x.reset(); // only a controlled Reset can rebase producer generation/UID
  x.camera(3,12,640,360,1);
  assert(x.observe(packet(FrameMain,1,1),2)==Observation::AcceptedMain);
 }
}
