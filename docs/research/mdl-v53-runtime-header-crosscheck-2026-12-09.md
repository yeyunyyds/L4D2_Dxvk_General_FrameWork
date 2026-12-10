# LDGF MDL v53 files vs runtime Studio v49 headers — observed evidence

Research sample: 2026-12-09 local L4D2 Observer schema 15 and Host
draw/pose trace. This is a **bounded read-only diagnostic**, not proof
that a particular archive was mounted by the game or that its full
geometry has been verified.

## Exact per-model observations

The historical raw `LDGF-Studio-Observer.zip` contains `RESOURCE`
records copying 240 bytes of the in-memory MDL header. Parsing
`IDST` at +0, version +4, checksum +8, and legacy bone-count +156
yields these distinct path/checksum records, consistent with the
independent `COHORT` bone counts:

| Model path | Checksum | Runtime header version | Runtime header bones | Local VPK probe |
|---|---|---:|---:|---|
| `models/survivors/ko_eku_svsanta/3.mdl` | `a28447a0` | 49 | 128 | v53, legacy-bone mismatch |
| `models/survivors/ko_gf2_suomissr0102_fight/3.mdl` | `efe5fcda` | 49 | 116 | v53, legacy-bone mismatch |
| `models/survivors/survivor_coach.mdl` | `5948ba52` | 49 | 114 | v53, legacy-layout walk passed |
| `models/survivors/survivor_manager.mdl` | `43f60725` | 49 | 126 | v53, legacy-layout walk passed |
| `models/survivors/survivor_producer.mdl` | `ae7d32aa` | 49 | 128 | v53, legacy-layout walk passed |

These are consistent with the user's v6 summary:
`{"53":5}` unsupported MDL versions, 3 legacy walks passed,
2 rejected at `v53 bone field mismatch`.

**Do not conclude that L4D2 converted a particular v53 VPK into v49
just because the names/checksums agree.** Other archives/mount precedence,
mod conversion, runtime header adjustment, or a vendor-specific
format wrapper could all yield differences. In-memory `RESOURCE`
header bytes are a 240-byte sample, not a complete immutable MDL identity.

## New strictly offline diagnostics

- `read_log` preserves compact per-`(name,checksum)` runtime MDL
  versions, bone counts and SHA-256 of only the 240-byte header.
- It also hashes two normalized prefixes: one with byte offsets
  4..7 (version) zeroed; another with version and offsets 156..159
  (legacy bone field) zeroed. Neither raw models nor full headers
  appear in summary reports.
- The local v53 file probe independently computes the same two
  hashes from its first 240 bytes, then compares them with the
  runtime header **by exact name and checksum**, with explicit
  true/false/null outcomes.
- The legacy v53 structural walk is now attempted independently of
  runtime bone-count agreement. Thus a report can distinguish
  `legacy_layout_without_bone_agreement` from the stricter
  `legacy_layout_walk`. Both are diagnostic only.
- No v53 is promoted to `validated_lod0` or `unique_offline_asset_candidate`
  merely because either normalized header comparison succeeds.

This establishes a method to distinguish *just a version flag* from
*a version flag plus the legacy bone count* versus *more extensive
first-240-byte changes*. Even equality after normalization is only a
header-prefix relation: it does NOT prove that MDL/VVD/VTX full bytes,
bodypart selection, bone semantics, mount precedence or GPU ownership
are identical.

## Local verification

With the game installed at
`D:\Steam\steamapps\common\Left 4 Dead 2`, update the two
research-branch Python scripts and run the same Host/Observer logs
into a **new** output directory. No DLL replacement or game launch
is needed. In `audit-summary.json` examine:

- `v53_disk_runtime_version_disagreements`;
- `v53_first240_only_version_diff_count`;
- `v53_first240_only_version_and_bones_diff_count`;
- `v53_model_diagnostics[].runtime_header_versions`,
  `runtime_header_bones`, `header_bones_hint`,
  `legacy_layout_without_bone_agreement`,
  `first240_equal_except_version` and
  `first240_equal_except_version_and_bones`;
- `v53_geometry_admitted` must remain **false**.

A `null` comparison means missing comparable sampled headers,
not a mismatch. An exact true comparison means only a particular
normalized **240-byte** window matches.

Next genuine motion-vector stages still require exact loaded-resource
revision attestation plus native main-world, depth and GPU fence/image
lifetime verification. FSR3 stays disabled. Official LDB untouched.
