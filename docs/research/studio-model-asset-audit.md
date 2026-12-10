# LDGF local model-asset audit (safe, read-only)

The previous Schema13 / Schema15 test found 273 / 273 Studio Draw →
EHANDLE Pose pairings and 21 distinct model name/checksum/bone-count
triples. This is a **transport and observation** success, NOT an
MDL/VVD/VTX SHA-256 asset proof.

This package includes the existing matched experimental Bridge
Client/Host and Studio Observer + Host Extension, and a one-command
offline asset audit. No LDB v1.3.7 files were changed.

## Run on the PC where L4D2 is installed

Capture a normal offline test using the matching experiment binaries,
then use the Host log and the Studio Observer ZIP directly. You do not
need to extract the Observer ZIP (it must contain exactly one .log).

Open PowerShell in the extracted experiment folder and run:

    python scripts/ldgf_asset_audit.py --game "C:\Program Files (x86)\Steam\steamapps\common\Left 4 Dead 2" --host-log "C:\path\LDGFHost.log" --observer-log "C:\path\LDGF-Studio-Observer.zip" --out-dir ".\LDGF-Asset-Audit"

Adjust paths for the actual installation, and use an empty output
directory. Python 3.10+ is required. The script reads local loose
models and VPK archives; it only hashes the complete same-source MDL,
VVD and DX90.VTX files for model names observed by the Host.

The four reports are:

- audit-summary.json — witnessed models, scanned models, unique
  candidates, unresolved/conflicts and source scan errors.
- host-handoff.json — Type5/Type6/Type3 + depth/motion diagnostics.
- geometry-evidence.json — local file SHA-256 triples, LOD0 parser
  evidence and conflicts.
- studio-asset-join.json — candidate-specific Type6/Type3 joins with
  MDL/VVD/VTX SHA-256 hashes.

**Do not upload the original game models, VPKs, or locally
derived .ldg mesh caches.** The four JSON reports suffice.

## Important limitations

This audit never reads or modifies the game process and does not resolve
true Source mount precedence or loaded resource lifetime. A unique file
candidate might differ from an already-loaded model in the current
game. Results are strictly offline_candidate_only.

An unterminated model name, two different full file revisions,
incomplete archive scan, absent observer evidence or a bone-count
disagreement MUST NOT become a unique candidate. Some model files may
remain unresolved (unsupported format or unusual add-on layout);
this does not imply an IPC failure.

Do not activate synchronous depth, native GPU geometry raster, FSR3 or
RT based on this report. Next certification needs trusted loaded-model
evidence at the actual Studio draw, followed by native frame and
Vulkan GPU lifetime. Official LDB v1.3.7 remains unchanged.
