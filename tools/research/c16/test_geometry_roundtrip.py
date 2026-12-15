"""Regression: actual C16 exporter to pinned/unpatched and fixed independent readers."""
import argparse
import importlib.util
import math
from pathlib import Path
import struct
import tempfile
import unittest

from check import geometry
from export import BASE, HEADER, export
from result_gate import classify
from test_export import page

parser = argparse.ArgumentParser()
parser.add_argument('--baseline', type=Path, required=True)
options = parser.parse_args()
spec = importlib.util.spec_from_file_location('pinned_s_check', options.baseline)
pinned = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pinned)


def rectangle(w, h, x, y, vw, vh):
    left, top = (w-8)//2, (h-8)//2
    return dict(size=[w,h], viewport=[x,y,vw,vh], origin='top-left',
                rect=[left,top,8,8],
                roi_uv=[(left-x)/vw,(top-y)/vh,(left+8-x)/vw,(top+8-y)/vh])


class RoundTrip(unittest.TestCase):
    def test_actual_exporter_pinned_rejects_new_passes(self):
        data=page()
        for i, fmt in enumerate((97,44)):
            struct.pack_into('<10I',data,HEADER.size+i*552,1,67,65,fmt,32+i,0,0,67,65,1)
        with tempfile.TemporaryDirectory() as temp:
            capture=Path(temp)/'capture'
            export(data,capture,BASE,'fixture-odd-geometry','synthetic')
            manifest=capture/'manifest.jsonl'
            baseline=list(pinned.audit(manifest))[0]
            self.assertEqual(baseline['space'],'unobserved')
            self.assertEqual(baseline['stages']['f7_hdr']['geometry_error'],'rect/mapping mismatch')
            verified=classify(manifest)
            self.assertEqual(verified['verdict'],'synthetic-pair')
            self.assertEqual(verified['verified_blobs'],2)
            self.assertEqual(verified['details']['space'],'comparable')
            self.assertEqual(verified['details']['encoding'],'bytes-only')

    def test_exporter_center_at_every_supported_width(self):
        for width in range(64,2561):
            row=rectangle(width,65,0,0,width,65)
            geometry(row)
        for height in range(64,1441):
            row=rectangle(67,height,0,0,67,height)
            geometry(row)

    def test_offset_viewport_and_precise_noncanonical_edges(self):
        row=rectangle(67,65,2,5,63,55)
        geometry(row)
        below=rectangle(67,65,2,5,63,55)
        below['roi_uv'][0]=math.nextafter(below['roi_uv'][0], -math.inf)
        with self.assertRaisesRegex(ValueError,'rect/mapping mismatch'):
            geometry(below)
        above=rectangle(67,65,2,5,63,55)
        above['roi_uv'][2]=math.nextafter(above['roi_uv'][2],math.inf)
        with self.assertRaisesRegex(ValueError,'rect/mapping mismatch'):
            geometry(above)


if __name__ == '__main__':
    unittest.main(argv=[__file__],verbosity=2)
