// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstdio>
#include "../../integration/host_extension/c50_private.h"
namespace c50 { inline bool enabled=false; }
namespace c49 {
inline bool enabled=false;
struct Flow {
 unsigned attempts=0,pressure=0,retired=0,rescued=0,dropped=0,other=0,queued=0,fenced=0,spikes=0,previous=0;
 unsigned linked=0,unlinked=0;
 unsigned intervals=0,beyond10=0,beyond16=0,over1=0,peak=0;
 unsigned long long totals[5]{},worst[5]{};
 void accumulate(FILE* log,std::int64_t begin,std::int64_t after,std::int64_t end)noexcept{
  const auto delta=end-last;
  if(delta<=0||delta>4294967295LL)return;
  const std::int64_t parts[]{arrival-last,captured-arrival,begin-captured,after-begin,end-after};
  ++intervals;beyond10+=delta>10000;beyond16+=delta>16667;over1+=parts[1]>1000;
  for(unsigned j=0;j<5;++j){
   totals[j]+=parts[j];if(delta>peak)worst[j]=parts[j];
  }
  if(delta>peak)peak=unsigned(delta);
  if(intervals!=256)return;
  std::fprintf(log,"LDGF_C50_COST generation=%u epoch=%u serial=%llu n=256 over10=%u over16=%u capture_over1=%u sum_stage=%llu sum_capture=%llu sum_before=%llu sum_present=%llu sum_after=%llu peak_us=%u peak_stage=%llu peak_capture=%llu peak_before=%llu peak_present=%llu peak_after=%llu\n",
    generation,epoch,serial,beyond10,beyond16,over1,totals[0],totals[1],totals[2],totals[3],totals[4],peak,worst[0],worst[1],worst[2],worst[3],worst[4]);
  intervals=beyond10=beyond16=over1=peak=0;
  for(auto& sum:totals)sum=0;
 }
 unsigned dropQ=0,dropF=0,epoch=0,generation=0,accepted=0;
 unsigned long long serial=0,next=2;
 std::int64_t arrival=0,captured=0,last=0;
 bool reserve(unsigned long long n) noexcept{
  if(c50::enabled){
   if(!c50::sample(n)||attempts>=8||n<next)return false;
   next=n+1;++attempts;return true;
  }
  if(n<next||n>160||attempts>=8)return false;
  next=n+16;++attempts;return true;
 }
 void trace(FILE* log,unsigned gen,unsigned uid,std::int64_t begin,std::int64_t after,std::int64_t end,bool ok)noexcept{
  const bool exact=last&&ok&&gen==generation&&arrival>=last&&captured>=arrival&&begin>=captured&&after>=begin&&end>=after;
  if(c50::enabled&&exact&&epoch&&serial)accumulate(log,begin,after,end);
  if(last&&end-last>=50000){
   ++spikes;
   const bool emit=c50::enabled?(exact?++linked<=64:++unlinked<=4):spikes<=64;
   if(emit)std::fprintf(log,"LDGF_C49_SPIKE generation=%u epoch=%u serial=%llu uid=%u linked=%u total_us=%lld to_stage_us=%lld capture_us=%lld to_before_us=%lld present_us=%lld after_us=%lld\n",
    gen,exact?epoch:0,exact?serial:0,uid,unsigned(exact),static_cast<long long>(end-last),
    exact?static_cast<long long>(arrival-last):-1LL,exact?static_cast<long long>(captured-arrival):-1LL,
    exact?static_cast<long long>(begin-captured):-1LL,exact?static_cast<long long>(after-begin):-1LL,
    exact?static_cast<long long>(end-after):-1LL);
  }
  last=end;arrival=captured=0;
 }
 void report(FILE* log)const noexcept{
  if(c50::enabled)std::fprintf(log,"LDGF_C50_TIMING generation=%u epoch=%u serial=%llu linked=%u unlinked=%u\n",generation,epoch,serial,linked,unlinked);
  std::fprintf(log,"LDGF_C49_FLOW generation=%u epoch=%u serial=%llu attempts=%u full=%u retired=%u rescued=%u dropped=%u other=%u prev_queued=%u prev_fenced=%u drop_queued=%u drop_fenced=%u spikes=%u\n",
   generation,epoch,serial,accepted,pressure,retired,rescued,dropped,other,queued,fenced,dropQ,dropF,spikes);
 }
};
// Fast path is limited to full producer rings, never a cloned or reserved output.
// The caller verifies native queue, complete source receipts and exact slot before retirement.
template<class Item,class Output>
bool matches(const Item& i,const Output& o,unsigned gen,unsigned epoch,unsigned long long nextSerial)noexcept{
 const auto& p=i.sources;
 return i.active&&!i.copying&&!i.wantClone43&&!i.cloneQueuedBeforePresent&&o.slot==i.outputSlot&&
  o.fenceComplete&&o.currentDepth&&o.previousDepth&&o.motion&&
  o.currentSerial==p.current.serial&&o.previousSerial==p.previous.serial&&
  o.currentSerial<nextSerial&&o.previousSerial+1==o.currentSerial&&
  o.generation==gen&&p.previous.generation==gen&&p.current.generation==gen&&
  o.epoch==epoch&&p.previous.sourceEpoch==epoch&&p.current.sourceEpoch==epoch;
}
}
