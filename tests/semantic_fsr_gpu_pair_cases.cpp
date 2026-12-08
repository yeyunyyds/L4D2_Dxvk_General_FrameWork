#include "../tools/host_extension/fsr_gpu_pair.h"
#include <cassert>
using namespace ldgf_fsr_pair;
static SnapshotReceipt sample(uint32_t generation=1,uint32_t view=12,uint32_t uid=30) {
 return {generation,view,uid,1920,1080,44,126,true,true};
}
int main() {
 Gate g;
 assert(g.accept(sample())==Result::First);
 assert(!g.exhausted());
 assert(g.accept(sample(1,13,31))==Result::Adjacent);
 assert(g.exhausted());
 assert(g.accept(sample(1,14,32))==Result::Reject);
 g.reset();
 assert(g.accept(sample())==Result::First);
 assert(g.accept(sample(1,14,32))==Result::Reject); // gap
 assert(g.exhausted());
 g.reset();
 assert(g.accept(sample())==Result::First);
 assert(g.accept(sample(2,13,31))==Result::Reject); // reset generation
 g.reset();
 assert(g.accept(sample())==Result::First);
 assert(g.accept(sample(1,13,29))==Result::Reject); // old UID
 g.reset();
 assert(g.accept(sample())==Result::First);
 auto bad=sample(1,13,31);bad.depthFormat++;
 assert(g.accept(bad)==Result::Reject);
 g.reset();
 assert(g.accept(sample())==Result::First);
 bad=sample(1,13,31);bad.width=1280;
 assert(g.accept(bad)==Result::Reject);
 g.reset();
 bad=sample();bad.sourceRestored=false;
 assert(g.accept(bad)==Result::Reject);
 assert(g.exhausted());
 g.reset();
 bad=sample();bad.copyFenceCompleted=false;
 assert(g.accept(bad)==Result::Reject);
 g.reset();
 bad=sample();bad.height=0;
 assert(g.accept(bad)==Result::Reject);
 g.reset();
 assert(g.accept(sample())==Result::First);
 assert(g.accept(sample(1,12,31))==Result::Reject); // duplicate view
 return 0;
}
