// SPDX-License-Identifier: MIT
#include "c51_d3d_fixture.h"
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
 // Fault injection only. A failed submit with a live token must drain,
 // but can never provide a consumable mesh, even after successful release.
 {
  ReadSlot rejected;S other{};
  LDBGpuBufferApi buffers{};buffers.size=sizeof(buffers);buffers.version=2;
  buffers.submit=[](IDirect3DDevice9*,IDirect3DResource9* const*,uint32_t,LDBGpuBufferRecord,
                    void*,uint64_t* t,uint64_t)->HRESULT{*t=77;return E_FAIL;};
  auto callback=[](void*,const LDBGpuContext*,const LDBGpuBuffer*,uint32_t)->void*{return nullptr;};
  static unsigned releases=0,checks=0;
  auto fake=api;
  fake.completion=[](IDirect3DDevice9*,uint64_t t)->HRESULT{assert(t==77);return checks++?S_OK:S_FALSE;};
  fake.release=[](IDirect3DDevice9*,uint64_t t)->HRESULT{assert(t==77);++releases;return S_OK;};
  assert(rejected.issueMesh(buffers,&dev,7,1,41,&surface,&other,callback,&b)==E_FAIL);
  assert(rejected.poll(fake,&dev,7,2)==ReadState::Busy&&!checks);
  assert(rejected.poll(fake,&dev,7,1)==ReadState::Busy&&!releases);
  assert(rejected.poll(fake,&dev,7,1)==ReadState::Invalidated&&!rejected.consume(7,1,41));
  assert(rejected.poll(fake,&dev,7,1)==ReadState::Invalidated&&releases==1&&checks==2);
  std::puts("C116_TOKEN_PASS injected=1 pending=1 released_once=1 consumed=0");
 }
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
