// SPDX-License-Identifier: MIT
// Real pinned HEV2 submitRead service and real Vulkan commands/fences.
// Only the D3D9-to-device and surface ownership side is a test double.
#include "../tools/semantic_vulkan_fixture.h"
#include <hev2_gpu.h>
#include "../tools/hev2/read.h"
#include <cassert>
#include <chrono>
#include <thread>
using namespace ldgf::hev2;
using namespace ldb_gpu;
static Driver* driver;
static Image* src;
static bool locked=false;
static unsigned flushes=0,locks=0;
struct Bridge : Device {
 void handles(void** i,void** p,void** d)override{
  *i=driver->instance;*p=driver->physical;*d=driver->device;
 }
 void queue(void** q,uint32_t* i,uint32_t* f)override{*q=driver->queue;*i=0;*f=driver->family;}
 void transition(void*,const void*,uint32_t,uint32_t)override{assert(false);}
 void flush()override{assert(!locked);++flushes;}
 void lockQueue()override{assert(!locked);locked=true;++locks;}
 void unlockQueue()override{assert(locked);locked=false;}
} bridge;
struct Dev : IDirect3DDevice9 {
 HRESULT QueryInterface(const GUID& id,void** out)override{
  assert(id.a==deviceId.a);*out=&bridge;bridge.AddRef();return S_OK;
 }
} dev;
struct T : Texture {
 HRESULT image(uint64_t* h,uint32_t* layout,ImageInfo* info)override{
  *h=(uint64_t)src->image;*layout=VK_IMAGE_LAYOUT_GENERAL;
  info->width=W;info->height=H;info->format=VK_FORMAT_R8G8B8A8_UNORM;
  info->samples=info->mips=info->depth=info->layers=1;
  info->usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
  return S_OK;
 }
} tex;
struct S : IDirect3DSurface9 {
 HRESULT GetDevice(IDirect3DDevice9** p)override{*p=&dev;dev.AddRef();return S_OK;}
 uint32_t GetType()override{return D3DRTYPE_SURFACE;}
 HRESULT GetDesc(D3DSURFACE_DESC* d)override{*d={W,H,0,21};return S_OK;}
 HRESULT QueryInterface(const GUID& id,void** out)override{
  assert(id.a==textureId.a);*out=&tex;tex.AddRef();return S_OK;
 }
} surface;
FARPROC GetProcAddress(HMODULE,const char* name){
 assert(!std::strcmp(name,"vkGetInstanceProcAddr"));
 return reinterpret_cast<FARPROC>(vkGetInstanceProcAddr);
}
static void* record(void* data,const LDBGpuContext* ctx,const LDBGpuImage* a,uint32_t n){
 assert(!locked&&ctx->device==driver->device&&ctx->queueFamily==driver->family);
 if(n!=1||a->format!=VK_FORMAT_R8G8B8A8_UNORM||a->samples!=1||a->mipLevels!=1||
    a->layers!=1||a->layout!=VK_IMAGE_LAYOUT_GENERAL||!(a->usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return nullptr;
 driver->begin();
 auto cmd=driver->cmd;
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=(VkImage)a->image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.oldLayout=VK_IMAGE_LAYOUT_GENERAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 VkBufferImageCopy region{};region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 region.imageOffset={int(a->width/2),int(a->height/2),0};region.imageExtent={1,1,1};
 vkCmdCopyImageToBuffer(cmd,b.image,b.newLayout,static_cast<Buffer*>(data)->buffer,1,&region);
 std::swap(b.oldLayout,b.newLayout);b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
 VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
   0,1,&host,0,nullptr,1,&b);
 vkcheck(vkEndCommandBuffer(cmd),"record read");return cmd;
}
int main(){
 {
 Driver d;driver=&d;
 Image img(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
 src=&img;Buffer b(d,4);
 d.begin();
 img.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,
   VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkClearColorValue col{{1.f,0.f,1.f,1.f}};
 VkImageSubresourceRange sub{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdClearColorImage(d.cmd,img.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&col,1,&sub);
 img.transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_TRANSFER_WRITE_BIT,
   VK_ACCESS_MEMORY_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
 d.submit();
 auto& api=*static_cast<const LDBGpuApi*>(queryInterface(LDB_GPU_V2,1));
 ReadSlot slot;
 auto issue=[&](unsigned frame){return slot.issue(api,&dev,7,1,frame,&surface,record,&b);};
 assert(issue(1)==E_UNEXPECTED);
 for(unsigned i=1;i<=32;i++){
  std::memset(b.mapped,0,4);
  { ReadScope scope(&dev);assert(issue(i)==S_OK&&issue(i)==D3DERR_WASSTILLDRAWING); }
  assert(slot.poll(api,&dev,7,2)==ReadState::Busy);
  auto stop=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(slot.poll(api,&dev,7,1)==ReadState::Busy){
   assert(std::chrono::steady_clock::now()<stop);std::this_thread::yield();
  }
  assert(!slot.consume(7,2,i)&&!slot.consume(7,1,i+1)&&slot.consume(7,1,i)&&!slot.consume(7,1,i));
  assert(*static_cast<uint32_t*>(b.mapped)==0xffff00ffu);
  poll();assert(surface.refs==1);
 }
 {ReadScope scope(&dev);assert(issue(33)==S_OK);}
 assert(retire(&dev));slot.retire();
 assert(slot.poll(api,&dev,7,1)==ReadState::Invalidated&&surface.refs==1);
 assert(!locked&&locks==33&&flushes==33&&bridge.refs==1&&dev.refs==1&&tex.refs==1);
 }
 assert(!validationErrors.load());
 std::puts("C51_HEV2_GPU_PASS d3d_mock=1 real_vulkan=1 pixel_reads=32 retire_inflight=1 validation_errors=0");
}
