// SPDX-License-Identifier: MIT
#include <cstdio>
#include <initializer_list>
#include <atomic>
#include <d3d9.h>
#include "../../host_extension/c16_mailbox.h"
namespace ldgf_c18 { const char launch[]="fixture"; }
#include "../../host_extension/c19_tile.h"
int main(int argc,char**){
 using namespace ldgf_c16;
 Page p{};p.device=2;p.generation=2;p.epoch=1;p.serial=2;p.stageUid=10;p.presentUid=30;
 Row pre{};
 auto& scene=p.rows[0];auto& finalRow=p.rows[1];
 for(auto r:{&scene,&pre,&finalRow}){
  r->width=r->vw=1920;r->height=r->vh=1200;r->viewportKnown=1;r->format=44;r->completeUid=50;
 }
 unsigned char pair[512]{},src[512]{};
 for(int i=0;i<256;i+=4){
  pair[i+2]=255;pair[256+i]=255;src[i+1]=255;
 }
 if(argc>1){std::memset(src,0,sizeof(src));scene.format=97;for(int i=0;i<512;i+=8){src[i+1]=60;src[i+7]=60;}}
 if(c24::tileBytes(97,false)||c24::tileBytes(43,true)||
    c24::split(finalRow,&pre,pair,511)||c24::split(pre,&pre,pair,512))return 1;
 if(!c24::split(scene,(Row*)nullptr,src,argc>1?512:256)||!c24::split(finalRow,&pre,pair,512))return 2;
 if(finalRow.bytes[2]!=255||pre.bytes[0]!=255||pre.bytes[2])return 3;
 p.present=1;ldgf_c19::emit(stdout,&p,0);p.present=-1;
 scene.ready=finalRow.ready=pre.ready=1;
 ldgf_c19::emit(stdout,&p,1);p.present=1;
 for(int n=0;n<2;++n){
  ldgf_c19::emit(stdout,&p,0);ldgf_c19::emit(stdout,&p,1);ldgf_c19::emit(stdout,&p,2,&pre);
 }
}
