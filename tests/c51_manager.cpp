// SPDX-License-Identifier: MIT
#include "m129_host.h"
#include "hev2_route.h"
#include "../tools/hev2/session.h"
#include <cassert>
#include "../tools/hev2/draw_window.h"
#include <cstdio>
using namespace ldb_host;
int main(int argc,char**){
 for(unsigned fault=0;fault<=8;++fault){
  ldgf::hev2::DrawWindow gate;
  LdbRenderEvent e{};e.size=sizeof(e);e.kind=LDB_R_UP;e.operation=23;e.generation=4;e.targets[0]=&gate;
  assert(gate.arm(4,77)&&!gate.select(23));
  if(fault==1)e.size=4;
  if(fault==2)e.generation=5;
  if(fault==3)e.kind=LDB_R_CLEAR;
  if(fault==4)e.targets[0]=nullptr;
  gate.observe(&e);
  assert(!gate.select(24)&&gate.select(23)==(!fault||fault>4));
  if(fault==5)++e.operation;
  e.after=1;
  if(fault==6)e.result=E_FAIL;
  gate.observe(&e);
  if(fault==7){e.after=0;++e.operation;gate.observe(&e);}
  assert(gate.seal(4,fault==8?78:77)==(fault==0));
  assert(!gate.select(23)&&!gate.seal(4,77)&&!gate.arm(4,78));
 }
 std::puts("C98_DRAW_WINDOW_PASS rejects=8 one_shot=1");
 initialize(false,nullptr);assert(!active());
 initialize(true,[](const char* t){std::puts(t);});
 if(argc==2){assert(!active());return 0;}
 assert(active()&&messagesActive()&&live==1&&presentHandler());
 auto module=GetModuleHandleW(L"LDGF51.dll");assert(module);
 using Inspect=void(WINAPI*)(ldgf::hev2::Stats*);
 auto inspect=reinterpret_cast<Inspect>(GetProcAddress(module,"Inspect51"));assert(inspect);
 auto q=reinterpret_cast<LDBQueryV2>(GetProcAddress(module,"LDBHostExtensionGetApiV2"));
 Api a{};a.version=2;a.size=sizeof(a)-1;assert(q&&!q(2,&a));a.size=sizeof(a);assert(!q(1,&a));
 auto d=reinterpret_cast<IDirect3DDevice9*>(uintptr_t(1)); // opaque event identity only
 ldgf::hev2::Stats s{};
 dispatch(DeviceCreated,7,d,1);inspect(&s);
 assert(s.gpu&&s.once&&!s.nativeWSI&&s.generation);
 auto gen=s.generation;
 unsigned native=0;
 for(unsigned i=0;i<128;++i){
  unsigned uid=0xffffffc0u+i;
  using namespace ldgf_bridge;
  auto send=[&](unsigned type,auto& payload){
   dispatchMessage(7,d,uid,Channel,type,&payload,sizeof(payload));
  };
  F7StageWitness stage{};stage.width=320;stage.height=192;stage.thread=8;stage.epoch=1;stage.serial=i+1;
  F7EngineCameraWitness cam{};cam.width=320;cam.height=192;cam.thread=8;cam.epoch=1;cam.serial=i+1;
  cam.status=F7EngineCameraReady;cam.worldToView[0]=cam.worldToScreen[0]=1;
  F7PreHudWitness ui{};ui.width=320;ui.height=192;ui.thread=8;ui.epoch=1;ui.serial=i+1;ui.format=21;ui.drawKind=1;
  if(i==2)++cam.serial;
  if(i==3)++ui.thread;
  if(i==4)cam.status=F7EngineCameraUnavailable; // invalid nonempty matrix
  send(F7EngineCameraType,cam);send(F7StageType,stage);send(F7PreHudType,ui);
  if(i==5)++ui.epoch;
  if(i==12||i==13){dispatch(BeforeDraw,7,d,uid);dispatch(AfterDraw,7,d,uid);}
  if(i==13){dispatch(BeforeDraw,7,d,uid);dispatch(AfterDraw,7,d,uid);}
  if(i==14){dispatch(BeforeDraw,7,d,uid);dispatch(AfterDraw,7,d,uid,E_FAIL);}
  if(i==127){
   for(unsigned n=0;n<3;++n)send(F7PreHudType,ui);
   ldgf::hev2::Inputs test;
   auto submit=[&](unsigned type,auto& data){return test.accept(type,&data,sizeof(data));};
   assert(submit(F7StageType,stage)&&submit(F7PreHudType,ui));
   auto first=test;
   ++ui.thread;assert(!submit(F7PreHudType,ui));--ui.thread;
   test=first;
   for(unsigned n=0;n<3;++n)assert(submit(F7PreHudType,ui));
   assert(test.source(gen).valid()&&!test.candidate.epoch&&!test.post);
   auto full=test;
   assert(!submit(F7PreHudType,ui)&&!test.source(gen).valid());
   test=full;assert(!submit(c50::postType,ui));
   test={};stage.serial=ui.serial=127;
   assert(submit(F7StageType,stage)&&submit(F7PreHudType,ui)&&!submit(F7PreHudType,ui));
  }else send(c50::postType,ui);
  VerifiedPose pose{};pose.h.refEHandle=4097;pose.h.view=i+1;pose.h.checksum=123;pose.h.bones=1;
  pose.matrices[0]=pose.matrices[5]=pose.matrices[10]=1;
  StudioDraw draw{};draw.view=i+1;draw.refEHandle=4097;draw.checksum=123;draw.bones=1;
  draw.handleStatus=6;draw.clientClass=1;draw.callerRva=0x6a35d;
  if(i==6)draw.checksum++;
  send(StudioDrawType,draw);
  dispatchMessage(7,d,uid,Channel,VerifiedPoseType,&pose,sizeof(pose.h)+48);
  if(i!=12&&i!=13&&i!=14){dispatch(BeforeDraw,7,d,uid);dispatch(AfterDraw,7,d,uid);}
  dispatch(BeforePresent,7,d,uid);
  int32_t expected=i==87?E_FAIL:S_OK;
  auto hr=routePresent(presentHandler(7),7,uid,d,nullptr,0,[&](){++native;return expected;},disablePresent,[](uint32_t,void*,int32_t(*)(void*))->int32_t{assert(false);return -1;});
  assert(hr==expected);
  dispatch(AfterPresent,7,d,uid,hr);
  if(i==60){dispatch(BeforeReset,7,d,uid);dispatch(AfterReset,7,d,uid);}
 }
 inspect(&s);
 assert(native==128&&s.messages==770&&s.pairs==128&&s.attempts==128&&s.ok==127&&s.failed==1&&
        s.generation!=gen&&s.resets==1&&s.invalid==1&&s.lastPresent==128);
 assert(s.stages==124&&s.cameraPairs==124&&s.badInputs==4&&s.alphaWindows==123&&s.posePairs==123);
 assert(s.adjacentPoses==118&&s.bracketCandidates==1);
 std::puts("C85_BRACKET_PASS single=1 multiple_rejected=1 failed_rejected=1 outside_rejected=1 hud_certified=0");
 std::puts("C52_POSE_CANDIDATES adjacent=118 simulated=1 gpu_binding=0");
 dispatch(BeforeReset,7,d,6);dispatch(AfterReset,7,d,6,E_FAIL);
 dispatchMessage(7,d,8,ldgf_bridge::Channel,4,"x",1);inspect(&s);assert(s.invalid==3&&s.messages==770);
 auto timing=reinterpret_cast<void(WINAPI*)(uint64_t*)>(GetProcAddress(module,"Timing54"));
 assert(timing);uint64_t samples[7]{};timing(samples);
 std::printf("C54_HOST_TIMING intervals=%llu invalid=%llu failed=%llu p50=%llu p99=%llu callback99=%llu native99=%llu simulated=1\n",
  samples[0],samples[1],samples[2],samples[3],samples[4],samples[5],samples[6]);
 assert(samples[0]>0&&samples[0]<=124&&!samples[1]&&samples[2]==1&&samples[3]<=samples[4]);
 dispatch(DeviceDestroy,7,d,9);inspect(&s);assert(!s.generation);
 std::puts("C51_HEV2_MANAGER_PASS x64=1 simulated_events=128 reset=1 uid_wrap=1 native_once=128 gpu_service=1 f7=124 rejected=4 studio_pairs=123 wsi=0");
}
