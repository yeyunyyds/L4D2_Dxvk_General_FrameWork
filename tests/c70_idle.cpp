// SPDX-License-Identifier: MIT
#include "../tools/core/held_pair.h"
#include <cassert>
#include "../tools/core/source_clock.h"
#include <cstdio>
#include "../tools/core/deferred.h"
using namespace ldgf::core;
int main(){
 Source a{4,8,13,320,192},b{4,8,14,320,192},c{4,8,15,320,192};
 Snapshot slot;
 SavedInput input{b,7,901,21,1,22,1,1,0,10,20,1,0,6.25f},out{};
 for(unsigned n=0;n<4096;++n){
  input.render=901+2*n;
  assert(slot.bind(a,input)&&slot.present(7,4,input.render,true));
  assert(!slot.discard(7,4,input.render)&&slot.completeCopy(7,4,input.render));
  assert(!slot.discard(7,5,input.render)&&!slot.discard(7,4,input.render-2));
  if(n%2){
   assert(slot.borrow(7,input.render+1,c,a.serial,out));
   assert(!slot.discard(7,4,input.render)&&slot.retire(7,4,input.render+1,b.serial));
  }else assert(slot.discard(7,4,input.render));
  assert(slot.empty()&&!slot.discard(7,4,input.render));
 }
 std::puts("C109_DROP_PASS cycles=4096 busy=reject read_in_flight=reject stale=reject");
 IdlePlan p{a,b,a,c,7,912,15,100,110};
 SourceClock timing;
 assert(!timing.sample(a,1)&&timing.sample(b,6250001)==6.25f);
 assert(!timing.sample(c,6250001));
 assert(!timing.sample(a,10)&&!timing.sample(c,9000010));
 timing.cut();assert(!timing.sample(a,1)&&!timing.sample(b,250000002));
 assert(timing.sample(c,251000002)==1.f);
 timing.cut();assert(!timing.sample(a,1)&&!timing.sample(b,1000000));
 std::puts("C94_CLOCK_PASS gaps=1 nonmonotonic=1 long=1 short=1 recovery=1");
 HeldPair held;IdlePlan observed{};
 auto first=[&]{assert(held.copy(0,7,900,a,true)&&held.receipt(7,900,true));};
 assert(!held.copy(0,7,900,a,false));
 first();assert(!held.copy(1,8,901,b,true));
 first();assert(!held.copy(1,7,900,b,true));
 first();assert(!held.copy(1,7,901,c,true));
 first();assert(held.copy(1,7,901,b,true));
 assert(!held.plan(b,7,902,15,0,110,observed));
 assert(held.plan(b,7,901,15,0,110,observed));
 assert(!held.receipt(7,901,false)&&!held.plan(c,7,902,16,100,110,observed));
 first();assert(held.copy(1,7,901,b,true)&&held.receipt(7,901,true));
 assert(!held.plan(c,7,902,16,0,110,observed));
 assert(held.plan(c,7,902,16,100,110,observed)&&observed.native.serial==a.serial);
 IdlePair saved;
 assert(!held.probeSaved(b,7,902,16,110,observed));
 assert(!held.probeSaved(c,7,901,16,110,observed));
 assert(held.probeSaved(c,7,902,16,110,observed)&&observed.savedRender==901);
 assert(!saved.arm(observed,100)&&saved.reserve(observed,100,true));
 assert(saved.afterNative(7,4,902,16,true)&&!saved.take(7,16,1,105));
 ++observed.present;
 assert(saved.reserve(observed,100,true)&&saved.afterNative(7,4,902,17,true));
 assert(saved.prove(4,14,105)&&saved.take(7,17,1,106)&&!saved.take(7,17,1,107));
 std::puts("C103_PENDING_PASS separate_source=1 one_use=1 missing_completion=reject");
 Source d=c;++d.serial;
 assert(!held.probeEarly(d,7,903,18,110,c,902,false,observed));
 assert(!held.probeEarly(d,7,903,18,110,c,901,true,observed));
 assert(held.probeEarly(d,7,903,18,110,c,902,true,observed));
 auto stale=observed;stale.bridge.epoch++;
 assert(!saved.reserve(stale,100,true));
 stale=observed;stale.bridgeRender=901;
 assert(!saved.reserve(stale,100,true));
 assert(!saved.reserve(observed,110,true)&&saved.reserve(observed,100,true));
 assert(saved.afterNative(7,4,903,18,true)&&saved.prove(4,14,105)&&saved.take(7,18,1,106));
 std::puts("C105_EARLY_PASS intervening_receipt=1 expiry=1 stale=reject");
 held.cut();assert(!held.plan(c,7,902,16,100,110,observed));
 std::puts("C90_HELD_PASS copy_failure=1 gap=1 wrong_device=1 failed_present=1 reset=1");
 IdlePair gate;
 auto bad=p;bad.native=b;assert(!gate.arm(bad,101));
 bad=p;bad.b.epoch++;assert(!gate.arm(bad,101));
 bad=p;bad.current.serial++;assert(!gate.arm(bad,101));
 bad=p;bad.native.width++;assert(!gate.arm(bad,101));
 assert(!gate.arm(p,99)&&!gate.arm(p,110));
 assert(gate.arm(p,101)&&!gate.arm(p,102));
 assert(!gate.take(7,15,1,103)&&!gate.arm(p,104));
 for(unsigned fault=0;fault<9;++fault){
  ++p.present;assert(gate.arm(p,101));
  bool ok=gate.afterNative(7,4+(fault==1),912+(fault==2),p.present+(fault==3),fault!=0);
  assert(ok==(fault>=4));
  if(fault==7)gate.cancel();
  assert(gate.take(7+(fault==4),p.present,1+(fault==5),fault==6?110:105)==(fault==8));
  assert(!gate.take(7,p.present,1,106));
 }
 p.current=b;p.readyAt=0;
 for(unsigned test=0;test<5;++test){
  ++p.present;assert(!gate.arm(p,100)&&gate.reserve(p,100,true));
  assert(gate.afterNative(7,4,912,p.present,true));
  if(test)assert(gate.prove(4+(test==1),14+(test==2),test==3?110:105)==(test==4));
  assert(gate.take(7,p.present,1,106)==(test==4));
 }
 ++p.present;assert(gate.reserve(p,100,true)&&gate.afterNative(7,4,912,p.present,true));
 assert(!gate.prove(4,14,99)&&!gate.take(7,p.present,1,106));
 std::puts("C70_IDLE_PASS one_use=1 native_first=1 stale=reject late=reject synthetic=1");
}
