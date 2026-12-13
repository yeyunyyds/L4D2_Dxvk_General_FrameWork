#!/usr/bin/env python3
"""Verify and package ONE matched C03 x86 producer / x64 Host research pair.

No releases, network, game installs, Asteria Layer binaries or original
engine files. CI compile/link receipts are not evidence of generated Present.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[2]
TOGGLES = (
    b"F7PreHudCapture=0",
    b"F7ShadowDraw=0",
    b"F7ShadowAlphaJoin=0",
    b"F7DisplayResidual=0",
    b"F7C03TicketBind=0",
    b"F7EarlyConvert=0",
    b"F7GpuOrderedFast=0",
)


def machine(blob: bytes) -> int:
    if len(blob) < 0x100 or blob[:2] != b"MZ":
        raise ValueError("missing PE DOS header")
    offset = struct.unpack_from("<I", blob, 0x3C)[0]
    if offset + 6 > len(blob) or blob[offset : offset + 4] != b"PE\0\0":
        raise ValueError("missing PE NT signature")
    return struct.unpack_from("<H", blob, offset + 4)[0]


def package(f7: bytes, host: bytes, ini: bytes, source_sha: str,
            bridge_sha: str) -> dict[str, bytes]:
    lock = json.loads((ROOT / "integration/ldb/host-extension-adapter.lock.json").read_text())
    if bridge_sha != lock["commit"]:
        raise ValueError("Host runtime differs from the pinned custom Bridge adapter")
    if len(source_sha) != 40 or any(c not in "0123456789abcdef" for c in source_sha):
        raise ValueError("source SHA must be an exact lowercase Git commit ID")
    if machine(f7) != 0x14C or machine(host) != 0x8664:
        raise ValueError("cross-architecture LDGF F7/Host binary mixup")
    if b"LDGF_F7_ALPHA_TAIL_AUDIT" not in f7:
        raise ValueError("x86 producer lacks the real C03 alpha candidate stage")
    if b"LDGF_C03_LAYER_CONSUMER" not in host or b"LDGF_C03_SHADOW_HOOK" not in host:
        raise ValueError("x64 Host lacks integrated C03 Layer/Shadow code")
    for key in TOGGLES:
        if ini.count(key) != 1:
            raise ValueError("missing/duplicated default-off research toggle: " + key.decode())
    files = {
        "payload/bin/neko/plugins/LDGFF7Stage.dll": f7,
        "payload/bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll": host,
        "payload/bin/.l4d2bridge/HostPlugins/hostplugin.ini": ini,
        "LICENSE": (ROOT / "LICENSE").read_bytes(),
    }
    manifest = {
        "schema": 1,
        "identity": "LDGF-C03-x86-x64-unified-research",
        "source_commit": source_sha,
        "pinned_bridge_adapter": bridge_sha,
        "game_tested": False,
        "generated_present_proven": False,
        "native_layer_submit_enabled": False,
        "shadow_draw_default_on": False,
        "bundled": {name: hashlib.sha256(blob).hexdigest()
                    for name, blob in sorted(files.items())},
    }
    files["MANIFEST.json"] = (json.dumps(manifest, sort_keys=True, indent=2) + "\n").encode()
    files["README.txt"] = (
        "LDGF C03 RESEARCH BUNDLE (NOT AN FSR3 RELEASE)\n"
        "This archive pairs exact-commit native x86 F7 and x64 Host builds.\n"
        "It does not include or replace DangoMusic, Bridge, DXVK or Asteria.\n"
        "Paths under payload/ are the known research HostPlugins layout.\n"
        "Back up before installing; the pinned custom Bridge adapter is required.\n"
        "C03 Shadow, native Layer ticket, PreHUD and private GPU pilots are OFF.\n"
        "A successful build/load test is not a live-game, HUD or generated\n"
        "frame validation. Do not enable native FFX Submit from this bundle.\n"
        f"Source commit: {source_sha}\n"
        f"Pinned Bridge adapter: {bridge_sha}\n"
    ).encode()
    checks = [f"{hashlib.sha256(blob).hexdigest()}  {name}"
              for name, blob in sorted(files.items())]
    files["SHA256SUMS.txt"] = ("\n".join(checks) + "\n").encode()
    return files


def write_zip(destination: Path, files: dict[str, bytes]) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, "w") as archive:
        for path, data in sorted(files.items()):
            # Stable metadata makes the exact same compiled binaries reproducible.
            info = zipfile.ZipInfo(path, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            archive.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED,
                             compresslevel=9)
    with zipfile.ZipFile(destination) as archive:
        if len(archive.namelist()) != len(files) or set(archive.namelist()) != set(files):
            raise RuntimeError("unexpected ZIP members")
        for name, data in files.items():
            if archive.read(name) != data:
                raise RuntimeError("corrupted packaged input: " + name)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--f7", type=Path, required=True)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--ini", type=Path, required=True)
    parser.add_argument("--source-sha", required=True)
    parser.add_argument("--bridge-sha", required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    files = package(args.f7.read_bytes(), args.host.read_bytes(),
                    args.ini.read_bytes(), args.source_sha, args.bridge_sha)
    write_zip(args.out, files)
    print(f"LDGF C03 unified research files={len(files)} bytes={args.out.stat().st_size}"
          f" sha256={hashlib.sha256(args.out.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
