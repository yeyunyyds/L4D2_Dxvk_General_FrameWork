// SPDX-License-Identifier: MIT
#include "../tools/hev2/output_read.h"
#include <cassert>
#include <thread>
#include <cstdio>
using namespace ldgf::hev2;
int main(){
 OutputRead lease;
 OutputKey key{7,11,13,15,0};
 assert(!lease.claim(key,1)&&!lease.publish({}));
 assert(lease.publish(key)&&!lease.publish(key));
 assert(!lease.claim({7,10,13,15,0},10)&&!lease.claim({7,11,13,15,2},10));
 assert(!lease.claim({7,11,12,15,0},10)&&!lease.claim({7,11,13,16,0},10));
 assert(!lease.claim(key,0)&&lease.claim(key,10)&&!lease.claim(key,11));
 assert(!lease.recycleAfterDrain()&&!lease.retire(11,true));
 std::atomic<unsigned> winners{};
 auto done=[&]{if(lease.retire(10,true))++winners;};
 std::thread a(done),b(done);a.join();b.join();
 assert(winners==1&&lease.completed()&&!lease.claim(key,11)&&lease.recycleAfterDrain());
 key.revision=2;
 assert(lease.publish(key)&&lease.claim(key,20)&&!lease.retire(10,true));
 assert(lease.retire(20,false)&&lease.quarantined()&&!lease.completed());
 assert(!lease.retire(20,true)&&!lease.recycleAfterDrain()&&!lease.publish(key));
 std::puts("C53_LEASE_PASS duplicate=1 stale=1 concurrent=1 quarantined=1");
}
