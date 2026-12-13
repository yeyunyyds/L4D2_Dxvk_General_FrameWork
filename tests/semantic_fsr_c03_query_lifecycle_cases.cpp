// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_query_lifecycle_gate.h"
#include <cassert>
#include <cstdint>
using namespace ldgf_c03_query;
static void* id(std::uintptr_t n)noexcept{
 return reinterpret_cast<void*>(n*16u+0x1000u);
}
int main(){
 Tracker t;
 assert(!t.safeForShadow());
 assert(t.report().refusal==Refusal::NotInstalled);
 t.enable();
 assert(t.safeForShadow());
 assert(!t.report().queryIdleCertified);
 assert(t.registerQuery(id(1),9)); // occlusion
 assert(t.registerQuery(id(2),8)); // event/timestamp or other
 assert(t.issue(id(1),IssueBegin,true));
 assert(!t.safeForShadow()&&t.report().open==1&&
        t.report().refusal==Refusal::ActiveQuery);
 assert(t.issue(id(2),IssueEnd,true)); // END-only query
 assert(!t.safeForShadow());
 assert(t.issue(id(1),IssueEnd,true));
 assert(t.safeForShadow());
 assert(t.report().began==1&&t.report().ended==2);
 assert(t.registerQuery(id(1),9)); // inactive pointer reused
 assert(t.safeForShadow());
 assert(t.issue(id(1),IssueBegin,true));
 assert(!t.registerQuery(id(1),9)); // reused WHILE open
 assert(t.report().poisoned&&
        t.report().refusal==Refusal::OpenQueryReused);
 assert(!t.safeForShadow());
 t.enable();
 assert(t.registerQuery(id(1),9));
 assert(!t.issue(id(2),IssueBegin,true)); // unknown object
 assert(t.report().refusal==Refusal::UnknownQuery);
 t.enable();
 assert(t.registerQuery(id(1),9));
 assert(!t.issue(id(1),IssueBegin,false));
 assert(t.report().refusal==Refusal::FailedIssue);
 t.enable();
 assert(t.registerQuery(id(1),9));
 assert(!t.issue(id(1),3,true));
 assert(t.report().refusal==Refusal::InvalidIssue);
 t.enable();
 for(std::uint32_t n=1;n<=MaxQueries;++n){
  assert(t.registerQuery(id(n),9));
  assert(t.issue(id(n),IssueBegin,true));
 }
 assert(t.report().open==MaxQueries);
 assert(!t.registerQuery(id(MaxQueries+1),9));
 assert(t.report().refusal==Refusal::RegistryOverflow);
 t.enable();
 for(std::uint32_t n=1;n<=MaxQueries;++n)
  assert(t.registerQuery(id(n),9));
 assert(t.registerQuery(id(MaxQueries+1),9)); // bounded recycle
 assert(t.safeForShadow()&&t.report().created==MaxQueries+1);
 t.poison(Refusal::ImplementationMismatch);
 assert(!t.safeForShadow());
 assert(t.report().refusal==Refusal::ImplementationMismatch);
 t.disable();assert(!t.safeForShadow());
 t.enable();assert(t.safeForShadow());
 return 0;
}
