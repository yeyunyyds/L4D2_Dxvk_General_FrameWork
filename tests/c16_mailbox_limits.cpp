// SPDX-License-Identifier: MIT
#include <d3d9.h>
#include "../tools/host_extension/c16_mailbox.h"
#include <cassert>
int main(){
 using namespace ldgf_c16;
 open(false);
 assert(!enabled&&!page&&!reserve(1,2,7,4,30));
 open(true);assert(enabled&&page);
 presents=8;assert(!reserve(1,2,7,4,30));
 presents=7;assert(reserve(1,2,7,4,30));
 assert(!reserve(1,2,7,5,31));
 assert(matches(1,2,7,4,30));
 assert(!matches(2,2,7,4,30)&&!matches(1,3,7,4,30));
 assert(!matches(1,2,8,4,30)&&!matches(1,2,7,5,30)&&!matches(1,2,7,4,31));
 closed=true;assert(!matches(1,2,7,4,30));
}
