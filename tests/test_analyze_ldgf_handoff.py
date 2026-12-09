import pathlib
import sys
import unittest

sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"scripts"))
from analyze_ldgf_handoff import summarize

class Cases(unittest.TestCase):
    def test_empty_is_not_a_pass(self):
        r=summarize("LDGF_HOST schema=12\n")
        self.assertIsNone(r["matched_view_ratio"])
        self.assertEqual(r["status"],"no-view-envelopes")
        self.assertFalse(r["gpu_motion_verified"])
    def test_realistic_receipt_and_pose(self):
        sample="""LDGF_FRAME_ENVELOPE device=3 host_generation=2 uid=14 producer=9 producer_generation=1 producer_frame=22 producer_sequence=44 kind=5 view=22 extent=1920,1080 flags=1 camera_view_match=1 correlation=0 source_claimed=1 native_frame_verified=0
LDGF_POSE_EHANDLE device=3 generation=2 uid=15 view=22 kind=0 raw=10003004 entry=4 serial=7 checksum=20 bones=48 stored=1 camera_envelope_associated=1 native_present_verified=0 depth_visibility_verified=0
LDGF_FRAME_ENVELOPE device=3 host_generation=2 uid=17 producer=9 producer_generation=1 producer_frame=23 producer_sequence=45 kind=5 view=23 extent=1920,1080 flags=1 camera_view_match=0 correlation=4 source_claimed=1 native_frame_verified=0
LDGF_POSE_EHANDLE device=3 generation=2 uid=18 view=23 kind=0 raw=10003004 entry=4 serial=7 checksum=20 bones=48 stored=1 camera_envelope_associated=0 native_present_verified=0
LDGF_POSE_LEGACY device=3 generation=2 uid=19 view=23 kind=2 identity_hash=abcd bones=4 verified_handle=0 history=0
"""
        r=summarize(sample)
        self.assertEqual(r["observed_view_envelopes"],2)
        self.assertEqual(r["matched_view_envelopes"],1)
        self.assertEqual(r["matched_view_ratio"],0.5)
        self.assertEqual(r["verified_ehandle_poses"],2)
        self.assertEqual(r["camera_envelope_associated_poses"],1)
        self.assertEqual(r["unassociated_verified_poses"],1)
        self.assertEqual(r["correlation_rejections"],{"correlation_4":1})
        self.assertEqual(r["legacy_unverified_poses"],1)
        self.assertFalse(r["native_present_verified"])
    def test_studio_candidate_pair_diagnostics(self):
        sample="""LDGF_STUDIO_DRAW device=2 generation=2 uid=140 view=100 kind=0 raw=0001102a checksum=ab11 bones=35 caller_rva=0006a35d client_class=9 stage=studio_candidate native_main_pass_verified=0 revision_verified=0
LDGF_POSE_EHANDLE device=2 generation=2 uid=141 view=100 kind=0 raw=0001102a entry=42 serial=17 checksum=ab11 bones=35 stored=1 camera_envelope_associated=1 studio_draw_associated=1 native_present_verified=0 depth_visibility_verified=0
LDGF_POSE_EHANDLE device=2 generation=2 uid=145 view=100 kind=0 raw=0001102a entry=42 serial=17 checksum=ab11 bones=35 stored=0 camera_envelope_associated=1 studio_draw_associated=0 native_present_verified=0 depth_visibility_verified=0
"""
        r=summarize(sample)
        self.assertEqual(r["studio_draw_candidates"],1)
        self.assertEqual(r["studio_draw_associated_poses"],1)
        self.assertEqual(r["studio_draw_unmatched_poses"],1)
        self.assertEqual(r["stored_verified_poses"],1)
        self.assertFalse(r["native_present_verified"])
    def test_pose_pair_and_unavailable_depth_not_gpu_motion(self):
        sample="""LDGF_POSE_PAIRS view=3 frame=25 pairs=4 bones=335 moving_pairs=3 raw_handle_witness=1 certified=0
LDGF_DEPTH_MARKER view=3 uid=42 kind=2 call=1 flags=0 available=0 extent=0,0 format=0
LDGF_MOTION_ADMISSION view=3 frame=25 pairs=4 missing=0x1fc gpu_raster=0 fsr_dispatch=0
"""
        report=summarize(sample)
        self.assertEqual(report["pose_pair_observations"],1)
        self.assertEqual(report["paired_instance_observations"],4)
        self.assertEqual(report["moving_paired_instance_observations"],3)
        self.assertEqual(report["depth_markers"],1)
        self.assertEqual(report["depth_available_markers"],0)
        self.assertEqual(report["motion_admission_evaluations"],1)
        self.assertEqual(report["motion_admitted"],0)
        self.assertFalse(report["gpu_motion_verified"])
    def test_other_phases_not_counted_as_observed_view(self):
        sample="LDGF_FRAME_ENVELOPE device=1 host_generation=1 uid=2 kind=2 view=1 camera_view_match=1 correlation=0\n"
        self.assertEqual(summarize(sample)["observed_view_envelopes"],0)

if __name__=="__main__":
    unittest.main()
