#include "../../integration/host_extension/c18_launch.h"
// SPDX-License-Identifier: MIT
// LDGF standalone x86 F7/post-scene witness. No DangoMusic dependency.
// Research-only: one SHA-pinned, POST-call MinHook; zero GPU submissions.
#include <windows.h>
#include <bcrypt.h>
#include <d3d9.h>
#include <MinHook.h>
#include <atomic>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "c20_draw.h"
#include "c21_identity.h"
#include "c22_budget.h"
#include <cstring>
#include <iterator>
#if defined(LDGF_HEV2_CLIENT)
#include <host_extension_client_api.h>
static_assert(ldb_extension::Version==2 && ldb_extension::MaxPayload==16384,"HEV2 client ABI");
#else
#include "../../integration/host_extension/host_extension_client_api.h"
#endif
#include "../../integration/host_extension/diagnostic_wire.h"
#include "../../integration/host_extension/c48_stamp.h"
#include "../../integration/host_extension/f7_stage_witness.h"
#include "../../integration/host_extension/f7_camera_witness.h"
#include "f7_camera_claim.h"
#include "c18_receipt_wake.h"
#include "../../integration/host_extension/f7_prehud_witness.h"
#include "f7_alpha_blend_audit.h"
#include "../../integration/host_extension/c50_private.h"

#pragma comment(lib,"bcrypt.lib")
namespace {
constexpr char ClientSha[]="4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d";
constexpr char EngineSha[]="d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3";
constexpr uintptr_t PostCallRva=0x1d73f2,CallRva=0x1d73e5;
constexpr unsigned char CallBytes[]={
 0x8b,0x03,0x8b,0x90,0x88,0,0,0,0x57,0x8b,0xcb,0xff,0xd2
};
HMODULE g_module=nullptr;
FILE* g_log=nullptr; // Only installation worker reads/writes the log.
std::atomic<bool> g_started{false},g_hooked{false};
std::atomic<IDirect3DDevice9*> g_device{nullptr};
std::atomic<uint32_t> g_epoch{0},g_ownerThread{0};
std::atomic<uint64_t> g_calls{0},g_valid{0},g_sent{0},g_failed{0};
std::atomic<uint64_t> g_attempted{0};
std::atomic<uint32_t> g_reportCap{24}; // 0 means unlimited continuous
uint64_t g_lastSample=0; // Only accessed by render callback on one owner thread.
using DrawVerdict=ldgf_f7_draw::Verdict;
ldgf_f7_draw::Trace g_trace;

thread_local c22::Budget g_budget;
std::atomic<unsigned long long> g_fastBatches{0};
thread_local unsigned g_fastLocal=0,g_otherLocal48=0;
std::atomic<unsigned long long> g_otherBatches48{0};
std::atomic<unsigned long long> g_probes{0};
bool permitTarget(){if(!g_budget.take())return false;++g_probes;return true;}
std::atomic<bool> g_drawCensusEnabled{false};
std::atomic<bool> g_preHudWanted{false},g_preHudInstalled{false};
std::atomic<std::uint64_t> g_lastStagedSerial{0},g_lastPreHudSerial{0};
std::atomic<std::uint32_t> g_lastStagedEpoch{0};
std::atomic<std::uint64_t> g_preHudSent{0},g_preHudFailed{0};
std::atomic<bool> g_alphaAuditWanted{false};
ldgf_c03_blend_audit::Probe g_alphaAudit{}; // only render owner thread
std::uint64_t g_alphaAuditSamples=0,g_alphaAuditEligible=0;
ldgf_c18_receipt::Slot c18First,c18Failure;
ldgf_c18_receipt::Wake c18Wake;
void c18Result(const char* where,HRESULT hr,bool known,uint32_t epoch,uint64_t serial,bool ok){
 if(!ldgf_c18::launch[0])return;
 ldgf_c18_receipt::stage(c18First,c18Failure,c18Wake,{where,hr,known,epoch,serial},ok);
}
void c18Emit(ldgf_c18_receipt::Slot& slot,const char* kind){
 const auto* record=slot.pending();
 if(!record)return;
 std::fprintf(g_log,"LDGF_C18_SEND launch=%s kind=%s stage=%s returned=%u hr=%08lx epoch=%u serial=%llu attempted=%llu sent=%llu failed=%llu\n",
   ldgf_c18::launch,kind,record->stage,unsigned(record->returned),static_cast<unsigned long>(record->hr),
   record->epoch,static_cast<unsigned long long>(record->serial),static_cast<unsigned long long>(g_attempted.load()),
   static_cast<unsigned long long>(g_sent.load()),static_cast<unsigned long long>(g_failed.load()));
 std::fflush(g_log);slot.emitted();
}
int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
bool shaModule(HMODULE module,const char* expectedHash) noexcept {
 std::array<unsigned char,32> digest{};
 if(!ldgf_c18::moduleDigest(module,digest))return false;
 for(size_t n=0;n<digest.size();++n){
  const int a=hex(expectedHash[n*2]),b=hex(expectedHash[n*2+1]);
  if(a<0||b<0||digest[n]!=static_cast<unsigned char>(a*16+b))return false;
 }
 return true;
}
struct NativeEngineCamera {
 void* object=nullptr;
 uintptr_t clipGetter=0,viewGetter=0;
 bool eligible=false;
};
NativeEngineCamera g_engineCamera{};
bool executable(uintptr_t address) noexcept {
 MEMORY_BASIC_INFORMATION mb{};
 if(!address||!VirtualQuery(reinterpret_cast<void*>(address),&mb,sizeof(mb))||
    mb.State!=MEM_COMMIT||(mb.Protect&(PAGE_GUARD|PAGE_NOACCESS)))
  return false;
 const auto prot=mb.Protect&0xff;
 return prot==PAGE_EXECUTE||prot==PAGE_EXECUTE_READ||
        prot==PAGE_EXECUTE_READWRITE||prot==PAGE_EXECUTE_WRITECOPY;
}
bool read32(uintptr_t address,void* dst,SIZE_T size)noexcept {
 if(!address||!dst||!size)return false;
 SIZE_T n=0;
 return ReadProcessMemory(GetCurrentProcess(),
                          reinterpret_cast<const void*>(address),
                          dst,size,&n)&&n==size;
}
// Checks both a pinned module fingerprint and exact vtable entry identities;
// any mismatch leaves ordinary F7 Stage producer intact but camera unavailable.
bool initializeEngineCamera() noexcept {
 HMODULE eng=GetModuleHandleW(L"engine.dll");
 if(!eng||!shaModule(eng,EngineSha))return false;
 HMODULE pinned=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,
                          L"engine.dll",&pinned))return false;
 using Factory=void*(__cdecl*)(const char*,int*);
 auto create=reinterpret_cast<Factory>(GetProcAddress(pinned,"CreateInterface"));
 if(!executable(reinterpret_cast<uintptr_t>(create)))return false;
 void* iface=create("VEngineClient013",nullptr);
 uintptr_t table=0;
 if(!read32(reinterpret_cast<uintptr_t>(iface),&table,sizeof(table)))return false;
 std::array<uintptr_t,39> slots{};
 if(!read32(table,slots.data(),sizeof(slots)))return false;
 constexpr unsigned ids[]={5,26,28,37,38};
 constexpr uintptr_t rvas[]={0x60680,0x5f1a0,0x5d350,0x5d620,0x5d630};
 auto base=reinterpret_cast<uintptr_t>(pinned);
 for(unsigned i=0;i<5;++i)
  if(slots[ids[i]]!=base+rvas[i]||!executable(slots[ids[i]]))
   return false;
 g_engineCamera.object=iface;
 g_engineCamera.clipGetter=slots[37];
 g_engineCamera.viewGetter=slots[38];
 g_engineCamera.eligible=true;
 return true;
}
ldgf_bridge::F7EngineCameraWitness cameraAtF7(uint32_t epoch,
                                               uint64_t serial,
                                               uint32_t width,
                                               uint32_t height,
                                               uint32_t thread)noexcept {
 ldgf_bridge::F7EngineCameraWitness w{};
 w.epoch=epoch;w.serial=serial;w.thread=thread;
 w.width=width;w.height=height;
 if(!g_engineCamera.eligible)return w;
 using Getter=const float*(__thiscall*)(void*);
 // Functions read the engine's current matrices, but their contents
 // are merely candidates until matched against F7 geometry by Host.
 auto screen=reinterpret_cast<Getter>(g_engineCamera.clipGetter)(
     g_engineCamera.object);
 auto view=reinterpret_cast<Getter>(g_engineCamera.viewGetter)(
     g_engineCamera.object);
 if(!read32(reinterpret_cast<uintptr_t>(screen),
            w.worldToScreen,sizeof(w.worldToScreen))||
    !read32(reinterpret_cast<uintptr_t>(view),
            w.worldToView,sizeof(w.worldToView))){
  w.worldToScreen[0]=0;w={};w.epoch=epoch;w.serial=serial;w.thread=thread;
  w.width=width;w.height=height;
  w.status=ldgf_bridge::F7EngineCameraBadMatrices;return w;
 }
 w.status=ldgf_bridge::F7EngineCameraReady;
 ldgf_bridge::F7EngineCameraWitness check{};
 if(!ldgf_bridge::f7Camera(&w,sizeof(w),check)){
  w={};w.epoch=epoch;w.serial=serial;w.thread=thread;
  w.width=width;w.height=height;
  w.status=ldgf_bridge::F7EngineCameraBadMatrices;
 }
 return w;
}
bool callsiteOk(HMODULE module) noexcept {
 const auto base=reinterpret_cast<uintptr_t>(module);
 if(static_cast<uint64_t>(base)+PostCallRva+16u>0xffffffffull)return false;
 MEMORY_BASIC_INFORMATION info{};
 const auto addr=reinterpret_cast<const void*>(base+CallRva);
 if(!VirtualQuery(addr,&info,sizeof(info))||info.State!=MEM_COMMIT||
    info.AllocationBase!=module||(info.Protect&PAGE_GUARD))return false;
 const auto access=info.Protect&0xff;
 if(access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&
    access!=PAGE_EXECUTE_WRITECOPY)return false;
 unsigned char actual[sizeof(CallBytes)]{};SIZE_T got=0;
 return ReadProcessMemory(GetCurrentProcess(),addr,actual,sizeof(actual),&got)&&
        got==sizeof(actual)&&std::memcmp(actual,CallBytes,sizeof(actual))==0;
}
bool validSurfaces(IDirect3DDevice9* device,uint32_t& width,
                   uint32_t& height) noexcept {
 D3DVIEWPORT9 vp{};
 if(FAILED(device->GetViewport(&vp))||vp.X||vp.Y||
    vp.Width<64||vp.Height<64||vp.Width>4096||vp.Height>4096||
    !std::isfinite(vp.MinZ)||!std::isfinite(vp.MaxZ)||
    std::fabs(vp.MinZ)>.0001f||std::fabs(vp.MaxZ-1.f)>.0001f)
  return false;
 IDirect3DSurface9 *color=nullptr,*depth=nullptr;
 IUnknown *ci=nullptr,*di=nullptr;
 struct Cleanup {
  IDirect3DSurface9*& c;IDirect3DSurface9*& d;
  IUnknown*& ci;IUnknown*& di;
  ~Cleanup(){if(di)di->Release();if(ci)ci->Release();
             if(d)d->Release();if(c)c->Release();}
 } cleanup{color,depth,ci,di};
 D3DSURFACE_DESC cd{},dd{};
 if(FAILED(device->GetRenderTarget(0,&color))||!color||
    FAILED(device->GetDepthStencilSurface(&depth))||!depth||
    FAILED(color->GetDesc(&cd))||FAILED(depth->GetDesc(&dd))||
    cd.Width!=vp.Width||cd.Height!=vp.Height||
    dd.Width!=vp.Width||dd.Height!=vp.Height||
    cd.MultiSampleType!=dd.MultiSampleType||
    cd.MultiSampleQuality!=dd.MultiSampleQuality||
    FAILED(color->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(&ci)))||
    !ci||FAILED(depth->QueryInterface(IID_IUnknown,
                  reinterpret_cast<void**>(&di)))||!di||ci==di)
  return false;
 width=vp.Width;height=vp.Height;
 return true;
}
} // namespace

extern "C" void* g_f7_trampoline=nullptr;
extern "C" void __cdecl LDGFObserveAfterScene() noexcept;
// Detour at the instruction AFTER the F7 virtual call, not its shared vtable.
// A DangoMusic hook retains the ORIGINAL return address and can coexist.
extern "C" __declspec(naked) void __cdecl LDGFAfterSceneThunk(){
 __asm {
  pushfd
  pushad
  mov esi,esp
  sub esp,528
  and esp,-16
  fxsave [esp]
  call LDGFObserveAfterScene
  fxrstor [esp]
  mov esp,esi
  popad
  popfd
  jmp dword ptr [g_f7_trampoline]
 }
}
extern "C" void __cdecl LDGFObserveAfterScene() noexcept {
 if(!g_hooked.load(std::memory_order_acquire)||
    !ldgf_f7_camera_claim::withinLimit(
       g_attempted.load(std::memory_order_relaxed),
       g_reportCap.load(std::memory_order_relaxed)))return;
 g_calls.fetch_add(1,std::memory_order_relaxed);
 uint32_t attemptEpoch=0;uint64_t attemptSerial=0;
 bool wireAccounted=false;
 try {
  auto* d=g_device.load(std::memory_order_acquire);
  const uint32_t epoch=g_epoch.load(std::memory_order_acquire);
  if(!d||!epoch)return;
  const uint32_t now=GetCurrentThreadId();
  auto owner=g_ownerThread.load(std::memory_order_relaxed);
  if(!owner){
   uint32_t expected=0;
   g_ownerThread.compare_exchange_strong(expected,now);
   owner=g_ownerThread.load(std::memory_order_relaxed);
  }
  if(owner!=now)return;
  uint32_t width=0,height=0;
  if(!validSurfaces(d,width,height))return;
  const auto serial=g_valid.fetch_add(1,std::memory_order_relaxed)+1;
  // Close PREVIOUS stage's draw-tail evidence on same owner thread.
  // This is NOT shadow replay, and cannot grant UI Alpha authority.
  if(g_alphaAuditWanted.load(std::memory_order_acquire)){
   const auto result=g_alphaAudit.close();
   if(result.serial&&result.epoch==epoch){
    ++g_alphaAuditSamples;
    g_alphaAuditEligible+=unsigned(result.allTailDrawsEligible);
    if(g_log&&(result.serial<=4||result.serial%128u==0u))
     std::fprintf(g_log,
      "LDGF_F7_ALPHA_TAIL_AUDIT schema=1 epoch=%u serial=%llu observed_draws=%u compatible_blend_draws=%u unsafe_state_draws=%u probe_overflow=%u all_tail_blend_eligible=%u black_shadow_passes=0 white_shadow_passes=0 alpha_source_certified=0 game_present_unchanged=1\n",
      result.epoch,static_cast<unsigned long long>(result.serial),
      result.draws,result.compatible,result.unsafe,
      unsigned(result.overflow),
      unsigned(result.allTailDrawsEligible));
   }
   g_alphaAudit.invalidate();
  }
  // Legacy research: 24 reports. Continuous producer metadata is
  // uncapped while GPU/Host memory remains fixed at three slots.
  g_lastSample=serial;
  const uint64_t attempt=g_attempted.fetch_add(1,std::memory_order_relaxed);
  if(!ldgf_f7_camera_claim::withinLimit(
      attempt,g_reportCap.load(std::memory_order_relaxed)))return;
  attemptEpoch=epoch;attemptSerial=serial;
  ldgf_bridge::F7StageWitness msg{};
  msg.epoch=epoch;msg.width=width;msg.height=height;
  msg.serial=serial;msg.thread=now;
  ldb_extension::IStream* stream=nullptr;
  const auto hr=d->QueryInterface(ldb_extension::StreamGuid,
                                 reinterpret_cast<void**>(&stream));
  if(FAILED(hr)||!stream) {
   g_failed.fetch_add(1,std::memory_order_relaxed);
   c18Result(FAILED(hr)?"query_interface":"query_no_stream",hr,true,epoch,serial,false);
   return;
  }
  const auto active=stream->Activate(ldb_extension::Version);
  // Emit camera candidate before Type 8, on the exact same producer
  // thread and serial, so the Host never correlates stale observer frames.
  if(ldgf_f7_camera_claim::emit(attempt,
      g_reportCap.load(std::memory_order_relaxed),active==S_OK)){
   const auto cam=cameraAtF7(epoch,serial,width,height,now);
   // Camera failure is not permitted to suppress the core Stage witness.
   stream->Submit(ldgf_bridge::Channel,ldgf_bridge::F7EngineCameraType,
                  &cam,static_cast<uint32_t>(sizeof(cam)));
  }
  const auto result=active==S_OK?
      stream->Submit(ldgf_bridge::Channel,ldgf_bridge::F7StageType,
                     &msg,static_cast<uint32_t>(sizeof(msg))):E_FAIL;
  // Publish counters before waking the reader of this known wire result.
  if(result==S_OK)g_sent.fetch_add(1,std::memory_order_relaxed);
  else g_failed.fetch_add(1,std::memory_order_relaxed);
  wireAccounted=true;
  c18Result(active==S_OK?"type8_submit":"activate",active==S_OK?result:active,true,epoch,serial,result==S_OK);
  stream->Release();
  if(result==S_OK){
   if(g_drawCensusEnabled.load(std::memory_order_relaxed))c48_stamp::remember(msg);
   // Only a successfully transported Type8 stage may authorize Type10.
   g_lastStagedEpoch.store(epoch,std::memory_order_release);
   g_lastStagedSerial.store(serial,std::memory_order_release);
  }
 }catch(...) {
  if(!wireAccounted){
   g_failed.fetch_add(1,std::memory_order_relaxed);
   if(attemptSerial)c18Result("exception",S_OK,false,attemptEpoch,attemptSerial,false);
  }
 }
}
namespace {
// Instrument ONLY the first suspected screen-space AlphaBlend Draw* after
// the exact accepted Type8 stage. This hook adds no game draw and performs
// no GPU copy in the x86 process; Host performs its own D3D9 copy after
// seeing the ordered Type10 transport message.
using DrawPrimitiveFn=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT);
using DrawIndexedFn=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
using DrawPrimitiveUpFn=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,const void*,UINT);
using DrawIndexedUpFn=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT,UINT,
 const void*,D3DFORMAT,const void*,UINT);
DrawPrimitiveFn g_drawPrimitive=nullptr;
DrawIndexedFn g_drawIndexed=nullptr;
DrawPrimitiveUpFn g_drawUp=nullptr;
DrawIndexedUpFn g_drawIndexedUp=nullptr;
void* g_drawTargets[4]{};
thread_local bool g_preHudReentrant=false;
bool sameIdentity(IDirect3DSurface9* a,IDirect3DSurface9* b)noexcept{
 if(!a||!b)return false;
 IUnknown *left=nullptr,*right=nullptr;
 const bool ok=SUCCEEDED(a->QueryInterface(
     IID_IUnknown,reinterpret_cast<void**>(&left)))&&left&&
    SUCCEEDED(b->QueryInterface(
     IID_IUnknown,reinterpret_cast<void**>(&right)))&&right;
 const bool same=ok&&left==right;
 if(right)right->Release();
 if(left)left->Release();
 return same;
}
void observeAlphaTail(IDirect3DDevice9* d)noexcept{
 if(!g_alphaAuditWanted.load(std::memory_order_acquire)||!d)return;
 // Once the bounded 512-draw budget is exhausted, preserve the
 // fail-closed overflow signal without issuing another 9+ D3D9 RPCs.
 if(g_alphaAudit.close().draws>=ldgf_c03_blend_audit::MaxDrawsPerFrame){
  g_alphaAudit.observe({});
  return;
 }
 ldgf_c03_blend_audit::State z{};
 DWORD blend=0,src=0,dst=0,op=0,write=0;
 DWORD depth=1,stencil=1,separate=1,srgb=1;
 z.queryComplete=
   SUCCEEDED(d->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend))&&
   SUCCEEDED(d->GetRenderState(D3DRS_SRCBLEND,&src))&&
   SUCCEEDED(d->GetRenderState(D3DRS_DESTBLEND,&dst))&&
   SUCCEEDED(d->GetRenderState(D3DRS_BLENDOP,&op))&&
   SUCCEEDED(d->GetRenderState(D3DRS_COLORWRITEENABLE,&write))&&
   SUCCEEDED(d->GetRenderState(D3DRS_ZENABLE,&depth))&&
   SUCCEEDED(d->GetRenderState(D3DRS_STENCILENABLE,&stencil))&&
   SUCCEEDED(d->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,&separate))&&
   SUCCEEDED(d->GetRenderState(D3DRS_SRGBWRITEENABLE,&srgb));
 z.blend=blend!=FALSE;z.depth=depth!=D3DZB_FALSE;
 z.stencil=stencil!=FALSE;z.separateAlpha=separate!=FALSE;
 z.srgb=srgb!=FALSE;z.src=src;z.dst=dst;z.op=op;
 z.writeMask=write;
 IDirect3DSurface9 *rt=nullptr,*back=nullptr;
 if(SUCCEEDED(d->GetRenderTarget(0,&rt))&&rt&&
    SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back))&&back)
  z.sameBackbuffer=sameIdentity(rt,back);
 if(back)back->Release();
 if(rt)rt->Release();
 g_alphaAudit.observe(z);
}
std::atomic<bool> g_post50{false};
std::atomic<unsigned> g_postOk50{0},g_postMiss50{0};
struct Draw50 {
 ldgf_bridge::F7PreHudWitness proposal{};
 bool armed=false;
 HRESULT finish(IDirect3DDevice9* d,HRESULT hr)noexcept{
  if(!armed||hr!=S_OK||!d||g_preHudReentrant||GetCurrentThreadId()!=proposal.thread||
     proposal.serial!=g_lastStagedSerial.load()||proposal.epoch!=g_lastStagedEpoch.load())return hr;
  g_preHudReentrant=true;
  ldb_extension::IStream* stream=nullptr;
  bool sent=false;
  try{
   if(SUCCEEDED(d->QueryInterface(ldb_extension::StreamGuid,reinterpret_cast<void**>(&stream)))&&stream&&
      stream->Activate(ldb_extension::Version)==S_OK)
    sent=stream->Submit(ldgf_bridge::Channel,c50::postType,&proposal,sizeof(proposal))==S_OK;
  }catch(...){}
  if(stream)stream->Release();
  (sent?g_postOk50:g_postMiss50).fetch_add(1,std::memory_order_relaxed);
  g_preHudReentrant=false;
  return hr;
 }
};
void beforeScreenDraw(IDirect3DDevice9* d,std::uint32_t kind,Draw50& draw)noexcept{
 const bool census=g_drawCensusEnabled.load(std::memory_order_relaxed);
 // Saturated owner-thread budget only. Never suppress the underlying game draw.
 if(census&&g_budget.eligible&&
    g_budget.eligible>=(g_budget.serial%128==0?128u:1u)&&
    g_lastStagedSerial.load(std::memory_order_acquire)==g_budget.serial&&
    g_lastStagedEpoch.load(std::memory_order_acquire)==g_budget.epoch&&
    !g_alphaAuditWanted.load(std::memory_order_acquire)){
  if(++g_fastLocal==256){g_fastLocal=0;g_fastBatches.fetch_add(1,std::memory_order_relaxed);}
  return;
 }
 // Non-owner draws can never pass the original admission predicate.
 // Batch their counters per thread without taking a shared atomic per call.
 if(census&&g_preHudInstalled.load(std::memory_order_acquire)&&!g_preHudReentrant&&d&&
    d==g_device.load(std::memory_order_acquire)){
  const auto owner=g_ownerThread.load(std::memory_order_relaxed);
  if(owner&&GetCurrentThreadId()!=owner){
   if(++g_otherLocal48==256){g_otherLocal48=0;g_otherBatches48.fetch_add(1,std::memory_order_relaxed);}
   return;
  }
 }
 if(census&&kind>=1&&kind<=4)g_trace.calls[kind-1].fetch_add(1,std::memory_order_relaxed);
 const auto note=[&](DrawVerdict v){return g_trace.census.record(v,census);};
 if(!g_preHudInstalled.load(std::memory_order_acquire)||g_preHudReentrant||!d){
  note(DrawVerdict::not_ready); return;
 }
 if(d!=g_device.load(std::memory_order_acquire)){
  note(DrawVerdict::wrong_device); return;
 }
 if(GetCurrentThreadId()!=g_ownerThread.load(std::memory_order_relaxed)){
  note(DrawVerdict::wrong_thread); return;
 }
 const auto serial=g_lastStagedSerial.load(std::memory_order_acquire);
 const auto epoch=g_lastStagedEpoch.load(std::memory_order_acquire);
 if(!serial||!epoch){note(DrawVerdict::no_stage);return;}
 const bool bounded=census&&!g_alphaAuditWanted.load(std::memory_order_acquire);
 if(bounded&&!g_budget.open(epoch,serial)){note(DrawVerdict::budget_skip);return;}
 const bool alreadyCandidate=!bounded&&
    g_lastPreHudSerial.load(std::memory_order_relaxed)>=serial;
 g_preHudReentrant=true;
 struct Guard{~Guard(){g_preHudReentrant=false;}} guard;
 if(alreadyCandidate){
  note(DrawVerdict::already_marked);
  observeAlphaTail(d);
  return;
 }
 IDirect3DSurface9 *rt=nullptr,*back=nullptr;
 D3DVIEWPORT9 viewport{};D3DSURFACE_DESC bd{},rd{};
 DWORD blend=0,depth=1;
 try{
  // Count only the first rejection. Keep the predicate and COM query order.
  const auto verdict=note(ldgf_f7_draw::classify(d,rt,back,viewport,rd,bd,blend,depth,
     [&](IDirect3DSurface9* a,IDirect3DSurface9* b){
      // No x86 identity assertion. Only Host may validate the actual RT.
      return bounded||sameIdentity(a,b);
     },
     [](std::uint32_t fmt){return ldgf_bridge::f7DisplayColor(fmt);},bounded?&permitTarget:nullptr));
  if(census&&verdict!=DrawVerdict::budget_skip)g_trace.remember(verdict,epoch,serial,kind,blend,depth,viewport,rd,bd);
  const bool candidate=verdict==DrawVerdict::candidate;
  if(candidate){
   // A proposal cannot authorize a copy. Host seals the first valid source.
   g_lastPreHudSerial.store(serial,std::memory_order_release);
   if(g_alphaAuditWanted.load(std::memory_order_acquire)){
    g_alphaAudit.start(epoch,serial);
    observeAlphaTail(d);
   }
   ldgf_bridge::F7PreHudWitness w{};
   w.epoch=epoch;w.serial=serial;
   w.thread=GetCurrentThreadId();w.width=viewport.Width;
   w.height=viewport.Height;w.format=std::uint32_t(bd.Format);
   w.drawKind=kind;
   ldb_extension::IStream* stream=nullptr;
   const auto hr=d->QueryInterface(ldb_extension::StreamGuid,
      reinterpret_cast<void**>(&stream));
   if(SUCCEEDED(hr)&&stream){
    const auto active=stream->Activate(ldb_extension::Version);
    const auto sent=active==S_OK?stream->Submit(
      ldgf_bridge::Channel,ldgf_bridge::F7PreHudType,
      &w,static_cast<std::uint32_t>(sizeof(w))):E_FAIL;
    stream->Release();
    if(sent==S_OK){
     g_preHudSent.fetch_add(1,std::memory_order_relaxed);
     if(c50::sample(serial)&&g_post50.load(std::memory_order_relaxed)){
      draw.proposal=w;draw.armed=true;
     }
    }
    else g_preHudFailed.fetch_add(1,std::memory_order_relaxed);
   }else g_preHudFailed.fetch_add(1,std::memory_order_relaxed);
  }
 }catch(...){g_preHudFailed.fetch_add(1,std::memory_order_relaxed);}
 if(back)back->Release();
 if(rt)rt->Release();
}
HRESULT STDMETHODCALLTYPE preHudDrawPrimitive(IDirect3DDevice9* d,
 D3DPRIMITIVETYPE type,UINT first,UINT count){
 Draw50 draw;
 beforeScreenDraw(d,1,draw);
 return draw.finish(d,g_drawPrimitive?g_drawPrimitive(d,type,first,count):D3DERR_INVALIDCALL);
}
HRESULT STDMETHODCALLTYPE preHudDrawIndexed(IDirect3DDevice9* d,
 D3DPRIMITIVETYPE type,INT base,UINT min,UINT vertices,UINT start,UINT count){
 Draw50 draw;
 beforeScreenDraw(d,2,draw);
 return draw.finish(d,g_drawIndexed?
   g_drawIndexed(d,type,base,min,vertices,start,count):D3DERR_INVALIDCALL);
}
HRESULT STDMETHODCALLTYPE preHudDrawUp(IDirect3DDevice9* d,
 D3DPRIMITIVETYPE type,UINT count,const void* data,UINT stride){
 Draw50 draw;
 beforeScreenDraw(d,3,draw);
 return draw.finish(d,g_drawUp?g_drawUp(d,type,count,data,stride):D3DERR_INVALIDCALL);
}
HRESULT STDMETHODCALLTYPE preHudDrawIndexedUp(IDirect3DDevice9* d,
 D3DPRIMITIVETYPE type,UINT min,UINT vertices,UINT count,
 const void* indices,D3DFORMAT format,const void* data,UINT stride){
 Draw50 draw;
 beforeScreenDraw(d,4,draw);
 return draw.finish(d,g_drawIndexedUp?g_drawIndexedUp(
   d,type,min,vertices,count,indices,format,data,stride):D3DERR_INVALIDCALL);
}
bool installPreHudHooks(IDirect3DDevice9* d)noexcept{
 if(!d||g_preHudInstalled.load())return false;
 constexpr unsigned slots[]{81u,82u,83u,84u}; // D3D9 vtable Draw*
 const void* detours[]{
   reinterpret_cast<const void*>(&preHudDrawPrimitive),
   reinterpret_cast<const void*>(&preHudDrawIndexed),
   reinterpret_cast<const void*>(&preHudDrawUp),
   reinterpret_cast<const void*>(&preHudDrawIndexedUp)};
 void* trampoline[4]{};
 uintptr_t table=0;
 if(!read32(reinterpret_cast<uintptr_t>(d),&table,sizeof(table)))
  return false;
 for(unsigned i=0;i<4;++i){
  uintptr_t entry=0;
  if(!read32(table+slots[i]*sizeof(uintptr_t),&entry,sizeof(entry))||
     !executable(entry))return false;
  g_drawTargets[i]=reinterpret_cast<void*>(entry);
  for(unsigned j=0;j<i;++j)
   if(g_drawTargets[i]==g_drawTargets[j])return false;
 }
 unsigned created=0,enabled=0;
 for(;created<4;++created)
  if(MH_CreateHook(g_drawTargets[created],
       const_cast<void*>(detours[created]),&trampoline[created])!=MH_OK)
   break;
 if(created==4){
  g_drawPrimitive=reinterpret_cast<DrawPrimitiveFn>(trampoline[0]);
  g_drawIndexed=reinterpret_cast<DrawIndexedFn>(trampoline[1]);
  g_drawUp=reinterpret_cast<DrawPrimitiveUpFn>(trampoline[2]);
  g_drawIndexedUp=reinterpret_cast<DrawIndexedUpFn>(trampoline[3]);
  for(;enabled<4;++enabled)
   if(MH_EnableHook(g_drawTargets[enabled])!=MH_OK)break;
  if(enabled==4){
   g_preHudInstalled.store(true,std::memory_order_release);
   return true;
  }
 }
 for(unsigned i=0;i<enabled;++i)MH_DisableHook(g_drawTargets[i]);
 for(unsigned i=0;i<created;++i)MH_RemoveHook(g_drawTargets[i]);
 g_drawPrimitive=nullptr;g_drawIndexed=nullptr;
 g_drawUp=nullptr;g_drawIndexedUp=nullptr;
 return false;
}
DWORD WINAPI worker(void*) {
 HMODULE pinned=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
                         GET_MODULE_HANDLE_EX_FLAG_PIN,
    reinterpret_cast<LPCWSTR>(&LDGFAfterSceneThunk),&pinned))return 0;
 wchar_t path[32768]{};
 DWORD length=GetModuleFileNameW(g_module,path,32768);
 if(!length||length>=32768)return 0;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash)return 0;
 if(wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
             L"LDGFF7Stage.log")!=0)return 0;
 if(_wfopen_s(&g_log,path,L"w")!=0||!g_log)return 0;
 ldgf_c18::begin(g_log,g_module,"f7");
 const auto capture=ldgf_c18::f7CaptureConfig(g_module);
 g_post50.store(capture.steamMarker&&ldgf_c18::adjacentOptIn(g_module,L"LDGF-C50-DRAW.enable","C50_DRAW_WITNESS"));
 const bool continuous=capture.continuous,preHudRequested=capture.preHudRequested;
 std::fprintf(g_log,"LDGF_C19_CONFIG marker=%u continuous=%u prehud=%u\n",unsigned(capture.steamMarker),unsigned(continuous),unsigned(preHudRequested));
 std::fflush(g_log);
 g_drawCensusEnabled.store(capture.steamMarker,std::memory_order_release);
 g_preHudWanted.store(continuous&&preHudRequested,std::memory_order_release);
 wchar_t alphaAuditFlag[4]{};
 const DWORD alphaAuditLen=GetEnvironmentVariableW(
    L"LDGF_F7_ALPHA_BLEND_AUDIT",alphaAuditFlag,4);
 const bool alphaAuditRequested=alphaAuditLen==1&&alphaAuditFlag[0]==L'1';
 g_alphaAuditWanted.store(continuous&&preHudRequested&&
   alphaAuditRequested,std::memory_order_release);
 static_assert(D3DFMT_A8R8G8B8==ldgf_bridge::F7BGRA8&&
               D3DFMT_X8R8G8B8==ldgf_bridge::F7BGRX8&&
               D3DFMT_A8B8G8R8==ldgf_bridge::F7ABGR8&&
               D3DFMT_A2R10G10B10==ldgf_bridge::F7RGB10A2,
               "Pinned D3D9 display format ABI mismatch");
 std::fprintf(g_log,
  "LDGF_F7_PREHUD_CONFIG schema=1 requested=%u enabled=%u continuous_required=1 draw_methods=4 native_color_copy_in_x86=0 hud_certified=0 generated_present=0\n",
  unsigned(preHudRequested),unsigned(continuous&&preHudRequested));
 std::fprintf(g_log,
  "LDGF_F7_ALPHA_AUDIT_CONFIG schema=1 requested=%u enabled=%u draw_limit=512 read_only=1 shadow_draws=0 alpha_certified=0 generated_present=0\n",
  unsigned(alphaAuditRequested),
  unsigned(continuous&&preHudRequested&&alphaAuditRequested));
 g_reportCap.store(ldgf_f7_camera_claim::cap(continuous),
                   std::memory_order_release);
 std::fprintf(g_log,
  "LDGF_F7_CONTINUOUS_PRODUCER schema=3 enabled=%u cap=%u cap_zero_unbounded=%u camera_claim_cap=%u camera_matches_source_budget=1 host_slots=3 source_claim_only=1 gpu_copy=0 generated_present=0\n",
  unsigned(continuous),g_reportCap.load(),unsigned(continuous),
  g_reportCap.load());
 std::fprintf(g_log,"LDGF_F7_INTERNAL schema=1 mode=postcall x86=1 "
  "dango_dependency=0 world_certified=0 gpu_copy_submitted=0\n");
 HMODULE client=nullptr;
 for(unsigned i=0;i<120&&!client;++i) {
  client=GetModuleHandleW(L"client.dll");
  if(!client)Sleep(250);
 }
 if(!client||!shaModule(client,ClientSha)||!callsiteOk(client)) {
  std::fprintf(g_log,"LDGF_F7_INTERNAL_REFUSED reason=client_fingerprint_or_callsite\n");
  std::fclose(g_log);g_log=nullptr;return 0;
 }
 const bool engineCameraReady=initializeEngineCamera();
 std::fprintf(g_log,
  "LDGF_F7_ENGINE_CAMERA_BIND schema=1 engine_sha_and_vtable_ok=%u camera_claim_only=1\n",
  unsigned(engineCameraReady));
 const auto base=reinterpret_cast<uintptr_t>(client);
 const auto target=reinterpret_cast<void*>(base+PostCallRva);
 // MinHook handles whole instruction relocation. If the precise mid-function
 // continuation cannot be relocated, refuse rather than patch bytes manually.
 auto status=MH_Initialize();
 if(status!=MH_OK) {
  std::fprintf(g_log,"LDGF_F7_INTERNAL_REFUSED reason=minhook_init status=%d\n",int(status));
  std::fclose(g_log);g_log=nullptr;return 0;
 }
 status=MH_CreateHook(target,reinterpret_cast<void*>(&LDGFAfterSceneThunk),
                      &g_f7_trampoline);
 if(status==MH_OK){
  if(ldgf_c18::launch[0])c18Wake.initialize();
  status=MH_EnableHook(target);
 }
 if(status!=MH_OK||!g_f7_trampoline) {
  std::fprintf(g_log,"LDGF_F7_INTERNAL_REFUSED reason=postcall_hook status=%d\n",int(status));
  MH_RemoveHook(target);MH_Uninitialize();
  std::fclose(g_log);g_log=nullptr;return 0;
 }
 g_hooked.store(true,std::memory_order_release);
 std::fprintf(g_log,"LDGF_F7_INTERNAL_READY hook=postcall shared_vtable_modified=0 "
                     "samples=%u postcall_rva=%08x\n",
                     g_reportCap.load(),unsigned(PostCallRva));
 std::fflush(g_log);
 // Install the independent Draw* hooks only AFTER the original pinned
 // F7 source hook is live and only when explicitly opted in.
 bool preHudInstallAttempted=false;
 // Continuous mode keeps one sleeping diagnostic worker until process
 // exit. No growing RAM ledger, source cap, or six-minute logging expiry.
 for(uint64_t n=0;g_hooked.load(std::memory_order_acquire);++n){
  const auto tick=GetTickCount64()+5000;
  while(c18Wake.waitUntil(tick)){
   c18Emit(c18First,"first");c18Emit(c18Failure,"first_failure");
  }
  c18Emit(c18First,"first");c18Emit(c18Failure,"first_failure");
  if(g_preHudWanted.load(std::memory_order_acquire)&&
     !preHudInstallAttempted){
   auto* d=g_device.load(std::memory_order_acquire);
   if(d){
    preHudInstallAttempted=true;
    const bool installed=installPreHudHooks(d);
    std::fprintf(g_log,
      "LDGF_F7_PREHUD_HOOK schema=1 installed=%u draws=4 owner_thread_only=1 first_alpha_candidate=1 classification=heuristic x86_gpu_copy=0 native_present=0\n",
      unsigned(installed));
    std::fflush(g_log);
   }
  }
  const bool finishedLegacy=!continuous&&
    !ldgf_f7_camera_claim::withinLimit(
        g_attempted.load(std::memory_order_relaxed),
        g_reportCap.load(std::memory_order_relaxed));
  if(n%2==1||finishedLegacy){
   std::fprintf(g_log,
    "LDGF_F7_INTERNAL_STATS sec=%llu calls=%llu valid=%llu attempted=%llu sent=%llu failed=%llu epoch=%u thread=%u\n",
    static_cast<unsigned long long>((n+1)*5),
    static_cast<unsigned long long>(g_calls.load()),
    static_cast<unsigned long long>(g_valid.load()),
    static_cast<unsigned long long>(g_attempted.load()),
    static_cast<unsigned long long>(g_sent.load()),
    static_cast<unsigned long long>(g_failed.load()),g_epoch.load(),
    g_ownerThread.load());
   if(g_post50.load())std::fprintf(g_log,"LDGF_C50_POST sent=%u failed=%u replay=0\n",g_postOk50.load(),g_postMiss50.load());
   if(g_preHudWanted.load(std::memory_order_acquire))
    std::fprintf(g_log,
      "LDGF_F7_PREHUD_STATS sent=%llu refused=%llu last_serial=%llu\n",
      static_cast<unsigned long long>(g_preHudSent.load()),
      static_cast<unsigned long long>(g_preHudFailed.load()),
      static_cast<unsigned long long>(g_lastPreHudSerial.load()));
   if(g_drawCensusEnabled.load()){g_trace.report(g_log);
    std::fprintf(g_log,"LDGF_C48_F7 run=%016llx packet=%016llx nonowner_lower_bound=%llu census_excludes_batched=1\n",
      c48_stamp::process(),static_cast<unsigned long long>(c48_stamp::first.load()),g_otherBatches48.load()*256ull);
    std::fprintf(g_log,"LDGF_C45_FAST bypass_lower_bound=%llu draw_census_excludes_bypass=1\n",g_fastBatches.load()*256ull);
    std::fprintf(g_log,"LDGF_C22_PROBES target_checks=%llu per_serial_limit=4 host_identity_required=1 hud_verified=0\n",g_probes.load());}
   std::fflush(g_log);
  }
  if(finishedLegacy||(!continuous&&n>=71u))break;
 }
 std::fprintf(g_log,"LDGF_F7_INTERNAL_DONE hook_pinned_until_exit=1\n");
 std::fclose(g_log);g_log=nullptr;
 return 0;
}
class PluginV1 {
public:
 virtual ~PluginV1()=default;
 virtual unsigned GetInterfaceVersion(){return 2;}
 virtual const char* GetName(){return "LDGFF7Stage";}
 virtual const char* GetVersion(){return "0.1.0-research";}
 virtual void OnModuleLoaded(const char*,std::uintptr_t){}
 virtual void OnGameLaunch(){}
 virtual void OnD3DCreated(void*){}
 virtual void OnD3DDeviceCreated(void*,bool){}
};
class Plugin final:public PluginV1 {
public:
 virtual const char* RequestHudMenu(bool){return nullptr;}
 void OnModuleLoaded(const char* name,std::uintptr_t) override {
  if(name&&(!_stricmp(name,"client")||!_stricmp(name,"client.dll")))start();
 }
 void OnGameLaunch() override {start();}
 void OnD3DDeviceCreated(void* device,bool) override {
  if(!device)return;
  auto* d=static_cast<IDirect3DDevice9*>(device);
  auto* prev=g_device.exchange(d,std::memory_order_acq_rel);
  if(prev!=d) {
   g_lastStagedSerial.store(0,std::memory_order_release);
   g_lastStagedEpoch.store(0,std::memory_order_release);
   g_lastPreHudSerial.store(0,std::memory_order_release);
   g_epoch.fetch_add(1,std::memory_order_relaxed);
   g_ownerThread.store(0,std::memory_order_release);
  } else if(!g_epoch.load())g_epoch.store(1);
 }
 static void start() {
  if(g_started.exchange(true))return;
  HANDLE t=CreateThread(nullptr,0,worker,nullptr,0,nullptr);
  if(t)CloseHandle(t);
  else g_started.store(false);
 }
};
}
extern "C" __declspec(dllexport) PluginV1* GetL4NPluginInstance(){
 static Plugin plugin;
 Plugin::start();
 return &plugin;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH){g_module=h;DisableThreadLibraryCalls(h);}
 return TRUE;
}
