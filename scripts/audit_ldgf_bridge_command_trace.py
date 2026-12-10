"""Bounded x86 LDB Client D3D9 command-attempt transcript audit.

These records are local to each attempted Present on one Client producer
thread; they do NOT attest actual GPU submission, one game frame, renderer
source, HUD boundary, depth contents or FSR3 SDK eligibility.

Origin: research/ldgf-d3d9-command-trace at the locked custom LDB adapter.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path
from collections import defaultdict

MAX_BYTES = 8 * 1024 * 1024
MAX_PRESENTS_PER_THREAD = 64
PREFIX = "LDB_D3D9_COMMAND"
ZERO = ("native_gpu_executed", "world_verified", "prehud_verified",
        "depth_pixels_verified", "sdk_dispatch")
COUNTS = ("begin", "end", "set_rt0", "set_depth", "draw",
          "draw_indexed", "clear")
SEQUENCE = ("first", "last", "last_target", "last_depth", "first_draw",
            "last_draw")
SCENE = ("scenes", "last_scene_draws", "max_scene_draws", "last_scene_end")
WIRE = ("client_uid", "swapchain_id", "published")


def parse(raw: str):
    entries = []
    for line in raw.splitlines():
        parts = line.strip().split()
        if not parts or parts[0] != PREFIX:
            continue
        entry = {}
        for field in parts[1:]:
            if "=" not in field:
                continue
            key, value = field.split("=", 1)
            if value.isdigit():
                entry[key] = int(value)
            else:
                entry[key] = value
        entries.append(entry)
    return entries


def audit(raw: str) -> dict:
    entries = parse(raw)
    errors = []
    threads = defaultdict(list)
    schemas = {r.get("schema") for r in entries}
    if len(schemas) > 1:
        errors.append("multiple Client wire versions in one process-session log")
    for r in entries:
        schema = r.get("schema")
        if schema not in (1, 2, 3) or r.get("origin") != (
                "client_publish" if schema == 3 else "client_attempt"):
            errors.append("not a pinned Client attempt/publish wire schema")
            continue
        if schema == 3:
            if any(not isinstance(r.get(k), int) or r[k] < 0 for k in WIRE):
                errors.append("invalid published Present UID fields")
                continue
            if (r["client_uid"] > 0xffffffff or
                    r["swapchain_id"] > 0xffffffff or r["published"] != 1):
                errors.append("invalid Client published Present UID or status")
        elif any(k in r for k in WIRE):
            errors.append("legacy Client attempt schema cannot assert published IPC UID")
        if any(r.get(k) != 0 for k in ZERO):
            errors.append("attempted D3D9 Client command elevated to renderer/GPU authority")
        if not isinstance(r.get("thread"), int) or r["thread"] <= 0:
            errors.append("missing x86 producer-thread identity")
            continue
        if any(not isinstance(r.get(k), int) or r[k] < 0 for k in (
            "epoch", "present_attempt", *COUNTS, *SEQUENCE,
        )):
            errors.append("invalid numeric Client event fields")
            continue
        if r["schema"] == 1 and any(k in r for k in SCENE):
            errors.append("legacy schema cannot assert completed-scene evidence")
        if r["schema"] == 2 and any(
            not isinstance(r.get(k), int) or r[k] < 0 for k in SCENE
        ):
            errors.append("invalid or missing schema-2 completed-scene fields")
            continue
        if r["epoch"] < 1 or r["present_attempt"] < 1 or (
            r.get("balanced") not in (0, 1)
        ):
            errors.append("invalid Client epoch/present/scene accounting")
        threads[r["thread"]].append(r)

    total = {
        "present_attempts": len(entries),
        "begin_attempts": 0, "end_attempts": 0, "rt0_binds": 0,
        "depth_binds": 0, "draw_attempts": 0,
        "draw_indexed_attempts": 0, "clear_attempts": 0,
        "scene_unbalanced_attempts": 0,
        "completed_scene_attempts": 0,
        "multi_scene_present_intervals": 0,
        "present_intervals_with_scene_evidence": 0,
        "peak_completed_scene_draws": 0,
        "legacy_scene_evidence_unknown_intervals": 0,
        "wire_published_present_attempts": 0,
    }
    for tid, rows in threads.items():
        if len(rows) > MAX_PRESENTS_PER_THREAD:
            errors.append("per-thread Present diagnostic cap exceeded")
        last_end = 0
        last_present = 0
        last_epoch = 0
        for row in rows:
            first = row["first"]
            end = row["last"]
            if not first or end < first or first <= last_end:
                errors.append("Client API ordinals overlap or regress on one thread")
            if row["present_attempt"] != last_present + 1:
                errors.append("Client Present attempts not contiguous on one thread")
            if row["epoch"] < last_epoch:
                errors.append("Client Reset epoch regressed")
            if (last_epoch and row["epoch"] > last_epoch and
                    first - last_end - 1 < row["epoch"] - last_epoch):
                errors.append("Client Reset epoch exceeds skipped command ordinals")
            for key in SEQUENCE[2:]:
                value = row[key]
                if value and not (first <= value < end):
                    errors.append("resource/Draw attempt ordinal escaped its Present span")
            if bool(row["set_rt0"]) != bool(row["last_target"]):
                errors.append("RT0 command count disagrees with recorded last bind")
            if bool(row["set_depth"]) != bool(row["last_depth"]):
                errors.append("depth command count disagrees with last bind")
            count_draws = row["draw"] + row["draw_indexed"]
            if bool(count_draws) != bool(row["first_draw"]) or (
                bool(count_draws) != bool(row["last_draw"])
            ):
                errors.append("Draw count disagrees with first/last Draw ordinals")
            if row["first_draw"] and row["first_draw"] > row["last_draw"]:
                errors.append("Draw attempt ordinal order invalid")
            if end - first + 1 != sum(row[k] for k in COUNTS) + 1:
                errors.append("attempted Client command count does not match ordinal span")
            if row["balanced"] and (row["begin"] != row["end"] or row["begin"] == 0):
                errors.append("balanced flag contradicts Begin/End count")
            if row["schema"] >= 2:
                scenes = row["scenes"]
                last_scene_draws = row["last_scene_draws"]
                max_scene_draws = row["max_scene_draws"]
                last_scene_end = row["last_scene_end"]
                if (scenes > min(row["begin"], row["end"]) or
                        (row["balanced"] == 1 and scenes == 0) or
                        (scenes == 0 and (last_scene_draws or max_scene_draws or last_scene_end)) or
                        (scenes > 0 and not first <= last_scene_end < end) or
                        last_scene_draws > max_scene_draws or
                        max_scene_draws > count_draws):
                    errors.append("completed-scene Client counters contradict Present ordinal span")
                total["completed_scene_attempts"] += scenes
                total["multi_scene_present_intervals"] += scenes > 1
                total["present_intervals_with_scene_evidence"] += scenes > 0
                total["peak_completed_scene_draws"] = max(
                    total["peak_completed_scene_draws"], max_scene_draws
                )
            else:
                total["legacy_scene_evidence_unknown_intervals"] += 1
            if row["schema"] == 3:
                total["wire_published_present_attempts"] += 1
            total["begin_attempts"] += row["begin"]
            total["end_attempts"] += row["end"]
            total["rt0_binds"] += row["set_rt0"]
            total["depth_binds"] += row["set_depth"]
            total["draw_attempts"] += row["draw"]
            total["draw_indexed_attempts"] += row["draw_indexed"]
            total["clear_attempts"] += row["clear"]
            total["scene_unbalanced_attempts"] += row["balanced"] == 0
            last_end = end
            last_present = row["present_attempt"]
            last_epoch = row["epoch"]
    if not entries:
        errors.append("no x86 Client command trace records")
    uids = [r["client_uid"] for r in entries
            if r.get("schema") == 3 and isinstance(r.get("client_uid"), int)]
    if len(set(uids)) != len(uids):
        errors.append("duplicate Client published Present IPC UID")
    state = ("invalid_or_unavailable_command_attempt_log" if errors else
             "client_d3d9_attempts_only_no_gpu_or_render_phase_authority")
    return {
        "schema": 3,
        "wire_schema": next(iter(schemas)) if len(schemas) == 1 else None,
        "result": "FAIL" if errors else "PASS",
        "state": state,
        "producer_threads": len(threads),
        **total,
        "native_gpu_executed": False,
        "world_render_verified": False,
        "pre_hud_verified": False,
        "depth_pixels_verified": False,
        "fsr3_dispatch_eligible": False,
        "cross_process_uid_paired": False,
        "errors": sorted(set(errors)),
    }


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("trace", type=Path,
                   help="LDBCommandTrace.log from a research-only x86 Client")
    args = p.parse_args()
    if not args.trace.is_file() or args.trace.stat().st_size > MAX_BYTES:
        p.error("missing or oversized bounded D3D9 Client command trace")
    report = audit(args.trace.read_text(encoding="utf-8", errors="replace"))
    print(json.dumps(report, ensure_ascii=False, sort_keys=True, indent=2))
    if report["result"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    main()
