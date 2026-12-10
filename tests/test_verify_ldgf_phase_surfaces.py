import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from verify_ldgf_phase_surfaces import verify

RECEIPT = {
    "event": "host_async_dxvk_fixture_completed",
    "phase_claims": True, "phase_surfaces": True,
    "observed_warmup_presents": 6, "presents": 42,
    "total_presents": 42, "sdk_dispatch": False, "game": "unrun",
}
SAFE = ("world_render_verified=0 prehud_verified=0 "
        "depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0")


def transcript():
    lines = [
        "LDGF_WORLD_PHASE_CONFIG compiled=1 enabled=1",
        "LDGF_WORLD_SURFACE_CONFIG compiled=1 enabled=1 max_samples=24 "
        "interop=readonly producer_authenticated=0 " + SAFE,
    ]
    for frame in (7, 10, 11):
        for stage, index in (("depth", 3), ("hud", 4), ("present", 0)):
            uid = 100 + frame if stage == "present" else frame * 10 + index
            same = 0 if frame == 11 and stage == "hud" else 1
            lines.append(
                "LDGF_WORLD_SURFACE device=1 host_generation=1 stage={0} "
                "uid={1} view={2} producer_frame={2} color=1 depth=1 "
                "complete=1 sampled=1 ordered={3} same_color={4} "
                "same_depth={5} same_extent={4} same_formats={4} "
                "same_layouts={4} ".format(
                    stage, uid, frame, 0 if stage == "depth" else 1,
                    0 if stage == "depth" else 1,
                    0 if stage == "depth" else same,
                ) + SAFE
            )
    lines.append(
        "LDGF_WORLD_SURFACE_STOP device=1 host_generation=1 calls=9 samples=9 "
        "complete_pairs=3 invalid=0 " + SAFE
    )
    return "\n".join(lines)


class NativePhaseProbe(unittest.TestCase):
    def test_three_full_native_image_pairs_never_gain_world_authority(self):
        result = verify(transcript(), RECEIPT)
        self.assertEqual(result["result"], "PASS", result["errors"])
        self.assertEqual(result["native_depth_hud_pairs_complete"], 3)
        self.assertEqual(result["native_stable_pairs_observed"], 2)
        self.assertTrue(result["native_depth_swap_detected"])
        self.assertFalse(result["world_render_verified"])
        self.assertFalse(result["fsr3_dispatch"])

    def test_refuse_wrong_native_device_and_stage_uid(self):
        raw = transcript()
        self.assertEqual(
            verify(raw.replace("device=1 host_generation=1 stage=depth",
                               "device=2 host_generation=1 stage=depth", 1),
                   RECEIPT)["result"], "FAIL"
        )
        self.assertEqual(
            verify(raw.replace("uid=73 view=7", "uid=72 view=7"),
                   RECEIPT)["result"], "FAIL"
        )

    def test_refuse_missing_native_depth_or_forged_gpu_authority(self):
        raw = transcript()
        self.assertEqual(
            verify(raw.replace("stage=hud uid=74 view=7", "stage=hud uid=75 view=7"),
                   RECEIPT)["result"], "FAIL"
        )
        self.assertEqual(
            verify(raw.replace("depth_pixels_verified=0",
                               "depth_pixels_verified=1", 1),
                   RECEIPT)["result"], "FAIL"
        )

    def test_refuse_switched_depth_image_falsely_reported_unchanged(self):
        raw = transcript()
        self.assertEqual(
            verify(raw.replace(
                "stage=hud uid=114 view=11 producer_frame=11 color=1 depth=1 "
                "complete=1 sampled=1 ordered=1 same_color=1 same_depth=0",
                "stage=hud uid=114 view=11 producer_frame=11 color=1 depth=1 "
                "complete=1 sampled=1 ordered=1 same_color=1 same_depth=1"
            ), RECEIPT)["result"], "FAIL"
        )

    def test_refuse_missing_final_resource_ledger_and_false_fixture(self):
        raw = transcript()
        self.assertEqual(
            verify("\n".join(x for x in raw.splitlines()
                             if not x.startswith("LDGF_WORLD_SURFACE_STOP")),
                   RECEIPT)["result"], "FAIL"
        )
        self.assertEqual(
            verify(raw, dict(RECEIPT, phase_surfaces=False))["result"], "FAIL"
        )

    def test_refuse_incomplete_depth_becoming_valid_hud_present(self):
        raw = transcript().replace(
            "stage=depth uid=73 view=7 producer_frame=7 color=1 depth=1 complete=1",
            "stage=depth uid=73 view=7 producer_frame=7 color=1 depth=0 complete=0"
        )
        self.assertEqual(verify(raw, RECEIPT)["result"], "FAIL")


if __name__ == "__main__":
    unittest.main()
