# Live Schema 15/Host12 outcome and performance acceptance gate

Uploaded Schema15 observer and Host12 logs were parsed directly.
Host saw 280 Version2 EHANDLE messages with stored=1, 72
legacy pointer-hash messages with history=0, and 48 ordered
CORE_ACCEPT events. Exactly 41 frames logged real raw-handle
pairs: 192 pairs, 129 changed palettes; six 8-frame
capture bursts, with six first-history and one incompatible
projection. There are zero host rejected/orphan counts and
zero bridge submit failures in the observed interval.
No source-generated frames or positive GPU depth visibility are
certified. The observer log ends at t=120 and contains no DONE;
the Host log continues beyond the final sampled view to
frame 13920. Missing observer trailer alone does not prove crash.

The existing synchronous depth GPU **diagnostic** took
total_ms median 1.901, p95 4.665, max 14.212 (48
measurements), with fence/wait time accounting for much of
the cost. This is not a production frame-time price or a
measured FG performance impact: only diagnostic bursts ran.
Still, attaching that exact blocking path to every generated
frame would jeopardize latency. New Host default DISABLES
that GPU depth probe in normal baseline/experimental prep;
LDGF_HOST_SYNC_DEPTH_PILOT=1 restores the exact previous
bounded diagnostics for controlled tests. No new API,
bridge message, hook, GPU compute, raster output or GF behavior.

What has actually improved: transport and pair correctness.
What has **not** improved: screen pixel quality. The present
camera-only provider must be replaced with an independently
leased model raster sourced from exact installed MDL/VVD/VTX
revision, both bone palettes and a certified world-depth
mask. The existing live_raster.inc/semantic_motion shaders
are diagnostic prototypes; they do not yet produce displayed
generated image pixels. Compare baseline A and new B using
identical original frames, identical model loads, the same
FG multiplier, and independent p50/p95 latency.
No product success claim before that A/B.
