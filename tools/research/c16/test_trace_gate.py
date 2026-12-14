"""python -m unittest discover -s tools/research/c16 -p test_trace_gate.py"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from trace_gate import ARM, HOST, PRESENT, PRODUCER, READY, assess

F7 = [f'{PRODUCER[0]} schema=1 requested=1 enabled=1',
      f'{PRODUCER[1]} hook=postcall shared_vtable_modified=0',
      f'{PRODUCER[2]} schema=1 installed=1 classification=heuristic']
CORE = [f'{tag} schema={schema} enabled=1'
        for tag, schema in zip(HOST, (2, 1, 1, 1))]
KEY = 'device=1 generation=2 epoch=3'
WINDOW = f'{ARM} {KEY} after_serial=128 present_uid=1061 allowance=8'
SOURCE = (f'{READY} schema=1 {KEY} stage_uid=1063 present_uid=1065 serial=129 '
          'copy_fenced=1 dxvk_return_fenced=1 original_present_ok=1')


class GateTests(unittest.TestCase):
    def test_missing_and_disabled_startup_are_distinct(self):
        for f7, host, marker, state in [
            (F7[:-1], CORE, PRODUCER[2], 'missing_startup'),
            (F7, CORE[:-1], HOST[-1], 'missing_startup'),
            (F7, CORE[:-1] + [CORE[-1].replace('enabled=1', 'enabled=0')],
             HOST[-1], 'startup_disabled'),
        ]:
            result = assess(f7, host)
            self.assertEqual((result['state'], result['marker']), (state, marker))

    def test_concatenated_or_competing_logs(self):
        self.assertEqual(assess(F7 * 2, CORE)['state'], 'ambiguous_startup')
        self.assertEqual(assess(F7, CORE + [WINDOW] * 2)['state'], 'ambiguous_window')

    def test_sampled_warmup_failures(self):
        row = f'{PRESENT} schema=2 {KEY} ledger_matched=1 original_present_ok=0 d3d9_final_copy=0'
        result = assess(F7, CORE + [row])
        self.assertEqual(result['state'], 'no_window_logged')
        self.assertEqual(result['sampled_receipts'], 1)
        self.assertEqual(result['sampled_missing']['original_present_ok'], 1)

    def test_never_join_old_or_other_identity_or_unfenced(self):
        for src in [SOURCE.replace('serial=129', 'serial=128'),
                    SOURCE.replace('device=1', 'device=3'),
                    SOURCE.replace('generation=2', 'generation=3'),
                    SOURCE.replace('epoch=3', 'epoch=4'),
                    SOURCE.replace('copy_fenced=1', 'copy_fenced=0'),
                    SOURCE.replace('dxvk_return_fenced=1', 'dxvk_return_fenced=0'),
                    SOURCE.replace('original_present_ok=1', 'original_present_ok=0')]:
            self.assertEqual(assess(F7, CORE + [WINDOW, src])['state'], 'window_armed_only')
        self.assertEqual(assess(F7, CORE + [SOURCE, WINDOW])['state'], 'window_armed_only')

    def test_identical_epoch_and_later_source_not_export_proof(self):
        result = assess(F7, CORE + [WINDOW, SOURCE])
        self.assertEqual(result['state'], 'source_receipt_logged')
        self.assertFalse(result['pair_verified'])
        self.assertFalse(result['logs_share_verified_run_id'])

    def test_cli_windows_style_logs_and_fail_closed(self):
        entry = Path(__file__).with_name('trace_gate.py')
        with tempfile.TemporaryDirectory() as temp:
            f7, host = [Path(temp) / f'{n}.log' for n in ('F7 log', 'Host log')]
            f7.write_bytes(('\r\n'.join(F7) + '\r\n').encode('utf-8-sig'))
            for extra, expected in [('comment ' + WINDOW, 'no_window_logged'),
                                    (WINDOW, 'window_armed_only'),
                                    (WINDOW + ' device=2', 'invalid_log'),
                                    (WINDOW.replace('allowance=8', 'allowance=7'), 'invalid_log'),
                                    (WINDOW + '\r\n' + SOURCE.replace('schema=1', 'schema=2'),
                                     'invalid_log')]:
                host.write_bytes(('\r\n'.join(CORE + [extra]) + '\r\n').encode())
                before = (f7.read_bytes(), host.read_bytes())
                p = subprocess.run([sys.executable, str(entry), '--f7', str(f7),
                                    '--host', str(host)], capture_output=True, text=True)
                self.assertEqual(p.returncode, 2 if expected == 'invalid_log' else 0)
                self.assertEqual(json.loads(p.stdout)['state'], expected)
                self.assertEqual((f7.read_bytes(), host.read_bytes()), before)


if __name__ == '__main__':
    unittest.main()
