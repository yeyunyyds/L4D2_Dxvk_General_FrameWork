#include "../tools/host_extension/fsr_async_fences.h"
#include <cassert>
using namespace ldgf_fsr_async;
static Identity key(uint32_t view,uint32_t generation=3,uint64_t uid=0,
                    uint64_t device=12,uint64_t queue=34){
 return {generation,view,uid?uid:100+view,device,queue};
}
int main(){
 Ring r;
 Ticket t[3];
 for(unsigned i=0;i<3;++i){
  t[i]=r.reserve(key(40+i));
  assert(t[i]&&r.submitted(t[i],true));
 }
 assert(r.occupied()==3&&!r.poisoned());
 assert(!r.reserve(key(43))); // hard backpressure, no implicit release
 assert(!r.poisoned());
 assert(!r.copyFence(t[0],Fence::NotReady));
 assert(!r.discardCompleted(t[0]));
 assert(r.copyFence(t[0],Fence::Signaled));
 assert(r.consumerSubmitted(t[0],true));
 assert(!r.retire(t[0])); // producer fence cannot replace consumer fence
 assert(!r.consumerFence(t[0],Fence::NotReady));
 assert(!r.retire(t[0]));
 assert(r.consumerFence(t[0],Fence::Signaled));
 assert(r.retire(t[0]));
 assert(r.occupied()==2);
 assert(r.state(t[0])==Phase::Quarantined); // retired ticket is stale
 Ticket newer=r.reserve(key(43));assert(newer);
 assert(newer.slot==t[0].slot&&newer.serial!=t[0].serial);
 assert(!r.discardCompleted(t[0])); // stale ticket cannot retire reused slot
 assert(r.submitted(newer,true));
 assert(r.copyFence(t[1],Fence::Signaled));
 assert(r.discardCompleted(t[1])); // no consumer was scheduled
 assert(!r.poisoned());
 assert(!r.resetIfDrained()); // pending GPU copy from t2/newer
 assert(r.poisoned()&&r.occupied()==2);
 assert(r.state(t[2])==Phase::Quarantined);
 assert(!r.copyFence(t[2],Fence::Signaled));
 assert(!r.reserve(key(44)));
 r.clearAfterDeviceRetirement();
 assert(!r.poisoned()&&r.occupied()==0);
 assert(r.reserve(key(1,4)));
 assert(r.resetIfDrained()==false); // reserved owner not discarded

 Ring canceled;
 auto neverSubmitted=canceled.reserve(key(1));
 assert(neverSubmitted&&canceled.state(neverSubmitted)==Phase::Reserved);
 assert(canceled.cancelUnsubmitted(neverSubmitted));
 assert(canceled.occupied()==0&&!canceled.poisoned());
 assert(!canceled.cancelUnsubmitted(neverSubmitted)); // stale ticket
 auto following=canceled.reserve(key(2));assert(following);
 assert(following.serial!=neverSubmitted.serial);
 assert(canceled.submitted(following,true));
 assert(!canceled.cancelUnsubmitted(following)); // GPU may already own it
 assert(canceled.copyFence(following,Fence::Signaled));
 assert(canceled.discardCompleted(following));
 assert(canceled.resetIfDrained());
 Ring gap;
 auto a=gap.reserve(key(1));assert(a&&gap.submitted(a,true));
 assert(!gap.reserve(key(3)));
 assert(gap.poisoned()&&gap.state(a)==Phase::Quarantined);
 Ring generation;
 assert(generation.reserve(key(1)));
 assert(!generation.reserve(key(2,4)));
 assert(generation.poisoned());
 Ring device;
 assert(device.reserve(key(1)));
 assert(!device.reserve(key(2,3,0,13,34)));
 Ring queue;
 assert(queue.reserve(key(1)));
 assert(!queue.reserve(key(2,3,0,12,35)));
 Ring order;
 assert(order.reserve(key(1,3,901)));
 assert(!order.reserve(key(2,3,900)));
 Ring invalid;
 assert(!invalid.reserve(key(0)));
 assert(invalid.poisoned());
 Ring submitFail;
 auto f=submitFail.reserve(key(1));assert(f);
 assert(!submitFail.submitted(f,false));
 assert(submitFail.state(f)==Phase::Quarantined);
 Ring fenceFail;
 f=fenceFail.reserve(key(1));assert(f&&fenceFail.submitted(f,true));
 assert(!fenceFail.copyFence(f,Fence::Error));
 assert(fenceFail.poisoned());
 Ring consumerFail;
 f=consumerFail.reserve(key(1));assert(f&&consumerFail.submitted(f,true));
 assert(consumerFail.copyFence(f,Fence::Signaled));
 assert(consumerFail.consumerSubmitted(f,true));
 assert(!consumerFail.consumerFence(f,Fence::Error));
 assert(consumerFail.poisoned());
 Ring rolling;
 Ticket held[3]{};
 for(uint32_t v=1;v<=3;++v){
  held[v-1]=rolling.reserve(key(v));
  assert(held[v-1]&&rolling.submitted(held[v-1],true));
 }
 assert(!rolling.reserve(key(4))); // full, no invalidation
 assert(rolling.skipAtCapacity(key(4)));
 assert(rolling.skipAtCapacity(key(5)));
 assert(rolling.occupied()==3&&!rolling.poisoned());
 assert(rolling.copyFence(held[0],Fence::Signaled));
 assert(rolling.discardCompleted(held[0]));
 auto rollingNew=rolling.reserve(key(6));assert(rollingNew);
 assert(rollingNew.slot==held[0].slot&&rollingNew.serial!=held[0].serial);
 assert(rolling.submitted(rollingNew,true));
 assert(!rolling.skipAtCapacity(key(8))); // skipped a Present UID/view
 assert(rolling.poisoned());
 assert(rolling.state(rollingNew)==Phase::Quarantined);
 Ring skipNotFull;
 auto slot=skipNotFull.reserve(key(1));assert(slot);
 assert(!skipNotFull.skipAtCapacity(key(2)));
 assert(skipNotFull.poisoned());
 Ring skippedIdentity;
 for(uint32_t v=1;v<=3;++v){
  auto lease=skippedIdentity.reserve(key(v));
  assert(lease&&skippedIdentity.submitted(lease,true));
 }
 assert(!skippedIdentity.skipAtCapacity(key(4,4))); // generation switch
 assert(skippedIdentity.poisoned());
 Ring clean;
 f=clean.reserve(key(1));assert(f&&clean.submitted(f,true));
 assert(clean.copyFence(f,Fence::Signaled)&&clean.discardCompleted(f));
 assert(clean.resetIfDrained()&&!clean.poisoned());
 assert(clean.reserve(key(500,8)));
 return 0;
}
