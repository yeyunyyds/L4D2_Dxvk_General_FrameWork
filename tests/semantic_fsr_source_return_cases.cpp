// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_source_return_gate.h"
#include <cassert>
using ldgf_fsr_return::Gate;
int main(){
 Gate first;
 assert(first.canRetire(false));
 assert(!first.canRetire(true));
 first.beginBorrow();
 assert(first.returnOutstanding());
 assert(!first.canRetire(false)); // private Vulkan fence may be done
 first.confirmedReturn(true,false); // depth restoration unverified
 assert(!first.canRetire(false));
 first.confirmedReturn(false,true); // color restoration unverified
 assert(!first.canRetire(false));
 first.confirmedReturn(true,true);
 assert(first.canRetire(false)&&first.restored());
 assert(!first.canRetire(true)); // outstanding private GPU command
 first.beginBorrow(); // new capture invalidates previous return proof
 assert(!first.canRetire(false));
 Gate colorOnly;
 colorOnly.beginBorrow();
 colorOnly.confirmedReturn(true,true); // depth not present by policy
 assert(colorOnly.canRetire(false));
 Gate failed;
 failed.beginBorrow();
 assert(!failed.canRetire(false));
 // No later VkFence success may forge the DXVK source-return proof.
 return 0;
}
