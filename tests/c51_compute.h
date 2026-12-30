// SPDX-License-Identifier: MIT
#pragma once
#include "../tools/semantic_vulkan_fixture.h"
// Private compute test bindings. Descriptor sets and pipelines are allocated
// once, and are immutable through the lifetime of the stream.
namespace {
struct Pass {
 Driver& d;
 VkDescriptorSetLayout layout{};
 VkDescriptorPool pool{};
 VkDescriptorSet set{};
 VkPipelineLayout pl{};
 VkPipeline pipeline{};
 Pass(Driver& driver,const char* path,std::vector<Buffer*> buffers,std::vector<Image*> images):d(driver){
  unsigned nb=unsigned(buffers.size()),ni=unsigned(images.size()),n=nb+ni;
  std::vector<VkDescriptorSetLayoutBinding> b(n);
  for(unsigned i=0;i<n;++i)b[i]={i,i<nb?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  di.bindingCount=n;di.pBindings=b.data();
  vkcheck(vkCreateDescriptorSetLayout(d.device,&di,nullptr,&layout),"layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,ni},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,nb}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.poolSizeCount=nb?2:1;pi.pPoolSizes=sizes;pi.maxSets=1;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=pool;ai.pSetLayouts=&layout;ai.descriptorSetCount=1;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"set");
  for(unsigned i=0;i<n;++i){
   VkDescriptorBufferInfo bi{};VkDescriptorImageInfo ii{};
   VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
   w.dstSet=set;w.dstBinding=i;w.descriptorCount=1;w.descriptorType=b[i].descriptorType;
   if(i<nb){bi={buffers[i]->buffer,0,VK_WHOLE_SIZE};w.pBufferInfo=&bi;}
   else{ii={VK_NULL_HANDLE,images[i-nb]->view,VK_IMAGE_LAYOUT_GENERAL};w.pImageInfo=&ii;}
   vkUpdateDescriptorSets(d.device,1,&w,0,nullptr);
  }
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,12};
  VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  li.setLayoutCount=1;li.pSetLayouts=&layout;li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
  vkcheck(vkCreatePipelineLayout(d.device,&li,nullptr,&pl),"pipeline layout");
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  ci.layout=pl;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=shader(d,path);ci.stage.pName="main";
  vkcheck(vkCreateComputePipelines(d.device,{},1,&ci,nullptr,&pipeline),"pipeline");
  vkDestroyShaderModule(d.device,ci.stage.module,nullptr);
 }
 void dispatch(bool enable){
  unsigned push[]={W,H,unsigned(enable)};
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);
  vkCmdPushConstants(d.cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,12,push);
  vkCmdDispatch(d.cmd,(W+7)/8,(H+7)/8,1);
 }
 ~Pass(){
  vkDestroyPipeline(d.device,pipeline,nullptr);vkDestroyPipelineLayout(d.device,pl,nullptr);
  vkDestroyDescriptorPool(d.device,pool,nullptr);vkDestroyDescriptorSetLayout(d.device,layout,nullptr);
 }
};
}
