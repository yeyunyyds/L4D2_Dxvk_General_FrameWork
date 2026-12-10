# LDGF Studio model-name handoff — offline field evidence (2026-12-09)

User-provided local test inputs: Host Schema 13 `LDGFHost(2).log` and
Studio Observer Schema 15 `LDGF-Studio-Observer.zip`. No game files,
MDL/VVD/VTX binaries or full geometry evidence JSON were supplied.

## Matched transport observations

| Diagnostic | Count |
|---|---:|
| Type5 ViewEnvelope, correlation=0 | 183 / 183 |
| Type6 Studio Draw witnesses | 273 |
| Type3 verified EHANDLE poses | 273 |
| Corresponding Type6/Type3 with adjacent Host UIDs | 273 / 273 |
| `studio_draw_associated=1` and `stored=1` | 273 / 273 |
| Type6 model name+checksum+bone count also present in Observer COHORT | 273 / 273 |
| Distinct observed name/checksum/bone-count triples | 21 |
| Legacy pose records (diagnostic-only) | 79 |
| Pose Pair summaries | 42 |
| Instance-pair observations / moving observations | 179 / 137 |
| Available depth markers | 0 / 183 |
| Motion admission missing bitmap | 0x1fc in all 42 summaries |
| Host final rejected/orphan | 0 / 0 |
| Observer final Bridge send failed | 0 |

The observer reports `BRIDGE t=180 mode=1 sent=991 failed=0`. This
matches the Host's packet inventory **exactly**:
183 Camera + 183 Type5 + 273 Type6 + 273 Type3 + 79 Type2 = **991**.
This is packet-count consistency, not GPU frame synchronization or an
independent packet-by-packet integrity proof.

Studio Draw candidate RVAs are pinned single DrawModel (`0x6a35d`) and
direct Array2 (`0x6a7a1`); recorded kinds are 185 single / 88 Array2.
The exact 64-byte `model_hex` is populated and cross-checks against
Observer `COHORT` records with same name, checksum, and bone count.
Some examples include character-model mods, infected actors and props.
This is a strong **consistent observational join** across the two logs.

The new Host `LDGF_MOTION_ADMISSION` lines end correctly and no longer
join to the adjacent `LDGF_HOST event=present`.

## Essential boundary and next action

**No full asset-hash verification was performed.** The Observer zip contains
model header snippets and captured bone poses, not the complete MDL/VVD/VTX
asset bytes. Name, checksum and bone count matching across two logs is not
independent proof of the actual loaded resource revision or Source mount
precedence.

Next validate against the user's *local game* with
`scripts/semantic_geometry_probe.py --game <game> --log <unpacked observer log> --out geometry-evidence.json`,
then `scripts/semantic_studio_asset_join.py --host-log <host log> --geometry-evidence geometry-evidence.json --out studio-asset-join.json`.
Only uniquely matched full SHA-256 triples may become **offline candidates**,
not trusted on-device frame/mesh ownership witnesses.

`native_present_verified=0`, `revision_verified=0`,
`world_depth_verified=0`, `gpu_motion_verified=0` and
`fsr_dispatch=0` remain true. Keep all experimental GPU and sync-depth
pilots off until render-owner and Vulkan lifetime evidence is available.
Official LDB v1.3.7 remains unmodified.
