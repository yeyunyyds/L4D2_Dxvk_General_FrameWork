# C16 private ROI producer

Fixed source baseline d4969c22496205b383bb5c8c66bec37e07fc7fcb. The diagnostic key is [LDGF] C16RegionEvidence in hostplugin.ini, default 0. It does not enable any existing capture pilots. F7 async capture supplies the first private color image. The existing display residual copy supplies its second color image (final). If that existing copy does not run, the final side stays absent. The producer never starts an extra full-frame copy or a new GPU submission.

The bounded session reserves only one source group, during the first eight primary Presents after a warm-up receipt: the existing F7/pre-HUD ledger must bind a queued final copy to a successful, ordered original Present. Ordinary Presents cannot arm it or spend the budget. A single `LDGF_C16_WINDOW_ARM` identifies the bound generation, epoch and warm-up serial. Only a later F7 stage in that identity can reserve; this does not certify world pixels or HUD semantics. If identity changes before reservation, restart the diagnostic session; it does not rearm. The limit stops new reservations, not completion of that group: delayed GPU receipts may publish after the eighth Present only for the already reserved identity and through the existing completion checks. It records the center 8x8 region from each supported private image in its original command buffer before restoring shader-read layout. The transfer-source image usage already exists. Staging is coherent and host-visible. Mapping and publishing require the existing copy and DXVK return fences and a matched original Present. Unknown or failed work stays on the pre-existing quarantine path. No GPU work, waits, callback file writes or resource-lease changes are introduced when off. A session that reserves a group and misses it does not choose another source. Only one read-only pagefile mapping is retained until process exit.

On Windows the independent exporter reads the existing producer mailbox by PID and writes an immutable package to a new directory. Specify the actual executable build and a unique session label from the capture provenance:

    python tools/research/c16/export.py --pid PID --build BUILD --session SESSION --out NEW_DIRECTORY

This snapshots currently published bytes. Uncompleted or unavailable sides produce a skip row and no blob. A source with no identified primary Present cannot yield a paired manifest. Capture events are source UIDs (F7 stage and final BeforePresent). Completion events are the primary AfterPresent callback UIDs where double-fenced bytes became available, possibly later. Transfer is unknown on both sides. Viewport-normalized coordinates describe the actual center-of-image region, so unequal viewports may yield differing coverage.

Portable fixture regression:

    python -B tools/research/c16/test_export.py

The fixture/pair directory is a complete synthetic package for the S checker at 2541b843. No bytes in the fixture originate in a game. Real sampling needs a supported R16G16B16A16_SFLOAT or B8G8R8A8_UNORM image on its respective path. No independent scene/HUD or transfer-function certification is asserted.
