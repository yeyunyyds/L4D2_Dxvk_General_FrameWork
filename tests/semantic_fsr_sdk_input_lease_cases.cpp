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

 // Physical continuity alone cannot qualify a native source. Every
 // adjacent frame needs independent world and UI proof plus a live owner.
 Stream pair;
 Evidence first{3,100,500,0x100,0x200,All&~Semantic};
 auto s1=pair.observe(first);
 assert(s1.state==StreamState::Seed&&!s1.sdkEligible());
 Evidence second{3,101,501,0x100,0x200,All};
 auto s2=pair.observe(second);
 assert(s2.state==StreamState::ObservedPair&&!s2.sdkEligible());
 assert((s2.previousMissing&Semantic)==Semantic);
 Evidence third{3,102,502,0x100,0x200,All};
 auto s3=pair.observe(third);
 assert(s3.state==StreamState::QualifiedPair&&s3.sdkEligible());
 assert(s3.previousMissing==0&&s3.currentMissing==0);
 for(uint32_t i=103;i<108;++i) {
  Evidence next{3,i,400+i,0x100,0x200,All};
  auto receipt=pair.observe(next);
  assert(receipt.state==StreamState::QualifiedPair);
 }
 // Missing world proof revokes only the corresponding temporal edges.
 Evidence bad{3,108,508,0x100,0x200,All&~VerifiedWorldBoundary};
 assert(pair.observe(bad).state==StreamState::ObservedPair);
 Evidence good{3,109,509,0x100,0x200,All};
 assert(pair.observe(good).state==StreamState::ObservedPair);
 good.view=110;good.presentTicket=510;
 assert(pair.observe(good).sdkEligible());
 // A discontinuity poisons the stream; it cannot reuse earlier frames.
 good.view=112;good.presentTicket=511;
 assert(pair.observe(good).state==StreamState::Refused&&pair.poisoned());
 good.view=113;good.presentTicket=512;
 assert(pair.observe(good).state==StreamState::Refused);
 pair.reset();
 assert(!pair.poisoned()&&pair.observedFrames()==0);
 assert(pair.observe(Evidence{4,1,600,0x100,0x200,All}).state==StreamState::Seed);
 assert(pair.observe(Evidence{4,2,601,0x101,0x200,All}).state==StreamState::Refused);
 assert(pair.poisoned()); // queue/device lease changed mid-stream
 Stream queue;
 assert(queue.observe(Evidence{1,1,1,100,200,All}).state==StreamState::Seed);
 assert(queue.observe(Evidence{2,2,2,100,200,All}).state==StreamState::Refused);
 // Backpressure drops are missing SDK inputs, not discontinuous Presents
 // and not eligible temporal sources. Two new complete frames are needed.
 Stream dropped;
 assert(dropped.observe(Evidence{5,10,20,100,200,All}).state==StreamState::Seed);
 assert(dropped.observe(Evidence{5,11,21,100,200,All}).sdkEligible());
 auto drop=dropped.observeDropped(Evidence{5,12,22,100,200,All});
 assert(drop.state==StreamState::ObservedPair&&!drop.sdkEligible());
 assert(drop.currentMissing==All&&!dropped.poisoned());
 auto afterDrop=dropped.observe(Evidence{5,13,23,100,200,All});
 assert(afterDrop.state==StreamState::ObservedPair&&!afterDrop.sdkEligible());
 assert(afterDrop.previousMissing==All);
 assert(dropped.observe(Evidence{5,14,24,100,200,All}).sdkEligible());
 assert(dropped.observedFrames()==5);
 Stream droppedGap;
 assert(droppedGap.observe(Evidence{5,1,1,100,200,All}).state==StreamState::Seed);
 assert(droppedGap.observeDropped(Evidence{5,3,3,100,200,All}).poisoned);
 Stream zero;
 assert(zero.observe(Evidence{1,1,1,0,200,All}).state==StreamState::Refused);
 assert(zero.poisoned());
 // A later frame cannot repair a rejected history.
 assert(zero.observe(Evidence{1,2,2,100,200,All}).state==StreamState::Refused);
 return 0;
}
