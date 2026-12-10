"""Compare cold, D3D9-Present warmup and matched idle-delay real Host ABBA sessions.

This is an attribution experiment on Wine/llvmpipe, NOT a reliable GPU
performance benchmark. Each session's lifetime and lock records must
independently pass the fail-closed Host validator.
"""
import json
import statistics
import sys
from pathlib import Path

from analyze_ldgf_async_color import read_events
from summarize_ldgf_async_abba import ORDER, summarize


def compare(cold, warmed, idled=None, observed=None):
    c = summarize(cold)
    w = summarize(warmed)
    delay = summarize(idled) if idled is not None else None
    natural = summarize(observed) if observed is not None else None
    rows = {}
    for name in ORDER:
        coldrow, warmrow = c["traces"][name], w["traces"][name]
        rows[name] = {
            "mode": "fast" if name.startswith("fast") else "marker",
            "cold_worst": coldrow["worst_lock_present"],
            "warm_worst": warmrow["worst_lock_present"],
            "cold_frame2_us": _at_frame(cold[name], 2),
            "warm_frame2_us": _at_frame(warmed[name], 2),
            "cold_p95_us": coldrow["copy_lock_p95_us"],
            "warm_p95_us": warmrow["copy_lock_p95_us"],
            "cold_owners_retired": coldrow["fully_retired"],
            "warm_owners_retired": warmrow["fully_retired"],
        }
        if delay is not None:
            delayed = delay["traces"][name]
            rows[name].update({
                "idle_worst": delayed["worst_lock_present"],
                "idle_frame2_us": _at_frame(idled[name], 2),
                "idle_p95_us": delayed["copy_lock_p95_us"],
                "idle_owners_retired": delayed["fully_retired"],
            })
        if natural is not None:
            observed_row = natural["traces"][name]
            rows[name].update({
                "observed_worst": observed_row["worst_lock_present"],
                "observed_frame2_us": _at_frame(observed[name], 2),
                "observed_p95_us": observed_row["copy_lock_p95_us"],
                "observed_owners_retired": observed_row["fully_retired"],
            })
    stages = ("cold_frame2_us", "warm_frame2_us")
    if delay is not None:
        stages += ("idle_frame2_us",)
    if natural is not None:
        stages += ("observed_frame2_us",)
    medians = {
        label: {
            stage: statistics.median(rows[name][stage] for name in ORDER
                                     if rows[name]["mode"] == label)
            for stage in stages
        }
        for label in ("marker", "fast")
    }
    return {
        "result": "PASS",
        "cold_prewarm_presents": 0,
        "warm_prewarm_presents": 6,
        "idle_delay_steps": 6 if delay is not None else 0,
        "observed_host_presents": 42 if natural is not None else None,
        "observed_unborrowed_presents": 6 if natural is not None else None,
        "host_observations_per_run": 24,
        "runs": rows,
        "frame2_medians": medians,
        "causality": "unknown: software Vulkan scheduling and startup variability",
        "fsr3_dispatch": False,
        "game": "unrun",
    }


def _at_frame(log, frame):
    records = [row for kind, row in read_events(log)
               if kind == "lock" and row.get("frame") == frame]
    if len(records) != 1:
        raise ValueError(f"exactly one copied frame {frame} required")
    return round(records[0]["elapsed_ns"] / 1000, 3)


def load(root):
    return {
        name: (root / name / "host.log").read_text(
            encoding="utf-8", errors="replace"
        )
        for name in ORDER
    }


def main(root):
    cold, warm, idle, natural = (
        load(root), load(root / "warm"), load(root / "idle"),
        load(root / "observed")
    )
    for label, mode, expected_present, expected_idle, expected_observed in (
            ("cold", cold, 0, 0, 0), ("warm", warm, 6, 0, 0),
            ("idle", idle, 0, 6, 0), ("observed", natural, 0, 0, 6)):
        if len(mode) != 4:
            raise ValueError(f"{label}: missing ABBA Host trace")
        for name in ORDER:
            configs = [v for k, v in read_events(mode[name]) if k == "config"]
            if len(configs) != 1 or configs[0].get("enabled") != 1:
                raise ValueError(f"{label}:{name} invalid Host config")
            folder = label if label != "cold" else ""
            stdout = (root / folder / name / "stdout.jsonl")
            completed = []
            for line in stdout.read_text(encoding="utf-8", errors="replace").splitlines():
                try:
                    record = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if isinstance(record, dict) and record.get("event") == "host_async_dxvk_fixture_completed":
                    completed.append(record)
            if (len(completed) != 1 or
                    completed[0].get("prewarm_presents") != expected_present or
                    completed[0].get("idle_delay_steps") != expected_idle or
                    completed[0].get("observed_warmup_presents") != expected_observed or
                    completed[0].get("presents") != 36 + expected_observed or
                    completed[0].get("total_presents") != 36 +
                    expected_present + expected_observed):
                raise ValueError(f"{label}:{name}: actual startup control identity mismatch")
    print(json.dumps(compare(cold, warm, idle, natural), sort_keys=True, indent=2))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: compare_ldgf_async_prewarm.py <host-async-run-dir>")
    main(Path(sys.argv[1]))
