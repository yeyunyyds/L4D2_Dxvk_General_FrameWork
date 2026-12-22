// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <atomic>
#include <d3d9.h>
#include "../../host_extension/c16_mailbox.h"
namespace ldgf_c18 { const char launch[]="fixture"; }
#include "../../host_extension/c19_tile.h"
#include "../../host_extension/c25_regions.h"
int main(int argc,char**){
 c25::Diff rows[9]{};
 auto is=[&](const char* v){return std::strcmp(c26::classify(rows),v)==0;};
 if(!is("empty"))return 40;
 rows[0].changed=16;if(!is("local"))return 41;
 rows[1].changed=1;if(!is("uncertain"))return 42;
 for(auto& row:rows)row.changed=64;
 if(!is("wide"))return 43;
 c26::Frame a{},b{};a.serial=1;b.serial=2;
 if(!c26::adjacent(a,b))return 44;
 b.generation++;if(c26::adjacent(a,b))return 45;
 b.generation--;b.serial++;if(c26::adjacent(a,b))return 46;
 a.data[0]=b.data[0]=50;
 if(c26::check(a.data,b.data).weak!=1)return 47;
 b.data[256]=100;b.data[0]=100;
 if(c26::check(a.data,b.data).compatible!=1)return 48;
 b.data[1]=100;
 if(c26::check(a.data,b.data).rejected!=1)return 49;
 unsigned char blocks[c25::bytes]{};
 for(unsigned dim:{64u,1919u,1920u,4096u}){
  for(unsigned i=0;i<c25::count;++i)for(unsigned axis=0;axis<2;++axis)
   if(c25::origin(dim,i,axis)>dim-8)return 10;
  if(c25::origin(dim,0,0)!=(dim-8)/2)return 11;
 }
 for(unsigned i=0;i<64;++i){
  blocks[4*i+3]=255;
  if(i%8>=2&&i%8<6&&i/8>=2&&i/8<6)blocks[4*i+1]=24;
 }
 auto diff=c25::compare(blocks,blocks+256);
 if(diff.mask!=0x00003c3c3c3c0000ULL||diff.changed!=16||diff.peak!=24||diff.sum!=384)return 12;
 for(unsigned i=1;i<c25::count;++i){
  auto* p=blocks+c25::stride*i;
  if(c25::compare(p,p+256).changed)return 13;
  p[256+252]=255;
  if(c25::compare(p,p+256).mask!=(1ULL<<63))return 14;
 }
 if(c25::sample(0)||!c25::sample(2)||c25::sample(9)||!c25::sample(128)||!c25::sample(129)||c25::sample(130))return 15;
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
