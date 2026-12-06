LDGF Studio observer 0.1.3 (L4N x86 plugin)
================================================
Extract bin/ into the Left 4 Dead 2 game root, the folder containing
left4dead2.exe. Install path: bin/neko/plugins/LDGFStudioObserver.dll.
Requires existing Left4Neko; no ASI loader, no proxy replacement, no LDB changes.
Restart game, enter a local offline/non-VAC map and play for 180 seconds after FIRST_HIT.
Waits up to 15 minutes for the first model call. Captures up to 24 records per path, follows only disk-verified header and
pose-prefix pointers, checks IDST/version/bone count and reads one 3x4 matrix.
Array2 counts groups, not individual instances. The log contains local addresses.
Send bin/neko/plugins/LDGF-Studio-Observer.log, including REFUSED if present.
If log is missing, check L4N plugin load logs. Close the game before removing DLL.
Never unload the observer in a running game. The DLL is pinned until process exit.
READY = hooks installed, not ABI correctness verified. No rendering-data changes or queue insertion; only bounded memory reads. kind 0=single, 1=first array,
2=second array; instance counts are submissions, not unique entities.
