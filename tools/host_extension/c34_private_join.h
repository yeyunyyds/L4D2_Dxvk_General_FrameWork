// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_c03_exact_ticket_contract.h"
#include "fsr_c03_deferred_handoff.h"
namespace c34 {
using Ticket=ldgf_asteria_v2::Ticket;
struct Frame {
 std::uint32_t generation,epoch,stage,present,width,height;
 std::uint64_t serial;
 Ticket ticket;
};
inline bool sameOrigin(const Frame& a,const Frame& b)noexcept{
 ldgf_live_handoff::NativeTicket native{};
 const auto& t=a.ticket;
 return a.generation&&a.epoch&&a.serial&&a.stage&&a.present>a.stage&&
   a.generation==b.generation&&a.epoch==b.epoch&&a.serial==b.serial&&
   a.stage==b.stage&&a.present==b.present&&a.width==b.width&&a.height==b.height&&
   ldgf_asteria_v2::validateTicket(t,t.registration,t.device,t.swapchain,
      t.generation,t.frame,a.width,a.height,native)&&
   ldgf_c03_exact_ticket::equalIdentity(t,b.ticket);
}
// One extra service opportunity per existing owner, never a new lease.
// Only an exact peer may request a deferral. No wait or replay of a ticket.
struct Budget{
 bool spent=false;
 bool defer(const Frame& a,std::uint32_t generation,std::uint32_t epoch,
            std::uint64_t newest)noexcept{
  if(spent||!ldgf_c03_deferred::retainShadow(a.generation,generation,a.epoch,
        epoch,a.serial,newest,true))return false;
  spent=true;return true;
 }
};
template<class Image> bool distinct(Image depth,Image motion,Image pre,Image ui)noexcept{
 return depth&&motion&&pre&&ui&&depth!=motion&&depth!=pre&&depth!=ui&&
        motion!=pre&&motion!=ui&&pre!=ui;
}
}
