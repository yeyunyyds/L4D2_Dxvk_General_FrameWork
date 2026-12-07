// Included inside ldgf_depth::Probe. Private depth images remain owned by
// Probe; the source DXVK image is never touched here. Bounded diagnostic.
public:
 struct RasterResult{uint32_t covered=0,valid=0,moving=0,invalid=0;float maxMotion=0;};
 RasterResult raster(const ldgf_live::DrawInput& input,const float* nowClip,const float* prevClip){
  require(initialized&&device&&queue&&graphicsQueue&&input.mesh&&!input.indices.empty()&&
    !input.current.empty()&&input.current.size()==input.previous.size()&&uint64_t(width)*height<=4194304,"raster prerequisites");
  const uint32_t pixels=width*height;
  auto loader=GetModuleHandleW(L"vulkan-1.dll");
  require(loader!=nullptr,"raster loader");
  auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader,"vkGetInstanceProcAddr"));
  require(gipa!=nullptr,"raster instance proc");
  auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(instance,"vkGetDeviceProcAddr"));
  auto getFormats=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(gipa(instance,"vkGetPhysicalDeviceFormatProperties"));
  require(gdpa&&getFormats,"raster query");
  for(auto fmt:{VK_FORMAT_R32G32_SFLOAT,VK_FORMAT_R8_UINT}){
   VkFormatProperties props{};getFormats(physical,fmt,&props);
   require((props.optimalTilingFeatures&(VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT))==
    (VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_TRANSFER_SRC_BIT),"raster attachment format");
  }
#define RF(n) auto n=reinterpret_cast<PFN_##n>(gdpa(device,#n));require(n!=nullptr,#n)
  RF(vkCreateRenderPass);RF(vkDestroyRenderPass);RF(vkCreateFramebuffer);RF(vkDestroyFramebuffer);
  RF(vkCreateGraphicsPipelines);RF(vkCmdBeginRenderPass);RF(vkCmdEndRenderPass);
  RF(vkCmdBindVertexBuffers);RF(vkCmdBindIndexBuffer);RF(vkCmdDrawIndexed);RF(vkCmdCopyImageToBuffer);
#undef RF
  struct Buf {VkBuffer b{};VkDeviceMemory m{};void* ptr=nullptr;};
  Buf bufs[7]{};Image mv{},mask{};
  VkDescriptorSetLayout sl{};VkDescriptorPool dp{};VkDescriptorSet ds{};
  VkPipelineLayout pl{};VkRenderPass rp{};VkFramebuffer fb{};VkPipeline pipe{};
  VkShaderModule vs{},fs{};
  auto cleanup=[&](){
   drain();
   if(pipe)vkDestroyPipeline(device,pipe,nullptr);
   if(fb)vkDestroyFramebuffer(device,fb,nullptr);
   if(rp)vkDestroyRenderPass(device,rp,nullptr);
   if(pl)vkDestroyPipelineLayout(device,pl,nullptr);
   if(dp)vkDestroyDescriptorPool(device,dp,nullptr);
   if(sl)vkDestroyDescriptorSetLayout(device,sl,nullptr);
   if(vs)vkDestroyShaderModule(device,vs,nullptr);
   if(fs)vkDestroyShaderModule(device,fs,nullptr);
   drop(mask);drop(mv);
   for(auto& b:bufs){if(b.ptr)vkUnmapMemory(device,b.m);if(b.b)vkDestroyBuffer(device,b.b,nullptr);if(b.m)vkFreeMemory(device,b.m,nullptr);}
  };
  auto buffer=[&](Buf& b,VkDeviceSize size,VkBufferUsageFlags usage,const void* data){
   VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};ci.size=size;ci.usage=usage;
   check(vkCreateBuffer(device,&ci,nullptr,&b.b),"raster buffer");
   VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,b.b,&req);
   b.m=alloc(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
   check(vkBindBufferMemory(device,b.b,b.m,0),"raster bind buffer");
   check(vkMapMemory(device,b.m,0,VK_WHOLE_SIZE,0,&b.ptr),"raster map");
   if(data){std::memcpy(b.ptr,data,size_t(size));VkMappedMemoryRange mr{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};mr.memory=b.m;mr.size=VK_WHOLE_SIZE;check(vkFlushMappedMemoryRanges(device,1,&mr),"raster upload flush");}
  };
  auto shader=[&](VkShaderModule& m,const uint32_t* words,size_t bytes){
   VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};ci.codeSize=bytes;ci.pCode=words;
   check(vkCreateShaderModule(device,&ci,nullptr,&m),"raster shader");
  };
  RasterResult result{};
  try{
   struct CameraPair{float cur[16],prev[16];uint32_t limits[4];float policy[4];} cp{};
   static_assert(sizeof(CameraPair)==160,"camera ABI");
   std::memcpy(cp.cur,nowClip,64);std::memcpy(cp.prev,prevClip,64);
   cp.limits[0]=cp.limits[1]=uint32_t(input.current.size());cp.limits[2]=width;cp.limits[3]=height;
   cp.policy[0]=.0002f;cp.policy[1]=.003f;
   buffer(bufs[0],input.mesh->vertices.size()*sizeof(ldgf_live::geo::Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,input.mesh->vertices.data());
   buffer(bufs[1],input.indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,input.indices.data());
   buffer(bufs[2],sizeof(cp),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,&cp);
   buffer(bufs[3],input.current.size()*48,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,input.current.data());
   buffer(bufs[4],input.previous.size()*48,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,input.previous.data());
   buffer(bufs[5],VkDeviceSize(pixels)*8,VK_BUFFER_USAGE_TRANSFER_DST_BIT,nullptr);
   buffer(bufs[6],pixels,VK_BUFFER_USAGE_TRANSFER_DST_BIT,nullptr);
   image(mv,VK_FORMAT_R32G32_SFLOAT,width,height,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   image(mask,VK_FORMAT_R8_UINT,width,height,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   VkDescriptorSetLayoutBinding bindings[]={
    {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
    {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
    {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
    {3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
    {4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
   VkDescriptorSetLayoutCreateInfo sci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sci.bindingCount=5;sci.pBindings=bindings;
   check(vkCreateDescriptorSetLayout(device,&sci,nullptr,&sl),"raster descriptor layout");
   VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2}};
   VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dpi.maxSets=1;dpi.poolSizeCount=3;dpi.pPoolSizes=sizes;
   check(vkCreateDescriptorPool(device,&dpi,nullptr,&dp),"raster descriptor pool");
   VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};dai.descriptorPool=dp;dai.descriptorSetCount=1;dai.pSetLayouts=&sl;
   check(vkAllocateDescriptorSets(device,&dai,&ds),"raster descriptors");
   VkDescriptorBufferInfo bis[]={{bufs[2].b,0,sizeof(cp)},{bufs[3].b,0,VK_WHOLE_SIZE},{bufs[4].b,0,VK_WHOLE_SIZE}};
   // run() flips write after completion. The last completed depth is write^1.
   VkDescriptorImageInfo dis[]={{sampler,depth[write^1u].view,VK_IMAGE_LAYOUT_GENERAL},{sampler,depth[write].view,VK_IMAGE_LAYOUT_GENERAL}};
   VkWriteDescriptorSet writes[5]{};
   for(unsigned i=0;i<5;++i){auto& x=writes[i];x.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;x.dstSet=ds;x.dstBinding=i;x.descriptorCount=1;x.descriptorType=bindings[i].descriptorType;if(i<3)x.pBufferInfo=&bis[i];else x.pImageInfo=&dis[i-3];}
   vkUpdateDescriptorSets(device,5,writes,0,nullptr);
   VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT,0,16};
   VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pli.setLayoutCount=1;pli.pSetLayouts=&sl;pli.pushConstantRangeCount=1;pli.pPushConstantRanges=&pr;
   check(vkCreatePipelineLayout(device,&pli,nullptr,&pl),"raster pipeline layout");
   VkAttachmentDescription attachments[2]{};attachments[0].format=VK_FORMAT_R32G32_SFLOAT;attachments[1].format=VK_FORMAT_R8_UINT;
   for(auto& a:attachments){a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;}
   VkAttachmentReference refs[]={{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{1,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
   VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=2;sub.pColorAttachments=refs;
   VkSubpassDependency dep{};dep.srcSubpass=0;dep.dstSubpass=VK_SUBPASS_EXTERNAL;dep.srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dep.dstStageMask=VK_PIPELINE_STAGE_TRANSFER_BIT;dep.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;dep.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};ri.attachmentCount=2;ri.pAttachments=attachments;ri.subpassCount=1;ri.pSubpasses=&sub;ri.dependencyCount=1;ri.pDependencies=&dep;
   check(vkCreateRenderPass(device,&ri,nullptr,&rp),"raster render pass");
   VkImageView views[]={mv.view,mask.view};VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fi.renderPass=rp;fi.attachmentCount=2;fi.pAttachments=views;fi.width=width;fi.height=height;fi.layers=1;
   check(vkCreateFramebuffer(device,&fi,nullptr,&fb),"raster framebuffer");
   shader(vs,hostMotionVertSpirv,sizeof(hostMotionVertSpirv));shader(fs,hostMotionFragSpirv,sizeof(hostMotionFragSpirv));
   VkPipelineShaderStageCreateInfo stages[2]{};for(auto& s:stages){s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;s.pName="main";}stages[0].stage=VK_SHADER_STAGE_VERTEX_BIT;stages[0].module=vs;stages[1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;stages[1].module=fs;
   VkVertexInputBindingDescription vb{0,sizeof(ldgf_live::geo::Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
   VkVertexInputAttributeDescription va[]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,0},{1,0,VK_FORMAT_R32G32B32A32_UINT,12},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,28}};
   VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&vb;vi.vertexAttributeDescriptionCount=3;vi.pVertexAttributeDescriptions=va;
   VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
   VkViewport viewport{0,0,float(width),float(height),0,1};VkRect2D scissor{{0,0},{width,height}};
   VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};vp.viewportCount=vp.scissorCount=1;vp.pViewports=&viewport;vp.pScissors=&scissor;
   VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};rs.polygonMode=VK_POLYGON_MODE_FILL;rs.cullMode=VK_CULL_MODE_NONE;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;rs.lineWidth=1;
   VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
   VkPipelineColorBlendAttachmentState ba[2]{};for(auto& x:ba)x.colorWriteMask=15;
   VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};cb.attachmentCount=2;cb.pAttachments=ba;
   VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};gi.stageCount=2;gi.pStages=stages;gi.pVertexInputState=&vi;gi.pInputAssemblyState=&ia;gi.pViewportState=&vp;gi.pRasterizationState=&rs;gi.pMultisampleState=&ms;gi.pColorBlendState=&cb;gi.layout=pl;gi.renderPass=rp;
   check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&gi,nullptr,&pipe),"raster pipeline");
   check(vkResetCommandPool(device,pool,0),"raster reset pool");check(vkResetFences(device,1,&fence),"raster reset fence");
   VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;check(vkBeginCommandBuffer(cmd,&bi),"raster begin");
   for(auto& z:depth)barrier(z.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT);
   VkMemoryBarrier upload{VK_STRUCTURE_TYPE_MEMORY_BARRIER};upload.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT;upload.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT|VK_ACCESS_UNIFORM_READ_BIT|VK_ACCESS_SHADER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT|VK_PIPELINE_STAGE_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,1,&upload,0,nullptr,0,nullptr);
   VkClearValue clear[2]{};VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};rbi.renderPass=rp;rbi.framebuffer=fb;rbi.renderArea={{0,0},{width,height}};rbi.clearValueCount=2;rbi.pClearValues=clear;
   vkCmdBeginRenderPass(cmd,&rbi,VK_SUBPASS_CONTENTS_INLINE);
   vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&ds,0,nullptr);
   uint32_t push[4]={0,0,uint32_t(input.current.size()),1};
   vkCmdPushConstants(cmd,pl,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(push),push);
   VkDeviceSize off=0;vkCmdBindVertexBuffers(cmd,0,1,&bufs[0].b,&off);vkCmdBindIndexBuffer(cmd,bufs[1].b,0,VK_INDEX_TYPE_UINT32);vkCmdDrawIndexed(cmd,uint32_t(input.indices.size()),1,0,0,0);vkCmdEndRenderPass(cmd);
   VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={width,height,1};
   vkCmdCopyImageToBuffer(cmd,mv.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,bufs[5].b,1,&copy);vkCmdCopyImageToBuffer(cmd,mask.image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,bufs[6].b,1,&copy);
   for(auto& z:depth)barrier(z.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
   VkMemoryBarrier readback{VK_STRUCTURE_TYPE_MEMORY_BARRIER};readback.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;readback.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&readback,0,nullptr,0,nullptr);
   check(vkEndCommandBuffer(cmd),"raster end");
   VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cmd;
   interop->LockSubmissionQueue();const auto submitted=vkQueueSubmit(queue,1,&si,fence);interop->ReleaseSubmissionQueue();check(submitted,"raster submit");pending=true;
   check(vkWaitForFences(device,1,&fence,VK_TRUE,5000000000ull),"raster fence");pending=false;
   for(unsigned i=5;i<7;++i){VkMappedMemoryRange mr{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};mr.memory=bufs[i].m;mr.size=VK_WHOLE_SIZE;check(vkInvalidateMappedMemoryRanges(device,1,&mr),"raster readback");}
   const auto* m=static_cast<const uint8_t*>(bufs[6].ptr);const auto* v=static_cast<const float*>(bufs[5].ptr);
   for(uint32_t i=0;i<pixels;++i){
    if(m[i]>2||!std::isfinite(v[2*i])||!std::isfinite(v[2*i+1])){++result.invalid;continue;}
    if(m[i])++result.covered;
    if(m[i]==2){++result.valid;const float len=std::hypot(v[2*i],v[2*i+1]);if(len>.01f)++result.moving;if(len>result.maxMotion)result.maxMotion=len;}
   }
  }catch(...){cleanup();throw;}
  cleanup();return result;
 }
