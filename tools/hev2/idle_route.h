// SPDX-License-Identifier: MIT
#pragma once
#include "session.h"
#include "idle_clock.h"
#include "../core/idle_pair.h"
namespace ldgf::hev2 {
// FIFO only. Producer owns both held frames and the dedicated output RT
// through disarm. Cancellation never implies that a GPU lease is reusable.
class IdleRoute {
 core::IdlePair gate{};
 core::IdlePlan plan{};
 Session* session{};
 void* surface{};
 bool staged{};
public:
 using Probe=bool (*)(void*,uint64_t,uint64_t,uint64_t);
private:
 Probe probe{};
 static void* output(void* context,void* device,uint64_t present,uint32_t ordinal)noexcept{
  auto& self=*static_cast<IdleRoute*>(context);
  auto* s=self.session;
  self.session=nullptr;
  auto& p=self.plan;
  // Never probe (and consume a completion token) on a stale callback.
  if(!device||!s||ordinal!=1||p.present!=present||s->stats.lastPresent!=present||
     s->id!=p.device||s->stats.generation!=p.b.generation||s->pending||s->reset||
     s->lastFrame!=p.render||!same(s->prior,p.current)||idleNs()>=p.expires){
   self.gate.cancel();return nullptr;
  }
  if(self.probe&&(!self.probe(device,p.b.generation,p.b.serial,p.render)||
                  !self.gate.prove(p.b.generation,p.b.serial,idleNs()))){
   self.gate.cancel();return nullptr;
  }
  return self.gate.take(s->id,present,ordinal,idleNs())?self.surface:nullptr;
 }
 static bool same(const core::Source& a,const core::Source& b)noexcept{
  return a.valid()&&a.generation==b.generation&&a.epoch==b.epoch&&a.serial==b.serial&&
         a.width==b.width&&a.height==b.height;
 }
public:
 bool prepare(const core::IdlePlan& p,void* rt,Probe check)noexcept{
  if(!rt||!p.present||staged||session)return false;
  plan=p;surface=rt;probe=check;staged=true;return true;
 }
 void cancel()noexcept{gate.cancel();session=nullptr;surface=nullptr;probe=nullptr;staged=false;}
 // true consumes the staged attempt, including rejection. Host defaults to native.
 bool route(Session& s,const LDBPresentCallV2* c)noexcept{
  auto invalid=s.stats.invalid;
  s.present(c);
  if(!staged)return false;
  staged=false;
  auto& p=plan;
  if(!c||c->size<offsetof(LDBPresentCallV2,scheduleIdle)+sizeof(c->scheduleIdle)||
     !s.routed||invalid!=s.stats.invalid||c->swapchain||!c->scheduleContext||!c->scheduleIdle||
     c->deviceId!=p.device||c->presentId!=p.present||p.render!=s.stats.frame||
     (p.bridgeRender?(p.bridgeRender!=s.lastFrame||!same(s.prior,p.bridge)):
      (p.savedRender&&(p.savedRender!=s.lastFrame||!same(s.prior,p.b))))||
     !same(s.attempt,p.current)||!gate.reserve(p,idleNs(),probe!=nullptr))return true;
  auto hr=c->presentOnce(c->context);
  if(gate.afterNative(c->deviceId,s.stats.generation,s.stats.frame,c->presentId,hr==S_OK)){
   session=&s;
   if(idleNs()>=p.expires||!c->scheduleIdle(c->scheduleContext,1,output,this))cancel();
  }
  return true;
 }
};
}
