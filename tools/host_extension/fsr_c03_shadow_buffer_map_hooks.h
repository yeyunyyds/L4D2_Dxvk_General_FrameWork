// SPDX-License-Identifier: MIT
#pragma once
// Real x64 D3D9 resource-object Lock/Unlock observation for the research
// black/white Draw pilot. Device9::SetStreamSource/SetIndices intercepts
// do NOT observe writes to an already bound vertex/index buffer.
// We hook public IDirect3DVertexBuffer9 / IDirect3DIndexBuffer9 vtable
// methods 11 (Lock) and 12 (Unlock), preserving exact COM signatures,
// flags, output pointer and HRESULT. All methods use the original
// Draw/Query recursive gate. This is NOT a CPU-memory immutability proof:
// existing pre-hook mappings or direct writes can remain invisible.
#include "fsr_c03_host_shadow_draw.h"
#include <array>
#include <cstdint>
namespace ldgf_c03_buffer_map {
using Capture=ldgf_c03_host_shadow::Capture;
using LockVertex=HRESULT(STDMETHODCALLTYPE*)(
    IDirect3DVertexBuffer9*,UINT,UINT,void**,DWORD);
using UnlockVertex=HRESULT(STDMETHODCALLTYPE*)(IDirect3DVertexBuffer9*);
using LockIndex=HRESULT(STDMETHODCALLTYPE*)(
    IDirect3DIndexBuffer9*,UINT,UINT,void**,DWORD);
using UnlockIndex=HRESULT(STDMETHODCALLTYPE*)(IDirect3DIndexBuffer9*);
class Hooks {
 IDirect3DDevice9* device_=nullptr;
 Capture* capture_=nullptr; // borrowed; detach before Capture shutdown
 std::array<void*,4> targets_{};
 std::array<void*,4> trampolines_{};
 static constexpr unsigned MaxStreams=16;
 static bool executable(void* target)noexcept{
  MEMORY_BASIC_INFORMATION mbi{};
  if(!target||!VirtualQuery(target,&mbi,sizeof(mbi))||
     mbi.State!=MEM_COMMIT||
     (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
  const auto page=mbi.Protect&0xffu;
  return page==PAGE_EXECUTE||page==PAGE_EXECUTE_READ||
         page==PAGE_EXECUTE_READWRITE||page==PAGE_EXECUTE_WRITECOPY;
 }
 static bool entry(void* object,unsigned index,void*& out)noexcept{
  out=nullptr;
  if(!object)return false;
  void** table=nullptr;SIZE_T read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),object,&table,
      sizeof(table),&read)||read!=sizeof(table)||!table)return false;
  read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),table+index,&out,
      sizeof(out),&read)||read!=sizeof(out))return false;
  return executable(out);
 }
 bool watchSlot(void* object,unsigned index,unsigned slot,
                 void* detour)noexcept{
  void* target=nullptr;
  if(!entry(object,index,target))return false;
  if(targets_[slot])return targets_[slot]==target;
  for(unsigned i=0;i<targets_.size();++i)
   if(targets_[i]==target)return false; // incompatible ABI reuse
  const MH_STATUS init=MH_Initialize();
  if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
  void* original=nullptr;
  if(MH_CreateHook(target,detour,&original)!=MH_OK||!original)
   return false;
  // Publish the exact trampoline BEFORE exposing the enabled detour.
  // Only the held native Draw gate can install new resource targets.
  targets_[slot]=target;trampolines_[slot]=original;
  if(MH_EnableHook(target)!=MH_OK){
   targets_[slot]=nullptr;trampolines_[slot]=nullptr;
   MH_RemoveHook(target);
   return false;
  }
  return true;
 }
 template<class F>
 HRESULT forward(ldgf_c03_shadow_mutation::Reason reason,
                 F&& actual)noexcept{
  // Lock/Unlock on an already-bound buffer must not execute in the
  // middle of a black/white/original triple on ANOTHER CPU thread.
  auto gate=capture_?capture_->originalGate():
      ldgf_c03_query::Tracker::Operation{};
  if(capture_){
   if(ldgf_c03_host_shadow::g_shadowReentrant)
    ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=true;
   else capture_->originalMutation(reason);
  }
  return actual();
 }
 static HRESULT STDMETHODCALLTYPE onVertexLock(
   IDirect3DVertexBuffer9* b,UINT offset,UINT size,void** output,
   DWORD flags)noexcept{
  auto& h=get();
  return h.forward(ldgf_c03_shadow_mutation::Reason::VertexBufferMap,
     [&]()noexcept{
      auto original=reinterpret_cast<LockVertex>(h.trampolines_[0]);
      return original?original(b,offset,size,output,flags):D3DERR_INVALIDCALL;
     });
 }
 static HRESULT STDMETHODCALLTYPE onVertexUnlock(
   IDirect3DVertexBuffer9* b)noexcept{
  auto& h=get();
  return h.forward(ldgf_c03_shadow_mutation::Reason::VertexBufferMap,
     [&]()noexcept{
      auto original=reinterpret_cast<UnlockVertex>(h.trampolines_[1]);
      return original?original(b):D3DERR_INVALIDCALL;
     });
 }
 static HRESULT STDMETHODCALLTYPE onIndexLock(
   IDirect3DIndexBuffer9* b,UINT offset,UINT size,void** output,
   DWORD flags)noexcept{
  auto& h=get();
  return h.forward(ldgf_c03_shadow_mutation::Reason::IndexBufferMap,
     [&]()noexcept{
      auto original=reinterpret_cast<LockIndex>(h.trampolines_[2]);
      return original?original(b,offset,size,output,flags):D3DERR_INVALIDCALL;
     });
 }
 static HRESULT STDMETHODCALLTYPE onIndexUnlock(
   IDirect3DIndexBuffer9* b)noexcept{
  auto& h=get();
  return h.forward(ldgf_c03_shadow_mutation::Reason::IndexBufferMap,
     [&]()noexcept{
      auto original=reinterpret_cast<UnlockIndex>(h.trampolines_[3]);
      return original?original(b):D3DERR_INVALIDCALL;
     });
 }
public:
 static Hooks& get()noexcept{static Hooks h{};return h;}
 bool attach(IDirect3DDevice9* device,Capture* capture)noexcept{
  if(!device||!capture||device_||capture_)return false;
  device_=device;capture_=capture;return true;
 }
 bool watchVertex(IDirect3DVertexBuffer9* b)noexcept{
  return b&&device_&&capture_&&
   watchSlot(b,11,0,reinterpret_cast<void*>(&onVertexLock))&&
   watchSlot(b,12,1,reinterpret_cast<void*>(&onVertexUnlock));
 }
 bool watchIndex(IDirect3DIndexBuffer9* b)noexcept{
  return b&&device_&&capture_&&
   watchSlot(b,11,2,reinterpret_cast<void*>(&onIndexLock))&&
   watchSlot(b,12,3,reinterpret_cast<void*>(&onIndexUnlock));
 }
 // Capture::perform invokes this under its exclusive shadow gate, before
 // touching a private render target. Failure means forward ONLY the game
 // Draw; no partially-monitored input can be promoted into replay.
 static bool probe(IDirect3DDevice9* d,Capture* owner)noexcept{
  auto& h=get();
  if(!d||d!=h.device_||owner!=h.capture_)return false;
  D3DCAPS9 caps{};
  if(FAILED(d->GetDeviceCaps(&caps))||caps.MaxStreams==0||
     caps.MaxStreams>MaxStreams)return false;
  for(DWORD i=0;i<caps.MaxStreams;++i){
   IDirect3DVertexBuffer9* vb=nullptr;
   UINT offset=0,stride=0;
   const HRESULT hr=d->GetStreamSource(i,&vb,&offset,&stride);
   if(FAILED(hr)){if(vb)vb->Release();return false;}
   const bool okay=!vb||h.watchVertex(vb);
   if(vb)vb->Release();
   if(!okay)return false;
  }
  IDirect3DIndexBuffer9* ib=nullptr;
  const HRESULT hr=d->GetIndices(&ib);
  if(FAILED(hr)){if(ib)ib->Release();return false;}
  const bool okay=!ib||h.watchIndex(ib);
  if(ib)ib->Release();
  return okay;
 }
 void detach(IDirect3DDevice9* d)noexcept{
  if(!device_||d!=device_)return;
  // Stop callbacks from consulting a possibly destroyed Capture first.
  capture_=nullptr;device_=nullptr;
  for(auto p:targets_)if(p)MH_DisableHook(p);
  for(auto p:targets_)if(p)MH_RemoveHook(p);
  targets_={};trampolines_={};
 }
 bool active()const noexcept{return capture_&&device_;}
};
} // namespace ldgf_c03_buffer_map
