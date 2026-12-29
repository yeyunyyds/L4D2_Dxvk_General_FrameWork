// SPDX-License-Identifier: MIT
#pragma once
#include "c42_reader.h"
#include "c46_capture.h"
#include "fsr_f7_stream_converter_host.h"
#include "host_c42_spirv.h"
namespace c42 {
inline bool motion44=false,expand45=false;
inline void startReader(Reader& reader,const ldgf_f7_stream_host::Live& live,VkQueue other={},unsigned family=UINT32_MAX){
    auto dll=GetModuleHandleW(L"vulkan-1.dll");
    if(!dll)throw 1;
    auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(dll,"vkGetInstanceProcAddr"));
    if(!gipa)throw 1;
    auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(live.instance,"vkGetDeviceProcAddr"));
    auto mem=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(gipa(live.instance,"vkGetPhysicalDeviceMemoryProperties"));
    if(!gdpa||!mem)throw 1;
    VkPhysicalDeviceMemoryProperties props{};mem(live.physical,&props);
    reader.init(live.device,other?other:live.queue,other?family:live.family,gdpa,props,hostC42Spirv,sizeof(hostC42Spirv));
}
struct Field {
 struct Frame {unsigned uid=0,gen=0,width=0,height=0,view=0;ldgf_host_pose::Sparse data{};};
 Frame history[8]{};
 Reader reader{};
 unsigned cursor=0,submitted=0,misses=0,sourceUid=0;
 uint64_t serial=0;
 unsigned gen48=0,epoch48=0,format48=0;
 bool stopped=false;
 using Live=ldgf_f7_stream_host::Live;
 bool same(const Live& live)const noexcept{
  return live.dxvk.p&&live.device&&live.device==reader.device&&
         live.queue==reader.queue&&live.family==reader.family;
 }
 void poll(const Live& live,FILE* log)noexcept{
  if(!reader.owner||stopped)return;
  if(!same(live)){stopped=true;return;}
  Stats stats{};
  if(reader.poll(stats)){
   std::fprintf(log,"LDGF_C42_READ uid=%u serial=%llu points=%u finite=%u near_depth=%u final_fence=1 clone_retired=1 layer_submit=0 mesh=0 generated_present=0\n",
    sourceUid,static_cast<unsigned long long>(serial),reader.seeds,stats.valid,stats.nearCount);
   if(c48::enabled&&reader.joint){
    const auto& t=reader.tiles;const auto& m=stats.error;
    std::fprintf(log,"LDGF_C48_PIXELS generation=%u epoch=%u serial=%llu uid=%u format=%u reference=%u sampled=%u raw_changed=%u gpu_changed=%u rgba_mismatch=%u invalid=%u alpha_changed=%u hud_certified=0\n",
     gen48,epoch48,static_cast<unsigned long long>(serial),sourceUid,format48,unsigned(t.known),t.sampled,t.expected,t.changed,t.different,t.invalid,t.alpha);
    const auto& grid=t.depth;
    std::fprintf(log,"LDGF_C48_GRID generation=%u epoch=%u serial=%llu uid=%u finite=%u invalid=%u z_edge=%u z_min=%.7f z_max=%.7f moving=%u depth_certified=0\n",
     gen48,epoch48,static_cast<unsigned long long>(serial),sourceUid,grid.valid,grid.invalid,grid.boundary,
     grid.valid?double(grid.lo):-1.,grid.valid?double(grid.hi):-1.,grid.moving);
    std::fprintf(log,"LDGF_C48_REPROJECT generation=%u epoch=%u serial=%llu uid=%u centers=%u invalid=%u above_half_px=%u mean_px=%.5f max_px=%.5f mesh=0\n",
     gen48,epoch48,static_cast<unsigned long long>(serial),sourceUid,m.compared,m.bad,m.aboveHalf,m.compared?m.sum/m.compared:0.,m.peak);
   }
   if(reader.joint)std::fprintf(log,"LDGF_C47_READ serial=%llu uid=%u regions=%u valid=%u changed=%u mismatch=%u motion_fence=1 hud_certified=0 submit=0\n",static_cast<unsigned long long>(serial),sourceUid,reader.regions,stats.paired,stats.changed,stats.mismatch);
   if(motion44)std::fprintf(log,"LDGF_C44_MOTION uid=%u serial=%llu regions=%u corrected_verified=%u mismatch=%u private_rg32f=1 mesh=0 layer_submit=0 generated_present=0\n",sourceUid,static_cast<unsigned long long>(serial),reader.regions,stats.written,stats.mismatch);
   if(expand45)std::fprintf(log,"LDGF_C45_FIELD uid=%u serial=%llu seeds=%u unique=%u depth_reject=%u stationary=%u other_reject=%u center_verified=%u neighbor_verified=%u mismatch=%u layer_submit=0\n",sourceUid,static_cast<unsigned long long>(serial),reader.seeds,reader.uniqueSeeds,stats.farZ,stats.still,stats.rejected,stats.written-stats.neighbors,stats.neighbors,stats.mismatch);
   if(c46::enabled)std::fprintf(log,"LDGF_C46_PROJECTION serial=%llu exact_duplicates=%u mesh=0 submit=0\n",static_cast<unsigned long long>(serial),reader.duplicates);
   if(submitted>=12||stats.mismatch){reader.close();stopped=true;}
  }else if(reader.uncertain){
   stopped=true;std::fprintf(log,"LDGF_C42_STOP reason=fence_error quarantine=1\n");
  }
 }
 bool start(const Live& live,Lease* clone,const ldgf_f7_stream_convert::Outputs& out,
            unsigned uid,FILE* log,Colors color={})noexcept{
  if((motion44&&!out.cameraRequested)||stopped||reader.owner||submitted>=12||!uid||!live.dxvk.p||!live.device||
     !live.instance||!live.physical||!live.queue||!out.fenceComplete||
     out.generation!=clone->generation())return false;
  const Frame* found=nullptr;
  for(const auto& f:history)if(f.uid==uid&&f.gen==out.generation&&
     f.width==out.width&&f.height==out.height&&f.data.count&&!f.data.dropped){
    if(found)return false;
    found=&f;
  }
  if(!found){
   if(++misses<=3||misses%512==0)std::fprintf(log,"LDGF_C42_MISS uid=%u reason=no_matching_pose\n",uid);
   return false;
  }
  if(!reader.device){
   try{
    startReader(reader,live);
   }catch(...){
    reader.close();stopped=true;std::fprintf(log,"LDGF_C42_STOP reason=init\n");return false;
   }
  }
  if(!same(live)){stopped=true;return false;}
  const bool ok=reader.submit(clone,found->data,ldgf_f7_stream_host::queueLock,
    ldgf_f7_stream_host::queueUnlock,live.dxvk.p,motion44,expand45,c46::enabled,color);
  if(!ok)stopped=true;
  else {++submitted;serial=out.currentSerial;sourceUid=uid;gen48=out.generation;epoch48=out.epoch;format48=unsigned(color.format);}
  std::fprintf(log,"LDGF_C42_GPU uid=%u view=%u generation=%u epoch=%u serial=%llu points=%u queued=%u quarantine=%u producer_family=%u concurrent=%u private_reader=1 layer_submit=0 generated_present=0\n",
    uid,found->view,out.generation,out.epoch,static_cast<unsigned long long>(out.currentSerial),
    found->data.count,unsigned(ok),unsigned(reader.uncertain),live.family,unsigned(clone->queuePlan().concurrent()));
  return reader.owner==clone;
 }
};
}
