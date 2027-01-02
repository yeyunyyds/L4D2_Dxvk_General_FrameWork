// SPDX-License-Identifier: MIT
// C157 FieldFsr integration against the real pinned FidelityFX trial backend
// on lavapipe with validation layers. The Host GPU read token, borrowed
// surface ownership and fixture content are controlled test doubles. No game
// access and no generated presentation.
#include <vulkan/vulkan.h>
#ifndef VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT
#define VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT ((VkValidationFeatureEnableEXT)2)
#endif
#include "semantic_vulkan_fixture.h"
#include <hev2_gpu.h>
#include "../tools/hev2/field_fsr.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>
using namespace ldgf::hev2;
using namespace ldb_gpu;
using ldgf::core::Source;

static Driver* gDriver{};
static bool locked=false;
static unsigned flushes=0,locks=0;

struct SrcImage {
 Driver& d;VkImage image{};VkDeviceMemory mem{};VkImageView view{};
 VkFormat format{};VkImageAspectFlags aspect{};
 SrcImage(Driver& drv,VkFormat f,VkImageUsageFlags usage)
  :d(drv),format(f),aspect(f==VK_FORMAT_D24_UNORM_S8_UINT?
      (VkImageAspectFlags)(VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT):
      VK_IMAGE_ASPECT_COLOR_BIT){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=f;ci.extent={W,H,1};
  ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=usage;
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&image),"fixture image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(d.device,image,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;
  ai.memoryTypeIndex=d.memory(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&mem),"fixture memory");
  vkcheck(vkBindImageMemory(d.device,image,mem,0),"fixture bind");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=f;
  vi.subresourceRange={aspect,0,1,0,1};
  vkcheck(vkCreateImageView(d.device,&vi,nullptr,&view),"fixture view");
 }
 ~SrcImage(){
  vkDestroyImageView(d.device,view,nullptr);
  vkDestroyImage(d.device,image,nullptr);
  vkFreeMemory(d.device,mem,nullptr);
 }
};

struct Bridge : ReadDevice {
 void lockDevice()override{assert(false);}
 void unlockDevice()override{assert(false);}
 bool waitResource(IDirect3DResource9*,uint32_t)override{assert(false);return false;}
 HRESULT createImage(const void*,IDirect3DResource9**)override{return E_NOINTERFACE;}
 void prepareRead()override{flush();}
 void handles(void** i,void** p,void** d)override{
  *i=gDriver->instance;*p=gDriver->physical;*d=gDriver->device;
 }
 void queue(void** q,uint32_t* i,uint32_t* f)override{*q=gDriver->queue;*i=0;*f=gDriver->family;}
 void transition(void*,const void*,uint32_t,uint32_t)override{assert(false);}
 void flush()override{assert(!locked);++flushes;}
 void lockQueue()override{assert(!locked);locked=true;++locks;}
 void unlockQueue()override{assert(locked);locked=false;}
} bridge;
struct Dev : IDirect3DDevice9 {
 HRESULT QueryInterface(const GUID& id,void** out)override{
  if(id.a!=deviceId.a&&id.a!=readId.a){*out=nullptr;return E_NOINTERFACE;}
  *out=&bridge;bridge.AddRef();return S_OK;
 }
} dev;

struct Res {
 VkImage image{};VkFormat format{};VkImageLayout layout{};
 uint32_t width{},height{};
 HRESULT desc(D3DSURFACE_DESC* out)const{
  if(!out)return E_INVALIDARG;
  *out={width,height,0,format==VK_FORMAT_B8G8R8A8_UNORM?21u:75u};
  return S_OK;
 }
 HRESULT info(uint64_t* h,uint32_t* layoutOut,ImageInfo* info)const{
  if(!h||!layoutOut||!info)return E_INVALIDARG;
  *h=(uint64_t)image;*layoutOut=(uint32_t)layout;
  info->width=width;info->height=height;info->format=format;
  info->samples=info->mips=info->depth=info->layers=1;
  info->usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|
              VK_IMAGE_USAGE_SAMPLED_BIT;
  return S_OK;
 }
};
struct T : Texture {
 Res* r{};
 HRESULT QueryInterface(const GUID& id,void** out)override{
  if(id.a!=textureId.a){*out=nullptr;return E_NOINTERFACE;}
  *out=this;AddRef();return S_OK;
 }
 HRESULT image(uint64_t* h,uint32_t* layout,ImageInfo* info)override{
  return r->info(h,layout,info);
 }
};
struct S : IDirect3DSurface9 {
 Res* r{};
 T tex{};
 S(Res* res):r(res){tex.r=res;}
 HRESULT GetDevice(IDirect3DDevice9** p)override{*p=&dev;dev.AddRef();return S_OK;}
 uint32_t GetType()override{return D3DRTYPE_SURFACE;}
 HRESULT GetDesc(D3DSURFACE_DESC* out)override{return r->desc(out);}
 HRESULT QueryInterface(const GUID& id,void** out)override{
  if(id.a!=textureId.a){*out=nullptr;return E_NOINTERFACE;}
  *out=&tex;tex.AddRef();return S_OK;
 }
};
FARPROC GetProcAddress(HMODULE,const char* name){
 assert(!std::strcmp(name,"vkGetInstanceProcAddr"));
 return reinterpret_cast<FARPROC>(vkGetInstanceProcAddr);
}

static void check(bool ok,const char* reason){
 if(!ok)throw std::runtime_error(reason);
}
struct Sink {
 FieldFsr* fsr{};
 VkImage generated{};
 VkImageLayout generatedLayout{VK_IMAGE_LAYOUT_UNDEFINED};
 uint32_t records{};
 std::set<VkImage> images;
 static bool thunk(void* user,VkCommandBuffer cmd,const LDBGpuContext* ctx,
                   const FieldGpu::Outputs& out){
  auto& s=*static_cast<Sink*>(user);
  if(!s.fsr||!s.fsr->record(cmd,ctx,out))return false;
  s.generated=out.generated;s.generatedLayout=out.generatedLayout;
  s.images.insert(out.generated);++s.records;
  return true;
 }
};
static CameraFrame camera(uint64_t gen,uint32_t epoch,uint64_t serial,
                          float tx,float ty){
 CameraFrame f{};
 f.generation=gen;f.epoch=epoch;f.width=W;f.height=H;f.serial=serial;
 f.presented=false;f.cameraCandidate=true;
 const float aspect=float(W)/float(H);
 float P[16]{};
 P[0]=1.f/(std::tan(.5f)*aspect);P[5]=1.f/std::tan(.5f);
 P[10]=100.f/99.9f;P[11]=-10.f/99.9f;P[14]=1.f;
 float V[16]{1,0,0,tx, 0,1,0,ty, 0,0,1,0, 0,0,0,1};
 float VP[16]{};
 for(int r=0;r<4;++r)for(int c=0;c<4;++c){
  float value=0;
  for(int k=0;k<4;++k)value+=P[r*4+k]*V[k*4+c];
  VP[r*4+c]=value;
 }
 std::memcpy(f.worldToView.data(),V,sizeof(V));
 std::memcpy(f.worldToScreen.data(),VP,sizeof(VP));
 return f;
}
static FieldGpu::Capture waitComplete(const LDBGpuApi& api,FieldGpu& gpu,
                                      uint64_t generation){
 FieldGpu::Capture cap{};
 auto stop=std::chrono::steady_clock::now()+std::chrono::seconds(120);
 for(;;){
  auto p=gpu.poll(api,&dev,7,generation,cap);
  if(p==FieldGpu::Poll::Completed){ldb_gpu::poll();return cap;}
  if(p==FieldGpu::Poll::Invalid)throw std::runtime_error("field GPU poll invalid");
  if(std::chrono::steady_clock::now()>stop)throw std::runtime_error("field GPU poll timeout");
  std::this_thread::yield();
 }
}
static void checkGeneratedTile(Driver& d,VkImage image,VkImageLayout layout){
 check(image!=VK_NULL_HANDLE&&layout==VK_IMAGE_LAYOUT_GENERAL,
       "generated image/layout missing");
 Buffer tile(d,4u*4u*4u);
 d.begin();
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
 b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
 b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 VkBufferImageCopy region{};
 region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 region.imageOffset={int32_t(W/2-2),int32_t(H/2-2),0};
 region.imageExtent={4,4,1};
 vkCmdCopyImageToBuffer(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        tile.buffer,1,&region);
 b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
 b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
 vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
 d.submit();
 const auto* bytes=static_cast<const uint8_t*>(tile.mapped);
 bool nonzero=false;
 for(size_t i=0;i<4u*4u*4u;++i)if(bytes[i])nonzero=true;
 check(nonzero,"FSR generated output tile is all zero");
}

int main(int argc,char** argv){
 try{
  if(argc!=2)throw std::runtime_error("usage: c56_field_fsr libLDGFFsrTrial64.so");
  W=320;H=192;
  Driver d(true,true,-1,true);gDriver=&d;
  SrcImage colorImg(d,VK_FORMAT_B8G8R8A8_UNORM,
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  SrcImage depthImg(d,VK_FORMAT_D24_UNORM_S8_UINT,
    VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  {
   d.begin();
   VkImageMemoryBarrier cb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   cb.image=colorImg.image;cb.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
   cb.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   cb.srcAccessMask=0;cb.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   cb.srcQueueFamilyIndex=cb.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   cb.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&cb);
   VkClearColorValue clear{};clear.float32[0]=.25f;clear.float32[1]=.5f;
   clear.float32[2]=.75f;clear.float32[3]=1.f;
   VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdClearColorImage(d.cmd,colorImg.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        &clear,1,&cr);
   cb.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   cb.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   cb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;cb.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&cb);
   VkImageMemoryBarrier db{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   db.image=depthImg.image;db.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
   db.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   db.srcAccessMask=0;db.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   db.srcQueueFamilyIndex=db.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   db.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,1,0,1};
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&db);
   VkClearDepthStencilValue zc{};zc.depth=.75f;zc.stencil=0;
   vkCmdClearDepthStencilImage(d.cmd,depthImg.image,
     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&zc,1,&db.subresourceRange);
   db.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   db.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   db.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;db.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&db);
   d.submit();
  }
  Res colorRes{colorImg.image,colorImg.format,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,W,H};
  Res depthRes{depthImg.image,depthImg.format,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,W,H};
  S colorSurface(&colorRes),depthSurface(&depthRes);
  ReadScope scope(&dev,1);
  auto& api=*static_cast<const LDBGpuApi*>(queryInterface(LDB_GPU_V2,1));
  LDBGpuContext ctx{};
  check(api.context(&dev,&ctx)==S_OK&&ctx.device,"context");
  FieldFsr fsr;
  check(fsr.open(ctx,argv[1])&&fsr.loaded()&&!fsr.unavailable(),"FSR library open");
  FieldGpu gpu;
  struct CloseGuard{FieldGpu& g;FieldFsr& f;VkDevice d;
   ~CloseGuard(){if(f.loaded()||f.active())f.close(d);if(g.ready())g.close(d);}} guard{gpu,fsr,(VkDevice)ctx.device};
  check(gpu.init(ctx),"gpu init");
  Sink sink{&fsr};
  auto makeSource=[](uint64_t gen,uint64_t serial){
   return Source{gen,3,serial,W,H};
  };
  auto run=[&](uint64_t render,uint64_t gen,uint64_t serial,uint64_t camSerial,
               float tx,float ty,bool qualified,float interval){
   const Source src=makeSource(gen,serial);
   const CameraFrame cam=camera(gen,3,camSerial,tx,ty);
   const auto issue=gpu.submit(api,&dev,7,gen,render,src,&colorSurface,&depthSurface,
     &cam,qualified,Sink::thunk,&sink,interval);
   check(issue==FieldGpu::Issue::Submitted,"submit");
   gpu.presented(render,true);
   auto cap=waitComplete(api,gpu,gen);
   check(cap.serial==serial,"capture serial");
   return cap;
  };
  // Frame 1: first capture has no adjacent camera pair, so FSR skips it.
  run(1,1,1,1,-8.f/W,-4.f/H,true,16.667f);
  check(fsr.counters().recorded==0&&fsr.counters().skippedNoCamera==1,
        "frame1 FSR no-camera skip");
  // Frame 2: adjacent camera -> first real dispatch seeds history.
  run(2,1,2,2,-16.f/W,-8.f/H,true,16.667f);
  check(fsr.counters().recorded==1&&fsr.counters().resets==1&&
        fsr.counters().lastDispatches==1,"frame2 first dispatch");
  checkGeneratedTile(d,sink.generated,sink.generatedLayout);
  // Frame 3: continuous history, no reset.
  run(3,1,3,3,-24.f/W,-12.f/H,true,16.667f);
  check(fsr.counters().recorded==2&&fsr.counters().resets==1&&
        fsr.counters().lastDispatches==2,"frame3 continuous dispatch");
  // Frame 4: serial gap resets FieldGpu camera history; FSR skips.
  run(4,1,6,6,-8.f/W,-4.f/H,true,16.667f);
  check(fsr.counters().recorded==2&&fsr.counters().skippedNoCamera==2,
        "frame4 gap skip");
  // Frame 5: adjacent after gap; FSR resets history for missing serial.
  run(5,1,7,7,-16.f/W,-8.f/H,true,16.667f);
  check(fsr.counters().recorded==3&&fsr.counters().resets==2&&
        fsr.counters().lastDispatches==3,"frame5 reset-history dispatch");
  // Frame 6: continuous again.
  run(6,1,8,8,-24.f/W,-12.f/H,true,16.667f);
  check(fsr.counters().recorded==4&&fsr.counters().resets==2,
        "frame6 dispatch");
  // Frame 7: invalid actual interval is rejected without dispatch.
  run(7,1,9,9,-8.f/W,-4.f/H,true,0.5f);
  check(fsr.counters().recorded==4&&fsr.counters().skippedInterval==1,
        "invalid interval skip");
  // Frame 8: new device generation resets capture history; FSR skips.
  run(8,2,10,10,-8.f/W,-4.f/H,true,16.667f);
  check(fsr.counters().recorded==4&&fsr.counters().skippedNoCamera==3,
        "generation reset capture skip");
  // Frame 9: generation change recreates SDK context before dispatch.
  run(9,2,11,11,-16.f/W,-8.f/H,true,16.667f);
  check(fsr.counters().recorded==5&&fsr.counters().resets==3&&
        fsr.counters().contextsCreated==2&&fsr.counters().contextDestroys==1&&
        fsr.counters().lastDispatches==1,"generation recreate dispatch");
  checkGeneratedTile(d,sink.generated,sink.generatedLayout);
  check(fsr.counters().failed==0&&!fsr.poisoned(),"FSR failure counters");
  check(sink.images.size()==2,"distinct private outputs");
  check(sink.records==9,"sink capture records");
  check(gpu.counters().submitted==9&&gpu.counters().completed==9&&
        gpu.counters().failed==0&&gpu.counters().allocated==1,"field counters");
  check(fsr.counters().cpuRecordNs>0&&
        fsr.counters().maxRecordNs<=fsr.counters().cpuRecordNs,"FSR CPU timing");
  fsr.close((VkDevice)ctx.device);
  check(!fsr.active()&&fsr.counters().contextDestroys==2,"FSR close context");
  gpu.close((VkDevice)ctx.device);
  fsr.unload();
  check(!fsr.loaded(),"FSR unload");
  check(!validationErrors.load(),"Vulkan validation errors");
  std::puts("C157_FIELD_CASES_PASS real_sdk=1 real_vulkan=1 lavapipe=1 "
            "prehud_candidate=1 camera_motion=1 reset=1 generation_recreate=1 "
            "interval_reject=1 distinct_outputs=2");
  std::puts("C157_FIELD_FSR_PASS recorded=5 resets=3 contexts_created=2 "
            "validation=0 generated_present=0 hud_certified=0");
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
