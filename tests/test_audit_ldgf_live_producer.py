import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from audit_ldgf_live_producer import audit, _load


def base(*, camera=True, stages=True, paired=True, native=False,
         valid_native=True, stop=True):
    rows = [
        "LDGF_HOST event=created device=1 generation=1 uid=1",
        "LDGF_WORLD_PHASE_CONFIG compiled=1 enabled=1 "
        "world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0",
        "LDGF_WORLD_SURFACE_CONFIG compiled=1 enabled={0} "
        "max_samples=24 interop=readonly world_render_verified=0 "
        "prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0".format(
            int(native)
        ),
    ]
    if camera:
        rows.append("LDGF_HOST event=camera device=1 generation=1 uid=71")
    if stages:
        for stage in range(1, 4):
            rows.append(
                "LDGF_WORLD_PHASE_PACKET device=1 host_generation=1 "
                "kind={0} stage={0} observation={0} "
                "world_render_verified=0 native_color=0 native_depth=0 "
                "sdk_dispatch=0".format(stage)
            )
    if paired:
        rows.extend((
            "LDGF_WORLD_PHASE_BEFORE_PRESENT device=1 host_generation=1 "
            "present_uid=107 transport_candidate=1 world_render_verified=0 "
            "depth_gpu_owned=0 sdk_dispatch=0",
            "LDGF_WORLD_PHASE_PRESENT device=1 host_generation=1 "
            "present_uid=107 transport_ordered=1 producer_authenticated=0 "
            "world_render_verified=0 native_color=0 native_depth=0 "
            "sdk_dispatch=0",
        ))
    if native:
        for stage in ("depth", "hud", "present"):
            rows.append(
                "LDGF_WORLD_SURFACE device=1 host_generation=1 "
                "stage={0} complete={1} color=1 depth={1} sampled=1 "
                "ordered=1 world_render_verified=0 prehud_verified=0 "
                "depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0".format(
                    stage, int(valid_native)
                )
            )
    rows.append(
        "LDGF_FSR_SURFACE uid=107 generation=1 color=1 depth=1 "
        "source_qualified=0 gpu_owned=0 color_pixels=0 "
        "world_depth_certified=0"
    )
    if stop:
        rows.append(
            "LDGF_WORLD_PHASE_STOP device=1 host_generation=1 "
            "cameras={0} packets={1} transport_pairs={2} rejected=0 "
            "world_render_verified=0 native_color=0 native_depth=0 "
            "sdk_dispatch=0".format(int(camera), 3 if stages else 0,
                                     int(paired))
        )
        if native:
            rows.append(
                "LDGF_WORLD_SURFACE_STOP device=1 host_generation=1 "
                "calls=3 samples=3 complete_pairs={0} invalid={1} "
                "world_render_verified=0 prehud_verified=0 "
                "depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0".format(
                    int(valid_native), 0 if valid_native else 2
                )
            )
    rows.append("LDGF_HOST event=destroy device=1 generation=1 uid=108")
    return "\n".join(rows)


class LiveProducerAudit(unittest.TestCase):
    def test_no_stage_producer_reported_without_fsr3_eligibility(self):
        report = audit(base(stages=False, paired=False))
        self.assertEqual(report["result"], "PASS", report["errors"])
        self.assertEqual(report["producer_state"], "camera_present_no_phase_producer")
        self.assertEqual(report["phase_packets"], 0)
        self.assertEqual(report["present_depth_visible"], 1)
        self.assertEqual(report["present_native_pairs_visible"], 0)
        self.assertFalse(report["fsr3_dispatch_eligible"])

    def test_no_camera_or_phase_and_disabled_config(self):
        self.assertEqual(
            audit(base(camera=False, stages=False, paired=False))["producer_state"],
            "no_camera_or_phase_messages"
        )
        raw = base(stages=False, paired=False).replace(
            "LDGF_WORLD_PHASE_CONFIG compiled=1 enabled=1",
            "LDGF_WORLD_PHASE_CONFIG compiled=1 enabled=0"
        )
        # A disabled audit cannot legitimately emit a phase Stop receipt.
        self.assertEqual(audit(raw)["producer_state"], "invalid_or_incomplete_log")
        raw = "\n".join(
            line for line in raw.splitlines()
            if not line.startswith("LDGF_WORLD_PHASE_STOP")
        )
        self.assertEqual(audit(raw)["producer_state"], "phase_audit_not_enabled")
        self.assertFalse(audit(raw)["world_render_verified"])

    def test_present_depth_without_any_camera_or_stage_producer(self):
        raw = base(camera=False, stages=False, paired=False).replace(
            "color=1 depth=1 source_qualified=0",
            "color=1 depth=1 image_pair=1 source_qualified=0"
        )
        report = audit(raw, declared_origin="synthetic")
        self.assertEqual(report["result"], "PASS", report["errors"])
        self.assertEqual(report["producer_state"], "no_camera_or_phase_messages")
        self.assertEqual(report["present_depth_visible"], 1)
        self.assertEqual(report["present_native_pairs_visible"], 1)
        self.assertEqual(report["phase_paired_presents"], 0)
        self.assertFalse(report["pre_hud_verified"])
        self.assertFalse(report["fsr3_dispatch_eligible"])

    def test_unpaired_packets_do_not_authorize_scene(self):
        report = audit(base(paired=False))
        self.assertEqual(report["result"], "PASS", report["errors"])
        self.assertEqual(report["producer_state"],
                         "phase_messages_without_native_present_pair")
        self.assertFalse(report["producer_authenticated"])

    def test_native_bound_color_depth_remains_observation_only(self):
        report = audit(base(native=True))
        self.assertEqual(report["result"], "PASS", report["errors"])
        self.assertEqual(report["native_surface_samples"], 3)
        self.assertEqual(report["native_complete_rt_ds_observations"], 3)
        self.assertEqual(report["producer_state"],
                         "bound_native_color_depth_seen_no_scene_authority")
        self.assertFalse(report["depth_pixels_verified"])
        self.assertFalse(report["pre_hud_verified"])

    def test_synthetic_or_game_reported_origin_is_not_provenance(self):
        synthetic = audit(base(native=True), declared_origin="synthetic")
        purported = audit(base(native=True), declared_origin="game-reported")
        self.assertEqual(synthetic["origin"], "synthetic")
        self.assertEqual(purported["origin"], "game-reported")
        for row in (synthetic, purported):
            self.assertFalse(row["world_render_verified"])
            self.assertFalse(row["fsr3_dispatch_eligible"])

    def test_unavailable_native_depth_not_certified(self):
        report = audit(base(native=True, valid_native=False))
        self.assertEqual(report["result"], "PASS", report["errors"])
        self.assertEqual(report["native_complete_rt_ds_observations"], 0)
        self.assertEqual(report["producer_state"],
                         "phase_claims_paired_no_native_depth_proof")

    def test_missing_stop_or_inconsistent_counter_refused(self):
        self.assertEqual(audit(base(stop=False))["result"], "FAIL")
        bad = base().replace("packets=3", "packets=2")
        self.assertEqual(audit(bad)["result"], "FAIL")
        bad = base().replace("transport_pairs=1", "transport_pairs=5")
        self.assertEqual(audit(bad)["result"], "FAIL")
        bad = base(native=True).replace("calls=3 samples=3", "calls=2 samples=3")
        self.assertEqual(audit(bad)["result"], "FAIL")

    def test_any_false_gpu_authorization_refused(self):
        raw = base(native=True)
        for token, replacement in (
            ("source_qualified=0", "source_qualified=1"),
            ("producer_authenticated=0", "producer_authenticated=1"),
            ("depth_pixels_verified=0", "depth_pixels_verified=1"),
            ("sdk_dispatch=0", "sdk_dispatch=1"),
        ):
            self.assertEqual(
                audit(raw.replace(token, replacement, 1))["result"], "FAIL",
                token
            )

    def test_reads_raw_and_zip_without_extraction(self):
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / "LDGFHost.log"
            p.write_text(base(native=True), encoding="utf-8")
            self.assertEqual(len(list(_load(p))), 1)
            archive = Path(td) / "bundle.zip"
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("logs/LDGFHost.log", base(stages=False, paired=False))
                z.writestr("unrelated.txt", "not-a-host-log")
            items = list(_load(archive))
            self.assertEqual(len(items), 1)
            self.assertEqual(audit(items[0][1])["result"], "PASS")

    def test_missing_host_log_is_fail_closed(self):
        report = audit("test")
        self.assertEqual(report["result"], "FAIL")
        self.assertEqual(report["producer_state"], "invalid_or_incomplete_log")


if __name__ == "__main__":
    unittest.main()
