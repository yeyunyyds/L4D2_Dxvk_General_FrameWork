# LDGF FSR3 multi-frame source receipt gate — experimental Host

## Scope

The independent Vulkan headless geometry motion pipeline already has
seven pixel-level regression fixtures (stationary, weighted skin
translation, camera movement, missing history, current/previous
occlusion, nonrigid deformation). Repeating those tests was not the
critical blocker. The real experimental Host currently records two
private fenced GPU scene snapshots, a pair of Present observations,
converted R32F depth and RG32F camera motion, and one official FSR3
SDK context/empty-queue preflight. It deliberately **does not**
dispatch official FSR3 or present generated frames.

The previous `ldgf_fsr_lease::Admission` is one-use only. It does not
capture any persistent sequence, so it cannot prove continuous input
eligibility over several source frames or reject later stale histories.

## Implementation on research/source-semantic-fg

- Extend `tools/host_extension/fsr_sdk_input_lease.h` with an
  independent `ldgf_fsr_lease::Stream`.
- Strict event identity: generation, consecutive **view ordinal**,
  strictly increasing Present UID, identical device and queue identity.
  It rejects invalid identity, gaps, regressions, generation changes,
  and device/queue changes; after one such failure it stays poisoned
  until an explicit source/device reset.
- Stream receipts distinguish `Seed`, `ObservedPair`,
  `QualifiedPair` and `Refused`. An `ObservedPair` proves **only
  monotonic Host-observed ordering**, not a native main-world source
  frame. The stream is deliberately bounded at 120 observations.
- `QualifiedPair` is possible only if **both** frames independently
  satisfy all the existing SDK lease bits, including
  `VerifiedWorldBoundary`, `VerifiedUiBoundary`, source layouts,
  consumer queue ownership and pinned GPU lifetime. A missing previous
  proof cannot be repaired retroactively by a later verified frame.
- The existing Host trial builds a first-frame observation from its
  private GPU fence receipt and keeps all unknown boundary/lifetime
  bits missing. After its second real GPU conversion, it calls the
  stream with the existing lease preflight evidence. It logs
  `LDGF_FSR_STREAM` with state and missing masks. **No SDK Dispatch,
  source image transition, new GPU work, or public interface change.**
- Reset invalidates the stream and its history. This does not alter
  released LDB or the user-facing FG.

## Validation and limitations

C++17 native regression includes >8-frame valid synthetic streams,
both-frame world/UI proof obligations, a missing-proof frame followed
by recovery, frame gaps, stale ticket, device identity change, full
poison semantics, explicit generation reset, and invalid identities.
CI compiles the actual Host in opt-in snapshot and non-snapshot
configurations.

This is a **stream lifetime admission milestone**, not quality
improvement or native-source semantic proof. In actual L4D2
`VerifiedWorldBoundary` and `VerifiedUiBoundary` still have no
trusted producer; the status must remain `ObservedPair` and
`sdk_dispatch=0`. The two-frame snapshot pilot is intentionally
still capped at two copies because its GPU resource owner and cleanup
have not been generalized to an asynchronous rolling window.

Next substantive tasks:
1. Obtain independently attested source pre-UI color and main-world
   depth provenance on a native Present frame rather than relying on
   Studio view serial, bounded pointer hashes, or screenshots.
2. Create a safe **rolling** private image owner with explicit
   timeline/fence-retired leases before increasing GPU capture beyond
   two frames; no per-frame synchronous wait in the intended release.
3. Apply verified model geometry/pose data only when the exact
   loaded resource revision and actual pixel coverage are established.
4. Feed official FSR3 only after the source semantic and ownership
   bits are genuinely satisfied and retained until completion.
