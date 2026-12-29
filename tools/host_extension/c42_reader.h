// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include "fsr_f7_stream_converter.h"
#include "pose_candidate.h"
#include "c48_evidence.h"
namespace c42 {
using Lease=ldgf_asteria_copy::Lease;
struct Colors { VkImage pre{},final{};VkFormat format{};VkImageLayout layout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; const unsigned char* reference=nullptr; };
struct Stats {c48::Motion error{};unsigned paired=0,changed=0;unsigned neighbors=0,farZ=0,still=0,rejected=0,written=0,mismatch=0,valid=0,nearCount=0;float x=0,y=0;};
struct Reader {
 ldgf_f7_stream_convert::Ops v{};
 VkDevice device{};VkQueue queue{};uint32_t family=UINT32_MAX;
 VkBuffer buf{};VkDeviceMemory mem{};void* map=nullptr;
 c48::Tiles tiles{};
 static constexpr unsigned bytes=(2560+c48::probes)*sizeof(ldgf_host_pose::Joint);
 static constexpr unsigned outBytes=(2560+2*c48::probes)*16;
 VkCommandPool pool{};VkCommandBuffer cmd{};VkFence fence{};
 VkDescriptorPool dp{};VkDescriptorSetLayout dl{};VkDescriptorSet set{};
 VkPipelineLayout pl{};VkPipeline pipeline{};VkShaderModule mod{};
 // A private post-process may have two subsequent GPU consumers. Only
 // fresh binary signals and a distinct unsignaled final join fence are valid.
 struct Downstream { VkSemaphore graphics{},interpolation{};VkFence done{}; };
 VkFence pendingReads{};
 bool joint=false;bool selected[2560]{};
 VkImageView views[4]{};
 VkBufferImageCopy copies[2560]{};
 unsigned duplicates=0,regions=0,seeds=0,uniqueSeeds=0;
 struct Pixel{unsigned key,index;};
 Pixel sorted[2560]{};
 PFN_vkCmdCopyBufferToImage upload=nullptr;
 Lease* owner=nullptr;unsigned count=0;bool uncertain=false;
 Reader()=default;Reader(const Reader&)=delete;
 Reader& operator=(const Reader&)=delete;
#define C42FN(n) PFN_vk##n n=nullptr
 C42FN(CreateBuffer);C42FN(DestroyBuffer);C42FN(GetBufferMemoryRequirements);
 C42FN(BindBufferMemory);C42FN(MapMemory);C42FN(UnmapMemory);
#undef C42FN
 void init(VkDevice d,VkQueue q,unsigned f,PFN_vkGetDeviceProcAddr proc,
           const VkPhysicalDeviceMemoryProperties& props,const uint32_t* words,size_t size){
  using ldgf_f7_stream_convert::checked;
  v=ldgf_f7_stream_convert::Ops::load(d,proc);
#define LOAD42(n) n=reinterpret_cast<PFN_vk##n>(proc(d,"vk"#n));if(!n)throw 1
  LOAD42(CreateBuffer);LOAD42(DestroyBuffer);LOAD42(GetBufferMemoryRequirements);
  LOAD42(BindBufferMemory);LOAD42(MapMemory);LOAD42(UnmapMemory);
#undef LOAD42
  upload=reinterpret_cast<PFN_vkCmdCopyBufferToImage>(proc(d,"vkCmdCopyBufferToImage"));
  device=d;queue=q;family=f;
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=bytes+outBytes;bi.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  checked(CreateBuffer(d,&bi,nullptr,&buf),"points buffer");
  VkMemoryRequirements req{};GetBufferMemoryRequirements(d,buf,&req);
  VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ma.allocationSize=req.size;
  const unsigned mask=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  for(;ma.memoryTypeIndex<props.memoryTypeCount;++ma.memoryTypeIndex)
   if((req.memoryTypeBits&(1u<<ma.memoryTypeIndex))&&
      (props.memoryTypes[ma.memoryTypeIndex].propertyFlags&mask)==mask)break;
  if(ma.memoryTypeIndex==props.memoryTypeCount)throw 2;
  checked(v.AllocateMemory(d,&ma,nullptr,&mem),"points memory");
  checked(BindBufferMemory(d,buf,mem,0),"bind");
  checked(MapMemory(d,mem,0,bi.size,0,&map),"map");
  VkDescriptorSetLayoutBinding bindings[6]{};
  for(unsigned i=0;i<6;++i)bindings[i]={i,(i<2||i>=4)?VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
  li.bindingCount=6;li.pBindings=bindings;
  checked(v.CreateDescriptorSetLayout(d,&li,nullptr,&dl),"layout");
  VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,4};
  VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
  pi.setLayoutCount=1;pi.pSetLayouts=&dl;pi.pushConstantRangeCount=1;pi.pPushConstantRanges=&range;
  checked(v.CreatePipelineLayout(d,&pi,nullptr,&pl),"layout");
  VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
  mi.codeSize=size;mi.pCode=words;
  checked(v.CreateShaderModule(d,&mi,nullptr,&mod),"shader");
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
  ci.layout=pl;ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
  ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;ci.stage.module=mod;ci.stage.pName="main";
  checked(v.CreateComputePipelines(d,{},1,&ci,nullptr,&pipeline),"points pipeline");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,4},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,2}};
  VkDescriptorPoolCreateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
  di.maxSets=1;di.poolSizeCount=2;di.pPoolSizes=sizes;
  checked(v.CreateDescriptorPool(d,&di,nullptr,&dp),"descriptors");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
  ai.descriptorPool=dp;ai.descriptorSetCount=1;ai.pSetLayouts=&dl;
  checked(v.AllocateDescriptorSets(d,&ai,&set),"set");
  VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  cp.queueFamilyIndex=f;cp.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  checked(v.CreateCommandPool(d,&cp,nullptr,&pool),"pool");
  VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ca.commandPool=pool;ca.commandBufferCount=1;ca.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  checked(v.AllocateCommandBuffers(d,&ca,&cmd),"cmd");
  VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  checked(v.CreateFence(d,&fc,nullptr,&fence),"fence");
 }
 void clearViews()noexcept{
  for(auto& view:views)if(view){v.DestroyImageView(device,view,nullptr);view={};}
 }
 // Explicit cleanup only on the original live device. Never wait on a Host thread.
 void close()noexcept{
  if(!device||owner||uncertain)return;
  if(pool)v.DestroyCommandPool(device,pool,nullptr);
  if(fence)v.DestroyFence(device,fence,nullptr);
  if(dp)v.DestroyDescriptorPool(device,dp,nullptr);
  clearViews();
  if(pipeline)v.DestroyPipeline(device,pipeline,nullptr);
  if(mod)v.DestroyShaderModule(device,mod,nullptr);
  if(pl)v.DestroyPipelineLayout(device,pl,nullptr);
  if(dl)v.DestroyDescriptorSetLayout(device,dl,nullptr);
  if(map)UnmapMemory(device,mem);
  if(buf)DestroyBuffer(device,buf,nullptr);
  if(mem)v.FreeMemory(device,mem,nullptr);
  device={};
 }
 bool bindImages(VkImage depth49,VkImage motion49,Colors color)noexcept{
  VkDescriptorBufferInfo buffers[]={{buf,0,bytes},{buf,bytes,outBytes}};
  VkDescriptorImageInfo images[2]{};
  for(unsigned i=0;i<4;++i){
   VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
   wr.dstSet=set;wr.dstBinding=i;wr.descriptorCount=1;
   if(i<2){
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image=i?motion49:depth49;
    vi.format=i?VK_FORMAT_R32G32_SFLOAT:VK_FORMAT_R32_SFLOAT;
    vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    if(!vi.image||v.CreateImageView(device,&vi,nullptr,&views[i])!=VK_SUCCESS){clearViews();return false;}
    images[i].imageView=views[i];images[i].imageLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    wr.descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;wr.pImageInfo=images+i;
   }else{wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=buffers+(i-2);}
   v.UpdateDescriptorSets(device,1,&wr,0,nullptr);
  }
  for(unsigned i=0;i<2;++i){
   VkDescriptorImageInfo info=images[0];
   if(joint){
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image=i?color.final:color.pre;vi.format=color.format;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;
    vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    if(v.CreateImageView(device,&vi,nullptr,&views[2+i])!=VK_SUCCESS){clearViews();return false;}
    info.imageView=views[2+i];info.imageLayout=color.layout;
   }
   VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
   wr.dstSet=set;wr.dstBinding=4+i;wr.descriptorCount=1;
   wr.descriptorType=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;wr.pImageInfo=&info;
   v.UpdateDescriptorSets(device,1,&wr,0,nullptr);
  }
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  if(v.ResetCommandBuffer(cmd,0)!=VK_SUCCESS||v.BeginCommandBuffer(cmd,&begin)!=VK_SUCCESS){
   clearViews();return false;
  }
  v.CmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
  v.CmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);
  return true;
 }
 bool submit(Lease* clone,const ldgf_host_pose::Sparse& packet,
             void(*lock)(void*),void(*unlock)(void*),void* ctx,bool patch=false,bool expand=false,bool merge=false,Colors color={},const Downstream* downstream=nullptr)noexcept{
  if(!device||uncertain||owner||!clone||!packet.count||packet.count>512||packet.dropped||
     bool(lock)!=bool(unlock)||clone->stage()!=ldgf_asteria_copy::Stage::Ready||
     !clone->gpuCopyFenceVerified()||!clone->nativeQueueTopologyBound()||
     clone->queuePlan().device!=reinterpret_cast<uintptr_t>(device)||
     clone->queuePlan().producerFamily!=family)return false;
  VkSemaphore waits[]={clone->nativeGraphicsReady(),clone->nativeInterpolationReady()};
  if(!waits[0]||!waits[1]||waits[0]==waits[1])return false;
  VkSemaphore next[2]{};
  if(downstream){
   if(!patch||!downstream->done||downstream->done==fence||
      v.GetFenceStatus(device,downstream->done)!=VK_NOT_READY)return false;
   next[0]=downstream->graphics;next[1]=downstream->interpolation;
   if(!next[0]||!next[1]||next[0]==next[1])return false;
   for(auto signal:next)if(signal==waits[0]||signal==waits[1])return false;
  }
  if(patch&&!upload)return false;
  joint=color.pre!=VK_NULL_HANDLE;
  if(joint!=bool(color.final)||(joint&&(!patch||!color.format||color.pre==color.final||
     color.pre==clone->depthImage()||color.pre==clone->motionImage()||
     color.final==clone->depthImage()||color.final==clone->motionImage())))return false;
  tiles={};
  if(joint&&color.reference&&c48::fits(clone->pixelWidth(),clone->pixelHeight())&&
     (color.format==VK_FORMAT_R8G8B8A8_UNORM||color.format==VK_FORMAT_B8G8R8A8_UNORM)){
   tiles.known=true;tiles.bgra=color.format==VK_FORMAT_B8G8R8A8_UNORM;
   std::memcpy(tiles.input,color.reference,sizeof tiles.input);
   auto* points=static_cast<ldgf_host_pose::Joint*>(map)+2560;
   for(unsigned i=0;i<c48::probes;++i)
    points[i]={float(c25::origin(clone->pixelWidth(),i/64,0)+i%8),
               float(c25::origin(clone->pixelHeight(),i/64,1)+(i/8)%8),0,0,0,0,0,0};
  }
  std::fill_n(selected,2560,false);
  duplicates=0;seeds=count=packet.count;regions=uniqueSeeds=0;
  std::memcpy(map,packet.points.data(),count*sizeof(packet.points[0]));
  if(patch){
   unsigned n=0;
   const auto w=clone->pixelWidth(),h=clone->pixelHeight();
   auto* joints=static_cast<ldgf_host_pose::Joint*>(map);
   for(unsigned i=0;i<count;++i){
    auto& p=joints[i];p.pad=0;
    if(p.x>=0&&p.y>=0&&p.x<float(w)&&p.y<float(h)&&p.z>=0&&p.z<=1&&
       std::isfinite(p.dx)&&std::isfinite(p.dy)&&std::isfinite(p.fullX)&&std::isfinite(p.fullY))
      sorted[n++]={unsigned(p.y)*w+unsigned(p.x),i};
   }
   std::sort(sorted,sorted+n,[](Pixel a,Pixel b){return a.key<b.key;});
   if(merge){
    // Compress identical projections only. Conflicting pixels stay blocked.
    unsigned used=0;
    for(unsigned first=0;first<n;){
     unsigned end=first+1;
     bool identical=true;
     while(end<n&&sorted[end].key==sorted[first].key){
      identical&=std::memcmp(&joints[sorted[first].index],&joints[sorted[end].index],sizeof(joints[0]))==0;
      ++end;
     }
     if(identical){sorted[used++]=sorted[first];duplicates+=end-first-1;}
     else for(unsigned j=first;j<end;++j)sorted[used++]=sorted[j];
     first=end;
    }
    n=used;
   }
   const unsigned centers=n;
   if(expand){
    for(unsigned j=0;j<centers;++j){
     const auto key=sorted[j].key,i=sorted[j].index;
     if((j&&sorted[j-1].key==key)||(j+1<centers&&sorted[j+1].key==key))continue;
     const int x=int(key%w),y=int(key/w);
     constexpr int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
     for(unsigned t=0;t<4;t++){
      const int a=x+dx[t],b=y+dy[t];
      if(a<0||b<0||unsigned(a)>=w||unsigned(b)>=h)continue;
      auto& p=joints[count];p=joints[i];p.x=float(a)+.5f;p.y=float(b)+.5f;
      p.fullX=joints[i].x;p.fullY=joints[i].y;p.pad=0;
      sorted[n++]={unsigned(b)*w+unsigned(a),count++};
     }
    }
    std::sort(sorted,sorted+n,[](Pixel a,Pixel b){return a.key!=b.key?a.key<b.key:a.index<b.index;});
   }
   for(unsigned j=0;j<n;++j){
    const auto key=sorted[j].key,i=sorted[j].index;
    if((j&&sorted[j-1].key==key)||(j+1<n&&sorted[j+1].key==key&&(i>=seeds||sorted[j+1].index<seeds)))continue;
    if(i<seeds)++uniqueSeeds;
    joints[i].pad=i<seeds?1.f:2.f;
    selected[i]=true;
    auto& r=copies[regions++];r={};r.bufferOffset=bytes+16*i;
    r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    r.imageOffset={int(key%w),int(key/w),0};r.imageExtent={1,1,1};
   }
  }
  if(!bindImages(clone->depthImage(),clone->motionImage(),color))return false;
  unsigned flags=count|(patch?65536u:0u);
  v.CmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&flags);
  v.CmdDispatch(cmd,(count+63)/64,1,1);
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  if(regions){
   VkImageMemoryBarrier image{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   image.image=clone->motionImage();image.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   image.srcQueueFamilyIndex=image.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   image.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   image.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   image.srcAccessMask=VK_ACCESS_SHADER_READ_BIT;image.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   mb.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
   v.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&mb,0,nullptr,1,&image);
   upload(cmd,buf,image.image,image.newLayout,regions,copies);
   std::swap(image.oldLayout,image.newLayout);std::swap(image.srcAccessMask,image.dstAccessMask);
   v.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,0,nullptr,0,nullptr,1,&image);
   flags|=131072u;if(joint)flags|=262144u;
   v.CmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&flags);
   v.CmdDispatch(cmd,(count+63)/64,1,1);
  }
  if(tiles.known){
   const unsigned mode=524288u;
   v.CmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&mode);
   v.CmdDispatch(cmd,c48::probes/64,1,1);
  }
  mb.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  v.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
      0,1,&mb,0,nullptr,0,nullptr);
  if(v.EndCommandBuffer(cmd)!=VK_SUCCESS||v.ResetFences(device,1,&fence)!=VK_SUCCESS){
   clearViews();return false;
  }
  VkPipelineStageFlags stages[]={VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT};
  VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;
  sub.waitSemaphoreCount=2;sub.pWaitSemaphores=waits;sub.pWaitDstStageMask=stages;
  if(downstream){sub.signalSemaphoreCount=2;sub.pSignalSemaphores=next;}
  pendingReads=downstream?downstream->done:VK_NULL_HANDLE;
  owner=clone;
  if(lock)lock(ctx);
  const auto status=v.QueueSubmit(queue,1,&sub,fence);
  if(unlock)unlock(ctx);
  uncertain=status!=VK_SUCCESS;
  return !uncertain;
 }
 // The private reader exclusively owns the detached clone through the last GPU read.
 bool poll(Stats& out)noexcept{
  if(!owner||uncertain)return false;
  const auto s=v.GetFenceStatus(device,fence);
  if(s==VK_NOT_READY)return false;
  if(s!=VK_SUCCESS){uncertain=true;return false;}
  if(pendingReads){
   const auto last=v.GetFenceStatus(device,pendingReads);
   if(last==VK_NOT_READY)return false;
   if(last!=VK_SUCCESS){uncertain=true;return false;}
   pendingReads={};
  }
  auto data=reinterpret_cast<const float*>(static_cast<const unsigned char*>(map)+bytes);
  out={};
  if(tiles.known)for(unsigned i=0;i<c48::probes;i++){
   tiles.compare(i,data+(2560+i)*4);
   tiles.depth.observe(data+(2560+c48::probes+i)*4);
  }
  for(unsigned i=0;i<count;i++,data+=4){
   if(joint&&selected[i]&&data[3]>=0&&data[2]>=0&&std::isfinite(data[2])){
    ++out.paired;if(data[2]>0.001f)++out.changed;
   }
   if(data[3]<0)++out.mismatch;
   if(data[3]==4.f&&i<seeds&&selected[i]){
    const auto& pt=static_cast<const ldgf_host_pose::Joint*>(map)[i];
    out.error.observe(data[0],data[1],pt.fullX,pt.fullY);
   }
   if(data[3]==4.f){++out.written;if(i>=seeds)++out.neighbors;}
   if(i>=seeds)continue;
   if(data[3]==5.f)++out.farZ;
   if(data[3]==6.f)++out.still;
   if(data[3]==7.f)++out.rejected;
   if(data[3]>=5.f){++out.valid;if(data[3]!=5.f)++out.nearCount;continue;}
   if(data[3]==1.f||data[3]==2.f||data[3]==4.f)++out.valid;
   if(data[3]==2.f||data[3]==4.f){++out.nearCount;if(data[3]==4.f||!out.written){out.x=data[0];out.y=data[1];}}
  }
  clearViews();
  if(!owner->retire()){uncertain=true;return false;}
  delete owner;owner=nullptr;return true;
 }
};
} // namespace c42
