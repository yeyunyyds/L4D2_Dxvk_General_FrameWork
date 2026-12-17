import struct
import unittest
from inspect_auto_pixels import inspect

NAME = "LDGF-C16-Auto-240-134419733948161462-16.bin"
ARM = ("LDGF_C16_WINDOW_ARM device=1 generation=2 epoch=3 after_serial=9 "
       "present_uid=12 allowance=8 world_verified=0 ui_verified=0 generated_present=0")

def page():
    data = bytearray(1136)
    struct.pack_into("<i5IQ", data, 0, 1, 1, 2, 3, 20, 31, 16)
    for off, fmt in ((32, 97), (584, 44)):
        struct.pack_into("<10I", data, off, 1, 100, 80, fmt, 31, 0, 0, 100, 80, 1)
    return data

class Intake(unittest.TestCase):
    def test_consistent_is_not_bound(self):
        result = inspect(NAME, page(), ARM)
        self.assertEqual(result["host_window"], "consistent_unbound")
        self.assertEqual(result["state"], "structural_pair")
        for key in ("host_session_bound", "hud_verified", "world_verified", "generated_present"):
            self.assertFalse(result[key])

    def test_window_classifications(self):
        for log, wanted in ((None, "log_not_supplied"), ("", "not_observed"),
            (ARM.replace("epoch=3", "epoch=4"), "not_observed"),
            (ARM.replace("after_serial=9", "after_serial=16"), "not_consistent"),
            (ARM+"\n"+ARM.replace("after_serial=9", "after_serial=10"), "ambiguous"),
            (ARM+"\n"+ARM, "consistent_unbound")):
            self.assertEqual(inspect(NAME, page(), log)["host_window"], wanted)

    def test_forged_names_and_bad_length(self):
        self.assertEqual(inspect(NAME.replace("-16.", "-17."), page())["state"], "serial_mismatch")
        self.assertEqual(inspect(NAME.replace("-240-", "-4294967296-"), page())["state"], "invalid_filename")
        self.assertEqual(inspect(NAME, page()[:-1])["state"], "invalid_page_size")

    def test_bad_rows_and_frame(self):
        for off,v,wanted in ((0,0,"invalid_frame"), (16,31,"invalid_frame"),
                              (32,0,"invalid_row"), (600,30,"invalid_row"),
                              (620,0,"invalid_row"), (612,99,"geometry_mismatch")):
            data=page()
            struct.pack_into("<I",data,off,v)
            self.assertEqual(inspect(NAME,data)["state"],wanted,(off,v))

if __name__ == "__main__":
    unittest.main()
