"""Summarize observable LDGF Producer/Host handoff from a real Host log.

Evidence only: does not infer native-frame identity or GPU motion readiness.
"""
import argparse
import collections
import json
import pathlib
import re

ENTRY=re.compile(r"\b(LDGF_FRAME_ENVELOPE|LDGF_POSE_EHANDLE|LDGF_POSE_LEGACY|LDGF_POSE_PAIRS|LDGF_DEPTH_MARKER|LDGF_MOTION_ADMISSION|LDGF_STUDIO_DRAW)\b")
VALUE=re.compile(r"([a-z_]+)=([^\s]+)")

def summarize(text):
    counts=collections.Counter()
    reasons=collections.Counter()
    views=set()
    matched_views=set()
    associated_poses=set()
    for line in text.splitlines():
        tag=ENTRY.search(line)
        if not tag:
            continue
        fields=dict(VALUE.findall(line))
        kind=tag.group(1)
        counts[kind]+=1
        if kind=="LDGF_FRAME_ENVELOPE":
            if fields.get("kind")!="5":
                counts["non_view_markers"]+=1
                continue
            counts["observed_views"]+=1
            key=(fields.get("device"),fields.get("host_generation"),fields.get("view"))
            views.add(key)
            if fields.get("camera_view_match")=="1" and fields.get("correlation")=="0":
                counts["matched_envelopes"]+=1
                matched_views.add(key)
            else:
                reasons["correlation_"+fields.get("correlation","missing")]+=1
        elif kind=="LDGF_POSE_EHANDLE":
            if fields.get("studio_draw_associated")=="1":
                counts["studio_draw_associated_poses"]+=1
            elif "studio_draw_associated" in fields:
                counts["studio_draw_unmatched_poses"]+=1
            if fields.get("stored")=="1":
                counts["stored_verified_poses"]+=1
            if fields.get("camera_envelope_associated")=="1":
                counts["associated_poses"]+=1
                associated_poses.add((fields.get("device"),fields.get("generation"),fields.get("view")))
            else:
                counts["unassociated_poses"]+=1
        elif kind=="LDGF_STUDIO_DRAW":
            counts["studio_draw_candidates"]+=1
        elif kind=="LDGF_POSE_PAIRS":
            counts["paired_observations"]+=1
            counts["total_paired_instances"]+=int(fields.get("pairs","0"))
            counts["total_paired_bones"]+=int(fields.get("bones","0"))
            counts["moving_paired_instances"]+=int(fields.get("moving_pairs","0"))
            if fields.get("certified")=="1":
                counts["certified_pairs"]+=1
        elif kind=="LDGF_DEPTH_MARKER":
            counts["depth_marker_observations"]+=1
            if fields.get("available")=="1":
                counts["available_depth_markers"]+=1
        elif kind=="LDGF_MOTION_ADMISSION":
            counts["motion_admission_evaluations"]+=1
            if fields.get("missing")=="0x000" and fields.get("gpu_raster")=="1":
                counts["motion_admitted"]+=1
        else:
            counts["legacy_unverified_poses"]+=1
    counts["distinct_observed_views"]=len(views)
    counts["distinct_matched_views"]=len(matched_views)
    counts["distinct_poses_views_with_association"]=len(associated_poses)
    total=counts["observed_views"]
    return {
        "schema":"ldgf-host-diagnostic-v1",
        "observed_view_envelopes":total,
        "matched_view_envelopes":counts["matched_envelopes"],
        "matched_view_ratio":round(counts["matched_envelopes"]/total,4) if total else None,
        "distinct_observed_views":counts["distinct_observed_views"],
        "distinct_matched_views":counts["distinct_matched_views"],
        "verified_ehandle_poses":counts["LDGF_POSE_EHANDLE"],
        "stored_verified_poses":counts["stored_verified_poses"],
        "studio_draw_candidates":counts["studio_draw_candidates"],
        "studio_draw_associated_poses":counts["studio_draw_associated_poses"],
        "studio_draw_unmatched_poses":counts["studio_draw_unmatched_poses"],
        "camera_envelope_associated_poses":counts["associated_poses"],
        "unassociated_verified_poses":counts["unassociated_poses"],
        "legacy_unverified_poses":counts["LDGF_POSE_LEGACY"],
        "pose_pair_observations":counts["paired_observations"],
        "paired_instance_observations":counts["total_paired_instances"],
        "moving_paired_instance_observations":counts["moving_paired_instances"],
        "depth_markers":counts["depth_marker_observations"],
        "depth_available_markers":counts["available_depth_markers"],
        "motion_admission_evaluations":counts["motion_admission_evaluations"],
        "motion_admitted":counts["motion_admitted"],
        "correlation_rejections":dict(sorted(reasons.items())),
        "status":"observed-diagnostic-only" if total else "no-view-envelopes",
        "native_present_verified":False,
        "gpu_motion_verified":False,
        "fsr3_dispatch_verified":False,
    }

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("log",type=pathlib.Path)
    p.add_argument("--output",type=pathlib.Path)
    a=p.parse_args()
    report=json.dumps(summarize(a.log.read_text(encoding="utf-8",errors="replace")),indent=2)
    if a.output:
        a.output.write_text(report+"\n",encoding="utf-8")
    else:
        print(report)

if __name__=="__main__":
    main()
