# Conservative observed scene capture gate

67d91d2 CI 47970529806 failed source-built compilation because initialize()
still asserted sizeof(Params)==416 after direct rows extended it to 544.
Remove this duplicate stale assertion; class-level 416/544 assertions remain.
The previous GPU direct-path tests did not run. Rerun those unchanged.

Existing D3D dispatch calls sceneCopy before target/depth rebind, clear or
requested near viewport; beforeDraw can also capture after entering near.
They are not interchangeable engine boundaries. Source RenderView/DrawViewModels
ordering suggests full->near before viewmodel draws as the strongest existing
observable candidate; source mirror and installed binary equivalence and actual
world-depth completeness remain unproven. Do not promote all sceneCopy results.

Source-built direct-camera mode now requires the snapshot to have been taken
at an ordered requested full-range->near-range viewport transition, full
same extent on both sides, existing same target identity, actual subsequent
near draws on the same HDR target and a valid near color capture. Primary
Present, matching frame/generation and ordered draw/copy/present UIDs are
required. Previous history must have met the same conditions and committed
with S_OK. Unknown, generic or already-near captures keep legacy path. This
may reduce or eliminate eligible samples on a particular real game path:
no authority claim, no forced capture relocation. Only existing D3D calls
are used. The viewport request is observed before the backend call; the
later actual near draws are a corroborating observation, not proof of
successful exact request or source-level native stage. No new hooks, GPU
textures, waits or full readback. Sampled log only in opt-in source-built
custom path. Current provider and legacy modes unchanged.

The actual compile fixture includes 12 constexpr gate assertions covering
accepted snapshot and conservative fallback. No new CI job or user artifact.
Native engine camera transport into the resident owner and true world
geometry visibility still remain separate blockers. No FSR3 or release changes.
