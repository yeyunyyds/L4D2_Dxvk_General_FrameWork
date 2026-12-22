// SPDX-License-Identifier: MIT
#pragma once
#include "c24_layout.h"

namespace ldgf_c19 {
template<class Page> inline void emit(FILE* out,Page* p,unsigned index,decltype(&p->rows[0]) extra=nullptr){
 if(!out||!p||index>2||(index==2&&!extra)||p->present!=1)return;
 const auto& r=index==2?*extra:p->rows[index];
 if(r.ready!=1||!r.completeUid||r.width<8||r.height<8)return;
 const auto bytes=c24::tileBytes(r.format,index==0);
 if(!bytes||!p->serial||!p->stageUid||p->presentUid<=p->stageUid)return;
 static std::atomic<unsigned> written{0};
 if(written.fetch_or(1u<<index)&(1u<<index))return;
 char hex[1025]{};
 constexpr char digits[]="0123456789abcdef";
 for(unsigned i=0;i<bytes;++i){
  hex[2*i]=digits[r.bytes[i]>>4];hex[2*i+1]=digits[r.bytes[i]&15];
 }
 std::fprintf(out,"LDGF_C24_TILE launch=%s row=%u device=%u generation=%u epoch=%u serial=%llu stage_uid=%u present_uid=%u complete_uid=%u extent=%ux%u format=%u rect=%u,%u,8,8 viewport_known=%u viewport=%u,%u,%u,%u world_verified=0 ui_verified=0 hex=%s\n",
  ldgf_c18::launch,index,p->device,p->generation,p->epoch,static_cast<unsigned long long>(p->serial),p->stageUid,p->presentUid,r.completeUid,r.width,r.height,r.format,(r.width-8)/2,(r.height-8)/2,r.viewportKnown,r.vx,r.vy,r.vw,r.vh,hex);
 std::fflush(out);
}
}
