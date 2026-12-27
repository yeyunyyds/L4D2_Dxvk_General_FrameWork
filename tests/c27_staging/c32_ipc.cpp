// SPDX-License-Identifier: MIT
// Offline x86 producer. Real proxy and stream, synthetic F7 stage metadata only.
#include <windows.h>
#include <d3d9.h>
#include <cstdio>
#include <cstdint>
#include "../../integration/host_extension/host_extension_client_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "../../integration/host_extension/f7_stage_witness.h"
#include "../../integration/host_extension/f7_camera_witness.h"
#include "../../integration/host_extension/frame_envelope.h"
#include "../../integration/host_extension/studio_draw_wire.h"
static_assert(sizeof(void*)==4);
static int fail(const char* stage,HRESULT hr){
 std::printf("RC4_IPC_STOP stage=%s hr=%08lx\n",stage,(unsigned long)hr);return 1;
}
int main(){
 SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
 std::setvbuf(stdout,nullptr,_IONBF,0);
 std::puts("RC4_IPC_START x86=1");
 HWND wnd=CreateWindowW(L"STATIC",L"LDGF offline",WS_OVERLAPPEDWINDOW,0,0,320,240,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 if(!wnd)return fail("window",HRESULT_FROM_WIN32(GetLastError()));
 ShowWindow(wnd,SW_SHOWNOACTIVATE);
 wchar_t path[MAX_PATH]{};
 if(!GetFullPathNameW(L"bin\\dxvk_d3d9.dll",MAX_PATH,path,nullptr))return 2;
 HMODULE bridge=LoadLibraryExW(path,nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 if(!bridge)return fail("load",HRESULT_FROM_WIN32(GetLastError()));
 auto create=(IDirect3D9*(WINAPI*)(UINT))GetProcAddress(bridge,"Direct3DCreate9");
 if(!create)return fail("export",E_NOINTERFACE);
 std::puts("RC4_PROXY_LOADED");
 auto* api=create(D3D_SDK_VERSION);
 if(!api)return fail("api",E_FAIL);
 std::puts("RC4_PROXY_CREATED");
 const auto count=api->GetAdapterCount();
 std::printf("RC4_ADAPTERS count=%u\n",count);
 if(count){
  D3DDISPLAYMODE display{};
  const HRESULT mode=api->GetAdapterDisplayMode(0,&display);
  const HRESULT rt=api->CheckDeviceType(0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DFMT_X8R8G8B8,TRUE);
  const HRESULT ds=api->CheckDepthStencilMatch(0,D3DDEVTYPE_HAL,D3DFMT_X8R8G8B8,D3DFMT_X8R8G8B8,D3DFMT_D24S8);
  std::printf("RC4_CAPS display=%08lx fmt=%u color=%08lx depth=%08lx\n",
      (unsigned long)mode,unsigned(display.Format),(unsigned long)rt,(unsigned long)ds);
 }
 D3DPRESENT_PARAMETERS pp{};
 pp.Windowed=TRUE;pp.hDeviceWindow=wnd;pp.BackBufferWidth=320;pp.BackBufferHeight=240;
 pp.BackBufferCount=1;pp.BackBufferFormat=D3DFMT_X8R8G8B8;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
 pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D24S8;
 pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 IDirect3DDevice9* dev=nullptr;
 HRESULT hr=api->CreateDevice(0,D3DDEVTYPE_HAL,wnd,D3DCREATE_HARDWARE_VERTEXPROCESSING,&pp,&dev);
 if(FAILED(hr)||!dev)return fail("device",hr);
 ldb_extension::IStream* stream=nullptr;
 hr=dev->QueryInterface(ldb_extension::StreamGuid,(void**)&stream);
 if(FAILED(hr)||!stream)return fail("stream",hr);
 hr=stream->Activate(ldb_extension::Version);
 if(hr!=S_OK)return fail("activate",hr);
 std::puts("RC4_ACTIVATED");
 ldgf_bridge::F7StageWitness m{};
 m.thread=GetCurrentThreadId();m.epoch=GetCurrentProcessId();
 m.width=320;m.height=240;
 const auto send=[&](unsigned size){return stream->Submit(ldgf_bridge::Channel,ldgf_bridge::F7StageType,&m,size);};
 if(send(0)!=E_INVALIDARG)return fail("empty",E_FAIL);
 for(unsigned i=1;i<=5;++i){
  IDirect3DSurface9 *color=nullptr,*depth=nullptr;
  D3DSURFACE_DESC a{},b{};
  if(FAILED(dev->GetRenderTarget(0,&color))||!color||FAILED(dev->GetDepthStencilSurface(&depth))||!depth||
     FAILED(color->GetDesc(&a))||FAILED(depth->GetDesc(&b))||
     a.Width!=m.width||a.Height!=m.height||b.Width!=a.Width||b.Height!=a.Height)return fail("pair",E_FAIL);
  color->Release();depth->Release();
  if(FAILED(hr=dev->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff002200u*i,1,0)))return fail("clear",hr);
  // Synthetic ordered model observation. An unmatched draw in view 3
  // must break history even if the pose itself has a well-formed handle.
  using namespace ldgf_bridge;
  Camera camera{};camera.width=m.width;camera.height=m.height;camera.view=camera.call=i;
  for(int k=0;k<16;k+=5)camera.clip[k]=camera.worldView[k]=1.f;
  FrameEnvelope env{};env.kind=FrameObservedView;env.generation=1;env.flags=1;
  env.view=env.frame=env.sequence=i;env.producer=m.epoch;env.width=m.width;env.height=m.height;
  StudioDraw draw{};draw.view=i;draw.refEHandle=0x1001;draw.checksum=7;
  draw.bones=1;draw.callerRva=0x6a35d;draw.clientClass=1;draw.handleStatus=6;
  VerifiedPose pose{};pose.h.view=i;pose.h.refEHandle=i==3?0x1002:draw.refEHandle;
  pose.h.checksum=draw.checksum;pose.h.bones=1;
  pose.matrices[0]=pose.matrices[5]=pose.matrices[10]=1.f;
  pose.matrices[3]=float(i)*.125f;pose.matrices[11]=.5f;
  auto tx=[&](unsigned type,const void* data,unsigned n){return stream->Submit(Channel,type,data,n)==S_OK;};
  if(!tx(CameraType,&camera,sizeof camera)||!tx(FrameEnvelopeType,&env,sizeof env)||
     !tx(StudioDrawType,&draw,sizeof draw)||!tx(VerifiedPoseType,&pose,sizeof(pose.h)+48))
    return fail("pose_transport",E_FAIL);
  m.serial=i;
  // Valid, invalid replacement, future, no replacement, valid recovery.
  if(i!=4){
   ldgf_bridge::F7EngineCameraWitness cam{};
   cam.epoch=m.epoch;cam.thread=m.thread;cam.width=m.width;cam.height=m.height;
   cam.serial=i==3?4:i;cam.status=ldgf_bridge::F7EngineCameraReady;
   for(int k=0;k<16;k+=5)cam.worldToScreen[k]=cam.worldToView[k]=1.f;
   auto publish=[&](){return stream->Submit(ldgf_bridge::Channel,ldgf_bridge::F7EngineCameraType,&cam,sizeof(cam));};
   if((hr=publish())!=S_OK)return fail("camera",hr);
   if(i==2){
    cam.version=0;
    if((hr=publish())!=S_OK)return fail("invalid_camera_transport",hr);
   }
  }
  if((hr=send(sizeof(m)))!=S_OK)return fail("submit",hr);
  std::printf("RC4_PUBLISHED epoch=%u serial=%u\n",m.epoch,i);
  if(FAILED(hr=dev->Present(nullptr,nullptr,nullptr,nullptr)))return fail("present",hr);
 }
 stream->Release();dev->Release();api->Release();
 DestroyWindow(wnd);
 std::puts("RC4_IPC_DONE frames=5");
 return 0;
}
