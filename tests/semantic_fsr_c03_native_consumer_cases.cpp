// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_consumer_family_gate.h"
#include <cassert>
int main(){
 using namespace ldgf_c03_consumer_family;
 Observation c{};
 assert(assess(c,0xABCDu,2)==Decision::Missing);
 c.queried=true;c.size=ConsumerAbiBytes;c.version=ConsumerVersion;
 c.device=0xABCDu;c.graphics=2;c.asyncCompute=2;
 assert(assess(c,0xABCDu,2)==Decision::SameFamilyCandidate);
 c.flags=AsyncEnabled;
 assert(assess(c,0xABCDu,2)==Decision::SameFamilyCandidate);
 c.asyncCompute=3;
 assert(assess(c,0xABCDu,2)==Decision::ExplicitOwnershipTransferRequired);
 assert(assess(c,0xABCDu,3)==Decision::ExplicitOwnershipTransferRequired);
 c.flags=0;
 assert(assess(c,0xABCDu,2)==Decision::SameFamilyCandidate);
 c.graphics=5;
 assert(assess(c,0xABCDu,2)==Decision::ExplicitOwnershipTransferRequired);
 assert(assess(c,0xBADu,5)==Decision::WrongDevice);
 c.graphics=UINT32_MAX;
 assert(assess(c,0xABCDu,2)==Decision::InvalidFamilies);
 c.graphics=2;c.flags=AsyncEnabled;c.asyncCompute=UINT32_MAX;
 assert(assess(c,0xABCDu,2)==Decision::InvalidFamilies);
 c.asyncCompute=2;
 assert(assess(c,0xABCDu,UINT32_MAX)==Decision::InvalidFamilies);
 c.flags=8;
 assert(assess(c,0xABCDu,2)==Decision::InvalidAbi);
 c.flags=0;c.reserved=1;
 assert(assess(c,0xABCDu,2)==Decision::InvalidAbi);
 c.reserved=0;c.version=2;
 assert(assess(c,0xABCDu,2)==Decision::InvalidAbi);
 c.version=ConsumerVersion;c.size=31;
 assert(assess(c,0xABCDu,2)==Decision::InvalidAbi);
 return 0;
}
