// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_lease_retire_contract.h"
#include <cassert>
#include <cstdint>
using namespace ldgf_c03_lease_retire;
int main(){
 Stamp old{},now{};
 old.stage=Stage::Ready;old.generation=11;old.epoch=3;
 old.stageUid=100;old.presentUid=102;old.serial=40;
 old.ownerPresent=old.presentConfirmed=true;
 old.consumers=1;
 now.stage=Stage::CopyPending;now.generation=11;now.epoch=3;
 now.stageUid=104;now.presentUid=105;now.serial=41;
 now.ownerPresent=now.presentConfirmed=true;
 now.consumers=1;
 Retained p{};
 p.generation=11;p.epoch=3;p.oldSerial=40;p.newSerial=41;
 p.expectedPresentUid=105;p.early=true;p.sourceQueueOrdered=true;
 auto eval=[&](bool fenced=true){return assess(old,now,p,fenced);};
 // Queue-ordered converter returned its OWN fence. Producer has not
 // CPU-polled and current source is still CopyPending, which is safe
 // to unpin as a GPU consumer, NOT safe to recycle as a source.
 assert(eval()==Decision::ConsumerReleased);
 assert(eval(false)==Decision::ConsumerFencePending);
 now.stage=Stage::Ready;
 assert(eval()==Decision::ConsumerReleased);
 now.stage=Stage::AwaitPresent;
 assert(eval()==Decision::UnavailableSource);
 now.stage=Stage::CopyPending;
 now.presentConfirmed=false;
 assert(eval()==Decision::UnavailableSource);
 now.presentConfirmed=true;now.presentUid=0;
 assert(eval()==Decision::UnavailableSource);
 now.presentUid=106;
 assert(eval()==Decision::WrongPresent);
 now.presentUid=105;old.presentUid=105;
 assert(eval()==Decision::WrongPresent);
 old.presentUid=102;p.expectedPresentUid=0;
 assert(eval()==Decision::WrongPresent);
 p.expectedPresentUid=105;
 now.stage=Stage::Quarantined;
 assert(eval()==Decision::UnavailableSource);
 now.stage=Stage::CopyPending;now.ownerPresent=false;
 assert(eval()==Decision::UnavailableSource);
 now.ownerPresent=true;old.consumers=0;
 assert(eval()==Decision::ConsumerCountMissing);
 old.consumers=1;now.consumers=0;
 assert(eval()==Decision::ConsumerCountMissing);
 now.consumers=1;
 now.epoch=4;
 assert(eval()==Decision::WrongSourceIdentity);
 now.epoch=3;now.serial=42;
 assert(eval()==Decision::WrongSourceIdentity);
 now.serial=41;now.generation=12;
 assert(eval()==Decision::WrongSourceIdentity);
 now.generation=11;old.stage=Stage::Free;
 assert(eval()==Decision::UnavailableSource);
 old.stage=Stage::Ready;
 // Ordinary post-Present pair still must be fully READY.
 p.early=false;p.sourceQueueOrdered=false;p.expectedPresentUid=0;
 assert(eval()==Decision::UnavailableSource);
 now.stage=Stage::Ready;
 assert(eval()==Decision::ConsumerReleased);
 now.stage=Stage::CopyPending;
 assert(eval()==Decision::UnavailableSource);
 now.stage=Stage::Ready;p.expectedPresentUid=105;
 assert(eval()==Decision::UnavailableSource);
 p.expectedPresentUid=0;p.sourceQueueOrdered=true;
 assert(eval()==Decision::UnavailableSource);
 return 0;
}
