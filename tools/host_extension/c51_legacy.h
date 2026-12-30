// SPDX-License-Identifier: MIT
#pragma once
#include "../core/frame.h"
#include "fsr_asteria_v2_ticket.h"
#include <windows.h>
namespace c51_legacy {
using namespace ldgf::core;
using Ticket=ldgf_asteria_v2::Ticket;
inline Target target(const Ticket& t)noexcept{
 return {t.registration,t.device,t.swapchain,t.generation,t.frame,t.acquireId,t.imageIndex,t.width,t.height};
}
struct Exports {
 using Query=uint32_t(WINAPI*)(const Ticket*,uint32_t);
 Query reader=nullptr;
 bool ready=false;
 void bind(HMODULE m)noexcept{
  reader=reinterpret_cast<Query>(GetProcAddress(m,"LDGFC50PrivateReader"));
  ready=GetProcAddress(m,"AsteriaArmFrameInputReadyV1")!=nullptr;
 }
};
// Stack-only adapter, invoked synchronously within the observed BeforePresent.
struct Borrow {
 const Exports& api;
 const Ticket& ticket;
 static Reader resolve(void* opaque,const Target& t,unsigned family)noexcept{
  auto& self=*static_cast<Borrow*>(opaque);
  if(!self.api.reader||!t.matches(target(self.ticket)))return {};
  auto i=self.api.reader(&self.ticket,family);
  if(i<3||i==UINT32_MAX)return {};
  return {family,i,true};
 }
 Backend backend()noexcept{return {Path::Legacy,this,api.reader?resolve:nullptr};}
};
}
