LDGF Camera Core live pilot — Host schema 12 (diagnostic only)

This is a single-file replacement for the existing experimental Host extension.
It reuses the existing ordered observer and native depth snapshot path; no
new hook, LDB change, FSR3, geometry cache or model raster. The shader is the
verified no-statistics semantic_camera_core.comp. No per-pixel statistics
buffer, atomic operations, or image readback. Timestamp queries are retained.
The copy/restore and compute waits are still synchronous. This is a bounded
performance and ordered-frame test, not a production frame generation release.

Requirements: same working ordered LDB 1.3.6 extension, existing Observer,
DXVK 2.6.1 expected. Keep your currently working game configuration.
Exit game and Host fully, back up HostPlugins/LDBHostExtension.dll, replace
only that DLL. Do not replace any other components or prepare models.
Play normally for the usual observation session. Upload HostPlugins/LDGFHost.log.
First line must contain schema=11 camera_core=1 gpu_stats=0.
LDGF_DEPTH_SPLIT and LDGF_DEPTH_TIMING measure real copy/restore/private costs.
LDGF_CORE and LDGF_CORE_ACCEPT report ordered candidate frame/history.
Only previously observed Studio phase 2,1,1 is sampled (max 48 captures).
No depth content validation or motion correctness assertion from this pilot.
A missing phase means no sample, not a failure of the core. History is
discontinued on source image change, discontinuity, projection change, reset,
or failed Present. No generated frames or game output modification.
Rollback: restore the backed-up DLL after exiting game and Host.

Schema 10 remains frozen at 8bdd694af28833ca301067aee302e805c480dd12.

Host schema 12: accepts both original diagnostic PoseType=2
(identity is an unverified pointer hash) and new VerifiedPoseType=3,
Version2 (identity is a producer-verified raw CBaseHandle containing
entry/serial). Only Type3 enters pose history; old Type2 is logged
as LDGF_POSE_LEGACY and cannot match across frames. This is NOT
independent entity-list lifetime verification, confirmed native
Present or depth visibility. Logs LDGF_POSE_EHANDLE with stored and
explicit native_present_verified=0. Camera-only GPU behavior is
unchanged. Install alongside Observer 0.2.5 in a local offline
session; restore both prior DLLs to roll back.

Performance baseline mode (default starting from this change):
the old synchronous 48-sample depth-GPU pilot is OFF unless the exact
process environment variable LDGF_HOST_SYNC_DEPTH_PILOT=1 is set before
game/Host startup. Startup log prints sync_depth_pilot=0/1. With 0,
no GPU depth copy, wait or Vulkan submission is triggered by this
diagnostic extension. EHANDLE transport, camera messages, frame
ordering and pose pairing continue normally. With 1, the same previous
bounded 48-sample depth probe and timing logs are available; no
rendered pixels are changed in either mode. Do not compare previous
GPU-probe-on frame times with a new baseline as if both were the
same workload. Restore the old Host DLL to roll back completely.

LDGF research UID3: copy HostPluginsPhaseSurface/LDBHostExtension.dll and
HostPluginsPhaseSurface/hostplugin.ini together into the HostPlugins folder.
[LDGF] WirePresent=1 enables only bounded Present UID receipts.
INI takes precedence over LDGF_HOST_WIRE_PRESENT; absence falls back to env.
Configuration is read at DLL startup. No FSR3 dispatch is enabled.
