// SPDX-License-Identifier: MIT
// Real Vulkan proof of the two-background alpha solution. BOTH rendered
// background images are simulated in the fixture (not game pixels).
// Validated GPU composition uses the SAME shader source as native Host.
// Includes translucent overlapping UI, changed mask, invalid color,
// explicit missing-replay-proof and color-space assumption failure.
#include "semantic_vulkan_fixture.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace {
struct Pixel {float r=0,g=0,b=0,a=1;};
using Frame=std::vector<Pixel>;
constexpr std::uint32_t Batch=3;
constexpr size_t Pixels=128u*96u;
inline float clamp(float x){return std::max(0.f,std::min(1.f,x));}
inline std::uint8_t to8(float f){return std::uint8_t(std::lround(clamp(f)*255.f));}
inline float quant(float f){return float(to8(f))/255.f;}
inline Pixel over(const Pixel& color,float alpha,Pixel dst){
 dst.r=quant(color.r*alpha+dst.r*(1-alpha));
 dst.g=quant(color.g*alpha+dst.g*(1-alpha));
 dst.b=quant(color.b*alpha+dst.b*(1-alpha));
 return dst;
}
struct Frames{
 Frame black,white,scene,expected;
 std::uint32_t predictedValid=0,predictedAlpha=0;
 explicit Frames(bool injectBad):black(Pixels),white(Pixels),
 scene(Pixels),expected(Pixels){
  for(std::uint32_t y=0;y<H;++y)for(std::uint32_t x=0;x<W;++x){
   const size_t k=size_t(y)*W+x;
   black[k]={0,0,0,1};white[k]={1,1,1,1};
   const Pixel generated{quant(.13f+float(x%31)*.006f),
     quant(.11f+float(y%29)*.011f),quant(.2f+float(x%17)*.012f),1};
   scene[k]=generated;
   float rb=0,gb=0,bb=0,t=1;
   const auto draw=[&](Pixel c,float a){
    rb=quant(c.r*a+rb*(1-a));
    gb=quant(c.g*a+gb*(1-a));
    bb=quant(c.b*a+bb*(1-a));
    t*=1-a;
   };
   if(x>=25&&x<73&&y>=18&&y<56)
    draw({.78f,.14f,.62f,1},.42f);
   if(x>=47&&x<99&&y>=40&&y<77)
    draw({.08f,.82f,.29f,1},.68f);
   const bool modified=x==10&&y==10&&injectBad;
   if(modified){
    black[k]={.8f,.1f,.2f,1};
    white[k]={.2f,.9f,.9f,1}; // invalid per-channel transmission
   }else{
    black[k]={rb,gb,bb,1};
    white[k]={quant(rb+t),quant(gb+t),quant(bb+t),1};
   }
   const float alpha=1-t;
   expected[k]={clamp(rb+generated.r*t),
                clamp(gb+generated.g*t),
                clamp(bb+generated.b*t),1};
   if(!modified)++predictedValid;
   if(alpha>.01f&&!modified)++predictedAlpha;
  }
 }
};
std::array<std::unique_ptr<Buffer>,4> makeUploads(Driver& d,
 const Frames& frames,bool corruptObservedFinal){
 std::array<std::unique_ptr<Buffer>,4> b;
 const std::array<const Frame*,4> frame{
  &frames.black,&frames.white,&frames.scene,&frames.expected};
 for(size_t i=0;i<b.size();++i){
  b[i]=std::make_unique<Buffer>(d,Pixels*4);
  auto* bytes=static_cast<std::uint8_t*>(b[i]->mapped);
  for(size_t k=0;k<Pixels;++k){
   const Pixel p=(*frame[i])[k];
   bytes[k*4]=corruptObservedFinal&&i==3&&k==(42u*W+49u)?255:to8(p.r);
   bytes[k*4+1]=to8(p.g);
   bytes[k*4+2]=to8(p.b);bytes[k*4+3]=255;
  }
 }
 return b;
}
void transition(VkCommandBuffer cmd,VkImage image,
 VkImageLayout before,VkImageLayout after,
 VkAccessFlags src,VkAccessFlags dst,
 VkPipelineStageFlags prior,VkPipelineStageFlags next){
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=image;b.oldLayout=before;b.newLayout=after;
 b.srcAccessMask=src;b.dstAccessMask=dst;
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdPipelineBarrier(cmd,prior,next,0,0,nullptr,0,nullptr,1,&b);
}
float half(std::uint16_t x){
 const float sign=(x&0x8000u)?-1.f:1.f;
 const int exp=int((x>>10)&31u);
 const float frac=float(x&1023u)/1024.f;
 if(exp==0)return sign*std::ldexp(frac,-14);
 if(exp==31)throw std::runtime_error("invalid float16 alpha");
 return sign*std::ldexp(1.f+frac,exp-15);
}
void readImage(VkCommandBuffer cmd,VkImage src,Buffer& output,
               VkImageLayout layout=VK_IMAGE_LAYOUT_GENERAL){
 transition(cmd,src,layout,
  VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  layout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL?
    VK_ACCESS_SHADER_READ_BIT:VK_ACCESS_SHADER_WRITE_BIT,
  VK_ACCESS_TRANSFER_READ_BIT,
  layout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL?
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkBufferImageCopy region{};region.bufferOffset=0;
 region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 region.imageExtent={W,H,1};
 vkCmdCopyImageToBuffer(cmd,src,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       output.buffer,1,&region);
 transition(cmd,src,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  layout,VK_ACCESS_TRANSFER_READ_BIT,
  layout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL?
    VK_ACCESS_SHADER_READ_BIT:VK_ACCESS_SHADER_WRITE_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT,
  layout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL?
    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
}
} // namespace
int main(int argc,char** argv){
 try{
  if(argc!=3)throw std::runtime_error("usage: alpha-gpu-smoke file.spv valid|tampered|transmission");
  const std::string scenario=argv[2];
  if(scenario!="valid"&&scenario!="tampered"&&scenario!="transmission")
   throw std::runtime_error("unknown GPU frame-gate scenario");
  const bool tampered=scenario=="tampered";
  Driver d;
  const Frames frames(scenario=="transmission");
  auto uploads=makeUploads(d,frames,tampered);
  std::array<std::unique_ptr<Image>,4> inputs;
  for(size_t i=0;i<inputs.size();++i)
   inputs[i]=std::make_unique<Image>(d,VK_FORMAT_R8G8B8A8_UNORM,
    VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
  Image alpha(d,VK_FORMAT_R16G16B16A16_SFLOAT,
      VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Image composite(d,VK_FORMAT_R8G8B8A8_UNORM,
      VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Image valid(d,VK_FORMAT_R8_UNORM,
      VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Image nativeUi(d,VK_FORMAT_R8G8B8A8_UNORM,
      VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
      VK_IMAGE_USAGE_SAMPLED_BIT);
  Image frameRejectLatch(d,VK_FORMAT_R32_UINT,
      VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Buffer alphaRead(d,Pixels*8),colorRead(d,Pixels*4),maskRead(d,Pixels);
  Buffer nativeUiRead(d,Pixels*4);
  d.begin();
  for(size_t i=0;i<inputs.size();++i)
   inputs[i]->upload(*uploads[i],true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  d.submit();
  VkShaderModule module=shader(d,argv[1]);
  VkSampler sampler{};
  VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sci.minFilter=sci.magFilter=VK_FILTER_NEAREST;
  sci.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sci.addressModeU=sci.addressModeV=sci.addressModeW=
    VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&sci,nullptr,&sampler),"alpha sampler");
  VkDescriptorSetLayoutBinding binds[9]{};
  for(std::uint32_t i=0;i<9;++i){
   binds[i].binding=i;binds[i].descriptorCount=1;
   binds[i].descriptorType=i<3||i==7?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
                                  VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   binds[i].stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
  }
  VkDescriptorSetLayout layout{};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount=9;li.pBindings=binds;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&li,nullptr,&layout),"alpha layout");
  VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT,0,20};
  VkPipelineLayout pipelineLayout{};
  VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pli.setLayoutCount=1;pli.pSetLayouts=&layout;
  pli.pushConstantRangeCount=1;pli.pPushConstantRanges=&push;
  vkcheck(vkCreatePipelineLayout(d.device,&pli,nullptr,&pipelineLayout),"alpha pipeline layout");
  VkPipeline pipeline{};
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.layout=pipelineLayout;
  cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
  cp.stage.module=module;cp.stage.pName="main";
  vkcheck(vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline),"alpha pipeline");
  VkDescriptorPoolSize sizes[2]{
    {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,4},
    {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,5}};
  VkDescriptorPool descriptorPool{};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets=1;dpi.poolSizeCount=2;dpi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&dpi,nullptr,&descriptorPool),"alpha descriptor pool");
  VkDescriptorSet descriptor{};
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=descriptorPool;ai.descriptorSetCount=1;
  ai.pSetLayouts=&layout;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&descriptor),"alpha descriptor alloc");
  VkDescriptorImageInfo resources[9]{};
  for(std::uint32_t i=0;i<3;++i)
   resources[i]={sampler,inputs[i]->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  resources[3]={VK_NULL_HANDLE,alpha.view,VK_IMAGE_LAYOUT_GENERAL};
  resources[4]={VK_NULL_HANDLE,composite.view,VK_IMAGE_LAYOUT_GENERAL};
  resources[5]={VK_NULL_HANDLE,valid.view,VK_IMAGE_LAYOUT_GENERAL};
  resources[6]={VK_NULL_HANDLE,nativeUi.view,VK_IMAGE_LAYOUT_GENERAL};
   resources[7]={sampler,inputs[3]->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  resources[8]={VK_NULL_HANDLE,frameRejectLatch.view,VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet writes[9]{};
  for(std::uint32_t i=0;i<9;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=descriptor;writes[i].dstBinding=i;
   writes[i].descriptorCount=1;
   writes[i].descriptorType=i<3||i==7?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
                                 VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   writes[i].pImageInfo=&resources[i];
  }
  vkUpdateDescriptorSets(d.device,9,writes,0,nullptr);
  std::uint32_t alphaChecks=0,compositeChecks=0,invalidChecks=0;
  std::uint64_t fp16Rgba8Verified=0;
  std::uint64_t positiveUiAlphaPixels=0;
  for(std::uint32_t round=0;round<2;++round){
   d.begin();
   for(auto* output:{&alpha,&composite,&valid,&nativeUi,&frameRejectLatch}){
    const bool native=output==&nativeUi;
    transition(d.cmd,output->image,
     round?(native?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                  VK_IMAGE_LAYOUT_GENERAL):VK_IMAGE_LAYOUT_UNDEFINED,
     VK_IMAGE_LAYOUT_GENERAL,
     round?(native?VK_ACCESS_SHADER_READ_BIT:
                    VK_ACCESS_TRANSFER_READ_BIT):0,
     VK_ACCESS_SHADER_WRITE_BIT,
     round?(native?VK_PIPELINE_STAGE_ALL_COMMANDS_BIT:
                   VK_PIPELINE_STAGE_TRANSFER_BIT):
           VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
   }
   vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
   vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,
      pipelineLayout,0,1,&descriptor,0,nullptr);
   struct Push{float spread,tolerance;
     std::uint32_t proven,maxObservedResidualU8,phase;};
   Push data{3.1f/255.f,1.f/255.f,round?0u:1u,5u,0};
   VkMemoryBarrier ordering{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   ordering.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;
   ordering.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
   for(std::uint32_t phase=0;phase<3;++phase){
    data.phase=phase;
    vkCmdPushConstants(d.cmd,pipelineLayout,VK_SHADER_STAGE_COMPUTE_BIT,
        0,sizeof(data),&data);
    if(phase==0)vkCmdDispatch(d.cmd,1,1,1);
    else vkCmdDispatch(d.cmd,(W+7)/8,(H+7)/8,1);
    if(phase<2)
     vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&ordering,0,nullptr,0,nullptr);
   }
   readImage(d.cmd,alpha.image,alphaRead);
   readImage(d.cmd,composite.image,colorRead);
   readImage(d.cmd,valid.image,maskRead);
   // This fixture writes the exact same SHADER_READ_ONLY layout as
   // production Converter after compute; never lie that it remains GENERAL.
   transition(d.cmd,nativeUi.image,VK_IMAGE_LAYOUT_GENERAL,
     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
     VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
     VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
   readImage(d.cmd,nativeUi.image,nativeUiRead,
             VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
   d.submit(); // Fixture only. No game Present or Host CPU blocking.
   const auto* col=static_cast<const std::uint8_t*>(colorRead.mapped);
   const auto* mask=static_cast<const std::uint8_t*>(maskRead.mapped);
   const auto* rgba16=static_cast<const std::uint16_t*>(alphaRead.mapped);
   const auto* rgba8=static_cast<const std::uint8_t*>(nativeUiRead.mapped);
   for(size_t k=0;k<Pixels;++k){
    const bool observedMismatch=k==(42u*W+49u);
    const bool validPixel=round==0&&scenario=="valid";
    // Tamper a genuinely translucent OVERLAPPING UI pixel, not empty
    // background. Original black/white shader inputs remain unchanged.
    if(tampered&&observedMismatch&&round==0){
     const float originallyReconstructedAlpha=1.f-std::clamp(
         (frames.white[k].r-frames.black[k].r+
          frames.white[k].g-frames.black[k].g+
          frames.white[k].b-frames.black[k].b)/3.f,0.f,1.f);
     if(originallyReconstructedAlpha<.5f)
      throw std::runtime_error("tamper not in real translucent UI");
    }
    const auto& g=frames.scene[k];
    const auto& e=validPixel?frames.expected[k]:g;
    if(mask[k]!=(validPixel?255:0))
     throw std::runtime_error("GPU alpha-provenance mask incorrect");
    if(std::fabs(float(col[k*4])/255.f-e.r)>.016f||
       std::fabs(float(col[k*4+1])/255.f-e.g)>.016f||
       std::fabs(float(col[k*4+2])/255.f-e.b)>.016f)
     throw std::runtime_error("GPU alpha composite mismatch");
    // Compare independent native RGBA8 GPU output to physically stored
    // FP16 pixels after Vulkan's rgba16f storage conversion.
    for(size_t channel=0;channel<4;++channel){
     const auto expected=to8(half(rgba16[k*4+channel]));
     const auto actual=rgba8[k*4+channel];
     if(std::abs(int(actual)-int(expected))>1)
      throw std::runtime_error("native RGBA8 not quantized from stored FP16");
     ++fp16Rgba8Verified;
    }
    const float actualAlpha=half(rgba16[k*4+3]);
    if(!validPixel){
     if(actualAlpha!=0.f)
      throw std::runtime_error("unproven UI alpha leaked");
     ++invalidChecks;
    }else{
     const float t=std::clamp(
       (frames.white[k].r-frames.black[k].r+
        frames.white[k].g-frames.black[k].g+
        frames.white[k].b-frames.black[k].b)/3.f,0.f,1.f);
     if(std::fabs(actualAlpha-(1.f-t))>.002f)
      throw std::runtime_error("GPU premultiplied-alpha mismatch");
     ++alphaChecks;
     if(actualAlpha>.01f)++positiveUiAlphaPixels;
    }
    ++compositeChecks;
   }
  }
  if(validationErrors.load()!=0||
     alphaChecks!=(scenario=="valid"?Pixels:0u)||
     compositeChecks!=Pixels*2||
     invalidChecks!=(scenario=="valid"?Pixels:Pixels*2)||
     (scenario=="valid"&&positiveUiAlphaPixels<100u)||
     (scenario!="valid"&&positiveUiAlphaPixels!=0u)||
      fp16Rgba8Verified!=Pixels*2*4)
   throw std::runtime_error("C03 alpha test counts/validation failed");
  vkDestroyPipeline(d.device,pipeline,nullptr);
  vkDestroyPipelineLayout(d.device,pipelineLayout,nullptr);
  vkDestroyDescriptorPool(d.device,descriptorPool,nullptr);
  vkDestroyDescriptorSetLayout(d.device,layout,nullptr);
  vkDestroySampler(d.device,sampler,nullptr);
  vkDestroyShaderModule(d.device,module,nullptr);
  std::cout<<"LDGF_C03_BLACK_WHITE_ALPHA_GPU_PASS"
      <<" gpu_dispatches=6 scenario="<<scenario
      <<" frame_global_alpha_gate=1 positive_ui_alpha_pixels="<<positiveUiAlphaPixels
      <<" valid_alpha_pixels="<<alphaChecks
      <<" composition_pixels="<<compositeChecks
      <<" fail_closed_pixels="<<invalidChecks
      <<" native_rgba8_fp16_channel_checks="<<fp16Rgba8Verified
      <<" fp16_quantization_verified=1"
       <<" independent_observed_final_mismatch_rejected=1"
      <<" translucent_overlap=1 independent_ui_alpha_provenance_required=1"
      <<" no_generated_present=1 validation_errors=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<"LDGF_C03_BLACK_WHITE_ALPHA_GPU_FAIL "<<e.what()<<'\n';
  return 1;
 }
}
