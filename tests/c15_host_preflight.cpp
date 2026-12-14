// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_c15_preflight.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main(){
 ldgf_c15::Input input{};
 unsigned collections=0,reports=0;
 auto collect=[&]{++collections;return input;};
 auto check=[&](const char* expected){
  ldgf_c15::inspect(true,collect,[&](const auto&,const char* reason){
   ++reports;assert(std::strcmp(expected,reason)==0);
   std::printf("origin=synthetic reason=%s native_fallback=1\n",reason);
  });
 };
 ldgf_c15::inspect(false,collect,[&](const auto&,const char*){++reports;});
 assert(!collections&&!reports);
 check("exact_acquire_missing");
 input.device=input.acquired.device=1;input.exact=true;input.acquired.acquireId=2;
 input.acquired.frame=8;input.acquired.swapchain=7;
 check("color_binding_missing");
 input.bound=true;input.color=input.acquired;input.color.acquireId++;
 check("acquire_replaced");
 input.color=input.acquired;input.generation=4;input.colorGeneration=3;
 check("color_generation");
 input.colorGeneration=4;input.uid=input.colorUid=9;input.colorEpoch=1;
 input.colorSerial=14;
 check("adjacent_f7_missing");
 input.probePair=true;input.probeGeneration=4;input.probeEpoch=1;
 input.previous=13;input.current=14;input.probeUid=8;
 check("f7_frame");
 input.probeUid=9;input.probeAcquire=2;input.probeFrame=8;input.probeChain=7;
 check("current_converter_slot_missing");
 input.slot=0;input.pairTicket=input.acquired;input.pairMatches=true;
 check("queued_depth_motion_unproven");
 input.depthInput=input.queued=true;
 check("color_completion_unknown");
 input.colorComplete=true;
 check("authenticated_inputs_and_clone_waits_missing");
}
