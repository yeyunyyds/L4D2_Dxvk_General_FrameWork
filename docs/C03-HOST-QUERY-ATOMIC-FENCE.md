# C03 Host cross-thread query / shadow Draw atomic fence (research)

## Closed race in PR #21

PR #21 checked the Host's D3D9 Query(BEGIN/END) registry before
running each black/white shadow draw. A *different* original D3D9
thread could call Query::Issue(BEGIN) **after** that check and
**before** the third (original-game) Draw. The private black and white
draws could then alter the game's active occlusion-query result even
though the final backbuffer was correctly restored.

This branch introduces a **single recursive native COM-operation
ordering gate**. The same lock is held for the whole private
black-RT Draw, white-RT Draw, render-target+viewport restoration and
one original-game Draw. The native Query9::Issue(BEGIN/END) and
Device9::CreateQuery callbacks hold that lock **through their
original D3D9 trampolines**, including their registry updates.
The six real D3D9 non-Draw method callbacks also hold the same lock
through their respective original methods. Every one of the four
normal Draw methods takes that lock too.

The shadow *admission* tries the gate without blocking; if it
cannot immediately acquire the gate, it **skips both extra shadow
Draws**, invalidates the current candidate, and forwards the original
game Draw using the normal operation ordering gate. Original game
COM calls are never dropped or reordered within their own thread.
A newly introduced recursive COM callback on the **same thread**
can take the recursive gate without self-deadlock, but if that callback
issues or creates a query, the source is rejected after the triple.

This is **serialized CPU-side COM callback ordering**, not a
standalone proof of hardware Vulkan queue order. It cannot protect
against unhooked native Vulkan queries, preexisting D3D9 queries,
driver-side background GPU work, or a shader's render-target-dependent
texture sampling. It does **not** certify independent HUD alpha.
There is a synchronization/performance tradeoff in the opt-in pilot:
ordinary original D3D9 calls can briefly wait for another callback's
native original method; a driver that calls back to a different
thread while blocked may still deadlock. This is **not** a production
multi-thread guarantee. No extra locks are introduced in default-off
builds. Production Host and actual game Present are untouched.

## Evidence

- Portable C++ two-thread test: an original query callback holds the
  gate, so a second thread's shadow `tryShadowOperation()` fails.
  Then a shadow holds the entire gate while another thread's
  original Query BEGIN waits. Only after the shadow releases the
  lock may the BEGIN enter and become observable. Nested same-thread
  original COM callback locking does not deadlock.
- Actual Windows x64 MinHook synthetic-COM tests:
  (1) execute Query9::Issue(BEGIN) on a foreign thread while a
  shadow gate is held, observe that the true native original
  trampoline has not executed, then verify it executes precisely
  once after the gate releases; (2) run real D3D9 Clear trampoline
  in a foreign thread during the shadow gate and verify the same
  exclusion and subsequent shadow-source invalidation.
- Real Windows x64 Host DLL and all stacked F7/C03 regressions
  compile/load in CI. No real game graphics or FPS measured.

The real three-image Vulkan GPU shader is still marked
`researchOnlyUnproven`, with GPU `replayProven=0` and
`alphaAuthorized=false`. It remains an offscreen-only preview;
no FFX SDK dispatch and no generated-frame Present.

No isolated real-game test is requested. Add this to the existing
single coordinated LDGF field package when the real display path
requires validation, rather than expanding repeated launch cycles.
