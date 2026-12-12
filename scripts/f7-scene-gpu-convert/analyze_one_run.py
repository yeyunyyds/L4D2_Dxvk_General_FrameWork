#!/usr/bin/env python3
"""One field log, several independent F7 GPU research acceptance gates.

No SDK, generated frames, dynamic motion or world/HUD proof is implied.
"""
from __future__ import annotations
import argparse
import json
import re
from pathlib import Path


def _events(raw: str) -> dict[str, list[dict]]:
    events: dict[str, list[dict]] = {}
    for line in raw.splitlines():
        match = re.search(r"\b(LDGF_(?:F7|FSR)_[A-Z_]+)\b", line)
        if not match:
            continue
        label = match.group(1)
        fields = dict(re.findall(r"([a-z][a-z0-9_]*)=([^\s]+)", line[match.end():]))
        events.setdefault(label, []).append(fields)
    return events


def _int(row: dict, key: str, default=-1) -> int:
    try:
        return int(row[key])
    except (KeyError, ValueError, TypeError):
        return default


def assess(raw: str) -> dict:
    ev = _events(raw)
    nodes = {}
    def result(name: str, ok: bool, details: str):
        nodes[name] = {"status": "pass" if ok else "incomplete", "detail": details}

    config = ev.get("LDGF_F7_SCENE_GPU_CONFIG", [])
    result("opt_in", any(_int(x, "enabled") == 1 for x in config),
           "Independent scene-only GPU branch must be explicitly enabled")

    cameras = ev.get("LDGF_F7_ENGINE_CAMERA_SAMPLE", [])
    camera_seq = { _int(x, "seq") for x in cameras
                   if _int(x,"candidate_ready")==1 and
                      _int(x,"finite")==1 and _int(x,"nonidentity")==1 }
    result("exact_stage_camera", {1,2,3}.issubset(camera_seq),
           f"Exact-stage finite nonidentity camera receipts: {sorted(camera_seq)}")

    pair = ev.get("LDGF_F7_STAGE_PAIR", [])
    valid_pair = [x for x in pair if _int(x,"ordered")==1 and
       _int(x,"backend_ok")==1 and _int(x,"stage_complete")==1 and
       _int(x,"present_complete")==1 and _int(x,"same_depth")==1 and
       _int(x,"same_extent")==1]
    serials = [_int(x,"source_serial") for x in valid_pair]
    serial_ok = len(serials) >= 24 and serials[:24] == list(range(1,25))
    result("source_to_present", serial_ok,
           f"Valid stage-to-Present receipts: {len(valid_pair)}; first24={serials[:24]}")

    held = ev.get("LDGF_F7_SCENE_HOLD", [])
    registered = ev.get("LDGF_F7_SCENE_AWAIT_PRESENT", [])
    hold_seq = {_int(x, "seq") for x in held if _int(x, "fence") == 1}
    armed_seq = {_int(x, "seq") for x in registered
                 if _int(x, "private_owner_retained") == 1 and
                    _int(x, "receipt_registered") == 1}
    result("retained_owner_present_armed", {1,2,3}.issubset(hold_seq & armed_seq),
           f"Fenced held owners={sorted(hold_seq)}, exact primary Present receipt registered={sorted(armed_seq)}")

    adjacent = ev.get("LDGF_F7_ADJACENT_PRESENT", [])
    paired = {_int(x,"capture_count") for x in adjacent if _int(x,"paired")==1}
    result("adjacent_present", {1,2,3}.issubset(paired),
           f"Fenced capture followed by successful primary Present: {sorted(paired)}")

    copies = ev.get("LDGF_F7_GPU_COPY", [])
    copied = {_int(x,"seq") for x in copies if
      _int(x,"private_gpu_fenced")==1 and _int(x,"source_returned")==1}
    result("native_gpu_copies", {1,2,3}.issubset(copied),
           f"Full private GPU color/depth copies, fenced and restored: {sorted(copied)}")

    depth = ev.get("LDGF_F7_DEPTH_PIXELS", [])
    real_depth = {_int(x,"seq") for x in depth if
      _int(x,"count")==1600 and _int(x,"nontrivial")==1}
    result("native_depth_tiles", {1,2,3}.issubset(real_depth),
           f"Nontrivial sampled native D24 by frame: {sorted(real_depth)}")

    motion = ev.get("LDGF_F7_SPARSE_MOTION", [])
    rigid = [x for x in motion if _int(x,"rigid_candidate")==1 and
             _int(x,"depth_agree_pixels")>=16]
    result("sparse_camera_reprojection", bool(rigid),
           f"Research camera-only depth-matched positive frames: {len(rigid)}")

    converted = ev.get("LDGF_F7_SCENE_GPU_CONVERT", [])
    output = ev.get("LDGF_F7_SCENE_OUTPUT_SAMPLE", [])
    converted_by_seq = { _int(x,"seq"): x for x in converted
      if _int(x,"gpu_fenced")==1 and _int(x,"scene_only")==1 and
         _int(x,"sdk_dispatch")==0 }
    paired_uids = { _int(x,"present_uid") for x in adjacent if _int(x,"paired")==1 }
    converted_seqs = {seq for seq,x in converted_by_seq.items()
      if _int(x,"present_uid") in paired_uids}
    result("scene_gpu_depth_motion", {2,3}.issubset(converted_seqs),
           f"Two GPU computations after their matching primary Present: {sorted(converted_seqs)}")

    verified = {}
    for x in output:
        seq = _int(x,"seq")
        if (seq in (2,3) and _int(x,"count")==1600 and _int(x,"bytes")==19200 and
            _int(x,"readback")==1 and _int(x,"depth_agree")>0 and
            _int(x,"depth_disagree")==0 and _int(x,"motion_invalid")==0 and
            _int(x,"present_uid")==_int(converted_by_seq.get(seq, {}),"present_uid")):
            verified[seq] = x
    result("gpu_output_tiles", set(verified)=={2,3},
           f"R32F/D24 sample and RG32F finite checks: {sorted(verified)}")
    nonzero = [(seq,_int(x,"motion_nonzero")) for seq,x in verified.items()]
    result("nonzero_gpu_camera_motion", any(n>0 for _,n in nonzero),
           f"Valid nonzero camera-motion tiles (may legitimately be zero in static scene): {nonzero}")

    pinned = ev.get("LDGF_F7_OUTPUT_PIN", [])
    pinned_seqs = {_int(x, "seq") for x in pinned
        if _int(x, "source_views_detached")==1 and _int(x, "gpu_fence")==1 and
           _int(x, "consumer_attached")==0 and _int(x, "sdk_lease")==0}
    pinned_slots = {_int(x, "slot") for x in pinned}
    result("source_detached_gpu_output_owners",
           pinned_seqs=={2,3} and pinned_slots=={0,1},
           f"Source-detached output seq={sorted(pinned_seqs)}, owner slots={sorted(pinned_slots)}")
    ready = ev.get("LDGF_F7_OUTPUT_WINDOW_READY", [])
    result("pinned_window_ready",any(
        _int(x,"seq")==3 and _int(x,"pinned_outputs")==2 and
        _int(x,"future_primary_presents")==2 and _int(x,"sources_retired")==1
        for x in ready), "Both converted GPU outputs survive original snapshot retirement")
    window = ev.get("LDGF_F7_OUTPUT_WINDOW", [])
    window_serials = [_int(x,"serial") for x in window if
        _int(x,"pinned_outputs")==2 and _int(x,"gpu_fence")==1]
    result("two_later_primary_presents",
           window_serials==[4,5] and
           [_int(x,"remaining") for x in window]==[1,0],
           f"Output owners preserved through exact later primary Presents {window_serials}")
    sdk_cfg = ev.get("LDGF_F7_SDK_CONFIG", [])
    result("private_sdk_opt_in",any(_int(x,"enabled")==1 and
           _int(x,"offscreen_only")==1 and _int(x,"max_sdk_dispatches")==2
           for x in sdk_cfg),"Official FidelityFX private offscreen pilot explicitly enabled")
    sdk_audit = ev.get("LDGF_F7_SDK_CREATE_AUDIT", [])
    result("sdk_context_created",len(sdk_audit)==1 and
           _int(sdk_audit[0],"create_status")==0 and
           sdk_audit[0].get("stage")=="ready-for-dispatch",
           "Native official SDK initialization result: "+
           str([(x.get("stage"),x.get("create_status"),x.get("create_detail")) for x in sdk_audit]))
    sdk_output = ev.get("LDGF_F7_SDK_OUTPUT_SAMPLE", [])
    sdk_sample_ok = len(sdk_output)==1 and any(
        _int(x,"serial")==5 and _int(x,"count")==1600 and
        _int(x,"bytes")==6400 and _int(x,"tiles")==25 and
        _int(x,"gpu_submitted")==1 and _int(x,"gpu_fence")==1 and
        _int(x,"cpu_readback")==1 and _int(x,"generated_present")==0
        for x in sdk_output)
    result("sdk_generated_output_gpu_sample",sdk_sample_ok,
           "Fenced official FidelityFX private output sparse RGBA8 GPU readback")
    sdk_nontrivial = sdk_sample_ok and any(
        _int(x,"nonblack")>0 and _int(x,"distinct_tiles")>0
        for x in sdk_output)
    result("sdk_generated_output_nontrivial",sdk_nontrivial,
           "Sampled generated pixels are non-black and spatially nonuniform; not proof of visual correctness")
    quality = ev.get("LDGF_F7_SDK_QUALITY", [])
    result("paired_generated_source_color",len(quality)==1 and all(
        _int(x,k)>=0 for x in quality for k in
        ("output_vs_prev_rgb_abs","output_vs_current_rgb_abs",
         "prev_vs_current_rgb_abs","source_motion_pixels","alpha_zero",
         "alpha_opaque","alpha_partial")) and
        _int(quality[0],"samples")==1600 and
        _int(quality[0],"compared_source_frames")==2 and
        sum(_int(quality[0],k) for k in
            ("alpha_zero","alpha_opaque","alpha_partial"))==1600 and
        _int(quality[0],"gpu_fence")==1 and
        _int(quality[0],"generated_present")==0,
        "Generated frame vs both actual source GPU frames, with a complete alpha histogram")
    timing=ev.get("LDGF_F7_SDK_TIMING", [])
    result("sdk_bounded_wall_timing",len(timing)==1 and all(
        _int(timing[0],k)>=0 for k in
        ("sdk_frame2_host_wait_us","sdk_frame3_host_wait_us",
         "gpu_readback_host_wait_us","sdk_and_readback_host_wall_us")) and
        _int(timing[0],"gpu_timestamp_verified")==0 and
        _int(timing[0],"generated_present")==0,
        "Host wall times are measured, not mislabeled as GPU-only timestamps")
    admission=ev.get("LDGF_FSR_INTEGRATED_GATE", [])
    result("present_admission_fail_closed",len(admission)==1 and
        _int(admission[0],"display_authorized")==0 and
        _int(admission[0],"display_attempted")==0 and
        _int(admission[0],"game_present_unmodified")==1 and
        _int(admission[0],"sdk_output_private")==1 and
        admission[0].get("missing_mask") not in (None,"00000000"),
        "Generated frames remain private until HUD/world/motion and queue/ticket ownership are certified")
    composed=ev.get("LDGF_F7_PRIVATE_COMPOSE", [])
    result("private_full_resolution_rgba_compositor",len(composed)==1 and
        _int(composed[0],"full_resolution_compute")==1 and
        _int(composed[0],"private_rgba8")==1 and
        _int(composed[0],"sampled_pixels")==1600 and
        _int(composed[0],"sampled_rgba_matches_generated")==1600 and
        _int(composed[0],"sampled_alpha_opaque")==1600 and
        _int(composed[0],"gpu_fence")==1 and
        _int(composed[0],"game_present_modified")==0,
        "Full-frame private GPU compositor copied generated RGB and normalized alpha; Present remains unchanged")
    sdk_dispatch = ev.get("LDGF_F7_SDK_OFFSCREEN", [])
    result("actual_sdk_offscreen_dispatch",len(sdk_dispatch)==1 and any(
           _int(x,"official_fsr3")==1 and _int(x,"private_input_frames")==2 and
           _int(x,"sdk_dispatches")==2 and _int(x,"gpu_fences")==2 and
           _int(x,"private_output")==1 and _int(x,"source_snapshots_retired")==1 and
           _int(x,"generated_present")==0 for x in sdk_dispatch),
           "Official SDK OF+FI submitted twice and fenced, with private output but no generated Present")
    colors = ev.get("LDGF_F7_SCENE_COLOR_PIN", [])
    color_seqs = {_int(x,"seq") for x in colors if
        _int(x,"hdr16f_source")==1 and
        _int(x,"private_rgba8_pair")==1 and
        _int(x,"clamped_not_tonemapped")==1 and
        _int(x,"gpu_fenced")==1 and _int(x,"sdk_dispatch")==0}
    result("private_scene_color_inputs",color_seqs=={2,3},
           f"Independent HDR16F->RGBA8 private GPU color candidates: {sorted(color_seqs)}")
    consumer = ev.get("LDGF_F7_GPU_CONSUME", [])
    consumer_by_serial = {_int(x,"serial"):x for x in consumer
        if _int(x,"outputs")==2 and _int(x,"gpu_reads")==8 and
           _int(x,"bytes")==64000 and _int(x,"motion_invalid")==0 and
           _int(x,"color_samples")==6400 and _int(x,"color_nonzero")>0 and
           _int(x,"fingerprints_matched")==2 and
           _int(x,"gpu_submitted")==1 and _int(x,"gpu_fence")==1 and
           _int(x,"sources_retired")==1 and _int(x,"sdk_dispatch")==0}
    window_by_serial = {_int(x,"serial"):x for x in window}
    valid_consumer_serials = [serial for serial in (4,5)
        if serial in consumer_by_serial and serial in window_by_serial and
           _int(consumer_by_serial[serial],"present_uid")==
           _int(window_by_serial[serial],"present_uid")]
    color_repeat_ok = (_int(consumer_by_serial.get(5,{}),"color_stable")==4)
    result("independent_gpu_color_readback",valid_consumer_serials==[4,5] and color_repeat_ok,
           "Eight native GPU images per later Present, 64000 bytes, four RGBA8 color fingerprints retained across serial 4->5")
    result("separate_gpu_consumer_reads", valid_consumer_serials==[4,5],
           f"Independent GPU submissions sampled both pinned depth/motion outputs after native sources were freed: {valid_consumer_serials}")

    released = ev.get("LDGF_F7_OUTPUT_RETIRE", [])
    result("pinned_outputs_retired",any(
        _int(x,"owners_before")==2 and _int(x,"owners_after")==0 and
        _int(x,"gpu_fence")==1 for x in released),
        "Both GPU output owners safely retired after bounded observed window")

    complete = ev.get("LDGF_F7_SCENE_COMPLETE", [])
    result("final_gpu_retirement", any(
        _int(x,"paired")==3 and _int(x,"conversions")==2 and
        _int(x,"private_owners")==0 and _int(x,"gpu_fences_ok")==1 for x in complete),
        "Third Present retires both source snapshots after conversion and before output window")
    faults = {k:len(v) for k,v in ev.items() if
        k in ("LDGF_F7_SCENE_REFUSED","LDGF_F7_SCENE_QUARANTINE",
              "LDGF_F7_GPU_COPY_REFUSED","LDGF_F7_GPU_QUARANTINE",
              "LDGF_F7_ADJACENT_REFUSED","LDGF_F7_OUTPUT_WINDOW_REFUSED",
              "LDGF_F7_GPU_CONSUMER_REFUSED","LDGF_F7_SDK_REFUSED") and v}
    if faults:
        nodes["no_fatal_faults"]={"status":"fail","detail":str(faults)}
    else:
        nodes["no_fatal_faults"]={"status":"pass","detail":"No explicit GPU/Present fault found"}
    # Stop a truncated or incomplete run being misread as success.
    essential = ("opt_in","exact_stage_camera","source_to_present",
      "retained_owner_present_armed","adjacent_present","native_gpu_copies","native_depth_tiles",
      "scene_gpu_depth_motion","gpu_output_tiles","final_gpu_retirement",
      "source_detached_gpu_output_owners","pinned_window_ready",
      "two_later_primary_presents","private_scene_color_inputs",
      "private_sdk_opt_in","sdk_context_created","actual_sdk_offscreen_dispatch",
      "sdk_generated_output_gpu_sample","sdk_generated_output_nontrivial",
      "paired_generated_source_color","sdk_bounded_wall_timing",
      "private_full_resolution_rgba_compositor",
      "present_admission_fail_closed",
      "independent_gpu_color_readback","separate_gpu_consumer_reads",
      "pinned_outputs_retired",
      "no_fatal_faults")
    passed = all(nodes[x]["status"]=="pass" for x in essential)
    return {"single_run_accepted":passed,"nodes":nodes,
            "warning":"Offline integrated research: SDK output compared against two real sources; HUD/world, dynamic motion, tone mapping, native Present remain unverified and disabled."}


def self_test():
    prefix = "LDGF_F7_SCENE_GPU_CONFIG enabled=1\n"
    prefix += "LDGF_F7_SDK_CONFIG enabled=1 offscreen_only=1 max_sdk_dispatches=2\n"
    for seq in (1,2,3):
        prefix += f"LDGF_F7_ENGINE_CAMERA_SAMPLE seq={seq} candidate_ready=1 finite=1 nonidentity=1\n"
        prefix += f"LDGF_F7_GPU_COPY seq={seq} private_gpu_fenced=1 source_returned=1\n"
        prefix += f"LDGF_F7_DEPTH_PIXELS seq={seq} count=1600 nontrivial=1\n"
        prefix += f"LDGF_F7_SCENE_HOLD seq={seq} fence=1\n"
        prefix += f"LDGF_F7_SCENE_AWAIT_PRESENT seq={seq} private_owner_retained=1 receipt_registered=1\n"
        prefix += f"LDGF_F7_ADJACENT_PRESENT paired=1 capture_count={seq} present_uid={100+seq}\n"
        if seq>1:
            prefix += f"LDGF_F7_SCENE_GPU_CONVERT seq={seq} present_uid={100+seq} gpu_fenced=1 scene_only=1 sdk_dispatch=0\n"
            prefix += f"LDGF_F7_SCENE_OUTPUT_SAMPLE seq={seq} present_uid={100+seq} count=1600 bytes=19200 readback=1 depth_agree=920 depth_disagree=0 motion_invalid=0 motion_nonzero=17\n"
            prefix += f"LDGF_F7_OUTPUT_PIN seq={seq} slot={seq-2} source_views_detached=1 gpu_fence=1 consumer_attached=0 sdk_lease=0\n"
            prefix += f"LDGF_F7_SCENE_COLOR_PIN seq={seq} hdr16f_source=1 private_rgba8_pair=1 clamped_not_tonemapped=1 gpu_fenced=1 sdk_dispatch=0\n"
    for seq in range(1,25):
        prefix += f"LDGF_F7_STAGE_PAIR source_serial={seq} ordered=1 backend_ok=1 stage_complete=1 present_complete=1 same_depth=1 same_extent=1\n"
    prefix += "LDGF_F7_SPARSE_MOTION rigid_candidate=1 depth_agree_pixels=17\n"
    prefix += "LDGF_F7_SCENE_COMPLETE paired=3 conversions=2 private_owners=0 gpu_fences_ok=1\n"
    prefix += "LDGF_F7_OUTPUT_WINDOW_READY seq=3 pinned_outputs=2 future_primary_presents=2 sources_retired=1\n"
    for serial,remaining in ((4,1),(5,0)):
        prefix += f"LDGF_F7_GPU_CONSUME present_uid={100+serial} serial={serial} outputs=2 gpu_reads=8 bytes=64000 motion_invalid=0 fingerprints_matched=2 color_samples=6400 color_nonzero=2400 color_stable={0 if serial==4 else 4} gpu_submitted=1 gpu_fence=1 sources_retired=1 sdk_dispatch=0\n"
        prefix += f"LDGF_F7_OUTPUT_WINDOW present_uid={100+serial} serial={serial} pinned_outputs=2 remaining={remaining} gpu_fence=1\n"
    prefix += "LDGF_F7_SDK_CREATE_AUDIT stage=ready-for-dispatch create_status=0 vulkan_api=1.3.0 storage_formats_mask=3f\n"
    prefix += "LDGF_F7_SDK_OUTPUT_SAMPLE serial=5 count=1600 bytes=6400 tiles=25 nonblack=1280 alpha_nonzero=1600 distinct_tiles=24 gpu_submitted=1 gpu_fence=1 cpu_readback=1 generated_present=0\n"
    prefix += "LDGF_F7_SDK_QUALITY serial=5 samples=1600 alpha_zero=1600 alpha_opaque=0 alpha_partial=0 compared_source_frames=2 source_motion_pixels=100 output_vs_prev_rgb_abs=10000 output_vs_current_rgb_abs=11000 prev_vs_current_rgb_abs=12000 gpu_fence=1 generated_present=0\n"
    prefix += "LDGF_F7_SDK_TIMING sdk_frame2_host_wait_us=3200 sdk_frame3_host_wait_us=3300 gpu_readback_host_wait_us=1500 sdk_and_readback_host_wall_us=8000 gpu_timestamp_verified=0 generated_present=0\n"
    prefix += "LDGF_FSR_INTEGRATED_GATE generated_pixels=1 missing_mask=00000fdf required_mask=00000fff display_authorized=0 display_attempted=0 game_present_unmodified=1 sdk_output_private=1\n"
    prefix += "LDGF_F7_PRIVATE_COMPOSE serial=5 full_resolution_compute=1 private_rgba8=1 sampled_pixels=1600 sampled_rgba_matches_generated=1600 sampled_alpha_opaque=1600 gpu_fence=1 game_present_modified=0\n"
    prefix += "LDGF_F7_SDK_OFFSCREEN official_fsr3=1 private_input_frames=2 sdk_dispatches=2 gpu_fences=2 private_output=1 source_snapshots_retired=1 generated_present=0\n"
    prefix += "LDGF_F7_OUTPUT_RETIRE owners_before=2 owners_after=0 gpu_fence=1\n"
    assert assess(prefix)["single_run_accepted"]
    assert not assess(prefix.replace("source_views_detached=1", "source_views_detached=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("fingerprints_matched=2", "fingerprints_matched=1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("color_stable=4", "color_stable=1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("sdk_dispatches=2 gpu_fences=2", "sdk_dispatches=1 gpu_fences=2", 1))["single_run_accepted"]
    assert not assess(prefix.replace("create_status=0", "create_status=-1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("display_authorized=0", "display_authorized=1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("sampled_alpha_opaque=1600", "sampled_alpha_opaque=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("sampled_rgba_matches_generated=1600", "sampled_rgba_matches_generated=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("alpha_zero=1600", "alpha_zero=100", 1))["single_run_accepted"]
    assert not assess(prefix.replace("compared_source_frames=2", "compared_source_frames=1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("gpu_timestamp_verified=0", "gpu_timestamp_verified=1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("nonblack=1280", "nonblack=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("distinct_tiles=24", "distinct_tiles=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("bytes=6400 tiles=25", "bytes=0 tiles=25", 1))["single_run_accepted"]
    assert not assess(prefix.replace("color_nonzero=2400", "color_nonzero=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("LDGF_F7_GPU_CONSUME present_uid=104", "LDGF_F7_GPU_CONSUMER_REFUSED present_uid=104", 1))["single_run_accepted"]
    assert not assess(prefix.replace("serial=5 pinned_outputs=2 remaining=0", "serial=7 pinned_outputs=2 remaining=0", 1))["single_run_accepted"]
    assert not assess(prefix.replace("LDGF_F7_OUTPUT_RETIRE", "LDGF_F7_OUTPUT_MISSING_RETIRE", 1))["single_run_accepted"]
    # Regression: first GPU hold without Present receipt registration is a stall.
    assert not assess(prefix.replace(
        "LDGF_F7_SCENE_AWAIT_PRESENT seq=1",
        "LDGF_F7_SCENE_STALLED seq=1", 1))["single_run_accepted"]
    assert not assess(prefix.replace("motion_invalid=0","motion_invalid=3",1))["single_run_accepted"]
    assert not assess(prefix.replace("LDGF_F7_SCENE_COMPLETE","LDGF_F7_SCENE_REFUSED"))["single_run_accepted"]
    assert not assess(prefix.replace("source_serial=12","source_serial=99"))["single_run_accepted"]
    print("F7_ONE_RUN_REPORT_TEST_PASS")


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("log",type=Path,nargs="?")
    parser.add_argument("--out",type=Path)
    parser.add_argument("--self-test",action="store_true")
    args=parser.parse_args()
    if args.self_test:
        self_test()
        return
    if not args.log:
        parser.error("Expected LDGFHost.log or --self-test")
    data=assess(args.log.read_text(encoding="utf-8",errors="replace"))
    content=json.dumps(data,indent=2,ensure_ascii=False)
    if args.out:
        args.out.write_text(content+"\n",encoding="utf-8")
    print(content)


if __name__=="__main__":
    main()
