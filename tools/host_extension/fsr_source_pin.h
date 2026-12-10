// SPDX-License-Identifier: MIT
#pragma once
// Explicit DXVK native-source COM ownership through GPU fence retirement.
// Intentionally NO automatic destructor Release: when a Vulkan submission
// fails ambiguously or never retires, the source owners must be quarantined
// along with the VkImage/command buffers, even if the Snapshot C++ object
// is destroyed. Only call release() AFTER every dependent GPU fence retires.
namespace ldgf_fsr_source_pin {
template<class Surface,class Interop> class Pin {
 Surface* surface_=nullptr;
 Interop* texture_=nullptr;
public:
 Pin()=default;
 Pin(const Pin&)=delete;
 Pin& operator=(const Pin&)=delete;
 bool hold(Surface* surface,Interop* texture) noexcept {
  if(surface_||texture_||!surface||!texture)return false;
  surface->AddRef();
  texture->AddRef();
  surface_=surface;texture_=texture;
  return true;
 }
 bool retained()const noexcept{return surface_&&texture_;}
 void release()noexcept {
  if(texture_)texture_->Release();
  if(surface_)surface_->Release();
  texture_=nullptr;surface_=nullptr;
 }
 // If an ambiguous Vulkan submission outlives a Snapshot object,
 // intentionally do not Release. The device owner must retire first.
};
} // namespace ldgf_fsr_source_pin
