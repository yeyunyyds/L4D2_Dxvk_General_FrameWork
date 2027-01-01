// SPDX-License-Identifier: MIT
#include "../tools/core/idle_pair.h"
#include <cassert>
#include <cstdio>
using namespace ldgf::core;
int main(){
 Source a{4,8,13,320,192},b{4,8,14,320,192},c{4,8,15,320,192};
 IdlePlan p{a,b,a,c,7,912,15,100,110};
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
 std::puts("C70_IDLE_PASS one_use=1 native_first=1 stale=reject late=reject synthetic=1");
}
