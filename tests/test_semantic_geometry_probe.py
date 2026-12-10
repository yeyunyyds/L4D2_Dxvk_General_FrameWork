import sys
import struct
import unittest
import tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"scripts"))
from semantic_geometry_probe import geometry, vvd_vertices, singular, safe_name, new_mesh, encode_cache, replay_poses, model_candidates, cache_weights_eligible, read_log, mdl_revision_probe, probe_v53_legacy_layout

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
        # Deliberately version-bump a synthetic v49-compatible fixture.
        # Passing this probe is NOT an admission of arbitrary real v53 assets.
        v53=bytearray(mdl)
        put(v53,4,"I",53)
        hypothesis=probe_v53_legacy_layout(v53,vvd,vtx,123,1)
        self.assertEqual(hypothesis["legacy_layout_walk"],"passed")
        self.assertFalse(hypothesis["geometry_eligible"])
        self.assertFalse(hypothesis["live_resource_verified"])
        with self.assertRaisesRegex(ValueError,"unsupported MDL version"):
            geometry(v53,vvd,vtx,123)
        hypothesis_bad=probe_v53_legacy_layout(v53,vvd,vtx,123,2)
        self.assertEqual(hypothesis_bad["legacy_layout_walk"],"rejected")
        self.assertEqual(hypothesis_bad["reason"],"v53 bone field mismatch")
        self.assertEqual(hypothesis_bad["legacy_header_bones_hint"],1)
        self.assertEqual(hypothesis_bad["observed_bones"],2)
        self.assertEqual(hypothesis_bad["legacy_layout_without_bone_agreement"],"passed")
        self.assertFalse(hypothesis_bad["geometry_eligible"])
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
    def test_unsupported_mdl_version_reports_header_without_accepting_geometry(self):
        mdl=bytearray(800)
        mdl[:4]=b"IDST"
        put(mdl,4,"2I",48,123)
        put(mdl,76,"I",800)
        put(mdl,156,"I",88)
        vvd=bytearray(16);vvd[:4]=b"IDSV"
        put(vvd,4,"2I",4,123)
        vtx=bytearray(24);put(vtx,0,"I",7);put(vtx,16,"I",123)
        probe=mdl_revision_probe(mdl,vvd,vtx,123)
        self.assertEqual(probe["mdl_version"],48)
        self.assertEqual(probe["mdl_checksum"],123)
        self.assertEqual(probe["vvd_checksum_hint"],123)
        self.assertEqual(probe["vtx_checksum_hint"],123)
        self.assertFalse(probe["v49_geometry_compatible"])
        self.assertFalse(probe["live_asset_revision_verified"])
        with self.assertRaisesRegex(ValueError,"unsupported MDL version"):
            geometry(mdl,vvd,vtx,123)
        put(mdl,4,"I",49)
        with self.assertRaises(ValueError) as ctx:
            geometry(mdl,vvd,vtx,999)
        self.assertIn("MDL identity",str(ctx.exception))

    def test_roundoff_policy(self):
        stats={"strict_rejected":1,"min_weight":0.05,"max_weight":1.0000001192092896,
               "max_sum_error":1.6e-7,"max_adjustment":1.5e-7}
        self.assertTrue(cache_weights_eligible(stats))
        self.assertFalse(cache_weights_eligible(dict(stats,max_adjustment=1e-4)))
        self.assertFalse(cache_weights_eligible(dict(stats,max_weight=1.00001)))
        self.assertFalse(cache_weights_eligible(dict(stats,max_sum_error=float("nan"))))
        self.assertFalse(cache_weights_eligible(dict(stats,min_weight=-0.00001)))
    def test_log_evidence(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"test.log"
            p.write_text("LDGF_STUDIO_OBSERVER schema=6 x86\nCOHORT status=5 checksum=0000007b\n",encoding="ascii")
            evidence={}
            read_log(p,evidence)
            self.assertEqual(evidence["observer_schema"],6)
            self.assertEqual(evidence["cohort_rows"],1)
            self.assertEqual(evidence["cohort_full_palette_rows"],0)
            self.assertEqual(len(evidence["sha256"]),64)
    def test_runtime_resource_header_provenance_evidence(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"snapshot.log"
            h=bytearray(240);h[:4]=b"IDST"
            put(h,4,"2I",49,123)
            h[12:12+len(b"survivors/custom.mdl")]=b"survivors/custom.mdl"
            put(h,156,"I",116)
            text=("LDGF_STUDIO_OBSERVER schema=15 x86\n"
                  f"RESOURCE kind=0 index=0 checksum=0000007b "
                  f"header_bytes=240 header={h.hex()}\n")
            p.write_text(text,encoding="ascii")
            evidence={}
            assets,_=read_log(p,evidence)
            self.assertEqual(assets[("models/survivors/custom.mdl",123)],116)
            self.assertEqual(len(evidence["runtime_resource_headers"]),1)
            r=evidence["runtime_resource_headers"][0]
            self.assertEqual(r["name"],"models/survivors/custom.mdl")
            self.assertEqual(r["checksum"],"0000007b")
            self.assertEqual(r["mdl_versions"],[49])
            self.assertEqual(r["bone_counts"],[116])
            self.assertEqual(r["resource_rows"],1)
            self.assertFalse(r["whole_file_identity_verified"])
            disk=bytearray(h)
            put(disk,4,"I",53)
            header=mdl_revision_probe(disk,bytearray(16),bytearray(24),123)
            self.assertIn(header["mdl_versionless_first240_sha256"],
                          r["versionless_header_sha256"])
            put(disk,156,"I",99)
            altered=mdl_revision_probe(disk,bytearray(16),bytearray(24),123)
            self.assertNotIn(altered["mdl_versionless_first240_sha256"],
                             r["versionless_header_sha256"])
            self.assertIn(altered["mdl_version_and_bonesless_first240_sha256"],
                          r["version_and_bone_countless_header_sha256"])

    def test_runtime_alias_palettes(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"alias.log"
            lines=["LDGF_STUDIO_OBSERVER schema=7 x86"]
            names=["models/w_a.mdl","models/w_a_ncl1.mdl"]
            for i,name in enumerate(names):
                raw=bytearray(240);raw[:4]=b"IDST"
                put(raw,8,"I",123);put(raw,156,"I",1)
                raw[12:12+len(name)]=name.encode("ascii")
                lines.append(f"SAMPLE kind=0 index={i} status=5 checksum=0000007b")
                lines.append(f"RESOURCE kind=0 index={i} checksum=0000007b header_bytes=240 header={raw.hex()}")
                lines.append(f"COHORT status=5 kind=0 checksum=0000007b bones=1 matrix_count=1 name_hex={name.encode('ascii').hex()}")
            lines.append("SAMPLE kind=0 index=99 status=5 checksum=0000007b")
            p.write_text("\n".join(lines),encoding="ascii")
            evidence={}
            assets,samples=read_log(p,evidence)
            self.assertEqual(len(assets),2)
            self.assertEqual(len(samples[(names[0],123)]),2)
            self.assertEqual(len(samples[(names[1],123)]),2)
            self.assertEqual(evidence["periodic_unmatched_resource_rows"],1)
    def test_partial_geometry(self):
        mesh=new_mesh()
        mesh["vertices"]=[(0,0,0,0,0,0,0,1,0,0,0)]
        mesh["indices"]=[0,0,0,0,0,0]
        mesh["ranges"]=[(0,0,1,1,0,3,0),(1,0,1,1,3,3,1)]
        bind=[(1,0,0,0,0,1,0,0,0,0,1,0)]
        a={"kind":"0","entity":"1000","checksum":"7b","header":"2000","hardware":"3000",
           "lod":"0","body":"0","skin":"0","matrix_count":"1","view":"1","tick":"10","cohort":"1",
           "matrix":"1,0,0,0,0,1,0,0,0,0,1,0,"}
        b=dict(a,view="2",matrix="1,0,0,2,0,1,0,0,0,0,1,0,")
        self.assertEqual(replay_poses([a,b],mesh,bind,True)["skipped_special_pairs"],1)
        result=replay_poses([a,b],mesh,bind,True,True)
        self.assertEqual(result["partial_geometry_pairs"],1)
        self.assertEqual(result["moving_vertices"],1)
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
