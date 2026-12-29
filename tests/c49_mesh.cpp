// SPDX-License-Identifier: MIT
#include "../tools/semantic_vulkan_fixture.h"
#include "../tools/host_extension/pose_surface.h"
#include <cassert>
using namespace c48_surface;
int main(int argc,char** argv){
 assert(argc==2);
 W=H=128;
 {
 Driver d(true,true);
 Buffer poses(d,96,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),depth(d,W*H*8,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),
        result(d,W*H*16,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
 VkDescriptorSetLayoutBinding bindings[3]{};
 for(unsigned i=0;i<3;++i)bindings[i]={i,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
 VkDescriptorSetLayoutCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
 di.bindingCount=3;di.pBindings=bindings;
 VkDescriptorSetLayout dl{};
 vkcheck(vkCreateDescriptorSetLayout(d.device,&di,nullptr,&dl),"descriptor layout");
 VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,3};
 VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
 pi.poolSizeCount=1;pi.pPoolSizes=&ps;pi.maxSets=1;
 VkDescriptorPool pool{};
 vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"pool");
 VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
 ai.descriptorPool=pool;ai.pSetLayouts=&dl;ai.descriptorSetCount=1;
 VkDescriptorSet set{};
 vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"set");
 VkDescriptorBufferInfo info[]={{poses.buffer,0,96},{depth.buffer,0,W*H*8},{result.buffer,0,W*H*16}};
 for(unsigned i=0;i<3;++i){
  VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
  wr.dstSet=set;wr.dstBinding=i;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=info+i;
  vkUpdateDescriptorSets(d.device,1,&wr,0,nullptr);
 }
 VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,12};
 VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
 li.setLayoutCount=1;li.pSetLayouts=&dl;li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
 VkPipelineLayout pl{};
 vkcheck(vkCreatePipelineLayout(d.device,&li,nullptr,&pl),"layout");
 VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
 ci.layout=pl;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
 ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=shader(d,argv[1]);ci.stage.pName="main";
 VkPipeline pipeline{};
 vkcheck(vkCreateComputePipelines(d.device,{},1,&ci,nullptr,&pipeline),"pipeline");
 ldgf_bridge::Pose now{},old{};
 now.h.version=ldgf_bridge::VerifiedPoseVersion;now.h.identity=4097;now.h.bones=2;
 now.h.view=2;now.h.checksum=31;
 for(int i=0;i<2;i++)for(int k=0;k<3;k++)now.matrices[12*i+5*k]=1;
 old=now;old.h.view=1;
 ldgf_bridge::Camera a{},b{};
 a.width=a.height=128;a.view=2;a.call=1;
 for(int k=0;k<4;k++)a.clip[k*5]=1;
 b=a;b.view=1;
 Pair p{now,old,a,b,42,42,1,1};
 Vertex tri[3]={{{-.5f,.5f,.5f},2,{{0,.25f},{1,.75f}}},
                {{.5f,.5f,.5f},2,{{0,.25f},{1,.75f}}},
                {{-.5f,-.5f,.5f},2,{{0,.25f},{1,.75f}}}};
 Sample s{};
 ldgf::motion_admission::Evidence e{true,true,true,true,true,true,true,true,true};
 auto* clip=static_cast<float*>(poses.mapped);
 auto* z=static_cast<float*>(depth.mapped);
 auto* out=static_cast<float*>(result.mapped);
 std::fill_n(z,2*W*H,.5f);
 unsigned tested=0;
 auto run=[&](){
  bool admitted=ldgf::motion_admission::canRasterMotion(e)&&p.revision&&p.revision==p.previousRevision&&
    p.generation&&p.generation==p.previousGeneration&&ldgf_host_pose::same(now,old);
  for(unsigned i=0;i<6;++i){
   Clip v{};
   admitted&=skin(tri[i%3],i<3?now:old,i<3?a:b,v);
   clip[i*4]=float(v.x);clip[i*4+1]=float(v.y);clip[i*4+2]=float(v.z);clip[i*4+3]=float(v.w);
  }
  unsigned push[]={W,H,unsigned(admitted)};
  d.begin();
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);
  vkCmdPushConstants(d.cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,12,push);
  vkCmdDispatch(d.cmd,W/8,H/8,1);
  VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  m.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;m.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&m,0,nullptr,0,nullptr);
  d.submit();
  unsigned valid=0;
  for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
   const bool ok=sample(p,tri,x,y,e,[&](bool last,unsigned u,unsigned v){return z[(v*W+u)*2+last];},s);
   const auto* v=out+4*(W*y+x);
   assert(v[3]==float(ok)&&std::abs(v[0]-s.x)<.0001&&std::abs(v[1]-s.y)<.0001);
   valid+=ok;++tested;
  }
  return valid;
 };
 assert(run()==2080);
 old.matrices[15]=.125f;b.clip[7]=.0625f;
 assert(run()==2080);
 z[2*(48*W+48)]=.3f;assert(run()==2079);
 z[2*(44*W+55)+1]=.3f;assert(run()==2078);
 std::fill_n(z,2*W*H,.5f);
 e.bindSpace=false;assert(!run());e.bindSpace=true;
 p.previousRevision=1;assert(!run());p.previousRevision=42;
 tri[1].skin[0].weight=.1f;assert(!run());tri[1].skin[0].weight=.25f;
 a.clip[10]=.5f;a.clip[14]=1;a.clip[15]=0;b=a;b.view=1;
 for(auto& v:tri)v.bind[2]=1;
 tri[1].bind[0]=tri[1].bind[1]=1;tri[1].bind[2]=2;
 assert(run()==2080);
 tri[1].skin[0].weight=.75f;tri[1].skin[1].weight=.25f;
 assert(run()==2080);
 tri[1]=tri[0];assert(!run());
 std::cout<<"C49_SURFACE_PASS synthetic=1 gpu_vs_cpu="<<tested<<" live_mesh=0\n";
 vkDestroyPipeline(d.device,pipeline,nullptr);vkDestroyShaderModule(d.device,ci.stage.module,nullptr);
 vkDestroyPipelineLayout(d.device,pl,nullptr);vkDestroyDescriptorPool(d.device,pool,nullptr);
 vkDestroyDescriptorSetLayout(d.device,dl,nullptr);
 }
 return validationErrors.load()?1:0;
}
