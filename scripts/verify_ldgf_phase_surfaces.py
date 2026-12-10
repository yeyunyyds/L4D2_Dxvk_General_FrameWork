"""Check actual read-only D3D9/DXVK RT+DS observations at synthetic phase claims.

PASS proves metadata was sampled and accounted for, NOT that a game world
source was captured, that depth pixels are meaningful, or that FSR3 is safe.
"""
import argparse
import json
from pathlib import Path

from verify_ldgf_world_phase import events as phase_events

FRAMES = (7, 10, 11)
STAGES = ("depth", "hud", "present")


def verify(raw, fixture):
    source = phase_events(raw)
    config = [d for kind, d in source if kind == "CONFIG"]
    samples = []
    configs = []
    stops = []
    for line in raw.splitlines():
        words = line.split()
        if not words:
            continue
        if words[0] not in ("LDGF_WORLD_SURFACE",
                            "LDGF_WORLD_SURFACE_CONFIG",
                            "LDGF_WORLD_SURFACE_STOP"):
            continue
        kind = words[0]
        item = {}
        for word in words[1:]:
            if "=" not in word:
                continue
            k, v = word.split("=", 1)
            try:
                item[k] = int(v)
            except ValueError:
                item[k] = v
        (samples if kind == "LDGF_WORLD_SURFACE" else
         configs if kind == "LDGF_WORLD_SURFACE_CONFIG" else stops).append(item)
    errors = []
    safe = {
        "world_render_verified": 0,
        "prehud_verified": 0,
        "depth_pixels_verified": 0,
        "gpu_lease": 0,
        "sdk_dispatch": 0,
    }
    if len(configs) != 1 or any(configs[0].get(k) != v for k, v in {
        "compiled": 1, "enabled": 1, "max_samples": 24,
        "producer_authenticated": 0, **safe,
    }.items()) or configs[0].get("interop") != "readonly":
        errors.append("missing default-off native read-only identity gate")
    if len(config) != 1 or config[0].get("enabled") != 1:
        errors.append("transport phase gate did not activate")
    if not isinstance(fixture, dict) or any(fixture.get(k) != v for k, v in {
        "event": "host_async_dxvk_fixture_completed", "phase_claims": True,
        "phase_surfaces": True, "observed_warmup_presents": 6,
        "presents": 42, "total_presents": 42,
        "sdk_dispatch": False, "game": "unrun",
    }.items()):
        errors.append("fixture did not observe actual DXVK RT/DS surfaces")
    if len(samples) != 9:
        errors.append("expected exactly nine bound surface observations")
    complete = 0
    invalid = 0
    depth_swap_detected = False
    unchanged_pairs = 0
    rows_by_frame = {}
    for row in samples:
        frame = row.get("producer_frame")
        rows_by_frame.setdefault(frame, []).append(row)
        if any(row.get(k) != v for k, v in safe.items()):
            errors.append("unverified native surface elevated to GPU authority")
        for key in ("color", "depth", "complete", "sampled", "ordered",
                    "same_color", "same_depth", "same_extent",
                    "same_formats", "same_layouts"):
            if row.get(key) not in (0, 1):
                errors.append("invalid native image metadata/comparison flag")
        if row.get("complete") == 1 and (row.get("color") != 1 or
                                        row.get("depth") != 1):
            errors.append("complete native pair without both valid images")
        if (row.get("device") != 1 or row.get("host_generation") != 1 or
                row.get("view") != frame):
            errors.append("native RT/DS sampled on wrong device/view")
    for frame in FRAMES:
        rows = rows_by_frame.get(frame, [])
        if len(rows) != 3 or [r.get("stage") for r in rows] != list(STAGES):
            errors.append(f"missing expected three phase samples on {frame}")
            continue
        d, h, p = rows
        if ([d.get("uid"), h.get("uid"), p.get("uid")] !=
                [frame * 10 + 3, frame * 10 + 4, 100 + frame]):
            errors.append(f"wrong native message/present UID on {frame}")
        if ([d.get("sampled"), h.get("sampled"), p.get("sampled")] !=
                [1, 1, 1] or
                [d.get("ordered"), h.get("ordered"), p.get("ordered")] !=
                [0, 1, 1]):
            errors.append(f"incomplete native sampling sequence on {frame}")
        if d.get("complete") != 1:
            invalid += 1
        if not d.get("complete") or not h.get("complete"):
            invalid += 1
        else:
            complete += 1
        if not d.get("complete") or not h.get("complete") or not p.get("complete"):
            invalid += 1
        if h.get("same_color") or h.get("same_depth"):
            if not d.get("complete") or not h.get("complete"):
                errors.append("image identity matched without complete DXVK pair")
        if p.get("same_color") or p.get("same_depth"):
            if not all(x.get("complete") for x in rows):
                errors.append("Present image match missing earlier depth proof")
        if frame in (7, 10) and d.get("complete") and h.get("complete") and (
                h.get("same_color") != 1 or h.get("same_depth") != 1):
            errors.append("stable DXVK native image pair unexpectedly changed")
        if d.get("complete") and h.get("complete") and (
                h.get("same_color") == 1 and h.get("same_depth") == 1):
            unchanged_pairs += 1
        if frame == 11 and d.get("complete") and h.get("complete"):
            depth_swap_detected = h.get("same_depth") == 0
            if not depth_swap_detected:
                errors.append("native switched depth attachment unexpectedly matched")
    if set(rows_by_frame) != set(FRAMES):
        errors.append("out-of-frame native image observations")
    if len(stops) != 1 or any(stops[0].get(k) != v for k, v in {
        "device": 1, "host_generation": 1, "calls": 9, "samples": 9,
        "complete_pairs": complete, "invalid": invalid, **safe,
    }.items()):
        errors.append("missing or contradictory native phase-surface accounting")
    native = complete > 0
    return {
        "result": "PASS" if not errors else "FAIL",
        "bound_surface_samples": len(samples),
        "native_depth_hud_pairs_complete": complete,
        "native_identity_observed": native,
        "native_depth_swap_detected": depth_swap_detected,
        "native_stable_pairs_observed": unchanged_pairs,
        "world_render_verified": False, "pre_hud_verified": False,
        "depth_pixels_verified": False, "fsr3_dispatch": False,
        "game": "unrun", "errors": sorted(set(errors)),
    }


def main(log_path, fixture_path):
    receipts = []
    for line in fixture_path.read_text(encoding="utf-8", errors="replace").splitlines():
        try:
            d = json.loads(line)
        except json.JSONDecodeError:
            continue
        if isinstance(d, dict) and d.get("event") == "host_async_dxvk_fixture_completed":
            receipts.append(d)
    if len(receipts) != 1:
        raise SystemExit("expected one real D3D9 fixture completion receipt")
    report = verify(log_path.read_text(encoding="utf-8", errors="replace"), receipts[0])
    print(json.dumps(report, sort_keys=True))
    if report["result"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host_log", type=Path)
    parser.add_argument("fixture_stdout", type=Path)
    args = parser.parse_args()
    main(args.host_log, args.fixture_stdout)
