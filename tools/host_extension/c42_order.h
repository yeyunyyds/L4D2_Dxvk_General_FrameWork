// SPDX-License-Identifier: MIT
#pragma once
namespace c42 {
// Only block new compute submissions. Completed GPU readers must still drain.
// A missing serial that was never admitted is never waited for.
template<class Slots,class Slot>
bool olderPending(const Slots& slots,const Slot& now)noexcept{
 for(const auto& other:slots)
  if(other.snapshot&&!other.submitted&&!other.quarantined&&
     other.receipt.generation==now.receipt.generation&&other.receipt.epoch==now.receipt.epoch&&
     other.receipt.serial<now.receipt.serial)return true;
 return false;
}
}
