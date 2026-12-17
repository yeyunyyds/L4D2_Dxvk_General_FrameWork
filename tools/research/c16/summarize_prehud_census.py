"""Summarize F7 draw-census intervals, without treating heuristic counts as HUD proof."""
import argparse
import json
from pathlib import Path
import re

FIELDS = ("not_ready wrong_device wrong_thread no_stage already_marked state_query "
          "blend_disabled depth_enabled viewport_shape target_query different_target "
          "format_or_extent candidate").split()
LABEL = "LDGF_F7_PREHUD_CENSUS"
LIMIT = 16 * 1024 * 1024
NUMBER = re.compile(r"[0-9]{1,20}")

def summary(lines):
    def result(state, **fields):
        return dict(state=state, hud_verified=False, host_delivery_proven=False, **fields)
    older = newer = None
    for line in lines:
        line = line.rstrip("\r\n")
        if not (line == LABEL or line.startswith(LABEL + " ")):
            continue
        terms = line.split()[1:]
        if terms[:2] != ["schema=1", "cumulative=1"] or len(terms) != len(FIELDS) + 2:
            return result("malformed_census")
        values = {}
        for token in terms[2:]:
            name, sep, value = token.partition("=")
            if not sep or name not in FIELDS or name in values or not NUMBER.fullmatch(value):
                return result("malformed_census")
            values[name] = int(value)
            if values[name] >= 2**64:
                return result("malformed_census")
        if newer and any(values[k] < newer[k] for k in FIELDS):
            return result("counter_reset_or_mixed_log")
        older, newer = newer, values
    if newer is None:
        return result("no_census")
    if older is None:
        return result("single_cumulative_observation", counts=newer)
    delta = {k: newer[k] - older[k] for k in FIELDS}
    # already_marked is a draw bypass, not a reason the first candidate failed.
    blockers = {k: n for k, n in delta.items() if k not in ("candidate","already_marked") and n}
    leaders = sorted(k for k,n in blockers.items() if n == max(blockers.values()))
    return result("interval", counts=delta, dominant_first_rejections=leaders,
                  heuristic_candidates=delta["candidate"], evaluation_count=sum(delta.values()))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("f7_log", type=Path)
    args = parser.parse_args()
    try:
        with args.f7_log.open("rb") as f:
            raw = f.read(LIMIT + 1)
    except OSError as exc:
        parser.error(str(exc))
    if len(raw) > LIMIT:
        parser.error("F7 log exceeds bounded intake limit")
    verdict = summary(raw.decode("utf-8", errors="replace").splitlines())
    print(json.dumps(verdict, sort_keys=True))
    return 2 if verdict["state"] in ("malformed_census","counter_reset_or_mixed_log") else 0

if __name__ == "__main__":
    raise SystemExit(main())
