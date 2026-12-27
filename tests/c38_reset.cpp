// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c23_startup.h"
#include "../tools/host_extension/fsr_c03_shadow_mutation_gate.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace ldgf_c03_shadow_mutation;
 for(unsigned i=0;i<256;++i)assert(depthOnly(i)==(i==2||i==4||i==6));
 Guard guard;
 guard.arm(1,1);guard.clearInfo(6,true);assert(guard.canSeal());
 assert(guard.observe(Reason::StretchRect)&&!guard.canSeal());
 guard.arm(1,2);assert(!guard.status().depthClears);
 assert(guard.observe(Reason::Clear)&&!guard.canSeal());
 std::puts("C39_CLEAR_PASS flag_cases=256 original_calls_tested=0");
 for(unsigned mask=0;mask<128;++mask){
  c23::Startup s{};
  s.before(2,1,301,!(mask&1));
  s.ledger=!(mask&2);
  const auto d=2+(mask>>2&1),g=2+(mask>>3&1),u=301+(mask>>4&1);
  assert(s.finish(d,g,u,!(mask&32),!(mask&64))==(mask==0));
  assert(!s.finish(2,2,301,true,true));
 }
 c23::Startup nested{};
 nested.before(2,1,301,true);
 nested.before(2,1,301,true);
 nested.ledger=true;
 assert(!nested.finish(2,2,301,true,true));
 std::puts("C38_RESET_TOKEN_PASS cases=128 hooks_exercised=0");
}
