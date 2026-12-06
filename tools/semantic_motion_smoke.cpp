// Headless execution of production semantic_motion shaders, synthetic depth fixture.
// No game access or LDB transport. Readback is test-only.
#include <vulkan/vulkan.h>
#include "geometry_cache.h"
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
  VkQueue queue{};
  uint32_t family = 0;
  VkCommandPool pool{};
  VkCommandBuffer cmd{};
  std::string name;
  explicit Driver(bool validate=true) {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "LDGF semantic motion raster test";
    app.apiVersion = VK_API_VERSION_1_1;
    const char *layer = "VK_LAYER_KHRONOS_validation";
    const char *extensions[]{VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
                             VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME};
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
    ci.enabledExtensionCount = 2;ci.ppEnabledExtensionNames = extensions;ci.pNext = &validationFeatures;}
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
    physical = devices.front();
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physical, &props);
    name = props.deviceName;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> queues(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, queues.data());
    for (; family < count; ++family)
      if (queues[family].queueFlags & VK_QUEUE_GRAPHICS_BIT)
        break;
    if (family == count)
      throw std::runtime_error("No graphics queue");
    VkPhysicalDeviceFeatures features{};
    float priority = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = family;
    qi.queueCount = 1;
    qi.pQueuePriorities = &priority;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.pEnabledFeatures = &features;
    vkcheck(vkCreateDevice(physical, &di, nullptr, &device), "Device");
    vkGetDeviceQueue(device, family, 0, &queue);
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

using ldgf::semantic::geometry::Vertex;
using ldgf::semantic::motion::Affine;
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
 void upload(Buffer& b,bool first){
  transition(first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      first?0:VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
      first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};
  vkCmdCopyBufferToImage(d.cmd,b.buffer,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
  transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
 }
 void read(Buffer& b){
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={W,H,1};
  vkCmdCopyImageToBuffer(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,b.buffer,1,&copy);
 }
};
struct CameraPair {float current[16],previous[16];uint32_t limits[4];float policy[4];};
static_assert(sizeof(CameraPair)==160);
struct Push {uint32_t currentBase,previousBase,count,historyValid;};
VkShaderModule shader(Driver& d,const std::filesystem::path& p){
 std::ifstream f(p,std::ios::binary|std::ios::ate);
 const auto n=f.tellg();if(n<=0||n>4*1024*1024||n%4)throw std::runtime_error("bad SPIR-V file");
 std::vector<uint32_t> words(size_t(n)/4);f.seekg(0);f.read(reinterpret_cast<char*>(words.data()),n);
 if(!f)throw std::runtime_error("SPIR-V read");
 VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=words.size()*4;ci.pCode=words.data();
 VkShaderModule m{};vkcheck(vkCreateShaderModule(d.device,&ci,nullptr,&m),"shader");return m;
}
struct Pipeline {
 Driver& d;VkSampler sampler{};VkDescriptorSetLayout setLayout{};VkDescriptorPool pool{};VkDescriptorSet set{};
 VkPipelineLayout layout{};VkRenderPass pass{};VkFramebuffer fb{};VkPipeline pipeline{};
 Pipeline(Driver& driver,Image& motion,Image& coverage,Image& z,Image& old,Buffer& camera,Buffer& current,Buffer& previous,
          const std::filesystem::path& vs,const std::filesystem::path& fs):d(driver){
  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};sci.magFilter=sci.minFilter=VK_FILTER_NEAREST;
  sci.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;sci.addressModeU=sci.addressModeV=sci.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&sci,nullptr,&sampler),"sampler");
  VkDescriptorSetLayoutBinding bindings[]={
   {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
   {3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
   {4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sl.bindingCount=5;sl.pBindings=bindings;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&sl,nullptr,&setLayout),"descriptor layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=1;pi.poolSizeCount=3;pi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"descriptor pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&setLayout;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"descriptor set");
  VkDescriptorBufferInfo bufs[]={{camera.buffer,0,sizeof(CameraPair)},{current.buffer,0,VK_WHOLE_SIZE},{previous.buffer,0,VK_WHOLE_SIZE}};
  VkDescriptorImageInfo imgs[]={{sampler,z.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{sampler,old.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
  VkWriteDescriptorSet writes[5]{};
  for(uint32_t i=0;i<5;++i){auto& w=writes[i];w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=set;w.dstBinding=i;w.descriptorCount=1;w.descriptorType=bindings[i].descriptorType;
   if(i<3)w.pBufferInfo=&bufs[i];else w.pImageInfo=&imgs[i-3];}
  vkUpdateDescriptorSets(d.device,5,writes,0,nullptr);
  VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(Push)};
  VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};li.setLayoutCount=1;li.pSetLayouts=&setLayout;li.pushConstantRangeCount=1;li.pPushConstantRanges=&push;
  vkcheck(vkCreatePipelineLayout(d.device,&li,nullptr,&layout),"pipeline layout");
  VkAttachmentDescription attachments[2]{};
  attachments[0].format=VK_FORMAT_R32G32_SFLOAT;attachments[1].format=VK_FORMAT_R8_UINT;
  for(auto& a:attachments){a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
   a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
   a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;}
  VkAttachmentReference refs[]={{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{1,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
  VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=2;sub.pColorAttachments=refs;
  VkSubpassDependency dep[2]{};
  dep[0].srcSubpass=VK_SUBPASS_EXTERNAL;dep[0].dstSubpass=0;dep[0].srcStageMask=VK_PIPELINE_STAGE_TRANSFER_BIT;dep[0].dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dep[0].srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;dep[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
  dep[1].srcSubpass=0;dep[1].dstSubpass=VK_SUBPASS_EXTERNAL;dep[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dep[1].dstStageMask=VK_PIPELINE_STAGE_TRANSFER_BIT;dep[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;dep[1].dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};ri.attachmentCount=2;ri.pAttachments=attachments;ri.subpassCount=1;ri.pSubpasses=&sub;ri.dependencyCount=2;ri.pDependencies=dep;
  vkcheck(vkCreateRenderPass(d.device,&ri,nullptr,&pass),"render pass");
  VkImageView views[]={motion.view,coverage.view};VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fi.renderPass=pass;fi.attachmentCount=2;fi.pAttachments=views;fi.width=W;fi.height=H;fi.layers=1;
  vkcheck(vkCreateFramebuffer(d.device,&fi,nullptr,&fb),"framebuffer");
  auto vert=shader(d,vs),frag=shader(d,fs);
  VkPipelineShaderStageCreateInfo stages[2]{};for(auto& s:stages){s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;s.pName="main";}
  stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vert;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=frag;
  VkVertexInputBindingDescription vb{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
  VkVertexInputAttributeDescription va[]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32A32_UINT,12},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,28}};
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&vb;vi.vertexAttributeDescriptionCount=3;vi.pVertexAttributeDescriptions=va;
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkViewport viewport{0,0,float(W),float(H),0,1};VkRect2D scissor{{0,0},{W,H}};
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=vp.scissorCount=1;vp.pViewports=&viewport;vp.pScissors=&scissor;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
  VkPipelineColorBlendAttachmentState ba[2]{};for(auto& x:ba)x.colorWriteMask=15;
  VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cb.attachmentCount=2;cb.pAttachments=ba;
  VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};gi.stageCount=2;gi.pStages=stages;gi.pVertexInputState=&vi;gi.pInputAssemblyState=&ia;gi.pViewportState=&vp;gi.pRasterizationState=&rs;gi.pMultisampleState=&ms;gi.pColorBlendState=&cb;gi.layout=layout;gi.renderPass=pass;
  const auto result=vkCreateGraphicsPipelines(d.device,VK_NULL_HANDLE,1,&gi,nullptr,&pipeline);
  vkDestroyShaderModule(d.device,vert,nullptr);vkDestroyShaderModule(d.device,frag,nullptr);vkcheck(result,"graphics pipeline");
 }
 ~Pipeline(){vkDestroyPipeline(d.device,pipeline,nullptr);vkDestroyFramebuffer(d.device,fb,nullptr);vkDestroyRenderPass(d.device,pass,nullptr);vkDestroyPipelineLayout(d.device,layout,nullptr);vkDestroyDescriptorPool(d.device,pool,nullptr);vkDestroyDescriptorSetLayout(d.device,setLayout,nullptr);vkDestroySampler(d.device,sampler,nullptr);}
 void draw(Buffer& vertices,Buffer& indices,Push push,uint32_t count=6){
  VkClearValue clear[2]{};
  VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};bi.renderPass=pass;bi.framebuffer=fb;bi.renderArea={{0,0},{W,H}};bi.clearValueCount=2;bi.pClearValues=clear;
  vkCmdBeginRenderPass(d.cmd,&bi,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
  vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&set,0,nullptr);
  vkCmdPushConstants(d.cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),&push);
  VkDeviceSize off=0;vkCmdBindVertexBuffers(d.cmd,0,1,&vertices.buffer,&off);vkCmdBindIndexBuffer(d.cmd,indices.buffer,0,VK_INDEX_TYPE_UINT32);
  vkCmdDrawIndexed(d.cmd,count,1,0,0,0);vkCmdEndRenderPass(d.cmd);
 }
};
void run(const std::filesystem::path& vs,const std::filesystem::path& fs,const std::filesystem::path& out){
 std::filesystem::create_directories(out);Driver d;
 const size_t N=size_t(W)*H;
 Buffer vb(d,4*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT),ib(d,6*sizeof(uint32_t),VK_BUFFER_USAGE_INDEX_BUFFER_BIT),
  camera(d,sizeof(CameraPair),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),cur(d,2*sizeof(Affine),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),prev(d,2*sizeof(Affine),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),
  zUpload(d,N*4),oldUpload(d,N*4),mvRead(d,N*8),maskRead(d,N);
 const Vertex vertices[]={{{-.5f,-.5f,.5f},{0,1,0,0},{.25f,.75f,0,0}},{{.5f,-.5f,.5f},{0,1,0,0},{.25f,.75f,0,0}},
                          {{-.5f,.5f,.5f},{0,1,0,0},{.25f,.75f,0,0}},{{.5f,.5f,.5f},{0,1,0,0},{.25f,.75f,0,0}}};
 const uint32_t indices[]={0,1,2,2,1,3};std::memcpy(vb.mapped,vertices,sizeof(vertices));std::memcpy(ib.mapped,indices,sizeof(indices));
 Image z(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT),
  old(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT),
  motion(d,VK_FORMAT_R32G32_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT),
  mask(d,VK_FORMAT_R8_UINT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Pipeline pipeline(d,motion,mask,z,old,camera,cur,prev,vs,fs);
 std::ofstream report(out/"report.jsonl");if(!report)throw std::runtime_error("report open");
 const Affine identity={1,0,0,0,0,1,0,0,0,0,1,0};
 // Fixed vertices, varying bone and camera transforms; expected result is
 // independent analytic calculation over every pixel, not a shader duplicate.
 const char* names[]={"stationary","weighted_translation","camera_motion","no_history","previous_occluded","current_occluded","deformation"};
 for(unsigned c=0;c<7;++c){
  CameraPair cp{};for(int i=0;i<4;++i)cp.current[i*5]=cp.previous[i*5]=1;
  cp.limits[0]=cp.limits[1]=2;cp.limits[2]=W;cp.limits[3]=H;cp.policy[0]=cp.policy[1]=1e-5f;
  Affine now[]={identity,identity},before[]={identity,identity};
  if(c==1){before[0][3]=-.25f;before[1][3]=-.125f;before[0][7]=.125f;before[1][7]=.25f;}
  if(c==2){cp.previous[3]=.125f;cp.previous[7]=-.25f;}
  if(c==6){before[1][0]=.5f;before[1][5]=.75f;}
  std::memcpy(camera.mapped,&cp,sizeof(cp));std::memcpy(cur.mapped,now,sizeof(now));std::memcpy(prev.mapped,before,sizeof(before));
  auto* depth=static_cast<float*>(zUpload.mapped);auto* prevDepth=static_cast<float*>(oldUpload.mapped);
  for(size_t i=0;i<N;++i){depth[i]=c==5&&i%W<W/2?.25f:.5f;prevDepth[i]=c==4&&i%W<W/2?.25f:.5f;}
  d.begin();z.upload(zUpload,c==0);old.upload(oldUpload,c==0);pipeline.draw(vb,ib,{0,0,2,c==3?0u:1u});
  motion.read(mvRead);mask.read(maskRead);
  VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,nullptr,0,nullptr);d.submit();
  const auto* m=static_cast<const uint8_t*>(maskRead.mapped);const auto* v=static_cast<const float*>(mvRead.mapped);
  std::ofstream ppm(out/(std::string(names[c])+".ppm"),std::ios::binary);
  ppm<<"P6\n"<<W<<" "<<H<<"\n255\n";std::array<unsigned,3> counts{};double maxError=0;
  for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x){
   size_t p=size_t(y)*W+x;bool inside=x>=W/4&&x<3*W/4&&y>=H/4&&y<3*H/4;
   unsigned expected=!inside||(c==5&&x<W/2)?0u:c==3||(c==4&&x<W/2)?1u:2u;
   double dx=0,dy=0;if(c==1){dx=-10;dy=-10.5;}if(c==2){dx=8;dy=12;}
   if(c==6){dx=-.375*(double(x)+.5-W/2);dy=-.1875*(double(y)+.5-H/2);}
   if(expected!=2)dx=dy=0;
   if(m[p]!=expected||!std::isfinite(v[p*2])||!std::isfinite(v[p*2+1]))throw std::runtime_error(std::string("coverage/finite mismatch ")+names[c]);
   maxError=std::max(maxError,std::hypot(double(v[p*2])-dx,double(v[p*2+1])-dy));++counts[m[p]];
   uint8_t rgb[3]={16,16,16};if(m[p]==1){rgb[0]=240;rgb[1]=170;rgb[2]=30;}
   if(m[p]==2){rgb[0]=uint8_t(std::clamp(128+v[p*2]*6,0.f,255.f));rgb[1]=uint8_t(std::clamp(128+v[p*2+1]*6,0.f,255.f));rgb[2]=200;}
   ppm.write(reinterpret_cast<const char*>(rgb),3);
  }
  if(!ppm||maxError>.001||validationErrors)throw std::runtime_error(std::string("motion/validation mismatch ")+names[c]);
  report<<"{\"case\":\""<<names[c]<<"\",\"uncovered\":"<<counts[0]<<",\"untrusted\":"<<counts[1]<<",\"valid\":"<<counts[2]<<",\"max_error_pixels\":"<<maxError<<"}\n";report.flush();
  std::cout<<names[c]<<" valid="<<counts[2]<<" error="<<maxError<<"\n";
 }
}
#include "semantic_motion_replay/replay.inc"
}
int main(int argc,char** argv){
 try{if(argc==4)run(argv[1],argv[2],argv[3]);else if(argc==6||argc==7){if(argc==7&&std::string(argv[6])!="--validate")throw std::runtime_error("unknown option");replay(argv[1],argv[2],argv[3],argv[4],argv[5],argc==7);}else throw std::runtime_error("usage: semantic-motion-replay vert.spv frag.spv output_dir [mesh.ldg pair.ldp [--validate]]");return validationErrors?1:0;}
 catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
