"""Offline Type6 Studio witness ↔ exact MDL/VVD/VTX geometry evidence join.

Never reads game memory, and never upgrades offline file matches into live
mount precedence, render-pass, GPU depth or FSR3 admission proof.
"""
import argparse
import collections
import hashlib
import json
import pathlib
import re

from semantic_geometry_probe import safe_name

FIELDS=re.compile(r"([a-z_]+)=([^\s,]+)")
TAGS=("LDGF_STUDIO_DRAW","LDGF_POSE_EHANDLE")
def fields(line):
    return dict(FIELDS.findall(line))

def model_name(hex_name):
    if len(hex_name)!=128:
        return None
    try:
        raw=bytes.fromhex(hex_name)
        prefix=raw.split(b"\0",1)[0]
        if not prefix or len(prefix)==len(raw) or any(x for x in raw[len(prefix)+1:] if x):
            return None
        return safe_name(prefix.decode("ascii"))
    except (ValueError,UnicodeError):
        return None

def analyze(log_text, geometry_report):
    models=collections.defaultdict(list)
    for item in geometry_report.get("models",[]):
        try:
            key=(safe_name(item["name"]),int(item["checksum"],16))
        except (KeyError,ValueError,TypeError):
            continue
        models[key].append(item)
    summary=collections.Counter()
    matches=collections.defaultdict(lambda:collections.Counter())
    pending={}
    for line in log_text.splitlines():
        if "LDGF_HOST event=" in line and any("event="+x in line for x in
            ("present","before_reset","after_reset","destroyed")):
            pending.clear()
            continue
        if "LDGF_STUDIO_DRAW " in line:
            row=fields(line)
            dev=(row.get("device"),row.get("generation"))
            pending[dev]=row
            summary["draw_candidates"]+=1
            continue
        if "LDGF_POSE_EHANDLE " not in line:
            continue
        row=fields(line)
        dev=(row.get("device"),row.get("generation"))
        draw=pending.pop(dev,None)
        summary["verified_pose_rows"]+=1
        if row.get("studio_draw_associated")!="1" or not draw:
            summary["not_bound_to_draw"]+=1
            continue
        keys=("view","kind","raw","checksum","bones")
        if any(draw.get(k)!=row.get(k) for k in keys):
            summary["inconsistent_receipt"]+=1
            continue
        try:
            if int(draw["uid"])>=int(row["uid"]):
                summary["inconsistent_receipt"]+=1
                continue
        except (KeyError,ValueError):
            summary["inconsistent_receipt"]+=1
            continue
        summary["matched_draw_pose"]+=1
        name=model_name(draw.get("model_hex",""))
        if name is None:
            summary["missing_or_invalid_model_name"]+=1
            continue
        key=(name,int(draw["checksum"],16))
        rows=models.get(key,[])
        if len(rows)!=1:
            summary["no_unique_model_log_entry"]+=1
            continue
        item=rows[0]
        # A partial VPK/loose-file scan must not be described as unique.
        if geometry_report.get("scan_errors"):
            summary["source_scan_incomplete"]+=1
            continue
        valid=item.get("status")=="validated_lod0" and len(item.get("matches",[]))==1
        if not valid:
            summary["ambiguous_or_unresolved_asset"]+=1
            continue
        candidate=item["matches"][0]
        hashes=candidate.get("sha256",[])
        if len(hashes)!=3 or not all(re.fullmatch("[0-9a-f]{64}",h) for h in hashes):
            summary["untrusted_hash_manifest"]+=1
            continue
        try:
            bones=int(draw["bones"])
            if bones!=int(item["observed_bones"]) or bones!=int(candidate["geometry"]["bones"]):
                summary["bone_count_mismatch"]+=1
                continue
        except (ValueError,KeyError,TypeError):
            summary["bone_count_mismatch"]+=1
            continue
        identifier=(name,draw["checksum"],tuple(hashes))
        matches[identifier][draw["kind"]]+=1
        summary["unique_offline_asset_candidate"]+=1
    details=[
        {"model":name,"checksum":ck,"mdl_vvd_vtx_sha256":list(hashes),
         "single_draw_candidates":counts.get("0",0),
         "direct_array2_candidates":counts.get("2",0),
         "status":"offline_candidate_only"}
        for (name,ck,hashes),counts in sorted(matches.items())
    ]
    return {
        "schema":"ldgf-studio-offline-asset-join-v2",
        "scope":"offline local file candidates only; actual game mount, exact loaded bytes and GPU ownership unverified",
        "host_log_sha256":hashlib.sha256(log_text.encode("utf-8")).hexdigest(),
        "geometry_report_log_sha256":geometry_report.get("log_evidence",{}).get("sha256"),
        "source_scan_errors":len(geometry_report.get("scan_errors",[])),
        "counters":dict(sorted(summary.items())),
        "candidate_models":details,
        "native_live_revision_verified":False,
        "native_present_verified":False,
        "gpu_motion_verified":False,
        "fsr3_dispatch_verified":False,
    }

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host-log",required=True,type=pathlib.Path)
    parser.add_argument("--geometry-evidence",required=True,type=pathlib.Path)
    parser.add_argument("--out",default="ldgf-studio-asset-join.json",type=pathlib.Path)
    args=parser.parse_args()
    if args.host_log.stat().st_size>128*1024*1024:
        parser.error("Host log too large")
    report=json.loads(args.geometry_evidence.read_text(encoding="utf-8"))
    result=analyze(args.host_log.read_text(encoding="utf-8",errors="replace"),report)
    args.out.write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
    print(json.dumps(result["counters"]), "report:",args.out)

if __name__=="__main__":
    main()
