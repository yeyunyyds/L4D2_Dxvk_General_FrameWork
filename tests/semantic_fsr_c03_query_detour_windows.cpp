// SPDX-License-Identifier: MIT
// Real Win64 MinHook execution of public Device9 CreateQuery (slot 118)
// and public Query9 Issue (slot 6) with synthetic COM vtables.
// No game, Vulkan, reverse engineered object, or real D3D9 device.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_query_lifecycle_hooks.h"
#include <cassert>
#include <array>
#include <atomic>
#include <thread>
using namespace ldgf_c03_query;
namespace {
volatile LONG creates=0,issues=0,otherIssues=0;
__declspec(noinline) HRESULT STDMETHODCALLTYPE issueOriginal(
 IDirect3DQuery9* q,DWORD flags)noexcept{
 (void)q;
 InterlockedIncrement(&issues);
 return flags==IssueBegin||flags==IssueEnd?S_OK:E_INVALIDARG;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE issueOther(
 IDirect3DQuery9* q,DWORD flags)noexcept{
 (void)q;(void)flags;
 InterlockedIncrement(&otherIssues);
 return S_OK;
}
struct FakeQuery{
 void** vtable=nullptr;
 std::array<void*,8> methods{};
 explicit FakeQuery(void* fn){
  methods[6]=fn;vtable=methods.data();
 }
 IDirect3DQuery9* ptr()noexcept{
  return reinterpret_cast<IDirect3DQuery9*>(this);
 }
};
FakeQuery occlusion(reinterpret_cast<void*>(&issueOriginal));
FakeQuery different(reinterpret_cast<void*>(&issueOther));
__declspec(noinline) HRESULT STDMETHODCALLTYPE createOriginal(
 IDirect3DDevice9* d,D3DQUERYTYPE type,IDirect3DQuery9** out)noexcept{
 (void)d;
 InterlockedIncrement(&creates);
 if(out){
  if(type==D3DQUERYTYPE_OCCLUSION)*out=occlusion.ptr();
  else if(type==D3DQUERYTYPE_EVENT)*out=different.ptr();
  else *out=nullptr;
 }
 return type==D3DQUERYTYPE_OCCLUSION||type==D3DQUERYTYPE_EVENT?
   S_OK:D3DERR_NOTAVAILABLE;
}
struct FakeDevice{
 void** vtable=nullptr;
 std::array<void*,119> methods{};
 FakeDevice(){
  methods[118]=reinterpret_cast<void*>(&createOriginal);
  vtable=methods.data();
 }
 IDirect3DDevice9* ptr()noexcept{
  return reinterpret_cast<IDirect3DDevice9*>(this);
 }
};
HRESULT make(FakeDevice& d,D3DQUERYTYPE kind,IDirect3DQuery9** q){
 return reinterpret_cast<CreateFn>(d.methods[118])(d.ptr(),kind,q);
}
HRESULT issue(FakeQuery& q,DWORD flags){
 return reinterpret_cast<IssueFn>(q.methods[6])(q.ptr(),flags);
}
}
int main(){
 ldgf_c03_host_shadow::Capture capture;
 FakeDevice fake;
 auto& hooks=Hooks::get();
 assert(!hooks.install(reinterpret_cast<IDirect3DDevice9*>(1),&capture));
 assert(hooks.install(fake.ptr(),&capture));
 capture.bindQueryTracker(&hooks.tracker());
 assert(hooks.installed()&&!hooks.issueInstalled());
 assert(capture.querySafe());
 IDirect3DQuery9* q=nullptr;
 assert(make(fake,D3DQUERYTYPE_OCCLUSION,&q)==S_OK);
 assert(q==occlusion.ptr()&&creates==1&&hooks.issueInstalled());
 assert(hooks.tracker().report().created==1);
 assert(issue(occlusion,IssueBegin)==S_OK);
 assert(issues==1&&hooks.tracker().report().open==1);
 assert(!capture.querySafe()); // a genuine live occlusion interval
 ldgf_bridge::F7PreHudWitness frame{};
 frame.serial=1;frame.epoch=4;frame.width=128;frame.height=96;
 frame.format=ldgf_bridge::F7BGRA8;
 frame.thread=GetCurrentThreadId();
 assert(!capture.arm(fake.ptr(),1,10,11,frame));
 assert(issue(occlusion,IssueEnd)==S_OK);
 assert(issues==2&&capture.querySafe());
 frame.serial=2;
 assert(capture.arm(fake.ptr(),1,10,11,frame));
 assert(capture.armed());
 const auto before=issues;
 assert(issue(occlusion,IssueBegin)==S_OK);
 assert(issues==before+1);
 assert(!capture.armed());
 assert(capture.mutationRefusals()==1);
 assert(!capture.querySafe());
 assert(issue(occlusion,IssueEnd)==S_OK);
 assert(capture.querySafe());
 frame.serial=3;
 assert(capture.arm(fake.ptr(),1,10,11,frame));
 // Event-only Issue(END) still invalidates this exact UI candidate.
 assert(issue(occlusion,IssueEnd)==S_OK);
 assert(!capture.armed()&&capture.querySafe());
 frame.serial=4;
 assert(capture.arm(fake.ptr(),1,10,11,frame));
 // An unregistered query that happens to share the same Issue target
 // must permanently disable shadow replay instead of being ignored.
 FakeQuery unknown(reinterpret_cast<void*>(&issueOriginal));
 assert(issue(unknown,IssueBegin)==S_OK);
 assert(issues==before+4);
 assert(hooks.tracker().report().refusal==Refusal::UnknownQuery);
 assert(!capture.armed()&&!capture.querySafe());
 // Original query calls STILL forward exactly once even poisoned.
 const auto count=issues;
 assert(issue(occlusion,IssueEnd)==S_OK);
 assert(issues==count+1);
 hooks.detach(fake.ptr());
 assert(!hooks.installed()&&!capture.querySafe());
 const auto noHooks=creates;
 q=nullptr;
 assert(make(fake,D3DQUERYTYPE_OCCLUSION,&q)==S_OK);
 assert(creates==noHooks+1&&q==occlusion.ptr());
 assert(issue(occlusion,IssueEnd)==S_OK);
 // A second native COM query implementation with a DIFFERENT Issue
 // function is not silently permitted. The first CreateQuery already
 // bound the one known native implementation; new ones fail closed.
 assert(hooks.install(fake.ptr(),&capture));
 capture.bindQueryTracker(&hooks.tracker());
 q=nullptr;
 assert(make(fake,D3DQUERYTYPE_OCCLUSION,&q)==S_OK);
 assert(q==occlusion.ptr()&&hooks.issueInstalled());
 // Real MinHook ORIGINAL Query::Issue must NOT enter the D3D9 driver
 // between two shadow draw passes protected by the common gate.
 auto shadowPermit=hooks.tracker().tryShadowOperation();
 assert(shadowPermit.owns_lock());
 std::atomic<bool> started{false},completed{false};
 HRESULT threadedResult=E_FAIL;
 std::thread concurrent([&](){
  started.store(true,std::memory_order_release);
  threadedResult=issue(occlusion,IssueBegin);
  completed.store(true,std::memory_order_release);
 });
 while(!started.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!completed.load(std::memory_order_acquire));
 assert(capture.querySafe()); // Issue not yet sent to original COM
 shadowPermit.unlock();
 concurrent.join();
 assert(completed.load(std::memory_order_acquire));
 assert(threadedResult==S_OK&&!capture.querySafe());
 assert(issue(occlusion,IssueEnd)==S_OK);
 assert(capture.querySafe());
 IDirect3DQuery9* variant=nullptr;
 assert(make(fake,D3DQUERYTYPE_EVENT,&variant)==S_OK);
 assert(variant==different.ptr());
 assert(hooks.tracker().report().poisoned);
 assert(hooks.tracker().report().refusal==
    Refusal::ImplementationMismatch);
 assert(!capture.querySafe());
 const auto otherBefore=otherIssues;
 assert(issue(different,IssueEnd)==S_OK);
 assert(otherIssues==otherBefore+1);
 hooks.detach(fake.ptr());
 capture.stop(true);
 assert(capture.idle());
 return 0;
}
