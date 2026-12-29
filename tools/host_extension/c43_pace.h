// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
namespace c43 {
inline bool enabled=false;
inline std::int64_t now() noexcept {
 return std::chrono::duration_cast<std::chrono::microseconds>(
  std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Pace {
 static constexpr unsigned N=384;
 unsigned phase=0,warm=0,n=0,skip=0,created=0,completed=0,inputs=0;
 unsigned lost=0,spikes=0,run=0,longest=0,adjacent=0,previous=0;
 unsigned dt[N]{},span[N]{};
 std::int64_t last=0,begin=0;
 bool active=false;
 bool allow()const noexcept{return !enabled||phase==0||phase==1||phase==4;}
 void source() noexcept {
  active=true;
  if(phase==0&&warm<160)++warm;
  ++inputs;
 }
 void next() noexcept {
  if(phase<5)++phase;
  skip=32;n=lost=spikes=run=longest=adjacent=previous=0;
  created=completed=inputs=0;
 }
 void finish(std::int64_t end,bool ok,unsigned generation,FILE* log) noexcept {
  if(!active)return;
  const auto delta=end-last,elapsed=end-begin;
  const bool valid=ok&&begin>0&&last>0&&delta>0&&elapsed>=0&&delta<=4294967295LL&&elapsed<=4294967295LL;
  last=ok?end:0;begin=0;
  if(phase==0){if(warm>=160)next();return;}
  if(!valid){++lost;run=previous=0;return;}
  if(skip){if(!--skip)created=completed=inputs=0;return;}
  const auto us=unsigned(delta);
  dt[n]=us;span[n]=unsigned(elapsed);
  if(previous&&(us>previous?us-previous:previous-us)>=2000)++adjacent;
  previous=us;
  if(us>=10000){++spikes;++run;if(run>longest)longest=run;}else run=0;
  if(++n<N)return;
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
