// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c34_private_join.h"
#include <cassert>
#include <cstdio>
int main(){
 c34::Frame a{1,2,3,5,128,96,9,{}};
 auto& t=a.ticket;
 t.registration=1;t.device=2;t.swapchain=3;t.generation=4;t.frame=5;
 t.width=128;t.height=96;t.imageIndex=0;t.acquireId=11;
 assert(c34::sameOrigin(a,a));
 auto b=a;++b.ticket.acquireId;assert(!c34::sameOrigin(a,b));
 b=a;++b.ticket.frame;assert(!c34::sameOrigin(a,b));
 b=a;++b.ticket.imageIndex;assert(!c34::sameOrigin(a,b));
 b=a;++b.ticket.swapchain;assert(!c34::sameOrigin(a,b));
 b=a;++b.present;assert(!c34::sameOrigin(a,b));
 b=a;++b.stage;assert(!c34::sameOrigin(a,b));
 b=a;++b.serial;assert(!c34::sameOrigin(a,b));
 b=a;++b.generation;assert(!c34::sameOrigin(a,b));
 b=a;++b.epoch;assert(!c34::sameOrigin(a,b));
 b=a;b.ticket.acquireId=0;assert(!c34::sameOrigin(b,b));
 c34::Budget q{};
 assert(!q.defer(a,2,2,9)&&!q.defer(a,1,3,9)&&!q.defer(a,1,2,11));
 assert(q.defer(a,1,2,10)&&!q.defer(a,1,2,10));
 assert(c34::distinct(1,2,3,4)&&!c34::distinct(1,2,3,2)&&!c34::distinct(1,2,0,4));
 std::puts("C34_PRIVATE_PASS synthetic=1 rebind=0 max_extra_service=1 submit=0");
}
