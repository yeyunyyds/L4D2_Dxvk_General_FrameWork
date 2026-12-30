// Shared headless Vulkan test utilities. No game access; readback is test-only.
#pragma once
#include <vulkan/vulkan.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <algorithm>
namespace {
uint32_t W = 128, H = 96;
std::atomic<uint32_t> validationErrors{0};
void vkcheck(VkResult result, const char *op) {
  if (result != VK_SUCCESS)
    throw std::runtime_error(std::string(op) + ": " + std::to_string(result));
}
VKAPI_ATTR VkBool32 VKAPI_CALL
validation(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
           VkDebugUtilsMessageTypeFlagsEXT,
           const VkDebugUtilsMessengerCallbackDataEXT *data, void *) {
  if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
    ++validationErrors;
  std::cerr << data->pMessage << '\n';
  return VK_FALSE;
}
struct Driver {
  VkInstance instance{};
  VkDebugUtilsMessengerEXT messenger{};
  VkPhysicalDevice physical{};
  VkDevice device{};
  VkQueue queue{},reader{};
  uint32_t readerFamily=0;
  uint32_t family = 0;
  VkCommandPool pool{};
  VkCommandBuffer cmd{};
  std::string name;
  explicit Driver(bool validate=true,bool compute=false,int deviceIndex=-1,bool fsrSdk=false,bool splitRead=false) {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "LDGF semantic motion raster test";
    // scripts/build_fsr_vulkan.py targets Vulkan 1.2 (SPIR-V 1.5).
    app.apiVersion = fsrSdk ? VK_API_VERSION_1_2 : VK_API_VERSION_1_1;
    const char *layer = "VK_LAYER_KHRONOS_validation";
    const char *extensions[]{VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
                             VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME
#ifdef LDGF_FIXTURE_XCB
                             ,VK_KHR_SURFACE_EXTENSION_NAME,VK_KHR_XCB_SURFACE_EXTENSION_NAME
#endif
    };
    VkDebugUtilsMessengerCreateInfoEXT debug{
        VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    debug.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
    debug.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debug.pfnUserCallback = validation;
    VkValidationFeatureEnableEXT sync =
        VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    VkValidationFeaturesEXT validationFeatures{
        VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT};
    validationFeatures.enabledValidationFeatureCount = 1;
    validationFeatures.pEnabledValidationFeatures = &sync;
    validationFeatures.pNext = &debug;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &app;
    if(validate){ci.enabledLayerCount = 1;ci.ppEnabledLayerNames = &layer;
    ci.enabledExtensionCount = sizeof(extensions)/sizeof(*extensions);ci.ppEnabledExtensionNames = extensions;ci.pNext = &validationFeatures;}
    vkcheck(vkCreateInstance(&ci, nullptr, &instance), "Instance");
    if(validate){auto createDebug = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
    if (!createDebug)
      throw std::runtime_error("Validation messenger unavailable");
    vkcheck(createDebug(instance, &debug, nullptr, &messenger), "Validation");}
    uint32_t count = 0;
    vkcheck(vkEnumeratePhysicalDevices(instance, &count, nullptr), "Devices");
    if (!count)
      throw std::runtime_error("No Vulkan device");
    std::vector<VkPhysicalDevice> devices(count);
    vkcheck(vkEnumeratePhysicalDevices(instance, &count, devices.data()),
            "Devices");
    if(deviceIndex>=0){
      if(static_cast<size_t>(deviceIndex)>=devices.size())throw std::runtime_error("physical device index out of range");
      physical=devices[static_cast<size_t>(deviceIndex)];
    }else if(compute){
      physical=devices.front();
      for(auto candidate:devices){VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(candidate,&p);if(p.deviceType==VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU){physical=candidate;break;}}
    }else physical=devices.front();
    if(compute){for(size_t i=0;i<devices.size();++i){VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(devices[i],&p);std::cout<<"adapter="<<i<<" selected="<<(devices[i]==physical?1:0)<<" name="<<p.deviceName<<'\n';}}
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical, &props);
    if(fsrSdk&&props.apiVersion<VK_API_VERSION_1_2)
      throw std::runtime_error("SDK shader target requires Vulkan 1.2");
    name = props.deviceName;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, queues.data());
    for (; family < count; ++family)
      if (queues[family].queueFlags & (compute?VK_QUEUE_COMPUTE_BIT:VK_QUEUE_GRAPHICS_BIT))
        break;
    if (family == count)
      throw std::runtime_error("No graphics queue");
    VkPhysicalDeviceFeatures features{};
    if(compute){VkPhysicalDeviceFeatures available{};vkGetPhysicalDeviceFeatures(physical,&available);
      if(!available.shaderStorageImageExtendedFormats)throw std::runtime_error("R8_UINT storage image feature unavailable");
      features.shaderStorageImageExtendedFormats=VK_TRUE;}
    if(fsrSdk){
      VkPhysicalDeviceFeatures available{};
      vkGetPhysicalDeviceFeatures(physical,&available);
      if(!available.shaderStorageImageReadWithoutFormat||
         !available.shaderStorageImageWriteWithoutFormat)
        throw std::runtime_error("FSR SDK requires formatless storage image feature");
      features.shaderStorageImageReadWithoutFormat=VK_TRUE;
      features.shaderStorageImageWriteWithoutFormat=VK_TRUE;
    }
    readerFamily=family;
    if(splitRead)for(uint32_t i=0;i<count;++i)
      if(i!=family&&(queues[i].queueFlags&VK_QUEUE_COMPUTE_BIT)&&queues[i].queueCount){readerFamily=i;break;}
    float priority[] = {1,1};
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = family;
    qi.queueCount = splitRead&&readerFamily==family&&queues[family].queueCount>1?2:1;
    qi.pQueuePriorities = priority;
    VkDeviceQueueCreateInfo infos[]={qi,qi};
    infos[1].queueFamilyIndex=readerFamily;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = readerFamily==family?1:2;
    di.pQueueCreateInfos = infos;
    di.pEnabledFeatures = &features;
#ifdef LDGF_FIXTURE_XCB
    const char* wsi=VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    di.enabledExtensionCount=1;di.ppEnabledExtensionNames=&wsi;
#endif
    vkcheck(vkCreateDevice(physical, &di, nullptr, &device), "Device");
    vkGetDeviceQueue(device, family, 0, &queue);
    vkGetDeviceQueue(device,readerFamily,qi.queueCount-1,&reader);
    VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pi.queueFamilyIndex = family;
    vkcheck(vkCreateCommandPool(device, &pi, nullptr, &pool), "Command pool");
    VkCommandBufferAllocateInfo ai{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    vkcheck(vkAllocateCommandBuffers(device, &ai, &cmd), "Command buffer");
  }
  ~Driver() {
    if (device) {
      vkDeviceWaitIdle(device);
      if (pool)
        vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (messenger)
      reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
          vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"))(
          instance, messenger, nullptr);
    if (instance)
      vkDestroyInstance(instance, nullptr);
  }
  uint32_t memory(uint32_t bits, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties props{};
    vkGetPhysicalDeviceMemoryProperties(physical, &props);
    for (uint32_t i = 0; i < props.memoryTypeCount; ++i)
      if ((bits & (1u << i)) &&
          (props.memoryTypes[i].propertyFlags & flags) == flags)
        return i;
    throw std::runtime_error("No suitable memory type");
  }
  void begin() {
    vkcheck(vkResetCommandPool(device, pool, 0), "Reset pool");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkcheck(vkBeginCommandBuffer(cmd, &bi), "Begin");
  }
  void submit() {
    vkcheck(vkEndCommandBuffer(cmd), "End");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    vkcheck(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE), "Submit");
    vkcheck(vkQueueWaitIdle(queue), "Wait");
  }
};
struct Buffer {
  Driver &d;
  VkBuffer buffer{};
  VkDeviceMemory allocation{};
  void *mapped{};
  Buffer(Driver &driver, size_t size, VkBufferUsageFlags usage=0) : d(driver) {
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = size;
    ci.usage =
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage;
    vkcheck(vkCreateBuffer(d.device, &ci, nullptr, &buffer), "Buffer");
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(d.device, buffer, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex =
        d.memory(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                         VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    vkcheck(vkAllocateMemory(d.device, &ai, nullptr, &allocation),
            "Buffer memory");
    vkcheck(vkBindBufferMemory(d.device, buffer, allocation, 0), "Bind buffer");
    vkcheck(vkMapMemory(d.device, allocation, 0, size, 0, &mapped), "Map");
  }
  ~Buffer() {
    if (mapped)
      vkUnmapMemory(d.device, allocation);
    vkDestroyBuffer(d.device, buffer, nullptr);
    vkFreeMemory(d.device, allocation, nullptr);
  }
};

struct Image {
 Driver& d; VkImage image{}; VkDeviceMemory mem{}; VkImageView view{};
 Image(Driver& driver,VkFormat format,VkImageUsageFlags usage):d(driver){
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;ci.extent={W,H,1};ci.mipLevels=ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=usage;
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&image),"image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(d.device,image,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=req.size;
  ai.memoryTypeIndex=d.memory(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&mem),"image memory");
  vkcheck(vkBindImageMemory(d.device,image,mem,0),"bind image");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
  vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkcheck(vkCreateImageView(d.device,&vi,nullptr,&view),"image view");
 }
 ~Image(){vkDestroyImageView(d.device,view,nullptr);vkDestroyImage(d.device,image,nullptr);vkFreeMemory(d.device,mem,nullptr);}
 void transition(VkImageLayout from,VkImageLayout to,VkAccessFlags src,VkAccessFlags dst,VkPipelineStageFlags s,VkPipelineStageFlags t){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=from;b.newLayout=to;b.srcAccessMask=src;b.dstAccessMask=dst;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,s,t,0,0,nullptr,0,nullptr,1,&b);
 }
 void upload(Buffer& b,bool first,VkPipelineStageFlags shaderStage=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT){
  transition(first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      first?0:VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
      first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:shaderStage,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};
  vkCmdCopyBufferToImage(d.cmd,b.buffer,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
  transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,shaderStage);
 }
 void read(Buffer& b){
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};
  vkCmdCopyImageToBuffer(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,b.buffer,1,&copy);
 }
};
VkShaderModule shader(Driver& d,const std::filesystem::path& p){
 std::ifstream f(p,std::ios::binary|std::ios::ate);
 const auto n=f.tellg();if(n<=0||n>4*1024*1024||n%4)throw std::runtime_error("bad SPIR-V file");
 std::vector<uint32_t> words(size_t(n)/4);f.seekg(0);f.read(reinterpret_cast<char*>(words.data()),n);
 if(!f)throw std::runtime_error("SPIR-V read");
 VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=words.size()*4;ci.pCode=words.data();
 VkShaderModule m{};vkcheck(vkCreateShaderModule(d.device,&ci,nullptr,&m),"shader");return m;
}
} // namespace
