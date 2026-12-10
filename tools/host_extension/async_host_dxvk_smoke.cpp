// SPDX-License-Identifier: MIT
// Standalone native D3D9/DXVK driver for the REAL Windows-built opt-in Host.
// No game injection, main-world assertion or FSR3 dispatch. Executes under
// Wine + pinned DXVK in CI, with a live GPU-owned Host extension lifecycle.
#define NOMINMAX
#include "../../integration/host_extension/host_extension_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "../../integration/host_extension/frame_envelope.h"
#include <windows.h>
#include <d3d9.h>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
constexpr UINT Width=320,Height=192;
constexpr unsigned Observations=24,ExtraPresents=12,PrewarmPresents=6;
template<class T> struct Ref {
 T* p=nullptr;
 ~Ref(){if(p)p->Release();}
 T** put(){return &p;}
 T* get()const{return p;}
 Ref(const Ref&)=delete;Ref& operator=(const Ref&)=delete;
 Ref()=default;
};
void require(bool value,const char* why) {
 if(!value)throw std::runtime_error(why);
}
void hr(HRESULT code,const char* why){require(SUCCEEDED(code),why);}
void run(const wchar_t* dxvkPath,const wchar_t* hostPath,bool fastMarker,bool prewarm,
         bool idleDelay,bool observedWarmup,bool phaseClaims,
         bool phaseSurfaces,bool auditNoProducer) {
 require(SetEnvironmentVariableW(L"LDGF_HOST_FSR_ASYNC_PRESENT",L"1")!=FALSE,
         "experimental Host flag");
 require(SetEnvironmentVariableW(L"LDGF_HOST_FSR_ASYNC_MARKER_RETIRE",L"1")!=FALSE,
         "independent DXVK marker-retirement opt-in");
 require(SetEnvironmentVariableW(L"LDGF_HOST_FSR_ASYNC_FAST_MARKER",
         fastMarker?L"1":L"0")!=FALSE,
         "independent fast-marker opt-in");
 require(SetEnvironmentVariableW(L"LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP",
         observedWarmup?L"1":L"0")!=FALSE,
         "six real application Presents admission opt-in");
 require(SetEnvironmentVariableW(L"LDGF_HOST_FSR_WORLD_PHASE_AUDIT",
         (phaseClaims||auditNoProducer)?L"1":L"0")!=FALSE,
         "transport-only producer phase audit opt-in");
 require(SetEnvironmentVariableW(L"LDGF_HOST_FSR_PHASE_SURFACE",
         (phaseSurfaces||auditNoProducer)?L"1":L"0")!=FALSE,
         "read-only native phase-surface observation opt-in");
 HMODULE dll=LoadLibraryW(dxvkPath);
 require(dll!=nullptr,"selected native DXVK missing");
 const auto create=reinterpret_cast<IDirect3D9*(WINAPI*)(UINT)>(
     GetProcAddress(dll,"Direct3DCreate9"));
 require(create!=nullptr,"DXVK Direct3DCreate9 unavailable");
 WNDCLASSW wc{};
 wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(nullptr);
 wc.lpszClassName=L"LDGFHostAsyncSourceCI";
 require(RegisterClassW(&wc)!=0,"D3D9 CI window class");
 HWND hwnd=CreateWindowW(wc.lpszClassName,L"LDGF Host async native",
    WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,340,240,
    nullptr,nullptr,wc.hInstance,nullptr);
 require(hwnd!=nullptr,"D3D9 CI window");
 ShowWindow(hwnd,SW_SHOW);
 Ref<IDirect3D9> d3d;
 *d3d.put()=create(D3D_SDK_VERSION);
 require(d3d.get()!=nullptr,"Direct3DCreate9");
 D3DPRESENT_PARAMETERS pp{};
 pp.BackBufferWidth=Width;pp.BackBufferHeight=Height;
 pp.BackBufferFormat=D3DFMT_A8R8G8B8;pp.BackBufferCount=1;
 pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.Windowed=TRUE;
 pp.hDeviceWindow=hwnd;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 Ref<IDirect3DDevice9> device;
 hr(d3d.get()->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,
      D3DCREATE_HARDWARE_VERTEXPROCESSING,&pp,device.put()),"DXVK D3D9 device");
 // Warm the D3D9 rendering/presentation path WITHOUT installing any
 // Host callback or borrowing native Vulkan resources. This separates
 // DXVK's ordinary D3D9 startup from first external submission.
 // The six warmup Presents are never counted as captured Host frames.
 if(idleDelay){
  // Time-matched negative control: allow the same six 8ms pacing
  // intervals, but do NOT render, Present or touch native Vulkan.
  for(unsigned i=0;i<PrewarmPresents;++i)
   std::this_thread::sleep_for(std::chrono::milliseconds(8));
 }
 if(prewarm){
  for(unsigned i=0;i<PrewarmPresents;++i){
   hr(device.get()->Clear(0,nullptr,D3DCLEAR_TARGET,
      D3DCOLOR_XRGB((i*37u)&255u,0x22u,0x66u),1.0f,0),
      "pre-Host DXVK D3D9 clear");
   hr(device.get()->Present(nullptr,nullptr,nullptr,nullptr),
      "pre-Host DXVK D3D9 Present");
   std::this_thread::sleep_for(std::chrono::milliseconds(8));
  }
 }
 HMODULE host=LoadLibraryW(hostPath);
 require(host!=nullptr,"built experimental Host DLL unavailable");
 const auto query=reinterpret_cast<ldb_host::Query>(
     GetProcAddress(host,"LDBHostExtensionGetApiV1"));
 require(query!=nullptr,"Host API query missing");
 ldb_host::Api api{};
 require(query(ldb_host::Version,&api)!=FALSE&&api.onEvent,
         "Host extension V1 API unavailable");
 Ref<IDirect3DSurface9> depthA,depthB;
 if(phaseSurfaces||auditNoProducer){
  hr(device.get()->CreateDepthStencilSurface(Width,Height,D3DFMT_D24S8,
       D3DMULTISAMPLE_NONE,0,FALSE,depthA.put(),nullptr),
       "phase native depth attachment A");
  hr(device.get()->CreateDepthStencilSurface(Width,Height,D3DFMT_D24S8,
       D3DMULTISAMPLE_NONE,0,FALSE,depthB.put(),nullptr),
       "phase native depth attachment B");
  hr(device.get()->SetDepthStencilSurface(depthA.get()),
       "bind phase native depth attachment");
 }
 const auto onMessage=reinterpret_cast<ldb_host::OnMessage>(
     GetProcAddress(host,"LDBHostExtensionOnMessageV1"));
 if(phaseClaims)require(onMessage!=nullptr,"optional Host phase message ABI unavailable");
 ldb_host::Event event{};
 event.device=device.get();event.deviceId=1;
 event.kind=ldb_host::DeviceCreated;event.uid=1;
 api.onEvent(&event);
 // The first 24 D3D9 Presents are sampled; later Presents are polling
 // opportunities with no new native capture. No GPU waits are introduced.
 for(unsigned frame=1;frame<=Observations+ExtraPresents+
                                  (observedWarmup?PrewarmPresents:0u);++frame) {
  MSG msg{};
  while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
   TranslateMessage(&msg);DispatchMessageW(&msg);
  }
  hr(device.get()->Clear(0,nullptr,D3DCLEAR_TARGET|
        ((phaseSurfaces||auditNoProducer)?D3DCLEAR_ZBUFFER:0u),
        D3DCOLOR_XRGB((frame*13u)&255u,0x33u,0x44u),1.0f,0),
        "DXVK clear source");
  // Synthetic TRANSPORT messages, not engine source authority. Exercise
  // Host correlation without claiming a real world/HUD renderer boundary.
  if(phaseClaims&&frame>=7u&&frame<=12u){
   ldgf_bridge::Camera camera{};
   camera.view=frame;camera.kind=0;camera.width=Width;
   camera.height=Height;camera.call=1;
   for(unsigned i=0;i<16u;++i)
    camera.clip[i]=camera.worldView[i]=((i%5u)==0u?1.0f:0.0f);
   ldb_host::Message msg{};
   msg.channel=ldgf_bridge::Channel;msg.deviceId=1;
   msg.device=device.get();msg.type=ldgf_bridge::CameraType;
   msg.uid=frame*10u+1u;msg.bytes=sizeof(camera);msg.data=&camera;
   onMessage(&msg);
   ldgf_bridge::FrameEnvelope packet{};
   packet.generation=4;packet.frame=frame;packet.view=frame;
   packet.producer=9;packet.width=Width;packet.height=Height;
   msg.type=ldgf_bridge::FrameEnvelopeType;
   msg.bytes=sizeof(packet);msg.data=&packet;
   const unsigned kinds[3]={
      ldgf_bridge::FrameMain,ldgf_bridge::FrameWorldDepth,
      ldgf_bridge::FrameBeforeHud};
   for(unsigned i=0;i<3u;++i){
    if(frame==8u&&i==1u)continue; // missing claimed world depth
    packet.kind=kinds[i];
    packet.sequence=frame*3u+i;
    packet.width=(frame==9u&&i==1u)?Width-1u:Width;
    if(frame==12u)packet.sequence=17u+i; // replay old sequence
    msg.uid=frame*10u+2u+i;
    if(phaseSurfaces&&frame==11u&&i==2u)
     hr(device.get()->SetDepthStencilSurface(depthB.get()),
        "change bound native depth before synthetic HUD claim");
    onMessage(&msg);
   }
  }
  event.uid=100+frame;event.result=S_OK;
  event.kind=ldb_host::BeforePresent;
  api.onEvent(&event);
  const HRESULT presented=device.get()->Present(nullptr,nullptr,nullptr,nullptr);
  hr(presented,"D3D9 Present");
  event.kind=ldb_host::AfterPresent;event.result=presented;
  api.onEvent(&event);
  if(phaseSurfaces&&frame==11u)
   hr(device.get()->SetDepthStencilSurface(depthA.get()),
      "restore synthetic native depth after presented frame");
  std::this_thread::sleep_for(std::chrono::milliseconds(8));
 }
 event.kind=ldb_host::DeviceDestroy;
 event.uid=100+Observations+ExtraPresents+
   (observedWarmup?PrewarmPresents:0u)+1;
 event.result=S_OK;
 api.onEvent(&event);
 std::cout<<"{\"event\":\"host_async_dxvk_fixture_completed\","
          <<"\"presents\":"<<(Observations+ExtraPresents+
                                  (observedWarmup?PrewarmPresents:0u))
          <<",\"observed_warmup_presents\":"<<(observedWarmup?PrewarmPresents:0u)
          <<",\"phase_claims\":"<<(phaseClaims?"true":"false")
          <<",\"phase_surfaces\":"<<((phaseSurfaces||auditNoProducer)?"true":"false")
          <<",\"audit_no_producer\":"<<(auditNoProducer?"true":"false")
          <<",\"prewarm_presents\":"<<(prewarm?PrewarmPresents:0u)
          <<",\"idle_delay_steps\":"<<(idleDelay?PrewarmPresents:0u)
          <<",\"total_presents\":"<<(Observations+ExtraPresents+
                                       (prewarm?PrewarmPresents:0u)+
                                       (observedWarmup?PrewarmPresents:0u))
          <<",\"sdk_dispatch\":false,\"game\":\"unrun\"}\n";
 // Host itself stays loaded until the synthetic process exits. An
 // uncertain native owner must never be force-destroyed on this path.
}
}
int wmain(int argc,wchar_t** argv) {
 try {
  if(argc<5||argc>10||std::wstring(argv[1])!=L"--dxvk"||
     std::wstring(argv[3])!=L"--host")
   throw std::runtime_error(
     "usage: --dxvk <x64 d3d9.dll> --host <Host DLL>"
     " [--fast-marker] [--prewarm|--idle-delay|--observed-warmup]"
     " [--phase-claims] [--phase-surfaces] [--audit-no-producer]");
  bool fast=false,prewarm=false,idleDelay=false,observedWarmup=false,phaseClaims=false;
  bool phaseSurfaces=false,auditNoProducer=false;
  for(int i=5;i<argc;++i){
   if(std::wstring(argv[i])==L"--fast-marker"&&!fast)fast=true;
   else if(std::wstring(argv[i])==L"--prewarm"&&!prewarm&&!idleDelay&&!observedWarmup)prewarm=true;
   else if(std::wstring(argv[i])==L"--idle-delay"&&!idleDelay&&!prewarm&&!observedWarmup)idleDelay=true;
   else if(std::wstring(argv[i])==L"--observed-warmup"&&!observedWarmup&&!prewarm&&!idleDelay)
    observedWarmup=true;
   else if(std::wstring(argv[i])==L"--phase-claims"&&!phaseClaims)
    phaseClaims=true;
   else if(std::wstring(argv[i])==L"--phase-surfaces"&&!phaseSurfaces)
    phaseSurfaces=true;
   else if(std::wstring(argv[i])==L"--audit-no-producer"&&!auditNoProducer)
    auditNoProducer=true;
   else throw std::runtime_error("duplicate or incompatible test flag");
  }
  if(phaseClaims&&!observedWarmup)
   throw std::runtime_error("synthetic phase-claim audit requires six genuine observed Presents");
  if(auditNoProducer&&(phaseClaims||prewarm||idleDelay||!observedWarmup))
   throw std::runtime_error("no-producer control must only observe real Presents");
  if(phaseSurfaces&&!phaseClaims&&!auditNoProducer)
   throw std::runtime_error("native surface audit requires synthetic phase-claim evidence");
  run(argv[2],argv[4],fast,prewarm,idleDelay,observedWarmup,phaseClaims,
      phaseSurfaces,auditNoProducer);return 0;
 }catch(const std::exception& e) {
  std::cerr<<"Host DXVK async CI refused: "<<e.what()<<'\n';
  // Preserve any potentially live native owner on a test failure.
  std::_Exit(3);
 }
}
