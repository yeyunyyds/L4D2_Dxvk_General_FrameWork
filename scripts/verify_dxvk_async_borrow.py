"""Strictly verify a separate DXVK/D3D9 asynchronous-source experiment.

This fixture deliberately does NOT test in-game world/UI phases or FSR3.
"""
import json
import sys
from pathlib import Path
from verify_resident_runtime_fixture import events, verify_validation_layer


def verify(root: Path, precopy_wait: bool = True):
    output = root / "capture.jsonl"
    stdout = output.read_text(encoding="utf-8", errors="replace")
    stderr = (root / "stderr.log").read_text(encoding="utf-8", errors="replace")
    verify_validation_layer(stdout, stderr)
    receipt = events(output)
    assert len(receipt) == 1, f"expected exactly one complete async receipt, found {len(receipt)}"
    row = receipt[0]
    assert row["event"] == "async_dxvk_completed", "async capture not completed"
    assert row["copies"] == 6 and row["private_images"] == 3, "wrong DXVK copy coverage"
    assert row["native_dxvk_source"] is True, "source was not DXVK"
    assert row["precopy_wait"] is precopy_wait, "unexpected pre-copy wait mode"
    assert row["postcopy_fence_wait"] is False, "old Vulkan GPU wait still on submit path"
    assert row["dxvk_restore_confirmed"] is True, "source return not verified"
    assert row["fsr3_dispatch"] is False, "FSR3 must stay disabled"
    assert isinstance(row["not_ready_polls"], int) and row["not_ready_polls"] >= 0
    print(json.dumps({"result": "DXVK source async pilot verified",
                      "captures": 6, "slots": 3, "game": "unrun",
                      "fsr3_dispatch": False, "precopy_wait": precopy_wait}, sort_keys=True))


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] != "--no-precopy-wait"):
        raise SystemExit("usage: verify_dxvk_async_borrow.py <fixture-output-directory> [--no-precopy-wait]")
    verify(Path(sys.argv[1]), precopy_wait=len(sys.argv) == 2)
