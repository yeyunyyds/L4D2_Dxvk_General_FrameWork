// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
#include "../ldgf_fsr_stream_api.h"
#include <cmath>
namespace ldgf::hev2 { class StreamRead; }
namespace ldgf::core {
// One external, serialized owner (queue access held by the adapter). No calls to
// a device after loss. The final fence covers the WHOLE command, including
// dependent readers. A successful record is never a release or a Present.
enum class Step { Idle, Recorded, Pending, Retained, Lost };
enum class Result { Ok, Busy, Invalid, Recreate, Lost };
struct Token {
 U64 owner{},sequence{};
 bool operator==(Token b)const noexcept{return owner&&owner==b.owner&&sequence&&sequence==b.sequence;}
};
class Stream {
 friend class ldgf::hev2::StreamRead;
 using Frame=ldgf_fsr_stream::Frame;
 const U64 owner;
 const ldgf_fsr_stream::Api* const api;
 void* const context;
 const VkDevice device;
 const PFN_vkGetFenceStatus status;
 Token token{};
 Step state=Step::Idle;
 Source last{};
 VkFence finalUse{};
 bool released=false;
 Result complete() noexcept{
  finalUse={};state=released?Step::Idle:Step::Retained;
  return released?Result::Ok:Result::Busy;
 }
 Result lose() noexcept{state=Step::Lost;return Result::Lost;}
public:
 // Owner is a non-recycled session identifier, not a handle or an address.
 Stream(U64 id,const ldgf_fsr_stream::Api* table,void* ctx,VkDevice d,PFN_vkGetFenceStatus poll)
 :owner(id),api(table),context(ctx),device(d),status(poll){}
 Stream(const Stream&)=delete;
 Stream& operator=(const Stream&)=delete;
 Step phase()const noexcept{return state;}
 void deviceLost()noexcept{lose();}
 Result record(const Source& src,VkCommandBuffer cmd,const Frame& frame,Token& out,char* error,std::size_t bytes){
  if(state==Step::Lost)return Result::Lost;
  if(state!=Step::Idle)return Result::Busy;
  if(!owner||!device||!status||!context||!api||api->version!=ldgf_fsr_stream::Version||
     api->size!=sizeof(*api)||!api->record||!cmd||!src.valid()||
     frame.frame!=src.serial||src.generation!=frame.generation||
     src.width!=frame.width||src.height!=frame.height||
     frame.size!=sizeof(Frame)||frame.version!=ldgf_fsr_stream::Version||
     frame.flags!=ldgf_fsr_stream::Required||frame.reserved||frame.reservedEnd||
     !std::isfinite(frame.frameTimeMs)||frame.frameTimeMs<1||frame.frameTimeMs>250||
     frame.resetHistory>1||token.sequence==UINT64_MAX)return Result::Invalid;
  for(float x:frame.viewProjection)if(!std::isfinite(x))return Result::Invalid;
  const VkImage roles[]={frame.color,frame.depth,frame.motion,frame.output};
  for(unsigned i=0;i<4;++i){
   if(!roles[i])return Result::Invalid;
   for(unsigned j=0;j<i;++j)if(roles[i]==roles[j])return Result::Invalid;
  }
  if(last.valid()){
   if(src.generation!=last.generation||src.epoch!=last.epoch||src.width!=last.width||
      src.height!=last.height)return Result::Recreate;
   if(src.serial<=last.serial||(!src.follows(last)&&!frame.resetHistory))return Result::Invalid;
  }
  if(api->record(context,cmd,&frame,error,bytes)<=0)return lose();
  last=src;token={owner,token.sequence+1};out=token;
  state=Step::Recorded;released=false;
  return Result::Ok;
 }
 // Fence must be the unsignaled fence passed to this exact queue submission.
 // Do not reset/destroy it until poll() observes completion.
 Result submitted(Token t,VkFence fence,VkResult result)noexcept{
  if(state!=Step::Recorded||!(t==token))return Result::Invalid;
  if(result!=VK_SUCCESS||!fence)return lose();
  finalUse=fence;state=Step::Pending;return Result::Ok;
 }
 Result poll()noexcept{
  if(state==Step::Lost)return Result::Lost;
  if(state==Step::Idle)return Result::Ok;
  if(state!=Step::Pending||!finalUse)return Result::Busy;
  VkResult r=status(device,finalUse);
  if(r==VK_NOT_READY)return Result::Busy;
  if(r!=VK_SUCCESS)return lose();
  return complete();
 }
 bool release(Token t)noexcept{
  if(!(t==token)||released||(state!=Step::Pending&&state!=Step::Retained))return false;
  released=true;
  if(state==Step::Retained)state=Step::Idle;
  return true;
 }
};
}
