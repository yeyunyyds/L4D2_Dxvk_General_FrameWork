# P6 — No-new-Hook Studio tail-to-client vtable provenance

The user already supplied client(6).dll and studiorender(10).dll. The
existing Observer checks the Studio DLL disk SHA and entry bytes before
installing its three previous hooks, and optionally verifies the
client(6).dll SHA before the existing RenderView hook.

Exact uploaded studiorender binary: return RVA 0x6A7A1 immediately
after the call to DrawModelArray2 at RVA 0x64A60 (direct path).
Return RVA 0x681CE is an existing queued alternative and must not
be mistaken for a 96-byte source-owned client fastpath record.

Two archived logs, examined locally and not committed:
LDGF-Studio-Observer (2)(6).zip: 34 kind2 samples (96-byte, view_depth=1);
cumulative direct kind2=1,530, queued/other=0.
LDGF-Studio-Observer (4).zip: 96 kind2 samples (96-byte, view_depth=1);
cumulative direct kind2=10,004, queued/other=0.
Counters are method CALLS; sparse samples are not equivalent to
whole-scene geometry, native Present or render coverage.

New pure classifyArray2Tail() validates kind/stride/flags/callsite/
non-nested view/complete 96-byte record and pointer alignment.
A DirectCandidate retains only opaque pointers at +72/+76 and an
instance word at +84. NONE is a CBaseHandle, and a pointer address
cannot be used as a temporal identity.

During existing sparse sampling ONLY, once the *exact* client(6).dll
disk SHA matches, read two further bounded DWORDs at +72/+76 candidate
addresses via existing ReadProcessMemory helper. Check whether both
vtable pointers lie in that precise DLL's .rdata section
[RVA 0x529000, RVA 0x6bbbee). Record tail_status and
client_vptr_pair in existing SAMPLE logging. In all cases print
identity_verified=0. This is evidence of probable client class
provenance, NOT verified instance type, vfunction ABI, serialized
CBaseHandle, bone palette lifetime, depth coverage or Present.

No new hooks, game-side function calls, GPU allocations, switches,
FSR3 changes or shader changes. Existing observer source only;
strict C++ layout tests require direct/queued/unknown and
malformed-record rejection, plus vptr range failures.
The already-passed source identity gate remains unchanged.
