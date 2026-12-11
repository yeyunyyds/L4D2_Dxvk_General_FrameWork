#!/usr/bin/env python3
"""Pack ONLY already-built x86 F7 producer, x64 phase Host and its INI."""
from __future__ import annotations
import argparse
import hashlib
from pathlib import Path
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[2]

def machine(blob: bytes) -> int:
    if len(blob) < 0x100 or blob[:2] != b"MZ":
        raise ValueError("not a PE binary")
    off = struct.unpack_from("<I", blob, 0x3c)[0]
    if off + 6 > len(blob) or blob[off:off + 4] != b"PE\x00\x00":
        raise ValueError("invalid PE header")
    return struct.unpack_from("<H", blob, off + 4)[0]

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--dango", type=Path, required=True)
    p.add_argument("--host", type=Path, required=True)
    p.add_argument("--ini", type=Path, required=True)
    p.add_argument("--license-dir", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    a = p.parse_args()
    dango, host, ini = a.dango.read_bytes(), a.host.read_bytes(), a.ini.read_bytes()
    if machine(dango) != 0x14C:
        raise RuntimeError("F7 DangoMusic producer is not PE32 x86")
    if machine(host) != 0x8664:
        raise RuntimeError("PhaseSurface Host is not PE32+ x64")
    if b"DANGO_LDGF_F7_BRIDGE_PILOT_V1" not in dango:
        raise RuntimeError("DangoMusic source artifact is NOT the F7 research producer")
    if b"LDGF_F7_STAGE_CONFIG" not in host or b"LDGF_F7_STAGE_READ" not in host:
        raise RuntimeError("Host binary does not contain the F7 read-only observer")
    if b"F7StageProbe=1" not in ini:
        raise RuntimeError("Host INI does not enable the F7 stage probe")
    files = {
        "payload/bin/neko/plugins/L4D2DangoMusic.dll": dango,
        "payload/bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll": host,
        "payload/bin/.l4d2bridge/HostPlugins/hostplugin.ini": ini,
    }
    for fname in ("Install-F7Research.cmd", "Install-F7Research.ps1",
                  "Restore-F7Research.cmd", "Restore-F7Research.ps1", "README.txt"):
        files[fname] = (ROOT / "scripts/f7-unified" / fname).read_bytes()
    for fname in ("LICENSE", "NOTICE.md", "DISCLAIMER.md"):
        files["ThirdParty/DangoMusic-" + fname] = (a.license_dir / fname).read_bytes()
    files["ThirdParty/LDGF-LICENSE"] = (ROOT / "LICENSE").read_bytes()
    checks = []
    for path, value in sorted(files.items()):
        checks.append(f"{hashlib.sha256(value).hexdigest()}  {path}")
    files["SHA256SUMS.txt"] = ("\n".join(checks) + "\n").encode()
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(a.out, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path, value in sorted(files.items()):
            z.writestr(path, value)
    with zipfile.ZipFile(a.out) as z:
        assert set(z.namelist()) == set(files)
        for path, original in files.items():
            if z.read(path) != original:
                raise RuntimeError(f"archive mismatch: {path}")
    print(f"ONE F7 package: {a.out.name}, files={len(files)}, "
          f"bytes={a.out.stat().st_size}")
    print(f"SHA256: {hashlib.sha256(a.out.read_bytes()).hexdigest()}")

if __name__ == "__main__":
    main()
