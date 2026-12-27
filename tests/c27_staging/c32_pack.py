# SPDX-License-Identifier: MIT
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import hashlib, struct
base=Path("LDGF-C31-integration-bin.zip")
if hashlib.sha256(base.read_bytes()).hexdigest()!="9890bc0a9902923b10331997bdd80070989141cd5e22130a59edfdd6856ed772":
    raise ValueError("C31 digest")
dll=Path("LDGFStudioObserver.dll").read_bytes()
off=struct.unpack_from("<I",dll,60)[0]
if dll[off:off+6]!=b"PE\0\0\x4c\x01" or not all(t in dll for t in (b"GetL4NPluginInstance",b"LDGF_C32_STUDIO")):
    raise ValueError("observer")
with ZipFile(base) as z:
    files={k:z.read(k) for k in z.namelist()}
files["bin/neko/plugins/LDGFStudioObserver.dll"]=dll
out=Path("LDGF-C32-studio-bin.zip")
with ZipFile(out,'x',ZIP_DEFLATED) as z:
    for k,v in files.items():z.writestr(k,v)
with ZipFile(out) as z:
    if len(files)!=7 or z.namelist()!=list(files) or any(z.read(k)!=v for k,v in files.items()):raise ValueError("archive")
print("C32_BIN files=7 base=C31 game_capture=0 generated_present=0 sha256="+hashlib.sha256(out.read_bytes()).hexdigest())
