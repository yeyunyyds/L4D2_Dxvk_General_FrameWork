// SPDX-License-Identifier: MIT
#pragma once
// Explicitly opt-in, single-shot same-device GPU color+depth snapshot.
// The output remains private GPU memory and is NOT an FSR3 input lease.
#include "depth_gpu.h"
#include "c50_middle.h"
#include "c27_color_metadata.h"
#include "c16_mailbox.h"
#include "c24_layout.h"
#include "c25_regions.h"
#include "c41_holdout.h"
#include "c27_replay_check.h"

#include "fsr_source_pin.h"
#include "fsr_source_return_gate.h"
#include "fsr_f7_depth_pixels.h"
static_assert(ldgf_f7_pixels::Bytes>=c25::bytes);
#include "host_fsr_inputs_spirv.h"
// Input-stage SPIR-V is embedded in the isolated pilot binary. The private
// snapshot alone does not execute this shader or establish FSR3 input leases.
static_assert(sizeof(hostFsrInputsSpirv)>=20u,
              "FSR3 camera input SPIR-V must be embedded");
#include <chrono>
#include <array>
#include <cstring>
namespace ldgf_fsr_snapshot {
class Snapshot {
 using RefSurface=ldgf_depth::Ref<IDirect3DSurface9>;
 using RefTexture=ldgf_depth::Ref<ID3D9VkInteropTexture>;
 using RefDevice=ldgf_depth::Ref<ID3D9VkInteropDevice>;
 struct Source {
  RefTexture interop;
  IDirect3DSurface9* surface=nullptr;
  VkImage image{};
  VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  VkImageSubresourceRange range{};
  bool transitioned=false;
 };
 RefDevice dxvk;
 // A raw DXVK VkImage is borrowed from a D3D9/Interop COM owner.
 // Keep both owners alive until the copy fence has retired. No automatic
 // Pin destructor Release on an ambiguous GPU submission.
 ldgf_fsr_source_pin::Pin<IDirect3DSurface9,ID3D9VkInteropTexture> colorPin,depthPin,midPin50;
 ldgf_fsr_return::Gate sourceReturn;
 VkInstance instance{};
 VkPhysicalDevice physical{};
 VkDevice device{};
 VkQueue queue{};
 uint32_t family=0;
 VkCommandPool pool{};
 VkCommandBuffer cmd{};
 VkFence fence{},asyncReturnFence{};
 struct Private {
  VkImage image{};
  VkDeviceMemory memory{};
  VkFormat format=VK_FORMAT_UNDEFINED;
  VkImageAspectFlags aspects=0;
 } privateColor,privateDepth;
 VkBuffer tinyDepthBuffer{};
 VkDeviceMemory tinyDepthMemory{};
 ldgf_c16::Row* c16Row=nullptr;
 ldgf_c16::Row* preTile=nullptr;
 uint32_t readerFamily50=UINT32_MAX;
 bool middle50=false;
 static constexpr VkDeviceSize middleOffset50=ldgf_f7_pixels::Bytes;
 static constexpr VkDeviceSize stageSize50=middleOffset50+c25::count*256u;
 bool regionProbe=false,regionReported=false;
 bool tinyDepthRequested=false,tinyDepthQueued=false;
 bool pending=false, completed=false, colorOnly=false;
 bool asyncStarted=false,asyncReturnSubmitted=false,asyncFaulted=false;
 uint32_t snapshotWidth=0,snapshotHeight=0;
#define SNAP_FN(n) PFN_##n n=nullptr
 SNAP_FN(vkCreateCommandPool);SNAP_FN(vkDestroyCommandPool);
 SNAP_FN(vkResetCommandPool);SNAP_FN(vkResetFences);
 SNAP_FN(vkAllocateCommandBuffers);SNAP_FN(vkBeginCommandBuffer);
 SNAP_FN(vkEndCommandBuffer);SNAP_FN(vkCreateFence);SNAP_FN(vkDestroyFence);
 SNAP_FN(vkWaitForFences);SNAP_FN(vkGetFenceStatus);SNAP_FN(vkQueueSubmit);
 SNAP_FN(vkCreateImage);SNAP_FN(vkDestroyImage);
 SNAP_FN(vkGetImageMemoryRequirements);SNAP_FN(vkAllocateMemory);
 SNAP_FN(vkFreeMemory);SNAP_FN(vkBindImageMemory);
 SNAP_FN(vkCmdPipelineBarrier);SNAP_FN(vkCmdCopyImage);
 SNAP_FN(vkCreateBuffer);SNAP_FN(vkDestroyBuffer);
 SNAP_FN(vkGetBufferMemoryRequirements);SNAP_FN(vkBindBufferMemory);
 SNAP_FN(vkMapMemory);SNAP_FN(vkUnmapMemory);
 SNAP_FN(vkCmdCopyImageToBuffer);
#undef SNAP_FN
 static bool isColor(VkFormat f) noexcept {
  return f==VK_FORMAT_B8G8R8A8_UNORM||f==VK_FORMAT_R8G8B8A8_UNORM||
         f==VK_FORMAT_R16G16B16A16_SFLOAT||
         f==VK_FORMAT_A2B10G10R10_UNORM_PACK32||
         f==VK_FORMAT_A2R10G10B10_UNORM_PACK32;
 }
 static bool isDepth(VkFormat f) noexcept {
  return f==VK_FORMAT_D24_UNORM_S8_UINT||
         f==VK_FORMAT_D32_SFLOAT_S8_UINT||f==VK_FORMAT_D32_SFLOAT;
 }
 static void get(Source& src,IDirect3DSurface9* surface,bool depth,
                   uint32_t width,uint32_t height) {
  ldgf_depth::require(surface!=nullptr,"snapshot missing D3D surface");
  src.surface=surface;
  ldgf_depth::require(SUCCEEDED(surface->QueryInterface(
      __uuidof(ID3D9VkInteropTexture),
      reinterpret_cast<void**>(src.interop.put())))&&src.interop.p,
      "snapshot image interop unsupported");
  ldgf_depth::require(SUCCEEDED(src.interop->GetVulkanImageInfo(
      &src.image,&src.layout,&src.info))&&src.image,
      "snapshot missing native image");
  auto& i=src.info;
  ldgf_depth::require(i.imageType==VK_IMAGE_TYPE_2D&&
      i.extent.width==width&&i.extent.height==height&&i.extent.depth==1&&
      i.mipLevels==1&&i.arrayLayers==1&&
      i.samples==VK_SAMPLE_COUNT_1_BIT&&
      (i.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)&&
      src.layout!=VK_IMAGE_LAYOUT_UNDEFINED&&
      (depth?isDepth(i.format):isColor(i.format)),
      "snapshot source extent/format/usage rejected");
  VkImageAspectFlags a=depth?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT;
  // Combined depth/stencil layouts require both aspects during DXVK
  // transition and restoration. The copy command itself uses depth only.
  if(depth&&i.format!=VK_FORMAT_D32_SFLOAT)a|=VK_IMAGE_ASPECT_STENCIL_BIT;
  src.range={a,0,1,0,1};
 }
 void load(IDirect3DDevice9* d) {
  ldgf_depth::require(SUCCEEDED(d->QueryInterface(
      __uuidof(ID3D9VkInteropDevice),
      reinterpret_cast<void**>(dxvk.put())))&&dxvk.p,
      "snapshot device interop missing");
  dxvk->GetVulkanHandles(&instance,&physical,&device);
  dxvk->GetSubmissionQueue(&queue,nullptr,&family);
  ldgf_depth::require(instance&&physical&&device&&queue,
                      "snapshot invalid native device");
  HMODULE loader=GetModuleHandleW(L"vulkan-1.dll");
  ldgf_depth::require(loader!=nullptr,"snapshot Vulkan loader absent");
  auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
    GetProcAddress(loader,"vkGetInstanceProcAddr"));
  ldgf_depth::require(gipa!=nullptr,"snapshot Vulkan loader entry absent");
  auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
    gipa(instance,"vkGetDeviceProcAddr"));
  ldgf_depth::require(gdpa!=nullptr,"snapshot device dispatch unavailable");
#define SNAP_LOAD(n) n=reinterpret_cast<PFN_##n>(gdpa(device,#n));ldgf_depth::require(n!=nullptr,#n)
  SNAP_LOAD(vkCreateCommandPool);SNAP_LOAD(vkDestroyCommandPool);
  SNAP_LOAD(vkResetCommandPool);SNAP_LOAD(vkResetFences);
  SNAP_LOAD(vkAllocateCommandBuffers);SNAP_LOAD(vkBeginCommandBuffer);
  SNAP_LOAD(vkEndCommandBuffer);SNAP_LOAD(vkCreateFence);
  SNAP_LOAD(vkDestroyFence);SNAP_LOAD(vkWaitForFences);
  SNAP_LOAD(vkGetFenceStatus);
  SNAP_LOAD(vkQueueSubmit);
  SNAP_LOAD(vkCreateImage);SNAP_LOAD(vkDestroyImage);
  SNAP_LOAD(vkGetImageMemoryRequirements);SNAP_LOAD(vkAllocateMemory);
  SNAP_LOAD(vkFreeMemory);SNAP_LOAD(vkBindImageMemory);
  SNAP_LOAD(vkCmdPipelineBarrier);SNAP_LOAD(vkCmdCopyImage);
  SNAP_LOAD(vkCreateBuffer);SNAP_LOAD(vkDestroyBuffer);
  SNAP_LOAD(vkGetBufferMemoryRequirements);SNAP_LOAD(vkBindBufferMemory);
  SNAP_LOAD(vkMapMemory);SNAP_LOAD(vkUnmapMemory);
  SNAP_LOAD(vkCmdCopyImageToBuffer);
#undef SNAP_LOAD
  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pi.queueFamilyIndex=family;
  ldgf_depth::check(vkCreateCommandPool(device,&pi,nullptr,&pool),
                    "snapshot command pool");
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  ai.commandBufferCount=1;
  ldgf_depth::check(vkAllocateCommandBuffers(device,&ai,&cmd),
                    "snapshot command buffer");
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  ldgf_depth::check(vkCreateFence(device,&fi,nullptr,&fence),
                    "snapshot fence");
 }
 void make(Private& out,const Source& src) {
  out.format=src.info.format;
  out.aspects=src.range.aspectMask;
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=src.info.format;
  ci.extent=src.info.extent;ci.mipLevels=1;ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;
  ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
           VK_IMAGE_USAGE_SAMPLED_BIT;
  ci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  if(readerFamily50!=UINT32_MAX&&readerFamily50!=family){
   const uint32_t roles[]{family,readerFamily50};
   ci.sharingMode=VK_SHARING_MODE_CONCURRENT;
   ci.queueFamilyIndexCount=2;ci.pQueueFamilyIndices=roles;
   ldgf_depth::check(vkCreateImage(device,&ci,nullptr,&out.image),"C50 shared color");
  }else
  ldgf_depth::check(vkCreateImage(device,&ci,nullptr,&out.image),
                    "snapshot private image");
  VkMemoryRequirements r{};
  vkGetImageMemoryRequirements(device,out.image,&r);
  auto getMemory=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
    vkGetInstanceProcAddrFromInstance());
  ldgf_depth::require(getMemory!=nullptr,"snapshot memory properties");
  VkPhysicalDeviceMemoryProperties memory{};
  getMemory(physical,&memory);
  uint32_t type=memory.memoryTypeCount;
  for(uint32_t j=0;j<memory.memoryTypeCount;++j)
   if((r.memoryTypeBits&(1u<<j))&&
      (memory.memoryTypes[j].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)){
    type=j;break;
   }
  ldgf_depth::require(type<memory.memoryTypeCount,"snapshot device memory type");
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize=r.size;alloc.memoryTypeIndex=type;
  ldgf_depth::check(vkAllocateMemory(device,&alloc,nullptr,&out.memory),
                    "snapshot memory");
  ldgf_depth::check(vkBindImageMemory(device,out.image,out.memory,0),
                    "snapshot image binding");
 }
 PFN_vkVoidFunction vkGetInstanceProcAddrFromInstance() const noexcept {
  HMODULE loader=GetModuleHandleW(L"vulkan-1.dll");
  auto gipa=loader?reinterpret_cast<PFN_vkGetInstanceProcAddr>(
      GetProcAddress(loader,"vkGetInstanceProcAddr")):nullptr;
  return gipa?gipa(instance,"vkGetPhysicalDeviceMemoryProperties"):nullptr;
 }
 // 25 small disjoint D24 depth tiles: only 6400 bytes of CPU-visible data.
 // Allocate BEFORE borrowing the game's source image; fail closed if the
 // Vulkan device has no HOST_VISIBLE | HOST_COHERENT staging memory.
 void allocateTinyDepthBuffer() {
  ldgf_depth::require(!tinyDepthBuffer&&!tinyDepthMemory,"F7 staging already owned");
  VkBuffer buffer{};
  VkDeviceMemory memory{};
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=stageSize50;
  bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  bi.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  ldgf_depth::check(vkCreateBuffer(device,&bi,nullptr,&buffer),
                    "F7 depth-samples staging buffer");
  // Nothing references this buffer yet. Do not publish a VkBuffer until
  // its memory is bound; C16 can catch failure and reuse the snapshot owner.
  try {
   VkMemoryRequirements req{};
   vkGetBufferMemoryRequirements(device,buffer,&req);
   auto propsFn=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
       vkGetInstanceProcAddrFromInstance());
   ldgf_depth::require(propsFn!=nullptr,"F7 staging memory properties");
   VkPhysicalDeviceMemoryProperties props{};
   propsFn(physical,&props);
   uint32_t choice=props.memoryTypeCount;
   for(uint32_t i=0;i<props.memoryTypeCount;++i){
    const auto flags=props.memoryTypes[i].propertyFlags;
    if((req.memoryTypeBits&(1u<<i)) &&
       (flags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|
               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==
          (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|
           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){
     choice=i;break;
    }
   }
   ldgf_depth::require(choice<props.memoryTypeCount,
                       "F7 requires coherent host-visible staging");
   VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
   ma.allocationSize=req.size;ma.memoryTypeIndex=choice;
   VkDeviceMemory allocated{};
   ldgf_depth::check(vkAllocateMemory(device,&ma,nullptr,&allocated),
                     "F7 staging allocate");
   memory=allocated;
   ldgf_depth::check(vkBindBufferMemory(device,buffer,memory,0),
                     "F7 staging bind");
  }catch(...){
   vkDestroyBuffer(device,buffer,nullptr);
   if(memory)vkFreeMemory(device,memory,nullptr);
   throw;
  }
  tinyDepthBuffer=buffer;
  tinyDepthMemory=memory;
 }
 void barrier(VkImage i,VkImageAspectFlags aspect) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=i;b.subresourceRange={aspect,0,1,0,1};
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 }
 void copy(const Source& src,const Private& dst,bool depthTiles=false,bool colorTile=false,VkDeviceSize tileOffset=0) {
  barrier(dst.image,dst.aspects);
  VkImageCopy imageCopy{};
  const VkImageAspectFlags copiedAspect=
      (dst.aspects&VK_IMAGE_ASPECT_DEPTH_BIT)?
      VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT):
      VkImageAspectFlags(VK_IMAGE_ASPECT_COLOR_BIT);
  imageCopy.srcSubresource={copiedAspect,0,0,1};
  imageCopy.dstSubresource=imageCopy.srcSubresource;
  imageCopy.extent=src.info.extent;
  vkCmdCopyImage(cmd,src.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 dst.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&imageCopy);
  // Transfer write is visible to the SAME command buffer's depth-tile read.
  VkImageMemoryBarrier mid{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  mid.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  mid.newLayout=(depthTiles||colorTile)?VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  mid.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  mid.dstAccessMask=(depthTiles||colorTile)?VK_ACCESS_TRANSFER_READ_BIT:
                                 VK_ACCESS_SHADER_READ_BIT;
  mid.srcQueueFamilyIndex=mid.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  mid.image=dst.image;mid.subresourceRange={dst.aspects,0,1,0,1};
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                       (depthTiles||colorTile)?VK_PIPELINE_STAGE_TRANSFER_BIT:
                                  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       0,0,nullptr,0,nullptr,1,&mid);
  if(!depthTiles&&!colorTile)return;
  if(colorTile){
   VkBufferImageCopy regions[c25::count]{};
   const auto n=regionProbe?c25::count:1u;
   for(unsigned i=0;i<n;++i){
    auto& region=regions[i];
    region.bufferOffset=tileOffset+c25::stride*i;
    region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    region.imageOffset={int32_t(c25::origin(src.info.extent.width,i,0)),
                        int32_t(c25::origin(src.info.extent.height,i,1)),0};
    region.imageExtent={8,8,1};
   }
   vkCmdCopyImageToBuffer(cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,tinyDepthBuffer,n,regions);
  }else{
  ldgf_depth::require(tinyDepthBuffer!=VK_NULL_HANDLE&&
                     dst.format==VK_FORMAT_D24_UNORM_S8_UINT,
                     "F7 tile staging must be D24 depth");
  std::array<VkBufferImageCopy,ldgf_f7_pixels::Tiles> regions{};
  for(uint32_t y=0;y<ldgf_f7_pixels::Grid;++y)
   for(uint32_t x=0;x<ldgf_f7_pixels::Grid;++x){
    const uint32_t tile=y*ldgf_f7_pixels::Grid+x;
    auto& region=regions[tile];
    region.bufferOffset=VkDeviceSize(tile)*
                       ldgf_f7_pixels::PixelsPerTile*4u;
    region.imageSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
    region.imageOffset={int32_t(ldgf_f7_pixels::offset(src.info.extent.width,x)),
                        int32_t(ldgf_f7_pixels::offset(src.info.extent.height,y)),0};
    region.imageExtent={ldgf_f7_pixels::Tile,ldgf_f7_pixels::Tile,1};
   }
  vkCmdCopyImageToBuffer(cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         tinyDepthBuffer,uint32_t(regions.size()),regions.data());
  tinyDepthQueued=true;
  }
  // Make buffer contents visible to Host after the same submission's fence.
  VkBufferMemoryBarrier bufferBar{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  bufferBar.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  bufferBar.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  bufferBar.srcQueueFamilyIndex=bufferBar.dstQueueFamilyIndex=
      VK_QUEUE_FAMILY_IGNORED;
  bufferBar.buffer=tinyDepthBuffer;
  bufferBar.offset=0;bufferBar.size=ldgf_f7_pixels::Bytes;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&bufferBar,0,nullptr);
  // Return PRIVATE depth image to the original sample-ready state. The
  // game's borrowed depth image stays on the preexisting DXVK return path.
  VkImageMemoryBarrier restorePrivate{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  restorePrivate.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  restorePrivate.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  restorePrivate.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  restorePrivate.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  restorePrivate.srcQueueFamilyIndex=restorePrivate.dstQueueFamilyIndex=
      VK_QUEUE_FAMILY_IGNORED;
  restorePrivate.image=dst.image;
  restorePrivate.subresourceRange={dst.aspects,0,1,0,1};
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       0,0,nullptr,0,nullptr,1,&restorePrivate);
 }
 void restore(Source& s) noexcept {
  if(!s.transitioned||!dxvk.p)return;
  dxvk->TransitionTextureLayout(s.interop.p,&s.range,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,s.layout);
  s.transitioned=false;
 }
 void free(Private& p) noexcept {
  if(p.image&&vkDestroyImage)vkDestroyImage(device,p.image,nullptr);
  if(p.memory&&vkFreeMemory)vkFreeMemory(device,p.memory,nullptr);
  p={};
 }
public:
 // A bound sampler is not evidence of a pixel shader fetch. Only report
 // image identity while BOTH references are held on the same device.
 static unsigned sampler50(IDirect3DDevice9* d,unsigned& width,unsigned& height,unsigned& fmt)noexcept{
  if(!d)return 0;
  ldgf_depth::Ref<IDirect3DBaseTexture9> base;
  ldgf_depth::Ref<IDirect3DTexture9> texture;
  RefSurface rt,sample;
  if(FAILED(d->GetTexture(0,base.put()))||!base.p||base->GetType()!=D3DRTYPE_TEXTURE||
     FAILED(base->QueryInterface(__uuidof(IDirect3DTexture9),reinterpret_cast<void**>(texture.put())))||!texture.p||
     FAILED(texture->GetSurfaceLevel(0,sample.put()))||!sample.p||
     FAILED(d->GetRenderTarget(0,rt.put()))||!rt.p)return 0;
  Source a{},b{};
  const auto info=[](IDirect3DSurface9* s,Source& x)noexcept{
   return SUCCEEDED(s->QueryInterface(__uuidof(ID3D9VkInteropTexture),
             reinterpret_cast<void**>(x.interop.put())))&&x.interop.p&&
          SUCCEEDED(x.interop->GetVulkanImageInfo(&x.image,&x.layout,&x.info))&&x.image&&
          x.info.imageType==VK_IMAGE_TYPE_2D&&x.info.extent.width&&x.info.extent.height;
  };
  if(!info(rt.p,a)||!info(sample.p,b))return 0;
  width=b.info.extent.width;height=b.info.extent.height;fmt=unsigned(b.info.format);
  return a.image==b.image?1u:2u;
 }
 // Stack-local DXVK metadata inspection only. Do not transition, flush,
 // retain a borrowed handle outside this call, or authorize a GPU read.
 static c27_metadata::Result inspectColors(IDirect3DDevice9* device,
     IDirect3DSurface9* pre,IDirect3DSurface9* finalColor,
     IDirect3DSurface9* black,IDirect3DSurface9* white,
     uint32_t width,uint32_t height)noexcept{
  using R=c27_metadata::Result;
  if(!device)return R::Missing;
  IDirect3DSurface9* surfaces[]={pre,finalColor,black,white};
  Source sources[4]{};
  c27_metadata::Image metadata[4]{};
  const unsigned count=(black||white)?4:2;
  try{
   for(unsigned j=0;j<count;++j){
    auto* surface=surfaces[j];
    if(!surface)return R::Missing;
    IDirect3DDevice9* owner=nullptr;
    const HRESULT hr=surface->GetDevice(&owner);
    const bool same=SUCCEEDED(hr)&&owner==device;
    if(owner)owner->Release();
    if(!same)return R::Missing;
    get(sources[j],surface,false,width,height);
    metadata[j]={sources[j].image,sources[j].info};
   }
   return c27_metadata::inspect(metadata,count,width,height);
  }catch(...){return R::Missing;}
 }
 bool readMiddle50(unsigned char (&out)[c25::count*256])noexcept{
  if(!middle50||!regionProbe||!asyncReady()||!tinyDepthMemory||!vkMapMemory||!vkUnmapMemory)return false;
  void* mapped=nullptr;
  if(vkMapMemory(device,tinyDepthMemory,0,stageSize50,0,&mapped)!=VK_SUCCESS)return false;
  if(mapped)std::memcpy(out,static_cast<const unsigned char*>(mapped)+middleOffset50,sizeof(out));
  vkUnmapMemory(device,tinyDepthMemory);
  return mapped!=nullptr;
 }
 bool readReplayTiles(c27_replay::Tiles& tiles)noexcept{
  if(!regionProbe||!tinyDepthMemory||!asyncReady()||!vkMapMemory||!vkUnmapMemory)return false;
  void* data=nullptr;
  if(vkMapMemory(device,tinyDepthMemory,0,c25::bytes,0,&data)!=VK_SUCCESS)return false;
  if(data)std::memcpy(tiles.data,data,c25::bytes);
  vkUnmapMemory(device,tinyDepthMemory);
  return data!=nullptr;
 }
 bool shareColors50(uint32_t reader) noexcept {
  if(device)return readerFamily50==reader;
  readerFamily50=reader;return true;
 }
 void requestRegions() noexcept {regionProbe=true;}
 template<class Receipt> void reportRegions(c26::Frame& prev,FILE* log,unsigned deviceId,const Receipt& r,unsigned uid,c41::History* history=nullptr) noexcept {
  if(!regionProbe||regionReported||!log||!asyncReady()||!tinyDepthMemory||!uid||
     !r.originalPresentSucceeded||!r.gpuCopiesComplete||!r.finalDisplayColorCopied||
     !r.stageUid||r.stageUid>=r.candidateUid||r.candidateUid>=r.presentUid||
     r.beforePresentUid!=r.presentUid||r.presentUid>uid||
     r.width!=snapshotWidth||r.height!=snapshotHeight)return;
  regionReported=true;
  void* mapped=nullptr;
  if(vkMapMemory(device,tinyDepthMemory,0,c25::bytes,0,&mapped)!=VK_SUCCESS){
   prev.serial=0;
   std::fprintf(log,"LDGF_C25_MAP_FAILED serial=%llu\n",static_cast<unsigned long long>(r.serial));return;
  }
  c25::Diff diffs[c25::count]{};
  for(unsigned i=0;i<c25::count;++i){
   auto p=static_cast<const unsigned char*>(mapped)+i*c25::stride;
   diffs[i]=c25::compare(p,p+c24::preOffset);
  }
  static_assert(c24::preOffset==256,"C26 pair layout");
  const char* decision=c26::classify(diffs);
  c26::Frame cur{deviceId,r.generation,r.epoch,r.width,r.height,r.serial,{}};
  const bool local=std::strcmp(decision,"local")==0;
  if(local)std::memcpy(cur.data,mapped,c25::bytes);
  vkUnmapMemory(device,tinyDepthMemory);
  const bool paired=local&&c26::adjacent(prev,cur);
  auto fit=paired?c26::check(prev.data,cur.data):c26::Counts{};
  std::fprintf(log,"LDGF_C26_MODEL device=%u generation=%u epoch=%u serial=%llu present_uid=%u pattern=%s paired=%u weak=%u incompatible=%u compatible=%u alpha_certified=0 generated_present=0\n",
    deviceId,r.generation,r.epoch,static_cast<unsigned long long>(r.serial),r.presentUid,decision,unsigned(paired),fit.weak,fit.rejected,fit.compatible);
  if(history){
   const auto v=history->push(cur,local);
   std::fprintf(log,"LDGF_C41_HOLDOUT generation=%u epoch=%u serial=%llu present_uid=%u pattern=%s tested=%u changed=%u weak=%u rejected=%u predicted=%u partial=%u failed=%u alpha_certified=0 hud_verified=0 submit=0\n",
     r.generation,r.epoch,static_cast<unsigned long long>(r.serial),r.presentUid,decision,unsigned(v.tested),
     v.changed,v.weak,v.rejected,v.predicted,v.partial,v.failed);
  }
  if(local)prev=cur;else prev.serial=0;
  for(unsigned i=0;i<c25::count;++i){
   auto& d=diffs[i];
   std::fprintf(log,"LDGF_C25_DIFF device=%u generation=%u epoch=%u serial=%llu stage_uid=%u candidate_uid=%u present_uid=%u complete_uid=%u extent=%ux%u region=%u x=%u y=%u changed=%u peak=%u sum=%u mask=%016llx hud_verified=0 generated_present=0\n",
    deviceId,r.generation,r.epoch,static_cast<unsigned long long>(r.serial),r.stageUid,r.candidateUid,r.presentUid,uid,
    r.width,r.height,i,c25::origin(r.width,i,0),c25::origin(r.height,i,1),d.changed,d.peak,d.sum,static_cast<unsigned long long>(d.mask));
  }
  std::fflush(log);
 }
 void requestC16(ldgf_c16::Row* row,ldgf_c16::Row* pre=nullptr){c16Row=row;preTile=pre;}
 void publishC16(uint32_t uid)noexcept{
  if(!c16Row||!asyncReady()||!tinyDepthMemory||!uid)return;
  auto* row=c16Row;c16Row=nullptr;
  auto* pre=preTile;preTile=nullptr;
  const unsigned bytes=pre?512u:c24::tileBytes(row->format,true);
  if(!bytes)return;
  void* mapped=nullptr;
  if(vkMapMemory(device,tinyDepthMemory,0,bytes,0,&mapped)!=VK_SUCCESS)return;
  const bool valid=c24::split(*row,pre,mapped,bytes);
  vkUnmapMemory(device,tinyDepthMemory);
  if(!valid)return;
  if(pre){pre->completeUid=uid;InterlockedExchange(&pre->ready,1);}
  row->completeUid=uid;InterlockedExchange(&row->ready,1);
 }
 struct ColorPairResources {
  VkDevice device{};VkPhysicalDevice physical{};VkQueue queue{};
  VkImage preAlpha{},finalDisplay{};
  VkFormat format=VK_FORMAT_UNDEFINED;
  VkImageLayout preLayout=VK_IMAGE_LAYOUT_UNDEFINED,
                finalLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  uint32_t family=UINT32_MAX,width=0,height=0;
  bool fullyFenced=false;
 };
 ColorPairResources colorPairResources()const noexcept{
  ColorPairResources x{};
  if(!completed||!asyncReady()||!privateColor.image||
     !privateDepth.image||privateColor.format!=privateDepth.format||
     privateColor.aspects!=VK_IMAGE_ASPECT_COLOR_BIT||
     privateDepth.aspects!=VK_IMAGE_ASPECT_COLOR_BIT)return x;
  x.device=device;x.physical=physical;x.queue=queue;
  x.family=family;x.width=snapshotWidth;x.height=snapshotHeight;
  x.preAlpha=privateColor.image;x.finalDisplay=privateDepth.image;
  x.format=privateColor.format;
  x.preLayout=x.finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  x.fullyFenced=true;
  return x;
 }
 struct Resources {
  VkDevice device{};VkPhysicalDevice physical{};VkQueue queue{};
  uint32_t family=0,width=0,height=0;
  VkImage color{},depth{};
  VkFormat colorFormat=VK_FORMAT_UNDEFINED,depthFormat=VK_FORMAT_UNDEFINED;
  VkImageLayout colorLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImageLayout depthLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  bool complete=false;
 };
 Resources resources() const noexcept {
  return {device,physical,queue,family,snapshotWidth,snapshotHeight,
          privateColor.image,privateDepth.image,
          privateColor.format,privateDepth.format,
          completed?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,
          completed&&!colorOnly?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_UNDEFINED,
          completed};
 }
 // NOT a completion proof: only an authenticated native queue-order
 // snapshot AFTER both our copy and the original DXVK return marker
 // have been successfully enqueued on exactly this live queue.
 // The private images must stay pinned until the downstream converter
 // fence AND both producer fences retire.
 bool asyncQueued(IDirect3DDevice9* d)const noexcept{
  return d&&asyncStarted&&asyncReturnSubmitted&&pending&&!completed&&
    !asyncFaulted&&fence&&asyncReturnFence&&device&&queue&&
    privateColor.image&&privateDepth.image&&
    colorPin.retained()&&depthPin.retained()&&nativeMatches(d);
 }
 Resources orderedResources(IDirect3DDevice9* d)const noexcept{
  if(!asyncQueued(d))return {};
  return {device,physical,queue,family,snapshotWidth,snapshotHeight,
    privateColor.image,privateDepth.image,
    privateColor.format,privateDepth.format,
    // Layout is only a *scheduled GPU result*: it is not CPU-ready.
    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,false};
 }
 // A previously timed-out copy can retire on a later valid Host frame.
 // Never poll an expired VkDevice and never infer success from VK_NOT_READY.
 // This only makes an already-submitted private copy safe to destroy.
 bool pollRetiredFence() noexcept {
  if(!pending)return sourceReturn.canRetire(false);
  if(!device||!fence||!vkGetFenceStatus)return false;
  if(vkGetFenceStatus(device,fence)!=VK_SUCCESS)return false;
  pending=false;return sourceReturn.canRetire(false);
 }
 bool gpuPending() const noexcept {return !sourceReturn.canRetire(pending);}
 // Only legal after once() has returned fenced AND DXVK sources restored.
 // No separate native GPU submission is needed: tiles copied in that fence.
 ldgf_f7_pixels::Summary readTinyDepthPixels(
      std::array<uint32_t,ldgf_f7_pixels::Samples>* outputWords=nullptr) {
  ldgf_depth::require(tinyDepthRequested&&tinyDepthQueued&&
                      completed&&!gpuPending()&&tinyDepthMemory,
                      "F7 depth tiles unavailable or GPU still pending");
  void* mapped=nullptr;
  ldgf_depth::check(vkMapMemory(device,tinyDepthMemory,0,
                               ldgf_f7_pixels::Bytes,0,&mapped),
                    "F7 depth tile map");
  if(!mapped){vkUnmapMemory(device,tinyDepthMemory);
              throw std::runtime_error("F7 mapped pixels absent");}
  std::array<uint32_t,ldgf_f7_pixels::Samples> samples{};
  std::memcpy(samples.data(),mapped,ldgf_f7_pixels::Bytes);
  vkUnmapMemory(device,tinyDepthMemory);
  if(outputWords)*outputWords=samples; // Existing 6.4KB, no extra GPU work.
  return ldgf_f7_pixels::analyze(samples.data(),samples.size());
 }
 Snapshot()=default;
 Snapshot(const Snapshot&)=delete;
 Snapshot& operator=(const Snapshot&)=delete;
 ~Snapshot(){
  // A private-copy fence alone cannot certify a DXVK layout restoration.
  // Keep every source COM reference and all private Vulkan allocations
  // quarantined if the DXVK return/wait was interrupted or refused.
  if(!sourceReturn.canRetire(pending))return;
  if(!device){midPin50.release();depthPin.release();colorPin.release();return;}
  // On fence timeout or ambiguous submit, never free images that may
  // still be referenced by the GPU. This single-shot pilot intentionally
  // quarantines the native allocations until VkDevice retirement instead
  // of blocking the D3D9/Present thread on vkQueueWaitIdle.
  if(tinyDepthBuffer&&vkDestroyBuffer)
   vkDestroyBuffer(device,tinyDepthBuffer,nullptr);
  if(tinyDepthMemory&&vkFreeMemory)
   vkFreeMemory(device,tinyDepthMemory,nullptr);
  free(privateDepth);free(privateColor);
  if(asyncReturnFence&&vkDestroyFence)
   vkDestroyFence(device,asyncReturnFence,nullptr);
  if(fence&&vkDestroyFence)vkDestroyFence(device,fence,nullptr);
  if(pool&&vkDestroyCommandPool)vkDestroyCommandPool(device,pool,nullptr);
  midPin50.release();depthPin.release();colorPin.release();
 }
 struct Result {
  uint32_t width=0,height=0,colorFormat=0,depthFormat=0;
  double elapsedMs=0;
  bool privateGpuComplete=false;
 };
 // F7 async experiment: records two real D3D9/DXVK images into an
 // independent owned color/depth pair. The source layouts are restored
 // after queueing the copy. VkFence status is polled on later live Host
 // callbacks; never block the Present callback with vkWaitForFences.
 // No SDK dispatch, native Acquire, or frame-generation admission here.
 bool nativeMatches(IDirect3DDevice9* d) const noexcept {
  if(!device||!d)return false;
  RefDevice live;
  if(FAILED(d->QueryInterface(__uuidof(ID3D9VkInteropDevice),
       reinterpret_cast<void**>(live.put())))||!live.p)return false;
  VkInstance i{};VkPhysicalDevice p{};VkDevice v{};VkQueue q{};
  uint32_t fam=0;
  live->GetVulkanHandles(&i,&p,&v);
  live->GetSubmissionQueue(&q,nullptr,&fam);
  return i==instance&&p==physical&&v==device&&q==queue&&fam==family;
 }
 // The same real DXVK borrow/copy/return-fence code can snapshot
 // TWO display colors, not only one scene color + depth. Both sources
 // must have identical Vulkan formats, and stay separately COM pinned.
 void beginColorPairAsync(IDirect3DDevice9* d,
                          IDirect3DSurface9* preAlpha,
                          IDirect3DSurface9* finalColor,
                          uint32_t width,uint32_t height,IDirect3DSurface9* middle=nullptr){
  beginPairAsync(d,preAlpha,finalColor,width,height,false,middle);
 }
 void beginAsync(IDirect3DDevice9* d,IDirect3DSurface9* color,
                 IDirect3DSurface9* depth,
                 uint32_t width,uint32_t height){
  beginPairAsync(d,color,depth,width,height,true);
 }
 void beginPairAsync(IDirect3DDevice9* d,IDirect3DSurface9* color,
                 IDirect3DSurface9* depth,
                 uint32_t width,uint32_t height,bool secondIsDepth,IDirect3DSurface9* middle=nullptr){
  ldgf_depth::require(d&&color&&depth&&(!device||asyncReady()),
                      "F7 async requires fresh or fully retired owner");
  ldgf_depth::require(width>=64&&height>=64&&width<=2560&&height<=1440,
                      "F7 async viewport rejected");
  Source a{},b{};
  get(a,color,false,width,height);
  get(b,depth,secondIsDepth,width,height);
  if(!secondIsDepth)
   ldgf_depth::require(a.info.format==b.info.format,
                       "C03 paired display colors format mismatch");
  ldgf_depth::require(a.image!=b.image,"F7 async source alias");
  ldgf_depth::require(colorPin.hold(a.surface,a.interop.p)&&
                      depthPin.hold(b.surface,b.interop.p),
                      "F7 async source pin failed");
  if(!device){
   load(d);make(privateColor,a);make(privateDepth,b);
   VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   ldgf_depth::check(vkCreateFence(device,&fi,nullptr,&asyncReturnFence),
                     "F7 async return marker fence");
  }else{
   ldgf_depth::require(nativeMatches(d)&&
       width==snapshotWidth&&height==snapshotHeight&&
       a.info.format==privateColor.format&&
       b.info.format==privateDepth.format,
       "F7 async reused owner extent/format/device mismatch");
   ldgf_depth::check(vkResetCommandPool(device,pool,0),
                     "F7 async reset existing command pool");
   const VkFence fences[]{fence,asyncReturnFence};
   ldgf_depth::check(vkResetFences(device,2,fences),
                     "F7 async reset both completed fences");
   asyncStarted=asyncReturnSubmitted=asyncFaulted=false;
   pending=completed=false;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&bi),"F7 async record begin");
  if(c16Row){
   const auto fmt=secondIsDepth?a.info.format:b.info.format;
   if(!c24::tileBytes(uint32_t(fmt),secondIsDepth)||width<8||height<8||(secondIsDepth&&preTile))c16Row=nullptr;
   else{
    try{if(!tinyDepthBuffer)allocateTinyDepthBuffer();}
    catch(...){c16Row=nullptr;} // Optional staging never disables the base copy.
    if(c16Row){
     c16Row->width=width;c16Row->height=height;c16Row->format=uint32_t(fmt);
     if(preTile){preTile->width=width;preTile->height=height;preTile->format=uint32_t(fmt);}
    }
   }
  }
  if(regionProbe){
   regionProbe=!secondIsDepth&&width>=64&&height>=64&&a.info.format==VK_FORMAT_B8G8R8A8_UNORM;
   if(regionProbe&&!tinyDepthBuffer){
    try{allocateTinyDepthBuffer();}catch(...){regionProbe=false;}
   }
  }
  Source mid{};
  middle50=false;
  if(middle&&regionProbe&&!secondIsDepth){
   try{
    get(mid,middle,false,width,height);
    middle50=mid.image!=a.image&&mid.image!=b.image&&mid.info.format==a.info.format&&
       midPin50.hold(mid.surface,mid.interop.p);
   }catch(...){middle50=false;}
  }
  copy(a,privateColor,false,regionProbe||(c16Row&&(secondIsDepth||preTile)),(regionProbe||preTile)?c24::preOffset:0);
  copy(b,privateDepth,false,regionProbe||(c16Row&&!secondIsDepth));
  if(middle50){
   c50::readTiles(cmd,mid.image,tinyDepthBuffer,width,height,middleOffset50,
                  vkCmdCopyImageToBuffer,vkCmdPipelineBarrier);
  }
  ldgf_depth::check(vkEndCommandBuffer(cmd),"F7 async record end");
  snapshotWidth=width;snapshotHeight=height;asyncStarted=true;
  try{
   sourceReturn.beginBorrow();
   dxvk->TransitionTextureLayout(a.interop.p,&a.range,a.layout,
                                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   a.transitioned=true;
   dxvk->TransitionTextureLayout(b.interop.p,&b.range,b.layout,
                                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   b.transitioned=true;
   if(middle50){
    dxvk->TransitionTextureLayout(mid.interop.p,&mid.range,mid.layout,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    mid.transitioned=true;
   }
   dxvk->FlushRenderingCommands();
   VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;
   dxvk->LockSubmissionQueue();
   pending=true; // Ambiguous native submission always quarantines owner.
   const VkResult submitStatus=vkQueueSubmit(queue,1,&sub,fence);
   dxvk->ReleaseSubmissionQueue();
   restore(mid);restore(b);restore(a);
   dxvk->FlushRenderingCommands();
   ldgf_depth::check(submitStatus,"F7 async native copy submit");
   VkSubmitInfo marker{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   dxvk->LockSubmissionQueue();
   const VkResult markerStatus=vkQueueSubmit(queue,1,&marker,asyncReturnFence);
   dxvk->ReleaseSubmissionQueue();
   ldgf_depth::check(markerStatus,"F7 async original source return marker");
   asyncReturnSubmitted=true;
  }catch(...){
   asyncFaulted=true;
   restore(mid);restore(b);restore(a);dxvk->FlushRenderingCommands();
   throw;
  }
 }
 bool pollAsync(IDirect3DDevice9* d) noexcept {
  if(!asyncStarted||asyncFaulted||!asyncReturnSubmitted||
     !device||!fence||!asyncReturnFence||!d)return false;
  if(!nativeMatches(d)){asyncFaulted=true;return false;}
  const VkResult copyStatus=vkGetFenceStatus(device,fence);
  if(copyStatus==VK_NOT_READY)return false;
  if(copyStatus!=VK_SUCCESS){asyncFaulted=true;return false;}
  const VkResult returnStatus=vkGetFenceStatus(device,asyncReturnFence);
  if(returnStatus==VK_NOT_READY)return false;
  if(returnStatus!=VK_SUCCESS){asyncFaulted=true;return false;}
  sourceReturn.confirmedReturn(true,true);
  pending=false;completed=true;
  midPin50.release();colorPin.release();depthPin.release();
  return true;
 }
 bool asyncReady()const noexcept{
  return asyncStarted&&completed&&!asyncFaulted&&!gpuPending();
 }
 bool asyncPoisoned()const noexcept{return asyncFaulted;}
 Result once(IDirect3DDevice9* d,IDirect3DSurface9* color,
             IDirect3DSurface9* depth,uint32_t width,uint32_t height,
             bool captureColorOnly=false,bool depthPixelSample=false) {
  ldgf_depth::require(!device,"snapshot is one-shot per device generation");
  ldgf_depth::require(width>=64&&height>=64&&width<=2560&&height<=1440,
                      "snapshot bounded dimensions");
  ldgf_depth::require(!depthPixelSample||!captureColorOnly,
                      "F7 depth sample requires a depth source");
  Source a{},b{};
  get(a,color,false,width,height);
  if(!captureColorOnly){
   get(b,depth,true,width,height);
   ldgf_depth::require(a.image!=b.image,"snapshot aliased sources");
  }
  // Pin the D3D9 Surface + DXVK Interop interfaces independently of
  // caller/local QI lifetimes. In a timed-out submission they remain pinned
  // until a later successful fence check, or intentionally quarantined.
  ldgf_depth::require(colorPin.hold(a.surface,a.interop.p),
                     "snapshot color owner pin");
  if(!captureColorOnly)
   ldgf_depth::require(depthPin.hold(b.surface,b.interop.p),
                      "snapshot depth owner pin");
  colorOnly=captureColorOnly;
  load(d);
  make(privateColor,a);
  if(!colorOnly)make(privateDepth,b);
  if(depthPixelSample){
   ldgf_depth::require(b.info.format==VK_FORMAT_D24_UNORM_S8_UINT,
                       "F7 pixel observer supports D24 depth only");
   allocateTinyDepthBuffer();
   tinyDepthRequested=true;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  ldgf_depth::check(vkBeginCommandBuffer(cmd,&bi),"snapshot begin");
  copy(a,privateColor);
  if(!colorOnly)copy(b,privateDepth,depthPixelSample);
  ldgf_depth::check(vkEndCommandBuffer(cmd),"snapshot end");
  auto started=std::chrono::steady_clock::now();
  try {
   sourceReturn.beginBorrow(); // BEFORE first possibly queued transition
   // Wait until DXVK transitions and previous writes are visible. The
   // private copies are submitted only after both sources are ready.
   dxvk->TransitionTextureLayout(a.interop.p,&a.range,a.layout,
                                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
   a.transitioned=true;
   if(!colorOnly){
    dxvk->TransitionTextureLayout(b.interop.p,&b.range,b.layout,
                                  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    b.transitioned=true;
   }
   dxvk->FlushRenderingCommands();
   ldgf_depth::require(dxvk->WaitForResource(a.surface,0),
                       "snapshot color wait");
   if(!colorOnly)
    ldgf_depth::require(dxvk->WaitForResource(b.surface,0),
                        "snapshot depth wait");
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
   dxvk->LockSubmissionQueue();
   pending=true; // Failed submission may still leave GPU ownership uncertain.
   VkResult status=vkQueueSubmit(queue,1,&submit,fence);
   dxvk->ReleaseSubmissionQueue();
   ldgf_depth::check(status,"snapshot submit");
   ldgf_depth::check(vkWaitForFences(device,1,&fence,VK_TRUE,250000000ull),
                     "snapshot GPU fence");
   pending=false;
   if(!colorOnly)restore(b);
   restore(a);
   dxvk->FlushRenderingCommands();
   ldgf_depth::require(dxvk->WaitForResource(a.surface,0),
                       "snapshot restored color wait");
   if(!colorOnly)
    ldgf_depth::require(dxvk->WaitForResource(b.surface,0),
                        "snapshot restored depth wait");
   sourceReturn.confirmedReturn(true,true); // Both DXVK return waits passed
  }catch(...){
   // The source restore transitions are serialized onto DXVK's
   // original queue after this attempted copy; never wait unbounded.
   // If pending, the native copy targets will be quarantined by ~Snapshot.
   restore(b);restore(a);
   dxvk->FlushRenderingCommands();
   throw;
  }
  const double ms=std::chrono::duration<double,std::milli>(
     std::chrono::steady_clock::now()-started).count();
  snapshotWidth=width;snapshotHeight=height;completed=true;
  return {width,height,uint32_t(privateColor.format),
          uint32_t(privateDepth.format),ms,true};
 }
};
} // namespace ldgf_fsr_snapshot
