#pragma once
#include "boundary_observer.h"
#include <d3d9.h>
#include <map>
#include <cstdio>
#include "log/log.h"
namespace ldgf::semantic::host {
struct Bound {
  IDirect3DDevice9* device;
  BoundaryObserver observer;
  Bound(IDirect3DDevice9* d,uint64_t id):device(d),observer(id){}
};
inline std::map<uint64_t,Bound>& states(){static std::map<uint64_t,Bound> s;return s;}
inline void report(uint64_t id,const Bound& b,const char* event) noexcept {
  try {
    const auto s=b.observer.stats();
    char line[512]{};
    std::snprintf(line,sizeof(line),"LDGF_SEMANTIC event=%s device=%llu generation=%llu accepted=%llu rejected=%llu presents=%llu complete=%llu partial=%llu failed=%llu unmarked=%llu resets=%llu observer_only=1",
      event,(unsigned long long)id,(unsigned long long)b.observer.generation(),(unsigned long long)s.accepted,(unsigned long long)s.rejected,(unsigned long long)s.presents,(unsigned long long)s.complete,(unsigned long long)s.partial,(unsigned long long)s.failed,(unsigned long long)s.unmarked,(unsigned long long)s.resets);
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
  auto it=states().find(id); if(it==states().end())return;
  if(!it->second.observer.packet(bytes,size)) {
    const auto n=it->second.observer.stats().rejected;
    if(n<=4||(n%120)==0)report(id,it->second,"reject");
  }
}
inline void present(uint64_t id,HRESULT hr) noexcept {
  auto it=states().find(id); if(it==states().end())return;
  it->second.observer.present(hr==D3D_OK);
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
    else if(FAILED(result))entry.second.observer.invalidate();
    return;
  }
}
inline void reset(uint64_t id) noexcept {
  auto it=states().find(id); if(it==states().end())return;
  it->second.observer.reset();report(id,it->second,"reset");
}
inline void destroy(uint64_t id) noexcept {
  auto it=states().find(id);if(it==states().end())return;
  report(id,it->second,"destroy"); states().erase(it);
}
}
