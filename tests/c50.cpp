// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_c03_prehud_color.h"
#include "../tools/host_extension/c50_hud.h"
#include <cstdio>
int main(){
 using namespace ldgf_c03_prehud;
 IDirect3DDevice9 d;
 Capture c;
 ldgf_bridge::F7PreHudWitness w{};
 w.epoch=1;w.serial=2;w.width=w.height=8;w.format=21;w.thread=1;w.drawKind=2;
 d.back.pixel=31;
 assert(c.capture(&d,2,10,12,w));
 auto bad=w;++bad.thread;
 assert(!c.captureMiddle50(&d,2,13,bad));
 bad=w;++bad.serial;assert(!c.captureMiddle50(&d,2,13,bad));
 bad=w;++bad.drawKind;assert(!c.captureMiddle50(&d,2,13,bad));
 assert(!c.captureMiddle50(&d,3,13,w)&&!c.captureMiddle50(&d,2,12,w));
 d.back.pixel=71;
 assert(c.captureMiddle50(&d,2,14,w));
 assert(!c.captureMiddle50(&d,2,15,w));
 unsigned post=0;
 assert(!c.middle50(0,16,post));
 d.back.pixel=90;
 assert(c.captureFinal(&d,2,16));
 assert(!c.middle50(0,17,post)&&!c.middle50(1,16,post));
 auto* mid=c.middle50(0,16,post);
 assert(mid&&mid->pixel==71&&post==14&&d.colors[0].pixel==31&&d.colors[2].pixel==90);
 IDirect3DSurface9 *a=nullptr,*b=nullptr;
 assert(!c.acquireColors(0,2,2,&a,&b));
 assert(c.afterPresent(2,16,true).originalPresentSucceeded);
 assert(!c.middle50(0,16,post)&&!c.acquireColors(0,2,2,&a,&b));
 d.queries[0].signaled=true;
 assert(c.acquireColors(0,2,2,&a,&b)&&a->pixel==31&&b->pixel==90);
 assert(c.releaseColors(0,2,2,true));a->Release();b->Release();c.clear();
 assert(!mid->refs&&!a->refs&&!b->refs);
 unsigned char pair[c25::bytes]{},middle[c25::count*256]{};
 middle[0]=12;middle[3]=5;pair[0]=12;
 pair[4]=44;middle[8]=100;middle[12]=12;pair[12]=72;
 middle[8*256+63*4]=10;pair[8*512+63*4+256]=10;
 c50::Deltas diff{};diff.observe(pair,middle);
 assert(diff.first==3&&diff.tail==4&&diff.both==2&&diff.undone==1&&diff.alpha==1);
 // The same final RGB over black has multiple distinct valid foreground/alpha explanations.
 assert(120*.5==80*.75);
 float rows[16]{},data[576*4]{};
 for(int n=0;n<4;n++)rows[5*n]=1;
 rows[3]=.03125f;
 for(int n=0;n<576;n++){data[4*n]=.5f;data[4*n+1]=2;data[4*n+3]=1;}
 data[1]=0;data[5]=-2;data[8]=1;
 c50::Rigid r{};r.check(rows,128,128,data);
 assert(r.expected==575&&r.matched==573&&r.zero==1&&r.unexpected==1);
 std::puts("C50_DRAW_PASS holder=real device=stub independent_ui=0");
}
