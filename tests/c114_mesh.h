// SPDX-License-Identifier: MIT
// Controlled indexed draw. Two explicit post-draw rewrites are negative controls.
// The binding proof is local to the fixture. No general Studio ownership claim.
bool mesh114{};
const LDBGpuBufferApi* slices114{};
IDirect3DVertexBuffer9* vb114{};
IDirect3DIndexBuffer9* ib114{};
Scratch58 staging114;
uint64_t generation114{};
unsigned char expected114[92]{};
unsigned verified114{},rejected117{};
uint64_t uploads117[2]{},ids117[2]{};
bool unchanged117=true;
uint64_t drawSerial115{};
IDirect3DVertexBuffer9* drawVB115{};
IDirect3DIndexBuffer9* drawIB115{};
void draw114(IDirect3DDevice9* d,const void* vertices){
 if(!vb114){
  OK(d->CreateVertexBuffer(80,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,0,D3DPOOL_DEFAULT,&vb114,nullptr));
  OK(d->CreateIndexBuffer(12,D3DUSAGE_DYNAMIC|D3DUSAGE_WRITEONLY,D3DFMT_INDEX16,D3DPOOL_DEFAULT,&ib114,nullptr));
 }
 assert(staging114.token.phase()==ReadState::Free);
 unsigned short indices[]={0,1,2,2,1,3};
 std::memcpy(expected114,vertices,80);std::memcpy(expected114+80,indices,12);
 void* ptr{};
 OK(vb114->Lock(0,80,&ptr,D3DLOCK_DISCARD));std::memcpy(ptr,vertices,80);OK(vb114->Unlock());
 OK(ib114->Lock(0,12,&ptr,D3DLOCK_DISCARD));std::memcpy(ptr,indices,12);OK(ib114->Unlock());
 OK(d->SetStreamSource(0,vb114,0,20));OK(d->SetIndices(ib114));
 // Record the binding at the indexed draw. UI DrawPrimitiveUP can
 // clear stream zero well before the following BeforePresent.
 assert(!drawVB115&&!drawIB115);
 UINT offset{},stride{};
 OK(d->GetStreamSource(0,&drawVB115,&offset,&stride));OK(d->GetIndices(&drawIB115));
 assert(drawVB115==vb114&&drawIB115==ib114&&!offset&&stride==20);
 drawSerial115=sourceTick;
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
  // The fixture performs one known write of each buffer before each
  // draw. Serial gaps are meaningful only with this known write history.
  if(ids117[k]){
   assert(ids117[k]==b.bufferId);
   if(b.uploadSerial!=uploads117[k]+1)unchanged117=false;
  }else if(b.uploadSerial!=1)unchanged117=false;
  uploads117[k]=b.uploadSerial;ids117[k]=b.bufferId;
  VkBufferCopy region{b.offset,k?80ull:0ull,bytes};
  vkCmdCopyBuffer(cmd,(VkBuffer)b.buffer,dst,1,&region);
 }
 barrier.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT;
 barrier.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
  0,1,&barrier,0,nullptr,0,nullptr);
 OK(vkEndCommandBuffer(cmd));return cmd;
}
void submit114(IDirect3DDevice9* d,uint64_t generation,uint64_t render){
 assert(drawSerial115==sourceTick&&drawVB115&&drawIB115);
 unchanged117=true;generation114=generation;
 auto issue=[&](uint64_t g){return staging114.token.issueMesh(*slices114,d,7,g,render,
     drawVB115,drawIB115,record114,&staging114);};
 assert(issue(generation+1)==E_INVALIDARG&&staging114.token.phase()==ReadState::Free);
 OK(issue(generation));assert(issue(generation)==D3DERR_WASSTILLDRAWING);
 drawVB115->Release();drawIB115->Release();
 drawVB115=nullptr;drawIB115=nullptr;
}
// Preserve the D3D resource identity but overwrite after the selected draw.
void rewrite117(unsigned serial){
 void* ptr{};
 if(serial==10){
  float different=41.f;
  OK(vb114->Lock(0,80,&ptr,D3DLOCK_DISCARD));
  std::memcpy(ptr,expected114,80);std::memcpy(ptr,&different,4);OK(vb114->Unlock());
 }else if(serial==11){
  unsigned short different[]={0,2,1,2,3,1};
  OK(ib114->Lock(0,12,&ptr,D3DLOCK_DISCARD));
  std::memcpy(ptr,different,12);OK(ib114->Unlock());
 }
}
// Fixture-only XYZRHW mesh, with known immutable contents between
// indexed draw and snapshot. Compare against actual SDK input images.
struct Vertex115 {float x,y,z,w;uint32_t color;};
Vertex115 prior115[4]{};
unsigned last115{},moving115{},hidden115{},stationary115{};
void verify115(unsigned serial,const uint32_t* frame){
 Vertex115 now[4];unsigned short indices[6];
 static_assert(sizeof(now)==80);
 std::memcpy(now,staging114.pixel,80);std::memcpy(indices,staging114.pixel+20,12);
 assert(serial==drawSerial115);
 for(auto index:indices)assert(index<4);
 if(last115){
  assert(serial==last115+1);
  for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
   float dx=0,dy=0,depth{};
   unsigned offset=(3*y+1)*320+5*x+2;
   std::memcpy(&depth,frame+4097+offset,4);
   for(unsigned j:{0u,3u}){
    auto i=indices[j],k=indices[j+1],l=indices[j+2];
    auto a=now[i],b=now[k],c=now[l];
    float u=b.x-a.x,v=b.y-a.y,s=c.x-a.x,t=c.y-a.y;
    float px=x+.5f-a.x,py=y+.5f-a.y,det=u*t-v*s;
    assert(det!=0.f);
    float beta=(px*t-py*s)/det,gamma=(u*py-v*px)/det,alpha=1-beta-gamma;
    if(alpha<0||beta<0||gamma<0)continue;
    assert(a.z==b.z&&b.z==c.z&&a.w==1&&b.w==1&&c.w==1);
    if(std::abs(depth-a.z)>0.000001f){assert(depth<a.z);++hidden115;break;}
    dx=5*(alpha*(prior115[i].x-a.x)+beta*(prior115[k].x-b.x)+gamma*(prior115[l].x-c.x));
    dy=3*(alpha*(prior115[i].y-a.y)+beta*(prior115[k].y-b.y)+gamma*(prior115[l].y-c.y));
    ++moving115;break;
   }
   if(!dx&&!dy)++stationary115;
   float vector[2];std::memcpy(vector,frame+4098+320*192+offset*2,8);
   assert(std::abs(dx-vector[0])<.0001f&&std::abs(dy-vector[1])<.0001f);
  }
 }
 last115=serial;std::memcpy(prior115,now,80);
}

// Match only the independently owned fixture buffers. No COM or queue
// operations inside the synchronous render event and no borrowed storage.
uint64_t op115{};
unsigned closed115{};
void observe115(const LdbRenderEvent* e){
 if(!mesh114||!e||e->kind!=LDB_R_INDEXED)return;
 assert(e->size>=sizeof(LdbRenderEvent)&&e->operation&&e->generation==gen&&
        e->indices==drawIB115&&e->streams[0].buffer==drawVB115&&
        !e->streams[0].offset&&e->streams[0].stride==20&&drawSerial115==sourceTick);
 if(!e->after){assert(!op115);op115=e->operation;}
 else{assert(op115==e->operation&&!e->result);op115=0;++closed115;}
}
