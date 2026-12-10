"""Summarize four independent real-Host/DXVK synthetic ABBA traces.

No direct FPS prediction is warranted: CPU wall times on Wine/llvmpipe have
large scheduler variance. Every trace must satisfy the source-owner verifier.
"""
import json
import statistics
import sys
from pathlib import Path

from analyze_ldgf_async_color import read_events, verify

ORDER = ("marker-a", "fast-a", "fast-b", "marker-b")
PERF = (
    "copy_lock_us", "copy_lock_first_us", "copy_lock_rest_us",
    "copy_lock_p50_us", "copy_lock_p95_us", "copy_lock_max_us",
    "copy_lock_slow1ms", "dxvk_busy_query_us", "poll_cpu_us",
    "source_flush_us", "return_flush_us", "marker_lock_us",
)


def summarize(traces):
    if set(traces) != set(ORDER):
        raise ValueError("must supply four ABBA mode traces")
    rows = {}
    for name in ORDER:
        raw = traces[name]
        receipt = verify(raw)
        if receipt["result"] != "PASS" or receipt["captured"] != 24:
            raise ValueError(f"{name} rejected: {receipt['errors']}")
        items = read_events(raw)
        config = [x for k, x in items if k == "config"]
        cpu = [x for k, x in items if k == "cpu"]
        summary = [x for k, x in items if k == "summary"]
        expected = int(name.startswith("fast"))
        if (len(config) != 1 or len(cpu) != 1 or len(summary) != 1 or
                config[0]["fast_marker"] != expected or
                summary[0]["fast_marker"] != expected or
                cpu[0]["copy_lock_samples"] != 24):
            raise ValueError(f"{name}: experimental variant/latency proof mismatch")
        row = {key: cpu[0][key] for key in PERF}
        row["dxvk_busy_query_calls"] = cpu[0]["dxvk_busy_query_calls"]
        row["copy_lock_samples"] = cpu[0]["copy_lock_samples"]
        locks = [data for kind, data in items if kind == "lock"]
        assert len(locks) == 24, f"{name}: missing frame-tagged queue-lock samples"
        heaviest = max(locks, key=lambda x: x["elapsed_ns"])
        row["worst_lock_present"] = {
            "frame": heaviest["frame"],
            "uid": heaviest["present_uid"],
            "slot": heaviest["slot"],
            "other_owners": heaviest["other_owners"],
            "latency_us": round(heaviest["elapsed_ns"] / 1000, 3),
            "is_first_capture": heaviest["capture_index"] == 1,
        }
        row["slow_locks"] = [
            {
                "frame": lock["frame"],
                "slot": lock["slot"],
                "other_owners": lock["other_owners"],
                "latency_us": round(lock["elapsed_ns"] / 1000, 3),
            }
            for lock in locks if lock["elapsed_ns"] >= 1_000_000
        ]
        row["captured"] = receipt["captured"]
        row["fully_retired"] = receipt["fully_retired"]
        rows[name] = row
    groups = {}
    for label, names in (
        ("marker", ("marker-a", "marker-b")),
        ("fast", ("fast-a", "fast-b")),
    ):
        groups[label] = {
            key: statistics.median(rows[name][key] for name in names)
            for key in PERF
        }
    return {
        "result": "PASS",
        "order": list(ORDER),
        "traces": rows,
        "median_of_two": groups,
        "captured_each": 24,
        "test_environment": "synthetic D3D9 DXVK 2.6.1 Wine llvmpipe",
        "fsr3_dispatch": False,
        "game": "unrun",
        "performance_claim": "none; cold-start and queue contention unisolated",
    }


def main(root):
    traces = {
        name: (root / name / "host.log").read_text(
            encoding="utf-8", errors="replace"
        )
        for name in ORDER
    }
    print(json.dumps(summarize(traces), sort_keys=True, indent=2))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: summarize_ldgf_async_abba.py <host-async-run-dir>")
    main(Path(sys.argv[1]))
