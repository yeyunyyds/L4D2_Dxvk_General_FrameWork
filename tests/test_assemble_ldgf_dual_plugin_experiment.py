import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"scripts"))
from assemble_ldgf_dual_plugin_experiment import assemble,PARTS

class Cases(unittest.TestCase):
    def fixtures(self,root):
        roots={r:root/r for r in ("bridge","producer","host")}
        for role,src,dst,machine in PARTS:
            f=roots[role]/src
            f.parent.mkdir(parents=True,exist_ok=True)
            pe=bytearray(1052)
            pe[0:2]=b"MZ"
            pe[0x3c:0x40]=(0x80).to_bytes(4,"little")
            pe[0x80:0x84]=bytes([80,69,0,0])
            pe[0x84:0x86]=machine.to_bytes(2,"little")
            f.write_bytes(pe)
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
    def test_cross_architecture_binary_rejected(self):
        with tempfile.TemporaryDirectory() as d:
            p=pathlib.Path(d);r=self.fixtures(p)
            client=r["bridge"]/"bin/dxvk_d3d9.dll"
            raw=bytearray(client.read_bytes())
            raw[0x84:0x86]=(0x8664).to_bytes(2,"little")
            client.write_bytes(raw)
            with self.assertRaisesRegex(ValueError,"Invalid PE architecture"):
                assemble(r["bridge"],r["producer"],r["host"],p/"bundle")

if __name__=="__main__":
    unittest.main()
