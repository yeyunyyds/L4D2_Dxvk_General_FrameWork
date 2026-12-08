// Independent Vulkan correctness test for the product-candidate shader.
// Uses private synthetic images; no game, provider or diagnostic Host.
#include "semantic_vulkan_fixture.h"
#include <limits>
namespace {
struct Push{float rows[16];uint32_t flags[4];};
static_assert(sizeof(Push)==80);
struct Pipeline{
 Driver& d;VkSampler sampler{};VkDescriptorSetLayout sl{};VkDescriptorPool pool{};VkDescriptorSet set{};
 VkPipelineLayout layout{};VkPipeline pipeline{};
 Pipeline(Driver& driver,Image& src,Image& depth,Image& motion,Image& previous,const std::filesystem::path& spv):d(driver){
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_NEAREST;
  si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&si,nullptr,&sampler),"sampler");
  VkDescriptorSetLayoutBinding bindings[]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};li.bindingCount=4;li.pBindings=bindings;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&li,nullptr,&sl),"set layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,3}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=1;pi.poolSizeCount=2;pi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&sl;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"set");
  VkDescriptorImageInfo infos[]={{sampler,src.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{VK_NULL_HANDLE,depth.view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,motion.view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,previous.view,VK_IMAGE_LAYOUT_GENERAL}};
  VkWriteDescriptorSet writes[4]{};
  for(uint32_t i=0;i<4;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=set;writes[i].dstBinding=bindings[i].binding;writes[i].descriptorCount=1;writes[i].descriptorType=bindings[i].descriptorType;writes[i].pImageInfo=&infos[i];}
  vkUpdateDescriptorSets(d.device,4,writes,0,nullptr);
  VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Push)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&sl;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
  vkcheck(vkCreatePipelineLayout(d.device,&pl,nullptr,&layout),"pipeline layout");
  auto m=shader(d,spv);VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=layout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=m;cp.stage.pName="main";
  auto result=vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,&cp,nullptr,&pipeline);vkDestroyShaderModule(d.device,m,nullptr);vkcheck(result,"pipeline");
 }
 ~Pipeline(){vkDestroyPipeline(d.device,pipeline,nullptr);vkDestroyPipelineLayout(d.device,layout,nullptr);vkDestroyDescriptorPool(d.device,pool,nullptr);vkDestroyDescriptorSetLayout(d.device,sl,nullptr);vkDestroySampler(d.device,sampler,nullptr);}
 void dispatch(const Push& p){
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);vkCmdPushConstants(d.cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(p),&p);vkCmdDispatch(d.cmd,(W+7)/8,(H+7)/8,1);
 }
};
void run(const std::filesystem::path& path){
 W=37;H=19;size_t count=size_t(W)*H;Driver d(true,true);
 Image src(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 Image prev(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 Image depth(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Image motion(d,VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Buffer currentData(d,count*4),previousData(d,count*4),depthRead(d,count*4),motionRead(d,count*16);
 std::vector<float> current(count,.5f),old(count,.5f);
 for(size_t i=0;i<count;++i){if(i%13==0)current[i]=1;else if(i%17==0)current[i]=std::numeric_limits<float>::quiet_NaN();else if(i%19==0)current[i]=-1;else if(i%23==0)current[i]=2; if(i%11==0)old[i]=.7f;else if(i%7==0)old[i]=1;else if(i%29==0)old[i]=std::numeric_limits<float>::infinity();}
 std::memcpy(currentData.mapped,current.data(),count*4);std::memcpy(previousData.mapped,old.data(),count*4);
 Pipeline pipeline(d,src,depth,motion,prev,path);
 d.begin();src.upload(currentData,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);prev.upload(previousData,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 prev.transition(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 d.submit();
 // Exact affine pixel offsets for an independent coordinate oracle.
 struct Case{int dx,dy;bool history,positiveW;};
 const Case cases[]={{0,0,false,true},{0,0,true,true},{4,0,true,true},{-3,2,true,true},{0,-4,true,true},{80,0,true,true},{0,0,true,false}};
 bool first=true;size_t checks=0;
 for(const auto& c:cases){
  Push p{};p.rows[0]=p.rows[5]=p.rows[10]=1;p.rows[15]=c.positiveW?1.f:-1.f;p.rows[3]=2.f*c.dx/W;p.rows[7]=-2.f*c.dy/H;p.flags[0]=c.history?1u:0u;
  d.begin();
  for(auto* image:{&depth,&motion})image->transition(first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,first?0:VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_WRITE_BIT,first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  pipeline.dispatch(p);
  for(auto* image:{&depth,&motion})image->transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  depth.read(depthRead);motion.read(motionRead);
  VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
  d.submit();first=false;
  const auto* outDepth=static_cast<const float*>(depthRead.mapped);const auto* outMotion=static_cast<const float*>(motionRead.mapped);
  for(size_t i=0;i<count;++i){
   int x=int(i%W),y=int(i/W),px=x+c.dx,py=y+c.dy;
   float z=current[i];bool valid=std::isfinite(z)&&z>=0&&z<=1;
   bool projected=valid&&z<.999999f&&c.history&&c.positiveW&&px>=0&&py>=0&&px<int(W)&&py<int(H);
   bool matched=false;
   if(projected){float pz=old[size_t(py)*W+size_t(px)];matched=std::isfinite(pz)&&pz>=0&&pz<.999999f&&std::abs(pz-z)<=.003f;}
   auto close=[](float a,float b){return std::isfinite(a)&&std::abs(a-b)<.001f;};
   if(!close(outDepth[i],valid?z:1.f)||!close(outMotion[i*4],matched?float(c.dx):0.f)||!close(outMotion[i*4+1],matched?float(c.dy):0.f)||outMotion[i*4+2]!=(matched?1.f:0.f)||outMotion[i*4+3]!=(projected?1.f:0.f))throw std::runtime_error("camera core mismatch at pixel "+std::to_string(i));
   ++checks;
  }
 }
 if(validationErrors.load())throw std::runtime_error("Vulkan validation errors");
 std::cout<<"camera core: "<<checks<<" pixel tuples, seven cases, zero mismatches, zero validation errors\n";
}
}
int main(int argc,char** argv){try{if(argc!=2)throw std::runtime_error("usage: semantic-camera-core-smoke core.spv");run(argv[1]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
