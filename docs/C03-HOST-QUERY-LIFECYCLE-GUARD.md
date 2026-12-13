# C03 real Host D3D9 query lifecycle shadow-Draw guard (research)

## The risk

The optional black/white UI shadow renderer adds *real* D3D9 Draws to
private render targets. If an application occlusion query was already
issued with BEGIN and has not yet received END, those extra Draws may
change the GPU's query result even though the application's final
backbuffer is never written by the shadow pass. This is a real
behavioral side effect, not a presentational pixel difference.

This research branch enforces a fail-closed lifecycle gate around public
D3D9 query activity. This is a practical mitigation, **not** a
guarantee that all GPU queries, shader feedback or the HUD boundary are
understood.

## Actual x64 Host interception

- `IDirect3DDevice9::CreateQuery` — public D3D9 method slot **118**.
- `IDirect3DQuery9::Issue` — public D3D9 query method slot **6**,
  installed on the first successfully created query (its actual
  executable target is checked with ReadProcessMemory/VirtualQuery).
- Both calls retain the exact original arguments, HRESULT and
  IDirect3DQuery9 output pointer. The plugin does not call CreateQuery,
  Issue or GetData by itself and does not use private engine fields.
- All original Query Issue(BEGIN=2)/Issue(END=1) events are tracked in a
  bounded 256-identity registry. END-only queries are also permitted.
- An active BEGIN without matching END disallows **arm**, every native
  shadow Draw, and final BeforePresent source admission.
- Original CreateQuery/Issue during an already armed UI tail also
  rejects that entire source serial. Original calls still execute once.
- A failed Issue, unknown/preexisting query identity, invalid issue
  flag, reuse of a still-open COM query pointer, registry overflow or
  a second unseen Query::Issue implementation permanently fails closed
  for that device generation. Unknown state is never cleared by
  guessing query inactivity.
- The tracker uses an internal mutex so query state and renderer reads
  are free of CPU data races. An application making truly concurrent
  original query and draw calls can still interleave GPU operations;
  the pilot explicitly does **not** certify interthread GPU ordering.

All source owners, DXVK private-copy/return marker fences and
unverified-alpha output rules from PRs #18–#20 remain unchanged.

## Why this is not an independent UI-alpha certificate

The Hook installs on Host DeviceCreated, but it cannot prove whether
the Host/device created query objects **before** that event, or whether
another API/Vulkan call performs GPU queries. In addition, an active
query might be destroyed without END or a previously created query
might use a second executable Issue implementation. We refuse
unrecognized cases rather than silently assume they are safe.

Even with no observed active queries, other problems remain:
the earliest alpha-blend Draw may not be the HUD boundary; multiple
texture sampling/shader feedback paths are unverified; non-D3D9 GPU
mutations may be unobserved. The triple-source GPU converter must keep
`researchOnlyUnproven=true`, `replayProven=0`,
`alphaAuthorized=false`, no FFX/Layer submit, no generated Present.

## Offline test contract

Portable C++ tests cover active query Begin/End, END-only queries,
new-query identity reuse, failed Issue, unknown identity, 256-query
bounded saturation and explicit permanent refusal.

A separate native Windows x64 test uses synthetic, executable
**public D3D9-compatible COM vtables** for Device9::CreateQuery and
Query9::Issue. It actually installs/executes MinHook, verifies native
original return values and exactly one original call, proves that
an active original query blocks a new black/white source, observes
an Issue during a source invalidating it, detects an unregistered query
even with a shared native implementation, refuses a different Query
Issue implementation, and unhooks without modifying future originals.
The Host DLL also compiles and loads with this query gate enabled in
the research build.

## Runtime / unified field test

Requires the existing non-production `LDGF_HOST_C03_SHADOW_DRAW=ON`
build and default-off runtime `F7ShadowDraw=1`. An installation
failure disables **all** shadow Draws; this is never an optional
best-effort query detector.

The sampled source log `LDGF_C03_SHADOW_ARM_REFUSED` now includes
`query_created/query_issued/query_open/query_poisoned/query_refusal`
when a source cannot arm. No new isolated game run is required for
this offline subnode. Integrate into the later single coordinated
LDGF field test, recording whether any active occlusion query occurs
during a candidate UI draw window and whether rendering/performance
changes. Avoid claiming zero query overhead from the offline test.
