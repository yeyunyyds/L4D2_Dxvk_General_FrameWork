"""Strict, offline Client-publish/Host-dispatch Present UID comparison.

Two independently collected logs are untrusted. Numeric UID agreement can
corroborate the pinned Bridge transport path inside a manually controlled
single-device/single-generation experiment; it cannot authenticate the same
process session, establish a renderer phase, or qualify an FSR3 input.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from audit_ldgf_bridge_command_trace import audit as client_audit, parse as client_parse

MAX_BYTES = 8 * 1024 * 1024
ZERO = ("native_gpu_executed", "world_verified", "prehud_verified",
        "depth_pixels_verified", "sdk_dispatch")


def read_fields(line: str):
    tokens = line.strip().split()
    if not tokens:
        return None, {}
    values = {}
    for token in tokens[1:]:
        if "=" not in token:
            continue
        key, raw = token.split("=", 1)
        values[key] = int(raw) if raw.isdigit() else raw
    return tokens[0], values


def audit_pair(client_log: str, host_log: str) -> dict:
    errors = []
    client = client_audit(client_log)
    if client["result"] != "PASS" or client.get("wire_schema") != 3:
        errors.append("Client must supply a valid uniform published-UID schema-3 trace")
    client_rows = client_parse(client_log)
    host_records = [read_fields(line) for line in host_log.splitlines()]
    configs = [d for tag, d in host_records if tag == "LDGF_HOST_WIRE_CONFIG"]
    rows = [d for tag, d in host_records if tag == "LDGF_HOST_WIRE_PRESENT"]
    stops = [d for tag, d in host_records if tag == "LDGF_HOST_WIRE_STOP"]
    lifecycle = [d for tag, d in host_records if tag == "LDGF_HOST"]
    if len(configs) != 1 or any(configs[0].get(k) != v for k, v in
                              (("schema", 1), ("compiled", 1),
                               ("enabled", 1), ("max_samples", 64))):
        errors.append("Host wire receipt research build/runtime not exactly enabled")
    if not rows or len(rows) > 64:
        errors.append("missing or over-cap Host native Present receipts")
    if len(stops) != 1:
        errors.append("missing or ambiguous final Host generation Stop receipt")
    if not any(d.get("event") == "created" for d in lifecycle) or not any(
            d.get("event") == "destroy" for d in lifecycle):
        errors.append("Host session did not have complete create/destroy lifecycle")
    if any(d.get("event") in ("before_reset", "after_reset") for d in lifecycle):
        errors.append("Reset requires a separate explicitly scoped UID correlation experiment")
    relevant = configs + rows + stops
    if any(any(row.get(key) != 0 for key in ZERO) for row in relevant):
        errors.append("attempted IPC UID improperly promoted to native GPU/scene/FSR3 authority")
    client_uids = []
    if client["result"] == "PASS" and client.get("wire_schema") == 3:
        if client.get("producer_threads") != 1 or len({
                row.get("swapchain_id") for row in client_rows}) != 1 or any(
                row.get("epoch") != 1 for row in client_rows):
            errors.append("multiple Client threads/swapchains/Reset epochs need separate evidence")
        client_uids = [row["client_uid"] for row in client_rows]
    host_uids = []
    if rows:
        device_generations = set()
        for index, row in enumerate(rows, 1):
            if row.get("schema") != 1 or row.get("origin") != "host_dispatch":
                errors.append("Host Present receipt is not pinned native-dispatch schema")
            if any(not isinstance(row.get(k), int) or row[k] < 0 for k in
                   ("device", "host_generation", "uid", "ordinal",
                    "paired", "backend_hr")):
                errors.append("missing Host native Present UID fields")
                continue
            if row["device"] < 1 or row["uid"] > 0xffffffff:
                errors.append("invalid Host Present identity")
            if row["ordinal"] != index or row["paired"] != 1 or row["backend_hr"] != 0:
                errors.append("Host Before/AfterPresent or backend result was not successful and ordered")
            device_generations.add((row["device"], row["host_generation"]))
            host_uids.append(row["uid"])
        if len(device_generations) != 1 or any(gen != 1 for _, gen in device_generations):
            errors.append("multiple Host devices or Reset generations not admitted")
        if len(host_uids) != len(set(host_uids)):
            errors.append("duplicate native Host Present UID")
        if len(stops) == 1:
            stop = stops[0]
            if (stop.get("schema") != 1 or
                    (stop.get("device"), stop.get("host_generation")) not in device_generations or
                    stop.get("observed") != len(rows) or
                    stop.get("logged") != len(rows) or
                    stop.get("truncated") != 0 or stop.get("unpaired") != 0):
                errors.append("Host final Present receipt ledger incomplete or truncated")
    if not client_uids or client_uids != host_uids:
        errors.append("published Client IPC UIDs do not exactly equal Host dispatch UIDs in order")
    return {
        "schema": 1,
        "result": "FAIL" if errors else "PASS",
        "state": ("invalid_or_incomplete_wire_evidence" if errors else
                  "matching_published_client_and_host_dispatch_uids_only"),
        "client_published": len(client_uids),
        "host_observed": len(host_uids),
        "uid_values_match": bool(client_uids) and client_uids == host_uids,
        "same_bridge_session_authenticated": False,
        "actual_game_execution_verified": False,
        "world_render_verified": False,
        "pre_hud_verified": False,
        "depth_pixels_verified": False,
        "native_gpu_executed": False,
        "fsr3_dispatch_eligible": False,
        "errors": sorted(set(errors)),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("client", type=Path, help="isolated Client LDBCommandTrace.log")
    parser.add_argument("host", type=Path, help="matching research LDGFHost.log")
    args = parser.parse_args()
    contents = []
    for path in (args.client, args.host):
        if not path.is_file() or path.stat().st_size > MAX_BYTES:
            parser.error("missing or over-cap field log")
        contents.append(path.read_text(encoding="utf-8", errors="replace"))
    verdict = audit_pair(*contents)
    print(json.dumps(verdict, ensure_ascii=False, indent=2, sort_keys=True))
    if verdict["result"] != "PASS":
        raise SystemExit(1)


if __name__ == "__main__":
    main()
