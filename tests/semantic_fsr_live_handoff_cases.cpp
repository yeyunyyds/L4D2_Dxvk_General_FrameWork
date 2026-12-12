// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_live_handoff.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
using namespace ldgf_live_handoff;
static Frame frame(uint64_t serial,uint64_t gen=1){
 Frame x{};
 x.generation=gen;x.sourceSerial=serial;
 x.producerUid=serial*137;x.nativeDevice=400;
 x.width=1920;x.height=1200;
 x.sceneColor=0x100+serial;
 x.depth=0x200+serial;
 x.motion=0x300+serial;
 x.gpuInputsReady=true;x.exactFrameProven=true;
 return x;
}
static ldgf_fsr_gate::Evidence proof(){
 ldgf_fsr_gate::Evidence e{};
 e.nativeWorldPhase=e.displayCorrectColor=e.preHudBoundary=true;
 e.dynamicObjectMotion=e.calibratedCamera=e.generatedPixels=true;
 e.nativePresentTicket=e.nativeQueueLease=e.framePacing=true;
 e.userDisplayOptIn=e.resetLifetime=e.fullImageCompositor=true;
 return e;
}
static NativeTicket ticket(uint64_t frameId){
 NativeTicket t{};t.swapchain=100;t.generation=1;
 t.frame=frameId;t.acquireSequence=frameId*3;
 t.imageIndex=uint32_t(frameId%3);return t;
}
int main(){
 {Scheduler s;std::uint32_t slot{};
  assert(s.begin(frame(1),slot)==Result::Warmup);
  assert(slot==UINT32_MAX);
  assert(s.begin(frame(3),slot)==Result::Warmup);
  assert(s.begin(frame(4),slot)==Result::Accepted&&slot==0);
  assert(s.begin(frame(4),slot)==Result::OutOfOrder);
  assert(s.state(0)==State::Recording);
  assert(!s.submit(0,0,8));
  assert(s.submit(0,500,8));
  assert(!s.completed(0,7)); // producer GPU fence isn't complete
  Output out{};
  assert(s.handoff(0,ticket(4),proof(),15,out)==Result::NotReady);
  assert(s.completed(0,8));
  auto denied=proof();denied.preHudBoundary=false;
  assert(s.handoff(0,ticket(4),denied,15,out)==Result::Unauthorized);
  assert(out.privateImage==0);
  auto stale=ticket(4);stale.generation=2;
  assert(s.handoff(0,stale,proof(),15,out)==Result::Stale);
  assert(s.handoff(0,ticket(4),proof(),15,out)==Result::Accepted);
  assert(out.privateImage==500&&out.presenterRetireValue==15);
  assert(!s.retire(out,14)); // independent *presenter* timeline
  auto forged=out;forged.ticket.acquireSequence++;
  assert(!s.retire(forged,15));
  assert(s.retire(out,15));
  assert(s.state(0)==State::Free);
  assert(!s.retire(out,99));
  assert(s.reset(2));
  assert(s.begin(frame(1,2),slot)==Result::Warmup);
  assert(s.begin(frame(2,2),slot)==Result::Accepted&&slot==0);
 }
 {Scheduler s;uint32_t slot{};
  assert(s.begin(frame(1),slot)==Result::Warmup);
  for(uint64_t n=2;n<=4;++n){
   assert(s.begin(frame(n),slot)==Result::Accepted);
   assert(slot==n-2);
   assert(s.submit(slot,500+n,10+n));
   assert(s.completed(slot,10+n));
  }
  assert(s.begin(frame(5),slot)==Result::Full);
  assert(slot==UINT32_MAX);
  assert(!s.reset(2)); // cannot reuse GPU owners still marked Ready
  assert(s.quarantined());
  assert(s.begin(frame(6),slot)==Result::Quarantined);
  assert(s.statistics().quarantined==3);
 }
 {Scheduler s;uint32_t slot{};
  assert(s.begin(frame(1),slot)==Result::Warmup);
  assert(s.begin(frame(2),slot)==Result::Accepted);
  assert(s.submit(slot,800,8));
  assert(!s.reset(2)); // in-flight GPU operation unknown
  assert(s.quarantined());
  assert(!s.completed(slot,100));
  assert(!s.reset(3));
 }
 {Scheduler s;uint32_t slot{};
  assert(s.begin(frame(1),slot)==Result::Warmup);
  assert(s.begin(frame(3),slot)==Result::Warmup);
  Frame bad=frame(4);bad.depth=bad.sceneColor;
  assert(s.begin(bad,slot)==Result::Invalid);
  Frame newDevice=frame(4);newDevice.nativeDevice++;
  assert(s.begin(newDevice,slot)==Result::Invalid);
  assert(s.begin(frame(4),slot)==Result::Accepted);
  auto counter=s.statistics();
  assert(counter.warmups==2&&counter.submitted==1);
 }
 std::puts("LDGF_LIVE_HANDOFF_PASS continuous_slots=3 gpu_fence=1 presenter_retire_fence=1 no_early_reuse=1 reset_quarantine=1 dynamic_present_gate=1 serial_gap_reset=1");
 return 0;
}
