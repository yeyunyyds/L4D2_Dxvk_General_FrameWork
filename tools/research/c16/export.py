"""Export one read-only C16 page outside the Host process. Python 3."""
import argparse
import ctypes
import hashlib
import json
from pathlib import Path
import struct
import time

PAGE = 1136
HEADER = struct.Struct("<i5IQ")
BASE = "d4969c22496205b383bb5c8c66bec37e07fc7fcb"


MAX_WAIT_MS = 2000
POLL_SECONDS = 0.025


def wait_snapshot(snapshot, wait_ms, *, clock=time.monotonic, pause=time.sleep):
    """Wait only on a single already-mapped mailbox; never reacquire by PID."""
    if not 0 <= wait_ms <= MAX_WAIT_MS:
        raise ValueError(f"wait must be 0..{MAX_WAIT_MS} ms")
    deadline = clock() + wait_ms / 1000
    while True:
        data = snapshot()
        if data is not None:
            present = HEADER.unpack_from(data)[0]
            if present != 1 or all(struct.unpack_from("<I", data, off)[0] == 1
                                   for off in (32, 584)):
                return data
        left = deadline - clock()
        if left <= 0:
            if data is None:
                raise ValueError("source Present not published")
            return data
        pause(min(POLL_SECONDS, left))


def read_live(pid, wait_ms=0):
    # Open existing only. A disabled or absent producer never creates a page here.
    from ctypes import wintypes as w
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.OpenFileMappingW.argtypes = [w.DWORD, w.BOOL, w.LPCWSTR]
    k.OpenFileMappingW.restype = w.HANDLE
    k.MapViewOfFile.argtypes = [w.HANDLE, w.DWORD, w.DWORD, w.DWORD, ctypes.c_size_t]
    k.MapViewOfFile.restype = ctypes.c_void_p
    k.UnmapViewOfFile.argtypes = [ctypes.c_void_p]
    k.CloseHandle.argtypes = [w.HANDLE]
    h = k.OpenFileMappingW(4, False, f"Local\\LDGF-C16-{pid}")
    if not h:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        view = k.MapViewOfFile(h, 4, 0, 0, PAGE)
        if not view:
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            def snapshot():
                if not ctypes.c_long.from_address(view).value:
                    return None
                # Rows are immutable once published. Never copy pending bytes.
                data = bytearray(ctypes.string_at(view, HEADER.size))
                for offset in (32, 584):
                    ready = ctypes.c_uint32.from_address(view + offset).value
                    data.extend(ctypes.string_at(view + offset, 552) if ready == 1 else bytes(552))
                return data
            return wait_snapshot(snapshot, wait_ms)
        finally:
            k.UnmapViewOfFile(view)
    finally:
        k.CloseHandle(h)


def export(data, out, build, session, source):
    if len(data) != PAGE:
        raise ValueError("invalid C16 page size")
    present, device, gen, epoch, stage_uid, uid, serial = HEADER.unpack_from(data)
    if present not in (-1, 1) or not all((device, gen, epoch, stage_uid, uid, serial)):
        raise ValueError("no exact original Present")
    out.mkdir(exist_ok=False, parents=True)
    rows = []
    for i, stage in enumerate(("f7_hdr", "final")):
        off = HEADER.size + i * 552
        ready, w, h, fmt, complete, x, y, vw, vh, known = struct.unpack_from("<10I", data, off)
        # See c16_mailbox.h for the packed wire layout.
        valid = present == 1 and ready == 1 and complete >= uid and w >= 8 and h >= 8 and fmt == (97 if i == 0 else 44)
        row = dict(version="c16-v1", build=build, session=session, device=device,
                   generation=gen, epoch=epoch, serial=serial, stage_uid=stage_uid,
                   present_uid=uid, roi_id=1, stage=stage, source=source,
                   resource_generation=gen if valid else None,
                   capture_event=(stage_uid if i == 0 else uid) if valid else None,
                   complete_event=complete if valid else None,
                   present_result="success" if present == 1 else "failure",
                   size=None, viewport=None, origin=None, roi_uv=None, rect=None,
                   format=None, channels=None, transfer="unknown", stride=None,
                   raw=None, sha256=None, skip_reason="no_completed_region")
        if valid:
            left, top = (w-8)//2, (h-8)//2
            stride = 64 if i == 0 else 32
            raw = bytes(data[off+40:off+40+8*stride])
            name = stage + ".bin"
            (out / name).write_bytes(raw)
            row.update(size=[w,h], origin="top-left", rect=[left,top,8,8],
                       format="R16G16B16A16_SFLOAT" if i == 0 else "B8G8R8A8_UNORM",
                       channels="RGBA" if i == 0 else "BGRA", stride=stride,
                       raw=name, sha256=hashlib.sha256(raw).hexdigest(), skip_reason=None)
            if known and vw and vh:
                row["viewport"] = [x,y,vw,vh]
                row["roi_uv"] = [(left-x)/vw,(top-y)/vh,(left+8-x)/vw,(top+8-y)/vh]
        rows.append(row)
    (out/"manifest.jsonl").write_text("".join(json.dumps(r)+"\n" for r in rows), encoding="utf-8")


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument("--pid", type=int)
    g.add_argument("--fixture-page", type=Path)
    p.add_argument("--wait-ms", type=int, default=0,
                   help="live only: wait up to 2000 ms for late rows in the existing read-only mapping")
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--session", required=True)
    p.add_argument("--build", required=True)
    a = p.parse_args()
    if not 0 <= a.wait_ms <= MAX_WAIT_MS or (a.wait_ms and a.pid is None):
        p.error("--wait-ms must be 0..2000 and is only supported with --pid")
    export(read_live(a.pid, a.wait_ms) if a.pid is not None else a.fixture_page.read_bytes(),
           a.out,a.build,a.session,"synthetic" if a.fixture_page else "host-private-snapshot")
