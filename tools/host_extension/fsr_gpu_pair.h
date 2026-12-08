// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Stateful proof of two *completed private GPU copies*. This does not
// authorize FSR3 dispatch: scene semantics, converted motion, queue ownership
// and present time are still unknown.
namespace ldgf_fsr_pair {
struct SnapshotReceipt {
 uint32_t generation=0, view=0, uid=0, width=0, height=0;
 uint32_t colorFormat=0, depthFormat=0;
 bool sourceRestored=false, copyFenceCompleted=false;
};
enum class Result { Reject, First, Adjacent };
class Gate {
 SnapshotReceipt previous_{};
 uint32_t successes_=0;
 bool poisoned_=false;
public:
 Result accept(const SnapshotReceipt& now) noexcept {
  if(poisoned_||successes_>=2)return Result::Reject;
  if(!now.generation||!now.view||!now.uid||
     !now.width||!now.height||now.width>2560||now.height>1440||
     !now.colorFormat||!now.depthFormat||
     !now.sourceRestored||!now.copyFenceCompleted){
   poisoned_=true;return Result::Reject;
  }
  if(successes_==0){
   previous_=now;++successes_;return Result::First;
  }
  // A gap or an identity/shape change requires a new experiment and
  // independent image history; it must not silently roll forward.
  if(now.generation!=previous_.generation||
     previous_.view==UINT32_MAX||now.view!=previous_.view+1||
     now.uid<=previous_.uid||now.width!=previous_.width||
     now.height!=previous_.height||
     now.colorFormat!=previous_.colorFormat||
     now.depthFormat!=previous_.depthFormat){
   poisoned_=true;return Result::Reject;
  }
  previous_=now;++successes_;return Result::Adjacent;
 }
 bool exhausted() const noexcept {return poisoned_||successes_>=2;}
 void reset() noexcept {previous_={};successes_=0;poisoned_=false;}
};
} // namespace ldgf_fsr_pair
