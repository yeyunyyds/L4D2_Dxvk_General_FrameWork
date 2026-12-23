// SPDX-License-Identifier: MIT
#pragma once
// Executable-local Asteria session only. No DLL exports or SDK dispatch.
// WSI handles and image indices are real; session event delivery is manual.
#include <FrameInputBridge.h>
#include "../tools/host_extension/c27_event_probe.h"
#include "../tools/host_extension/c27_camera.h"
#include "../tools/host_extension/c27_frame_join.h"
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
// Synthetic translated, rotated camera through the same Host path.
inline bool fixtureCamera(ldgf_asteria_v2::Submission& in){
 using namespace c27_camera;
 auto make=[&](unsigned id,float sign,float x){
  Sample s{};
  s.generation=4;s.epoch=7;s.thread=11;s.uid=id*5;s.serial=id;
  s.cameraCandidate=true;s.presented=id==1;
  s.time=Clock::time_point{}+std::chrono::milliseconds(id*16);
  s.width=in.ticket.width;s.height=in.ticket.height;
  s.worldToView={0,1,0,-4, -1,0,0,x, 0,0,1,-5, 0,0,0,1};
  const float y=2.f,z=256.f/255.f;
  float projection[]={y*s.height/s.width,0,0,0, 0,y,0,0, 0,0,sign*z,-z, 0,0,sign,0};
  for(int r=0;r<4;++r)for(int c=0;c<4;++c)for(int k=0;k<4;++k)
   s.worldToScreen[4*r+c]+=projection[4*r+k]*s.worldToView[4*k+c];
  return s;
 };
 auto a=make(1,1,2),b=make(2,1,3);
 ldgf_asteria_v2::Submission scratch{};
 auto reject=[&](const Sample& x){
  return derive(a,x,true,scratch)!=Result::Candidate&&scratch.frameTimeMs==0;
 };
 auto bad=b;bad.thread++;if(!reject(bad))return false;
 bad=b;bad.epoch++;if(!reject(bad))return false;
 bad=b;bad.serial++;if(!reject(bad))return false;
 bad=b;bad.generation++;if(!reject(bad))return false;
 bad=b;bad.time=a.time;if(!reject(bad))return false;
 bad=b;bad.time+=std::chrono::seconds(1);if(!reject(bad))return false;
 bad=b;bad.worldToView[0]=.5f;if(!reject(bad))return false;
 bad=b;bad.worldToScreen[0]=.2f;if(!reject(bad))return false;
 bad=b;bad.worldToScreen[10]=0;if(!reject(bad))return false;
 bad=b;bad.presented=true;if(!reject(bad))return false;
 if(derive(a,bad,false,scratch)!=Result::Candidate)return false;
 scratch={};scratch.ticket.width=b.width+1;scratch.ticket.height=b.height;
 if(derive(a,b,true,scratch)!=Result::Extent)return false;
 scratch={};
 if(derive(make(1,-1,2),make(2,-1,3),true,scratch)!=Result::Candidate||
    scratch.forward[2]!=-1||scratch.metersPerUnit||scratch.motionScale[0]||scratch.flags)return false;
 if(derive(a,b,true,in)!=Result::Candidate)return false;
 return in.frameTimeMs==16&&in.position[0]==3&&in.position[1]==4&&in.position[2]==5&&
   in.right[1]==1&&in.up[0]==-1&&in.forward[2]==1&&
   std::abs(in.nearPlane-1)<.001&&std::abs(in.farPlane-256)<.01&&
   std::abs(in.verticalFov-.9272952f)<.0001;
}
// The WSI ticket comes from the isolated session. Draw keys are controls.
inline bool checkJoin(const Ticket& ticket){
 using namespace c27_join;
 Key d{4,7,10,0,20,ticket.width,ticket.height,0,ticket.frame};
 auto c=d;c.candidate=15;c.format=21;
 // Controlled GetData responses only, never a game readiness claim.
 struct Query {
  HRESULT result; BOOL value; unsigned calls=0;
  HRESULT GetData(void* out,DWORD size,DWORD flags){
   ++calls;
   if(flags||size!=sizeof(BOOL))return E_INVALIDARG;
   *static_cast<BOOL*>(out)=value;return result;
  }
 };
 using State=c27_event::State;
 auto probe=[&](HRESULT hr,BOOL value,State want){
  Query q{hr,value};bool checked=false;
  auto stale=ticket;++stale.acquireId;
  auto wrong=c;++wrong.serial;
  auto read=[&](const Key& key,const Ticket& t,bool open=true){
   return c27_event::observe(checked,&q,c,key,ticket,t,open);
  };
  return read(c,stale)==State::Unobserved&&read(wrong,ticket)==State::Unobserved&&
   read(c,ticket,false)==State::Unobserved&&!checked&&!q.calls&&
   read(c,ticket)==want&&read(c,ticket)==State::AlreadyChecked&&q.calls==1;
 };
 if(!probe(S_OK,TRUE,State::Complete)||!probe(S_FALSE,TRUE,State::Pending)||
    !probe(S_OK,FALSE,State::QueryError)||!probe(E_FAIL,TRUE,State::QueryError))return false;
 Shadow replayed{c,true};
 auto check=[&](const Key& key,const Shadow& r,const Ticket& t,bool active=true,bool camera=true){
  return assess(d,key,r,ticket,t,ticket,active,camera);
 };
 if(check(c,replayed,ticket)!=Status::Aligned||check(c,replayed,ticket,false)!=Status::Closed||
    check(c,replayed,ticket,true,false)!=Status::NoCamera||
    check(c,Shadow{},ticket)!=Status::NoReplay)return false;
 auto bad=c;++bad.stage;
 if(check(bad,replayed,ticket)!=Status::SourceMismatch)return false;
 bad=c;++bad.serial;
 if(check(bad,replayed,ticket)!=Status::SourceMismatch)return false;
 bad=c;bad.candidate=c.before;
 if(check(bad,replayed,ticket)!=Status::SourceMismatch)return false;
 auto other=replayed;++other.key.candidate;
 if(check(c,other,ticket)!=Status::ReplayMismatch)return false;
 other=replayed;++other.key.format;
 if(check(c,other,ticket)!=Status::ReplayMismatch)return false;
 auto wrong=ticket;++wrong.imageIndex;
 if(check(c,replayed,wrong)!=Status::AcquireMismatch)return false;
 wrong=ticket;++wrong.registration;
 if(check(c,replayed,wrong)!=Status::AcquireMismatch)return false;
 wrong=ticket;++wrong.generation;
 return check(c,replayed,wrong)==Status::AcquireMismatch;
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
  c27_join::SignalChain chain{};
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
  const auto scene=asteria_vk::Bits(p.image[2]),ui=asteria_vk::Bits(p.image[3]);
  auto other=last;++other.acquireId;
  if(!checkJoin(last)||c27_join::bindColors(in,other,scene,ui,FormatRGBA8)||
     c27_join::bindColors(in,last,scene,in.depthImage,FormatRGBA8)||
     c27_join::bindColors(in,last,in.motionImage,ui,FormatRGBA8)||
     c27_join::bindColors(in,last,scene,scene,FormatRGBA8)||
     c27_join::bindColors(in,last,scene,ui,FormatR32)||in.uiImage||in.hudlessImage||
     !c27_join::bindColors(in,last,scene,ui,FormatRGBA8)||
     c27_join::bindColors(in,last,scene,ui,FormatRGBA8))return false;
  in.producerQueue=asteria_vk::Bits(queue);
  in.depthFormat=FormatR32;in.motionFormat=FormatRG32;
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
  ReadyWaits w{},duplicate{};
  Ticket live{};
  const c27_join::Signals actual{asteria_vk::Bits(p.signals[0]),asteria_vk::Bits(p.signals[1])};
  if(!reader.queryExact(device,live)||!p.chain.take(live,in,actual,w)||
     p.chain.take(live,in,actual,duplicate))return false;
  AsteriaFrameInputReadyWaitsV1 waits{};
  static_assert(sizeof(waits)==sizeof(w));
  std::memcpy(&waits,&w,sizeof(w));
  if(bridge::ArmNativeReady(waits)!=ASTERIA_FG_INPUT_UNAVAILABLE)return false;
  if(cameraFieldsValid(in)||send(in)!=ASTERIA_FG_INPUT_INVALID_ARGUMENT)return false;
  if(!fixtureCamera(in))return false;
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
  if(p.consumed->position[0]!=3||p.consumed->deltaMilliseconds!=16||
     p.consumed->verticalFovRadians!=in.verticalFov)return false;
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
