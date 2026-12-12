"""Regression: proof eligibility never equals native Submit or visible Present."""
import copy
import json
import unittest
from pathlib import Path
from eligibility import REQUIRED_CONTENT, assess

ROOT = Path(__file__).resolve().parent
CASES = [json.loads(line) for line in
         (ROOT / "current-paths.jsonl").read_text(encoding="utf-8").splitlines()
         if line.strip()]

class Tests(unittest.TestCase):
    def sample(self):
        c = copy.deepcopy(CASES[1])
        c["origin"] = "synthetic"
        c["native_ticket"] = {
            "status": "observed", "issuer": "layer", "exact_swapchain": True,
            "registration": 42, "device": 1, "swapchain_generation": 8,
            "image_index": 0, "acquire_id": 51, "native_frame": 21,
            "source_pair_serials": [4, 5]}
        c["content"] = {key: {"status": "verified",
                         "source_pair_serials": [4, 5],
                         "evidence": "synthetic-only"}
                        for key in REQUIRED_CONTENT}
        c["gpu"] = {key: True for key in (
            "copy_completed", "queue_ownership", "source_and_clone_leases")}
        c["window"] = {"source_present_returned": False,
                       "reconstructed_from_later_acquire": False,
                       "clone_ready_step": 5, "owning_window_close_step": 9,
                       "submit_step": 6}
        return c

    def test_actual_code_order_blocks_old_clone(self):
        r = assess(CASES[0])
        self.assertEqual(r["result"], "blocked")
        self.assertIn("SOURCE_PRESENT_ALREADY_RETURNED", r["blocked"])
        self.assertFalse(r["native_submit_authorized"])

    def test_historical_early_path_is_unknown(self):
        r = assess(CASES[1])
        self.assertEqual(r["result"], "unknown")
        self.assertIn("LAYER_TICKET_UNOBSERVED", r["unobserved"])

    def test_positive_fixture_never_authorizes_submit(self):
        r = assess(self.sample())
        self.assertEqual(r["result"], "hypothetical_only")
        self.assertFalse(r["native_submit_authorized"])
        self.assertFalse(r["visible_output_verified"])

    def test_late_ready_and_late_submit(self):
        for name, value in (("clone_ready_step", 9), ("submit_step", 9),
                            ("submit_step", 4)):
            c = self.sample()
            c["window"][name] = value
            self.assertIn("NO_OVERLAPPING_READY_SUBMIT_WINDOW", assess(c)["blocked"])

    def test_layer_identity_and_exact_swapchain(self):
        for key, value, code in (
            ("issuer", "host", "TICKET_NOT_AUTHORITATIVE"),
            ("exact_swapchain", False, "TICKET_NOT_AUTHORITATIVE"),
            ("source_pair_serials", [3, 5], "TICKET_SOURCE_MISMATCH"),
            ("device", 2, "TICKET_SOURCE_MISMATCH")):
            c = self.sample()
            c["native_ticket"][key] = value
            self.assertIn(code, assess(c)["blocked"])

    def test_pixel_semantics_are_bound_to_same_pair(self):
        for key in REQUIRED_CONTENT:
            c = self.sample()
            c["content"][key]["source_pair_serials"] = [3, 5]
            self.assertIn("CONTENT_IDENTITY_MISMATCH_" + key.upper(),
                          assess(c)["blocked"])
            c = self.sample()
            c["content"][key]["status"] = "unknown"
            self.assertEqual(assess(c)["result"], "unknown")

    def test_host_epoch_and_slot_alias(self):
        c = self.sample()
        c["sources"][1]["host_generation"] = 44
        self.assertIn("SOURCE_SCOPE_MISMATCH", assess(c)["blocked"])
        c = self.sample()
        c["sources"][1]["slot"] = c["sources"][0]["slot"]
        self.assertIn("SOURCE_ALIAS", assess(c)["blocked"])

    def test_later_acquire_cannot_claim_old_source(self):
        c = self.sample()
        c["window"]["reconstructed_from_later_acquire"] = True
        self.assertIn("LATER_ACQUIRE_CANNOT_BIND_OLDER_SOURCE", assess(c)["blocked"])

if __name__ == "__main__":
    unittest.main()
