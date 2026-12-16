# Offline LDGF cadence check

This is analysis of a normalized CSV, not a collector, frame generator or latency test.
Use source timestamps from independently identified real rendered frames; use display
timestamps only from the intended swap chain's displayed-event stream on the same
monotonic clock. Do not substitute successful Present, interpolation dispatch, or
Host-observed cadence for display events. Use "unknown" unless frame attribution
comes from independently matched evidence; do not infer generation from alternation.

    time_ns,stream,kind
    0,source,source
    0,display,original
    12500000,display,unknown

    python ldgf_cadence.py events.csv --start-ns 0 --end-ns 10000000000
    python -m unittest -v

Compare comparable scenes for each run, excluding loading, with one fixed window per
run. Rates are observed event counts per window, not proof of capture completeness;
validate trace loss, ownership and timestamps separately. A stream with no events
has unknown rate, not 0 Hz. With fewer than 100 intervals tail P99 is withheld.
Use a separate input-to-photon measurement before claiming responsiveness.

For paired FG-off/on analysis, run:

    python compare_trials.py --off-csv off.csv --off-json off.json --on-csv on.csv --on-json on.json

Each JSON records `events_sha256` of its CSV, integer `start_ns` and `end_ns`,
`fg_enabled` (boolean), `lost_events` (from the capture), and false-by-default
preflight assertions `display_owner_verified`, `capture_loss_checked`,
`fixed_scene_window`. Record the same nonempty values for `scene`, `gpu_driver`,
`resolution`, `refresh`, `display_mode`, `frame_cap`, `vrr`,
`settings_sha256`, `renderer_sha256`, and `capture_method`. The settings hash
covers all effective controls except the FG toggle; the renderer hash pins the
same binary in both runs. Use the same same-clock technique for source and
display events, without assuming that same clock means same frame identity.
Only set an assertion after checking the raw evidence. Metadata is not an
independent witness, so this program deliberately returns no pass/fail verdict.
