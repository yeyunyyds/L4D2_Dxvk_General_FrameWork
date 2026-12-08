Offline attestation evidence correction:

Uploaded client(6).dll COFF TimeDateStamp is 0x6afcccab (2026-11-17 21:52:43 UTC), calculated from actual PE header, NOT 0x691cf22b. Correct the pinned value. This is a fail-closed exact version check, not a relaxable timestamp.

Clarify JSON capability flags: only client CModelRenderSystem RTTI/vtable/body string verification may set verified_static_entry=true. StudioRender and engine merely validate known PE SHA and marker strings; their verified_static_entry remains false while verified_static_markers may be true. Runtime entity, palette, rendering phase and actual per-pixel depth all remain unverified.

GitHub synthetic fixture CI does not contain proprietary uploaded module bytes and cannot replace an offline run against the uploaded files. Maintain the separation.
