#include "../tools/host_extension/fsr_present_cadence.h"
#include <cassert>
using namespace ldgf_fsr_cadence;
int main(){
 Tracker t;
 auto t0=Clock::time_point(std::chrono::milliseconds(1000));
 assert(!t.observe(1,3,80,true,t0).adjacent);
 auto a=t.observe(1,4,81,true,t0+std::chrono::microseconds(16667));
 assert(a.adjacent&&a.milliseconds>16.66f&&a.milliseconds<16.68f);
 auto b=t.observe(1,5,82,true,t0+std::chrono::milliseconds(105));
 assert(a.milliseconds!=b.milliseconds&&b.adjacent);
 auto c=t.observe(1,6,83,true,t0+std::chrono::milliseconds(106));
 assert(!c.adjacent&&c.milliseconds==0.f); // 1ms is inadmissible
 auto d=t.observe(1,7,84,true,t0+std::chrono::milliseconds(137));
 assert(d.adjacent&&d.milliseconds>30);
 assert(!t.observe(1,8,84,true,t0+std::chrono::milliseconds(160)).adjacent);
 assert(!t.observe(2,9,90,true,t0+std::chrono::milliseconds(190)).adjacent);
 assert(t.observe(2,10,91,true,t0+std::chrono::milliseconds(210)).adjacent);
 assert(!t.observe(2,11,92,false,t0+std::chrono::milliseconds(240)).adjacent);
 assert(!t.observe(2,12,93,true,t0+std::chrono::milliseconds(255)).adjacent);
 assert(!t.observe(2,14,94,true,t0+std::chrono::milliseconds(275)).adjacent);
 assert(t.observe(2,15,95,true,t0+std::chrono::milliseconds(295)).adjacent);
 assert(!t.observe(2,16,96,true,t0+std::chrono::milliseconds(600)).adjacent);
 return 0;
}
