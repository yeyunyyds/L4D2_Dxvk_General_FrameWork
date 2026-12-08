import unittest
from pathlib import Path
import sys
import tempfile
import zipfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from semantic_handle_cohort import analyze, read_lines, palette_motion

ROOT = '1,0,0,0,0,1,0,0,0,0,1,0,'
MOVE = '1,0,0,2,0,1,0,0,0,0,1,0,'

def row(view, handle='0000102a', serial='1', status='6', matrix=ROOT,
        checksum='abcd', root=ROOT, klass='1', bones='1',kind='2'):
    return (
        f'COHORT view={view} kind={kind} index=0 status=5 '
        f'entity=abc0 checksum={checksum} header=aa11 hardware=bb22 '
        f'lod=0 body=0 skin=0 bones={bones} client_class={klass} '
        f'handle_status={status} ref_handle={handle} '
        f'ref_entry=42 ref_serial={serial} '
        f'root={root} tick={view*50} matrix_count={bones} '
        f'name_hex=61626300 matrix={matrix}'
    )

def sample(rows=None):
    if rows is None:
        rows=[row(1),row(2,matrix=MOVE,root=MOVE),row(3,matrix=MOVE,root=MOVE)]
    return ['LDGF_STUDIO_OBSERVER schema=13 x86',
            'COHORT_VIEW view=1 thread=10 tick=50',
            'COHORT_VIEW view=2 thread=10 tick=100',
            'COHORT_VIEW view=3 thread=10 tick=150']+rows

class CohortTest(unittest.TestCase):
    def test_positive_and_static_frame(self):
        a=analyze(sample())
        self.assertEqual(a['adjacent_view_identity_pairs'],2)
        self.assertEqual(a['adjacent_full_palette_changed'],1)
        self.assertEqual(a['adjacent_root_translation_changed'],1)
        self.assertEqual(a['distinct_valid_handles'],1)
        self.assertFalse(a['native_present_verified'])
        self.assertEqual(len(a['unprojected_motion_candidates_lod0']),1)
        candidate=a['unprojected_motion_candidates_lod0'][0]
        self.assertEqual(candidate['view_start'],1)
        self.assertEqual(candidate['view_end'],2)
        self.assertEqual(candidate['handle'],'0000102a')
        self.assertEqual(candidate['max_palette_translation_delta'],2.0)
        self.assertEqual(candidate['changed_bones'],1)
        self.assertEqual(candidate['model'],'abc')
    def test_long_gap_not_a_frame_generation_candidate(self):
        lines=sample([row(1),row(2,matrix=MOVE)])
        lines[1]='COHORT_VIEW view=1 thread=10 tick=50'
        lines[2]='COHORT_VIEW view=2 thread=10 tick=1050'
        a=analyze(lines)
        self.assertEqual(a['adjacent_view_identity_pairs'],1)
        self.assertEqual(a['adjacent_full_palette_changed'],1)
        self.assertEqual(a['unprojected_motion_candidates_lod0'],[])
        self.assertEqual(a['changed_pairs_with_unqualified_view_interval'],1)
    def test_zero_tick_gap_not_proven_adjacent_frame(self):
        lines=sample([row(1),row(2,matrix=MOVE)])
        lines[2]='COHORT_VIEW view=2 thread=10 tick=50'
        a=analyze(lines)
        self.assertEqual(a['adjacent_view_identity_pairs'],1)
        self.assertEqual(a['unprojected_motion_candidates_lod0'],[])
        self.assertEqual(a['changed_pairs_with_unqualified_view_interval'],1)
    def test_motion_is_not_pixel_evidence(self):
        old=(1,0,0,0,0,1,0,0,0,0,1,0)
        rot=(0,-1,0,0,1,0,0,0,0,0,1,0)
        m=palette_motion(old,rot,1)
        self.assertEqual(m['max_palette_translation_delta'],0)
        self.assertGreater(m['max_palette_element_delta'],0)
        self.assertEqual(m['changed_bones'],1)
        a=analyze(sample([row(1),row(2,matrix=','.join(map(str,rot))+',')]))
        self.assertEqual(a['unprojected_motion_candidates_lod0'][0]['max_palette_translation_delta'],0)
        self.assertFalse(a['native_present_verified'])
        self.assertFalse(a['depth_visibility_verified'])
    def test_nonzero_lod_not_silently_lod0(self):
        old=row(1).replace('lod=0','lod=3')
        new=row(2,matrix=MOVE).replace('lod=0','lod=3')
        a=analyze(sample([old,new]))
        self.assertEqual(a['unprojected_motion_candidates_lod0'],[])
        self.assertEqual(a['unprojected_motion_candidates_other_lod'][0]['lod'],3)
    def test_duplicate_excluded_from_rankings(self):
        a=analyze(sample([row(1),row(1,matrix=MOVE),row(2,matrix=MOVE)]))
        self.assertEqual(a['unprojected_motion_candidates_lod0'],[])
    def test_broken_model_metadata_rejected(self):
        a=analyze(sample([row(1).replace('lod=0','lod=bad'),
                          row(2,matrix=MOVE).replace('name_hex=61626300','name_hex=nothex')]))
        self.assertEqual(a['invalid_status6_rows'],2)
        self.assertEqual(a['unprojected_motion_candidates_lod0'],[])
    def test_skip_untrusted_and_mismatched_serial(self):
        a=analyze(sample([row(1,status='1'),row(2),row(3,handle='0000202a',serial='2')]))
        self.assertEqual(a['adjacent_view_identity_pairs'],0)
    def test_revision_changed_fail_closed(self):
        a=analyze(sample([row(1),row(2,checksum='beef')]))
        self.assertEqual(a['adjacent_model_revision_conflicts'],1)
        self.assertEqual(a['adjacent_view_identity_pairs'],0)
    def test_same_view_duplicate_fail_closed(self):
        a=analyze(sample([row(1),row(1,matrix=MOVE),row(2,matrix=MOVE)]))
        self.assertEqual(a['ambiguous_same_view_handles'],1)
        self.assertEqual(a['adjacent_view_identity_pairs'],0)
    def test_bad_matrix_and_entry_rejected(self):
        a=analyze(sample([row(1,matrix='1,0,'),row(2,handle='0000102b')]))
        self.assertEqual(a['invalid_status6_rows'],2)
        self.assertEqual(a['adjacent_view_identity_pairs'],0)
    def test_duplicate_view_and_wrong_schema(self):
        with self.assertRaises(ValueError):
            analyze(sample()+['COHORT_VIEW view=1 thread=10 tick=50'])
        with self.assertRaises(ValueError):
            analyze(['LDGF_STUDIO_OBSERVER schema=12 x86'])
    def test_schema14_single_model_and_array2_separated(self):
        values=sample([row(1,kind='0'),row(2,kind='0',matrix=MOVE),
                       row(1,kind='2'),row(2,kind='2')])
        values[0]='LDGF_STUDIO_OBSERVER schema=14 x86'
        single=analyze(values,kind=0)
        grouped=analyze(values,kind=2)
        self.assertEqual(single['adjacent_view_identity_pairs'],1)
        self.assertEqual(single['adjacent_full_palette_changed'],1)
        self.assertEqual(grouped['adjacent_view_identity_pairs'],1)
        self.assertEqual(grouped['adjacent_full_palette_changed'],0)
        with self.assertRaises(ValueError):analyze(sample(),kind=0)
    def test_zip_reader_and_extra_log_rejection(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/'a.zip'
            with zipfile.ZipFile(p,'w') as z:z.writestr('observer.log','\n'.join(sample()))
            self.assertEqual(len(read_lines(p)),7)
            with zipfile.ZipFile(p,'w') as z:
                z.writestr('a.log','x')
                z.writestr('b.log','y')
            with self.assertRaises(ValueError):read_lines(p)

if __name__ == '__main__':
    unittest.main()
