// SPDX-License-Identifier: MIT
#pragma once
#include <hev2.h>
#include "device.h"
#include "inputs.h"
#include "bound.h"
#include "host_timing.h"
#include <cstddef>
#include <ldb_gpu.h>
#include "../core/frame.h"
namespace ldgf::hev2 {
// Host thread only. Keep scalar identity only: callback COM and message pointers expire.
// renderFrameId shares a counter with drawId and generation. Never use frame+1.
struct Stats {
 uint64_t bracketCandidates{},adjacentPoses{},stages{},cameraPairs{},alphaWindows{},posePairs{},badInputs{},gaps{};
 uint64_t generation{},frame{},lastPresent{},messages{},pairs{},attempts{},ok{},failed{},invalid{},resets{};
 unsigned gpu{},once{},nativeWSI{},requested{},granted{};
};
struct Session {
 Stats stats{};
 HostTiming timing{};
#if defined(LDGF_HEV2_TEST) || defined(LDGF_HEV2_FIELD)
 PoseHistory motion{};
 uint64_t projectedAnchors{},movingAnchors{},boneSamples{},movingBones{};
#endif
 Inputs inputs{};
 core::Source prior{},attempt{};
 void inspectInputs()noexcept{
  attempt=inputs.source(stats.generation);
  if(inputs.bad){++stats.badInputs;return;}
  stats.posePairs+=inputs.paired;
  if(!attempt.valid())return;
  ++stats.stages;
  if(prior.valid()&&!attempt.follows(prior))++stats.gaps;
  stats.cameraPairs+=inputs.camera.status==ldgf_bridge::F7EngineCameraReady;
  stats.alphaWindows+=inputs.post;
  stats.bracketCandidates+=inputs.bracket();
 }
 Negotiation negotiation{};
 void inspectDevice(IDirect3DDevice9* d)noexcept{
  stats.granted=0;
  if(!negotiation.query||!gpu)return;
  LDBGpuContext ctx{};
  if(gpu->context(d,&ctx)==S_OK)stats.granted=negotiation.inspect(ctx.device,ctx.queue);
 }
 const LDBGpuApi* gpu=nullptr;
 const LDBGpuPinApi* pins=nullptr;
 const LDBExchangeV2* exchange=nullptr;
 using Borrow=void (*)(const LDBEventV2&,const LDBGpuApi&,IDirect3DResource9*);
 uint64_t producer=0;
 unsigned topic=0;
 Borrow consume=nullptr;
 BoundRead bound=nullptr;
 uint32_t id=0,uid=0,drawUid=0;
 uint64_t draw=0,lastFrame=0;
 bool adopt(uint32_t dev,uint64_t gen,uint64_t frame)noexcept{
  if(!stats.frame&&id&&dev==id&&gen==stats.generation&&!reset&&frame>lastFrame)stats.frame=frame;
  return matches(dev,gen,frame);
 }
 bool pending=false,routed=false,reset=false;
 bool start(const LDBHostV2* h)noexcept{
  constexpr uint64_t mandatory=LDB_CAP_LIFECYCLE|LDB_CAP_ORDERED;
  if(!h||h->size<sizeof(*h)||h->version!=LDB_ABI_V2||(h->granted&mandatory)!=mandatory)return false;
  timing.start(h);
  stats.once=bool(h->granted&LDB_CAP_PRESENT_ONCE);
  if((h->granted&LDB_CAP_GPU_QUERY)&&h->queryInterface){
   auto* service=static_cast<const LDBGpuApi*>(h->queryInterface(LDB_GPU_V2,LDB_GPU_REVISION));
   if(service&&service->version==LDB_GPU_REVISION&&service->size>=sizeof(*service)&&
      service->context&&service->submitRead&&service->completion&&service->release)gpu=service;
   auto* pin=static_cast<const LDBGpuPinApi*>(h->queryInterface(LDB_GPU_PIN_V2,1));
   if(gpu&&pin&&pin->size>=sizeof(*pin)&&pin->version==1&&pin->submit)pins=pin;
  }
  if((h->granted&LDB_CAP_EXCHANGE)&&h->queryInterface){
   auto* ex=static_cast<const LDBExchangeV2*>(h->queryInterface(LDB_EXCHANGE_V2,1));
   if(ex&&ex->size>=sizeof(*ex)&&ex->version==1&&ex->read)exchange=ex;
  }
  stats.gpu=gpu!=nullptr;
  // No Acquire service or independently controlled Present in this HEV2 revision.
  stats.nativeWSI=0;
  return true;
 }
 bool matches(uint32_t dev,uint64_t gen,uint64_t frame)const noexcept{
  return id&&dev==id&&!reset&&gen&&gen==stats.generation&&frame&&frame==stats.frame;
 }
 void message(const LDBMessageV2* m)noexcept{
  if(!m||m->size<sizeof(*m)||m->version!=2||m->reserved||!m->data||!m->bytes||
     !m->device||!m->channel||!m->type||!adopt(m->deviceId,m->deviceGeneration,m->renderFrameId)){
   ++stats.invalid;return;
  }
  if(pending){++stats.invalid;inputs.bad=true;return;}
  ++stats.messages;
  if(m->channel==ldgf_bridge::Channel)inputs.accept(m->type,m->data,m->bytes
#if defined(LDGF_HEV2_TEST) || defined(LDGF_HEV2_FIELD)
   ,&motion
#endif
  );
 }
 void event(const LDBEventV2* e)noexcept{
  if(!e||e->size<sizeof(*e)||e->version!=2||e->reserved||!e->deviceId||!e->device||
     !e->deviceGeneration||!e->renderFrameId){++stats.invalid;return;}
  if(e->kind==LDB_DEVICE_CREATED){
   if(id){++stats.invalid;return;}
   id=e->deviceId;stats.generation=e->deviceGeneration;stats.frame=e->renderFrameId;inspectDevice(e->device);return;
  }
  if(!id||id!=e->deviceId){++stats.invalid;return;}
  if(e->kind==LDB_DEVICE_DESTROY||e->kind==LDB_BEFORE_RESET){
#if defined(LDGF_HEV2_TEST) || defined(LDGF_HEV2_FIELD)
   motion.reset();
#endif
   timing.take(id,stats.generation,lastFrame);timing.cut();lastFrame=0;
   inputs={};prior=attempt={};stats.granted=0;pending=routed=false;draw=0;reset=e->kind==LDB_BEFORE_RESET;
   if(!reset){id=0;stats.frame=stats.generation=0;}
   return;
  }
  if(e->kind==LDB_AFTER_RESET){
   if(!reset||e->result!=S_OK||e->deviceGeneration==stats.generation){++stats.invalid;return;}
   reset=false;stats.generation=e->deviceGeneration;stats.frame=e->renderFrameId;++stats.resets;inspectDevice(e->device);return;
  }
  if(reset||stats.generation!=e->deviceGeneration){++stats.invalid;return;}
  if(!adopt(e->deviceId,e->deviceGeneration,e->renderFrameId)){++stats.invalid;return;}
  switch(e->kind){
   case LDB_BEFORE_FIFO_DRAW:
    inputs.observeDraw(e->drawId,true,!draw&&!pending);
    if(!e->drawId||draw||pending){++stats.invalid;draw=0;return;}
    draw=e->drawId;drawUid=e->uid;break;
   case LDB_AFTER_FIFO_DRAW:
    inputs.observeDraw(e->drawId,false,draw&&draw==e->drawId&&drawUid==e->uid&&e->result==S_OK);
    if(draw&&draw==e->drawId&&drawUid==e->uid&&e->result==S_OK)++stats.pairs;
    else ++stats.invalid;
    draw=0;break;
   case LDB_BEFORE_PRESENT:
    if(pending||draw){++stats.invalid;pending=false;draw=0;return;}
    timing.take(id,stats.generation,lastFrame);
    uid=e->uid;pending=true;routed=false;++stats.attempts;inspectInputs();
    if(gpu&&bound)readBound(*e,*gpu,inputs,bound);
    else if(gpu&&exchange&&consume&&producer&&producer!=owner&&topic){
     if(auto* image=exchange->read(producer,topic))consume(*e,*gpu,image);
    }
    break;
   case LDB_AFTER_PRESENT:
    prior={};
    if(!pending||uid!=e->uid||(stats.once&&!routed))++stats.invalid;
    else if(e->result==S_OK){++stats.ok;if(!inputs.bad)prior=attempt;}
    else ++stats.failed;
 #if defined(LDGF_HEV2_TEST) || defined(LDGF_HEV2_FIELD)
   motion.projected(prior,inputs.camera,[&](const PoseHistory::Anchor* a){
    ++stats.adjacentPoses;
    if(a){++projectedAnchors;movingAnchors+=a->dx!=0||a->dy!=0;}
   },[&](const PoseHistory::Anchor& point){
    ++boneSamples;movingBones+=point.dx!=0||point.dy!=0;
   });
#endif
   inputs={};attempt={};pending=routed=false;lastFrame=stats.frame;stats.frame=0;break;
   default:++stats.invalid;
  }
 }
 void present(const LDBPresentCallV2* c)noexcept{
  if(!stats.once||!pending||routed||!c||c->size<offsetof(LDBPresentCallV2,presentOnce)+sizeof(c->presentOnce)||id!=c->deviceId||uid!=c->commandUid||
     !c->presentId||stats.lastPresent>=c->presentId||!c->device||!c->context||!c->presentOnce){
   ++stats.invalid;return;
  }
  stats.lastPresent=c->presentId;routed=true;
  // Deliberately leave native dispatch to the route's default action.
 }
};
}
