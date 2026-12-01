#!/usr/bin/env python3
"""Build or verify the small B580 test bootstrap ZIP from tracked sources."""

import argparse
import io
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "tools" / "b580-rtx-test"
FILES = (
    "Start-B580-RTX-Test.cmd",
    "Recover-B580-RTX-Test.cmd",
    "b580-rtx-test.ps1",
    "README.txt",
)


def build() -> bytes:
    output = io.BytesIO()
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in FILES:
            content = (SOURCE / name).read_bytes()
            if name.endswith(".cmd"):
                content = content.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
            info = zipfile.ZipInfo(name, date_time=(2026, 11, 30, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            archive.writestr(info, content, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    return output.getvalue()


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    expected = build()
    if args.check:
        if args.check.read_bytes() != expected:
            raise SystemExit(f"ZIP differs from tracked sources: {args.check}")
        print(f"PASS: {args.check} matches tracked sources")
    else:
        destination = args.output or ROOT / "downloads" / "rtx-b580-upstream-baseline.zip"
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(expected)
        print(f"Wrote {destination} ({len(expected)} bytes)")


if __name__ == "__main__":
    main()
