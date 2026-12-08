// Actual sampled D32 depth-aspect snapshot pair, standalone GPU test.
// No game, provider or diagnostic Host; readback is fixture-only.
#include "semantic_vulkan_fixture.h"
#include <limits>
namespace {
struct NativeDepth {
 Driver& d; VkImage image{}; VkDeviceMemory mem{}; VkImageView view{};
 NativeDepth(Driver& driver):d(driver){
  constexpr VkFormat format=VK_FORMAT_D32_SFLOAT;
  constexpr VkImageUsageFlags usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  VkFormatProperties props{};vkGetPhysicalDeviceFormatProperties(d.physical,format,&props);
  constexpr auto required=VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
  if((props.optimalTilingFeatures&required)!=required)throw std::runtime_error("D32 depth sampling/copy unsupported");
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ci.imageType=VK_IMAGE_TYPE_2D;ci.format=format;ci.extent={W,H,1};ci.mipLevels=ci.arrayLayers=1;
  ci.samples=VK_SAMPLE_COUNT_1_BIT;ci.tiling=VK_IMAGE_TILING_OPTIMAL;ci.usage=usage;
  vkcheck(vkCreateImage(d.device,&ci,nullptr,&image),"image");
  VkMemoryRequirements req{};vkGetImageMemoryRequirements(d.device,image,&req);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=req.size;
  ai.memoryTypeIndex=d.memory(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  vkcheck(vkAllocateMemory(d.device,&ai,nullptr,&mem),"image memory");
  vkcheck(vkBindImageMemory(d.device,image,mem,0),"bind image");
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
  vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
  vkcheck(vkCreateImageView(d.device,&vi,nullptr,&view),"image view");
 }
 ~NativeDepth(){vkDestroyImageView(d.device,view,nullptr);vkDestroyImage(d.device,image,nullptr);vkFreeMemory(d.device,mem,nullptr);}
 void transition(VkImageLayout from,VkImageLayout to,VkAccessFlags src,VkAccessFlags dst,VkPipelineStageFlags s,VkPipelineStageFlags t){
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};b.oldLayout=from;b.newLayout=to;b.srcAccessMask=src;b.dstAccessMask=dst;
  b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,s,t,0,0,nullptr,0,nullptr,1,&b);
 }
 void upload(Buffer& b,bool first,VkPipelineStageFlags shaderStage=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT){
  transition(first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      first?0:VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,
      first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:shaderStage,VK_PIPELINE_STAGE_TRANSFER_BIT);
  VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};copy.imageExtent={W,H,1};
  vkCmdCopyBufferToImage(d.cmd,b.buffer,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
  transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,shaderStage);
 }
};
struct Push{float rows[16];uint32_t flags[4];};
static_assert(sizeof(Push)==80);
struct Pipeline{
 Driver& d;VkSampler sampler{};VkDescriptorSetLayout sl{};VkDescriptorPool pool{};VkDescriptorSet set{};
 VkPipelineLayout layout{};VkPipeline pipeline{};
 Pipeline(Driver& driver,NativeDepth& src,Image& motion,NativeDepth& previous,const std::filesystem::path& spv):d(driver){
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_NEAREST;
  si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&si,nullptr,&sampler),"sampler");
  VkDescriptorSetLayoutBinding bindings[]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{2,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};li.bindingCount=3;li.pBindings=bindings;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&li,nullptr,&sl),"set layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=1;pi.poolSizeCount=2;pi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&sl;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"set");
  VkDescriptorImageInfo infos[]={{sampler,src.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{VK_NULL_HANDLE,motion.view,VK_IMAGE_LAYOUT_GENERAL},{sampler,previous.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
  VkWriteDescriptorSet writes[3]{};
  for(uint32_t i=0;i<3;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=set;writes[i].dstBinding=bindings[i].binding;writes[i].descriptorCount=1;writes[i].descriptorType=bindings[i].descriptorType;writes[i].pImageInfo=&infos[i];}
  vkUpdateDescriptorSets(d.device,3,writes,0,nullptr);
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
 NativeDepth src(d),prev(d);
 Image motion(d,VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
 Buffer currentData(d,count*4),previousData(d,count*4),motionRead(d,count*16);
 std::vector<float> current(count,.5f),old(count,.5f);
 for(size_t i=0;i<count;++i){if(i%13==0)current[i]=1;else if(i%17==0)current[i]=.25f;else if(i%19==0)current[i]=0.f;else if(i%23==0)current[i]=.8f; if(i%11==0)old[i]=.7f;else if(i%7==0)old[i]=1;else if(i%29==0)old[i]=.25f;}
 std::memcpy(currentData.mapped,current.data(),count*4);std::memcpy(previousData.mapped,old.data(),count*4);
 Pipeline pipeline(d,src,motion,prev,path);
 d.begin();src.upload(currentData,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);prev.upload(previousData,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 d.submit();
 // Exact affine pixel offsets for an independent coordinate oracle.
 struct Case{int dx,dy;bool history,positiveW;};
 const Case cases[]={{0,0,false,true},{0,0,true,true},{4,0,true,true},{-3,2,true,true},{0,-4,true,true},{80,0,true,true},{0,0,true,false}};
 bool first=true;size_t checks=0;
 for(const auto& c:cases){
  Push p{};p.rows[0]=p.rows[5]=p.rows[10]=1;p.rows[15]=c.positiveW?1.f:-1.f;p.rows[3]=2.f*c.dx/W;p.rows[7]=-2.f*c.dy/H;p.flags[0]=c.history?1u:0u;
  d.begin();
  motion.transition(first?VK_IMAGE_LAYOUT_UNDEFINED:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,first?0:VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_WRITE_BIT,first?VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT:VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  pipeline.dispatch(p);
  motion.transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
  motion.read(motionRead);
  VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
  d.submit();first=false;
  const auto* outMotion=static_cast<const float*>(motionRead.mapped);
  for(size_t i=0;i<count;++i){
   int x=int(i%W),y=int(i/W),px=x+c.dx,py=y+c.dy;
   float z=current[i];bool valid=std::isfinite(z)&&z>=0&&z<=1;
   bool projected=valid&&z<.999999f&&c.history&&c.positiveW&&px>=0&&py>=0&&px<int(W)&&py<int(H);
   bool matched=false;
   if(projected){float pz=old[size_t(py)*W+size_t(px)];matched=std::isfinite(pz)&&pz>=0&&pz<.999999f&&std::abs(pz-z)<=.003f;}
   auto close=[](float a,float b){return std::isfinite(a)&&std::abs(a-b)<.001f;};
   if(!close(outMotion[i*4],matched?float(c.dx):0.f)||!close(outMotion[i*4+1],matched?float(c.dy):0.f)||outMotion[i*4+2]!=(matched?1.f:0.f)||outMotion[i*4+3]!=(projected?1.f:0.f))throw std::runtime_error("native snapshot mismatch at pixel "+std::to_string(i));
   ++checks;
  }
 }
 if(validationErrors.load())throw std::runtime_error("Vulkan validation errors");
 std::cout<<"native D32 snapshot: "<<checks<<" pixel tuples, seven cases, zero mismatches, zero validation errors\n";
}
}
int main(int argc,char** argv){try{if(argc!=2)throw std::runtime_error("usage: semantic-camera-snapshot-smoke snapshot.spv");run(argv[1]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
