// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_c03_private_convert_contract.h"
#include <cassert>
using namespace ldgf_f7_early_fence;
using PrivateDecision=ldgf_c03_private_convert::Decision;
static ldgf_asteria_v2::Ticket ticket(unsigned frame,unsigned acquire){
 ldgf_asteria_v2::Ticket x{};
 x.registration=1;x.device=7;x.swapchain=2;
 x.generation=18;x.frame=frame;x.imageIndex=frame%3;
 x.acquireId=acquire;x.width=1920;x.height=1080;
 return x;
}
int main(){
 Source old{},now{};
 old.generation=now.generation=4;
 old.epoch=now.epoch=6;
 old.stageUid=100;old.presentUid=103;
 now.stageUid=104;now.presentUid=0;
 old.width=now.width=1920;old.height=now.height=1080;
 old.serial=81;now.serial=82;
 old.copyFenced=now.copyFenced=true;
 old.returnFenced=now.returnFenced=true;
 old.presentConfirmed=true;now.presentConfirmed=false;
 ldgf_c03_exact_ticket::Source a{},c{};
 a.generation=c.generation=4;
 a.epoch=c.epoch=6;
 a.stageUid=100;a.presentUid=103;
 c.stageUid=104;c.presentUid=0;
 a.serial=81;c.serial=82;
 a.sourcePresentConfirmed=true;
 a.exactlyRequeried=c.exactlyRequeried=true;
 a.ticket=ticket(300,50);
 c.ticket=ticket(301,51);
 const auto check=[&](bool oldReady=true,bool nowReady=true,
                       bool sameNative=true,bool distinct=true){
  return ldgf_c03_private_convert::assess(old,now,a,c,105,oldReady,nowReady,sameNative,distinct);
 };
 assert(check()==PrivateDecision::PrivateOnly);
 assert(check(false)==PrivateDecision::NativeResourcesMismatch);
 assert(check(true,false)==PrivateDecision::NativeResourcesMismatch);
 assert(check(true,true,false)==PrivateDecision::NativeResourcesMismatch);
 assert(check(true,true,true,false)==PrivateDecision::NativeResourcesMismatch);
 now.presentConfirmed=true;
 assert(check()==PrivateDecision::CurrentWindowClosed);
 now.presentConfirmed=false;
 c.sourcePresentConfirmed=true;
 assert(check()==PrivateDecision::CurrentWindowClosed);
 c.sourcePresentConfirmed=false;
 old.presentConfirmed=false;
 assert(check()==PrivateDecision::OldSourceUnready);
 old.presentConfirmed=true;
 now.copyFenced=false;
 assert(check()==PrivateDecision::Unfenced);
 now.copyFenced=true;now.returnFenced=false;
 assert(check()==PrivateDecision::Unfenced);
 now.returnFenced=true;now.serial=84;
 assert(check()==PrivateDecision::WrongSourcePair);
 now.serial=82;c.exactlyRequeried=false;
 assert(check()==PrivateDecision::WrongTicketPair);
 c.exactlyRequeried=true;c.ticket.frame=300;
 assert(check()==PrivateDecision::WrongTicketPair);
 c.ticket.frame=301;c.ticket.swapchain++;
 assert(check()==PrivateDecision::WrongTicketPair);
 c.ticket.swapchain=2;c.ticket.acquireId=51;
 assert(check()==PrivateDecision::PrivateOnly);
 return 0;
}
