// SPDX-License-Identifier: MIT
#pragma once
#include "c42_field.h"
#include "c49_gpu.h"
namespace c49 {
struct Early {
 using Live=ldgf_f7_stream_host::Live;
 Grid gpu{};
 ldgf_fsr_snapshot::Snapshot copy{};
 unsigned slot=UINT32_MAX,gen=0,epoch=0,uid=0,polls=0;
 unsigned long long serial=0,acquire=0;
 bool stopped=false,pending=false,accepted=false,success=false;
 bool same(const Live& l)const noexcept{
  return l.dxvk.p&&l.device&&l.device==gpu.device&&l.queue==gpu.queue&&l.family==gpu.family;
 }
 bool holds(unsigned index)const noexcept{return gpu.busy&&index==slot;}
 bool start(const Live& l,IDirect3DDevice9* d,IDirect3DSurface9* a,IDirect3DSurface9* b,
            VkImage z,VkImage mv,unsigned w,unsigned h,unsigned index) noexcept {
  if(stopped||pending||gpu.busy||!l.dxvk.p||!l.device||!l.queue)return false;
  slot=index;polls=0;accepted=success=false;
  try {
   if(!gpu.device)c42::startReader(gpu,l);
   if(!same(l))throw 1;
   copy.requestRegions();
   copy.beginColorPairAsync(d,a,b,w,h);
   pending=true;
   const auto r=copy.orderedResources(d);
   if(r.device!=l.device||r.physical!=l.physical||r.queue!=l.queue||r.family!=l.family||
      r.width!=w||r.height!=h||r.colorFormat!=VK_FORMAT_B8G8R8A8_UNORM||
      r.depthFormat!=r.colorFormat||r.colorLayout!=r.depthLayout||
      !gpu.enqueue(r.queue,z,mv,w,h,{r.color,r.depth,r.colorFormat,r.colorLayout},
       ldgf_f7_stream_host::queueLock,ldgf_f7_stream_host::queueUnlock,l.dxvk.p)){
    stopped=true;return false;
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
  if(!copy.asyncReady()&&!copy.pollAsync(d)){
   if(copy.asyncPoisoned())stopped=true;
   return;
  }
  c27_replay::Tiles ref{};
  if(!gpu.busy){pending=false;return;}
  if(!gpu.collect(copy.readReplayTiles(ref)?ref.data:nullptr))return;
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
  gpu.close();return true;
 }
};
}
