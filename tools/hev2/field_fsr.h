// SPDX-License-Identifier: MIT
#pragma once
// Production-facing FSR3 stream owner for LDGF HEV2.
//
// This component binds the real pinned FidelityFX trial backend
// (LdbFsrGetInterface create/destroy + LdgfFsrGetSceneStreamInterface record)
// to GPU-private FieldGpu outputs. It never submits, waits, presents or reads
// back pixels: the Host GPU update token remains the only completion authority.
// One SDK context is kept for an adjacent source sequence; extent, device,
// generation or backward-serial changes destroy/recreate it, and history is
// reset on every discontinuity. A failed SDK dispatch poisons the context and
// returns false so FieldGpu aborts the partially recorded command buffer.
// Inputs remain pre-HUD/world-color and camera-motion CANDIDATES; generated
// output is private and is not presented by this component.
#include <ldb_gpu.h>
#include "field_gpu.h"
#include "../fsr_backend_api.h"
#include "../ldgf_fsr_stream_api.h"
#include "../../integration/ldb/fsr_camera.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace ldgf::hev2 {
class FieldFsr {
public:
 struct Counters {
  uint64_t loadAttempts{},loadFailures{},contextsCreated{},contextDestroys{},
           contextFailures{},recorded{},skippedNoCamera{},skippedRejected{},
           skippedInterval{},failed{},resets{},poisoned{},cpuRecordNs{},
           maxRecordNs{},lastDispatches{};
 };
 struct Status {
  uint64_t generation{},epoch{},serial{},dispatches{};
  uint32_t width{},height{},state{};
 };
#ifdef _WIN32
 using PathChar=wchar_t;
#else
 using PathChar=char;
#endif
 static constexpr const PathChar* defaultLibrary() noexcept
#ifdef _WIN32
 { return L"LDGFFsrTrial64.dll"; }
#else
 { return "libLDGFFsrTrial64.so"; }
#endif
 FieldFsr()=default;
 FieldFsr(const FieldFsr&)=delete;
 FieldFsr& operator=(const FieldFsr&)=delete;
 // The Host must call close() while the Vulkan device is still alive and after
 // outstanding GPU work has drained (or been confirmed lost). No Vulkan or SDK
 // call is made from this destructor.
 ~FieldFsr(){/* Host owns close/unload ordering. */}
 bool load(const PathChar* path=nullptr)noexcept{
  if(module_)return loaded_;
  if(disabled_)return false;
  ++counters_.loadAttempts;
  void* module=nullptr;
#ifdef _WIN32
  module=LoadLibraryW(path?path:defaultLibrary());
#else
  module=dlopen(path?path:defaultLibrary(),RTLD_NOW|RTLD_LOCAL);
#endif
  if(!module){++counters_.loadFailures;disabled_=true;return false;}
  auto sym=[&](const char* name)->void*{
#ifdef _WIN32
   return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(module),name));
#else
   return dlsym(module,name);
#endif
  };
  LegacyGet legacyGet=nullptr;
  StreamGet streamGet=nullptr;
  static_assert(sizeof(legacyGet)==sizeof(void*),"function pointer ABI");
  std::memcpy(&legacyGet,sym("LdbFsrGetInterface"),sizeof(legacyGet));
  std::memcpy(&streamGet,sym("LdgfFsrGetSceneStreamInterface"),sizeof(streamGet));
  if(!legacyGet||!streamGet){
   ++counters_.loadFailures;
#ifdef _WIN32
   FreeLibrary(static_cast<HMODULE>(module));
#else
   dlclose(module);
#endif
   disabled_=true;return false;
  }
  const auto* legacy=legacyGet(LDB_FSR_API_VERSION);
  const auto* stream=streamGet(ldgf_fsr_stream::Version);
  const bool bad=!legacy||legacy->version!=LDB_FSR_API_VERSION||
     legacy->size<sizeof(LdbFsrApi)||!legacy->create||!legacy->destroy||
     !stream||stream->version!=ldgf_fsr_stream::Version||
     stream->size!=sizeof(ldgf_fsr_stream::Api)||!stream->record||
     streamGet(ldgf_fsr_stream::Version+1)!=nullptr;
  if(bad){
   ++counters_.loadFailures;
#ifdef _WIN32
   FreeLibrary(static_cast<HMODULE>(module));
#else
   dlclose(module);
#endif
   disabled_=true;return false;
  }
  module_=module;legacy_=legacy;stream_=stream;loaded_=true;
  return true;
 }
 bool open(const LDBGpuContext& ctx,const PathChar* path=nullptr)noexcept{
  if(!ctx.device||!ctx.physicalDevice)return false;
  if(device_&&(device_!=(VkDevice)ctx.device||physical_!=(VkPhysicalDevice)ctx.physicalDevice)){
   // The Host must close on the previous live device before switching. Refuse
   // to destroy an old context against a new device handle.
   disabled_=true;return false;
  }
  didOpen_=true;
  device_=reinterpret_cast<VkDevice>(ctx.device);
  physical_=reinterpret_cast<VkPhysicalDevice>(ctx.physicalDevice);
  instance_=reinterpret_cast<VkInstance>(ctx.instance);
  return load(path);
 }
 void close(VkDevice device)noexcept{
  if(!device||!device_||device!=device_)return;
  destroyContext();
  device_=nullptr;physical_=nullptr;instance_=nullptr;
  width_=height_=0;
  haveStream_=false;streamGeneration_=lastSerial_=lastEpoch_=0;
  poisoned_=false;didOpen_=false;
  // A missing/bad library is retried after Reset/device recreation; a loaded
  // library stays resident and ready. A failed SDK context creation is retried.
  if(!loaded_)disabled_=false;
 }
 void unload()noexcept{
  if(context_&&device_)destroyContext();
  if(module_){
#ifdef _WIN32
   FreeLibrary(static_cast<HMODULE>(module_));
#else
   dlclose(module_);
#endif
  }
  module_=nullptr;legacy_=nullptr;stream_=nullptr;
  loaded_=false;disabled_=false;poisoned_=false;didOpen_=false;
  device_=nullptr;physical_=nullptr;instance_=nullptr;
  width_=height_=0;haveStream_=false;
 }
 bool loaded()const noexcept{return loaded_;}
 bool active()const noexcept{return context_!=nullptr;}
 bool poisoned()const noexcept{return poisoned_;}
 bool unavailable()const noexcept{return !loaded_&&disabled_;}
 const Counters& counters()const noexcept{return counters_;}
 const Status& status()const noexcept{return status_;}
 void resetCounters()noexcept{counters_={};status_={};}
 static bool thunk(void* user,VkCommandBuffer cmd,const LDBGpuContext* ctx,
                   const FieldGpu::Outputs& out)noexcept{
  return static_cast<FieldFsr*>(user)->record(cmd,ctx,out);
 }
 // FieldGpu RecordSink. Returning true on an admission skip lets capture keep
 // running; returning false only on an actual SDK dispatch failure aborts the
 // partially recorded command buffer and poisons FieldGpu.
 bool record(VkCommandBuffer cmd,const LDBGpuContext* ctx,
             const FieldGpu::Outputs& out)noexcept{
  if(!loaded_||!stream_||!legacy_||!ctx)return true;
  if(disabled_||poisoned_)return true;
  const auto status=[&](uint32_t state){
   status_.generation=out.generation;status_.epoch=out.epoch;
   status_.serial=out.serial;status_.width=out.width;status_.height=out.height;
   status_.state=state;status_.dispatches=counters_.lastDispatches;
  };
  if(!didOpen_||!cmd||!ctx->device||ctx->device!=(void*)device_||
     ctx->physicalDevice!=(void*)physical_){
   ++counters_.skippedRejected;status(4);return true;
  }
  const bool imagesOk=out.width>=64&&out.height>=64&&
     out.width<=4096&&out.height<=4096&&
     out.color&&out.depth&&out.motion&&out.generated&&
     out.color!=out.depth&&out.color!=out.motion&&out.color!=out.generated&&
     out.depth!=out.motion&&out.depth!=out.generated&&out.motion!=out.generated&&
     out.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
     out.depthLayout==VK_IMAGE_LAYOUT_GENERAL&&
     out.motionLayout==VK_IMAGE_LAYOUT_GENERAL&&
     out.generatedLayout==VK_IMAGE_LAYOUT_GENERAL&&
     out.generation&&out.epoch&&out.serial;
  if(!imagesOk){++counters_.skippedRejected;status(4);return true;}
  if(!out.cameraValid||!out.historyAdjacent||!out.cameraAssoc){
   ++counters_.skippedNoCamera;status(2);return true;
  }
  if(!std::isfinite(out.frameTimeMs)||out.frameTimeMs<1.f||
     out.frameTimeMs>250.f){
   ++counters_.skippedInterval;status(3);return true;
  }
  float vp[16]{};
  std::memcpy(vp,out.viewProjection,sizeof(vp));
  bool finite=true;
  for(float value:vp)if(!std::isfinite(value))finite=false;
  ldb_camera::Matrix matrix{};
  std::memcpy(matrix.data(),vp,sizeof(vp));
  ldb_fsr::Camera camera{};
  if(!finite||!ldb_fsr::cameraFromViewProjection(matrix,.0254f,camera)){
   ++counters_.skippedRejected;status(4);return true;
  }
  if(!context_||device_!=(VkDevice)ctx->device||
     physical_!=(VkPhysicalDevice)ctx->physicalDevice||
     width_!=out.width||height_!=out.height){
   destroyContext();
   if(!createContext(out.width,out.height)){status(7);return true;}
  }
  // The SDK stream rejects generation changes and serial regression within
  // one context. Recreate the context before dispatching such a transition.
  if(haveStream_&&(out.generation!=streamGeneration_||out.serial<=lastSerial_)){
   destroyContext();
   if(!createContext(out.width,out.height)){status(7);return true;}
  }
  const bool resetHistory=!haveStream_||out.serial!=lastSerial_+1||
     out.epoch!=lastEpoch_;
  ldgf_fsr_stream::Frame frame{};
  frame.size=sizeof(frame);frame.version=ldgf_fsr_stream::Version;
  frame.width=out.width;frame.height=out.height;
  frame.flags=ldgf_fsr_stream::Required;
  frame.generation=out.generation;frame.frame=out.serial;
  frame.color=out.color;frame.depth=out.depth;frame.motion=out.motion;
  frame.output=out.generated;
  std::memcpy(frame.viewProjection,out.viewProjection,
              sizeof(frame.viewProjection));
  frame.frameTimeMs=out.frameTimeMs;
  frame.resetHistory=resetHistory?1u:0u;
  char error[512]{};
  const auto begin=nowNs();
  const int result=stream_->record(context_,cmd,&frame,error,sizeof(error));
  const auto took=nowNs()-begin;
  counters_.cpuRecordNs+=took;
  if(took>counters_.maxRecordNs)counters_.maxRecordNs=took;
  if(result<=0){
   ++counters_.failed;++counters_.poisoned;
   poisoned_=true;status(6);
   return false;
  }
  if(resetHistory)++counters_.resets;
  ++counters_.recorded;
  counters_.lastDispatches=uint64_t(result);
  haveStream_=true;streamGeneration_=out.generation;
  lastSerial_=out.serial;lastEpoch_=out.epoch;
  status(1);
  return true;
 }
private:
 using LegacyGet=const LdbFsrApi*(*)(uint32_t);
 using StreamGet=const ldgf_fsr_stream::Api*(*)(uint32_t);
 static uint64_t nowNs()noexcept{
  using namespace std::chrono;
  return static_cast<uint64_t>(duration_cast<nanoseconds>(
     steady_clock::now().time_since_epoch()).count());
 }
 bool createContext(uint32_t width,uint32_t height)noexcept{
  if(!legacy_||!legacy_->create||!device_||!physical_)return false;
  char error[512]{};
  void* context=nullptr;
  const int code=legacy_->create(device_,physical_,width,height,&context,
                                 error,sizeof(error));
  if(code!=0||!context){
   ++counters_.contextFailures;disabled_=true;
   return false;
  }
  context_=context;width_=width;height_=height;
  haveStream_=false;
  ++counters_.contextsCreated;
  return true;
 }
 void destroyContext()noexcept{
  if(context_&&legacy_&&legacy_->destroy){
   legacy_->destroy(context_);
   ++counters_.contextDestroys;
  }
  context_=nullptr;
  haveStream_=false;
 }
 void* module_{};
 const LdbFsrApi* legacy_{};
 const ldgf_fsr_stream::Api* stream_{};
 VkInstance instance_{};
 VkPhysicalDevice physical_{};
 VkDevice device_{};
 uint32_t width_{},height_{};
 void* context_{};
 bool loaded_{},disabled_{},poisoned_{},didOpen_{};
 bool haveStream_{};
 uint64_t streamGeneration_{},lastSerial_{},lastEpoch_{};
 Counters counters_{};
 Status status_{};
};
} // namespace ldgf::hev2
