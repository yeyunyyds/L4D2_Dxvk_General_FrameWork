"""Select research CI modules from changed paths. Unknown relevant paths fail
open to full regression. No untrusted source is executed by this script."""
import argparse
import fnmatch
import pathlib
import subprocess

MODULES=("native","host","observer","replay","benchmark","interval","core","geometry","game","audit","resident")
RULES={
 "native":("integration/semantic/*","integration/host_extension/*","tests/semantic_*_cases.cpp","tools/studio_observer/*","scripts/native_model_pe_attest.py","tests/test_native_model_pe_attest.py","scripts/semantic_handle_cohort.py","tests/test_semantic_handle_cohort.py","scripts/semantic_pixel_gate.py","tests/test_semantic_pixel_gate.py","scripts/semantic_projected_bone_triage.py","tests/test_semantic_projected_bone_triage.py","scripts/semantic_surface_vertex_probe.py","tests/test_semantic_surface_vertex_probe.py","scripts/semantic_schema15_vertex_replay.py","tests/test_semantic_schema15_vertex_replay.py","tools/ldgf_fsr_trial_gate.h","tools/ldgf_fsr_trial_api.h","tests/semantic_fsr_trial_gate_cases.cpp","tests/semantic_fsr_host_receipt_cases.cpp","tests/semantic_fsr_surface_identity_cases.cpp","tests/semantic_fsr_gpu_pair_cases.cpp","tools/fsr_backend.cpp","scripts/build_fsr_backend.py"),
 "host":("tools/host_extension/*","integration/host_extension/*","integration/semantic/geometry_cache.h","integration/semantic/semantic_motion.h","shaders/semantic_camera_core.comp","scripts/prepare_host_depth.py","scripts/analyze_ldgf_async_color.py","scripts/verify_host_async_dxvk.py","scripts/summarize_ldgf_async_abba.py","scripts/compare_ldgf_async_prewarm.py","tests/test_analyze_ldgf_async_color.py","tests/test_summarize_ldgf_async_abba.py","tests/test_compare_ldgf_async_prewarm.py","tests/semantic_fsr_observed_warmup_cases.cpp","tests/semantic_fsr_world_phase_audit_cases.cpp","tests/semantic_fsr_phase_surface_cases.cpp","scripts/verify_ldgf_world_phase.py","scripts/verify_ldgf_phase_surfaces.py","tests/test_verify_ldgf_world_phase.py","tests/test_verify_ldgf_phase_surfaces.py","scripts/audit_ldgf_live_producer.py","tests/test_audit_ldgf_live_producer.py","scripts/audit_ldgf_bridge_command_trace.py","tests/test_audit_ldgf_bridge_command_trace.py","scripts/audit_ldgf_wire_pair.py","tests/test_audit_ldgf_wire_pair.py","scripts/verify_ldgf_host_wire.py","tests/test_verify_ldgf_host_wire.py"),
 "observer":("tools/studio_observer/*","integration/host_extension/*","scripts/semantic_native_scene.py"),
 "replay":("tools/semantic_motion_smoke.cpp","tools/semantic_vulkan_fixture.h","tools/semantic_motion_replay/CMakeLists.txt","tools/semantic_motion_replay/vulkan-1.def","tools/semantic_motion_replay/README.txt","scripts/semantic_motion_replay.py","scripts/semantic_geometry_probe.py","tests/semantic_replay_fixture.py","integration/semantic/geometry_cache.h","integration/semantic/semantic_motion.h","shaders/semantic_motion.vert","shaders/semantic_motion.frag"),
 "benchmark":("tools/semantic_depth_ablation.cpp","tools/semantic_vulkan_fixture.h","tools/semantic_motion_replay/CMakeLists.txt","tools/semantic_motion_replay/vulkan-1.def","tools/semantic_motion_replay/Run-depth-benchmark.cmd","tools/semantic_motion_replay/DEPTH-BENCHMARK.txt","scripts/prepare_semantic_depth_ablation.py","shaders/host_depth_probe.comp"),
 "interval":("shaders/semantic_interval_mask.comp","tools/semantic_interval_smoke.cpp","tools/semantic_vulkan_fixture.h","integration/semantic/semantic_interval.h","integration/semantic/semantic_protection.h","integration/semantic/frame_coordinator.h","integration/semantic/semantic_camera.h"),
 "core":("tools/host_extension/fsr_async_fences.h","tests/semantic_fsr_async_fence_cases.cpp","tools/host_extension/fsr_source_pin.h","tests/semantic_fsr_source_pin_cases.cpp","tools/host_extension/fsr_source_return_gate.h","tests/semantic_fsr_source_return_cases.cpp","tools/fsr_async_ring_vulkan_smoke.cpp","tools/fsr_source_borrow_vulkan_smoke.cpp","tools/host_extension/fsr_retire_policy.h","tests/semantic_fsr_retire_policy_cases.cpp","tests/semantic_fsr_nonblocking_gpu_policy.py","tools/host_extension/fsr_present_cadence.h","tests/semantic_fsr_present_cadence_cases.cpp","tools/fsr_empty_queue_vulkan_smoke.cpp","tools/host_extension/fsr_sdk_input_lease.h","tests/semantic_fsr_sdk_input_lease_cases.cpp","tools/host_extension/fsr_submit_lifecycle.h","tests/semantic_fsr_submit_lifecycle_cases.cpp","tools/host_extension/fsr_near_contract.h","tests/semantic_fsr_near_contract_cases.cpp","tests/semantic_fsr_near_wire_cases.cpp","shaders/fsr_overlay_candidate.comp","tools/fsr_overlay_candidate_smoke.cpp","tools/ldgf_fsr_trial_resources.h","tests/semantic_fsr_resource_contract_cases.cpp","shaders/fsr_camera_inputs.comp","tools/fsr_camera_inputs_smoke.cpp","shaders/semantic_camera_core.comp","shaders/semantic_camera_snapshot.comp","tools/semantic_camera_core_smoke.cpp","tools/semantic_camera_snapshot_smoke.cpp","tools/semantic_vulkan_fixture.h"),
 "geometry":("scripts/semantic_geometry_probe.py","tests/test_semantic_geometry_probe.py","tests/test_live_model_refresh.py","tools/host_extension/prepare_live_models.py","tools/host_extension/refresh_live_models.py"),
 "game":("scripts/semantic_game_probe.py","scripts/run_semantic_game_probe.ps1","scripts/rt_game_probe.py","tests/test_semantic_game_probe.py","tests/test_rt_game_probe.py"),
 "audit":("scripts/semantic_hud_capture_audit.py","tests/test_semantic_hud_capture_audit.py"),
 "resident":("tests/frame_generation_scene.h","scripts/build_frame_generation_fixture.py","scripts/verify_resident_runtime_fixture.py","tools/dxvk_async_borrow_probe.cpp","scripts/verify_dxvk_async_borrow.py","tests/test_verify_resident_runtime_fixture.py","integration/ldb/semantic_scene_capture.h","shaders/frame_generate.comp","tools/frame_generate_spirv.h","tools/semantic_generate_specialization.h","tools/semantic_generate_parity.cpp","tools/resident_frame_generator.h","integration/ldb/frame_generation.h","tests/semantic_resident_compile.cpp","shaders/semantic_camera_snapshot.comp","integration/ldb/frame_math.h","integration/ldb/camera_state.h","tools/dxvk_capture_shared.h","scripts/embed_spirv.py"),
}
CONTROL={".github/workflows/source-semantic-fg.yml","scripts/route_semantic_ci.py","tests/test_route_semantic_ci.py"}
def select(paths,full=False):
    if full:return set(MODULES)
    result=set()
    for path in paths:
        if path in CONTROL:continue
        hits={name for name,patterns in RULES.items() if any(fnmatch.fnmatchcase(path,p) for p in patterns)}
        # Docs and archived reports cannot affect binaries. Unclassified code
        # (including transitive dependencies) takes the conservative full route.
        if not hits and not path.startswith(("docs/","research/")):
            return set(MODULES)
        # A shared semantic header can change any consumer's ABI/behavior.
        if path.startswith("integration/semantic/") and pathlib.PurePosixPath(path).suffix in (".h",".hpp") and path not in ("integration/semantic/semantic_interval.h","integration/semantic/semantic_protection.h","integration/semantic/geometry_submission.h","integration/semantic/native_model_identity.h"):
            hits.update(("native","host","observer","replay","interval"))
        result.update(hits)
    if not result and any(p in CONTROL for p in paths):return set(MODULES)
    return result
def main():
    p=argparse.ArgumentParser()
    p.add_argument("--before",default="")
    p.add_argument("--after",default="")
    p.add_argument("--full",action="store_true")
    p.add_argument("--output",type=pathlib.Path,required=True)
    a=p.parse_args()
    full=a.full;paths=[]
    if not full:
        try:
            if len(a.before)!=40 or len(a.after)!=40 or set(a.before)=={"0"}:raise ValueError("missing base")
            # Checkout normally contains only the latest commit; fetch previous
            # exact commit when necessary, including multi-commit pushes.
            if subprocess.run(["git","cat-file","-e",a.before+"^{commit}"],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode:
                subprocess.run(["git","fetch","--no-tags","--depth=1","origin",a.before],check=True)
            raw=subprocess.check_output(["git","diff","--name-only","--no-renames","-z",a.before,a.after])
            paths=[x.decode("utf-8","surrogateescape") for x in raw.split(b"\0") if x]
        except (ValueError,OSError,subprocess.CalledProcessError):full=True
    chosen=select(paths,full)
    with a.output.open("a",encoding="utf-8") as f:
        for name in MODULES:f.write(f"{name}={'true' if name in chosen else 'false'}\n")
    print("CI modules:",", ".join(sorted(chosen)) or "none")
if __name__=="__main__":main()
