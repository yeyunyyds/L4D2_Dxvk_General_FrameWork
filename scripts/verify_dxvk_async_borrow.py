"""Strictly verify a separate DXVK/D3D9 asynchronous-source experiment.

This fixture deliberately does NOT test in-game world/UI phases or FSR3.
"""
import json
import sys
from pathlib import Path
from verify_resident_runtime_fixture import events, verify_validation_layer


def verify(root: Path, precopy_wait: bool = True, rolling: bool = False):
    output = root / "capture.jsonl"
    stdout = output.read_text(encoding="utf-8", errors="replace")
    stderr = (root / "stderr.log").read_text(encoding="utf-8", errors="replace")
    verify_validation_layer(stdout, stderr)
    receipt = events(output)
    assert len(receipt) == 1, f"expected exactly one complete async receipt, found {len(receipt)}"
    row = receipt[0]
    assert row["event"] == "async_dxvk_completed", "async capture not completed"
    assert row["private_images"] == 3, "wrong DXVK private image count"
    assert row["rolling"] is rolling, "wrong async experiment mode"
    assert row["frames"] == (24 if rolling else 6), "wrong Present frame count"
    assert isinstance(row["skipped"], int) and not isinstance(row["skipped"], bool)
    if rolling:
        assert row["skipped"] >= 1, "backpressure path was never exercised"
        assert row["copies"] >= 6, "insufficient rolling DXVK GPU copies"
        assert row["copies"] + row["skipped"] == 24, "missing or double-counted Present"
    else:
        assert row["copies"] == 6 and row["skipped"] == 0, "wrong baseline copy coverage"
    assert row["native_dxvk_source"] is True, "source was not DXVK"
    assert row["precopy_wait"] is precopy_wait, "unexpected pre-copy wait mode"
    assert row["postcopy_fence_wait"] is False, "old Vulkan GPU wait still on submit path"
    assert row["dxvk_restore_confirmed"] is True, "source return not verified"
    assert row["fsr3_dispatch"] is False, "FSR3 must stay disabled"
    assert isinstance(row["not_ready_polls"], int) and row["not_ready_polls"] >= 0
    print(json.dumps({"result": "DXVK source async pilot verified",
                      "captures": row["copies"], "frames": row["frames"],
                      "skipped": row["skipped"], "rolling": rolling,
                      "slots": 3, "game": "unrun",
                      "fsr3_dispatch": False, "precopy_wait": precopy_wait}, sort_keys=True))


if __name__ == "__main__":
    args = sys.argv[1:]
    if not args or any(x not in ("--no-precopy-wait", "--rolling") for x in args[1:]):
        raise SystemExit("usage: verify_dxvk_async_borrow.py <fixture-directory> [--no-precopy-wait] [--rolling]")
    flags = args[1:]
    if len(flags) != len(set(flags)) or ("--rolling" in flags and "--no-precopy-wait" not in flags):
        raise SystemExit("inconsistent DXVK experiment flags")
    verify(Path(args[0]), precopy_wait="--no-precopy-wait" not in flags,
           rolling="--rolling" in flags)
