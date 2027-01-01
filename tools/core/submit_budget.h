// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace ldgf::core {
// One controller per FIFO stream. Call once per source frame, independently
// of completion polling. Policy cannot cancel submitted work or free a slot.
class SubmitBudget {
 using Ns=std::uint64_t;
 Ns period{},start{};
 unsigned cooldown{},penalty{},good{};
public:
 unsigned blocked{},over{},late{};
 bool admit(Ns arrival,Ns now,Ns interval)noexcept{
  start=0;
  if(!arrival||now<arrival||interval<1000000||interval>100000000){++late;return false;}
  period=interval;
  if(cooldown){--cooldown;++blocked;return false;}
  // Leave at least half of this source interval for native work.
  if(now-arrival>=period/2){++late;return false;}
  start=now;return true;
 }
 void submitted(Ns end)noexcept{
  if(!start)return;
  if(end<start||end-start>=period/4){
   ++over;good=0;
   penalty=penalty<3?penalty+1:3;
   cooldown=1u<<penalty;
  }else if(++good==3){
   good=0;if(penalty)--penalty;
  }
  start=0;
 }
};
}
