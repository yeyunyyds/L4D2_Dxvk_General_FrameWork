#include "../integration/host_extension/frame_envelope.h"
#include <cassert>
#include <cstring>
using namespace ldgf_bridge;
int main(){
 FrameEnvelope a{};a.kind=FrameMain;a.generation=2;a.frame=42;
 a.sequence=1;a.view=7;a.producer=11;a.width=1920;a.height=1080;
 FrameEnvelope b{};
 assert(frameEnvelope(&a,sizeof(a),b));
 assert(b.frame==42&&b.producer==11&&b.sequence==1);
 assert(!frameEnvelope(&a,sizeof(a)-1,b));
 assert(!frameEnvelope(nullptr,sizeof(a),b));
 assert(!frameEnvelope(&a,sizeof(a)+1,b));
 auto m=a;m.version=2;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.flags=1;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.generation=0;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.frame=0;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.sequence=0;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.kind=0;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.kind=FrameInvalidate;assert(frameEnvelope(&m,sizeof(m),b));
 m=a;m.width=16385;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.kind=FrameObservedView;m.flags=1;assert(frameEnvelope(&m,sizeof(m),b));
 m=a;m.kind=FrameMain;m.flags=1;assert(!frameEnvelope(&m,sizeof(m),b));
 m=a;m.kind=FrameObservedView;m.flags=2;assert(!frameEnvelope(&m,sizeof(m),b));
 return 0;
}
