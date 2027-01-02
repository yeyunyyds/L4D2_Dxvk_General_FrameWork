// SPDX-License-Identifier: MIT
// C155 isolated GPU profile on real D3D9 surfaces + software Vulkan.
// The fixture supplies known clear values and a rigid camera translation;
// the plugin copies borrowed color/depth and records the camera conversion on
// the Host submission command buffer. No generated image is presented.
#include "m129_host.h"
#include "hev2_route.h"
#include "../tools/hev2/inputs.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace ldb_host;
int main(int argc,char** argv){
 const bool wrongColor=argc>=2&&!std::strcmp(argv[1],"wrong-color");
 const bool wrongDepth=argc>=2&&!std::strcmp(argv[1],"wrong-depth");
 setvbuf(stdout,nullptr,_IONBF,0);
 auto backend=LoadLibraryW(L".\\d3d9vk_x64.dll");assert(backend);
 auto create=reinterpret_cast<decltype(&Direct3DCreate9)>(GetProcAddress(backend,"Direct3DCreate9"));assert(create);
 initialize(true,[](const char* s){std::puts(s);});
 assert(live==1&&bool(presentHandler()));
 HMODULE plugin=GetModuleHandleW(L"LDGF155.dll");assert(plugin);
 auto inspect=reinterpret_cast<void(WINAPI*)(unsigned long long*)>(GetProcAddress(plugin,"Inspect155"));
 assert(inspect);
 auto pump=reinterpret_cast<void(WINAPI*)(IDirect3DDevice9*,uint32_t,uint64_t)>(GetProcAddress(plugin,"Pump155"));
 assert(pump);
 auto factory=create(D3D_SDK_VERSION);assert(factory);
 HWND hwnd=CreateWindowW(L"STATIC",L"C155",WS_OVERLAPPEDWINDOW,0,0,400,260,nullptr,nullptr,nullptr,nullptr);
 assert(hwnd);ShowWindow(hwnd,SW_SHOW);
 D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
 pp.hDeviceWindow=hwnd;pp.BackBufferWidth=320;pp.BackBufferHeight=192;
 pp.BackBufferFormat=D3DFMT_A8R8G8B8;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D24S8;
 IDirect3DDevice9* d=nullptr;
 assert(factory->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&d)==S_OK);
 dispatch(DeviceCreated,7,d,1);
 unsigned calls=0;
 for(unsigned i=1;i<=10;++i){
  const DWORD clearColor=wrongColor?0xff010203u:
    i==5?0xff2468acu:i==9?0xff93b72du:0xff112233u;
  const float clearDepth=wrongDepth?.25f:.5f;
  assert(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,clearColor,clearDepth,0)==S_OK);
  using namespace ldgf_bridge;
  F7EngineCameraWitness cam{};cam.width=320;cam.height=192;cam.epoch=1;cam.thread=8;cam.serial=i;
  cam.status=F7EngineCameraReady;
  const float tx=-8.0f*float(i)/320.0f,ty=-4.0f*float(i)/192.0f;
  cam.worldToView[0]=cam.worldToView[5]=cam.worldToView[10]=cam.worldToView[15]=1;
  cam.worldToView[3]=tx;cam.worldToView[7]=ty;
  cam.worldToScreen[0]=cam.worldToScreen[5]=cam.worldToScreen[10]=cam.worldToScreen[15]=1;
  cam.worldToScreen[3]=tx;cam.worldToScreen[7]=ty;
  dispatchMessage(7,d,i,ldgf_bridge::Channel,F7EngineCameraType,&cam,sizeof(cam));
  F7StageWitness stage{};stage.width=320;stage.height=192;stage.thread=8;stage.epoch=1;stage.serial=i;
  dispatchMessage(7,d,i,ldgf_bridge::Channel,F7StageType,&stage,sizeof(stage));
  dispatch(BeforePresent,7,d,i);
  auto hr=routePresent(presentHandler(7),7,i,d,nullptr,0,
    [&](){++calls;return d->Present(nullptr,nullptr,nullptr,nullptr);},disablePresent);
  assert(hr==S_OK);dispatch(AfterPresent,7,d,i,hr);
  unsigned long long v[21]{};
  inspect(v);
  if(i>=2)assert(v[2]==i-1&&!v[15]);
  else assert(v[2]==0);
  if(!wrongColor&&!wrongDepth)assert(v[11]==i-1&&v[12]==(i>=2?2u:0u));
  if(i==1)assert(v[8]==0);
  else if(!wrongColor&&!wrongDepth)assert(v[8]==i-1);
  if(i<10){
   // Pace synthetic Presents on actual Host GPU completion rather than a
   // fixed sleep; software Vulkan frame one can exceed any small constant.
   const DWORD deadline=GetTickCount()+10000;
   for(;;){
    inspect(v);
    if(v[2]>=i)break;
    assert(GetTickCount()<deadline);
    pump(d,7,1);
    if(v[2]<i)Sleep(2);
   }
  }
 }
 unsigned long long v[21]{};
 inspect(v);
 assert(calls==10);
 assert(v[0]==1);            // one private allocation per live device
 assert(v[1]==10&&v[2]==9);  // ninth completion observed at tenth BeforePresent
 assert(v[3]==0&&v[4]==0&&v[5]==0&&v[6]==0&&v[7]==0);
 assert(v[8]==9&&v[9]==0);   // adjacent camera pairs only after frame one
 assert(v[10]==0&&v[16]==1&&!v[15]);
 assert(v[17]>0&&v[18]>0&&v[19]<=v[17]&&v[20]<=v[18]);
 if(wrongColor||wrongDepth){
  assert(v[14]==0&&v[13]==2&&v[12]==2);
 }else{
  assert(v[14]==9&&v[13]==3&&v[11]==9&&v[12]==2);
 }
 dispatch(DeviceDestroy,7,d,11);
 inspect(v);
 assert(v[10]==1&&!v[16]&&!v[15]&&v[0]==1);
 d->Release();factory->Release();DestroyWindow(hwnd);
 if(wrongColor||wrongDepth)
  std::puts("C155_WIN_CONTROL_PASS checks_rejected=1 generated=0");
 else
  std::puts("C155_WIN_PASS submitread=1 color=1 depth=1 motion=1 camera_pair=1 close=1 generated=0");
 return 0;
}
