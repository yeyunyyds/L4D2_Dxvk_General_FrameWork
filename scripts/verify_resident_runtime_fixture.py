"""Verify the existing FG backbuffer fixture and actual direct gate on its
ordered D3D command sequence. No game files, injection or new test executable."""
import argparse
import json
from pathlib import Path

def events(path):
    # Wine/DXVK can write informational "info:", "warn:" or driver
    # diagnostics to the same captured stdout stream as our JSONL records.
    # Only lines starting with a structured JSON object are fixture
    # records. Never ignore a malformed structured line.
    records = []
    for number, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or not line.startswith("{"):
            continue
        try:
            record = json.loads(line)
        except json.JSONDecodeError as error:
            raise AssertionError(
                f"{path}:{number}: malformed fixture JSON record"
            ) from error
        if not isinstance(record, dict) or not isinstance(record.get("event"), str):
            raise AssertionError(f"{path}:{number}: missing fixture event")
        records.append(record)
    return records

def verify_validation_layer(capture_text, stderr_text):
    # Wine/DXVK may route Vulkan loader layer diagnostics to either
    # stream, and modern loaders often report library unload rather than
    # the older "Insert instance layer" wording. Require positive
    # evidence that the actual Khronos validation library was loaded.
    combined = capture_text + "\n" + stderr_text
    assert "VUID-" not in combined and "Validation Error" not in combined, (
        "Vulkan validation error"
    )
    old = 'Insert instance layer "VK_LAYER_KHRONOS_validation"'
    native_layer = (
        "LAYER:" in combined
        and "libVkLayer_khronos_validation.so" in combined
    )
    assert old in combined or native_layer, "validation activation not observed"


def verify(root, direct):
    out=events(root/"capture.jsonl")
    assert out and out[-1]["event"]=="completed", "fixture did not complete"
    assert not any(e["event"]=="error" for e in out), "fixture error"
    presents=[e for e in out if e["event"]=="fixture_present"]
    assert len(presents)==14, f"unexpected present count {len(presents)}"
    assert sum(e["generated_verified"] for e in presents)==6, "generated count"
    assert all(e["ui_preserved"] and e["near_preserved"] and e["dynamic_preserved"] for e in presents), "pixel protection"
    sessions=list((root/"fg").glob("*/fg-events.jsonl"))
    assert len(sessions)==1, "FG session count"
    log=events(sessions[0])
    assert not any(e["event"]=="fg_error" for e in log), "FG runtime error"
    assert any(e["event"]=="history_invalidated" and e["reason"]=="reset" for e in log), "missing reset"
    metrics=[e for e in log if e["event"]=="frame_metrics"]
    assert len(metrics)==8, "frame count"
    generated=[e for e in metrics if e["generated"]]
    assert [e["frame"] for e in generated]==[1,2,3,5,6,7], "generated frame sequence"
    assert all(e["near_colour_mask_valid"] for e in generated), "near mask validity"
    # The merged D3D9 color transition must not add a second submission for
    # the valid HUD snapshot; legacy separate copies used eight, batch uses seven.
    assert all(e["gpu_submissions"]==7 for e in generated), "HUD batch did not retain seven-submit budget"
    gates={e["frame"]:e for e in log if e["event"]=="direct_camera_gate"}
    if direct:
        assert set(gates)=={1,2,3,5,6,7}, f"gate observations: {gates}"
        assert {i for i,e in gates.items() if e["direct_enabled"]}=={1,5,6,7}, f"direct enable sequence: {gates}"
        assert not gates[2]["pre_near_request"] and not gates[2]["capture_eligible"], "generic capture must fall back"
        assert gates[3]["capture_eligible"] and not gates[3]["history_adjacent"], "ineligible previous frame must fall back"
        assert all(not e["native_phase_certified"] for e in gates.values()), "incorrect authority"
    else:
        assert not gates, "unexpected opt-in gate"
    stderr=(root/"stderr.log").read_text(encoding="utf-8",errors="replace")
    stdout=(root/"capture.jsonl").read_text(encoding="utf-8",errors="replace")
    verify_validation_layer(stdout,stderr)
    print(json.dumps({"mode":"direct" if direct else "control","frames":8,
        "generated":6,"original":8,"direct_enabled_frames":[i for i,e in gates.items() if e["direct_enabled"]],
        "pixel_oracle":"passed","reset":"passed","generated_gpu_submissions":sorted(set(e["gpu_submissions"] for e in generated)),"game_capture":"unrun"},sort_keys=True))

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("root",type=Path)
    p.add_argument("--direct",action="store_true")
    a=p.parse_args()
    verify(a.root,a.direct)
