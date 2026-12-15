// SPDX-License-Identifier: MIT
// Actual Win64 native MinHook on executable SYNTHETIC public D3D9 COM
// StateBlock9 vtables. Not a real game device and not state proof.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_stateblock_hooks.h"
#include <array>
#include <atomic>
#include <cassert>
#include <thread>
using namespace ldgf_c03_stateblock;
namespace {
volatile LONG calls[7]{};
struct Block {
 void** vtable=nullptr;std::array<void*,8> methods{};
 Block(){vtable=methods.data();}
 IDirect3DStateBlock9* pointer()noexcept{
  return reinterpret_cast<IDirect3DStateBlock9*>(this);
 }
};
Block normal,alternate;
bool selectAlternate=false;
__declspec(noinline) HRESULT STDMETHODCALLTYPE blockCapture(
 IDirect3DStateBlock9* sb)noexcept{
 InterlockedIncrement(&calls[3]);
 return sb==normal.pointer()||sb==alternate.pointer()?S_FALSE:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE blockApply(
 IDirect3DStateBlock9* sb)noexcept{
 InterlockedIncrement(&calls[4]);
 return sb==normal.pointer()?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE blockApplyOther(
 IDirect3DStateBlock9* sb)noexcept{
 InterlockedIncrement(&calls[5]);
 return sb==alternate.pointer()?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE createBlock(
 IDirect3DDevice9*,D3DSTATEBLOCKTYPE type,
 IDirect3DStateBlock9** result)noexcept{
 InterlockedIncrement(&calls[0]);
 if(!result||type!=D3DSBT_ALL)return E_INVALIDARG;
 *result=selectAlternate?alternate.pointer():normal.pointer();
 return S_FALSE; // original success HRESULT must stay S_FALSE
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE beginBlock(
 IDirect3DDevice9*)noexcept{
 InterlockedIncrement(&calls[1]);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE endBlock(
 IDirect3DDevice9*,IDirect3DStateBlock9** result)noexcept{
 InterlockedIncrement(&calls[2]);
 if(!result)return E_INVALIDARG;
 *result=normal.pointer();
 return S_OK;
}
struct Device{
 void** table=nullptr;std::array<void*,119> methods{};
 Device(){
  methods[59]=reinterpret_cast<void*>(&createBlock);
  methods[60]=reinterpret_cast<void*>(&beginBlock);
  methods[61]=reinterpret_cast<void*>(&endBlock);
  table=methods.data();
 }
 IDirect3DDevice9* pointer()noexcept{
  return reinterpret_cast<IDirect3DDevice9*>(this);
 }
};
HRESULT callCreate(Device& d,IDirect3DStateBlock9** result){
 return reinterpret_cast<Create>(d.methods[59])(
    d.pointer(),D3DSBT_ALL,result);
}
HRESULT callBegin(Device& d){
 return reinterpret_cast<Begin>(d.methods[60])(d.pointer());
}
HRESULT callEnd(Device& d,IDirect3DStateBlock9** result){
 return reinterpret_cast<End>(d.methods[61])(d.pointer(),result);
}
HRESULT callCapture(IDirect3DStateBlock9* b){
 return reinterpret_cast<SbCapture>(
   reinterpret_cast<Block*>(b)->methods[4])(b);
}
HRESULT callApply(IDirect3DStateBlock9* b){
 return reinterpret_cast<SbApply>(
   reinterpret_cast<Block*>(b)->methods[5])(b);
}
}
int main(){
 normal.methods[4]=reinterpret_cast<void*>(&blockCapture);
 normal.methods[5]=reinterpret_cast<void*>(&blockApply);
 alternate.methods[4]=reinterpret_cast<void*>(&blockCapture);
 alternate.methods[5]=reinterpret_cast<void*>(&blockApplyOther);
 Device dev{};
 auto* d=dev.pointer();
 ldgf_c03_host_shadow::Capture source;
 ldgf_c03_query::Tracker query;query.enable();
 source.bindQueryTracker(&query);
 auto& hooks=Hooks::get();
 assert(hooks.attach(d,&source));
 assert(Hooks::probe(d,&source));
 assert(!Hooks::probe(nullptr,&source));
 assert(!Hooks::probe(d,nullptr));
 IDirect3DStateBlock9* sb=nullptr;
 assert(callCreate(dev,&sb)==S_FALSE&&sb==normal.pointer());
 assert(calls[0]==1&&Hooks::probe(d,&source));
 assert(callCapture(sb)==S_FALSE&&calls[3]==1);
 assert(callApply(sb)==S_OK&&calls[4]==1);
 assert(callBegin(dev)==S_OK&&calls[1]==1);
 assert(callEnd(dev,&sb)==S_OK&&sb==normal.pointer());
 assert(calls[2]==1);
 ldgf_bridge::F7PreHudWitness w{};
 w.epoch=4;w.serial=100;w.width=128;w.height=96;
 w.format=ldgf_bridge::F7BGRA8;w.thread=GetCurrentThreadId();
 using Reason=ldgf_c03_shadow_mutation::Reason;
 const Reason reasons[]{
  Reason::StateBlockApply,Reason::StateBlockCapture,
  Reason::StateBlockBegin,Reason::StateBlockEnd,
  Reason::StateBlockCreate
 };
 for(int k=0;k<5;++k){
  ++w.serial;assert(source.arm(d,2,10,11,w));
  const HRESULT result=k==0?callApply(sb):
     k==1?callCapture(sb):
     k==2?callBegin(dev):
     k==3?callEnd(dev,&sb):callCreate(dev,&sb);
  const HRESULT expected=k==1||k==4?S_FALSE:S_OK;
  assert(result==expected);
  assert(!source.armed());
  assert(source.mutationStatus().last==reasons[k]);
 }
 // The exact original Draw gate serializes a foreign thread's Apply.
 ++w.serial;assert(source.arm(d,2,10,11,w));
 auto gate=query.tryShadowOperation();assert(gate.owns_lock());
 const LONG before=calls[4];
 std::atomic<bool> entered{false},done{false};
 HRESULT result=E_FAIL;
 std::thread worker([&](){
  entered.store(true,std::memory_order_release);
  result=callApply(sb);
  done.store(true,std::memory_order_release);
 });
 while(!entered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!done.load(std::memory_order_acquire));
 assert(calls[4]==before&&source.armed());
 gate.unlock();worker.join();
 assert(done.load(std::memory_order_acquire)&&result==S_OK);
 assert(calls[4]==before+1&&!source.armed());
 // A synchronous native Apply callback DURING an already-running Draw
 // must latch a deferred hazard, never release an active private RT.
 ++w.serial;assert(source.arm(d,2,10,11,w));
 ldgf_c03_host_shadow::g_shadowReentrant=true;
 ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=false;
 assert(callApply(sb)==S_OK);
 assert(ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall);
 assert(source.armed());
 ldgf_c03_host_shadow::g_shadowReentrant=false;
 ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=false;
 assert(source.originalMutation(Reason::StateBlockApply));
 assert(!source.armed());
 // A new stateblock of an unexpectedly DIFFERENT COM Apply method
 // is not silently ignored. Preserve the original Create result,
 // permanently close research replay until device reset.
 selectAlternate=true;
 IDirect3DStateBlock9* foreign=nullptr;
 const LONG created=calls[0];
 assert(callCreate(dev,&foreign)==S_FALSE);
 assert(foreign==alternate.pointer()&&calls[0]==created+1);
 assert(hooks.broken()&&!Hooks::probe(d,&source));
 selectAlternate=false;
 hooks.detach(d);
 assert(!Hooks::probe(d,&source));
 ++w.serial;assert(source.arm(d,2,10,11,w));
 const LONG applied=calls[4];
 assert(callApply(sb)==S_OK&&calls[4]==applied+1);
 assert(source.armed()); // original stateblock method restored
 source.stop(true);
 return 0;
}
