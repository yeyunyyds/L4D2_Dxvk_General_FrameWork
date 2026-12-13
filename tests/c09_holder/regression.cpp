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
 std::uint64_t first=0,second=0,current=0;
 enqueue(1);
 assert(!c.acquireColors(0,1,1,&a,&b,first));
 d.queries[0].signaled=true;
 assert(!c.acquireColors(0,1,1,&a,&b,first) && c.collectReady(out)==0);
 assert(!c.afterPresent(1,3,false).originalPresentSucceeded);
 c.clear();
 enqueue(2);
 assert(c.afterPresent(2,3,true).originalPresentSucceeded);
 assert(!c.acquireColors(0,2,1,&a,&b,first));
 d.queries[1].signaled=true;
 assert(c.acquireColors(0,2,1,&a,&b,first));
 IDirect3DSurface9 *otherPre=nullptr,*otherFinal=nullptr;
 assert(c.acquireColors(0,2,1,&otherPre,&otherFinal,second));
 assert(a==otherPre && b==otherFinal && first!=second);
 assert(!c.releaseColors(first,false));
 c.clear();
 auto ready=[&](unsigned gen){
  enqueue(gen);
  d.queries[d.events-1].signaled=true;
  assert(c.afterPresent(gen,3,true).originalPresentSucceeded);
 };
 ready(3);
 assert(c.acquireColors(0,3,1,&newA,&newB,current));
 assert(newA!=a && newB!=b);
 assert(c.releaseColors(first,true));
 assert(!c.releaseColors(first,true));
 a->Release();b->Release();
 assert(a->refs==2 && b->refs==2 && d.queries[1].refs==1);
 d.state=-1;
 assert(!c.releaseColors(second,true));
 d.state=D3D_OK;
 assert(c.releaseColors(second,true));
 assert(!c.releaseColors(second,true));
 otherPre->Release();otherFinal->Release();
 assert(a->refs==0 && b->refs==0 && d.queries[1].refs==0);
 assert(newA->refs==2 && newB->refs==2 && c.releaseColors(current,true));
 newA->Release();newB->Release();
 std::puts("old_return=1 duplicate_A=0 legitimate_B=1 old_refs=0/0/event:0 new_refs_before_return=2/2");
 // Reserve every retirement slot across successive resets.
 c.clear();
 std::array<std::uint64_t,Slots> old{};
 for(unsigned i=0;i<Slots;++i){
  ready(4+i);
  assert(c.acquireColors(0,4+i,1,&a,&b,old[i]));
  a->Release();b->Release();c.clear();
 }
 ready(4+Slots);
 current=0;
 assert(!c.acquireColors(0,4+Slots,1,&a,&b,current));
 assert(c.releaseColors(old[0],true));
 assert(c.acquireColors(0,4+Slots,1,&a,&b,current));
 a->Release();b->Release();
 for(unsigned i=1;i<Slots;++i)assert(c.releaseColors(old[i],true));
 assert(c.releaseColors(current,true));
 c.clear();
 for(unsigned i=0;i<d.surfaces;++i)assert(d.colors[i].refs==0);
 for(unsigned i=0;i<d.events;++i)assert(d.queries[i].refs==0);
 assert(d.refs==1 && d.back.refs==1);
 std::puts("capacity_full_skipped=1 capacity_recovered=1 outstanding_refs=0");
}
