LDGF F7 SPATIAL & THREE-FRAME DEPTH PROOF — DIRECT BIN ZIP

Back up the current LDGF Host DLL and hostplugin.ini. Close the game,
extract the inner ZIP directly to the L4D2 root next to left4dead2.exe.
Only LDGFF7Stage.dll, Host DLL and hostplugin.ini are included.
DangoMusic, Bridge, DXVK and other plugins are NOT modified.
No installer or F7 key. Run -insecure OFFLINE only.

A maximum of three native HDR Color + D24 Depth snapshot submissions
occur at different F7 primary-scene witness serials, >=45 apart.
Each GPU copy is fenced, has its DXVK source returned, then maps only
25 tiny 8x8 depth patches (6.4KB), logs aggregate spatial information
and immediately releases the private GPU memory and COM pins.
If ANY GPU fence/return/staging operation fails, stop further attempts.
No overlapping snapshots and no GPU queue work outside those frames.

Look for these Host records:
  LDGF_F7_GPU_CONFIG schema=2 enabled=1 maximum=3 temporal_depth=1
  LDGF_F7_GPU_COPY schema=2 seq=1..3 captured=1 ...
  LDGF_F7_DEPTH_PIXELS schema=2 seq=1..3 ...
  LDGF_F7_TILE_GRID schema=1 seq=1..3 row=0..4 means24=...
  LDGF_F7_TEMPORAL_DELTA schema=1 seq=2..3 changed_mean_tiles=...
  LDGF_F7_GPU_RETIRED or LDGF_F7_GPU_COPY_REFUSED if errors occur.

A changing tile average is evidence of pixel content variation, NOT
proof of correct geometrical reprojection or temporal alignment.
Zero motion is valid in some scenes; a single non-flat frame is not
enough to infer normal/reversed Z, world-only vs viewmodel or HUD.
No FSR3, no production use, no VAC/public sessions.
