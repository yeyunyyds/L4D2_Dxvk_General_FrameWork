"""Portable C16 preflight controls; all files are synthetic."""
import json
from pathlib import Path
import tempfile
import unittest
import preflight as p


class Preflight(unittest.TestCase):
    def test_fingerprint_and_separate_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game, stable = root/'lab', root/'stable'
            stable.mkdir()
            for name in ('left4dead2.exe','left4dead2/bin/client.dll','bin/engine.dll'):
                f = game/name
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_bytes(name.encode())
            c = p.sha(game/'left4dead2/bin/client.dll')
            e = p.sha(game/'bin/engine.dll')
            self.assertTrue(p.check_game(game, stable, c, e))
            self.assertFalse(p.check_game(game, stable, c, '0'*64))
            with self.assertRaisesRegex(ValueError, 'fingerprint mismatch'):
                p.check_game(game, stable, '0'*64, e)
            with self.assertRaisesRegex(ValueError, 'separate test copy'):
                p.check_game(game, game, c, e)
            (stable/'bin').mkdir()
            (stable/'bin/engine.dll').hardlink_to(game/'bin/engine.dll')
            with self.assertRaisesRegex(ValueError, 'hard-linked'):
                p.check_game(game, stable, c, e)

    def test_kit_manifest_and_hashes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            bundled = {}
            for rel in p.REQUIRED:
                f = root/rel
                f.parent.mkdir(parents=True, exist_ok=True)
                f.write_bytes(rel.encode())
                bundled[rel] = p.sha(f)
            m = dict(bridge_commit=p.BRIDGE, overlay_commit=p.OVERLAY, upstream_dxvk='2.6.1',
                     capture_default_on=False, bundled=bundled)
            (root/'MANIFEST.json').write_text(json.dumps(m))
            p.check_kit(root)
            (root/'tools/export.py').write_text('changed')
            with self.assertRaisesRegex(ValueError, 'hash mismatch'):
                p.check_kit(root)


if __name__ == '__main__':
    unittest.main()
