// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_draw_core.h"
#include <cassert>
#include <vector>
using namespace ldgf_c03_shadow_core;
int main(){
 std::vector<int> order;
 auto black=[&](){order.push_back(1);return true;};
 auto white=[&](){order.push_back(2);return true;};
 auto restore=[&](){order.push_back(3);return true;};
 auto original=[&](){order.push_back(4);return std::int32_t(0);};
 auto outcome=execute(black,white,restore,original);
 assert(outcome.bothShadows()&&outcome.originalResult==0);
 assert((order==std::vector<int>{1,2,3,4}));
 order.clear();
 outcome=execute([&](){order.push_back(1);return false;},
                 white,restore,original);
 assert(!outcome.bothShadows()&&outcome.restored&&
        outcome.originalCalled);
 assert((order==std::vector<int>{1,3,4}));
 order.clear();
 outcome=execute(black,[&](){order.push_back(2);return false;},
                 restore,original);
 assert(!outcome.bothShadows()&&outcome.restored&&
        outcome.originalCalled);
 assert((order==std::vector<int>{1,2,3,4}));
 order.clear();
 outcome=execute(black,white,[&](){order.push_back(3);return false;},
                 original);
 assert(!outcome.restored&&!outcome.originalCalled);
 assert((order==std::vector<int>{1,2,3}));
 order.clear();
 outcome=execute(black,white,restore,[&](){
  order.push_back(4);return std::int32_t(-2005530516);});
 assert(outcome.bothShadows()&&outcome.originalCalled&&
        outcome.originalResult==-2005530516);
 assert((order==std::vector<int>{1,2,3,4}));
 return 0;
}
