// SPDX-License-Identifier: MIT
#pragma once
#include "c46_capture.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
namespace c43 {
inline bool enabled=false,bounded44=false;

inline std::int64_t now() noexcept {
 return std::chrono::duration_cast<std::chrono::microseconds>(
  std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Pace {
 static constexpr unsigned N=384;
 unsigned colorWindow=0,colors=0,omitted=0;
 unsigned phase=0,warm=0,n=0,skip=0,created=0,completed=0,inputs=0;
 unsigned lost=0,spikes=0,run=0,longest=0,adjacent=0,previous=0;
 unsigned dt[N]{},span[N]{};
 std::int64_t last=0,begin=0;
 bool active=false,finished44=false;
 std::int64_t after44=0;
 unsigned peak=0,outer=0,beforeToAfter=0,afterWork=0,prior=0,following=0;
 bool follow=false;
 bool allow()const noexcept{return !enabled||(bounded44?(!finished44&&phase==0):(phase==0||phase==1||phase==4));}
 void source() noexcept {
  active=true;
  if(phase==0&&warm<160)++warm;
  ++inputs;
 }
 void next() noexcept {
  if(c46::enabled&&colorWindow<5)++colorWindow;
  colors=omitted=0;
  if(bounded44)phase=5;else if(phase<5)++phase;
  peak=outer=beforeToAfter=afterWork=prior=following=0;follow=false;
  skip=32;n=lost=spikes=run=longest=adjacent=previous=0;
  created=completed=inputs=0;
 }
 void finish(std::int64_t end,bool ok,unsigned generation,FILE* log) noexcept {
  if(!active)return;
  const auto delta=end-last,elapsed=end-begin;
  const bool valid=ok&&begin>0&&last>0&&delta>0&&elapsed>=0&&delta<=4294967295LL&&elapsed<=4294967295LL;
  const auto start=begin,prevEnd=last;
  last=ok?end:0;begin=0;
  if(phase==0){if(warm>=160)next();return;}
  if(!valid){++lost;run=previous=0;return;}
  if(skip){if(!--skip)colors=omitted=created=completed=inputs=0;return;}
  const auto us=unsigned(delta);
  if(bounded44){
   if(follow){following=us;follow=false;}
   if(us>peak&&start>=prevEnd&&after44>=start&&end>=after44){
    peak=us;outer=unsigned(start-prevEnd);beforeToAfter=unsigned(after44-start);
    afterWork=unsigned(end-after44);prior=previous;following=0;follow=true;
   }
  }
  dt[n]=us;span[n]=unsigned(elapsed);
  if(previous&&(us>previous?us-previous:previous-us)>=2000)++adjacent;
  previous=us;
  if(us>=10000){++spikes;++run;if(run>longest)longest=run;}else run=0;
  if(++n<N)return;
  if(c46::enabled&&log)std::fprintf(log,"LDGF_C46_COLOR window=%u full=%u captured=%u bypassed=%u samples=%u\n",colorWindow,unsigned(c46::full(colorWindow)),colors,omitted,N);
  if(bounded44&&log)std::fprintf(log,"LDGF_C44_PEAK total_us=%u outside_us=%u before_to_after_us=%u after_work_us=%u prior_us=%u next_us=%u\n",peak,outer,beforeToAfter,afterWork,prior,following);
  std::sort(dt,dt+N);std::sort(span,span+N);
  double sum=0,tail=0;
  for(unsigned i=0;i<N;++i){sum+=dt[i];if(i>=N-4)tail+=dt[i];}
  if(log)std::fprintf(log,"LDGF_C43_PACE generation=%u phase=%u clone_path=%u samples=%u invalid=%u sources=%u queued=%u detached=%u host_fps=%.2f low4_fps=%.2f p50_us=%u p95_us=%u p99_us=%u max_us=%u present_span_p99_us=%u jump2ms=%u over10ms=%u streak=%u generated_present=0\n",
    generation,phase,unsigned(allow()),N,lost,inputs,created,completed,1e6*N/sum,4e6/tail,
    dt[N/2-1],dt[(95*N+99)/100-1],dt[(99*N+99)/100-1],dt[N-1],span[(99*N+99)/100-1],adjacent,spikes,longest);
  next();
 }
};
}
