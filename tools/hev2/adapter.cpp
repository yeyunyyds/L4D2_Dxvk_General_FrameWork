// SPDX-License-Identifier: MIT
// Separate x64 ABI target. Never load the C50 bootstrap or claim a Vulkan Layer.
#define LDB_BUILD_PLUGIN
#include "session.h"
#include "idle_route.h"
#include "idle_clock.h"
namespace {
ldgf::hev2::Session session;
#ifdef LDGF_HEV2_TEST
const LDBGpuBufferApi* buffer114{};
bool requested114{};
#endif
BOOL WINAPI start(const LDBHostV2* host){
 if(!session.start(host))return FALSE;
#ifdef LDGF_HEV2_TEST
 if(session.gpu&&host->queryInterface)
  buffer114=static_cast<const LDBGpuBufferApi*>(host->queryInterface(LDB_GPU_BUFFER_V2,2));
#endif
 auto module=GetModuleHandleW(L"d3d9vk_x64.dll");
 if(module&&session.gpu)session.stats.requested=session.negotiation.begin(
  reinterpret_cast<LdbHev2RequestDeviceFn>(GetProcAddress(module,"LdbHev2RequestDeviceV2")),
  reinterpret_cast<LdbHev2QueryDeviceFn>(GetProcAddress(module,"LdbHev2QueryDeviceV2")));
 return TRUE;
}
#ifdef LDGF_HEV2_TEST
using Marker93=void (*)(uint64_t,uint64_t,uint64_t,bool);
Marker93 marker93{};
#endif
void WINAPI receive(const LDBMessageV2* m){
#ifdef LDGF_HEV2_TEST
 auto before=session.stats.messages;
#endif
 session.message(m);
#ifdef LDGF_HEV2_TEST
 if(!marker93||session.stats.messages==before||session.inputs.bad||
    m->channel!=ldgf_bridge::Channel||session.inputs.proposals!=1||
    session.inputs.candidate.drawKind!=3)return;
 if(m->type==ldgf_bridge::F7PreHudType||m->type==c50::postType)
  marker93(m->deviceGeneration,m->renderFrameId,session.inputs.candidate.serial,session.inputs.post);
#endif
}
ldgf::hev2::IdleRoute idleRoute;
#ifdef LDGF_HEV2_TEST
using Check72=ldgf::hev2::IdleRoute::Probe;
void* readySurface{};
uint64_t readyPresent{};
decltype(LDBPresentCallV2::updateWorker) publishReady{};
#endif
void WINAPI observe(const LDBEventV2* e){
 if(e&&(e->kind==LDB_BEFORE_PRESENT||e->kind==LDB_BEFORE_RESET||e->kind==LDB_DEVICE_DESTROY))
  idleRoute.cancel();
 session.event(e);
#ifdef LDGF_HEV2_TEST
 if(requested114&&e&&e->kind==LDB_DEVICE_CREATED&&buffer114->enable(e->device)!=S_OK)buffer114=nullptr;
#endif
}
void beforeNative(const LDBPresentCallV2* c){
#ifdef LDGF_HEV2_TEST
 auto invalid=session.stats.invalid;
#endif
 if(idleRoute.route(session,c))return;
#ifdef LDGF_HEV2_TEST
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
 return p&&!readySurface&&idleRoute.prepare(*p,rt,probe);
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
extern "C" __declspec(dllexport) void WINAPI MarkerHook93(Marker93 hook){marker93=hook;}
extern "C" __declspec(dllexport) BOOL WINAPI Motion89(uint64_t frame,unsigned id,unsigned bone,ldgf::hev2::PoseHistory::Anchor* out){
 return out&&session.pending&&session.stats.frame==frame&&!session.inputs.bad&&
  session.motion.preview(session.attempt,session.inputs.camera,id,bone,*out);
}
extern "C" __declspec(dllexport) const LDBGpuBufferApi* WINAPI Mesh114(){
 if(!buffer114||buffer114->size<sizeof(*buffer114)||buffer114->version!=2||!buffer114->enable||!buffer114->submit)return nullptr;
 requested114=true;return buffer114;
}
extern "C" __declspec(dllexport) const LDBGpuPinApi* WINAPI Pins87(){return session.pins;}
extern "C" __declspec(dllexport) void WINAPI Bound55(ldgf::hev2::BoundRead read){
 session.bound=read;
}
extern "C" __declspec(dllexport) void WINAPI Subscribe51(uint64_t publisher,unsigned topic,ldgf::hev2::Session::Borrow reader){
 session.producer=publisher;session.topic=topic;session.consume=reader;
}
extern "C" __declspec(dllexport) void WINAPI Inspect51(ldgf::hev2::Stats* s){*s=session.stats;}
#endif
