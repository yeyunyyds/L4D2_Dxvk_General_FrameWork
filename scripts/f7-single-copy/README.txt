LDGF F7 ONE-SHOT GPU HDR COLOR + D24S8 DEPTH (RESEARCH ONLY)
================================================================

Direct-extract the inner ZIP to the root next to left4dead2.exe.
Back up existing LDGF Host DLL/hostplugin.ini; close the game first.
This replaces only LDGF's standalone LDGFF7Stage x86 DLL and x64
LDBHostExtension.dll plus F7 hostplugin.ini. It DOES NOT bundle or
replace DangoMusic, DXVK, Bridge, shader files or other plugins.

NOTE: F7GpuSnapshot=1 is ENABLED in this experimental INI.
After the first verified F7 Host stage message (offline map only),
the Host may block until native DXVK source writes finish, copy one
RGBA16F Color + D24S8 Depth pair into private Vulkan GPU images,
wait a 250ms fence and restore original image layouts. May cause a
single frame pause, GPU API error, or game crash on unsupported systems.
Do NOT run on VAC/public servers. Only test -insecure, offline.

LDGFHost.log will record:
  LDGF_F7_GPU_CONFIG schema=1 compiled=1 enabled=1
  LDGF_F7_GPU_COPY schema=1 captured=1 private_gpu_fenced=1 source_returned=1
or
  LDGF_F7_GPU_COPY_REFUSED (exact error; one attempt; no retry)
  LDGF_F7_GPU_QUARANTINE (GPU ownership not safely discharged)

No actual pixel readback or visual scene validation yet, even on
successful fence completion. FSR3 dispatch stays disabled.
No F7 keypress, no world-lyric activation or Studio Observer needed.
