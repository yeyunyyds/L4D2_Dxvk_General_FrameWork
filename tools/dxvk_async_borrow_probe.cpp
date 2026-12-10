// SPDX-License-Identifier: MIT
// DXVK 2.6.1 experimental D3D9 -> same graphics-queue Vulkan source
// borrow/restore test. Standalone Windows x64; NEVER runs inside L4D2.
// Default retains the DXVK pre-copy wait; opt-in queue-order experiment omits it.
// AFTER the native copy is submitted, its GPU fence and the DXVK
// resource-return receipt are polled separately, without a fence wait.
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <vulkan/vulkan.h>
#include "dxvk_capture_shared.h"
#include "host_extension/fsr_async_fences.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

using namespace dxvk_capture;
using namespace ldgf_fsr_async;
namespace {
constexpr uint32_t Count=6,RollingCount=24;
constexpr uint32_t W=320,H=192;
constexpr VkDeviceSize Bytes=VkDeviceSize(W)*H*4;
struct Procs {
 VkDevice device{};
 PFN_vkCreateCommandPool createPool{};
 PFN_vkDestroyCommandPool destroyPool{};
 PFN_vkAllocateCommandBuffers allocCommands{};
 PFN_vkResetCommandPool resetPool{};
 PFN_vkResetCommandBuffer resetCommand{};
 PFN_vkBeginCommandBuffer begin{};
 PFN_vkEndCommandBuffer end{};
 PFN_vkCmdPipelineBarrier barrier{};
 PFN_vkCmdCopyImage copy{};
 PFN_vkCmdCopyImageToBuffer readback{};
 PFN_vkCreateImage createImage{};
 PFN_vkDestroyImage destroyImage{};
 PFN_vkGetImageMemoryRequirements imageRequirements{};
 PFN_vkAllocateMemory allocMemory{};
 PFN_vkFreeMemory freeMemory{};
 PFN_vkBindImageMemory bindImage{};
 PFN_vkCreateBuffer createBuffer{};
 PFN_vkDestroyBuffer destroyBuffer{};
 PFN_vkGetBufferMemoryRequirements bufferRequirements{};
 PFN_vkBindBufferMemory bindBuffer{};
 PFN_vkMapMemory map{};
 PFN_vkUnmapMemory unmap{};
 PFN_vkCreateFence createFence{};
 PFN_vkDestroyFence destroyFence{};
 PFN_vkResetFences resetFences{};
 PFN_vkQueueSubmit submit{};
 PFN_vkGetFenceStatus fenceStatus{};
 PFN_vkGetPhysicalDeviceMemoryProperties memoryProperties{};
 void load(VkInstance instance,VkDevice vk) {
  device=vk;
  // DXVK may load Wine's Vulkan dispatch without a pre-existing
  // vulkan-1.dll HMODULE. Load the public Vulkan loader explicitly,
  // as the existing standalone Capture fixture already does.
  const auto lib=LoadLibraryW(L"vulkan-1.dll");
  if(!lib)throw std::runtime_error("vulkan-1.dll LoadLibrary failed");
  const auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(
    GetProcAddress(lib,"vkGetInstanceProcAddr"));
  if(!gipa)throw std::runtime_error("vkGetInstanceProcAddr missing");
  const auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
    gipa(instance,"vkGetDeviceProcAddr"));
  if(!gdpa)throw std::runtime_error("vkGetDeviceProcAddr missing");
#define GET(member,name) member=reinterpret_cast<PFN_##name>(gdpa(vk,#name));if(!member)throw std::runtime_error(#name);
  GET(createPool,vkCreateCommandPool)
  GET(destroyPool,vkDestroyCommandPool)
  GET(allocCommands,vkAllocateCommandBuffers)
  GET(resetPool,vkResetCommandPool)
  GET(resetCommand,vkResetCommandBuffer)
  GET(begin,vkBeginCommandBuffer)
  GET(end,vkEndCommandBuffer)
  GET(barrier,vkCmdPipelineBarrier)
  GET(copy,vkCmdCopyImage)
  GET(readback,vkCmdCopyImageToBuffer)
  GET(createImage,vkCreateImage)
  GET(destroyImage,vkDestroyImage)
  GET(imageRequirements,vkGetImageMemoryRequirements)
  GET(allocMemory,vkAllocateMemory)
  GET(freeMemory,vkFreeMemory)
  GET(bindImage,vkBindImageMemory)
  GET(createBuffer,vkCreateBuffer)
  GET(destroyBuffer,vkDestroyBuffer)
  GET(bufferRequirements,vkGetBufferMemoryRequirements)
  GET(bindBuffer,vkBindBufferMemory)
  GET(map,vkMapMemory)
  GET(unmap,vkUnmapMemory)
  GET(createFence,vkCreateFence)
  GET(destroyFence,vkDestroyFence)
  GET(resetFences,vkResetFences)
  GET(submit,vkQueueSubmit)
  GET(fenceStatus,vkGetFenceStatus)
#undef GET
  memoryProperties=reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
    gipa(instance,"vkGetPhysicalDeviceMemoryProperties"));
  if(!memoryProperties)throw std::runtime_error("memoryProperties missing");
 }
};
struct Slot {
 VkImage image{};
 VkDeviceMemory imageMemory{};
 VkBuffer buffer{};
 VkDeviceMemory bufferMemory{};
 VkFence fence{},returnFence{};
 VkCommandBuffer command{};
 void* mapped=nullptr;
 bool initialized=false,pending=false,returnQueued=false,copyReady=false;
 uint32_t frame=0;
 Ticket ticket{};
 Com<IDirect3DSurface9> source; // pinned until BOTH native/copy proof
 Com<ID3D9VkInteropTexture> texture;
};
struct Session {
 Procs vk;
 VkInstance instance{};
 VkPhysicalDevice physical{};
 VkDevice device{};
 VkQueue queue{};
 uint32_t family=0;
 VkCommandPool pool{};
 VkPhysicalDeviceMemoryProperties memory{};
 std::array<Slot,slots> items{};
 Ring ring;
 ID3D9VkInteropDevice* interop=nullptr;
 bool hasInFlight=false;
 uint32_t captures=0,retired=0,notReady=0,skipped=0;
 bool precopyWait=true,rolling=false;
 explicit Session(ID3D9VkInteropDevice* x,bool wait,bool rollingMode):
     interop(x),precopyWait(wait),rolling(rollingMode) {
  x->GetVulkanHandles(&instance,&physical,&device);
  x->GetSubmissionQueue(&queue,nullptr,&family);
  if(!device||!queue||!physical)throw std::runtime_error("DXVK queue missing");
  vk.load(instance,device);
  vk.memoryProperties(physical,&memory);
  VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  p.queueFamilyIndex=family;
  p.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  vkcheck(vk.createPool(device,&p,nullptr,&pool),"command pool");
  VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  a.commandPool=pool;a.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  a.commandBufferCount=slots;
  std::array<VkCommandBuffer,slots> commands{};
  vkcheck(vk.allocCommands(device,&a,commands.data()),"commands");
  for(uint32_t i=0;i<slots;++i){
   items[i].command=commands[i];
   make(items[i]);
  }
 }
 uint32_t chooseMemory(uint32_t bits,VkMemoryPropertyFlags flags){
  for(uint32_t i=0;i<memory.memoryTypeCount;++i)
   if((bits&(1u<<i))&&
      (memory.memoryTypes[i].propertyFlags&flags)==flags)return i;
  throw std::runtime_error("private source buffer memory unavailable");
 }
 void make(Slot& s){
  VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  im.imageType=VK_IMAGE_TYPE_2D;im.format=VK_FORMAT_B8G8R8A8_UNORM;
  im.extent={W,H,1};im.mipLevels=1;im.arrayLayers=1;
  im.samples=VK_SAMPLE_COUNT_1_BIT;im.tiling=VK_IMAGE_TILING_OPTIMAL;
  im.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  im.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  vkcheck(vk.createImage(device,&im,nullptr,&s.image),"private image");
  VkMemoryRequirements needs{};
  vk.imageRequirements(device,s.image,&needs);
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.allocationSize=needs.size;
  alloc.memoryTypeIndex=chooseMemory(needs.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vk.allocMemory(device,&alloc,nullptr,&s.imageMemory),"private image memory");
  vkcheck(vk.bindImage(device,s.image,s.imageMemory,0),"private image bind");
  VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  b.size=Bytes;b.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  b.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  vkcheck(vk.createBuffer(device,&b,nullptr,&s.buffer),"private readback");
  vk.bufferRequirements(device,s.buffer,&needs);
  alloc.allocationSize=needs.size;
  alloc.memoryTypeIndex=chooseMemory(needs.memoryTypeBits,
      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  vkcheck(vk.allocMemory(device,&alloc,nullptr,&s.bufferMemory),"readback memory");
  vkcheck(vk.bindBuffer(device,s.buffer,s.bufferMemory,0),"readback bind");
  vkcheck(vk.map(device,s.bufferMemory,0,Bytes,0,&s.mapped),"readback map");
  VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkcheck(vk.createFence(device,&fence,nullptr,&s.fence),"private copy fence");
  vkcheck(vk.createFence(device,&fence,nullptr,&s.returnFence),"DXVK return marker fence");
 }
 void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout from,VkImageLayout to,
              VkAccessFlags src,VkAccessFlags dst,
              VkPipelineStageFlags before,VkPipelineStageFlags after) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.oldLayout=from;b.newLayout=to;b.srcAccessMask=src;b.dstAccessMask=dst;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vk.barrier(cmd,before,after,0,0,nullptr,0,nullptr,1,&b);
 }
 void record(Slot& s,const ImageInfo& img) {
  VkCommandBufferBeginInfo ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  ci.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkcheck(vk.begin(s.command,&ci),"private source begin");
  barrier(s.command,s.image,VK_IMAGE_LAYOUT_UNDEFINED,
      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,
      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkImageCopy c{};
  c.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  c.dstSubresource=c.srcSubresource;c.extent={W,H,1};
  vk.copy(s.command,img.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
      s.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&c);
  barrier(s.command,s.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,
      VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy r{};
  r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  r.imageExtent={W,H,1};
  vk.readback(s.command,s.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
      s.buffer,1,&r);
  VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  b.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vk.barrier(s.command,VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_PIPELINE_STAGE_HOST_BIT,0,1,&b,0,nullptr,0,nullptr);
  vkcheck(vk.end(s.command),"private source end");
 }
 bool capture(IDirect3DDevice9* d,uint32_t frame) {
  const Identity key{1,frame,frame,
     static_cast<uint64_t>(reinterpret_cast<uintptr_t>(device)),
     static_cast<uint64_t>(reinterpret_cast<uintptr_t>(queue))};
  const Ticket ticket=ring.reserve(key);
  if(!ticket){
   // A real frame still Presents on overflow. Do not stamp a fake capture,
   // overwrite an unretired image, or break the next view ordinal.
   if(rolling&&ring.occupied()==slots&&ring.skipAtCapacity(key)){
    ++skipped;return false;
   }
   throw std::runtime_error("async ring reservation refused");
  }
  auto& s=items[ticket.slot];
  if(s.pending)throw std::runtime_error("reused an unretired slot");
  // Rearm this slot only after native copy + return marker fence retire;
  // other in-flight slots are never reset when one command is recycled.
  if(s.frame){
   vkcheck(vk.resetFences(device,1,&s.fence),"slot copy fence reset");
   vkcheck(vk.resetFences(device,1,&s.returnFence),"slot return fence reset");
   vkcheck(vk.resetCommand(s.command,0),"slot command buffer reset");
  }
  s.ticket=ticket;
  s.frame=frame;
  hr(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,s.source.put()),"backbuffer");
  const ImageInfo img=imageInfo(s.source.get(),s.texture);
  if(img.create.extent.width!=W||img.create.extent.height!=H||
     img.create.format!=VK_FORMAT_B8G8R8A8_UNORM||
     img.layout==VK_IMAGE_LAYOUT_UNDEFINED)
   throw std::runtime_error("unsupported source image identity");
  record(s,img);
  VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  // Control retains writer synchronization. The isolated opt-in mode
  // tests same-queue ordering after flushing the DXVK command stream.
  interop->TransitionTextureLayout(s.texture.get(),&range,img.layout,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  interop->FlushRenderingCommands();
  if(precopyWait && !interop->WaitForResource(s.source.get(),0))
   throw std::runtime_error("DXVK writer fence unavailable");
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount=1;si.pCommandBuffers=&s.command;
  interop->LockSubmissionQueue();
  s.pending=true;
  const VkResult submitted=vk.submit(queue,1,&si,s.fence);
  interop->ReleaseSubmissionQueue();
  vkcheck(submitted,"private async submit");
  if(!ring.submitted(s.ticket,true))throw std::runtime_error("ring submitted");
  // Queue the RETURN on the DXVK internal CS thread immediately.
  // Never use D3D methods while LockSubmissionQueue is held.
  interop->TransitionTextureLayout(s.texture.get(),&range,
     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,img.layout);
  interop->FlushRenderingCommands();
  // Separate GPU marker after the DXVK return's command-stream flush.
  VkSubmitInfo marker{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  interop->LockSubmissionQueue();
  const VkResult marked=vk.submit(queue,1,&marker,s.returnFence);
  interop->ReleaseSubmissionQueue();
  vkcheck(marked,"DXVK return queue marker");
  s.returnQueued=true;
  hasInFlight=true;
  ++captures;
  return true;
 }
 bool tryRetire(Slot& s) {
  if(!s.pending)return true;
  const auto fence=vk.fenceStatus(device,s.fence);
  if(fence==VK_NOT_READY){++notReady;return false;}
  if(fence!=VK_SUCCESS)throw std::runtime_error("native copy fence failure");
  if(!s.copyReady){
   if(!ring.copyFence(s.ticket,Fence::Signaled))
    throw std::runtime_error("invalid producer fence state");
   s.copyReady=true;
  }
  // Required separate DXVK return proof; never equate raw VkFence with
  // DXVK's internal layout return. This may flush but must NOT wait.
  if(!s.returnQueued)return false;
  const auto result=vk.fenceStatus(device,s.returnFence);
  if(result==VK_NOT_READY){++notReady;return false;}
  if(result!=VK_SUCCESS)throw std::runtime_error("DXVK return queue marker failed");
  if(!interop->WaitForResource(s.source.get(),D3DLOCK_DONOTWAIT)){
   ++notReady;return false;
  }
  const auto* pixels=static_cast<const uint8_t*>(s.mapped);
  const auto expect=uint8_t((s.frame*13u)&255u);
  const size_t off=(size_t(H/2u)*W+W/2u)*4u;
  if(pixels[off+0]!=uint8_t(0x44)||pixels[off+1]!=uint8_t(0x33)||
     pixels[off+2]!=expect)
   throw std::runtime_error("async private image has incorrect DXVK source pixels");
  if(!ring.discardCompleted(s.ticket))throw std::runtime_error("early retirement");
  s.texture.reset();s.source.reset();
  s.pending=s.returnQueued=s.copyReady=false;
  ++retired;
  return true;
 }
 // Polling on a subsequent frame never waits for the GPU.
 void pollReady() {
  for(auto& s:items)tryRetire(s);
 }
 void retireBatch() {
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
  while(ring.occupied()) {
   if(std::chrono::steady_clock::now()>deadline)
    throw std::runtime_error("async source or DXVK return did not retire");
   for(auto& s:items)tryRetire(s);
   if(ring.occupied())std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  vkcheck(vk.resetPool(device,pool,0),"retired async command pool reset");
  for(auto& s:items){
   vkcheck(vk.resetFences(device,1,&s.fence),"retired fence reset");
   vkcheck(vk.resetFences(device,1,&s.returnFence),"return marker reset");
  }
 }
 void cleanup() {
  if(ring.occupied())throw std::runtime_error("unsafe in-flight cleanup");
  for(auto& s:items){
   if(s.mapped)vk.unmap(device,s.bufferMemory);
   if(s.fence)vk.destroyFence(device,s.fence,nullptr);
   if(s.returnFence)vk.destroyFence(device,s.returnFence,nullptr);
   if(s.buffer)vk.destroyBuffer(device,s.buffer,nullptr);
   if(s.bufferMemory)vk.freeMemory(device,s.bufferMemory,nullptr);
   if(s.image)vk.destroyImage(device,s.image,nullptr);
   if(s.imageMemory)vk.freeMemory(device,s.imageMemory,nullptr);
  }
  if(pool)vk.destroyPool(device,pool,nullptr);
  pool={};
 }
 ~Session() {
  if(!pool)return;
  if(ring.occupied())return; // quarantine until process/device retirement
  cleanup();
 }
};
void run(const std::wstring& path,bool precopyWait,bool rolling) {
 HMODULE dll=LoadLibraryW(path.c_str());
 if(!dll)throw std::runtime_error("selected D3D9 DLL unavailable");
 const auto create=reinterpret_cast<IDirect3D9*(WINAPI*)(UINT)>(
     GetProcAddress(dll,"Direct3DCreate9"));
 if(!create)throw std::runtime_error("D3D9 exported entry absent");
 WNDCLASSW wc{};wc.lpfnWndProc=DefWindowProcW;
 wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LDGFAsyncSourceCI";
 if(!RegisterClassW(&wc))throw std::runtime_error("window class");
 HWND hwnd=CreateWindowW(wc.lpszClassName,L"LDGF async DXVK",WS_OVERLAPPEDWINDOW,
    CW_USEDEFAULT,CW_USEDEFAULT,340,240,nullptr,nullptr,wc.hInstance,nullptr);
 if(!hwnd)throw std::runtime_error("window create");
 ShowWindow(hwnd,SW_SHOW);
 Com<IDirect3D9> api;*api.put()=create(D3D_SDK_VERSION);
 if(!api.get())throw std::runtime_error("Direct3DCreate9");
 D3DPRESENT_PARAMETERS pp{};
 pp.BackBufferWidth=W;pp.BackBufferHeight=H;pp.BackBufferFormat=D3DFMT_A8R8G8B8;
 pp.BackBufferCount=1;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
 pp.Windowed=TRUE;pp.hDeviceWindow=hwnd;
 pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 Com<IDirect3DDevice9> device;
 hr(api->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,D3DCREATE_HARDWARE_VERTEXPROCESSING,
    &pp,device.put()),"dxvk device");
 Com<ID3D9VkInteropDevice> interop;
 hr(device->QueryInterface(__uuidof(ID3D9VkInteropDevice),
    reinterpret_cast<void**>(interop.put())),"dxvk interop");
 Session session(interop.get(),precopyWait,rolling);
 // Catch BEFORE unwinding Session and its source COM references. Otherwise
 // a failed GPU submission could outlive the RAII Slot::Com objects.
 try {
 const uint32_t total=rolling?RollingCount:Count;
 for(uint32_t frame=1;frame<=total;++frame) {
  MSG msg{};
  while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
   TranslateMessage(&msg);DispatchMessageW(&msg);
  }
  const uint8_t red=uint8_t((frame*13u)&255u);
  const D3DCOLOR color=D3DCOLOR_XRGB(red,0x33,0x44);
  hr(device->Clear(0,nullptr,D3DCLEAR_TARGET,color,1.0f,0),"clear source");
  // Keep the first three copies outstanding through frame 4 to force
  // at least one real-frame backpressure skip; retirement begins at frame 5.
  if(rolling&&frame>4)session.pollReady();
  session.capture(device.get(),frame);
  hr(device->Present(nullptr,nullptr,nullptr,nullptr),"async Present");
  // Synthetic llvmpipe can drain >24 CPU-side Presents before its worker
  // completes a copy. Pace the standalone fixture at ~120 Hz to test
  // frame-by-frame polling; this is NOT a GPU fence or production delay.
  if(rolling)std::this_thread::sleep_for(std::chrono::milliseconds(8));
  if(!rolling&&frame%slots==0u)session.retireBatch();
 }
 if(rolling)session.retireBatch(); // CI-only bounded shutdown drain
 const bool drained=session.ring.occupied()==0;
 const bool totalsOk=session.retired==session.captures&&
    session.captures+session.skipped==total;
 const bool rollingOk=!rolling||(session.skipped>0&&session.captures>=6);
 if(!drained||!totalsOk||!rollingOk){
  std::cerr<<"DXVK rolling diagnostic: captured="<<session.captures
           <<" retired="<<session.retired<<" skipped="<<session.skipped
           <<" frames="<<total<<" occupied="<<session.ring.occupied()
           <<" nonready="<<session.notReady<<'\n';
  throw std::runtime_error("DXVK async rolling admission/lifetime refused");
 }
 if(!session.ring.resetIfDrained())
  throw std::runtime_error("DXVK async source owner reset failed");
 std::cout<<"{\"event\":\"async_dxvk_completed\",\"copies\":"
          <<session.retired<<",\"not_ready_polls\":"
          <<session.notReady<<",\"private_images\":3,"
          <<"\"frames\":"<<total<<",\"skipped\":"<<session.skipped
          <<",\"rolling\":"<<(rolling?"true":"false")<<","
          <<"\"native_dxvk_source\":true,\"precopy_wait\":"
          <<(precopyWait?"true":"false")<<","
          <<"\"postcopy_fence_wait\":false,"
          <<"\"dxvk_restore_confirmed\":true,"
          <<"\"fsr3_dispatch\":false}\n";
 }catch(const std::exception& e){
  std::cerr<<"DXVK async GPU owner quarantine: "<<e.what()<<'\n';
  // Do not unwind Session: source COM refs and native Vulkan memory may
  // still be referenced by an in-flight queue submission.
  std::_Exit(4);
 }
}
} // namespace
int wmain(int argc,wchar_t** argv) {
 try {
  if(argc<3||argc>5||std::wstring(argv[1])!=L"--dxvk")
   throw std::runtime_error("usage: --dxvk <absolute x64 d3d9.dll> [--no-precopy-wait] [--rolling]");
  bool precopyWait=true,rolling=false;
  for(int i=3;i<argc;++i){
   const std::wstring arg=argv[i];
   if(arg==L"--no-precopy-wait"&&precopyWait)precopyWait=false;
   else if(arg==L"--rolling"&&!rolling)rolling=true;
   else throw std::runtime_error("invalid or duplicate experimental flag");
  }
  if(rolling&&precopyWait)
   throw std::runtime_error("rolling mode requires --no-precopy-wait");
  run(argv[2],precopyWait,rolling);return 0;
 }catch(const std::exception& e) {
  std::cerr<<"DXVK source async pilot refused: "<<e.what()<<'\n';
  // On a failure, do not destroy potentially live Vulkan resource owners.
  std::_Exit(3);
 }
}
