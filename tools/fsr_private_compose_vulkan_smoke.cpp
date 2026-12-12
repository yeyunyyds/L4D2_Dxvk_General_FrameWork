// SPDX-License-Identifier: MIT
// Independent native Vulkan validation of the exact private Host shader.
// No FSR SDK, L4D2, D3D9 swapchain, HUD or frame presentation is used.
#include "semantic_vulkan_fixture.h"
#include <fstream>
#include <iterator>
#include <cstdint>
#include <vector>
static std::vector<uint32_t> shader(const char* path){
 std::ifstream file(path,std::ios::binary);
 if(!file)throw std::runtime_error("private compose SPIR-V missing");
 std::vector<char> bytes((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
 if(bytes.size()<20||bytes.size()%4)
  throw std::runtime_error("private compose SPIR-V size invalid");
 std::vector<uint32_t> code(bytes.size()/4);
 std::memcpy(code.data(),bytes.data(),bytes.size());
 if(code[0]!=0x07230203u)throw std::runtime_error("private SPIR-V magic");
 return code;
}
int main(int argc,char** argv){
 try{
  if(argc!=2)throw std::runtime_error("usage: private-compose-smoke shader.spv");
  W=128;H=96;
  Driver d(true,true);
  constexpr uint32_t bytesPerPixel=4;
  const VkDeviceSize bytes=VkDeviceSize(W)*H*bytesPerPixel;
  Image src(d,VK_FORMAT_R8G8B8A8_UNORM,
    VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
  Image dst(d,VK_FORMAT_R8G8B8A8_UNORM,
    VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  Buffer upload(d,bytes),readback(d,bytes);
  auto* raw=static_cast<uint8_t*>(upload.mapped);
  for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x){
   const uint32_t n=(y*W+x)*4u;
   raw[n]=uint8_t(x*2u);
   raw[n+1]=uint8_t(y*2u);
   raw[n+2]=uint8_t((x+y)&255u);
   raw[n+3]=0; // The bug observed in real SDK output, not usable display alpha.
  }
  VkDescriptorSetLayoutBinding bindings[2]{};
  for(uint32_t i=0;i<2;++i)
   bindings[i]={i,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,
                VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  dl.bindingCount=2;dl.pBindings=bindings;
  VkDescriptorSetLayout setLayout{};
  vkcheck(vkCreateDescriptorSetLayout(d.device,&dl,nullptr,&setLayout),
          "compose descriptor set layout");
  VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,2};
  VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  dpi.maxSets=1;dpi.poolSizeCount=1;dpi.pPoolSizes=&ps;
  VkDescriptorPool pool{};
  vkcheck(vkCreateDescriptorPool(d.device,&dpi,nullptr,&pool),
          "compose descriptor pool");
  VkDescriptorSetAllocateInfo da{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  da.descriptorPool=pool;da.descriptorSetCount=1;da.pSetLayouts=&setLayout;
  VkDescriptorSet set{};
  vkcheck(vkAllocateDescriptorSets(d.device,&da,&set),"compose descriptors");
  VkDescriptorImageInfo infos[2]{};
  infos[0].imageView=src.view;infos[0].imageLayout=VK_IMAGE_LAYOUT_GENERAL;
  infos[1].imageView=dst.view;infos[1].imageLayout=VK_IMAGE_LAYOUT_GENERAL;
  VkWriteDescriptorSet writes[2]{};
  for(uint32_t i=0;i<2;++i){
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   writes[i].dstSet=set;writes[i].dstBinding=i;
   writes[i].descriptorCount=1;
   writes[i].descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   writes[i].pImageInfo=&infos[i];
  }
  vkUpdateDescriptorSets(d.device,2,writes,0,nullptr);
  VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT,0,8};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&setLayout;
  pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pr;
  VkPipelineLayout layout{};
  vkcheck(vkCreatePipelineLayout(d.device,&pl,nullptr,&layout),
          "compose pipeline layout");
  const auto code=shader(argv[1]);
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  sm.codeSize=code.size()*sizeof(uint32_t);sm.pCode=code.data();
  VkShaderModule module{};
  vkcheck(vkCreateShaderModule(d.device,&sm,nullptr,&module),
          "compose shader module");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  cp.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,
            VK_SHADER_STAGE_COMPUTE_BIT,module,"main",nullptr};
  cp.layout=layout;
  VkPipeline pipeline{};
  vkcheck(vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,
          &cp,nullptr,&pipeline),"compose compute pipeline");
  d.begin();
  src.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
    0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy full{};
  full.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  full.imageExtent={W,H,1};
  vkCmdCopyBufferToImage(d.cmd,upload.buffer,src.image,
    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&full);
  src.transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,
    VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  dst.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
    0,VK_ACCESS_SHADER_WRITE_BIT,
    VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,
    layout,0,1,&set,0,nullptr);
  uint32_t extent[2]{W,H};
  vkCmdPushConstants(d.cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,
                     0,sizeof(extent),extent);
  vkCmdDispatch(d.cmd,(W+7u)/8u,(H+7u)/8u,1);
  dst.transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
    VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  vkCmdCopyImageToBuffer(d.cmd,dst.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         readback.buffer,1,&full);
  d.submit();
  const auto* got=static_cast<const uint8_t*>(readback.mapped);
  uint32_t equal=0,opaque=0;
  for(uint32_t n=0;n<W*H;++n){
   const uint32_t q=n*4u;
   if(got[q]==raw[q]&&got[q+1]==raw[q+1]&&got[q+2]==raw[q+2])
    ++equal;
   if(got[q+3]==255u)++opaque;
  }
  vkDestroyPipeline(d.device,pipeline,nullptr);
  vkDestroyShaderModule(d.device,module,nullptr);
  vkDestroyPipelineLayout(d.device,layout,nullptr);
  vkDestroyDescriptorPool(d.device,pool,nullptr);
  vkDestroyDescriptorSetLayout(d.device,setLayout,nullptr);
  if(equal!=W*H||opaque!=W*H||validationErrors.load())
   throw std::runtime_error("private full-image compose RGB/alpha Vulkan validation failed");
  std::cout<<"LDGF_PRIVATE_COMPOSE_VULKAN_PASS pixels="<<W*H
           <<" rgb_matched="<<equal<<" alpha_opaque="<<opaque
           <<" validation_errors=0 game_present_modified=0\n";
  return 0;
 }catch(const std::exception& e){
  std::cerr<<e.what()<<'\n';return 1;
 }
}
