// SPDX-License-Identifier: MIT
#include "semantic_vulkan_fixture.h"
#include "host_extension/pose_candidate.h"
#include <cassert>
int main(int argc,char** argv){
 using namespace ldgf_host_pose;
 assert(argc==2);
 Driver driver(true,true);auto d=driver.device;
 Frame a{},b{};Pose p{};
 p.h.version=ldgf_bridge::VerifiedPoseVersion;p.h.identity=1;p.h.view=1;p.h.bones=1;
 p.matrices[11]=.5f;assert(addAssociated(a,p,true));a.frame=1;
 p.h.view=2;p.matrices[3]=.25f;assert(addAssociated(b,p,true));
 ldgf_bridge::Camera old{};old.view=old.call=1;old.width=W;old.height=H;
 old.clip[0]=old.clip[5]=old.clip[10]=old.clip[15]=1;
 auto now=old;now.view=2;now.clip[3]=.125f;
 Sparse packet{};Tracks t{};t.sparse=&packet;pairs(b,a,2,&now,&old,&t);
 assert(packet.count==1&&packet.points[0].fullX==-24&&packet.points[0].dx==-16);
 Buffer src(driver,sizeof(packet.points),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
 Buffer depth(driver,W*H*4,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
 Buffer output(driver,W*H*16,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
 auto* z=static_cast<float*>(depth.mapped);std::fill(z,z+W*H,.5f);
 constexpr unsigned pixel=48*128+88;
 std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
 assert(f&&f.tellg()>0);std::vector<uint32_t> code(size_t(f.tellg())/4);
 f.seekg(0);f.read(reinterpret_cast<char*>(code.data()),code.size()*4);
 VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
 sm.codeSize=code.size()*4;sm.pCode=code.data();VkShaderModule mod{};
 vkcheck(vkCreateShaderModule(d,&sm,nullptr,&mod),"shader");
 VkDescriptorSetLayoutBinding bindings[3]{};
 for(unsigned i=0;i<3;i++)bindings[i]={i,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
 VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
 li.bindingCount=3;li.pBindings=bindings;VkDescriptorSetLayout layout{};
 vkcheck(vkCreateDescriptorSetLayout(d,&li,nullptr,&layout),"layout");
 VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,16};
 VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
 pi.setLayoutCount=1;pi.pSetLayouts=&layout;pi.pushConstantRangeCount=1;pi.pPushConstantRanges=&range;
 VkPipelineLayout pl{};vkcheck(vkCreatePipelineLayout(d,&pi,nullptr,&pl),"pipeline layout");
 VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
 ci.layout=pl;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
 ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=mod;ci.stage.pName="main";
 VkPipeline pipeline{};vkcheck(vkCreateComputePipelines(d,{},1,&ci,nullptr,&pipeline),"pipeline");
 VkDescriptorPoolSize sz{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,3};
 VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
 info.maxSets=1;info.poolSizeCount=1;info.pPoolSizes=&sz;VkDescriptorPool pool{};
 vkcheck(vkCreateDescriptorPool(d,&info,nullptr,&pool),"pool");
 VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
 ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&layout;
 VkDescriptorSet set{};vkcheck(vkAllocateDescriptorSets(d,&ai,&set),"set");
 VkDescriptorBufferInfo buf[]={{src.buffer,0,VK_WHOLE_SIZE},{depth.buffer,0,VK_WHOLE_SIZE},{output.buffer,0,VK_WHOLE_SIZE}};
 for(unsigned i=0;i<3;i++){
  VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};wr.dstSet=set;
  wr.dstBinding=i;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.descriptorCount=1;
  wr.pBufferInfo=&buf[i];vkUpdateDescriptorSets(d,1,&wr,0,nullptr);
 }
 packet.points[1]=packet.points[0];
 std::memcpy(src.mapped,packet.points.data(),sizeof(packet.points));
 for(unsigned test=0;test<5;test++){
  z[pixel]=test==1?.25f:test==4?NAN:.5f;
  uint32_t args[]={W,H,test==2?2u:1u,test==3?1u:0u};
  driver.begin();auto cmd=driver.cmd;
  vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);
  vkCmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(args),args);
  vkCmdDispatch(cmd,W/8,H/8,1);
  VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,nullptr,0,nullptr);
  driver.submit();
  for(unsigned i=0;i<W*H;i++){
   const float* out=static_cast<float*>(output.mapped)+4*i;
   if(i==pixel&&!test)assert(out[0]==-16&&out[1]==0&&out[2]==.5f&&out[3]==1);
   else assert(out[0]==0&&out[1]==0&&out[2]==0&&out[3]==0);
  }
 }
 vkDestroyDescriptorPool(d,pool,nullptr);vkDestroyPipeline(d,pipeline,nullptr);
 vkDestroyPipelineLayout(d,pl,nullptr);vkDestroyDescriptorSetLayout(d,layout,nullptr);
 vkDestroyShaderModule(d,mod,nullptr);assert(!validationErrors.load());
 std::cout<<"C40_SPARSE_PASS synthetic=1 pixels=12288 cases=5 mesh=0 game_upload=0\n";
}
