// SPDX-License-Identifier: MIT
#pragma once
#include "../../tools/host_extension/fsr_c03_exact_ticket_contract.h"
// A private output may target a later WSI image. Its source ticket never
// becomes a submission credential. Owners and final GPU fences stay external.
namespace c35 {
using Ticket=ldgf_asteria_v2::Ticket;
inline bool valid(const Ticket& t) noexcept {
 ldgf_live_handoff::NativeTicket v{};
 return ldgf_asteria_v2::validateTicket(t,t.registration,t.device,t.swapchain,
  t.generation,t.frame,t.width,t.height,v);
}
struct Output {
 Ticket source{};
 uint64_t queue=0,image=0;
 bool privateOnly=false;
};
struct Route {
 Output held{};
 Ticket target{};
 uint64_t destination=0,completion=0;
 enum class State {Open,Reserved,Submitted,Retired,Isolated} state=State::Open;
 bool reserve(const Output& old,const Ticket& acquired,const Ticket& live,
              uint64_t queue,uint64_t dst)noexcept{
  const auto& a=old.source;
  if(state!=State::Open||!old.privateOnly||!valid(a)||!valid(acquired)||
     !ldgf_c03_exact_ticket::equalIdentity(acquired,live)||
     !queue||queue!=old.queue||!dst||!old.image||old.image==dst||
     a.registration!=live.registration||a.device!=live.device||
     a.swapchain!=live.swapchain||a.generation!=live.generation||
     a.width!=live.width||a.height!=live.height||
     live.frame<=a.frame||live.frame-a.frame!=1||
     live.acquireId<=a.acquireId||live.acquireId-a.acquireId!=1)return false;
  held=old;target=live;destination=dst;state=State::Reserved;return true;
 }
 bool submitted(bool ok,uint64_t fence)noexcept{
  if(state!=State::Reserved)return false;
  state=State::Isolated;
  if(!ok||!fence)return false;
  completion=fence;state=State::Submitted;return true;
 }
 bool complete(uint64_t fence,bool signaled)noexcept{
  if(state!=State::Submitted||!signaled||completion!=fence)return false;
  state=State::Retired;return true;
 }
};
}
