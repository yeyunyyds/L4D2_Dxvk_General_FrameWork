// SPDX-License-Identifier: MIT
// Actual Vulkan validation of reusable 3-slot strict-source UI-alpha
// converter. Uses synthetic black/white + generated GPU images; does
// not claim the game produces an identical shadow draw replay yet.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_c03_blackwhite_gpu.h"
#include <array>
#include <memory>
#include <cstdint>
#include <vector>
using namespace ldgf_c03_blackwhite_gpu;
namespace {
void toReadable(VkCommandBuffer cmd,VkImage image,
                VkBuffer target,VkDeviceSize offset,
                VkImageLayout before=VK_IMAGE_LAYOUT_GENERAL){
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=before;
 b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 b.srcAccessMask=before==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL?
   VK_ACCESS_SHADER_READ_BIT:VK_ACCESS_SHADER_WRITE_BIT;
 b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(cmd,
   before==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL?
     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 VkBufferImageCopy r{};r.bufferOffset=offset;
 r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 r.imageExtent={W,H,1};
 vkCmdCopyImageToBuffer(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  target,1,&r);
}
}
int main(int argc,char** argv){
 try{
  if(argc!=2)throw std::runtime_error("usage: native-alpha file.spv");
  Driver d;
  const size_t bytes=size_t(W)*H*4u;
  std::array<std::unique_ptr<Image>,4> imgs;
  std::array<std::unique_ptr<Buffer>,4> upload;
  for(std::uint32_t i=0;i<4;++i){
   imgs[i]=std::make_unique<Image>(d,VK_FORMAT_R8G8B8A8_UNORM,
      VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
   upload[i]=std::make_unique<Buffer>(d,bytes);
   auto* data=static_cast<std::uint8_t*>(upload[i]->mapped);
   for(size_t k=0;k<bytes;k+=4){
    const std::uint8_t v=i==0?0u:i==1?255u:97u;
    data[k]=data[k+1]=data[k+2]=v;
    data[k+3]=255u;
   }
  }
  d.begin();
  for(std::uint32_t i=0;i<4;++i)
   imgs[i]->upload(*upload[i],true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  d.submit();
  std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
  const auto n=f.tellg();
  if(n<=0||n%4)throw std::runtime_error("SPIR-V absent");
  std::vector<std::uint32_t> code(size_t(n)/4u);
  f.seekg(0);f.read(reinterpret_cast<char*>(code.data()),n);
  if(!f)throw std::runtime_error("SPIR-V read failed");
  VkPhysicalDeviceMemoryProperties memory{};
  vkGetPhysicalDeviceMemoryProperties(d.physical,&memory);
  Source s{};s.device=d.device;s.physical=d.physical;s.queue=d.queue;
  s.family=d.family;s.width=W;s.height=H;s.format=VK_FORMAT_R8G8B8A8_UNORM;
  s.black=imgs[0]->image;s.white=imgs[1]->image;
  s.generated=imgs[2]->image;s.observedFinal=imgs[3]->image;
  s.blackLayout=s.whiteLayout=s.generatedLayout=s.observedFinalLayout=
      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  s.generation=9;s.epoch=3;s.serial=1;
  s.blackFenced=s.whiteFenced=s.generatedFenced=
      s.observedFinalFenced=s.privateOwnersHeld=true;
  auto& trace=s.witness;
  trace.generation=9;trace.epoch=3;trace.thread=27;trace.serial=1;
  trace.width=W;trace.height=H;trace.format=21;
  trace.stageUid=20;trace.firstAlphaUid=21;
  trace.lastDrawUid=22;trace.presentUid=23;
  trace.drawCount=trace.blackDraws=trace.whiteDraws=2;
  trace.originalDrawHash=trace.blackDrawHash=trace.whiteDrawHash=0x7c351u;
  trace.srcBlend=ldgf_c03_blackwhite::BlendSrcAlpha;
  trace.dstBlend=ldgf_c03_blackwhite::BlendInvSrcAlpha;
  trace.blendOp=ldgf_c03_blackwhite::BlendAdd;
  trace.colorWriteMask=ldgf_c03_blackwhite::AllChannels;
  trace.blendEnabled=trace.originalPresentSucceeded=true;
  trace.originalSourcePreserved=trace.privateBlackFenced=
    trace.privateWhiteFenced=true;
  if(!s.valid())throw std::runtime_error("strict native source rejected");
  Source wrong=s;wrong.witness.srgbWrite=true;
  if(wrong.valid())throw std::runtime_error("SRGB unsafe accepted");
  wrong=s;wrong.witness.blackDraws=1;
  if(wrong.valid())throw std::runtime_error("incomplete replay accepted");
  wrong=s;wrong.whiteFenced=false;
  if(wrong.valid())throw std::runtime_error("unfenced white accepted");
  wrong=s;wrong.generated=wrong.black;
  if(wrong.valid())throw std::runtime_error("aliased generated source accepted");
  wrong=s;wrong.observedFinal=wrong.white;
  if(wrong.valid())throw std::runtime_error("aliased game-final source accepted");
  wrong=s;wrong.observedFinalFenced=false;
  if(wrong.valid())throw std::runtime_error("unfenced game-final source accepted");
  Converter gpu;
  gpu.init(s,Ops::load(d.device,vkGetDeviceProcAddr),
           memory,code.data(),code.size());
  // Three independent GPU read commands, real Vulkan command buffers.
  VkCommandPool readerPool{};
  VkCommandPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  poolInfo.queueFamilyIndex=d.family;
  poolInfo.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  vkcheck(vkCreateCommandPool(d.device,&poolInfo,nullptr,&readerPool),
          "private reader command pool");
  std::array<VkCommandBuffer,3> readerCommands{};
  VkCommandBufferAllocateInfo alloc{
    VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  alloc.commandPool=readerPool;alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  alloc.commandBufferCount=3;
  vkcheck(vkAllocateCommandBuffers(d.device,&alloc,readerCommands.data()),
          "private reader allocate");
  Buffer read(d,bytes*3);
  Buffer masks(d,size_t(W)*H*3u);
  Buffer nativeUiBytes(d,bytes*3);
  std::uint32_t accepted=0,retired=0,deniedMaskPixels=0;
  std::uint32_t privateReaders=0,readerFences=0,earlyRetireDenied=0;
  std::uint32_t wrongFramePollDenied=0;
  for(std::uint32_t batch=0;batch<3;++batch){
   if(batch==2){
    // REAL game shadow Draws remain query/feedback-unverified.
    // Force compute replayProven=0 despite GPU source availability.
    s.researchOnlyUnproven=true;
    s.thirdIsOriginalPreHud=true;
    s.nativeShadowDrawsIssued=true;
    s.witness.feedbackRead=true;
    s.witness.shaderChangesByTarget=true;
    s.witness.originalSourcePreserved=false;
    if(s.valid()||!s.privateResearchValid())
     throw std::runtime_error("unverified native sources bypassed gate");
   }
   std::array<std::uint32_t,3> slots{};
   for(std::uint32_t i=0;i<3;++i){
    auto frame=batch*3u+i;
    s.serial=s.witness.serial=frame+1;
    s.witness.stageUid=20+4*frame;
    s.witness.firstAlphaUid=s.witness.stageUid+1;
    s.witness.lastDrawUid=s.witness.stageUid+2;
    s.witness.presentUid=s.witness.stageUid+3;
    if(gpu.submit(s,3.f/255.f,1.f/255.f,
         nullptr,nullptr,nullptr,slots[i])!=Result::Submitted)
      throw std::runtime_error("native shader submit failed");
    ++accepted;
   }
   Source overflowing=s;
   overflowing.serial=overflowing.witness.serial=s.serial+1;
   std::uint32_t badSlot=UINT32_MAX;
   if(gpu.submit(overflowing,3.f/255.f,1.f/255.f,
       nullptr,nullptr,nullptr,badSlot)!=Result::Backpressure)
    throw std::runtime_error("GPU 3-slot backpressure failed");
   vkcheck(vkQueueWaitIdle(d.queue),"fixture producer fences complete");
   vkcheck(vkResetCommandPool(d.device,readerPool,0),
           "reset completed private GPU reader command pool");
   for(std::uint32_t i=0;i<3;++i){
    Source item=s;item.serial=batch*3u+i+1;
    Source wrongFrame=item;wrongFrame.serial+=100;
    if(gpu.poll(slots[i],wrongFrame))
     throw std::runtime_error("wrong frame producer fence accepted");
    ++wrongFramePollDenied;
    Source wrongObserved=item;
    wrongObserved.observedFinal=wrongObserved.generated;
    if(gpu.poll(slots[i],wrongObserved))
     throw std::runtime_error("wrong original-final source accepted");
    if(!gpu.poll(slots[i],item))
     throw std::runtime_error("same-frame GPU producer fence missed");
    Output out{};
    if(!gpu.inspect(slots[i],out)||!out.fenceComplete||
       out.privateAlphaCandidateOnly!=(batch!=2)||
       out.generatedPresent||
       out.nativeLayerSubmitted||out.gameDrawsVerified||
       out.layout!=VK_IMAGE_LAYOUT_GENERAL||
       !out.premultipliedUi||!out.validMask||!out.composite||
       !out.premultipliedUiRgba8||
       out.nativeUiFormat!=VK_FORMAT_R8G8B8A8_UNORM||
       out.nativeUiLayout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL||
       out.nativeUiSharingMode!=VK_SHARING_MODE_EXCLUSIVE||
       out.nativeUiExactTopologyAtCreation||
       out.nativeUiFinalGpuReaderComplete||
       !out.nativeUiQuantizedFromFp16)
     throw std::runtime_error("GPU output invalid");
    if(out.researchPreviewOnly!=(batch==2)||
       out.alphaAuthorized||out.generatedPresent||
       out.thirdInputIsOriginalPreHud!=(batch==2))
     throw std::runtime_error("native provenance output flags mismatch");
    VkCommandBufferBeginInfo begin{
      VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkcheck(vkBeginCommandBuffer(readerCommands[i],&begin),
            "private GPU read begin");
    toReadable(readerCommands[i],out.composite,read.buffer,bytes*i);
    toReadable(readerCommands[i],out.premultipliedUiRgba8,
               nativeUiBytes.buffer,bytes*i,
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if(batch==2)
     toReadable(readerCommands[i],out.validMask,
                masks.buffer,size_t(W)*H*i);
    vkcheck(vkEndCommandBuffer(readerCommands[i]),
            "private GPU read end");
    if(gpu.queuePrivateUiRead(slots[i],wrongFrame,readerCommands[i])!=
       Result::Invalid)
     throw std::runtime_error("wrong-frame private GPU reader accepted");
    if(gpu.queuePrivateUiRead(slots[i],item,readerCommands[i])!=
       Result::Submitted)
     throw std::runtime_error("private GPU read submit failed");
    ++privateReaders;
    if(gpu.queuePrivateUiRead(slots[i],item,readerCommands[i])!=
       Result::Invalid)
     throw std::runtime_error("duplicate private GPU reader submitted");
    if(gpu.retire(slots[i],item))
     throw std::runtime_error("GPU reader output retired before final fence");
    ++earlyRetireDenied;
    if(gpu.pollPrivateUiRead(slots[i],wrongFrame))
     throw std::runtime_error("wrong-frame private reader fence accepted");
   }
   vkcheck(vkQueueWaitIdle(d.queue),"actual private GPU readers complete");
   for(std::uint32_t i=0;i<3;++i){
    Source item=s;item.serial=batch*3u+i+1;
    if(!gpu.pollPrivateUiRead(slots[i],item))
     throw std::runtime_error("private final GPU read fence not signaled");
    ++readerFences;
   }
   const auto* values=static_cast<const std::uint8_t*>(read.mapped);
   const auto* overlay=static_cast<const std::uint8_t*>(nativeUiBytes.mapped);
   for(size_t k=0;k<bytes*3;k+=4){
    if(values[k]!=97||values[k+1]!=97||values[k+2]!=97||
       values[k+3]!=255)
     throw std::runtime_error("transparent UI changed generated pixels");
    // Transparent black/white replay and unproven source MUST stay
    // transparent in the new RGBA8 image, not become an opaque HUD.
    if(overlay[k]||overlay[k+1]||overlay[k+2]||overlay[k+3])
     throw std::runtime_error("native RGBA8 leaked an unproven UI pixel");
   }
   if(batch==2){
    const auto* mask=static_cast<const std::uint8_t*>(masks.mapped);
    for(size_t k=0;k<size_t(W)*H*3u;++k){
     if(mask[k])throw std::runtime_error(
       "unproven native GPU preview exposed UI alpha");
     ++deniedMaskPixels;
    }
   }
   for(std::uint32_t i=0;i<3;++i){
    Source item=s;item.serial=batch*3u+i+1;
    if(!gpu.retire(slots[i],item))
     throw std::runtime_error("GPU color slot retired early");
    ++retired;
   }
  }
  const auto reused=gpu.reused();
  if(accepted!=9||retired!=9||reused!=6||
     privateReaders!=9||readerFences!=9||
     earlyRetireDenied!=9||wrongFramePollDenied!=9||
     deniedMaskPixels!=size_t(W)*H*3u||gpu.occupied()||
     !gpu.closeOnLiveDevice(true)||validationErrors.load())
   throw std::runtime_error("native alpha GPU lifecycle failed");
  vkDestroyCommandPool(d.device,readerPool,nullptr);
  std::cout<<"LDGF_C03_ALPHA_NATIVE_CONVERTER_PASS"
           <<" gpu_dispatches=9 retired=9 resident_slots=3 reused=6"
           <<" pixels_checked="<<3u*W*H*3u
           <<" unproven_alpha_mask_zero_pixels="<<deniedMaskPixels
           <<" native_rgba8_slots_fenced=9 rgba8_invalid_ui_zero=1"
           <<" native_ui_shader_read_layout=1"
           <<" private_gpu_readers_queued=9"
           <<" independent_private_reader_fences=9"
           <<" early_gpu_reader_recycles_denied=9"
           <<" wrong_frame_poll_denied=9"
           <<" independent_final_source_checked=9"
           <<" no_exact_consumer_sharing_claim=1"
           <<" input_replay_proof_required=1"
           <<" no_generated_present=1 validation_errors=0\n";
  return 0;
 }catch(const std::exception& ex){
  std::cerr<<"LDGF_C03_ALPHA_NATIVE_CONVERTER_FAIL "<<ex.what()<<'\n';
  return 1;
 }
}
