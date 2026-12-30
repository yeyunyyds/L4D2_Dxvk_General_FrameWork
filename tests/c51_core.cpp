// SPDX-License-Identifier: MIT
#include "../tools/core/frame.h"
#include "../tools/core/cadence.h"
#include "../tools/host_extension/c48_evidence.h"
#include <cassert>
#include <cstdio>
#include <random>
using namespace ldgf::core;
int main(){
 static_assert(select(false,true,required)==Path::Native);
 static_assert(select(true,true,required)==Path::Bypass);
 static_assert(select(true,false,0)==Path::Legacy);
 for(unsigned bit=1;bit<=ExactAcquire;bit<<=1)assert(select(false,true,required^bit)==Path::Bypass);
 Target a{1,2,3,4,5,6,0,800,600};
 Source s{1,2,3,800,600},n=s;++n.serial;assert(n.follows(s));++n.epoch;assert(!n.follows(s));
 Window w;
 assert(w.begin(a)&&!w.begin(a));
 auto b=a;++b.acquire;assert(!w.claim(b));
 auto c=a;++c.swapchain;assert(!w.claim(c));
 c=a;++c.index;assert(!w.claim(c));
 assert(w.claim(a)&&!w.claim(a)&&!w.begin(a));
 assert(w.begin(b));w.quarantine();assert(!w.claim(b));
 Backend provider{Path::Native,&w,[](void*,const Target&,unsigned f)noexcept{return Reader{f,0,true};}};
 assert(!provider.reader(a,0,1,false).advertised&&!provider.reader(a,0,0,true).advertised);
 assert(provider.reader(a,0,1,true).advertised);
 Cadence k;
 for(unsigned i=0;i<10000;++i)k.add(5000+1500*(i%2));
 assert(k.edges==9999&&k.turns==9998&&k.longest==9999&&k.variation==9999*1500);
 k.gap();k.add(20000);assert(k.peak==1500);
 c48::Tail t;std::mt19937 rng(51);
 for(unsigned i=0;i<256;++i){
  auto sorted=t;
  for(unsigned j=0;j<t.N;j++)sorted.samples[j]=t.samples[j]=1+rng()%(i+1);
  std::sort(sorted.samples,sorted.samples+t.N);
  auto r=t.summarize();
  assert(r.p95==sorted.samples[1945]&&r.p99==sorted.samples[2027]&&
         r.p999==sorted.samples[2045]&&r.maxUs==sorted.samples[2047]);
  auto low=[&](int n){double sum=0;for(unsigned j=t.N-n;j<t.N;j++)sum+=sorted.samples[j];return n*1e6/sum;};
  assert(r.low1==low(21)&&r.low01==low(3));
 }
 std::puts("C51_CORE_PASS quantile_blocks=256 alternation=10000 missing_caps=6 synthetic=1");
}
