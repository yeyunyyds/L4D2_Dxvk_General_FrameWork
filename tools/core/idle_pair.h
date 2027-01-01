// SPDX-License-Identifier: MIT
#pragma once
#include "frame.h"
namespace ldgf::core {
// FIFO thread, non-owning. The caller must pin both real frames and the
// midpoint separately. Time values share one monotonic clock.
struct IdlePlan {
 Source a{},b{},native{},current{};
 U64 device{},render{},present{},readyAt{},expires{},savedRender{};
 Source bridge{}; U64 bridgeRender{};
};
class IdlePair {
 IdlePlan key{};
 U64 highWater{},reservedAt{};
 bool pending{},open{};
public:
 IdlePair()=default;
 IdlePair(const IdlePair&)=delete;
 IdlePair& operator=(const IdlePair&)=delete;
 void cancel()noexcept{pending=open=false;}
 // A scheduled check is not permission to emit. Same-source plans must
 // prove completion at the idle callback, after the native receipt.
 bool reserve(const IdlePlan& p,U64 now,bool checkLater)noexcept{
  bool same=p.current.serial==p.b.serial&&p.current.follows(p.a);
  if(p.bridgeRender&&!p.savedRender)return false;
  if(p.savedRender){
   if(!checkLater||p.savedRender>=p.render)return false;
   if(p.bridgeRender){
    if(p.savedRender>=p.bridgeRender||p.bridgeRender>=p.render||
       !p.bridge.follows(p.b)||!p.current.follows(p.bridge))return false;
   }else if(!p.current.follows(p.b))return false;
   same=true;
  }
  if(!now||pending||open||!p.b.follows(p.a)||(checkLater?!same:!p.current.follows(p.b))||
     !p.b.follows(p.native)||!p.device||!p.render||!p.present||p.present<=highWater||
     (checkLater?p.readyAt!=0:!p.readyAt)||p.readyAt>now||now>=p.expires)return false;
  key=p;reservedAt=now;highWater=p.present;pending=true;return true;
 }
 bool arm(const IdlePlan& p,U64 now)noexcept{return reserve(p,now,false);}
 bool prove(U64 generation,U64 serial,U64 when)noexcept{
  if(!open||key.readyAt||when<reservedAt||when>=key.expires||
     key.b.generation!=generation||key.b.serial!=serial){cancel();return false;}
  key.readyAt=when;return true;
 }
 bool afterNative(U64 device,U64 generation,U64 render,U64 present,bool ok)noexcept{
  bool match=pending&&ok&&device==key.device&&generation==key.b.generation&&
             render==key.render&&present==key.present;
  pending=false;open=match;return match;
 }
 bool take(U64 device,U64 present,unsigned ordinal,U64 now)noexcept{
  bool match=open&&ordinal==1&&device==key.device&&present==key.present&&
             key.readyAt&&now>=reservedAt&&now>=key.readyAt&&now<key.expires;
  cancel();return match;
 }
};
}
