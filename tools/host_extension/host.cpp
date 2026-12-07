// SPDX-License-Identifier: MIT
#include "../../integration/host_extension/host_extension_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include <cstdio>
#include <array>
#include <cwchar>
#include <cstdint>
namespace {
HMODULE module=nullptr;
FILE* logFile=nullptr;
struct State {
 uint32_t id=0,generation=1,view=0,frames=0,cameras=0,poses=0,rejected=0,orphan=0;
 uint32_t cameraSince=0,poseSince=0,lastBefore=0,depthOk=0,depthWidth=0,depthHeight=0,depthFormat=0;
 bool before=false;
};
std::array<State,8> states{};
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
 case ldb_host::DeviceDestroy:report("destroy",*s,e->uid);*s=State{};break;
 case ldb_host::BeforeReset:
  report("before_reset",*s,e->uid);++s->generation;s->view=0;s->before=false;s->cameraSince=s->poseSince=0;break;
 case ldb_host::AfterReset:report("after_reset",*s,e->uid,e->result);break;
 case ldb_host::BeforePresent:
  if(!primary(*e))break;
  if(s->before)++s->orphan;
  s->before=true;s->lastBefore=e->uid;break;
 case ldb_host::AfterPresent:
  if(!primary(*e))break;
  if(!s->before||s->lastBefore!=e->uid)++s->orphan;
  s->before=false;
  if(e->result==S_OK)++s->frames;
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
bool openLog(){
 wchar_t path[32768]{};
 DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* tail=wcsrchr(path,L'\\');
 if(!tail||wcscpy_s(tail+1,32768-static_cast<size_t>(tail+1-path),L"LDGFHost.log"))return false;
 if(_wfopen_s(&logFile,path,L"w")||!logFile)return false;
 std::fprintf(logFile,"LDGF_HOST schema=1 x64 diagnostic_only=1\n");std::fflush(logFile);return true;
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
  s->view=c.view;++s->cameras;++s->cameraSince;
  inspectDepth(*s,m->device);
  report("camera",*s,m->uid);
 }else if(m->type==ldgf_bridge::PoseType){
  ldgf_bridge::Pose p{};
  if(!ldgf_bridge::pose(m->data,m->bytes,p)||p.h.view!=s->view){++s->rejected;return;}
  ++s->poses;++s->poseSince;
  std::fprintf(logFile,"LDGF_POSE device=%u generation=%u uid=%u view=%u kind=%u identity=%08x checksum=%08x bones=%u bytes=%u\n",
   s->id,s->generation,m->uid,p.h.view,p.h.kind,p.h.identity,p.h.checksum,p.h.bones,m->bytes);
 }else ++s->rejected;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH){module=h;DisableThreadLibraryCalls(h);}
 return TRUE;
}
