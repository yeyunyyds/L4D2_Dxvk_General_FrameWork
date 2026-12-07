// SPDX-License-Identifier: MIT
#include "../../integration/host_extension/host_extension_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "depth_gpu.h"
#include "pose_candidate.h"
#include <cstdio>
#include <array>
#include <cwchar>
#include <cstdint>
namespace {
HMODULE module=nullptr;
FILE* logFile=nullptr;
struct GpuHistory {uint32_t view=0,frame=0,width=0,height=0,kind=0,call=0,flags=0;float clip[16]{},worldView[16]{};};
struct State {
 uint32_t id=0,generation=1,view=0,frames=0,cameras=0,poses=0,rejected=0,orphan=0;
 uint32_t cameraSince=0,poseSince=0,lastBefore=0,depthOk=0,depthWidth=0,depthHeight=0,depthFormat=0;
 bool before=false;
 bool gpuDisabled=false;
 uint32_t gpuBase=0,gpuAttempts=0,gpuCompleted=0;
 GpuHistory gpuHistory{};
 ldgf_depth::Probe* gpu=nullptr; // explicitly retired on dispatcher, never in DllMain
 ldgf_host_pose::Frame currentPose{},previousPose{};
};
std::array<State,8> states{};
void retireGpu(State& s){delete s.gpu;s.gpu=nullptr;s.gpuHistory={};}
void clearHistory(State& s){retireGpu(s);s.currentPose.clear();s.previousPose.clear();}
State* find(uint32_t id,bool create=false){
 if(!id)return nullptr;
 for(auto& s:states)if(s.id==id)return &s;
 if(create)for(auto& s:states)if(!s.id){s=State{};s.id=id;return &s;}
 return nullptr;
}
void report(const char* event,const State& s,uint32_t uid,int32_t result=0){
 if(!logFile)return;
 std::fprintf(logFile,"LDGF_HOST event=%s device=%u generation=%u uid=%u hr=%08x view=%u frames=%u cameras=%u poses=%u rejected=%u orphan=%u camera_since=%u pose_since=%u depth_ok=%u depth=%u,%u,%u\n",
 event,s.id,s.generation,uid,uint32_t(result),s.view,s.frames,s.cameras,s.poses,s.rejected,s.orphan,s.cameraSince,s.poseSince,s.depthOk,s.depthWidth,s.depthHeight,s.depthFormat);
 std::fflush(logFile);
}
bool primary(const ldb_host::Event& e){
 if(!(e.flags&ldb_host::SwapChain))return true;
 if(!e.swapchain)return false;
 IDirect3DSwapChain9* chain=nullptr;
 const bool ok=SUCCEEDED(e.device->GetSwapChain(0,&chain))&&chain==e.swapchain;
 if(chain)chain->Release();return ok;
}
void WINAPI onEvent(const ldb_host::Event* e){
 if(!e||e->size!=sizeof(*e)||e->version!=ldb_host::Version||!e->device)return;
 auto* s=find(e->deviceId,e->kind==ldb_host::DeviceCreated);if(!s)return;
 switch(e->kind){
 case ldb_host::DeviceCreated:report("created",*s,e->uid);break;
 case ldb_host::DeviceDestroy:report("destroy",*s,e->uid);clearHistory(*s);*s=State{};break;
 case ldb_host::BeforeReset:
  report("before_reset",*s,e->uid);++s->generation;s->view=0;s->before=false;s->cameraSince=s->poseSince=0;clearHistory(*s);s->gpuBase=0;break;
 case ldb_host::AfterReset:report("after_reset",*s,e->uid,e->result);break;
 case ldb_host::BeforePresent:
  if(!primary(*e))break;
  if(s->before)++s->orphan;
  s->before=true;s->lastBefore=e->uid;break;
 case ldb_host::AfterPresent:
  if(!primary(*e))break;
  if(!s->before||s->lastBefore!=e->uid)++s->orphan;
  s->before=false;
  if(e->result==S_OK){
   ++s->frames;
   if(s->currentPose.count&&s->currentPose.view==s->view&&s->poseSince){
    const auto pairs=ldgf_host_pose::pairs(s->currentPose,s->previousPose,s->frames);
    if(pairs.pairs)std::fprintf(logFile,"LDGF_POSE_PAIRS view=%u frame=%u pairs=%u bones=%u moving_pairs=%u candidate_identity=1\n",s->view,s->frames,pairs.pairs,pairs.bones,pairs.moving);
    s->currentPose.frame=s->frames;s->previousPose=s->currentPose;s->currentPose.clear();
   }else{s->currentPose.clear();s->previousPose.clear();}
  }else{clearHistory(*s);}
  if(s->gpuAttempts>=8||s->gpuBase&&s->view>=s->gpuBase+7)retireGpu(*s);
  if(s->cameraSince||s->poseSince||s->frames<=3||(s->frames%120)==0||e->result!=S_OK)
   report("present",*s,e->uid,e->result);
  s->cameraSince=s->poseSince=0;break;
 default:break;
 }
}
void inspectDepth(State& s,IDirect3DDevice9* device){
 // Metadata only, at actual ordered Host camera marker, not world-depth certification.
 s.depthOk=s.depthWidth=s.depthHeight=s.depthFormat=0;
 IDirect3DSurface9* depth=nullptr;
 if(SUCCEEDED(device->GetDepthStencilSurface(&depth))&&depth){
  D3DSURFACE_DESC d{};
  if(SUCCEEDED(depth->GetDesc(&d))){s.depthOk=1;s.depthWidth=d.Width;s.depthHeight=d.Height;s.depthFormat=uint32_t(d.Format);}
  depth->Release();
 }
}
// Capture exactly one fixed kind/call/flags phase per sampled view. Wait
// until the second cohort (view>=121) to avoid first-map projection startup.
// Only retain resources through a short diagnostic burst, not a production path.
void gpuProbe(State& s,const ldgf_bridge::Camera& c,IDirect3DDevice9* device,uint32_t uid){
 if(s.gpuDisabled||s.gpuAttempts>=8||c.view<121||c.kind!=1||!c.call)return;
 if(s.gpuBase&&c.view>s.gpuBase+7){retireGpu(s);s.gpuDisabled=true;return;}
 if(!s.depthOk||s.depthWidth!=c.width||s.depthHeight!=c.height||c.width>4096||c.height>4096)return;
 D3DVIEWPORT9 vp{};
 if(FAILED(device->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=c.width||vp.Height!=c.height||vp.MinZ!=0.f||vp.MaxZ!=1.f)return;
 auto& old=s.gpuHistory;
 if(old.view==c.view)return;
 // Exact call + flags prevents ordinal mismatch between render paths.
 if(old.view&&(old.kind!=c.kind||old.call!=c.call||old.flags!=c.flags))return;
 if(!s.gpuBase)s.gpuBase=c.view;
 if(old.view&&(old.width!=c.width||old.height!=c.height))retireGpu(s);
 ldgf_depth::Ref<IDirect3DSurface9> ds;
 if(FAILED(device->GetDepthStencilSurface(ds.put()))||!ds.p)return;
 ++s.gpuAttempts;
 ldgf_depth::Push push{};float projectionDelta=0;const char* history="first";
 if(old.view){
  if(old.view+1!=c.view||old.frame!=s.frames)history="discontinuous";
  else if(!ldgf_depth::projectionCompatible(c.clip,c.worldView,old.clip,old.worldView,projectionDelta))history="projection_changed";
  else if(ldgf_depth::transform(c.clip,old.clip,push.rows)){push.flags[0]=1;history="adjacent";}
  else history="invalid_matrix";
 }
 try{
  if(!s.gpu)s.gpu=new ldgf_depth::Probe;
  const auto result=s.gpu->run(device,ds.p,c.width,c.height,push);
  const auto& e=result.evidence;++s.gpuCompleted;
  std::fprintf(logFile,"LDGF_GPU device=%u generation=%u uid=%u view=%u frame=%u kind=%u call=%u flags=%08x extent=%u,%u vk_format=%u samples=%u finite=%u nonclear=%u min=%.9g max=%.9g history=%u history_reason=%s projection_delta=%.9g projected=%u depth_match=%u depth_rejected=%u moving=%u max_motion_px=%.9g gpu_copy_completed=1 camera_only=1 double_buffered=1\n",s.id,s.generation,uid,c.view,s.frames+1,c.kind,c.call,c.flags,result.width,result.height,result.format,e.samples,e.finiteDepth,e.nonclear,double(ldgf_depth::asFloat(e.minBits)),double(ldgf_depth::asFloat(e.maxBits)),unsigned(result.history),history,double(projectionDelta),e.projected,e.depthMatch,e.disoccluded,e.moving,double(ldgf_depth::asFloat(e.maxMotionBits)));
  old.view=c.view;old.frame=s.frames+1;old.width=c.width;old.height=c.height;old.kind=c.kind;old.call=c.call;old.flags=c.flags;std::memcpy(old.clip,c.clip,64);std::memcpy(old.worldView,c.worldView,64);
 }catch(const std::exception& e){
  std::fprintf(logFile,"LDGF_GPU_REFUSED uid=%u view=%u reason=%s\n",uid,c.view,e.what());s.gpuDisabled=true;retireGpu(s);
 }catch(...){std::fprintf(logFile,"LDGF_GPU_REFUSED uid=%u view=%u reason=unknown\n",uid,c.view);s.gpuDisabled=true;retireGpu(s);}
 std::fflush(logFile);
}

bool openLog(){
 wchar_t path[32768]{};
 DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* tail=wcsrchr(path,L'\\');
 if(!tail||wcscpy_s(tail+1,32768-static_cast<size_t>(tail+1-path),L"LDGFHost.log"))return false;
 if(_wfopen_s(&logFile,path,L"w")||!logFile)return false;
 std::fprintf(logFile,"LDGF_HOST schema=3 x64 diagnostic_only=1\n");std::fflush(logFile);return true;
}
}
extern "C" __declspec(dllexport) BOOL WINAPI LDBHostExtensionGetApiV1(uint32_t version,ldb_host::Api* out){
 if(version!=ldb_host::Version||!out||out->size!=sizeof(*out)||out->version!=version)return FALSE;
 if(!logFile&&!openLog())return FALSE;
 out->onEvent=&onEvent;return TRUE;
}
extern "C" __declspec(dllexport) void WINAPI LDBHostExtensionOnMessageV1(const ldb_host::Message* m){
 if(!m||m->size!=sizeof(*m)||m->version!=ldb_host::Version||m->channel!=ldgf_bridge::Channel||!m->device||!logFile)return;
 auto* s=find(m->deviceId);if(!s)return;
 if(m->type==ldgf_bridge::CameraType){
  ldgf_bridge::Camera c{};
  if(!ldgf_bridge::camera(m->data,m->bytes,c)||c.view<s->view){++s->rejected;return;}
  if(s->view!=c.view)s->currentPose.clear();
  s->view=c.view;++s->cameras;++s->cameraSince;
  inspectDepth(*s,m->device);
  gpuProbe(*s,c,m->device,m->uid);
  report("camera",*s,m->uid);
 }else if(m->type==ldgf_bridge::PoseType){
  ldgf_bridge::Pose p{};
  if(!ldgf_bridge::pose(m->data,m->bytes,p)||p.h.view!=s->view){++s->rejected;return;}
  ++s->poses;++s->poseSince;
  s->currentPose.add(p);
  std::fprintf(logFile,"LDGF_POSE device=%u generation=%u uid=%u view=%u kind=%u identity=%08x checksum=%08x bones=%u bytes=%u\n",
   s->id,s->generation,m->uid,p.h.view,p.h.kind,p.h.identity,p.h.checksum,p.h.bones,m->bytes);
 }else ++s->rejected;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH){module=h;DisableThreadLibraryCalls(h);}
 return TRUE;
}
