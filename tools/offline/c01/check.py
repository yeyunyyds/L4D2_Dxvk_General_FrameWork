"""Read one baseline Host session or CI log. Emit a tab-delimited evidence table."""
import argparse
import csv
import json
import re
import sys
from pathlib import Path

U = "unobserved"
FIELDS = "session build first_line device generation previous current slot identity depth motion hud camera model source_pair converter copy layer present last".split()
MARK = re.compile(r"(?:^|\s)(LDGF_F7_(?:ASYNC_GPU_READY|STREAM_CONVERTER_(?:PASS|SUBMIT|READY)))\s")
BASE = "0eb58958bf34d61eb6ec9a81e11fb7c965a52112"


def vector(value):
    return (isinstance(value, list) and len(value) == 2
            and all(type(x) in (int, float) and abs(x) < 1e9 for x in value))


def probe(row, record):
    # Offline annotations bind independent pixel observations to both source receipts.
    candidates = record.get("receipts")
    if not candidates or candidates != row.get("_receipts"):
        return
    for name in ("camera", "model"):
        sample = record.get(name, {})
        measured, reference = sample.get("measured"), sample.get("reference")
        if vector(measured) and vector(reference):
            if row["motion"] == "zero-fallback" and measured != [0, 0]:
                row[name] = "conflict"
                continue
            if name == "model" and reference == [0, 0]:
                continue
            row[name] = "pass" if max(abs(a-b) for a,b in zip(measured, reference)) <= 0.5 else "fail"
    hud = record.get("hud", {})
    if all(type(hud.get(k)) is bool for k in ("pre", "post")):
        row["hud"] = "pass" if not hud["pre"] and hud["post"] else "fail"


def analyze(lines, session, build, origin):
    rows, sources, active = {}, {}, {}
    def new(line, **values):
        return dict(dict.fromkeys(FIELDS, U), session=session, build=build,
                    first_line=line, **values)

    for n, line in enumerate(lines, 1):
        if line.startswith("S_PROBE "):
            p = json.loads(line[len("S_PROBE "):])
            key = tuple(p.get(k) for k in ("device", "generation", "previous", "current"))
            row = rows.get(key)
            if row and row["identity"] == "adjacent" and p.get("session") == session and p.get("build") == build:
                probe(row, p)
            continue
        match = MARK.search(line)
        if not match:
            continue
        kind = match[1].split("_")[-1]
        data = dict(re.findall(r"\b(\w+)=(\d+)(?=\s|$)", line[match.end():]))
        if kind == "PASS":
            if build == BASE and data.get("pairs") and data.get("no_present") == "1":
                rows[("aggregate", n)] = new(n, depth="synthetic-D32", motion="identity-fixture",
                    last="aggregate-pairs-" + data["pairs"], present="unattempted")
            continue
        device, gen = data.get("device"), data.get("generation")
        if data.get("schema") != "1" or not device or not gen:
            continue
        if "ASYNC_GPU_READY" in match[1]:
            serial = data.get("serial")
            key = (device, gen, serial)
            sources[key] = None if key in sources else data
            continue
        prev, curr, slot = (data.get(k) for k in ("old_serial", "current_serial", "output_slot"))
        key = (device, gen, prev, curr)
        if key not in rows:
            rows[key] = new(n, device=device, generation=gen, previous=prev or U,
                            current=curr or U, slot=slot or U)
        row = rows[key]
        if prev and curr:
            row["identity"] = ("duplicate" if prev == curr else
                               "adjacent" if int(curr) == int(prev)+1 else "wrong-frame")
        receipts = [sources.get((device, gen, s)) for s in (prev, curr)]
        if all(r and all(r.get(k) == "1" for k in ("copy_fenced", "dxvk_return_fenced", "original_present_ok"))
               and all(k in r for k in ("stage_uid", "present_uid", "slot", "format_depth")) for r in receipts):
            row["_receipts"] = [[r[k] for k in ("serial", "slot", "stage_uid", "present_uid")] for r in receipts]
            if origin == "synthetic":
                row["depth"] = "synthetic"
            elif origin == "game" and all(r["format_depth"] == "129" for r in receipts):
                row["depth"] = "game-D24S8-receipt"
        elif any((device, gen, s) not in sources and any(d == device and g != gen and t == s for d,g,t in sources) for s in (prev,curr)):
            row["identity"] = "generation-mismatch"
        owner = (device, gen, slot)
        if kind == "SUBMIT" and data.get("submitted") == "1" and slot is not None:
            if owner in active:
                rows[active[owner]]["converter"] = "early-reuse"
                row["converter"] = "early-reuse"
            else:
                row["converter"] = "submitted"
            if data.get("pinned_pair") == "1":
                row["source_pair"] = "held"
            active[owner] = key
            row["last"] = "submitted"
        if kind == "READY" and data.get("gpu_fence") == "1":
            row["last"] = "converter-fence"
            if data.get("source_pair_released") == "1":
                row["source_pair"] = "held-to-release" if row["source_pair"] == "held" else "released"
            if build == BASE and data.get("rg32_motion") == "1":
                row["motion"] = "zero-fallback"
            if data.get("output_retired") == "1" and active.get(owner) == key:
                del active[owner]
                if row["converter"] != "early-reuse":
                    row["converter"] = "retired"
                row["last"] = "converter-retired"
        if build == BASE and data.get("generated_present") == "0" and data.get("sdk_dispatch") == "0":
            row["present"] = "unattempted"
    return rows.values()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", help="one session file, or - for stdin")
    parser.add_argument("--session", required=True)
    parser.add_argument("--build", required=True)
    parser.add_argument("--origin", choices=["game", "synthetic", "unknown"], default="unknown")
    args = parser.parse_args()
    lines = sys.stdin if args.log == "-" else Path(args.log).open(encoding="utf-8-sig")
    writer = csv.DictWriter(sys.stdout, FIELDS, delimiter="\t", extrasaction="ignore", lineterminator="\n")
    writer.writeheader()
    for row in analyze(lines, args.session, args.build, args.origin):
        writer.writerow(row)


if __name__ == "__main__":
    main()
