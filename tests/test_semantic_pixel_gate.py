import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from semantic_pixel_gate import evaluate
BASE={
 'input_kind':'real_local_derived_model_geometry_and_Schema15_pose',
 'selected_triangles':25000,'rasterized_triangles':1000,
 'visible_self_depth_pixels':500,
 'bone_contribution_p95_at_native_resolution_px':0.11,
 'above_half_native_pixel_fraction':0.0,
 'certified_original_present':False,
 'certified_world_depth_pixels':False,
 'certified_generated_frame_improvement_over_legacy_fg':False,
}
class MotionTest(unittest.TestCase):
 def test_subpixel_is_not_quality_win(self):
  r=evaluate(BASE);self.assertFalse(r['visual_motion_candidate'])
  self.assertFalse(r['promotion_allowed'])
 def test_visible_candidate_still_not_fg_win(self):
  v={**BASE,'bone_contribution_p95_at_native_resolution_px':3.0,
     'above_half_native_pixel_fraction':0.2}
  r=evaluate(v);self.assertTrue(r['visual_motion_candidate'])
  self.assertFalse(r['legacy_fg_quality_win_verified'])
  self.assertFalse(r['promotion_allowed'])
 def test_missing_coverage_rejects(self):
  with self.assertRaises(ValueError):evaluate({**BASE,'visible_self_depth_pixels':0})
 def test_unauthorized_promotion_rejects(self):
  for flag in ('certified_original_present','certified_world_depth_pixels',
               'certified_generated_frame_improvement_over_legacy_fg'):
   with self.assertRaises(ValueError):evaluate({**BASE,flag:True})
 def test_nan_and_flag_errors(self):
  for value in (float('nan'),float('inf'),-1,True):
   with self.assertRaises(ValueError):
    evaluate({**BASE,'bone_contribution_p95_at_native_resolution_px':value})
 def test_conflicting_geometry_rejects(self):
  with self.assertRaises(ValueError):evaluate({**BASE,'rasterized_triangles':25001})
if __name__=='__main__':unittest.main()
