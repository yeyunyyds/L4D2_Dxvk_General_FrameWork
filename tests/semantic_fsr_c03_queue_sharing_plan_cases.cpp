// SPDX-License-Identifier: MIT
// Pure queue-family sharing contract; does not imply Vulkan execution,
// memory visibility, Layer Acquired image, UI certification or FFX Submit.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_queue_sharing_plan.h"
#include <cassert>
#include <cstdint>
using ldgf_c03_queue_sharing::Decision;
using ldgf_c03_queue_sharing::derive;
using ldgf_c03_consumer_family::Observation;
using ldgf_c03_consumer_family::ConsumerAbiBytes;
using ldgf_c03_consumer_family::ConsumerVersion;
using ldgf_c03_consumer_family::AsyncEnabled;

int main(){
 Observation c{};
 constexpr std::uint64_t device=0xFEEDu;
 assert(derive(c,device,2,8).decision==Decision::MissingLayer);
 c.queried=true;c.size=ConsumerAbiBytes;c.version=ConsumerVersion;
 c.device=device;c.graphics=2;c.asyncCompute=2;
 auto same=derive(c,device,2,8);
 assert(same.valid()&&!same.concurrent()&&same.count==1);
 assert(same.includes(2)&&!same.includes(3));
 c.flags=AsyncEnabled;
 same=derive(c,device,2,8);
 assert(same.valid()&&!same.concurrent()&&same.count==1);
 // Real-world Layer might use graphics and async compute different from
 // DXVK producer. Both must be listed ON IMAGE CREATION.
 c.graphics=4;c.asyncCompute=7;
 auto three=derive(c,device,2,8);
 assert(three.valid()&&three.concurrent()&&three.count==3);
 assert(three.families[0]==2&&three.families[1]==4&&
        three.families[2]==7);
 assert(three.includes(2)&&three.includes(4)&&three.includes(7));
 assert(!three.includes(0));
 c.graphics=4;c.asyncCompute=4;
 auto two=derive(c,device,2,8);
 assert(two.valid()&&two.concurrent()&&two.count==2);
 assert(two.families[0]==2&&two.families[1]==4);
 c.graphics=2;c.asyncCompute=7;
 two=derive(c,device,2,8);
 assert(two.valid()&&two.concurrent()&&two.count==2);
 assert(two.families[0]==2&&two.families[1]==7);
 c.graphics=4;c.asyncCompute=2;c.flags=0;
 two=derive(c,device,2,8);
 assert(two.valid()&&two.concurrent()&&two.count==2);
 c.graphics=2;c.asyncCompute=0;c.flags=0;
 same=derive(c,device,2,8);
 assert(same.valid()&&!same.concurrent()&&same.count==1);
 // No Layer observation, wrong VkDevice, out-of-range family and bad
 // ABI MUST NEVER be treated as cross-queue authorization.
 c.flags=AsyncEnabled;c.graphics=2;c.asyncCompute=7;
 assert(derive(c,0,2,8).decision==Decision::WrongDevice);
 assert(derive(c,device+1,2,8).decision==Decision::WrongDevice);
 assert(derive(c,device,2,0).decision==Decision::InvalidQueueCount);
 assert(derive(c,device,2,257).decision==Decision::InvalidQueueCount);
 assert(derive(c,device,8,8).decision==Decision::FamilyOutOfBounds);
 assert(derive(c,device,2,7).decision==Decision::FamilyOutOfBounds);
 c.graphics=8;
 assert(derive(c,device,2,8).decision==Decision::FamilyOutOfBounds);
 c.graphics=2;c.flags=0;
 assert(derive(c,device,2,8).valid()); // async disabled
 c.flags=AsyncEnabled;c.asyncCompute=UINT32_MAX;
 assert(derive(c,device,2,8).decision==Decision::InvalidConsumer);
 c.asyncCompute=7;c.reserved=1;
 assert(derive(c,device,2,8).decision==Decision::InvalidConsumer);
 c.reserved=0;c.flags=2;
 assert(derive(c,device,2,8).decision==Decision::InvalidConsumer);
 c.flags=AsyncEnabled;c.size=31;
 assert(derive(c,device,2,8).decision==Decision::InvalidConsumer);
 c.size=ConsumerAbiBytes;c.queried=false;
 assert(derive(c,device,2,8).decision==Decision::MissingLayer);
 return 0;
}
