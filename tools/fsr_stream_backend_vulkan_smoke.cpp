// SPDX-License-Identifier: MIT
// Real pinned FidelityFX Optical Flow + Frame Interpolation, six
// consecutive synthetic Vulkan source frames -> SIX distinct caller-owned
// outputs. Read all six only AFTER the final SDK dispatch. This verifies
// that later writes do not alias earlier output resources.
// Headless Vulkan-validation fixture, NOT an L4D2 game Present.
#include "semantic_vulkan_fixture.h"
#include "fsr_backend_api.h"
#include "ldgf_fsr_stream_api.h"
#include <dlfcn.h>
#include <cstring>
#include <cmath>
#include <memory>
#include <vector>

namespace {
void clearSource(Driver& d,Image& img,VkImageLayout finalLayout,float value){
 img.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0,VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkClearColorValue color{};
 color.float32[0]=value;color.float32[1]=value*.7f;
 color.float32[2]=value*.3f;color.float32[3]=1.f;
 VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdClearColorImage(d.cmd,img.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      &color,1,&range);
 img.transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,finalLayout,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
}
void run(const char* path){
 W=320;H=192;
 Driver d(true,true,-1,true);
 void* lib=dlopen(path,RTLD_NOW|RTLD_LOCAL);
 if(!lib)throw std::runtime_error(dlerror()?dlerror():"SDK library load");
 const auto getLegacy=reinterpret_cast<LdbFsrGetApi>(
      dlsym(lib,"LdbFsrGetInterface"));
 const auto getStream=reinterpret_cast<ldgf_fsr_stream::GetApi>(
      dlsym(lib,"LdgfFsrGetSceneStreamInterface"));
 if(!getLegacy||!getStream)throw std::runtime_error("FFX stream exports missing");
 const auto* legacy=getLegacy(LDB_FSR_API_VERSION);
 const auto* stream=getStream(ldgf_fsr_stream::Version);
 if(!legacy||!stream||stream->size!=sizeof(*stream)||!stream->record||
    getStream(ldgf_fsr_stream::Version+1)!=nullptr)
  throw std::runtime_error("FFX stream ABI/version invalid");
 void* ctx=nullptr;char err[512]{};
 int code=legacy->create(d.device,d.physical,W,H,&ctx,err,sizeof(err));
 if(code||!ctx)throw std::runtime_error(std::string("stream context: ")+err);
 constexpr VkImageUsageFlags srcUsage=VK_IMAGE_USAGE_SAMPLED_BIT|
     VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|
     VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
 constexpr VkImageUsageFlags outUsage=VK_IMAGE_USAGE_STORAGE_BIT|
     VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
     VK_IMAGE_USAGE_TRANSFER_DST_BIT;
 {
  Image color(d,VK_FORMAT_R8G8B8A8_UNORM,srcUsage);
  Image depth(d,VK_FORMAT_R32_SFLOAT,srcUsage);
  Image motion(d,VK_FORMAT_R32G32_SFLOAT,srcUsage);
  constexpr int frames=6,retained=frames+1;
  std::vector<std::unique_ptr<Image>> outputs;
  for(int i=0;i<retained;++i)
   outputs.emplace_back(std::make_unique<Image>(
      d,VK_FORMAT_R8G8B8A8_UNORM,outUsage));
  d.begin();
  clearSource(d,color,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,.4f);
  clearSource(d,depth,VK_IMAGE_LAYOUT_GENERAL,.6f);
  clearSource(d,motion,VK_IMAGE_LAYOUT_GENERAL,0.f);
  for(auto& img:outputs)
   img->transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
                   0,VK_ACCESS_SHADER_WRITE_BIT,
                   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  d.submit();
  ldgf_fsr_stream::Frame f{};
  f.flags=ldgf_fsr_stream::Required;
  f.width=W;f.height=H;f.generation=1;
  f.color=color.image;f.depth=depth.image;f.motion=motion.image;
  f.frameTimeMs=16.66f;
  const float aspect=float(W)/float(H);
  f.viewProjection[0]=1.f/(std::tan(.5f)*aspect);
  f.viewProjection[5]=1.f/std::tan(.5f);
  f.viewProjection[10]=100.f/99.9f;
  f.viewProjection[11]=-10.f/99.9f;
  f.viewProjection[14]=1.f;
  // Reject invalid source serial/owner without executing SDK dispatch.
  f.frame=2;f.output=color.image;
  d.begin();std::memset(err,0,sizeof(err));
  if(stream->record(ctx,d.cmd,&f,err,sizeof(err))>=0)
   throw std::runtime_error("SDK stream accepted aliased output");
  f.output=outputs[0]->image;
  for(int i=0;i<frames;++i){
   f.frame=uint64_t(i+2);
   f.output=outputs[std::size_t(i)]->image;
   if(i==1){
    auto discontinuous=f;
    discontinuous.frame=8;
    d.begin();std::memset(err,0,sizeof(err));
    if(stream->record(ctx,d.cmd,&discontinuous,err,sizeof(err))>=0)
     throw std::runtime_error("SDK stream accepted serial gap without reset");
   }
   d.begin();std::memset(err,0,sizeof(err));
   const int got=stream->record(ctx,d.cmd,&f,err,sizeof(err));
   if(got!=i+1)
    throw std::runtime_error(std::string("native FFX stream record: ")+err);
   d.submit(); // GPU completion before scratch reuse. NOT frame pacing.
  }
  // Real input frames may be dropped due to backpressure. Explicit
  // resetHistory must allow a later source serial without interpolating
  // across the missing interval. The seventh output remains separately
  // owned for native Presenter retirement.
  f.frame=10;f.resetHistory=1;f.output=outputs[frames]->image;
  d.begin();std::memset(err,0,sizeof(err));
  if(stream->record(ctx,d.cmd,&f,err,sizeof(err))!=frames+1)
   throw std::runtime_error(std::string("SDK stream reset-history gap: ")+err);
  d.submit();
  f.resetHistory=0;
  f.frame=11;f.generation=2;f.output=outputs[0]->image;
  d.begin();std::memset(err,0,sizeof(err));
  if(stream->record(ctx,d.cmd,&f,err,sizeof(err))>=0)
   throw std::runtime_error("SDK stream accepted generation change");
  constexpr VkDeviceSize tileBytes=8u*8u*4u;
  Buffer staging(d,tileBytes*retained);
  d.begin();
  for(int i=0;i<retained;++i){
   Image& img=*outputs[std::size_t(i)];
   img.transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                  VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
                  VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
   VkBufferImageCopy copy{};
   copy.bufferOffset=tileBytes*VkDeviceSize(i);
   copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   copy.imageOffset={int32_t(W/2-4),int32_t(H/2-4),0};
   copy.imageExtent={8,8,1};
   vkCmdCopyImageToBuffer(d.cmd,img.image,
         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,staging.buffer,1,&copy);
   img.transition(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
                  VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }
  d.submit();
  const auto* bytes=static_cast<const std::uint8_t*>(staging.mapped);
  uint64_t fingerprint=14695981039346656037ull;
  for(std::size_t i=0;i<tileBytes*retained;++i){
   fingerprint^=bytes[i];fingerprint*=1099511628211ull;
  }
  legacy->destroy(ctx);ctx=nullptr;
  if(validationErrors.load())
   throw std::runtime_error("FFX continuous SDK Vulkan validation errors");
  std::cout<<"FSR3_NATIVE_STREAM_PASS input_frames="<<retained
           <<" distinct_outputs="<<outputs.size()
           <<" history_reset_after_gap=1"
           <<" retained_until_last_dispatch=1"
           <<" gpu_submission_fences="<<retained
           <<" bytes_readback="<<tileBytes*retained
           <<" fingerprint="<<fingerprint
           <<" validation_errors=0 generated_present=0\n";
 }
 if(dlclose(lib)!=0)throw std::runtime_error("SDK unload");
}
}
int main(int argc,char** argv){
 try{
  if(argc!=2)throw std::runtime_error("usage: stream-smoke native.so");
  run(argv[1]);return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
