"""Audit public C15 input candidates. Python 3 standard library; run inside the repository."""
import argparse
import json
import subprocess
from pathlib import Path

PIN = "a40b19965d94473b629723bae962e2f24f0a0fce"
HDR = "research/ldb-hdr-user-capture-validation.json"
SERIES = "research/capture-series-user-validation.json"
WINDOWS = "tools/offline/c02/windows.jsonl"
FIELDS = {
    "trueWorldPhase": "authoritative world-phase receipt",
    "gameCorrectToneMap": "game tone-map output and reference",
    "verifiedPreHudBoundary": "attributed pre-HUD draw boundary",
    "uiOverlayFromSameFrame": "independent UI producer, write and safe read",
    "sceneDepthMatchesFrame": "registered scene color and depth for this pair",
    "nativeCameraCalibrated": "producer calibration for this native pair",
    "dynamicMotionCertified": "tracked model motion relative to background",
    "nativeAcquireAuthenticated": "real Layer and original open Acquire",
}


def blob(repo, path):
    return subprocess.check_output(["git", "-C", str(repo), "show", PIN + ":" + path], text=True)


def review(candidate):
    """Review declared input provenance without trusting caller-supplied proof bits."""
    result = {key: {"status": "insufficient", "reason": reason} for key, reason in FIELDS.items()}
    scope = candidate.get("frame", {})
    for key, evidence in candidate.get("evidence", {}).items():
        if key not in result:
            raise ValueError("unknown SourceProof input: " + key)
        frame = evidence.get("frame", {})
        mismatch = next((field for field in ("session","build","device","generation","epoch","serial","present_uid")
                         if field in scope and field in frame and scope[field] is not None and
                         frame[field] is not None and scope[field] != frame[field]), None)
        reason = None
        if mismatch:
            reason = "different " + mismatch
        elif key == "gameCorrectToneMap" and evidence.get("method") == "clamp-to-one" and evidence.get("hdr_max", 0) > 1:
            reason = "clamp to unity discards measured HDR range"
        elif key == "uiOverlayFromSameFrame" and evidence.get("method") in ("black-white-replay","final-minus-pre"):
            reason = "derived pixels offered as an independent UI producer"
        elif key == "dynamicMotionCertified" and evidence.get("method") in ("camera-only","zero-fallback"):
            reason = "offered vector source does not measure model motion"
        elif key == "nativeAcquireAuthenticated" and evidence.get("method") == "mock-acquire":
            reason = "fixture Acquire offered as real Layer receipt"
        if reason:
            result[key] = {"status": "conflict", "reason": reason}
        elif evidence.get("observation"):
            result[key]["observation"] = evidence["observation"]
    first = next((k for k in FIELDS if result[k]["status"] == "conflict"), next(iter(FIELDS)))
    return dict(case=candidate["case"], origin=candidate["origin"], source=candidate["source"],
                observations=candidate.get("observations", {}), inputs=result, decision="reject",
                first_reason=first + ": " + result[first]["reason"])


def cases(repo):
    report = json.loads(blob(repo, HDR))
    snapshots = {s["prefix"]: s for s in report["snapshots"]}
    scene = snapshots["0-0-0"]
    series = json.loads(blob(repo, SERIES))
    run = next(r for r in series["runs"] if r["user_action"] == "turn")
    pair = next(p for p in run["pairs"] if p["matrix_changed"] and p["valid_scene_pixels"] > 0)
    matrices = {r["frame"]: r for r in run["matrix_sources"]}
    calibrated_sample = all(matrices[i]["same_frame_target_viewport_confirmed"]
                            for i in (pair["previous_frame"], pair["current_frame"]))
    replay = next(r for r in map(json.loads, blob(repo, WINDOWS).splitlines()) if r["name"] == "legal-overlap")
    mock_acquire = replay["origin"] == "synthetic" and any(e[0] == "acquire" for e in replay["events"])

    def record(name, origin, source, observations, evidence=None, frame=None):
        return review(dict(case=name, origin=origin, source=source, observations=observations,
                           evidence=evidence or {}, frame=frame or {}))

    facts = {"snapshot": scene["prefix"], "HDR_max": scene["hdr_rgb_max"],
             "depth_format": scene["depth_format"], "depth_range": [scene["depth_min"], scene["depth_max"]],
             "world_boundary_limit": report["visual_observation"]}
    yield record("hdr-scene", "published capture summary", HDR, facts)
    yield record("hdr-clamp", "synthetic negative claim on capture", HDR, facts,
                 {"gameCorrectToneMap": {"method": "clamp-to-one", "hdr_max": scene["hdr_rgb_max"]}})
    frame = pair["current_frame"]
    previous = pair["previous_frame"]
    motion = {"run": run["user_action"], "source_frames": [previous, frame],
              "matching_viewports": calibrated_sample, "camera_method": series["camera_mapping"],
              "valid_scene_pixels": pair["valid_scene_pixels"], "motion_p95_pixels": pair["motion_p95_pixels"]}
    yield record("camera-series", "published capture summary", SERIES, motion)
    yield record("camera-as-model", "synthetic negative claim on capture", SERIES, motion,
                 {"dynamicMotionCertified": {"method": "camera-only"}})
    yield record("stale-depth", "synthetic negative claim on capture", SERIES,
                 {"same_run": run["user_action"], "offered_depth": matrices[previous]["snapshot_prefix"],
                  "requested_frame": frame, "offered_frame": previous},
                 {"sceneDepthMatchesFrame": {"frame": {"serial": previous}}}, {"serial": frame})
    for method in ("black-white-replay", "final-minus-pre"):
        yield record(method, "synthetic negative claim", HDR,
                     {"claimed_ui_source": method, "independent_ui_reference": None},
                     {"uiOverlayFromSameFrame": {"method": method}})
    yield record("mock-as-native", "public synthetic window with negative claim", WINDOWS,
                 {"fixture": replay["name"], "origin": replay["origin"]},
                 {"nativeAcquireAuthenticated": {"method": "mock-acquire" if mock_acquire else "unknown"}})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--check", action="store_true", help="compare decisions with checked-in expectations")
    parser.add_argument("--input", type=Path, help="review normalized JSONL candidate records")
    args = parser.parse_args()
    if args.input and args.check:
        parser.error("--check applies to the pinned corpus")
    if args.input:
        with args.input.open(encoding="utf-8") as source:
            rows = [review(json.loads(line)) for line in source if line.strip()]
    else:
        rows = list(cases(args.repo))
    if args.check:
        expected = json.loads((Path(__file__).with_name("expected.json")).read_text())
        actual = {r["case"]: [k for k, v in r["inputs"].items() if v["status"] == "conflict"] for r in rows}
        if actual != expected or any(r["decision"] != "reject" for r in rows):
            raise SystemExit("C15 rejection results differ from expected.json")
    for row in rows:
        print(json.dumps(row, ensure_ascii=False))


if __name__ == "__main__":
    main()
