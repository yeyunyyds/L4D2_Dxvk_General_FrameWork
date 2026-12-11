# F7 exact-stage camera vs depth: positive field result, before reprojection

Field source: LDGFHost(20261211-082645).log, 3138 lines.
Research build: LDGF-F7-Native-Engine-Camera-ONE-ZIP (CI 48739461202).

- All three Type9 Type8 exact-wire pairs matched, \`wire_matched=1\`,
  \`wire_uid_gap=1\`, \`engine_status=3\`, \`candidate_ready=1\`,
  \`finite=1\`, \`nonidentity=1\`.
- Across frames 1->2 both engine view and world-to-screen matrix changed;
  \`engine_view_delta=3.96875\`, \`engine_screen_delta=113.2448\`,
  while depth tile means changed 16/25 and depth coverage changed 3/25.
- Frames 2->3 camera matrices and all 25 depth tile means/coverage were
  unchanged. This refutes the prior *specific* concern that the depth
  copy was visibly stale despite a changed candidate camera in these
  three samples. It does not prove general temporal coherence.
- Three private HDR+depth copies succeeded at 4.051, 2.358, 2.794ms,
  each fenced and source-returned, private image retired 3/3.
- F7 postscene to before-Present pairs 24/24, ordered and qualified.
- D3D9 fixed-function GetTransform stayed identity in all 3 samples
  despite changes in native engine matrices. It is rejected as a camera
  source.
- No world view/projection geometry proof, no depth-to-camera reprojection,
  no motion vectors, no verified pre-HUD input, no FSR3.

Next: use the same 1600 D24 tile samples already in staging, with the
same F7 candidate world-to-clip matrix from Type9, to attempt sparse
previous/current reprojection. A 25 x 8 x 8 sampling grid provides only
small image coverage, so lack of correspondence must be reported as
\`insufficient_overlap\`, not as bad geometry. Do not introduce a
fourth GPU copy or any new renderer hook.
