import unittest
from summarize_prehud_census import summary, FIELDS, LABEL

def row(**kwargs):
    return LABEL+" schema=1 cumulative=1 "+" ".join(f"{k}={kwargs.get(k,0)}" for k in FIELDS)

class CensusTests(unittest.TestCase):
    def test_lifetime_count_not_latest_leader(self):
        a = row(blend_disabled=10000, candidate=3)
        b = row(blend_disabled=10001, candidate=3, no_stage=5, already_marked=900)
        out = summary([a,b])
        self.assertEqual(out["dominant_first_rejections"], ["no_stage"])
        self.assertEqual(out["heuristic_candidates"],0)
        self.assertFalse(out["hud_verified"])
        self.assertFalse(out["host_delivery_proven"])

    def test_candidate_and_tied_leaders(self):
        out = summary([row(),row(candidate=2,no_stage=4,wrong_thread=4)])
        self.assertEqual(out["dominant_first_rejections"],["no_stage","wrong_thread"])
        self.assertEqual(out["heuristic_candidates"],2)

    def test_bad_or_reset_not_silently_ignored(self):
        for bad in (LABEL, row()+" candidate=0", row().replace("candidate=0","candidate=-1"),
                    row(candidate=2**64)):
            self.assertEqual(summary([row(),bad])["state"],"malformed_census")
        self.assertEqual(summary([row(candidate=3),row(candidate=2)])["state"],"counter_reset_or_mixed_log")

    def test_empty_single_and_quiet(self):
        self.assertEqual(summary(["old stats"])["state"],"no_census")
        self.assertEqual(summary([row(no_stage=3)])["state"],"single_cumulative_observation")
        out=summary([row(),row()])
        self.assertEqual(out["dominant_first_rejections"],[])
        self.assertEqual(out["evaluation_count"],0)

if __name__ == "__main__":
    unittest.main()
