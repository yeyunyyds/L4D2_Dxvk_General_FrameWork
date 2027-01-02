// SPDX-License-Identifier: MIT
#include "m129_host.h"
#include "hev2_route.h"
#include "../tools/hev2/inputs.h"
#include "../integration/host_extension/studio_window.h"
#include <cassert>
#include <cstdio>
#include <fstream>
using namespace ldb_host;
int main(int argc,char** argv){
 bool integration=argc>=2, mismatch=argc==3,copy145=argc>=4,again148=argc==5;
 const bool wrongColor=argc==5&&!std::strcmp(argv[4],"wrong-color");
 const bool wrongDepth=argc==5&&!std::strcmp(argv[4],"wrong-depth");
 if(wrongColor||wrongDepth)again148=false;
 const unsigned expected=wrongColor?2u:wrongDepth?1u:3u;
 setvbuf(stdout,nullptr,_IONBF,0);
 ldgf_bridge::StudioViewBudget budget;
 assert(!budget.take(0));
 for(unsigned v=100;v<108;++v){
  assert(budget.take(v));
  for(unsigned k=0;k<4;++k)assert(!budget.take(v));
  assert(!budget.take(v-1));
 }
 assert(!budget.take(108));
 std::puts("C124_BUDGET_PASS unique_views=8 repeated=reject stale=reject full=reject");
 auto backend=LoadLibraryW(L".\\d3d9vk_x64.dll");assert(backend);
 auto create=reinterpret_cast<decltype(&Direct3DCreate9)>(GetProcAddress(backend,"Direct3DCreate9"));assert(create);
 initialize(true,[](const char* s){std::puts(s);});
 assert(live==1&&messagesActive()&&bool(presentHandler())==integration);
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
 for(unsigned i=1;i<=(again148?12u:9u);++i){
  using namespace ldgf_bridge;
  if(copy145)assert(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,
    i==5?0xff2468ac:i==9?0xff93b72d:0xff112233,i==5?.25f:i==9?.75f:.5f,0)==S_OK);
  StudioDraw model{};model.view=100+i;model.refEHandle=4097;model.bones=1;
  model.checksum=7;model.clientClass=8;model.handleStatus=6;model.callerRva=0x6a35d;
  VerifiedPose packet{};packet.h.view=model.view;packet.h.refEHandle=model.refEHandle;
  packet.h.checksum=7;packet.h.bones=1;
  packet.matrices[0]=packet.matrices[5]=packet.matrices[10]=1;
  packet.matrices[3]=(again148?.0625f:.125f)*i;
  dispatchMessage(7,d,i,ldgf_bridge::Channel,StudioDrawType,&model,sizeof(model));
  dispatchMessage(7,d,i,ldgf_bridge::Channel,VerifiedPoseType,&packet,sizeof(packet.h)+48);
  if(i<=5||(again148&&i==9)){
   struct Vertex{float x,y,z,w;DWORD color;};
   Vertex verts[]={{0,0,.5f,1,0xffffffff},{64,0,.5f,1,0xffffffff},{0,64,.5f,1,0xffffffff}};
   unsigned short indices[]={0,1,2};
   IDirect3DVertexBuffer9* vb{};IDirect3DIndexBuffer9* ib{};void* ptr{};
   assert(d->CreateVertexBuffer(sizeof(verts),D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb,nullptr)==S_OK);
   assert(d->CreateIndexBuffer(sizeof(indices),D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib,nullptr)==S_OK);
   assert(vb->Lock(0,sizeof(verts),&ptr,0)==S_OK);std::memcpy(ptr,verts,sizeof(verts));assert(vb->Unlock()==S_OK);
   assert(ib->Lock(0,sizeof(indices),&ptr,0)==S_OK);std::memcpy(ptr,indices,sizeof(indices));assert(ib->Unlock()==S_OK);
   assert(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE)==S_OK&&d->SetStreamSource(0,vb,0,sizeof(Vertex))==S_OK&&d->SetIndices(ib)==S_OK);
   assert(d->BeginScene()==S_OK);
   dispatchMessage(7,d,i,ldgf_bridge::Channel,StudioBegin120,&model,sizeof(model));
   for(unsigned k=0;k<(i==2?2u:1u);++k)assert(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,3,0,1)==S_OK);
   if(i==4)assert(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff000000,1,0)==S_OK);
   if(i==3)++model.view;
   dispatchMessage(7,d,i,ldgf_bridge::Channel,StudioEnd120,&model,sizeof(model));
   assert(d->EndScene()==S_OK);
   vb->Release();ib->Release();
  }
  F7EngineCameraWitness cam{};cam.width=320;cam.height=192;cam.epoch=1;cam.thread=8;cam.serial=i;
  cam.status=F7EngineCameraReady;cam.worldToView[0]=1;
  cam.worldToScreen[0]=cam.worldToScreen[5]=cam.worldToScreen[15]=1;
  dispatchMessage(7,d,i,ldgf_bridge::Channel,F7EngineCameraType,&cam,sizeof(cam));
  ldgf_bridge::F7StageWitness stage{};
  stage.width=320;stage.height=192;stage.thread=8;stage.epoch=1;stage.serial=i;
  dispatchMessage(7,d,i,ldgf_bridge::Channel,ldgf_bridge::F7StageType,&stage,sizeof(stage));
  if(i==2||i==5||i==9){
   F7PreHudWitness m{};m.epoch=1;m.thread=8;m.serial=i;m.width=320;m.height=192;m.format=21;m.drawKind=3;
   struct V{float x,y,z,w;DWORD color;};
   V v[]={{0,0,0,1,0xffffffff},{64,0,0,1,0xffffffff},{0,64,0,1,0xffffffff}};
   if(copy145){
    assert(d->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE)==S_OK&&d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE)==S_OK);
    assert(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE)==S_OK);
    for(auto& vertex:v){vertex.z=wrongDepth?.0625f:.125f;
     vertex.color=wrongColor?0xff445566:i==5?0xffd62173:0xff28e964;}
   }
   assert(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE)==S_OK&&d->BeginScene()==S_OK);
   dispatchMessage(7,d,i,ldgf_bridge::Channel,F7PreHudType,&m,sizeof(m));
   assert(d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,1,v,sizeof(V))==S_OK);
   if(i==9&&!again148)assert(d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff000000,1,0)==S_OK);
   dispatchMessage(7,d,i,ldgf_bridge::Channel,c50::postType,&m,sizeof(m));
   assert(d->EndScene()==S_OK);
  }
  IDirect3DSurface9 *original{},*other{};
  if(mismatch&&i==5){
   assert(d->GetRenderTarget(0,&original)==S_OK);
   assert(d->CreateRenderTarget(320,192,D3DFMT_X8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&other,nullptr)==S_OK);
   assert(d->SetRenderTarget(0,other)==S_OK);
  }
  dispatch(BeforePresent,7,d,i);
  if(other){
   assert(d->SetRenderTarget(0,original)==S_OK);
   original->Release();other->Release();
  }
  auto hr=routePresent(presentHandler(7),7,i,d,nullptr,0,[&](){++calls;return d->Present(nullptr,nullptr,nullptr,nullptr);},disablePresent);
  assert(hr==S_OK);dispatch(AfterPresent,7,d,i,hr);
  if(copy145&&i>=5){
   auto inspect=reinterpret_cast<void(WINAPI*)(unsigned*)>(GetProcAddress(GetModuleHandleW(L"LDGF145.dll"),"Inspect149"));
   assert(inspect);unsigned v[15]{};inspect(v);
   std::printf("C149_STEP i=%u attempts=%u ok=%u serial=%u state=%u checks=%u slot=%u records=%u drops=%u writer=%u callbacks=%u ready=%u invalid=%u\n",i,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11]);
   if(argc==6&&i==5){
    assert(v[1]==5&&v[2]==5&&v[3]==1&&!v[4]&&v[10]);
    auto prior=frames.at(7).generation;
    assert(d->SetIndices(nullptr)==S_OK&&d->SetStreamSource(0,nullptr,0,0)==S_OK);
    dispatch(BeforeReset,7,d,70);
    inspect(v);assert(!v[2]&&!v[3]&&!v[4]&&!v[5]&&!v[10]);
    assert(v[12]==1&&!v[13]&&v[14]==1);
    D3DPRESENT_PARAMETERS reset=pp;
    HRESULT result=d->Reset(&reset);dispatch(AfterReset,7,d,70,result);
    assert(result==S_OK&&frames.at(7).generation!=prior);
    inspect(v);assert(!v[2]&&!v[3]&&!v[4]&&!v[5]&&!v[10]);
    dispatch(DeviceDestroy,7,d,71);d->Release();factory->Release();DestroyWindow(hwnd);
    std::puts("C150_RESET_PASS submitted=1 consumed=0 drained=1 new_generation=1");return 0;
   }
   if(i<(again148?12u:9u)){Sleep(12);continue;}
   if(v[2]!=(again148?9u:5u)){
    std::ifstream log150("HostPlugins/LDGFHost.log");std::string row;
    while(std::getline(log150,row))if(row.find("LDGF_C12")==0||row.find("LDGF_C118")==0)std::puts(row.c_str());
   }
   std::printf("C153_POOL allocations=%u recycles=%u closes=%u\n",v[12],v[13],v[14]);
   assert(v[12]==1&&v[13]==(again148?2u:1u)&&!v[14]);
   assert(v[1]==i&&v[2]==(again148?9u:5u)&&v[3]==2&&v[4]==expected&&!v[11]);
  }
  if(i==7||i==8)continue;
  if(copy145)std::printf("C147_NATIVE i=%u calls=%u\n",i,calls);
  auto limit=GetTickCount64()+3000;
  for(;;){
   std::ifstream f("HostPlugins/LDGFHost.log");
   std::string log((std::istreambuf_iterator<char>(f)),{});
   if(again148&&i>=9){
    if(i==9&&log.find("LDGF_C120 attempts=6 ")!=std::string::npos)break;
    if(i>9&&log.find("serial=9 state=2 checks=3 generated=0")!=std::string::npos){
     assert(log.find("serial=5 state=2 checks=3 generated=0")!=std::string::npos);
     break;
    }
    if(i>9&&i<12){Sleep(10);break;}
    assert(GetTickCount64()<limit);Sleep(10);continue;
   }
   if(i==9){
    if(log.find("LDGF_C130 actor_disturbed=1 screen_disturbed=1 ")!=std::string::npos){
     assert(log.find("LDGF_C118 attempts=3 paired=2 rejected=1 ")!=std::string::npos);
     if(integration&&log.find("LDGF_C136 present_owner=1 last_present=8 native_ok=8 invalid=0 generated=0")==std::string::npos){
      assert(GetTickCount64()<limit);Sleep(10);continue;
     }
     if(integration){
      auto k=log.rfind("LDGF_C143 ");
      assert(k!=std::string::npos);
      std::puts(log.substr(k,log.find('\n',k)-k).c_str());
     }
     if(copy145){
      auto n=log.rfind("LDGF_C145 ");
      if(n!=std::string::npos)std::puts(log.substr(n,log.find('\n',n)-n).c_str());
      assert(n!=std::string::npos&&log.find("serial=5 state=2 checks="+std::to_string(expected)+" generated=0",n)!=std::string::npos);
     }
     if(integration)assert(log.find(mismatch?"LDGF_C137 serial=5 gpu=1 matching_bindings=0 pixels=0":"LDGF_C137 serial=5 gpu=1 matching_bindings=1 pixels=0")!=std::string::npos);
     assert(log.find("LDGF_C122 joined=2 ")==std::string::npos);
     break;
    }
    assert(GetTickCount64()<limit);Sleep(10);continue;
   }
   if((copy145&&i==6&&log.find("LDGF_C122 joined=1 ")!=std::string::npos)||log.find("matching="+std::to_string(i)+" ")!=std::string::npos){
    // Report is sampled before current Present. Only prior successes count.
    const auto n=std::to_string(i>1?i-2:0);
    assert(log.find(" anchors="+n+" moving_anchors="+n+" mv_certified=0")!=std::string::npos);
    assert(log.find(" bone_points="+n+" moving_bones="+n+"\n")!=std::string::npos);
    if(i>=5){
     if(i==5)assert(log.find("LDGF_C122 joined=1 ")==std::string::npos);
     if(i==6&&log.find("LDGF_C122 joined=1 ")==std::string::npos){assert(GetTickCount64()<limit);Sleep(10);continue;}
     if(i==6){
      if(log.find("LDGF_C126 actor_only=1 screen_only=1 both=1 ambiguous=0 wrong_order=0 gap=0 no_projection=0 candidates=1 unconfirmed=0 content_verified=0")==std::string::npos){
       assert(GetTickCount64()<limit);Sleep(10);continue;
      }
      auto at=log.find("LDGF_C122 joined=1 ");
      assert(log.find("epoch=1 serial=5 indexed=",at)!=std::string::npos);
     }
     break;
    }
    if(i==4&&log.find("LDGF_C130 actor_disturbed=1 screen_disturbed=0 last_stride=20 ")==std::string::npos){assert(GetTickCount64()<limit);Sleep(10);continue;}
    auto tries=i;
    auto want="LDGF_C120 attempts="+std::to_string(tries)+" paired=1 rejected="+std::to_string(tries-1)+" unavailable=0 busy=0";
    if(log.find(want)==std::string::npos){assert(GetTickCount64()<limit);Sleep(10);continue;}
    if(i>=2){
     auto at=log.find("LDGF_C118 attempts=1 paired=1 rejected=0 unavailable=0 busy=0");
     if(at==std::string::npos){assert(GetTickCount64()<limit);Sleep(10);continue;}
     assert(log.find("last_serial=2 operation=",at)!=std::string::npos);
    }
    break;
   }
   if(GetTickCount64()>=limit){
    std::printf("C147_MISSING i=%u bytes=%zu\n",i,log.size());
    auto k=log.rfind("LDGF_C54 ");
    if(k!=std::string::npos)std::puts(log.substr(k).c_str());
    assert(false);
   }
   Sleep(10);
  }
 }
 if(again148){
  assert(calls==12);dispatch(DeviceDestroy,7,d,13);
  auto inspect=reinterpret_cast<void(WINAPI*)(unsigned*)>(GetProcAddress(GetModuleHandleW(L"LDGF145.dll"),"Inspect149"));
  unsigned v[15]{};assert(inspect);inspect(v);
  assert(!v[2]&&!v[5]&&!v[10]&&v[12]==1&&v[13]==2&&v[14]==1);
  std::puts("C153_DESTROY_PASS active=0 allocations=1 recycles=2 closes=1");
  d->Release();factory->Release();DestroyWindow(hwnd);
  std::puts("C148_REPEAT_PASS distinct_pairs=2 native=12 generated=0");return 0;
 }
 std::puts("C130_FIELD_PASS clear_after_indexed=reject next_clean=recovered content=0");
 std::puts("C120_FIELD_PASS indexed=1 multiple=reject wrong_end=reject mesh_certified=0");
 std::puts("C122_JOIN_PASS separated=reject paired_after_native=1 actual_content=0");
 std::puts("C133_SCREEN_PASS clear_after_up=reject outside_cadence=logged native=9 hud_certified=0");
 assert(calls==9);std::puts("C118_FIELD_PASS backend_draw=1 paired=1 hud_certified=0");
 dispatch(DeviceDestroy,7,d,10);d->Release();factory->Release();DestroyWindow(hwnd);
 if(wrongColor||wrongDepth)std::printf("C154_REJECT_PASS checks=%u native=9 generated=0\n",expected);
 else if(copy145)std::puts("C145_COPY_PASS matched_center=1 covered_draw=1 released=1 generated=0");
 else if(integration)std::printf("C137_FIELD_PASS format_mismatch=%u gpu=1 pixels=0\n",unsigned(mismatch));
 if(integration)std::puts("C136_FIELD_PASS native=9 present_owner=1 generated=0");
 else std::puts("C54_PASSIVE_PASS native=9 simulated_stages=9 real_d3d=1 present_owner=0");
}
