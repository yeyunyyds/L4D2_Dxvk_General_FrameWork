# LDGF Studio Draw → full model asset provenance (offline witness)

The Schema 13 Type6 Studio draw wire already transports an exact, bounded
64-byte model name and a 32-bit MDL checksum along with the serialized
EHANDLE, bone count and pinned Studio caller RVA. Earlier Host diagnostics
did **not** emit that name; therefore the existing user's Schema 13 log
cannot uniquely join its 320 good draw/pose receipts to MDL/VVD/VTX.

The research Host now emits `model_hex=` (128 hex characters) in
`LDGF_STUDIO_DRAW`. This changes diagnostics only; x86 wire and rendering
remain unchanged. It also fixes the literal `\\n` in
`LDGF_MOTION_ADMISSION`.

## Run once, locally, after the matching Host update

The existing geometry probe already supports loose model files and VPKs.
No new engine hook, source dump or asset redistribution is needed.

```powershell
python scripts/semantic_geometry_probe.py --game "C:\path\to\Left 4 Dead 2" --log "LDGF-Studio-Observer.log" --out geometry-evidence.json
python scripts/semantic_studio_asset_join.py --host-log "LDGFHost.log" --geometry-evidence geometry-evidence.json --out studio-asset-join.json
```

The join never reads the process. It compares Type6 with an immediately
following Type3 pose using device/generation, Host UID ordering, view,
kind, exact EHANDLE, checksum and bones. It then requires a valid decoded
Type6 model name, uniquely matching offline probe evidence keyed by
**name + checksum**, exactly one complete same-source MDL/VVD/DX90.VTX
candidate, and matching bone count. Its report contains the three full
SHA-256 strings for each retained candidate and explicit refusal counts.

`unique_offline_asset_candidate` is **not** live render certification:
mount precedence, changed files, model-name aliases, in-memory mdlcache,
skin/bodysubmodel selected draw, native Present/frame, depth coverage
and Vulkan queue ownership remain unverified. Existing geometry cache
`LDG1` bytes are only a possible CPU mesh input, not GPU authority.

No new FSR3 dispatch, GPU texture copy, synchronous depth pilot or hot
loader. Formal LDB v1.3.7 remains untouched. The existing v1.3.6-derived
LDGF plugin adapter continues to be the only compatible Host transport.

## Acceptance and failure policy

- Type6/Type3 receipt matching remains at 100% for observed supported
  actors, with `stored=1` and Host rejects not increasing.
- At least some Type6 rows yield a valid `model_hex` and a unique offline
  asset candidate; an empty result is diagnostic, **not** a pass.
- Multiple MDL/VVD/VTX revisions with the same name/checksum must yield
  `ambiguous_or_unresolved_asset` and **no** promoted candidate.
- A report without a `model_hex` field, such as the previous submitted
  Schema13 log, cannot infer identity from checksum alone.
- No coverage/FSR3 gate may be marked certified based on this evidence.

Next step after candidate reports: native draw-time resource-handle
attestation and model cache revision from the actual loaded renderer
rather than a file lookup. Only then correlate with the main-world
render frame and explicit GPU lifetime/depth leases.

## Reproducible experimental package (confirmed CI success)

The isolated research artifact was built successfully in GitHub Actions run
`48452051311`, as
`ldgf-studio-asset-fingerprint-offline-experiment`.
It contains the pinned compatible v1.3.6-derived experimental Bridge pair,
the previously tested Type6 x86 Studio Observer, and the new Host with
`model_hex` evidence plus newline repair. Matching client/host ABI did not
change. The extracted artifact also contains the three offline Python tools
under `scripts/`; they only analyze files locally.

This package remains an incomplete research Bridge distribution (it omits
the normal DXVK backend and the complete Bridge configuration). It is not
the official LDB v1.3.7 release and must not be mixed with that release's
Client/Host. No changes to graphics behavior are expected.
