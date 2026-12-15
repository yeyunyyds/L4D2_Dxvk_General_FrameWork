"""Run the real Snapshot copy and ROI barriers on Vulkan with synthetic textures.

Requires Vulkan headers, loader, a validation layer and an ICD. Does not exercise DXVK borrowing,
the game, or original Present attribution.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'tools/host_extension/fsr_gpu_snapshot.h').read_text()
body = source[source.index(' void barrier('):source.index(' void restore(Source')]
harness = r"""
#include <vulkan/vulkan.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
void ok(VkResult r){ if(r!=VK_SUCCESS) throw std::runtime_error("VkResult="+std::to_string(r)); }
namespace ldgf_depth { void require(bool p,const char* s){if(!p)throw std::runtime_error(s);} }
namespace ldgf_f7_pixels {
constexpr unsigned Grid=5,Tile=8,PixelsPerTile=Tile*Tile,Tiles=Grid*Grid,Bytes=Tiles*PixelsPerTile*4;
unsigned offset(unsigned extent,unsigned i){ return (extent-Tile)*i/(Grid-1); }
}
struct Source { VkImage image; struct { VkExtent3D extent; } info; };
struct Private { VkImage image; VkImageAspectFlags aspects; VkFormat format; };
struct Copier {
 VkCommandBuffer cmd;
 VkBuffer tinyDepthBuffer;
 bool tinyDepthQueued=false;
"""
tests = r"""
};
struct Buffer { VkBuffer handle; VkDeviceMemory mem; };
struct Image { VkImage handle; VkDeviceMemory mem; };
struct Fixture {
 VkInstance instance{};
 VkPhysicalDevice gpu{};
 VkDevice dev{};
 VkQueue queue{};
 VkCommandPool pool{};
 VkPhysicalDeviceMemoryProperties props{};
 Fixture(){
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion=VK_API_VERSION_1_1;
  VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ic.pApplicationInfo=&app;
  const char* layer="VK_LAYER_KHRONOS_validation";
  const char* extension=VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME;
  const VkValidationFeatureEnableEXT check=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
  VkValidationFeaturesEXT validation{VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
  validation.enabledValidationFeatureCount=1;
  validation.pEnabledValidationFeatures=&check;
  ic.pNext=&validation;
  ic.enabledLayerCount=ic.enabledExtensionCount=1;
  ic.ppEnabledLayerNames=&layer;ic.ppEnabledExtensionNames=&extension;
  ok(vkCreateInstance(&ic,nullptr,&instance));
  uint32_t count=0;
  ok(vkEnumeratePhysicalDevices(instance,&count,nullptr));
  if(!count)throw std::runtime_error("No Vulkan device");
  std::vector<VkPhysicalDevice> devices(count);
  ok(vkEnumeratePhysicalDevices(instance,&count,devices.data()));
  gpu=devices[0];
  VkPhysicalDeviceProperties p{};
  vkGetPhysicalDeviceProperties(gpu,&p);
  std::cout<<"Vulkan device: "<<p.deviceName<<std::endl;
  vkGetPhysicalDeviceMemoryProperties(gpu,&props);
  vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,nullptr);
  std::vector<VkQueueFamilyProperties> families(count);
  vkGetPhysicalDeviceQueueFamilyProperties(gpu,&count,families.data());
  uint32_t family=0;
  for(;family<count;++family)
   if(families[family].queueCount && (families[family].queueFlags&VK_QUEUE_COMPUTE_BIT))break;
  if(family==count)throw std::runtime_error("No compute/transfer queue");
  const float priority=1;
  VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qc.queueFamilyIndex=family;qc.queueCount=1;qc.pQueuePriorities=&priority;
  VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;
  ok(vkCreateDevice(gpu,&dc,nullptr,&dev));
  vkGetDeviceQueue(dev,family,0,&queue);
  VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pc.queueFamilyIndex=family;
  ok(vkCreateCommandPool(dev,&pc,nullptr,&pool));
 }
 ~Fixture(){vkDestroyCommandPool(dev,pool,nullptr);vkDestroyDevice(dev,nullptr);vkDestroyInstance(instance,nullptr);}
 VkDeviceMemory allocate(VkMemoryRequirements req,VkMemoryPropertyFlags flags){
  uint32_t m=0;
  while(m<props.memoryTypeCount && (!(req.memoryTypeBits&(1u<<m)) ||
        (props.memoryTypes[m].propertyFlags&flags)!=flags))++m;
  if(m==props.memoryTypeCount)throw std::runtime_error("No compatible memory");
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize=req.size;ai.memoryTypeIndex=m;
  VkDeviceMemory mem{};ok(vkAllocateMemory(dev,&ai,nullptr,&mem));return mem;
 }
 Buffer buffer(size_t bytes,VkBufferUsageFlags use){
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  ci.size=bytes;ci.usage=use;
  Buffer b{};ok(vkCreateBuffer(dev,&ci,nullptr,&b.handle));
  VkMemoryRequirements req{};vkGetBufferMemoryRequirements(dev,b.handle,&req);
  b.mem=allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  ok(vkBindBufferMemory(dev,b.handle,b.mem,0));return b;
 }
 Image image(VkFormat fmt,VkExtent3D extent){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=fmt;ci.extent=extent;
  ci.mipLevels=ci.arrayLayers=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
  ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
  Image i{};ok(vkCreateImage(dev,&ci,nullptr,&i.handle));
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(dev,i.handle,&req);
  i.mem=allocate(req,0);
  ok(vkBindImageMemory(dev,i.handle,i.mem,0));return i;
 }
 void run(VkFormat fmt,uint32_t stride,uint32_t w,uint32_t h,bool on){
  const VkExtent3D extent{w,h,1};
  const Buffer input=buffer(w*h*stride,VK_BUFFER_USAGE_TRANSFER_SRC_BIT),
               output=buffer(ldgf_f7_pixels::Bytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  const Image src=image(fmt,extent), dst=image(fmt,extent);
  auto byte=[](unsigned x,unsigned y,unsigned c){return uint8_t(x*13+y*19+c*23);};
  void* ptr=nullptr;
  ok(vkMapMemory(dev,input.mem,0,VK_WHOLE_SIZE,0,&ptr));
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x)for(uint32_t c=0;c<stride;++c)
   static_cast<uint8_t*>(ptr)[(y*w+x)*stride+c]=byte(x,y,c);
  vkUnmapMemory(dev,input.mem);
  ok(vkMapMemory(dev,output.mem,0,VK_WHOLE_SIZE,0,&ptr));
  std::memset(ptr,0xBD,ldgf_f7_pixels::Bytes);
  vkUnmapMemory(dev,output.mem);
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ca.commandPool=pool;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ca.commandBufferCount=1;
  VkCommandBuffer cmd{};ok(vkAllocateCommandBuffers(dev,&ca,&cmd));
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  ok(vkBeginCommandBuffer(cmd,&begin));
  Copier c{cmd,output.handle};
  c.barrier(src.handle,VK_IMAGE_ASPECT_COLOR_BIT);
  VkBufferImageCopy upload{};upload.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};upload.imageExtent=extent;
  vkCmdCopyBufferToImage(cmd,input.handle,src.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&upload);
  VkImageMemoryBarrier tr{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  tr.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;tr.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
  tr.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;tr.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  tr.srcQueueFamilyIndex=tr.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  tr.image=src.handle;tr.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&tr);
  c.copy({src.handle,{extent}},{dst.handle,VK_IMAGE_ASPECT_COLOR_BIT,fmt},false,on);
  ok(vkEndCommandBuffer(cmd));
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence{};ok(vkCreateFence(dev,&fi,nullptr,&fence));
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount=1;si.pCommandBuffers=&cmd;
  ok(vkQueueSubmit(queue,1,&si,fence));
  ok(vkWaitForFences(dev,1,&fence,VK_TRUE,5000000000ULL));
  vkDestroyFence(dev,fence,nullptr);
  ok(vkMapMemory(dev,output.mem,0,VK_WHOLE_SIZE,0,&ptr));
  const auto* actual=static_cast<uint8_t*>(ptr);
  for(unsigned i=0;i<ldgf_f7_pixels::Bytes;++i){
   const auto px=i/stride;
   const auto expected=(on&&px<64)?byte((w-8)/2+px%8,(h-8)/2+px/8,i%stride):0xBD;
   if(actual[i]!=expected)throw std::runtime_error("ROI byte mismatch at "+std::to_string(i));
  }
  vkUnmapMemory(dev,output.mem);
  for(Buffer b:{input,output}){vkDestroyBuffer(dev,b.handle,nullptr);vkFreeMemory(dev,b.mem,nullptr);}
  for(Image i:{src,dst}){vkDestroyImage(dev,i.handle,nullptr);vkFreeMemory(dev,i.mem,nullptr);}
  vkFreeCommandBuffers(dev,pool,1,&cmd);
  std::cout<<"PASS fmt="<<fmt<<" extent="<<w<<"x"<<h<<" roi="<<on<<std::endl;
 }
};
int main(){
 Fixture f;
 for(bool on:{false,true}) {
  f.run(VK_FORMAT_R16G16B16A16_SFLOAT,8,67,65,on);
  f.run(VK_FORMAT_B8G8R8A8_UNORM,4,64,68,on);
 }
}
"""
def trial(p, label, implementation):
    cpp, exe = p/(label+'.cpp'), p/label
    cpp.write_text(harness+implementation+tests)
    subprocess.run(['c++','-std=c++17',str(cpp),'-lvulkan','-o',str(exe)],check=True)
    return subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)
    result=trial(p, 'production', body)
    print(result.stdout,end='')
    result.check_returncode()
    if 'validation error' in result.stdout.lower() or 'SYNC-HAZARD' in result.stdout:
        raise SystemExit('Vulkan validation reported an error on the production path')
    # Run a separate fault control to prove the native synchronization validator
    # is active. Do not alter the checked-in renderer.
    needle='mid.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;'
    if body.count(needle)!=1:
        raise SystemExit('negative control patch anchor changed')
    broken=trial(p, 'missing-write-access', body.replace(needle, 'mid.srcAccessMask=0;'))
    events=[line for line in broken.stdout.splitlines() if 'SYNC-HAZARD' in line]
    if not events:
        raise SystemExit('negative control did not trigger a synchronization hazard')
    print('Negative control detected:',events[0][:230])
