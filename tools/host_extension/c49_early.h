// SPDX-License-Identifier: MIT
#pragma once
#include "c42_field.h"
#include "c50_dual.h"
#include "c50_hud.h"
#include "c49_gate.h"
namespace c49 {
struct Early {
 using Live=ldgf_f7_stream_host::Live;
 Grid gpu{};
 c50::Dual dual{};
 bool paired=false,camera=false;
 unsigned route=0,stage50=0,candidate50=0,post50=0;
 float rows50[16]{};
 // A private queue is only obtainable for the exact registered swapchain.
 // No calls are ever made on the SDK async, Present or Acquire queues.
 void route50(const Live& l,HMODULE module,const ldgf_asteria_v2::Ticket& ticket,
              const ldgf_c03_queue_sharing::Plan& plan,unsigned family){
  using Query=uint32_t(WINAPI*)(const ldgf_asteria_v2::Ticket*,uint32_t);
  auto dll=GetModuleHandleW(L"vulkan-1.dll");
  if(!dll||!module||!plan.valid()||!plan.includes(family)||plan.producerFamily!=l.family||
     ticket.device!=plan.device||ticket.device!=reinterpret_cast<uintptr_t>(l.device))throw 1;
  auto get=reinterpret_cast<Query>(GetProcAddress(module,"LDGFC50PrivateReader"));
  auto ip=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(dll,"vkGetInstanceProcAddr"));
  if(!ip)throw 1;
  auto dp=reinterpret_cast<PFN_vkGetDeviceProcAddr>(ip(l.instance,"vkGetDeviceProcAddr"));
  if(!dp)throw 1;
  const auto index=get&&family!=l.family?get(&ticket,family):UINT32_MAX;
  VkQueue q=l.queue;
  unsigned f=l.family;
  if(index!=UINT32_MAX&&index>=3&&plan.concurrent()){
   auto queueFn=reinterpret_cast<PFN_vkGetDeviceQueue>(dp(l.device,"vkGetDeviceQueue"));
   if(!queueFn)throw 1;
   queueFn(l.device,family,index,&q);
   if(!q||q==l.queue)throw 1;
   f=family;route=2;
  }else route=get?1u:0u;
  if(!copy.shareColors50(f))throw 1;
  if(!dual.late.device){
   c42::startReader(dual.late,l,q,f);dual.init(dp);
  }
  if(dual.late.device!=l.device||dual.late.family!=f||dual.late.queue!=q)throw 1;
  paired=true;
 }
 ldgf_fsr_snapshot::Snapshot copy{};
 unsigned slot=UINT32_MAX,gen=0,epoch=0,uid=0,polls=0;
 unsigned long long serial=0,acquire=0;
 bool stopped=false,pending=false,accepted=false,success=false;
 bool same(const Live& l)const noexcept{
  return l.dxvk.p&&l.device&&l.device==gpu.device&&l.queue==gpu.queue&&l.family==gpu.family;
 }
 bool holds(unsigned index)const noexcept{return gpu.busy&&index==slot;}
 bool start(const Live& l,IDirect3DDevice9* d,IDirect3DSurface9* a,IDirect3DSurface9* b,
            VkImage z,VkImage mv,unsigned w,unsigned h,unsigned index,HMODULE module,
            const ldgf_asteria_v2::Ticket& ticket,const ldgf_c03_queue_sharing::Plan& plan,unsigned reader,IDirect3DSurface9* middle) noexcept {
  if(stopped||pending||gpu.busy||!l.dxvk.p||!l.device||!l.queue)return false;
  slot=index;polls=0;accepted=success=false;
  try {
   if(!gpu.device)c42::startReader(gpu,l);
   if(!same(l))throw 1;
   if(c50::enabled)route50(l,module,ticket,plan,reader);
   copy.requestRegions();
   copy.beginColorPairAsync(d,a,b,w,h,middle);
   pending=true;
   const auto r=copy.orderedResources(d);
   if(r.device!=l.device||r.physical!=l.physical||r.queue!=l.queue||r.family!=l.family||
      r.width!=w||r.height!=h||r.colorFormat!=VK_FORMAT_B8G8R8A8_UNORM||
      r.depthFormat!=r.colorFormat||r.colorLayout!=r.depthLayout||
      !gpu.enqueue(r.queue,z,mv,w,h,{r.color,r.depth,r.colorFormat,r.colorLayout},
       ldgf_f7_stream_host::queueLock,ldgf_f7_stream_host::queueUnlock,l.dxvk.p,{},dual.ready)){
    stopped=true;return false;
   }
   if(paired){
    dual.depth=z;dual.motion=mv;dual.width=w;dual.height=h;
    dual.colors={r.color,r.depth,r.colorFormat,r.colorLayout};
   }
   return true;
  }catch(...){stopped=true;return false;}
 }
 void service(IDirect3DDevice9* d,unsigned generation,unsigned present,bool ok,FILE* log)noexcept{
  if(!pending||gpu.uncertain||copy.asyncPoisoned()||stopped)return;
  const auto l=ldgf_f7_stream_host::native(d);
  if(generation!=gen||!same(l)){stopped=true;gpu.uncertain=true;return;}
  if(!polls)success=uid==present&&ok;
  ++polls;
  if(paired&&!dual.sent){
   // Even if Present failed, drain the independent wait without authorizing use.
   const bool local=dual.late.queue==l.queue;
   if(!dual.submit(gpu,local?ldgf_f7_stream_host::queueLock:nullptr,
       local?ldgf_f7_stream_host::queueUnlock:nullptr,l.dxvk.p)){
    stopped=true;return;
   }
  }
  if(!copy.asyncReady()&&!copy.pollAsync(d)){
   if(copy.asyncPoisoned())stopped=true;
   return;
  }
  c27_replay::Tiles ref{};
  if(!gpu.busy){pending=false;return;}
  auto* raw=copy.readReplayTiles(ref)?ref.data:nullptr;
  if(paired){
   if(!dual.finish(gpu,raw)){if(dual.invalid)stopped=true;return;}
   const auto& late=dual.late.tiles;
   unsigned char mid[c25::count*256]{};
   c50::Deltas deltas{};
   const bool middle=post50&&raw&&copy.readMiddle50(mid);
   if(middle)deltas.observe(raw,mid);
   std::fprintf(log,"LDGF_C50_DRAW generation=%u epoch=%u serial=%llu uid=%u acquire=%llu stage=%u candidate=%u post=%u sampled=%u first=%u tail=%u both=%u undone=%u alpha=%u independent_ui=0 submit=0\n",
      gen,epoch,serial,uid,acquire,stage50,candidate50,post50,middle?c48::probes:0u,deltas.first,deltas.tail,deltas.both,deltas.undone,deltas.alpha);
   c50::Rigid rigid{};
   if(camera)rigid.check(rows50,dual.width,dual.height,dual.pixels(gpu)+c48::probes*4);
   std::fprintf(log,"LDGF_C50_RIGID generation=%u epoch=%u serial=%llu uid=%u acquire=%llu camera=%u scene=%u projected=%u expected=%u matched=%u zero=%u unexpected=%u model=0\n",
     gen,epoch,serial,uid,acquire,unsigned(camera),rigid.scene,rigid.projected,rigid.expected,rigid.matched,rigid.zero,rigid.unexpected);
   std::fprintf(log,"LDGF_C50_PAIR generation=%u epoch=%u serial=%llu uid=%u acquire=%llu route=%u producer=%u reader=%u wait=1 final_fence=1 camera=%u early_moving=%u late_moving=%u finite=%u color_diff=%u depth_diff=%u motion_diff=%u original_ok=%u same_after=%u sdk=0 submit=0\n",
     gen,epoch,serial,uid,acquire,route,gpu.family,dual.late.family,unsigned(camera),
     gpu.tiles.depth.moving,late.depth.moving,late.depth.valid,dual.badColor,dual.badZ,dual.badMotion,
     unsigned(success),unsigned(accepted));
   if(dual.badColor||dual.badZ||dual.badMotion||late.depth.valid!=c48::probes)stopped=true;
  }else if(!gpu.collect(raw))return;
  const auto& t=gpu.tiles;
  std::fprintf(log,"LDGF_C49_DONE generation=%u epoch=%u serial=%llu uid=%u acquire=%llu polls=%u original_ok=%u same_after=%u copy_return=1 read_fence=1 reference=%u sampled=%u mismatch=%u invalid=%u changed=%u alpha=%u finite=%u moving=%u hud_certified=0 submit=0\n",
    gen,epoch,serial,uid,acquire,polls,unsigned(success),unsigned(accepted),unsigned(t.known),
    t.sampled,t.different,t.invalid,t.changed,t.alpha,t.depth.valid,t.depth.moving);
  pending=false;
  if(!success||!accepted||!t.known||t.sampled!=c48::probes||t.different||t.invalid||
     t.depth.valid!=c48::probes)stopped=true;
 }
 bool close(IDirect3DDevice9* d)noexcept{
  if(stopped||pending||gpu.busy||gpu.uncertain||!same(ldgf_f7_stream_host::native(d)))return false;
  dual.close();gpu.close();return true;
 }
};
}
