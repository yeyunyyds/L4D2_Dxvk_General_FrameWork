#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Offline C48 review. Read plugin logs in memory. Never extract an archive or export raw identifiers."""
import argparse
import collections
import json
import pathlib
import re
import zipfile

LIMIT = 256 * 1024**2

def lines(path):
    def read(stream):
        total = 0
        for row in stream:
            total += len(row)
            if total > LIMIT or len(row) > 65536:
                raise ValueError("oversize log")
            yield row.decode("utf-8-sig", "replace")
    if zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as archive:
            items = [f for f in archive.infolist() if f.filename.lower().endswith(".log") and not f.is_dir()]
            if len(items) != 1 or items[0].file_size > LIMIT:
                raise ValueError("expected one bounded log in archive")
            with archive.open(items[0]) as stream:
                yield from read(stream)
    else:
        with open(path, "rb") as stream:
            yield from read(stream)

def records(source):
    for line in source:
        match = re.search(r"\b(LDGF_C48_\w+|LDGF_F7_INTERNAL_STATS|LDGF_C43_PACE|BRIDGE)\s", line)
        if not match:
            continue
        fields = re.findall(r"(\w+)=([^\s]+)", line[match.end():])
        if len(dict(fields)) != len(fields):
            raise ValueError("ambiguous key")
        yield match[1].replace("LDGF_C48_", ""), dict(fields)

def review(host, f7, studio):
    rows = collections.defaultdict(list)
    rx = collections.defaultdict(set)
    frames = collections.defaultdict(dict)
    unsafe, invalid = 0, 0
    def number(row, key):
        value = row.get(key, "")
        return int(value) if re.fullmatch(r"[0-9]{1,20}", value) else -1
    def hint(row, field):
        value = row.get(field, "")
        return value if re.fullmatch("[a-fA-F0-9]{16}", value) and int(value,16) else None
    for k, r in records(host):
        if k == "RX":
            if hint(r, "packet"):
                rx[r.get("kind")].add(r["packet"])
        elif k in ("WINDOW","PRIVATE","PIXELS","REPROJECT","GRID"):
            key = tuple(number(r, i) for i in ("generation","epoch","serial","uid"))
            if min(key) <= 0 or k in frames[key]:
                invalid += 1
                frames[key]["bad"] = True
                continue
            frames[key][k] = r
            if k in ("WINDOW","PRIVATE"):
                unsafe += number(r,"submit") != 0
        elif k in ("ABBA","TAIL","CONFIG","LDGF_C43_PACE"):
            rows[k].append(r)
    stamps = []
    for producer, source, stats in (("F7",f7,"LDGF_F7_INTERNAL_STATS"),("STUDIO",studio,"BRIDGE")):
        tokens, packets = set(), set()
        for k, r in records(source):
            if k == producer:
                if hint(r,"run"):
                    tokens.add(r["run"])
                if hint(r,"packet"):
                    packets.add(r["packet"])
            elif k == stats:
                rows[producer] = [r]
        stamps.append((tokens,packets,rx[producer.lower()]))
    linked = (len(stamps[0][0]) == 1 and stamps[0][0] == stamps[1][0] and
              all(len(p) == 1 and p.issubset(h) for _,p,h in stamps))
    config = rows["CONFIG"]
    enabled = len(config)==1 and number(config[0],"enabled")==1 and number(config[0],"submit")==0
    counts = collections.Counter()
    for group in frames.values():
        if group.get("bad"):
            continue
        w, q, p, m = [group.get(k,{}) for k in ("WINDOW","PRIVATE","PIXELS","REPROJECT")]
        if w:
            counts["windows"] += 1
            if all(number(w,k)==1 for k in ("open","exact","bound","event_scope")):
                status = {0:"unobserved",1:"pending",2:"complete",3:"error",4:"already_checked"}.get(number(w,"event"),"unknown")
                counts["before_event_"+status] += 1
        if not q and not p and not m:
            continue
        if not all((w,q,p,m)):
            counts["incomplete"] += 1
            continue
        if (number(w,"acquire")<=0 or number(w,"acquire")!=number(q,"acquire") or
            any(number(w,k)!=1 for k in ("open","exact","bound")) or
            number(q,"accepted")!=1 or number(q,"after_present")!=1 or
            number(p,"hud_certified")!=0 or number(m,"mesh")!=0):
            counts["wrong_identity_or_state"] += 1
            continue
        counts["private_after_present"] += 1
        grid = group.get("GRID",{})
        if number(grid,"finite")==576 and number(grid,"invalid")==0 and number(grid,"depth_certified")==0 and all(
                0<=number(grid,k)<=576 for k in ("z_edge","moving")):
            counts["grid_finite"] += 576
            counts["grid_z_edge"] += number(grid,"z_edge")
            counts["grid_moving"] += number(grid,"moving")
        else:
            counts["grid_unverified"] += 1
        if number(p,"reference")!=1 or number(p,"format") not in (37,44):
            counts["no_reference"] += 1
        elif (number(p,"sampled")!=576 or number(p,"invalid")!=0 or number(p,"rgba_mismatch")!=0
              or not 0<=number(p,"raw_changed")<=576 or number(p,"gpu_changed")!=number(p,"raw_changed")):
            counts["pixel_error"] += 1
        else:
            counts["same_pixels"] += 576
            counts["rgb_changed"] += number(p,"gpu_changed")
        if not 0<=number(m,"above_half_px")<=number(m,"centers")<=512 or number(m,"invalid")!=0:
            counts["motion_error"] += 1
        else:
            counts["centers"] += number(m,"centers")
            counts["above_half_px"] += number(m,"above_half_px")
    abba = rows["ABBA"]
    pure = len(abba)==4 and len({number(r,"generation") for r in abba})==1 and all(
        number(r,"generation")>0 and number(r,"window")==i and number(r,"samples")==384 and
        number(r,"lost")==0 and number(r,"clean_counts")==1 and
        (number(r,"capture"),number(r,"bypass"))==((384,0) if i in (1,4) else (0,384))
        for i,r in enumerate(abba,1))
    def numeric(row, fields):
        return {k:float(row[k]) for k in fields if re.fullmatch(r"\d{1,12}(?:\.\d{1,6})?",row.get(k,""))}
    result = {"host_enabled":enabled,"packet_overlap_and_client_stamp":linked,
              "invalid_or_duplicate":invalid,"unexpected_submit_or_missing_flag":unsafe,
              "host_only":dict(counts),"abba_copy_counts_clean":pure,
              "tails":[numeric(r,("host_intervals","invalid","low1_fps","low01_fps","p99_us","p999_us","peak_us")) for r in rows["TAIL"]],
              "transport":{k:numeric(rows[k][-1],("sent","failed")) if rows[k] else {} for k in ("F7","STUDIO")},
              "evidence_scope":"private_after_present_only"}
    if pure and len(rows["LDGF_C43_PACE"])>=4 and all(
            number(row,"generation")==number(abba[0],"generation") for row in rows["LDGF_C43_PACE"][:4]):
        result["abba_host_windows"]=[numeric(r,("host_fps","p99_us","max_us","jump2ms","over10ms")) for r in rows["LDGF_C43_PACE"][:4]]
    return result

if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for role in ("host","f7","studio"):
        parser.add_argument(role,type=pathlib.Path)
    args=parser.parse_args()
    print(json.dumps(review(lines(args.host),lines(args.f7),lines(args.studio)),indent=2))
