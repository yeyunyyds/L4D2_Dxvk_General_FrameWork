// Synthetic Vulkan oracle for scene-to-Present candidate HUD difference.
// This is NOT proof of correct real game Pre-UI render phases.
#include "semantic_vulkan_fixture.h"
#include <array>
#include <cstring>
namespace {
struct Params{uint32_t w,h;float threshold;uint32_t reserved;};
struct MaskPipeline{
 Driver& d;VkSampler sampler{};VkDescriptorSetLayout sl{};VkDescriptorPool pool{};
 VkDescriptorSet set{};VkPipelineLayout layout{};VkPipeline pipeline{};
 MaskPipeline(Driver& driver,Image& pre,Image& present,Image& output,
              const std::filesystem::path& spv):d(driver){
  VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
  sc.magFilter=sc.minFilter=VK_FILTER_NEAREST;
  sc.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  sc.addressModeU=sc.addressModeV=sc.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&sc,nullptr,&sampler),"mask sampler");
  VkDescriptorSetLayoutBinding bs[]={
   {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
   {2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  lc.bindingCount=3;lc.pBindings=bs;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&lc,nullptr,&sl),"mask layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},
                                {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
  VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pc.maxSets=1;pc.poolSizeCount=2;pc.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pc,nullptr,&pool),"mask pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&sl;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"mask set");
  VkDescriptorImageInfo infos[]={
   {sampler,pre.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {sampler,present.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
   {VK_NULL_HANDLE,output.view,VK_IMAGE_LAYOUT_GENERAL}};
  VkWriteDescriptorSet w[3]{};
  for(uint32_t i=0;i<3;++i){
   w[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w[i].dstSet=set;
   w[i].dstBinding=i;w[i].descriptorCount=1;
   w[i].descriptorType=bs[i].descriptorType;w[i].pImageInfo=&infos[i];
  }
  vkUpdateDescriptorSets(d.device,3,w,0,nullptr);
  VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Params)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pl.setLayoutCount=1;pl.pSetLayouts=&sl;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&push;
  vkcheck(vkCreatePipelineLayout(d.device,&pl,nullptr,&layout),"mask pipe layout");
  auto m=shader(d,spv);
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  ci.layout=layout;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=m;ci.stage.pName="main";
  auto status=vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline);
  vkDestroyShaderModule(d.device,m,nullptr);vkcheck(status,"mask pipeline");
 }
 ~MaskPipeline(){
  vkDestroyPipeline(d.device,pipeline,nullptr);
  vkDestroyPipelineLayout(d.device,layout,nullptr);
  vkDestroyDescriptorPool(d.device,pool,nullptr);
  vkDestroyDescriptorSetLayout(d.device,sl,nullptr);
  vkDestroySampler(d.device,sampler,nullptr);
 }
 void run(){
  Params p{W,H,.125f,0};
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
  vkCmdPushConstants(d.cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
  vkCmdDispatch(d.cmd,(W+7)/8,(H+7)/8,1);
 }
};
void run(const std::filesystem::path& spv){
 W=37;H=19;const size_t n=size_t(W)*H;Driver d(true,true);
 Image pre(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 Image present(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 Image out(d,VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Buffer a(d,n*4),b(d,n*4),read(d,n*4);
 auto* ca=static_cast<uint8_t*>(a.mapped),*cb=static_cast<uint8_t*>(b.mapped);
 for(size_t i=0;i<n;++i){
  for(int c=0;c<4;++c)ca[i*4+c]=cb[i*4+c]=(c==3?255:32);
  if(i%11==0)cb[i*4+0]=96; // peak difference 64/255 > .125
  if(i%13==0)cb[i*4+1]=48; // difference 16/255 < .125
 }
 MaskPipeline pipe(d,pre,present,out,spv);
 d.begin();pre.upload(a,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 present.upload(b,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);d.submit();
 d.begin();out.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,
  0,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 pipe.run();out.transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
  VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
  VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
 out.read(read);
 VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
  0,1,&host,0,nullptr,0,nullptr);
 d.submit();
 auto* result=static_cast<uint8_t*>(read.mapped);
 for(size_t i=0;i<n;++i){
  const bool risk=i%11==0;
  const uint8_t r=risk?255:0;
  if(result[i*4]!=r||result[i*4+1]!=r||
     result[i*4+2]!=(risk?0:0)||result[i*4+3]!=255)
   throw std::runtime_error("FSR HUD candidate mismatch pixel "+std::to_string(i));
 }
 if(validationErrors.load())throw std::runtime_error("Vulkan mask validation errors");
 std::cout<<"FSR candidate overlay mask: "<<n<<" pixels, zero validation errors\n";
}
}
int main(int argc,char** argv){
 try{if(argc!=2)throw std::runtime_error("usage: mask-smoke shader.spv");
 run(argv[1]);return 0;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
