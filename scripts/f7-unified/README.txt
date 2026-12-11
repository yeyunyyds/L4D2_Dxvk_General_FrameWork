LDGF x86 F7 witness + x64 Host observer — ONE RESEARCH PACKAGE

This is an offline-only diagnostic package, not a gameplay release.
It bundles ONLY two already validated experimental DLLs and hostplugin.ini.
No Studio Observer, shaders, DXVK, new Bridge, FSR3 dispatcher, or other pilots.

One-step install:
  1. Extract the ZIP DIRECTLY to the Left 4 Dead 2 root, next to left4dead2.exe.
  2. Close the game and run Install-F7Research.cmd.
  3. Keep your research Bridge installed with server.plugins=True.
  4. Launch an offline test with -insecure; enable DangoMusic World Follow Lyrics.
  5. Enter a map for a brief test; upload bin/.l4d2bridge/HostPlugins/LDGFHost.log.

Restore-F7Research.cmd restores original DLLs/INI from a timestamped backup.
The existing DangoMusic config.json is NOT overwritten. Normal DangoMusic
and all non-research plugins need not be downloaded or configured individually.
The installer MUST be run from the game root and refuses missing Bridge config,
server.plugins disabled, or an already-running game.

The game is x86 and the Bridge Host is x64: these are separate process ABIs,
so one physical DLL is not possible. ONE ZIP and ONE installer handle both.

Expected Host log:
 LDGF_F7_STAGE_CONFIG schema=1 compiled=1 enabled=1
 LDGF_F7_STAGE_READ (stage message reached Host)
 LDGF_F7_PRESENT_READ (related Present-bound resource identities)
 LDGF_F7_STAGE_PAIR (bounded comparison; NOT verified world/HUD stage)

F7 evidence is NOT render-authoritative. This only tests whether the Host
sees native color/depth metadata near the F7 message and Present boundary.
No GPU copy, pixel readback or FSR3 dispatch is enabled. Do not use in VAC,
public servers or ordinary multiplayer.
