"""Offline, no-network regression for the pinned custom Host adapter ABI."""
import copy
import json
import pathlib
import sys
import tempfile
import unittest

ROOT=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"scripts"))
from verify_ldgf_host_adapter import LOCK,git_blob,verify

class CustomAdapter(unittest.TestCase):
    def setUp(self):
        self.lock=json.loads(LOCK.read_text(encoding="utf-8"))
    def test_pinned_shared_abi(self):
        self.assertIn("local contract matched",verify(self.lock))
        for header in self.lock["shared_headers"]:
            self.assertEqual(git_blob(ROOT/header["ldgf"]),header["git_blob"])
    def test_reject_drift(self):
        with tempfile.TemporaryDirectory() as d:
            root=pathlib.Path(d)
            for h in self.lock["shared_headers"]:
                dest=root/h["ldgf"]
                dest.parent.mkdir(parents=True,exist_ok=True)
                dest.write_bytes((ROOT/h["ldgf"]).read_bytes())
            self.assertIn("local contract matched",verify(self.lock,root=root))
            first=root/self.lock["shared_headers"][0]["ldgf"]
            first.write_bytes(first.read_bytes()+b"\n// drift\n")
            with self.assertRaisesRegex(ValueError,"ABI drift"):
                verify(self.lock,root=root)
    def test_reject_wrong_version_and_missing_checkout(self):
        bad=copy.deepcopy(self.lock)
        bad["schema"]=2
        with self.assertRaises(ValueError):
            verify(bad)
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaisesRegex(ValueError,"Git checkout"):
                verify(self.lock,source=d)

if __name__=="__main__":
    unittest.main()
