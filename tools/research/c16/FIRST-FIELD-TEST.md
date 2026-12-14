# C16: one capture-only field test

This test does not turn on FSR3 or establish FPS, HUD, dynamic motion, or generated presentation.
Use a separate Windows test copy with a working L4N loader, not a junction or hard-linked clone.
Keep the original game untouched. The kit contains no L4N loader or game files.

1. Extract the inner field-kit ZIP. From that directory run with Python 3.11+:
   `py -3 tools/preflight.py --kit . --game "D:\L4D2-test" --stable "D:\YourOriginalL4D2"`
   If it prints BLOCK, stop before touching any game files. A mismatched engine fingerprint alone
   means no camera claim; a mismatched client fingerprint blocks F7. Do not force the hook.
2. In the **test copy only**, back up each existing file listed under kit `payload/bin` (record new
   files as well), keep the test copy separate, and place the verified payload in that test copy.
   In its `bin/.l4d2bridge/bridge.conf` set `server.plugins = True` (one entry).
   Copy `profiles/C16-capture-only.ini` over the test copy's
   `bin/.l4d2bridge/HostPlugins/hostplugin.ini`. Do not turn on other diagnostics or use an
   Asteria/Frame Generation layer for this run.
3. In PowerShell with Steam already running, set the child-process flags, then launch that copy:
   `$env:LDGF_F7_CONTINUOUS='1'; $env:LDGF_F7_PREHUD='1'`.
   `Start-Process "D:\L4D2-test\left4dead2.exe" -WorkingDirectory "D:\L4D2-test"`.
   Enter one local map. If Steam redirects to the original installation or the producer
   log at `bin/neko/plugins/LDGFF7Stage.log` lacks a fresh
   `LDGF_F7_INTERNAL_READY`, `LDGF_F7_PREHUD_CONFIG ... enabled=1` or
   `LDGF_F7_PREHUD_HOOK ... installed=1`, stop rather than repeating the run.
   These markers test actual initialisation and inheritance, not pixels.
4. When `bin/.l4d2bridge/HostPlugins/LDGFHost.log` shows a fresh `LDGF_C16_WINDOW_ARM`,
   let the map run briefly. Before exiting, use the test copy's **L4D2Bridge64** process ID
   from Task Manager (not the game PID). From the kit root:
   `py -3 tools/export.py --pid HOST_PID --build dae51fb199c28064dff6201b53b1d7939a0aee8f --session c16-first --out C16-first`.
   If the arm never appears or the exporter refuses, return the error and two fresh logs.
   Otherwise send the small capture directory (manifest and any ROI blobs) and those logs.
   Review for private machine paths before sharing publicly; return results in the private chat.
5. Close the test game; discard the isolated copy or restore the test-copy backups and remove
   newly added files. Remove the two PowerShell variables or close that shell.
   Do not make a second game run unless the first result identifies a fixable reason.

A useful positive result has two byte blobs for the same device, generation, epoch, serial and
original Present, with independently readable surface geometry. A skip or missing arm is an
explicit finding, not proof of color matching. Unknown transfer functions must remain unknown.
