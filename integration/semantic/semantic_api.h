#pragma once
#include <unknwn.h>
#include <cstdint>
namespace ldgf::semantic {
inline constexpr GUID streamGuid={0xb194fd29,0x0b2d,0x4c61,{0x8f,0x1c,0x93,0xe0,0x43,0x47,0xf0,0x1a}};
// QI on the matched LDB device. Activate once outside the render hot path.
// Submit must execute on the actual device-command producer in render order.
// A successful Submit acknowledges transport publication, not Host acceptance.
struct IBoundaryStream : IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetBinding(uint32_t* version,uint64_t* device)=0;
  virtual HRESULT STDMETHODCALLTYPE Activate()=0;
  virtual HRESULT STDMETHODCALLTYPE Submit(const void* bytes,uint32_t size)=0;
};
}
