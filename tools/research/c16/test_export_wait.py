"""Portable deadline controls, plus a real read-only Win32 mapping on Windows."""
import mmap
import os
import struct
import threading
import unittest

from export import PAGE, read_live, wait_snapshot
from test_export import page


def pending():
    data = page()
    struct.pack_into("<I", data, 584, 0)
    return data


class ExportWait(unittest.TestCase):
    def test_late_row_from_same_snapshot_sequence(self):
        pages = iter([None, pending(), page()])
        ticks = [0.0]
        result = wait_snapshot(lambda: next(pages), 100,
                               clock=lambda: ticks[0],
                               pause=lambda seconds: ticks.__setitem__(0, ticks[0] + seconds))
        self.assertEqual(result, page())
        self.assertAlmostEqual(ticks[0], 0.05)

    def test_discard_no_partial_or_failed_present(self):
        failed = page()
        struct.pack_into("<i", failed, 0, -1)
        self.assertEqual(wait_snapshot(lambda: failed, 2000, pause=self.fail), failed)
        self.assertEqual(wait_snapshot(pending, 0, pause=self.fail), pending())
        with self.assertRaisesRegex(ValueError, 'not published'):
            wait_snapshot(lambda: None, 0, pause=self.fail)
        with self.assertRaises(ValueError):
            wait_snapshot(page, 2001, pause=self.fail)

    def test_deadline_returns_partial(self):
        ticks = [0.0]
        result = wait_snapshot(pending, 55, clock=lambda: ticks[0],
                               pause=lambda seconds: ticks.__setitem__(0, ticks[0] + seconds))
        self.assertAlmostEqual(ticks[0], .055)
        self.assertEqual(result, pending())

    @unittest.skipUnless(os.name == 'nt', 'Windows mapping only')
    def test_existing_read_only_mapping_with_late_publish(self):
        pid = os.getpid()
        with mmap.mmap(-1, PAGE, tagname=f"Local\\LDGF-C16-{pid}") as mapping:
            mapping[:] = pending()
            self.assertEqual(read_live(pid)[584:], bytes(552))
            def publish():
                mapping[588:] = page()[588:]
                struct.pack_into("<I", mapping, 584, 1)
            timer = threading.Timer(.10, publish)
            timer.start()
            try:
                self.assertEqual(read_live(pid, 2000), page())
            finally:
                timer.join()


if __name__ == '__main__':
    unittest.main()
