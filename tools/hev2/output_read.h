// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <cstdint>
namespace ldgf::hev2 {
// One owner per slot. Publish only after its GPU producer completion. The
// immutable worker RT and the private source are separate leases. Once copied,
// repeats use the RT; they must never reacquire a recycled private source.
struct OutputKey {
 uint64_t device,generation,render,present,revision;
 bool matches(OutputKey k)const noexcept{
  return device&&generation&&render&&present&&device==k.device&&generation==k.generation&&
         render==k.render&&present==k.present&&revision==k.revision;
 }
};
class OutputRead {
 enum class Phase:unsigned { Empty, Ready, Recording, Pending, Complete, Quarantine };
 std::atomic<Phase> phase{Phase::Empty};
 OutputKey key{};
 std::atomic<uint64_t> token{};
public:
 // Serialized producer. New output keys must be distinct within a registration.
 bool publish(OutputKey k)noexcept{
  if(!k.matches(k)||phase.load()!=Phase::Empty)return false;
  key=k;phase.store(Phase::Ready);return true;
 }
 bool claim(OutputKey k,uint64_t t)noexcept{
  auto expected=Phase::Ready;
  if(!t||!phase.compare_exchange_strong(expected,Phase::Recording))return false;
  if(!key.matches(k)){phase.store(Phase::Ready);return false;}
  phase.store(Phase::Pending);token.store(t);return true;
 }
 // LdbPassFrameV2 tokens are unique within this live registration.
 // CAS the token itself: an old callback paused across slot reuse must
 // never resolve a later submission just because it is Pending again.
 bool retire(uint64_t t,bool done)noexcept{
  if(!t||!token.compare_exchange_strong(t,0))return false;
  phase.store(done?Phase::Complete:Phase::Quarantine);return true;
 }
 bool completed()const noexcept{return phase.load()==Phase::Complete;}
 bool quarantined()const noexcept{return phase.load()==Phase::Quarantine;}
 // Producer only, after the source's last read. Does not release the
 // callback context, held native frames or any other reader's resources.
 bool recycleCompleted()noexcept{
  auto expected=Phase::Complete;
  return phase.compare_exchange_strong(expected,Phase::Empty);
 }
 // Only after provider detach and thread drain. A skipped read has no commands.
 bool recycleAfterDrain()noexcept{
  auto p=phase.load();
  if(p!=Phase::Complete&&p!=Phase::Ready)return false;
  phase.store(Phase::Empty);return true;
 }
};
}
