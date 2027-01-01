// SPDX-License-Identifier: MIT
#include "../tools/core/deferred.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace ldgf::core;
int main(){
 Deferred d;
 Source a{1,2,3,64,64},b{1,2,4,64,64},c{1,2,7,64,64},out{};
 SavedInput s{b,7,93,11,2,12,3,501,1,18,16,-1,0,6.25f},out101{};
 for(unsigned fault=0;fault<6;++fault){
  Snapshot guard;
  auto bad=s;
  if(fault==0)bad.color=bad.depth;
  if(fault==1)bad.ms=0;
  if(fault==2)bad.dx=NAN;
  if(fault==3)bad.source.serial++;
  if(fault==4)bad.entity=0;
  if(fault==5)bad.y=64;
  assert(!guard.bind(a,bad)&&guard.empty());
 }
 Snapshot guard;
 assert(guard.bind(a,s)&&!guard.bind(a,s));
 assert(!guard.completeCopy(7,2,93)&&!guard.present(7,1,94,true));
 assert(guard.completeCopy(7,1,93)&&!guard.completeCopy(7,1,93));
 assert(!guard.borrow(7,118,c,3,out101)&&!out101.valid());
 assert(guard.present(7,1,93,true)&&!guard.present(7,1,93,true));
 assert(!guard.borrow(7,92,c,3,out101)&&!guard.borrow(7,118,c,2,out101));
 assert(guard.borrow(7,118,c,3,out101)&&out101.valid()&&out101.render==93&&
        out101.ms==6.25f&&out101.colorStorage==2&&out101.depthStorage==3);
 assert(!guard.retire(7,1,93,4)&&!guard.empty()&&guard.retire(7,1,118,4));
 assert(!guard.retire(7,1,118,4)&&guard.bind(a,s));
 assert(!guard.present(7,1,93,false)&&!guard.completeCopy(7,1,93)&&!guard.empty());
 assert(!guard.borrow(7,118,c,3,out101));
 std::puts("C101_SNAPSHOT_PASS copy_and_native=1 once=1 wrong_generation=reject failed_native=quarantine");
 assert(!d.begin(a,c,7,93)&&d.begin(a,b,7,93)&&!d.begin(a,b,7,93));
 assert(!d.borrowAfterCopy(7,93,93,c,out)&&!out.valid());
 assert(!d.borrowAfterCopy(7,94,118,c,out)&&!d.borrowAfterCopy(8,93,118,c,out));
 assert(!d.borrowAfterCopy(7,93,118,b,out));
 for(auto v:{Source{2,2,7,64,64},Source{1,3,7,64,64},Source{1,2,7,64,32}})
  assert(!d.borrowAfterCopy(7,93,118,v,out));
 assert(d.borrowAfterCopy(7,93,118,c,out)&&out.follows(a));
 assert(!d.borrowAfterCopy(7,93,119,c,out));
 assert(!d.retireAfterRead(7,1,93,4)&&!d.retireAfterRead(7,1,118,7));
 assert(d.retireAfterRead(7,1,118,4)&&!d.retireAfterRead(7,1,118,4));
 assert(d.begin(c,{1,2,8,64,64},7,140));
 assert(!d.retireAfterRead(7,1,118,4));
 d.quarantine();assert(!d.empty()&&!d.begin(a,b,7,93));
}
