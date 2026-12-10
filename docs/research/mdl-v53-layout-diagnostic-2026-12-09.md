# MDL v53 legacy-layout hypothesis, diagnostics only

## Evidence and motivation

The user's third local one-command audit reported **five** unsupported
MDL version attempts, all header version **53**. The other **16 of 21**
models remain uniquely identified local MDL/VVD/DX90.VTX file candidates
covering **226 of 273** Studio Draw/Pose observations. 273/273
Studio/Pose witnesses still match. No live mounted resource or GPU
geometry ownership has been certified.

The current project parser explicitly verifies MDL **v49** binary
layouts (bone stride 216, bodypart 16, model 148, mesh 116, plus
VVD v4 and VTX v7 strip groups). These constants are NOT assumed
correct for v53. Other tools likewise caution that v53 can denote
incompatible vendor-specific models, not a uniform Source v49 extension.

## Added experimental diagnostic

`probe_v53_legacy_layout()` accepts a real v53 file's original MDL,
VVD, VTX and observed bone count, and:
- checks actual v53 identity and common VVD/VTX checksums;
- patches the header version from 53 to 49 **only in a temporary
  Python bytearray** (never an on-disk game file);
- executes the strict legacy LOD0 parser to walk the candidate offsets;
- reports `v53_legacy_layout_probe.legacy_layout_walk` as `passed`
  or `rejected`, with a specific rejection reason and selected
  bounded counts if passed;
- ALWAYS reports `geometry_eligible=false` and
  `live_resource_verified=false`; no mesh/cache/FSR3 admission.

The one-command audit aggregates
`v53_legacy_layout_diagnostic_walks` and explicitly emits
`v53_geometry_admitted=false`. A successful walk is just a
structural hypothesis and cannot prove all coordinates, bone binding,
mesh semantics, bodypart selection, or Source mount precedence.

## Verify locally

Use existing Host and Observer logs, and the actual local game
folder. Update the two Python scripts in the existing research
bundle; **do not replace DLLs or rebuild the Bridge**:

```powershell
$Repo = "https://raw.githubusercontent.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/research/source-semantic-fg/scripts"
Invoke-WebRequest -Uri "$Repo/semantic_geometry_probe.py" -OutFile ".\scripts\semantic_geometry_probe.py"
Invoke-WebRequest -Uri "$Repo/ldgf_asset_audit.py" -OutFile ".\scripts\ldgf_asset_audit.py"
python .\scripts\ldgf_asset_audit.py `
  --game "D:\Steam\steamapps\common\Left 4 Dead 2" `
  --host-log "D:\Steam\steamapps\common\Left 4 Dead 2\bin\.l4d2bridge\HostPlugins\LDGFHost.log" `
  --observer-log "D:\Steam\steamapps\common\Left 4 Dead 2\bin\neko\plugins\LDGF-Studio-Observer.zip" `
  --out-dir ".\LDGF-Asset-Audit-v6"
```

Inspect `audit-summary.json`'s
`v53_legacy_layout_diagnostic_walks`, and the five unresolved
`geometry-evidence.json` records' `v53_legacy_layout_probe`.

## Decision tree

1. **All v53 walks rejected:** classify first failure offsets,
   collect bounded header/field evidence, and implement a separately
   validated v53 layout if needed; do not modify v49 parser.
2. **Some pass:** validate actual v53 structure field-by-field with
   independent vendor-aware references and synthetic fixtures before
   considering a gated v53 geometry exporter.
3. **All pass:** still no immediate promotion to v49. The version
   flag could be the only changed field, but tests must independently
   establish complete geometry, bone and bodypart semantics.

Keep GPU/FSR3 off until actual loaded model bytes, main-world render
phase, Vulkan queue/image lifetime and depth coverage are independently
verified. Official LDB v1.3.7 unaffected.

## 3/5 real-field result and failure attribution

A subsequent user-run summary returned:
- `unsupported_mdl_version_attempts = {"53":5}`
- `v53_legacy_layout_diagnostic_walks = {"passed":3,"rejected":2}`
- `v53_geometry_admitted = false`
- `unique_candidate_models = 16`, unchanged.

**These are diagnostic attempts, not validated v53 geometry.**
The summary alone does not identify which two asset files were rejected
or their rejection reasons. The detailed reasons already exist in
`geometry-evidence.json` under the per-model
`attempts[].v53_legacy_layout_probe.reason`; there is no reason to
run the game or rescan the VPKs merely to display those details.

Local PowerShell extraction from the existing v6 JSON:

```powershell
$G = Get-Content ".\LDGF-Asset-Audit-v6\geometry-evidence.json" -Raw | ConvertFrom-Json
$G.models | Where-Object { $_.status -eq "unresolved" } | ForEach-Object {
  $name = $_.name
  $_.attempts | ForEach-Object {
    [pscustomobject]@{
      Model = $name
      Source = $_.source
      Version = $_.header_probe.mdl_version
      Walk = $_.v53_legacy_layout_probe.legacy_layout_walk
      Reason = $_.v53_legacy_layout_probe.reason
    }
  }
} | Format-Table -Wrap -AutoSize
```

Follow-up improvements to the offline audit summarize
`v53_model_diagnostics` (source/model/walk/reason/version),
`v53_rejected_reasons`, and maintain `v53_geometry_admitted=false`.
These fields are **not** present in the original v6 summary; the
PowerShell extraction above works without rerunning the audit.

Interpretation should distinguish unsupported version alone,
legacy-layout bone count offset mismatch, and structural index/strip
rejections. If `v53_legacy_layout_probe` is `passed`, that does not
justify changing the v49 parser's admission rule.

