// SPDX-License-Identifier: MIT
#pragma once
// C03 exact Layer Acquire identity proof candidate, independent of Host
// heuristics and native FFX frame admission. No Submit permission follows
// from a matching ticket: content, queue ordering and a live Present window
// remain separately required.
#include "fsr_asteria_v2_ticket.h"
#include <cstdint>
namespace ldgf_c03_exact_ticket {
using Ticket=ldgf_asteria_v2::Ticket;
inline bool equalIdentity(const Ticket& a,const Ticket& b)noexcept{
 return a.size==b.size&&a.version==b.version&&
  a.registration==b.registration&&a.device==b.device&&
  a.swapchain==b.swapchain&&a.generation==b.generation&&
  a.frame==b.frame&&a.width==b.width&&a.height==b.height&&
  a.imageIndex==b.imageIndex&&a.reserved==b.reserved&&
  a.acquireId==b.acquireId;
}
inline bool verifyExactRequery(const Ticket& discovery,
                                const Ticket& exact,
                                std::uint64_t registration,
                                std::uint64_t device)noexcept{
 ldgf_live_handoff::NativeTicket first{},second{};
 return discovery.swapchain&&equalIdentity(discovery,exact)&&
  ldgf_asteria_v2::validateTicket(
   discovery,registration,device,discovery.swapchain,
   discovery.generation,discovery.frame,discovery.width,discovery.height,first)&&
  ldgf_asteria_v2::validateTicket(
   exact,registration,device,discovery.swapchain,
   discovery.generation,discovery.frame,discovery.width,discovery.height,second)&&
  first.valid()&&second.valid();
}
struct Source {
 std::uint32_t generation=0,epoch=0,stageUid=0,presentUid=0;
 std::uint64_t serial=0;
 bool sourcePresentConfirmed=false,exactlyRequeried=false;
 Ticket ticket{};
};
enum class Decision:std::uint8_t {
 Missing,WrongSourceScope,WrongSourceOrder,SourceGap,
 UnverifiedTicket,WrongLayerScope,WrongLayerFrame,EvidenceOnly
};
// Compare an already-returned previous source to the current source
// WHILE the latter's own BeforePresent callback is executing.
inline Decision assess(const Source& previous,const Source& current,
                       std::uint32_t currentBeforePresentUid)noexcept{
 if(!previous.generation||!current.generation||!previous.epoch||
    !current.epoch||!previous.serial||!current.serial||
    !previous.stageUid||!previous.presentUid||!current.stageUid||
    !currentBeforePresentUid)return Decision::Missing;
 if(previous.generation!=current.generation||
    previous.epoch!=current.epoch)return Decision::WrongSourceScope;
 if(!previous.sourcePresentConfirmed||current.sourcePresentConfirmed||
    current.presentUid!=0||
    previous.stageUid>=previous.presentUid||
    previous.presentUid>=currentBeforePresentUid||
    previous.stageUid>=current.stageUid||
    current.stageUid>=currentBeforePresentUid||
    previous.serial>=current.serial)return Decision::WrongSourceOrder;
 if(current.serial-previous.serial!=1u)return Decision::SourceGap;
 if(!previous.exactlyRequeried||!current.exactlyRequeried)
   return Decision::UnverifiedTicket;
 const auto& a=previous.ticket;
 const auto& z=current.ticket;
 ldgf_live_handoff::NativeTicket ap{},zp{};
 if(!ldgf_asteria_v2::validateTicket(a,a.registration,a.device,
      a.swapchain,a.generation,a.frame,a.width,a.height,ap)||
    !ldgf_asteria_v2::validateTicket(z,z.registration,z.device,
      z.swapchain,z.generation,z.frame,z.width,z.height,zp))
   return Decision::UnverifiedTicket;
 if(a.registration!=z.registration||a.device!=z.device||
    a.swapchain!=z.swapchain||a.generation!=z.generation||
    a.width!=z.width||a.height!=z.height)return Decision::WrongLayerScope;
 // A reuse of the same Acquire or frame must never reauthorize a later
 // F7 serial. Require consecutive frames, but allow swapchain images to
 // alternate or repeat depending on the number of images.
 if(!a.frame||z.frame!=a.frame+1u||z.acquireId<=a.acquireId)
   return Decision::WrongLayerFrame;
 return Decision::EvidenceOnly;
}
} // namespace ldgf_c03_exact_ticket
