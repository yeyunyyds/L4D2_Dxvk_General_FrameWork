// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_c03_exact_ticket_contract.h"
#include "fsr_asteria_v2_ticket.h"
// Scope: by-value evidence inside the owning BeforePresent callback only.
// This code neither borrows surfaces nor certifies UI content or readiness.
namespace c27_join {
using Ticket=ldgf_asteria_v2::Ticket;
struct Key {
 std::uint32_t generation=0,epoch=0,stage=0,candidate=0,before=0,width=0,height=0,format=0;
 std::uint64_t serial=0;
};
struct Shadow {Key key{};bool sealed=false;};
template<class R>inline Shadow replay(const R& r)noexcept{
 return {{r.generation,r.epoch,r.stageUid,r.candidateUid,r.presentUid,r.width,r.height,r.format,r.serial},
         r.d3d9ShadowDrawsActuallyIssued&&!r.originalPresentSucceeded&&r.originalDraws!=0&&
         r.originalDraws==r.blackDraws&&r.originalDraws==r.whiteDraws&&
         r.originalHash==r.blackHash&&r.originalHash==r.whiteHash};
}
enum class Status:unsigned {Missing=0,Closed,SourceMismatch,AcquireMismatch,NoReplay,ReplayMismatch,NoCamera,Aligned};
inline bool matches(const Key& a,const Key& b)noexcept{
 return a.generation==b.generation&&a.epoch==b.epoch&&a.stage==b.stage&&
  a.serial==b.serial&&a.before==b.before&&a.width==b.width&&a.height==b.height;
}
inline Status assess(const Key& depth,const Key& color,const Shadow& replay,
                     const Ticket& held,const Ticket& observed,const Ticket& live,
                     bool open,bool camera)noexcept{
 if(!open)return Status::Closed;
 if(!depth.generation||!depth.epoch||!depth.serial||!depth.stage||!color.format||
    !color.candidate||!depth.before||!depth.width||!depth.height)return Status::Missing;
 if(!matches(depth,color)||color.candidate<=depth.stage||color.candidate>=depth.before)
  return Status::SourceMismatch;
 ldgf_live_handoff::NativeTicket checked{};
 if(!ldgf_asteria_v2::validateTicket(held,held.registration,held.device,held.swapchain,
      held.generation,held.frame,depth.width,depth.height,checked)||
    !ldgf_c03_exact_ticket::equalIdentity(held,observed)||
    !ldgf_c03_exact_ticket::equalIdentity(held,live))return Status::AcquireMismatch;
 if(!replay.sealed)return Status::NoReplay;
 if(!matches(color,replay.key)||color.candidate!=replay.key.candidate||
    color.format!=replay.key.format)return Status::ReplayMismatch;
 return camera?Status::Aligned:Status::NoCamera;
}
// Only for independently supplied color images with the same exact ticket.
// Does not change flags or infer that a replay is an authentic HUD.
inline bool bindColors(ldgf_asteria_v2::Submission& out,const Ticket& owner,
                       std::uint64_t scene,std::uint64_t ui,std::uint32_t format)noexcept{
 using namespace ldgf_asteria_v2;
 ldgf_live_handoff::NativeTicket checked{};
 if(!validateTicket(owner,owner.registration,owner.device,owner.swapchain,owner.generation,
      owner.frame,owner.width,owner.height,checked)||
    !ldgf_c03_exact_ticket::equalIdentity(owner,out.ticket)||
    !out.depthImage||!out.motionImage||out.depthImage==out.motionImage||
    !scene||!ui||scene==ui||scene==out.depthImage||scene==out.motionImage||
    ui==out.depthImage||ui==out.motionImage||(format!=FormatRGBA8&&format!=FormatBGRA8)||
    out.hudlessImage||out.uiImage||out.hudlessFormat||out.uiFormat||(out.flags&NoUiResources))return false;
 out.hudlessImage=scene;out.uiImage=ui;out.hudlessFormat=format;out.uiFormat=FormatRGBA8;
 return true;
}
}
