import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from compare_ldgf_async_prewarm import compare
from summarize_ldgf_async_abba import ORDER
from test_analyze_ldgf_async_color import complete_log


def fixtures():
    return {
        name: complete_log(dropped_at=-1, fast_marker=name.startswith("fast"))
        for name in ORDER
    }


class PrewarmComparator(unittest.TestCase):
    def test_identical_traces_are_valid_without_claiming_causation(self):
        rows = fixtures()
        result = compare(rows, rows.copy())
        self.assertEqual(result["result"], "PASS")
        self.assertEqual(result["host_observations_per_run"], 24)
        self.assertEqual(result["warm_prewarm_presents"], 6)
        self.assertEqual(result["runs"]["marker-a"]["cold_frame2_us"], 3)
        self.assertEqual(result["runs"]["fast-b"]["warm_frame2_us"], 3)
        self.assertEqual(result["runs"]["marker-a"]["cold_worst"]["other_owners"], 1)
        self.assertEqual(result["game"], "unrun")
        self.assertFalse(result["fsr3_dispatch"])
        self.assertIn("unknown", result["causality"])

    def test_idle_only_control_comparison(self):
        cold, warm, idle = fixtures(), fixtures(), fixtures()
        result = compare(cold, warm, idle)
        self.assertEqual(result["result"], "PASS")
        self.assertEqual(result["idle_delay_steps"], 6)
        self.assertEqual(result["runs"]["marker-a"]["idle_frame2_us"], 3)
        self.assertTrue(result["runs"]["marker-a"]["idle_owners_retired"])
        self.assertEqual(result["frame2_medians"]["fast"]["idle_frame2_us"], 3)
        self.assertFalse(result["fsr3_dispatch"])

    def test_idle_only_mismatch_refused(self):
        cold, warm, idle = fixtures(), fixtures(), fixtures()
        idle["fast-b"] = complete_log(dropped_at=-1, fast_marker=False)
        with self.assertRaises(ValueError):
            compare(cold, warm, idle)

    def test_observed_six_real_presents_preserve_24_source_leases(self):
        cold, warm, idle = fixtures(), fixtures(), fixtures()
        natural = {
            name: complete_log(dropped_at=-1, fast_marker=name.startswith("fast"),
                               observed_warmup=True)
            for name in ORDER
        }
        result = compare(cold, warm, idle, natural)
        self.assertEqual(result["result"], "PASS")
        self.assertEqual(result["observed_host_presents"], 42)
        self.assertEqual(result["observed_unborrowed_presents"], 6)
        self.assertEqual(result["frame2_medians"]["fast"]["observed_frame2_us"], 3)
        self.assertTrue(result["runs"]["marker-a"]["observed_owners_retired"])
        self.assertFalse(result["fsr3_dispatch"])
        natural["marker-a"] = natural["marker-a"].replace(
            "observed_warmup=6", "observed_warmup=0"
        )
        with self.assertRaises(ValueError):
            compare(cold, warm, idle, natural)

    def test_mismatched_mode_refused(self):
        cold, warm = fixtures(), fixtures()
        warm["fast-a"] = complete_log(dropped_at=-1, fast_marker=False)
        with self.assertRaises(ValueError):
            compare(cold, warm)

    def test_missing_warm_or_cold_run_refused(self):
        cold, warm = fixtures(), fixtures()
        del warm["marker-b"]
        with self.assertRaises(ValueError):
            compare(cold, warm)

    def test_invalid_gpu_owner_accounting_refused(self):
        cold, warm = fixtures(), fixtures()
        warm["marker-a"] = warm["marker-a"].replace(
            "outstanding=0 marker_retire=", "outstanding=1 marker_retire="
        )
        with self.assertRaises(ValueError):
            compare(cold, warm)


if __name__ == "__main__":
    unittest.main()
