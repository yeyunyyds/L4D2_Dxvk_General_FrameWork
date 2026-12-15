// SPDX-License-Identifier: MIT
// Actual Windows x64 MinHook hooks on public VB/IB COM method addresses.
// A synthetic executable D3D9-compatible vtable, NOT L4D2 gameplay.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_buffer_map_hooks.h"
#include <array>
#include <atomic>
#include <cassert>
#include <thread>
using namespace ldgf_c03_buffer_map;
namespace {
volatile LONG vbLocks=0,vbUnlocks=0,ibLocks=0,ibUnlocks=0;
volatile LONG adds=0,releases=0;
unsigned char mappedVertex[64]{},mappedIndex[64]{};
__declspec(noinline) ULONG STDMETHODCALLTYPE addRef(void*)noexcept{
 InterlockedIncrement(&adds);return 3;
}
__declspec(noinline) ULONG STDMETHODCALLTYPE release(void*)noexcept{
 InterlockedIncrement(&releases);return 2;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE vbLock(
 IDirect3DVertexBuffer9*,UINT offset,UINT size,void** out,DWORD flags)noexcept{
 InterlockedIncrement(&vbLocks);
 if(offset!=7||size!=15||flags!=D3DLOCK_DISCARD||!out)
  return E_INVALIDARG;
 *out=mappedVertex;
 return S_FALSE; // retain original non-S_OK successful HRESULT
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE vbUnlock(
 IDirect3DVertexBuffer9*)noexcept{
 InterlockedIncrement(&vbUnlocks);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE ibLock(
 IDirect3DIndexBuffer9*,UINT offset,UINT size,void** out,DWORD flags)noexcept{
 InterlockedIncrement(&ibLocks);
 if(offset!=3||size!=11||flags!=D3DLOCK_NOOVERWRITE||!out)
  return E_INVALIDARG;
 *out=mappedIndex;return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE ibUnlock(
 IDirect3DIndexBuffer9*)noexcept{
 InterlockedIncrement(&ibUnlocks);return S_FALSE;
}
struct FakeBuffer {
 void** vtable=nullptr;std::array<void*,14> methods{};
 explicit FakeBuffer(bool vertex){
  methods[1]=reinterpret_cast<void*>(&addRef);
  methods[2]=reinterpret_cast<void*>(&release);
  methods[11]=vertex?reinterpret_cast<void*>(&vbLock):
      reinterpret_cast<void*>(&ibLock);
  methods[12]=vertex?reinterpret_cast<void*>(&vbUnlock):
      reinterpret_cast<void*>(&ibUnlock);
  vtable=methods.data();
 }
 IDirect3DVertexBuffer9* vertex()noexcept{
  return reinterpret_cast<IDirect3DVertexBuffer9*>(this);
 }
 IDirect3DIndexBuffer9* index()noexcept{
  return reinterpret_cast<IDirect3DIndexBuffer9*>(this);
 }
};
FakeBuffer vertex(true),index(false);
__declspec(noinline) HRESULT STDMETHODCALLTYPE deviceCaps(
 IDirect3DDevice9*,D3DCAPS9* caps)noexcept{
 if(!caps)return D3DERR_INVALIDCALL;
 *caps={};caps->MaxStreams=1;return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stream(
 IDirect3DDevice9*,UINT stage,IDirect3DVertexBuffer9** out,
 UINT* offset,UINT* stride)noexcept{
 if(stage||!out||!offset||!stride)return D3DERR_INVALIDCALL;
 *out=vertex.vertex();*offset=0;*stride=24;
 addRef(*out);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE indices(
 IDirect3DDevice9*,IDirect3DIndexBuffer9** out)noexcept{
 if(!out)return D3DERR_INVALIDCALL;
 *out=index.index();addRef(*out);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE emptyTexture(
 IDirect3DDevice9*,DWORD,IDirect3DBaseTexture9** out)noexcept{
 if(!out)return D3DERR_INVALIDCALL;
 *out=nullptr;return S_OK;
}
struct FakeDevice{
 void** vtable=nullptr;std::array<void*,119> methods{};
 FakeDevice(){
  methods[7]=reinterpret_cast<void*>(&deviceCaps);
  methods[64]=reinterpret_cast<void*>(&emptyTexture);
  methods[101]=reinterpret_cast<void*>(&stream);
  methods[105]=reinterpret_cast<void*>(&indices);
  vtable=methods.data();
 }
 IDirect3DDevice9* device()noexcept{
  return reinterpret_cast<IDirect3DDevice9*>(this);
 }
};
HRESULT lockV(void** out)noexcept{
 return reinterpret_cast<LockVertex>(vertex.methods[11])(
   vertex.vertex(),7,15,out,D3DLOCK_DISCARD);
}
HRESULT unlockV()noexcept{
 return reinterpret_cast<UnlockVertex>(vertex.methods[12])(vertex.vertex());
}
HRESULT lockI(void** out)noexcept{
 return reinterpret_cast<LockIndex>(index.methods[11])(
   index.index(),3,11,out,D3DLOCK_NOOVERWRITE);
}
HRESULT unlockI()noexcept{
 return reinterpret_cast<UnlockIndex>(index.methods[12])(index.index());
}
}
int main(){
 FakeDevice fake{};
 auto* d=fake.device();
 ldgf_c03_host_shadow::Capture capture;
 ldgf_c03_query::Tracker tracker;tracker.enable();
 capture.bindQueryTracker(&tracker);
 auto& hooks=Hooks::get();
 assert(hooks.attach(d,&capture)&&hooks.active());
 assert(!Hooks::probe(nullptr,&capture));
 assert(!Hooks::probe(d,nullptr));
 const LONG refsBefore=adds,refsReleased=releases;
 assert(Hooks::probe(d,&capture)); // attach ALL bound VB and IB resources
 assert(adds==refsBefore+2&&releases==refsReleased+2);
 assert(Hooks::probe(d,&capture)); // safe idempotence, no duplicate MinHook
 assert(adds==refsBefore+4&&releases==refsReleased+4);
 assert(hooks.watchVertex(vertex.vertex()));
 assert(hooks.watchIndex(index.index()));
 void* pointer=nullptr;
 assert(lockV(&pointer)==S_FALSE&&pointer==mappedVertex);
 assert(vbLocks==1);
 assert(unlockV()==S_OK&&vbUnlocks==1);
 assert(lockI(&pointer)==S_OK&&pointer==mappedIndex);
 assert(ibLocks==1);
 assert(unlockI()==S_FALSE&&ibUnlocks==1);
 // Exact original hooks are installed on these COM objects; a
 // resource map during an armed HUD tail must refuse the source.
 ldgf_bridge::F7PreHudWitness w{};
 w.serial=100;w.epoch=1;w.width=128;w.height=96;
 w.thread=GetCurrentThreadId();w.format=ldgf_bridge::F7BGRA8;
 assert(capture.arm(d,1,10,11,w));
 const LONG beforeV=vbLocks;
 pointer=nullptr;
 assert(lockV(&pointer)==S_FALSE&&pointer==mappedVertex);
 assert(vbLocks==beforeV+1&&!capture.armed());
 assert(capture.mutationStatus().last==
       ldgf_c03_shadow_mutation::Reason::VertexBufferMap);
 ++w.serial;assert(capture.arm(d,1,10,11,w));
 assert(unlockV()==S_OK&&!capture.armed());
 assert(capture.mutationStatus().last==
       ldgf_c03_shadow_mutation::Reason::VertexBufferMap);
 ++w.serial;assert(capture.arm(d,1,10,11,w));
 assert(lockI(&pointer)==S_OK&&!capture.armed());
 assert(capture.mutationStatus().last==
       ldgf_c03_shadow_mutation::Reason::IndexBufferMap);
 ++w.serial;assert(capture.arm(d,1,10,11,w));
 assert(unlockI()==S_FALSE&&!capture.armed());
 assert(capture.mutationStatus().last==
       ldgf_c03_shadow_mutation::Reason::IndexBufferMap);
 // Same-thread driver callback during an original Draw: no early RT
 // release, only deferred whole-frame refusal after Draw restoration.
 ++w.serial;assert(capture.arm(d,1,10,11,w));
 ldgf_c03_host_shadow::g_shadowReentrant=true;
 ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=false;
 const LONG priorIndex=ibLocks;
 assert(lockI(&pointer)==S_OK&&ibLocks==priorIndex+1);
 assert(ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall);
 assert(capture.armed()); // live offscreen RTs NOT released here
 ldgf_c03_host_shadow::g_shadowReentrant=false;
 ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=false;
 assert(capture.originalMutation(
   ldgf_c03_shadow_mutation::Reason::IndexBufferMap));
 assert(!capture.armed());
 // Real second CPU thread must block on SAME original Draw/Query gate;
 // after the outer Draw finishes, exact Lock forwards once and the
 // whole source is refused.
 ++w.serial;assert(capture.arm(d,1,10,11,w));
 auto gate=tracker.tryShadowOperation();assert(gate.owns_lock());
 const LONG before=vbLocks;
 std::atomic<bool> entered{false},finished{false};
 HRESULT result=E_FAIL;
 std::thread worker([&]{
  void* output=nullptr;
  entered.store(true,std::memory_order_release);
  result=lockV(&output);
  if(result==S_FALSE&&output!=mappedVertex)result=E_FAIL;
  finished.store(true,std::memory_order_release);
 });
 while(!entered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!finished.load(std::memory_order_acquire));
 assert(vbLocks==before&&capture.armed());
 gate.unlock();worker.join();
 assert(result==S_FALSE&&finished.load(std::memory_order_acquire));
 assert(vbLocks==before+1&&!capture.armed());
 hooks.detach(d);
 assert(!hooks.active());
 ++w.serial;assert(capture.arm(d,1,10,11,w));
 const LONG prior=ibUnlocks;
 assert(unlockI()==S_FALSE&&ibUnlocks==prior+1);
 assert(capture.armed()); // original method restored on detach
 capture.stop(true);
 assert(capture.idle()&&capture.disabled());
 return 0;
}
