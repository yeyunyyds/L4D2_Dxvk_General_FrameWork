// SPDX-License-Identifier: MIT
#pragma once
#include <cstdlib>
#include "../tools/fsr_backend_api.h"
#include "../tools/ldgf_fsr_stream_api.h"
// Same DXVK device, real ordered BGRA color, controlled depth and motion.
// Standard ABI stays offscreen. Only the separate test-window build accepts worker output.
inline bool sdk54=false,pacedSdk57=false;
struct Sdk53 {
 HMODULE module{};
 using ScdCopy=int (*)(void*,VkCommandBuffer,uint64_t,VkBuffer,VkDeviceSize);
 ScdCopy copyScd{};
 const LdbFsrApi* legacy{};
 const ldgf_fsr_stream::Api* stream{};
 void* handle{};
 PrivateImage53 color,depth,motion,result;
 PFN_vkCmdClearColorImage clear{};
 // Before the WSI window the only reader is a transfer in the same
 // ordered submission. Do not recycle until that exact read completes.
 unsigned cycles127[2]{},pending127{},bank127{},changed127{};
 uint64_t digest127[2]{};
 bool used127[4]{};
 void finish127(unsigned serial,const uint32_t* row){
  assert(serial&&serial==pending127&&serial==lastSerial&&bank127<2);
  auto& image=privateImages[bank127];
  assert(image.recorded&&!image.ready.load());
  uint64_t hash=1469598103934665603ull;
  for(unsigned x=0;x<320;++x)hash=(hash^row[x])*1099511628211ull;
  if(cycles127[bank127]&&hash!=digest127[bank127])++changed127;
  digest127[bank127]=hash;++cycles127[bank127];
  image.recorded=false;pending127=0;
 }
 unsigned recorded=0,resets=0,firstOutput=13;
 uint64_t lastSerial=0;
 float elapsed94{};unsigned measuredRecords{};
 float fixtureMs=16.f;
 float dx=-5.f; // Legacy fixed controls. Pinned tests overwrite from pose projection.
 bool contiguous=false,burst=false;
 void init(const LDBGpuContext& c){
  module=LoadLibraryW(L".\\LDGFFsrTrial64.dll");check(module!=nullptr,"load trial");
  copyScd=reinterpret_cast<ScdCopy>(GetProcAddress(module,"LdgfWindowCopyScd66"));
  if(std::getenv("LDGF_REQUIRE_SCD66"))assert(copyScd);
  auto a=reinterpret_cast<LdbFsrGetApi>(GetProcAddress(module,"LdbFsrGetInterface"));
  auto b=reinterpret_cast<ldgf_fsr_stream::GetApi>(GetProcAddress(module,sdk54?"LdgfFsrGetTestWindowStream":"LdgfFsrGetSceneStreamInterface"));
  assert(a&&b);legacy=a(LDB_FSR_API_VERSION);stream=b(ldgf_fsr_stream::Version);
  assert(legacy&&stream&&stream->size==sizeof(*stream)&&stream->record);
  auto instance=(VkInstance)c.instance;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
  VK(vkCmdClearColorImage);clear=vkCmdClearColorImage;
  char error[512]{};
  int rc=legacy->create((VkDevice)c.device,(VkPhysicalDevice)c.physicalDevice,320,192,&handle,error,sizeof(error));
  std::printf("C53_SDK_INIT rc=%d info=%s\n",rc,error);assert(!rc&&handle);
  color.init(c,VK_FORMAT_R8G8B8A8_UNORM);depth.init(c,VK_FORMAT_R32_SFLOAT);
  motion.init(c,VK_FORMAT_R32G32_SFLOAT);result.init(c,VK_FORMAT_R8G8B8A8_UNORM);
 }
 void run(VkCommandBuffer command,VkImage source,unsigned serial,PrivateImage53* deferred){
  assert(!(pacedSdk57||burst)||serial>lastSerial);
  contiguous=recorded&&((!pacedSdk57&&!burst)||serial==lastSerial+1);
  constexpr auto general=VK_IMAGE_LAYOUT_GENERAL;
  constexpr auto write=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  constexpr auto read=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  auto transition=[&](VkImage image,VkImageLayout from,VkImageLayout to){
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.image=image;b.oldLayout=from;b.newLayout=to;b.subresourceRange=range;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.srcAccessMask=from?VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT:0;
   b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
   color.barrier(command,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
  };
  if(!recorded){
   VkClearColorValue z{};z.float32[0]=0.5f;
   VkClearColorValue mv{};mv.float32[0]=1.f;
   for(auto* x:{&depth,&motion}){
    transition(x->image,VK_IMAGE_LAYOUT_UNDEFINED,write);
    clear(command,x->image,write,x==&depth?&z:&mv,1,&range);
    transition(x->image,write,general);
   }
  }
  if(drawDepth){
   VkMemoryBarrier sync{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   sync.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;sync.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   color.barrier(command,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&sync,0,nullptr,0,nullptr);
   transition(depth.image,general,general);
   transition(motion.image,general,general);
   unpack54.dispatch(command,depthFormat,contiguous?dx:0.f);
   transition(motion.image,general,general);
   transition(depth.image,general,general);
  }
  auto* retained=sdk54&&!pacedSdk57&&serial>=firstOutput&&serial<=firstOutput+1+lead128?&privateImages[(serial-firstOutput)%workers140]:nullptr;
  if(deferred){
   assert(!retained&&pacedSdk57&&contiguous&&!deferred->recorded&&deferred->image);
   retained=deferred;
  }
  bool reuse127=lead128&&retained&&serial>=firstOutput+2;
  if(reuse127)assert(!retained->ready.load()&&!retained->recorded);
  if(offset123){
   assert(!pending127&&serial<=firstOutput+1+lead128&&!deferred);
   if(serial<firstOutput){
    bank127=recorded%2;pending127=serial;
    retained=&privateImages[bank127];
   }
   unsigned bank=unsigned(retained-privateImages);
   assert(bank<workers140&&!retained->recorded&&!retained->ready.load());
   reuse127=used127[bank];used127[bank]=true;
  }
  auto out=retained?retained->image:result.image;
  transition(out,(reuse127||(recorded&&!retained))?general:VK_IMAGE_LAYOUT_UNDEFINED,general);
  transition(color.image,recorded?read:VK_IMAGE_LAYOUT_UNDEFINED,write);
  VkImageBlit r{};r.srcSubresource=r.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  r.srcOffsets[1]={64,64,1};r.dstOffsets[1]={320,192,1};
  color.blit(command,source,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,color.image,write,1,&r,VK_FILTER_NEAREST);
  transition(color.image,write,read);
  ldgf_fsr_stream::Frame f{};f.flags=sdk54?(ldgf_fsr_stream::PrivateOffscreen|0x100u):ldgf_fsr_stream::Required;
  f.width=320;f.height=192;f.generation=1;f.frame=2+recorded;
  f.color=color.image;f.depth=depth.image;f.motion=motion.image;f.output=out;
  f.frameTimeMs=16.66f;
  if(pacedSdk57||firstOutput==14||burst){
   f.frame=serial;
   f.resetHistory=recorded&&!contiguous;
   // On a reset there is no usable history. Use the last observed native
   // interval, not the time since a non-adjacent processed frame.
   if(elapsed94){f.frameTimeMs=elapsed94;++measuredRecords;}
   else f.frameTimeMs=fixtureMs*(recorded?float(serial-lastSerial):1.f);
   resets+=f.resetHistory;
   lastSerial=serial;
  }
  f.viewProjection[0]=1.09829f;f.viewProjection[5]=1.83049f;
  f.viewProjection[10]=100.f/99.9f;f.viewProjection[11]=-10.f/99.9f;f.viewProjection[14]=1.f;
  char error[512]{};
  int rc=stream->record(handle,command,&f,error,sizeof(error));
  if(rc<=0)std::printf("C53_RECORD_FAILURE rc=%d reason=%s\n",rc,error);
  assert(rc>0);++recorded;
  if(retained){transition(out,general,general);retained->recorded=true;}
 }
 void close(const LDBGpuContext& c){
  assert(burst?recorded>=1:pacedSdk57?recorded>1:recorded==(firstOutput==14?15u:16u));
  legacy->destroy(handle);
  for(auto* x:{&color,&depth,&motion,&result})x->close(c);
  FreeLibrary(module);
  if(!burst&&!pacedSdk57&&firstOutput==13)std::puts("C53_WINDOWS_SDK_PASS same_device=1 records=16 completed=16 motion_control=1");
 }
};
Sdk53 sdk53;
bool sdkMode=false;
