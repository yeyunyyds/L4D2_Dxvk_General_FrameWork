// SPDX-License-Identifier: MIT
#include "m129_host.h"
#include "hev2_route.h"
#include "../tools/hev2/inputs.h"
#include <cassert>
#include <cstdio>
#include <fstream>
using namespace ldb_host;
int main(){
 auto backend=LoadLibraryW(L".\\d3d9vk_x64.dll");assert(backend);
 auto create=reinterpret_cast<decltype(&Direct3DCreate9)>(GetProcAddress(backend,"Direct3DCreate9"));assert(create);
 initialize(true,[](const char* s){std::puts(s);});
 assert(live==1&&messagesActive()&&!presentHandler());
 auto factory=create(D3D_SDK_VERSION);assert(factory);
 HWND hwnd=CreateWindowW(L"STATIC",L"C54",WS_OVERLAPPEDWINDOW,0,0,400,260,nullptr,nullptr,nullptr,nullptr);
 assert(hwnd);ShowWindow(hwnd,SW_SHOW);
 D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
 pp.hDeviceWindow=hwnd;pp.BackBufferWidth=320;pp.BackBufferHeight=192;
 pp.BackBufferFormat=D3DFMT_A8R8G8B8;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 pp.EnableAutoDepthStencil=TRUE;pp.AutoDepthStencilFormat=D3DFMT_D24S8;
 IDirect3DDevice9* d=nullptr;
 assert(factory->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&d)==S_OK);
 dispatch(DeviceCreated,7,d,1);
 unsigned calls=0;
 for(unsigned i=1;i<=4;++i){
  ldgf_bridge::F7StageWitness stage{};
  stage.width=320;stage.height=192;stage.thread=8;stage.epoch=1;stage.serial=i;
  dispatchMessage(7,d,i,ldgf_bridge::Channel,ldgf_bridge::F7StageType,&stage,sizeof(stage));
  dispatch(BeforePresent,7,d,i);
  auto hr=routePresent(presentHandler(7),7,i,d,nullptr,0,[&](){++calls;return d->Present(nullptr,nullptr,nullptr,nullptr);},disablePresent);
  assert(hr==S_OK);dispatch(AfterPresent,7,d,i,hr);
  auto limit=GetTickCount64()+3000;
  for(;;){
   std::ifstream f("HostPlugins/LDGFHost.log");
   std::string log((std::istreambuf_iterator<char>(f)),{});
   if(log.find("matching="+std::to_string(i)+" ")!=std::string::npos)break;
   assert(GetTickCount64()<limit);Sleep(10);
  }
 }
 assert(calls==4);
 dispatch(DeviceDestroy,7,d,5);d->Release();factory->Release();DestroyWindow(hwnd);
 std::puts("C54_PASSIVE_PASS native=4 simulated_stages=4 real_d3d=1 present_owner=0");
}
