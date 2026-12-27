// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_c03_queue_sharing_plan.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace ldgf_c03_queue_sharing;
 ldgf_c03_consumer_family::Observation a{32,1,42,1,2,1,0,true};
 const auto plan=derive(a,42,0,3);
 assert(stableRoles(plan,a,a));
 auto b=a;b.graphics=2;b.asyncCompute=1;assert(!stableRoles(plan,a,b));
 b=a;b.queried=false;assert(!stableRoles(plan,a,b));
 b=a;b.device++;assert(!stableRoles(plan,a,b));
 b=a;b.reserved=1;assert(!stableRoles(plan,a,b));
 b=a;b.graphics=3;assert(!stableRoles(plan,b,b));
 a.graphics=a.asyncCompute=0;assert(stableRoles(derive(a,42,0,1),a,a));
 std::puts("C31_ROLES_PASS synthetic=1 native_submit=0");
}
