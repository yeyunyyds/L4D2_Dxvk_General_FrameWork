// SPDX-License-Identifier: MIT
#pragma once
// Read-only public D3D9 texture source verification for offscreen
// black/white native Host Draw replay. No game-private symbols.
//
// Retains the exact 16 pixel texture stages and 4 vertex texture stages
// while a single Draw triple executes. Probes all 2D/cube mip surfaces
// against ORIGINAL render-target COM identity; an unreadable sampler,
// excess mip footprint, or aliased surface makes shadow replay ineligible.
// Retarget-independent shader execution and native Vulkan aliases are
// NOT certified by this limited public COM check.
#include <windows.h>
#include <d3d9.h>
#include <array>
#include <cstdint>
namespace ldgf_c03_texture_feedback {
inline constexpr std::uint32_t Stages=20;
inline constexpr std::uint32_t MaxMipLevels=16;
inline constexpr std::uint32_t MaxSurfacesToProbe=128;
enum class Failure:std::uint8_t{
 None,InvalidDevice,ReadFailure,UnknownResource,TooManyMipSurfaces,
 SurfaceReadFailure,TargetAlias,BindingChanged,RestoreFailed
};
struct Result{
 Failure failure=Failure::InvalidDevice;
 std::uint32_t boundTextures=0,surfacesProbed=0;
 std::uint64_t identityHash=0;
 bool safe()const noexcept{return failure==Failure::None;}
};
inline DWORD stage(std::uint32_t index)noexcept{
 return index<16?index:D3DVERTEXTEXTURESAMPLER0+(index-16u);
}
inline bool identity(IUnknown* obj,IUnknown*& canonical)noexcept{
 canonical=nullptr;
 return obj&&SUCCEEDED(obj->QueryInterface(
    IID_IUnknown,reinterpret_cast<void**>(&canonical)))&&canonical;
}
class Bindings{
 struct Entry{
  IDirect3DBaseTexture9* texture=nullptr; // owned AddRef from GetTexture
  IUnknown* identity=nullptr; // owned reference from QI
 };
 std::array<Entry,Stages> entries_{};
 Result result_{};
 static std::uint64_t mix(std::uint64_t h,
                          std::uint64_t v)noexcept{
  return (h^v)*1099511628211ull;
 }
 static bool surfaceAlias(IDirect3DSurface9* surface,
                          IUnknown* target,
                          std::uint32_t& surfaces)noexcept{
  if(!surface)return true; // missing surface is unsupported
  IUnknown* owner=nullptr;
  const bool valid=identity(surface,owner);
  const bool unsafe=!valid||owner==target;
  if(owner)owner->Release();
  ++surfaces;
  return unsafe;
 }
 bool scan(IDirect3DBaseTexture9* tex,IUnknown* target)noexcept{
  const auto type=tex->GetType();
  if(type==D3DRTYPE_VOLUMETEXTURE)return true; // volume cannot be RT0
  if(type!=D3DRTYPE_TEXTURE&&type!=D3DRTYPE_CUBETEXTURE){
   result_.failure=Failure::UnknownResource;return false;
  }
  const std::uint32_t levels=tex->GetLevelCount();
  const std::uint32_t faces=type==D3DRTYPE_CUBETEXTURE?6u:1u;
  if(!levels||levels>MaxMipLevels||
     levels*faces>MaxSurfacesToProbe-result_.surfacesProbed){
   result_.failure=Failure::TooManyMipSurfaces;return false;
  }
  for(std::uint32_t face=0;face<faces;++face){
   for(std::uint32_t level=0;level<levels;++level){
    IDirect3DSurface9* surface=nullptr;
    const HRESULT hr=type==D3DRTYPE_TEXTURE?
     static_cast<IDirect3DTexture9*>(tex)->GetSurfaceLevel(level,&surface):
     static_cast<IDirect3DCubeTexture9*>(tex)->GetCubeMapSurface(
      static_cast<D3DCUBEMAP_FACES>(face),level,&surface);
    if(FAILED(hr)||!surface){
     if(surface)surface->Release();
     result_.failure=Failure::SurfaceReadFailure;return false;
    }
    const bool alias=surfaceAlias(surface,target,result_.surfacesProbed);
    surface->Release();
    if(alias){
     result_.failure=Failure::TargetAlias;return false;
    }
   }
  }
  return true;
 }
public:
 Bindings()=default;
 Bindings(const Bindings&)=delete;
 Bindings& operator=(const Bindings&)=delete;
 ~Bindings(){clear();}
 void clear()noexcept{
  for(auto& e:entries_){
   if(e.identity)e.identity->Release();
   if(e.texture)e.texture->Release();
   e={};
  }
  result_={};
 }
 Result result()const noexcept{return result_;}
 bool capture(IDirect3DDevice9* d,IDirect3DSurface9* rt)noexcept{
  clear();
  if(!d||!rt)return false;
  IUnknown* target=nullptr;
  if(!identity(rt,target)){
   result_.failure=Failure::InvalidDevice;return false;
  }
  result_.failure=Failure::None;
  result_.identityHash=1469598103934665603ull;
  for(std::uint32_t i=0;i<Stages;++i){
   IDirect3DBaseTexture9* t=nullptr;
   const auto hr=d->GetTexture(stage(i),&t);
   if(FAILED(hr)){
    if(t)t->Release();
    result_.failure=Failure::ReadFailure;break;
   }
   entries_[i].texture=t;
   if(t){
    ++result_.boundTextures;
    IUnknown* id=nullptr;
    if(!identity(t,id)){
     result_.failure=Failure::UnknownResource;break;
    }
    entries_[i].identity=id;
    if(!scan(t,target))break;
   }
   result_.identityHash=mix(
       mix(result_.identityHash,i),
       static_cast<std::uint64_t>(
         reinterpret_cast<std::uintptr_t>(entries_[i].identity)));
  }
  target->Release();
  return result_.safe();
 }
 // Confirm the same GPU texture identities are still bound after a
 // private shadow draw; the device can silently normalize state.
 bool matches(IDirect3DDevice9* d)const noexcept{
  if(!d||!result_.safe())return false;
  for(std::uint32_t i=0;i<Stages;++i){
   IDirect3DBaseTexture9* t=nullptr;
   const HRESULT hr=d->GetTexture(stage(i),&t);
   if(FAILED(hr)){if(t)t->Release();return false;}
   IUnknown* id=nullptr;
   bool ok=true;
   if(t)ok=identity(t,id);
   ok=ok&&id==entries_[i].identity;
   if(id)id->Release();
   if(t)t->Release();
   if(!ok)return false;
  }
  return true;
 }
 // Replay must leave the original game texture bindings untouched.
 // Only fix deviations from the baseline; no update to ordinary game
 // state on the success path. This is still NOT a full D3D9 stateblock.
 bool restore(IDirect3DDevice9* d)const noexcept{
  if(!d||!result_.safe())return false;
  for(std::uint32_t i=0;i<Stages;++i){
   IDirect3DBaseTexture9* cur=nullptr;
   const auto hr=d->GetTexture(stage(i),&cur);
   if(FAILED(hr)){if(cur)cur->Release();return false;}
   IUnknown* id=nullptr;
   bool queried=true;
   if(cur)queried=identity(cur,id);
   const bool same=queried&&id==entries_[i].identity;
   if(id)id->Release();
   if(cur)cur->Release();
   if(!same&&FAILED(d->SetTexture(stage(i),entries_[i].texture)))
    return false;
  }
  return matches(d);
 }
};
} // namespace ldgf_c03_texture_feedback
