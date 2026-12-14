// SPDX-License-Identifier: MIT
// Queue topology must originate from an exact V2 acquired Layer ticket,
// not merely a spare device-wide async-compute queue.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_native_ui_sharing.h"
#include <cassert>
#include <cstdint>
using namespace ldgf_c03_native_ui_sharing;
int main(){
 constexpr std::uint64_t device=0x1111;
 Ticket t{};
 t.registration=11;t.device=device;t.swapchain=44;t.generation=3;
 t.frame=9;t.width=128;t.height=96;t.imageIndex=0;t.acquireId=77;
 Exact c{};c.ticket=t;c.graphicsFamily=4;c.asyncComputeFamily=7;
 c.flags=ldgf_c03_consumer_family::AsyncEnabled;
 Topology empty{};
 assert(!empty.present()&&!empty.validFor(device,1));
 auto plan=derive(c,t,device,1,8);
 assert(plan.present()&&plan.validFor(device,1));
 assert(plan.plan.concurrent()&&plan.plan.count==3);
 assert(plan.plan.families[0]==1&&plan.plan.families[1]==4&&
        plan.plan.families[2]==7);
 assert(!plan.validFor(device+1,1)||!plan.validFor(device,3));
 auto wrong=t;wrong.acquireId+=1;
 assert(!derive(c,wrong,device,1,8).present());
 wrong=t;wrong.frame+=1;
 assert(!derive(c,wrong,device,1,8).present());
 wrong=t;wrong.registration+=1;
 assert(!derive(c,wrong,device,1,8).present());
 wrong=t;wrong.device=device+1;
 assert(!derive(c,wrong,device,1,8).present());
 auto bc=c;bc.version=1;
 assert(!derive(bc,t,device,1,8).present());
 bc=c;bc.flags=0;
 assert(!derive(bc,t,device,1,8).present());
 bc=c;bc.flags=2;
 assert(!derive(bc,t,device,1,8).present());
 bc=c;bc.reserved=1;
 assert(!derive(bc,t,device,1,8).present());
 bc=c;bc.graphicsFamily=8;
 assert(!derive(bc,t,device,1,8).present());
 bc=c;bc.asyncComputeFamily=8;
 assert(!derive(bc,t,device,1,8).present());
 assert(!derive(c,t,device,1,0).present());
 assert(!derive(c,t,device,1,257).present());
 assert(!derive(c,t,device,8,8).present());
 // A matching consumer on the producer family needs EXCLUSIVE mode,
 // since Vulkan CONCURRENT requires multiple distinct queue families.
 bc=c;bc.graphicsFamily=1;bc.asyncComputeFamily=1;
 auto same=derive(bc,t,device,1,8);
 assert(same.validFor(device,1)&&!same.plan.concurrent()&&
        same.plan.count==1);
 // A single second consumer must produce exactly two unique families.
 bc=c;bc.graphicsFamily=1;bc.asyncComputeFamily=7;
 auto two=derive(bc,t,device,1,8);
 assert(two.validFor(device,1)&&two.plan.concurrent()&&
        two.plan.count==2);
 auto fake=plan;
 fake.plan.families[2]=fake.plan.families[1];
 assert(!fake.validFor(device,1));
 fake=plan;fake.plan.families[0]=UINT32_MAX;
 assert(!fake.validFor(device,1));
 fake=plan;fake.plan.count=4;
 assert(!fake.validFor(device,1));
 fake=plan;fake.exactAcquired=false;
 assert(!fake.validFor(device,1));
 return 0;
}
