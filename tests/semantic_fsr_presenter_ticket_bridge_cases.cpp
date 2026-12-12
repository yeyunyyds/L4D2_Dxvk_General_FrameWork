// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_presenter_ticket_bridge.h"
#include <cassert>
#include <cstdio>
using namespace ldgf_fsr_present_bridge;
using namespace ldgf_live_handoff;
static ldgf_fsr_gate::Evidence approved(){
 ldgf_fsr_gate::Evidence x{};
 x.nativeWorldPhase=x.displayCorrectColor=x.preHudBoundary=true;
 x.dynamicObjectMotion=x.calibratedCamera=x.generatedPixels=true;
 x.nativePresentTicket=x.nativeQueueLease=x.framePacing=true;
 x.userDisplayOptIn=x.resetLifetime=x.fullImageCompositor=true;
 return x;
}
int main(){
 LdbFgFrameInputsV1 inputs{};
 inputs.flags=LDB_FG_INPUT_COLOR|LDB_FG_INPUT_DEPTH|
   LDB_FG_INPUT_CAMERA_MOTION|LDB_FG_INPUT_MOTION_IMAGE|
   LDB_FG_INPUT_GPU_READY|LDB_FG_INPUT_PRESENT_TICKET;
 inputs.width=1920;inputs.height=1200;
 inputs.colorFormat=1;inputs.depthFormat=2;inputs.motionFormat=3;
 inputs.color=0x100;inputs.depth=0x200;inputs.motion=0x300;
 inputs.readySemaphore=0x777;inputs.readyValue=4;
 inputs.ticket.generation=1;inputs.ticket.frameId=2;
 inputs.ticket.swapchain=0x800;
 inputs.ticket.imageIndex=1;inputs.ticket.acquireSequence=11;
 inputs.frameTimeMs=16.66f;inputs.cameraNear=.1f;
 inputs.cameraFar=1000.f;inputs.cameraVerticalFov=1.f;
 inputs.metersPerUnit=.0254f;
 assert(qualifyingSourceInputs(inputs));
 NativeTicket converted{};
 assert(nativeTicket(inputs.ticket,converted));
 assert(converted.frame==2&&converted.swapchain==0x800&&
        converted.acquireSequence==11);
 auto fake=inputs;
 fake.flags&=~LDB_FG_INPUT_PRESENT_TICKET;
 assert(!qualifyingSourceInputs(fake));
 fake=inputs;fake.ticket.swapchain=0;
 assert(!qualifyingSourceInputs(fake));
 fake=inputs;fake.readySemaphore=0;
 assert(!qualifyingSourceInputs(fake));
 fake=inputs;fake.motion=fake.color;
 assert(!qualifyingSourceInputs(fake));
 fake=inputs;fake.ticket.reserved=1;
 assert(!qualifyingSourceInputs(fake));
 Scheduler scheduler;uint32_t slot=UINT32_MAX;
 Frame first{};first.generation=1;first.sourceSerial=1;
 first.nativeDevice=9;first.producerUid=31;first.width=1920;first.height=1200;
 first.sceneColor=11;first.depth=12;first.motion=13;first.gpuInputsReady=true;
 assert(scheduler.begin(first,slot)==Result::Warmup);
 auto next=first;next.sourceSerial=2;next.producerUid=32;
 assert(scheduler.begin(next,slot)==Result::Accepted);
 assert(scheduler.submit(slot,0xabc,6));
 assert(scheduler.completed(slot,6));
 Output lease{};
 auto bad=inputs.ticket;bad.acquireSequence=0;
 assert(handoff(scheduler,slot,bad,approved(),10,lease)==Result::Stale);
 auto blocked=approved();blocked.preHudBoundary=false;
 assert(handoff(scheduler,slot,inputs.ticket,blocked,10,lease)==Result::Unauthorized);
 assert(handoff(scheduler,slot,inputs.ticket,approved(),10,lease)==Result::Accepted);
 assert(lease.ticket.acquireSequence==11&&lease.presenterRetireValue==10);
 assert(!scheduler.retire(lease,9));
 assert(scheduler.retire(lease,10));
 std::puts("LDGF_PRESENTER_TICKET_BRIDGE_PASS native_ticket=1 forged_rejected=1 missing_ui_rejected=1 independent_present_retire=1");
 return 0;
}
