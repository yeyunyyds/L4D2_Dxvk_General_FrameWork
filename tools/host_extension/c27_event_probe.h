// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include "c27_frame_join.h"
namespace c27_event {
enum class State : unsigned {Unobserved,Pending,Complete,QueryError,AlreadyChecked};
// Only the pre/final D3D9 copy EVENT. No surface access or authorization.
// Keep the normal post-Present completion and ownership records untouched.
template<class Query>
State observe(bool& checked, Query* event,const c27_join::Key& held,
              const c27_join::Key& expected,const c27_join::Ticket& owner,
              const c27_join::Ticket& live,bool open) noexcept {
 if(!open||!event||!held.generation||!held.epoch||!held.serial||!held.stage||
    !held.format||held.candidate<=held.stage||held.before<=held.candidate||
    !c27_join::matches(held,expected)||held.candidate!=expected.candidate||
    held.format!=expected.format)return State::Unobserved;
 ldgf_live_handoff::NativeTicket t{};
 if(!ldgf_asteria_v2::validateTicket(owner,owner.registration,owner.device,
    owner.swapchain,owner.generation,owner.frame,held.width,held.height,t)||
    !ldgf_c03_exact_ticket::equalIdentity(owner,live))return State::Unobserved;
 if(checked)return State::AlreadyChecked;
 checked=true;
 BOOL done=FALSE;
 const HRESULT hr=event->GetData(&done,sizeof(done),0);
 if(hr==S_FALSE)return State::Pending;
 return hr==S_OK&&done==TRUE?State::Complete:State::QueryError;
}
}
