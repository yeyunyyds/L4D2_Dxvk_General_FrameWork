import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from summarize_ldgf_async_abba import ORDER, summarize
from test_analyze_ldgf_async_color import complete_log


def fixtures():
    return {
        name: complete_log(dropped_at=-1, fast_marker=name.startswith("fast"))
        for name in ORDER
    }


class AbbaSummary(unittest.TestCase):
    def test_four_successful_real_host_style_traces(self):
        report = summarize(fixtures())
        self.assertEqual(report["result"], "PASS")
        self.assertEqual(list(report["traces"]), list(ORDER))
        self.assertEqual(report["median_of_two"]["marker"]["dxvk_busy_query_us"], 190)
        self.assertEqual(report["median_of_two"]["fast"]["dxvk_busy_query_us"], 0)
        self.assertEqual(report["captured_each"], 24)
        self.assertFalse(report["fsr3_dispatch"])
        for name in ORDER:
            self.assertEqual(report["traces"][name]["worst_lock_present"]["latency_us"], 7)
            self.assertEqual(report["traces"][name]["worst_lock_present"]["frame"], 24)
            self.assertFalse(report["traces"][name]["worst_lock_present"]["is_first_capture"])
            self.assertEqual(report["traces"][name]["slow_locks"], [])

    def test_absent_run_is_refused(self):
        data = fixtures()
        del data["fast-b"]
        with self.assertRaises(ValueError):
            summarize(data)

    def test_wrong_mode_is_refused(self):
        data = fixtures()
        data["fast-b"] = complete_log(dropped_at=-1, fast_marker=False)
        with self.assertRaises(ValueError):
            summarize(data)

    def test_invalid_resource_retirement_is_refused(self):
        data = fixtures()
        data["marker-b"] = data["marker-b"].replace(
            "outstanding=0 marker_retire=", "outstanding=1 marker_retire="
        )
        with self.assertRaises(ValueError):
            summarize(data)


if __name__ == "__main__":
    unittest.main()
