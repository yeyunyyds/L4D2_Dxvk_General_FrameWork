"""Validate an actual Host's bounded Present UID receipts (Host-only).

Does not authenticate Client log pairing, the game renderer, a Vulkan
queue execution, world/HUD phases, depth pixels or FSR3 eligibility.
"""
from __future__ import annotations
import argparse
import json
from pathlib import Path
from audit_ldgf_wire_pair import read_fields, ZERO

MAX_BYTES = 8 * 1024 * 1024

def audit(raw: str) -> dict:
    records = [read_fields(line) for line in raw.splitlines()]
    get = lambda tag: [v for k, v in records if k == tag]
    configs = get("LDGF_HOST_WIRE_CONFIG")
    rows = get("LDGF_HOST_WIRE_PRESENT")
    stops = get("LDGF_HOST_WIRE_STOP")
    hosts = get("LDGF_HOST")
    errors = []
    if len(configs) != 1 or any(configs[0].get(k) != v for k, v in
            (("schema", 1), ("compiled", 1), ("enabled", 1),
             ("max_samples", 64))):
        errors.append("Host native UID observer was not enabled exactly once")
    if not rows or len(rows) > 64:
        errors.append("native Host UID receipt missing or capped")
    if len(stops) != 1:
        errors.append("Host native UID final Stop receipt missing or duplicated")
    if any(any(d.get(k) != 0 for k in ZERO) for d in configs+rows+stops):
        errors.append("native Host attempt incorrectly claims GPU/renderer authority")
    domain=set()
    uids=[]
    for index, row in enumerate(rows, 1):
        if row.get("schema") != 1 or row.get("origin") != "host_dispatch":
            errors.append("Host receipt has nonnative origin or schema")
        if any(not isinstance(row.get(k),int) or row[k]<0 for k in
               ("device","host_generation","uid","ordinal","paired","backend_hr")):
            errors.append("incomplete Host native receipt");continue
        if row["ordinal"] != index or row["paired"] != 1 or row["backend_hr"] != 0:
            errors.append("Host Before/AfterPresent or backend result failed")
        domain.add((row["device"], row["host_generation"]))
        uids.append(row["uid"])
    if len(domain) != 1 or any(d<1 or g!=1 for d,g in domain):
        errors.append("unsupported device/Reset generation mix")
    if len(uids)!=len(set(uids)) or any(u>0xffffffff for u in uids):
        errors.append("duplicate or invalid native Present UID")
    if len(stops)==1:
        d=stops[0]
        if (d.get("schema")!=1 or (d.get("device"),d.get("host_generation")) not in domain or
                d.get("observed")!=len(rows) or d.get("logged")!=len(rows) or
                d.get("truncated")!=0 or d.get("unpaired")!=0):
            errors.append("Host native Present Stop accounting contradictory")
    if not any(d.get("event")=="created" for d in hosts) or not any(
            d.get("event")=="destroy" for d in hosts):
        errors.append("Host native session lacks normal device create/destroy")
    if any(d.get("event") in ("before_reset","after_reset") for d in hosts):
        errors.append("Reset requires independently qualified generations")
    return {"schema":1, "result":"FAIL" if errors else "PASS",
            "native_present_uids_observed":len(rows),
            "host_callback_ordered":not errors,
            "same_bridge_session_authenticated":False,
            "world_render_verified":False,"pre_hud_verified":False,
            "depth_pixels_verified":False,"fsr3_dispatch_eligible":False,
            "errors":sorted(set(errors))}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("host",type=Path)
    args=p.parse_args()
    if not args.host.is_file() or args.host.stat().st_size>MAX_BYTES:
        p.error("Host log missing or oversized")
    result=audit(args.host.read_text(encoding="utf-8",errors="replace"))
    print(json.dumps(result,sort_keys=True,indent=2))
    if result["result"]!="PASS":raise SystemExit(1)

if __name__=="__main__":
    main()
