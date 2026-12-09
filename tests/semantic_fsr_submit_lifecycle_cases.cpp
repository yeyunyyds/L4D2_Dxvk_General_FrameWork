#include "../tools/host_extension/fsr_submit_lifecycle.h"
#include <cassert>
using namespace ldgf_fsr_submit;
int main(){
 Lifecycle l;
 assert(l.state()==Stage::Fresh);
 assert(!l.submit(true)&&l.poisoned());
 assert(!l.begin());
 Lifecycle a;
 assert(a.begin());
 assert(!a.fence(true)&&a.poisoned());
 Lifecycle b;
 assert(b.begin());assert(b.end(true));
 assert(b.submit(true));
 assert(!b.reusable());
 assert(b.fence(true)&&b.reusable());
 assert(!b.begin());
 Lifecycle c;
 assert(c.begin());assert(!c.end(false)&&c.poisoned());
 Lifecycle d;
 assert(d.begin());assert(d.end(true));
 assert(!d.submit(false)&&d.poisoned());
 Lifecycle e;
 assert(e.begin());assert(e.end(true));assert(e.submit(true));
 assert(!e.fence(false)&&e.poisoned());
 return 0;
}
