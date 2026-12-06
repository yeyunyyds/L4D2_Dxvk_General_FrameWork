import struct
import unittest
from unittest.mock import patch
from test_rt_game_probe import fixture, image, BASE, put32
from semantic_game_probe import (bounded_occurrences, interface_candidates, label_candidates,
                                 module_candidates, collect, table_slots)


class SemanticGameProbeCases(unittest.TestCase):
    def test_interface_registry_studio_candidate(self):
        d = fixture()
        label = b'VStudioRender026\0'
        d[0x3200:0x3200+len(label)] = label
        put32(d, 0x3300, BASE+0x1100, BASE+0x3200, 0)
        d[0x1100:0x1106] = b'\xb8'+struct.pack('<I', BASE+0x3400)+b'\xc3'
        put32(d, 0x3400, BASE+0x2404)
        i = image(d)
        result = interface_candidates('studiorender.dll', i, {'studiorender.dll': i})
        self.assertEqual(len(result['candidates']), 1)
        c = result['candidates'][0]
        self.assertEqual(c['name'], 'VStudioRender026')
        self.assertEqual(c['factory_rva'], 0x1100)
        self.assertEqual(c['slots'][0]['rva'], 0x1050)
        self.assertFalse(c['abi_verified'])
        self.assertEqual(table_slots({'studiorender.dll': i}, BASE+0x4000), [])

    def test_label_xref_is_not_verified_call(self):
        d = fixture()
        label = b'CStudioRender::DrawModelArray2\0'
        d[0x3200:0x3200+len(label)] = label
        d[0x1100:0x1105] = b'\x68'+struct.pack('<I', BASE+0x3200)
        rows = label_candidates(image(d))
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]['raw_references'][0]['raw_operand_rva'], 0x1101)
        self.assertFalse(rows[0]['instruction_boundary_verified'])
        self.assertEqual(bounded_occurrences(b'aaaa', b'a', 2), ([0,1], True))

    def test_rtti_absence_is_not_abi_proof(self):
        i = image(fixture())
        result = module_candidates('studiorender.dll', i, {'studiorender.dll': i})
        self.assertFalse(result['abi_verified'])
        self.assertEqual(result['rtti']['CStudioRender']['result'], 'unavailable')

    def test_wrong_process_rejected_without_reads(self):
        with patch('semantic_game_probe.WindowsProcess') as target:
            p = target.return_value.__enter__.return_value
            p.identity.return_value = {'alive': True}
            p.modules.return_value = [{'name': 'other.exe'}]
            report = collect(10)
            self.assertEqual(report['execution'], 'incomplete')
            self.assertFalse(report['hook_install_allowed'])
            p.read.assert_not_called()

    def test_missing_modules_incomplete(self):
        with patch('semantic_game_probe.WindowsProcess') as target:
            p = target.return_value.__enter__.return_value
            p.identity.return_value = {'alive': True}
            p.modules.return_value = [{'name':'left4dead2.exe','base':BASE,'size':4096,'path':'game.exe'}]
            report = collect(10)
            self.assertEqual(report['execution'], 'incomplete')
            self.assertFalse(report['runtime_calls_observed'])
            self.assertEqual(len(report['modules']),4)


if __name__ == '__main__':
    unittest.main()
