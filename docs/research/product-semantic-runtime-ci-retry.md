# Runtime fixture CI retry

a758af7 CI 47971587704 passed the syntax and GPU regression stages, including
24 full-output cases (348960 equal bytes) and 12288 direct projections.
The linked runtime fixture was not built because the existing script tried
to mkdir .research/fg-fixture without its parent on the clean CI runner.
No actual backbuffer, capture gate, or Reset result exists from that run.

Fix recursive output directory creation, resolve and verify generated include
paths, explicitly set the intended fixture mode, locate Wine and the 64-bit
software Vulkan ICD robustly. Require actual validation-layer insertion in
the runtime verifier. Keep all expected pixel and capture gate assertions
unchanged; no weakening of the acceptance criteria, no product changes or
additional artifact. Retry resident CI only.
