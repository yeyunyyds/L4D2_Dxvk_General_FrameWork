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
 enum class Phase:unsigned { Empty, Ready, Recording, Pending, Resolving, Complete, Quarantine };
 std::atomic<Phase> phase{Phase::Empty};
 OutputKey key{};
 uint64_t token{};
public:
 // Serialized producer. No republish until prior registration drains.
 bool publish(OutputKey k)noexcept{
  if(!k.matches(k)||phase.load()!=Phase::Empty)return false;
  key=k;phase.store(Phase::Ready);return true;
 }
 bool claim(OutputKey k,uint64_t t)noexcept{
  auto expected=Phase::Ready;
  if(!t||!phase.compare_exchange_strong(expected,Phase::Recording))return false;
  if(!key.matches(k)){phase.store(Phase::Ready);return false;}
  token=t;phase.store(Phase::Pending);return true;
 }
 // Called with the retirement of this registration. Other token callbacks
 // can overlap. The per-slot token never changes until full detach.
 bool retire(uint64_t t,bool done)noexcept{
  auto expected=Phase::Pending;
  if(!t||phase.load()!=expected||token!=t||
     !phase.compare_exchange_strong(expected,Phase::Resolving))return false;
  phase.store(done?Phase::Complete:Phase::Quarantine);return true;
 }
 bool completed()const noexcept{return phase.load()==Phase::Complete;}
 bool quarantined()const noexcept{return phase.load()==Phase::Quarantine;}
 // Only after provider detach and thread drain. A skipped read has no commands.
 bool recycleAfterDrain()noexcept{
  auto p=phase.load();
  if(p!=Phase::Complete&&p!=Phase::Ready)return false;
  phase.store(Phase::Empty);return true;
 }
};
}
