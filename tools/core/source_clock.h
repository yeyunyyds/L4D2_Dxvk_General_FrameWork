// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
namespace ldgf::core {
// One monotonic clock sampled at the same boundary for every native source.
// Never extrapolate across an input gap or turn a long stall into a short frame.
class SourceClock {
 Source last{};
 U64 when{};
public:
 void cut()noexcept{last={};when=0;}
 float sample(Source current,U64 now)noexcept{
  if(!current.valid()||!now||(when&&now<=when)){cut();return 0;}
  U64 delta=now-when;
  bool adjacent=current.follows(last);
  last=current;when=now;
  if(!adjacent||delta<1000000||delta>250000000)return 0;
  return float(double(delta)/1000000.0);
 }
};
}
