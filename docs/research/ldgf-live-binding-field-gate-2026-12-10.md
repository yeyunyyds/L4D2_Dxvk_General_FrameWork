# LDGF live bound Color/Depth identity research — Camera → Present

This experiment is a *real-game sampling improvement*, not a world-frame
certification or FSR3 implementation. Client → Host Present UID 64/64 matching
was established from user game logs, but the old 64-UID startup window
predated any actual game camera packets. The original Host phase probe
requires untrusted producer claims for Main, WorldDepth and BeforeHUD;
none are presently authenticated by the game.

## New independently sampled field path

The **PhaseSurface** Host research DLL now accepts
`[LDGF] LiveBindingProbe=1` in the adjacent `hostplugin.ini`.
Its default when absent is **OFF**. This collects at most 24 observations
**per live device generation**. It ignores menu Presents until the first
actual game Camera message (nonzero view), then reads currently bound RT0
and depth via D3D9/DXVK metadata and reads again at the matching
BeforePresent callback. A successful matching AfterPresent callback
emits `LDGF_LIVE_BINDING` with exact Host UID, view, two availability
flags, completeness and same-image/extent/format/layout comparisons.
Only the first Camera message for each view is sampled. All raw Vulkan
image handles remain private and transient, never written to logs or
retained across device Reset.

The code performs **no GPU submission, waits, copies, transitions,
layout changes, frame generation or injection**. Successful metadata
comparisons are explicitly not evidence of world frame content or any
HUD-before boundary: the first Camera signal is an untrusted message;
both snapshots may already be post-HUD and an image may have been
overwritten without rebinding.

Both DeviceDestroy and BeforeReset report a `LDGF_LIVE_BINDING_STOP`
summary and invalidate the generation-scoped snapshot. The portable
gate refuses wrong UID, failed backend, absent depth, generation drift,
repeat camera and attempts beyond the 24-pair budget.

## Field use (research only)

Use the new **HostPluginsPhaseSurface** DLL and its packaged
`hostplugin.ini`, along with the matching research Bridge Client/Host
trio. Retain the existing `server.plugins=True`. Launch an isolated
game with `-insecure`, enter a map and perform a few ordinary camera
movements. `LDGFHost.log` should contain
`LDGF_LIVE_BINDING_CONFIG ... enabled=1` and at least one
`LDGF_LIVE_BINDING ... view>0 ...` record.

Interpret changed-depth and same-color results only as **binding
transitions** between observed camera and Present. Neither is proof
of the world-render phase; further engine-independent instrumentation
must certify frame content, occlusion, depth pixel history and GPU leases.
There is still **no FSR3 Dispatch**.

Do not install this research DLL on ordinary multiplayer/VAC sessions.
