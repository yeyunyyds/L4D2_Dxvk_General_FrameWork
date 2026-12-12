// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include "fsr_asteria_v2_provider.h"

namespace ldgf_c01 {
// Optional observer for a research process with the sole pinned Layer.
// Never loads a Layer, dispatches FFX or submits a frame. The native API
// issues the registration and can refuse it if another provider is active.
struct TicketObserver {
 HMODULE module{};
 ldgf_asteria_v2::UnregisterFn unregisterProvider{};
 ldgf_asteria_v2::QueryFn queryTicket{};
 uint64_t registration{};
 bool attempted=false;
 const char* reason="unobserved";

 bool connect() noexcept {
  if(registration)return true;
  if(attempted)return false;
  HMODULE loaded{};
  if(!GetModuleHandleExW(0,L"AsteriaFrameGenerationLayer64.dll",&loaded)){
   reason="layer_absent";return false;
  }
  attempted=true;
  auto reg=reinterpret_cast<ldgf_asteria_v2::RegisterFn>(
    GetProcAddress(loaded,"AsteriaRegisterFrameInputProviderV1"));
  unregisterProvider=reinterpret_cast<ldgf_asteria_v2::UnregisterFn>(
    GetProcAddress(loaded,"AsteriaUnregisterFrameInputProviderV1"));
  queryTicket=reinterpret_cast<ldgf_asteria_v2::QueryFn>(
    GetProcAddress(loaded,"AsteriaQueryFrameInputTicketV1"));
  if(!reg||!unregisterProvider||!queryTicket||
     !GetProcAddress(loaded,"AsteriaSubmitFrameInputsV2")){
   reason="layer_exports_missing";FreeLibrary(loaded);return false;
  }
  ldgf_asteria_v2::Registration settings{};
  uint64_t id{};
  if(reg(&settings,&id)!=ldgf_asteria_v2::Ok||!id){
   reason="registration_refused";FreeLibrary(loaded);return false;
  }
  module=loaded;registration=id;return true;
 }
 bool query(uint64_t device,uint64_t exactSwapchain,ldgf_asteria_v2::Ticket& out) noexcept {
  out={};
  if(!device||!connect())return false;
  ldgf_asteria_v2::Ticket actual{};
  if(queryTicket(registration,device,exactSwapchain,&actual)!=ldgf_asteria_v2::Ok){
   reason="native_query_refused";return false;
  }
  ldgf_live_handoff::NativeTicket native{};
  if(!ldgf_asteria_v2::validateTicket(actual,registration,device,
      exactSwapchain?exactSwapchain:actual.swapchain,actual.generation,
      actual.frame,actual.width,actual.height,native)){
   reason="invalid_ticket";return false;
  }
  out=actual;reason="observed";return true;
 }
 void close() noexcept {
  if(registration&&unregisterProvider(registration)==ldgf_asteria_v2::Ok){
   registration=0;FreeLibrary(module);module=nullptr;
  }
  // On ambiguous unregister retain the module reference for process lifetime.
 }
};
} // namespace ldgf_c01
