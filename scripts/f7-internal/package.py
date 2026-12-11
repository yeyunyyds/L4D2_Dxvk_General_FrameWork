#!/usr/bin/env python3
"""One directly extractable LDGF-only x86/x64 F7 diagnostic package."""
from pathlib import Path
import argparse,struct,hashlib,zipfile
ROOT=Path(__file__).resolve().parents[2]
def check_pe(blob,arch,needle):
 if len(blob)<512 or blob[:2]!=b"MZ":raise ValueError("missing MZ")
 off=struct.unpack_from("<I",blob,0x3c)[0]
 if blob[off:off+4]!=b"PE\x00\x00" or struct.unpack_from("<H",blob,off+4)[0]!=arch:
  raise ValueError("incorrect PE architecture")
 if needle not in blob:raise ValueError("wrong instrumented binary")
def main():
 p=argparse.ArgumentParser()
 for name in ("plugin","host","ini","minhook-license","out"):
  p.add_argument("--"+name,required=True,type=Path)
 a=p.parse_args()
 plugin=a.plugin.read_bytes();host=a.host.read_bytes();ini=a.ini.read_bytes()
 check_pe(plugin,0x14c,b"LDGF_F7_INTERNAL schema=1")
 check_pe(host,0x8664,b"LDGF_F7_IMAGE_META schema=2")
 if b"LDGF_F7_STAGE_READ schema=1" not in host or b"LDGF_F7_COPY_PREFLIGHT" not in host:
  raise RuntimeError("Host does not support the required F7 stage stream")
 if b"F7StageProbe=1" not in ini:raise RuntimeError("F7 Host INI disabled")
 entries={
  "bin/neko/plugins/LDGFF7Stage.dll":plugin,
  "bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll":host,
  "bin/.l4d2bridge/HostPlugins/hostplugin.ini":ini,
  "README-LDGF-F7.txt":(ROOT/"scripts/f7-internal/README.txt").read_bytes(),
  "Licenses/LDGF-LICENSE":(ROOT/"LICENSE").read_bytes(),
  "Licenses/MinHook-LICENSE":a.minhook_license.read_bytes(),
 }
 entries["SHA256SUMS.txt"]=("\n".join(hashlib.sha256(b).hexdigest()+"  "+n for n,b in sorted(entries.items()))+"\n").encode()
 a.out.parent.mkdir(parents=True,exist_ok=True)
 with zipfile.ZipFile(a.out,"w",zipfile.ZIP_DEFLATED,compresslevel=9) as z:
  for n,b in sorted(entries.items()):z.writestr(n,b)
 with zipfile.ZipFile(a.out) as z:
  if not all(z.read(n)==b for n,b in entries.items()):raise RuntimeError("ZIP roundtrip mismatch")
  if any("Dango" in n for n in z.namelist()):raise RuntimeError("DangoMusic must not be bundled")
 print("LDGF-only direct ZIP:",a.out,"size",a.out.stat().st_size)
if __name__=="__main__":main()
