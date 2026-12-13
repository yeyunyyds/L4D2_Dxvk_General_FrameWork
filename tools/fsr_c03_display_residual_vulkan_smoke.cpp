// SPDX-License-Identifier: MIT
// REAL headless Vulkan proof for C03 signed display-color residual path.
// Synthetic RGBA8 sources exercise the EXACT converter and GLSL that
// the native Windows Host can load. No HUD alpha certification or Present.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_c03_display_gpu.h"
#include <array>
#include <cmath>
#include <memory>
#include <cstdint>
#include <fstream>
#include <vector>
namespace {
using namespace ldgf_c03_display_gpu;
constexpr std::uint32_t Frames=6,Batch=3;
constexpr std::uint32_t R0=60,G0=100,B0=140;
constexpr std::uint32_t R1=170,G1=50,B1=140;
constexpr std::uint32_t X0=32,X1=64,Y0=25,Y1=51;
constexpr std::uint32_t Changed=(X1-X0)*(Y1-Y0);
bool inside(std::uint32_t x,std::uint32_t y){
 return x>=X0&&x<X1&&y>=Y0&&y<Y1;
}
void fill(Buffer& upload,bool changed){
 auto* bytes=reinterpret_cast<std::uint8_t*>(upload.mapped);
 for(std::uint32_t y=0;y<H;++y)
  for(std::uint32_t x=0;x<W;++x){
   const auto off=(y*W+x)*4;
   const bool modified=changed&&inside(x,y);
   bytes[off+0]=modified?R1:R0;
   bytes[off+1]=modified?G1:G0;
   bytes[off+2]=modified?B1:B0;
   bytes[off+3]=255;
  }
}
void barrier(VkCommandBuffer cmd,VkImage image,VkImageLayout from,
 VkImageLayout to,VkAccessFlags src,VkAccessFlags dst,
 VkPipelineStageFlags a,VkPipelineStageFlags b){
 VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 m.image=image;m.oldLayout=from;m.newLayout=to;
 m.srcAccessMask=src;m.dstAccessMask=dst;
 m.srcQueueFamilyIndex=m.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 m.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(cmd,a,b,0,0,nullptr,0,nullptr,1,&m);
}
void readImage(VkCommandBuffer cmd,VkImage image,Buffer& out,
               VkDeviceSize offset){
 barrier(cmd,image,VK_IMAGE_LAYOUT_GENERAL,
   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
   VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkBufferImageCopy region{};
 region.bufferOffset=offset;
 region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 region.imageExtent={W,H,1};
 vkCmdCopyImageToBuffer(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
     out.buffer,1,&region);
 barrier(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
   VK_IMAGE_LAYOUT_GENERAL,
   VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_WRITE_BIT,
   VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
}
} // namespace
int main(int argc,char** argv){
 try {
  if(argc!=2)throw std::runtime_error("usage: smoke <c03 SPIR-V>");
  Driver d;
  const size_t pixels=size_t(W)*H;
  const size_t colorBytes=pixels*4u;
  std::array<std::unique_ptr<Image>,Frames*2> sources{};
  std::array<std::unique_ptr<Buffer>,Frames*2> uploads{};
  for(std::uint32_t i=0;i<Frames*2;++i){
   sources[i]=std::make_unique<Image>(d,VK_FORMAT_R8G8B8A8_UNORM,
       VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
   uploads[i]=std::make_unique<Buffer>(d,colorBytes);
   fill(*uploads[i],i%2==1);
  }
  d.begin();
  for(std::uint32_t i=0;i<Frames*2;++i)
   sources[i]->upload(*uploads[i],true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  d.submit(); // Preflight only: synthetic producer GPU upload.
  std::ifstream file(argv[1],std::ios::binary|std::ios::ate);
  const auto bytes=file.tellg();
  if(bytes<=0||bytes>4*1024*1024||bytes%4)
   throw std::runtime_error("C03 shader read");
  std::vector<std::uint32_t> words(size_t(bytes)/4);
  file.seekg(0);file.read(reinterpret_cast<char*>(words.data()),bytes);
  if(!file)throw std::runtime_error("shader short read");
  VkPhysicalDeviceMemoryProperties props{};
  vkGetPhysicalDeviceMemoryProperties(d.physical,&props);
  Source s{};
  s.device=d.device;s.physical=d.physical;s.queue=d.queue;s.family=d.family;
  s.width=W;s.height=H;s.format=VK_FORMAT_R8G8B8A8_UNORM;
  s.beforeLayout=s.finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  s.generation=2;s.epoch=9;s.stageUid=100;s.alphaUid=101;
  s.presentUid=102;s.serial=1;
  s.originalPresentSucceeded=s.bothCopiesFenced=s.privateOwnersHeld=true;
  s.before=sources[0]->image;s.final=sources[1]->image;
  if(!s.valid())throw std::runtime_error("valid source refused");
  Source bad=s;bad.final=bad.before;
  if(bad.valid())throw std::runtime_error("aliased source accepted");
  bad=s;bad.originalPresentSucceeded=false;
  if(bad.valid())throw std::runtime_error("failed Present accepted");
  bad=s;bad.bothCopiesFenced=false;
  if(bad.valid())throw std::runtime_error("unfenced source accepted");
  bad=s;bad.beforeLayout=VK_IMAGE_LAYOUT_GENERAL;
  if(bad.valid())throw std::runtime_error("layout mismatch accepted");
  Converter converter;
  converter.init(s,Ops::load(d.device,vkGetDeviceProcAddr),
                 props,words.data(),words.size());
  const size_t deltaBytes=pixels*8u,maskBytes=pixels;
  Buffer replay(d,colorBytes*Batch);
  Buffer residual(d,deltaBytes*Batch);
  Buffer mask(d,maskBytes*Batch);
  std::uint32_t accepted=0,retired=0,reused=0,validPixels=0,changedPixels=0;
  for(std::uint32_t batch=0;batch<2;++batch){
   std::array<std::uint32_t,Batch> slots{};
   for(std::uint32_t i=0;i<Batch;++i){
    const auto frame=batch*Batch+i;
    s.before=sources[frame*2]->image;
    s.final=sources[frame*2+1]->image;
    s.stageUid=100+frame*4;
    s.alphaUid=s.stageUid+1;
    s.presentUid=s.stageUid+2;
    s.serial=frame+1;
    if(converter.submit(s,2.f/255.f,nullptr,nullptr,nullptr,slots[i])
       !=Result::Submitted)
      throw std::runtime_error("C03 3-slot submit rejected");
    ++accepted;
   }
   std::uint32_t fourth=UINT32_MAX;
   Source duplicate=s;duplicate.serial++;
   if(converter.submit(duplicate,2.f/255.f,nullptr,nullptr,nullptr,fourth)
      !=Result::Backpressure)
    throw std::runtime_error("C03 did not enforce 3-slot backpressure");
   vkcheck(vkQueueWaitIdle(d.queue),"GPU compute fixture wait");
   d.begin();
   for(std::uint32_t i=0;i<Batch;++i){
    if(!converter.poll(slots[i],s))
     throw std::runtime_error("C03 source GPU fence did not retire");
    Output o{};
    if(!converter.inspect(slots[i],o)||!o.fenceComplete||
       o.layout!=VK_IMAGE_LAYOUT_GENERAL||!o.sourceReplayOnly||
       o.hudCertified||o.overlayAlphaCertified||o.generatedPresent||
       !o.residual||!o.replay||!o.mask||
       o.replay==o.residual||o.replay==o.mask||o.residual==o.mask)
      throw std::runtime_error("C03 output ownership claim invalid");
    readImage(d.cmd,o.replay,replay,colorBytes*i);
    readImage(d.cmd,o.residual,residual,deltaBytes*i);
    readImage(d.cmd,o.mask,mask,maskBytes*i);
   }
   d.submit();
   for(std::uint32_t i=0;i<Batch;++i){
    const auto* colors=static_cast<const std::uint8_t*>(replay.mapped)+
      colorBytes*i;
    const auto* masks=static_cast<const std::uint8_t*>(mask.mapped)+
      maskBytes*i;
    const auto* deltas=reinterpret_cast<const std::uint16_t*>(
      static_cast<const std::uint8_t*>(residual.mapped)+deltaBytes*i);
    std::uint32_t count=0;
    for(std::uint32_t y=0;y<H;++y)
     for(std::uint32_t x=0;x<W;++x){
      const size_t j=size_t(y)*W+x,off=j*4;
      const bool changed=inside(x,y);
      const auto expectedR=changed?R1:R0;
      const auto expectedG=changed?G1:G0;
      if(colors[off]!=expectedR||colors[off+1]!=expectedG||
         colors[off+2]!=B0||colors[off+3]!=255)
       throw std::runtime_error("C03 GPU source replay mismatch");
      if(masks[j]!=(changed?255:0))
       throw std::runtime_error("C03 GPU changed-region mask mismatch");
      if(changed){
       if((deltas[off]&0x8000u)||!(deltas[off+1]&0x8000u)||
          deltas[off+2]||deltas[off+3])
        throw std::runtime_error("C03 GPU signed color delta mismatch");
       ++count;
      }else if(deltas[off]||deltas[off+1]||
                deltas[off+2]||deltas[off+3])
       throw std::runtime_error("C03 non-UI residual not zero");
      ++validPixels;
     }
    if(count!=Changed)throw std::runtime_error("C03 changed pixels count");
    changedPixels+=count;
    Source item=s;item.serial=batch*Batch+i+1;
    if(!converter.retire(slots[i],item))
      throw std::runtime_error("C03 conversion slot refused retirement");
    ++retired;
   }
  }
  if(!converter.closeOnLiveDevice(true))
   throw std::runtime_error("C03 GPU resource teardown refused");
  if(accepted!=Frames||retired!=Frames||validPixels!=Frames*pixels||
     changedPixels!=Frames*Changed||converter.reused()!=3||
     converter.occupied()!=0||validationErrors.load()!=0)
   throw std::runtime_error("C03 replay/mask/ownership regression");
  std::cout<<"LDGF_C03_DISPLAY_RESIDUAL_GPU_PASS"
           <<" gpu_dispatches="<<accepted<<" retired="<<retired
           <<" private_slots=3 reused="<<converter.reused()
           <<" source_replay_pixels="<<validPixels
           <<" changed_mask_pixels="<<changedPixels
           <<" signed_residual=1 hud_alpha_certified=0"
           <<" native_layer_present=0 validation_errors=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<"LDGF_C03_DISPLAY_RESIDUAL_GPU_FAIL "<<e.what()<<'\n';
  return 1;
 }
}
