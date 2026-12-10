// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Six genuinely executed and successful *application* Presents. No new
// Present is ever created, queued or replayed by this gate. In particular,
// this proof is deliberately not a game world/pre-HUD source receipt.
namespace ldgf_fsr_observed_warmup {
constexpr uint32_t Count=6u;
enum class Before : uint8_t { Observe=0, Borrow=1, Refused=2 };
class Gate {
 uint32_t accepted_=0,lastUid_=0,pendingUid_=0;
 bool pending_=false,failed_=false;
public:
 Before before(uint32_t uid)noexcept {
  if(failed_||!uid||pending_||uid<=lastUid_){
   failed_=true;return Before::Refused;
  }
  if(accepted_==Count)return Before::Borrow;
  pending_=true;pendingUid_=uid;return Before::Observe;
 }
 bool after(uint32_t uid,bool succeededAndOrdered)noexcept {
  if(failed_||accepted_>=Count||!pending_||uid!=pendingUid_||
     !succeededAndOrdered){
   failed_=true;return false;
  }
  pending_=false;pendingUid_=0;lastUid_=uid;++accepted_;
  return true;
 }
 bool pending()const noexcept{return pending_;}
 bool ready()const noexcept{return !failed_&&accepted_==Count&&!pending_;}
 bool failed()const noexcept{return failed_;}
 uint32_t successful()const noexcept{return accepted_;}
 void abandon()noexcept{failed_=true;pending_=false;pendingUid_=0;}
};
} // namespace ldgf_fsr_observed_warmup
