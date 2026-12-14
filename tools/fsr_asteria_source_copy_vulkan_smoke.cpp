// SPDX-License-Identifier: MIT
// Fully native Vulkan validation of real R32F/RG32F GPU copies from
// preserved GENERAL-layout F7 owners to separately fenced Asteria V2
// SHADER_READ_ONLY sources. No game, UI, swapchain or forged ticket.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_asteria_source_copy.h"
#include "host_extension/fsr_asteria_source_handoff.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <stdexcept>

// Fake Asteria Layer only; UI/color claims in this synthetic test must
// NEVER be emitted as authenticated gameplay evidence.
namespace {
ldgf_asteria_v2::Submission accepted{};
// Inspect the ACTUAL VkImageCreateInfo handed to the Vulkan driver, not
// just a pure CPU queue-family plan. Never intercept the game's queue.
std::uint32_t expectedFamilies[3]{},expectedCount=0,realImageCreates=0;
VkSharingMode expectedSharing=VK_SHARING_MODE_EXCLUSIVE;
VKAPI_ATTR VkResult VKAPI_CALL observedCreateImage(
 VkDevice device,const VkImageCreateInfo* info,
 const VkAllocationCallbacks* alloc,VkImage* out){
 if(!info||info->sharingMode!=expectedSharing)
  throw std::runtime_error("Asteria Vulkan clone sharing mode mismatch");
 if(expectedSharing==VK_SHARING_MODE_CONCURRENT){
  if(info->queueFamilyIndexCount!=expectedCount||
     !info->pQueueFamilyIndices)
   throw std::runtime_error("Asteria clone missing Vulkan family set");
  for(std::uint32_t k=0;k<expectedCount;++k)
   if(info->pQueueFamilyIndices[k]!=expectedFamilies[k])
    throw std::runtime_error("Asteria clone queued on wrong family");
 }else if(info->queueFamilyIndexCount||info->pQueueFamilyIndices){
  throw std::runtime_error("Exclusive VkImage has unexpected family list");
 }
 ++realImageCreates;
 return vkCreateImage(device,info,alloc,out);
}
void expectPlan(const ldgf_c03_queue_sharing::Plan& p){
 expectedSharing=p.concurrent()?
   VK_SHARING_MODE_CONCURRENT:VK_SHARING_MODE_EXCLUSIVE;
 expectedCount=p.count;
 for(std::uint32_t i=0;i<p.count;++i)expectedFamilies[i]=p.families[i];
}
int32_t regMock(const ldgf_asteria_v2::Registration* cfg,uint64_t* out){
 if(!cfg||!out||cfg->size!=16)return -1;
 *out=42;return 0;
}
int32_t unregMock(uint64_t id){return id==42?0:-1;}
int32_t queryMock(uint64_t id,uint64_t device,uint64_t swap,
                  ldgf_asteria_v2::Ticket* out){
 if(id!=42||device!=11||swap!=22||!out)return -2;
 *out={};out->registration=42;out->device=11;out->swapchain=22;
 out->generation=1;out->frame=2;out->width=W;out->height=H;
 out->imageIndex=1;out->acquireId=100;return 0;
}
int32_t submitMock(const ldgf_asteria_v2::Submission* frame){
 if(!frame||!ldgf_asteria_v2::validateSubmission(*frame))return -1;
 accepted=*frame;
 frame->retain(frame->leaseContext);
 return 0;
}
ldgf_asteria_v2::SourceProof testOnlyFullProof(){
 ldgf_asteria_v2::SourceProof p{};
 p.trueWorldPhase=p.gameCorrectToneMap=p.verifiedPreHudBoundary=true;
 p.uiOverlayFromSameFrame=p.dynamicMotionCertified=true;
 p.sceneDepthMatchesFrame=p.nativeCameraCalibrated=true;
 p.producerGpuFenceCompleted=p.queueOwnershipResolved=true;
 p.nativeAcquireAuthenticated=p.realLeaseLifetime=p.explicitUserOptIn=true;
 return p;
}
}
int main(){
 try{
  W=128;H=96;Driver d(true,true);
  using namespace ldgf_asteria_copy;
  const auto usage=VkImageUsageFlags(
      VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|
      VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT);
  Image depth(d,VK_FORMAT_R32_SFLOAT,usage);
  Image motion(d,VK_FORMAT_R32G32_SFLOAT,usage);
  const std::size_t count=std::size_t(W)*H;
  Buffer depthUpload(d,count*4u),motionUpload(d,count*8u);
  Buffer depthRead(d,count*4u),motionRead(d,count*8u);
  float* dz=static_cast<float*>(depthUpload.mapped);
  float* mv=static_cast<float*>(motionUpload.mapped);
  for(std::size_t i=0;i<count;++i){
   dz[i]=0.02f+float(i%107)/119.f;
   mv[2*i]=float(int(i%29)-14)/53.f;
   mv[2*i+1]=float(int(i%43)-21)/71.f;
  }
  d.begin();
  depth.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT);
  motion.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy full{};full.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  full.imageExtent={W,H,1};
  vkCmdCopyBufferToImage(d.cmd,depthUpload.buffer,depth.image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&full);
  vkCmdCopyBufferToImage(d.cmd,motionUpload.buffer,motion.image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&full);
  depth.transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  motion.transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  d.submit();
  VkPhysicalDeviceMemoryProperties props{};
  vkGetPhysicalDeviceMemoryProperties(d.physical,&props);
  const Source sd{depth.image,VK_FORMAT_R32_SFLOAT,VK_IMAGE_LAYOUT_GENERAL,
                  W,H,d.family,1,9001,true,usage};
  const Source sm{motion.image,VK_FORMAT_R32G32_SFLOAT,VK_IMAGE_LAYOUT_GENERAL,
                  W,H,d.family,1,9001,true,usage};
  std::uint32_t familyCount=0;
  vkGetPhysicalDeviceQueueFamilyProperties(d.physical,&familyCount,nullptr);
  ldgf_c03_consumer_family::Observation nativeConsumer{};
  nativeConsumer.queried=true;
  nativeConsumer.size=ldgf_c03_consumer_family::ConsumerAbiBytes;
  nativeConsumer.version=ldgf_c03_consumer_family::ConsumerVersion;
  nativeConsumer.device=static_cast<std::uint64_t>(
    reinterpret_cast<std::uintptr_t>(d.device));
  nativeConsumer.graphics=d.family;
  nativeConsumer.asyncCompute=d.family;
  nativeConsumer.flags=ldgf_c03_consumer_family::AsyncEnabled;
  auto plan=ldgf_c03_queue_sharing::derive(
    nativeConsumer,nativeConsumer.device,d.family,familyCount);
  if(!plan.valid()||plan.concurrent())
   throw std::runtime_error("Asteria same-family native topology refused");
  auto funcs=Dispatch::fromDevice(d.device,vkGetDeviceProcAddr);
  funcs.createImage=&observedCreateImage;
  expectPlan(plan);
  Lease owner;
  owner.init(d.device,funcs,props,sd,sm,plan);
  if(realImageCreates!=2||!owner.nativeQueueTopologyBound())
   throw std::runtime_error("Asteria native exclusive clone allocation missing");
  if(owner.stage()!=Stage::Allocated||owner.depthImage()||owner.motionImage())
   throw std::runtime_error("Asteria source lease acquired before GPU copy");
  d.begin();owner.record(d.cmd);
  VkFenceCreateInfo unsignaled{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence copyFence{};
  vkcheck(vkCreateFence(d.device,&unsignaled,nullptr,&copyFence),
          "real source clone submit fence");
  // An arbitrary serial, a null fence or a pre-signaled unrelated fence
  // MUST NEVER turn a private copy into a Present-readable source.
  bool falseFenceRejected=false;
  try{owner.submitted(d.device,VK_NULL_HANDLE,42);}
  catch(const std::exception&){falseFenceRejected=true;}
  if(!falseFenceRejected)
   throw std::runtime_error("Asteria clone admitted null copy fence");
  VkFenceCreateInfo signaled{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  signaled.flags=VK_FENCE_CREATE_SIGNALED_BIT;
  VkFence staleFence{};
  vkcheck(vkCreateFence(d.device,&signaled,nullptr,&staleFence),
          "already signaled unrelated fence");
  falseFenceRejected=false;
  try{owner.submitted(d.device,staleFence,42);}
  catch(const std::exception&){falseFenceRejected=true;}
  vkDestroyFence(d.device,staleFence,nullptr);
  if(!falseFenceRejected)
   throw std::runtime_error("Asteria clone accepted pre-signaled false GPU proof");
  owner.submitted(d.device,copyFence,42);
  if(owner.completed(42)||owner.gpuCopyFenceVerified()||
     owner.depthImage()||owner.motionImage())
   throw std::runtime_error("Asteria clone admitted GPU copy before queue submit");
  vkcheck(vkEndCommandBuffer(d.cmd),"source clone end commands");
  VkSubmitInfo copySubmit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  copySubmit.commandBufferCount=1;copySubmit.pCommandBuffers=&d.cmd;
  vkcheck(vkQueueSubmit(d.queue,1,&copySubmit,copyFence),
          "real Asteria source clone VkQueueSubmit");
  // Fixture-only wait; production must poll with vkGetFenceStatus.
  vkcheck(vkWaitForFences(d.device,1,&copyFence,VK_TRUE,5000000000ULL),
          "real source copy VkFence");
  if(owner.completed(41)||!owner.completed(42)||
     !owner.gpuCopyFenceVerified()||
     !owner.depthImage()||!owner.motionImage()||
     owner.depthImage()==sd.image||owner.motionImage()==sm.image)
    throw std::runtime_error("Asteria source lease fence or separate owners invalid");
  // Both destination images are now SHADER_READ_ONLY, while original
  // sources remain GENERAL. Do not mutate source owners after copying.
  d.begin();
  VkImageMemoryBarrier barriers[2]{};
  const VkImage images[]{owner.depthImage(),owner.motionImage()};
  for(int i=0;i<2;++i){
   auto& b=barriers[i];b.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.image=images[i];
   b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  }
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT,0,
                       0,nullptr,0,nullptr,2,barriers);
  vkCmdCopyImageToBuffer(d.cmd,owner.depthImage(),
    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,depthRead.buffer,1,&full);
  vkCmdCopyImageToBuffer(d.cmd,owner.motionImage(),
    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,motionRead.buffer,1,&full);
  for(auto& b:barriers){
   b.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  }
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,
                       0,nullptr,0,nullptr,2,barriers);
  d.submit();
  if(std::memcmp(depthRead.mapped,depthUpload.mapped,count*4u)!=0||
     std::memcmp(motionRead.mapped,motionUpload.mapped,count*8u)!=0)
    throw std::runtime_error("Asteria native Vulkan R32F/RG32F pixel mismatch");
  ldgf_asteria_v2::Functions fakeLayer{regMock,unregMock,queryMock,submitMock};
  ldgf_asteria_v2::Provider provider(fakeLayer);
  if(!provider.registerProvider(11,22))
   throw std::runtime_error("mock Layer provider registration failed");
  ldgf_asteria_v2::Ticket t{};
  if(!provider.query(1,2,W,H,t))
   throw std::runtime_error("mock Layer did not issue an Acquire ticket");
  ldgf_asteria_v2::Submission sub{};sub.ticket=t;
  sub.depthImage=ldgf_asteria_handoff::nativeImage(owner.depthImage());
  sub.motionImage=ldgf_asteria_handoff::nativeImage(owner.motionImage());
  sub.hudlessImage=0xaaa1;sub.uiImage=0xaaa2; // mock only, NOT real UI
  sub.producerQueue=77;sub.depthFormat=ldgf_asteria_v2::FormatR32;
  sub.motionFormat=ldgf_asteria_v2::FormatRG32;
  sub.hudlessFormat=sub.uiFormat=ldgf_asteria_v2::FormatRGBA8;
  sub.imageLayout=ldgf_asteria_v2::LayoutShaderReadOnly;sub.motionSource=1;
  // A fully observed VkFence uses GpuCompleted, NOT GpuOrdered. The
  // early queued path has its own separate native Vulkan lifetime test.
  sub.flags=ldgf_asteria_v2::DepthScene|ldgf_asteria_v2::HudAbsent|
            ldgf_asteria_v2::GpuCompleted;
  sub.frameTimeMs=16.67f;sub.nearPlane=.1f;sub.farPlane=1000.f;
  sub.verticalFov=1.2f;sub.metersPerUnit=.0254f;
  ldgf_asteria_v2::CallbackLease callback{};
  if(owner.leaseToPresenter(callback)||
     ldgf_asteria_handoff::submit(owner,provider,sub,callback,{}))
    throw std::runtime_error("source was authorized without native retain/proof");
  auto forged=sub;forged.depthImage^=1u;
  if(ldgf_asteria_handoff::submit(owner,provider,forged,callback,
                                 testOnlyFullProof()))
   throw std::runtime_error("Asteria accepted image not owned by GPU clone");
  if(!ldgf_asteria_handoff::submit(owner,provider,sub,callback,
                                  testOnlyFullProof())||
     owner.stage()!=Stage::Leased||provider.outstandingLeases()!=1u||
     ldgf_asteria_handoff::retire(owner,callback)||provider.unregisterWhenSafe())
    throw std::runtime_error("Asteria submitted source without correct lease");
  VkFenceCreateInfo finfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence lastUse{};
  vkcheck(vkCreateFence(d.device,&finfo,nullptr,&lastUse),"fixture last-use fence");
  ldgf_asteria_v2::CallbackLease other{};
  other.retained.store(1);other.released.store(1);
  if(owner.bindLastUse(other,d.device,lastUse)||
     !owner.bindLastUse(callback,d.device,lastUse)||
     owner.bindLastUse(callback,d.device,lastUse))
   throw std::runtime_error("wrong callback or duplicate fence binding accepted");
  accepted.release(accepted.leaseContext); // intentionally earlier than final GPU completion
  if(ldgf_asteria_handoff::retire(owner,callback))
   throw std::runtime_error("early callback recycled images before last GPU use");
  d.begin();
  for(auto& b:barriers){
   b.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  }
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                       0,0,nullptr,0,nullptr,2,barriers);
  vkCmdCopyImageToBuffer(d.cmd,owner.depthImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         depthRead.buffer,1,&full);
  vkCmdCopyImageToBuffer(d.cmd,owner.motionImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         motionRead.buffer,1,&full);
  vkcheck(vkEndCommandBuffer(d.cmd),"end last reads");
  VkSubmitInfo lastReads{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  lastReads.commandBufferCount=1;lastReads.pCommandBuffers=&d.cmd;
  vkcheck(vkQueueSubmit(d.queue,1,&lastReads,lastUse),"submit final reads");
  vkcheck(vkWaitForFences(d.device,1,&lastUse,VK_TRUE,5000000000ULL),"fixture final reads");
  if(ldgf_asteria_handoff::retire(owner,other)||
     std::memcmp(depthRead.mapped,depthUpload.mapped,count*4u)||
     std::memcmp(motionRead.mapped,motionUpload.mapped,count*8u))
   throw std::runtime_error("final read bytes or exact lease identity mismatch");
  if(!ldgf_asteria_handoff::retire(owner,callback)||
     provider.outstandingLeases()!=0u||!provider.unregisterWhenSafe()||
     owner.depthImage()||owner.motionImage())
    throw std::runtime_error("Asteria source GPU image retired unsafely");
  vkDestroyFence(d.device,lastUse,nullptr);
  vkDestroyFence(d.device,copyFence,nullptr);
  // Sources may share one converter owner; mismatched generations/queues,
  // false producer completion and image aliasing must be refused.
  const auto negative=[&](Source a,Source b){
   Lease invalid;
   try{
    invalid.init(d.device,funcs,props,a,b,plan);
   }catch(const std::exception&){return true;}
   return false;
  };
  auto bad=sm;bad.producerFenceCompleted=false;
  if(!negative(sd,bad))throw std::runtime_error("accepted unfinished source");
  bad=sm;bad.producerQueuedEarlierSameQueue=true;
  if(!negative(sd,bad))throw std::runtime_error("accepted simultaneous GPU ordered and CPU fence proof");
  bad=sm;bad.owner++;
  if(!negative(sd,bad))throw std::runtime_error("accepted different snapshot owners");
  bad=sm;bad.producerFenceCompleted=false;
  bad.producerQueuedEarlierSameQueue=true;
  if(!negative(sd,bad))throw std::runtime_error("accepted mixed-source GPU ownership modes");
  bad=sm;bad.generation=2;
  if(!negative(sd,bad))throw std::runtime_error("accepted changed generation");
  bad=sm;bad.queueFamily++;
  if(!negative(sd,bad))throw std::runtime_error("accepted changed queue family");
  bad=sm;bad.image=sd.image;
  if(!negative(sd,bad))throw std::runtime_error("accepted source-image alias");
  bad=sm;bad.originalUsage&=~VkImageUsageFlags(VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  if(!negative(sd,bad))throw std::runtime_error("accepted source missing transfer-src usage");
  if(owner.nativeQueueTopologyBound())
   throw std::runtime_error("Retired Asteria clone left its topology live");
  // Mandatory real-queue dedicated fence path. Unlike the borrowed
  // fixture fence above, this VkFence MUST be destroyed with its
  // independent Lease, not recycled by the F7 converter's GPU slot.
  Lease ownedFenceClone;
  expectPlan(plan);
  ownedFenceClone.init(d.device,funcs,props,sd,sm,plan);
  d.begin();ownedFenceClone.record(d.cmd);
  ownedFenceClone.armOwnedCopyFence(44);
  VkFence ownedFence=ownedFenceClone.nativeCopyFence();
  if(!ownedFence||ownedFenceClone.completed(44))
   throw std::runtime_error("Asteria owned copy fence already completed");
  vkcheck(vkEndCommandBuffer(d.cmd),"dedicated fence end commands");
  VkSubmitInfo dedicatedSubmit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  dedicatedSubmit.commandBufferCount=1;
  dedicatedSubmit.pCommandBuffers=&d.cmd;
  const VkSemaphore dedicatedReady[]{
   ownedFenceClone.nativeGraphicsReady(),
   ownedFenceClone.nativeInterpolationReady()};
  if(!dedicatedReady[0]||!dedicatedReady[1]||
     dedicatedReady[0]==dedicatedReady[1])
   throw std::runtime_error("real producer ready binary semaphores missing");
  dedicatedSubmit.signalSemaphoreCount=2;
  dedicatedSubmit.pSignalSemaphores=dedicatedReady;
  vkcheck(vkQueueSubmit(d.queue,1,&dedicatedSubmit,ownedFence),
          "Asteria dedicated fence source copy submit");
  vkcheck(vkWaitForFences(d.device,1,&ownedFence,VK_TRUE,5000000000ULL),
          "Asteria dedicated clone copy fence");
  if(!ownedFenceClone.completed(44)||!ownedFenceClone.gpuCopyFenceVerified()||
     !ownedFenceClone.retire()||ownedFenceClone.nativeQueueTopologyBound())
   throw std::runtime_error("Asteria dedicated clone fence lease failed");
  // The owner destroyed the fence; DO NOT destroy borrowed alias.
  // On physical drivers with a second suitable queue family, create two
  // REAL driver VkImages with CONCURRENT sharing. No second queue is
  // submitted here; that requires authentic Layer synchronization.
  std::uint32_t eligibleOther=UINT32_MAX;
  if(familyCount>1){
   std::vector<VkQueueFamilyProperties> q(familyCount);
   vkGetPhysicalDeviceQueueFamilyProperties(d.physical,&familyCount,q.data());
   for(std::uint32_t i=0;i<familyCount;++i)
    if(i!=d.family&&q[i].queueCount&&
       (q[i].queueFlags&(VK_QUEUE_GRAPHICS_BIT|
                         VK_QUEUE_COMPUTE_BIT|VK_QUEUE_TRANSFER_BIT))){
     eligibleOther=i;break;
    }
  }
  if(eligibleOther!=UINT32_MAX){
   nativeConsumer.graphics=eligibleOther;
   nativeConsumer.asyncCompute=d.family;
   const auto cross=ldgf_c03_queue_sharing::derive(
       nativeConsumer,nativeConsumer.device,d.family,familyCount);
   if(!cross.valid()||!cross.concurrent()||cross.count!=2)
    throw std::runtime_error("Asteria real cross-family plan refused");
   expectPlan(cross);
   const auto countBefore=realImageCreates;
   Lease ownerCross;
   ownerCross.init(d.device,funcs,props,sd,sm,cross);
   if(realImageCreates!=countBefore+2||
      !ownerCross.nativeQueueTopologyBound())
    throw std::runtime_error("Asteria real CONCURRENT VkImages missing");
   d.begin();ownerCross.record(d.cmd);
   ownerCross.armOwnedCopyFence(43);
   VkFence crossFence=ownerCross.nativeCopyFence();
   if(!crossFence||ownerCross.completed(43))
    throw std::runtime_error("cross-family clone falsely ready before submit");
   vkcheck(vkEndCommandBuffer(d.cmd),"concurrent-family end commands");
   VkSubmitInfo crossSubmit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   crossSubmit.commandBufferCount=1;crossSubmit.pCommandBuffers=&d.cmd;
   const VkSemaphore crossReady[]{
     ownerCross.nativeGraphicsReady(),
     ownerCross.nativeInterpolationReady()};
   if(!crossReady[0]||!crossReady[1]||crossReady[0]==crossReady[1])
    throw std::runtime_error("cross-family producer-ready semaphore handles missing");
   crossSubmit.signalSemaphoreCount=2;
   crossSubmit.pSignalSemaphores=crossReady;
   vkcheck(vkQueueSubmit(d.queue,1,&crossSubmit,crossFence),
           "concurrent-family VkQueueSubmit");
   vkcheck(vkWaitForFences(d.device,1,&crossFence,VK_TRUE,5000000000ULL),
           "concurrent-family VkFence");
   if(!ownerCross.completed(43)||!ownerCross.gpuCopyFenceVerified()||
      !ownerCross.retire())
    throw std::runtime_error("Asteria cross-family clone not fenced/retired");
   // The cross-family owner retired and destroyed its dedicated fence.
  }
  if(validationErrors.load())
   throw std::runtime_error("Asteria source copy Vulkan validation errors");
  std::cout<<"LDGF_ASTERIA_LAYOUT_COPY_PASS depth_pixels="<<count
    <<" motion_pixels="<<count<<" exact_match=1"
    <<" preserved_sources_general=1"
    <<" owned_destinations_shader_read_only=1"
    <<" presenter_lease_guard=1"
    <<" native_provider_mock_submit_and_release=1 final_gpu_read_fenced=1 wrong_lease_rejected=1"
    <<" native_copy_fence_verified=1"
    <<" owned_clone_fence_lifetime_verified=1"
    <<" actual_clone_producer_ready_binary_signals=2"
    <<" pre_signaled_false_fence_rejected=1"
    <<" native_concurrent_family_copy_tested="<<unsigned(eligibleOther!=UINT32_MAX)
    <<" validation_errors=0 generated_present=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
