"""Verify the actual Windows Host DLL on synthetic DXVK/D3D9 GPU work.

Never confuses a D3D9 synthetic source with L4D2 main-world evidence.
"""
import json
import sys
from pathlib import Path
from analyze_ldgf_async_color import verify, read_events
from verify_resident_runtime_fixture import verify_validation_layer


def main(root: Path, host_log: Path, fast_marker: bool = False,
         prewarm: bool = False, idle_delay: bool = False,
         observed_warmup: bool = False):
    stdout = (root / "stdout.jsonl").read_text(encoding="utf-8", errors="replace")
    stderr = (root / "stderr.log").read_text(encoding="utf-8", errors="replace")
    verify_validation_layer(stdout, stderr)
    completed = []
    for line in stdout.splitlines():
        try:
            event = json.loads(line)
        except json.JSONDecodeError:
            continue
        if isinstance(event, dict) and event.get("event") == "host_async_dxvk_fixture_completed":
            completed.append(event)
    assert len(completed) == 1, "actual Host/DXVK fixture did not complete exactly once"
    assert sum((prewarm, idle_delay, observed_warmup)) <= 1, (
        "incompatible startup or in-Host observation controls"
    )
    expected_prewarm = 6 if prewarm else 0
    expected_delay = 6 if idle_delay else 0
    expected_observed = 6 if observed_warmup else 0
    assert completed[0].get("presents") == 36 + expected_observed, (
        "unexpected genuine Host D3D9 Present count"
    )
    assert completed[0].get("observed_warmup_presents") == expected_observed, (
        "Host-native observation count was absent or incorrect"
    )
    assert completed[0].get("prewarm_presents") == expected_prewarm, (
        "D3D9 pre-Host warmup was missing or unrequested"
    )
    assert completed[0].get("idle_delay_steps") == expected_delay, (
        "time-only startup control was missing or unrequested"
    )
    assert completed[0].get("total_presents") == 36 + expected_prewarm + expected_observed, (
        "unexpected total device Presents after Host-only accounting"
    )
    assert completed[0].get("sdk_dispatch") is False
    assert completed[0].get("game") == "unrun"

    actual_log = host_log.read_text(encoding="utf-8", errors="replace")
    events = read_events(actual_log)
    configs = [data for kind, data in events if kind == "config"]
    summaries = [data for kind, data in events if kind == "summary"]
    cpu_receipts = [data for kind, data in events if kind == "cpu"]
    assert len(cpu_receipts) == 1, "missing bounded Host CPU-stage receipt"
    expected_fast = int(fast_marker)
    assert (len(configs) == 1
            and configs[0].get("marker_retire") == 1
            and configs[0].get("fast_marker") == expected_fast
            and configs[0].get("observed_warmup") == expected_observed), (
        "actual Host DLL or separately gated fast-marker mode did not match"
    )
    assert (len(summaries) == 1
            and summaries[0].get("marker_retire") == 1
            and summaries[0].get("fast_marker") == expected_fast), (
        "return-marker retirement summary mode mismatch"
    )
    report = verify(actual_log)
    assert report["result"] == "PASS", report["errors"]
    assert report["observed"] == 24 and report["fully_retired"]
    assert not report["fsr3_dispatch"]
    print(json.dumps({
        "result": "real Windows Host async source owner verified on DXVK fixture",
        "captured": report["captured"],
        "skipped": report["dropped"],
        "presents": completed[0]["presents"],
        "observed_warmup_presents": expected_observed,
        "prewarm_presents": expected_prewarm,
        "idle_delay_steps": expected_delay,
        "total_presents": completed[0]["total_presents"],
        "retired_while_dxvk_busy": summaries[0].get("retired_while_dxvk_busy"),
        "marker_retire": True,
        "fast_marker": fast_marker,
        "busy_probe_skipped": summaries[0].get("busy_probe_skipped"),
        "dxvk_busy_query_calls": cpu_receipts[0].get("dxvk_busy_query_calls"),
        "copy_lock_distribution": {
            key: cpu_receipts[0][key]
            for key in (
                "copy_lock_samples", "copy_lock_first_us",
                "copy_lock_rest_us", "copy_lock_p50_us",
                "copy_lock_p95_us", "copy_lock_max_us",
                "copy_lock_slow1ms"
            )
        },
        "cpu_stage_us": {stage: cpu_receipts[0][stage] for stage in (
            "source_flush_us", "copy_lock_us", "copy_submit_us",
            "return_flush_us", "marker_lock_us", "marker_submit_us",
            "dxvk_busy_query_us", "poll_cpu_us"
        )},
        "cpu_stage_us_per_captured_frame": {
            stage: round(cpu_receipts[0][stage] / report["captured"], 2)
            for stage in (
                "source_flush_us", "copy_lock_us", "copy_submit_us",
                "return_flush_us", "marker_lock_us", "marker_submit_us",
                "dxvk_busy_query_us", "poll_cpu_us"
            )
        },
        "cpu_only": True,
        "game": "unrun",
        "authoritative_world_source": False,
        "fsr3_dispatch": False,
    }, sort_keys=True))


if __name__ == "__main__":
    flags = sys.argv[3:]
    if (len(sys.argv) < 3 or len(sys.argv) > 5 or
            len(set(flags)) != len(flags) or
            not set(flags).issubset(
                {"--fast-marker", "--prewarm", "--idle-delay",
                 "--observed-warmup"}
            ) or len(set(flags) & {
                "--prewarm", "--idle-delay", "--observed-warmup"
            }) > 1):
        raise SystemExit(
            "usage: verify_host_async_dxvk.py <fixture-dir> <actual-Host-log>"
            " [--fast-marker] [--prewarm|--idle-delay|--observed-warmup]"
        )
    main(Path(sys.argv[1]), Path(sys.argv[2]),
         fast_marker="--fast-marker" in flags,
         prewarm="--prewarm" in flags,
         idle_delay="--idle-delay" in flags,
         observed_warmup="--observed-warmup" in flags)
