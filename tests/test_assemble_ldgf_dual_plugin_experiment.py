import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"scripts"))
from assemble_ldgf_dual_plugin_experiment import assemble,PARTS

class Cases(unittest.TestCase):
    def fixtures(self,root):
        roots={r:root/r for r in ("bridge","producer","host")}
        for role,src,dst in PARTS:
            f=roots[role]/src
            f.parent.mkdir(parents=True,exist_ok=True)
            f.write_bytes(b"MZ"+bytes([len(src)%251])*1050)
        return roots
    def test_layout_and_manifest(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);r=self.fixtures(p)
            out=p/"bundle"
            m=assemble(r["bridge"],r["producer"],r["host"],out)
            self.assertTrue(m["research_only"])
            self.assertFalse(m["fsr3_enabled"])
            self.assertEqual(len(m["files"]),4)
            self.assertTrue((out/"bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll").is_file())
            self.assertTrue((out/"bin/neko/plugins/LDGFStudioObserver.dll").is_file())
            with self.assertRaisesRegex(ValueError,"Refusing"):
                assemble(r["bridge"],r["producer"],r["host"],out)
    def test_missing_and_invalid_reject_before_creation(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);r=self.fixtures(p)
            bad=r["host"]/"HostPlugins/LDBHostExtension.dll"
            bad.unlink()
            with self.assertRaisesRegex(ValueError,"Missing"):
                assemble(r["bridge"],r["producer"],r["host"],p/"bundle")
            self.assertFalse((p/"bundle").exists())
            bad.write_bytes(b"not a dll")
            with self.assertRaisesRegex(ValueError,"Invalid PE"):
                assemble(r["bridge"],r["producer"],r["host"],p/"bundle")
            self.assertFalse((p/"bundle").exists())

if __name__=="__main__":
    unittest.main()
