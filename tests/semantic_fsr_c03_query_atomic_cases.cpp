// SPDX-License-Identifier: MIT
// Deterministic inter-thread host query ordering: held ORIGINAL Issue
// excludes extra shadow admission; a held shadow permit excludes a
// simultaneous ORIGINAL Query::Issue until the entire draw triple ends.
// This does not claim texture feedback or native GPU queue ordering.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_query_lifecycle_gate.h"
#include <atomic>
#include <cassert>
#include <thread>
#include <cstdint>
using namespace ldgf_c03_query;
static void* id(std::uintptr_t x){return reinterpret_cast<void*>(x);}
int main(){
 Tracker t;t.enable();
 assert(t.registerQuery(id(0x1000),9));
 auto original=t.originalOperation();
 assert(t.safeForShadow()); // recursive introspection on same thread
 std::atomic<bool> checked{false},admitted{true};
 std::thread probe([&](){
  auto permit=t.tryShadowOperation();
  admitted.store(permit.owns_lock(),std::memory_order_release);
  checked.store(true,std::memory_order_release);
 });
 probe.join();
 assert(checked&&(!admitted)); // concurrent ORIGINAL driver call owns gate
 original.unlock();
 auto shadow=t.tryShadowOperation();
 assert(shadow.owns_lock());
 auto nested=t.originalOperation();
 assert(nested.owns_lock()); // recursive COM callbacks are safe
 nested.unlock();
 std::atomic<bool> entered{false},finished{false};
 std::thread concurrentIssue([&](){
  entered.store(true,std::memory_order_release);
  auto hold=t.originalOperation(); // waits for 3-draw compound
  const bool result=t.issue(id(0x1000),IssueBegin,true);
  assert(result);
  finished.store(true,std::memory_order_release);
 });
 while(!entered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!finished.load(std::memory_order_acquire));
 assert(t.safeForShadow()); // no interleaved BEGIN inside shadow
 shadow.unlock();concurrentIssue.join();
 assert(finished.load(std::memory_order_acquire));
 assert(!t.safeForShadow()); // now the real query is active
 assert(t.issue(id(0x1000),IssueEnd,true));
 assert(t.safeForShadow());
 auto anotherShadow=t.tryShadowOperation();
 assert(anotherShadow.owns_lock());
 anotherShadow.unlock();
 // Unknown query is always refused even if it was not open at entry.
 assert(!t.issue(id(0x2000),IssueBegin,true));
 assert(!t.safeForShadow());
 return 0;
}
