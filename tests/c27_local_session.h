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
 // Private WSI test only. Real resources, synthetic camera and content.
 struct Payload {
  VkImage image[4]{};
  VkDeviceMemory memory[4]{};
  VkSemaphore signals[2]{};
  VkBuffer buffer{};
  VkDeviceMemory readback{};
  unsigned retained=0,released=0;
  std::shared_ptr<const asteria_fg_runtime::FrameInputs> consumed;
 };
 bool begin(uint32_t image,VkQueue queue,Payload& p){
  using namespace ldgf_asteria_v2;
  Submission in{};
  in.ticket=last;
  in.depthImage=asteria_vk::Bits(p.image[0]);
  in.motionImage=asteria_vk::Bits(p.image[1]);
  in.hudlessImage=asteria_vk::Bits(p.image[2]);
  in.uiImage=asteria_vk::Bits(p.image[3]);
  in.producerQueue=asteria_vk::Bits(queue);
  in.depthFormat=FormatR32;in.motionFormat=FormatRG32;
  in.hudlessFormat=in.uiFormat=FormatRGBA8;
  in.imageLayout=LayoutShaderReadOnly;
  in.motionSource=1;in.flags=DepthScene|GpuOrdered|HudAbsent;
  in.frameTimeMs=16.f;in.nearPlane=.1f;in.farPlane=1000.f;
  in.verticalFov=1.2f;in.metersPerUnit=.0254f;
  in.leaseContext=&p;
  in.retain=[](void* c){++static_cast<Payload*>(c)->retained;};
  in.release=[](void* c){++static_cast<Payload*>(c)->released;};
  const auto send=[](const Submission& value){
   AsteriaFrameInputSubmissionV2 api{};
   static_assert(sizeof(api)==sizeof(value));
   std::memcpy(&api,&value,sizeof(api));
   return bridge::Submit(api);
  };
  ReadyWaits w{};w.ticket=last;
  w.graphicsReadySemaphore=asteria_vk::Bits(p.signals[0]);
  w.interpolationReadySemaphore=asteria_vk::Bits(p.signals[1]);
  AsteriaFrameInputReadyWaitsV1 waits{};
  static_assert(sizeof(waits)==sizeof(w));
  std::memcpy(&waits,&w,sizeof(w));
  if(bridge::ArmNativeReady(waits)!=ASTERIA_FG_INPUT_UNAVAILABLE)return false;
  if(cameraFieldsValid(in)||send(in)!=ASTERIA_FG_INPUT_INVALID_ARGUMENT)return false;
  in.right[0]=in.up[1]=in.forward[2]=1.f;
  in.motionScale[0]=in.motionScale[1]=1.f;
  auto invalid=in;invalid.forward[1]=1.f;
  if(cameraFieldsValid(invalid)||send(invalid)!=ASTERIA_FG_INPUT_INVALID_ARGUMENT)return false;
  invalid=in;++invalid.ticket.acquireId;
  if(send(invalid)!=ASTERIA_FG_INPUT_STALE_TICKET||p.retained||p.released)return false;
  if(!cameraFieldsValid(in)||!validateSubmission(in)||send(in)!=0||
     send(in)!=ASTERIA_FG_INPUT_BUSY||p.retained!=1||p.released)return false;
  auto staleWait=waits;++staleWait.ticket.acquire_id;
  if(bridge::ArmNativeReady(staleWait)!=ASTERIA_FG_INPUT_STALE_TICKET||
     bridge::ArmNativeReady(waits)!=0||bridge::ArmNativeReady(waits)!=ASTERIA_FG_INPUT_BUSY)return false;
  session->BeginPresent(image);
  Ticket stale{};
  if(reader.queryExact(device,stale))return false;
  p.consumed=session->Acquire(last.frame);
  if(!p.consumed||!p.consumed->nativeGpuV2||!p.consumed->readyWaitsArmed||
     p.consumed->graphicsReadySemaphore!=w.graphicsReadySemaphore||
     p.consumed->interpolationReadySemaphore!=w.interpolationReadySemaphore||
     !asteria_fg_runtime::ValidFrameInputs(*p.consumed,device,last.frame,last.width,last.height))return false;
  ++checked;
  return !reader.queryExact(device,stale)&&!p.released;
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
