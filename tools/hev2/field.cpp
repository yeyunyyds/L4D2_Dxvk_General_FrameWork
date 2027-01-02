// SPDX-License-Identifier: MIT
// Default passive profile. The isolated integration build owns native Present.
// Only the COPY test variant records GPU work for controlled input checks.
#define LDB_BUILD_PLUGIN
#define LDGF_HEV2_FIELD
#include "session.h"
#ifdef LDGF_HEV2_INTEGRATION
#include "idle_route.h"
#if defined(LDGF_HEV2_GPU)
#include "field_gpu.h"
#elif defined(LDGF_HEV2_COPY)
#include "field_sample.h"
#endif
#endif
#include "field_window.h"
#include "../../integration/host_extension/studio_window.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace {
using namespace ldgf::hev2;
Session host;
#ifdef LDGF_HEV2_INTEGRATION
// Native-only integration. No external arming export or simulated inputs.
IdleRoute output136;
void WINAPI beforeNative136(const LDBPresentCallV2* c){
 output136.route(host,c);
}
#endif
FieldWindow hud,mesh;
ldgf_bridge::StudioDraw selected120{};
bool pose120{};
unsigned actorCount{};
uint32_t matchedEntity{};
struct Joint {
 uint64_t generation{},render{},epoch{},serial{},meshOp{},hudOp{};
 unsigned count{};
 bool bindings{};
 unsigned colorFormat{},depthFormat{},callbacks{};
 bool cancelled{},distinct{};
 unsigned sampleState{},sampleChecks{};
} pending122{},joined122{};
#ifdef LDGF_HEV2_INTEGRATION
#if defined(LDGF_HEV2_COPY) && !defined(LDGF_HEV2_GPU)
FieldSample sample145;
unsigned allocations153{},recycles153{},closes153{};
void service145(const LDBEventV2& e){
 auto& x=sample145;
 if(!host.gpu||!x.id||x.id!=e.deviceId||x.gen!=e.deviceGeneration)return;
 bool cut=e.kind==LDB_BEFORE_RESET||e.kind==LDB_DEVICE_DESTROY;
 if(!cut&&e.kind!=LDB_BEFORE_PRESENT)return;
 if(!cut&&x.slot.poll(*host.gpu,e.device,x.id,x.gen)!=ReadState::Complete)return;
 LDBGpuContext c{};
 if(host.gpu->context(e.device,&c)!=S_OK||!c.device)return;
 if(!cut){
  if(!x.slot.consume(x.id,x.gen,x.render))return;
  auto& j=joined122;
  if(j.render==x.render&&j.generation==x.gen&&j.serial==x.serial&&j.epoch==x.epoch){
   auto data=static_cast<const uint32_t*>(x.mapped);
   // Known fixture values only. Do not log pixels.
   auto depth=data[1]&0xffffffu;
   auto value=x.serial==5?0xff2468acu:0xff93b72du;
   auto z=x.serial==5?4194304u:12582911u;
   const auto foreground=x.serial==5?0xffd62173u:0xff28e964u;
   const auto covered=data[3]&0xffffffu;
   j.sampleChecks=unsigned(data[0]==value&&data[2]==foreground)+
     2*unsigned(depth>=z-1&&depth<=z+1&&covered>=2097151u&&covered<=2097153u);
   j.sampleState=2;
  }
  if(x.reset((VkDevice)c.device,x.pool,0)==VK_SUCCESS){
   ++recycles153;
   x.render=0;x.serial=0;x.epoch=0;return;
  }
 }
 // The lifecycle contract drains the device before Reset and Destroy.
 x.close((VkDevice)c.device);++closes153;
 x.~FieldSample();new(&x) FieldSample{};
}
#endif
// The preflight variant cancels. COPY records only with prepared resources.
// No borrowed image survives this synchronous callback.
void* WINAPI inspect143(void* user,const LDBGpuContext* ctx,const LDBGpuImage* a,uint32_t n){
 auto& joint=*static_cast<Joint*>(user);
 ++joint.callbacks;
 if(!ctx||!ctx->device||!ctx->queue||!a||n!=2)return nullptr;
 joint.colorFormat=a[0].format;joint.depthFormat=a[1].format;
 joint.distinct=a[0].image&&a[1].image&&a[0].image!=a[1].image&&
  a[0].width==host.attempt.width&&a[0].height==host.attempt.height&&
  a[1].width==a[0].width&&a[1].height==a[0].height&&a[0].samples==1&&a[1].samples==1;
#ifdef LDGF_HEV2_COPY
 if(joint.distinct&&joint.callbacks==1)return sample145.record(*ctx,a);
#endif
 return nullptr;
}
void preflight143(const LDBEventV2& e,const LDBGpuApi& api,const ldgf::core::Source&,
                  IDirect3DSurface9* color,IDirect3DSurface9* depth){
#ifdef LDGF_HEV2_COPY
 auto& x=sample145;
 if(x.id&&(x.id!=e.deviceId||x.gen!=e.deviceGeneration||x.render||x.slot.phase()!=ReadState::Free)){
  pending122.sampleState=3;return;
 }
 LDBGpuContext ctx{};
 if(api.context(e.device,&ctx)!=S_OK||!ctx.device)return;
 if(!x.ready&&!x.init(ctx)){x.close((VkDevice)ctx.device);return;}
 if(x.ready&&ctx.queueFamily!=x.family)return;
 if(!x.ready)++allocations153;
 x.ready=true;x.id=e.deviceId;x.gen=e.deviceGeneration;x.render=e.renderFrameId;
 x.epoch=pending122.epoch;x.serial=pending122.serial;
 auto hr=x.slot.issue(api,e.device,x.id,x.gen,x.render,color,inspect143,&pending122,depth);
 if(hr==S_OK)pending122.sampleState=1;
 else if(x.slot.phase()==ReadState::Free){x.close((VkDevice)ctx.device);x.id=0;}
#else
 IDirect3DResource9* inputs[]={color,depth};
 uint64_t token=0;
 auto hr=api.submitRead(e.device,inputs,2,inspect143,&pending122,&token);
 pending122.cancelled=hr==E_ABORT&&!token&&pending122.callbacks==1;
 if(token)api.release(e.device,token);
#endif
}
#ifdef LDGF_HEV2_GPU
// C155 isolated GPU profile. The plugin owns bounded private images; the Host
// submission service owns queue ordering and the completion token. This block
// is fixture-only (LDGF155.dll) and is not part of the shipped profile.
struct Probe155 {
 VkDevice device{};
 VkBuffer buffer{};
 VkDeviceMemory memory{};
 void* mapped{};
 PFN_vkCreateBuffer createBuffer{};
 PFN_vkDestroyBuffer destroyBuffer{};
 PFN_vkGetBufferMemoryRequirements bufferMemory{};
 PFN_vkGetPhysicalDeviceMemoryProperties memoryProperties{};
 PFN_vkAllocateMemory allocateMemory{};
 PFN_vkFreeMemory freeMemory{};
 PFN_vkBindBufferMemory bindBuffer{};
 PFN_vkMapMemory mapMemory{};
 PFN_vkUnmapMemory unmapMemory{};
 PFN_vkCmdCopyImageToBuffer copyImage{};
 PFN_vkCmdPipelineBarrier barrier{};
 bool valid()const noexcept{return device&&buffer&&memory&&mapped;}
 void close(VkDevice d)noexcept{
  if(device&&d==device){
   if(buffer)destroyBuffer(d,buffer,nullptr);
   if(mapped)unmapMemory(d,memory);
   if(memory)freeMemory(d,memory,nullptr);
  }
  device=nullptr;buffer={};memory={};mapped=nullptr;
 }
 bool init(const LDBGpuContext& c)noexcept{
  if(valid())return true;
  if(!c.device||!c.instance||!c.physicalDevice||!c.getInstanceProcAddr)return false;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
#define GETP155(name) auto name=reinterpret_cast<PFN_##name>(lookup((VkInstance)c.instance,#name));if(!name)return false
  GETP155(vkCreateBuffer);GETP155(vkDestroyBuffer);GETP155(vkGetBufferMemoryRequirements);
  GETP155(vkGetPhysicalDeviceMemoryProperties);GETP155(vkAllocateMemory);GETP155(vkFreeMemory);
  GETP155(vkBindBufferMemory);GETP155(vkMapMemory);GETP155(vkUnmapMemory);
  GETP155(vkCmdCopyImageToBuffer);GETP155(vkCmdPipelineBarrier);
#undef GETP155
  createBuffer=vkCreateBuffer;destroyBuffer=vkDestroyBuffer;bufferMemory=vkGetBufferMemoryRequirements;
  memoryProperties=vkGetPhysicalDeviceMemoryProperties;allocateMemory=vkAllocateMemory;
  freeMemory=vkFreeMemory;bindBuffer=vkBindBufferMemory;mapMemory=vkMapMemory;
  unmapMemory=vkUnmapMemory;copyImage=vkCmdCopyImageToBuffer;barrier=vkCmdPipelineBarrier;
  auto d=(VkDevice)c.device;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=64;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if(createBuffer(d,&bi,nullptr,&buffer)!=VK_SUCCESS){resetOps();return false;}
  VkMemoryRequirements req{};bufferMemory(d,buffer,&req);
  VkPhysicalDeviceMemoryProperties props{};memoryProperties((VkPhysicalDevice)c.physicalDevice,&props);
  constexpr auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=req.size;
  uint32_t type=props.memoryTypeCount;
  for(uint32_t i=0;i<props.memoryTypeCount;++i)
   if((req.memoryTypeBits&(1u<<i))&&(props.memoryTypes[i].propertyFlags&flags)==flags){type=i;break;}
  if(type==props.memoryTypeCount){destroyBuffer(d,buffer,nullptr);resetOps();return false;}
  ai.memoryTypeIndex=type;
  if(allocateMemory(d,&ai,nullptr,&memory)!=VK_SUCCESS){destroyBuffer(d,buffer,nullptr);resetOps();return false;}
  if(bindBuffer(d,buffer,memory,0)!=VK_SUCCESS||mapMemory(d,memory,0,64,0,&mapped)!=VK_SUCCESS){
   if(mapped){unmapMemory(d,memory);mapped=nullptr;}
   freeMemory(d,memory,nullptr);destroyBuffer(d,buffer,nullptr);resetOps();return false;
  }
  device=d;return true;
 }
 void resetOps()noexcept{
  buffer={};memory={};mapped=nullptr;
  createBuffer=nullptr;destroyBuffer=nullptr;bufferMemory=nullptr;memoryProperties=nullptr;
  allocateMemory=nullptr;freeMemory=nullptr;bindBuffer=nullptr;mapMemory=nullptr;
  unmapMemory=nullptr;copyImage=nullptr;barrier=nullptr;
 }
 bool record(VkCommandBuffer cmd,const LDBGpuContext* ctx,const FieldGpu::Outputs& out)const noexcept{
  if(!valid()||!cmd||!ctx||ctx->device!=device||!out.width||!out.height)return false;
  const int32_t x=int32_t(out.width/2),y=int32_t(out.height/2);
  auto imageBarrier=[&](VkImage image,VkImageLayout before,VkImageLayout after,
                        VkAccessFlags src,VkAccessFlags dst,VkPipelineStageFlags from,
                        VkPipelineStageFlags to){
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.image=image;b.oldLayout=before;b.newLayout=after;b.srcAccessMask=src;b.dstAccessMask=dst;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   barrier(cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
  };
  struct Item {VkImage image;VkImageLayout layout;VkAccessFlags access;VkDeviceSize offset;};
  const VkAccessFlags rw=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  const Item items[3]={
   {out.color,out.colorLayout,VK_ACCESS_SHADER_READ_BIT,0},
   {out.depth,out.depthLayout,rw,16},
   {out.motion,out.motionLayout,rw,32}};
  for(const auto& it:items){
   imageBarrier(it.image,it.layout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                it.access,VK_ACCESS_TRANSFER_READ_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
   VkBufferImageCopy region{};
   region.bufferOffset=it.offset;
   region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   region.imageOffset={x,y,0};region.imageExtent={1,1,1};
   copyImage(cmd,it.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer,1,&region);
   imageBarrier(it.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,it.layout,
                VK_ACCESS_TRANSFER_READ_BIT,it.access,
                VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }
  VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  barrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
          0,1,&host,0,nullptr,0,nullptr);
  return true;
 }
 static bool thunk(void* user,VkCommandBuffer cmd,const LDBGpuContext* ctx,
                   const FieldGpu::Outputs& out){
  return static_cast<const Probe155*>(user)->record(cmd,ctx,out);
 }
};
struct GpuStatus155 {
 uint64_t generation{},render{},epoch{},serial{};
 unsigned state{},checks{};
};
FieldGpu gpu155;
Probe155 probe155;
GpuStatus155 status155{};
unsigned allocations155{},closes155{},checks155{};
uint32_t gpuId155{};
uint64_t gpuGen155{};
void poll155(const LDBGpuApi& api,IDirect3DDevice9* device,uint32_t id,
             uint64_t generation){
 if(!gpu155.ready()||id!=gpuId155||generation!=gpuGen155)return;
 FieldGpu::Capture cap{};
 if(gpu155.poll(api,device,id,generation,cap)!=FieldGpu::Poll::Completed)return;
 bool colorOk=false,depthOk=false,motionOk=false;
 if(probe155.valid()){
  const auto* raw=static_cast<const unsigned char*>(probe155.mapped);
  // Known fixture clear values only. Never log pixels.
  const uint32_t c24=cap.serial==5?0xff2468acu:cap.serial==9?0xff93b72du:0xff112233u;
  colorOk=raw[0]==((c24>>16)&255u)&&raw[1]==((c24>>8)&255u)&&
          raw[2]==(c24&255u)&&raw[3]==(c24>>24);
  float dz=0;std::memcpy(&dz,raw+16,4);depthOk=dz>0.499f&&dz<0.501f;
  float mx=0,my=0;std::memcpy(&mx,raw+32,4);std::memcpy(&my,raw+36,4);
  const float wx=(cap.historyAdjacent&&cap.cameraValid)?4.0f:0.0f;
  const float wy=(cap.historyAdjacent&&cap.cameraValid)?-2.0f:0.0f;
  motionOk=std::fabs(mx-wx)<0.02f&&std::fabs(my-wy)<0.02f;
 }
 const unsigned checks=unsigned(colorOk)+unsigned(depthOk)+unsigned(motionOk);
 status155={cap.generation,cap.render,cap.epoch,cap.serial,2,checks};
 if(checks==3)++checks155;
}
void service155(const LDBEventV2& e){
 if(!host.gpu)return;
 const bool cut=e.kind==LDB_BEFORE_RESET||e.kind==LDB_DEVICE_DESTROY;
 if(!cut&&e.kind!=LDB_BEFORE_PRESENT)return;
 LDBGpuContext c{};
 if(host.gpu->context(e.device,&c)!=S_OK||!c.device)return;
 if(cut){
  if(gpu155.ready()||gpu155.occupied()||probe155.valid()){
   gpu155.close((VkDevice)c.device);probe155.close((VkDevice)c.device);
   ++closes155;
  }
  gpuId155=0;gpuGen155=0;return;
 }
 poll155(*host.gpu,e.device,e.deviceId,e.deviceGeneration);
}
void preflight155(const LDBEventV2& e,const LDBGpuApi& api,const ldgf::core::Source& key,
                  IDirect3DSurface9* color,IDirect3DSurface9* depth){
 if(!host.gpu)return;
 LDBGpuContext ctx{};
 if(api.context(e.device,&ctx)!=S_OK||!ctx.device)return;
 if((gpu155.ready()||probe155.valid())&&
    (gpuId155!=e.deviceId||gpuGen155!=e.deviceGeneration)){
  gpu155.close((VkDevice)ctx.device);probe155.close((VkDevice)ctx.device);++closes155;
 }
 if(!gpu155.ready()){
  if(!gpu155.init(ctx)||!probe155.init(ctx)){
   gpu155.close((VkDevice)ctx.device);probe155.close((VkDevice)ctx.device);return;
  }
  gpuId155=e.deviceId;gpuGen155=e.deviceGeneration;++allocations155;
 }
 if(gpuId155!=e.deviceId||gpuGen155!=e.deviceGeneration)return;
 CameraFrame cam{};
 const bool haveCam=cameraFrame(host.inputs.camera,host.inputs.stage,
   key.generation,key.width,key.height,false,cam);
 const auto issue=gpu155.submit(api,e.device,e.deviceId,e.deviceGeneration,
   e.renderFrameId,key,color,depth,haveCam?&cam:nullptr,true,
   Probe155::thunk,&probe155);
 pending122.sampleState=issue==FieldGpu::Issue::Submitted?1:
   issue==FieldGpu::Issue::Busy?2:3;
}
// Continuous private capture: only the current source prepares surfaces.
// Unlike the C137/C154 bounded window probe this does not depend on Studio or
// HUD draw-window sampling; content remains an unverified post-draw candidate.
void capture155(const LDBEventV2& e,const ldgf::core::Source& key){
 if(!host.gpu||!e.device||!key.valid())return;
 struct Guard {IDirect3DSurface9* p{};~Guard(){if(p)p->Release();}} color,depth;
 if(e.device->GetRenderTarget(0,&color.p)!=S_OK||!color.p||
    e.device->GetDepthStencilSurface(&depth.p)!=S_OK||!depth.p||depth.p==color.p)return;
 D3DSURFACE_DESC c{},z{};
 if(color.p->GetDesc(&c)!=S_OK||depth.p->GetDesc(&z)!=S_OK||
    c.Width!=key.width||c.Height!=key.height||z.Width!=c.Width||z.Height!=c.Height||
    c.MultiSampleType||z.MultiSampleType||c.Pool!=D3DPOOL_DEFAULT||z.Pool!=D3DPOOL_DEFAULT||
    c.Format!=D3DFMT_A8R8G8B8||z.Format!=D3DFMT_D24S8||
    !(c.Usage&D3DUSAGE_RENDERTARGET)||!(z.Usage&D3DUSAGE_DEPTHSTENCIL))return;
 preflight155(e,*host.gpu,key,color.p,depth.p);
}
#endif
#endif
// Cumulative per device lifetime. A marker alone does not prove content.
struct Evidence {
 unsigned actorOnly{},screenOnly{},both{},ambiguous{},order{},gap{},projection{},awaiting{},unconfirmed{};
} evidence;
struct Surface { unsigned w,h,fmt,ms; };
struct Report {
 Evidence evidence;
 Stats stats;
 FrontendReceipt window,actor;
 Joint joined;
 uint64_t epoch,serial,render;
 unsigned width,height;
 Surface color,z;
 unsigned event,probes,matching,overflow,drops;
 HostTiming timing;
 uint64_t projected,moving,bones,movingBones;
#ifdef LDGF_HEV2_GPU
 FieldGpu::Counters gpuCounters;
 GpuStatus155 gpuStatus;
 unsigned gpuAllocations,gpuCloses;
#endif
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
#ifdef LDGF_HEV2_INTEGRATION
  std::fprintf(f,"LDGF_C136 present_owner=%u last_present=%llu native_ok=%llu invalid=%llu generated=0\n",
   s.once,s.lastPresent,s.ok,s.invalid);
#endif
  auto& w=r.window;
  std::fprintf(f,"LDGF_C118 attempts=%u paired=%u rejected=%u unavailable=%u busy=%u last_render=%llu last_serial=%llu operation=%llu hud_certified=0\n",
   w.attempts,w.matched,w.rejected,w.unavailable,w.busy,w.render,w.serial,w.operation);
  auto& a=r.actor;
  std::fprintf(f,"LDGF_C120 attempts=%u paired=%u rejected=%u unavailable=%u busy=%u last_render=%llu last_view=%llu operation=%llu mesh_certified=0\n",
   a.attempts,a.matched,a.rejected,a.unavailable,a.busy,a.render,a.serial,a.operation);
  std::fprintf(f,"LDGF_C130 actor_disturbed=%u screen_disturbed=%u last_stride=%u actor_textures=%u screen_textures=%u actor_shaders=%u screen_shaders=%u contents=0\n",
   a.disturbed,w.disturbed,a.stride,a.textures,w.textures,a.shaderMask,w.shaderMask);
  auto& j=r.joined;
  std::fprintf(f,"LDGF_C122 joined=%u gen=%llu render=%llu epoch=%llu serial=%llu indexed=%llu screen=%llu content_verified=0\n",
   j.count,j.generation,j.render,j.epoch,j.serial,j.meshOp,j.hudOp);
#ifdef LDGF_HEV2_INTEGRATION
  std::fprintf(f,"LDGF_C137 serial=%llu gpu=%u matching_bindings=%u pixels=0\n",j.serial,s.gpu,unsigned(j.bindings));
  std::fprintf(f,"LDGF_C143 gen=%llu render=%llu epoch=%llu serial=%llu callbacks=%u distinct=%u color_format=%u depth_format=%u cancelled=%u pixels=0\n",
   j.generation,j.render,j.epoch,j.serial,j.callbacks,unsigned(j.distinct),j.colorFormat,j.depthFormat,unsigned(j.cancelled));
#endif
#ifdef LDGF_HEV2_COPY
  std::fprintf(f,"LDGF_C145 gen=%llu render=%llu epoch=%llu serial=%llu state=%u checks=%u generated=0\n",
   j.generation,j.render,j.epoch,j.serial,j.sampleState,j.sampleChecks);
#endif
#ifdef LDGF_HEV2_GPU
  const auto& g=r.gpuCounters;
  const auto& gs=r.gpuStatus;
  std::fprintf(f,"LDGF_C155 gen=%llu render=%llu epoch=%llu serial=%llu state=%u checks=%u allocations=%u closes=%u submitted=%llu completed=%llu busy=%llu rejected=%llu failed=%llu resets=%llu discontinuous=%llu camera_pairs=%llu camera_fallbacks=%llu record_ns=%llu completion_ns=%llu max_record_ns=%llu max_completion_ns=%llu generated=0\n",
   gs.generation,gs.render,gs.epoch,gs.serial,gs.state,gs.checks,
   r.gpuAllocations,r.gpuCloses,g.submitted,g.completed,g.busySkipped,g.rejected,
   g.failed,g.resets,g.discontinuous,g.cameraPairs,g.cameraFallbacks,
   g.recordNs,g.completionNs,g.maxRecordNs,g.maxCompletionNs);
#endif
  auto& b=r.evidence;
  std::fprintf(f,"LDGF_C126 actor_only=%u screen_only=%u both=%u ambiguous=%u wrong_order=%u gap=%u no_projection=%u candidates=%u unconfirmed=%u content_verified=0\n",
   b.actorOnly,b.screenOnly,b.both,b.ambiguous,b.order,b.gap,b.projection,b.awaiting,b.unconfirmed);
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
 report={evidence,host.stats,hud.receipt,mesh.receipt,joined122,a.epoch,a.serial,host.stats.frame,a.width,a.height,c,z,event,probes,matching,overflow,drops,host.timing,host.projectedAnchors,host.movingAnchors,host.boneSamples,host.movingBones
#ifdef LDGF_HEV2_GPU
 ,gpu155.counters(),status155,allocations155,closes155
#endif
 };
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
  auto previous=mesh.receipt.matched;
  mesh.close(m->device,m->deviceId,m->deviceGeneration,m->renderFrameId,end?selected120.view:0);
  if(previous!=mesh.receipt.matched){++actorCount;matchedEntity=selected120.refEHandle;}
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
 if(!e||e->size<sizeof(*e)||e->version!=2||e->reserved)return;
 if(e->size>=sizeof(*e)&&(e->kind==LDB_BEFORE_PRESENT||e->kind==LDB_BEFORE_RESET||e->kind==LDB_DEVICE_DESTROY)){
#ifdef LDGF_HEV2_INTEGRATION
  output136.cancel();
#endif
  pose120=false;
  hud.close(e->device,e->deviceId,e->deviceGeneration,e->renderFrameId);
  mesh.close(e->device,e->deviceId,e->deviceGeneration,e->renderFrameId);
 }
 if(e->kind==LDB_AFTER_PRESENT&&host.motion.banks[host.motion.current].overflow)++overflow;
#if defined(LDGF_HEV2_GPU)
 service155(*e);
#elif defined(LDGF_HEV2_COPY)
 service145(*e);
#endif
 auto successes=host.stats.ok;
 host.event(e);
#ifdef LDGF_HEV2_GPU
 if(e->kind==LDB_AFTER_PRESENT&&gpu155.ready())
  gpu155.presented(e->renderFrameId,e->result==S_OK);
#endif
 if(e->kind==LDB_DEVICE_CREATED||e->kind==LDB_DEVICE_DESTROY||e->kind==LDB_BEFORE_RESET){
  if(e->kind==LDB_DEVICE_CREATED)evidence={};
  if(pending122.render)++evidence.unconfirmed;
  actorCount=0;matchedEntity=0;pending122={};joined122={};pose120=false;
 }
 if(e->kind==LDB_AFTER_PRESENT){
  if(pending122.render&&host.stats.ok==successes+1&&e->result==S_OK&&
     pending122.generation==e->deviceGeneration&&pending122.render==e->renderFrameId&&
     host.prior.valid()&&pending122.serial==host.prior.serial&&pending122.epoch==host.prior.epoch){
   pending122.count=joined122.count+1;joined122=pending122;
  }else if(pending122.render)++evidence.unconfirmed;
  actorCount=0;matchedEntity=0;pending122={};
 }
 if(e->kind==LDB_BEFORE_PRESENT&&host.pending&&host.matches(e->deviceId,e->deviceGeneration,e->renderFrameId)){
  const auto& s=host.stats;const auto& a=host.attempt;
  auto here=[&](const FrontendReceipt& r){
   return r.device==e->deviceId&&r.generation==e->deviceGeneration&&r.render==s.frame&&r.operation;
  };
  auto& model=mesh.receipt;auto& screen=hud.receipt;
  PoseHistory::Anchor anchor{};
  pending122={};
  const bool actor=here(model),ui=here(screen)&&screen.serial==a.serial&&host.inputs.post;
#ifdef LDGF_HEV2_GPU
  capture155(*e,a);
#endif
  if(actor&&!ui)++evidence.actorOnly;
  if(ui&&!actor)++evidence.screenOnly;
  if(actor&&ui){
   ++evidence.both;
   if(actorCount!=1)++evidence.ambiguous;
   else if(model.operation>=screen.operation)++evidence.order;
   else if(!a.follows(host.prior))++evidence.gap;
   else if(!host.motion.preview(a,host.inputs.camera,matchedEntity,0,anchor))++evidence.projection;
   else {
    ++evidence.awaiting;
    pending122={s.generation,s.frame,a.epoch,a.serial,model.operation,screen.operation,0};
#ifdef LDGF_HEV2_INTEGRATION
#ifdef LDGF_HEV2_GPU
    if(host.gpu&&pending122.sampleState==1)pending122.bindings=1;
#else
    if(host.gpu)pending122.bindings=readBound(*e,*host.gpu,host.inputs,preflight143);
#endif
#endif
   }
  }
  // Report a committed match on the next source, avoiding a second enqueue
  // in the Present callback itself. Retry on a busy log writer.
  static uint64_t loggedGen{},loggedRender{};
  static unsigned loggedSample{};
  bool changed=joined122.render&&(loggedGen!=joined122.generation||loggedRender!=joined122.render||loggedSample!=joined122.sampleState);
  // A rejected window has no matching receipt. Report its counters even
  // outside the normal stage cadence. Retry if the async writer was busy.
  static unsigned loggedFailures{};
  auto failures=model.rejected+screen.rejected+model.unavailable+screen.unavailable;
  if(failures==loggedFailures&&!changed&&!here(model)&&!here(screen)&&s.attempts!=1&&s.attempts%256&&!(a.valid()&&(s.stages<=4||s.stages%512==0)))return;
  Surface c{},z{};
  if(a.valid()&&probes<128){
   IDirect3DSurface9 *rt=nullptr,*ds=nullptr;
   e->device->GetRenderTarget(0,&rt);e->device->GetDepthStencilSurface(&ds);
   c=inspect(rt);z=inspect(ds);++probes;
   matching+=c.w==a.width&&c.h==a.height&&z.w==c.w&&z.h==c.h&&!z.ms&&!c.ms;
  }
#ifdef LDGF_HEV2_COPY
#endif
  auto before=records;
  emit(e->kind,c,z);
  if(before!=records)loggedFailures=failures;
  if(before!=records&&changed){loggedGen=joined122.generation;loggedRender=joined122.render;loggedSample=joined122.sampleState;}
 }else if(e->kind==LDB_BEFORE_RESET||e->kind==LDB_DEVICE_DESTROY)emit(e->kind);
}
}
extern "C" __declspec(dllexport) BOOL WINAPI LDBHostExtensionGetApiV2(uint32_t v,LDBPluginV2* a){
 if(!a||v!=2||a->version!=2||a->size<sizeof(*a))return FALSE;
#ifdef LDGF_HEV2_INTEGRATION
 *a={sizeof(*a),2,ldgf::hev2::owner,LDB_CAP_LIFECYCLE|LDB_CAP_ORDERED,
     LDB_CAP_TELEMETRY|LDB_CAP_GPU_QUERY|LDB_CAP_PRESENT_ONCE,LDB_LIFECYCLE_MASK,start,observe,receive,beforeNative136};
#else
 *a={sizeof(*a),2,ldgf::hev2::owner,LDB_CAP_LIFECYCLE|LDB_CAP_ORDERED,LDB_CAP_TELEMETRY,
     LDB_LIFECYCLE_MASK,start,observe,receive,nullptr};
#endif
 return TRUE;
}

#if defined(LDGF_HEV2_INTEGRATION) && defined(LDGF_HEV2_GPU)
// Test-only completion pump: fixture paces its synthetic Presents without a
// timing sleep. Not exported by any shipped profile.
extern "C" __declspec(dllexport) void WINAPI Pump155(IDirect3DDevice9* device,
                                                   uint32_t id,uint64_t generation){
 if(!host.gpu||!device)return;
 LDBGpuContext c{};
 if(host.gpu->context(device,&c)!=S_OK||!c.device)return;
 poll155(*host.gpu,device,id,generation);
}
extern "C" __declspec(dllexport) void WINAPI Inspect155(unsigned long long* a){
 const auto& c=gpu155.counters();
 a[0]=c.allocated;a[1]=c.submitted;a[2]=c.completed;a[3]=c.busySkipped;
 a[4]=c.rejected;a[5]=c.failed;a[6]=c.resets;a[7]=c.discontinuous;
 a[8]=c.cameraPairs;a[9]=c.cameraFallbacks;
 a[10]=closes155;a[11]=status155.serial;a[12]=status155.state;a[13]=status155.checks;
 a[14]=checks155;a[15]=gpu155.poisoned()?1:0;a[16]=gpu155.ready()?1:0;
 a[17]=c.recordNs;a[18]=c.completionNs;a[19]=c.maxRecordNs;a[20]=c.maxCompletionNs;
}
#endif
#ifdef LDGF_HEV2_COPY
extern "C" __declspec(dllexport) void WINAPI Inspect149(unsigned* a){
 a[0]=unsigned(host.stats.attempts);a[1]=unsigned(host.stats.ok);
 a[2]=unsigned(joined122.serial);a[3]=joined122.sampleState;a[4]=joined122.sampleChecks;
 a[5]=unsigned(sample145.slot.phase());a[6]=records;a[7]=drops;a[8]=writing.load();
 a[9]=unsigned(joined122.callbacks);a[10]=sample145.ready;a[11]=unsigned(host.stats.invalid);
 a[12]=allocations153;a[13]=recycles153;a[14]=closes153;
}
#endif
