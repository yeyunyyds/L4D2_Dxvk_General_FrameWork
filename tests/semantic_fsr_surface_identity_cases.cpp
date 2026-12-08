#include "../tools/host_extension/fsr_surface_identity.h"
#include <cassert>
using namespace ldgf_fsr_surface;

Image sample(uint64_t id,uint32_t format=44,uint32_t layout=5,
             uint32_t width=1920,uint32_t height=1200) {
 return {id,format,layout,width,height,true};
}
Pair candidate(uint32_t generation=1,uint32_t view=7,uint32_t uid=20) {
 return {sample(11),sample(22,126),generation,view,uid};
}
int main() {
 Tracker t;
 t.capture(candidate());
 auto a=t.compare(1,7,30,sample(11),sample(22,126));
 assert(a.qualifiedObservation && a.sameColor && a.sameDepth &&
        a.sameExtent && a.sameFormats && a.sameLayouts);
 // One camera observation is consumed by exactly one pre-Present match.
 assert(!t.compare(1,7,31,sample(11),sample(22,126)).qualifiedObservation);
 t.capture(candidate());
 auto b=t.compare(1,7,30,sample(31),sample(22,126));
 assert(b.qualifiedObservation && !b.sameColor && b.sameDepth);
 t.capture(candidate());
 auto c=t.compare(1,7,30,sample(11),sample(32,126));
 assert(c.qualifiedObservation && c.sameColor && !c.sameDepth);
 t.capture(candidate());
 auto d=t.compare(1,7,30,sample(11),sample(22,126,5,1280,720));
 assert(d.qualifiedObservation && !d.sameExtent);
 t.capture(candidate());
 auto e=t.compare(1,7,30,sample(11,99),sample(22,126));
 assert(e.qualifiedObservation && !e.sameFormats);
 t.capture(candidate());
 auto f=t.compare(1,7,30,sample(11,44,3),sample(22,126));
 assert(f.qualifiedObservation && !f.sameLayouts);
 // Wrong generation, view, timestamp or reused color/depth must fail.
 t.capture(candidate());
 assert(!t.compare(2,7,30,sample(11),sample(22,126)).qualifiedObservation);
 t.capture(candidate());
 assert(!t.compare(1,8,30,sample(11),sample(22,126)).qualifiedObservation);
 t.capture(candidate());
 assert(!t.compare(1,7,20,sample(11),sample(22,126)).qualifiedObservation);
 t.capture(candidate());
 assert(!t.compare(1,7,30,sample(11),sample(11,126)).qualifiedObservation);
 // Incomplete later camera replaces previous observation, not vice versa.
 t.capture(candidate());
 Pair invalid=candidate();invalid.depth.valid=false;
 t.capture(invalid);
 assert(!t.compare(1,7,30,sample(11),sample(22,126)).qualifiedObservation);
 t.capture(candidate());
 t.clear();
 assert(!t.compare(1,7,30,sample(11),sample(22,126)).qualifiedObservation);
 return 0;
}
