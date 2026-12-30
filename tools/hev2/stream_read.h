// SPDX-License-Identifier: MIT
#pragma once
#include "read.h"
#include "../core/stream.h"
namespace ldgf::hev2 {
// The service, not the plugin, owns queue submission and the final VkFence.
// Caller passes a synchronous recorder which consumes only this callback's source.
// A source frame number is not a Host renderFrameId; carry both independently.
class StreamRead {
 ReadSlot slot;
 core::Stream& stream;
 core::Token active{};
 uint64_t render=0;
 template<class Record> struct Call {
  core::Stream& stream;
  Record& record;
  unsigned width,height;
  static void* WINAPI run(void* p,const LDBGpuContext* ctx,const LDBGpuImage* input,uint32_t n){
   auto& self=*static_cast<Call*>(p);
   if(!ctx||ctx->device!=self.stream.device||!input||n!=1||!input->image||
      input->width!=self.width||input->height!=self.height||input->depth!=1||
      input->samples!=1||input->layers!=1||input->mipLevels!=1||
      input->format!=VK_FORMAT_R8G8B8A8_UNORM||
      input->layout!=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL||
      !(input->usage&VK_IMAGE_USAGE_SAMPLED_BIT)||!(input->usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return nullptr;
   auto cmd=self.record(*ctx,(VkImage)input->image);
   return self.stream.phase()==core::Step::Recorded?cmd:nullptr;
  }
 };
public:
 explicit StreamRead(core::Stream& s):stream(s){}
 template<class Record>
 HRESULT issue(const LDBGpuApi& api,IDirect3DDevice9* d,uint32_t id,const core::Source& src,
               uint64_t hostFrame,IDirect3DResource9* color,Record& record)noexcept{
  if(!src.valid())return E_INVALIDARG;
  if(stream.phase()!=core::Step::Idle)return D3DERR_WASSTILLDRAWING;
  Call<Record> call{stream,record,src.width,src.height};
  auto hr=slot.issue(api,d,id,src.generation,hostFrame,color,Call<Record>::run,&call);
  if(hr!=S_OK){
   if(stream.phase()==core::Step::Recorded||slot.phase()==ReadState::Invalidated)stream.lose();
   return hr;
  }
  active=stream.token;render=hostFrame;
  stream.state=core::Step::Pending;
  if(stream.last.serial!=src.serial||stream.last.epoch!=src.epoch||stream.last.generation!=src.generation||
     stream.last.width!=src.width||stream.last.height!=src.height){
   stream.lose();return E_FAIL;
  }
  return S_OK;
 }
 core::Result poll(const LDBGpuApi& api,IDirect3DDevice9* device,uint32_t id,uint64_t generation)noexcept{
  if(stream.phase()!=core::Step::Pending||!(active==stream.token)||stream.finalUse)return stream.poll();
  auto state=slot.poll(api,device,id,generation);
  if(state==ReadState::Busy)return core::Result::Busy;
  if(!slot.consume(id,generation,render))return stream.lose();
  active={};return stream.complete();
 }
 void retire()noexcept{slot.retire();stream.deviceLost();}
};
}
