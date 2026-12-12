"""C03 offline proof inventory. This never authorizes native Layer Submit."""
from __future__ import annotations
import json
import sys
from pathlib import Path

REQUIRED_CONTENT = (
    "tone_mapped_pre_hud_color", "same_frame_overlay", "matching_depth",
    "calibrated_camera_motion", "dynamic_model_motion",
)

def assess(case: dict) -> dict:
    reasons, unknown = [], []
    def fail(code):
        if code not in reasons: reasons.append(code)
    def missing(code):
        if code not in unknown: unknown.append(code)
    origin = case.get("origin")
    if origin not in ("synthetic", "source_review", "runtime_observation"):
        raise ValueError("explicit origin required")
    pair = case.get("sources", [])
    if len(pair) != 2 or any(not isinstance(f, dict) for f in pair):
        fail("SOURCE_PAIR_MISSING")
    else:
        a, b = pair
        for field in ("session", "build", "device", "epoch", "host_generation"):
            if not a.get(field) or a.get(field) != b.get(field):
                fail("SOURCE_SCOPE_MISMATCH")
        for frame in pair:
            if any(type(frame.get(k)) is not int or frame[k] <= 0
                   for k in ("serial", "stage_uid", "present_uid")):
                fail("SOURCE_IDENTITY_INVALID")
            if type(frame.get("slot")) is not int or frame["slot"] < 0:
                fail("SOURCE_SLOT_INVALID")
        if "SOURCE_IDENTITY_INVALID" not in reasons:
            if b["serial"] != a["serial"] + 1: fail("SOURCE_NOT_ADJACENT")
            if b["stage_uid"] <= a["stage_uid"] or b["present_uid"] <= a["present_uid"]:
                fail("SOURCE_ORDER_INVALID")
        if a.get("slot") == b.get("slot"): fail("SOURCE_ALIAS")
    ticket = case.get("native_ticket") or {}
    if ticket.get("status") == "absent":
        fail("LAYER_TICKET_ABSENT")
    elif ticket.get("status") != "observed":
        missing("LAYER_TICKET_UNOBSERVED")
    else:
        if ticket.get("issuer") != "layer" or not ticket.get("exact_swapchain"):
            fail("TICKET_NOT_AUTHORITATIVE")
        for k in ("registration", "device", "swapchain_generation", "acquire_id", "native_frame"):
            if type(ticket.get(k)) is not int or ticket[k] <= 0:
                fail("TICKET_IDENTITY_INVALID")
        if type(ticket.get("image_index")) is not int or ticket["image_index"] < 0:
            fail("TICKET_IMAGE_INVALID")
        if (len(pair) == 2 and
            (ticket.get("device") != pair[1].get("device") or
             ticket.get("source_pair_serials") != [f.get("serial") for f in pair])):
            fail("TICKET_SOURCE_MISMATCH")
    content = case.get("content") or {}
    for key in REQUIRED_CONTENT:
        fact = content.get(key) or {}
        state = fact.get("status", "unknown")
        if state == "rejected":
            fail("CONTENT_REJECTED_" + key.upper())
        elif state != "verified":
            missing("CONTENT_UNPROVEN_" + key.upper())
        elif (not fact.get("evidence") or len(pair) != 2 or
              fact.get("source_pair_serials") != [f.get("serial") for f in pair]):
            fail("CONTENT_IDENTITY_MISMATCH_" + key.upper())
    gpu = case.get("gpu") or {}
    for key in ("copy_completed", "queue_ownership", "source_and_clone_leases"):
        if gpu.get(key) is False:
            fail("GPU_" + key.upper() + "_REJECTED")
        elif gpu.get(key) is not True:
            missing("GPU_" + key.upper() + "_UNOBSERVED")
    window = case.get("window") or {}
    if window.get("source_present_returned") is True:
        fail("SOURCE_PRESENT_ALREADY_RETURNED")
    if window.get("reconstructed_from_later_acquire") is True:
        fail("LATER_ACQUIRE_CANNOT_BIND_OLDER_SOURCE")
    ready = window.get("clone_ready_step")
    close = window.get("owning_window_close_step")
    submit = window.get("submit_step")
    if all(type(v) is int and v >= 0 for v in (ready, close, submit)):
        if ready >= close or submit >= close or submit < ready:
            fail("NO_OVERLAPPING_READY_SUBMIT_WINDOW")
    else:
        missing("OWNING_WINDOW_ORDER_UNOBSERVED")
    result = ("blocked" if reasons else "unknown" if unknown else
              "hypothetical_only" if origin == "synthetic" else
              "review_ready_not_authorized")
    return {"case": case.get("name", "unnamed"), "origin": origin, "result": result,
            "blocked": reasons, "unobserved": unknown,
            "native_submit_authorized": False, "visible_output_verified": False}

def main(path: str):
    with Path(path).open(encoding="utf-8") as handle:
        for line in handle:
            if line.strip():
                print(json.dumps(assess(json.loads(line)), ensure_ascii=False,
                                 sort_keys=True))

if __name__ == "__main__":
    main(sys.argv[1])
