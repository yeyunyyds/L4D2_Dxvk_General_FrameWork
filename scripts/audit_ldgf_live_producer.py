"""Audit field Host logs for the missing real world/depth/HUD *producer*.

Accepts a raw LDGFHost.log, a folder of .log files, or a .zip containing
Host logs. Reports observations and missing gates, NOT a real-game proof.
All source flags remain untrusted. Never exposes raw Vulkan handles.

The analyzer performs no GPU operations and does not enable FSR3.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
import zipfile

MAX_LOG_BYTES = 16 * 1024 * 1024
MAX_LOGS = 128
PREFIXES = (
    "LDGF_HOST", "LDGF_WORLD_PHASE_", "LDGF_WORLD_SURFACE",
    "LDGF_FSR_SURFACE", "LDGF_ASYNC_COLOR_",
)


def _read_words(line: str):
    words = line.split()
    if not words or not words[0].startswith(PREFIXES):
        return None
    fields = {}
    for word in words[1:]:
        if "=" not in word:
            continue
        key, val = word.split("=", 1)
        if val.lstrip("-").isdigit():
            fields[key] = int(val)
        else:
            fields[key] = val
    return words[0], fields


def _events(raw: str):
    for line in raw.splitlines():
        row = _read_words(line.strip())
        if row:
            yield row


def _safe_zero(d: dict, fields: tuple[str, ...]):
    return all(d.get(key) == 0 for key in fields)


def audit(raw: str, *, declared_origin: str = "unverified"):
    """One Host log; synthetic and real sessions never share a verdict."""
    records = list(_events(raw))
    get = lambda tag: [d for name, d in records if name == tag]
    host = get("LDGF_HOST")
    phase_configs = get("LDGF_WORLD_PHASE_CONFIG")
    phase_packets = get("LDGF_WORLD_PHASE_PACKET")
    phase_presents = get("LDGF_WORLD_PHASE_PRESENT")
    phase_stops = get("LDGF_WORLD_PHASE_STOP")
    phase_candidates = get("LDGF_WORLD_PHASE_BEFORE_PRESENT")
    surface_configs = get("LDGF_WORLD_SURFACE_CONFIG")
    surfaces = get("LDGF_WORLD_SURFACE")
    surface_stops = get("LDGF_WORLD_SURFACE_STOP")
    presents = get("LDGF_FSR_SURFACE")
    async_config = get("LDGF_ASYNC_COLOR_CONFIG")
    async_cpu = get("LDGF_ASYNC_COLOR_CPU")
    # Bound target at Present is real D3D9/DXVK metadata, but it can be
    # post-HUD color or a stale depth buffer. Count without certification.
    present_color_samples = sum(d.get("color") == 1 for d in presents)
    present_depth_samples = sum(d.get("depth") == 1 for d in presents)
    present_image_pairs = sum(d.get("image_pair") == 1 for d in presents)
    depth_formats = sorted({
        d.get("depth_format") for d in presents
        if d.get("depth") == 1 and isinstance(d.get("depth_format"), int)
    })

    errors = []
    phase_enabled = bool(phase_configs) and all(
        d.get("enabled") == 1 for d in phase_configs
    )
    surface_enabled = bool(surface_configs) and all(
        d.get("enabled") == 1 for d in surface_configs
    )
    camera_events = sum(1 for row in host if row.get("event") == "camera")
    created = sum(1 for row in host if row.get("event") == "created")
    destroyed = sum(1 for row in host if row.get("event") == "destroy")
    valid_pairs = sum(d.get("transport_ordered") == 1
                      for d in phase_presents)

    if not host and not phase_configs and not presents:
        errors.append("no LDGF Host session records")
    if len(phase_configs) > 1 or len(surface_configs) > 1:
        errors.append("ambiguous duplicate phase or native observer config")
    for d in phase_configs:
        if not _safe_zero(d, ("world_render_verified", "native_color",
                              "native_depth", "sdk_dispatch")):
            errors.append("Host phase configuration falsely claims GPU authority")
    for d in phase_packets + phase_presents + phase_stops:
        if not _safe_zero(d, ("world_render_verified", "native_color",
                              "native_depth", "sdk_dispatch")):
            errors.append("producer phase transport falsely claims render ownership")
    for d in surface_configs + surfaces + surface_stops:
        if not _safe_zero(d, ("world_render_verified", "prehud_verified",
                              "depth_pixels_verified", "gpu_lease",
                              "sdk_dispatch")):
            errors.append("native image metadata falsely claims scene pixels or GPU lease")
    for d in phase_presents:
        if not _safe_zero(d, ("producer_authenticated",)):
            errors.append("untrusted stage producer improperly authenticated")
    for d in presents:
        if not _safe_zero(d, ("source_qualified", "gpu_owned",
                              "color_pixels", "world_depth_certified")):
            errors.append("Present backbuffer incorrectly treated as world source")
    for d in async_cpu:
        if not _safe_zero(d, ("sdk_dispatch",)):
            errors.append("unexpected async FSR3 Dispatch")
    for d in surface_configs + surfaces + surface_stops:
        if d.get("sdk_dispatch") not in (0,):
            errors.append("unexpected native phase SDK dispatch")
    # Counters are validated within each unique Host device generation.
    by_phase_key = {}
    for r in phase_packets:
        key = r.get("device"), r.get("host_generation")
        by_phase_key[key] = by_phase_key.get(key, 0) + 1
    for stop in phase_stops:
        key = stop.get("device"), stop.get("host_generation")
        if stop.get("packets") != by_phase_key.get(key, 0):
            errors.append("phase producer packet count differs from device Stop")
        if stop.get("transport_pairs", -1) < 0:
            errors.append("invalid phase pair ledger")
    if phase_enabled and (created or phase_packets) and not phase_stops:
        errors.append("phase audit missing device-generation final receipt")
    if phase_enabled and phase_stops and sum(
            d.get("transport_pairs", 0) for d in phase_stops
    ) != valid_pairs:
        errors.append("native Present pair receipts disagree with Stop totals")
    if surface_enabled:
        if not phase_enabled:
            errors.append("native image observer enabled without phase gate")
        if (created or surfaces) and not surface_stops:
            errors.append("native image observations missing final resource ledger")
        for stop in surface_stops:
            matching = [r for r in surfaces
                        if r.get("device") == stop.get("device") and
                        r.get("host_generation") == stop.get("host_generation")]
            if stop.get("calls") != len(matching) or stop.get("samples") != len(matching):
                errors.append("native image sample counts disagree with Stop")
    if any(d.get("transport_ordered") not in (0, 1) for d in phase_presents):
        errors.append("invalid transport proof flag")
    if not phase_enabled and (phase_packets or phase_presents or phase_stops):
        errors.append("phase observations present without active phase gate")
    if not surface_enabled and (surfaces or surface_stops):
        errors.append("native images present without active observer")
    # Even a complete phase transcript is only a producer-supplied claim.
    if not phase_enabled:
        state = "phase_audit_not_enabled"
    elif camera_events == 0 and not phase_packets:
        state = "no_camera_or_phase_messages"
    elif len(phase_packets) == 0:
        state = "camera_present_no_phase_producer"
    elif valid_pairs == 0:
        state = "phase_messages_without_native_present_pair"
    elif surface_enabled and any(d.get("complete") == 1 for d in surfaces):
        state = "bound_native_color_depth_seen_no_scene_authority"
    else:
        state = "phase_claims_paired_no_native_depth_proof"
    if errors:
        state = "invalid_or_incomplete_log"
    next_action = {
        "phase_audit_not_enabled": "Use an isolated world-phase audit Host DLL with explicit research opt-ins.",
        "no_camera_or_phase_messages": "Verify genuine game camera/phase messages are reaching the Host message ABI.",
        "camera_present_no_phase_producer": "A real render-phase producer is missing; D3D9 Present alone cannot mark pre-HUD world color.",
        "phase_messages_without_native_present_pair": "Check producer generation, frame and camera ordering plus native Present callback pairing.",
        "bound_native_color_depth_seen_no_scene_authority": "Attach independently verified renderer-stage provenance, prove depth pixels, then design a fenced GPU depth lease.",
        "phase_claims_paired_no_native_depth_proof": "Verify the bound color/depth resources and same-frame device identity; stage messages are not sufficient.",
        "invalid_or_incomplete_log": "Resolve missing Stop receipts or inconsistent audit fields before interpreting the session.",
    }[state]
    return {
        "result": "FAIL" if errors else "PASS",
        "schema": 1, "origin": declared_origin,
        "producer_state": state,
        "devices_created": created, "devices_destroyed": destroyed,
        "camera_events": camera_events,
        "phase_packets": len(phase_packets),
        "phase_candidates": len(phase_candidates),
        "phase_paired_presents": valid_pairs,
        "phase_stop_receipts": len(phase_stops),
        "native_surface_samples": len(surfaces),
        "native_complete_rt_ds_observations": sum(
            d.get("complete") == 1 for d in surfaces
        ),
        "unqualified_present_rt_ds_observations": len(presents),
        "present_color_visible": present_color_samples,
        "present_depth_visible": present_depth_samples,
        "present_native_pairs_visible": present_image_pairs,
        "present_depth_formats": depth_formats,
        "async_source_cpu_summaries": len(async_cpu),
        "producer_authenticated": False, "world_render_verified": False,
        "pre_hud_verified": False, "depth_pixels_verified": False,
        "fsr3_dispatch_eligible": False,
        "next_action": next_action, "errors": sorted(set(errors)),
    }


def _load(source: Path):
    if source.is_file() and source.suffix.lower() == ".zip":
        with zipfile.ZipFile(source) as z:
            names = sorted(n for n in z.namelist()
                           if n.lower().endswith(".log") and not n.endswith("/"))
            if len(names) > MAX_LOGS:
                raise ValueError("too many logs in archive")
            for name in names:
                info = z.getinfo(name)
                if info.file_size > MAX_LOG_BYTES:
                    raise ValueError("log too large in archive")
                with z.open(info) as entry:
                    contents = entry.read(MAX_LOG_BYTES + 1)
                if len(contents) > MAX_LOG_BYTES:
                    raise ValueError("log exceeds strict audit limit")
                yield name, contents.decode("utf-8", "replace")
    elif source.is_dir():
        paths = sorted(p for p in source.rglob("*.log") if p.is_file())
        if len(paths) > MAX_LOGS:
            raise ValueError("too many logs in folder")
        for path in paths:
            if path.stat().st_size > MAX_LOG_BYTES:
                raise ValueError("log too large")
            yield str(path.relative_to(source)), path.read_text(
                encoding="utf-8", errors="replace"
            )
    elif source.is_file():
        if source.stat().st_size > MAX_LOG_BYTES:
            raise ValueError("log too large")
        yield source.name, source.read_text(encoding="utf-8", errors="replace")
    else:
        raise FileNotFoundError(source)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path,
                        help="single LDGFHost.log, folder, or ZIP archive")
    parser.add_argument("--origin", choices=("unverified", "synthetic",
                                              "game-reported"),
                        default="unverified",
                        help="label supplied by operator; NOT renderer authentication")
    args = parser.parse_args()
    reports = []
    for name, raw in _load(args.source):
        if "LDGF_HOST" not in raw and "LDGF_WORLD_PHASE" not in raw:
            continue
        reports.append({"file": name, **audit(raw,
            declared_origin=args.origin)})
    if not reports:
        raise SystemExit("no Host diagnostic logs in source")
    result = {"schema": 1, "result": "PASS" if all(
        r["result"] == "PASS" for r in reports) else "FAIL",
        "logs": reports}
    print(json.dumps(result, ensure_ascii=False, indent=2, sort_keys=True))
    if result["result"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    main()
