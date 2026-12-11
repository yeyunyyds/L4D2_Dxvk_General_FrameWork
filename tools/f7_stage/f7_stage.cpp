// SPDX-License-Identifier: MIT
// LDGF standalone x86 F7/post-scene witness. No DangoMusic dependency.
// Research-only: one SHA-pinned, POST-call MinHook; zero GPU submissions.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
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

#pragma comment(lib,"bcrypt.lib")
namespace {
constexpr char ClientSha[]="4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d";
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
std::atomic<uint32_t> g_attempted{0};
uint64_t g_lastSample=0; // Only accessed by render callback on one owner thread.
int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
bool shaClient(HMODULE module) noexcept {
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
  const int a=hex(ClientSha[n*2]),b=hex(ClientSha[n*2+1]);
  if(a<0||b<0||digest[n]!=static_cast<unsigned char>(a*16+b))return false;
 }
 return true;
}
bool callsiteOk(HMODULE module) noexcept {
 const auto base=reinterpret_cast<uintptr_t>(module);
 if(base+PostCallRva+16>0xffffffffull)return false;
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
    g_attempted.load(std::memory_order_relaxed)>=24)return;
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
  if(g_lastSample&&serial-g_lastSample<45)return;
  g_lastSample=serial;
  if(g_attempted.fetch_add(1,std::memory_order_relaxed)>=24)return;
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
  const auto result=active==S_OK?
      stream->Submit(ldgf_bridge::Channel,ldgf_bridge::F7StageType,
                     &msg,static_cast<uint32_t>(sizeof(msg))):E_FAIL;
  stream->Release();
  if(result==S_OK)g_sent.fetch_add(1,std::memory_order_relaxed);
  else g_failed.fetch_add(1,std::memory_order_relaxed);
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
 std::fprintf(g_log,"LDGF_F7_INTERNAL schema=1 mode=postcall x86=1 "
  "dango_dependency=0 world_certified=0 gpu_copy_submitted=0\n");
 HMODULE client=nullptr;
 for(unsigned i=0;i<120&&!client;++i) {
  client=GetModuleHandleW(L"client.dll");
  if(!client)Sleep(250);
 }
 if(!client||!shaClient(client)||!callsiteOk(client)) {
  std::fprintf(g_log,"LDGF_F7_INTERNAL_REFUSED reason=client_fingerprint_or_callsite\n");
  std::fclose(g_log);g_log=nullptr;return 0;
 }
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
                     "samples=24 postcall_rva=%08x\n",unsigned(PostCallRva));
 std::fflush(g_log);
 for(unsigned n=0;n<72;++n){
  Sleep(5000);
  if(n%2==1||g_attempted.load()==24) {
   std::fprintf(g_log,
    "LDGF_F7_INTERNAL_STATS sec=%u calls=%llu valid=%llu attempted=%u sent=%llu failed=%llu epoch=%u thread=%u\n",
    (n+1)*5,static_cast<unsigned long long>(g_calls.load()),
    static_cast<unsigned long long>(g_valid.load()),g_attempted.load(),
    static_cast<unsigned long long>(g_sent.load()),
    static_cast<unsigned long long>(g_failed.load()),g_epoch.load(),
    g_ownerThread.load());
   std::fflush(g_log);
  }
  if(g_attempted.load()>=24)break;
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
