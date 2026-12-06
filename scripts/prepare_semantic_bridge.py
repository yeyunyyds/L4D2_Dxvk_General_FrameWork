"""Apply opt-in semantic observer transport to the already pinned GF source fixture.
No leaked engine source, no release publication, no change to default preparation.
Every edit is exact-anchor checked and source receipts are re-fingerprinted.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
from prepare_ldb_capture import ROOT, digest

def patch(root):
    src=root/'bridge/src'
    touched=set()
    def edit(rel,old,new,count=1):
        p=src/rel
        s=p.read_text(encoding='utf-8')
        if s.count(old)!=count:
            raise RuntimeError(f'{rel}: expected {count} anchors, found {s.count(old)}: {old[:100]}')
        p.write_text(s.replace(old,new),encoding='utf-8',newline='\n')
        touched.add(p)
    edit('util/util_commands.h','    Bridge_TestReadbackRecovery = 0xff00,',
         '    Bridge_TestReadbackRecovery = 0xff00,\n    LdbSemantic_Hello = 0x1e30,\n    LdbSemantic_Marker = 0x1e31,')
    edit('util/util_commands.h','    case Bridge_TestReadbackRecovery: return "Bridge_TestReadbackRecovery";',
         '    case Bridge_TestReadbackRecovery: return "Bridge_TestReadbackRecovery";\n    case LdbSemantic_Hello: return "LdbSemantic_Hello";\n    case LdbSemantic_Marker: return "LdbSemantic_Marker";')
    # C32 intentionally leaves both as synchronous publication boundaries (no response wait for Marker).
    edit('client/d3d9_device.h','  /*** IUnknown methods ***/','  HRESULT submitSemantic(const void* bytes, uint32_t size, bool hello);\n  /*** IUnknown methods ***/')
    edit('client/d3d9_device.cpp','#include "d3d9_device.h"','#include "d3d9_device.h"\n#include "semantic/semantic_client.h"')
    edit('client/d3d9_device.cpp','  return E_NOINTERFACE;\n}\n\ntemplate<bool EnableSync>\nULONG Direct3DDevice9Ex_LSS<EnableSync>::AddRef()',
         '''  if (riid == ldgf::semantic::streamGuid) {
    try { *ppvObj = new ldgf::semantic::ClientBoundaryStream<Direct3DDevice9Ex_LSS<EnableSync>>(this); }
    catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    return S_OK;
  }
  return E_NOINTERFACE;
}

template<bool EnableSync>
HRESULT Direct3DDevice9Ex_LSS<EnableSync>::submitSemantic(const void* bytes, uint32_t size, bool hello) try {
  BRIDGE_DEVICE_LOCKGUARD();
  if (!gbBridgeRunning.load(std::memory_order_acquire)) return D3DERR_DEVICELOST;
  uint32_t uid=0;
  {
    ClientMessage c(hello ? Commands::LdbSemantic_Hello : Commands::LdbSemantic_Marker, getId());
    uid=static_cast<uint32_t>(c.get_uid());
    if (hello) c.send_data(ldgf::semantic::wire::version);
    else c.send_data(size, bytes);
    if (c.finish() != Result::Success) return D3DERR_DEVICELOST;
  }
  if (!hello) return S_OK;
  WAIT_FOR_SERVER_RESPONSE("LdbSemantic_Hello", D3DERR_DEVICELOST, uid);
  const HRESULT result=static_cast<HRESULT>(DeviceBridge::get_data());
  DeviceBridge::pop_front();
  return result;
} catch (const BridgeReadFailure&) { return D3DERR_DEVICELOST; }

template<bool EnableSync>
ULONG Direct3DDevice9Ex_LSS<EnableSync>::AddRef()''')
    edit('server/main.cpp','#include "frame_generation.h"','#include "frame_generation.h"\n#include "semantic/semantic_host.h"')
    edit('server/main.cpp','      case IDirect3D9Ex_CreateDeviceEx:',
         '''      case LdbSemantic_Hello:
      {
        GET_RES(pD3DDevice, gpD3DDevices);
        const uint32_t version=DeviceBridge::get_data();
        const HRESULT result=ldgf::semantic::host::activate(rpcHeader.pHandle,pD3DDevice,version);
        ServerMessage response(Commands::Bridge_Response,currentUID);
        response.send_data(result);
        break;
      }
      case LdbSemantic_Marker:
      {
        void* packet=nullptr;
        const auto size=DeviceBridge::get_data(&packet);
        ldgf::semantic::host::submit(rpcHeader.pHandle,packet,size);
        break;
      }
      case IDirect3D9Ex_CreateDeviceEx:''')
    edit('server/main.cpp','        safeDestroy(pD3DDevice, pD3DDeviceHandle);',
         '        ldgf::semantic::host::destroy(pD3DDeviceHandle);\n        safeDestroy(pD3DDevice, pD3DDeviceHandle);')
    edit('server/main.cpp','        ldb_fg::beforeReset(pD3DDevice);',
         '        ldgf::semantic::host::reset(rpcHeader.pHandle);\n        ldb_fg::beforeReset(pD3DDevice);',2)
    edit('server/main.cpp','        ldb_capture::afterPresent(pD3DDevice, currentUID, hresult);',
         '        ldb_capture::afterPresent(pD3DDevice, currentUID, hresult);\n        ldgf::semantic::host::present(rpcHeader.pHandle,hresult);')
    edit('server/main.cpp','        if (pD3DDeviceForFg) pD3DDeviceForFg->Release();',
         '        ldgf::semantic::host::swapPresent(pD3DDeviceForFg,pSwapChain,hresult);\n        if (pD3DDeviceForFg) pD3DDeviceForFg->Release();')
    # Preserve relative include path used by frame_coordinator.h.
    for role,names in [('client',['frame_coordinator.h','semantic_wire.h','semantic_api.h','semantic_client.h']),
                       ('server',['frame_coordinator.h','semantic_wire.h','boundary_observer.h','semantic_host.h'])]:
        folder=src/role
        for name in names:
            dest=folder/'semantic'/name
            dest.parent.mkdir(exist_ok=True)
            shutil.copy2(ROOT/'integration/semantic'/name,dest);touched.add(dest)
        dest=folder/'ldb'/'camera_state.h'
        dest.parent.mkdir(exist_ok=True)
        shutil.copy2(ROOT/'integration/ldb/camera_state.h',dest);touched.add(dest)
    receipt_path=root/'capture-source.json'
    receipt=json.loads(receipt_path.read_text())
    receipt['semantic_observer_only']=True
    receipt['semantic_sources_sha256']={str(p.relative_to(root)).replace('\\','/'):digest(p) for p in sorted(touched)}
    receipt.pop('build_fingerprint',None)
    receipt['build_fingerprint']=hashlib.sha256(json.dumps(receipt,sort_keys=True).encode()).hexdigest()
    receipt_path.write_text(json.dumps(receipt,indent=2)+'\n')
    subprocess.run(['git','-C',str(root),'add','.'],check=True)
    subprocess.run(['git','-C',str(root),'-c','user.name=LDGF','-c','user.email=ldgf@local.invalid','commit','-qm','Semantic observer fixture'],check=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',type=Path,default=ROOT/'.research/semantic-bridge-source')
    args=p.parse_args(); output=args.output.resolve()
    subprocess.run(['python',str(ROOT/'scripts/prepare_ldb_capture.py'),'--output',str(output)],check=True)
    patch(output)
