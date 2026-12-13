// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_f7_continuous_source.h"
#include <cassert>
#include <cstdint>
#include <limits>
using namespace ldgf_bridge;
using ldgf_f7_continuous::Gate;
using ldgf_f7_continuous::Result;
static F7StageWitness stage(std::uint64_t serial=1u){
 F7StageWitness x{};x.epoch=9;x.serial=serial;
 x.thread=44;x.width=1920;x.height=1080;return x;
}
static F7PreHudWitness alpha(std::uint64_t serial=1u){
 F7PreHudWitness x{};x.epoch=9;x.serial=serial;
 x.thread=44;x.width=1920;x.height=1080;
 x.format=F7BGRA8;x.drawKind=2;return x;
}
int main(){
 static_assert(sizeof(F7PreHudWitness)==40);
 static_assert(f7DisplayColor(F7BGRA8)&&f7DisplayColor(F7BGRX8));
 static_assert(f7DisplayColor(F7ABGR8)&&f7DisplayColor(F7RGB10A2));
 static_assert(!f7DisplayColor(0)&&!f7DisplayColor(113)); // HDR16F != display
 {F7PreHudWitness r{},v=alpha();
  assert(f7PreHud(&v,sizeof(v),r));
  assert(!f7PreHud(nullptr,sizeof(v),r));
  assert(!f7PreHud(&v,sizeof(v)-1,r));
  v.format=113;assert(!f7PreHud(&v,sizeof(v),r));
  v=alpha();v.drawKind=5;assert(!f7PreHud(&v,sizeof(v),r));
  v=alpha();v.flags=0;assert(!f7PreHud(&v,sizeof(v),r));
 }
 {Gate g;assert(g.reset(3));auto f=stage();auto a=alpha();
  std::uint32_t stageUid=0;
  assert(!g.preHudCandidate(3,11,a,&stageUid));
  assert(g.offer(3,10,f)==Result::Accepted);
  auto altered=a;altered.serial=2;
  assert(!g.preHudCandidate(3,11,altered,&stageUid));
  altered=a;altered.thread=45;
  assert(!g.preHudCandidate(3,11,altered,&stageUid));
  altered=a;altered.width=1280;
  assert(!g.preHudCandidate(3,11,altered,&stageUid));
  assert(!g.preHudCandidate(3,10,a,&stageUid));
  assert(g.preHudCandidate(3,14,a,&stageUid)&&stageUid==10);
  assert(!g.preHudCandidate(3,15,a,&stageUid)); // first only
  assert(g.before(3,20));
  assert(!g.preHudCandidate(3,21,a,&stageUid)); // too late
  const auto done=g.after(3,20,true,1000000000ull);
  assert(done.preHudCandidate&&done.preHudCandidateUid==14);
  assert(done.serial==1&&done.stageUid==10);
  ldgf_f7_continuous::Receipt owned{};
  assert(g.acquire(done.slot,owned)&&g.retire(done.slot,3,1));
  assert(g.offer(3,30,stage(2))==Result::Accepted);
  assert(g.before(3,31));
  assert(!g.preHudCandidate(3,32,alpha(2),&stageUid));
  const auto next=g.after(3,31,true,1016667000ull);
  assert(!next.preHudCandidate&&!next.preHudCandidateUid);
  assert(g.acquire(next.slot,owned)&&g.retire(next.slot,3,2));
 }
 // Bad Present, source history interruption and generation transitions
 // must never carry a previous candidate into a new frame.
 {Gate g;assert(g.reset(4));std::uint32_t uid=0;
  assert(g.offer(4,10,stage())==Result::Accepted);
  assert(g.preHudCandidate(4,11,alpha(),&uid)&&uid==10);
  assert(g.before(4,12));
  const auto fail=g.after(4,12,false,1000000000ull);
  assert(fail.result==Result::BadPresent);
  assert(g.offer(4,20,stage(2))==Result::Accepted);
  assert(g.before(4,21));
  const auto good=g.after(4,21,true,1016667000ull);
  assert(!good.preHudCandidate);
  ldgf_f7_continuous::Receipt owned{};
  assert(g.acquire(good.slot,owned)&&g.retire(good.slot,4,2));
  assert(g.reset(5));
  assert(!g.preHudCandidate(5,22,alpha(),&uid));
 }
 // Serial-continuous HUD candidates can survive 16,384 without growing
 // Host memory, while every source and Present UID is freshly validated.
 {Gate g;assert(g.reset(3));
  constexpr std::uint64_t N=uint64_t(F7ContinuousCap)+5;
  for(std::uint64_t i=1;i<=N;++i){
   const std::uint32_t base=std::uint32_t(i*4);
   assert(g.offer(3,base,stage(i))==Result::Accepted);
   std::uint32_t exact=0;
   assert(g.preHudCandidate(3,base+1,alpha(i),&exact)&&exact==base);
   assert(g.before(3,base+2));
   const auto result=g.after(3,base+2,true,1000000000ull+i*16667000ull);
   assert(result.preHudCandidate&&result.preHudCandidateUid==base+1);
   ldgf_f7_continuous::Receipt lease{};
   assert(g.acquire(result.slot,lease)&&g.retire(result.slot,3,i));
   assert(g.liveSlots()==0);
  }
 }
 return 0;
}
