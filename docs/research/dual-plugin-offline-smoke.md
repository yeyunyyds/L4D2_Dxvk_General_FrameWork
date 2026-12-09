# LDGF v1.3.6 custom-Bridge dual-plugin smoke — offline only

**Current release context:** Official LDB v1.3.7 is unchanged. This test
uses the separate pinned v1.3.6-derived plugin-enabled adapter at
`yeyunyyds/L4D2_Dxvk_32to64_Bridge@84784fada8eebb864a4a63d4cbc8df3e4a1dc2ee`.
The official Bridge has no LDGF Host plugin entry point.

## Component artifacts and layout

Obtain matching CI artifacts from **this research branch**:
- `ldgf-v136-custom-bridge-matched-x86-x64` — custom Client and x64 Host,
  **not** a complete Bridge install or DXVK package.
- `ldgf-studio-observer-l4n-x86` — L4N Producer.
- `ldgf-ldb-host-x64` — Host Extension, default diagnostic-only.

Extract them separately and stage using:

```powershell
python scripts/assemble_ldgf_dual_plugin_experiment.py --bridge <bridge-folder> --producer <observer-folder> --host <host-folder> --output <new-empty-folder>
```

The assembler checks actual x86/x64 PE architecture, refuses absent or
incorrect binaries, and never changes the game installation. It produces
an SHA-256 manifest.

The expected **relative game paths** are:
```text
bin/dxvk_d3d9.dll                                 # custom x86 Bridge Client
bin/.l4d2bridge/L4D2Bridge64.exe                 # custom x64 Bridge Host
bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll  # x64 LDGF Host Extension
bin/neko/plugins/LDGFStudioObserver.dll           # x86 L4N Producer
```

Before experimenting, preserve the complete working Bridge set and
configuration. Use only a full matched custom Client+Host set; retain the
corresponding normal DXVK backend and working `bridge.conf`. The custom
Host searches for `HostPlugins/LDBHostExtension.dll` relative to its own
executable directory. Explicitly enable `server.plugins = True` in the
**experimental** Bridge config (default False). Use offline/non-VAC and
do not hot-unload either plugin. The assembler deliberately does not
turn on plugins or modify config.

## One-session objective

Start an offline map; observe stationary and moving survivors/infected in
the same session, turn camera, and exit normally. There is no FSR3 output,
RT output, GPU snapshot or generated frame in this test. Sync depth pilot
stays off by default.

Expected control evidence:
- Host Bridge log: `LDB_HOST_EXTENSION V1 active` (only proves loaded).
- `HostPlugins/LDGFHost.log`: `LDGF_FRAME_ENVELOPE` with
  `kind=5` and `camera_view_match=1 correlation=0`.
- `LDGF_POSE_EHANDLE`: `stored=1` and
  `camera_envelope_associated=1` in some views.

Analyze Host log:

```powershell
python scripts/analyze_ldgf_handoff.py path/to/LDGFHost.log --output handoff-report.json
```

Do not infer camera/frame identity from any one marker. A successful
correlation proves message association only, not authoritative native
Present identity, geometry revision, positive depth visibility, GPU lease,
true motion raster, or a better FSR3 image. Unexpected empty logs should
be checked against x86 L4N logs, custom Client/Host logs, and the
`server.plugins` setting before treating them as render bugs.

Restore the original matched Bridge set after the test. Never overlay
official v1.3.7 Client with experimental v1.3.6-derived Host or vice versa.

## Studio Draw Witness follow-up (Host Schema 13)

New paired offline package from CI run
`https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48280729238`,
artifact `ldgf-studio-draw-witness-offline-experiment`.

This supersedes the previous **Schema 12** Producer/Host pair for the next
*draw-witness* test. The stable experimental Bridge base is unchanged.
Replace **both** experimental plugins as a pair; a new Producer with an old
Host cannot decode Type6.

Look for `LDGF_STUDIO_DRAW stage=studio_candidate` immediately prior to
Type3 `LDGF_POSE_EHANDLE` with `studio_draw_associated=1`. These messages
carry the exact pinned studiorender caller, client EHANDLE and model-name
byte agreement. Missing, incorrect or stale candidates must produce
`studio_draw_associated=0` and **must not** enter pose history.
`scripts/analyze_ldgf_handoff.py` counts these outcomes.

No drawing behavior should change, and there is still no native frame,
world-depth or GPU geometry ownership certification. Leave FSR3 and
experimental GPU pilots disabled. Retain logs from both experimental
plugins and the matched Bridge if no Type6 candidates appear.
