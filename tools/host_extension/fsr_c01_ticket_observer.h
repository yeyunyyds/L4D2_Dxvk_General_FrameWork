// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include "c51_legacy.h"
#include "fsr_asteria_v2_provider.h"
#include "fsr_c03_exact_ticket_contract.h"
#include "fsr_c03_consumer_family_gate.h"

namespace ldgf_c01 {
// Optional observer for a research process with the sole pinned Layer.
// Never loads a Layer, dispatches FFX or submits a frame. The native API
// issues the registration and can refuse it if another provider is active.
struct TicketObserver {
 HMODULE module{};
 c51_legacy::Exports legacy{};
 ldgf_asteria_v2::UnregisterFn unregisterProvider{};
 ldgf_asteria_v2::QueryFn queryTicket{};
 ldgf_asteria_v2::QueryConsumerFn queryConsumerFn{};
 ldgf_asteria_v2::QueryConsumerExactFn queryConsumerExactFn{};
 uint64_t registration{};
 // The real Asteria Layer allows ONE provider registration per process.
 // After an exact native V2 handoff, only Provider may unregister; this
 // observer remains a read-only borrower of the same registration.
 bool nativeProviderOwnsRegistration=false;
 bool attempted=false;
 bool quarantined=false;
 const char* reason="unobserved";

 // The V1 observer owns a process registration and module pin only.
 // It stores no acquired image, ticket, device or GPU work.
 bool keepForIdleReset(bool field,bool idle)const noexcept {
  return field&&idle&&module&&registration&&queryTicket&&unregisterProvider&&
         !quarantined&&!nativeProviderOwnsRegistration;
 }
 bool connect() noexcept {
  if(quarantined)return false;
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
  queryConsumerFn=reinterpret_cast<ldgf_asteria_v2::QueryConsumerFn>(
    GetProcAddress(loaded,"AsteriaQueryFrameInputConsumerV1"));
  queryConsumerExactFn=reinterpret_cast<ldgf_asteria_v2::QueryConsumerExactFn>(
    GetProcAddress(loaded,"AsteriaQueryFrameInputConsumerExactV2"));
  if(!reg||!unregisterProvider||!queryTicket||
     !GetProcAddress(loaded,"AsteriaSubmitFrameInputsV2")){
   reason="layer_exports_missing";FreeLibrary(loaded);return false;
  }
  ldgf_asteria_v2::Registration settings{};
  uint64_t id{};
  if(reg(&settings,&id)!=ldgf_asteria_v2::Ok||!id){
   reason="registration_refused";FreeLibrary(loaded);return false;
  }
  legacy.bind(loaded);module=loaded;registration=id;return true;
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
 // Discover the sole Layer ticket, then independently requery by its
 // exact swapchain. The second query must still return every immutable
 // acquisition field, including image index and acquire sequence.
 // Both queries run before the Host source Present has returned.
 bool queryExact(uint64_t device,ldgf_asteria_v2::Ticket& out)noexcept{
  out={};
  ldgf_asteria_v2::Ticket discovery{},exact{};
  if(!query(device,0,discovery))return false;
  if(!query(device,discovery.swapchain,exact))return false;
  if(!ldgf_c03_exact_ticket::verifyExactRequery(
       discovery,exact,registration,device)){
   reason="native_acquire_changed_during_exact_requery";
   return false;
  }
  out=exact;reason="observed_exact";
  return true;
 }
 // Require a genuinely acquired native Layer ticket AND an exact
 // swapchain-scoped V2 export before describing the queue topology as
 // applicable to THIS source. There is deliberately no V1 fallback:
 // multiple swapchains on one VkDevice may use different queues.
 bool queryConsumerExact(const ldgf_asteria_v2::Ticket& ticket,
                         ldgf_c03_consumer_family::Observation& out)noexcept{
  out={};
  if(!ticket.device||!connect())return false;
  ldgf_live_handoff::NativeTicket native{};
  if(!ldgf_asteria_v2::validateTicket(
       ticket,registration,ticket.device,ticket.swapchain,
       ticket.generation,ticket.frame,ticket.width,ticket.height,native)){
   reason="consumer_exact_invalid_source_ticket";return false;
  }
  if(!queryConsumerExactFn){
   reason="consumer_exact_export_missing";return false;
  }
  ldgf_asteria_v2::ConsumerExact c{};c.ticket=ticket;
  if(queryConsumerExactFn(&c)!=ldgf_asteria_v2::Ok){
   reason="consumer_exact_query_refused";return false;
  }
  if(c.size!=sizeof(c)||c.version!=2||
     !ldgf_c03_exact_ticket::equalIdentity(ticket,c.ticket)){
   reason="consumer_exact_ticket_changed";return false;
  }
  const ldgf_c03_consumer_family::Observation checked{
   sizeof(ldgf_asteria_v2::Consumer),1,c.ticket.device,
   c.graphicsFamily,c.asyncComputeFamily,c.flags,c.reserved,true};
  if(checked.reserved||checked.graphics==UINT32_MAX||
     (checked.flags&~ldgf_c03_consumer_family::AsyncEnabled)||
     ((checked.flags&ldgf_c03_consumer_family::AsyncEnabled)&&
       checked.asyncCompute==UINT32_MAX)){
   reason="consumer_exact_invalid_family";return false;
  }
  out=checked;reason="consumer_exact_acquire_observed";return true;
 }
 // Query the actual loaded Layer's device-scoped graphics/async
 // queue families. No synthetic fallback and no implied ownership
 // transfer; a different native swapchain may share this device.
 bool queryConsumer(uint64_t device,
                    ldgf_c03_consumer_family::Observation& out)noexcept{
  out={};
  if(!device||!connect())return false;
  if(!queryConsumerFn){reason="consumer_export_missing";return false;}
  ldgf_asteria_v2::Consumer c{};c.device=device;
  if(queryConsumerFn(&c)!=ldgf_asteria_v2::Ok){
   reason="consumer_query_refused";return false;
  }
  const ldgf_c03_consumer_family::Observation observed{
   c.size,c.version,c.device,c.graphicsFamily,c.asyncComputeFamily,
   c.flags,c.reserved,true};
  // The Layer returns device-wide data. We cannot silently apply
  // queue-family 0 to a source belonging to a different VkDevice.
  if(observed.size!=sizeof(c)||observed.version!=1||
     observed.device!=device||observed.reserved||
     observed.graphics==UINT32_MAX||
     ((observed.flags&ldgf_c03_consumer_family::AsyncEnabled)&&
       observed.asyncCompute==UINT32_MAX)||
     (observed.flags&~ldgf_c03_consumer_family::AsyncEnabled)){
   reason="consumer_invalid";return false;
  }
  out=observed;reason="consumer_observed";return true;
 }
 // Export the actual loaded Layer's V2 function table without another
 // Register call. Missing exports yield an intentionally incomplete table.
 ldgf_asteria_v2::Functions nativeFunctions()const noexcept{
  if(quarantined||!module||!registration)return {};
  return {
   reinterpret_cast<ldgf_asteria_v2::RegisterFn>(
     GetProcAddress(module,"AsteriaRegisterFrameInputProviderV1")),
   unregisterProvider,queryTicket,
   reinterpret_cast<ldgf_asteria_v2::SubmitFn>(
     GetProcAddress(module,"AsteriaSubmitFrameInputsV2"))
  };
 }
 // Transfer registration ownership only if the prospective Provider
 // independently re-queries the SAME authoritative native Acquire.
 // Do not fabricate a second native registration or lose the module pin.
 bool attachNativeProvider(ldgf_asteria_v2::Provider& provider,
                           const ldgf_asteria_v2::Ticket& exact)noexcept{
  if(nativeProviderOwnsRegistration||!module||!registration||
     !exact.registration||exact.registration!=registration||
     !queryConsumerExactFn||!nativeFunctions().complete())
   return false;
  // An explicit exact-consumer query is required; device-only V1 is
  // insufficient and may describe a DIFFERENT native swapchain.
  ldgf_c03_consumer_family::Observation family{};
  if(!queryConsumerExact(exact,family))return false;
  if(!provider.adoptObservedRegistration(registration,exact.device,
                                         exact.swapchain,exact))
   return false;
  nativeProviderOwnsRegistration=true;return true;
 }
 // Native Provider is sole unregister owner; never close its DLL while
 // CPU retain callbacks or native GPU readers might still be executing.
 bool closeWithNativeProvider(ldgf_asteria_v2::Provider& provider)noexcept{
  if(!nativeProviderOwnsRegistration||!module||!registration||
     provider.registration()!=registration)return false;
  if(quarantined)return false;
  if(!provider.unregisterWhenSafe()){
   quarantined=true;
   reason="native_provider_pending_lease_or_gpu_reader";
   return false;
  }
  FreeLibrary(module);
  *this=TicketObserver{};
  reason="native_provider_closed";
  return true;
 }
 void close() noexcept {
  if(quarantined)return;
  if(nativeProviderOwnsRegistration){
   reason="native_provider_is_sole_unregister_owner";
   return; // Critical: never unregister/FreeLibrary behind V2 callbacks.
  }
  if(!registration)return;
  if(!module||!unregisterProvider||unregisterProvider(registration)!=ldgf_asteria_v2::Ok){
   // Keep the module pinned but never reuse the ambiguous ID.
   quarantined=true;reason="unregister_uncertain";return;
  }
  FreeLibrary(module);
  *this=TicketObserver{};
  reason="observer_closed";
 }
};
} // namespace ldgf_c01
