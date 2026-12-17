import hashlib
import json
import struct
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from inspect_manual_pixels import check, inspect

def page(second=1, width=1920, second_uid=100, stage=99):
    data = bytearray(1136)
    struct.pack_into("<i5IQ", data, 0, 1, 2, 3, 4, stage, 100, 27)
    struct.pack_into("<10I", data, 32, 1, 1920, 1200, 97, 100, 0, 0, 1920, 1200, 1)
    if second:
        struct.pack_into("<10I", data, 584, second, width, 1200, 44, second_uid, 0, 0, width, 1200, 1)
    return data

def receipt(data, rows=2, **kwargs):
    s = dict(format="ldgf-manual-v1", rows=rows, sample=("mailbox_not_available","one_row","two_rows")[rows],
             host_pid=11, host_created_ft="134419686437601031",
             capture_sha256=hashlib.sha256(data).hexdigest() if data is not None else None)
    s.update(kwargs)
    return s

class Manual(unittest.TestCase):
    def test_structural_not_paired(self):
        data = page()
        result = check(receipt(data, paired_launch_proven=True), data)
        self.assertEqual(result["state"], "two_rows_structural")
        self.assertFalse(result["paired_launch_proven"])
        self.assertEqual(result["frame"]["serial"], 27)
    def test_no_or_one_row(self):
        self.assertEqual(check(receipt(None, 0), None)["state"], "no_payload")
        data = page(second=0)
        self.assertEqual(check(receipt(data, 1), data)["state"], "one_valid_row")
        self.assertEqual(check(receipt(data, 2), data)["state"], "receipt_mismatch")
    def test_bad_digest_headers_and_completion(self):
        data = page()
        self.assertEqual(check(receipt(data, capture_sha256="0"*64), data)["state"], "receipt_mismatch")
        data = page(stage=100)
        self.assertEqual(check(receipt(data), data)["state"], "bad_frame_header")
        data = page(second_uid=99)
        self.assertEqual(check(receipt(data), data)["state"], "bad_row")
    def test_distinct_geometry_not_comparable(self):
        data = page(width=1919)
        self.assertEqual(check(receipt(data), data)["state"], "two_rows_geometry_unverified")
    def test_case_collision_and_oversize(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)/"p.zip"
            data = page()
            with ZipFile(p, "w", ZIP_DEFLATED) as z:
                z.writestr("manual-status.json", json.dumps(receipt(data)))
                z.writestr("C16-Manual.bin", data)
            self.assertEqual(inspect(p)["state"], "two_rows_structural")
            with ZipFile(p, "a") as z:
                z.writestr("c16-manual.bin", data)
            self.assertEqual(inspect(p)["state"], "invalid_archive")
            with ZipFile(p, "w", ZIP_DEFLATED) as z:
                z.writestr("manual-status.json", json.dumps(receipt(data)))
                z.writestr("C16-Manual.bin", data + b"extra")
            self.assertEqual(inspect(p)["state"], "invalid_archive")

if __name__ == "__main__":
    unittest.main()
