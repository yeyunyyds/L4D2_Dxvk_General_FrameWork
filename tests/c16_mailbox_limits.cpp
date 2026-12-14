// SPDX-License-Identifier: MIT
#include <d3d9.h>
#include "../tools/host_extension/c16_mailbox.h"
#include <cassert>
int main(){
 using namespace ldgf_c16;
 open(false);
 observePrimaryBeforePresent();
 assert(!enabled&&!page&&presents==0&&!reserve(1,2,7,4,30));
 assert(!wantsFinalViewport(1,2));
 open(true);assert(enabled&&page);
 for(unsigned i=0;i<8;++i)observePrimaryBeforePresent();
 assert(!reserve(1,2,7,4,30)&&!wantsFinalViewport(1,2));
 // New process state: claim the last eligible source.
 presents=7;assert(reserve(1,2,7,4,30));
 assert(!reserve(1,2,7,5,31));
 assert(matches(1,2,7,4,30));
 assert(!matches(2,2,7,4,30)&&!matches(1,3,7,4,30));
 assert(!matches(1,2,8,4,30)&&!matches(1,2,7,5,30)&&!matches(1,2,7,4,31));
 // Real queue completion can be several primary Presents after admission.
 for(unsigned i=0;i<4;++i)observePrimaryBeforePresent();
 assert(presents==8&&!reserve(1,2,7,5,31));
 assert(matches(1,2,7,4,30));
 assert(!matches(1,3,7,4,30)&&!matches(1,2,8,4,30));
 assert(wantsFinalViewport(1,2)&&!wantsFinalViewport(1,3));
 page->presentUid=32;page->present=1;
 assert(!wantsFinalViewport(1,2)&&matches(1,2,7,4,30));
}
