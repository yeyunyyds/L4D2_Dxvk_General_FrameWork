LDGF standalone x86 DXVK diagnostic build (DXVK 2.6.1)
No LDB. This is not frame generation and is not a release.
Use only in a separate local/offline test environment; preserve the current
D3D9/DXVK DLL and restore it after testing. The DLL must be the actual DXVK
loaded by the game/L4N, not merely present in a folder. No auto-installer.
Use matching Observer 0.1.9 to call native mark only during bounded cohorts.
The mark queues a same-format, single-sample depth copy in DXVK's own CS
stream. No CPU readback; resource is private and reused. It is the bound
attachment at a diagnostic point, not certified world depth. PresentQueued
counts implicit-chain Vulkan acquire admission, not display completion.
Check both LDGF-Studio-Observer.log and d3d9.log for recorded copy markers.
No supported claim of FSR SDK x86 viability, no interpolation, no new hooks.
