// SPDX-License-Identifier: MIT
// Separate x64 ABI target. Never load the C50 bootstrap or claim a Vulkan Layer.
#define LDB_BUILD_PLUGIN
#include "session.h"
#include "../core/idle_pair.h"
#include "idle_clock.h"
namespace {
ldgf::hev2::Session session;
BOOL WINAPI start(const LDBHostV2* host){
 if(!session.start(host))return FALSE;
 auto module=GetModuleHandleW(L"d3d9vk_x64.dll");
 if(module&&session.gpu)session.stats.requested=session.negotiation.begin(
  reinterpret_cast<LdbHev2RequestDeviceFn>(GetProcAddress(module,"LdbHev2RequestDeviceV2")),
  reinterpret_cast<LdbHev2QueryDeviceFn>(GetProcAddress(module,"LdbHev2QueryDeviceV2")));
 return TRUE;
}
void WINAPI receive(const LDBMessageV2* m){session.message(m);}
#ifdef LDGF_HEV2_TEST
// Test owner keeps the dedicated RT alive through FIFO disarm.
ldgf::core::IdlePair once70;
ldgf::core::IdlePlan plan70{};
void* surface70{};
using Check72=bool (*)(void*,uint64_t,uint64_t,uint64_t);
Check72 check72{};
void* idle70(void*,void* device,uint64_t present,uint32_t ordinal){
 if(ldgf::hev2::idleNs()>=plan70.expires){once70.cancel();check72=nullptr;return nullptr;}
 if(check72){
  auto callback=check72;check72=nullptr;
  if(!device||ordinal!=1||session.stats.lastPresent!=present||
     !callback(device,plan70.b.generation,plan70.b.serial,plan70.render)||
     !once70.prove(plan70.b.generation,plan70.b.serial,ldgf::hev2::idleNs())){
   once70.cancel();return nullptr;
  }
 }
 if(!device||!once70.take(session.stats.generation==plan70.b.generation?session.id:0,
                            present,ordinal,ldgf::hev2::idleNs()))return nullptr;
 return surface70;
}
void* readySurface{};
uint64_t readyPresent{};
decltype(LDBPresentCallV2::updateWorker) publishReady{};
#endif
void WINAPI observe(const LDBEventV2* e){
#ifdef LDGF_HEV2_TEST
 if(e&&(e->kind==LDB_BEFORE_PRESENT||e->kind==LDB_BEFORE_RESET||e->kind==LDB_DEVICE_DESTROY)){
  once70.cancel();surface70=nullptr;plan70={};check72=nullptr;
 }
#endif
 session.event(e);
}
void beforeNative(const LDBPresentCallV2* c){
#ifdef LDGF_HEV2_TEST
 auto invalid=session.stats.invalid;
#endif
 session.present(c);
#ifdef LDGF_HEV2_TEST
 if(plan70.present){
  const auto p=plan70;plan70.present=0;
  if(!c||c->size<sizeof(*c)||!session.routed||invalid!=session.stats.invalid||
     c->swapchain||!c->scheduleContext||!c->scheduleIdle||!c->presentOnce||
     c->deviceId!=p.device||c->presentId!=p.present||p.render!=session.stats.frame||
     (check72?!session.attempt.follows(p.a):!session.attempt.follows(p.b))||
     !once70.reserve(p,ldgf::hev2::idleNs(),check72!=nullptr))return;
  auto result=c->presentOnce(c->context);
  if(once70.afterNative(c->deviceId,session.stats.generation,session.stats.frame,c->presentId,result==S_OK)&&
     !c->scheduleIdle(c->scheduleContext,1,idle70,nullptr))once70.cancel();
  return;
 }
 auto item=readySurface;readySurface=nullptr;
 if(item&&invalid==session.stats.invalid&&session.routed&&c&&c->size>=sizeof(*c)&&
    c->presentId==readyPresent&&c->scheduleWorker&&c->scheduleContext&&!c->swapchain)
  if(c->scheduleWorker(c->scheduleContext,10,&item,1))publishReady=c->updateWorker;
#endif
}
}
extern "C" __declspec(dllexport) BOOL WINAPI LDBHostExtensionGetApiV2(uint32_t v,LDBPluginV2* out){
 if(!out||v!=LDB_ABI_V2||out->version!=v||out->size<sizeof(*out))return FALSE;
 *out={sizeof(*out),LDB_ABI_V2,ldgf::hev2::owner,
   LDB_CAP_LIFECYCLE|LDB_CAP_ORDERED,LDB_CAP_GPU_QUERY|LDB_CAP_PRESENT_ONCE|LDB_CAP_EXCHANGE
#ifdef LDGF_HEV2_TEST
   |LDB_CAP_TELEMETRY
#endif
   ,
   LDB_LIFECYCLE_MASK
#ifdef LDGF_HEV2_TEST_DRAW
   |LDB_FIFO_DRAW_MASK
#endif
   ,start,observe,receive,beforeNative};
 return TRUE;
}
#ifdef LDGF_HEV2_TEST
extern "C" __declspec(dllexport) BOOL WINAPI Prepare70(const ldgf::core::IdlePlan* p,void* rt,Check72 probe){
 if(!p||!rt||plan70.present||readySurface)return FALSE;
 once70.cancel();plan70=*p;surface70=rt;check72=probe;return TRUE;
}
// Only used by the isolated producer after arming, before unloading the test DLL.
extern "C" __declspec(dllexport) BOOL WINAPI Update52(uint64_t present,uint64_t revision,void* image){
 return publishReady&&image&&publishReady(present,revision,&image,1);
}
extern "C" __declspec(dllexport) void WINAPI Timing54(uint64_t* values){
 auto& t=session.timing;using S=ldgf::hev2::HostTiming::Sample;
 values[0]=t.total;values[1]=t.invalid;values[2]=t.failed;
 values[3]=t.percentile(50,&S::interval);values[4]=t.percentile(99,&S::interval);
 values[5]=t.percentile(99,&S::callback);values[6]=t.percentile(99,&S::native);
}
// Test driver retains the immutable RT through disarm. No borrowed Host pointer retained.
extern "C" __declspec(dllexport) void WINAPI Prepare52(IDirect3DSurface9* surface,uint64_t present){
 readySurface=surface;readyPresent=present;
}
extern "C" __declspec(dllexport) void WINAPI Bound55(ldgf::hev2::BoundRead read){
 session.bound=read;
}
extern "C" __declspec(dllexport) void WINAPI Subscribe51(uint64_t publisher,unsigned topic,ldgf::hev2::Session::Borrow reader){
 session.producer=publisher;session.topic=topic;session.consume=reader;
}
extern "C" __declspec(dllexport) void WINAPI Inspect51(ldgf::hev2::Stats* s){*s=session.stats;}
#endif
