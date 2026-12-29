// SPDX-License-Identifier: MIT
// Execute the SAME 8x8 F7 camera-input compute shader used by the x64
// Host on real Vulkan: six adjacent private depth pairs, three resident
// converters, nine output image owners, six GPU fences. This test is
// synthetic D32 or D24S8 rather than borrowed game DXVK D24/HDR scene content.
#define LDGF_C27_TEST_COPY_FENCE 1
#include "semantic_vulkan_fixture.h"
#ifdef LDGF_C42_TEST
#include "host_extension/c50_dual.h"
#include "host_extension/c50_middle.h"
#include "host_extension/c50_hud.h"
#endif
#include "host_extension/fsr_f7_camera_push_contract.h"
#include "host_extension/fsr_f7_stream_converter.h"
#include "host_extension/fsr_c03_native_ready_transaction.h"
#include "host_extension/fsr_asteria_source_handoff.h"
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <vector>
#ifdef LDGF_C27_D24
constexpr auto fixtureFormat=VK_FORMAT_D24_UNORM_S8_UINT;
constexpr VkImageAspectFlags fixtureAspects=VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT;
#else
constexpr auto fixtureFormat=VK_FORMAT_D32_SFLOAT;
constexpr VkImageAspectFlags fixtureAspects=VK_IMAGE_ASPECT_DEPTH_BIT;
#endif

namespace {
struct Depth {
 VkImage image{};VkDeviceMemory memory{};
};
Depth makeDepth(Driver& d,VkFormat format=fixtureFormat){
 Depth result{};
 VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;
 ci.extent={W,H,1};ci.mipLevels=ci.arrayLayers=1;
 ci.samples=VK_SAMPLE_COUNT_1_BIT;
 ci.tiling=VK_IMAGE_TILING_OPTIMAL;
 ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
 if(format!=fixtureFormat)ci.usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
 const uint32_t families[]{d.family,d.readerFamily};
 if(format!=fixtureFormat&&d.family!=d.readerFamily){
  ci.sharingMode=VK_SHARING_MODE_CONCURRENT;ci.queueFamilyIndexCount=2;ci.pQueueFamilyIndices=families;
 }
 vkcheck(vkCreateImage(d.device,&ci,nullptr,&result.image),"depth create");
 VkMemoryRequirements requirements{};
 vkGetImageMemoryRequirements(d.device,result.image,&requirements);
 VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
 ai.allocationSize=requirements.size;
 ai.memoryTypeIndex=d.memory(requirements.memoryTypeBits,
                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
 vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&result.memory),"depth alloc");
 vkcheck(vkBindImageMemory(d.device,result.image,result.memory,0),"depth bind");
 return result;
}
void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout from,
             VkImageLayout to,VkAccessFlags oldAccess,VkAccessFlags newAccess,
             VkImageAspectFlags aspect,VkPipelineStageFlags earlier,
             VkPipelineStageFlags later){
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=from;b.newLayout=to;
 b.srcAccessMask=oldAccess;b.dstAccessMask=newAccess;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={aspect,0,1,0,1};
 vkCmdPipelineBarrier(cmd,earlier,later,0,0,nullptr,0,nullptr,1,&b);
}
#ifdef LDGF_C42_TEST
#include "../tests/c48_vulkan.h"
#endif
std::vector<uint32_t> spv(const char* path){
 std::ifstream file(path,std::ios::binary|std::ios::ate);
 if(!file)throw std::runtime_error("stream smoke shader not found");
 const auto n=file.tellg();
 if(n<20||n>1000000||n%4)throw std::runtime_error("bad SPIR-V shader");
 std::vector<uint32_t> words(static_cast<size_t>(n)/4);
 file.seekg(0);file.read(reinterpret_cast<char*>(words.data()),n);
 if(!file||words[0]!=0x07230203)throw std::runtime_error("not SPIR-V");
 return words;
}
// These are injected MOCK Asteria exports; they neither install a Layer
// nor dispatch FidelityFX or game Present. GPU copying below is real Vulkan.
struct MockAsteria {
 ldgf_asteria_v2::Ticket current{};
 std::uint64_t expectedGraphics=0,expectedInterpolation=0;
 std::uint32_t sourceSubmits=0,readyArms=0,queries=0,exactQueries=0;
 std::uint32_t nativeFamily=UINT32_MAX,readerFamily=UINT32_MAX;
 bool failExactQuery=false;
} mockLayer;
int32_t mockRegister(const ldgf_asteria_v2::Registration* config,
                     std::uint64_t* out){
 if(!config||config->size!=16u||config->version!=1u||!out)return -1;
 *out=99u;return ldgf_asteria_v2::Ok;
}
int32_t mockUnregister(std::uint64_t registration){
 return registration==99u?ldgf_asteria_v2::Ok:-1;
}
int32_t mockQuery(std::uint64_t registration,std::uint64_t device,
                  std::uint64_t swapchain,ldgf_asteria_v2::Ticket* ticket){
 ++mockLayer.queries;
 if(!ticket||registration!=99u||device!=mockLayer.current.device||
    swapchain!=mockLayer.current.swapchain)return -1;
 *ticket=mockLayer.current;return ldgf_asteria_v2::Ok;
}
int32_t mockSubmit(const ldgf_asteria_v2::Submission* s){
 if(!s||mockLayer.sourceSubmits||
    !ldgf_asteria_v2::validateSubmission(*s)||
    !ldgf_c03_exact_ticket::equalIdentity(s->ticket,mockLayer.current)||
    !(s->flags&ldgf_asteria_v2::GpuOrdered)||
    (s->flags&ldgf_asteria_v2::GpuCompleted)||mockLayer.readyArms)
   return -2;
 ++mockLayer.sourceSubmits;
 s->retain(s->leaseContext);
 return ldgf_asteria_v2::Ok;
}
#if defined(_WIN32)
#define LDGF_TEST_LAYER_CALL __stdcall
#else
#define LDGF_TEST_LAYER_CALL
#endif
int32_t LDGF_TEST_LAYER_CALL mockExactConsumer(
     ldgf_asteria_v2::ConsumerExact* c){
 ++mockLayer.exactQueries;
 if(!c||c->size!=sizeof(*c)||c->version!=2u||
    mockLayer.failExactQuery||
    !ldgf_c03_exact_ticket::equalIdentity(c->ticket,mockLayer.current))
   return -4;
 c->graphicsFamily=mockLayer.nativeFamily;
 c->asyncComputeFamily=mockLayer.readerFamily;
 c->flags=ldgf_c03_consumer_family::AsyncEnabled;c->reserved=0u;
 return ldgf_asteria_v2::Ok;
}
int32_t LDGF_TEST_LAYER_CALL mockArm(const ldgf_asteria_v2::ReadyWaits* r){
 if(!r||r->size!=sizeof(*r)||r->version!=1u||r->flags||
    r->reserved||mockLayer.sourceSubmits!=1u||mockLayer.readyArms||
    !ldgf_c03_exact_ticket::equalIdentity(r->ticket,mockLayer.current)||
    r->graphicsReadySemaphore!=mockLayer.expectedGraphics||
    r->interpolationReadySemaphore!=mockLayer.expectedInterpolation)
   return -3;
 ++mockLayer.readyArms;
 return ldgf_asteria_v2::Ok;
}
#undef LDGF_TEST_LAYER_CALL
}
int main(int argc,char** argv){
 try{
  if(argc<2)throw std::runtime_error("supply camera SPIR-V shader file");
  const bool lateRelease=argc==3&&std::strcmp(argv[2],"--late-release")==0;
  W=128;H=96;Driver d(true,true,-1,false,true);
#ifdef LDGF_C42_TEST
  // Real synthetic scene and overlay images exist before the first source submission.
  Tiles48 direct(d,false,true);
  Buffer sceneRead(d,W*H*4),uiRead(d,W*H*4);
#endif
  std::array<Depth,7> sources{};
  d.begin();
  for(uint32_t i=0;i<sources.size();++i){
   sources[i]=makeDepth(d);
   const VkImage image=sources[i].image;
   barrier(d.cmd,image,VK_IMAGE_LAYOUT_UNDEFINED,
     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,VK_ACCESS_TRANSFER_WRITE_BIT,
     fixtureAspects,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT);
   VkClearDepthStencilValue clear{};
   clear.depth=0.3f+float(i/2)*0.05f;
#ifdef LDGF_C27_D24
   if(i==0)clear.depth=0.613f; // match the first queued current frame
#endif
   VkImageSubresourceRange range{fixtureAspects,0,1,0,1};
   vkCmdClearDepthStencilImage(d.cmd,image,
      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&clear,1,&range);
   barrier(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,
     VK_ACCESS_SHADER_READ_BIT,fixtureAspects,
     VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }
  d.submit(); // source images are now independent, GPU-fenced Snapshots
  using namespace ldgf_f7_stream_convert;
  const auto words=spv(argv[1]);
  VkPhysicalDeviceMemoryProperties props{};
  vkGetPhysicalDeviceMemoryProperties(d.physical,&props);
#ifdef LDGF_C42_TEST
  c49::Grid earlyGrid;
  const auto gridCode=spv("build/asteria-lease/c42.spv");
  earlyGrid.init(d.device,d.queue,d.family,vkGetDeviceProcAddr,props,gridCode.data(),gridCode.size()*4);
  float projection50[6][16]{};
  c50::Dual dual;
  dual.late.init(d.device,d.reader,d.readerFamily,vkGetDeviceProcAddr,props,gridCode.data(),gridCode.size()*4);
  dual.init(vkGetDeviceProcAddr);
  auto scheduleGrid=[&](VkImage z,VkImage mv,const Tiles48& src){
   auto c=src.colors();
   dual.depth=z;dual.motion=mv;dual.colors=c;dual.width=W;dual.height=H;
   auto run=[&](c42::Colors color){return earlyGrid.enqueue(d.queue,z,mv,W,H,color,nullptr,nullptr,nullptr,{},dual.ready);};
   auto alias=c;alias.pre=mv;
   if(run(alias)||earlyGrid.enqueue({},z,mv,W,H,c,nullptr,nullptr,nullptr)||
      !run(c)||run(c))throw std::runtime_error("C49 order/alias");
  };
  auto collectGrid=[&](const Tiles48& src){
   const auto& tiles=earlyGrid.tiles;
   if(dual.finish(earlyGrid,src.ref)||!dual.submit(earlyGrid,nullptr,nullptr,nullptr))
    throw std::runtime_error("C50 premature completion or second-reader submit");
   vkcheck(vkWaitForFences(d.device,1,&dual.late.fence,VK_TRUE,5000000000ull),"test-only late fence");
   if(!dual.finish(earlyGrid,src.ref)||dual.badColor||dual.badMotion||dual.badZ||
      dual.late.tiles.depth.valid!=576||dual.late.tiles.different||dual.late.tiles.sampled!=576||
      dual.finish(earlyGrid,src.ref))throw std::runtime_error("C50 dual mismatch or repeated retirement");
   std::cout<<"C50_PAIR_PASS pixels=576 signal=1 wait=1 last_read=1 cross_family="<<(d.family!=d.readerFamily)<<" sdk=0\n";
   if(tiles.sampled!=576||tiles.depth.valid!=576||
      tiles.different||tiles.invalid||earlyGrid.collect(src.ref))throw std::runtime_error("C49 grid mismatch");
   std::cout<<"C49_GRID_PASS pixels=576 four_images=1 binary_consumed=0 synthetic=1 submit_layer=0\n";
  };
#endif
  Source sample{};
  sample.device=d.device;sample.physical=d.physical;sample.queue=d.queue;
  sample.family=d.family;sample.width=W;sample.height=H;
  sample.format=fixtureFormat;
  sample.oldLayout=sample.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  sample.generation=2;sample.epoch=7;
  sample.priorCopyFenced=sample.currentCopyFenced=true;
  sample.priorReturnFenced=sample.currentReturnFenced=true;
  sample.priorPresented=sample.currentPresented=true;
  sample.oldDepth=sources[0].image;sample.newDepth=sources[1].image;
  sample.oldSerial=1;sample.newSerial=2;
  // An actual valid native VkImage queue-sharing plan is mandatory
  // before the real converter can allocate independently owned
  // R32F/RG32F Asteria clone images. No device-first fake Layer query.
  std::uint32_t familyCount=0;
  vkGetPhysicalDeviceQueueFamilyProperties(d.physical,&familyCount,nullptr);
  ldgf_c03_consumer_family::Observation consumer{};
  consumer.size=ldgf_c03_consumer_family::ConsumerAbiBytes;
  consumer.version=ldgf_c03_consumer_family::ConsumerVersion;
  consumer.device=std::uint64_t(
     reinterpret_cast<std::uintptr_t>(d.device));
  consumer.graphics=d.family;consumer.asyncCompute=d.readerFamily;
  consumer.flags=ldgf_c03_consumer_family::AsyncEnabled;
  consumer.queried=true;
  const auto clonePlan=ldgf_c03_queue_sharing::derive(
    consumer,consumer.device,d.family,familyCount);
  if(!clonePlan.valid())throw std::runtime_error("real clone queue plan invalid");
  // A synthetic Layer uses correct ABI identity but never consumes real
  // SDK input. Only real Vulkan queue submissions/readback are executed.
  mockLayer.nativeFamily=d.family;mockLayer.readerFamily=d.readerFamily;
  mockLayer.current.registration=99;
  mockLayer.current.device=consumer.device;
  mockLayer.current.swapchain=0xA001u;
  mockLayer.current.generation=33u;
  mockLayer.current.frame=812u;
  mockLayer.current.width=W;mockLayer.current.height=H;
  mockLayer.current.imageIndex=1u;mockLayer.current.acquireId=615u;
  ldgf_asteria_v2::Provider mockProvider({
    mockRegister,mockUnregister,mockQuery,mockSubmit});
  if(!mockProvider.registerProvider(consumer.device,
                                   mockLayer.current.swapchain))
   throw std::runtime_error("native mock Layer registration missing");
  Converter stream;
  stream.init(sample,Ops::load(d.device,vkGetDeviceProcAddr),
             props,words.data(),words.size());
  const size_t depthBytes=size_t(W)*H*4u;
  const size_t motionBytes=size_t(W)*H*8u;
  Buffer depthRead(d,depthBytes*3),motionRead(d,motionBytes*3);
  Buffer finalDepth(d,depthBytes),finalMotion(d,motionBytes);
  uint32_t accepted=0,retired=0,motionChecks=0,depthOk=0;
  uint32_t earlyPrivatePairs=0,orderedWithoutCpuWait=0;
  uint32_t actualEarlyCloneQueued=0,earlyLeaseTransferred=0;
  uint32_t finalGpuReadsCompleted=0;
  // Synthetic callback owner; never claims native Layer acceptance.
  ldgf_asteria_v2::CallbackLease earlyReceipt{};
  earlyReceipt.outstanding=std::make_shared<std::atomic<uint32_t>>(0);
  earlyReceipt.violations=std::make_shared<std::atomic<uint32_t>>(0);
  VkFence queuedCopyFence=VK_NULL_HANDLE,queuedReturnFence=VK_NULL_HANDLE;
  for(uint32_t batch=0;batch<2;++batch){
   std::array<uint32_t,3> slots{};
   std::array<Source,3> submittedSources{};
   for(uint32_t i=0;i<3;++i){
    const uint32_t frame=batch*3u+i;
    sample.oldDepth=sources[frame].image;
    sample.newDepth=sources[frame+1u].image;
    sample.oldSerial=frame+1u;sample.newSerial=frame+2u;
    // Frame 0: enqueue a NEW source-depth GPU write and an independent
    // return-marker submission on the same queue. Do NOT wait/poll
    // either fence before the private converter's native VkQueueSubmit.
    const bool earlyPrivate=frame==0;
    if(earlyPrivate){
     d.begin();
     barrier(d.cmd,sources[1].image,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
        fixtureAspects,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT);
     VkClearDepthStencilValue value{};value.depth=0.613f;
     VkImageSubresourceRange range{fixtureAspects,0,1,0,1};
     vkCmdClearDepthStencilImage(d.cmd,sources[1].image,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&value,1,&range);
     barrier(d.cmd,sources[1].image,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
        fixtureAspects,VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
     vkcheck(vkEndCommandBuffer(d.cmd),"end queued private copy");
     VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
     vkcheck(vkCreateFence(d.device,&fi,nullptr,&queuedCopyFence),
             "make copy fence");
     vkcheck(vkCreateFence(d.device,&fi,nullptr,&queuedReturnFence),
             "make return marker fence");
     VkSubmitInfo copy{VK_STRUCTURE_TYPE_SUBMIT_INFO};
     copy.commandBufferCount=1;copy.pCommandBuffers=&d.cmd;
     vkcheck(vkQueueSubmit(d.queue,1,&copy,queuedCopyFence),
             "queue source copy without waiting");
     VkSubmitInfo marker{VK_STRUCTURE_TYPE_SUBMIT_INFO};
     vkcheck(vkQueueSubmit(d.queue,1,&marker,queuedReturnFence),
             "queue source return marker without waiting");
     ++orderedWithoutCpuWait;
    }
    sample.currentPresented=frame>1;
    sample.currentPrePresentQualified=frame<=1;
    sample.currentGpuOrderedQueued=earlyPrivate;
    sample.currentCopyFenced=sample.currentReturnFenced=!earlyPrivate;
    if(earlyPrivate){
     if(!sample.valid())throw std::runtime_error("queued source refused");
     Source invalid=sample;
     invalid.currentGpuOrderedQueued=false;
     if(invalid.valid())throw std::runtime_error("unqualified queued source");
     invalid=sample;invalid.currentPresented=true;
     if(invalid.valid())throw std::runtime_error("ambiguous present-state");
     ++earlyPrivatePairs;
    }
    // P maps Z to 1-1/Z. Translate the camera by a fixed distance per frame.
    using namespace ldgf_f7_camera_push;
    auto makeCamera=[&](uint64_t serial,bool presented){
     ldgf_f7_camera_push::Frame f{};
     f.generation=sample.generation;f.epoch=sample.epoch;f.serial=serial;
     f.presented=presented;f.cameraCandidate=true;
     const float x=-8.f*float(serial)/W,y=4.f*float(serial)/H;
     f.worldToView={1,0,0,x, 0,1,0,y, 0,0,1,0, 0,0,0,1};
     f.worldToScreen={1,0,0,x, 0,1,0,y, 0,0,1,-1, 0,0,1,0};
     return f;
    };
    auto prevCam=makeCamera(sample.oldSerial,sample.priorPresented);
    auto curCam=makeCamera(sample.newSerial,sample.currentPresented);
    Push push{};
    auto bad=curCam;
    bad.worldToView[0]=bad.worldToScreen[0]=2.f;
    if(prepare(prevCam,bad,push.rows,frame<=1))throw std::runtime_error("scaled view");
    bad=curCam;bad.worldToView[1]=bad.worldToScreen[1]=.125f;
    if(prepare(prevCam,bad,push.rows,frame<=1))throw std::runtime_error("sheared view");
    if(earlyPrivate&&prepare(prevCam,curCam,push.rows))throw std::runtime_error("early unqualified");
    if(frame==5)curCam.cameraCandidate=false;
    push.flags[0]=prepare(prevCam,curCam,push.rows,frame<=1)?1u:0u;
#ifdef LDGF_C42_TEST
    std::memcpy(projection50[frame],push.rows,sizeof(push.rows));
#endif
    if(push.flags[0]!=unsigned(frame!=5))throw std::runtime_error("camera eligibility");
    submittedSources[i]=sample;
    auto result=stream.submit(sample,push,nullptr,nullptr,nullptr,slots[i]);
    if(result!=Result::Submitted)throw std::runtime_error("stream submit refused");
    ++accepted;
    if(frame==1){
     // Already-fenced source, still inside BeforePresent. Never arm a Layer.
     auto wrong=sample;
     wrong.currentCopyFenced=wrong.currentReturnFenced=false;
     wrong.currentGpuOrderedQueued=true;
     if(!wrong.valid()||stream.startCloneQueued(slots[i],wrong,clonePlan,nullptr,nullptr,nullptr))
      throw std::runtime_error("wrong source fence mode");
     wrong=sample;wrong.currentReturnFenced=false;
     if(wrong.valid()||!stream.startCloneQueued(slots[i],sample,clonePlan,nullptr,nullptr,nullptr))
      throw std::runtime_error("private fenced clone missing");
     VkImage z{},mv{};VkSemaphore graphics{},asyncReady{};
     if(!stream.queuedCloneHandles(slots[i],sample,z,mv,graphics,asyncReady)||
        stream.attachAcceptedQueuedPresenter(slots[i],sample,earlyReceipt))
      throw std::runtime_error("fenced clone escaped private-only scope");
    }
    if(earlyPrivate){
     // The GPU converter submit is still in-flight: append a SECOND
     // independent command on the same queue, without a CPU fence poll.
     if(!stream.startCloneQueued(slots[i],sample,clonePlan,
                                 nullptr,nullptr,nullptr)||
        stream.startCloneQueued(slots[i],sample,clonePlan,
                                nullptr,nullptr,nullptr))
      throw std::runtime_error("queued early clone admission failed");
     VkImage earlyDepth{},earlyMotion{};
     VkSemaphore readyGraphics{},readyInterpolation{};
     if(!stream.queuedCloneHandles(slots[i],sample,
           earlyDepth,earlyMotion,readyGraphics,readyInterpolation)||
        !earlyDepth||!earlyMotion||earlyDepth==earlyMotion||
        !readyGraphics||!readyInterpolation||
        readyGraphics==readyInterpolation)
      throw std::runtime_error("before-present real clone identity missing");
     auto stale=sample;
     stale.currentPresented=true;
     VkImage d0{},m0{};VkSemaphore s0{},s1{};
     if(stream.queuedCloneHandles(slots[i],stale,d0,m0,s0,s1))
      throw std::runtime_error("expired source claimed early clone");
     // ONE end-to-end Host-side Submit -> requery -> native Arm -> lease
     // protocol; only the Layer is mocked. Vulkan producer submits, output
     // image and consumer final GPU-read fence remain true GPU operations.
     using namespace ldgf_c03_native_ready;
     mockLayer.expectedGraphics=nativeHandle(readyGraphics);
     mockLayer.expectedInterpolation=nativeHandle(readyInterpolation);
     ldgf_c03_layer_ready_window::Input ready{};
     ready.generation=sample.generation;ready.epoch=sample.epoch;
     ready.serial=sample.newSerial;ready.sourceStageUid=120u;
     ready.beforePresentUid=125u;ready.currentBeforePresentActive=true;
     ready.exactLayerV2Observed=true;ready.actualPrivateCopyQueued=true;
     ready.observedLayerGeneration=mockLayer.current.generation;
     ready.captured=ready.live=mockLayer.current;ready.sharing=clonePlan;
     ready.graphicsReadySemaphore=nativeHandle(readyGraphics);
     ready.interpolationReadySemaphore=nativeHandle(readyInterpolation);
     auto& proof=ready.proof;
     proof.trueWorldPhase=proof.gameCorrectToneMap=
       proof.verifiedPreHudBoundary=proof.uiOverlayFromSameFrame=true;
     proof.dynamicMotionCertified=proof.sceneDepthMatchesFrame=
       proof.nativeCameraCalibrated=true;
     proof.producerGpuQueuedOnExactQueue=true;
     proof.producerReadySignalsSubmitted=true;
     proof.nativeReadyWaitsSupported=true;
     proof.graphicsReadySemaphore=ready.graphicsReadySemaphore;
     proof.interpolationReadySemaphore=ready.interpolationReadySemaphore;
     proof.queueOwnershipResolved=proof.nativeAcquireAuthenticated=
       proof.realLeaseLifetime=proof.explicitUserOptIn=true;
     // All true scene/HUD/motion bits above are SYNTHETIC test facts,
     // never derived from the actual game or asserted by production Host.
     ldgf_asteria_v2::ConsumerExact exact{};
     exact.ticket=mockLayer.current;
     exact.graphicsFamily=d.family;exact.asyncComputeFamily=d.readerFamily;
     exact.flags=ldgf_c03_consumer_family::AsyncEnabled;
     ldgf_asteria_v2::Submission input{};
     auto swapped=sample;swapped.oldDepth=sample.newDepth;swapped.newDepth=sample.oldDepth;
     auto mismatch=ready;++mismatch.captured.width;++mismatch.live.width;
     auto staleWindow=ready;++staleWindow.live.acquireId;
     if(bindQueuedResources(stream,slots[i],swapped,ready,input)||
        bindQueuedResources(stream,slots[i],sample,mismatch,input)||
        bindQueuedResources(stream,slots[i],sample,staleWindow,input))
      throw std::runtime_error("foreign resource pair admitted");
     auto unverified=ready;unverified.proof.trueWorldPhase=false;
     if(!bindQueuedResources(stream,slots[i],sample,unverified,input)||
        input.flags||input.uiImage||input.hudlessImage||input.motionSource||
        input.depthImage!=nativeHandle(earlyDepth)||input.motionImage!=nativeHandle(earlyMotion)||
        ldgf_asteria_v2::validateSubmission(input))
      throw std::runtime_error("resource binding incorrectly inferred content");
     // Only the mock test supplies the remaining synthetic semantic inputs.
#ifdef LDGF_C42_TEST
     scheduleGrid(earlyDepth,earlyMotion,direct);
     input.hudlessImage=nativeHandle(direct.colors48[0].image);
     input.uiImage=nativeHandle(direct.colors48[1].image);
#else
     input.hudlessImage=0xCAB1u;input.uiImage=0xCAB2u;
#endif
     input.hudlessFormat=input.uiFormat=ldgf_asteria_v2::FormatRGBA8;
     input.motionSource=1u;
     input.flags=ldgf_asteria_v2::DepthScene|
        ldgf_asteria_v2::HudAbsent|ldgf_asteria_v2::GpuOrdered;
     input.frameTimeMs=16.67f;input.nearPlane=0.1f;
     input.farPlane=1000.f;input.verticalFov=1.2f;
     input.metersPerUnit=0.0254f;
     if(submitQueued(stream,slots[i],sample,ready,exact,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::WrongSourceIdentity)
      throw std::runtime_error("zero camera accepted");
     input.right[0]=input.up[1]=input.forward[2]=1.f;
     input.motionScale[0]=input.motionScale[1]=1.f;
     auto expired=ready;expired.currentBeforePresentActive=false;
     if(submitQueued(stream,slots[i],sample,expired,exact,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::RefusedPreflight)
      throw std::runtime_error("expired pre-Present window submitted source");
     auto wrongConsumer=exact;wrongConsumer.ticket.acquireId++;
     if(submitQueued(stream,slots[i],sample,ready,wrongConsumer,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::WrongExactConsumer)
      throw std::runtime_error("mismatched exact Layer consumer submitted source");
     mockLayer.failExactQuery=true;
     if(submitQueued(stream,slots[i],sample,ready,exact,
                     &mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::WrongExactConsumer)
      throw std::runtime_error("actual Layer exact consumer query refusal ignored");
     mockLayer.failExactQuery=false;
     auto noUi=input;noUi.flags|=ldgf_asteria_v2::NoUiResources;
     noUi.uiImage=noUi.hudlessImage=0;noUi.uiFormat=noUi.hudlessFormat=0;
     const auto blocked=submitQueued(stream,slots[i],sample,ready,exact,&mockExactConsumer,mockProvider,
                     noUi,earlyReceipt,&mockArm);
     if(blocked!=ldgf_c03_native_ready::Result::WrongSourceIdentity&&blocked!=ldgf_c03_native_ready::Result::WrongProducerHandles)
      throw std::runtime_error("no UI bypass");
     for(auto bit:{&ldgf_asteria_v2::SourceProof::trueWorldPhase,&ldgf_asteria_v2::SourceProof::gameCorrectToneMap,
       &ldgf_asteria_v2::SourceProof::verifiedPreHudBoundary,&ldgf_asteria_v2::SourceProof::uiOverlayFromSameFrame,
       &ldgf_asteria_v2::SourceProof::dynamicMotionCertified,&ldgf_asteria_v2::SourceProof::sceneDepthMatchesFrame,
       &ldgf_asteria_v2::SourceProof::nativeCameraCalibrated,&ldgf_asteria_v2::SourceProof::realLeaseLifetime}){
      auto absent=ready;absent.proof.*bit=false;
      if(submitQueued(stream,slots[i],sample,absent,exact,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::RefusedPreflight)
       throw std::runtime_error("missing source proof accepted");
     }
     auto wrongSem=ready;wrongSem.graphicsReadySemaphore++;
     if(submitQueued(stream,slots[i],sample,wrongSem,exact,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::WrongProducerHandles)
      throw std::runtime_error("non-owner GPU semaphore accepted");
     if(mockLayer.sourceSubmits||mockLayer.readyArms)
      throw std::runtime_error("invalid preflight mutated native Layer");
     if(submitQueued(stream,slots[i],sample,ready,exact,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::NativeLeaseArmed||
        mockLayer.sourceSubmits!=1u||mockLayer.readyArms!=1u||
        mockLayer.queries<2u||mockLayer.exactQueries<2u||
        mockProvider.outstandingLeases()!=1u||
        mockProvider.pendingNativeGpuReaders()!=1u)
      throw std::runtime_error("native two-phase mock Layer handshake failed");
     if(submitQueued(stream,slots[i],sample,ready,exact,&mockExactConsumer,mockProvider,
                     input,earlyReceipt,&mockArm)!=ldgf_c03_native_ready::Result::WrongProducerHandles||
        mockLayer.sourceSubmits!=1u)
      throw std::runtime_error("duplicate Layer source was accepted");
     if(stream.takeClone(slots[i],sample))
      throw std::runtime_error("GPU-pending clone detached before converter fence");
     ++actualEarlyCloneQueued;
    }
   }
   // Deliberately request a FOURTH conversion before any submitted
   // GPU fence/consumer retirement. It MUST be refused as backpressure.
   uint32_t invalidSlot=UINT32_MAX;
   if(stream.submit(sample,Push{},nullptr,nullptr,nullptr,invalidSlot)
       !=Result::Invalid)
    throw std::runtime_error("stream accepted duplicate serial");
   vkcheck(vkQueueWaitIdle(d.queue),"fixture batch GPU wait only");
   if(batch==0){
#ifdef LDGF_C42_TEST
    collectGrid(direct);
#endif
    if(vkGetFenceStatus(d.device,queuedCopyFence)!=VK_SUCCESS||
       vkGetFenceStatus(d.device,queuedReturnFence)!=VK_SUCCESS)
     throw std::runtime_error("queued source producer fences never retired");
    vkDestroyFence(d.device,queuedCopyFence,nullptr);
    vkDestroyFence(d.device,queuedReturnFence,nullptr);
    queuedCopyFence=queuedReturnFence=VK_NULL_HANDLE;
   }
   d.begin();
   for(uint32_t i=0;i<3;++i){
    const uint32_t slot=slots[i];
    auto swappedPair=submittedSources[i];
    std::swap(swappedPair.oldDepth,swappedPair.newDepth);
    if(stream.poll(slot,swappedPair)||stream.poll(slot,submittedSources[(i+1)%3]))
     throw std::runtime_error("unrelated source polled another slot");
    if(!stream.poll(slot,submittedSources[i]))
      throw std::runtime_error("nonblocking converter output fence missing");
    Outputs output{};
    if(!stream.inspect(slot,output)||!output.fenceComplete||
       output.layout!=VK_IMAGE_LAYOUT_GENERAL||
       output.previousDepth==output.currentDepth||
       output.previousDepth==output.motion||
       output.motion==output.currentDepth||
       output.generatedPresent||output.worldCertified||output.hudCertified)
     throw std::runtime_error("converter output owner contract incorrect");
    const auto copy=[&](VkImage image,Buffer& dest,VkDeviceSize offset){
     barrier(d.cmd,image,VK_IMAGE_LAYOUT_GENERAL,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
       VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
       VK_IMAGE_ASPECT_COLOR_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT);
     VkBufferImageCopy region{};
     region.bufferOffset=offset;
     region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
     region.imageExtent={W,H,1};
     vkCmdCopyImageToBuffer(d.cmd,image,
          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,dest.buffer,1,&region);
     barrier(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
       VK_IMAGE_LAYOUT_GENERAL,
       VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,
       VK_IMAGE_ASPECT_COLOR_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    };
    copy(output.currentDepth,depthRead,depthBytes*i);
    copy(output.motion,motionRead,motionBytes*i);
   }
   d.submit(); // fixture readback only, not part of real Host hot loop
   for(uint32_t i=0;i<3;++i){
    const float* depth=reinterpret_cast<const float*>(
       static_cast<const uint8_t*>(depthRead.mapped)+depthBytes*i);
    const float* motion=reinterpret_cast<const float*>(
       static_cast<const uint8_t*>(motionRead.mapped)+motionBytes*i);
    const uint32_t frame=batch*3u+i;
    const float expected=frame==0?0.613f:
      0.3f+float((frame+1u)/2u)*0.05f;
    if(std::fabs(depth[W*H/2]-expected)<.001f)++depthOk;
    bool matched=frame==2||frame==4;
#ifdef LDGF_C27_D24
    matched=matched||frame==0;
#endif
    const float expectedX=matched?4.f*(1.f-expected):0.f;
    const float expectedY=matched?2.f*(1.f-expected):0.f;
    // Independent pixel-space oracle, including projection outside the image.
    for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
     const bool inside=x+.5f+expectedX<W&&y+.5f+expectedY<H;
     const auto q=2*(y*W+x);
     if(!(std::fabs(motion[q]-(inside?expectedX:0.f))<.0001f&&
          std::fabs(motion[q+1]-(inside?expectedY:0.f))<.0001f))
      throw std::runtime_error("camera GPU field mismatch frame="+std::to_string(frame)+" pixel="+std::to_string(q/2));
    }
    ++motionChecks;
    Outputs expectedOutput{};
    if(!stream.inspect(slots[i],expectedOutput))
     throw std::runtime_error("missing converter output");
    #ifdef LDGF_C27_D24
    if(expectedOutput.cameraRequested!=(frame!=5))throw std::runtime_error("camera provenance");
    if(frame==4&&std::fabs(motion[2*(W-1)])>.0001f)throw std::runtime_error("edge rejection");
#endif
    Outputs stale=expectedOutput;
    ++stale.epoch;
    if(stream.startClone(stale,clonePlan,nullptr,nullptr,nullptr)||
       (frame>1u&&!stream.startClone(expectedOutput,clonePlan,
                                       nullptr,nullptr,nullptr))||
       stream.retire(slots[i],frame+2u))
     throw std::runtime_error("invalid clone source lease transition");
    const Source& expectedSource=submittedSources[i];
    Source wrong=expectedSource;
    ++wrong.generation;
    if(stream.takeClone(slots[i],wrong))
     throw std::runtime_error("clone escaped generation");
    vkcheck(vkQueueWaitIdle(d.queue),"fixture clone fence wait only");
    wrong=expectedSource;
    std::swap(wrong.oldDepth,wrong.newDepth);
    if(stream.takeClone(slots[i],wrong))
     throw std::runtime_error("clone detached with reversed depth owners");
    auto* clone=stream.takeClone(slots[i],expectedSource);
    if(!clone||!clone->depthImage()||!clone->motionImage()||
       !clone->nativeGraphicsReady()||!clone->nativeInterpolationReady()||
       clone->nativeGraphicsReady()==clone->nativeInterpolationReady()||
       clone->depthImage()==expectedOutput.currentDepth||
       clone->motionImage()==expectedOutput.motion)
     throw std::runtime_error("fenced independent clone missing");
    if(frame==0u){
     if(clone->stage()!=ldgf_asteria_copy::Stage::Leased||
        !clone->gpuCopyFenceVerified()||clone->retire())
      throw std::runtime_error("queued clone lost presenter ownership");
     ++earlyLeaseTransferred;
     VkFence lastReadFence{};
     VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
     vkcheck(vkCreateFence(d.device,&fi,nullptr,&lastReadFence),
             "create real final GPU read fence");
     if(!clone->testCopyFence()||
        clone->bindLastUse(earlyReceipt,d.device,clone->testCopyFence())||
        !clone->bindLastUse(earlyReceipt,d.device,lastReadFence)||
        clone->bindLastUse(earlyReceipt,d.device,lastReadFence))
      throw std::runtime_error("unscoped or duplicate last-use fence");
     if(clone->releasedByPresenter(earlyReceipt))
      throw std::runtime_error("unreleased native callback retired clone");
     if(!lateRelease){
     ldgf_asteria_v2::CallbackLease::release(&earlyReceipt);
     if(mockProvider.outstandingLeases()!=0u||
        mockProvider.pendingNativeGpuReaders()!=1u||
        mockProvider.unregisterWhenSafe())
      throw std::runtime_error("released callback prematurely unregistered native GPU reader");
     // Callback finished, but the real final-use VkFence is still
     // UNSIGNALED. No CPU event alone authorizes image destruction.
     if(clone->releasedByPresenter(earlyReceipt)||clone->retire())
      throw std::runtime_error("callback alone freed GPU-pending clone");
     }
     d.begin();
     const auto readImage=[&](VkCommandBuffer cmd,VkImage image,VkBuffer dst){
     barrier(cmd,image,
       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
       VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_READ_BIT,
       VK_IMAGE_ASPECT_COLOR_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
       VK_PIPELINE_STAGE_TRANSFER_BIT);
     VkBufferImageCopy region{};
     region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
     region.imageExtent={W,H,1};
     vkCmdCopyImageToBuffer(cmd,image,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,dst,1,&region);
     barrier(cmd,image,
       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
       VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,
       VK_IMAGE_ASPECT_COLOR_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
     };
     VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
     poolInfo.queueFamilyIndex=d.readerFamily;
     VkCommandPool pool{};
     vkcheck(vkCreateCommandPool(d.device,&poolInfo,nullptr,&pool),"reader pool");
     VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
     ai.commandPool=pool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
     VkCommandBuffer second{};
     vkcheck(vkAllocateCommandBuffers(d.device,&ai,&second),"reader cmd");
     VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
     vkcheck(vkBeginCommandBuffer(second,&bi),"reader begin");
     readImage(d.cmd,clone->depthImage(),finalDepth.buffer);
#ifdef LDGF_C42_TEST
     readImage(d.cmd,direct.colors48[0].image,sceneRead.buffer);
     readImage(d.cmd,direct.colors48[1].image,uiRead.buffer);
#endif
     readImage(second,clone->motionImage(),finalMotion.buffer);
     vkcheck(vkEndCommandBuffer(d.cmd),"end depth read");
     vkcheck(vkEndCommandBuffer(second),"end motion read");
     VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
     VkSemaphore depthDone{};
     vkcheck(vkCreateSemaphore(d.device,&si,nullptr,&depthDone),"join signal");
     VkFence depthFence{};
     vkcheck(vkCreateFence(d.device,&fi,nullptr,&depthFence),"first read");
     VkSubmitInfo read{VK_STRUCTURE_TYPE_SUBMIT_INFO};
     VkSemaphore first=clone->nativeGraphicsReady();
     VkPipelineStageFlags stages[]={VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT};
     read.waitSemaphoreCount=1;read.pWaitSemaphores=&first;read.pWaitDstStageMask=stages;
     read.commandBufferCount=1;read.pCommandBuffers=&d.cmd;
     read.signalSemaphoreCount=1;read.pSignalSemaphores=&depthDone;
     vkcheck(vkQueueSubmit(d.queue,1,&read,depthFence),"depth read submit");
     // Test-only separation forces a deterministic incomplete last reader.
     vkcheck(vkWaitForFences(d.device,1,&depthFence,VK_TRUE,5000000000ull),"depth complete");
     if(clone->releasedByPresenter(earlyReceipt)||clone->retire())
      throw std::runtime_error("first reader freed pending motion");
     VkSemaphore waits[]={clone->nativeInterpolationReady(),depthDone};
     read.waitSemaphoreCount=2;read.pWaitSemaphores=waits;
     read.pCommandBuffers=&second;read.signalSemaphoreCount=0;read.pSignalSemaphores=nullptr;
     vkcheck(vkQueueSubmit(d.reader,1,&read,lastReadFence),"motion read and join");
     vkcheck(vkWaitForFences(d.device,1,&lastReadFence,VK_TRUE,5000000000ull),"join fence");
#ifdef LDGF_C42_TEST
     const auto* scene=static_cast<const unsigned char*>(sceneRead.mapped);
     const auto* ui=static_cast<const unsigned char*>(uiRead.mapped);
     for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
      const unsigned off=4*(y*W+x);
      const bool inside=x-c25::origin(W,6,0)<8&&y-c25::origin(H,6,1)<8;
      if(scene[off]!=uint8_t(x*3+y)||scene[off+1]!=uint8_t(y*7+x)||scene[off+2]!=uint8_t(x^y)||scene[off+3]!=193||
         ui[off]!=(inside?64:0)||ui[off+1]||ui[off+2]||ui[off+3]!=(inside?128:0))
       throw std::runtime_error("scene or overlay final GPU read");
     }
     std::cout<<"C48_QUEUED_PASS native_images=4 synthetic_overlay=1 mock_layer=1 sdk=0 present=0\n";
#endif
     if(lateRelease){
      if(clone->releasedByPresenter(earlyReceipt)||clone->retire()||
         mockProvider.outstandingLeases()!=1u||mockProvider.unregisterWhenSafe())
       throw std::runtime_error("final GPU fence bypassed pending callback");
      ldgf_asteria_v2::CallbackLease::release(&earlyReceipt);
      std::cout<<"C40_LATE_RELEASE_PASS final_fence_first=1 mock_layer=1\n";
     }
     vkDestroyFence(d.device,depthFence,nullptr);
     vkDestroySemaphore(d.device,depthDone,nullptr);
     vkDestroyCommandPool(d.device,pool,nullptr);
     if(!ldgf_asteria_handoff::retireQueued(
          *clone,mockProvider,earlyReceipt)||
        mockProvider.pendingNativeGpuReaders()!=0u||
        ldgf_asteria_handoff::retireQueued(*clone,mockProvider,earlyReceipt)||
        !mockProvider.unregisterWhenSafe())
      throw std::runtime_error("real final GPU read did not retire native Provider lease");
     const float* nativeClone=static_cast<const float*>(finalDepth.mapped);
     const float* nativeMotion=static_cast<const float*>(finalMotion.mapped);
     if(!(std::fabs(nativeClone[W*H/2]-expected)<.001f&&
          std::fabs(nativeMotion[W*H]-expectedX)<.0001f&&
          std::fabs(nativeMotion[W*H+1]-expectedY)<.0001f))
      throw std::runtime_error("queued clone GPU readback mismatch");
     ++finalGpuReadsCompleted;
     vkDestroyFence(d.device,lastReadFence,nullptr);
#ifdef LDGF_C42_TEST
    }else if(frame==1||frame==2){
     const auto shader=spv("build/asteria-lease/c42.spv");
     c42::Reader reader;
     reader.init(d.device,d.queue,d.family,vkGetDeviceProcAddr,props,shader.data(),shader.size()*4);
     ldgf_host_pose::Sparse packet{};
     packet.count=3;
     packet.points[0]={float(W/2),float(H/2),expected,0,3,-2,0,0};
     packet.points[1]=packet.points[0];packet.points[1].z=.95f;packet.points[1].x+=4;
     packet.points[2]=packet.points[0];packet.points[2].x=-1;
     packet.count=5;
     packet.points[3]=packet.points[4]=packet.points[1];
     packet.points[3].x=packet.points[4].x=float(W/2)+8;
     packet.points[4].dx+=1;
     packet.points[5]=packet.points[0];packet.count=6;
     Tiles48 fixture(d,frame==2);
     auto probe=fixture.colors();
     if(frame==2){
      constexpr unsigned offset=6400;
      Buffer staging(d,offset+256*c25::count+32);
      std::memset(staging.mapped,0x55,offset+256*c25::count+32);
      d.begin();
      barrier(d.cmd,probe.final,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
         VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_IMAGE_ASPECT_COLOR_BIT,
         VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
      c50::readTiles(d.cmd,probe.final,staging.buffer,W,H,offset,vkCmdCopyImageToBuffer,vkCmdPipelineBarrier);
      barrier(d.cmd,probe.final,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
         VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,VK_IMAGE_ASPECT_COLOR_BIT,
         VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
      d.submit();
      auto* middle=static_cast<const unsigned char*>(staging.mapped)+offset;
      for(unsigned n=0;n<c25::count;n++)if(std::memcmp(middle+n*256,fixture.ref+n*512,256))
       throw std::runtime_error("C50 tile extent or origin");
      if(middle[-1]!=0x55||middle[256*c25::count]!=0x55)throw std::runtime_error("C50 tile bounds");
      c50::Deltas delta{};delta.observe(fixture.ref,middle);
      if(delta.first!=64||delta.tail||delta.both||delta.undone||delta.alpha!=64)
       throw std::runtime_error("C50 first vs tail classification");
      std::cout<<"C50_MIDDLE_PASS pixels=576 first=64 alpha=64 tail=0 independent_ui=0\n";
     }
     scheduleGrid(clone->depthImage(),clone->motionImage(),fixture);
     vkcheck(vkWaitForFences(d.device,1,&earlyGrid.fence,VK_TRUE,5000000000ull),"fixture grid fence");
     collectGrid(fixture);
     c50::Rigid check50{};
     check50.check(projection50[frame],W,H,dual.pixels(earlyGrid)+c48::probes*4);
     if(check50.expected!=576||check50.unexpected||
         (frame==1?check50.zero!=576:check50.matched!=576))
      throw std::runtime_error("C50 depth rejection vs rigid camera");
     std::cout<<"C50_RIGID_PASS expected="<<check50.expected<<" matched="<<check50.matched<<" zero="<<check50.zero<<"\n";
     if(frame==2){dual.close();earlyGrid.close();}
     packet.points[0].fullX=expectedX+3.f;packet.points[0].fullY=expectedY-2.f;
     packet.points[5]=packet.points[0];
     auto alias=probe;alias.final=alias.pre;
     if(reader.submit(clone,packet,nullptr,nullptr,nullptr,true,true,true,alias))throw std::runtime_error("aliased inputs");
     packet.dropped=1;
     if(reader.submit(clone,packet,nullptr,nullptr,nullptr,true,true,true,probe))throw std::runtime_error("truncated pose");
     packet.dropped=0;
     auto invalid=fixture.outputs;
     invalid.graphics=clone->nativeGraphicsReady();
     if(reader.submit(clone,packet,nullptr,nullptr,nullptr,true,true,true,probe,&invalid))
       throw std::runtime_error("consumed signal reused");
     fixture.reserve(*clone,mockLayer.current);
     if(!reader.submit(clone,packet,nullptr,nullptr,nullptr,true,true,true,probe,&fixture.outputs)||
        reader.submit(clone,packet,nullptr,nullptr,nullptr,true,true,true,probe))throw std::runtime_error("private reader admission");
     fixture.consume(*clone,reader,mockLayer.current,expected,expectedX+3.f,expectedY-2.f);
     c42::Stats stats{};
     if(!reader.poll(stats)||reader.poll(stats)||stats.paired!=10||stats.valid!=5||stats.nearCount!=2||reader.duplicates!=1||reader.regions!=10||stats.written!=5||stats.neighbors!=4||stats.farZ!=1||stats.mismatch||
        std::fabs(stats.x-(expectedX+3.f))>.001f||std::fabs(stats.y-(expectedY-2.f))>.001f)
      throw std::runtime_error("private motion mismatch");
     const auto& grid=reader.tiles.depth;
     if(grid.valid!=576||grid.invalid||grid.boundary||std::abs(grid.lo-expected)>.001f||
        std::abs(grid.hi-expected)>.001f||!grid.moving)
      throw std::runtime_error("independent depth and motion grid");
     if(reader.tiles.sampled!=576||reader.tiles.invalid||reader.tiles.different||
        reader.tiles.changed!=(frame==2?64u:0u)||reader.tiles.expected!=reader.tiles.changed||
        reader.tiles.alpha!=64u||stats.error.compared!=1||stats.error.peak>.001||stats.error.bad)
      throw std::runtime_error("tile/motion oracle");
     std::cout<<"C48_GPU_PASS rgba_or_bgra="<<unsigned(probe.format)<<" pixels=576 depth_motion=576 changed="<<reader.tiles.changed
              <<" post_write_signals=2 consumed=2 final_reads=2 synthetic=1 sdk=0\n";
     reader.close();clone=nullptr;
     std::cout<<"C47_FOUR_PASS paired=10 synthetic=1 C46_PROJECT_PASS duplicate_merged=1 corrected=5 neighbors=4 conflict_skipped=1 C42_READER_PASS frame="<<frame<<" near=1 invalid=1 retired=1 layer_submit=0\n";
#endif
    }else if(!clone->retire()){
     throw std::runtime_error("completed independent clone cannot retire");
    }
    delete clone;
    if(!stream.retire(slots[i],frame+2u))
     throw std::runtime_error("converter image retired too early");
    ++retired;
   }
  }
  if(accepted!=6||retired!=6||depthOk!=6||motionChecks!=6||
     stream.reused()!=3||stream.occupied()!=0)
   throw std::runtime_error("F7 stream shader or reuse mismatch");
  if(!stream.closeOnLiveDevice(true))
   throw std::runtime_error("stream could not cleanly retire resources");
  for(auto& x:sources){
   vkDestroyImage(d.device,x.image,nullptr);
   vkFreeMemory(d.device,x.memory,nullptr);
  }
  if(earlyPrivatePairs!=1||orderedWithoutCpuWait!=1||
     actualEarlyCloneQueued!=1||earlyLeaseTransferred!=1||
     finalGpuReadsCompleted!=1||mockLayer.sourceSubmits!=1u||
     mockLayer.readyArms!=1u||earlyReceipt.pending()||
     earlyReceipt.outstanding->load()!=0u)
   throw std::runtime_error("missing queued private GPU conversion");
  if(validationErrors.load())
   throw std::runtime_error("F7 stream Vulkan synchronization validation");
  std::cout<<"LDGF_F7_STREAM_CONVERTER_PASS dispatches=12 pairs=6"
           <<" source_format="<<int(fixtureFormat)<<" mock_layer=1"
           <<" resident_slots=3 reused=3 depth_readback=6"
           <<" motion_checked=6 camera_pixels=73728 early_private_pairs="<<earlyPrivatePairs
           <<" readers=2 first_reader_retained=1 separate_queue="<<(d.reader!=d.queue)
           <<" cross_family="<<(d.readerFamily!=d.family)
           <<" fenced_early_private=1 fenced_presenter=0 queued_without_cpu_wait="<<orderedWithoutCpuWait
           <<" real_early_clone_queued_without_cpu_fence="<<actualEarlyCloneQueued
           <<" native_submit_and_ready_arm="<<mockLayer.readyArms
           <<" gpu_reader_unreg_guard=1"
           <<" early_layer_callback_lease="<<earlyLeaseTransferred
           <<" real_final_gpu_reads="<<finalGpuReadsCompleted
           <<" producer_binary_signals=2 waited=2 final_images=2 alias_refused=1 binder=1 owner_rejections=18"
           <<" no_present=1 validation_errors=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
