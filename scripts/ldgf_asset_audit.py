"""One-command offline LDGF Studio-to-asset audit (no injection, no GPU).

Requires a local, authorized game installation for complete model bytes.
Outputs only derived JSON and (optionally) locally retained mesh cache;
never copies or uploads MDL/VVD/VTX assets.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path

from analyze_ldgf_handoff import summarize
from semantic_geometry_probe import read_log, run_assets
from semantic_studio_asset_join import analyze, fields, model_name

MAX_LOG = 128 * 1024 * 1024

def host_model_hints(host_log):
    """Only scan eligible, bounded Type6 identities; no inferred paths."""
    hints = set()
    invalid = 0
    for line in host_log.splitlines():
        if "LDGF_STUDIO_DRAW " not in line:
            continue
        kv = fields(line)
        name = model_name(kv.get("model_hex", ""))
        try:
            ck = int(kv["checksum"], 16)
            if ck <= 0 or ck > 0xffffffff:
                raise ValueError("checksum")
        except (KeyError, ValueError):
            invalid += 1
            continue
        if name is None:
            invalid += 1
            continue
        hints.add((name, ck))
    return hints, invalid

def audit(game, host_log, observer_log, cache_dir=None):
    """Return reports; source scan remains offline candidate evidence only."""
    game = Path(game)
    if not game.is_dir():
        raise ValueError("Missing local game directory: " + str(game))
    assets, samples = read_log(Path(observer_log), evidence := {})
    host_hints, invalid_hints = host_model_hints(host_log)
    wanted = {key: count for key, count in assets.items() if key in host_hints}
    probe = {
        "schema": 1,
        "log_evidence": evidence,
        "scope": "offline MDL/VVD/VTX candidate file scan (no live model provenance)",
        "summary": {},
        "scan_errors": [],
        "models": []
    }
    if wanted:
        probe = run_assets(game, wanted, samples, evidence, cache_dir)
    joined = analyze(host_log, probe)
    host_summary = summarize(host_log)
    model_counts = collections.Counter(x["status"] for x in probe["models"])
    v53_walks = collections.Counter()
    v53_failure_reasons = collections.Counter()
    v53_model_diagnostics = []
    runtime_resource_by_key = {
        (row["name"],row["checksum"]):row
        for row in evidence.get("runtime_resource_headers", [])}
    for item in probe["models"]:
        for attempt in item.get("attempts", []):
            evidence53=attempt.get("v53_legacy_layout_probe")
            if not evidence53:
                continue
            state=evidence53.get("legacy_layout_walk","unknown")
            reason=evidence53.get("reason","not recorded")
            v53_walks[state]+=1
            if state!="passed":
                v53_failure_reasons[reason]+=1
            hdr=attempt.get("header_probe",{})
            runtime=runtime_resource_by_key.get((item["name"],item["checksum"]), {})
            runtime_versions=runtime.get("mdl_versions",[])
            versionless_hash=hdr.get("mdl_versionless_first240_sha256")
            version_bonesless_hash=hdr.get("mdl_version_and_bonesless_first240_sha256")
            runtime_versionless_hashes=runtime.get("versionless_header_sha256",[])
            runtime_bonesless_hashes=runtime.get(
                "version_and_bone_countless_header_sha256",[])
            # None means no comparable bounded prefix was available.
            same_except_version = (versionless_hash in runtime_versionless_hashes
                if versionless_hash and runtime_versionless_hashes else None)
            same_except_version_and_bones = (
                version_bonesless_hash in runtime_bonesless_hashes
                if version_bonesless_hash and runtime_bonesless_hashes else None)
            v53_model_diagnostics.append({
                "model":item["name"],
                "asset_name":attempt.get("asset_name"),
                "source":attempt.get("source"),
                "mdl_version":hdr.get("mdl_version"),
                "vvd_version":hdr.get("vvd_version_hint"),
                "vtx_version":hdr.get("vtx_version_hint"),
                "observed_bones":item.get("observed_bones"),
                "header_bones_hint":hdr.get("mdl_bones_header_hint"),
                "runtime_header_versions":runtime_versions,
                "runtime_header_bones":runtime.get("bone_counts",[]),
                "runtime_resource_rows":runtime.get("resource_rows",0),
                "disk_runtime_version_disagreement":bool(
                    runtime_versions and hdr.get("mdl_version") not in runtime_versions),
                "first240_equal_except_version":same_except_version,
                "first240_equal_except_version_and_bones":same_except_version_and_bones,
                "first240_comparison_entire_asset_verified":False,
                "legacy_layout_without_bone_agreement":evidence53.get(
                    "legacy_layout_without_bone_agreement","not_recorded"),
                "legacy_header_bones_hint":evidence53.get("legacy_header_bones_hint"),
                "nearby_observed_bones_offset_hints":evidence53.get(
                    "nearby_observed_bones_offset_hints",[]),
                "layout_rejection_reason":evidence53.get("layout_rejection_reason"),
                "legacy_layout_walk":state,
                "reason":reason,
                "geometry_eligible":False,
            })
    v53_model_diagnostics.sort(key=lambda row: (
        row["model"], row["source"] or "", row["asset_name"] or ""))
    unsupported_versions = collections.Counter()
    for item in probe["models"]:
        for attempt in item.get("attempts", []):
            hdr = attempt.get("header_probe", {})
            version = hdr.get("mdl_version")
            if attempt.get("error") == "unsupported MDL version" and version is not None:
                unsupported_versions[str(version)] += 1
    summary = {
        "schema": "ldgf-offline-full-asset-audit-v1",
        "host_draw_model_hints": len(host_hints),
        "invalid_or_missing_type6_model_hints": invalid_hints,
        "observer_model_keys": len(assets),
        "host_keys_missing_observer_resources": len(host_hints - set(assets)),
        "observer_keys_unseen_in_host": len(set(assets) - host_hints),
        "models_attempted": len(wanted),
        "file_model_status": dict(sorted(model_counts.items())),
        "unsupported_mdl_version_attempts": dict(sorted(unsupported_versions.items())),
        "v53_legacy_layout_diagnostic_walks": dict(sorted(v53_walks.items())),
        "v53_rejected_reasons": dict(sorted(v53_failure_reasons.items())),
        "v53_model_diagnostics": v53_model_diagnostics,
        "v53_disk_runtime_version_disagreements": sum(
            bool(row["disk_runtime_version_disagreement"]) for row in v53_model_diagnostics),
        "v53_first240_only_version_diff_count":sum(
            row["first240_equal_except_version"] is True for row in v53_model_diagnostics),
        "v53_first240_only_version_and_bones_diff_count":sum(
            row["first240_equal_except_version_and_bones"] is True
            for row in v53_model_diagnostics),
        "observer_resource_header_models":len(runtime_resource_by_key),
        "v53_geometry_admitted": False,
        "source_scan_errors": len(probe.get("scan_errors", [])),
        "studio_draw_pose_matched": joined["counters"].get("matched_draw_pose", 0),
        "unique_candidate_draw_observations": joined["counters"].get("unique_offline_asset_candidate", 0),
        "unique_candidate_models": len(joined["candidate_models"]),
        "local_asset_candidate_only": True,
        "loaded_game_asset_revision_verified": False,
        "native_main_world_pass_verified": False,
        "native_present_verified": False,
        "depth_visibility_verified": False,
        "gpu_motion_verified": False,
        "fsr3_dispatch_verified": False
    }
    return {"summary": summary, "host": host_summary,
            "geometry": probe, "join": joined}

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--game", required=True, type=Path,
                    help="L4D2 installation root (models/VPKs are read locally)")
    ap.add_argument("--host-log", required=True, type=Path)
    ap.add_argument("--observer-log", required=True, type=Path,
                    help="Studio Observer .log OR a zip containing exactly one .log")
    ap.add_argument("--out-dir", required=True, type=Path,
                    help="New or empty output folder; never modifies the game")
    ap.add_argument("--cache-dir", type=Path,
                    help="Opt-in derived local LDG1 mesh cache (never upload game assets)")
    args = ap.parse_args()
    if not args.host_log.is_file() or args.host_log.stat().st_size > MAX_LOG:
        ap.error("Host log missing or exceeds size cap")
    if not args.observer_log.is_file() or args.observer_log.stat().st_size > MAX_LOG:
        ap.error("Observer log missing or exceeds size cap")
    if args.out_dir.exists() and any(args.out_dir.iterdir()):
        ap.error("Output folder is non-empty; refusing to overwrite prior evidence")
    if args.cache_dir and (args.cache_dir.resolve() == args.out_dir.resolve()):
        ap.error("Keep optional local asset cache separate from JSON report")
    text = args.host_log.read_text(encoding="utf-8", errors="replace")
    report = audit(args.game, text, args.observer_log, args.cache_dir)
    args.out_dir.mkdir(parents=True, exist_ok=True)
    paths = {"summary": "audit-summary.json",
             "host": "host-handoff.json",
             "geometry": "geometry-evidence.json",
             "join": "studio-asset-join.json"}
    for key, filename in paths.items():
        (args.out_dir / filename).write_text(
            json.dumps(report[key], ensure_ascii=False, indent=2) + "\n",
            encoding="utf-8")
    print(json.dumps(report["summary"], ensure_ascii=False, indent=2))
    print("Diagnostic reports:", args.out_dir)
    print("Only offline candidate evidence. Never assert live loaded-byte identity or enable FSR3.")

if __name__ == "__main__":
    main()
