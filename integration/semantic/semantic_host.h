#pragma once
#include "boundary_observer.h"
#include "semantic_surface_witness.h"
#include <d3d9.h>
#include <map>
#include <cstdio>
#include <utility>
#include "log/log.h"
namespace ldgf::semantic::host {
struct Bound {
  IDirect3DDevice9* device;
  BoundaryObserver observer;
  CapturedPhases surfaces{};
  uint64_t metadataSamples=0,metadataPairs=0,metadataRejected=0;
  Bound(IDirect3DDevice9* d,uint64_t id):device(d),observer(id){}
};
inline std::map<uint64_t,Bound>& states(){static std::map<uint64_t,Bound> s;return s;}
// Read-only D3D9 surface metadata obtained at the actual bridge marker
// dispatcher position. The returned surfaces are released immediately.
// No lock, GPU wait, copy, image borrowing or authoritative HUD claim.
inline SurfaceWitness inspect(const Bound& b,const wire::Marker& marker) noexcept {
 SurfaceWitness w{};
 if(!b.device||!marker.key.valid())return w;
 IDirect3DSurface9* rt=nullptr;
 IDirect3DSurface9* depth=nullptr;
 if(FAILED(b.device->GetRenderTarget(0,&rt))||!rt)return w;
 const HRESULT gotDepth=b.device->GetDepthStencilSurface(&depth);
 D3DSURFACE_DESC a{},z{};
 const bool valid=SUCCEEDED(rt->GetDesc(&a))&&SUCCEEDED(gotDepth)&&depth&&
                  SUCCEEDED(depth->GetDesc(&z));
 if(valid){
  w.device=marker.key.device;w.generation=marker.key.generation;
  w.frame=marker.key.frame;w.sequence=marker.sequence;
  w.width=a.Width;w.height=a.Height;
  w.rtFormat=uint32_t(a.Format);w.depthFormat=uint32_t(z.Format);
  w.rtSamples=uint32_t(a.MultiSampleType);
  w.depthSamples=uint32_t(z.MultiSampleType);
  w.hasTarget=true;
  w.hasDepth=a.Width==z.Width&&a.Height==z.Height;
 }
 if(depth)depth->Release();
 rt->Release();
 return w;
}
inline void report(uint64_t id,const Bound& b,const char* event) noexcept {
  try {
    const auto s=b.observer.stats();
    char line[512]{};
    std::snprintf(line,sizeof(line),"LDGF_SEMANTIC event=%s device=%llu generation=%llu accepted=%llu rejected=%llu presents=%llu complete=%llu partial=%llu failed=%llu unmarked=%llu resets=%llu surface_samples=%llu surface_pairs=%llu surface_rejected=%llu observer_only=1 gpu_copies=0 hud_phase_certified=0",
      event,(unsigned long long)id,(unsigned long long)b.observer.generation(),(unsigned long long)s.accepted,(unsigned long long)s.rejected,(unsigned long long)s.presents,(unsigned long long)s.complete,(unsigned long long)s.partial,(unsigned long long)s.failed,(unsigned long long)s.unmarked,(unsigned long long)s.resets,
      (unsigned long long)b.metadataSamples,
      (unsigned long long)b.metadataPairs,
      (unsigned long long)b.metadataRejected);
    bridge_util::Logger::info(line);
  } catch(...) {}
}
inline HRESULT activate(uint64_t id,IDirect3DDevice9* device,uint32_t version) noexcept {
  if(!id||!device||version!=wire::version)return E_INVALIDARG;
  try {
    auto [it,inserted]=states().try_emplace(id,device,id);
    if(it->second.device!=device)return E_UNEXPECTED;
    if(inserted)report(id,it->second,"activate");
    return S_OK;
  }catch(...){return E_OUTOFMEMORY;}
}
inline void submit(uint64_t id,const void* bytes,size_t size) noexcept {
  auto it=states().find(id);if(it==states().end())return;
  auto& b=it->second;
  wire::Marker m{};
  const bool decoded=wire::decode(static_cast<const uint8_t*>(bytes),size,m);
  if(!decoded||!b.observer.marker(m)){
    b.surfaces.clear();
    const auto n=b.observer.stats().rejected;
    if(n<=4||(n%120)==0)report(id,b,"reject");
    return;
  }
  if(m.kind==wire::Kind::Main||m.kind==wire::Kind::Invalidate){
    b.surfaces.clear();return;
  }
  if(m.kind!=wire::Kind::WorldDepth&&m.kind!=wire::Kind::SceneBeforeHud)
    return;
  const auto sample=inspect(b,m);
  ++b.metadataSamples;
  if(!sample.valid()){++b.metadataRejected;b.surfaces.clear();return;}
  if(m.kind==wire::Kind::WorldDepth)b.surfaces.depth=sample;
  else {
    b.surfaces.beforeHud=sample;
    if(b.surfaces.candidate())++b.metadataPairs;
    else ++b.metadataRejected;
  }
}
inline void present(uint64_t id,HRESULT hr) noexcept {
  auto it=states().find(id); if(it==states().end())return;
  it->second.observer.present(hr==D3D_OK);
  it->second.surfaces.clear();
  const auto s=it->second.observer.stats();
  if(s.presents<=3||(s.presents%120)==0)report(id,it->second,"present");
}
inline void swapPresent(IDirect3DDevice9* device,IDirect3DSwapChain9* swap,HRESULT hr) noexcept {
  if(states().empty()||!device||!swap)return;
  for(auto& entry:states())if(entry.second.device==device){
    IDirect3DSwapChain9* primary=nullptr;
    const HRESULT result=device->GetSwapChain(0,&primary);
    const bool same=SUCCEEDED(result)&&primary==swap;
    if(primary)primary->Release();
    if(same)present(entry.first,hr);
    else if(FAILED(result)){entry.second.observer.invalidate();entry.second.surfaces.clear();}
    return;
  }
}
inline void reset(uint64_t id) noexcept {
  auto it=states().find(id); if(it==states().end())return;
  it->second.observer.reset();it->second.surfaces.clear();report(id,it->second,"reset");
}
inline void destroy(uint64_t id) noexcept {
  auto it=states().find(id);if(it==states().end())return;
  report(id,it->second,"destroy"); states().erase(it);
}
}
