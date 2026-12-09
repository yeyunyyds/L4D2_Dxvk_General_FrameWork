#include "../integration/host_extension/view_correlator.h"
#include <cassert>
using namespace ldgf_bridge;
int main(){
 ViewCorrelator v{};
 Camera c{};c.view=10;c.width=1280;c.height=720;
 FrameEnvelope e{};e.kind=FrameObservedView;e.flags=1;
 e.view=e.frame=10;e.width=1280;e.height=720;
 e.sequence=1;e.producer=0x1234;e.generation=1;
 assert(v.observe(e,100)==Correlation::NoCamera);
 assert(!v.verifiedPoseAssociated(10));
 v.camera(c,100);
 assert(v.observe(e,100)==Correlation::WrongOrder);
 assert(v.observe(e,101)==Correlation::Matched);
 assert(v.verifiedPoseAssociated(10));
 assert(!v.verifiedPoseAssociated(11));
 assert(v.observe(e,102)==Correlation::NoCamera);
 v.camera(c,103);
 assert(!v.verifiedPoseAssociated(10));
 assert(v.observe(e,104)==Correlation::DuplicateOrReplayed);
 e.sequence=2;e.producer=0x3456;
 assert(v.observe(e,104)==Correlation::WrongProducer);
 e.producer=0x1234;e.width=640;
 assert(v.observe(e,104)==Correlation::WrongExtent);
 e.width=1280;e.frame=11;
 assert(v.observe(e,104)==Correlation::WrongView);
 e.frame=10;
 assert(v.observe(e,104)==Correlation::Matched);
 assert(v.verifiedPoseAssociated(10));
 v.reset();
 assert(!v.verifiedPoseAssociated(10));
 assert(v.observe(e,105)==Correlation::NoCamera);
 v.camera(c,200);
 e.sequence=1;e.producer=55;
 assert(v.observe(e,201)==Correlation::Matched);
 e.kind=FrameMain;v.camera(c,202);
 assert(v.observe(e,203)==Correlation::UnsupportedKind);
 return 0;
}
