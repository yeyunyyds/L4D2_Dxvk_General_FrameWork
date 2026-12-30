// SPDX-License-Identifier: MIT
#pragma once
#include "c46_capture.h"
#include "../core/cadence.h"
#include "c48_evidence.h"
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
 c48::Tail tail{};
 ldgf::core::Cadence cadence{};
 unsigned exercise=0;
 bool measuring() const noexcept{return c48::enabled&&colorWindow>=1&&colorWindow<=4&&exercise==0;}
 bool capture(unsigned copies,std::uint64_t serial) const noexcept {
  if(!c48::enabled)return c46::capture(colorWindow,copies,serial);
  if(measuring()||colorWindow>4)return c46::full(colorWindow);
  return serial<192||(copies<32&&c46::burst(serial));
 }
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
  if(phase==0){if(warm>=160){next();if(c48::enabled)exercise=512;}return;}
  if(c48::enabled){
   if(!valid){++tail.invalid;cadence.gap();}
   else {
    cadence.add(unsigned(delta));
    tail.samples[tail.n++]=unsigned(delta);
    if(tail.n==tail.N){
     auto r=tail.summarize();
     ++tail.block;
     if(log)std::fprintf(log,"LDGF_C48_TAIL generation=%u block=%u host_intervals=%u invalid=%u low1_fps=%.2f low01_fps=%.2f p95_us=%u p99_us=%u p999_us=%u peak_us=%u generated_present=0\n",
      generation,tail.block,tail.N,tail.invalid,r.low1,r.low01,r.p95,r.p99,r.p999,r.maxUs);
     if(log)std::fprintf(log,"LDGF_C51_HOST_JITTER generation=%u block=%u edges=%u mean_delta_us=%llu peak_delta_us=%u up1ms=%u down1ms=%u reversals=%u longest_alternating=%u displayed=0\n",
      generation,tail.block,cadence.edges,static_cast<unsigned long long>(cadence.edges?cadence.variation/cadence.edges:0),
      cadence.peak,cadence.up,cadence.down,cadence.turns,cadence.longest);
     cadence={};tail.n=tail.invalid=0;
    }
   }
   // Drain bounded HUD sampling before starting the 32-frame settle period.
   if(exercise){if(valid)--exercise;return;}
  }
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
  if(measuring()&&log)std::fprintf(log,"LDGF_C48_ABBA generation=%u window=%u samples=%u capture=%u bypass=%u lost=%u clean_counts=%u\n",
   generation,colorWindow,N,colors,omitted,lost,unsigned(!lost&&(c46::full(colorWindow)?(colors==N&&!omitted):(!colors&&omitted==N))));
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
