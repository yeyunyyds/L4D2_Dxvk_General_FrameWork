#include "../../tools/host_extension/fsr_c03_prehud_color.h"
#include <cstdio>
using namespace ldgf_c03_prehud;
int main(){
 IDirect3DDevice9 d;
 Capture c;
 ldgf_bridge::F7PreHudWitness w{};
 w.epoch=1;w.serial=1;w.width=w.height=8;w.format=21;
 auto enqueue=[&](unsigned gen){
  assert(c.capture(&d,gen,1,2,w));
  assert(c.captureFinal(&d,gen,3));
 };
 IDirect3DSurface9 *a=nullptr,*b=nullptr,*newA=nullptr,*newB=nullptr;
 std::array<Receipt,Slots> out{};
 enqueue(1);
 assert(!c.acquireColors(0,1,1,&a,&b));
 d.queries[0].signaled=true;
 bool early=c.acquireColors(0,1,1,&a,&b);
 assert(!early && !a && !b && c.collectReady(out)==0);
 assert(!c.afterPresent(1,3,false).originalPresentSucceeded && c.collectReady(out)==0);
 c.clear();
 enqueue(2);
 assert(c.afterPresent(2,3,true).originalPresentSucceeded);
 assert(!c.acquireColors(0,2,1,&a,&b));
 d.queries[1].signaled=true;
 assert(c.acquireColors(0,2,1,&a,&b));
 assert(!c.releaseColors(0,2,1,false));
 c.clear();
 int heldAfterReset=a->refs;
 enqueue(3);
 d.queries[2].signaled=true;
 assert(c.afterPresent(3,3,true).originalPresentSucceeded);
 assert(c.acquireColors(0,3,1,&newA,&newB));
 assert(newA!=a && newB!=b);
 bool oldReturned=c.releaseColors(0,2,1,true);
 assert(!oldReturned && c.releaseColors(0,3,1,true));
 a->Release();b->Release();newA->Release();newB->Release();
 assert(a->refs==1 && b->refs==1);
 std::printf("pending_signed_event_borrow=%d old_fenced_return=%d old_refs_after_reset=%d old_refs_after_caller_release=%d new_return=1\n",early,oldReturned,heldAfterReset,a->refs);
 // Both readers receive the same return arguments, even before Reset.
 c.clear();
 enqueue(4);
 d.queries[3].signaled=true;
 assert(c.afterPresent(4,3,true).originalPresentSucceeded);
 assert(c.acquireColors(0,4,1,&a,&b));
 assert(c.acquireColors(0,4,1,&newA,&newB));
 assert(a==newA && b==newB);
 assert(c.releaseColors(0,4,1,true)); // A finishes
 bool duplicateAccepted=c.releaseColors(0,4,1,true); // A repeats
 bool remainingAccepted=c.releaseColors(0,4,1,true); // B finishes
 assert(duplicateAccepted && !remainingAccepted);
 a->Release();b->Release();newA->Release();newB->Release();
 std::printf("duplicate_A=%d legitimate_B=%d\n",duplicateAccepted,remainingAccepted);

}
