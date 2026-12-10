// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_async_observed_warmup.h"
#include <cassert>
using namespace ldgf_fsr_observed_warmup;
int main(){
 Gate live;
 for(uint32_t uid=101;uid<=106;++uid){
  assert(!live.ready());
  assert(live.before(uid)==Before::Observe);
  assert(live.pending());
  assert(live.after(uid,true));
  assert(live.successful()==uid-100u);
 }
 assert(live.ready());
 assert(live.before(107)==Before::Borrow);
 assert(live.before(108)==Before::Borrow);
 assert(live.successful()==6u); // first native borrow has physical ordinal 7
 Gate missingReturn;
 assert(missingReturn.before(100)==Before::Observe);
 assert(missingReturn.before(101)==Before::Refused);
 assert(missingReturn.failed());
 assert(!missingReturn.after(100,true));
 assert(missingReturn.before(102)==Before::Refused);
 Gate failedPresent;
 assert(failedPresent.before(1)==Before::Observe);
 assert(!failedPresent.after(1,false));
 assert(failedPresent.failed()&&!failedPresent.ready());
 Gate wrongUid;
 assert(wrongUid.before(13)==Before::Observe);
 assert(!wrongUid.after(14,true));
 assert(wrongUid.failed());
 Gate nonmonotonic;
 assert(nonmonotonic.before(10)==Before::Observe);
 assert(nonmonotonic.after(10,true));
 assert(nonmonotonic.before(9)==Before::Refused);
 Gate reset;
 assert(reset.before(3)==Before::Observe);
 reset.abandon();
 assert(reset.before(4)==Before::Refused);
 Gate zero;
 assert(zero.before(0)==Before::Refused);
 // No synthetic Presents, GPU queue access or resources are represented by
 // this state machine. All owner leases begin strictly after the six receipts.
}
