// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
#include <cmath>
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
  if(phase!=Phase::Copy||device!=id||original!=origin||submit<=origin||
     !active.valid()||active.generation!=saved.generation||active.epoch!=saved.epoch||
     active.width!=saved.width||active.height!=saved.height||active.serial<=saved.serial)return false;
  out=saved;reader=submit;phase=Phase::Reading;return true;
 }
 bool retireAfterRead(U64 id,U64 generation,U64 submit,U64 serial)noexcept{
  if(phase!=Phase::Reading||device!=id||saved.generation!=generation||
     reader!=submit||serial!=saved.serial)return false;
  phase=Phase::Empty;saved={};return true;
 }
 bool discardCopy(U64 id,U64 generation,U64 frame)noexcept{
  if(phase!=Phase::Copy||device!=id||saved.generation!=generation||origin!=frame)return false;
  phase=Phase::Empty;saved={};return true;
 }
 void quarantine()noexcept{if(!empty())phase=Phase::Lost;}
};

// Immutable metadata for one private copy. No borrowed image or D3D pointer.
// The caller owns the two GPU tokens and must drain them even on rejection.
struct SavedInput {
 Source source{};
 U64 device{},render{},color{},colorStorage{},depth{},depthStorage{};
 unsigned entity{},bone{};
 float x{},y{},dx{},dy{},ms{};
 bool valid()const noexcept{
  return source.valid()&&device&&render&&color&&depth&&color!=depth&&entity&&
    x>=0&&x<source.width&&y>=0&&y<source.height&&
    std::isfinite(dx)&&std::isfinite(dy)&&ms>=1&&ms<=250;
 }
};
class Snapshot {
 Deferred lease;
 SavedInput input{};
 bool native{},copied{};
 bool matches(U64 device,U64 generation,U64 render)const noexcept{
  return input.valid()&&device==input.device&&generation==input.source.generation&&render==input.render;
 }
public:
 bool empty()const noexcept{return lease.empty();}
 bool bind(Source prior,const SavedInput& s)noexcept{
  if(!s.valid()||!lease.begin(prior,s.source,s.device,s.render))return false;
  input=s;native=copied=false;return true;
 }
 bool present(U64 device,U64 generation,U64 render,bool ok)noexcept{
  if(native||!matches(device,generation,render))return false;
  if(!ok){quarantine();return false;}
  return native=true;
 }
 bool completeCopy(U64 device,U64 generation,U64 render)noexcept{
  if(copied||!matches(device,generation,render))return false;
  return copied=true;
 }
 // Only discard a completed private copy before a reader has borrowed it.
 // A stale deadline is never evidence that GPU work has retired.
 bool discard(U64 device,U64 generation,U64 frame)noexcept{
  if(!native||!copied||!matches(device,generation,frame)||
     !lease.discardCopy(device,generation,frame))return false;
  input={};native=copied=false;return true;
 }
 bool borrow(U64 device,U64 render,Source current,U64 lastProcessed,SavedInput& out)noexcept{
  out={};Source saved{};
  if(!native||!copied||!lastProcessed||input.source.serial-1!=lastProcessed||
     !lease.borrowAfterCopy(device,input.render,render,current,saved))return false;
  out=input;return true;
 }
 bool retire(U64 device,U64 generation,U64 submitted,U64 serial)noexcept{
  if(!lease.retireAfterRead(device,generation,submitted,serial))return false;
  input={};native=copied=false;return true;
 }
 void quarantine()noexcept{lease.quarantine();input={};native=copied=false;}
};
}
