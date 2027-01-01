// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
namespace ldgf::core {
// Host-thread metadata only. Neither a present ticket nor an owner of GPU handles.
// Caller supplies proven token completions. An uncertain read must stay isolated.
class Deferred {
 enum class Phase { Empty, Copy, Reading, Lost };
 Phase phase=Phase::Empty;
 Source saved{};
 U64 device=0,origin=0,reader=0;
public:
 Deferred()=default;
 Deferred(const Deferred&)=delete;
 Deferred& operator=(const Deferred&)=delete;
 bool empty()const noexcept{return phase==Phase::Empty;}
 bool begin(Source prior,Source next,U64 id,U64 render)noexcept{
  if(!empty()||!id||!render||!next.follows(prior))return false;
  saved=next;device=id;origin=render;phase=Phase::Copy;return true;
 }
 bool borrowAfterCopy(U64 id,U64 original,U64 submit,Source active,Source& out)noexcept{
  out={};
  if(phase!=Phase::Copy||device!=id||original!=origin||!submit||submit==origin||
     !active.valid()||active.generation!=saved.generation||active.epoch!=saved.epoch||
     active.width!=saved.width||active.height!=saved.height||active.serial<=saved.serial)return false;
  out=saved;reader=submit;phase=Phase::Reading;return true;
 }
 bool retireAfterRead(U64 id,U64 generation,U64 submit,U64 serial)noexcept{
  if(phase!=Phase::Reading||device!=id||saved.generation!=generation||
     reader!=submit||serial!=saved.serial)return false;
  phase=Phase::Empty;saved={};return true;
 }
 void quarantine()noexcept{if(!empty())phase=Phase::Lost;}
};
}
