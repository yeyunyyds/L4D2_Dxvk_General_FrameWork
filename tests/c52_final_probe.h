// SPDX-License-Identifier: MIT
// Two bounded secondary buffers. Read the supplied pre-blit source,
// never the WSI target. No allocation, queue operation or waiting in record.
struct FinalProbe {
 bool endpoint70=false,draw92=false;
 VkCommandPool pool{};
 VkCommandBuffer cmd{};
 VkDeviceMemory memory{};
 VkBuffer dst{};
 uint32_t* pixel{};
 uint64_t signature{};
 std::atomic<uint64_t> token{},previous{};
 std::atomic<unsigned> status{};
 uint32_t width{},height{},bytes{};
 PFN_vkBeginCommandBuffer beginFn{};
 PFN_vkEndCommandBuffer endFn{};
 PFN_vkCmdPipelineBarrier barrierFn{};
 PFN_vkCmdCopyImageToBuffer copyFn{};
 void init(const LDBGpuContext* ctx,unsigned w,unsigned h){
  width=w;height=h;bytes=w*h*4;
  auto instance=(VkInstance)ctx->instance;auto device=(VkDevice)ctx->device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx->getInstanceProcAddr);
  VK(vkBeginCommandBuffer);VK(vkEndCommandBuffer);VK(vkCmdPipelineBarrier);VK(vkCmdCopyImageToBuffer);
  beginFn=vkBeginCommandBuffer;endFn=vkEndCommandBuffer;barrierFn=vkCmdPipelineBarrier;copyFn=vkCmdCopyImageToBuffer;
  VK(vkCreateCommandPool);VK(vkAllocateCommandBuffers);VK(vkCreateBuffer);VK(vkGetBufferMemoryRequirements);
  VK(vkGetPhysicalDeviceMemoryProperties);VK(vkAllocateMemory);VK(vkBindBufferMemory);VK(vkMapMemory);
  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pi.queueFamilyIndex=ctx->queueFamily;OK(vkCreateCommandPool(device,&pi,nullptr,&pool));
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_SECONDARY;
  OK(vkAllocateCommandBuffers(device,&ai,&cmd));
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=2*bytes;bi.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT;OK(vkCreateBuffer(device,&bi,nullptr,&dst));
  VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,dst,&req);
  VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties((VkPhysicalDevice)ctx->physicalDevice,&props);
  VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ma.allocationSize=req.size;
  constexpr auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  for(;ma.memoryTypeIndex<props.memoryTypeCount;++ma.memoryTypeIndex)
   if((req.memoryTypeBits&(1u<<ma.memoryTypeIndex))&&
      (props.memoryTypes[ma.memoryTypeIndex].propertyFlags&flags)==flags)break;
  assert(ma.memoryTypeIndex<props.memoryTypeCount);
  OK(vkAllocateMemory(device,&ma,nullptr,&memory));OK(vkBindBufferMemory(device,dst,memory,0));
  void* ptr=nullptr;OK(vkMapMemory(device,memory,0,2*bytes,0,&ptr));pixel=static_cast<uint32_t*>(ptr);

 }
 VkCommandBuffer capture(const LdbPassFrameV2* a,unsigned index){
  if(token.load())return nullptr;
  if(!a->token||a->extent.width!=width||a->extent.height!=height||a->extent.depth!=1||
     a->samples!=VK_SAMPLE_COUNT_1_BIT||a->format!=VK_FORMAT_B8G8R8A8_UNORM||
     !(a->usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||!a->layout){status=3;return nullptr;}
  token.store(a->token);
 VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 VkCommandBufferInheritanceInfo inherit{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO};
 begin.pInheritanceInfo=&inherit;
 OK(beginFn(cmd,&begin));
 if(gpuRoute&&!endpoint70&&!draw92){
  auto& src=privateImages[index];
  if(!src.ready.load()||!ldgf::hev2::writeWorker(cmd,*a,src.device,src.image,sdk54?VkExtent2D{320,192}:VkExtent2D{64,64},src.barrier,src.blit)){
   status=4;return nullptr;
  }
 }
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=(VkImage)a->image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.oldLayout=VkImageLayout(a->layout);b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 barrierFn(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 VkBufferImageCopy region{};region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
 region.imageExtent=a->extent;
 if(endpoint70||(spin134&&!draw92)){region.imageOffset={0,36,0};region.imageExtent={320,1,1};region.bufferOffset=36*320*4;}
 copyFn(cmd,b.image,b.newLayout,dst,1,&region);
 if(endpoint70&&compose104){
  region.imageOffset.y=90;region.bufferOffset=90*320*4;
  copyFn(cmd,b.image,b.newLayout,dst,1,&region);
 }
 if(sdk54&&!endpoint70&&!draw92){
  region.bufferOffset=bytes+(spin134?36*320*4:0);
  copyFn(cmd,privateImages[index].image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&region);
 }
 std::swap(b.oldLayout,b.newLayout);b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
 VkMemoryBarrier cpu{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 cpu.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;cpu.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 barrierFn(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
   0,1,&cpu,0,nullptr,1,&b);
 OK(endFn(cmd));return cmd;
}

 void verify(const LDBGpuContext& c,unsigned index,bool replay,bool recycle=false){
  assert(status==1&&token);
  if(endpoint70){
   for(unsigned x=0;x<320;++x){
    unsigned left=spin134?5*native134[index]:5*((current107?15u+offset123:sdk53.firstOutput)+index-unsigned(rolling91));
    unsigned expected=x>=left&&x<left+50?255:85;
    if(!burst75||eligible75)assert(((workerRows68[index+1-unsigned(rolling91)][x]>>8)&255)==expected);
    assert(((pixel[36*320+x]>>8)&255)==expected);
   }
  }else if(sdk54){
   auto* p=reinterpret_cast<unsigned char*>(pixel);
   // Only the diagnostic row on the timed path. Structural runs still
   // compare every pixel, including alpha, after actual GPU retirement.
   const unsigned lo=spin134?36*320*4:0,hi=spin134?lo+320*4:bytes;
   for(unsigned j=lo;j<hi;j+=4){
    auto* ref=p+bytes+j;
    assert(p[j]==ref[2]&&p[j+1]==ref[1]&&p[j+2]==ref[0]&&p[j+3]==ref[3]);
    signature=signature*131+pixel[j/4];
   }
  }else if(replay){
   std::ifstream input(index?"verified.rgba":"previous.rgba",std::ios::binary);
   std::vector<unsigned char> ref(bytes);
   assert(input.read(reinterpret_cast<char*>(ref.data()),bytes));
   for(unsigned j=0;j<bytes;j+=4)std::swap(ref[j],ref[j+2]);
   assert(!std::memcmp(pixel,ref.data(),bytes));
  }else for(unsigned j=0;j<bytes/4;++j)assert(pixel[j]==(gpuRoute?0xff0055aeu+0x00090000u*(13+index):(index?0xff34cd87u:0xff753322u)));
 if(recycle){
  // Caller has observed successful final pass retirement.
  auto instance=(VkInstance)c.instance;auto device=(VkDevice)c.device;
  auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
  VK(vkResetCommandPool);
  OK(vkResetCommandPool(device,pool,0));
  previous=token.exchange(0);signature=0;status=0;
 }else close(c);
 }
 void close(const LDBGpuContext& c){
 auto instance=(VkInstance)c.instance;auto device=(VkDevice)c.device;
 auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
 VK(vkDestroyCommandPool);VK(vkUnmapMemory);VK(vkDestroyBuffer);VK(vkFreeMemory);
 vkDestroyCommandPool(device,pool,nullptr);vkUnmapMemory(device,memory);
 vkDestroyBuffer(device,dst,nullptr);vkFreeMemory(device,memory,nullptr);
 }
};
FinalProbe captures[4],native70[9];
