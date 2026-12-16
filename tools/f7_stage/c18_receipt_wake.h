// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>

namespace ldgf_c18_receipt {
struct Record {
 const char* stage;
 HRESULT hr;
 bool returned;
 std::uint32_t epoch;
 std::uint64_t serial;
 std::uintptr_t query_entry=0;
};

class Slot {
 std::atomic<int> state{0};
 Record value{};
public:
 bool unrecorded() const noexcept { return state.load(std::memory_order_relaxed)==0; }
 bool record(Record incoming) noexcept {
  int empty=0;
  if(!state.compare_exchange_strong(empty,1,std::memory_order_relaxed))return false;
  value=incoming;
  state.store(2,std::memory_order_release);
  return true;
 }
 // Only the diagnostic worker calls pending/emitted. The record is immutable.
 const Record* pending() const noexcept {
  return state.load(std::memory_order_acquire)==2 ? &value : nullptr;
 }
 void emitted() noexcept { state.store(3,std::memory_order_relaxed); }
};

class Wake {
 std::atomic<HANDLE> event{nullptr};
public:
 // One install attempt. The pinned plugin and event both live until process
 // exit; closing here could race a render callback when legacy logging ends.
 void initialize() noexcept {
  event.store(CreateEventW(nullptr,FALSE,FALSE,nullptr),std::memory_order_release);
 }
 void notify() const noexcept {
  if(auto h=event.load(std::memory_order_acquire))SetEvent(h);
 }
 // True if a first receipt could be ready. A notification does not itself
 // advance the separate periodic clock used for statistics and pre-HUD.
 bool waitUntil(ULONGLONG deadline) const noexcept {
  const auto now=GetTickCount64();
  if(now>=deadline)return false;
  const auto remaining=static_cast<DWORD>(deadline-now); // caller: <= five seconds
  if(auto h=event.load(std::memory_order_acquire)) {
   const auto result=WaitForSingleObject(h,remaining);
   if(result==WAIT_OBJECT_0)return true;
   if(result==WAIT_TIMEOUT)return false;
   const auto after=GetTickCount64();
   if(after<deadline)Sleep(static_cast<DWORD>(deadline-after));
  } else {
   Sleep(remaining);
  }
  return false;
 }
};

inline void stage(Slot& first, Slot& failure, const Wake& wake, Record record,
                  bool ok) noexcept {
 const bool newFirst=first.record(record);
 const bool newFailure=!ok&&failure.record(record);
 if(newFirst||newFailure)wake.notify();
}
}
