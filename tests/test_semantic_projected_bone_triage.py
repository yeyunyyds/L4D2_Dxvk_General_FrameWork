import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from semantic_projected_bone_triage import analyze, percentile95, project, tick_gap

IDENTITY='1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1,'
BONE='1,0,0,0,0,1,0,0,0,0,1,.5,'
MOVED='1,0,0,.1,0,1,0,0,0,0,1,.5,'
ROTATED='0,-1,0,0,1,0,0,0,0,0,1,.5,'
SCALED='2,0,0,0,0,3,0,0,0,0,4,.5,'
DEGENERATE='0,0,0,0,0,0,0,0,0,0,0,.5,'

def sample(*,gap=16,before=BONE,after=MOVED,lod='0',repeat=False,cam=True):
  x=['LDGF_STUDIO_OBSERVER schema=15 x86',
     'COHORT_VIEW view=1 thread=7 tick=100',
     f'COHORT_VIEW view=2 thread=7 tick={100+gap}']
  if cam:
    for v in [1,2]:
      x.append(f'NATIVE_SCENE view={v} kind=0 call=1 camera=4 screen=1920,1200 clip={IDENTITY} thread=7')
  for v,m in [(1,before),(2,after)]:
    row=(f'COHORT view={v} kind=0 status=5 handle_status=6 ref_handle=0000102a '
         f'ref_entry=42 ref_serial=1 lod={lod} checksum=abcd1234 bones=1 matrix_count=1 '
         f'body=0 skin=0 header=a hardware=b name_hex=6162632e6d646c00 matrix={m}')
    x.append(row)
    if repeat and v == 1:
      x.append(row)
  return x

class Cases(unittest.TestCase):
 def test_projected_motion_not_visual_fg_claim(self):
  r=analyze(sample());self.assertEqual(r['positive_bone_origin_candidates'],1)
  c=r['candidates'][0]
  self.assertAlmostEqual(c['bone_origin_motion_p95_px'],96.0)
  self.assertFalse(r['model_surface_pixel_improvement_verified'])
  self.assertFalse(r['native_present_verified'])
 def test_still_bones_no_effect(self):
  r=analyze(sample(after=BONE));self.assertEqual(r['positive_bone_origin_candidates'],0)
 def test_rotation_only_is_diagnostic_not_pixel_proof(self):
  r=analyze(sample(after=ROTATED))
  self.assertEqual(r['positive_bone_origin_candidates'],0)
  self.assertEqual(r['rotation_only_diagnostic_candidates'],1)
  self.assertTrue(r['candidates'][0]['rotation_diagnostic_candidate'])
  self.assertAlmostEqual(r['candidates'][0]['basis_direction_change_p95_degrees'],90)
  self.assertFalse(r['candidates'][0]['candidate_for_surface_pixel_replay'])
  self.assertFalse(r['model_surface_pixel_improvement_verified'])
 def test_scale_only_not_false_rotation(self):
  r=analyze(sample(after=SCALED))
  self.assertEqual(r['rotation_only_diagnostic_candidates'],0)
  self.assertEqual(r['positive_bone_origin_candidates'],0)
 def test_degenerate_basis_does_not_promote(self):
  r=analyze(sample(after=DEGENERATE))
  self.assertEqual(r['rotation_only_diagnostic_candidates'],0)
  self.assertEqual(r['candidates'][0]['invalid_basis_bones'],1)
 def test_unqualified_rotations_do_not_promote(self):
  self.assertEqual(analyze(sample(after=ROTATED,gap=1000))['rotation_only_diagnostic_candidates'],0)
  self.assertEqual(analyze(sample(after=ROTATED,lod='2'))['rotation_only_diagnostic_candidates'],0)
 def test_time_and_lod_rejection(self):
  self.assertEqual(analyze(sample(gap=1000))['matching_view_model_pairs_screen_qualified'],0)
  self.assertEqual(analyze(sample(gap=0))['matching_view_model_pairs_screen_qualified'],0)
  self.assertEqual(analyze(sample(lod='3'))['matching_view_model_pairs_screen_qualified'],0)
 def test_duplicate_missing_camera(self):
  self.assertEqual(analyze(sample(repeat=True))['matching_view_model_pairs_screen_qualified'],0)
  self.assertEqual(analyze(sample(cam=False))['matching_view_model_pairs_screen_qualified'],0)
 def test_gettickcount_rollover(self):
  self.assertEqual(tick_gap(0xfffffffa, 10), 16)
  self.assertEqual(tick_gap(100, 100), 0)
  self.assertEqual(tick_gap(100, 99), 0xffffffff)
  a=sample()
  a[1]='COHORT_VIEW view=1 thread=7 tick=4294967290'
  a[2]='COHORT_VIEW view=2 thread=7 tick=10'
  r=analyze(a)
  self.assertEqual(r['positive_bone_origin_candidates'],1)
 def test_malformed_duplicate_camera_fails_closed(self):
  a=sample()
  a.insert(5,'NATIVE_SCENE view=1 kind=0 call=1 camera=4 screen=bad clip=bad thread=7')
  self.assertEqual(analyze(a)['matching_view_model_pairs_screen_qualified'],0)
 def test_malformed_duplicate_pose_fails_closed(self):
  a=sample()
  a.append(a[-1].replace('matrix='+MOVED,'matrix=invalid'))
  self.assertEqual(analyze(a)['matching_view_model_pairs_screen_qualified'],0)
 def test_malformed_first_observations_fail_closed(self):
  a=sample()
  a.insert(3,'NATIVE_SCENE view=1 kind=0 call=1 camera=4 screen=bad clip=bad thread=7')
  self.assertEqual(analyze(a)['matching_view_model_pairs_screen_qualified'],0)
  b=sample()
  b.insert(5,b[5].replace('matrix='+BONE,'matrix=invalid'))
  self.assertEqual(analyze(b)['matching_view_model_pairs_screen_qualified'],0)
 def test_out_of_range_tick_rejected(self):
  a=sample()
  a[2]='COHORT_VIEW view=2 thread=7 tick=4294967296'
  with self.assertRaises(ValueError):
   analyze(a)
 def test_manifest_miss(self):
  self.assertEqual(analyze(sample(), {('models/abc.mdl','deadbeef',1)})['matching_view_model_pairs_screen_qualified'],0)
 def test_projection_clip(self):
  self.assertIsNone(project((2,0,.5),[float(z) for z in IDENTITY.rstrip(',').split(',')],(1920,1200)))
 def test_percentile(self):
  self.assertEqual(percentile95([1,2,3]),2.9)

if __name__=='__main__': unittest.main()
