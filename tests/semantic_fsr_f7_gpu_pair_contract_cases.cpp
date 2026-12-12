// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_gpu_pair_contract.h"
#include <cassert>
#include <cstdio>
using namespace ldgf_f7_gpu_pair;
Source sample(uint64_t serial){
 Source f{};
 f.generation=5;f.epoch=7;f.width=1920;f.height=1080;
 f.colorFormat=1;f.depthFormat=2;
 f.serial=serial;f.stageUid=uint32_t(serial*10);
 f.presentUid=uint32_t(serial*10+1);
 f.device=99;f.queue=123;
 f.colorImage=serial*10+1000;
 f.depthImage=serial*10+2000;
 f.privateImageLayoutsReady=f.copyFenceCompleted=
 f.dxvkReturnCompleted=f.originalPresentAccepted=true;
 return f;
}
int main(){
 auto a=sample(1),b=sample(2);
 assert(assess(a,b)==Decision::Accepted);
 auto x=b;x.copyFenceCompleted=false;
 assert(assess(a,x)==Decision::Unfenced);
 x=b;x.dxvkReturnCompleted=false;
 assert(assess(a,x)==Decision::Unfenced);
 x=b;x.originalPresentAccepted=false;
 assert(assess(a,x)==Decision::Unfenced);
 x=b;x.privateImageLayoutsReady=false;
 assert(assess(a,x)==Decision::Unfenced);
 x=b;x.generation++;
 assert(assess(a,x)==Decision::WrongGeneration);
 x=b;x.epoch++;
 assert(assess(a,x)==Decision::WrongGeneration);
 x=b;x.device++;
 assert(assess(a,x)==Decision::WrongDevice);
 x=b;x.queue++;
 assert(assess(a,x)==Decision::WrongDevice);
 x=b;x.width++;
 assert(assess(a,x)==Decision::WrongExtent);
 x=b;x.height++;
 assert(assess(a,x)==Decision::WrongExtent);
 x=b;x.colorFormat++;
 assert(assess(a,x)==Decision::WrongFormat);
 x=b;x.depthFormat++;
 assert(assess(a,x)==Decision::WrongFormat);
 x=b;x.colorImage=a.colorImage;
 assert(assess(a,x)==Decision::Aliased);
 x=b;x.depthImage=a.depthImage;
 assert(assess(a,x)==Decision::Aliased);
 x=b;x.depthImage=x.colorImage;
 assert(assess(a,x)==Decision::Aliased);
 x=b;x.colorImage=a.depthImage;
 assert(assess(a,x)==Decision::Aliased);
 x=b;x.stageUid=a.stageUid;
 assert(assess(a,x)==Decision::InvalidIdentity);
 x=b;x.presentUid=a.presentUid;
 assert(assess(a,x)==Decision::InvalidIdentity);
 x=b;x.presentUid=x.stageUid;
 assert(assess(a,x)==Decision::InvalidIdentity);
 x=sample(4);
 assert(assess(a,x)==Decision::SourceGap);
 x=sample(1);
 assert(assess(a,x)==Decision::InvalidIdentity);
 x=b;x.serial=0;
 assert(assess(a,x)==Decision::Missing);
 std::puts("LDGF_F7_GPU_PAIR_CONTRACT_PASS adjacent=1 fenced_both=1 private_unique=1 wrong_generation_rejected=1 wrong_device_rejected=1 serial_gap_reset=1 no_world_or_hud_proof=1");
}
