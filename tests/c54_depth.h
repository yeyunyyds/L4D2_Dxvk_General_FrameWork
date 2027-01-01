// SPDX-License-Identifier: MIT
#pragma once
// The C54 driver initializes the pipeline before the first draw.
// No borrowed D3D9 depth handle is retained.
struct Depth54 {
 unsigned x95=~0u,y95=~0u;
 VkDescriptorSetLayout layout{};
 VkDescriptorPool pool{};
 VkDescriptorSet set{};
 VkPipelineLayout pl{};
 VkPipeline pipeline{};
 VkImageView view{},motionView{};
 PFN_vkCmdBindPipeline vkCmdBindPipeline{};
 PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets{};
 PFN_vkCmdPushConstants vkCmdPushConstants{};
 PFN_vkCmdDispatch vkCmdDispatch{};
 void init(const LDBGpuContext& c,VkImage image,VkImage mv,bool compose=false){
  auto instance=(VkInstance)c.instance;auto device=(VkDevice)c.device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
  VK(vkCreateImageView);VK(vkCreateShaderModule);VK(vkCreateDescriptorSetLayout);
  VK(vkCreateDescriptorPool);VK(vkAllocateDescriptorSets);VK(vkCreatePipelineLayout);
  VK(vkCreateComputePipelines);VK(vkDestroyShaderModule);
  vkCmdBindPipeline=(PFN_vkCmdBindPipeline)lookup(instance,"vkCmdBindPipeline");
  vkCmdBindDescriptorSets=(PFN_vkCmdBindDescriptorSets)lookup(instance,"vkCmdBindDescriptorSets");
  vkCmdPushConstants=(PFN_vkCmdPushConstants)lookup(instance,"vkCmdPushConstants");
  vkCmdDispatch=(PFN_vkCmdDispatch)lookup(instance,"vkCmdDispatch");
  assert(vkCmdDispatch&&vkCmdPushConstants&&vkCmdBindDescriptorSets&&vkCmdBindPipeline);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
  vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=compose?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_R32_SFLOAT;
  vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  OK(vkCreateImageView(device,&vi,nullptr,&view));
  vi.image=mv;vi.format=VK_FORMAT_R32G32_SFLOAT;
  OK(vkCreateImageView(device,&vi,nullptr,&motionView));
  std::ifstream file(compose?"compose104.spv":occlusion95?"depth95.spv":"depth54.spv",std::ios::binary|std::ios::ate);
  auto len=static_cast<std::streamoff>(file.tellg());
  assert(len>0&&len<1048576&&len%4==0);
  std::vector<uint32_t> words(size_t(len/4));
  file.seekg(0);assert(file.read((char*)words.data(),len));
  VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  si.pCode=words.data();si.codeSize=size_t(len);VkShaderModule module{};
  OK(vkCreateShaderModule(device,&si,nullptr,&module));
  constexpr unsigned nb=1,ni=2,n=3;
  std::vector<VkDescriptorSetLayoutBinding> b(n);
  for(unsigned i=0;i<n;++i)b[i]={i,i<nb?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  di.bindingCount=n;di.pBindings=b.data();
  OK(vkCreateDescriptorSetLayout(device,&di,nullptr,&layout));
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,ni},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,nb}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  pi.poolSizeCount=nb?2:1;pi.pPoolSizes=sizes;pi.maxSets=1;
  OK(vkCreateDescriptorPool(device,&pi,nullptr,&pool));
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=pool;ai.pSetLayouts=&layout;ai.descriptorSetCount=1;
  OK(vkAllocateDescriptorSets(device,&ai,&set));
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,32};
  VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  li.setLayoutCount=1;li.pSetLayouts=&layout;li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
  OK(vkCreatePipelineLayout(device,&li,nullptr,&pl));
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  ci.layout=pl;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=module;ci.stage.pName="main";
  OK(vkCreateComputePipelines(device,{},1,&ci,nullptr,&pipeline));
  vkDestroyShaderModule(device,ci.stage.module,nullptr);
 }

 bool bound=false;
 void bind(const LDBGpuContext& c,VkBuffer input,VkDeviceSize offset=0){
  auto instance=(VkInstance)c.instance;auto device=(VkDevice)c.device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
  VK(vkUpdateDescriptorSets);
  constexpr unsigned nb=1,n=3;
  for(unsigned i=0;i<n;++i){
   VkDescriptorBufferInfo bi{};VkDescriptorImageInfo ii{};
   VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
   w.dstSet=set;w.dstBinding=i;w.descriptorCount=1;w.descriptorType=i?VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
   if(i<nb){bi={input,offset,depthBytes};w.pBufferInfo=&bi;}
   else{ii={VK_NULL_HANDLE,i==1?view:motionView,VK_IMAGE_LAYOUT_GENERAL};w.pImageInfo=&ii;}
   vkUpdateDescriptorSets(device,1,&w,0,nullptr);
  }

  bound=true;
 }
 void dispatch(VkCommandBuffer cmd,unsigned format,float displacement){
  constexpr unsigned W=320,H=192;
  struct {unsigned w,h,fmt;float dx;unsigned x,y,w95,h95;} push{W,H,format,displacement,x95,y95,10,16};
  vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);
  vkCmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(push),&push);
  vkCmdDispatch(cmd,(W+7)/8,(H+7)/8,1);
 }

 void close(const LDBGpuContext& c){
  auto instance=(VkInstance)c.instance;auto device=(VkDevice)c.device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
  VK(vkDestroyPipeline);VK(vkDestroyPipelineLayout);VK(vkDestroyDescriptorPool);
  VK(vkDestroyDescriptorSetLayout);VK(vkDestroyImageView);
  vkDestroyPipeline(device,pipeline,nullptr);vkDestroyPipelineLayout(device,pl,nullptr);
  vkDestroyDescriptorPool(device,pool,nullptr);vkDestroyDescriptorSetLayout(device,layout,nullptr);
  vkDestroyImageView(device,view,nullptr);vkDestroyImageView(device,motionView,nullptr);
 }
};
Depth54 unpack54;
