"""Offline C18 launch and first-result review. Read a single summarized launch."""
import argparse
import json
from pathlib import Path
import re
import sys

U = "unobserved"


def positive(x):
    return type(x) is int and x > 0


def present(x):
    return isinstance(x, str) and x.strip().lower() not in ("", "unknown", "unobserved")


def endpoint(launch, record):
    echo = record.get("echo", {})
    process = record.get("process", {})
    if not all(present(v) for v in (launch, echo.get("launch_id"), process.get("created"), echo.get("created"))):
        return U
    if not all(positive(v) for v in (echo.get("pid"), process.get("pid"))):
        return U
    if echo["launch_id"] != launch:
        return "launch-mismatch"
    if echo["pid"] == process["pid"] and echo["created"] != process["created"]:
        return "pid-reused"
    if echo["pid"] != process["pid"]:
        return "process-mismatch"
    return "matched"


def module(record):
    expected, loaded = (record.get(k) for k in ("expected_module_sha256","loaded_module_sha256"))
    if not all(isinstance(v,str) and re.fullmatch(r"[0-9a-fA-F]{64}",v) for v in (expected,loaded)):
        return U
    return "matched" if expected.lower() == loaded.lower() else "different-build"


def config(record):
    requested, effective = (record.get(k) for k in ("requested","effective"))
    if type(effective) is not bool:
        return U
    if requested is True and not effective:
        return "not-effective"
    return "enabled" if effective else "disabled"


def review(d):
    if d.get("version") != "c18-v1":
        raise ValueError("unsupported C18 schema")
    ends = [d.get(k,{}) for k in ("f7","host")]
    identity = [endpoint(d.get("launch_id"), x) for x in ends]
    launch = next((v for v in identity if v not in (U,"matched")), U if U in identity else "matched")
    f7,host = ends
    report = dict(origin=d.get("origin",U), launch=launch, endpoints=identity,
                  modules=[module(x) for x in ends], config=[config(x) for x in ends],
                  first=U, counts=f7.get("counts"), send=U, receive=U, window=U)
    # Local observations are scoped to their own independently echoed process.
    if identity[0] == "matched":
        first = f7.get("first") or {}
        report["first"] = {k:first.get(k) for k in ("stage","raw","epoch","serial")} if first else U
        counts = f7.get("counts",{})
        a,s = counts.get("attempted"),counts.get("sent")
        if type(a) is int and type(s) is int and 0 <= s <= a:
            if a == 0:
                report["send"] = "activation-failed" if first.get("stage") == "activation-failed" else "not-called"
            elif s:
                report["send"] = "sent"
            else:
                report["send"] = "all-returned-failure" if counts.get("failed") == a else "outcome-unobserved"
    if identity[1] == "matched":
        report["window"] = host.get("window",U)
    if launch != "matched":
        return report
    success = f7.get("sent_receipt",{})
    if report["send"] != "sent" or not all(positive(success.get(k)) for k in ("epoch","serial")):
        return report
    receipt = host.get("receive") or {}
    if not all(positive(receipt.get(k)) for k in ("epoch","serial")):
        report["receive"] = "missing-receipt"
    elif any(receipt[k] != success[k] for k in ("epoch","serial")):
        report["receive"] = "other-sequence"
    elif receipt.get("result") in ("received","rejected"):
        report["receive"] = receipt["result"]
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("summary", help="c18-v1 JSON file or - for stdin")
    args = parser.parse_args()
    stream = sys.stdin if args.summary == "-" else Path(args.summary).open(encoding="utf-8-sig")
    with stream:
        print(json.dumps(review(json.load(stream)), ensure_ascii=False))


if __name__ == "__main__":
    main()
