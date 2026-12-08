import hashlib
import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from semantic_surface_vertex_probe import load_ldg1, replay_vertices

ID=(1.,0.,0.,0., 0.,1.,0.,0., 0.,0.,1.,0.)
ROT=(0.,-1.,0.,0., 1.,0.,0.,0., 0.,0.,1.,0.)
CLIP=(1.,0.,0.,0., 0.,1.,0.,0., 0.,0.,1.,0., 0.,0.,0.,1.)
HASHES=['01'*32,'02'*32,'03'*32]

def sample_cache():
    verts=[struct.pack('<3f4I4f', .25+i*.001,.1,.5,0,0,0,0,1.,0.,0.,0.)
           for i in range(30)]
    return (struct.pack('<4s6I',b'LDG1',1,0x1234,1,30,30,1)
            +b''.join(bytes.fromhex(h) for h in HASHES)
            +struct.pack('<12f',*ID)+b''.join(verts)
            +struct.pack('<7I',0,0,1,1,0,30,0)
            +struct.pack('<30I',*range(30)))

class Cases(unittest.TestCase):
    def cache(self,raw=None):
        raw=sample_cache() if raw is None else raw
        return load_ldg1(raw,hashlib.sha256(raw).hexdigest(),0x1234,1,HASHES)
    def test_rotation_motion_with_stationary_origin(self):
        result=replay_vertices(self.cache(),[ID],[ROT],CLIP,CLIP,(1920,1200),0)
        self.assertGreater(result['projected_pose_residual_p95_native_px'],100)
        self.assertTrue(result['rotation_surface_followup_hint'])
        self.assertFalse(result['triangle_pixel_coverage_verified'])
        self.assertFalse(result['promotion_allowed'])
    def test_static(self):
        r=replay_vertices(self.cache(),[ID],[ID],CLIP,CLIP,(1920,1200),0)
        self.assertEqual(r['projected_pose_residual_p95_native_px'],0)
        self.assertFalse(r['rotation_surface_followup_hint'])
    def test_revision_mismatch(self):
        raw=sample_cache()
        with self.assertRaises(ValueError):
            load_ldg1(raw,hashlib.sha256(raw).hexdigest(),0x1234,1,
                      ['ff'*32,*HASHES[1:]])
    def test_corrupt_index(self):
        raw=bytearray(sample_cache());struct.pack_into('<I',raw,len(raw)-4,1000)
        with self.assertRaises(ValueError):self.cache(raw)
    def test_negative_body_and_wrong_palette_count(self):
        with self.assertRaises(ValueError):
            replay_vertices(self.cache(),[ID],[ROT],CLIP,CLIP,(1920,1200),-1)
        with self.assertRaises(ValueError):
            replay_vertices(self.cache(),[],[ROT],CLIP,CLIP,(1920,1200),0)

if __name__=='__main__':unittest.main()
