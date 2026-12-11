// SPDX-License-Identifier: MIT
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_f7_adjacent_capture.h"
#include <cassert>
using namespace ldgf_f7_adjacent;
static ldgf_f7_stage::Receipt receipt(uint32_t uid,uint64_t serial) {
 ldgf_f7_stage::Receipt r{};
 r.seen=r.ordered=r.backendOk=r.stageComplete=r.presentComplete=true;
 r.sameDepth=r.sameExtent=true;
 r.hostGeneration=2;r.stageUid=uid;r.producerSerial=serial;
 return r;
}
int main(){
 Gate g{};
 assert(g.inspect(2,100,1,50)==Reason::First);
 g.captured(2,100,1);
 assert(g.inspect(2,101,2,50)==Reason::AwaitPresent);
 assert(!g.afterPresent(receipt(99,1),50,true));
 assert(g.inspect(2,102,2,51)==Reason::Stopped);
 Gate q{};
 q.captured(2,100,1);
 assert(q.afterPresent(receipt(100,1),50,true));
 assert(q.inspect(2,102,2,51)==Reason::Adjacent);
 assert(q.inspect(2,102,3,51)==Reason::WrongSourceSerial);
 assert(q.inspect(2,102,2,52)==Reason::SkippedPresent);
 assert(q.inspect(3,102,2,51)==Reason::WrongGeneration);
 q.captured(2,102,2);
 assert(q.afterPresent(receipt(102,2),51,true));
 assert(q.inspect(2,104,3,52)==Reason::Adjacent);
 q.captured(2,104,3);
 assert(q.afterPresent(receipt(104,3),52,true));
 assert(q.inspect(2,106,4,53)==Reason::Stopped);
 Gate r{};
 r.captured(2,200,1);
 auto noDepth=receipt(200,1);noDepth.sameDepth=false;
 assert(!r.afterPresent(noDepth,8,true)&&r.stopped());
 Gate f{};
 f.captured(2,301,1);
 assert(!f.afterPresent(receipt(301,1),9,false)&&f.stopped());
 // First startup Reset (menu -> scene) must NOT consume the experiment.
 Gate startup{};
 startup.stop();
 assert(startup.inspect(2,8089027,1,28000)==Reason::Stopped);
 assert(startup.rearmAfterSuccessfulReset(0,false));
 assert(startup.inspect(2,8089027,1,28000)==Reason::First);
 // Later Reset after native work cannot resurrect the 3-copy budget.
 Gate attempted{};
 attempted.captured(2,8000,1);
 attempted.stop();
 assert(!attempted.rearmAfterSuccessfulReset(1,false)&&attempted.stopped());
 Gate poisoned{};
 poisoned.stop();
 assert(!poisoned.rearmAfterSuccessfulReset(0,true)&&poisoned.stopped());
 Gate x{};
 assert(x.inspect(2,0,1,10)==Reason::BadIdentity);
}
