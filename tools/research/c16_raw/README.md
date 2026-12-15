# Read a packet returned by the C16 bin-only kit

Run `python3 ingest.py C16-YYYYMMDD-HHMMSS.bin --kit path/to/exact-C16.zip`.
The C16 ZIP is the unchanged consolidated C16 capture-runtime archive bundled
in the portable diagnostic; SHA-256 is fixed in the reader. You can pass
`--host-log LDGFHost.log` and `--f7-log LDGFF7Stage.log` if already available.

This never starts the game, rewrites the supplied inputs or asks for another
capture. It treats the raw mailbox snapshot as returned data and does not
establish who produced it. A matching Host receipt is corroboration, not a
run authentication mechanism. “pair-ready” means only that both regions
decode with comparable geometry and matching frame identifiers; it does
not certify tone mapping, HUD, motion, frame generation or real display.

Run the synthetic regression cases against the pinned real kit with
`python3 test_ingest.py path/to/exact-C16.zip`.
