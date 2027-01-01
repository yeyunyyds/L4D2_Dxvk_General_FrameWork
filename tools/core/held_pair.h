// SPDX-License-Identifier: MIT
#pragma once
#include "idle_pair.h"
namespace ldgf::core {
// Two externally owned RTs. This tracks ordered copies only. An accepted
// D3D command is not a GPU completion and cannot release either allocation.
class HeldPair {
 Source images[2]{};
 U64 renders[2]{},device{};
 unsigned count{};
 bool staged{};
public:
 void cut()noexcept{count=0;staged=false;device=0;}
 // Shift metadata only. The caller must keep the old RT pinned separately.
 bool advance()noexcept{
  if(staged||count!=2)return false;
  images[0]=images[1];renders[0]=renders[1];count=1;return true;
 }
 bool copy(unsigned index,U64 id,U64 render,Source s,bool queued)noexcept{
  if(!queued||!s.valid()||!id||!render||staged||index!=count||index>=2||
     (index&&(id!=device||render<=renders[0]||!s.follows(images[0])))){
   cut();return false;
  }
  images[index]=s;renders[index]=render;device=id;staged=true;return true;
 }
 bool receipt(U64 id,U64 render,bool ok)noexcept{
  if(!staged||!ok||device!=id||renders[count]!=render){cut();return false;}
  ++count;staged=false;return true;
 }
 // Both originals have receipts, but B's private snapshot was consumed
 // during the next frame. Only a fresh idle completion may open output.
 bool probeSaved(Source current,U64 id,U64 render,U64 present,U64 deadline,IdlePlan& out)const noexcept{
  out={};
  if(staged||count!=2||!id||id!=device||!deadline||!present||
     render<=renders[1]||!current.follows(images[1]))return false;
  out={images[0],images[1],images[0],current,id,render,present,0,deadline,renders[1]};
  return true;
 }
 // A single intervening source requires a successful native receipt.
 bool probeEarly(Source current,U64 id,U64 render,U64 present,U64 deadline,Source bridge,
                 U64 middle,bool success,IdlePlan& out)const noexcept{
  out={};
  if(!success||render<=middle||!current.follows(bridge)||
     !probeSaved(bridge,id,middle,present,deadline,out))return false;
  out.bridge=bridge;out.bridgeRender=middle;out.current=current;out.render=render;return true;
 }
 // Delayed: both originals succeeded. Same-source: B's receipt is
 // still pending, and IdleRoute requires it before invoking the probe.
 bool plan(Source current,U64 id,U64 render,U64 present,U64 ready,U64 deadline,IdlePlan& out)const noexcept{
  out={};
  if(id!=device||!id||!present||!deadline||ready>=deadline)return false;
  if(staged){
   if(count!=1||ready||renders[1]!=render||!current.follows(images[0]))return false;
  }else if(count!=2||!ready||render<=renders[1]||!current.follows(images[1]))return false;
  out={images[0],images[1],images[0],current,id,render,present,ready,deadline};return true;
 }
};
}
