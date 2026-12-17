"""Offline intake for a Host autosaved 8x8 diagnostic page; never implies FG."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

NAME = re.compile(r"LDGF-C16-Auto-([1-9][0-9]{0,9})-([1-9][0-9]{0,19})-([1-9][0-9]{0,19})\.bin")
ARM = re.compile(r"LDGF_C16_WINDOW_ARM device=([0-9]{1,10}) generation=([0-9]{1,10}) epoch=([0-9]{1,10}) after_serial=([0-9]{1,20}) present_uid=([0-9]{1,10}) allowance=8 world_verified=0 ui_verified=0 generated_present=0")
PAGE = 1136
LOG_LIMIT = 16 * 1024 * 1024

def inspect(name, data, host_log=None):
    def result(state, **fields):
        return dict(state=state, host_session_bound=False, hud_verified=False,
                    world_verified=False, generated_present=False, **fields)
    m = NAME.fullmatch(name)
    if not m:
        return result("invalid_filename")
    pid, filetime, serial_hint = map(int, m.groups())
    if pid >= 2**32 or max(filetime, serial_hint) >= 2**64:
        return result("invalid_filename")
    if len(data) != PAGE:
        return result("invalid_page_size")
    present, device, generation, epoch, stage_uid, present_uid, serial = struct.unpack_from("<i5IQ", data)
    if (present != 1 or not all((device, generation, epoch, stage_uid, present_uid, serial))
            or stage_uid >= present_uid):
        return result("invalid_frame")
    if serial_hint != serial:
        return result("serial_mismatch")
    dims = []
    for off, expected in ((32, 97), (584, 44)):
        ready, w, h, fmt, fence, x, y, vw, vh, known = struct.unpack_from("<10I", data, off)
        if (ready != 1 or fmt != expected or fence < present_uid or w < 8 or h < 8
                or known != 1 or not vw or not vh or x + vw > w or y + vh > h):
            return result("invalid_row")
        dims.append((w, h, x, y, vw, vh))
    if dims[0] != dims[1]:
        return result("geometry_mismatch")
    window = "log_not_supplied"
    if host_log is not None:
        # A matching warmup cannot identify the process: the legacy Host log
        # does not bind PID + creation time to the artifact. Do not infer
        # admission distance from the sample serial or the Present UID.
        stamps = {tuple(map(int, a.groups())) for a in
                  (ARM.fullmatch(line) for line in host_log.splitlines()) if a}
        same = {a for a in stamps if a[:3] == (device, generation, epoch)}
        if len(same) > 1:
            window = "ambiguous"
        elif same:
            a = next(iter(same))
            window = ("consistent_unbound" if 0 < a[3] < serial and 0 < a[4] < present_uid
                      else "not_consistent")
        else:
            window = "not_observed"
    return result("structural_pair", host_window=window, pid_hint=pid,
                  filetime_hint=filetime, device=device, generation=generation, epoch=epoch,
                  serial=serial, stage_uid=stage_uid, present_uid=present_uid,
                  image_size=list(dims[0][:2]), viewport=list(dims[0][2:]),
                  sha256=hashlib.sha256(data).hexdigest())

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("artifact", type=Path)
    parser.add_argument("--host-log", type=Path)
    args = parser.parse_args()
    try:
        with args.artifact.open("rb") as f:
            data = f.read(PAGE + 1)
        log = None
        if args.host_log:
            with args.host_log.open("rb") as f:
                log = f.read(LOG_LIMIT + 1)
            if len(log) > LOG_LIMIT:
                parser.error("Host log exceeds the bounded intake limit")
            log = log.decode("utf-8", errors="replace")
    except OSError as exc:
        parser.error(str(exc))
    verdict = inspect(args.artifact.name, data, log)
    print(json.dumps(verdict, sort_keys=True))
    return 0 if verdict["state"] == "structural_pair" else 2

if __name__ == "__main__":
    raise SystemExit(main())
