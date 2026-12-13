// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_c03_gpu_ordered_contract.h"
#include <cassert>
using namespace ldgf_c03_gpu_ordered;
static ldgf_asteria_v2::Ticket ticket(unsigned frame,unsigned acquire){
 ldgf_asteria_v2::Ticket t{};
 t.registration=4;t.device=7;t.swapchain=8;
 t.generation=2;t.frame=frame;t.imageIndex=frame%3;
 t.acquireId=acquire;t.width=1920;t.height=1080;return t;
}
int main(){
 Claim old{},current{};
 old.generation=current.generation=3;
 old.epoch=current.epoch=4;
 old.stageUid=101;old.presentUid=103;old.serial=40;
 old.presented=old.copyFenced=old.returnFenced=true;
 current.stageUid=104;current.serial=41;
 current.copySubmitted=current.returnMarkerSubmitted=true;
 ldgf_c03_exact_ticket::Source a{},b{};
 a.generation=b.generation=3;a.epoch=b.epoch=4;
 a.stageUid=101;a.presentUid=103;a.serial=40;
 a.sourcePresentConfirmed=true;a.exactlyRequeried=true;
 b.stageUid=104;b.serial=41;b.exactlyRequeried=true;
 a.ticket=ticket(70,80);b.ticket=ticket(71,81);
 auto evaluate=[&](bool queue=true,bool distinct=true,bool layout=true){
  return assess(old,current,a,b,105,queue,distinct,layout);
 };
 assert(evaluate()==Decision::PrivateQueueOnly);
 assert(evaluate(false)==Decision::WrongNativeQueue);
 assert(evaluate(true,false)==Decision::WrongNativeQueue);
 assert(evaluate(true,true,false)==Decision::WrongNativeQueue);
 current.copySubmitted=false;
 assert(evaluate()==Decision::NotBothQueued);
 current.copySubmitted=true;current.returnMarkerSubmitted=false;
 assert(evaluate()==Decision::NotBothQueued);
 current.returnMarkerSubmitted=true;current.presented=true;
 assert(evaluate()==Decision::SourceWindowClosed);
 current.presented=false;old.returnFenced=false;
 assert(evaluate()==Decision::PreviousUnfenced);
 old.returnFenced=true;current.serial=43;
 assert(evaluate()==Decision::WrongSerial);
 current.serial=41;current.epoch=5;
 assert(evaluate()==Decision::WrongSourceGeneration);
 current.epoch=4;current.stageUid=105;
 assert(evaluate()==Decision::WrongStageOrder);
 current.stageUid=104;b.exactlyRequeried=false;
 assert(evaluate()==Decision::UnverifiedLayerPair);
 b.exactlyRequeried=true;b.ticket.swapchain=9;
 assert(evaluate()==Decision::UnverifiedLayerPair);
 b.ticket.swapchain=8;b.ticket.frame=72;
 assert(evaluate()==Decision::UnverifiedLayerPair);
 b.ticket.frame=71;
 assert(evaluate()==Decision::PrivateQueueOnly);
 return 0;
}
