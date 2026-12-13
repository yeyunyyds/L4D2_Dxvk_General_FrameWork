// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_f7_stream_history_contract.h"
#include <cassert>
#include <cstdint>
int main(){
 using ldgf_f7_history::rebase;
 // A previous GPU frame accepted through current serial=101.
 assert(rebase(7,19,101,7,19,103,104,true)); // genuine forward gap
 assert(rebase(7,19,101,7,20,1,2,true)); // new producer epoch
 assert(!rebase(7,19,101,7,19,101,102,true)); // duplicate pair
 assert(!rebase(7,19,101,7,19,100,101,true)); // backward source
 assert(!rebase(7,19,101,7,19,99,100,true));
 assert(!rebase(7,19,101,7,19,102,103,false)); // GPU still reading
 assert(!rebase(7,19,101,7,20,1,2,false)); // old-epoch lease alive
 assert(!rebase(7,19,101,8,1,1,2,true)); // new Host device generation
 assert(!rebase(7,19,101,7,20,0,1,true));
 assert(!rebase(7,19,101,7,20,1,1,true));
 assert(!rebase(7,19,101,7,20,UINT64_MAX,0,true));
 assert(!rebase(7,19,0,7,20,1,2,true)); // no real previous submit
 assert(!rebase(7,0,101,7,20,1,2,true));
 assert(!rebase(0,19,101,7,20,1,2,true));
 return 0;
}
