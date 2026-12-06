LDGF Studio observer 0.1.1 (L4N x86 plugin)
================================================
Extract bin/ into the Left 4 Dead 2 game root, the folder containing
left4dead2.exe. Install path: bin/neko/plugins/LDGFStudioObserver.dll.
Requires existing Left4Neko; no ASI loader, no proxy replacement, no LDB changes.
Restart game, enter a local offline/non-VAC map promptly and play for 180 seconds.
Send bin/neko/plugins/LDGF-Studio-Observer.log, including REFUSED if present.
If log is missing, check L4N plugin load logs. Close the game before removing DLL.
Never unload the observer in a running game. The DLL is pinned until process exit.
READY = hooks installed, not ABI correctness verified. No pointer dereferences,
render data changes or queue insertion. kind 0=single, 1=first array,
2=second array; instance counts are submissions, not unique entities.
