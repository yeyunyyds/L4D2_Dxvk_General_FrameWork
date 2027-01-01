// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
namespace ldgf::core {
// FIFO thread, non-owning. The caller must pin both real frames and the
// midpoint separately. Time values share one monotonic clock.
struct IdlePlan {
 Source a{},b{},native{},current{};
 U64 device{},render{},present{},readyAt{},expires{};
};
class IdlePair {
 IdlePlan key{};
 U64 highWater{};
 bool pending{},open{};
public:
 IdlePair()=default;
 IdlePair(const IdlePair&)=delete;
 IdlePair& operator=(const IdlePair&)=delete;
 void cancel()noexcept{pending=open=false;}
 bool arm(const IdlePlan& p,U64 now)noexcept{
  if(pending||open||!p.b.follows(p.a)||!p.current.follows(p.b)||
     !p.b.follows(p.native)||!p.device||!p.render||!p.present||p.present<=highWater||
     !p.readyAt||p.readyAt>now||now>=p.expires)return false;
  key=p;highWater=p.present;pending=true;return true;
 }
 bool afterNative(U64 device,U64 generation,U64 render,U64 present,bool ok)noexcept{
  bool match=pending&&ok&&device==key.device&&generation==key.b.generation&&
             render==key.render&&present==key.present;
  pending=false;open=match;return match;
 }
 bool take(U64 device,U64 present,unsigned ordinal,U64 now)noexcept{
  bool match=open&&ordinal==1&&device==key.device&&present==key.present&&
             now>=key.readyAt&&now<key.expires;
  cancel();return match;
 }
};
}
