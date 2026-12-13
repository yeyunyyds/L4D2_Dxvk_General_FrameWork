#!/usr/bin/env python3
"""Embed a validated C03 compute SPIR-V blob in the native x64 Host.

The shader source and output are both research-only. No FFX code is
created and no shader is loaded from an untrusted game directory.
"""
import argparse
import pathlib
import struct

def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", type=pathlib.Path, required=True)
    ap.add_argument("--output", type=pathlib.Path, required=True)
    ap.add_argument("--symbol", choices=("hostC03DisplaySpirv", "hostC03BlackwhiteSpirv"),
                    default="hostC03DisplaySpirv")
    args = ap.parse_args()
    data = args.input.read_bytes()
    if len(data) < 20 or len(data) % 4 or len(data) > 4 * 1024 * 1024:
        raise SystemExit("invalid C03 shader length")
    words = struct.unpack("<" + "I" * (len(data) // 4), data)
    if words[0] != 0x07230203:
        raise SystemExit("invalid C03 SPIR-V magic")
    lines = ["// SPDX-License-Identifier: MIT",
             "// Generated from shaders/fsr_c03_display_residual.comp",
             "#pragma once",
             "#include <cstdint>",
             f"inline constexpr std::uint32_t {args.symbol}[] = {{"]
    for start in range(0, len(words), 8):
        lines.append(" " + ", ".join(f"0x{x:08x}u" for x in words[start:start + 8]) + ",")
    lines.extend(["};", ""])
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text("\n".join(lines), encoding="utf-8")
    print(f"C03_SPIRV_EMBED_PASS words={len(words)} bytes={len(data)}")

if __name__ == "__main__":
    main()
