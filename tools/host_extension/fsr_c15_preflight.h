// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_c03_exact_ticket_contract.h"
namespace ldgf_c15 {
using Ticket=ldgf_asteria_v2::Ticket;
struct Input {
 std::uint32_t generation=0,uid=0,colorGeneration=0,colorUid=0,colorEpoch=0;
 std::uint64_t device=0,colorSerial=0;
 Ticket acquired{},color{},pairTicket{};
 bool exact=false,bound=false,probePair=false;
 std::uint32_t probeGeneration=0,probeEpoch=0,probeUid=0;
 std::uint64_t previous=0,current=0,probeAcquire=0,probeFrame=0,probeChain=0;
 std::uint32_t slot=UINT32_MAX;
 bool pairMatches=false,depthInput=false,queued=false,colorComplete=false;
};
// Diagnostic only. No provider, converter or GPU API is available here.
inline const char* firstRefusal(const Input& i)noexcept{
 if(!i.exact||!i.device||i.acquired.device!=i.device||!i.acquired.acquireId)
  return "exact_acquire_missing";
 if(!i.bound)return "color_binding_missing";
 if(!ldgf_c03_exact_ticket::equalIdentity(i.acquired,i.color))
  return "acquire_replaced";
 if(!i.generation||i.colorGeneration!=i.generation)return "color_generation";
 if(!i.uid||i.colorUid!=i.uid||!i.colorSerial||!i.colorEpoch)return "color_frame";
 if(!i.probePair)return "adjacent_f7_missing";
 if(i.probeGeneration!=i.generation||i.probeEpoch!=i.colorEpoch)
  return "f7_generation_epoch";
 if(i.probeUid!=i.uid||i.current!=i.colorSerial||!i.previous||
    i.current<=i.previous||i.current-i.previous!=1)return "f7_frame";
 if(i.probeAcquire!=i.acquired.acquireId||i.probeFrame!=i.acquired.frame||
    i.probeChain!=i.acquired.swapchain)return "acquire_replaced";
 if(i.slot==UINT32_MAX)return "current_converter_slot_missing";
 if(!ldgf_c03_exact_ticket::equalIdentity(i.pairTicket,i.acquired))
  return "acquire_replaced";
 if(!i.pairMatches)return "converter_source_mismatch";
 if(!i.depthInput||!i.queued)return "queued_depth_motion_unproven";
 if(!i.colorComplete)return "color_completion_unknown";
 return "authenticated_inputs_and_clone_waits_missing";
}
template<class Collect,class Report>
void inspect(bool enabled,Collect collect,Report report){
 if(!enabled)return;
 const Input input=collect();
 report(input,firstRefusal(input));
}
}
