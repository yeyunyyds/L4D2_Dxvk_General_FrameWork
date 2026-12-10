import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from audit_ldgf_bridge_command_trace import audit

HEAD = ("LDB_D3D9_COMMAND schema=2 origin=client_attempt "
        "thread=452 epoch={epoch} present_attempt={present} "
        "first={first} last={last} last_target={target} last_depth={depth} "
        "first_draw={first_draw} last_draw={last_draw} "
        "begin={begin} end={end} set_rt0={rt0} set_depth={depc} "
        "draw={draw} draw_indexed={indexed} clear={clear} "
        "scenes={scenes} last_scene_draws={last_scene_draws} "
        "max_scene_draws={max_scene_draws} last_scene_end={last_scene_end} "
        "balanced={balanced} "
        "native_gpu_executed=0 world_verified=0 prehud_verified=0 "
        "depth_pixels_verified=0 sdk_dispatch=0")


def sample():
    return "\n".join([
        HEAD.format(epoch=1, present=1, first=1, last=8,
                    target=2, depth=3, first_draw=5, last_draw=6,
                    begin=1, end=1, rt0=1, depc=1, draw=1,
                    indexed=1, clear=1, balanced=1, scenes=1, last_scene_draws=2,
                    max_scene_draws=2, last_scene_end=7),
        HEAD.format(epoch=1, present=2, first=9, last=9,
                    target=0, depth=0, first_draw=0, last_draw=0,
                    begin=0, end=0, rt0=0, depc=0, draw=0,
                    indexed=0, clear=0, balanced=0, scenes=0, last_scene_draws=0,
                    max_scene_draws=0, last_scene_end=0),
        HEAD.format(epoch=2, present=3, first=11, last=12,
                    target=0, depth=0, first_draw=11, last_draw=11,
                    begin=0, end=0, rt0=0, depc=0, draw=1,
                    indexed=0, clear=0, balanced=0, scenes=0, last_scene_draws=0,
                    max_scene_draws=0, last_scene_end=0),
    ])


class BridgeClientTrace(unittest.TestCase):
    def test_actual_api_attempts_but_never_a_game_or_gpu_source(self):
        r = audit(sample())
        self.assertEqual(r["result"], "PASS", r["errors"])
        self.assertEqual(r["producer_threads"], 1)
        self.assertEqual(r["wire_schema"], 2)
        self.assertEqual(r["completed_scene_attempts"], 1)
        self.assertEqual(r["present_intervals_with_scene_evidence"], 1)
        self.assertEqual(r["peak_completed_scene_draws"], 2)
        self.assertEqual(r["present_attempts"], 3)
        self.assertEqual(r["draw_attempts"], 2)
        self.assertEqual(r["draw_indexed_attempts"], 1)
        self.assertEqual(r["rt0_binds"], 1)
        self.assertEqual(r["depth_binds"], 1)
        self.assertFalse(r["cross_process_uid_paired"])
        self.assertFalse(r["native_gpu_executed"])
        self.assertFalse(r["world_render_verified"])
        self.assertFalse(r["pre_hud_verified"])
        self.assertFalse(r["fsr3_dispatch_eligible"])

    def test_refuse_attempt_to_promote_sdk_or_world_authority(self):
        for token, changed in [
            ("world_verified=0", "world_verified=1"),
            ("prehud_verified=0", "prehud_verified=1"),
            ("depth_pixels_verified=0", "depth_pixels_verified=1"),
            ("native_gpu_executed=0", "native_gpu_executed=1"),
            ("sdk_dispatch=0", "sdk_dispatch=1"),
        ]:
            self.assertEqual(
                audit(sample().replace(token, changed, 1))["result"],
                "FAIL", token)

    def test_refuse_missing_or_forged_present_sequence(self):
        s = sample()
        self.assertEqual(audit(s.replace("present_attempt=2", "present_attempt=3"))["result"], "FAIL")
        self.assertEqual(audit(s.replace("first=9 last=9", "first=7 last=9"))["result"], "FAIL")
        self.assertEqual(audit(s.replace("epoch=2 present_attempt=3", "epoch=0 present_attempt=3"))["result"], "FAIL")

    def test_refuse_missing_draw_or_depth_binding_ordinal(self):
        s = sample()
        self.assertEqual(audit(s.replace("set_depth=1", "set_depth=0", 1))["result"], "FAIL")
        self.assertEqual(audit(s.replace("first_draw=5", "first_draw=50", 1))["result"], "FAIL")
        self.assertEqual(audit(s.replace("draw_indexed=1", "draw_indexed=0", 1))["result"], "FAIL")

    def test_multiple_resets_can_advance_epoch_without_present(self):
        raw = sample().replace(
            "epoch=2 present_attempt=3 first=11 last=12",
            "epoch=4 present_attempt=3 first=13 last=14"
        ).replace("first_draw=11 last_draw=11",
                  "first_draw=13 last_draw=13")
        r = audit(raw)
        self.assertEqual(r["result"], "PASS", r["errors"])
        incomplete = raw.replace("first=13 last=14", "first=11 last=12").replace(
            "first_draw=13 last_draw=13", "first_draw=11 last_draw=11"
        )
        self.assertEqual(audit(incomplete)["result"], "FAIL")

    def test_completed_scene_cycle_observation_does_not_establish_world_boundary(self):
        raw = HEAD.format(epoch=1, present=1, first=1, last=8,
                          target=0, depth=0, first_draw=2, last_draw=6,
                          begin=2, end=2, rt0=0, depc=0, draw=2,
                          indexed=1, clear=0, balanced=1, scenes=2,
                          last_scene_draws=2, max_scene_draws=2,
                          last_scene_end=7)
        result = audit(raw)
        self.assertEqual(result["result"], "PASS", result["errors"])
        self.assertEqual(result["multi_scene_present_intervals"], 1)
        self.assertEqual(result["completed_scene_attempts"], 2)
        self.assertFalse(result["pre_hud_verified"])
        self.assertFalse(result["fsr3_dispatch_eligible"])
        for before, after in [
            ("scenes=2", "scenes=3"),
            ("last_scene_draws=2", "last_scene_draws=4"),
            ("last_scene_end=7", "last_scene_end=8"),
            ("max_scene_draws=2", "max_scene_draws=4"),
        ]:
            self.assertEqual(audit(raw.replace(before, after))["result"], "FAIL")

    def test_legacy_schema_is_explicitly_unknown_not_zero_completed_scenes(self):
        raw = sample().replace("schema=2", "schema=1")
        import re
        raw = re.sub(r" scenes=\d+ last_scene_draws=\d+ max_scene_draws=\d+ last_scene_end=\d+", "", raw)
        result = audit(raw)
        self.assertEqual(result["result"], "PASS", result["errors"])
        self.assertEqual(result["wire_schema"], 1)
        self.assertEqual(result["legacy_scene_evidence_unknown_intervals"], 3)
        self.assertEqual(audit(sample().replace("schema=2", "schema=1"))["result"], "FAIL")
        self.assertEqual(audit(sample() + "\n" + raw)["result"], "FAIL")

    def test_schema3_records_include_real_publish_uid_but_never_gpu_proof(self):
        lines = sample().splitlines()[:2]
        uids = (314, 809)
        published = []
        for line, uid in zip(lines, uids):
            published.append(line.replace("schema=2 origin=client_attempt",
                     "schema=3 origin=client_publish").replace(
                     "present_attempt=", "client_uid=%u swapchain_id=19 published=1 present_attempt=" % uid, 1))
        r = audit("\n".join(published))
        self.assertEqual(r["result"], "PASS", r["errors"])
        self.assertEqual(r["wire_schema"], 3)
        self.assertEqual(r["wire_published_present_attempts"], 2)
        self.assertFalse(r["cross_process_uid_paired"])
        self.assertFalse(r["world_render_verified"])
        self.assertEqual(audit("\n".join(published).replace(
            "client_uid=809", "client_uid=314"))["result"], "FAIL")
        self.assertEqual(audit("\n".join(published).replace(
            "published=1", "published=0", 1))["result"], "FAIL")
        self.assertEqual(audit(sample().replace(
            "origin=client_attempt", "origin=client_publish"))["result"], "FAIL")

    def test_silence_does_not_mean_producer_available(self):
        r = audit("")
        self.assertEqual(r["result"], "FAIL")
        self.assertEqual(r["present_attempts"], 0)
        self.assertFalse(r["fsr3_dispatch_eligible"])

    def test_per_thread_present_domains_do_not_merge(self):
        a = sample().splitlines()[0]
        b = a.replace("thread=452", "thread=321")
        r = audit(a + "\n" + b)
        self.assertEqual(r["result"], "PASS", r["errors"])
        self.assertEqual(r["producer_threads"], 2)
        self.assertFalse(r["cross_process_uid_paired"])


if __name__ == "__main__":
    unittest.main()
