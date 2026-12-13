// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_dual_color_contract.h"
#include <cassert>
using namespace ldgf_c03_dual_color;
int main(){
 Source old{},now{};
 old.generation=now.generation=7;
 old.epoch=now.epoch=9;
 old.width=now.width=1920;old.height=now.height=1080;
 old.format=now.format=ldgf_bridge::F7BGRA8;
 old.stageUid=10;old.alphaUid=11;old.beforeUid=12;old.presentUid=12;
 now.stageUid=13;now.alphaUid=15;now.beforeUid=19;now.presentUid=19;
 old.serial=40;now.serial=41;
 old.preAlphaCopied=old.finalCopied=old.presentConfirmed=true;
 now.preAlphaCopied=now.finalCopied=now.presentConfirmed=true;
 old.gpuCopiesComplete=now.gpuCopiesComplete=true;
 auto evaluate=[&](){return assess(old,now);};
 assert(evaluate()==Decision::PrivatePairedColorsOnly);
 now.finalCopied=false;
 assert(evaluate()==Decision::IncompleteCopies);
 now.finalCopied=true;old.preAlphaCopied=false;
 assert(evaluate()==Decision::IncompleteCopies);
 old.preAlphaCopied=true;now.presentConfirmed=false;
 assert(evaluate()==Decision::BadOriginalPresent);
 now.presentConfirmed=true;now.gpuCopiesComplete=false;
 assert(evaluate()==Decision::IncompleteGpuCopies);
 now.gpuCopiesComplete=true;old.gpuCopiesComplete=false;
 assert(evaluate()==Decision::IncompleteGpuCopies);
 old.gpuCopiesComplete=true;now.presentUid=20;
 assert(evaluate()==Decision::WrongHostPhaseOrder);
 now.presentUid=19;old.beforeUid=11;
 assert(evaluate()==Decision::WrongHostPhaseOrder);
 old.beforeUid=12;old.alphaUid=10;
 assert(evaluate()==Decision::WrongHostPhaseOrder);
 old.alphaUid=11;now.stageUid=11;
 assert(evaluate()==Decision::WrongHostPhaseOrder);
 now.stageUid=13;now.epoch=10;
 assert(evaluate()==Decision::SourceMismatch);
 now.epoch=9;now.width=1280;
 assert(evaluate()==Decision::SourceMismatch);
 now.width=1920;now.serial=43;
 assert(evaluate()==Decision::NonAdjacent);
 now.serial=41;now.format=113;
 assert(evaluate()==Decision::Missing); // HDR source cannot pretend UI
 now.format=ldgf_bridge::F7BGRX8;
 assert(evaluate()==Decision::SourceMismatch);
 now.format=ldgf_bridge::F7BGRA8;now.beforeUid=16;
 assert(evaluate()==Decision::WrongHostPhaseOrder);
 now.beforeUid=19;
 assert(evaluate()==Decision::PrivatePairedColorsOnly);
 return 0;
}
