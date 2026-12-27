// SPDX-License-Identifier: MIT
#pragma once
// Six invalidating mutators plus SetTexture ordering, all native x64 Host D3D9 while a real
// black/white Draw shadow source is armed. Each ORIGINAL call is always
// forwarded exactly once. Our own private RT/viewport/clear operations
// are excluded by the shared cross-Draw TLS guard.
// Public D3D9 vtable methods, NO game-private offsets.
#include "fsr_c03_host_shadow_draw.h"
#include <array>
namespace ldgf_c03_shadow_mutation {
using ClearFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD,
 const D3DRECT*,DWORD,D3DCOLOR,float,DWORD);
using StretchFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*,const RECT*,IDirect3DSurface9*,const RECT*,
 D3DTEXTUREFILTERTYPE);
using FillFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*,const RECT*,D3DCOLOR);
using SetTargetFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 DWORD,IDirect3DSurface9*);
using SetViewFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 const D3DVIEWPORT9*);
using SetDepthFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*);
using SetTextureFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 DWORD,IDirect3DBaseTexture9*);
struct MutatorHooks {
 IDirect3DDevice9* device=nullptr;
 ldgf_c03_host_shadow::Capture* capture=nullptr;
 std::array<void*,7> targets{};
 ClearFn clear=nullptr;StretchFn stretch=nullptr;FillFn fill=nullptr;
 SetTargetFn target=nullptr;SetViewFn viewport=nullptr;
 SetDepthFn depth=nullptr;
 SetTextureFn setTexture=nullptr;
 bool installed=false;
 static MutatorHooks& get()noexcept{
  static MutatorHooks hooks{};return hooks;
 }
 template<class Fn>
 HRESULT forward(IDirect3DDevice9* d,Reason reason,Fn&& original)noexcept{
  // Gate held through the actual native COM call, not merely while
  // inspecting the shadow candidate. Private nested callbacks share
  // the recursively acquired lock and cannot deadlock on themselves.
  auto gate=(installed&&capture&&device==d)?
      capture->originalGate():ldgf_c03_query::Tracker::Operation{};
  if(installed&&capture&&device==d&&
      !ldgf_c03_host_shadow::g_shadowReentrant)
   capture->originalMutation(reason);
  return original();
 }
 static HRESULT STDMETHODCALLTYPE onClear(IDirect3DDevice9* d,
   DWORD count,const D3DRECT* rect,DWORD flags,D3DCOLOR color,
   float z,DWORD stencil)noexcept{
  auto& self=get();
  static_assert(D3DCLEAR_TARGET==1&&D3DCLEAR_ZBUFFER==2&&D3DCLEAR_STENCIL==4);
  const auto original=[&]()noexcept->HRESULT{
   return self.clear?self.clear(d,count,rect,flags,color,z,stencil):D3DERR_INVALIDCALL;
  };
  auto gate=(self.installed&&self.capture&&self.device==d)?
      self.capture->originalGate():ldgf_c03_query::Tracker::Operation{};
  if(self.installed&&self.capture&&self.device==d&&
     !ldgf_c03_host_shadow::g_shadowReentrant)
   return self.capture->originalClear(d,flags,original);
  return original();
 }
 static HRESULT STDMETHODCALLTYPE onStretch(IDirect3DDevice9* d,
   IDirect3DSurface9* from,const RECT* a,IDirect3DSurface9* into,
   const RECT* b,D3DTEXTUREFILTERTYPE filter)noexcept{
  auto& self=get();
  return self.forward(d,Reason::StretchRect,[&]()noexcept{
   return self.stretch?self.stretch(d,from,a,into,b,filter):
      D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onFill(IDirect3DDevice9* d,
   IDirect3DSurface9* target,const RECT* rect,D3DCOLOR color)noexcept{
  auto& self=get();
  return self.forward(d,Reason::ColorFill,[&]()noexcept{
   return self.fill?self.fill(d,target,rect,color):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onTarget(IDirect3DDevice9* d,
   DWORD index,IDirect3DSurface9* rt)noexcept{
  auto& self=get();
  return self.forward(d,Reason::SetRenderTarget,[&]()noexcept{
   return self.target?self.target(d,index,rt):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onViewport(IDirect3DDevice9* d,
   const D3DVIEWPORT9* v)noexcept{
  auto& self=get();
  return self.forward(d,Reason::SetViewport,[&]()noexcept{
   return self.viewport?self.viewport(d,v):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onDepth(IDirect3DDevice9* d,
   IDirect3DSurface9* depth)noexcept{
  auto& self=get();
  return self.forward(d,Reason::SetDepthStencil,[&]()noexcept{
   return self.depth?self.depth(d,depth):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onSetTexture(IDirect3DDevice9* d,
   DWORD stage,IDirect3DBaseTexture9* texture)noexcept{
  auto& self=get();
  // Texture state updates BETWEEN UI draws are expected and allowed.
  // They still cannot interleave with our three-pass Draw, because
  // forward() acquires the exact same native COM operation gate.
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.setTexture?self.setTexture(d,stage,texture):
      D3DERR_INVALIDCALL;
  });
 }
 bool install(IDirect3DDevice9* d,
              ldgf_c03_host_shadow::Capture* owner)noexcept{
  if(!d||!owner||installed)return false;
  // Verify pointer by OS-controlled copy; a non-null invalid Device*
  // from Host load tests must NEVER be dereferenced directly.
  void** table=nullptr;SIZE_T read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),d,&table,sizeof(table),
        &read)||!table||read!=sizeof(table))return false;
  constexpr unsigned methods[7]{43,34,35,37,47,39,65};
  void* detours[7]{
   reinterpret_cast<void*>(&onClear),
   reinterpret_cast<void*>(&onStretch),
   reinterpret_cast<void*>(&onFill),
   reinterpret_cast<void*>(&onTarget),
   reinterpret_cast<void*>(&onViewport),
   reinterpret_cast<void*>(&onDepth),
   reinterpret_cast<void*>(&onSetTexture)};
  for(unsigned i=0;i<7;++i){
   void* entry=nullptr;read=0;
   if(!ReadProcessMemory(GetCurrentProcess(),table+methods[i],&entry,
      sizeof(entry),&read)||read!=sizeof(entry)||!entry)return false;
   MEMORY_BASIC_INFORMATION mbi{};
   if(!VirtualQuery(entry,&mbi,sizeof(mbi))||
      mbi.State!=MEM_COMMIT||
      (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
   const auto p=mbi.Protect&0xffu;
   if(p!=PAGE_EXECUTE&&p!=PAGE_EXECUTE_READ&&
      p!=PAGE_EXECUTE_READWRITE&&p!=PAGE_EXECUTE_WRITECOPY)
    return false;
   for(unsigned j=0;j<i;++j)
    if(targets[j]==entry)return false;
   targets[i]=entry;
  }
  const auto init=MH_Initialize();
  if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
  void* trampolines[7]{};
  unsigned made=0,enabled=0;
  for(;made<7;++made)
   if(MH_CreateHook(targets[made],detours[made],
       &trampolines[made])!=MH_OK)break;
  if(made==7){
   clear=reinterpret_cast<ClearFn>(trampolines[0]);
   stretch=reinterpret_cast<StretchFn>(trampolines[1]);
   fill=reinterpret_cast<FillFn>(trampolines[2]);
   target=reinterpret_cast<SetTargetFn>(trampolines[3]);
   viewport=reinterpret_cast<SetViewFn>(trampolines[4]);
   depth=reinterpret_cast<SetDepthFn>(trampolines[5]);
   setTexture=reinterpret_cast<SetTextureFn>(trampolines[6]);
   for(;enabled<7;++enabled)
    if(MH_EnableHook(targets[enabled])!=MH_OK)break;
   if(enabled==7){
    device=d;capture=owner;installed=true;return true;
   }
  }
  for(unsigned i=0;i<enabled;++i)MH_DisableHook(targets[i]);
  for(unsigned i=0;i<made;++i)MH_RemoveHook(targets[i]);
  targets={};
  clear=nullptr;stretch=nullptr;fill=nullptr;
  target=nullptr;viewport=nullptr;depth=nullptr;
  setTexture=nullptr;
  return false;
 }
 void detach(IDirect3DDevice9* d)noexcept{
  if(!installed||d!=device)return;
  capture=nullptr;device=nullptr;installed=false;
  for(auto p:targets)if(p)MH_DisableHook(p);
  for(auto p:targets)if(p)MH_RemoveHook(p);
  targets={};
  clear=nullptr;stretch=nullptr;fill=nullptr;
  target=nullptr;viewport=nullptr;depth=nullptr;
  setTexture=nullptr;
 }
};
} // namespace ldgf_c03_shadow_mutation
