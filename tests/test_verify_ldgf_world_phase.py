import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from verify_ldgf_world_phase import verify

FIXTURE = {
    "event": "host_async_dxvk_fixture_completed", "phase_claims": True,
    "observed_warmup_presents": 6, "prewarm_presents": 0,
    "idle_delay_steps": 0, "presents": 42, "total_presents": 42,
    "sdk_dispatch": False, "game": "unrun",
}


def log():
    lines = [
        "LDGF_WORLD_PHASE_CONFIG compiled=1 enabled=1 "
        "world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0"
    ]
    for frame in range(7, 13):
        kinds = [1, 2, 3] if frame != 8 else [1, 3]
        rejected = False
        for i, kind in enumerate(kinds):
            valid = frame in (7, 10, 11)
            if frame == 9:
                status = 1 if kind == 1 else 4
                stage = 1 if kind == 1 else 5
            elif frame == 8:
                status = 1 if kind == 1 else 4
                stage = 1 if kind == 1 else 5
            elif frame == 12:
                status = 4
                stage = 5
            else:
                status = kind
                stage = kind
            lines.append(
                "LDGF_WORLD_PHASE_PACKET device=1 host_generation=1 "
                "message_uid={0} producer=9 producer_generation=4 "
                "producer_frame={1} producer_sequence={2} kind={3} "
                "stage={4} observation={5} producer_authenticated=0 "
                "world_render_verified=0 native_color=0 native_depth=0 "
                "sdk_dispatch=0".format(frame * 10 + 2 + i,
                                          frame, frame * 3 + i,
                                          kind, stage, status)
            )
        if frame in (7, 10, 11):
            lines.append(
                "LDGF_WORLD_PHASE_BEFORE_PRESENT device=1 host_generation=1 "
                "present_uid={0} transport_candidate=1 world_render_verified=0 "
                "depth_gpu_owned=0 sdk_dispatch=0".format(100 + frame)
            )
            lines.append(
                "LDGF_WORLD_PHASE_PRESENT device=1 host_generation=1 "
                "present_uid={0} host_view={1} producer=9 "
                "producer_generation=4 producer_frame={1} "
                "transport_ordered=1 producer_authenticated=0 "
                "world_render_verified=0 native_color=0 native_depth=0 "
                "sdk_dispatch=0".format(100 + frame, frame)
            )
    lines.append(
        "LDGF_WORLD_PHASE_STOP device=1 host_generation=1 cameras=6 "
        "packets=17 transport_pairs=3 rejected=6 producer_authenticated=0 "
        "world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0"
    )
    return "\n".join(lines)


class WorldPhaseAudit(unittest.TestCase):
    def test_synthetic_valid_claims_are_only_transport(self):
        report = verify(log(), FIXTURE)
        self.assertEqual(report["result"], "PASS", report["errors"])
        self.assertEqual(report["transport_pairs"], 3)
        self.assertFalse(report["world_render_verified"])
        self.assertFalse(report["gpu_color_depth_owned"])

    def test_requires_true_fixture_mode(self):
        bad = dict(FIXTURE, phase_claims=False)
        self.assertEqual(verify(log(), bad)["result"], "FAIL")

    def test_refuses_bad_claimed_native_authority(self):
        raw = log().replace("native_depth=0", "native_depth=1", 1)
        self.assertEqual(verify(raw, FIXTURE)["result"], "FAIL")

    def test_refuses_missing_depth_and_present(self):
        raw = log().replace(
            "producer_frame=10 producer_sequence=30 kind=1",
            "producer_frame=10 producer_sequence=30 kind=2"
        )
        self.assertEqual(verify(raw, FIXTURE)["result"], "FAIL")
        self.assertEqual(verify("\n".join(
            line for line in log().splitlines() if "present_uid=110" not in line
        ), FIXTURE)["result"], "FAIL")

    def test_refuses_fake_world_authority(self):
        self.assertEqual(verify(log().replace("world_render_verified=0",
                                               "world_render_verified=1", 1),
                                FIXTURE)["result"], "FAIL")

    def test_requires_complete_final_accounting_even_without_gpu_authority(self):
        self.assertEqual(
            verify(log().replace("transport_pairs=3 rejected=6",
                                 "transport_pairs=4 rejected=6"), FIXTURE)["result"],
            "FAIL",
        )
        self.assertEqual(verify("\n".join(
            line for line in log().splitlines()
            if not line.startswith("LDGF_WORLD_PHASE_STOP")
        ), FIXTURE)["result"], "FAIL")

    def test_refuses_extra_or_replayed_phase(self):
        raw = log()
        first = next(line for line in raw.splitlines()
                     if "producer_frame=7 " in line)
        self.assertEqual(verify(raw + "\n" + first, FIXTURE)["result"], "FAIL")


if __name__ == "__main__":
    unittest.main()
