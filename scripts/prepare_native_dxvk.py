"""Prepare isolated, pinned DXVK x86 experiment. No LDB source or binary."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import shutil
from prepare_research import ROOT, require_source
BASE="2b1a284f8453baa2bd193709b67e5183074c74ba"
def replace(text, old, new):
    if text.count(old)!=1: raise RuntimeError("DXVK source anchor mismatch: "+old[:100])
    return text.replace(old,new,1)
def prepare(src):
    require_source(src,BASE)
    d=src/"src/d3d9"
    shutil.copy2(ROOT/"integration/native_dxvk/native_api.h",d/"ldgf_native_api.h")
    shutil.copy2(ROOT/"integration/native_dxvk/depth_snapshot.inc",d/"ldgf_depth_snapshot.inc")
    def edit(name,changes):
        p=d/name;s=p.read_text(encoding="utf-8")
        for old,new in changes:s=replace(s,old,new)
        p.write_text(s,encoding="utf-8")
    edit("d3d9_device.h",[
        ('#include "d3d9_include.h"','#include "d3d9_include.h"\n#include "ldgf_native_api.h"'),
        ('    const Rc<DxvkDevice>& GetDXVKDevice() {','    uint32_t LdgfMark(uint32_t view, ldgf_native::Info* out);\n    uint32_t LdgfQuery(ldgf_native::Info* out);\n    void LdgfInvalidate();\n\n    const Rc<DxvkDevice>& GetDXVKDevice() {'),
        ('    // m_state should be declared last','    ldgf_native::Info m_ldgfInfo{};\n    Rc<DxvkImage> m_ldgfDepth;\n\n    // m_state should be declared last')])
    p=d/"d3d9_device.cpp";s=p.read_text()
    s=replace(s,"    if (riid == __uuidof(IDxvkD3D8Bridge)) {",'''    // Private identity capability. Caller still owns the device lifetime.
    const GUID ldgfGuid = {0x6d0fcb83,0x10c1,0x4ef9,{0x9c,0x52,0x62,0x1a,0x91,0x73,0x21,0x48}};
    if (riid == ldgfGuid) {
      *ppvObject = ref(this);
      return S_OK;
    }

    if (riid == __uuidof(IDxvkD3D8Bridge)) {''')
    s=replace(s,'    Logger::info("Device reset");','    LdgfInvalidate();\n    Logger::info("Device reset");')
    s=replace(s,'    HRESULT hr = ResetSwapChain(pPresentationParameters, pFullscreenDisplayMode);','    LdgfInvalidate();\n    HRESULT hr = ResetSwapChain(pPresentationParameters, pFullscreenDisplayMode);')
    p.write_text(s+'\n#include "ldgf_depth_snapshot.inc"\n')
    edit("d3d9_swapchain.cpp",[
        ('      m_wctx->frameId += 1;','''      m_wctx->frameId += 1;
      // Queue admission, not WSI completion. Only implicit native chain.
      if (this == m_parent->m_implicitSwapchain.ptr() &&
          (status == VK_SUCCESS || status == VK_SUBOPTIMAL_KHR))
        ++m_parent->m_ldgfInfo.presentQueued;''')])
    p=d/"d3d9_main.cpp";s=p.read_text()
    p.write_text(s+'''
#include "d3d9_device.h"
namespace {
  const GUID ldgfGuid = {0x6d0fcb83,0x10c1,0x4ef9,{0x9c,0x52,0x62,0x1a,0x91,0x73,0x21,0x48}};
  template<class F> uint32_t ldgfCall(void* opaque, ldgf_native::Info* out, F fn) {
    if (!opaque || !out || out->size != sizeof(*out) || out->version != ldgf_native::Version) return 0;
    auto* device = static_cast<IDirect3DDevice9*>(opaque);
    IDirect3DDevice9* verified = nullptr;
    if (FAILED(device->QueryInterface(ldgfGuid,reinterpret_cast<void**>(&verified))) || !verified) return 0;
    // Do not cast an unknown wrapper, even if it forwards the capability.
    uint32_t result=0;
    if (verified == device) {
      try { result=fn(static_cast<dxvk::D3D9DeviceEx*>(verified)); } catch (...) {}
    }
    verified->Release();
    return result;
  }
}
extern "C" DLLEXPORT uint32_t __cdecl LdgfNativeMarkV1(void* device,uint32_t view,ldgf_native::Info* out) {
  return ldgfCall(device,out,[&](auto* d){return d->LdgfMark(view,out);});
}
extern "C" DLLEXPORT uint32_t __cdecl LdgfNativeQueryV1(void* device,ldgf_native::Info* out) {
  return ldgfCall(device,out,[&](auto* d){return d->LdgfQuery(out);});
}
''')
    p=d/"d3d9.def";p.write_text(p.read_text()+"\n  LdgfNativeMarkV1\n  LdgfNativeQueryV1\n")
    return {str(p.relative_to(src)):hashlib.sha256(p.read_bytes()).hexdigest() for p in
            (d/"d3d9_device.h",d/"d3d9_device.cpp",d/"d3d9_swapchain.cpp",d/"d3d9_main.cpp",d/"d3d9.def",d/"ldgf_native_api.h",d/"ldgf_depth_snapshot.inc")}
def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("--source",type=Path,default=ROOT/".research/sources/dxvk");p.add_argument("--manifest",type=Path,required=True)
    a=p.parse_args();result=prepare(a.source.resolve())
    a.manifest.write_text(json.dumps({"base":BASE,"scope":"x86 native diagnostic depth and implicit swapchain admission; not FG","patched_sha256":result},indent=2)+"\n")
if __name__=="__main__":main()
