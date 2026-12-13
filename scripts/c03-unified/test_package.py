#!/usr/bin/env python3
"""Pure offline reproducibility / unsafe bundle rejection for C03."""
import importlib.util
import json
from pathlib import Path
import struct
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    "c03_package", Path(__file__).with_name("package.py"))
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)


def pe(kind: int, marker: bytes) -> bytes:
    result = bytearray(512)
    result[0:2] = b"MZ"
    struct.pack_into("<I", result, 0x3C, 128)
    result[128:132] = b"PE\0\0"
    struct.pack_into("<H", result, 132, kind)
    result[256:256 + len(marker)] = marker
    return bytes(result)


def rejects(fn):
    try:
        fn()
    except (ValueError, RuntimeError):
        return
    raise AssertionError("expected strict C03 package rejection")


def main() -> None:
    lock = json.loads((ROOT / "integration/ldb/host-extension-adapter.lock.json").read_text())
    sha = "a" * 40
    f7 = pe(0x14C, b"LDGF_F7_ALPHA_TAIL_AUDIT")
    host = pe(0x8664, b"LDGF_C03_LAYER_CONSUMER|LDGF_C03_SHADOW_HOOK")
    ini = (ROOT / "tools/host_extension/hostplugin.ini").read_bytes()
    files = mod.package(f7, host, ini, sha, lock["commit"])
    assert files["MANIFEST.json"]
    manifest = json.loads(files["MANIFEST.json"])
    assert manifest["source_commit"] == sha
    assert manifest["pinned_bridge_adapter"] == lock["commit"]
    assert not manifest["game_tested"] and not manifest["generated_present_proven"]
    assert all(key in ini for key in mod.TOGGLES)
    rejects(lambda: mod.package(host, f7, ini, sha, lock["commit"]))
    rejects(lambda: mod.package(f7, host, ini, sha, "b" * 40))
    rejects(lambda: mod.package(f7, host, ini, "invalid", lock["commit"]))
    rejects(lambda: mod.package(f7, host, ini.replace(
        b"F7ShadowDraw=0", b"F7ShadowDraw=1"), sha, lock["commit"]))
    rejects(lambda: mod.package(f7, host, ini + b"\nF7C03TicketBind=0",
                                sha, lock["commit"]))
    rejects(lambda: mod.package(pe(0x14C, b"not-f7"), host, ini,
                                sha, lock["commit"]))
    with tempfile.TemporaryDirectory() as tmp:
        dest = Path(tmp) / "c03.zip"
        mod.write_zip(dest, files)
        stable = dest.read_bytes()
        mod.write_zip(dest, files)
        assert dest.read_bytes() == stable
        with zipfile.ZipFile(dest) as z:
            assert z.read("MANIFEST.json") == files["MANIFEST.json"]
            assert len(z.namelist()) == len(files)
    print("LDGF C03 exact-commit package deterministic + fail-closed PASS")


if __name__ == "__main__":
    main()
