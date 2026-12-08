// Execute the actual positive interval mask shader against an independent
// CPU oracle. No game resources or runtime changes.
#include "semantic_vulkan_fixture.h"
#include "semantic_interval.h"
#include <limits>
namespace {
using namespace ldgf::semantic::interval;
struct Params{uint32_t enabled;float hudEpsilon,vmEpsilon;};
static_assert(sizeof(Params)==12);
struct Compute {
 Driver& d; VkSampler sampler{};VkDescriptorSetLayout sl{};VkDescriptorPool pool{};VkDescriptorSet set{};
 VkPipelineLayout layout{};VkPipeline pipeline{};
 Compute(Driver& driver,const std::array<Image*,4>& input,Image& mask,const std::filesystem::path& spv):d(driver){
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_NEAREST;
  si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&si,nullptr,&sampler),"sampler");
  VkDescriptorSetLayoutBinding bindings[5]{};
  for(uint32_t i=0;i<5;++i)bindings[i]={i,i<4?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};li.bindingCount=5;li.pBindings=bindings;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&li,nullptr,&sl),"layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,4},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=1;pi.poolSizeCount=2;pi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&sl;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"set");
  VkDescriptorImageInfo infos[5]{};
  VkWriteDescriptorSet writes[5]{};
  for(uint32_t i=0;i<5;++i){
   infos[i]=i<4?VkDescriptorImageInfo{sampler,input[i]->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}:VkDescriptorImageInfo{VK_NULL_HANDLE,mask.view,VK_IMAGE_LAYOUT_GENERAL};
   writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=set;writes[i].dstBinding=i;writes[i].descriptorCount=1;writes[i].descriptorType=bindings[i].descriptorType;writes[i].pImageInfo=&infos[i];
  }
  vkUpdateDescriptorSets(d.device,5,writes,0,nullptr);
  VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Params)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&sl;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
  vkcheck(vkCreatePipelineLayout(d.device,&pl,nullptr,&layout),"pipeline layout");
  VkShaderModule m=shader(d,spv);
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=layout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=m;cp.stage.pName="main";
  auto result=vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline);vkDestroyShaderModule(d.device,m,nullptr);vkcheck(result,"compute");
 }
 ~Compute(){vkDestroyPipeline(d.device,pipeline,nullptr);vkDestroyPipelineLayout(d.device,layout,nullptr);vkDestroyDescriptorPool(d.device,pool,nullptr);vkDestroyDescriptorSetLayout(d.device,sl,nullptr);vkDestroySampler(d.device,sampler,nullptr);}
 void dispatch(const Params& p){
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
  vkCmdPushConstants(d.cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);
  vkCmdDispatch(d.cmd,(W+7)/8,(H+7)/8,1);
 }
};
void run(const std::filesystem::path& spv){
 W=37;H=19; // Deliberately not divisible by workgroup dimensions.
 const size_t pixels=size_t(W)*H;
 Driver d(true,true);
 for(auto fmt:{VK_FORMAT_R32G32B32A32_SFLOAT,VK_FORMAT_R8_UINT}){
  VkFormatProperties props{};vkGetPhysicalDeviceFormatProperties(d.physical,fmt,&props);
  const auto required=fmt==VK_FORMAT_R8_UINT?VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT:VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
  if(!(props.optimalTilingFeatures&required))throw std::runtime_error("required format unsupported");
 }
 constexpr auto usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
 Image hb(d,VK_FORMAT_R32G32B32A32_SFLOAT,usage),ha(d,VK_FORMAT_R32G32B32A32_SFLOAT,usage);
 Image vb(d,VK_FORMAT_R32G32B32A32_SFLOAT,usage),va(d,VK_FORMAT_R32G32B32A32_SFLOAT,usage);
 Image mask(d,VK_FORMAT_R8_UINT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Buffer bu(d,pixels*16),au(d,pixels*16),bv(d,pixels*16),av(d,pixels*16),read(d,pixels);
 std::array<Buffer*,4> upload{&bu,&au,&bv,&av};
 std::array<Image*,4> inputs{&hb,&ha,&vb,&va};
 std::array<std::vector<std::array<float,4>>,4> data;
 for(auto& x:data)x.resize(pixels,{.25f,.5f,2.f,1.f});
 for(size_t i=0;i<pixels;++i){
  if(i%2==0)data[1][i][0]+=.5f;
  if(i%3==0)data[3][i][2]+=2.f;
  if(i%7==0)data[1][i][0]=data[0][i][0]+.0001f;
  if(i%11==0)data[3][i][1]=std::numeric_limits<float>::quiet_NaN();
  if(i%13==0)data[1][i][3]=0; // alpha-only differences not evidence
  if(i%17==0)data[1][i][2]=std::numeric_limits<float>::infinity();
 }
 for(size_t i=0;i<4;++i)std::memcpy(upload[i]->mapped,data[i].data(),pixels*16);
 Compute compute(d,inputs,mask,spv);
 d.begin();
 for(size_t i=0;i<4;++i)inputs[i]->upload(*upload[i],true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 d.submit();
 bool first=true;size_t compared=0;unsigned cases=0;
 const Params params[]={{0,0,0},{1,0,0},{2,0,0},{3,0,0},{3,.001f,.1f},{3,-1,0},{3,0,std::numeric_limits<float>::quiet_NaN()},{3,10,10}};
 for(const auto& p:params){
  d.begin();
  mask.transition(first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,
    first?0:VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_WRITE_BIT,
    first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  compute.dispatch(p);
  mask.transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  mask.read(read);
  VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;barrier.srcQueueFamilyIndex=barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;barrier.buffer=read.buffer;barrier.size=VK_WHOLE_SIZE;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,0,nullptr,1,&barrier,0,nullptr);
  d.submit();first=false;
  auto rgb=[&](unsigned k,size_t i){const auto& x=data[k][i];return RGB{x[0],x[1],x[2]};};
  const auto* output=static_cast<const uint8_t*>(read.mapped);
  for(size_t i=0;i<pixels;++i){
   uint8_t expected=0;
   if((p.enabled&1u)&&changed(rgb(0,i),rgb(1,i),p.hudEpsilon))expected|=1;
   if((p.enabled&2u)&&changed(rgb(2,i),rgb(3,i),p.vmEpsilon))expected|=2;
   if(output[i]!=expected)throw std::runtime_error("GPU oracle mismatch at "+std::to_string(i)+" case "+std::to_string(cases));
   ++compared;
  }
  ++cases;
 }
 if(validationErrors.load())throw std::runtime_error("validation errors");
 std::cout<<"semantic interval GPU parity: "<<cases<<" cases, "<<compared<<" pixels, zero mismatches, zero validation errors\n";
}
}
int main(int argc,char** argv){
 try{if(argc!=2)throw std::runtime_error("usage: semantic-interval-smoke interval.spv");run(argv[1]);return 0;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
