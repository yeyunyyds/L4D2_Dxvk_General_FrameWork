// SPDX-License-Identifier: MIT
#include <d3d9.h>
#include "../tools/host_extension/c16_mailbox.h"
#include <cassert>
int main(){
 using namespace ldgf_c16;
 open(false);
 observePrimaryBeforePresent(1,2);
 assert(!enabled&&!page&&presents==0&&!reserve(1,2,7,4,30));
 assert(!armFromWarmup(1,2,7,3,true,true)&&!wantsFinalViewport(1,2));
 open(true);assert(enabled&&page);
 // Ordinary startup/menu Presents and incomplete or mismatched witnesses
 // cannot arm the capture or spend a single slot.
 for(unsigned i=0;i<300;++i)observePrimaryBeforePresent(1,2);
 assert(presents==0&&!reserve(1,2,7,4,30));
 assert(!armFromWarmup(1,2,7,3,false,true));
 assert(!armFromWarmup(1,2,7,3,true,false));
 assert(!armFromWarmup(1,2,0,3,true,true));
 assert(armFromWarmup(1,2,7,3,true,true));
 assert(!armFromWarmup(1,2,7,4,true,true)); // Cannot slide/restart the window.
 for(unsigned i=0;i<300;++i){observePrimaryBeforePresent(9,2);observePrimaryBeforePresent(1,3);}
 assert(presents==0);
 assert(!reserve(1,2,7,3,30)&&!reserve(1,3,7,4,30)&&!reserve(1,2,8,4,30));
 for(unsigned i=0;i<8;++i)observePrimaryBeforePresent(1,2);
 assert(!reserve(1,2,7,4,30)&&!wantsFinalViewport(1,2));
 // Separate process scenario: last eligible source can finish late.
 presents=7;assert(reserve(1,2,7,4,30));
 assert(!reserve(1,2,7,5,31));
 assert(matches(1,2,7,4,30));
 assert(!matches(2,2,7,4,30)&&!matches(1,3,7,4,30));
 assert(!matches(1,2,8,4,30)&&!matches(1,2,7,5,30)&&!matches(1,2,7,4,31));
 for(unsigned i=0;i<4;++i)observePrimaryBeforePresent(1,2);
 assert(presents==8&&!reserve(1,2,7,5,31));
 assert(matches(1,2,7,4,30));
 assert(wantsFinalViewport(1,2)&&!wantsFinalViewport(1,3));
 page->presentUid=32;page->present=1;
 assert(!wantsFinalViewport(1,2)&&matches(1,2,7,4,30));
}
