LDGF F7 NATIVE DEPTH METADATA — ONE ZIP, NO INSTALLER

Backup any original L4D2DangoMusic.dll, LDBHostExtension.dll and hostplugin.ini.
Close the game; extract this ZIP directly into the game root next to
left4dead2.exe, merging its bin/ folder. No .cmd or PowerShell required.
The research Bridge and server.plugins=True must already be installed.
This package does not modify bridge.conf, DXVK or music config.json.

Launch local offline -insecure; enable DangoMusic world-follow lyrics;
run a map briefly; then upload LDGFHost.log. Studio Observer is unnecessary.

Expected LDGF_F7_STAGE_READ, LDGF_F7_IMAGE_META schema=2 for
postscene/present color/depth, LDGF_F7_COPY_PREFLIGHT and LDGF_F7_STAGE_PAIR.
This logs D3D9 format, dimensions, sample type/quality and Vulkan format,
usage, tiling, layout, sample count, flags, mip/layers. No image handles
or scene pixels leave Host. metadata_candidate=1 NEVER grants GPU permission:
gpu_copy_submitted=0, gpu_lease=0 and sdk_dispatch=0 by design.

Do not install in VAC/multiplayer. Restore backups after the test.
