"""Regression controls around the pinned checker; all bytes are synthetic."""
import json
import shutil
import tempfile
import unittest
from pathlib import Path
from result_gate import classify, FIELD_BUILD

SOURCE = Path(__file__).parent/'fixture/pair'


class ResultGate(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)/'pair'
        shutil.copytree(SOURCE, self.root)
        self.manifest = self.root/'manifest.jsonl'
        self.rows = [json.loads(s) for s in self.manifest.read_text().splitlines()]

    def write(self):
        self.manifest.write_text(''.join(json.dumps(r)+'\n' for r in self.rows))

    def skip(self, i):
        self.rows[i].update(raw=None, sha256=None, skip_reason='no_completed_region')

    def test_complete_fixture_is_not_real(self):
        actual = classify(self.manifest)
        self.assertEqual(actual['verdict'], 'synthetic-pair')
        self.assertEqual(actual['verified_blobs'], 2)
        self.assertFalse(actual['game_tonemap_verified'])

    def test_successful_export_can_be_partial_or_empty(self):
        self.skip(1); self.write()
        self.assertEqual(classify(self.manifest)['verdict'], 'one-sided')
        self.skip(0); self.write()
        self.assertEqual(classify(self.manifest)['verdict'], 'no-completed-region')
        for row in self.rows: row['present_result'] = 'failure'
        self.write()
        self.assertEqual(classify(self.manifest)['verdict'], 'original-present-failed')

    def test_cross_frame_and_stale_completion_are_invalid(self):
        self.rows[1]['serial'] += 1; self.write()
        with self.assertRaisesRegex(ValueError, 'cross-frame'): classify(self.manifest)
        self.rows[1]['serial'] -= 1
        self.rows[1]['complete_event'] = self.rows[1]['present_uid']-1
        self.write()
        with self.assertRaisesRegex(ValueError, 'completion'): classify(self.manifest)

    def test_bad_hash_or_geometry_cannot_be_ready(self):
        self.rows[1]['sha256'] = '0'*64; self.write()
        with self.assertRaisesRegex(ValueError, 'hash mismatch'): classify(self.manifest)
        self.rows[1]['sha256'] = json.loads((SOURCE/'manifest.jsonl').read_text().splitlines()[1])['sha256']
        self.rows[1]['viewport'] = None; self.write()
        self.assertEqual(classify(self.manifest)['verdict'], 'two-blobs-not-spatially-comparable')

    def test_origin_is_bound_to_field_build_and_consistent(self):
        self.rows[1]['source'] = 'host-private-snapshot'; self.write()
        with self.assertRaisesRegex(ValueError, 'mixed source'): classify(self.manifest)
        self.rows[0]['source'] = self.rows[1]['source']; self.write()
        with self.assertRaisesRegex(ValueError, 'capture component build'): classify(self.manifest)
        for row in self.rows: row['build'] = FIELD_BUILD
        self.write()
        # Synthetic unit-test input with a forged label only exercises the field parser;
        # this is not evidence about any game or producer.
        self.assertEqual(classify(self.manifest)['verdict'], 'pair-ready')


if __name__ == '__main__':
    unittest.main()
