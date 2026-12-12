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


C02_FIELDS = ("session build origin device generation previous current epoch slot chain depth "
              "motion converter_submit copy clone ticket display_attempt display_submit "
              "layer_release final_gpu_use generated_present visible reason").split()
EVENT = re.compile(r"(?:^|\s)LDGF_(F7_ASYNC_GPU_READY|F7_STREAM_CONVERTER_SUBMIT|"
                   r"F7_STREAM_CONVERTER_READY|C01_CLONE|C01_TICKET)\s")


def unique(records):
    if not records:
        return {}, U
    if len(records) == 1:
        return records[0], "unique"
    return {}, "duplicate" if all(r == records[0] for r in records) else "conflict"


def compare_fields(pairs):
    if any(a is not None and b is not None and a != b for a, b in pairs):
        return "wrong-link"
    return U if any(a is None or b is None for a, b in pairs) else "matched"


def analyze_c02(lines, session, build, origin):
    from collections import defaultdict
    sources, tickets, groups = defaultdict(list), defaultdict(list), {}
    for line in lines:
        marker = EVENT.search(line)
        if not marker:
            continue
        d = dict(re.findall(r"(\w+)=([^\s]+)", line[marker.end():]))
        if d.get("schema") != "1":
            continue
        scope = (d.get("device"), d.get("generation"))
        kind = marker[1]
        if kind == "F7_ASYNC_GPU_READY":
            sources[scope + (d.get("serial"),)].append(d)
        elif kind == "C01_TICKET":
            tickets[scope + (d.get("serial"),)].append(d)
        else:
            key = scope + (d.get("old_serial"), d.get("current_serial"))
            groups.setdefault(key, defaultdict(list))[kind].append(d)

    for (dev, gen, prev, curr), events in groups.items():
        row = dict.fromkeys(C02_FIELDS, U)
        row.update(session=session, build=build, origin=origin, device=dev or U,
                   generation=gen or U, previous=prev or U, current=curr or U)
        items = [unique(records) for records in (
            sources[dev, gen, prev], sources[dev, gen, curr],
            events["F7_STREAM_CONVERTER_SUBMIT"], events["C01_CLONE"])]
        (a, b, submit, clone) = [r for r, status in items]
        ready, ready_status = unique(events["F7_STREAM_CONVERTER_READY"])
        checks = [(a.get("epoch"), clone.get("epoch")), (b.get("epoch"), clone.get("epoch")),
                  (submit.get("output_slot"), clone.get("output_slot"))]
        for src, prefix, slot in ((a, "old_", "old_slot"), (b, "", "current_slot")):
            for field in ("stage_uid", "present_uid"):
                checks.append((src.get(field), clone.get(prefix + field)))
            checks.append((src.get("slot"), clone.get(slot)))
        if ready:
            checks.append((ready.get("output_slot"), clone.get("output_slot")))
        status = compare_fields(checks)
        if not all((dev, gen, prev, curr)) or not all(s and s.isdecimal() for s in (prev,curr)):
            status = U
        elif int(curr) != int(prev) + 1:
            status = "wrong-link"
        statuses = [s for r,s in items] + [ready_status]
        for ambiguity in ("duplicate", "conflict"):
            if ambiguity in statuses:
                status = ambiguity
        row.update(chain=status, slot=submit.get("output_slot", U), epoch=b.get("epoch", U))
        row["converter_submit"] = {"0":"not-submitted","1":"submitted"}.get(submit.get("submitted"), U)
        if status == "matched" and submit.get("submitted") == "0":
            row["chain"] = "conflict"
        if row["chain"] == "matched" and submit.get("submitted") == submit.get("pinned_pair") == "1":
            if all(r.get(k) == "1" for r in (a,b) for k in ("copy_fenced","dxvk_return_fenced","original_present_ok")):
                if origin == "synthetic":
                    row["depth"] = "synthetic"
                elif origin == "game" and a.get("format_depth") == b.get("format_depth") == "129":
                    row["depth"] = "game-D24S8-receipt"
            if clone.get("copy_fence") == "1":
                row["copy"] = "complete"
            if clone.get("motion") == "zero_fallback":
                row["motion"] = "zero-fallback"
            if clone.get("clone_unused_retired") == "1":
                row["clone"] = "unused-retired"
            if clone.get("display_attempted") == "0":
                row.update(display_attempt="unattempted", display_submit="not-submitted")
            row["reason"] = clone.get("reason", U)
        ticket, ts = unique(tickets[dev, gen, curr])
        if ts == "unique":
            ts = compare_fields([(ticket.get(k), b.get(k)) for k in ("epoch","present_uid","serial")])
            if ts == "matched":
                before, after = ticket.get("before_acquire"), ticket.get("requery_acquire")
                if ticket.get("same_ticket") == "0" and all(x and x.isdecimal() and int(x) > 0 for x in (before,after,ticket.get("swapchain"))) and before != after:
                    ts = "expired-replaced"
                elif ticket.get("same_ticket") == "1" and before == after and before not in (None,"0"):
                    ts = "same-observed"
                elif ticket.get("before_status") == "layer_absent":
                    ts = "layer-absent"
                else:
                    ts = U
                if ticket.get("display_attempted") == "0":
                    row.update(display_attempt="unattempted", display_submit="not-submitted")
                if clone.get("display_attempted") == "1" and row["chain"] == "matched" and ticket.get("display_attempted") == "0":
                    row.update(display_attempt="conflict", display_submit=U)
        row["ticket"] = ts
        yield row


C05_FIELDS = "session build origin case link sample candidate independent_ui".split()


def analyze_c05(lines, session, build, origin):
    """Offline normalized examples only, pending the producer's field mapping."""
    if origin != "synthetic":
        raise ValueError("C05 currently supports synthetic observations only")
    for line in lines:
        if not line.strip():
            continue
        record = json.loads(line)
        frame = record.get("frame")
        row = dict(session=session, build=build, origin=origin, case=record["case"],
                   link=U, sample=U, candidate=U, independent_ui=U)
        yield classify_c05(record, frame, row)


def classify_c05(record, frame, row):
    # frame = device, epoch, Host generation, serial, slot, stage UID, Present UID
    def integers(value, count):
        return isinstance(value, list) and len(value) == count and all(
            type(x) is int and x >= 0 for x in value)

    if record.get("scope") and record["scope"] != [row["session"], row["build"]]:
        row["link"] = "wrong-link"
        return row
    if not integers(frame, 7) or not record.get("scope"):
        return row
    if record.get("skip"):
        row["sample"] = "skipped-" + record["skip"]
        return row
    before, after = record.get("before"), record.get("after")
    if not before and not after:
        return row
    row["sample"] = "missing-sample"
    if not before or not after:
        return row
    for item in (before, after):
        if not integers(item.get("frame"), 7):
            return row
        if item["frame"] != frame:
            row.update(link="wrong-link", sample="unattributed")
            return row
    for field in ("draw", "rt", "format", "coords"):
        a, b = before.get(field), after.get(field)
        if a is None or b is None:
            return row
        if a != b:
            row.update(link="wrong-link", sample="unattributed")
            return row
    xy = before["coords"]
    if (not integers(before["rt"], 2) or type(before["draw"]) is not int
            or before["format"] != "RGBA8" or not integers(xy, 4)
            or (abs(xy[0]-xy[2]) < 4 and abs(xy[1]-xy[3]) < 4)):
        return row
    row["link"] = "matched"
    if not all(p.get("copy_complete") is True for p in (before,after)):
        row["sample"] = "read-unobserved"
        return row
    for p in (before,after):
        if not all(isinstance(p.get(k), str) and re.fullmatch(r"[0-9a-f]{128}", p[k])
                   for k in ("roi", "control")):
            return row
    row["sample"] = "observed"
    roi = before["roi"] != after["roi"]
    control = before["control"] != after["control"]
    row["candidate"] = ("both-changed" if roi and control else "local-change" if roi
                        else "control-only" if control else "unchanged")
    ui = record.get("ui", {})
    resource = ui.get("resource")
    write, read = ui.get("write", {}), ui.get("read", {})
    if (integers(resource, 2) and resource[0] != before["rt"][0]
            and all(p.get("frame") == frame and p.get("resource") == resource for p in (write, read))
            and write.get("source") == "independent-ui-draw"
            and type(write.get("draw")) is int and write["draw"] == before["draw"]
            and type(write.get("completion")) is int and write["completion"] > 0
            and read.get("after_completion") == write["completion"]
            and read.get("copy_complete") is True):
        row["independent_ui"] = "confirmed-synthetic"
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", help="one session file, or - for stdin")
    parser.add_argument("--session", required=True)
    parser.add_argument("--build", required=True)
    parser.add_argument("--origin", choices=["game", "synthetic", "unknown"], default="unknown")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--c05", action="store_true", help="evaluate normalized synthetic ROI evidence")
    mode.add_argument("--c02", action="store_true", help="join C01 clone and ticket evidence")
    args = parser.parse_args()
    lines = sys.stdin if args.log == "-" else Path(args.log).open(encoding="utf-8-sig")
    writer = csv.DictWriter(sys.stdout, C05_FIELDS if args.c05 else C02_FIELDS if args.c02 else FIELDS, delimiter="\t", extrasaction="ignore", lineterminator="\n")
    writer.writeheader()
    reader = analyze_c05 if args.c05 else analyze_c02 if args.c02 else analyze
    for row in reader(lines, args.session, args.build, args.origin):
        writer.writerow(row)


if __name__ == "__main__":
    main()
