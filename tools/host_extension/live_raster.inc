// Included inside ldgf_depth::Probe. Private depth images remain owned by
// Probe; the source DXVK image is never touched here. Bounded diagnostic.
private:
 struct RasterBuffer{VkBuffer b{};VkDeviceMemory m{};void* ptr=nullptr;VkDeviceSize size=0;};
 struct RasterStats{uint32_t projected,covered,valid,moving,invalid,decomposed,cameraMoving,boneMoving,maxMotion,maxCamera,maxBone,nearDepth,behindDepth,aheadDepth,clearDepth,unknownDepth,compositeModel,compositeCamera,compositeInvalid,compositeUnknown,lateNear,lateBehind,lateAhead,lateClear,lateUnknown,gained,lost;};
 static_assert(sizeof(RasterStats)==108,"stats ABI");
 struct RasterResources{
  RasterBuffer bufs[6]{};Image mv{},mask{},nearest{},composite{};
  bool compositeInitialized=false;
  VkDescriptorSetLayout sl{},statsSl{};VkDescriptorPool dp{},statsDp{};VkDescriptorSet ds{},statsDs{};
  VkPipelineLayout pl{},statsPl{};VkRenderPass rp{};VkFramebuffer fb{};VkPipeline pipe{},statsPipe{};
  VkShaderModule vs{},fs{},cs{};
  PFN_vkDestroyRenderPass destroyPass=nullptr;PFN_vkDestroyFramebuffer destroyFb=nullptr;
  struct GeometrySlot{RasterBuffer vb{},ib{};std::shared_ptr<const ldgf_live::geo::Mesh> mesh;std::vector<uint32_t> selection;};
  GeometrySlot geometry[4]{};
 } rr;
 void dropRasterBuffer(RasterBuffer& b)noexcept{
  if(b.ptr)vkUnmapMemory(device,b.m);if(b.b)vkDestroyBuffer(device,b.b,nullptr);if(b.m)vkFreeMemory(device,b.m,nullptr);b={};
 }
 void destroyRaster()noexcept{
  if(rr.pipe)vkDestroyPipeline(device,rr.pipe,nullptr);
  if(rr.statsPipe)vkDestroyPipeline(device,rr.statsPipe,nullptr);
  if(rr.fb)rr.destroyFb(device,rr.fb,nullptr);
  if(rr.rp)rr.destroyPass(device,rr.rp,nullptr);
  if(rr.pl)vkDestroyPipelineLayout(device,rr.pl,nullptr);
  if(rr.statsPl)vkDestroyPipelineLayout(device,rr.statsPl,nullptr);
  if(rr.dp)vkDestroyDescriptorPool(device,rr.dp,nullptr);
  if(rr.statsDp)vkDestroyDescriptorPool(device,rr.statsDp,nullptr);
  if(rr.sl)vkDestroyDescriptorSetLayout(device,rr.sl,nullptr);
  if(rr.statsSl)vkDestroyDescriptorSetLayout(device,rr.statsSl,nullptr);
  if(rr.vs)vkDestroyShaderModule(device,rr.vs,nullptr);
  if(rr.fs)vkDestroyShaderModule(device,rr.fs,nullptr);
  if(rr.cs)vkDestroyShaderModule(device,rr.cs,nullptr);
  drop(rr.composite);drop(rr.nearest);drop(rr.mask);drop(rr.mv);for(auto& b:rr.bufs)dropRasterBuffer(b);for(auto& slot:rr.geometry){dropRasterBuffer(slot.vb);dropRasterBuffer(slot.ib);}
  rr={};
 }
public:
 struct RasterResult{uint32_t projected=0,covered=0,valid=0,moving=0,invalid=0,decomposed=0,cameraMoving=0,boneMoving=0;uint32_t nearDepth=0,behindDepth=0,aheadDepth=0,clearDepth=0,unknownDepth=0,compositeModel=0,compositeCamera=0,compositeInvalid=0,compositeUnknown=0;float maxMotion=0,maxCamera=0,maxBone=0;uint32_t lateNear=0,lateBehind=0,lateAhead=0,lateClear=0,lateUnknown=0,gained=0,lost=0,reusedModels=0;bool lateAvailable=false;double gpuMs=-1;bool pipelineReused=false,geometryReused=false;};
 RasterResult raster(const std::vector<ldgf_live::DrawInput>& inputs,const float* nowClip,const float* prevClip){
  require(initialized&&device&&queue&&graphicsQueue&&!inputs.empty()&&inputs.size()<=4&&uint64_t(width)*height<=4194304,"raster prerequisites");
  struct Span{uint32_t slot,count,bone,bones;};
  std::vector<Span> spans;std::vector<ldgf_live::geo::Affine> now,prev;
  size_t vertices=0,indices=0;
  for(size_t i=0;i<inputs.size();++i){
   const auto& in=inputs[i];
   require(in.mesh&&!in.indices.empty()&&!in.current.empty()&&in.current.size()==in.previous.size()&&in.current.size()<=256,"batch input");
   spans.push_back({0,uint32_t(in.indices.size()),uint32_t(now.size()),uint32_t(in.current.size())});
   vertices+=in.mesh->vertices.size();indices+=in.indices.size();
   require(vertices<=500000&&indices<=3000000,"batch geometry cap");
   now.insert(now.end(),in.current.begin(),in.current.end());prev.insert(prev.end(),in.previous.begin(),in.previous.end());

  }
  auto loader=GetModuleHandleW(L"vulkan-1.dll");require(loader!=nullptr,"raster loader");
  auto gipa=reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader,"vkGetInstanceProcAddr"));require(gipa!=nullptr,"raster instance proc");
  auto gdpa=reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(instance,"vkGetDeviceProcAddr"));
  auto getFormats=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(gipa(instance,"vkGetPhysicalDeviceFormatProperties"));
  require(gdpa&&getFormats,"raster query");
  VkFormatProperties depthProps{};getFormats(physical,VK_FORMAT_D32_SFLOAT,&depthProps);require(depthProps.optimalTilingFeatures&VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT,"private model depth format");
  for(auto fmt:{VK_FORMAT_R32G32B32A32_SFLOAT,VK_FORMAT_R8_UINT}){
   VkFormatProperties props{};getFormats(physical,fmt,&props);
   require((props.optimalTilingFeatures&(VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))==
    (VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT),"raster attachment format");
  }
#define RF(n) auto n=reinterpret_cast<PFN_##n>(gdpa(device,#n));require(n!=nullptr,#n)
  RF(vkCreateRenderPass);RF(vkDestroyRenderPass);RF(vkCreateFramebuffer);RF(vkDestroyFramebuffer);
  RF(vkCreateGraphicsPipelines);RF(vkCmdBeginRenderPass);RF(vkCmdEndRenderPass);
  RF(vkCmdBindVertexBuffers);RF(vkCmdBindIndexBuffer);RF(vkCmdDrawIndexed);
#undef RF
  rr.destroyPass=vkDestroyRenderPass;rr.destroyFb=vkDestroyFramebuffer;
  auto& bufs=rr.bufs;auto& mv=rr.mv;auto& mask=rr.mask;
  auto& sl=rr.sl;auto& dp=rr.dp;auto& ds=rr.ds;auto& pl=rr.pl;auto& rp=rr.rp;auto& fb=rr.fb;auto& pipe=rr.pipe;auto& vs=rr.vs;auto& fs=rr.fs;
  auto buffer=[&](RasterBuffer& b,VkDeviceSize size,VkBufferUsageFlags usage,const void* data){
   if(b.b&&b.size<size)dropRasterBuffer(b);
   if(!b.b){
   VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};ci.size=size;ci.usage=usage;
   check(vkCreateBuffer(device,&ci,nullptr,&b.b),"raster buffer");
   VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,b.b,&req);
   b.m=alloc(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
   check(vkBindBufferMemory(device,b.b,b.m,0),"raster bind buffer");
   check(vkMapMemory(device,b.m,0,VK_WHOLE_SIZE,0,&b.ptr),"raster map");
   b.size=size;}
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
   cp.limits[0]=cp.limits[1]=uint32_t(now.size());cp.limits[2]=width;cp.limits[3]=height;
   cp.policy[0]=.0002f;cp.policy[1]=.003f;
   result.pipelineReused=pipe!=VK_NULL_HANDLE;
   result.lateAvailable=lateSnapshot;cp.policy[2]=lateSnapshot?1.f:0.f;
   // Reserve reusable slots before replacing any unmatched geometry.
   bool used[4]{};std::vector<int> slots(inputs.size(),-1);
   for(size_t i=0;i<inputs.size();++i)for(int j=0;j<4;++j)if(!used[j]&&rr.geometry[j].mesh==inputs[i].mesh&&rr.geometry[j].selection==inputs[i].indices){used[j]=true;slots[i]=j;++result.reusedModels;break;}
   for(size_t i=0;i<inputs.size();++i){
    const auto& in=inputs[i];int j=slots[i];
    if(j<0){
     for(int k=0;k<4;++k)if(!used[k]&&!rr.geometry[k].mesh){j=k;break;}
     if(j<0)for(int k=0;k<4;++k)if(!used[k]){j=k;break;}
     require(j>=0,"geometry slot");used[j]=true;
     auto& slot=rr.geometry[j];
     buffer(slot.vb,in.mesh->vertices.size()*sizeof(ldgf_live::geo::Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,in.mesh->vertices.data());
     buffer(slot.ib,in.indices.size()*4,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,in.indices.data());
     slot.mesh=in.mesh;slot.selection=in.indices;
    }
    spans[i].slot=uint32_t(j);
   }
   result.geometryReused=result.reusedModels==inputs.size();
   buffer(bufs[2],sizeof(cp),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,&cp);
   // Fixed palette capacity: descriptors and allocations remain stable.
   buffer(bufs[3],1024*48u,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,nullptr);
   buffer(bufs[4],1024*48u,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,nullptr);
   buffer(bufs[3],now.size()*48,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,now.data());
   buffer(bufs[4],prev.size()*48,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,prev.data());
   RasterStats zero{};
   buffer(bufs[5],sizeof(zero),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,&zero);
   if(!pipe){
   image(mv,VK_FORMAT_R32G32B32A32_SFLOAT,width,height,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   image(mask,VK_FORMAT_R8_UINT,width,height,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   image(rr.nearest,VK_FORMAT_D32_SFLOAT,width,height,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
   image(rr.composite,VK_FORMAT_R32G32B32A32_SFLOAT,width,height,VK_IMAGE_USAGE_STORAGE_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
   VkDescriptorSetLayoutBinding bindings[]={
    {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
    {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
    {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr},
    {3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
    {4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},{5,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
   VkDescriptorSetLayoutCreateInfo sci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sci.bindingCount=6;sci.pBindings=bindings;
   check(vkCreateDescriptorSetLayout(device,&sci,nullptr,&sl),"raster descriptor layout");
   VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,3}};
   VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};dpi.maxSets=1;dpi.poolSizeCount=3;dpi.pPoolSizes=sizes;
   check(vkCreateDescriptorPool(device,&dpi,nullptr,&dp),"raster descriptor pool");
   VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};dai.descriptorPool=dp;dai.descriptorSetCount=1;dai.pSetLayouts=&sl;
   check(vkAllocateDescriptorSets(device,&dai,&ds),"raster descriptors");
   VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,20};
   VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pli.setLayoutCount=1;pli.pSetLayouts=&sl;pli.pushConstantRangeCount=1;pli.pPushConstantRanges=&pr;
   check(vkCreatePipelineLayout(device,&pli,nullptr,&pl),"raster pipeline layout");
   VkAttachmentDescription attachments[3]{};attachments[0].format=VK_FORMAT_R32G32B32A32_SFLOAT;attachments[1].format=VK_FORMAT_R8_UINT;
   for(auto& a:attachments){a.samples=VK_SAMPLE_COUNT_1_BIT;a.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;a.storeOp=VK_ATTACHMENT_STORE_OP_STORE;a.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;a.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;a.finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;}
   attachments[2].format=VK_FORMAT_D32_SFLOAT;attachments[2].storeOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;attachments[2].finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
   VkAttachmentReference depthRef{2,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
   VkAttachmentReference refs[]={{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{1,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
   VkSubpassDescription sub{};sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;sub.colorAttachmentCount=2;sub.pColorAttachments=refs;sub.pDepthStencilAttachment=&depthRef;
   VkSubpassDependency dep[2]{};
   dep[0].srcSubpass=VK_SUBPASS_EXTERNAL;dep[0].dstSubpass=0;dep[0].srcStageMask=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;dep[0].dstStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;dep[0].srcAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;dep[0].dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
   dep[1].srcSubpass=0;dep[1].dstSubpass=VK_SUBPASS_EXTERNAL;dep[1].srcStageMask=VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;dep[1].dstStageMask=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;dep[1].srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;dep[1].dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
   VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};ri.attachmentCount=3;ri.pAttachments=attachments;ri.subpassCount=1;ri.pSubpasses=&sub;ri.dependencyCount=2;ri.pDependencies=dep;
   check(vkCreateRenderPass(device,&ri,nullptr,&rp),"raster render pass");
   VkImageView views[]={mv.view,mask.view,rr.nearest.view};VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};fi.renderPass=rp;fi.attachmentCount=3;fi.pAttachments=views;fi.width=width;fi.height=height;fi.layers=1;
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
   VkPipelineDepthStencilStateCreateInfo dz{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};dz.depthTestEnable=VK_TRUE;dz.depthWriteEnable=VK_TRUE;dz.depthCompareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
   VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};gi.stageCount=2;gi.pStages=stages;gi.pVertexInputState=&vi;gi.pInputAssemblyState=&ia;gi.pViewportState=&vp;gi.pRasterizationState=&rs;gi.pMultisampleState=&ms;gi.pColorBlendState=&cb;gi.pDepthStencilState=&dz;gi.layout=pl;gi.renderPass=rp;
   check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&gi,nullptr,&pipe),"raster pipeline");
   VkDescriptorSetLayoutBinding sb[]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},{4,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
   VkDescriptorSetLayoutCreateInfo sli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sli.bindingCount=5;sli.pBindings=sb;
   check(vkCreateDescriptorSetLayout(device,&sli,nullptr,&rr.statsSl),"stats descriptor layout");
   VkDescriptorPoolSize sp[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,3},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1}};
   VkDescriptorPoolCreateInfo spi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};spi.maxSets=1;spi.poolSizeCount=3;spi.pPoolSizes=sp;
   check(vkCreateDescriptorPool(device,&spi,nullptr,&rr.statsDp),"stats descriptor pool");
   VkDescriptorSetAllocateInfo sai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};sai.descriptorPool=rr.statsDp;sai.descriptorSetCount=1;sai.pSetLayouts=&rr.statsSl;
   check(vkAllocateDescriptorSets(device,&sai,&rr.statsDs),"stats descriptors");
   VkDescriptorImageInfo imgs[]={{sampler,mv.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{sampler,mask.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{sampler,motion.view,VK_IMAGE_LAYOUT_GENERAL},{VK_NULL_HANDLE,rr.composite.view,VK_IMAGE_LAYOUT_GENERAL}};
   VkDescriptorBufferInfo statsBuf{bufs[5].b,0,sizeof(RasterStats)};
   VkWriteDescriptorSet sw[5]{};for(unsigned i=0;i<5;++i){sw[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;sw[i].dstSet=rr.statsDs;sw[i].dstBinding=i;sw[i].descriptorCount=1;sw[i].descriptorType=sb[i].descriptorType;if(i==2)sw[i].pBufferInfo=&statsBuf;else sw[i].pImageInfo=&imgs[i<2?i:i-1];}
   vkUpdateDescriptorSets(device,5,sw,0,nullptr);
   VkPushConstantRange spr{VK_SHADER_STAGE_COMPUTE_BIT,0,4};
   VkPipelineLayoutCreateInfo spl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};spl.setLayoutCount=1;spl.pSetLayouts=&rr.statsSl;spl.pushConstantRangeCount=1;spl.pPushConstantRanges=&spr;
   check(vkCreatePipelineLayout(device,&spl,nullptr,&rr.statsPl),"stats pipeline layout");
   shader(rr.cs,hostMotionStatsSpirv,sizeof(hostMotionStatsSpirv));
   VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cpi.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cpi.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cpi.stage.module=rr.cs;cpi.stage.pName="main";cpi.layout=rr.statsPl;
   check(vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&cpi,nullptr,&rr.statsPipe),"stats pipeline");
   }
   VkDescriptorBufferInfo bis[]={{bufs[2].b,0,sizeof(cp)},{bufs[3].b,0,VK_WHOLE_SIZE},{bufs[4].b,0,VK_WHOLE_SIZE}};
   // run() flips write after completion. The last completed depth is write^1.
   VkDescriptorImageInfo dis[]={{sampler,depth[write^1u].view,VK_IMAGE_LAYOUT_GENERAL},{sampler,depth[write].view,VK_IMAGE_LAYOUT_GENERAL},{sampler,sourceCopy.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
   VkWriteDescriptorSet writes[6]{};
   for(unsigned i=0;i<6;++i){auto& x=writes[i];x.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;x.dstSet=ds;x.dstBinding=i;x.descriptorCount=1;x.descriptorType=i==0?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:i<3?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;if(i<3)x.pBufferInfo=&bis[i];else x.pImageInfo=&dis[i-3];}
   vkUpdateDescriptorSets(device,6,writes,0,nullptr);

   check(vkResetCommandPool(device,pool,0),"raster reset pool");check(vkResetFences(device,1,&fence),"raster reset fence");
   VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;check(vkBeginCommandBuffer(cmd,&bi),"raster begin");clockBegin();
   VkImageAspectFlags copyAspects=VK_IMAGE_ASPECT_DEPTH_BIT;if(format!=VK_FORMAT_D32_SFLOAT)copyAspects|=VK_IMAGE_ASPECT_STENCIL_BIT;
   barrier(sourceCopy.image,copyAspects,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT);
   for(auto& z:depth)barrier(z.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT);
   VkMemoryBarrier upload{VK_STRUCTURE_TYPE_MEMORY_BARRIER};upload.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT;upload.dstAccessMask=VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|VK_ACCESS_INDEX_READ_BIT|VK_ACCESS_UNIFORM_READ_BIT|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT|VK_PIPELINE_STAGE_VERTEX_SHADER_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&upload,0,nullptr,0,nullptr);
   barrier(motion.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
   barrier(rr.composite.image,VK_IMAGE_ASPECT_COLOR_BIT,rr.compositeInitialized?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,rr.compositeInitialized?VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT:VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,rr.compositeInitialized?VK_ACCESS_SHADER_WRITE_BIT:0,VK_ACCESS_SHADER_WRITE_BIT);
   VkClearValue clear[3]{};clear[2].depthStencil.depth=1.f;VkRenderPassBeginInfo rbi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};rbi.renderPass=rp;rbi.framebuffer=fb;rbi.renderArea={{0,0},{width,height}};rbi.clearValueCount=3;rbi.pClearValues=clear;
   for(uint32_t mode=0;mode<2;++mode){
   vkCmdBeginRenderPass(cmd,&rbi,VK_SUBPASS_CONTENTS_INLINE);
   vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&ds,0,nullptr);
   VkDeviceSize off=0;
   for(const auto& span:spans){
    const auto& slot=rr.geometry[span.slot];vkCmdBindVertexBuffers(cmd,0,1,&slot.vb.b,&off);vkCmdBindIndexBuffer(cmd,slot.ib.b,0,VK_INDEX_TYPE_UINT32);
    uint32_t push[5]={span.bone,span.bone,span.bones,1,mode};
    vkCmdPushConstants(cmd,pl,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(push),push);
    vkCmdDrawIndexed(cmd,span.count,1,0,0,0);
   }
   vkCmdEndRenderPass(cmd);
   vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,rr.statsPipe);
   vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,rr.statsPl,0,1,&rr.statsDs,0,nullptr);
   vkCmdPushConstants(cmd,rr.statsPl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&mode);
   vkCmdDispatch(cmd,(width+15)/16,(height+15)/16,1);
   if(mode==0){
    VkMemoryBarrier between{VK_STRUCTURE_TYPE_MEMORY_BARRIER};between.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;between.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&between,0,nullptr,0,nullptr);
   }
   }
   for(auto& z:depth)barrier(z.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
   VkMemoryBarrier readback{VK_STRUCTURE_TYPE_MEMORY_BARRIER};readback.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;readback.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&readback,0,nullptr,0,nullptr);
   clockEnd();check(vkEndCommandBuffer(cmd),"raster end");
   VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};si.commandBufferCount=1;si.pCommandBuffers=&cmd;
   interop->LockSubmissionQueue();const auto submitted=vkQueueSubmit(queue,1,&si,fence);interop->ReleaseSubmissionQueue();check(submitted,"raster submit");pending=true;
   check(vkWaitForFences(device,1,&fence,VK_TRUE,5000000000ull),"raster fence");pending=false;rr.compositeInitialized=true;result.gpuMs=clockMs();
   VkMappedMemoryRange mr{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};mr.memory=bufs[5].m;mr.size=VK_WHOLE_SIZE;
   check(vkInvalidateMappedMemoryRanges(device,1,&mr),"raster stats readback");
   RasterStats evidence{};std::memcpy(&evidence,bufs[5].ptr,sizeof(evidence));
   result.projected=evidence.projected;result.covered=evidence.covered;result.valid=evidence.valid;result.moving=evidence.moving;result.invalid=evidence.invalid;
   result.decomposed=evidence.decomposed;result.cameraMoving=evidence.cameraMoving;result.boneMoving=evidence.boneMoving;
   result.nearDepth=evidence.nearDepth;result.behindDepth=evidence.behindDepth;result.aheadDepth=evidence.aheadDepth;result.clearDepth=evidence.clearDepth;result.unknownDepth=evidence.unknownDepth;
   result.compositeModel=evidence.compositeModel;result.compositeCamera=evidence.compositeCamera;result.compositeInvalid=evidence.compositeInvalid;result.compositeUnknown=evidence.compositeUnknown;
   require(uint64_t(result.nearDepth)+result.behindDepth+result.aheadDepth+result.clearDepth+result.unknownDepth==result.projected&&uint64_t(result.compositeModel)+result.compositeCamera+result.compositeInvalid+result.compositeUnknown==uint64_t(width)*height,"coverage/composite partition");
   result.lateNear=evidence.lateNear;result.lateBehind=evidence.lateBehind;result.lateAhead=evidence.lateAhead;result.lateClear=evidence.lateClear;result.lateUnknown=evidence.lateUnknown;result.gained=evidence.gained;result.lost=evidence.lost;
   require(uint64_t(result.lateNear)+result.lateBehind+result.lateAhead+result.lateClear+result.lateUnknown==(result.lateAvailable?result.projected:0)&&uint64_t(result.nearDepth)+result.gained==uint64_t(result.lateAvailable?result.lateNear:result.nearDepth)+result.lost,"late coverage partition");
   result.maxMotion=asFloat(evidence.maxMotion);result.maxCamera=asFloat(evidence.maxCamera);result.maxBone=asFloat(evidence.maxBone);
   require(result.covered<=result.projected&&result.valid<=result.covered&&result.decomposed<=result.valid&&result.boneMoving<=result.decomposed&&result.cameraMoving<=result.decomposed&&result.moving<=result.valid,"raster stats invariant");
  }catch(...){drain();destroyRaster();throw;}
  return result;
 }
