// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_integrated_gate.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
using namespace ldgf_fsr_gate;
int main(){
 Evidence e{};
 assert(missing(e)==All);
 assert(!authorized(e));
 e.nativeWorldPhase=e.displayCorrectColor=e.preHudBoundary=true;
 e.dynamicObjectMotion=e.calibratedCamera=e.generatedPixels=true;
 e.nativePresentTicket=e.nativeQueueLease=e.framePacing=true;
 e.userDisplayOptIn=e.resetLifetime=e.fullImageCompositor=true;
 assert(authorized(e));
 // Exhaustively refuse any missing single prerequisite, including
 // all semantic/HUD and swapchain/lifetime fields.
 const bool* dontTouch=nullptr;(void)dontTouch;
 for(uint32_t bit=0;bit<12;++bit){
  Evidence dropped=e;
  switch(bit){
   case 0:dropped.nativeWorldPhase=false;break;
   case 1:dropped.displayCorrectColor=false;break;
   case 2:dropped.preHudBoundary=false;break;
   case 3:dropped.dynamicObjectMotion=false;break;
   case 4:dropped.calibratedCamera=false;break;
   case 5:dropped.generatedPixels=false;break;
   case 6:dropped.nativePresentTicket=false;break;
   case 7:dropped.nativeQueueLease=false;break;
   case 8:dropped.framePacing=false;break;
   case 9:dropped.userDisplayOptIn=false;break;
   case 10:dropped.resetLifetime=false;break;
   default:dropped.fullImageCompositor=false;break;
  }
  assert(missing(dropped)==(1u<<bit));
  assert(!authorized(dropped));
 }
 // Existing F7 GPU readback / SDK success is NOT enough to authorize
 // a generated Present while world/HUD/motion remain unauthenticated.
 Evidence realPilot{};
 realPilot.generatedPixels=true;
 assert((missing(realPilot)&PreHudBoundary)!=0);
 assert((missing(realPilot)&DynamicObjectMotion)!=0);
 assert((missing(realPilot)&NativePresentTicket)!=0);
 assert(!authorized(realPilot));
 std::puts("LDGF_INTEGRATED_GATE_PASS default_refused=1 tested_each_missing=12 sdk_output_does_not_authorize_present=1");
 return 0;
}
