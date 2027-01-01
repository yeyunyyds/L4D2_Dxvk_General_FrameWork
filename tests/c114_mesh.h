// SPDX-License-Identifier: MIT
// Controlled indexed draw with no intervening writes from draw to snapshot.
// The binding proof is local to the fixture. No general Studio ownership claim.
bool mesh114{};
const LDBGpuBufferApi* slices114{};
IDirect3DVertexBuffer9* vb114{};
IDirect3DIndexBuffer9* ib114{};
Scratch58 staging114;
uint64_t ticket114{},generation114{};
unsigned char expected114[92]{};
unsigned verified114{};
void draw114(IDirect3DDevice9* d,const void* vertices){
 if(!vb114){
  OK(d->CreateVertexBuffer(80,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb114,nullptr));
  OK(d->CreateIndexBuffer(12,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib114,nullptr));
 }
 assert(!ticket114);
 unsigned short indices[]={0,1,2,2,1,3};
 std::memcpy(expected114,vertices,80);std::memcpy(expected114+80,indices,12);
 void* ptr{};
 OK(vb114->Lock(0,80,&ptr,D3DLOCK_DISCARD));std::memcpy(ptr,vertices,80);OK(vb114->Unlock());
 OK(ib114->Lock(0,12,&ptr,D3DLOCK_DISCARD));std::memcpy(ptr,indices,12);OK(ib114->Unlock());
 OK(d->SetStreamSource(0,vb114,0,20));OK(d->SetIndices(ib114));
 OK(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,4,0,2));
}
void* WINAPI record114(void*,const LDBGpuContext* ctx,const LDBGpuBuffer* a,uint32_t count){
 assert(count==2&&a[0].resourceType==D3DRTYPE_VERTEXBUFFER&&a[1].resourceType==D3DRTYPE_INDEXBUFFER);
 auto& bank=staging114;
 auto& pool=bank.pool;auto& cmd=bank.cmd;auto& memory=bank.memory;
 auto& dst=bank.dst;auto& pixel=bank.pixel;
 auto instance=(VkInstance)ctx->instance;auto device=(VkDevice)ctx->device;
 auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx->getInstanceProcAddr);
 if(!pool){
  VK(vkCreateCommandPool);VK(vkAllocateCommandBuffers);VK(vkCreateBuffer);VK(vkGetBufferMemoryRequirements);
  VK(vkGetPhysicalDeviceMemoryProperties);VK(vkAllocateMemory);VK(vkBindBufferMemory);VK(vkMapMemory);
  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pi.queueFamilyIndex=ctx->queueFamily;OK(vkCreateCommandPool(device,&pi,nullptr,&pool));
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  OK(vkAllocateCommandBuffers(device,&ai,&cmd));
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=92;bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;OK(vkCreateBuffer(device,&bi,nullptr,&dst));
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
  void* ptr=nullptr;OK(vkMapMemory(device,memory,0,92,0,&ptr));pixel=static_cast<uint32_t*>(ptr);
 }
 VK(vkResetCommandPool);VK(vkBeginCommandBuffer);VK(vkEndCommandBuffer);
 VK(vkCmdPipelineBarrier);VK(vkCmdCopyBuffer);
 OK(vkResetCommandPool(device,pool,0));
 VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 OK(vkBeginCommandBuffer(cmd,&begin));
 VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 barrier.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT;
 barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
  VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&barrier,0,nullptr,0,nullptr);
 for(unsigned k=0;k<2;++k){
  auto& b=a[k];unsigned bytes=k?12:80;
  std::printf("C114_SLICE index=%u bytes=%llu id=%llu storage=%llu upload=%llu flags=%u\n",
   k,b.length,b.bufferId,b.storageGeneration,b.uploadSerial,b.flags);
  assert(b.bufferId&&b.uploadSerial&&b.deviceGeneration==generation114&&b.length>=bytes&&
         b.buffer&&!(b.offset%4)&&(b.usage&VK_BUFFER_USAGE_TRANSFER_SRC_BIT));
  VkBufferCopy region{b.offset,k?80ull:0ull,bytes};
  vkCmdCopyBuffer(cmd,(VkBuffer)b.buffer,dst,1,&region);
 }
 barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
 barrier.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
  0,1,&barrier,0,nullptr,0,nullptr);
 OK(vkEndCommandBuffer(cmd));return cmd;
}
void submit114(IDirect3DDevice9* d,uint64_t generation){
 IDirect3DVertexBuffer9* vb{};IDirect3DIndexBuffer9* ib{};UINT offset{},stride{};
 OK(d->GetStreamSource(0,&vb,&offset,&stride));OK(d->GetIndices(&ib));
 assert(vb==vb114&&ib==ib114&&!offset&&stride==20&&!ticket114);
 IDirect3DResource9* inputs[]={vb,ib};generation114=generation;
 OK(slices114->submit(d,inputs,2,record114,nullptr,&ticket114,generation));
 assert(ticket114);vb->Release();ib->Release();
}
