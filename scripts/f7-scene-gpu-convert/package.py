#!/usr/bin/env python3
"""Direct-root F7 scene-only GPU converter research producer and Host."""
from pathlib import Path
import argparse,struct,hashlib,zipfile
ROOT=Path(__file__).resolve().parents[2]
def check(blob,arch,marker):
 if len(blob)<512 or blob[:2]!=b'MZ':raise ValueError('not PE')
 off=struct.unpack_from('<I',blob,0x3c)[0]
 if blob[off:off+4]!=b'PE\x00\x00' or struct.unpack_from('<H',blob,off+4)[0]!=arch or marker not in blob:
  raise ValueError('wrong platform or missing research marker')
def main():
 p=argparse.ArgumentParser()
 for key in ('plugin','host','sdk','ini','minhook-license','out'):p.add_argument('--'+key,required=True,type=Path)
 a=p.parse_args()
 prod=a.plugin.read_bytes();host=a.host.read_bytes();sdk=a.sdk.read_bytes();ini=a.ini.read_bytes()
 check(prod,0x14c,b'LDGF_F7_ENGINE_CAMERA_BIND schema=1')
 check(host,0x8664,b'LDGF_F7_SCENE_GPU_CONFIG schema=1')
 check(sdk,0x8664,b'LdgfFsrGetSceneInterface')
 if b'LDGF_F7_SDK_CONFIG schema=1' not in host or b'LDGF_F7_SDK_OFFSCREEN schema=1' not in host or b'LDGF_F7_SDK_CREATE_AUDIT schema=1' not in host or b'LDGF_F7_SDK_OUTPUT_SAMPLE schema=1' not in host or b'LDGF_F7_PRIVATE_COMPOSE schema=1' not in host or b'LDGF_F7_SDK_QUALITY schema=1' not in host or b'LDGF_F7_SDK_TIMING schema=1' not in host or b'LDGF_FSR_INTEGRATED_GATE schema=1' not in host:
  raise ValueError('Host lacks real private SDK offscreen path')
 if b'LDGF_F7_GPU_COPY schema=2' not in host or b'LDGF_F7_SCENE_GPU_CONVERT schema=2' not in host or b'LDGF_F7_SCENE_REFUSED schema=2' not in host or b'LDGF_F7_GPU_CONSUME schema=2' not in host or b'LDGF_F7_SCENE_COLOR_PIN schema=1' not in host or b'LDGF_F7_GPU_CONSUMER_REFUSED schema=1' not in host:
  raise ValueError('Host does not include GPU fail-closed path')
 if b'F7GpuSnapshot=1' not in ini or b'F7StageProbe=1' not in ini or b'F7DepthTemporal=1' not in ini or b'F7CameraAudit=1' not in ini or b'F7AdjacentMotion=1' not in ini or b'F7SceneGpuConvert=1' not in ini or b'F7SceneSdkPrivate=1' not in ini:
  raise ValueError('research snapshot disabled')
 files={
  'bin/neko/plugins/LDGFF7Stage.dll':prod,
  'bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll':host,
  'bin/.l4d2bridge/HostPlugins/LDGFFsrTrial64.dll':sdk,
  'bin/.l4d2bridge/HostPlugins/hostplugin.ini':ini,
  'README-FSR3-INTEGRATED-GATES.txt':(ROOT/'scripts/f7-scene-gpu-convert/README.txt').read_bytes(),
  'Analyze-F7-One-Run.py':(ROOT/'scripts/f7-scene-gpu-convert/analyze_one_run.py').read_bytes(),
  'Licenses/LDGF-LICENSE':(ROOT/'LICENSE').read_bytes(),
  'Licenses/MinHook-LICENSE':a.minhook_license.read_bytes()
 }
 files['SHA256SUMS.txt']=('\n'.join(hashlib.sha256(b).hexdigest()+'  '+n for n,b in sorted(files.items()))+'\n').encode()
 a.out.parent.mkdir(parents=True,exist_ok=True)
 with zipfile.ZipFile(a.out,'w',zipfile.ZIP_DEFLATED,compresslevel=9) as z:
  for n,b in sorted(files.items()):z.writestr(n,b)
 with zipfile.ZipFile(a.out) as z:
  assert all(z.read(n)==b for n,b in files.items())
  assert not any('Dango' in n for n in z.namelist())
 print('F7 official FSR3 unified output, quality, private composition and Present gate pilot:',a.out,a.out.stat().st_size)
if __name__=='__main__':main()
