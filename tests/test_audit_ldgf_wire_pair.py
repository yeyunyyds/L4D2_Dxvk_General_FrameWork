import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from audit_ldgf_wire_pair import audit_pair

AUTHORITY = ("native_gpu_executed=0 world_verified=0 prehud_verified=0 "
             "depth_pixels_verified=0 sdk_dispatch=0")


def client():
    common = "LDB_D3D9_COMMAND schema=3 origin=client_publish thread=452 epoch=1"
    first = (f"{common} present_attempt=1 client_uid=314 swapchain_id=19 published=1 "
             "first=1 last=8 last_target=2 last_depth=3 first_draw=5 last_draw=6 "
             "begin=1 end=1 set_rt0=1 set_depth=1 draw=1 draw_indexed=1 "
             "clear=1 scenes=1 last_scene_draws=2 max_scene_draws=2 "
             f"last_scene_end=7 balanced=1 {AUTHORITY}")
    second = (f"{common} present_attempt=2 client_uid=809 swapchain_id=19 published=1 "
              "first=9 last=9 last_target=0 last_depth=0 first_draw=0 last_draw=0 "
              "begin=0 end=0 set_rt0=0 set_depth=0 draw=0 draw_indexed=0 "
              "clear=0 scenes=0 last_scene_draws=0 max_scene_draws=0 "
              f"last_scene_end=0 balanced=0 {AUTHORITY}")
    return first + "\n" + second


def host():
    rows = [f"LDGF_HOST_WIRE_CONFIG schema=1 compiled=1 enabled=1 max_samples=64 {AUTHORITY}",
            "LDGF_HOST event=created device=5 generation=1 uid=1"]
    for ordinal, uid in enumerate((314, 809), 1):
        rows.append(f"LDGF_HOST_WIRE_PRESENT schema=1 origin=host_dispatch "
                    f"device=5 host_generation=1 uid={uid} ordinal={ordinal} "
                    f"paired=1 backend_hr=0 {AUTHORITY}")
    rows.extend([
        f"LDGF_HOST_WIRE_STOP schema=1 device=5 host_generation=1 "
        f"observed=2 logged=2 unpaired=0 truncated=0 {AUTHORITY}",
        "LDGF_HOST event=destroy device=5 generation=1 uid=810",
    ])
    return "\n".join(rows)


class PublishedUIDJoin(unittest.TestCase):
    def test_matching_client_publish_host_dispatch_uid_values_are_not_renderer_proof(self):
        result = audit_pair(client(), host())
        self.assertEqual(result["result"], "PASS", result["errors"])
        self.assertEqual(result["client_published"], 2)
        self.assertTrue(result["uid_values_match"])
        self.assertFalse(result["same_bridge_session_authenticated"])
        self.assertFalse(result["actual_game_execution_verified"])
        self.assertFalse(result["world_render_verified"])
        self.assertFalse(result["fsr3_dispatch_eligible"])

    def test_refuse_absent_or_contradictory_transport_and_host_evidence(self):
        cases = [
            (client(), host().replace("uid=809", "uid=810", 1)),
            (client(), host().replace("uid=809 ordinal=2", "uid=314 ordinal=2")),
            (client(), host().replace("ordinal=2", "ordinal=1")),
            (client(), host().replace("paired=1", "paired=0", 1)),
            (client(), host().replace("backend_hr=0", "backend_hr=1", 1)),
            (client(), host().replace("truncated=0", "truncated=1")),
            (client(), host().replace("logged=2", "logged=1")),
            (client(), host().replace("sdk_dispatch=0", "sdk_dispatch=1", 1)),
            (client(), host().replace("enabled=1", "enabled=0")),
            (client(), host().replace("host_generation=1", "host_generation=2", 1)),
            (client(), host().replace("event=destroy", "event=unexpected")),
            (client().replace("epoch=1", "epoch=2"), host()),
            (client().replace("schema=3", "schema=2"), host()),
            (client().replace("client_uid=809", "client_uid=314"), host()),
            (client(), "\n".join(host().splitlines()[:-2])),
            (client(), ""),
            ("", host()),
        ]
        for c, h in cases:
            with self.subTest(client=c[:35], host=h[:35]):
                self.assertEqual(audit_pair(c, h)["result"], "FAIL")


if __name__ == "__main__":
    unittest.main()
