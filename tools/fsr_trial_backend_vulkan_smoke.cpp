// SPDX-License-Identifier: MIT
// Synthetic images ONLY: execute the isolated trial backend's real Vulkan
// command recording, submission and fence. Does NOT qualify a L4D2 frame.
#include "semantic_vulkan_fixture.h"
#include "fsr_backend_api.h"
#include "ldgf_fsr_trial_api.h"
#include <dlfcn.h>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <memory>
#include <execinfo.h>
#include <csignal>
#include <unistd.h>
namespace {
struct RawImage {
 Driver& d;
 VkImage image{};
 VkDeviceMemory memory{};
 VkFormat format{};
 VkImageAspectFlags aspect{};
 RawImage(Driver& driver,VkFormat f,VkImageAspectFlags a,bool writable=false)
  :d(driver),format(f),aspect(a) {
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;ci.extent={W,H,1};
  ci.mipLevels=1;ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
           VK_IMAGE_USAGE_SAMPLED_BIT|(writable?VK_IMAGE_USAGE_STORAGE_BIT:0u);
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&image),"trial fixture image");
  VkMemoryRequirements r{};
  vkGetImageMemoryRequirements(d.device,image,&r);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=r.size;
  ai.memoryTypeIndex=d.memory(r.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&memory),"trial fixture memory");
  vkcheck(vkBindImageMemory(d.device,image,memory,0),"trial fixture bind");
 }
 ~RawImage(){
  if(image)vkDestroyImage(d.device,image,nullptr);
  if(memory)vkFreeMemory(d.device,memory,nullptr);
 }
 void barrier(VkImageLayout old,VkImageLayout target,VkAccessFlags src,VkAccessFlags dst,
              VkPipelineStageFlags from,VkPipelineStageFlags to){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout=old;b.newLayout=target;
  b.srcAccessMask=src;b.dstAccessMask=dst;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=image;b.subresourceRange={aspect,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,from,to,0,0,nullptr,0,nullptr,1,&b);
 }
 void initialize(bool writable){
  barrier(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT);
  if(aspect==VK_IMAGE_ASPECT_DEPTH_BIT){
   VkClearDepthStencilValue depth{.9f,0};
   VkImageSubresourceRange r{aspect,0,1,0,1};
   vkCmdClearDepthStencilImage(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&depth,1,&r);
  }else{
   VkClearColorValue color{};
   color.float32[0]=.25f;color.float32[1]=.38f;
   color.float32[2]=.52f;color.float32[3]=1.f;
   VkImageSubresourceRange r{aspect,0,1,0,1};
   vkCmdClearColorImage(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&color,1,&r);
  }
  barrier(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
          writable?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
          VK_ACCESS_TRANSFER_WRITE_BIT,
          writable?(VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT):VK_ACCESS_SHADER_READ_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 }
};
void run(const char* library){
 W=320;H=192;
 std::cerr<<"phase=driver_start\\n";
 Driver d(true,true,-1,true);
 std::cerr<<"phase=driver_ready\\n";
 void* dl=dlopen(library,RTLD_NOW|RTLD_LOCAL);
 if(!dl){const char* why=dlerror();throw std::runtime_error(why?why:"trial dlopen failure");}
 using TrialGet=const ldgf_fsr_trial::Api*(*)(uint32_t);
 auto legacy=reinterpret_cast<LdbFsrGetApi>(dlsym(dl,"LdbFsrGetInterface"));
 auto experimental=reinterpret_cast<TrialGet>(dlsym(dl,"LdgfFsrGetTrialInterface"));
 if(!legacy||!experimental)throw std::runtime_error("trial ABI exports not found");
 std::cerr<<"phase=api_loaded\\n";
 const auto* api=legacy(LDB_FSR_API_VERSION);
 const auto* trial=experimental(ldgf_fsr_trial::Version);
 if(!api||!trial||!trial->dispatch||!api->create||!api->destroy)
  throw std::runtime_error("native trial ABI not available");
 void* ctx=nullptr;char error[512]{};
 std::cerr<<"phase=create_start\\n";
 int status=api->create(d.device,d.physical,W,H,&ctx,error,sizeof(error));
 std::cerr<<"phase=create_return status="<<status<<"\\n";
 if(status||!ctx)throw std::runtime_error(std::string("SDK context: ")+error);
 // All nine resources are distinct. This fixture deliberately constructs
 // an independently known scene/HUD phase, unlike a live L4D2 capture.
 {
  RawImage depth(d,VK_FORMAT_D32_SFLOAT,VK_IMAGE_ASPECT_DEPTH_BIT);
  RawImage prevDepth(d,VK_FORMAT_D32_SFLOAT,VK_IMAGE_ASPECT_DEPTH_BIT);
  RawImage color(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_ASPECT_COLOR_BIT);
  RawImage prevColor(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_ASPECT_COLOR_BIT);
  RawImage beforeUi(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_ASPECT_COLOR_BIT);
  RawImage mask(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_ASPECT_COLOR_BIT,true);
  RawImage output(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_ASPECT_COLOR_BIT,true);
  RawImage nearBefore(d,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_ASPECT_COLOR_BIT);
  RawImage nearAfter(d,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_ASPECT_COLOR_BIT);
  std::array<RawImage*,9> resources{
   &depth,&prevDepth,&color,&prevColor,&beforeUi,&mask,&output,&nearBefore,&nearAfter
  };
  std::cerr<<"phase=inputs_allocate_complete\\n";
  d.begin();
  for(RawImage* img:resources)img->initialize(img==&mask||img==&output);
  d.submit(); // baseline fixture images initialized and synchronized
  std::cerr<<"phase=inputs_initialized\\n";
  LdbFsrFrame frame{};
  frame.width=W;frame.height=H;frame.frame=1;
  frame.depthFormat=VK_FORMAT_D32_SFLOAT;
  frame.finalFormat=VK_FORMAT_R8G8B8A8_UNORM;
  frame.frameTimeMs=16.6667f;
  for(size_t i=0;i<resources.size();++i)frame.images[i]=resources[i]->image;
  frame.currentToPrevious[0]=1.f;frame.currentToPrevious[5]=1.f;
  frame.currentToPrevious[10]=1.f;frame.currentToPrevious[15]=1.f;
  const float aspect=float(W)/float(H);
  frame.viewProjection[0]=1.f/(std::tan(.5f)*aspect);
  frame.viewProjection[5]=1.f/std::tan(.5f);
  frame.viewProjection[10]=100.f/99.9f;
  frame.viewProjection[11]=-10.f/99.9f;
  frame.viewProjection[14]=1.f;
  ldgf_fsr_trial::Frame proof{};
  proof.flags=ldgf_fsr_trial::Required;
  proof.generation=1;proof.frameId=1;
  proof.sourceViewId=1;proof.presentTicket=1;
  proof.colorFrame=proof.depthFrame=proof.motionFrame=1;
  proof.producerQueue=proof.consumerQueue=
   static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.queue));
  proof.producerCommand=proof.consumerCommand=
   static_cast<uint64_t>(reinterpret_cast<uintptr_t>(d.cmd));
  d.begin();
  std::memset(error,0,sizeof(error));
  std::cerr<<"phase=trial_dispatch_start\\n";
  status=trial->dispatch(ctx,d.cmd,&frame,&proof,error,sizeof(error));
  std::cerr<<"phase=trial_dispatch_return status="<<status<<"\\n";
  // Trial dispatch returns 1 on a valid first-frame history reset,
  // 0 on continuous history, and negative on failure.
  if(status<0)throw std::runtime_error(std::string("trial dispatch: ")+error);
  // No generated Present; complete Vulkan recording/submission once.
  vkcheck(vkEndCommandBuffer(d.cmd),"trial end recording");
  VkFence fence{};
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkcheck(vkCreateFence(d.device,&fi,nullptr,&fence),"trial fence");
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount=1;si.pCommandBuffers=&d.cmd;
  std::cerr<<"phase=submit_start\\n";
  vkcheck(vkQueueSubmit(d.queue,1,&si,fence),"trial submit");
  if(vkWaitForFences(d.device,1,&fence,VK_TRUE,5000000000ull)!=VK_SUCCESS)
   std::_Exit(3); // cannot free in-flight SDK resources
  vkDestroyFence(d.device,fence,nullptr);
  std::cerr<<"phase=fence_retired\\n";
  if(validationErrors.load())throw std::runtime_error("trial validation errors");
  // The SDK caches borrowed VkImageViews. Destroy them BEFORE destroying
  // synthetic VkImages; the command fence has already retired.
  std::cerr<<"phase=destroy_start\\n";
  api->destroy(ctx);ctx=nullptr;
  std::cerr<<"phase=destroy_complete\\n";
 }
 if(dlclose(dl)!=0)throw std::runtime_error("trial library close");
 std::cout<<"FSR3 native trial dispatch: synthetic frame GPU submitted and retired, validation errors 0\n";
}
} // namespace
int main(int argc,char** argv){
 std::signal(SIGSEGV,[](int){void* frames[60];int n=backtrace(frames,60);backtrace_symbols_fd(frames,n,STDERR_FILENO);_exit(139);});
 try{
  if(argc!=2)throw std::runtime_error("usage: fsr-trial-vulkan-smoke native.so");
  run(argv[1]);return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
