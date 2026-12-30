// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace ldgf::core {
// Adjacent changes reveal high/low alternation hidden by averaged FPS.
// One per time domain. Do not pool Host events and displayed intervals.
struct Cadence {
 unsigned previous=0,up=0,down=0,turns=0,longest=0,run=0,peak=0,edges=0;
 std::uint64_t variation=0;
 int direction=0;
 void gap() noexcept {previous=run=0;direction=0;}
 void add(unsigned us)noexcept {
  if(!us){gap();return;}
  if(previous){
   unsigned delta=us>previous?us-previous:previous-us;
   ++edges;variation+=delta;
   if(peak<delta)peak=delta;
   int sign=delta<1000?0:(us>previous?1:-1);
   up+=sign>0;down+=sign<0;
   if(sign&&direction==-sign){++turns;++run;}
   else run=sign?1:0;
   if(longest<run)longest=run;
   direction=sign;
  }
  previous=us;
 }
};
}
