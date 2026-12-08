// Standalone synthetic workload; no game process, native depth, IPC, or FSR.
#include "semantic_vulkan_fixture.h"
#include <cstdint>
#include <iomanip>
namespace {
struct Push{float rows[16];uint32_t flags[4];};
static_assert(sizeof(Push)==80);
struct Workload{
 Driver& d;VkSampler sampler{};VkDescriptorSetLayout sl{};VkDescriptorPool pool{};VkDescriptorSet set{};
 VkPipelineLayout layout{};VkQueryPool query{};uint32_t bits=0;double period=0;
 Workload(Driver& driver,Image& src,Image& depth,Image& motion,Image& previous,Buffer& stats):d(driver){
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_NEAREST;
  si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&si,nullptr,&sampler),"sampler");
  VkDescriptorType types[]={VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
  VkDescriptorSetLayoutBinding bindings[5]{};
  for(uint32_t i=0;i<5;++i)bindings[i]={i,types[i],1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};li.bindingCount=5;li.pBindings=bindings;
  vkcheck(vkCreateDescriptorSetLayout(d.device,&li,nullptr,&sl),"descriptor layout");
  VkDescriptorPoolSize sizes[]={{types[0],1},{types[1],3},{types[3],1}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=1;pi.poolSizeCount=3;pi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"descriptor pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&sl;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"descriptor set");
  VkDescriptorImageInfo infos[]={{sampler,src.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{VK_NULL_HANDLE,depth.view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,motion.view,VK_IMAGE_LAYOUT_GENERAL},{},{VK_NULL_HANDLE,previous.view,VK_IMAGE_LAYOUT_GENERAL}};
  VkDescriptorBufferInfo bi{stats.buffer,0,40};VkWriteDescriptorSet writes[5]{};
  for(uint32_t i=0;i<5;++i){writes[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;writes[i].dstSet=set;writes[i].dstBinding=i;writes[i].descriptorCount=1;writes[i].descriptorType=types[i];if(i==3)writes[i].pBufferInfo=&bi;else writes[i].pImageInfo=&infos[i];}
  vkUpdateDescriptorSets(d.device,5,writes,0,nullptr);
  VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(Push)};
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&sl;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&pc;
  vkcheck(vkCreatePipelineLayout(d.device,&pl,nullptr,&layout),"pipeline layout");
  uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(d.physical,&n,nullptr);std::vector<VkQueueFamilyProperties> qs(n);vkGetPhysicalDeviceQueueFamilyProperties(d.physical,&n,qs.data());
  VkPhysicalDeviceProperties p{};vkGetPhysicalDeviceProperties(d.physical,&p);bits=qs.at(d.family).timestampValidBits;period=p.limits.timestampPeriod;
  if(!bits||bits>64||period<=0)throw std::runtime_error("GPU timestamps unavailable");
  VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};qi.queryType=VK_QUERY_TYPE_TIMESTAMP;qi.queryCount=2;
  vkcheck(vkCreateQueryPool(d.device,&qi,nullptr,&query),"timestamp pool");
 }
 ~Workload(){vkDestroyQueryPool(d.device,query,nullptr);vkDestroyPipelineLayout(d.device,layout,nullptr);vkDestroyDescriptorPool(d.device,pool,nullptr);vkDestroyDescriptorSetLayout(d.device,sl,nullptr);vkDestroySampler(d.device,sampler,nullptr);}
 VkPipeline pipeline(const std::filesystem::path& path){
  auto m=shader(d,path);VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=layout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=m;cp.stage.pName="main";
  VkPipeline p{};auto result=vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,&cp,nullptr,&p);vkDestroyShaderModule(d.device,m,nullptr);vkcheck(result,"compute pipeline");return p;
 }
 double dispatch(VkPipeline p,const Push& params,Buffer& stats,bool sparse){
  std::array<uint32_t,10> zero{};zero[5]=0x7f800000u;std::memcpy(stats.mapped,zero.data(),40);
  d.begin();
  VkMemoryBarrier before{VK_STRUCTURE_TYPE_MEMORY_BARRIER};before.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT;before.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,nullptr,0,nullptr);
  vkCmdResetQueryPool(d.cmd,query,0,2);
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,p);vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
  vkCmdPushConstants(d.cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),&params);
  vkCmdWriteTimestamp(d.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,query,0);
  uint32_t w=sparse?(W+15)/16:W,h=sparse?(H+15)/16:H;
  vkCmdDispatch(d.cmd,(w+7)/8,(h+7)/8,1);
  vkCmdWriteTimestamp(d.cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,query,1);
  VkMemoryBarrier after{VK_STRUCTURE_TYPE_MEMORY_BARRIER};after.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;after.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,nullptr,0,nullptr);
  d.submit();uint64_t t[2]{};vkcheck(vkGetQueryPoolResults(d.device,query,0,2,sizeof(t),t,sizeof(uint64_t),VK_QUERY_RESULT_64_BIT),"timestamp result");
  uint64_t mask=bits==64?~uint64_t(0):(uint64_t(1)<<bits)-1;
  return double((t[1]-t[0])&mask)*period/1e6;
 }
};
void run(const std::filesystem::path& path,uint32_t width,uint32_t height,bool validate,int device){
 W=width;H=height;
 size_t pixels=size_t(W)*H;Driver d(validate,true,device);
 // Identical R32F synthetic depth inputs for all variants; no native D24/D32
 // conversion, game queue contention, or real-scene occupancy is reproduced.
 Image src(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 Image prev(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 Image depth(d,VK_FORMAT_R32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
 Image motion(d,VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT);
 Buffer upload(d,pixels*4),stats(d,40,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
 auto* z=static_cast<float*>(upload.mapped);
 for(size_t i=0;i<pixels;++i)z[i]=((i/W)%11==0)?1.f:.5f;
 d.begin();src.upload(upload,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);prev.upload(upload,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 prev.transition(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 for(auto* im:{&depth,&motion})im->transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,0,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 d.submit();Workload work(d,src,depth,motion,prev,stats);
 std::array<const char*,5> names{"baseline","no_stats","depth_only","motion_only","sparse_stats"};
 std::array<VkPipeline,5> pipelines{};
 for(size_t i=0;i<names.size();++i)pipelines[i]=work.pipeline(path/(std::string(names[i])+".spv"));
 std::cout<<"device="<<d.name<<" extent="<<W<<"x"<<H<<" synthetic_r32f=1 validation="<<(validate?1:0)<<"\n";
 for(uint32_t history:{0u,1u}){
  Push params{};params.rows[0]=params.rows[5]=params.rows[10]=params.rows[15]=1;params.rows[3]=8.f/float(W);params.flags[0]=history;
  std::array<std::vector<double>,5> times;
  std::array<uint32_t,10> baseline{},sparse{};
  // Interleave variants in rotating order to reduce clock/temperature bias.
  for(unsigned pass=0;pass<7;++pass)for(size_t j=0;j<names.size();++j){
   size_t i=(j+pass)%names.size();double ms=work.dispatch(pipelines[i],params,stats,i==4);
   if(pass>=2)times[i].push_back(ms);
   if(i==0)std::memcpy(baseline.data(),stats.mapped,40);
   if(i==4)std::memcpy(sparse.data(),stats.mapped,40);
  }
  if(baseline!=sparse||baseline[0]!=((W+7)/16)*((H+7)/16))throw std::runtime_error("sparse statistic parity failed");
  for(size_t i=0;i<names.size();++i){auto& t=times[i];std::sort(t.begin(),t.end());std::cout<<std::fixed<<std::setprecision(4)<<"history="<<history<<" variant="<<names[i]<<" median_gpu_ms="<<t[t.size()/2]<<" min="<<t.front()<<" max="<<t.back()<<"\n";}
  std::cout<<"history="<<history<<" sparse_stats_equal=1 samples="<<baseline[0]<<"\n";
 }
 for(auto p:pipelines)vkDestroyPipeline(d.device,p,nullptr);
 if(validationErrors.load())throw std::runtime_error("Vulkan validation errors");
}
}
int main(int argc,char** argv){
 try{
  if(argc<2)throw std::runtime_error("usage: semantic-depth-ablation <SPIR-V directory> [--quick|--1080p] [--validate] [--device N]");
  uint32_t w=1920,h=1200;bool validate=false,extentSet=false;int device=-1;
  for(int i=2;i<argc;++i){
   std::string arg=argv[i];
   if(arg=="--validate")validate=true;
   else if(arg=="--quick"||arg=="--1080p"){
    if(extentSet)throw std::runtime_error("choose one extent");
    extentSet=true;w=arg=="--quick"?320:1920;h=arg=="--quick"?240:1080;
   }else if(arg=="--device"&&i+1<argc){
    std::string n=argv[++i];size_t used=0;
    if(n.empty()||n.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("invalid device index");
    device=std::stoi(n,&used);if(used!=n.size()||device<0)throw std::runtime_error("invalid device index");
   }else throw std::runtime_error("unknown or incomplete argument: "+arg);
  }
  run(argv[1],w,h,validate,device);return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
