#!/usr/bin/env python3
"""Build or verify the LDB plus RTX Remix experiment bootstrap ZIP."""

import argparse
import io
import zipfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "tools" / "b580-ldb-remix-test"
FILES = (
    "Start-B580-LDB-RTX-Test.cmd",
    "Recover-B580-LDB-RTX-Test.cmd",
    "Capture-B580-Hang.cmd",
    "b580-ldb-remix-test.ps1",
    "thread-dump-worker.ps1",
    "README.txt",
)


def build() -> bytes:
    output = io.BytesIO()
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in FILES:
            content = (SOURCE / name).read_bytes().replace(b"\r\n", b"\n")
            if name.endswith(".cmd"):
                content = content.replace(b"\n", b"\r\n")
            info = zipfile.ZipInfo(name, date_time=(2026, 11, 30, 0, 0, 0))
            info.create_system = 3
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
        with zipfile.ZipFile(args.check) as actual_zip, zipfile.ZipFile(io.BytesIO(expected)) as expected_zip:
            if actual_zip.namelist() != list(FILES):
                raise SystemExit(f"Unexpected ZIP members: {args.check}")
            for name in FILES:
                if actual_zip.read(name) != expected_zip.read(name):
                    raise SystemExit(f"ZIP member differs from tracked source: {name}")
        print(f"PASS: {args.check} matches tracked sources")
    else:
        destination = args.output or ROOT / "downloads" / "rtx-b580-ldb-map-hang-control.zip"
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(expected)
        print(f"Wrote {destination} ({len(expected)} bytes)")


if __name__ == "__main__":
    main()
