// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_continuous_source.h"
#if defined(NDEBUG)
#undef NDEBUG // Make Windows Release test assertions executable.
#endif
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
using namespace ldgf_f7_continuous;
static ldgf_bridge::F7StageWitness stage(uint64_t serial,uint32_t epoch=7){
 ldgf_bridge::F7StageWitness f{};
 f.epoch=epoch;f.serial=serial;f.thread=90;f.width=1920;f.height=1080;
 return f;
}
static Receipt paired(Gate& g,uint64_t serial,uint64_t nanos,
                      bool succeeded=true,uint32_t epoch=7){
 assert(g.offer(3,uint32_t(serial*10),stage(serial,epoch))==Result::Accepted);
 assert(g.before(3,uint32_t(serial*10+1)));
 return g.after(3,uint32_t(serial*10+1),succeeded,nanos);
}
int main(){
 {Gate g;assert(g.reset(3));auto r=paired(g,1,1000000000ull);
  assert(r.result==Result::Warmup&&r.resetHistory&&r.slot==0);
  assert(!r.gpuLease&&!r.worldVerified&&!r.preHudVerified&&!r.generatedPresent);
  Receipt acquired{};assert(g.acquire(0,acquired));
  assert(!g.acquire(0,acquired));
  assert(!g.retire(0,3,99)&&g.retire(0,3,1));
  r=paired(g,2,1016667000ull);
  assert(r.result==Result::Accepted&&!r.resetHistory&&
         std::fabs(r.presentIntervalMs-16.667f)<.001f);
  assert(g.acquire(r.slot,acquired)&&g.retire(r.slot,3,2));
  r=paired(g,4,1049999000ull);
  assert(r.result==Result::Warmup&&r.resetHistory);
  assert(g.acquire(r.slot,acquired)&&g.retire(r.slot,3,4));
  r=paired(g,5,1066666000ull);
  assert(r.result==Result::Accepted);
  assert(g.acquire(r.slot,acquired)&&g.retire(r.slot,3,5));
  auto c=g.counts();
  assert(c.accepted==4&&c.gapResets>=2&&c.released==4);
 }
 {Gate g;assert(g.reset(3));
  for(uint64_t i=1;i<=3;++i){
   auto r=paired(g,i,1000000000ull+16666000ull*i);
   assert(r.slot==i-1);
  }
  assert(g.liveSlots()==3);
  auto overflow=paired(g,4,1070000000ull);
  assert(overflow.result==Result::Backpressure);
  assert(!g.reset(4));
  Receipt held{};
  for(uint32_t i=0;i<3;++i){
   assert(g.acquire(i,held));
   assert(g.retire(i,3,uint64_t(i+1)));
  }
  assert(g.liveSlots()==0);
  // Backpressure invalidates interpolation history. The next valid
  // source is warmup even when the serial is otherwise contiguous.
  auto recovered=paired(g,5,1083333000ull);
  assert(recovered.result==Result::Warmup&&recovered.resetHistory);
  assert(g.acquire(recovered.slot,held)&&g.retire(recovered.slot,3,5));
  assert(g.reset(4));
  assert(g.offer(4,70,stage(1,8))==Result::Accepted);
 }
 {Gate g;assert(g.reset(3));
  assert(g.offer(3,10,stage(1))==Result::Accepted);
  assert(g.offer(3,11,stage(2))==Result::Duplicate);
  assert(!g.before(3,10)); // same UID is never a Present
  assert(g.offer(3,13,stage(2))==Result::Accepted);
  assert(g.before(3,14));
  auto refused=g.after(3,14,false,1000000000ull);
  assert(refused.result==Result::BadPresent);
  auto good=paired(g,3,1033333000ull);
  assert(good.result==Result::Warmup);
  Receipt x{};assert(g.acquire(good.slot,x));
  assert(g.retire(good.slot,3,3));
  assert(g.offer(3,40,stage(3))==Result::OutOfOrder);
  assert(g.offer(3,41,stage(1,9))==Result::Accepted);
  assert(g.before(3,42));
  auto swapped=g.after(3,43,true,1083333000ull);
  assert(swapped.result==Result::BadPresent);
 }
 {Gate g;assert(g.reset(3));
  assert(g.offer(3,10,stage(1))==Result::Accepted);
  assert(g.before(3,11));
  auto r=g.after(3,11,true,1000000000ull);
  Receipt x{};assert(g.acquire(r.slot,x)&&g.retire(r.slot,3,1));
  r=paired(g,2,1400000000ull);
  assert(r.result==Result::GapReset);
  assert(g.acquire(r.slot,x)&&g.retire(r.slot,3,2));
  assert(g.offer(3,30,stage(3))==Result::Accepted);
  assert(g.before(3,31));
  r=g.after(3,31,true,1416667000ull);
  assert(r.result==Result::Accepted);
  assert(g.acquire(r.slot,x)&&g.retire(r.slot,3,3));
  g.stop();
  assert(g.offer(3,50,stage(5))==Result::Stopped);
 }
 // A continuous session MUST NOT silently stop on historical 16K,
 // nor may its in-memory source ledger expand beyond three receipts.
 {Gate g;assert(g.reset(3));
  constexpr uint64_t Count=uint64_t(ldgf_bridge::F7ContinuousCap)*4u+17u;
  for(uint64_t i=1;i<=Count;++i){
   const auto r=paired(g,i,1000000000ull+16667000ull*i);
   assert(r.slot<Slots);
   if(i==1)assert(r.result==Result::Warmup);
   else assert(r.result==Result::Accepted&&!r.resetHistory);
   Receipt entry{};
   assert(g.acquire(r.slot,entry));
   assert(entry.serial==i&&entry.sourceThread==90);
   assert(!entry.worldVerified&&!entry.preHudVerified&&!entry.gpuLease);
   assert(g.retire(r.slot,3,i));
   assert(g.liveSlots()==0);
  }
  const auto counts=g.counts();
  assert(counts.offered==Count&&counts.accepted==Count&&
         counts.released==Count&&counts.backpressure==0);
  // Still working AFTER checkpoint * 4. Strict replay protection remains.
  assert(g.offer(3,uint32_t(Count*10+2),stage(Count))==Result::OutOfOrder);
  assert(g.offer(3,uint32_t((Count+1)*10),stage(Count+1))==Result::Accepted);
  assert(g.before(3,uint32_t((Count+1)*10+1)));
  const auto r=g.after(3,uint32_t((Count+1)*10+1),true,
                       1000000000ull+16667000ull*(Count+1));
  assert(r.result==Result::Accepted);
  Receipt entry{};assert(g.acquire(r.slot,entry));
  assert(g.retire(r.slot,3,Count+1));
  assert(g.liveSlots()==0);
 }
 std::puts("LDGF_F7_CONTINUOUS_SOURCE_PASS consecutive=1 source_gap_history_reset=1 present_failure=1 backpressure_slots=3 stale_rejected=1 reset_safe=1 metadata_only=1 beyond_16k=1 fixed_slots=3");
}
