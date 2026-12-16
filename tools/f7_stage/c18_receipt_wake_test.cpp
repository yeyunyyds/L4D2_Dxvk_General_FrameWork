// SPDX-License-Identifier: MIT
#include "c18_receipt_wake.h"
#include <cstdio>
#include <thread>
using namespace ldgf_c18_receipt;

int main(){
 // Native short-run control: keep the five-second periodic deadline, but a
 // worker waiting on the receipt should complete well before it.
 Slot first,failed;
 Wake wake;
 wake.initialize();
 bool prompt=false;
 const auto deadline=GetTickCount64()+5000;
 std::thread worker([&]{
  if(!wake.waitUntil(deadline))return;
  const auto* a=first.pending();
  const auto* b=failed.pending();
  prompt=GetTickCount64()+1000<deadline&&a&&b&&a->hr==E_FAIL&&
         b->serial==9&&a->returned&&b->epoch==3;
  if(a)first.emitted();
  if(b)failed.emitted();
 });
 stage(first,failed,wake,{"activate",E_FAIL,true,3,9},false);
 worker.join();
 if(!prompt||first.pending()||failed.pending())return 1;
 stage(first,failed,wake,{"activate",E_FAIL,true,3,10},false);
 if(wake.waitUntil(GetTickCount64()+35))return 2;

 // Record after a prior success: only the first failure slot wakes again.
 Slot f2,b2;
 Wake w2;
 w2.initialize();
 stage(f2,b2,w2,{"type8_submit",S_OK,true,4,17},true);
 if(!w2.waitUntil(GetTickCount64()+300)||!f2.pending()||b2.pending())return 3;
 f2.emitted();
 stage(f2,b2,w2,{"activate",E_FAIL,true,4,18},false);
 if(!w2.waitUntil(GetTickCount64()+300)||f2.pending()||!b2.pending()||
    b2.pending()->serial!=18)return 4;
 Wake disabled;
 if(disabled.waitUntil(GetTickCount64()+30))return 5;
 std::puts("PASS prompt first HRESULT, immutable once-only slots, later first failure and bounded fallback");
}
