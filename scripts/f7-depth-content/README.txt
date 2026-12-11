LDGF F7 HDR COLOR + D24S8 DEPTH PIXEL SAMPLING (RESEARCH ONLY)
================================================================

One ZIP / direct bin folder replacement, no scripts. Back up old Host DLL
and hostplugin.ini, close the game, unzip into the L4D2 root beside
left4dead2.exe. It ONLY contains LDGF's independent x86 F7 producer and
updated x64 Host plus INI; DangoMusic and DXVK/Bridge are untouched.

Run -insecure offline in a scene showing actual 3D geometry (not menu).
F7GpuSnapshot=1 in the INI triggers at most ONE GPU submit per device.
The previously verified Color+Depth GPU copy is unchanged except that
a 5x5 grid of private D24 depth tiles is also copied to a 6400-byte
coherent staging buffer in the SAME Vulkan command buffer and fence.

HostPlugins/LDGFHost.log:
  LDGF_F7_GPU_COPY captured=1 private_gpu_fenced=1 source_returned=1
  LDGF_F7_DEPTH_PIXELS schema=1 count=1600 tiles=25 tile_size=8
    min24 max24 zero full mid varied_tiles quant_buckets nonflat nontrivial
or LDGF_F7_DEPTH_PIXELS_REFUSED / LDGF_F7_GPU_COPY_REFUSED

D24 is UNORM24 depth: low 24 bits of every copied 32-bit buffer word.
High eight bits are undefined and ignored. No raw pixels, screen captures
or identifiers are logged, only aggregates. A nonflat result provides
evidence of nontrivial private depth contents; it cannot independently
prove correct world geometry, pre-HUD separation, reverse-Z convention,
near/viewmodel content, temporal stability or FSR3 suitability.

This experiment synchronously waits for its first GPU copy and can
stall or crash unsupported drivers. Offline/non-VAC only.
No FSR3 dispatch, no ongoing readback, no frame-generation exposure.
