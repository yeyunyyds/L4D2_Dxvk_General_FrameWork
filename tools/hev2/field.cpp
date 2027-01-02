// SPDX-License-Identifier: MIT
// Passive HEV2 field profile. No GPU commands, worker, queue request or Present owner.
#define LDB_BUILD_PLUGIN
#define LDGF_HEV2_FIELD
#include "session.h"
#include "field_window.h"
#include "../../integration/host_extension/studio_window.h"
#include <atomic>
#include <cstdio>
namespace {
using namespace ldgf::hev2;
Session host;
FieldWindow hud,mesh;
ldgf_bridge::StudioDraw selected120{};
bool pose120{};
struct Surface { unsigned w,h,fmt,ms; };
struct Report {
 Stats stats;
 FrontendReceipt window,actor;
 uint64_t epoch,serial,render;
 unsigned width,height;
 Surface color,z;
 unsigned event,probes,matching,overflow,drops;
 HostTiming timing;
 uint64_t projected,moving,bones,movingBones;
};
Report report{};
std::atomic<bool> writing{};
unsigned probes{},matching{},overflow{},drops{},records{};
HMODULE self{};
wchar_t path[MAX_PATH]{};
Surface inspect(IDirect3DSurface9* surface){
 D3DSURFACE_DESC d{};
 if(surface){if(FAILED(surface->GetDesc(&d)))d={};surface->Release();}
 return {d.Width,d.Height,unsigned(d.Format),unsigned(d.MultiSampleType)};
}
void CALLBACK save(PTP_CALLBACK_INSTANCE instance,void*){
 FreeLibraryWhenCallbackReturns(instance,self);
 const auto& r=report;
 const auto& s=r.stats;
 const auto& t=r.timing;
 using Row=HostTiming::Sample;
 FILE* f=nullptr;
 if(!_wfopen_s(&f,path,L"ab")&&f){
  std::fprintf(f,"LDGF_C54 event=%u gen=%llu render=%llu epoch=%llu serial=%llu size=%ux%u color=%ux%u/%u/%u depth=%ux%u/%u/%u probes=%u matching=%u messages=%llu stages=%llu camera=%llu alpha_windows=%llu pose_pairs=%llu adjacent=%llu overflow=%u gaps=%llu bad=%llu invalid=%llu attempts=%llu ok=%llu failed=%llu resets=%llu timing_n=%u timing_bad=%u interval50_ns=%llu interval99_ns=%llu native99_ns=%llu callback99_ns=%llu dropped=%u generated_present=0 hud_certified=0 anchors=%llu moving_anchors=%llu mv_certified=0 host_edges=%u host_turns=%u host_run=%u host_peak_us=%u host_breaks=%u bone_points=%llu moving_bones=%llu\n",
   r.event,s.generation,r.render,r.epoch,r.serial,r.width,r.height,
   r.color.w,r.color.h,r.color.fmt,r.color.ms,r.z.w,r.z.h,r.z.fmt,r.z.ms,
   r.probes,r.matching,s.messages,s.stages,s.cameraPairs,s.alphaWindows,s.posePairs,s.adjacentPoses,
   r.overflow,s.gaps,s.badInputs,s.invalid,s.attempts,s.ok,s.failed,s.resets,
   t.count,t.invalid,t.percentile(50,&Row::interval),t.percentile(99,&Row::interval),
   t.percentile(99,&Row::native),t.percentile(99,&Row::callback),r.drops,r.projected,r.moving,
   t.cadence.edges,t.cadence.turns,t.cadence.longest,t.cadence.peak,t.breaks,r.bones,r.movingBones);
  auto& w=r.window;
  std::fprintf(f,"LDGF_C118 attempts=%u paired=%u rejected=%u unavailable=%u busy=%u last_render=%llu last_serial=%llu operation=%llu hud_certified=0\n",
   w.attempts,w.matched,w.rejected,w.unavailable,w.busy,w.render,w.serial,w.operation);
  auto& a=r.actor;
  std::fprintf(f,"LDGF_C120 attempts=%u paired=%u rejected=%u unavailable=%u busy=%u last_render=%llu last_view=%llu operation=%llu mesh_certified=0\n",
   a.attempts,a.matched,a.rejected,a.unavailable,a.busy,a.render,a.serial,a.operation);
  std::fclose(f);
 }
 writing.store(false);
}
void emit(unsigned event,Surface c={},Surface z={}){
 if(records>=256||writing.exchange(true)){++drops;return;}
 HMODULE held{};
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,reinterpret_cast<LPCWSTR>(&host),&held)){
  writing=false;return;
 }
 const auto& a=host.attempt;
 report={host.stats,hud.receipt,mesh.receipt,a.epoch,a.serial,host.stats.frame,a.width,a.height,c,z,event,probes,matching,overflow,drops,host.timing,host.projectedAnchors,host.movingAnchors,host.boneSamples,host.movingBones};
 if(!TrySubmitThreadpoolCallback(save,nullptr,nullptr)){
  FreeLibrary(held);writing=false;++drops;
 }else ++records;
}
BOOL WINAPI start(const LDBHostV2* h){
 if(!host.start(h))return FALSE;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
    reinterpret_cast<LPCWSTR>(&host),&self))return FALSE;
 auto n=GetModuleFileNameW(self,path,MAX_PATH);
 if(!n||n>=MAX_PATH)return FALSE;
 auto slash=wcsrchr(path,L'\\');if(!slash||wcscpy_s(slash+1,MAX_PATH-(slash+1-path),L"LDGFHost.log"))return FALSE;
 FILE* f=nullptr;
 if(_wfopen_s(&f,path,L"wb")||!f)return FALSE;
 std::fputs("LDGF_C54_BOOT observer=1 abi=2 generated_present=0\n",f);std::fclose(f);
 return TRUE;
}
void WINAPI receive(const LDBMessageV2* m){
 auto n=host.stats.messages;auto pairs=host.inputs.paired;
 host.message(m);
 if(n==host.stats.messages||m->channel!=ldgf_bridge::Channel)return;
 const auto& in=host.inputs;
 bool paired=pose120;
 pose120=m->type==ldgf_bridge::VerifiedPoseType&&in.paired>pairs&&!in.repeated;
 using namespace ldgf_bridge;
 if(mesh.active()){
  bool end=m->type==StudioEnd120&&!in.bad&&m->bytes==sizeof(selected120)&&
    !std::memcmp(m->data,&selected120,sizeof(selected120));
  mesh.close(m->device,m->deviceId,m->deviceGeneration,m->renderFrameId,end?selected120.view:0);
  if(mesh.active())return;
 }else if(m->type==StudioBegin120&&paired&&!in.bad&&!hud.active()&&!in.draw.kind&&
          m->bytes==sizeof(in.draw)&&!std::memcmp(m->data,&in.draw,sizeof(in.draw))){
  selected120=in.draw;
  mesh.open(*m,selected120.view,2,true);
  return;
 }
 if(m->type==ldgf_bridge::F7PreHudType&&!in.bad&&in.proposals==1)
  hud.open(*m,in.candidate.serial,in.candidate.drawKind);
 else if(m->type==c50::postType||in.bad)
  hud.close(m->device,m->deviceId,m->deviceGeneration,m->renderFrameId,
    !in.bad&&in.post?in.candidate.serial:0);
}
void WINAPI observe(const LDBEventV2* e){
 if(!e)return;
 if(e->size>=sizeof(*e)&&(e->kind==LDB_BEFORE_PRESENT||e->kind==LDB_BEFORE_RESET||e->kind==LDB_DEVICE_DESTROY)){
  pose120=false;
  hud.close(e->device,e->deviceId,e->deviceGeneration,e->renderFrameId);
  mesh.close(e->device,e->deviceId,e->deviceGeneration,e->renderFrameId);
 }
 if(e->kind==LDB_AFTER_PRESENT&&host.motion.banks[host.motion.current].overflow)++overflow;
 host.event(e);
 if(e->kind==LDB_BEFORE_PRESENT&&host.pending&&host.matches(e->deviceId,e->deviceGeneration,e->renderFrameId)){
  const auto& s=host.stats;const auto& a=host.attempt;
  if(s.attempts!=1&&s.attempts%256&&!(a.valid()&&(s.stages<=4||s.stages%512==0)))return;
  Surface c{},z{};
  if(a.valid()&&probes<128){
   IDirect3DSurface9 *rt=nullptr,*ds=nullptr;
   e->device->GetRenderTarget(0,&rt);e->device->GetDepthStencilSurface(&ds);
   c=inspect(rt);z=inspect(ds);++probes;
   matching+=c.w==a.width&&c.h==a.height&&z.w==c.w&&z.h==c.h&&!z.ms&&!c.ms;
  }
  emit(e->kind,c,z);
 }else if(e->kind==LDB_BEFORE_RESET||e->kind==LDB_DEVICE_DESTROY)emit(e->kind);
}
}
extern "C" __declspec(dllexport) BOOL WINAPI LDBHostExtensionGetApiV2(uint32_t v,LDBPluginV2* a){
 if(!a||v!=2||a->version!=2||a->size<sizeof(*a))return FALSE;
 *a={sizeof(*a),2,ldgf::hev2::owner,LDB_CAP_LIFECYCLE|LDB_CAP_ORDERED,LDB_CAP_TELEMETRY,
     LDB_LIFECYCLE_MASK,start,observe,receive,nullptr};
 return TRUE;
}
