#pragma once
#include "semantic_api.h"
#include "semantic_wire.h"
#include <atomic>
#include <new>
namespace ldgf::semantic {
template<class Device> class ClientBoundaryStream final : public IBoundaryStream {
  std::atomic<ULONG> refs_{1};
  Device* device_;
  std::atomic<bool> active_{false};
public:
  explicit ClientBoundaryStream(Device* d):device_(d){device_->AddRef();}
  ~ClientBoundaryStream(){device_->Release();}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
    if(!out)return E_POINTER;
    *out=nullptr;
    if(iid==IID_IUnknown)return device_->QueryInterface(iid,out);
    if(iid!=streamGuid)return E_NOINTERFACE;
    *out=static_cast<IBoundaryStream*>(this); AddRef(); return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override {return ++refs_;}
  ULONG STDMETHODCALLTYPE Release() override {const auto n=--refs_;if(!n)delete this;return n;}
  HRESULT STDMETHODCALLTYPE GetBinding(uint32_t* version,uint64_t* device) override {
    if(!version||!device)return E_POINTER;
    *version=wire::version; *device=device_->getId(); return S_OK;
  }
  HRESULT STDMETHODCALLTYPE Activate() override {
    if(active_.load(std::memory_order_acquire))return S_OK;
    const HRESULT hr=device_->submitSemantic(nullptr,0,true);
    if(SUCCEEDED(hr))active_.store(true,std::memory_order_release);
    return hr;
  }
  HRESULT STDMETHODCALLTYPE Submit(const void* bytes,uint32_t size) override {
    if(!active_.load(std::memory_order_acquire))return E_UNEXPECTED;
    if(!bytes)return E_POINTER;
    if(size<wire::headerBytes||size>wire::maxBytes)return E_INVALIDARG;
    wire::Packet owned{}; std::memcpy(owned.bytes.data(),bytes,size);
    wire::Marker marker{};
    if(!wire::decode(owned.bytes.data(),size,marker)||marker.key.device!=device_->getId())return E_INVALIDARG;
    return device_->submitSemantic(owned.bytes.data(),size,false);
  }
};
}
