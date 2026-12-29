// SPDX-License-Identifier: MIT
#pragma once
#include "c42_reader.h"
namespace c49 {
// Read-only, producer queue only. No waits on the clone's two binary signals.
// Caller pins all four images through completion and excludes other writers.
struct Grid final : c42::Reader {
 bool busy=false,bgra49=false;
 bool enqueue(VkQueue producer,VkImage depth,VkImage motion,unsigned w,unsigned h,
              c42::Colors color,void(*lock)(void*),void(*unlock)(void*),void* context,VkSemaphore wait50={},VkSemaphore signal50={}) noexcept {
  if((wait50&&signal50)||!device||!producer||queue!=producer||busy||uncertain||owner||bool(lock)!=bool(unlock)||
     !depth||!motion||depth==motion||!color.pre||!color.final||color.pre==color.final||
     color.pre==depth||color.pre==motion||color.final==depth||color.final==motion||
     color.layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL||w<64||h<64||!c48::fits(w,h)||
     (color.format!=VK_FORMAT_B8G8R8A8_UNORM&&color.format!=VK_FORMAT_R8G8B8A8_UNORM))return false;
  joint=true;bgra49=color.format==VK_FORMAT_B8G8R8A8_UNORM;
  auto* pts=static_cast<ldgf_host_pose::Joint*>(map)+2560;
  for(unsigned i=0;i<c48::probes;i++)
   pts[i]={float(c25::origin(w,i/64,0)+i%8),float(c25::origin(h,i/64,1)+(i/8)%8),0,0,0,0,0,0};
  if(!bindImages(depth,motion,color))return false;
  VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
  mb.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
  v.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
      0,1,&mb,0,nullptr,0,nullptr);
  const unsigned mode=524288u;
  v.CmdPushConstants(cmd,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&mode);
  v.CmdDispatch(cmd,c48::probes/64,1,1);
  mb.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;mb.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  v.CmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,
      0,1,&mb,0,nullptr,0,nullptr);
  if(v.EndCommandBuffer(cmd)!=VK_SUCCESS||v.ResetFences(device,1,&fence)!=VK_SUCCESS){
   clearViews();return false;
  }
  VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;
  const VkPipelineStageFlags at=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  if(wait50){sub.waitSemaphoreCount=1;sub.pWaitSemaphores=&wait50;sub.pWaitDstStageMask=&at;}
  if(signal50){sub.signalSemaphoreCount=1;sub.pSignalSemaphores=&signal50;}
  busy=true;
  if(lock)lock(context);
  const auto result=v.QueueSubmit(queue,1,&sub,fence);
  if(unlock)unlock(context);
  uncertain=result!=VK_SUCCESS;
  return !uncertain;
 }
 bool collect(const unsigned char* reference) noexcept {
  if(!busy||uncertain)return false;
  const auto status=v.GetFenceStatus(device,fence);
  if(status==VK_NOT_READY)return false;
  if(status!=VK_SUCCESS){uncertain=true;return false;}
  tiles={};tiles.known=reference!=nullptr;tiles.bgra=bgra49;
  if(reference)std::memcpy(tiles.input,reference,sizeof tiles.input);
  const auto* data=reinterpret_cast<const float*>(static_cast<const unsigned char*>(map)+bytes);
  for(unsigned i=0;i<c48::probes;i++){
   tiles.compare(i,data+4*(2560+i));
   tiles.depth.observe(data+4*(2560+c48::probes+i));
  }
  clearViews();busy=false;return true;
 }
};
}
