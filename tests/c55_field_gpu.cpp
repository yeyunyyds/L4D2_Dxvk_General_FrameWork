// SPDX-License-Identifier: MIT
// C155 FieldGpu integration: real pinned HEV2 submitRead service, real
// Vulkan (lavapipe) compute/copy and validation layers. Only the D3D9 device/
// surface ownership side and the fixture content are test doubles. No game
// access, no SDK dispatch, no generated presentation.
#include <vulkan/vulkan.h>
#ifndef VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT
#define VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT ((VkValidationFeatureEnableEXT)2)
#endif
#include "semantic_vulkan_fixture.h"
#include <hev2_gpu.h>
#include "../tools/hev2/field_gpu.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
using namespace ldgf::hev2;
using namespace ldb_gpu;
using ldgf::core::Source;

static Driver* gDriver{};
static bool gUsableSrc=true;
static VkImageLayout gSourceColorLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
static VkImageLayout gSourceDepthLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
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
  if(!gUsableSrc&&format==VK_FORMAT_B8G8R8A8_UNORM)
   info->usage&=~VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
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
struct Readback {
 Driver& d;
 Buffer color,depth,motion;
 Readback(Driver& drv):d(drv),color(drv,size_t(W)*H*4),
   depth(drv,size_t(W)*H*4),motion(drv,size_t(W)*H*8){}
 bool sink(VkCommandBuffer cmd,const LDBGpuContext* ctx,
           const FieldGpu::Outputs& out){
  if(!cmd||!ctx||!ctx->device||ctx->device!=d.device)return false;
  struct Copy {VkImage image;VkImageLayout layout;VkAccessFlags access;
               VkBuffer buffer;};
  const Copy items[3]={
   {out.color,out.colorLayout,VK_ACCESS_SHADER_READ_BIT,color.buffer},
   {out.depth,out.depthLayout,VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT,
    depth.buffer},
   {out.motion,out.motionLayout,VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT,
    motion.buffer}};
  for(const auto& c:items){
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.image=c.image;b.oldLayout=c.layout;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcAccessMask=c.access;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   VkBufferImageCopy region{};
   region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   region.imageExtent={W,H,1};
   vkCmdCopyImageToBuffer(cmd,c.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          c.buffer,1,&region);
   b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.newLayout=c.layout;
   b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b.dstAccessMask=c.access;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
  }
  VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                       0,1,&host,0,nullptr,0,nullptr);
  return true;
 }
 static bool thunk(void* user,VkCommandBuffer cmd,const LDBGpuContext* ctx,
                   const FieldGpu::Outputs& out){
  return static_cast<Readback*>(user)->sink(cmd,ctx,out);
 }
};

static CameraFrame camera(uint64_t gen,uint32_t epoch,uint64_t serial,
                          float tx,float ty){
 CameraFrame f{};
 f.generation=gen;f.epoch=epoch;f.width=W;f.height=H;f.serial=serial;
 f.presented=false;f.cameraCandidate=true;
 f.worldToView={1,0,0,tx, 0,1,0,ty, 0,0,1,0, 0,0,0,1};
 f.worldToScreen=f.worldToView;
 return f;
}
static bool near(float a,float b,float eps=0.002f){
 return std::isfinite(a)&&std::fabs(a-b)<eps;
}
static void checkColor(const Readback& rb){
 auto* p=static_cast<const uint8_t*>(rb.color.mapped);
 for(size_t i=0;i<size_t(W)*H;++i){
  const auto* q=p+i*4;
  // Source was cleared as linear BGRA R=.25 G=.5 B=.75 A=1.
  if(std::abs(int(q[0])-64)>1||std::abs(int(q[1])-128)>1||
     std::abs(int(q[2])-191)>1||q[3]!=255)
   throw std::runtime_error("color conversion mismatch at "+std::to_string(i));
 }
}
static void checkDepth(const Readback& rb,float z=0.75f){
 auto* p=static_cast<const float*>(rb.depth.mapped);
 for(size_t i=0;i<size_t(W)*H;++i)
  if(!near(p[i],z,0.001f))throw std::runtime_error("depth conversion mismatch");
}
static void checkMotion(const Readback& rb,const CameraFrame& prev,
                        const CameraFrame& cur,bool cameraValid,bool adjacent,
                        bool qualified=true){
 CameraPush push{};
 CameraFrame prevCopy=prev;prevCopy.presented=true;
 const bool prepared=prepareCameraPush(prevCopy,cur,push,qualified);
 if(adjacent&&prepared!=cameraValid)
  throw std::runtime_error("camera oracle disagreement");
 auto* mv=static_cast<const float*>(rb.motion.mapped);
 for(uint32_t y=0;y<H;y+=7)for(uint32_t x=0;x<W;x+=11){
  float vx=0,vy=0;
  if(adjacent&&cameraValid&&prepared){
   const float z=0.75f;
   const float ndcX=((float(x)+.5f)/W)*2.f-1.f;
   const float ndcY=((float(y)+.5f)/H)*2.f-1.f;
   const float v[4]={ndcX,-ndcY,z,1.f};
   float h[4]{};
   for(unsigned i=0;i<4;++i)
    for(unsigned k=0;k<4;++k)h[i]+=push.rows[i*4+k]*v[k];
   if(h[3]>1e-8f){
    const float dx=h[0]/h[3],dy=h[1]/h[3],dz=h[2]/h[3];
    if(dz>=0.f&&dz<=1.f&&std::fabs(dx)<=1.f&&std::fabs(dy)<=1.f){
     const float px=(dx+1.f)*.5f*W,py=(1.f-dy)*.5f*H;
     const int ox=int(std::floor(px)),oy=int(std::floor(py));
     if(ox>=0&&oy>=0&&ox<int(W)&&oy<int(H)&&std::fabs(0.75f-dz)<=0.003f){
      vx=px-(float(x)+.5f);vy=py-(float(y)+.5f);
     }
    }
   }
  }
  const size_t i=size_t(y)*W+x;
  if(!near(mv[2*i],vx)||!near(mv[2*i+1],vy))
   throw std::runtime_error("motion mismatch at "+std::to_string(x)+","+
     std::to_string(y)+" got "+std::to_string(mv[2*i])+","+
     std::to_string(mv[2*i+1])+" want "+std::to_string(vx)+","+std::to_string(vy));
 }
}
static FieldGpu::Capture waitComplete(const LDBGpuApi& api,FieldGpu& gpu){
 FieldGpu::Capture cap{};
 auto stop=std::chrono::steady_clock::now()+std::chrono::seconds(10);
 for(;;){
  auto p=gpu.poll(api,&dev,7,1,cap);
  if(p==FieldGpu::Poll::Completed){ldb_gpu::poll();return cap;}
  if(p==FieldGpu::Poll::Invalid)throw std::runtime_error("field GPU poll invalid");
  if(std::chrono::steady_clock::now()>stop)throw std::runtime_error("field GPU poll timeout");
  std::this_thread::yield();
 }
}

int main(){
 try{
  Driver d(true,true);gDriver=&d;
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
   cb.newLayout=gSourceColorLayout;cb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   cb.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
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
   db.newLayout=gSourceDepthLayout;db.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   db.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&db);
   d.submit();
  }
  Res colorRes{colorImg.image,colorImg.format,gSourceColorLayout,W,H};
  Res depthRes{depthImg.image,depthImg.format,gSourceDepthLayout,W,H};
  S colorSurface(&colorRes),depthSurface(&depthRes);
  ReadScope scope(&dev,1);
  auto& api=*static_cast<const LDBGpuApi*>(queryInterface(LDB_GPU_V2,1));
  LDBGpuContext ctx{};
  check(api.context(&dev,&ctx)==S_OK&&ctx.device,"context");
  FieldGpu gpu;
  struct CloseGuard{FieldGpu& g;VkDevice d;~CloseGuard(){if(g.ready())g.close(d);}} guard{gpu,(VkDevice)ctx.device};
  check(gpu.init(ctx),"gpu init");
  Readback rb(d);
  auto makeSource=[](uint64_t serial,uint32_t width=W,uint32_t height=H){
   return Source{1,3,serial,width,height};
  };
  auto submit=[&](uint64_t render,const Source& src,const CameraFrame& cam,bool qualified){
   return gpu.submit(api,&dev,7,1,render,src,&colorSurface,&depthSurface,&cam,
                     qualified,&Readback::thunk,&rb);
  };
  // Frame 1: fresh history seeds depth and zeroes motion.
  const CameraFrame cam1=camera(1,3,1,-8.f/W,-4.f/H);
  check(submit(1,makeSource(1),cam1,true)==FieldGpu::Issue::Submitted,"frame1 submit");
  gpu.presented(1,true);
  auto cap=waitComplete(api,gpu);
  check(cap.serial==1&&!cap.historyAdjacent&&!cap.cameraValid,"frame1 capture");
  checkColor(rb);checkDepth(rb);checkMotion(rb,cam1,cam1,false,false);
  check(gpu.counters().submitted==1&&gpu.counters().completed==1&&
        gpu.counters().allocated==1&&!gpu.counters().generated,"frame1 counters");
  // Frame 2: adjacent pair with valid rigid camera translation.
  const CameraFrame cam2=camera(1,3,2,-16.f/W,-8.f/H);
  check(submit(2,makeSource(2),cam2,true)==FieldGpu::Issue::Submitted,"frame2 submit");
  // Busy frame must be skipped without consuming a token or poisoning.
  check(submit(3,makeSource(3),camera(1,3,3,-24.f/W,-12.f/H),true)==FieldGpu::Issue::Busy,
        "busy skip");
  check(gpu.counters().busySkipped==1&&gpu.occupied(),"busy counters");
  gpu.presented(2,true);
  cap=waitComplete(api,gpu);
  check(cap.serial==2&&cap.historyAdjacent&&cap.cameraValid,"frame2 capture");
  checkColor(rb);checkDepth(rb);checkMotion(rb,cam1,cam2,true,true);
  // Frame 3: another adjacent camera pair.
  const CameraFrame cam3=camera(1,3,3,-24.f/W,-12.f/H);
  check(submit(3,makeSource(3),cam3,true)==FieldGpu::Issue::Submitted,"frame3 submit");
  gpu.presented(3,true);
  cap=waitComplete(api,gpu);
  check(cap.serial==3&&cap.historyAdjacent&&cap.cameraValid,"frame3 capture");
  checkMotion(rb,cam2,cam3,true,true);
  // Frame 4: serial gap forces history reset, seeds depth, zero motion.
  const CameraFrame cam4=camera(1,3,6,-8.f/W,-4.f/H);
  check(submit(4,makeSource(6),cam4,true)==FieldGpu::Issue::Submitted,"frame4 submit");
  gpu.presented(4,true);
  cap=waitComplete(api,gpu);
  check(cap.serial==6&&!cap.historyAdjacent&&!cap.cameraValid,"frame4 capture");
  checkColor(rb);checkDepth(rb);checkMotion(rb,cam4,cam4,false,false);
  check(gpu.counters().resets==1&&gpu.counters().discontinuous==1,"reset counters");
  // Frame 5: adjacent history but unqualified current camera -> zero motion.
  const CameraFrame cam5=camera(1,3,7,-16.f/W,-8.f/H);
  check(submit(5,makeSource(7),cam5,false)==FieldGpu::Issue::Submitted,"frame5 submit");
  cap=waitComplete(api,gpu);
  check(cap.serial==7&&cap.historyAdjacent&&!cap.cameraValid,"frame5 capture");
  checkColor(rb);checkDepth(rb);checkMotion(rb,cam4,cam5,false,true,false);
  check(gpu.counters().cameraFallbacks==1,"fallback counters");
  // Frame 6: next qualified camera recovers the pair after native Present.
  gpu.presented(5,true);
  const CameraFrame cam6=camera(1,3,8,-24.f/W,-12.f/H);
  check(submit(6,makeSource(8),cam6,true)==FieldGpu::Issue::Submitted,"frame6 submit");
  gpu.presented(6,true);
  cap=waitComplete(api,gpu);
  check(cap.serial==8&&cap.historyAdjacent&&cap.cameraValid,"frame6 capture");
  checkColor(rb);checkDepth(rb);checkMotion(rb,cam5,cam6,true,true);
  check(gpu.counters().cameraPairs==3&&gpu.counters().submitted==6&&
        gpu.counters().completed==6,"camera counters");
  // Fault injection: rejected borrowed input poisons the profile; no retry.
  gUsableSrc=false;
  const auto failed=submit(7,makeSource(9),camera(1,3,9,-8.f/W,-4.f/H),true);
  gUsableSrc=true;
  check(failed==FieldGpu::Issue::Poisoned&&gpu.poisoned(),"record rejection poison");
  check(submit(8,makeSource(10),camera(1,3,10,-8.f/W,-4.f/H),true)==
        FieldGpu::Issue::Poisoned,"poison sticky");
  check(gpu.counters().failed==1&&gpu.counters().completed==6,"failure counters");
  gpu.close((VkDevice)ctx.device);
  check(!gpu.ready()&&!gpu.poisoned()&&!gpu.occupied(),"close state");
  // Recreate the profile on the same live device and verify fresh history.
  check(gpu.init(ctx),"gpu reinit");
  check(submit(10,makeSource(1),cam1,true)==FieldGpu::Issue::Submitted,"reinit submit");
  gpu.presented(10,true);
  cap=waitComplete(api,gpu);
  check(cap.serial==1&&!cap.historyAdjacent,"reinit capture");
  checkColor(rb);checkDepth(rb);checkMotion(rb,cam1,cam1,false,false);
  check(gpu.counters().allocated==2&&gpu.counters().submitted==7&&
        gpu.counters().completed==7,"reinit counters");
  // Fixed extent: a mismatched source is rejected and poisons the profile.
  check(submit(11,makeSource(2,W+1,H),camera(1,3,2,-8.f/W,-4.f/H),true)==
        FieldGpu::Issue::Invalid,"extent reject");
  check(gpu.poisoned()&&gpu.counters().rejected==1&&gpu.counters().failed==2,
        "extent poison counters");
  gpu.close((VkDevice)ctx.device);
  check(!validationErrors.load(),"Vulkan validation errors");
  std::puts("C155_FIELD_CASES_PASS color=1 depth=1 motion=1 seed=1 reset=1 busy=1 fallback=1 poison=1 reinit=1");
  std::puts("C155_FIELD_GPU_PASS submitread=1 lavapipe=1 validation=0 generated=0 sdk=0");
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
