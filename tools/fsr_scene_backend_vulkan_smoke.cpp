// SPDX-License-Identifier: MIT
// Synthetic 2-frame FFX scene-only SDK exercise: never a real L4D2 source,
// never a generated game Present. Exercises actual OF/FI dispatch and fence.
#include "semantic_vulkan_fixture.h"
#include "fsr_backend_api.h"
#include "ldgf_fsr_scene_api.h"
#include "host_extension/fsr_f7_depth_pixels.h"
#include <dlfcn.h>
#include <cstring>
#include <cmath>
#include <memory>

namespace {
struct Private {
 Driver& d;VkImage img{};VkDeviceMemory mem{};
 VkImageLayout layout;
 Private(Driver& driver,VkFormat fmt,VkImageLayout dst):d(driver),layout(dst){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=fmt;ci.extent={W,H,1};
  ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|
   VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&img),"scene input image");
  VkMemoryRequirements r{};vkGetImageMemoryRequirements(d.device,img,&r);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=r.size;
  ai.memoryTypeIndex=d.memory(r.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&mem),"scene input alloc");
  vkcheck(vkBindImageMemory(d.device,img,mem,0),"scene input bind");
 }
 ~Private(){if(img)vkDestroyImage(d.device,img,nullptr);
            if(mem)vkFreeMemory(d.device,mem,nullptr);}
 void init(float c) {
  VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  bar.image=img;bar.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  bar.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  bar.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&bar);
  VkClearColorValue color{};color.float32[0]=c;
  color.float32[1]=c*.75f;color.float32[2]=c*.45f;
  color.float32[3]=1.f;
  vkCmdClearColorImage(d.cmd,img,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      &color,1,&bar.subresourceRange);
  bar.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  bar.newLayout=layout;bar.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  bar.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&bar);
 }
};
void test(const char* path){
 W=320;H=192;
 Driver d(true,true,-1,true);
 void* lib=dlopen(path,RTLD_NOW|RTLD_LOCAL);
 if(!lib)throw std::runtime_error(dlerror()?dlerror():"native SDK DLL load");
 auto getLegacy=reinterpret_cast<LdbFsrGetApi>(
   dlsym(lib,"LdbFsrGetInterface"));
 auto getScene=reinterpret_cast<ldgf_fsr_scene::GetApi>(
   dlsym(lib,"LdgfFsrGetSceneInterface"));
 if(!getLegacy||!getScene)throw std::runtime_error("scene SDK exports missing");
 const auto* api=getLegacy(LDB_FSR_API_VERSION);
 const auto* scene=getScene(ldgf_fsr_scene::Version);
 if(!api||!scene||!scene->dispatch||!scene->outputImage)
  throw std::runtime_error("SDK private scene ABI invalid");
 void* ctx=nullptr;char error[512]{};
 int status=api->create(d.device,d.physical,W,H,&ctx,error,sizeof(error));
 if(status||!ctx)throw std::runtime_error(std::string("SDK create: ")+error);
 {
  Private color2(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  Private depth2(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_LAYOUT_GENERAL);
  Private motion2(d,VK_FORMAT_R32G32_SFLOAT,VK_IMAGE_LAYOUT_GENERAL);
  Private color3(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  Private depth3(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_LAYOUT_GENERAL);
  Private motion3(d,VK_FORMAT_R32G32_SFLOAT,VK_IMAGE_LAYOUT_GENERAL);
  d.begin();
  color2.init(.25f);depth2.init(.55f);motion2.init(0.f);
  color3.init(.48f);depth3.init(.54f);motion3.init(0.f);
  d.submit();
  for(uint32_t serial=2;serial<=3;++serial){
   ldgf_fsr_scene::Frame f{};
   f.width=W;f.height=H;f.frame=serial;
   f.flags=ldgf_fsr_scene::Required;f.frameTimeMs=16.6667f;
   f.color=serial==2?color2.img:color3.img;
   f.depth=serial==2?depth2.img:depth3.img;
   f.motion=serial==2?motion2.img:motion3.img;
   const float aspect=float(W)/float(H);
   f.viewProjection[0]=1.f/(std::tan(.5f)*aspect);
   f.viewProjection[5]=1.f/std::tan(.5f);
   f.viewProjection[10]=100.f/99.9f;
   f.viewProjection[11]=-10.f/99.9f;
   f.viewProjection[14]=1.f;
   d.begin();
   std::memset(error,0,sizeof(error));
   status=scene->dispatch(ctx,d.cmd,&f,error,sizeof(error));
   if(status!=int(serial-1))
    throw std::runtime_error(std::string("scene FFX dispatch: ")+error);
   d.submit();
   if(!scene->outputImage(ctx))
    throw std::runtime_error("scene FFX private GPU output missing");
  }
  // The *generated* private RGBA8 image must be transferable to a
  // separate Vulkan consumer, not merely a non-null VkImage handle.
  // This Vulkan-validation smoke uses the same fixed 25 x 8x8 tiles
  // as the real Host's follow-on private output sampler.
  VkBuffer sample{};
  VkDeviceMemory sampleMemory{};
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=ldgf_f7_pixels::Bytes;
  bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  vkcheck(vkCreateBuffer(d.device,&bi,nullptr,&sample),
          "scene SDK generated output staging buffer");
  VkMemoryRequirements requirements{};
  vkGetBufferMemoryRequirements(d.device,sample,&requirements);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=requirements.size;
  ai.memoryTypeIndex=d.memory(requirements.memoryTypeBits,
    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&sampleMemory),
          "scene SDK generated output staging memory");
  vkcheck(vkBindBufferMemory(d.device,sample,sampleMemory,0),
          "scene SDK generated output staging bind");
  const VkImage generated=scene->outputImage(ctx);
  d.begin();
  VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  barrier.image=generated;
  barrier.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
  barrier.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
  barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  barrier.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&barrier);
  VkBufferImageCopy regions[ldgf_f7_pixels::Tiles]{};
  for(uint32_t t=0;t<ldgf_f7_pixels::Tiles;++t){
   auto& x=regions[t];
   x.bufferOffset=VkDeviceSize(t)*ldgf_f7_pixels::PixelsPerTile*4u;
   x.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   x.imageOffset={int32_t(ldgf_f7_pixels::offset(W,t%ldgf_f7_pixels::Grid)),
    int32_t(ldgf_f7_pixels::offset(H,t/ldgf_f7_pixels::Grid)),0};
   x.imageExtent={ldgf_f7_pixels::Tile,ldgf_f7_pixels::Tile,1};
  }
  vkCmdCopyImageToBuffer(d.cmd,generated,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         sample,ldgf_f7_pixels::Tiles,regions);
  barrier.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  barrier.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  barrier.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&barrier);
  d.submit();
  void* mapped=nullptr;
  vkcheck(vkMapMemory(d.device,sampleMemory,0,ldgf_f7_pixels::Bytes,0,&mapped),
          "scene SDK generated output sample map");
  if(!mapped)throw std::runtime_error("scene SDK output sample null mapping");
  // The native synthetic test primarily asserts VALID GPU layout and
  // ownership. It does not assert brightness: SDK may intentionally
  // clear an initial/reset interpolation history frame.
  const auto* bytes=static_cast<const uint8_t*>(mapped);
  uint64_t fingerprint=14695981039346656037ull;
  for(uint32_t i=0;i<ldgf_f7_pixels::Bytes;++i){
   fingerprint^=bytes[i];fingerprint*=1099511628211ull;
  }
  vkUnmapMemory(d.device,sampleMemory);
  vkDestroyBuffer(d.device,sample,nullptr);
  vkFreeMemory(d.device,sampleMemory,nullptr);
  std::cout<<"FSR3_SCENE_PRIVATE_READBACK_PASS count="
           <<ldgf_f7_pixels::Samples<<" bytes="<<ldgf_f7_pixels::Bytes
           <<" hash="<<fingerprint
           <<" validation_errors="<<validationErrors.load()
           <<" generated_present=0\\n";
  if(validationErrors.load())
   throw std::runtime_error("scene SDK generated output Vulkan layout errors");
  // Retire the owned FFX context before inspecting validation results; a
  // reported GPU layout error must not be inflated by false device leaks.
  api->destroy(ctx);ctx=nullptr;
  if(validationErrors.load())
   throw std::runtime_error("scene FFX Vulkan validation errors");
 }
 if(dlclose(lib)!=0)throw std::runtime_error("native SDK DLL close");
 std::cout<<"FSR3_SCENE_PRIVATE_DISPATCH_PASS frames=2 sdk_submitted=2 output_private=1 validation_errors=0 generated_present=0\n";
}
}
int main(int argc,char** argv){
 try{
  if(argc!=2)throw std::runtime_error("usage: scene-backend-smoke native.so");
  test(argv[1]);return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
