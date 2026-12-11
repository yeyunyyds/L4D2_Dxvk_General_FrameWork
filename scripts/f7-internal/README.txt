LDGF OWN x86 F7 PRODUCER + x64 HOST (RESEARCH ONLY)
====================================================
This package does NOT contain DangoMusic or Studio Observer.
DangoMusic DLL and config.json remain untouched.

Back up your current Host DLL/hostplugin.ini.
Close the game. Extract this ZIP directly to the L4D2 root (the folder
with left4dead2.exe), merging the bin/ directory.
Keep the research LDB Bridge installed with server.plugins=True.
Do not overwrite bridge.conf or DXVK.

Run one offline map with -insecure and your normal plugins.
No need to turn on lyrics or install DangoMusic.
Host log: bin/.l4d2bridge/HostPlugins/LDGFHost.log
If F7 messages do not appear, check:
bin/neko/plugins/LDGFF7Stage.log

LDGF owns a post-call hook at a version-pinned client.dll location:
it does not write to shared CViewRender virtual table slots. The
original F7 virtual call return address stays unchanged, which avoids
the known conflict with DangoMusic's caller-origin check. Actual
coexistence still needs real-game proof.
The SHA and callsite bytes are checked; mismatches REFUSE safely.
If the local binary differs, the hook must be investigated, not forced.
The observer is pinned until game exit. Never hot-unload the DLL.

This is a bounded native-RT/depth identity research mode (up to 24
checks). It DOES NOT copy GPU images, certify world/HUD content, borrow
native image ownership or submit FSR3 work. No public/VAC sessions.
