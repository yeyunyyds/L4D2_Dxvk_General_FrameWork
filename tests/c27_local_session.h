// SPDX-License-Identifier: MIT
#pragma once
// Executable-local Asteria session only. No DLL exports or SDK dispatch.
// WSI handles and image indices are real; session event delivery is manual.
#include <FrameInputBridge.h>
namespace c27_local {
namespace bridge=asteria_fg_runtime::input_bridge;
using Ticket=ldgf_asteria_v2::Ticket;
inline int32_t read(uint64_t id,uint64_t dev,uint64_t swap,Ticket* out){
 AsteriaFrameInputTicketV1 raw{};
 const auto rc=bridge::Query(id,dev,swap,raw);
 static_assert(sizeof(raw)==sizeof(Ticket));
 if(rc==ASTERIA_FG_INPUT_OK)std::memcpy(out,&raw,sizeof(raw));
 return rc;
}
struct Check {
 ldgf_c01::TicketObserver reader{};
 std::shared_ptr<asteria_fg_runtime::FrameInputSession> session;
 uint64_t device=0,swapchain=0,priorGeneration=0;
 Ticket last{};
 unsigned checked=0;
 bool open(VkDevice d,VkSwapchainKHR s,VkExtent2D size){
  AsteriaFrameInputRegistrationV1 config{sizeof(config),ASTERIA_FG_INPUT_API_V1,3,0};
  if(bridge::Register(config,reader.registration)!=ASTERIA_FG_INPUT_OK)return false;
  reader.queryTicket=&read;
  device=reinterpret_cast<uint64_t>(d);swapchain=reinterpret_cast<uint64_t>(s);
  auto provider=asteria_fg_runtime::CurrentFrameInputProvider();
  if(!provider)return false;
  session=provider->Open(device,size.width,size.height);
  if(!session)return false;
  session->BindSwapchain(swapchain);
  session->SynchronizeFrameID(1);
  last={};
  Ticket absent{};
  return !reader.queryExact(device,absent);
 }
 bool acquired(uint32_t image,unsigned ordinal){
  session->RecordAcquire(image);
  Ticket t{},wrong{};
  if(!reader.queryExact(device,t)||t.swapchain!=swapchain||t.imageIndex!=image||
     t.frame!=ordinal||t.acquireId<=last.acquireId||t.generation==priorGeneration||
     (last.generation&&t.generation!=last.generation)||
     reader.query(device,swapchain^1ull,wrong))return false;
  last=t;return true;
 }
 bool begin(uint32_t image){
  session->BeginPresent(image);
  Ticket stale{};
  if(reader.queryExact(device,stale)||session->Acquire(last.frame))return false;
  ++checked;
  return !reader.queryExact(device,stale);
 }
 bool close(){
  priorGeneration=last.generation;
  session->RetireAfterGpuIdle();
  session.reset();
  if(bridge::Unregister(reader.registration)!=ASTERIA_FG_INPUT_OK)return false;
  Ticket expired{};
  const bool refused=!reader.queryExact(device,expired);
  reader={};
  return refused;
 }
};
inline bool refusedClose(){
 ldgf_c01::TicketObserver o{};
 o.module=GetModuleHandleW(nullptr);
 o.registration=42;
 o.unregisterProvider=[](uint64_t)->int32_t{return ASTERIA_FG_INPUT_BUSY;};
 o.close();
 return o.quarantined&&o.registration==42&&!o.connect()&&!o.nativeFunctions().complete();
}
}
