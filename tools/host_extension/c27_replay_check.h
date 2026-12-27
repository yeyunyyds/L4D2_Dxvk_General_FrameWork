// SPDX-License-Identifier: MIT
#pragma once
#include "c24_layout.h"
#include "c25_regions.h"
namespace c27_replay {
// Encoded RGB source-over consistency test, not UI provenance.
// Snapshot stores second surface first, first surface at preOffset.
static_assert(c24::preOffset==64*4 && c25::stride==2*c24::preOffset);
struct Tiles { unsigned char data[c25::bytes]{}; };
struct Overlay { unsigned char rgba[c25::count*64*4]{}; };
struct Result {
 unsigned partial=0,opaque=0;
 unsigned changed=0,explained=0,invalid=0,mismatch=0,peak=0;
};
inline unsigned distance(int a,int b){return unsigned(a>b?a-b:b-a);}
inline Result check(const Tiles& replay,const Tiles& scene,Overlay* candidate=nullptr) noexcept {
 if(candidate)*candidate={};
 Result r{};
 for(unsigned tile=0;tile<c25::count;++tile)for(unsigned i=0;i<64;++i){
  const auto offset=tile*c25::stride+4*i;
  const auto* white=replay.data+offset;
  const auto* black=white+c24::preOffset;
  const auto* finalColor=scene.data+offset;
  const auto* pre=finalColor+c24::preOffset;
  int lo=255,hi=-255,total=0;
  bool changed=false;
  for(unsigned c=0;c<3;++c){
   const int delta=int(white[c])-black[c];
   if(delta<lo)lo=delta;
   if(delta>hi)hi=delta;
   total+=delta;
   changed|=distance(finalColor[c],pre[c])>2;
  }
  r.changed+=changed;
  if(lo<0||hi-lo>2){++r.invalid;continue;}
  const int transmission=(total+1)/3;
  unsigned peak=0;
  for(unsigned c=0;c<3;++c){
   const int predicted=black[c]+(transmission*pre[c]+127)/255;
   const auto error=distance(predicted,finalColor[c]);
   if(error>peak)peak=error;
  }
  if(peak>r.peak)r.peak=peak;
  if(peak>3)++r.mismatch;
  else {
   if(changed&&transmission<253)++r.explained;
   const int alpha=255-transmission;
   if(alpha==255)++r.opaque;
   else if(alpha>0)++r.partial;
   if(candidate){
    auto* q=candidate->rgba+4*(tile*64+i);
    for(unsigned c=0;c<3;++c)q[c]=black[c];
    q[3]=static_cast<unsigned char>(alpha);
   }
  }
 }
 if(candidate&&(r.invalid||r.mismatch||!r.explained))*candidate={};
 return r;
}
}
