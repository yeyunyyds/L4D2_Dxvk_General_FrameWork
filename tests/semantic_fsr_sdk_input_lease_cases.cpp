#include "../tools/host_extension/fsr_sdk_input_lease.h"
#include <cassert>
using namespace ldgf_fsr_lease;
int main(){
 Admission a;
 Evidence e{1,30,50,100,200,All};
 assert(a.inspect(e)==Decision::Eligible);
 assert(a.commit(e)&&a.spent());
 assert(a.inspect(e)==Decision::Refused);
 assert(!a.commit(e));
 Admission b;
 e.passed=All&~Semantic;
 assert(b.inspect(e)==Decision::Refused);
 assert((b.missing(e)&Semantic)==Semantic);
 e.passed=All&~CorrectSourceLayouts;
 assert((b.missing(e)&CorrectSourceLayouts)!=0);
 e.passed=All&~OwnerLifetimePinned;
 assert((b.missing(e)&OwnerLifetimePinned)!=0);
 e.passed=All&~ConsumerQueueLease;
 assert((b.missing(e)&ConsumerQueueLease)!=0);
 e.passed=All;e.queueIdentity=0;
 assert((b.missing(e)&ConsumerQueueLease)!=0);
 e.queueIdentity=200;e.deviceIdentity=0;
 assert((b.missing(e)&SameDevice)!=0);
 e.deviceIdentity=100;e.generation=0;
 assert((b.missing(e)&SameDevice)!=0);
 e.generation=1;e.view=30;e.presentTicket=50;
 assert(b.inspect(e)==Decision::Eligible);
 assert(b.commit(e));
 e.presentTicket=51;
 assert(!b.commit(e));
 Admission c;
 e.passed=All&~OutputWritable;
 assert(c.inspect(e)==Decision::Refused);
 return 0;
}
