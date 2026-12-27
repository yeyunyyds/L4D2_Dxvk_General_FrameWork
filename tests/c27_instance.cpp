// SPDX-License-Identifier: MIT
// Explicit layer discovery and activation in an isolated Windows process.
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#include "../integration/host_extension/host_extension_api.h"
#include <vulkan/vulkan.h>
#include <cstdio>
#include <vector>
#include <string>
#include <AsteriaFrameInputApi.h>
#include "../tools/host_extension/fsr_c01_ticket_observer.h"
#include <cstring>
#include "c27_local_session.h"
#include "../integration/fg/c35_delayed_output.h"
#include "../tools/host_extension/c27_color_metadata.h"
int wmain(int argc,wchar_t** argv){
 if(argc!=3&&argc!=4)return 1;
 // Isolated CI only. Exercise the actual V1 entry point, not a game callback.
 if(argc==4){
  HMODULE host=LoadLibraryExW(argv[3],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(!host){std::printf("C27_HOST_LOAD_ERROR %lu\n",GetLastError());return 81;}
  auto apiFn=reinterpret_cast<ldb_host::Query>(GetProcAddress(host,"LDBHostExtensionGetApiV1"));
  ldb_host::Api api{};
  if(!apiFn||!GetProcAddress(host,"LDBHostExtensionOnMessageV1")||
     apiFn(ldb_host::Version+1,&api)||!apiFn(ldb_host::Version,&api)||!api.onEvent)return 82;
  std::printf("C27_HOST_API_PASS v1=1 message=1 device_events=0\n");
  // Keep module loaded through process exit, as the extension owns its log.
 }
 const bool afterDevice=argc==4&&wcscmp(argv[2],L"afterDevice")==0;
 const bool afterSwap=argc==4&&wcscmp(argv[2],L"afterSwap")==0;
 const bool late=afterDevice||afterSwap;
 const bool field=argc==4&&wcscmp(argv[2],L"field")==0;
 const bool automatic=field||late||(argc==4&&wcscmp(argv[2],L"auto")==0);
 const bool request=(!field&&automatic)||wcscmp(argv[2],L"request")==0;
 const bool delay=request&&argc==3;
 unsigned verifiedTargets=0;
 const bool on=field||request||wcscmp(argv[2],L"on")==0;
 auto loaded=[](){return GetModuleHandleW(L"AsteriaFrameGenerationLayer64.dll");};
 auto loader=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!loader||loaded())return 2;
 auto get=(PFN_vkGetInstanceProcAddr)GetProcAddress(loader,"vkGetInstanceProcAddr");
 if(!get)return 3;
 auto create=(PFN_vkCreateInstance)get(nullptr,"vkCreateInstance");
 if(!create)return 4;
 const char* name="VK_LAYER_Asteria_FrameGeneration";
 VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
 app.pApplicationName="C27 offline";app.apiVersion=VK_API_VERSION_1_1;
 VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
 const char* extensions[]={"VK_KHR_surface","VK_KHR_win32_surface"};
 ci.enabledExtensionCount=2;ci.ppEnabledExtensionNames=extensions;
 ci.pApplicationInfo=&app;
 if(on&&!automatic){ci.enabledLayerCount=1;ci.ppEnabledLayerNames=&name;}
 VkInstance instance{};
 auto result=create(&ci,nullptr,&instance);
 if(result!=VK_SUCCESS||!instance){std::printf("create failed %d\n",int(result));return 5;}
 auto destroy=(PFN_vkDestroyInstance)get(instance,"vkDestroyInstance");
 auto enumerate=(PFN_vkEnumeratePhysicalDevices)get(instance,"vkEnumeratePhysicalDevices");
 auto layer=loaded();
 if(!destroy||!enumerate||bool(layer)!=on)return 6;
 if(automatic){
  wchar_t path[32768]{};
  const auto len=GetModuleFileNameW(layer,path,32768);
  std::wstring expected(argv[3]);
  expected.resize(expected.find_last_of(L"\\/")+1);
  expected+=L"C27Layer\\AsteriaFrameGenerationLayer64.dll";
  // PowerShell paths can contain mixed separators. Compare canonical
  // absolute names and the actual file identities, never just basenames.
  wchar_t full[32768]{};
  const auto count=GetFullPathNameW(expected.c_str(),32768,full,nullptr);
  if(!len||len>=32768||!count||count>=32768)return 83;
  for(auto& c:full)if(c==L'/')c=L'\\';
  for(auto& c:path)if(c==L'/')c=L'\\';
  // Resolve loader-provided relative segments and extended path prefixes by handle.
  auto identify=[](const wchar_t* name,BY_HANDLE_FILE_INFORMATION& info,std::wstring& canonical){
   HANDLE file=CreateFileW(name,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|
       FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(file==INVALID_HANDLE_VALUE)return false;
   const bool ok=GetFileInformationByHandle(file,&info)!=FALSE;
   std::vector<wchar_t> resolved(32768);
   const DWORD size=GetFinalPathNameByHandleW(file,resolved.data(),DWORD(resolved.size()),FILE_NAME_NORMALIZED);
   CloseHandle(file);
   if(!ok||!size||size>=resolved.size())return false;
   canonical.assign(resolved.data(),size);
   return true;
  };
  BY_HANDLE_FILE_INFORMATION actual{},wanted{};
  std::wstring loadedName,wantedName;
  if(!identify(path,actual,loadedName)||!identify(full,wanted,wantedName))return 84;
  if(_wcsicmp(loadedName.c_str(),wantedName.c_str())||

     actual.dwVolumeSerialNumber!=wanted.dwVolumeSerialNumber||
     actual.nFileIndexHigh!=wanted.nFileIndexHigh||
     actual.nFileIndexLow!=wanted.nFileIndexLow)return 85;
  std::printf("C27_BOOT_AUTO_PASS explicit_layer_count=0 exact_module=1\n");
 }
 if(on&&!GetProcAddress(layer,"AsteriaArmFrameInputReadyV1"))return 7;
 ldgf_c01::TicketObserver observer{};
 if(!on&&observer.connect())return 40;
 uint64_t registration=0;
 ldgf_asteria_v2::QueryFn query=nullptr;
 auto registerOnce=[&](){
  if(registration||!observer.connect()||!observer.nativeFunctions().complete()||
     !observer.queryConsumerExactFn)return false;
  registration=observer.registration;
  query=observer.queryTicket;
  ldgf_c01::TicketObserver rival{};
  if(rival.connect()||rival.registration||std::strcmp(rival.reason,"registration_refused"))return false;
  return observer.connect()&&observer.registration==registration;
 };
 if(request&&!late&&!registerOnce())return 15;
 uint32_t n=0;
 if(enumerate(instance,&n,nullptr)!=VK_SUCCESS||!n)return 8;
 std::vector<VkPhysicalDevice> gpu(n);
 if(enumerate(instance,&n,gpu.data())!=VK_SUCCESS)return 9;
 auto props=(PFN_vkGetPhysicalDeviceQueueFamilyProperties)get(instance,"vkGetPhysicalDeviceQueueFamilyProperties");
 auto make=(PFN_vkCreateDevice)get(instance,"vkCreateDevice");
 auto gdpa=(PFN_vkGetDeviceProcAddr)get(instance,"vkGetDeviceProcAddr");
 if(!props||!make||!gdpa)return 10;
 uint32_t families=0;
 props(gpu[0],&families,nullptr);
 std::vector<VkQueueFamilyProperties> q(families);
 props(gpu[0],&families,q.data());
 uint32_t f=0;
 while(f<families&&!(q[f].queueFlags&VK_QUEUE_GRAPHICS_BIT))++f;
 if(f==families)return 11;
 unsigned queues=0;
 for(auto& e:q)if(e.queueFlags&(VK_QUEUE_GRAPHICS_BIT|VK_QUEUE_COMPUTE_BIT))queues+=e.queueCount;
 std::printf("C27_CAPS requested=%u registered=%u graphics_compute_queues=%u\n",unsigned(request),unsigned(registration!=0),queues);
 unsigned immediate=0,pending=0;
 unsigned tickets=0,unavailable=0;
 float priority=1;
 VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
 qc.queueFamilyIndex=f;qc.queueCount=1;qc.pQueuePriorities=&priority;
 VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
 const char* swapExt="VK_KHR_swapchain";
 dc.enabledExtensionCount=1;dc.ppEnabledExtensionNames=&swapExt;
 dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;
 VkDevice dev{};
 VkResult made=make(gpu[0],&dc,nullptr,&dev);
 if(made!=VK_SUCCESS||!dev){std::printf("C27_DEVICE_FAILED result=%d\n",int(made));return 12;}
 auto getQueue=(PFN_vkGetDeviceQueue)gdpa(dev,"vkGetDeviceQueue");
 auto drop=(PFN_vkDestroyDevice)gdpa(dev,"vkDestroyDevice");
 if(!getQueue||!drop)return 13;
 VkQueue queue{};
 getQueue(dev,f,0,&queue);
 if(!queue)return 14;
 if(afterDevice&&!registerOnce())return 86;
#define I(fn) auto fn=(PFN_##fn)get(instance,#fn); if(!fn)return 20
#define D(fn) auto fn=(PFN_##fn)gdpa(dev,#fn); if(!fn)return 21
#define OK(expr) do { VkResult r_=(expr); if(r_!=VK_SUCCESS){std::fprintf(stderr,"C27 failed %s result=%d line=%d\n",#expr,int(r_),__LINE__);return 22;} }while(0)
 I(vkCreateWin32SurfaceKHR);I(vkDestroySurfaceKHR);
 I(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);I(vkGetPhysicalDeviceSurfaceFormatsKHR);
 I(vkGetPhysicalDeviceSurfaceSupportKHR);
 D(vkCreateSwapchainKHR);D(vkDestroySwapchainKHR);D(vkGetSwapchainImagesKHR);
 D(vkAcquireNextImageKHR);D(vkQueuePresentKHR);D(vkQueueSubmit);D(vkQueueWaitIdle);
 D(vkCreateCommandPool);D(vkDestroyCommandPool);D(vkAllocateCommandBuffers);
 D(vkBeginCommandBuffer);D(vkEndCommandBuffer);D(vkCmdPipelineBarrier);D(vkCmdClearColorImage);
 D(vkCreateFence);D(vkDestroyFence);D(vkWaitForFences);D(vkGetFenceStatus);D(vkCmdCopyImage);
 I(vkGetPhysicalDeviceMemoryProperties);
 D(vkCreateImage);D(vkDestroyImage);D(vkGetImageMemoryRequirements);
 D(vkCreateBuffer);D(vkDestroyBuffer);D(vkGetBufferMemoryRequirements);
 D(vkAllocateMemory);D(vkFreeMemory);D(vkBindImageMemory);D(vkBindBufferMemory);
 D(vkMapMemory);D(vkUnmapMemory);D(vkCmdCopyImageToBuffer);
 VkPhysicalDeviceMemoryProperties propsMem{};
 vkGetPhysicalDeviceMemoryProperties(gpu[0],&propsMem);
 auto allocate=[&](VkMemoryRequirements req,VkMemoryPropertyFlags flags,VkDeviceMemory* mem){
  VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;
  for(unsigned i=0;i<propsMem.memoryTypeCount;++i)
   if((req.memoryTypeBits&(1u<<i))&&(propsMem.memoryTypes[i].propertyFlags&flags)==flags){
    a.memoryTypeIndex=i;return vkAllocateMemory(dev,&a,nullptr,mem);
   }
  return VK_ERROR_FEATURE_NOT_PRESENT;
 };
 D(vkCreateSemaphore);D(vkDestroySemaphore);
 HINSTANCE module=GetModuleHandleW(nullptr);
 HWND window=CreateWindowExW(0,L"STATIC",L"C27",WS_POPUP,0,0,192,128,nullptr,nullptr,module,nullptr);
 if(!window)return 23;
 VkWin32SurfaceCreateInfoKHR win{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
 win.hinstance=module;win.hwnd=window;
 VkSurfaceKHR surface{};
 OK(vkCreateWin32SurfaceKHR(instance,&win,nullptr,&surface));
 VkBool32 supports=VK_FALSE;
 OK(vkGetPhysicalDeviceSurfaceSupportKHR(gpu[0],f,surface,&supports));
 if(!supports)return 24;
 c27_local::Check local;
 if(!c27_local::refusedClose())return 50;
 for(unsigned cycle=0;cycle<2;++cycle){
  if(cycle&&!SetWindowPos(window,nullptr,0,0,256,160,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE))return 25;
  VkSurfaceCapabilitiesKHR caps{};
  OK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu[0],surface,&caps));
  uint32_t count=0;
  OK(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu[0],surface,&count,nullptr));
  if(!count||!(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_DST_BIT))return 26;
  std::vector<VkSurfaceFormatKHR> formats(count);
  OK(vkGetPhysicalDeviceSurfaceFormatsKHR(gpu[0],surface,&count,formats.data()));
  VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  sc.surface=surface;sc.minImageCount=caps.minImageCount;
  sc.imageFormat=formats[0].format==VK_FORMAT_UNDEFINED?VK_FORMAT_B8G8R8A8_UNORM:formats[0].format;
  sc.imageColorSpace=formats[0].colorSpace;
  sc.imageExtent=caps.currentExtent;
  if(sc.imageExtent.width==UINT32_MAX)sc.imageExtent=cycle?VkExtent2D{256,160}:VkExtent2D{192,128};
  sc.imageArrayLayers=1;sc.imageUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if(delay){
   if(!(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return 101;
   if(sc.imageFormat!=VK_FORMAT_B8G8R8A8_UNORM&&sc.imageFormat!=VK_FORMAT_R8G8B8A8_UNORM&&
      sc.imageFormat!=VK_FORMAT_B8G8R8A8_SRGB&&sc.imageFormat!=VK_FORMAT_R8G8B8A8_SRGB)return 102;
   sc.imageUsage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  }
  sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;sc.preTransform=caps.currentTransform;
  sc.compositeAlpha=VkCompositeAlphaFlagBitsKHR(caps.supportedCompositeAlpha&-caps.supportedCompositeAlpha);
  sc.presentMode=VK_PRESENT_MODE_FIFO_KHR;sc.clipped=VK_TRUE;
  VkSwapchainKHR swap{};
  OK(vkCreateSwapchainKHR(dev,&sc,nullptr,&swap));
  if(afterSwap&&!cycle&&!registerOnce())return 87;
  if(late&&(!registration||!query||!observer.connect()||observer.registration!=registration))return 88;
  OK(vkGetSwapchainImagesKHR(dev,swap,&count,nullptr));
  if(!count)return 27;
  std::vector<VkImage> images(count);
  OK(vkGetSwapchainImagesKHR(dev,swap,&count,images.data()));
  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.queueFamilyIndex=f;
  VkCommandPool pool{};
  OK(vkCreateCommandPool(dev,&poolInfo,nullptr,&pool));
  if(request&&!local.open(dev,swap,sc.imageExtent))return 51;
  constexpr uint32_t frames=3;
  VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  alloc.commandPool=pool;alloc.commandBufferCount=frames;alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  VkCommandBuffer cmd[frames]{};
  OK(vkAllocateCommandBuffers(dev,&alloc,cmd));
  VkSemaphore ready[frames]{},done[frames]{};
  c27_local::Check::Payload payload[frames]{};
  VkCommandBuffer reads[frames]{},colors[frames]{};
  VkSemaphore upstream[frames][2]{};
  c35::Output history[frames]{};
  c35::Route routes[frames]{};
  if(request)OK(vkAllocateCommandBuffers(dev,&alloc,colors));
  if(request)OK(vkAllocateCommandBuffers(dev,&alloc,reads));
  VkFence fence[frames]{},produced[frames]{};
  VkImage source[frames][2]{};
  VkDeviceMemory backing[frames][2]{};
  for(unsigned k=0;k<frames;++k){
   VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
   VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
   OK(vkCreateSemaphore(dev,&sem,nullptr,&ready[k]));
   OK(vkCreateSemaphore(dev,&sem,nullptr,&done[k]));
   OK(vkCreateFence(dev,&fc,nullptr,&fence[k]));
   uint32_t index=UINT32_MAX;
   OK(vkAcquireNextImageKHR(dev,swap,5000000000ULL,ready[k],VK_NULL_HANDLE,&index));
   if(index>=count)return 28;
   if(request&&!local.acquired(index,k+1))return 52;
   if(delay&&k){
    // Private images stay on this one queue. Never submit an old ticket.
    c35::Ticket live{};
    if(!local.reader.queryExact(local.device,live))return 103;
    const auto& old=history[k-1];
    const auto dst=asteria_vk::Bits(images[index]),q=asteria_vk::Bits(queue);
    auto reject=[&](c35::Output source,c35::Ticket target,uint64_t consumer,uint64_t image){
     c35::Route check;
     return !check.reserve(source,target,local.last,consumer,image);
    };
    auto expired=old;expired.source.generation++;
    auto stale=live;stale.acquireId++;
    auto used=old;used.privateOnly=false;
    if(!reject(expired,live,q,dst)||!reject(old,stale,q,dst)||!reject(used,live,q,dst)||
       !reject(old,live,q,old.image)||!reject(old,live,q^1ull,dst))return 104;
    auto& r=routes[k];
    if(!r.reserve(old,local.last,live,q,dst)||r.reserve(old,local.last,live,q,dst))return 105;
   }
   auto ticket=[&](ldgf_asteria_v2::Ticket& value){
    value=ldgf_asteria_v2::Ticket{};
    return query(registration,reinterpret_cast<uint64_t>(dev),reinterpret_cast<uint64_t>(swap),&value);
   };
   if(request){
    ldgf_asteria_v2::Ticket v{};
    int rc=ticket(v);
    ldgf_asteria_v2::Ticket exact{};
    const bool observed=observer.queryExact(reinterpret_cast<uint64_t>(dev),exact);
    if(rc==ASTERIA_FG_INPUT_UNAVAILABLE&&!observed)++unavailable;
    else if(rc==0&&observed&&ldgf_c03_exact_ticket::equalIdentity(v,exact)&&v.registration==registration&&v.device==reinterpret_cast<uint64_t>(dev)&&
       v.swapchain==reinterpret_cast<uint64_t>(swap)&&v.imageIndex==index&&v.acquireId&&
       v.generation&&v.width==sc.imageExtent.width&&v.height==sc.imageExtent.height)++tickets;
    else return 29;
   }
   VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   OK(vkBeginCommandBuffer(cmd[k],&begin));
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.image=images[index];b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   vkCmdPipelineBarrier(cmd[k],VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   VkClearColorValue color{};color.float32[k]=1; color.float32[3]=1;
   vkCmdClearColorImage(cmd[k],b.image,b.newLayout,&color,1,&b.subresourceRange);
   if(!delay||!k){
   b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
   b.srcAccessMask=b.dstAccessMask;b.dstAccessMask=0;
   vkCmdPipelineBarrier(cmd[k],VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,nullptr,0,nullptr,1,&b);
   }
   auto& packet=payload[k];
   if(request){
    for(auto& signal:packet.signals)OK(vkCreateSemaphore(dev,&sem,nullptr,&signal));
    c27_metadata::Image meta[4]{};
    VkFormat formats4[]={VK_FORMAT_R32_SFLOAT,VK_FORMAT_R32G32_SFLOAT,VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_UNORM};
    VkMemoryRequirements req{};
    for(auto& signal:upstream[k])OK(vkCreateSemaphore(dev,&sem,nullptr,&signal));
    OK(vkBeginCommandBuffer(colors[k],&begin));
    for(unsigned j=0;j<4;++j){
     const VkCommandBuffer record=j<2?cmd[k]:colors[k];
     VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
     ic.imageType=VK_IMAGE_TYPE_2D;ic.format=formats4[j];
     ic.extent={sc.imageExtent.width,sc.imageExtent.height,1};
     ic.mipLevels=ic.arrayLayers=1;ic.samples=VK_SAMPLE_COUNT_1_BIT;
     ic.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
     OK(vkCreateImage(dev,&ic,nullptr,&packet.image[j]));
     vkGetImageMemoryRequirements(dev,packet.image[j],&req);
     OK(allocate(req,0,&packet.memory[j]));
     OK(vkBindImageMemory(dev,packet.image[j],packet.memory[j],0));
     b.image=packet.image[j];b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
     b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
     b.srcAccessMask=0;b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
     vkCmdPipelineBarrier(record,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
     VkClearColorValue fill{};
     fill.float32[0]=j==0?.5f:j==1?2.f:j==2?1.f:0.f;
     fill.float32[1]=j==1?-1.f:j==3?1.f:0.f;
     // Synthetic red scene and premultiplied green overlay at 0/50/100%.
     if(j==2)fill.float32[3]=1.f;
     // Symmetric R/B lets RGBA and BGRA carry the same marker without a swizzle.
     if(delay&&j==2){fill.float32[1]=float(k+1)*.25f;fill.float32[2]=1.f;}
     if(j==3)fill.float32[1]=fill.float32[3]=float(k)*.5f;
     if(j<2){
      vkCmdClearColorImage(record,b.image,b.newLayout,&fill,1,&b.subresourceRange);
     }else{
      // Independent synthetic producer. Overwrite it before signaling availability.
      auto& src=source[k][j-2];
      auto& mem=backing[k][j-2];
      OK(vkCreateImage(dev,&ic,nullptr,&src));
      meta[j-2]={src,ic};meta[j]={packet.image[j],ic};
      vkGetImageMemoryRequirements(dev,src,&req);
      OK(allocate(req,0,&mem));
      OK(vkBindImageMemory(dev,src,mem,0));
      auto sb=b;sb.image=src;
      auto barrier=[&](){
       vkCmdPipelineBarrier(record,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&sb);
      };
      barrier();
      vkCmdClearColorImage(record,src,sb.newLayout,&fill,1,&sb.subresourceRange);
      sb.oldLayout=sb.newLayout;sb.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      sb.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;sb.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
      barrier();
      VkImageCopy region{};
      region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
      region.extent=ic.extent;
      vkCmdCopyImage(record,src,sb.newLayout,b.image,b.newLayout,1,&region);
      sb.oldLayout=sb.newLayout;sb.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      sb.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;sb.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
      barrier();
      VkClearColorValue poison{};poison.float32[2]=1.f;
      vkCmdClearColorImage(record,src,sb.newLayout,&poison,1,&sb.subresourceRange);
     }
     b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
     b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
     vkCmdPipelineBarrier(record,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&b);
    }
    using Meta=c27_metadata::Result;
    auto classify=[&](unsigned n){return c27_metadata::inspect(meta,n,sc.imageExtent.width,sc.imageExtent.height);};
    if(classify(2)!=Meta::Pair||classify(4)!=Meta::Quartet)return 76;
    const auto saved=meta[3];
    meta[3]=meta[0];if(classify(4)!=Meta::Duplicate)return 77;
    meta[3]={};if(classify(4)!=Meta::Missing)return 78;
    meta[3]=saved;meta[3].info.usage&=~VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if(classify(4)!=Meta::Unsupported)return 79;
    meta[3]=saved;++meta[3].info.extent.width;
    if(classify(4)!=Meta::Unsupported)return 80;
    OK(vkEndCommandBuffer(colors[k]));
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bi.size=144;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    OK(vkCreateBuffer(dev,&bi,nullptr,&packet.buffer));
    vkGetBufferMemoryRequirements(dev,packet.buffer,&req);
    OK(allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,&packet.readback));
    OK(vkBindBufferMemory(dev,packet.buffer,packet.readback,0));
   }
   OK(vkEndCommandBuffer(cmd[k]));
   VkPipelineStageFlags stage=VK_PIPELINE_STAGE_TRANSFER_BIT;
   VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   sub.waitSemaphoreCount=1;sub.pWaitSemaphores=&ready[k];sub.pWaitDstStageMask=&stage;
   sub.commandBufferCount=1;sub.pCommandBuffers=&cmd[k];
   sub.signalSemaphoreCount=1;sub.pSignalSemaphores=&done[k];
   if(!request){
    OK(vkQueueSubmit(queue,1,&sub,fence[k]));
   }else{
    // Same queue only. The depth/motion signals are private to the join.
    // Each binary semaphore has exactly one waiter. Only the second pair
    // may be passed to the local consumer. Never forward upstream twice.
    auto* u=upstream[k];auto* v=packet.signals;
    using asteria_vk::Bits;
    const c27_join::Signals waitsIn{Bits(u[0]),Bits(u[1])},outputs{Bits(v[0]),Bits(v[1])};
    const c27_join::Producer src{local.last,Bits(queue),Bits(packet.image[0]),Bits(packet.image[1]),waitsIn};
    const auto world=Bits(packet.image[2]),overlay=Bits(packet.image[3]);
    ldgf_asteria_v2::Ticket live{};
    if(!local.reader.queryExact(local.device,live))return 73;
    auto stale=live;++stale.acquireId;
    auto reserve=[&](c27_join::SignalChain& chain,const auto& t,c27_join::Signals pair){
     return chain.reserve(src,t,Bits(queue),waitsIn,pair,world,overlay);
    };
    c27_join::SignalChain failed,expired;
    ldgf_asteria_v2::Submission check{};
    check.ticket=live;check.producerQueue=src.queue;check.depthImage=src.depth;
    check.motionImage=src.motion;check.hudlessImage=world;check.uiImage=overlay;
    ldgf_asteria_v2::ReadyWaits unused{};
    if(!reserve(failed,live,outputs)||failed.submitted(false)||failed.submitted(true)||
       failed.take(live,check,outputs,unused)||!reserve(expired,live,outputs)||
       !expired.submitted(true)||expired.take(stale,check,outputs,unused)||
       expired.take(live,check,outputs,unused)||reserve(packet.chain,stale,outputs)||
       reserve(packet.chain,live,{Bits(u[0]),Bits(v[1])})||
       reserve(packet.chain,live,{Bits(v[0]),Bits(v[0])})||
       reserve(packet.chain,live,{Bits(v[0]),0})||
       !reserve(packet.chain,live,outputs)||reserve(packet.chain,live,outputs))return 74;
    sub.signalSemaphoreCount=2;sub.pSignalSemaphores=u;
    VkPipelineStageFlags stages[]={VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
    VkSubmitInfo batches[]={sub,sub};
    batches[1].pCommandBuffers=&colors[k];
    batches[1].waitSemaphoreCount=2;batches[1].pWaitSemaphores=u;
    batches[1].pWaitDstStageMask=stages;batches[1].pSignalSemaphores=v;
    OK(vkCreateFence(dev,&fc,nullptr,&produced[k]));
    const auto submitted=vkQueueSubmit(queue,2,batches,produced[k]);
    if(!packet.chain.submitted(submitted==VK_SUCCESS))return 75;
   }
   if(request){
    // One observation only. Consumer always waits on both GPU signals.
    const auto status=vkGetFenceStatus(dev,produced[k]);
    if(status==VK_SUCCESS)++immediate;
    else if(status==VK_NOT_READY)++pending;
    else return 71;
   }
   VkResult perSwap=VK_NOT_READY;
   VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
   present.waitSemaphoreCount=1;present.pWaitSemaphores=&done[k];
   present.swapchainCount=1;present.pSwapchains=&swap;present.pImageIndices=&index;present.pResults=&perSwap;
   if(request){
    if(!local.begin(index,queue,packet))return 53;
    const auto& frame=*packet.consumed;
    void* boxes[]={frame.depth.resource,frame.motion.resource,frame.hudless.resource,frame.ui.resource};
    OK(vkBeginCommandBuffer(reads[k],&begin));
    for(unsigned j=0;j<4;++j){
     b.image=asteria_vk::Decode<VkImage>(boxes[j],dev,asteria_vk::HandleKind::Image);
     if(!b.image||b.image!=packet.image[j])return 56;
     b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
     b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
     vkCmdPipelineBarrier(reads[k],VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
     VkBufferImageCopy copy{};copy.bufferOffset=j*16;
     copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={1,1,1};
     vkCmdCopyImageToBuffer(reads[k],b.image,b.newLayout,packet.buffer,1,&copy);
    }
    if(delay){
     using asteria_vk::Bits;
     history[k]={local.last,Bits(queue),Bits(packet.image[2]),true};
     if(k){
      const auto& prior=payload[k-1];
      const auto& route=routes[k];
      if(prior.released||!prior.consumed||prior.retained!=1||
         route.held.image!=Bits(prior.image[2])||route.destination!=Bits(images[index]))return 106;
      // Previous reads on this queue already transitioned the four owned
      // images to TRANSFER_SRC. No binary semaphore is waited on twice.
      for(unsigned j=0;j<4;++j){
       VkBufferImageCopy old{};old.bufferOffset=64+16*j;
       old.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};old.imageExtent={1,1,1};
       vkCmdCopyImageToBuffer(reads[k],prior.image[j],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,packet.buffer,1,&old);
      }
      b.image=images[index];b.oldLayout=b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
      b.srcAccessMask=b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
      auto barrier=[&](VkPipelineStageFlags dst){
       vkCmdPipelineBarrier(reads[k],VK_PIPELINE_STAGE_TRANSFER_BIT,dst,0,0,nullptr,0,nullptr,1,&b);
      };
      barrier(VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkImageCopy region{};region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
      region.extent={sc.imageExtent.width,sc.imageExtent.height,1};
      vkCmdCopyImage(reads[k],prior.image[2],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     images[index],VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
      b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
      barrier(VK_PIPELINE_STAGE_TRANSFER_BIT);
      VkBufferImageCopy sample{};sample.bufferOffset=128;
      sample.imageSubresource=region.dstSubresource;sample.imageExtent={1,1,1};
      sample.imageOffset={int(sc.imageExtent.width-1),int(sc.imageExtent.height-1),0};
      vkCmdCopyImageToBuffer(reads[k],images[index],b.newLayout,packet.buffer,1,&sample);
      b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
      b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;b.dstAccessMask=0;
      barrier(VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
     }
    }
    OK(vkEndCommandBuffer(reads[k]));
    VkPipelineStageFlags waits[]={VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
    sub.waitSemaphoreCount=2;sub.pWaitSemaphores=packet.signals;sub.pWaitDstStageMask=waits;
    sub.pCommandBuffers=&reads[k];sub.signalSemaphoreCount=1;sub.pSignalSemaphores=&done[k];
    const auto readResult=vkQueueSubmit(queue,1,&sub,fence[k]);
    if(delay&&k&&!routes[k].submitted(readResult==VK_SUCCESS,asteria_vk::Bits(fence[k])))return 107;
    OK(readResult);
   }
   OK(vkQueuePresentKHR(queue,&present));OK(perSwap);
   if(request){
    ldgf_asteria_v2::Ticket stale{};
    if(ticket(stale)!=ASTERIA_FG_INPUT_UNAVAILABLE)return 30;
   }
  }
  // Offline fixture teardown only. Never called from the game.
  OK(vkWaitForFences(dev,frames,fence,VK_TRUE,5000000000ULL));
  if(delay)for(unsigned k=1;k<frames;++k){
   auto& r=routes[k];const auto handle=asteria_vk::Bits(fence[k]);
   if(r.complete(handle,false)||r.complete(asteria_vk::Bits(fence[k-1]),true)||
      !r.complete(handle,vkGetFenceStatus(dev,fence[k])==VK_SUCCESS)||r.complete(handle,true))return 108;
  }
  OK(vkQueueWaitIdle(queue));
  for(unsigned k=0;k<frames;++k){
   if(request){
    auto& packet=payload[k];void* data=nullptr;
    OK(vkMapMemory(dev,packet.readback,0,144,0,&data));
    auto values=static_cast<const float*>(data);
    auto bytes=static_cast<const unsigned char*>(data);
    if(values[0]!=.5f||values[4]!=2.f||values[5]!=-1.f||bytes[32]!=255||bytes[35]!=255||
       bytes[48]!=0||bytes[49]!=bytes[51]||bytes[50]!=0||
       std::abs(int(bytes[51])*2-int(k)*255)>1)return 57;
    if(delay&&k){
     if(values[16]!=.5f||values[20]!=2.f||values[21]!=-1.f||
        bytes[96]!=255||bytes[98]!=255||bytes[99]!=255||
        std::abs(int(bytes[97])*4-int(k)*255)>2||
        std::abs(int(bytes[113])*2-int(k-1)*255)>1||bytes[113]!=bytes[115]||
        std::memcmp(bytes+96,bytes+128,4)||bytes[129]==bytes[33])return 109;
     ++verifiedTargets;
    }
    vkUnmapMemory(dev,packet.readback);
    if(packet.released)return 58;
    packet.consumed.reset();
    if(packet.retained!=1||packet.released!=1)return 59;
    for(auto signal:upstream[k])vkDestroySemaphore(dev,signal,nullptr);
    for(auto signal:packet.signals)vkDestroySemaphore(dev,signal,nullptr);
    for(unsigned j=0;j<4;++j){
     vkDestroyImage(dev,packet.image[j],nullptr);vkFreeMemory(dev,packet.memory[j],nullptr);
    }
    vkDestroyBuffer(dev,packet.buffer,nullptr);vkFreeMemory(dev,packet.readback,nullptr);
   }
   if(request){
    OK(vkGetFenceStatus(dev,produced[k]));
    vkDestroyFence(dev,produced[k],nullptr);
    for(unsigned j=0;j<2;++j){
     vkDestroyImage(dev,source[k][j],nullptr);
     vkFreeMemory(dev,backing[k][j],nullptr);
    }
   }
   vkDestroyFence(dev,fence[k],nullptr);
   vkDestroySemaphore(dev,ready[k],nullptr);
   vkDestroySemaphore(dev,done[k],nullptr);
  }
  if(request&&!local.close())return 54;
  vkDestroyCommandPool(dev,pool,nullptr);
  vkDestroySwapchainKHR(dev,swap,nullptr);
  if(afterDevice&&cycle==0){
   const auto pin=observer.module;
   if(!observer.keepForIdleReset(true,true)||observer.keepForIdleReset(false,true)||
      observer.keepForIdleReset(true,false))return 111;
   auto flags=observer;
   flags.quarantined=true;
   if(flags.keepForIdleReset(true,true))return 112;
   flags.quarantined=false;flags.nativeProviderOwnsRegistration=true;
   if(flags.keepForIdleReset(true,true))return 113;
   ldgf_c01::TicketObserver rival{};
   if(!observer.connect()||observer.registration!=registration||observer.module!=pin||
      rival.connect()||rival.registration)return 114;
   std::printf("C37_IDLE_PASS pin=1 same_registration=1 competing_registration=0 busy_denied=1 quarantine_denied=1 adopted_denied=1\n");
  }
  if(request&&!late&&cycle==0){
   observer.close();
   if(observer.registration||observer.module||observer.queryTicket||observer.attempted||
      !observer.connect()||!observer.registration||registration==observer.registration)return 43;
   registration=observer.registration;
   query=observer.queryTicket;
  }
  std::printf("C27_WSI layer=%u cycle=%u extent=%ux%u acquire=3 submit=3 present=3 fence=3\n",unsigned(on),cycle,sc.imageExtent.width,sc.imageExtent.height);
 }
 vkDestroySurfaceKHR(instance,surface,nullptr);
 DestroyWindow(window);
 if(request){
  if(delay){
   if(verifiedTargets!=4)return 110;
   std::printf("C35_WSI_PASS bootstraps=2 delayed_targets=4 private_quartet_reads=4 tail_drops=2 target_pixels=4 same_queue=1 local_session=1 native_tickets=0 sdk_dispatch=0 generated_present=0\n");
  }
  if(local.checked!=6)return 55;
  if(immediate+pending!=6)return 72;
  std::printf("C27_PRIVATE_COPY_PASS local_only=1 image_metadata_controls=6 one_shot=6 failed_and_expired_controls=6 split_batches=12 upstream_waits=12 downstream_waits=12 copies=12 producer_overwrite=12 immediate=%u pending=%u host_wait_before_present=0\n",immediate,pending);
  std::printf("C27_SESSION_V2_PASS synthetic_event_controls=24 frame_join_controls=6 color_bound=6 camera_derived=6 local_only=1 submit=6 arm=6 consumed=6 four_image_reads=6 released=6 sdk_dispatch=0 generated_present=0\n");
  std::printf("C27_LOCAL_SESSION_PASS isolated=1 manually_driven=1 native_layer_tickets=0 checked=6 wrong_chain_rejected=6 expired=6 refused_close_guard=1\n");
  observer.close();
  if(observer.registration||observer.module||tickets+unavailable!=6)return 31;
  std::printf("C27_OBSERVER_PASS singleton=1 fresh_registration=%u exact_queries=6\n",unsigned(!late));
  if(late)std::printf("C27_TIMING phase=%s same_registration=1 cycles=2 matched=%u unavailable=%u\n",
      afterDevice?"afterDevice":"afterSwap",tickets,unavailable);
  std::printf("C27_TICKETS matched=%u unavailable=%u after_present_unavailable=6 unregistered=1\n",tickets,unavailable);
 }
 drop(dev,nullptr);
 destroy(instance,nullptr);
 std::printf("C27_INSTANCE_PASS layer=%u devices=%u graphics_queue=1 destroyed=1 swapchains=2 sdk_dispatch=0 generated_present=0\n",unsigned(on),n);
 return 0;
}
