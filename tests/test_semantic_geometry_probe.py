import sys
import struct
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
from semantic_geometry_probe import geometry, vvd_vertices, singular, safe_name, new_mesh, encode_cache, replay_poses, model_candidates

def put(data, offset, fmt, *values):
    struct.pack_into("<"+fmt,data,offset,*values)

class GeometryTests(unittest.TestCase):
    def test_triangle(self):
        mdl=bytearray(800);mdl[:4]=b"IDST"
        put(mdl,4,"2I",49,123);put(mdl,76,"I",len(mdl));put(mdl,156,"2I",1,240)
        put(mdl,336,"12f",1,0,0,0,0,1,0,0,0,0,1,0)
        put(mdl,232,"2I",1,456);put(mdl,460,"3I",1,1,16)
        put(mdl,544,"4I",1,148,3,0);put(mdl,628,"2I",3,0)
        vvd=bytearray(64+3*48);vvd[:4]=b"IDSV"
        put(vvd,4,"4I",4,123,1,3);put(vvd,48,"4I",0,0,64,0)
        for i in range(3):
            put(vvd,64+i*48,"3f4B3f",1,0,0,0,0,0,1,i,0,0)
        vtx=bytearray(160)
        put(vtx,0,"I",7);put(vtx,16,"5I",123,1,0,1,36)
        put(vtx,36,"2I",1,8);put(vtx,44,"2I",1,8)
        put(vtx,52,"2I",1,12);put(vtx,64,"2I",1,9)
        put(vtx,73,"6IB",3,25,3,52,1,58,2)
        for i in range(3):
            put(vtx,98+i*9+4,"H",i)
        put(vtx,125,"3H",0,1,2);put(vtx,131,"4IHB2I",3,0,3,0,1,1,0,0)
        mesh=new_mesh()
        geo,bind=geometry(mdl,vvd,vtx,123,mesh)
        blob=encode_cache(123,["12"*32,"34"*32,"56"*32],mesh,bind)
        self.assertEqual(len(blob),124+48+3*44+28+3*4)
        self.assertEqual(blob[:4],b"LDG1")
        self.assertEqual(mesh["indices"],[0,1,2])
        sample={"kind":"0","entity":"1000","checksum":"7b","header":"2000","hardware":"3000",
                "lod":"0","body":"0","skin":"0","matrix_count":"1","view":"10","tick":"10",
                "matrix":"1,0,0,0,0,1,0,0,0,0,1,0,"}
        later=dict(sample,view="12",tick="20",matrix="1,0,0,2,0,1,0,0,0,0,1,0,")
        replay=replay_poses([sample,later],mesh,bind)
        self.assertEqual(replay["pairs"],1)
        self.assertEqual(replay["adjacent_view_pairs"],0)
        self.assertEqual(replay["moving_vertices"],3)
        self.assertEqual(replay["max_world_displacement"],2)
        x=dict(sample,cohort="1")
        y=dict(later,cohort="1",view="11",tick="10")
        self.assertEqual(replay_poses([x,y],mesh,bind,True)["adjacent_view_pairs"],1)
        conflict=dict(x,matrix=later["matrix"])
        self.assertEqual(replay_poses([x,conflict,y],mesh,bind,True)["pairs"],0)
        self.assertEqual(geo["referenced_vertices"],3)
        self.assertEqual(geo["variants"][0]["triangles"],1)
        self.assertEqual(geo["variants"][0]["used_bones"],[0])
        self.assertFalse(singular(bind[0]))
        put(vtx,125,"H",9)
        with self.assertRaises(ValueError): geometry(mdl,vvd,vtx,123)
    def test_alias(self):
        self.assertEqual(model_candidates("models/w_rifle_ncl2.mdl"),
                         ("models/w_rifle_ncl2.mdl","models/w_rifle.mdl"))
        self.assertEqual(model_candidates("models/ncl/w_rifle.mdl"),("models/ncl/w_rifle.mdl",))
        self.assertEqual(model_candidates("models/w_ncl2_extra.mdl"),("models/w_ncl2_extra.mdl",))
    def test_bad_path(self):
        with self.assertRaises(ValueError): safe_name("../bad.mdl")
        self.assertEqual(safe_name(r"Survivors\A.mdl"),"models/survivors/a.mdl")
if __name__=="__main__":
    unittest.main()
