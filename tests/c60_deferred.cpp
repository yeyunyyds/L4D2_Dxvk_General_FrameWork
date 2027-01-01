// SPDX-License-Identifier: MIT
#include "../tools/core/deferred.h"
#include <cassert>
#include <initializer_list>
using namespace ldgf::core;
int main(){
 Deferred d;
 Source a{1,2,3,64,64},b{1,2,4,64,64},c{1,2,7,64,64},out{};
 assert(!d.begin(a,c,7,93)&&d.begin(a,b,7,93)&&!d.begin(a,b,7,93));
 assert(!d.borrowAfterCopy(7,93,93,c,out)&&!out.valid());
 assert(!d.borrowAfterCopy(7,94,118,c,out)&&!d.borrowAfterCopy(8,93,118,c,out));
 assert(!d.borrowAfterCopy(7,93,118,b,out));
 for(auto v:{Source{2,2,7,64,64},Source{1,3,7,64,64},Source{1,2,7,64,32}})
  assert(!d.borrowAfterCopy(7,93,118,v,out));
 assert(d.borrowAfterCopy(7,93,118,c,out)&&out.follows(a));
 assert(!d.borrowAfterCopy(7,93,119,c,out));
 assert(!d.retireAfterRead(7,1,93,4)&&!d.retireAfterRead(7,1,118,7));
 assert(d.retireAfterRead(7,1,118,4)&&!d.retireAfterRead(7,1,118,4));
 assert(d.begin(c,{1,2,8,64,64},7,140));
 assert(!d.retireAfterRead(7,1,118,4));
 d.quarantine();assert(!d.empty()&&!d.begin(a,b,7,93));
}
