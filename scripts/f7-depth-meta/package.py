#!/usr/bin/env python3
"""Direct-root F7 research bundle; no install script or redundant compilation."""
from pathlib import Path
import argparse,hashlib,struct,zipfile
ROOT=Path(__file__).resolve().parents[2]
def check(blob,arch,tag):
    if len(blob)<512 or blob[:2]!=b"MZ": raise ValueError("not PE")
    off=struct.unpack_from("<I",blob,0x3c)[0]
    if blob[off:off+4]!=b"PE\x00\x00" or struct.unpack_from("<H",blob,off+4)[0]!=arch or tag not in blob:
        raise ValueError("wrong architecture or missing research marker")
def main():
    p=argparse.ArgumentParser()
    for n in ("dango","host","ini","licenses","out"):p.add_argument("--"+n,required=True,type=Path)
    a=p.parse_args()
    d,h,i=a.dango.read_bytes(),a.host.read_bytes(),a.ini.read_bytes()
    check(d,0x14c,b"DANGO_LDGF_F7_BRIDGE_PILOT_V1")
    check(h,0x8664,b"LDGF_F7_IMAGE_META schema=2")
    if b"LDGF_F7_COPY_PREFLIGHT" not in h or b"gpu_copy_submitted=0" not in h:
        raise ValueError("Host gate not fail-closed")
    if b"F7StageProbe=1" not in i or b"WirePresent=0" not in i:
        raise ValueError("Host research config mismatch")
    files={
      "bin/neko/plugins/L4D2DangoMusic.dll":d,
      "bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll":h,
      "bin/.l4d2bridge/HostPlugins/hostplugin.ini":i,
      "README-F7-DEPTH-META.txt":(ROOT/"scripts/f7-depth-meta/README.txt").read_bytes(),
      "Licenses/LDGF-LICENSE":(ROOT/"LICENSE").read_bytes()
    }
    for n in ("LICENSE","NOTICE.md","DISCLAIMER.md"):
        files["Licenses/DangoMusic-"+n]=(a.licenses/n).read_bytes()
    files["SHA256SUMS.txt"]=("\n".join(hashlib.sha256(b).hexdigest()+"  "+n for n,b in sorted(files.items()))+"\n").encode()
    a.out.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(a.out,"w",compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
        for n,b in sorted(files.items()):z.writestr(n,b)
    with zipfile.ZipFile(a.out) as z:
        assert all(z.read(n)==b for n,b in files.items())
    print("Single direct-root ZIP",a.out,a.out.stat().st_size)
if __name__=="__main__":main()
