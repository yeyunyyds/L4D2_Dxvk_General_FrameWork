// SPDX-License-Identifier: MIT
// Included by the native stream test after makeDepth/barrier. Synthetic
// images, real Vulkan producer, binary waits, transfer reads and last fence.
struct Tiles48 {
 Driver& d;
 VkFormat fmt;
 Depth colors48[2];
 unsigned char ref[c25::bytes]{};
 c42::Reader::Downstream outputs{};
 c27_join::SignalChain chain{};
 ldgf_asteria_v2::Submission bound{};
 Tiles48(Driver& driver,bool bgra,bool overlay=false):d(driver),
   fmt(bgra?VK_FORMAT_B8G8R8A8_UNORM:VK_FORMAT_R8G8B8A8_UNORM){
  Buffer staging(d,W*H*8);
  auto bytes=static_cast<unsigned char*>(staging.mapped);
  d.begin();
  for(unsigned k=0;k<2;++k){
   colors48[k]=makeDepth(d,fmt);
   auto src=bytes+k*W*H*4;
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
    auto p=src+4*(y*W+x);
    const auto in=[&](unsigned n){return x-c25::origin(W,n,0)<8&&y-c25::origin(H,n,1)<8;};
    p[0]=uint8_t(x*3+y);p[1]=uint8_t(y*7+x);p[2]=uint8_t(x^y);p[3]=193;
    if(k&&bgra&&in(6))p[1]^=1; // single-code difference throughout tile six
    if(k&&overlay){p[0]=in(6)?64:0;p[1]=p[2]=0;p[3]=in(6)?128:0;}
    else if(k&&in(3))p[3]=5; // alpha-only must stay out of RGB change count
   }
   for(unsigned i=0;i<c25::count;i++)for(unsigned y=0;y<8;++y)
    std::memcpy(ref+i*512+(1-k)*256+32*y,src+4*((c25::origin(H,i,1)+y)*W+c25::origin(W,i,0)),32);
   const auto image=colors48[k].image;
   barrier(d.cmd,image,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
     0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_IMAGE_ASPECT_COLOR_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
   VkBufferImageCopy r{};r.bufferOffset=k*W*H*4;r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   r.imageExtent={W,H,1};
   vkCmdCopyBufferToImage(d.cmd,staging.buffer,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&r);
   barrier(d.cmd,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
     VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,VK_IMAGE_ASPECT_COLOR_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }
  d.submit();
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkcheck(vkCreateSemaphore(d.device,&si,nullptr,&outputs.graphics),"post graphics");
  vkcheck(vkCreateSemaphore(d.device,&si,nullptr,&outputs.interpolation),"post interpolation");
  vkcheck(vkCreateFence(d.device,&fi,nullptr,&outputs.done),"post fence");
 }
 c42::Colors colors()const{
  return {colors48[0].image,colors48[1].image,fmt,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,ref};
 }
 c27_join::Signals next() const {
  using ldgf_c03_native_ready::nativeHandle;
  return {nativeHandle(outputs.graphics),nativeHandle(outputs.interpolation)};
 }
 void reserve(c42::Lease& lease,const c27_join::Ticket& ticket){
  using ldgf_c03_native_ready::nativeHandle;
  c27_join::Producer p{ticket,nativeHandle(d.queue),nativeHandle(lease.depthImage()),nativeHandle(lease.motionImage()),
    {nativeHandle(lease.nativeGraphicsReady()),nativeHandle(lease.nativeInterpolationReady())}};
  bound.ticket=ticket;bound.producerQueue=p.queue;bound.depthImage=p.depth;bound.motionImage=p.motion;
  bound.hudlessImage=nativeHandle(colors48[0].image);bound.uiImage=nativeHandle(colors48[1].image);
  if(chain.reserve(p,ticket,p.queue,p.signals,p.signals,bound.hudlessImage,bound.uiImage)||
     !chain.reserve(p,ticket,p.queue,p.signals,next(),bound.hudlessImage,bound.uiImage))
   throw std::runtime_error("reserve exact post signals");
 }
 void consume(c42::Lease& lease,c42::Reader& reader,const c27_join::Ticket& live,float z,float x,float y){
  ldgf_asteria_v2::ReadyWaits ready{};
  if(!chain.submitted(true)||!chain.take(live,bound,next(),ready)||chain.take(live,bound,next(),ready))
   throw std::runtime_error("binary signal consumption");
  Buffer check(d,16);
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=d.pool;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;ai.commandBufferCount=2;
  VkCommandBuffer cmds[2]{};
  vkcheck(vkAllocateCommandBuffers(d.device,&ai,cmds),"consumer commands");
  for(unsigned k=0;k<2;k++){
   auto cmd=cmds[k];
   VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
   vkcheck(vkBeginCommandBuffer(cmd,&begin),"post begin");
   auto image=k?lease.motionImage():lease.depthImage();
   barrier(cmd,image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
     VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_IMAGE_ASPECT_COLOR_BIT,
     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
   VkBufferImageCopy pixel{};pixel.bufferOffset=8*k;pixel.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   pixel.imageOffset={int(W/2),int(H/2),0};pixel.imageExtent={1,1,1};
   vkCmdCopyImageToBuffer(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,check.buffer,1,&pixel);
   barrier(cmd,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
     VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_READ_BIT,VK_IMAGE_ASPECT_COLOR_BIT,
     VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
   vkcheck(vkEndCommandBuffer(cmd),"post end");
   VkPipelineStageFlags stage=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
   VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   info.waitSemaphoreCount=1;info.pWaitSemaphores=k?&outputs.interpolation:&outputs.graphics;
   info.pWaitDstStageMask=&stage;info.commandBufferCount=1;info.pCommandBuffers=&cmd;
   vkcheck(vkQueueSubmit(d.queue,1,&info,k?outputs.done:VK_NULL_HANDLE),"post read");
   if(!k){
    // Test-only wait. Prove a completed writer does not authorize retirement.
    vkcheck(vkWaitForFences(d.device,1,&reader.fence,VK_TRUE,5000000000ull),"writer");
    c42::Stats stats{};
    if(reader.poll(stats)||!reader.owner)throw std::runtime_error("reader retired early");
   }
  }
  vkcheck(vkWaitForFences(d.device,1,&outputs.done,VK_TRUE,5000000000ull),"post done");
  const auto data=static_cast<const float*>(check.mapped);
  if(!(std::fabs(data[0]-z)<.001&&std::fabs(data[2]-x)<.001&&std::fabs(data[3]-y)<.001))
   throw std::runtime_error("post queue did not read patched center");
  vkFreeCommandBuffers(d.device,d.pool,2,cmds);
 }
 ~Tiles48(){
  vkDestroySemaphore(d.device,outputs.graphics,nullptr);
  vkDestroySemaphore(d.device,outputs.interpolation,nullptr);
  vkDestroyFence(d.device,outputs.done,nullptr);
  for(auto& c:colors48){vkDestroyImage(d.device,c.image,nullptr);vkFreeMemory(d.device,c.memory,nullptr);}
 }
};
