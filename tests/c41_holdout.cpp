// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c41_holdout.h"
#include <cassert>
#include "../tools/host_extension/c42_order.h"
#include <cstdio>
using namespace c41;
c26::Frame pixel(unsigned serial,unsigned src,unsigned finalCode){
 c26::Frame f{2,1,1,1920,1200,serial,{}};
 for(int j=0;j<3;j++){f.data[j]=finalCode;f.data[256+j]=src;}
 return f;
}
int main(){
 {
  struct Slot{bool snapshot,submitted,quarantined;struct{unsigned generation,epoch,serial;} receipt;};
  Slot slots[]={{true,false,false,{1,1,131}},{true,false,false,{1,1,130}}};
  assert(c42::olderPending(slots,slots[0])&&!c42::olderPending(slots,slots[1]));
  slots[1].submitted=true;assert(!c42::olderPending(slots,slots[0]));
  slots[1].submitted=false;slots[1].receipt.generation=2;
  assert(!c42::olderPending(slots,slots[0]));
 }
 auto a=pixel(1,20,110),b=pixel(2,120,160),c=pixel(3,60,130);
 History h{};
 assert(!h.push(a,true).tested&&!h.push(b,true).tested);
 auto r=h.push(c,true);
 assert(r.tested&&r.predicted==1&&r.partial==1&&!r.failed);
 assert(check(a,b,pixel(3,60,170)).failed==1);
 assert(check(a,pixel(2,20,110),c).weak==1);
 assert(check(a,pixel(2,120,0),c).rejected==1);
 assert(check(pixel(1,20,100),pixel(2,120,100),pixel(3,60,100)).partial==0);
 assert(check(pixel(1,20,20),pixel(2,120,120),pixel(3,60,60)).changed==0);
 // A local brightness transform can also fit. No semantic certification.
 assert(check(pixel(1,20,10),pixel(2,120,60),pixel(3,60,30)).predicted==1);
 for(int i=0;i<6;i++){
  auto f=c;
  switch(i){case 0:++f.device;break;case 1:++f.epoch;break;case 2:++f.generation;break;
   case 3:++f.width;break;case 4:++f.height;break;case 5:++f.serial;break;}
  assert(!check(a,b,f).tested);
 }
 h={};h.push(a,true);h.push(b,false);assert(!h.push(c,true).tested);
 assert(!sample(0)&&sample(8)&&!sample(9)&&sample(128)&&sample(132)&&!sample(133));
 std::puts("C41_HOLDOUT_PASS half_alpha=1 changed_foreground_refused=1 non_hud_ambiguity=1 certified=0");
}
