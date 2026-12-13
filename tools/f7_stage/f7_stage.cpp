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
#include <cstring>
#include <iterator>
#include "../../integration/host_extension/host_extension_client_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "../../integration/host_extension/f7_stage_witness.h"
#include "../../integration/host_extension/f7_camera_witness.h"
#include "f7_camera_claim.h"
#include "../../integration/host_extension/f7_prehud_witness.h"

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
std::atomic<bool> g_preHudWanted{false},g_preHudInstalled{false};
std::atomic<std::uint64_t> g_lastStagedSerial{0},g_lastPreHudSerial{0};
std::atomic<std::uint32_t> g_lastStagedEpoch{0};
std::atomic<std::uint64_t> g_preHudSent{0},g_preHudFailed{0};
int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
bool shaModule(HMODULE module,const char* expectedHash) noexcept {
 wchar_t path[32768]{};
 const auto length=GetModuleFileNameW(module,path,32768);
 if(!length||length>=32768)return false;
 HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,
                         OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 BCRYPT_ALG_HANDLE alg=nullptr;
 BCRYPT_HASH_HANDLE hash=nullptr;
 std::array<unsigned char,32> digest{};
 bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0;
 if(ok)ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)==0;
 unsigned char buffer[16384];DWORD read=0;
 if(ok)for(;;) {
  if(!ReadFile(file,buffer,sizeof(buffer),&read,nullptr)){ok=false;break;}
  if(!read)break;
  if(BCryptHashData(hash,buffer,read,0)!=0){ok=false;break;}
 }
 if(ok)ok=BCryptFinishHash(hash,digest.data(),ULONG(digest.size()),0)==0;
 if(hash)BCryptDestroyHash(hash);
 if(alg)BCryptCloseAlgorithmProvider(alg,0);
 CloseHandle(file);
 if(!ok)return false;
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
  // Legacy research: 24 reports. Continuous producer metadata is
  // uncapped while GPU/Host memory remains fixed at three slots.
  g_lastSample=serial;
  const uint64_t attempt=g_attempted.fetch_add(1,std::memory_order_relaxed);
  if(!ldgf_f7_camera_claim::withinLimit(
      attempt,g_reportCap.load(std::memory_order_relaxed)))return;
  ldgf_bridge::F7StageWitness msg{};
  msg.epoch=epoch;msg.width=width;msg.height=height;
  msg.serial=serial;msg.thread=now;
  ldb_extension::IStream* stream=nullptr;
  const auto hr=d->QueryInterface(ldb_extension::StreamGuid,
                                 reinterpret_cast<void**>(&stream));
  if(FAILED(hr)||!stream) {
   g_failed.fetch_add(1,std::memory_order_relaxed);return;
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
  stream->Release();
  if(result==S_OK){
   g_sent.fetch_add(1,std::memory_order_relaxed);
   // Only a successfully transported Type8 stage may authorize Type10.
   g_lastStagedEpoch.store(epoch,std::memory_order_release);
   g_lastStagedSerial.store(serial,std::memory_order_release);
  }else g_failed.fetch_add(1,std::memory_order_relaxed);
 }catch(...) {
  g_failed.fetch_add(1,std::memory_order_relaxed);
 }
}
namespace {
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
 wchar_t continuousFlag[4]{};
 const DWORD flagLength=GetEnvironmentVariableW(
   L"LDGF_F7_CONTINUOUS",continuousFlag,4);
 const bool continuous=flagLength==1&&continuousFlag[0]==L'1';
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
 if(status==MH_OK)status=MH_EnableHook(target);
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
 // Continuous mode keeps one sleeping diagnostic worker until process
 // exit. No growing RAM ledger, source cap, or six-minute logging expiry.
 for(uint64_t n=0;g_hooked.load(std::memory_order_acquire);++n){
  Sleep(5000);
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
