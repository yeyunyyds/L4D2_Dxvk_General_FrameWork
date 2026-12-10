"""Strictly audit only the *transport* of synthetic world/depth/pre-HUD claims.

This cannot authenticate a renderer, prove pre-HUD image ownership, inspect
depth pixels, or grant FSR3 dispatch. The pinned-DXVK Host source-owner
validator must pass independently before this report is useful.
"""
import argparse
import json
from pathlib import Path

PREFIX = "LDGF_WORLD_PHASE_"
VALID_FRAMES = (7, 10, 11)
INVALID_FRAMES = (8, 9, 12)
KINDS = (1, 2, 3)


def events(raw):
    records = []
    for line in raw.splitlines():
        words = line.strip().split()
        if not words or not words[0].startswith(PREFIX):
            continue
        kind = words[0][len(PREFIX):]
        fields = {}
        for word in words[1:]:
            if "=" not in word:
                continue
            key, value = word.split("=", 1)
            try:
                fields[key] = int(value)
            except ValueError:
                fields[key] = value
        records.append((kind, fields))
    return records


def verify(raw, fixture):
    rows = events(raw)
    configs = [r for k, r in rows if k == "CONFIG"]
    packets = [r for k, r in rows if k == "PACKET"]
    before = [r for k, r in rows if k == "BEFORE_PRESENT"]
    completed = [r for k, r in rows if k == "PRESENT"]
    stopped = [r for k, r in rows if k == "STOP"]
    errors = []
    if len(configs) != 1 or any(configs[0].get(k) != v for k, v in {
        "compiled": 1, "enabled": 1, "world_render_verified": 0,
        "native_color": 0, "native_depth": 0, "sdk_dispatch": 0,
    }.items()):
        errors.append("missing or inadmissible transport audit opt-in")
    if not isinstance(fixture, dict) or any(fixture.get(k) != v for k, v in {
        "event": "host_async_dxvk_fixture_completed", "phase_claims": True,
        "observed_warmup_presents": 6, "prewarm_presents": 0,
        "idle_delay_steps": 0, "presents": 42, "total_presents": 42,
        "sdk_dispatch": False, "game": "unrun",
    }.items()):
        errors.append("fixture did not run 42 real observed Presents and synthetic claims")
    if len(packets) != 17:
        errors.append("expected exactly 17 synthetic packet observations")
    if len(stopped) != 1 or any(stopped[0].get(k) != v for k, v in {
        "device": 1, "host_generation": 1, "cameras": 6, "packets": 17,
        "transport_pairs": 3, "rejected": 6, "producer_authenticated": 0,
        "world_render_verified": 0, "native_color": 0, "native_depth": 0,
        "sdk_dispatch": 0,
    }.items()):
        errors.append("missing or contradictory final phase-audit accounting")
    for label, rows_to_check in (
        ("PACKET", packets), ("BEFORE_PRESENT", before), ("PRESENT", completed)
    ):
        for row in rows_to_check:
            forbidden = {
                "sdk_dispatch": 0, "world_render_verified": 0,
            }
            if label != "BEFORE_PRESENT":
                forbidden.update({
                    "producer_authenticated": 0,
                    "native_color": 0, "native_depth": 0,
                })
            else:
                forbidden["depth_gpu_owned"] = 0
            if any(row.get(k) != v for k, v in forbidden.items()):
                errors.append(f"{label}: unverified producer/GPU authority claimed")
    by_frame = {}
    for row in packets:
        frame = row.get("producer_frame")
        by_frame.setdefault(frame, []).append(row)
        if (row.get("device") != 1 or row.get("host_generation") != 1 or
                row.get("producer") != 9 or
                row.get("producer_generation") != 4):
            errors.append("producer frame/generation identity mismatch")
    for frame in VALID_FRAMES:
        actual = by_frame.get(frame, [])
        if (len(actual) != 3 or
                [r.get("kind") for r in actual] != list(KINDS) or
                [r.get("observation") for r in actual] != list(KINDS) or
                [r.get("stage") for r in actual] != list(KINDS)):
            errors.append(f"valid frame {frame} lacked three distinct ordered claims")
    for frame in INVALID_FRAMES:
        actual = by_frame.get(frame, [])
        if not actual or not any(r.get("observation") == 4 for r in actual):
            errors.append(f"invalid frame {frame} did not reject mismatched claims")
    if set(by_frame) != set(VALID_FRAMES + INVALID_FRAMES):
        errors.append("unexpected or missing synthetic source-claim frame")
    if len(before) != 3 or [r.get("present_uid") for r in before] != [
        100 + f for f in VALID_FRAMES
    ]:
        errors.append("missing or extra native BeforePresent candidates")
    if len(completed) != 3:
        errors.append("wrong count of native Present transport pair receipts")
    for frame, row in zip(VALID_FRAMES, completed):
        if any(row.get(k) != v for k, v in {
            "device": 1, "host_generation": 1, "present_uid": 100 + frame,
            "host_view": frame, "producer": 9, "producer_generation": 4,
            "producer_frame": frame, "transport_ordered": 1,
        }.items()):
            errors.append(f"frame {frame} did not match native Present callback")
    return {
        "result": "PASS" if not errors else "FAIL",
        "synthetic_claim_frames": len(by_frame),
        "transport_pairs": len(completed),
        "phase_packets": len(packets),
        "phase_rejected": stopped[0].get("rejected") if len(stopped) == 1 else None,
        "producer_authenticated": False, "world_render_verified": False,
        "gpu_color_depth_owned": False, "game": "unrun", "fsr3_dispatch": False,
        "errors": sorted(set(errors)),
    }


def main(host_log, fixture_stdout):
    receipts = []
    for line in Path(fixture_stdout).read_text(encoding="utf-8").splitlines():
        try:
            obj = json.loads(line)
        except json.JSONDecodeError:
            continue
        if isinstance(obj, dict) and obj.get("event") == "host_async_dxvk_fixture_completed":
            receipts.append(obj)
    if len(receipts) != 1:
        raise SystemExit("expected one synthetic fixture completion receipt")
    report = verify(Path(host_log).read_text(encoding="utf-8", errors="replace"),
                    receipts[0])
    print(json.dumps(report, ensure_ascii=False, sort_keys=True))
    if report["result"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host_log", type=Path)
    parser.add_argument("fixture_stdout", type=Path)
    args = parser.parse_args()
    main(args.host_log, args.fixture_stdout)
