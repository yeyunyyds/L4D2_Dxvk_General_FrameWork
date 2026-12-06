LDGF Studio observer (Win32, local offline diagnostics)
========================================================
Independent of LDB. Requires an existing trusted x86 ASI loader or other
existing authorized plugin loader capable of loading this DLL. The artifact
does not install or include a loader. Do not replace d3d9.dll or other proxies.
Use a local offline/non-VAC test session, start the game with the observer
loaded, and enter a map promptly. Observation lasts 180 seconds from READY.
Return LDGF-Studio-Observer.log written next to the module. Restart the game
and remove the observer to stop using it; never unload it in a running game.
No game data modification, pointer dereference, queue insertion or frame
generation. All three consumer entry checks must pass before any hook is
installed. Refusal is an expected outcome if an existing plugin modified one.
A log READY means installed, not proven correct; compare call counts, thread
IDs, batch counts, strides, flags and caller RVAs. kind 0=single,
1=first array, 2=second array; instances counts are submissions, not unique
entities; queued_known is only exact known second-array invoker return RVA.
