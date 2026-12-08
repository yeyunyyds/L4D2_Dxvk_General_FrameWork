#pragma once
#include "camera_state.h"
#include "dxvk_capture_shared.h"
#include "frame_generate_spirv.h"
#if defined(LDGF_RESIDENT_SOURCE_SHADER)
#include "semantic_generate_spirv.h"
#include "semantic_generate_specialization.h"
#endif
#include "frame_quality_spirv.h"
#include "fsr_backend_api.h"
#include "fsr_camera.h"
#include "fsr_presenter_api.h"
#include "fpb_projection.h"
#include "HudCompositeSpirv.h"
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
#include "semantic_camera_snapshot_spirv.h"
#endif
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <vector>
namespace dxvk_capture {
// Own Vulkan histories only. The device/interop is borrowed from the live Host
// device.
class ResidentFg {
public:
  enum Slot {
    CurrentDepth,
    PreviousDepth,
    CurrentNear,
    PreviousNear,
    CurrentUi,
    PreviousUi,
    CurrentFinal,
    PreviousFinal,
    Output,
    Mask,
    CurrentNearBefore,
    CurrentNearAfter,
    PreviousNearBefore,
    PreviousNearAfter,
    HostDepth0,
    HostMotion0,
    HostHudless0,
    HostUi0,
    HostDepth1,
    HostMotion1,
    HostHudless1,
    HostUi1,
    HostDepth2,
    HostMotion2,
    HostHudless2,
    HostUi2,
    SlotCount
  };

  struct Params {
    std::array<float, 96> rows{};
    std::array<uint32_t, 4> flags{};
    std::array<float, 4> thresholds{.0002f, .16f, 0, 0};
  };

private:
  Capture c;
  float firstPersonFallbackStart = 0.28f;
  uint32_t dynamicMaskDilation = 1;
  // Opt-in, lazy-initialized ROI composer. Alpha is explicitly written as 1
  // through the already-tested HUD compositor shader, never copied from D3D9.
  bool projectionUnavailable = false;
  VkDescriptorSetLayout projectionSetLayout = VK_NULL_HANDLE;
  VkPipelineLayout projectionPipelineLayout = VK_NULL_HANDLE;
  VkPipeline projectionPipeline = VK_NULL_HANDLE;
  VkDescriptorPool projectionDescriptorPool = VK_NULL_HANDLE;
  VkDescriptorSet projectionDescriptorSet = VK_NULL_HANDLE;
  struct FsrLibrary {
    HMODULE module{};
    const LdbFsrApi *api{};
    void *context{};
    ~FsrLibrary() {
      if (context && api)
        api->destroy(context);
      if (module)
        FreeLibrary(module);
    }
  };
  std::unique_ptr<FsrLibrary> fsr;

  struct OwnedImage {
    VkImage image{};
    VkImageView view{};
    VkImageView projectionView{};
    VkDeviceMemory memory{};
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    VkFormat format = VK_FORMAT_UNDEFINED;
  };

  std::array<OwnedImage, SlotCount> images{};
  uint32_t activeProviderSlot = 0;
  uint32_t providerConsumerQueueFamily = UINT32_MAX;

  static constexpr Slot providerDepth(uint32_t slot) {
    return Slot(uint32_t(HostDepth0) + (slot % 3) * 4);
  }
  static constexpr Slot providerMotion(uint32_t slot) {
    return Slot(uint32_t(HostMotion0) + (slot % 3) * 4);
  }
  static constexpr Slot providerHudless(uint32_t slot) {
    return Slot(uint32_t(HostHudless0) + (slot % 3) * 4);
  }
  static constexpr Slot providerUi(uint32_t slot) {
    return Slot(uint32_t(HostUi0) + (slot % 3) * 4);
  }
  static constexpr bool isProviderSlot(size_t n, uint32_t offset) {
    return n >= HostDepth0 && n < SlotCount &&
           ((n - HostDepth0) % 4) == offset;
  }

  bool recording = false, queryPending = false;
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
  // Private, never exported. Same owner, command pool and completion fence.
  OwnedImage cameraCandidate{};
  VkDescriptorSetLayout candidateSetLayout{};
  VkPipelineLayout candidatePipelineLayout{};
  VkPipeline candidatePipeline{};
  VkDescriptorPool candidatePool{};
  VkDescriptorSet candidateSet{};
  PFN_vkCmdPushConstants candidatePush=nullptr;
  bool candidateUnavailable=false, candidateRecorded=false, candidateHistory=false;
  uint64_t candidatePreviousFrame=0;
#endif
  VkQueryPool timestamps{};
  uint32_t timestampBits = 0;
  double timestampPeriod = 0;
  LARGE_INTEGER clockFrequency{};

public:
  struct Quality {
    uint32_t total = 0, invalid = 0, foreground = 0, reprojected = 0;
    uint32_t nearColour = 0, nearDepth = 0, ui = 0, motion = 0;
    uint32_t motionPixels() const { return motion & 0x7fffffffu; }
    bool localEffectRisk() const { return (motion & 0x80000000u) != 0; }
    double invalidSceneRatio() const {
      return total > foreground ? double(invalid) / double(total - foreground)
                                : 0;
    }
    double foregroundRatio() const {
      return total ? double(foreground) / total : 0;
    }
    double sceneReprojectionRatio() const {
      return total > foreground
                 ? double(reprojected) / double(total - foreground)
                 : 0;
    }
    const char *rejectReason(uint64_t expected,
                             bool localRiskProtected = false) const {
      if (total != expected ||
          uint64_t(invalid) + foreground + reprojected > total ||
          nearColour > total || nearDepth > total || ui > total ||
          motionPixels() > reprojected)
        return "invalid_quality_counts";
      if (localEffectRisk() && !localRiskProtected)
        return "unsafe_thin_effect";
      if (foregroundRatio() > .8)
        return "excessive_foreground_coverage";
      if (invalidSceneRatio() > .15)
        return "invalid_scene_coverage";
      if (sceneReprojectionRatio() < .05)
        return "insufficient_scene_reprojection";
      return nullptr;
    }
    bool reject(uint64_t expected, bool localRiskProtected = false) const {
      return rejectReason(expected, localRiskProtected) != nullptr;
    }
  };
  struct Counters {
    uint32_t submissions = 0;
    double fenceMs = 0, dispatchMs = -1;
  };

private:
  Counters counters;
  Quality cachedQuality{};
  VkSampler sampler{};
  VkShaderModule shader{}, qualityShader{};
  VkDescriptorSetLayout setLayout{};
  VkPipelineLayout pipelineLayout{};
  VkPipeline pipeline{}, qualityPipeline{};
  VkDescriptorPool descriptors{};
  VkDescriptorSet set{};

  VkBuffer uniform{}, readback{}, qualityBuffer{}, qualityReadback{};
  VkDeviceMemory qualityMemory{}, qualityReadbackMemory{};
  VkDeviceSize qualityBytes = 0, qualityResultOffset = 0;
  void *qualityMap = nullptr;
  VkDeviceMemory uniformMemory{}, readbackMemory{};
  void *uniformMap = nullptr;
  void *readbackMap = nullptr;

#define FN(name) PFN_##name name = nullptr
  FN(vkCmdFillBuffer);
  FN(vkCmdCopyBuffer);
  FN(vkCmdDispatchBase);
  FN(vkCreateQueryPool);
  FN(vkDestroyQueryPool);
  FN(vkCmdResetQueryPool);
  FN(vkCmdWriteTimestamp);
  FN(vkGetQueryPoolResults);
  FN(vkCreateImageView);
  FN(vkDestroyImageView);
  FN(vkCreateSampler);
  FN(vkDestroySampler);
  FN(vkCmdClearColorImage);
  FN(vkCmdClearDepthStencilImage);

  FN(vkCreateShaderModule);
  FN(vkDestroyShaderModule);
  FN(vkCreateDescriptorSetLayout);
  FN(vkDestroyDescriptorSetLayout);
  FN(vkCreatePipelineLayout);
  FN(vkDestroyPipelineLayout);
  FN(vkCreateComputePipelines);
  FN(vkDestroyPipeline);
  FN(vkCreateDescriptorPool);
  FN(vkDestroyDescriptorPool);
  FN(vkAllocateDescriptorSets);
  FN(vkUpdateDescriptorSets);
  FN(vkCmdBindPipeline);
  FN(vkCmdBindDescriptorSets);
  FN(vkCmdDispatch);
  FN(vkFlushMappedMemoryRanges);

#undef FN
  void barrier(VkImage image, VkImageAspectFlags aspect, VkImageLayout before,
               VkImageLayout after) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask =
        before == VK_IMAGE_LAYOUT_UNDEFINED
            ? 0
            : (VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = before;
    b.newLayout = after;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {aspect, 0, 1, 0, 1};

    c.vkCmdPipelineBarrier(c.command,
                           before == VK_IMAGE_LAYOUT_UNDEFINED
                               ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
                               : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                           VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &b);
  }
  void transition(OwnedImage &image, VkImageLayout layout) {
    barrier(image.image, image.aspect, image.layout, layout);
    image.layout = layout;
  }
  void waitPending() {
    if (!c.pending)
      return;
    LARGE_INTEGER start{}, stop{};
    QueryPerformanceCounter(&start);
    vkcheck(c.vkWaitForFences(c.device, 1, &c.fence, VK_TRUE, 5'000'000'000ull),
            "FG wait");
    c.pending = false;
    QueryPerformanceCounter(&stop);
    counters.submissions++;
    counters.fenceMs += double(stop.QuadPart - start.QuadPart) * 1000.0 /
                        clockFrequency.QuadPart;
    if (qualityMap && qualityReadbackMemory) {
      VkMappedMemoryRange range{};
      range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
      range.memory = qualityReadbackMemory;
      range.size = VK_WHOLE_SIZE;
      vkcheck(c.vkInvalidateMappedMemoryRanges(c.device, 1, &range),
              "FG quality invalidate");
      std::memcpy(&cachedQuality, qualityMap, sizeof(cachedQuality));
    }
    if (queryPending) {
      uint64_t ticks[2]{};
      VkResult q = vkGetQueryPoolResults(c.device, timestamps, 0, 2,
                                         sizeof(ticks), ticks, sizeof(uint64_t),
                                         VK_QUERY_RESULT_64_BIT);
      if (q == VK_SUCCESS) {
        uint64_t mask = timestampBits == 64
                            ? ~uint64_t(0)
                            : ((uint64_t(1) << timestampBits) - 1);
        counters.dispatchMs =
            double((ticks[1] - ticks[0]) & mask) * timestampPeriod / 1e6;
      }
      queryPending = false;
    }
  }
  void begin() {
    if (recording)
      return;
    waitPending();
    vkcheck(c.vkResetCommandPool(c.device, c.pool, 0), "FG command reset");
    vkcheck(c.vkResetFences(c.device, 1, &c.fence), "FG fence reset");
    VkCommandBufferBeginInfo b{};
    b.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkcheck(c.vkBeginCommandBuffer(c.command, &b), "FG begin");
    recording = true;
  }
  void end(bool wait = true) {
    recording = false;
    vkcheck(c.vkEndCommandBuffer(c.command), "FG end");
    VkSubmitInfo s{};
    s.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    s.commandBufferCount = 1;
    s.pCommandBuffers = &c.command;
    c.interop->LockSubmissionQueue();
    VkResult result = c.vkQueueSubmit(c.queue, 1, &s, c.fence);
    c.interop->ReleaseSubmissionQueue();
    vkcheck(result, "FG submit");
    c.pending = true;
    if (wait)
      waitPending();
  }
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
  void destroyCameraCandidate() noexcept {
    if(candidatePipeline) vkDestroyPipeline(c.device,candidatePipeline,nullptr);
    if(candidatePool) vkDestroyDescriptorPool(c.device,candidatePool,nullptr);
    if(candidatePipelineLayout) vkDestroyPipelineLayout(c.device,candidatePipelineLayout,nullptr);
    if(candidateSetLayout) vkDestroyDescriptorSetLayout(c.device,candidateSetLayout,nullptr);
    if(cameraCandidate.view) vkDestroyImageView(c.device,cameraCandidate.view,nullptr);
    if(cameraCandidate.image) c.vkDestroyImage(c.device,cameraCandidate.image,nullptr);
    if(cameraCandidate.memory) c.vkFreeMemory(c.device,cameraCandidate.memory,nullptr);
    cameraCandidate={};candidatePipeline={};candidatePool={};candidatePipelineLayout={};candidateSetLayout={};candidateSet={};
  }
  bool ensureCameraCandidate() {
    if(candidateUnavailable)return false;
    if(candidatePipeline)return true;
    // Called after the existing waitPending (or begin of merged recording).
    // A failure is local to the optional stage, never disables legacy GF.
    VkShaderModule module{};
    try {
      if(!candidatePush||!width||!height)throw std::runtime_error("candidate unavailable");
      auto gi=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(GetModuleHandleW(L"vulkan-1.dll"),"vkGetInstanceProcAddr"));
      auto props=gi?reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(gi(c.instance,"vkGetPhysicalDeviceFormatProperties")):nullptr;
      VkFormatProperties fp{};
      if(!props)throw std::runtime_error("candidate format query");
      props(c.physical,VK_FORMAT_R32G32B32A32_SFLOAT,&fp);
      if(!(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT))throw std::runtime_error("candidate format");
      cameraCandidate.format=VK_FORMAT_R32G32B32A32_SFLOAT;
      VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      im.imageType=VK_IMAGE_TYPE_2D;im.format=cameraCandidate.format;im.extent={width,height,1};
      im.mipLevels=im.arrayLayers=1;im.samples=VK_SAMPLE_COUNT_1_BIT;im.tiling=VK_IMAGE_TILING_OPTIMAL;
      im.usage=VK_IMAGE_USAGE_STORAGE_BIT;im.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
      vkcheck(c.vkCreateImage(c.device,&im,nullptr,&cameraCandidate.image),"candidate image");
      VkMemoryRequirements req{};c.vkGetImageMemoryRequirements(c.device,cameraCandidate.image,&req);
      cameraCandidate.memory=c.allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
      vkcheck(c.vkBindImageMemory(c.device,cameraCandidate.image,cameraCandidate.memory,0),"candidate bind");
      VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=cameraCandidate.image;
      vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=im.format;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
      vkcheck(vkCreateImageView(c.device,&vi,nullptr,&cameraCandidate.view),"candidate view");
      const VkDescriptorSetLayoutBinding bindings[]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
      VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sl.bindingCount=3;sl.pBindings=bindings;
      vkcheck(vkCreateDescriptorSetLayout(c.device,&sl,nullptr,&candidateSetLayout),"candidate set layout");
      VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,80};
      VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&candidateSetLayout;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
      vkcheck(vkCreatePipelineLayout(c.device,&pl,nullptr,&candidatePipelineLayout),"candidate pipeline layout");
      VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
      VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dp.maxSets=1;dp.poolSizeCount=2;dp.pPoolSizes=sizes;
      vkcheck(vkCreateDescriptorPool(c.device,&dp,nullptr,&candidatePool),"candidate pool");
      VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};da.descriptorPool=candidatePool;da.descriptorSetCount=1;da.pSetLayouts=&candidateSetLayout;
      vkcheck(vkAllocateDescriptorSets(c.device,&da,&candidateSet),"candidate descriptor");
      VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
      sm.codeSize=sizeof(semanticCameraSnapshotSpirv);sm.pCode=semanticCameraSnapshotSpirv;
      vkcheck(vkCreateShaderModule(c.device,&sm,nullptr,&module),"candidate shader");
      VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=candidatePipelineLayout;
      cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=module;cp.stage.pName="main";
      vkcheck(vkCreateComputePipelines(c.device,VK_NULL_HANDLE,1,&cp,nullptr,&candidatePipeline),"candidate pipeline");
      vkDestroyShaderModule(c.device,module,nullptr);
      return true;
    }catch(...){
      if(module)vkDestroyShaderModule(c.device,module,nullptr);
      destroyCameraCandidate();candidateUnavailable=true;return false;
    }
  }
  void recordCameraCandidate(const ldb_camera::Matrix& transform) {
    if(!recording||c.pending)return;
    const auto &current=images[CurrentDepth],&previous=images[PreviousDepth];
    if(!current.view||!previous.view||current.image==previous.image||
       current.format!=depthFormat||previous.format!=depthFormat||
       current.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL||
       previous.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)return;
    for(float value:transform)if(!std::isfinite(value))return;
    if(!ensureCameraCandidate())return;
    const VkDescriptorImageInfo infos[]={{sampler,current.view,current.layout},{VK_NULL_HANDLE,cameraCandidate.view,VK_IMAGE_LAYOUT_GENERAL},{sampler,previous.view,previous.layout}};
    const uint32_t bindings[]={0,2,4};
    VkWriteDescriptorSet writes[3]{};
    for(uint32_t i=0;i<3;++i){auto& w=writes[i];w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=candidateSet;w.dstBinding=bindings[i];w.descriptorCount=1;w.descriptorType=i==1?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;w.pImageInfo=&infos[i];}
    vkUpdateDescriptorSets(c.device,3,writes,0,nullptr);
    transition(cameraCandidate,VK_IMAGE_LAYOUT_GENERAL);
    struct Push{float rows[16];uint32_t flags[4];} push{};
    static_assert(sizeof(Push)==80,"camera candidate push ABI");
    std::copy(transform.begin(),transform.end(),push.rows);push.flags[0]=1;
    vkCmdBindPipeline(c.command,VK_PIPELINE_BIND_POINT_COMPUTE,candidatePipeline);
    vkCmdBindDescriptorSets(c.command,VK_PIPELINE_BIND_POINT_COMPUTE,candidatePipelineLayout,0,1,&candidateSet,0,nullptr);
    candidatePush(c.command,candidatePipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(push),&push);
    vkCmdDispatch(c.command,(width+7)/8,(height+7)/8,1);
    candidateRecorded=true;
  }
#endif
  void buffer(VkBuffer &buffer, VkDeviceMemory &memory, void *&mapped,
              VkDeviceSize bytes, VkBufferUsageFlags usage) {
    VkBufferCreateInfo b{};
    b.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    b.size = bytes;
    b.usage = usage;
    b.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    vkcheck(c.vkCreateBuffer(c.device, &b, nullptr, &buffer), "FG buffer");
    VkMemoryRequirements r{};
    c.vkGetBufferMemoryRequirements(c.device, buffer, &r);
    memory = c.allocate(r, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
    vkcheck(c.vkBindBufferMemory(c.device, buffer, memory, 0),
            "FG buffer bind");
    vkcheck(c.vkMapMemory(c.device, memory, 0, VK_WHOLE_SIZE, 0, &mapped),
            "FG buffer map");
  }

public:
  uint32_t width = 0, height = 0;
  VkFormat depthFormat = VK_FORMAT_UNDEFINED, finalFormat = VK_FORMAT_UNDEFINED;
  uint32_t providerConsumerFamily() const {
    return providerConsumerQueueFamily;
  }
  bool providerConcurrentSharing() const {
    return providerConsumerQueueFamily != UINT32_MAX &&
           providerConsumerQueueFamily != c.family;
  }
  bool canOverlayProjectedBody() const {
    return !projectionUnavailable && projectionPipeline != VK_NULL_HANDLE &&
           projectionDescriptorSet != VK_NULL_HANDLE;
  }
  explicit ResidentFg(ID3D9VkInteropDevice *interop,
                      float fallbackStart = 0.28f, uint32_t maskDilation = 1)
      : c(interop), firstPersonFallbackStart(fallbackStart),
        dynamicMaskDilation(maskDilation) {
    QueryPerformanceFrequency(&clockFrequency);
    auto gi = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(
        GetModuleHandleW(L"vulkan-1.dll"), "vkGetInstanceProcAddr"));
    auto get = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        gi(c.instance, "vkGetDeviceProcAddr"));
#define LOAD(name)                                                             \
  name = reinterpret_cast<PFN_##name>(get(c.device, #name));                   \
  if (!name)                                                                   \
  throw std::runtime_error(#name " missing")
    LOAD(vkCmdFillBuffer);
    LOAD(vkCmdCopyBuffer);
    // Optional. On old device dispatchers without Vulkan 1.1 or device-group,
    // simply keep projected-body protection disabled; baseline FG still works.
    vkCmdDispatchBase = reinterpret_cast<PFN_vkCmdDispatchBase>(
        get(c.device, "vkCmdDispatchBase"));
    LOAD(vkCreateQueryPool);
    LOAD(vkDestroyQueryPool);
    LOAD(vkCmdResetQueryPool);
    LOAD(vkCmdWriteTimestamp);
    LOAD(vkGetQueryPoolResults);
    LOAD(vkCreateImageView);
    LOAD(vkDestroyImageView);
    LOAD(vkCreateSampler);
    LOAD(vkDestroySampler);
    LOAD(vkCmdClearColorImage);
    LOAD(vkCmdClearDepthStencilImage);
    LOAD(vkCreateShaderModule);
    LOAD(vkDestroyShaderModule);
    LOAD(vkCreateDescriptorSetLayout);
    LOAD(vkDestroyDescriptorSetLayout);
    LOAD(vkCreatePipelineLayout);
    LOAD(vkDestroyPipelineLayout);
    LOAD(vkCreateComputePipelines);
    LOAD(vkDestroyPipeline);
    LOAD(vkCreateDescriptorPool);
    LOAD(vkDestroyDescriptorPool);
    LOAD(vkAllocateDescriptorSets);
    LOAD(vkUpdateDescriptorSets);
    LOAD(vkCmdBindPipeline);
    LOAD(vkCmdBindDescriptorSets);
    LOAD(vkCmdDispatch);
    LOAD(vkFlushMappedMemoryRanges);
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
    candidatePush=reinterpret_cast<PFN_vkCmdPushConstants>(get(c.device,"vkCmdPushConstants"));
#endif
#undef LOAD
  }
  ~ResidentFg() {
    if (c.pending) {
      c.interop->LockSubmissionQueue();
      c.vkQueueWaitIdle(c.queue);
      c.interop->ReleaseSubmissionQueue();
      c.pending = false;
    }
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
    destroyCameraCandidate();
#endif
    fsr.reset(); // Borrowed image views must die before their Host histories.
    if (projectionPipeline) vkDestroyPipeline(c.device, projectionPipeline, nullptr);
    if (projectionDescriptorPool) vkDestroyDescriptorPool(c.device, projectionDescriptorPool, nullptr);
    if (projectionPipelineLayout) vkDestroyPipelineLayout(c.device, projectionPipelineLayout, nullptr);
    if (projectionSetLayout) vkDestroyDescriptorSetLayout(c.device, projectionSetLayout, nullptr);
    if (timestamps)
      vkDestroyQueryPool(c.device, timestamps, nullptr);
    if (qualityPipeline)
      vkDestroyPipeline(c.device, qualityPipeline, nullptr);
    if (qualityShader)
      vkDestroyShaderModule(c.device, qualityShader, nullptr);
    if (pipeline)
      vkDestroyPipeline(c.device, pipeline, nullptr);
    if (pipelineLayout)
      vkDestroyPipelineLayout(c.device, pipelineLayout, nullptr);
    if (descriptors)
      vkDestroyDescriptorPool(c.device, descriptors, nullptr);
    if (setLayout)
      vkDestroyDescriptorSetLayout(c.device, setLayout, nullptr);
    if (shader)
      vkDestroyShaderModule(c.device, shader, nullptr);
    if (sampler)
      vkDestroySampler(c.device, sampler, nullptr);
    if (qualityMap)
      c.vkUnmapMemory(c.device, qualityReadbackMemory);
    if (qualityReadback)
      c.vkDestroyBuffer(c.device, qualityReadback, nullptr);
    if (qualityReadbackMemory)
      c.vkFreeMemory(c.device, qualityReadbackMemory, nullptr);
    if (qualityBuffer)
      c.vkDestroyBuffer(c.device, qualityBuffer, nullptr);
    if (qualityMemory)
      c.vkFreeMemory(c.device, qualityMemory, nullptr);
    if (uniformMap)
      c.vkUnmapMemory(c.device, uniformMemory);
    if (uniform)
      c.vkDestroyBuffer(c.device, uniform, nullptr);
    if (uniformMemory)
      c.vkFreeMemory(c.device, uniformMemory, nullptr);
    if (readbackMap)
      c.vkUnmapMemory(c.device, readbackMemory);
    if (readback)
      c.vkDestroyBuffer(c.device, readback, nullptr);
    if (readbackMemory)
      c.vkFreeMemory(c.device, readbackMemory, nullptr);
    for (auto &i : images) {
      if (i.projectionView) vkDestroyImageView(c.device, i.projectionView, nullptr);
      if (i.view)
        vkDestroyImageView(c.device, i.view, nullptr);
      if (i.image)
        c.vkDestroyImage(c.device, i.image, nullptr);
      if (i.memory)
        c.vkFreeMemory(c.device, i.memory, nullptr);
    }
  }
  VkShaderModule createTunedGenerateShader(float fallbackStart,
                                            uint32_t maskDilation) {
#if defined(LDGF_RESIDENT_SOURCE_SHADER)
    (void)fallbackStart; (void)maskDilation;
    VkShaderModuleCreateInfo source{};
    source.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    source.codeSize=sizeof(semanticGenerateSpirv);source.pCode=semanticGenerateSpirv;
    VkShaderModule result{};
    vkcheck(vkCreateShaderModule(c.device,&source,nullptr,&result),"FG source shader");
    return result;
#else
    std::vector<uint32_t> fgShader(
        frameGenerateSpirv,
        frameGenerateSpirv + sizeof(frameGenerateSpirv) / sizeof(uint32_t));
    if (fgShader.size() <= 704 ||
        fgShader[755] != 0x0004002bu || fgShader[756] != 8u ||
        fgShader[757] != 765u || fgShader[758] != 0x3e8f5c29u ||
        fgShader[698] != 0x0007002cu || fgShader[699] != 488u ||
        fgShader[700] != 494u || fgShader[701] != 489u ||
        fgShader[702] != 491u || fgShader[703] != 492u ||
        fgShader[704] != 493u)
      throw std::runtime_error("FG shader parameter layout changed");
    if (fallbackStart != 0.28f) {
      uint32_t encoded = 0;
      static_assert(sizeof(encoded) == sizeof(fallbackStart),
                    "FG parameter float size");
      std::memcpy(&encoded, &fallbackStart, sizeof(encoded));
      fgShader[758] = encoded; // exclusive lower-screen boundary (0..1)
    }
    if (maskDilation == 0u) {
      // The original vec2[4] constant (ID 494) is shared by foregroundEdge,
      // temporalChange and providerDynamic after GLSL constant folding.
      // Never overwrite it: that would also weaken unrelated protection.
      // Create a new all-zero array and retarget only providerDynamic's
      // OpStore at the pinned instruction offset (31858).
      if (fgShader.size() <= 31860u || fgShader[3] != 0xaea0u ||
          fgShader[31858] != 0x0003003eu ||
          fgShader[31859] != 3049u ||
          fgShader[31860] != 494u)
        throw std::runtime_error("FG dynamic offset shader layout changed");
      const uint32_t zeroVector = fgShader[3];
      const uint32_t zeroArray = zeroVector + 1u;
      const std::array<uint32_t, 12> zeroDefinition{
          0x0005002cu, 16u, zeroVector, 378u, 378u,
          0x0007002cu, 488u, zeroArray,
          zeroVector, zeroVector, zeroVector, zeroVector};
      fgShader.insert(fgShader.begin() + 698, zeroDefinition.begin(),
                      zeroDefinition.end());
      fgShader[3] = zeroArray + 1u;
      fgShader[31858u + 12u + 2u] = zeroArray;
    }
    VkShaderModuleCreateInfo sm{};
    sm.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    sm.codeSize = fgShader.size() * sizeof(uint32_t);
    sm.pCode = fgShader.data();
    VkShaderModule result = VK_NULL_HANDLE;
    vkcheck(vkCreateShaderModule(c.device, &sm, nullptr, &result),
            "FG tuned shader");
    return result;
#endif
  }

  // INI hot reload is manual/rare. Rebuild only the Host's classification
  // pipeline, then retire its predecessor after the DXVK submission queue
  // is drained. Never mutate a pipeline referenced by an in-flight command.
  void updateProtectionShader(float fallbackStart, uint32_t maskDilation) {
    if (firstPersonFallbackStart == fallbackStart &&
        dynamicMaskDilation == maskDilation)
      return;
    if (!pipeline || !pipelineLayout || recording)
      throw std::runtime_error("FG runtime shader not ready");
    VkShaderModule nextShader = createTunedGenerateShader(fallbackStart, maskDilation);
    VkComputePipelineCreateInfo create{};
    create.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    create.layout = pipelineLayout;
    create.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    create.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    create.stage.module = nextShader;
    create.stage.pName = "main";
#if defined(LDGF_RESIDENT_SOURCE_SHADER)
    GenerateSpecialization specialization(fallbackStart,maskDilation);
    create.stage.pSpecializationInfo=&specialization.info;
#endif
    VkPipeline nextPipeline = VK_NULL_HANDLE;
    const VkResult created = vkCreateComputePipelines(
        c.device, VK_NULL_HANDLE, 1, &create, nullptr, &nextPipeline);
    vkDestroyShaderModule(c.device, nextShader, nullptr);
    if (created != VK_SUCCESS) {
      if (nextPipeline)
        vkDestroyPipeline(c.device, nextPipeline, nullptr);
      vkcheck(created, "FG tuned pipeline");
    }
    c.interop->LockSubmissionQueue();
    const VkResult drained = c.vkQueueWaitIdle(c.queue);
    c.interop->ReleaseSubmissionQueue();
    if (drained != VK_SUCCESS) {
      vkDestroyPipeline(c.device, nextPipeline, nullptr);
      vkcheck(drained, "FG shader switch queue drain");
    }
    VkPipeline previous = pipeline;
    pipeline = nextPipeline;
    vkDestroyPipeline(c.device, previous, nullptr);
    firstPersonFallbackStart = fallbackStart;
    dynamicMaskDilation = maskDilation;
  }

  // Creates only when the user enables the new projection at runtime.
  // Any failure disables this *optional* feature without disabling FG.
  bool ensureProjectionPipeline() noexcept {
    if (canOverlayProjectedBody()) return true;
    if (projectionUnavailable || !vkCmdDispatchBase || !width || !height)
      return false;
    auto failure = [&]() {
      projectionUnavailable = true;
      return false;
    };
    try {
      for (Slot n : {CurrentFinal, PreviousFinal}) {
        auto &src = images[n];
        if (src.projectionView) continue;
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = src.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = src.format;
        vi.components = {VK_COMPONENT_SWIZZLE_IDENTITY,
                         VK_COMPONENT_SWIZZLE_IDENTITY,
                         VK_COMPONENT_SWIZZLE_IDENTITY,
                         VK_COMPONENT_SWIZZLE_ONE};
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(c.device, &vi, nullptr, &src.projectionView) != VK_SUCCESS)
          return failure();
      }
      std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
      bindings[0] = {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1,
                     VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
      bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1,
                     VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
      VkDescriptorSetLayoutCreateInfo si{};
      si.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
      si.bindingCount = uint32_t(bindings.size());
      si.pBindings = bindings.data();
      if (vkCreateDescriptorSetLayout(c.device, &si, nullptr,
                                      &projectionSetLayout) != VK_SUCCESS)
        return failure();
      VkPipelineLayoutCreateInfo li{};
      li.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
      li.setLayoutCount = 1;
      li.pSetLayouts = &projectionSetLayout;
      if (vkCreatePipelineLayout(c.device, &li, nullptr,
                                 &projectionPipelineLayout) != VK_SUCCESS)
        return failure();
      VkShaderModuleCreateInfo sm{};
      sm.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
      sm.codeSize = asteria_fg_runtime::HudCompositeSpirvSize;
      sm.pCode = asteria_fg_runtime::HudCompositeSpirv;
      VkShaderModule module = VK_NULL_HANDLE;
      if (vkCreateShaderModule(c.device, &sm, nullptr, &module) != VK_SUCCESS)
        return failure();
      VkComputePipelineCreateInfo pi{};
      pi.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
      pi.flags = VK_PIPELINE_CREATE_DISPATCH_BASE_BIT;
      pi.layout = projectionPipelineLayout;
      pi.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
      pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
      pi.stage.module = module;
      pi.stage.pName = "main";
      const VkResult created = vkCreateComputePipelines(
          c.device, VK_NULL_HANDLE, 1, &pi, nullptr, &projectionPipeline);
      vkDestroyShaderModule(c.device, module, nullptr);
      if (created != VK_SUCCESS) return failure();
      std::array<VkDescriptorPoolSize, 2> poolSizes{{
          {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1},
          {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1}}};
      VkDescriptorPoolCreateInfo di{};
      di.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
      di.maxSets = 1;
      di.poolSizeCount = uint32_t(poolSizes.size());
      di.pPoolSizes = poolSizes.data();
      if (vkCreateDescriptorPool(c.device, &di, nullptr,
                                 &projectionDescriptorPool) != VK_SUCCESS)
        return failure();
      VkDescriptorSetAllocateInfo ai{};
      ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
      ai.descriptorPool = projectionDescriptorPool;
      ai.descriptorSetCount = 1;
      ai.pSetLayouts = &projectionSetLayout;
      if (vkAllocateDescriptorSets(c.device, &ai, &projectionDescriptorSet) != VK_SUCCESS)
        return failure();
      return true;
    } catch (...) { return failure(); }
  }

  void initialize(uint32_t w, uint32_t h, VkFormat depth, VkFormat color,
                  uint32_t providerConsumerFamily = UINT32_MAX) {
    static_assert(sizeof(Params) == 416, "FG uniform ABI");
    if (!w || !h || w > 4096 || h > 4096 || uint64_t(w) * h > 4096ull * 2160)
      throw std::runtime_error("FG extent budget");
    if ((color != VK_FORMAT_B8G8R8A8_UNORM &&
         color != VK_FORMAT_R8G8B8A8_UNORM) ||
        (depth != VK_FORMAT_D32_SFLOAT &&
         depth != VK_FORMAT_D24_UNORM_S8_UINT &&
         depth != VK_FORMAT_D32_SFLOAT_S8_UINT))
      throw std::runtime_error("FG format unsupported");
    width = w;
    height = h;
    depthFormat = depth;
    finalFormat = color;
    auto gi = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(
        GetModuleHandleW(L"vulkan-1.dll"), "vkGetInstanceProcAddr"));
    auto props = reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
        gi(c.instance, "vkGetPhysicalDeviceFormatProperties"));
    auto family =
        reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
            gi(c.instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
    uint32_t count = 0;
    family(c.physical, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    family(c.physical, &count, families.data());
    if (c.family >= count ||
        !(families[c.family].queueFlags & VK_QUEUE_COMPUTE_BIT))
      throw std::runtime_error("FG queue lacks compute");
    if (providerConsumerFamily < count &&
        (families[providerConsumerFamily].queueFlags & VK_QUEUE_COMPUTE_BIT))
      providerConsumerQueueFamily = providerConsumerFamily;
    else
      providerConsumerQueueFamily = UINT32_MAX;
    timestampBits = families[c.family].timestampValidBits;
    VkPhysicalDeviceProperties properties{};
    auto getProperties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        gi(c.instance, "vkGetPhysicalDeviceProperties"));
    getProperties(c.physical, &properties);
    timestampPeriod = properties.limits.timestampPeriod;
    if (timestampBits && timestampPeriod > 0 &&
        properties.limits.timestampComputeAndGraphics) {
      VkQueryPoolCreateInfo q{};
      q.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
      q.queryType = VK_QUERY_TYPE_TIMESTAMP;
      q.queryCount = 2;
      vkcheck(vkCreateQueryPool(c.device, &q, nullptr, &timestamps),
              "FG timestamp pool");
    }
    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.queueFamilyIndex = c.family;
    vkcheck(c.vkCreateCommandPool(c.device, &pool, nullptr, &c.pool),
            "FG pool");
    VkCommandBufferAllocateInfo commands{};
    commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commands.commandPool = c.pool;
    commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands.commandBufferCount = 1;
    vkcheck(c.vkAllocateCommandBuffers(c.device, &commands, &c.command),
            "FG command");
    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    vkcheck(c.vkCreateFence(c.device, &fence, nullptr, &c.fence), "FG fence");
    for (size_t n = 0; n < SlotCount; n++) {
      auto &i = images[n];
      const bool ds = n < CurrentUi;
      const bool hostDepth = isProviderSlot(n, 0),
                 hostMotion = isProviderSlot(n, 1),
                 hostHudless = isProviderSlot(n, 2),
                 hostUi = isProviderSlot(n, 3);
      const bool out = n == Output || n == Mask || hostDepth || hostMotion || hostUi;
      i.format =
          hostDepth ? VK_FORMAT_R32_SFLOAT
          : hostMotion ? VK_FORMAT_R32G32_SFLOAT
          : hostHudless ? color
          : hostUi ? VK_FORMAT_R8G8B8A8_UNORM
          : ds ? depth
             : (out ? VK_FORMAT_R8G8B8A8_UNORM
                    : (n >= CurrentNearBefore ? VK_FORMAT_R16G16B16A16_SFLOAT
                                              : color));
      i.aspect = ds ? (depth == VK_FORMAT_D32_SFLOAT
                           ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT)
                           : VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT |
                                                VK_IMAGE_ASPECT_STENCIL_BIT))
                    : VkImageAspectFlags(VK_IMAGE_ASPECT_COLOR_BIT);
      VkFormatProperties fp{};
      props(c.physical, i.format, &fp);
      VkFormatFeatureFlags needed =
          out ? VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT |
                    VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT
              : VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
      if ((fp.optimalTilingFeatures & needed) != needed)
        throw std::runtime_error("FG format feature missing");
      VkImageCreateInfo info{};
      info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
      info.imageType = VK_IMAGE_TYPE_2D;
      info.format = i.format;
      info.extent = {w, h, 1};
      info.mipLevels = 1;
      info.arrayLayers = 1;
      info.samples = VK_SAMPLE_COUNT_1_BIT;
      info.tiling = VK_IMAGE_TILING_OPTIMAL;
      info.usage =
          VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
          (out ? VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT
               : VK_IMAGE_USAGE_SAMPLED_BIT);
      info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
      uint32_t providerFamilies[2]{c.family, providerConsumerQueueFamily};
      if (n >= HostDepth0 && providerConcurrentSharing()) {
        info.sharingMode = VK_SHARING_MODE_CONCURRENT;
        info.queueFamilyIndexCount = 2;
        info.pQueueFamilyIndices = providerFamilies;
      }
      vkcheck(c.vkCreateImage(c.device, &info, nullptr, &i.image),
              "FG history image");
      VkMemoryRequirements r{};
      c.vkGetImageMemoryRequirements(c.device, i.image, &r);
      i.memory = c.allocate(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
      vkcheck(c.vkBindImageMemory(c.device, i.image, i.memory, 0),
              "FG history bind");
      VkImageViewCreateInfo v{};
      v.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
      v.image = i.image;
      v.viewType = VK_IMAGE_VIEW_TYPE_2D;
      v.format = i.format;
      v.subresourceRange = {ds ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT)
                               : VkImageAspectFlags(VK_IMAGE_ASPECT_COLOR_BIT),
                            0, 1, 0, 1};
      vkcheck(vkCreateImageView(c.device, &v, nullptr, &i.view),
              "FG image view");
    }
    begin();
    for (size_t n = 0; n < SlotCount; n++) {
      auto &i = images[n];
      transition(i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      VkImageSubresourceRange range{i.aspect, 0, 1, 0, 1};
      if (n < CurrentUi) {
        VkClearDepthStencilValue value{1, 0};
        vkCmdClearDepthStencilImage(c.command, i.image, i.layout, &value, 1,
                                    &range);
      } else {
        VkClearColorValue value{};
        vkCmdClearColorImage(c.command, i.image, i.layout, &value, 1, &range);
      }
      transition(i, (n == Output || n == Mask || isProviderSlot(n, 0) ||
                     isProviderSlot(n, 1) || isProviderSlot(n, 3))
                        ? VK_IMAGE_LAYOUT_GENERAL
                        : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    end();
    VkSamplerCreateInfo sam{};
    sam.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sam.magFilter = VK_FILTER_NEAREST;
    sam.minFilter = VK_FILTER_NEAREST;
    sam.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sam.addressModeU = sam.addressModeV = sam.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sam.maxLod = 0;
    vkcheck(vkCreateSampler(c.device, &sam, nullptr, &sampler), "FG sampler");
    buffer(uniform, uniformMemory, uniformMap, sizeof(Params),
           VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    static_assert(sizeof(Quality) == 32, "FG quality ABI");
    VkBufferCreateInfo qb{};
    qb.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    qualityResultOffset =
        VkDeviceSize((w + 7) / 8) * ((h + 7) / 8) * sizeof(Quality);
    qualityBytes = qualityResultOffset + sizeof(Quality);
    qb.size = qualityBytes;
    qb.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
               VK_BUFFER_USAGE_TRANSFER_DST_BIT |
               VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    vkcheck(c.vkCreateBuffer(c.device, &qb, nullptr, &qualityBuffer),
            "FG quality GPU buffer");
    VkMemoryRequirements qr{};
    c.vkGetBufferMemoryRequirements(c.device, qualityBuffer, &qr);
    qualityMemory = c.allocate(qr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkcheck(c.vkBindBufferMemory(c.device, qualityBuffer, qualityMemory, 0),
            "FG quality GPU memory");
    buffer(qualityReadback, qualityReadbackMemory, qualityMap, sizeof(Quality),
           VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    shader = createTunedGenerateShader(firstPersonFallbackStart,
                                      dynamicMaskDilation);
    std::array<VkDescriptorSetLayoutBinding, 18> bindings{};
    for (uint32_t n = 0; n < 18; n++) {
      bindings[n].binding = n;
      bindings[n].descriptorCount = 1;
      bindings[n].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
      bindings[n].descriptorType =
          (n < 8 || (n >= 11 && n < 15))
              ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
              : (n == 15  ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                 : n == 9 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                          : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
    }
    VkDescriptorSetLayoutCreateInfo sl{};
    sl.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    sl.bindingCount = uint32_t(bindings.size());
    sl.pBindings = bindings.data();
    vkcheck(vkCreateDescriptorSetLayout(c.device, &sl, nullptr, &setLayout),
            "FG set layout");
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &setLayout;
    vkcheck(vkCreatePipelineLayout(c.device, &pl, nullptr, &pipelineLayout),
            "FG pipeline layout");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.layout = pipelineLayout;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = shader;
    cp.stage.pName = "main";
#if defined(LDGF_RESIDENT_SOURCE_SHADER)
    GenerateSpecialization specialization(firstPersonFallbackStart,dynamicMaskDilation);
    cp.stage.pSpecializationInfo=&specialization.info;
#endif
    vkcheck(vkCreateComputePipelines(c.device, VK_NULL_HANDLE, 1, &cp, nullptr,
                                     &pipeline),
            "FG pipeline");
    VkShaderModuleCreateInfo qs{};
    qs.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    qs.codeSize = sizeof(frameQualitySpirv);
    qs.pCode = frameQualitySpirv;
    vkcheck(vkCreateShaderModule(c.device, &qs, nullptr, &qualityShader),
            "FG quality shader");
    cp.stage.module = qualityShader;
    cp.stage.pSpecializationInfo=nullptr;
    vkcheck(vkCreateComputePipelines(c.device, VK_NULL_HANDLE, 1, &cp, nullptr,
                                     &qualityPipeline),
            "FG quality reduction pipeline");
    std::array<VkDescriptorPoolSize, 4> sizes{
        {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 12},
         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4},
         {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
         {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}}};
    VkDescriptorPoolCreateInfo dp{};
    dp.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dp.maxSets = 1;
    dp.poolSizeCount = 4;
    dp.pPoolSizes = sizes.data();
    vkcheck(vkCreateDescriptorPool(c.device, &dp, nullptr, &descriptors),
            "FG descriptors");
    VkDescriptorSetAllocateInfo da{};
    da.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    da.descriptorPool = descriptors;
    da.descriptorSetCount = 1;
    da.pSetLayouts = &setLayout;
    vkcheck(vkAllocateDescriptorSets(c.device, &da, &set), "FG descriptor set");
  }
  bool matches(const ImageInfo &image) const {
    return image.create.extent.width == width &&
           image.create.extent.height == height &&
           image.create.samples == VK_SAMPLE_COUNT_1_BIT;
  }
  void copyInto(const ImageInfo &source, Slot slot, VkImageAspectFlags aspect,
                bool deferSubmit = false) {
    auto &dst = images[slot];
    if (!matches(source) || source.create.format != dst.format)
      throw std::runtime_error("FG history source changed");
    begin();
    transition(dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy r{};
    r.srcSubresource = {aspect, 0, 0, 1};
    r.dstSubresource = r.srcSubresource;
    r.extent = {width, height, 1};
    c.vkCmdCopyImage(c.command, source.image,
                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst.image,
                     dst.layout, 1, &r);
    transition(dst, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (!deferSubmit)
      end();
  }
  Counters takeCounters() {
    auto result = counters;
    counters = {};
    return result;
  }
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
  bool cameraHistoryAdjacent(uint64_t frame) const noexcept {
    return candidateHistory&&frame>candidatePreviousFrame&&frame-candidatePreviousFrame==1;
  }
  void noteCameraHistory(uint64_t frame,bool accepted) noexcept { candidateHistory=accepted;candidatePreviousFrame=frame; }
  bool cameraCandidateRecorded() const noexcept {return candidateRecorded;}
#endif
  void generate(const Params &params, bool deferSubmit = false,
                bool providerInputsOnly = false, uint32_t providerSlot = 0,
                bool providerSceneOnly = false, bool appendSubmission = false,
                const ldb_fpb_projection::Projection *bodyProjection = nullptr
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
                ,const ldb_camera::Matrix *cameraCandidateTransform = nullptr
#endif
                ) {
    // Uniforms, descriptors and the command pool are single-buffered. Waiting
    // here overlaps the previous export with the game's intervening CPU work,
    // while still preventing their reuse before the queue finished.
    if (!appendSubmission)
      waitPending();
    else if (!recording)
      throw std::runtime_error("FG append without recorded copy");
    activeProviderSlot = providerSlot % 3;
    std::memcpy(uniformMap, &params, sizeof(params));
    VkMappedMemoryRange range{};
    range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    range.memory = uniformMemory;
    range.size = VK_WHOLE_SIZE;
    vkcheck(vkFlushMappedMemoryRanges(c.device, 1, &range), "FG uniform flush");
    std::array<VkDescriptorImageInfo, 18> infos{};
    std::array<VkWriteDescriptorSet, 18> writes{};
    VkDescriptorBufferInfo bufferInfo{uniform, 0, sizeof(Params)};
    VkDescriptorBufferInfo qualityInfo{qualityBuffer, 0, qualityBytes};
    for (uint32_t n = 0; n < 18; n++) {
      writes[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
      writes[n].dstSet = set;
      writes[n].dstBinding = n;
      writes[n].descriptorCount = 1;
      writes[n].descriptorType =
          (n < 8 || (n >= 11 && n < 15))
              ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
              : (n == 15  ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                 : n == 9 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                          : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE);
      if (n == 9)
        writes[n].pBufferInfo = &bufferInfo;
      else if (n == 15)
        writes[n].pBufferInfo = &qualityInfo;
      else {
        uint32_t slot = n == 16 ? uint32_t(providerDepth(activeProviderSlot))
                        : n == 17 ? uint32_t(providerMotion(activeProviderSlot))
                        : n == 10 && providerInputsOnly
                            ? uint32_t(providerUi(activeProviderSlot))
                        : n >= 11 ? uint32_t(CurrentNearBefore) + n - 11
                                  : (n == 10 ? uint32_t(Mask) : n);
        infos[n] = {(n < 8 || n >= 11) ? sampler : VK_NULL_HANDLE,
                    images[slot].view, images[slot].layout};
        writes[n].pImageInfo = &infos[n];
      }
    }
    vkUpdateDescriptorSets(c.device, uint32_t(writes.size()), writes.data(), 0,
                           nullptr);
    if (!appendSubmission)
      begin();
#if defined(LDGF_RESIDENT_CAMERA_CANDIDATE)
    candidateRecorded=false;
    if(!providerInputsOnly&&cameraCandidateTransform)recordCameraCandidate(*cameraCandidateTransform);
#endif
    VkBufferMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = uniform;
    b.size = VK_WHOLE_SIZE;
    c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_HOST_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                           1, &b, 0, nullptr);
    transition(images[Output], VK_IMAGE_LAYOUT_GENERAL);
    transition(images[Mask], VK_IMAGE_LAYOUT_GENERAL);
    transition(images[providerDepth(activeProviderSlot)], VK_IMAGE_LAYOUT_GENERAL);
    transition(images[providerMotion(activeProviderSlot)], VK_IMAGE_LAYOUT_GENERAL);
    transition(images[providerUi(activeProviderSlot)], VK_IMAGE_LAYOUT_GENERAL);
    vkCmdBindPipeline(c.command, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(c.command, VK_PIPELINE_BIND_POINT_COMPUTE,
                            pipelineLayout, 0, 1, &set, 0, nullptr);
    if (timestamps) {
      vkCmdResetQueryPool(c.command, timestamps, 0, 2);
      vkCmdWriteTimestamp(c.command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                          timestamps, 0);
    }
    vkCmdFillBuffer(c.command, qualityBuffer, 0, qualityBytes, 0);
    VkBufferMemoryBarrier clear{};
    clear.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    clear.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    clear.dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    clear.srcQueueFamilyIndex = clear.dstQueueFamilyIndex =
        VK_QUEUE_FAMILY_IGNORED;
    clear.buffer = qualityBuffer;
    clear.size = qualityBytes;
    c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                           1, &clear, 0, nullptr);
    vkCmdDispatch(c.command, (width + 7) / 8, (height + 7) / 8, 1);
    // Paint projected body regions into the already-classified RGBA overlay.
    // Reuse the tested HUD compositor Shader: its sampled input view forces
    // alpha to ONE, and it writes vec4(exactCurrent.rgb, 1.0). This avoids the
    // undefined D3D9 backbuffer-alpha prerequisite of a raw Vulkan blit.
    if (providerInputsOnly && bodyProjection && bodyProjection->count &&
        canOverlayProjectedBody()) {
      auto &src = images[CurrentFinal];
      auto &dst = images[providerUi(activeProviderSlot)];
      std::array<VkDescriptorImageInfo, 2> ii{};
      ii[0] = {VK_NULL_HANDLE, src.projectionView,
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
      ii[1] = {VK_NULL_HANDLE, dst.view, VK_IMAGE_LAYOUT_GENERAL};
      std::array<VkWriteDescriptorSet, 2> writes{};
      for (uint32_t i = 0; i < 2; ++i) {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = projectionDescriptorSet;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType =
            i == 0 ? VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE
                   : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[i].pImageInfo = &ii[i];
      }
      vkUpdateDescriptorSets(c.device, uint32_t(writes.size()), writes.data(),
                             0, nullptr);
      VkImageMemoryBarrier sync{};
      sync.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
      sync.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      sync.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
      sync.oldLayout = sync.newLayout = VK_IMAGE_LAYOUT_GENERAL;
      sync.srcQueueFamilyIndex = sync.dstQueueFamilyIndex =
          VK_QUEUE_FAMILY_IGNORED;
      sync.image = dst.image;
      sync.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdBindPipeline(c.command, VK_PIPELINE_BIND_POINT_COMPUTE,
                        projectionPipeline);
      vkCmdBindDescriptorSets(c.command, VK_PIPELINE_BIND_POINT_COMPUTE,
                              projectionPipelineLayout, 0, 1,
                              &projectionDescriptorSet, 0, nullptr);
      for (uint32_t n = 0; n < bodyProjection->count; ++n) {
        const auto &r = bodyProjection->regions[n];
        if (!r.valid()) continue;
        // DispatchBase uses global workgroup IDs, so rounded regions add
        // at most seven pixels of intentional conservative edge protection.
        const uint32_t x = uint32_t(r.left) / 8u;
        const uint32_t y = uint32_t(r.top) / 8u;
        const uint32_t xEnd = (uint32_t(r.right) + 7u) / 8u;
        const uint32_t yEnd = (uint32_t(r.bottom) + 7u) / 8u;
        if (xEnd <= x || yEnd <= y) continue;
        // Also synchronizes partially overlapping torso/leg dispatches.
        c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0,
                             nullptr, 0, nullptr, 1, &sync);
        vkCmdDispatchBase(c.command, x, y, 0, xEnd - x, yEnd - y, 1);
      }
    }
    transition(images[providerUi(activeProviderSlot)],
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition(images[providerDepth(activeProviderSlot)], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition(images[providerMotion(activeProviderSlot)], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    // The HUD-less image must keep the swapchain format (often BGRA), which
    // cannot be written through the shader's rgba8 storage binding. Copy the
    // exact pre-UI snapshot into the leased slot on the same submission.
    if (!providerSceneOnly) {
      auto &hudless = images[providerHudless(activeProviderSlot)];
      auto &hudSource = images[(params.flags[2] & 2u) ? CurrentUi : CurrentFinal];
      const auto sourceLayout = hudSource.layout;
      transition(hudSource, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      transition(hudless, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      VkImageCopy hudCopy{};
      hudCopy.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      hudCopy.dstSubresource = hudCopy.srcSubresource;
      hudCopy.extent = {width, height, 1};
      c.vkCmdCopyImage(c.command, hudSource.image, hudSource.layout,
                       hudless.image, hudless.layout, 1, &hudCopy);
      transition(hudSource, sourceLayout);
      transition(hudless, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    if (timestamps) {
      vkCmdWriteTimestamp(c.command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                          timestamps, 1);
      queryPending = true;
    }
    if (providerInputsOnly) {
      cachedQuality = {};
      if (!deferSubmit)
        end(!providerInputsOnly);
      return;
    }
    clear.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    clear.dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                           1, &clear, 0, nullptr);
    vkCmdBindPipeline(c.command, VK_PIPELINE_BIND_POINT_COMPUTE,
                      qualityPipeline);
    vkCmdDispatch(c.command, 1, 1, 1);
    clear.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    clear.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                           VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1,
                           &clear, 0, nullptr);
    VkBufferCopy copy{qualityResultOffset, 0, sizeof(Quality)};
    vkCmdCopyBuffer(c.command, qualityBuffer, qualityReadback, 1, &copy);
    clear.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    clear.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    clear.buffer = qualityReadback;
    clear.size = sizeof(Quality);
    c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &clear,
                           0, nullptr);
    if (!deferSubmit)
      end(!providerInputsOnly);
  }

  struct ProviderImages {
    uintptr_t device = 0, queue = 0;
    uintptr_t depth = 0;
    uintptr_t motion = 0, hudless = 0, ui = 0;
    uint32_t depthFormat = 0, motionFormat = 0, hudlessFormat = 0,
             uiFormat = 0;
    uint32_t depthLayout = 0, motionLayout = 0, hudlessLayout = 0,
             uiLayout = 0;
  };
  ProviderImages providerImages(uint32_t slot) const {
    const auto &depth = images[providerDepth(slot)];
    const auto &motion = images[providerMotion(slot)];
    const auto &hudless = images[providerHudless(slot)];
    const auto &ui = images[providerUi(slot)];
    return {reinterpret_cast<uintptr_t>(c.device),
            reinterpret_cast<uintptr_t>(c.queue),
            reinterpret_cast<uintptr_t>(depth.image),
            reinterpret_cast<uintptr_t>(motion.image),
            reinterpret_cast<uintptr_t>(hudless.image),
            reinterpret_cast<uintptr_t>(ui.image),
            uint32_t(depth.format), uint32_t(motion.format),
            uint32_t(hudless.format), uint32_t(ui.format),
            uint32_t(depth.layout), uint32_t(motion.layout),
            uint32_t(hudless.layout), uint32_t(ui.layout)};
  }
  static bool wantsFsr() {
    wchar_t value[16]{};
    return GetEnvironmentVariableW(L"LDB_FG_BACKEND", value, 16) == 3 &&
           std::wstring(value) == L"fsr";
  }
  int generateFsr(const ldb_camera::Matrix &current,
                  const ldb_camera::Matrix &previous, uint64_t frame,
                  double frameTimeMs, bool hasUi, bool preflight = true,
                  bool previousNear = false) {
    if (recording)
      end();
    if (preflight && readQuality().reject(uint64_t(width) * height, true))
      return 2;
    if (!fsr) {
      auto loaded = std::make_unique<FsrLibrary>();
      HMODULE dxvk{};
      auto address = (*reinterpret_cast<void ***>(c.interop))[0];
      if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                  GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(address), &dxvk))
        throw std::runtime_error("FSR DXVK module unavailable");
      using Features = uint32_t(__stdcall *)(IDirect3DDevice9 *);
      auto features = reinterpret_cast<Features>(
          GetProcAddress(dxvk, "LdbFsrDeviceFeatures"));
      Com<IDirect3DDevice9> device;
      hr(c.interop->QueryInterface(__uuidof(IDirect3DDevice9),
                                   reinterpret_cast<void **>(device.put())),
         "FSR real D3D9 device");
      if (!features || features(device.get()) != 15u)
        throw std::runtime_error(
            "FSR requires packaged DXVK with enabled storage-image features");
      std::wstring executable(32768, L'\0');
      DWORD count = GetModuleFileNameW(nullptr, executable.data(),
                                       DWORD(executable.size()));
      if (!count || count >= executable.size())
        throw std::runtime_error("FSR executable path");
      executable.resize(count);
      auto path = std::filesystem::path(executable).parent_path() /
                  L"LDBFsrBackend64.dll";
      loaded->module = LoadLibraryExW(path.c_str(), nullptr,
                                      LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                          LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
      if (!loaded->module)
        throw std::runtime_error(
            "FSR backend DLL missing or dependencies unavailable");
      auto get = reinterpret_cast<LdbFsrGetApi>(
          GetProcAddress(loaded->module, "LdbFsrGetInterface"));
      loaded->api = get ? get(LDB_FSR_API_VERSION) : nullptr;
      if (!loaded->api || loaded->api->version != LDB_FSR_API_VERSION ||
          loaded->api->size != sizeof(LdbFsrApi))
        throw std::runtime_error("FSR backend ABI mismatch");
      char message[512]{};
      if (loaded->api->create(c.device, c.physical, width, height,
                              &loaded->context, message, sizeof(message)) < 0)
        throw std::runtime_error(std::string("FSR create: ") + message);
      fsr = std::move(loaded);
    }
    LdbFsrFrame f;
    f.width = width;
    f.height = height;
    f.flags = (hasUi ? 1u : 0u) | (previousNear ? 4u : 0u);
    f.frame = frame;
    f.depthFormat = depthFormat;
    f.finalFormat = finalFormat;
    f.frameTimeMs = std::isfinite(frameTimeMs) && frameTimeMs > 0
                        ? float(frameTimeMs)
                        : 16.6667f;
    ldb_camera::Matrix transform{};
    if (!ldb_camera::transform(previous, current, transform))
      throw std::runtime_error("FSR camera transform");
    std::copy(transform.begin(), transform.end(), f.currentToPrevious);
    std::copy(current.begin(), current.end(), f.viewProjection);
    const Slot slots[]{CurrentDepth,  PreviousDepth,      CurrentFinal,
                       PreviousFinal, CurrentUi,          Mask,
                       Output,        PreviousNearBefore, PreviousNearAfter};
    for (size_t n = 0; n < 9; ++n)
      f.images[n] = images[slots[n]].image;
    begin();
    char message[512]{};
    int result = fsr->api->dispatch(fsr->context, c.command, &f, message,
                                    sizeof(message));
    if (result < 0)
      throw std::runtime_error(std::string("FSR dispatch: ") + message);
    end();
    return result;
  }
  LdbFgFrameInputsV1 presenterInputs(
      const ldb_camera::Matrix &current,
      const ldb_camera::Matrix &previous, uint64_t frame,
      uint64_t generation, double frameTimeMs, bool hasUi,
      bool reset) const {
    LdbFgFrameInputsV1 input;
    input.flags = LDB_FG_INPUT_COLOR | LDB_FG_INPUT_DEPTH |
                  LDB_FG_INPUT_CAMERA_MOTION |
                  (hasUi ? LDB_FG_INPUT_HUDLESS : 0u) |
                  (reset ? LDB_FG_INPUT_RESET : 0u);
    input.width = width;
    input.height = height;
    input.colorFormat = uint32_t(finalFormat);
    input.depthFormat = uint32_t(depthFormat);
    input.ticket.generation = generation;
    input.ticket.frameId = frame;
    input.color = reinterpret_cast<uintptr_t>(images[CurrentFinal].image);
    input.depth = reinterpret_cast<uintptr_t>(images[CurrentDepth].image);
    input.hudless = hasUi
                        ? reinterpret_cast<uintptr_t>(images[CurrentUi].image)
                        : 0;
    input.colorLayout = uint32_t(images[CurrentFinal].layout);
    input.depthLayout = uint32_t(images[CurrentDepth].layout);
    input.hudlessLayout =
        hasUi ? uint32_t(images[CurrentUi].layout) : 0;
    input.frameTimeMs =
        std::isfinite(frameTimeMs) && frameTimeMs > 0
            ? float(frameTimeMs)
            : 16.6667f;
    std::copy(current.begin(), current.end(), input.currentViewProjection);
    std::copy(previous.begin(), previous.end(),
              input.previousViewProjection);
    ldb_fsr::Camera camera;
    if (!ldb_fsr::cameraFromViewProjection(current, .0254f, camera))
      throw std::runtime_error("FG presenter camera unsupported");
    input.cameraNear = camera.nearPlane;
    input.cameraFar = camera.farPlane;
    input.cameraVerticalFov = camera.verticalFov;
    input.metersPerUnit = camera.metersPerUnit;
    std::copy(camera.position.begin(), camera.position.end(),
              input.cameraPosition);
    std::copy(camera.up.begin(), camera.up.end(), input.cameraUp);
    std::copy(camera.right.begin(), camera.right.end(), input.cameraRight);
    std::copy(camera.forward.begin(), camera.forward.end(),
              input.cameraForward);
    return input;
  }
  Quality readQuality() {
    if (recording || c.pending)
      throw std::runtime_error("FG quality read before completion");
    VkMappedMemoryRange range{};
    range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    range.memory = qualityReadbackMemory;
    range.size = VK_WHOLE_SIZE;
    vkcheck(c.vkInvalidateMappedMemoryRanges(c.device, 1, &range),
            "FG quality invalidate");
    Quality q{};
    std::memcpy(&q, qualityMap, sizeof(q));
    return q;
  }
  Quality lastCompletedQuality() const { return cachedQuality; }
  void writeBack(const ImageInfo &destination, Slot source) {
    if (!matches(destination) || (destination.create.format != finalFormat) ||
        !(destination.create.usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
      throw std::runtime_error("FG writable backbuffer changed");
    auto &image = images[source];
    VkImageLayout original = image.layout;
    begin();
    transition(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkImageCopy r{};
    r.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    r.dstSubresource = r.srcSubresource;
    r.extent = {width, height, 1};
    c.vkCmdCopyImage(c.command, image.image, image.layout, destination.image,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
    transition(image, original);
    end();
  }
  void advance() {
    std::swap(images[CurrentDepth], images[PreviousDepth]);
    std::swap(images[CurrentNear], images[PreviousNear]);
    std::swap(images[CurrentUi], images[PreviousUi]);
    std::swap(images[CurrentFinal], images[PreviousFinal]);
    std::swap(images[CurrentNearBefore], images[PreviousNearBefore]);
    std::swap(images[CurrentNearAfter], images[PreviousNearAfter]);
  }
  void save(Slot slot, const std::filesystem::path &path, uint32_t stride = 3) {
    if (!readback)
      buffer(readback, readbackMemory, readbackMap,
             VkDeviceSize(width) * height * 4,
             VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    auto &image = images[slot];
    VkImageLayout original = image.layout;
    begin();
    transition(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    r.imageExtent = {width, height, 1};
    c.vkCmdCopyImageToBuffer(c.command, image.image, image.layout, readback, 1,
                             &r);
    transition(image, original);
    VkBufferMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = readback;
    b.size = VK_WHOLE_SIZE;
    c.vkCmdPipelineBarrier(c.command, VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &b, 0,
                           nullptr);
    end();
    VkMappedMemoryRange range{};
    range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    range.memory = readbackMemory;
    range.size = VK_WHOLE_SIZE;
    vkcheck(c.vkInvalidateMappedMemoryRanges(c.device, 1, &range),
            "FG debug invalidate");
    uint32_t w = (width + stride - 1) / stride,
             h = (height + stride - 1) / stride;
    std::ofstream out(path, std::ios::binary);
    out << "P6\n" << w << ' ' << h << "\n255\n";
    const bool bgra = slot != Mask && finalFormat == VK_FORMAT_B8G8R8A8_UNORM;
    const auto *bytes = static_cast<const uint8_t *>(readbackMap);
    for (uint32_t y = 0; y < h; y++)
      for (uint32_t x = 0; x < w; x++) {
        size_t i =
            (size_t(std::min(y * stride + stride / 2, height - 1)) * width +
             std::min(x * stride + stride / 2, width - 1)) *
            4;
        char rgb[3] = {char(bytes[i + (bgra ? 2 : 0)]), char(bytes[i + 1]),
                       char(bytes[i + (bgra ? 0 : 2)])};
        out.write(rgb, 3);
      }
    out.close();
    if (!out)
      throw std::runtime_error("FG debug write failed");
  }
  std::string deviceName() const { return c.physicalProperties.deviceName; }
};
} // namespace dxvk_capture
