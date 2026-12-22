// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c25 {
constexpr unsigned count=9, stride=512, bytes=count*stride;
constexpr unsigned xy[count][2]={{50,50},{25,50},{75,50},{50,25},{50,75},{10,92},{38,92},{67,92},{93,92}};
constexpr unsigned origin(unsigned size,unsigned i,unsigned axis){
 return size*xy[i][axis]/100-4;
}
constexpr bool sample(std::uint64_t serial){
 return serial&&(serial<=8||serial%128<2);
}
struct Diff {std::uint64_t mask=0;unsigned changed=0,peak=0,sum=0;};
inline Diff compare(const unsigned char* finalRow,const unsigned char* pre){
 Diff d;
 for(unsigned i=0;i<64;++i){
  unsigned peak=0;
  for(unsigned j=0;j<3;++j){
   const int delta=int(finalRow[4*i+j])-int(pre[4*i+j]);
   const auto v=unsigned(delta<0?-delta:delta);
   d.sum+=v;if(v>peak)peak=v;
  }
  if(peak){++d.changed;d.mask|=std::uint64_t(1)<<i;}
  if(peak>d.peak)d.peak=peak;
 }
 return d;
}
}

// C26 diagnostic only. A local pattern cannot authorize a HUD or a Present.
namespace c26 {
inline const char* classify(const c25::Diff (&d)[9]){
 bool all=true, any=false;
 for(auto& v:d){all &= v.changed==64; any |= v.changed!=0;}
 if(all)return "wide";
 for(unsigned i=1;i<=4;++i)if(d[i].changed)return "uncertain";
 return any?"local":"empty";
}
struct Frame {
 std::uint64_t device,generation,epoch,width,height;
 std::uint64_t serial;
 unsigned char data[c25::bytes];
};
struct Counts {unsigned weak=0,rejected=0,compatible=0;};
// Fixed foreground model in stored RGB code space. Allow two codes of
// rounding per observation. Intersect all channel constraints on t=1-alpha.
// Feasibility is necessary only, without assuming a known foreground.
inline Counts check(const unsigned char* a,const unsigned char* b){
 Counts n;
 for(unsigned k=0;k<c25::count;++k)for(unsigned p=0;p<64;++p){
  double lo=0,hi=1;
  bool changed=false,contrast=false;
  auto limit=[&](int x,int y){ // x*t <= y
   if(x>0){double v=double(y)/x;if(v<hi)hi=v;}
   else if(x<0){double v=double(y)/x;if(v>lo)lo=v;}
   else if(y<0)hi=-1;
  };
  for(unsigned j=0;j<3;++j){
   unsigned i=k*c25::stride+4*p+j;
   int x=a[i+256],y=a[i],u=b[i+256],v=b[i];
   changed |= x!=y||u!=v;
   contrast |= x-u>=16||u-x>=16;
   limit(x-u,y-v+4);limit(u-x,v-y+4);
   limit(x,y+2);limit(255-x,257-y);
   limit(u,v+2);limit(255-u,257-v);
  }
  if(!changed)continue;
  if(lo>hi)++n.rejected;
  else if(!contrast)++n.weak;
  else ++n.compatible;
 }
 return n;
}
inline bool adjacent(const Frame& a,const Frame& b){
 return a.serial && b.serial && a.serial+1==b.serial && a.device==b.device &&
 a.generation==b.generation && a.epoch==b.epoch && a.width==b.width && a.height==b.height;
}
}
