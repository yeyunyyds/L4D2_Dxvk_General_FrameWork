import hashlib
from io import BytesIO
import struct
import sys
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from semantic_schema15_vertex_replay import execute, model_index
from test_semantic_projected_bone_triage import sample, BONE
from test_semantic_surface_vertex_probe import sample_cache, HASHES

ROTATED='0,-1,0,0,1,0,0,0,0,0,1,.5,'

def fixture(corrupt=False, duplicate=False):
    raw=bytearray(sample_cache())
    struct.pack_into('<I',raw,8,0xabcd1234)
    digest=hashlib.sha256(raw).hexdigest()
    index='LDGF_MODELS_1\n'
    entry='\t'.join(('models/abc.mdl','abcd1234','1',digest,''.join(HASHES)))+'\n'
    index+=entry
    if duplicate:
        index+=entry
    out=BytesIO()
    with zipfile.ZipFile(out,'w') as z:
        z.writestr('LDGFModels/index.tsv',index)
        z.writestr('LDGFModels/'+digest+'.ldg',b'invalid' if corrupt else raw)
    out.seek(0)
    return out

class Cases(unittest.TestCase):
    def test_real_qualified_pair_pipeline_rotation(self):
        with zipfile.ZipFile(fixture()) as z:
            result=execute(sample(after=ROTATED),z)
        self.assertEqual(result['candidate_pairs_examined'],1)
        self.assertEqual(result['processed_pairs'],1)
        self.assertTrue(result['results'][0]['rotation_surface_followup_hint'])
        self.assertFalse(result['triangle_pixel_coverage_verified'])
        self.assertFalse(result['promotion_allowed'])
    def test_still_pair(self):
        with zipfile.ZipFile(fixture()) as z:
            result=execute(sample(after=BONE),z)
        self.assertEqual(result['processed_pairs'],1)
        self.assertEqual(result['results'][0]['projected_pose_residual_p95_native_px'],0)
    def test_bad_cache_hash_rejected(self):
        with zipfile.ZipFile(fixture(corrupt=True)) as z:
            with self.assertRaises(ValueError):
                execute(sample(after=ROTATED),z)
    def test_ambiguous_manifest_not_promoted(self):
        with zipfile.ZipFile(fixture(duplicate=True)) as z:
            result=execute(sample(after=ROTATED),z)
        self.assertEqual(result['processed_pairs'],0)
        self.assertEqual(result['ambiguous_index_keys'],1)
    def test_unqualified_interval_not_promoted(self):
        with zipfile.ZipFile(fixture()) as z:
            result=execute(sample(after=ROTATED,gap=1000),z)
        self.assertEqual(result['processed_pairs'],0)
    def test_nonzero_lod_not_promoted(self):
        with zipfile.ZipFile(fixture()) as z:
            result=execute(sample(after=ROTATED,lod='2'),z)
        self.assertEqual(result['processed_pairs'],0)

if __name__=='__main__':
    unittest.main()
