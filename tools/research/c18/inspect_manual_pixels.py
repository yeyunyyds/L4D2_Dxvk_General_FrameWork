"""Check a Steam Manual-C18 receipt before interpreting or exporting pixels.

This checks archive integrity and page shape, not a shared-launch binding or
HUD/world authenticity. Never trusts or extracts arbitrary archive members.
"""
import hashlib
import json
import re
import stat
import struct
from pathlib import Path
from zipfile import BadZipFile, ZipFile

STATUS, RAW = "manual-status.json", "C16-Manual.bin"
PAGE = 1136
HEADER = struct.Struct("<i5IQ")
ROW = struct.Struct("<10I")

def uint(x, max_int):
    return isinstance(x, int) and not isinstance(x, bool) and 0 < x <= max_int

def check(status, raw):
    def result(state, **data):
        return dict(state=state, paired_launch_proven=False, **data)
    if not isinstance(status, dict) or status.get("format") != "ldgf-manual-v1":
        return result("bad_status")
    rows, sample = status.get("rows"), status.get("sample")
    if type(rows) is not int or rows not in (0, 1, 2) or not isinstance(sample, str):
        return result("bad_status")
    claim = ("one_row", "two_rows")
    if rows == 0:
        return result("no_payload", sample=sample) if raw is None and sample not in claim and status.get("capture_sha256") is None else result("receipt_mismatch")
    if sample != claim[rows - 1] or not uint(status.get("host_pid"), 0xffffffff):
        return result("receipt_mismatch")
    ft = status.get("host_created_ft")
    if not isinstance(ft, str) or not re.fullmatch("[0-9]{1,20}", ft) or not uint(int(ft), (1 << 64) - 1):
        return result("receipt_mismatch")
    if raw is None or len(raw) != PAGE or hashlib.sha256(raw).hexdigest() != status.get("capture_sha256"):
        return result("receipt_mismatch")
    present, device, gen, epoch, stage_uid, uid, serial = HEADER.unpack_from(raw)
    if present != 1 or not all((device, gen, epoch, stage_uid, uid, serial)) or stage_uid >= uid:
        return result("bad_frame_header")
    qualified = []
    for i, fmt in enumerate((97, 44)):
        off = HEADER.size + i * 552
        ready, w, h, actual_fmt, complete, x, y, vw, vh, known = ROW.unpack_from(raw, off)
        if ready not in (0, 1) or (not ready and any(raw[off:off+552])):
            return result("bad_row")
        if ready:
            if w < 8 or h < 8 or actual_fmt != fmt or complete < uid or known not in (0, 1):
                return result("bad_row")
            if known and (not vw or not vh or x + vw > w or y + vh > h):
                return result("bad_viewport")
            qualified.append((w, h, (x, y, vw, vh) if known else None))
    if len(qualified) != rows:
        return result("receipt_mismatch")
    identity = dict(device=device, generation=gen, epoch=epoch, serial=serial, stage_uid=stage_uid, present_uid=uid)
    if rows == 1:
        return result("one_valid_row", frame=identity)
    if qualified[0] != qualified[1] or qualified[0][2] is None:
        return result("two_rows_geometry_unverified", frame=identity)
    # A structurally consistent page is NOT positive independent provenance.
    return result("two_rows_structural", frame=identity)

def read_one(z, name, limit, optional=False):
    candidates = [i for i in z.infolist() if i.filename.casefold() == name.casefold()]
    if not candidates and optional:
        return None
    if len(candidates) != 1 or candidates[0].filename != name:
        raise ValueError("member identity")
    member = candidates[0]
    if member.file_size > limit or member.is_dir() or stat.S_ISLNK(member.external_attr >> 16):
        raise ValueError("member type or size")
    with z.open(member) as f:
        data = f.read(limit + 1)
    if len(data) > limit or len(data) != member.file_size:
        raise ValueError("member length")
    return data

def inspect(path):
    try:
        if path.stat().st_size > 8 * 1024 * 1024:
            raise ValueError("archive size")
        with ZipFile(path) as z:
            if len(z.infolist()) > 16:
                raise ValueError("archive member count")
            status = json.loads(read_one(z, STATUS, 32768).decode("utf-8-sig"))
            return check(status, read_one(z, RAW, PAGE, optional=True))
    except (ValueError, OSError, BadZipFile, RuntimeError, NotImplementedError):
        return dict(state="invalid_archive", paired_launch_proven=False)

if __name__ == "__main__":
    import sys
    if len(sys.argv) != 2:
        sys.exit("usage: inspect_manual_pixels.py MANUAL.zip")
    print(json.dumps(inspect(Path(sys.argv[1])), sort_keys=True))
