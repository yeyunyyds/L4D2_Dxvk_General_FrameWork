import hashlib
import pathlib
import struct
import sys
import tempfile
import unittest
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"tools"/"host_extension"))
import refresh_live_models as refresh

class RefreshTests(unittest.TestCase):
    def test_exact_miss(self):
        with tempfile.TemporaryDirectory() as tmp:
            log=pathlib.Path(tmp)/"host.log"
            log.write_text("LDGF_RASTER_CANDIDATE_SKIP view=1 kind=2 checksum=13871719 bones=127 model=models/infected/hunter_l4d1.mdl reason=index_miss\n"
                           "LDGF_RASTER_CANDIDATE_SKIP view=2 checksum=13871719 bones=127 model=models/infected/../hunter.mdl reason=index_miss\n"
                           "LDGF_RASTER_CANDIDATE_SKIP view=3 checksum=13871719 bones=127 model=models/infected/hunter.mdl reason=special_selected_geometry\n")
            self.assertEqual(refresh.requests(log),{("models/infected/hunter_l4d1.mdl","13871719",127)})
    def test_publish_preserves_old(self):
        with tempfile.TemporaryDirectory() as tmp:
            out=pathlib.Path(tmp)/"out";fresh=pathlib.Path(tmp)/"fresh";out.mkdir();fresh.mkdir()
            def fixture(root,name,ck):
                revision=bytes([1])*96
                raw=struct.pack("<4s6I",b"LDG1",1,ck,2,1,3,1)+revision+bytes(96+44+12+28)
                digest=hashlib.sha256(raw).hexdigest()
                (root/(digest+".ldg")).write_bytes(raw)
                k=(name,"%08x"%ck,2)
                (root/"index.tsv").write_text("LDGF_MODELS_1\n"+"\t".join(map(str,(*k,digest,revision.hex())))+"\n",encoding="ascii")
                return k
            a=fixture(out,"models/infected/hunter.mdl",1)
            b=fixture(fresh,"models/infected/smoker_l4d1.mdl",2)
            self.assertEqual(refresh.publish(out,fresh,{b}),{a,b})
            self.assertEqual(set(refresh.manifest(out)),{a,b})

if __name__=="__main__":
    unittest.main()
