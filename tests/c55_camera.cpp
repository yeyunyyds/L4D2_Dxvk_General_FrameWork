// SPDX-License-Identifier: MIT
// C156 camera reconstruction component: CPU history/admission contract plus a
// real Vulkan (lavapipe) execution of the extracted camera compute shader on
// synthetic D24S8 depth. No game images, no SDK dispatch, no display.
#include <vulkan/vulkan.h>
#ifndef VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT
#define VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT ((VkValidationFeatureEnableEXT)2)
#endif
#include "semantic_vulkan_fixture.h"
#include "../tools/hev2/camera_inputs.h"
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace ldgf::hev2;
static CameraFrame validFrame(uint64_t gen,uint32_t epoch,uint64_t serial,
                              uint32_t w=64,uint32_t h=48,bool presented=true){
 CameraFrame f{};f.generation=gen;f.epoch=epoch;f.width=w;f.height=h;f.serial=serial;
 f.presented=presented;f.cameraCandidate=true;
 f.worldToScreen={1,0,0,0, 0,1,0,0, 0,0,1,-1, 0,0,1,0};
 f.worldToView={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
 return f;
}
static void cpuCases(){
 CameraPush push{};
 auto a=validFrame(3,7,10),b=validFrame(3,7,11);
 if(!prepareCameraPush(a,b,push))throw std::runtime_error("adjacent identity rejected");
 if(push.flags[0]!=1||push.rows[0]!=1||push.rows[5]!=1||push.rows[10]!=1||push.rows[15]!=1)
  throw std::runtime_error("identity push");
 // Translation produces the exact prev*inv(cur) rows and never accepts
 // unpaired/unqualified camera/history.
 b.worldToScreen[3]=.125f;b.worldToScreen[7]=-.25f;
 b.worldToView[3]=.125f;b.worldToView[7]=-.25f;
 float expected[16]{};
 if(!ldgf_depth::transform(b.worldToScreen.data(),a.worldToScreen.data(),expected))
  throw std::runtime_error("oracle transform");
 if(!prepareCameraPush(a,b,push))throw std::runtime_error("translation rejected");
 for(unsigned i=0;i<16;++i)if(std::fabs(push.rows[i]-expected[i])>.0001f)
  throw std::runtime_error("translation push");
 auto fail=[&](CameraFrame p,CameraFrame c,bool qualified=false){
  CameraPush zero{};
  if(prepareCameraPush(p,c,zero,qualified)||zero.flags[0]||zero.rows[0]||
     zero.rows[3]||zero.rows[7])throw std::runtime_error("invalid camera pair accepted");
 };
 auto p=a,c=b;
 c=validFrame(4,7,11);fail(p,c);
 c=validFrame(3,8,11);fail(p,c);
 c=validFrame(3,7,12);fail(p,c);
 c=validFrame(3,7,10);fail(p,c);
 c=validFrame(3,7,11,80,48);fail(p,c);
 c=validFrame(3,7,11,64,64);fail(p,c);
 c=validFrame(3,7,11,64,48,false);fail(p,c);
 c=validFrame(3,7,11,64,48,false);
 if(!prepareCameraPush(p,c,push,true)||push.flags[0]!=1)throw std::runtime_error("pre-present qualification");
 c=b;c.cameraCandidate=false;fail(p,c);
 p=a;p.presented=false;fail(p,b);
 p=a;c=b;c.worldToView[0]=2.f;c.worldToScreen[0]=2.f;fail(p,c);
 c=b;c.worldToScreen[5]=1.2f;c.worldToView[5]=1.2f;fail(p,c);
 c=b;c.worldToScreen[0]=std::nanf("");fail(p,c);
 // Association requires the paired stage witness and exact extent.
 ldgf_bridge::F7EngineCameraWitness w{};
 w.width=64;w.height=48;w.epoch=7;w.thread=9;w.serial=11;
 w.status=ldgf_bridge::F7EngineCameraReady;
 w.worldToScreen[0]=w.worldToScreen[5]=w.worldToScreen[15]=1;
 w.worldToView[0]=w.worldToView[5]=w.worldToView[10]=w.worldToView[15]=1;
 ldgf_bridge::F7StageWitness s{};
 s.width=64;s.height=48;s.epoch=7;s.thread=9;s.serial=11;
 CameraFrame out{};
 if(!cameraFrame(w,s,3,64,48,true,out)||!out.cameraCandidate||out.serial!=11)
  throw std::runtime_error("associated camera rejected");
 auto sig=[&](uint32_t epoch,uint32_t thread,uint64_t serial,uint32_t width,uint32_t height){
  auto bad=w;bad.epoch=epoch;bad.thread=thread;bad.serial=serial;
  bad.width=width;bad.height=height;
  if(cameraFrame(bad,s,3,64,48,true,out))throw std::runtime_error("bad association accepted");
 };
 sig(0,9,11,64,48);sig(7,0,11,64,48);sig(7,9,0,64,48);
 sig(7,9,11,80,48);sig(7,9,11,64,64);
 if(cameraFrame(w,s,3,80,48,true,out)||cameraFrame(w,s,0,64,48,true,out))
  throw std::runtime_error("bad source extent or generation accepted");
 auto badCam=w;badCam.status=ldgf_bridge::F7EngineCameraUnavailable;
 CameraFrame dummy{};
 if(cameraFrame(badCam,s,3,64,48,true,dummy))throw std::runtime_error("unpaired camera accepted");
 auto mismatched=s;mismatched.serial=12;
 if(cameraFrame(w,mismatched,3,64,48,true,dummy))throw std::runtime_error("stage serial mismatch");
 std::puts("C156_CAMERA_CASES_PASS identity=1 translation=1 association=1 invalid=13 history=reject");
}

namespace {
struct DepthImage {
 VkImage image{};VkDeviceMemory memory{};VkImageView view{};
 DepthImage(Driver& d,float z,uint32_t w,uint32_t h):d(d),w(w),h(h){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=VK_FORMAT_D24_UNORM_S8_UINT;
  ci.extent={w,h,1};ci.mipLevels=1;ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&image),"depth image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(d.device,image,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;
  ai.memoryTypeIndex=d.memory(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&memory),"depth memory");
  vkcheck(vkBindImageMemory(d.device,image,memory,0),"depth bind");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=VK_FORMAT_D24_UNORM_S8_UINT;
  vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
  vkcheck(vkCreateImageView(d.device,&vi,nullptr,&view),"depth view");
  value=z;
 }
 float value{};
 void upload(){
  transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
             0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
             VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkClearDepthStencilValue clear{};clear.depth=value;
  VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,1,0,1};
  vkCmdClearDepthStencilImage(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                              &clear,1,&range);
  transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
             VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
             VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 }
 void transition(VkImageLayout from,VkImageLayout to,VkAccessFlags src,VkAccessFlags dst,
                 VkPipelineStageFlags a,VkPipelineStageFlags b){
  VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  bar.image=image;bar.oldLayout=from;bar.newLayout=to;bar.srcAccessMask=src;bar.dstAccessMask=dst;
  bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  bar.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,a,b,0,0,nullptr,0,nullptr,1,&bar);
 }
 ~DepthImage(){vkDestroyImageView(d.device,view,nullptr);vkDestroyImage(d.device,image,nullptr);
               vkFreeMemory(d.device,memory,nullptr);}
 Driver& d;uint32_t w,h;
};
struct OutputImage {
 Driver& d;VkImage image{};VkDeviceMemory memory{};VkImageView view{};
 OutputImage(Driver& driver,VkFormat format,uint32_t w,uint32_t h):d(driver){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;ci.extent={w,h,1};
  ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|
           VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&image),"output image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(d.device,image,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;
  ai.memoryTypeIndex=d.memory(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&memory),"output memory");
  vkcheck(vkBindImageMemory(d.device,image,memory,0),"output bind");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
  vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkcheck(vkCreateImageView(d.device,&vi,nullptr,&view),"output view");
 }
 ~OutputImage(){vkDestroyImageView(d.device,view,nullptr);vkDestroyImage(d.device,image,nullptr);
                vkFreeMemory(d.device,memory,nullptr);}
};
struct OutBuffer {
 Driver& d;VkBuffer buffer{};VkDeviceMemory memory{};void* mapped{};
 OutBuffer(Driver& driver,size_t bytes):d(driver){
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size=bytes;ci.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  vkcheck(vkCreateBuffer(d.device,&ci,nullptr,&buffer),"buf");
  VkMemoryRequirements req{};vkGetBufferMemoryRequirements(d.device,buffer,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;
  ai.memoryTypeIndex=d.memory(req.memoryTypeBits,
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&memory),"buf mem");
  vkcheck(vkBindBufferMemory(d.device,buffer,memory,0),"buf bind");
  vkcheck(vkMapMemory(d.device,memory,0,bytes,0,&mapped),"buf map");
 }
 ~OutBuffer(){vkUnmapMemory(d.device,memory);vkDestroyBuffer(d.device,buffer,nullptr);
              vkFreeMemory(d.device,memory,nullptr);}
};
void readImage(Driver& d,VkImage image,VkBuffer buffer,uint32_t w,uint32_t h,VkDeviceSize offset){
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 b.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
 b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                      0,0,nullptr,0,nullptr,1,&b);
 VkBufferImageCopy region{};
 region.bufferOffset=offset;
 region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 region.imageExtent={w,h,1};
 vkCmdCopyImageToBuffer(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,buffer,1,&region);
 b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_GENERAL;
 b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.dstAccessMask=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
 vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      0,0,nullptr,0,nullptr,1,&b);
}
void gpuCases(){
 const uint32_t W=64,H=48;const size_t n=size_t(W)*H;
 Driver d(true,true);
 Driver& drv=d;
 DepthImage oldMatch(drv,.5f,W,H),oldDiff(drv,.25f,W,H),newDepth(drv,.5f,W,H);
 OutBuffer prevRead(drv,n*4),curRead(drv,n*4),motionRead(drv,n*8);
 OutputImage prevDepth(drv,VK_FORMAT_R32_SFLOAT,W,H),curDepth(drv,VK_FORMAT_R32_SFLOAT,W,H),
             motion(drv,VK_FORMAT_R32G32_SFLOAT,W,H);
 // Initialize synthetic depth images on the caller queue.
 d.begin();oldMatch.upload();oldDiff.upload();newDepth.upload();d.submit();
 LDBGpuContext ctx{};
 ctx.instance=d.instance;ctx.physicalDevice=d.physical;ctx.device=d.device;ctx.queue=d.queue;
 ctx.queueFamily=d.family;ctx.getInstanceProcAddr=reinterpret_cast<FARPROC>(vkGetInstanceProcAddr);
 CameraConvert convert;
 if(!convert.init(ctx))throw std::runtime_error("camera convert init");
 auto run=[&](VkImageView prevSource,VkImageView curSource,bool adjacent,
              const CameraPush& push,bool cameraValid)->std::pair<const float*,const float*>{
  d.begin();
  if(!convert.recordPair(d.cmd,W,H,prevSource,curSource,adjacent,
       prevDepth.image,prevDepth.view,curDepth.image,curDepth.view,
       motion.image,motion.view,push,cameraValid)){
   throw std::runtime_error("camera pair record failed");
  }
  // prevDepth is read-only in shader pass1; copy all outputs into buffers.
  readImage(d,prevDepth.image,prevRead.buffer,W,H,0);
  readImage(d,curDepth.image,curRead.buffer,W,H,0);
  readImage(d,motion.image,motionRead.buffer,W,H,0);
  VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
                       0,1,&host,0,nullptr,0,nullptr);
  vkcheck(vkEndCommandBuffer(d.cmd),"end");
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&d.cmd;
  vkcheck(vkQueueSubmit(d.queue,1,&si,VK_NULL_HANDLE),"submit");
  vkcheck(vkQueueWaitIdle(d.queue),"wait");
  return {static_cast<const float*>(curRead.mapped),
          static_cast<const float*>(motionRead.mapped)};
 };
 auto close=[](float a,float b){return std::isfinite(a)&&std::fabs(a-b)<.002f;};
 // 1) Adjacent pair, valid camera translation: outputs are R32F depth .5 and
 //    RG32F previous-current motion (+4,-2) where the prior depth agrees.
 CameraPush push{};
 push.rows[0]=push.rows[5]=push.rows[10]=1;push.rows[15]=1;
 push.rows[3]=2.f*4.f/W;push.rows[7]=-2.f*(-2.f)/H;push.flags[0]=1;
 auto [depth,mv]=run(oldMatch.view,newDepth.view,true,push,true);
 for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x){
  const size_t i=size_t(y)*W+x;
  if(!close(depth[i],.5f))throw std::runtime_error("depth conversion mismatch");
  const int px=int(x)+4,py=int(y)-2;
  const bool inside=px>=0&&py>=0&&px<int(W)&&py<int(H);
  if(!close(mv[2*i],inside?4.f:0.f)||!close(mv[2*i+1],inside?-2.f:0.f))
   throw std::runtime_error("camera motion mismatch at "+std::to_string(x)+","+std::to_string(y));
 }
 // 2) Discontinuous history: seed previousDepth from CURRENT source, zero motion.
 auto [seedDepth,seedMotion]=run(oldDiff.view,newDepth.view,false,push,true);
 auto* seedPrev=static_cast<const float*>(prevRead.mapped);
 for(size_t i=0;i<n;++i){
  if(!close(seedDepth[i],.5f)||!close(seedPrev[i],.5f)||
     !close(seedMotion[2*i],0.f)||!close(seedMotion[2*i+1],0.f))
   throw std::runtime_error("invalid history seed mismatch");
 }
 // 3) Adjacent history but rejected camera: zero motion, depths still converted.
 auto [fallbackDepth,fallbackMotion]=run(oldDiff.view,newDepth.view,true,push,false);
 auto* oldPrev=static_cast<const float*>(prevRead.mapped);
 for(size_t i=0;i<n;++i){
  if(!close(oldPrev[i],.25f)||!close(fallbackDepth[i],.5f)||
     !close(fallbackMotion[2*i],0.f)||!close(fallbackMotion[2*i+1],0.f))
   throw std::runtime_error("camera fallback mismatch");
 }
 convert.close();
 if(validationErrors.load())throw std::runtime_error("camera Vulkan validation errors");
 std::puts("C156_CAMERA_GPU_PASS pixels=3072 adjacent_motion=1 seed_current=1 camera_fallback=1 validation=0");
}
}
int main(){
 try{
  cpuCases();
  gpuCases();
  std::puts("C156_PASS camera_contract=1 real_vulkan=1 d24_depth=1 sdk=0 present=0");
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
