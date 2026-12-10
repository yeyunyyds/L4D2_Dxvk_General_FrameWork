# Local 21-model asset audit — field evidence

Uploaded 2026-12-09: `audit-summary.json`,
`geometry-evidence.json`, `host-handoff.json`,
`studio-asset-join.json`. This is a **local offline asset**
cross-check, not an actual model-cache, main-world or Vulkan witness.

## Confirmed observations

- 21 Type6 model-name/MDL-checksum hints, all present in Observer.
- 273/273 Type6 Studio Draw ↔ Verified EHANDLE Pose matches.
- 16/21 names have a unique, complete same-source MDL/VVD/DX90.VTX
  SHA-256 triple and pass the currently implemented LOD0 v49 parser.
- These 16 models cover 226/273 draw-pose observations (82.8%).
  The remaining 47 draw-pose observations belong to 5 unresolved models.
- VPK scan errors = 0 and **no duplicate valid revision** among the
  16 matches. This doesn't prove Source mount precedence or loaded bytes.
- Depth markers = 183, available = 0; 42 Pose Pair summaries (179 pair
  observations, 137 moving). No GPU motion admission, native Present or FSR3.
- Observer reported 109 model keys; 88 were not seen in this Host draw
  cohort, so the scan correctly narrowed to the 21 Host candidates.

## Unresolved models

| Model path | Candidate archive | Scan error |
|---|---|---|
| `models/survivors/ko_eku_svsanta/3.mdl` | EKU Christmas VPK | `MDL identity` |
| `models/survivors/ko_gf2_suomissr0102_fight/3.mdl` | Suomii VPK | `MDL identity` |
| `models/survivors/survivor_coach.mdl` | QuackHike_Coach.vpk | `MDL identity` |
| `models/survivors/survivor_manager.mdl` | Eku_OmokageAsak Louis VPK | `MDL identity` |
| `models/survivors/survivor_producer.mdl` | Milfy_MeltyDoll Rochelle VPK | `MDL identity` |

In the prior parser, `run_assets` explicitly verified **IDST magic**
and exact checksum equality **before calling** `geometry()`.
`geometry()` then required those same two conditions **plus**
`MDL version == 49`. Therefore the five errors are almost certainly
due to an MDL version other than 49, not a missing file or ordinary
checksum disagreement. **The actual version numbers are not present
in these JSON files** and must not be guessed.

Follow-up implementation replaces the conflated error with
`unsupported MDL version` and emits only bounded header fields
(version, checksum, file length, bone-count hint, VVD/VTX versions and
checksums). No alternative binary layout is accepted yet: blindly
forcing other versions through the v49 parser would be unsafe.

## Useful high-poly candidate

`models/survivors/survivor_biker.mdl` in the customized
Francis EKU dress VPK passes the offline LOD0 parser:
174,593 referenced vertices, 88 bones, one matching full SHA-256
triple, and no strict weight rejections. This does **not** certify
actual GPU draw throughput, native frame/depth, or safe high-poly
rendering. It is an excellent candidate for a bounded **offline
CPU** geometry history/skin replay, not yet FSR3 dispatch.

No `cache` keys appear in the user's report, consistent with
running without optional `--cache-dir`. Future local caches must
remain private and not redistribute MDL/VVD/VTX assets.

## Next experiment

Use the same logs and unmodified game files to rerun the audit with
the revised diagnostics; **no plugin/bridge DLL update is needed**.
The next JSON will tell which exact MDL versions the five models use.
From that, decide between implementing an independently validated
version-specific Studio layout and leaving non-v49 models
diagnostic-only. After CPU geometry identity, GPU requires independently
verified loaded asset revision, main-world render-pass and Vulkan
image/queue lifetime. Official LDB v1.3.7 remains unchanged.
