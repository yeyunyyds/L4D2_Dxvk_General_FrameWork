# ResidentFg opt-in camera candidate

Prior f1aefff CI 47966533088 passed native D32 snapshot fixture. Implement the
first actual resident recording path rather than another Host schema. This
commit modifies the existing custom FG caller and ResidentFg resource owner on
the research branch only. Main and Schema 11 remain unchanged.

Compile with LDGF_RESIDENT_CAMERA_CANDIDATE and generate the snapshot SPIR-V
header (see resident-integration CI). Even in a feature build, runtime use
requires LDGF_RESIDENT_CAMERA_CANDIDATE=1. Only the existing custom paired
path is eligible: no provider, generated-only or official FSR3 call. Reuse
its current/previous native depth views and existing camera transform.
Additional history guard requires adjacent frame ID and previous S_OK native
Present; legacy history and matching target IDs remain mandatory. No claim
of source-authoritative phase or static geometry.

The private RGBA32F candidate output is allocated lazily once; 1920x1200
logical size 35.16 MiB. No additional depth history, engine copy, command
buffer, submit, fence, wait, readback or global statistics. Descriptor updates
and dispatch occur inside generate after existing waitPending/begin; existing
fence retires all work. On optional resource setup failure, permanently disable
only candidate for that ResidentFg lifetime. Existing legacy shader is untouched
because runtime tuning depends on exact embedded SPIR-V offsets. Existing
output/protection/provider data are unchanged; the candidate is not consumed
or exposed. This is an experimental integration seam, not a performance
optimization in enabled mode: the extra candidate dispatch and output cost
must be removed/fused or justified before product adoption.

New incremental CI module compiles the actual FG caller with feature off/on,
does not ship a game DLL or create a downloadable package. No real-game
execution of this seam yet. The next gate is a real resident fixture with
same-frame output comparison and phase evidence, then choose in-pass fusion
rather than leaving an unnecessary private motion texture. Native authoritative
render boundaries, model coverage, dynamic motion and FSR integration remain
unresolved. Do not claim final image quality improvements from this step.
