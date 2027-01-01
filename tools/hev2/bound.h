// SPDX-License-Identifier: MIT
#pragma once
#include <hev2.h>
#include <ldb_gpu.h>
#include "inputs.h"
namespace ldgf::hev2 {
// BeforePresent snapshot of CURRENT bindings, not a guarantee of pre-UI pixels.
// Only a synchronous reader may borrow them. Host owns accepted GPU leases.
using BoundRead=void (*)(const LDBEventV2&,const LDBGpuApi&,const core::Source&,
                        IDirect3DSurface9*,IDirect3DSurface9*);
inline bool readBound(const LDBEventV2& e,const LDBGpuApi& api,const Inputs& inputs,
                      BoundRead sink)noexcept{
 const auto key=inputs.source(e.deviceGeneration);
 if(!sink||e.kind!=LDB_BEFORE_PRESENT||!e.device||!e.deviceId||!e.renderFrameId||
    e.swapchain||!key.valid()||!Inputs::same(inputs.stage,inputs.camera)||
    inputs.camera.status!=ldgf_bridge::F7EngineCameraReady)return false;
 struct Guard {
  IDirect3DSurface9* p{};
  ~Guard(){if(p)p->Release();}
 } color,depth;
 if(e.device->GetRenderTarget(0,&color.p)!=S_OK||!color.p||
    e.device->GetDepthStencilSurface(&depth.p)!=S_OK||!depth.p||depth.p==color.p)return false;
 D3DSURFACE_DESC c{},z{};
 if(color.p->GetDesc(&c)!=S_OK||depth.p->GetDesc(&z)!=S_OK||
    c.Width!=key.width||c.Height!=key.height||z.Width!=c.Width||z.Height!=c.Height||
    c.MultiSampleType||z.MultiSampleType||c.Pool!=D3DPOOL_DEFAULT||z.Pool!=D3DPOOL_DEFAULT||
    c.Format!=D3DFMT_A8R8G8B8||z.Format!=D3DFMT_D24S8||
    !(c.Usage&D3DUSAGE_RENDERTARGET)||!(z.Usage&D3DUSAGE_DEPTHSTENCIL))return false;
 sink(e,api,key,color.p,depth.p);
 return true;
}
}
