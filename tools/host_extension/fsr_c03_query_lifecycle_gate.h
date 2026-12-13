// SPDX-License-Identifier: MIT
#pragma once
// Bounded, thread-safe ORIGINAL D3D9 query lifecycle evidence.
// Observes successful public IDirect3DDevice9::CreateQuery and
// IDirect3DQuery9::Issue calls. No query is created or issued by us.
// Unknown/reused-in-flight queries and failed Issue remain permanently
// unsafe for shadow Draws until a new Device generation.
#include <array>
#include <cstdint>
#include <mutex>
#include <utility>
namespace ldgf_c03_query {
inline constexpr std::uint32_t MaxQueries=256;
inline constexpr std::uint32_t IssueBegin=2u,IssueEnd=1u;
enum class Refusal:std::uint8_t {
 None,NotInstalled,ActiveQuery,UnknownQuery,InvalidIssue,
 FailedIssue,OpenQueryReused,RegistryOverflow,ImplementationMismatch
};
struct Report{
 std::uint32_t created=0,issued=0,began=0,ended=0,open=0;
 Refusal refusal=Refusal::NotInstalled;
 bool installed=false,poisoned=false,queryIdleCertified=false;
};
class Tracker{
 struct Slot{
  void* identity=nullptr;
  std::uint32_t type=0;
  bool open=false;
 };
 // Recursive because a native D3D9 Draw can synchronously reenter its
 // own COM method hooks on the SAME thread. Query Issue and all observed
 // Draw/mutator calls share this exact ordering gate.
 mutable std::recursive_mutex lock_;
 std::array<Slot,MaxQueries> slots_{};
 std::uint32_t created_=0,issued_=0,began_=0,ended_=0,open_=0;
 Refusal error_=Refusal::None;
 bool installed_=false,poisoned_=false;
 void poisonUnsafe(Refusal why)noexcept{
  poisoned_=true;
  if(error_==Refusal::None)error_=why;
 }
public:
 Tracker()=default;
 Tracker(const Tracker&)=delete;
 Tracker& operator=(const Tracker&)=delete;
 using Operation=std::unique_lock<std::recursive_mutex>;
 // Native ORIGINAL calls (Draw, SetRT, Clear, Query Issue/Create) hold
 // this lock through their actual D3D9 trampoline, not just bookkeeping.
 // Thus an original query BEGIN cannot interleave between two private
 // shadow Draws. This affects scheduling only in an OPT-IN Host build.
 [[nodiscard]] Operation originalOperation()const{
  return Operation(lock_);
 }
 // Shadow admission is nonblocking; do not begin extra GPU Draws if
 // another native query/mutator already holds the original gate.
 [[nodiscard]] Operation tryShadowOperation()const{
  return Operation(lock_,std::try_to_lock);
 }
 void enable()noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  slots_={};created_=issued_=began_=ended_=open_=0;
  error_=Refusal::None;poisoned_=false;installed_=true;
 }
 void disable()noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  installed_=false;
 }
 void poison(Refusal why)noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  poisonUnsafe(why);
 }
 bool registerQuery(void* identity,std::uint32_t type)noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  if(!installed_||poisoned_)return false;
  if(!identity){poisonUnsafe(Refusal::UnknownQuery);return false;}
  Slot* available=nullptr;
  for(auto& slot:slots_){
   if(slot.identity==identity){
    if(slot.open){
     poisonUnsafe(Refusal::OpenQueryReused);
     return false;
    }
    available=&slot;break;
   }
   if(!available&&!slot.identity)available=&slot;
  }
  // Recycle only an ENDED query: old object might still exist, so a
  // later unregistered Issue will poison the entire source instead
  // of silently treating it as another query's Begin/End.
  if(!available)
   for(auto& slot:slots_)
    if(!slot.open){available=&slot;break;}
  if(!available){poisonUnsafe(Refusal::RegistryOverflow);return false;}
  *available={identity,type,false};
  ++created_;
  return true;
 }
 bool issue(void* identity,std::uint32_t flags,bool succeeded)noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  if(!installed_||poisoned_)return false;
  ++issued_;
  if(!succeeded){poisonUnsafe(Refusal::FailedIssue);return false;}
  if(flags!=IssueBegin&&flags!=IssueEnd){
   poisonUnsafe(Refusal::InvalidIssue);return false;
  }
  Slot* found=nullptr;
  for(auto& slot:slots_)
   if(slot.identity==identity&&identity){found=&slot;break;}
  if(!found){poisonUnsafe(Refusal::UnknownQuery);return false;}
  if(flags==IssueBegin){
   if(found->open){
    poisonUnsafe(Refusal::OpenQueryReused);return false;
   }
   found->open=true;++open_;++began_;
  }else{
   if(found->open){found->open=false;--open_;}
   ++ended_; // EVENT and TIMESTAMP have END without BEGIN.
  }
  return true;
 }
 bool safeForShadow()const noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  return installed_&&!poisoned_&&open_==0;
 }
 Report report()const noexcept{
  const std::lock_guard<std::recursive_mutex> lock(lock_);
  Report r{};
  r.created=created_;r.issued=issued_;r.began=began_;
  r.ended=ended_;r.open=open_;
  r.installed=installed_;r.poisoned=poisoned_;
  r.refusal=(!installed_)?Refusal::NotInstalled:
    poisoned_?error_:
    open_?Refusal::ActiveQuery:Refusal::None;
  // We track only queries created through the hooked device.
  // Already-existing queries and native Vulkan queries are unknown.
  r.queryIdleCertified=false;
  return r;
 }
};
} // namespace ldgf_c03_query
